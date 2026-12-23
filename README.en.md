# M032 RGB LED UART KEY Pattern

[繁體中文](README.md) | [English](README.en.md)

The M032TD2AE receives ASCII keystrokes on UART0 and drives 1–32 daisy-chained RGB LEDs through SPI0 and PDMA. At boot, the firmware starts with 8 LEDs in GRB order and runs the Rainbow effect.

## Wiring and setup

| Signal | M032TD2AE (QFN33) | Connection |
| --- | --- | --- |
| LED DIN | `PA.0 / SPI0_MOSI`, pin 14 | LED data input |
| UART RX | `PB.12 / UART0_RXD`, pin 31 | USB-to-TTL adapter TX |
| UART TX | `PB.13 / UART0_TXD`, pin 30 | USB-to-TTL adapter RX |
| GND | Common ground | Shared by the MCU, UART adapter, and LED power supply |

1. Open [`SampleCode/Template/Keil/Template.uvprojx`](SampleCode/Template/Keil/Template.uvprojx) in Keil µVision and build the `Project` target with Arm Compiler 6.22. The `obj` directory contains `template.hex` and `template.bin`.
2. Set the 3.3 V TTL serial terminal to `115200 8-N-1`, with flow control disabled and keystrokes sent individually. The firmware prints the shortcuts at startup.
3. To set the LED count, type `N` followed by a number from `1` to `32` and press Enter. For example, `N32` followed by Enter selects 32 LEDs. Press `Esc` to cancel. An out-of-range entry leaves the count unchanged.
4. Press `1`–`9` to select an effect. When the count is reduced, the firmware clears the trailing LEDs before continuing at the new length.

The LED data input threshold depends on the LED model. With a 5 V strip, check its specifications to determine whether a logic-level shifter is needed. The `RGB_EFFECT_LED_ORDER` setting in `rgb_effect.c` selects `RGB_ORDER_GRB` (default) or `RGB_ORDER_RGB` before build.

## Effects and shortcuts

| Key | Effect | Appearance on a single strip |
| --- | --- | --- |
| `1` | Rainbow | A stream of colors moves along the strip |
| `2` | Reactive | The whole strip lights up and fades out |
| `3` | Sinewave | A single-color brightness wave moves along the strip |
| `4` | Breathing | The whole strip fades in and out together |
| `5` | Color Cycle | The whole strip transitions smoothly through colors |
| `6` | Raining | Drops travel down the strip with fading trails |
| `7` | Ripple | A wave expands from the center and fades out |
| `8` | Twinkle | Individual points light up and fade in different positions |
| `9` | Snake | A three-level trail wraps around the strip |

| Key | Action |
| --- | --- |
| `+` / `-` | Increase or decrease brightness across six levels, including off. The default is 128/255. |
| `F` / `S` | Increase or decrease effect speed across five levels. The default is level 3. |
| `C` | Cycle through red, orange, yellow, green, cyan, blue, purple, and pink. Rainbow and Color Cycle use the selection as the starting color. |
| `Space` | Retrigger the current Reactive or Ripple effect. Selecting `2` or `7` also triggers the effect. |
| `Z` / `z` | Reset the MCU. Press `Esc` first if entering an LED count. |

Letter keys are case-insensitive. Each effect retains its own brightness, speed, and color in RAM. Reset restores the defaults. The LED count is shared across effects. [COUGAR Ultimus Pro manual, page 2](https://cougargaming.com/fileadmin/downloads/USERS_MANUAL/COUGAR%20Ultimus%20Pro_usermanual.pdf)

The terminal reports the active effect and its settings, followed by the value applied for each adjustment. From the defaults, pressing `7`, `+`, `F`, `C`, and `Space` yields the following output.

```text
Pattern 7 Ripple | Brightness 128/255 | Speed 3/5 | Color Red | LEDs 8
Brightness: 192/255
Speed: 4/5
Color: Orange
Triggered: Ripple
```

The terminal also reports LED count entry, apply, cancellation and range errors. If UART input is lost, a message indicates that pending keys were cleared. `Z/z` prints `Reset requested.` before the reset.

The screenshot shows a change from Rainbow to Twinkle (`8`), followed by brightness, speed, and color adjustments. The terminal reports the current value even when brightness or speed is already at its limit.

![UART terminal showing a switch to Twinkle and brightness, speed, and palette adjustments](log.jpg)

## Firmware architecture

```mermaid
flowchart LR
    RX[UART0 receive interrupt] --> Queue[Keystroke queue]
    Queue --> Keys[UARTx_Process]
    Keys --> Effect[RGB_EffectProcess]
    Timer[TIMER0 1 ms timebase] --> Effect
    Effect --> Driver[RGB_LED_Show]
    Driver --> LEDs[SPI0 and PDMA LED output]
```

| Module | Responsibility |
| --- | --- |
| `main.c` | System initialization, 1 ms timebase, UART receive queue, and `UARTx_Process()` command dispatch |
| `rgb_effect.*` | Per-effect settings, nonblocking animation, color wheel, and clearing trailing LEDs when the count is reduced |
| `rgb_led.*` | RGB/GRB order, brightness scaling, SPI0 waveform encoding, and PDMA transfers |
| `Library/` | Nuvoton M031 BSP, CMSIS, and startup code from the template |

SPI0 divides the 48 MHz PCLK1 clock by 7 for an effective rate of about 6.857 MHz. Each LED data bit is encoded as one SPI byte, with `0xC0` for 0 and `0xFC` for 1. The frame ends with 256 zero bytes for a low interval of about 299 µs. At 32 LEDs, the encoded buffer is 1,024 bytes.

The BSP and CMSIS files in `Library/` retain their copyright and license notices. Files marked `Apache-2.0` use the [Apache License 2.0](Library/LICENSE-APACHE-2.0).
