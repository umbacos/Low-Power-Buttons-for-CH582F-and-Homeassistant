    .section .text.sleep_code, "ax", @progbits
    .option push
    .option norvc
    .balign 4
    .global sleep_code_start
    .global sleep_code_end

// Copied to retained SRAM. Uses only caller-saved registers and no flash data.
sleep_code_start:
    li t0, 0x40001000
    li t1, 0x57
    li t2, 0xa8
    lbu t3, 0x4e(t0)       // Save HSE drive setting.
    lbu t4, 0x4b(t0)       // Save PLL configuration.
    lhu t5, 0x20(t0)       // Save the current power plan.
    li a7, 0xe000ed10
    lw a6, 0(a7)
    andi a5, a6, -9        // WFI mode.
    ori a5, a5, 4          // Deep sleep.
    sw a5, 0(a7)

    andi a4, t3, -4
    ori a4, a4, 3          // Higher HSE drive during wake.
    sb t1, 0x40(t0)
    sb t2, 0x40(t0)
    fence.i
    sb a4, 0x4e(t0)
    sb zero, 0x40(t0)

    andi a4, t5, 0x600    // Keep existing DC/DC settings.
    li a3, 0x901e           // Retain core, SRAM and BLE extended domain.
    or a4, a4, a3
    ori a3, t4, 0x20
    lbu a2, 0x0f(t0)
    ori a2, a2, 0x40
    sb t1, 0x40(t0)
    sb t2, 0x40(t0)
    fence.i
    sb a2, 0x0f(t0)
    sb a3, 0x4b(t0)
    sh a4, 0x20(t0)
    sb zero, 0x40(t0)
    fence rw, rw
    wfi
    nop
    nop

    // Let the oscillator and flash interface settle before returning to flash.
    li a4, 24000
1:
    addi a4, a4, -1
    bnez a4, 1b
    sb t1, 0x40(t0)
    sb t2, 0x40(t0)
    fence.i
    sh t5, 0x20(t0)
    sb t4, 0x4b(t0)
    sb t3, 0x4e(t0)
    sb zero, 0x40(t0)
    sw a6, 0(a7)
    ret
sleep_code_end:
    .option pop
