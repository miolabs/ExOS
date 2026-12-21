# Machine layer for Espressif ESP32-S3 (Xtensa LX7), included by a board.cmake.
#
# Appends to EXOS_BOARD_CPU_FLAGS / EXOS_BOARD_SRCS / EXOS_BOARD_LINK_DIRS.

# NOTE: call0 ABI (no register windows): the context switch saves the 16
# address registers. -mlongcalls is not needed, the code is one small block.
list(APPEND EXOS_BOARD_CPU_FLAGS
	-mabi=call0)

list(APPEND EXOS_BOARD_SRCS
	${EXOS_K}/kernel/machine/xtensa/kernel_xtensa.c
	${EXOS_K}/kernel/machine/xtensa/libgcc.c
	${EXOS_K}/kernel/machine/esp32s3/machine_esp32s3.c
	${EXOS_K}/support/esp32s3/gpio.c
	${EXOS_K}/support/esp32s3/spi.c
	${EXOS_K}/support/esp32s3/usb_serial_jtag.c
	${EXOS_K}/kernel/driver/comm/comm_uart.c)

# NOTE: the toolchain's libgcc is for the windowed ABI; see xtensa/libgcc.c
set(EXOS_BOARD_NO_LIBGCC ON)

# sections.ld
list(APPEND EXOS_BOARD_LINK_DIRS
	${EXOS_K}/kernel/machine/xtensa)
set(EXOS_BOARD_LINK_DEPENDS
	${EXOS_K}/kernel/machine/xtensa/sections.ld)

# the firmware is an image for the chip's ROM, flashed with esptool
set(EXOS_BOARD_IMAGE "esp")
set(EXOS_BOARD_ESP_CHIP "esp32s3")
