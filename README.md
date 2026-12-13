# Low Power Buttons for CH582F and Homeassistant

Version 1.1.0 for the WeAct Studio CH582F Core Board.

This firmware uses the WCH EVT 2.4 Broadcaster startup sequence and BLE stack tested on the board. It supports up to 20 normally open switches. Connect each switch between its GPIO pad and **GND**. The firmware enables the internal pull-up resistors.

## GPIO mapping and Home Assistant automations

A legacy BLE advertisement carries ten BTHome button slots in this configuration. Each slot has two event types. A single physical press on a port A pin sends `press`. A single physical press on a port B pin sends `double_press`.

| BTHome entity | Single-press trigger | Double-press trigger |
|---:|---|---|
| 1 | A12 | B4 |
| 2 | A13 | B7 |
| 3 | A14 | B10 |
| 4 | A15 | B11 |
| 5 | A4 | B12 |
| 6 | A5 | B13 |
| 7 | A8 | B14 |
| 8 | A9 | B15 |
| 9 | A10 | B22 |
| 10 | A11 | B23 |

In Home Assistant, select the entity and trigger type shown in the table, then assign the action you want. Press each switch at least once before configuring its automation. The firmware retains the board's BLE address, so Home Assistant may continue to show a previously discovered names even if you change it in the code.

## Shared pin functions

- **A8 and A9** are available as inputs. The firmware disables the diagnostic LED behavior and skips debug UART initialization.
- **A10 and A11** share the 32.768 kHz crystal pins. They are available when the RTC uses the internal oscillator. The firmware reserves these pins for the clock if the external crystal is selected at startup.
- **B10 and B11** share the USB data lines. Use them on battery power or with a power-only USB cable. Disconnect switches from these pads when programming over USB.
- **B14 and B15** share the debug interface. Disconnect the programmer before using them as inputs.
- **B22** is also BOOT. Leave it released during normal power-up.
- **B23** is also RESET. To use it as the twentieth input, deselect **RST as manual reset input pin** in WCHISPTool before programming. With that option enabled, B23 remains the hardware reset input. You can still enter the USB bootloader with BOOT and a power cycle.

[WeAct Studio CH573/CH582 Core Board V1.0 schematic](https://es.scribd.com/document/792499708/WeAct-CH57xCH58xCoreBoard-V10-SchDoc)

## Flashing and testing

The compiled Intel HEX and raw BIN images are in [dist](dist/). Use the HEX file for USB programming with WCHISPTool. The BIN image starts at address `0x00000000`.

1. Hold **BOOT** while connecting the board over USB, then release it.
2. In WCHISPTool, select **CH58x → CH582 → USB** and select `dist/PulsantiLaboratorio-CH582F-1.1.0.hex` as **Object File1**.
3. Start the download. After `Succeed!`, power-cycle the board with BOOT released.

To test the inputs with sleep disabled, hold **A12 at GND while restarting**, with BOOT released, then release A12. The CPU stays awake in this mode. The radio sends short bursts at startup and when a switch is pressed.

For battery operation, restart with all switches released. The radio stops after the startup announcement and after each transmitted event. The firmware enters sleep when all switches are released and the event queue is empty. A GPIO transition or a periodic timer wakes it. The timer lets the BLE stack run roughly once a minute. Sleep wake-up, radio range, and actual board current still need to be verified on the prototype.

## Building the firmware

Use Python 3, Zig 0.17.1, and the original `Broadcaster.hex` from WCH EVT 2.4. The build script checks the WCH image's hash before extending it.

```powershell
.\build.ps1 -ZigExe C:\dev\zig\zig.exe -WchBroadcasterHex C:\dev\ch583-main\EVT\EXAM\BLE\Broadcaster\obj\Broadcaster.hex
```

[WCH EVT 2.4 SDK](https://github.com/openwch/ch583/tree/bd508ad7ceed48377619837051412a651952857f) · [BTHome specification](https://bthome.io/format/)
