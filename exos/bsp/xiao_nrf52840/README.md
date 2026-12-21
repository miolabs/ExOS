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

## Xcode

Xcode cannot cross-compile by itself, so the host project carries schemes that
run the firmware build for you:

```bash
cmake --preset host-xcode
open build-xcode/exos.xcodeproj
```

Pick the `console-xiao_nrf52840` scheme (same for `blink` and
`hello_service`) and press Run (cmd-R): it builds the firmware, flashes it
over usb and then shows what the board prints in Xcode's console (what you
type there goes to the board). Stop ends the console, the board keeps running.

- cmd-B only builds; errors and warnings show in Xcode as usual. The output is
  in `build-xcode/firmware/xiao_nrf52840/<Debug|Release>/examples/`.
- `console-xiao_nrf52840-flash` builds and flashes, without the console.
- `console` alone is still the Mac build that runs on the virtual board.

There is no debugger for the firmware (that needs a debug probe). An
application's own project gets the same schemes for every `exos_add_app()`
when configured with `-DEXOS_FIRMWARE_BOARDS=xiao_nrf52840`.

## Flash

```bash
cmake --build --preset xiao-nrf52840 --target blink-flash   # flash
cmake --build --preset xiao-nrf52840 --target console-run   # flash, then show the console
```

The board ships with a UF2 bootloader, and the flash tool
(`cmake/tools/uf2_flash.py`) asks a running ExOS firmware to reboot into it:
it opens the board's serial port at 1200 baud and closes it (the "touch" that
Arduino boards use), waits for the bootloader's usb drive and copies the
`.uf2` to it. Nothing to press.

The touch needs a firmware with the usb console that is still alive. For
anything else (the factory firmware, a firmware that hangs or has no usb, the
first flash) double tap the reset button: the drive (`XIAO-SENSE`,
`XIAO-BLE`...) appears, and the same targets, or dragging the `.uf2` to it,
do the rest. With several boards connected pass `-DEXOS_SERIAL_PORT=<device>`
and `-DEXOS_UF2_VOLUME=<path>`.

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

## NFC reader (PN532 module)

The `nfc_reader` example reads NFC cards and tags with a PN532 module (the
usual "PN532 NFC RFID module V3") on the uart, through the driver in
`support/nfc/pn532.h`. Set the module to its serial mode (HSU: both mode
switches off) and wire it:

| PN532 module | XIAO |
|---|---|
| VCC | 3V3 (not 5V: the pads are not 5 V tolerant) |
| GND | GND |
| TXD (the SDA pin) | D7 (RX) |
| RXD (the SCL pin) | D6 (TX) |

```bash
cmake --build --preset xiao-nrf52840 --target nfc_reader-run
```

It prints the type and id of each tag, and the start of its memory for MIFARE
Ultralight / NTAG tags and MIFARE Classic cards with the factory key. The
green LED is on while a tag is in the field; red means the module does not
answer. The two NFC pads of the board are not used: they are the antenna pins
of the nRF52840's own NFC tag peripheral, which ExOS has no driver for.

Configured with `-DNFC_READER_VAS=ON` it also polls as an Apple VAS reader:
an iPhone then answers without Wallet being opened, and the example selects
its Wallet passes application (`support/nfc/pn532_ecp.h`; from public reverse
engineering, not Apple's specification). Cards and tags read the same with
the switch on or off; `-DNFC_READER_VAS=OFF` goes back. The same switch
does it for `nfc_ble` (below), which then tells the app when what is on the
reader is an iPhone with Wallet.

> Tried on a XIAO nRF52840 with a PN532 module V3 (firmware 1.6): tags are
> detected and read. The write calls of the driver have not been tried.

## Bluetooth LE

The board ships with Nordic's SoftDevice S140 v7.3.0 (its Bluetooth LE stack)
in flash, below the firmware. A firmware built with `EXOS_NRF52_SOFTDEVICE`
enables it at startup:

```bash
cmake --preset xiao-nrf52840-ble
cmake --build --preset xiao-nrf52840-ble --target nfc_ble-run
```

- `support/bluetooth/ble/peripheral.h` is the interface for applications: a
  peripheral with one GATT service (read / write / notify characteristics),
  one connection, no pairing. `support/nrf52/ble_softdevice.c` implements it.
- `support/nrf52/softdevice.h` explains what the SoftDevice changes for the
  rest of the firmware: it owns interrupt priorities 0, 1 and 4, the radio,
  TIMER0, RTC0 and the clock / power registers, and the first 16 KB of RAM
  (`-DEXOS_NRF52_SOFTDEVICE_RAM=0x....`; the driver says if it needs more).
- Nordic's API headers are in `support/nrf52/softdevice/s140_7.3.0`, under
  Nordic's licence (use with Nordic chips only). The SoftDevice itself is not
  in this repository: it is what the board already has. Check the version in
  `INFO_UF2.TXT` on the bootloader drive.

The `nfc_ble` example is the NFC reader above with the tag on the reader
published in a characteristic; `examples/nfc_ble/ios/ExOSNFC.swiftpm` is an
app for iPad / iPhone that shows it (open the folder with Xcode, choose your
team under Signing, and run it on a device: the simulator has no Bluetooth).

> Tried on a XIAO nRF52840 with an iPad: the app connects and shows the tags
> as they are read, with the usb console and the PN532 working alongside.
> Writes from the central have not been tried (the example has no writable
> characteristic).

In a Debug build a kernel panic (failed assert, unhandled fault or interrupt)
turns the red LED on and stops; a Release build resets.

## Not there yet

- USB: no suspend / low power handling, no isochronous endpoints.
- Bluetooth / 802.15.4 radio, and the Sense variant's IMU and microphone.
- Low power: the kernel tick is SysTick and the idle thread does not sleep.
- FPU: the firmware is built soft-float (the context switch does not save the
  FPU registers).
- Other peripherals (SPI, I2C, ADC, PWM, timers): no `support/nrf52` drivers yet.
