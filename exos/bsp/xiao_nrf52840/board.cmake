# Seeed Studio XIAO nRF52840 (and the Sense / Plus variants)
#
#   cmake --preset xiao-nrf52840 && cmake --build --preset xiao-nrf52840

include(${EXOS_K}/kernel/machine/nrf52/machine.cmake)

list(APPEND EXOS_BOARD_SRCS
	${CMAKE_CURRENT_LIST_DIR}/board.c)

# stdout: uart0 on the D6 (TX) / D7 (RX) pads; override with -DEXOS_STDOUT=...
set(EXOS_BOARD_STDOUT "/dev/uart0/115200")

# The application starts after the SoftDevice the board ships with (see
# xiao_nrf52840.ld). Use 0 for a firmware flashed with a debug probe that
# replaces the bootloader.
set(EXOS_FLASH_START "0x27000" CACHE STRING
	"Flash address of the firmware (0x27000 = behind the factory UF2 bootloader)")

set(EXOS_BOARD_LINKER_SCRIPT ${CMAKE_CURRENT_LIST_DIR}/xiao_nrf52840.ld)
list(APPEND EXOS_BOARD_LINK_OPTIONS
	LINKER:--defsym=__FLASH_START__=${EXOS_FLASH_START})

# UF2 family of the Adafruit nRF52840 bootloader
if(NOT EXOS_FLASH_START STREQUAL "0")
	set(EXOS_BOARD_UF2_FAMILY 0xADA52840)
	set(EXOS_BOARD_UF2_BASE ${EXOS_FLASH_START})
endif()
