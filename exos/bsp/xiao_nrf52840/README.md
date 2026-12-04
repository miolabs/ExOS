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
`blink.elf`, `blink.hex`, `blink.bin`, `blink.uf2` (same for `hello_service`).
`xiao-nrf52840-release` is the optimized preset.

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

## What is on the board

| Function | Pin | Notes |
|---|---|---|
| Red LED | P0.26 | `LED_RED` / `LED_AUX`, active low |
| Green LED | P0.30 | `LED_GREEN` / `LED_STATUS`, active low |
| Blue LED | P0.06 | `LED_BLUE` / `LED_USB`, active low |
| Console TX | D6 = P1.11 | uart0, 115200 8N1, 3.3 V |
| Console RX | D7 = P1.12 | |

`printf` goes to `/dev/uart0` on D6/D7, so a usb-serial adapter is needed to
see it (`-DEXOS_STDOUT=/dev/uart0/<baudrate>` changes the speed). The pads are
`XIAO_D0`..`XIAO_D10` in `board.h`, for use with `hal_gpio_pin_config()`,
`hal_gpio_pin_set()` and `hal_gpio_pin()`.

In a Debug build a kernel panic (failed assert, unhandled fault or interrupt)
turns the red LED on and stops; a Release build resets.

## Not there yet

- USB: no nRF52 usb device driver, so the usb connector is neither a console
  nor a device. It is only used by the bootloader.
- Bluetooth / 802.15.4 radio, and the Sense variant's IMU and microphone.
- Low power: the kernel tick is SysTick and the idle thread does not sleep.
- FPU: the firmware is built soft-float (the context switch does not save the
  FPU registers).
- Other peripherals (SPI, I2C, ADC, PWM, timers): no `support/nrf52` drivers yet.
