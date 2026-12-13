#include <stdbool.h>
#include <stdint.h>
#include "pins.h"

#define REG8(a) (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))

#define PA_DIR REG32(0x400010a0u)
#define PA_PIN REG32(0x400010a4u)
#define PA_CLR REG32(0x400010acu)
#define PA_PU REG32(0x400010b0u)
#define PA_PD REG32(0x400010b4u)
#define PB_DIR REG32(0x400010c0u)
#define PB_PIN REG32(0x400010c4u)
#define PB_CLR REG32(0x400010ccu)
#define PB_PU REG32(0x400010d0u)
#define PB_PD REG32(0x400010d4u)
#define PA_INT_EN REG16(0x40001090u)
#define PB_INT_EN REG16(0x40001092u)
#define PA_INT_MODE REG16(0x40001094u)
#define PB_INT_MODE REG16(0x40001096u)
#define PA_INT_FLAGS REG16(0x4000109cu)
#define PB_INT_FLAGS REG16(0x4000109eu)
#define PIN_REMAP REG16(0x40001018u)
#define RTC_FLAG REG8(0x40001030u)
#define RTC_MODE REG8(0x40001031u)
#define RTC_TRIG REG32(0x40001034u)
#define RTC_TICKS REG32(0x40001038u)
#define CLOCK32K REG8(0x4000102fu)
#define SAFE_ACCESS REG8(0x40001040u)
#define WAKE_CTRL REG8(0x4000100eu)
#define WAKE_POWER REG8(0x4000100fu)
#define IRQ_ON REG32(0xe000e100u)
#define IRQ_OFF REG32(0xe000e180u)
#define IRQ_CLEAR REG32(0xe000e280u)

#define RTC_MODULUS 0xa8c00000u
#define SAMPLE_TICKS 320u
#define QUIET_TICKS 2560u
#define EVENT_TICKS 11200u
#define DISCOVERY_TICKS 38400u
#define SERVICE_TICKS 3200u
#define MAINTENANCE_TICKS (60u * 32768u)
#define QUEUE_SIZE 32u
#define ADVERT_ENABLED 0x305u
#define ADVERT_DATA 0x306u
#define WAKE_IRQS ((1u << 17) | (1u << 18) | (1u << 28))

extern void TMOS_SystemProcess(void);
extern uint8_t GAPRole_SetParameter(uint16_t parameter, uint16_t length, void *value);
extern const uint8_t sleep_code_start[], sleep_code_end[];

#define PIN_A(n) (1u << (n))
#define PIN_B(n) (1u << (n))
#define MAKE_PIN(port, n) {PIN_##port(n), #port[0] == 'B'},
static const struct { uint32_t mask; bool port_b; } pins[] = { BUTTONS(MAKE_PIN) };
enum { BUTTON_COUNT = sizeof(pins) / sizeof(pins[0]), SLOT_COUNT = BUTTON_COUNT / 2 };
enum { PACKET_INDEX = 9, BUTTON_VALUE_INDEX = 11 };

// A legacy advertisement can fit ten BTHome button objects plus a packet ID.
__attribute__((used, aligned(4)))
const uint8_t startup_advert[] = {
    2, 0x01, 0x04, 26, 0x16, 0xd2, 0xfc, 0x44, 0, 0,
    0x3a, 0, 0x3a, 0, 0x3a, 0, 0x3a, 0, 0x3a, 0,
    0x3a, 0, 0x3a, 0, 0x3a, 0, 0x3a, 0, 0x3a, 0,
};
_Static_assert(BUTTON_COUNT == 20 && sizeof(startup_advert) <= 31, "Legacy BLE limit");

static uint32_t elapsed(uint32_t now, uint32_t since)
{
    return now >= since ? now - since : RTC_MODULUS - since + now;
}

static uint32_t read_buttons(uint32_t mask_a, uint32_t mask_b)
{
    uint32_t raw_a = ~PA_PIN & mask_a;
    uint32_t raw_b = ~PB_PIN & mask_b;
    uint32_t result = 0;
    for (unsigned i = 0; i < BUTTON_COUNT; ++i) {
        if ((pins[i].port_b ? raw_b : raw_a) & pins[i].mask) {
            result |= 1u << i;
        }
    }
    return result;
}

static void arm_wake(uint32_t mask_a, uint32_t mask_b)
{
    uint16_t irq_b = (uint16_t)(mask_b | ((mask_b & 0x00c00000u) >> 14));
    PA_INT_EN = 0;
    PB_INT_EN = 0;
    PIN_REMAP |= 0x2000;
    PA_INT_MODE &= (uint16_t)~mask_a;
    PB_INT_MODE &= (uint16_t)~irq_b;
    PA_CLR = mask_a;
    PB_CLR = mask_b;
    PA_INT_FLAGS = (uint16_t)mask_a;
    PB_INT_FLAGS = irq_b;
    RTC_FLAG = 0x30;
    IRQ_CLEAR = WAKE_IRQS;
    PA_INT_EN = (uint16_t)mask_a;
    PB_INT_EN = irq_b;
    IRQ_ON = WAKE_IRQS;
}

static void sleep_until_input(uint32_t mask_a, uint32_t mask_b)
{
    uint32_t irq_state;
    __asm__ volatile ("csrrci %0, mstatus, 8" : "=r"(irq_state) :: "memory");
    arm_wake(mask_a, mask_b);
    uint32_t trigger = RTC_TICKS + MAINTENANCE_TICKS;
    if (trigger >= RTC_MODULUS) {
        trigger -= RTC_MODULUS;
    }

    SAFE_ACCESS = 0x57;
    SAFE_ACCESS = 0xa8;
    __asm__ volatile ("fence.i" ::: "memory");
    WAKE_CTRL |= 0x58;
    WAKE_POWER &= (uint8_t)~3u;
    SAFE_ACCESS = 0;
    SAFE_ACCESS = 0x57;
    SAFE_ACCESS = 0xa8;
    __asm__ volatile ("fence.i" ::: "memory");
    RTC_TRIG = trigger;
    RTC_MODE |= 0x20;
    SAFE_ACCESS = 0;

    if (!read_buttons(mask_a, mask_b)) {
        ((void (*)(void))0x20007400u)();
    }

    PA_INT_EN = 0;
    PB_INT_EN = 0;
    IRQ_OFF = WAKE_IRQS;
    PA_INT_FLAGS = 0xffff;
    PB_INT_FLAGS = 0xffff;
    RTC_FLAG = 0x30;
    IRQ_CLEAR = WAKE_IRQS;
    if (irq_state & 8u) {
        __asm__ volatile ("csrsi mstatus, 8" ::: "memory");
    }
}

enum RadioState { DISCOVERY, SILENT, SET_DATA, EVENT };

__attribute__((noreturn))
void panel_loop(void)
{
    uint8_t advert[sizeof(startup_advert)];
    for (unsigned i = 0; i < sizeof(advert); ++i) {
        advert[i] = startup_advert[i];
    }
    volatile uint8_t *ram_sleep = (volatile uint8_t *)0x20007400u;
    for (unsigned i = 0; i < (unsigned)(sleep_code_end - sleep_code_start); ++i) {
        ram_sleep[i] = sleep_code_start[i];
    }
    __asm__ volatile ("fence.i" ::: "memory");

    uint32_t mask_a = 0, mask_b = 0;
    for (unsigned i = 0; i < BUTTON_COUNT; ++i) {
        if (pins[i].port_b) {
            mask_b |= pins[i].mask;
        } else {
            mask_a |= pins[i].mask;
        }
    }
    // Keep the crystal pins free if this board has selected LSE at runtime.
    if (CLOCK32K & 4u) {
        mask_a &= ~((1u << 10) | (1u << 11));
    }
    PA_DIR &= ~mask_a;
    PA_PD &= ~mask_a;
    PA_PU |= mask_a;
    PB_DIR &= ~mask_b;
    PB_PD &= ~mask_b;
    PB_PU |= mask_b;
    uint32_t stable = read_buttons(mask_a, mask_b);
    bool bench = (stable & 1u) != 0;

    volatile uint8_t changes[BUTTON_COUNT];
    for (unsigned i = 0; i < BUTTON_COUNT; ++i) {
        changes[i] = 0;
    }
    uint8_t queue[QUEUE_SIZE];
    unsigned head = 0, count = 0;
    uint8_t packet = (uint8_t)RTC_TICKS;
    uint32_t sampled_at = RTC_TICKS, changed_at = sampled_at, service_at = sampled_at;
    bool debounce_pending = false;
    enum RadioState radio = DISCOVERY;
    uint32_t minimum_delay = DISCOVERY_TICKS;

    for (;;) {
        TMOS_SystemProcess();
        uint32_t now = RTC_TICKS;
        if (elapsed(now, sampled_at) >= SAMPLE_TICKS) {
            sampled_at = now;
            uint32_t raw = read_buttons(mask_a, mask_b);
            debounce_pending = false;
            for (unsigned i = 0; i < BUTTON_COUNT; ++i) {
                uint32_t bit = 1u << i;
                if (!((raw ^ stable) & bit)) {
                    changes[i] = 0;
                } else if (++changes[i] == 3) {
                    changes[i] = 0;
                    stable ^= bit;
                    if ((raw & bit) && count < QUEUE_SIZE) {
                        queue[(head + count) % QUEUE_SIZE] = i;
                        ++count;
                    }
                } else {
                    debounce_pending = true;
                }
            }
        }

        if (elapsed(now, changed_at) >= minimum_delay) {
            if (radio == DISCOVERY || radio == EVENT) {
                uint8_t off = 0;
                if (GAPRole_SetParameter(ADVERT_ENABLED, sizeof(off), &off) == 0) {
                    radio = SILENT;
                }
                changed_at = now;
                minimum_delay = QUIET_TICKS;
            } else if (radio == SILENT && count) {
                unsigned button = queue[head];
                advert[PACKET_INDEX] = ++packet;
                for (unsigned i = 0; i < SLOT_COUNT; ++i) {
                    advert[BUTTON_VALUE_INDEX + 2u * i] =
                        i == button % SLOT_COUNT ? (button < SLOT_COUNT ? 1u : 2u) : 0u;
                }
                radio = SET_DATA;
            }
            if (radio == SET_DATA) {
                uint8_t on = 1;
                if (GAPRole_SetParameter(ADVERT_DATA, sizeof(advert), advert) == 0 &&
                    GAPRole_SetParameter(ADVERT_ENABLED, sizeof(on), &on) == 0) {
                    head = (head + 1u) % QUEUE_SIZE;
                    --count;
                    radio = EVENT;
                    minimum_delay = EVENT_TICKS;
                } else {
                    minimum_delay = QUIET_TICKS;
                }
                changed_at = now;
            }
        }

        if (!bench && radio == SILENT && !count && !stable && !debounce_pending &&
            elapsed(now, changed_at) >= QUIET_TICKS &&
            elapsed(now, service_at) >= SERVICE_TICKS) {
            sleep_until_input(mask_a, mask_b);
            service_at = RTC_TICKS;
        }
    }
}
