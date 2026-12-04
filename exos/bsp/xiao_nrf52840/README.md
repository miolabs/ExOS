# Seeed Studio XIAO nRF52840

Board support for the XIAO nRF52840 (the Sense and Plus variants share the MCU,
LEDs and pads used here). Nordic nRF52840: Cortex-M4F at 64 MHz, 1 MB flash,
256 KB RAM.

## Build

Needs `arm-none-eabi-gcc` (`brew install --cask gcc-arm-embedded`, or
`apt-get install gcc-arm-none-eabi`), CMake, Ninja and Python 3 (for the .uf2).

```bash
cmake --preset xiao-nrf52840
cmake --build --preset xiao-nrf52840
```

This builds the bundled examples into `build-xiao-nrf52840/examples/`:
`blink.elf`, `blink.hex`, `blink.bin`, `blink.uf2` (same for `hello_service`
and `console`). `xiao-nrf52840-release` is the optimized preset.

In an application repository (ExOS as a submodule), the same `CMakeLists.txt`
that builds for the host virtual board builds firmware when configured with

```bash
cmake -S . -B build-xiao -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=exos/cmake/toolchains/arm-none-eabi.cmake \
    -DEXOS_BOARD=xiao_nrf52840
```

## Flash

The board ships with a UF2 bootloader. Double tap the reset button: a usb
drive (`XIAO-SENSE`, `XIAO-BLE`...) appears. Then either drag the `.uf2` to it
or run

```bash
cmake --build --preset xiao-nrf52840 --target blink-flash
```

The firmware is linked at `0x27000`, behind the SoftDevice S140 v7 that the
factory bootloader comes with (the SoftDevice is not used by ExOS). If your
board has a different bootloader layout, set `-DEXOS_FLASH_START=<address>`;
`-DEXOS_FLASH_START=0` links a firmware for a debug probe (SWD pads on the
back) that replaces the bootloader.

`board_enter_bootloader()` reboots into the UF2 bootloader from the firmware.

## Console

`printf` goes to a serial port (CDC-ACM) on the usb connector, so the cable
that powers the board is all that is needed. No driver is required on macOS,
Linux or Windows 10 and later.

Flash the `console` example to try it (`cmake --build --preset xiao-nrf52840
--target console-flash`): it prints a line every second and echoes what it
receives, forever. Then open the port:

```bash
ls /dev/cu.usbmodem*            # macOS; /dev/ttyACM* on Linux, a COM port on Windows
screen /dev/cu.usbmodem14101    # the baudrate does not matter; ctrl-a k to quit
```

How it behaves:

- The firmware does not wait for the host. What is printed before a terminal
  opens the port is kept, up to 512 bytes (the oldest part, so the start of the
  boot log), and sent when it is opened; the rest is dropped. "Opened" means
  DTR set, which terminal programs do.
- A firmware whose `main()` returns resets the board, and the port goes away
  with it. `blink` and `hello_service` do that after a couple of seconds, so
  their output is hard to catch on usb; `console` never returns.
- `stdin` is the same port. A read returns what has arrived, after waiting up
  to 100 ms for it.
- The usb ids are the [pid.codes](https://pid.codes/1209/0001/) test ids
  (`1209:0001`), fine for development only. Set your own with
  `-DEXOS_USB_VENDORID=0x.... -DEXOS_USB_PRODUCTID=0x....`.

To use the uart instead (D6 = TX, D7 = RX, 3.3 V, 8N1, through a usb-serial
adapter), configure with

```bash
cmake --preset xiao-nrf52840 -DEXOS_STDOUT=/dev/uart0/115200
```

(`-DEXOS_STDOUT=` goes back to the default.) With the uart console the usb
device is not started and none of its code is linked. An application can then
run a usb device of its own: define `usb_device_add_configurations()` (see
`usb_console.c`) and call `usb_device_start()`. The serial port function is
in `support/usb/device/cdc_acm.h`, the controller driver in
`support/nrf52/usbd.c` (endpoint 0 plus seven bulk / interrupt endpoints per
direction).

> Tried on a XIAO nRF52840 from macOS: the port enumerates and the output of
> `blink` arrives. Input (the echo of `console`) and the uart console have not
> been tried on a board yet.

## What is on the board

| Function | Pin | Notes |
|---|---|---|
| Red LED | P0.26 | `LED_RED` / `LED_AUX`, active low |
| Green LED | P0.30 | `LED_GREEN` / `LED_STATUS`, active low |
| Blue LED | P0.06 | `LED_BLUE` / `LED_USB`, active low |
| USB | D+ / D- | `/dev/usbcdc0`, the default console |
| UART TX | D6 = P1.11 | `/dev/uart0`, 8N1, 3.3 V (the other console) |
| UART RX | D7 = P1.12 | |

The pads are `XIAO_D0`..`XIAO_D10` in `board.h`, for use with
`hal_gpio_pin_config()`, `hal_gpio_pin_set()` and `hal_gpio_pin()`.

In a Debug build a kernel panic (failed assert, unhandled fault or interrupt)
turns the red LED on and stops; a Release build resets.

## Not there yet

- USB: no suspend / low power handling, no isochronous endpoints, and the
  port does not reboot into the bootloader on a 1200 baud "touch" (double tap
  reset, or call `board_enter_bootloader()`).
- Bluetooth / 802.15.4 radio, and the Sense variant's IMU and microphone.
- Low power: the kernel tick is SysTick and the idle thread does not sleep.
- FPU: the firmware is built soft-float (the context switch does not save the
  FPU registers).
- Other peripherals (SPI, I2C, ADC, PWM, timers): no `support/nrf52` drivers yet.
