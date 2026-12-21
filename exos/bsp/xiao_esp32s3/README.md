# Seeed Studio XIAO ESP32-S3

ExOS on the ESP32-S3 (Xtensa LX7): the XIAO ESP32-S3, and boards built on its
module such as the XIAO ePaper Display Board EE04 (XIAO ESP32-S3 Plus).

What there is: the kernel (threads, timers, the POSIX layer), a console on the
usb connector, gpio, the user led and an spi master (polled). Not yet: uart,
i2c, the second core, wifi and bluetooth, the external PSRAM, and running
from the flash.

## How it runs

- The firmware runs **from RAM**. The chip's ROM loads it from the start of
  the flash (where Espressif's second stage bootloader would be, which is not
  used) and jumps to it. A firmware can be about 190KB of code and 190KB of
  data, heap and stacks; see `xiao_esp32s3.ld`.
- One core. The clocks are left as the ROM sets them.
- The code is compiled for the **call0** ABI (no register windows), see
  `kernel/machine/xtensa/kernel_xtensa.c`. Espressif's libgcc and its ROM
  functions are for the windowed ABI and cannot be called;
  `kernel/machine/xtensa/libgcc.c` has the 64 bit integer division that ExOS
  needs. There is no software floating point: `float` uses the FPU of the
  chip, `double` arithmetic does not link.
- The console is the serial port of the chip's own usb device (USB
  Serial/JTAG): it is there without a usb stack, and it is the port that
  flashes the chip. ExOS calls it `/dev/uart0`.

## Tools

- Espressif's compiler, `xtensa-esp-elf`, from
  <https://github.com/espressif/crosstool-NG/releases>, unpacked in
  `~/.espressif/exos/tools` (or anywhere, with `XTENSA_TOOLCHAIN_DIR` set to
  its `bin` directory).
- `esptool`, to make the image and to flash it:

  ```
  python3 -m venv ~/.espressif/exos/venv
  ~/.espressif/exos/venv/bin/pip install esptool
  ```

## Build, flash, console

```
cmake --preset xiao-esp32s3
cmake --build --preset xiao-esp32s3
cmake --build --preset xiao-esp32s3 --target console-run
```

`<name>-flash` writes `<name>.bin` to the board and restarts it; `<name>-run`
then shows its console (and sends what is typed) until interrupted. Both
need the port free: stop a running `-run` first.

The first time, and whenever the board does not answer, put the chip in its
ROM loader by hand: hold BOOT, press and release RESET, release BOOT. A chip
that was started that way stays in the loader when it is restarted through
usb, so after flashing it press RESET once (or run
`esptool --after watchdog-reset chip-id`).

> **This replaces what the board had in its flash** (the firmware it shipped
> with, and its bootloader). Keep a copy first if you want it back:
> `esptool read-flash 0 ALL factory.bin`, restored with
> `esptool write-flash 0 factory.bin`.

## e-paper (XIAO ePaper Display Board EE04)

`epaper_demo` draws a page of text and shapes on a 4.26" monochrome panel of
800 x 480 (SSD1677 controller, `support/epaper/ssd1677.c`) on the board's 24
pin connector, with the jumper on the 24 pin side:

```
cmake --build --preset xiao-esp32s3 --target epaper_demo-run
```

A key on the console draws it again, inverted every other time. The pins of
the connector are in `board.h` (`EE04_EPD_xxx`): SCK 7, MOSI 9, CS 44, DC 10,
RESET 38, BUSY 4.

A fault or a kernel panic is reported on the console (`ExOS: fault, cause
... pc ...`) and the firmware stops there.

> Tried on a XIAO ePaper Display Board EE04 (ESP32-S3 revision v0.2, 16MB
> flash): the `console`, `blink` and `hello_service` examples, built both
> Debug and MinSizeRel.
