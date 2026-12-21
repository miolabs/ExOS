# Seeed Studio XIAO ESP32-S3 (and the XIAO ePaper Display Board EE04, which
# has the Plus module)
#
#   cmake --preset xiao-esp32s3 && cmake --build --preset xiao-esp32s3

include(${EXOS_K}/kernel/machine/esp32s3/machine.cmake)

list(APPEND EXOS_BOARD_SRCS
	${CMAKE_CURRENT_LIST_DIR}/board.c)

# stdout: the serial port of the chip's own usb device (the usb connector).
# NOTE: uart0 is that port here, and its baudrate means nothing
set(EXOS_BOARD_STDOUT "/dev/uart0/115200")
list(APPEND EXOS_BOARD_DEFS
	UART_BUFFER_SIZE=256)

set(EXOS_BOARD_LINKER_SCRIPT ${CMAKE_CURRENT_LIST_DIR}/xiao_esp32s3.ld)

# the XIAO ePaper Display Board EE04 has a panel connector (examples/epaper_demo)
set(EXOS_BOARD_HAS_EPAPER ON)
