# Seeed Studio XIAO nRF52840 (and the Sense / Plus variants)
#
#   cmake --preset xiao-nrf52840 && cmake --build --preset xiao-nrf52840

include(${EXOS_K}/kernel/machine/nrf52/machine.cmake)

list(APPEND EXOS_BOARD_SRCS
	${CMAKE_CURRENT_LIST_DIR}/board.c)

# stdout: a CDC-ACM serial port on the usb connector. For the uart on the
# D6 (TX) / D7 (RX) pads configure with -DEXOS_STDOUT=/dev/uart0/115200
set(EXOS_BOARD_STDOUT "/dev/usbcdc0")

if(EXOS_STDOUT)
	set(_xiao_stdout "${EXOS_STDOUT}")
else()
	set(_xiao_stdout "${EXOS_BOARD_STDOUT}")
endif()
if(_xiao_stdout MATCHES "^/dev/usbcdc")
	# starts the usb device with a single serial port function
	list(APPEND EXOS_BOARD_SRCS
		${CMAKE_CURRENT_LIST_DIR}/usb_console.c)
endif()

# usb device identity. NOTE: 0x1209:0x0001 is the pid.codes test id, good for
# development only; a product needs ids of its own
set(EXOS_USB_VENDORID "0x1209" CACHE STRING "usb vendor id of the firmware")
set(EXOS_USB_PRODUCTID "0x0001" CACHE STRING "usb product id of the firmware")
list(APPEND EXOS_BOARD_DEFS
	USB_USER_DEVICE_VENDORID=${EXOS_USB_VENDORID}
	USB_USER_DEVICE_PRODUCTID=${EXOS_USB_PRODUCTID}
	USB_USER_DEVICE_VERSION=0x0100
	USB_USER_DEVICE_MANUFACTURER="ExOS"
	USB_USER_DEVICE_PRODUCT="XIAO nRF52840"
	# device class "miscellaneous / interface association": functions made of
	# several interfaces (CDC) are described by an IAD
	USB_USER_DEVICE_CLASS=0xEF
	USB_USER_DEVICE_SUBCLASS=2
	USB_USER_DEVICE_PROTOCOL=1)

# The application starts after the SoftDevice the board ships with (see
# xiao_nrf52840.ld). Use 0 for a firmware flashed with a debug probe that
# replaces the bootloader.
set(EXOS_FLASH_START "0x27000" CACHE STRING
	"Flash address of the firmware (0x27000 = behind the factory UF2 bootloader)")

set(EXOS_BOARD_LINKER_SCRIPT ${CMAKE_CURRENT_LIST_DIR}/xiao_nrf52840.ld)
list(APPEND EXOS_BOARD_LINK_OPTIONS
	LINKER:--defsym=__FLASH_START__=${EXOS_FLASH_START})

# Bluetooth: Nordic's SoftDevice S140 v7.3.0, which the board ships with (next
# to the bootloader). The firmware enables it at startup, see
# support/nrf52/softdevice.h for what that means for the rest of the code.
option(EXOS_NRF52_SOFTDEVICE "Enable Nordic's SoftDevice (Bluetooth LE) in the firmware" OFF)
if(EXOS_NRF52_SOFTDEVICE)
	if(EXOS_FLASH_START STREQUAL "0")
		message(FATAL_ERROR "EXOS_NRF52_SOFTDEVICE needs the SoftDevice in flash: do not set EXOS_FLASH_START=0")
	endif()
	# RAM the SoftDevice takes, which depends on its configuration (links,
	# attribute table...): the ble driver says how much it needs if this is
	# not enough
	set(EXOS_NRF52_SOFTDEVICE_RAM "0x4000" CACHE STRING
		"RAM left to the SoftDevice, from 0x20000000")
	math(EXPR _ram_start "0x20000000 + ${EXOS_NRF52_SOFTDEVICE_RAM}" OUTPUT_FORMAT HEXADECIMAL)
	list(APPEND EXOS_BOARD_SRCS
		${EXOS_K}/support/nrf52/softdevice.c
		${EXOS_K}/support/nrf52/ble_softdevice.c)
	# for the build of the applications (examples that need bluetooth)
	set(EXOS_BOARD_HAS_BLE ON)
	list(APPEND EXOS_BOARD_DEFS
		EXOS_NRF52_SOFTDEVICE
		EXOS_NRF52_SOFTDEVICE_RAM_START=${_ram_start})
	# NOTE: the first one has our "nrf.h", which Nordic's headers include
	list(APPEND EXOS_BOARD_INCLUDE_DIRS
		${EXOS_K}/support/nrf52/softdevice
		${EXOS_K}/support/nrf52/softdevice/s140_7.3.0/include
		${EXOS_K}/support/nrf52/softdevice/s140_7.3.0/include/nrf52)
	# NOTE: the SoftDevice's interrupt handlers run on our system stack
	list(APPEND EXOS_BOARD_LINK_OPTIONS
		LINKER:--defsym=__RAM_START__=${_ram_start}
		LINKER:--defsym=__STACKSIZE__=4096)
endif()

# UF2 family of the Adafruit nRF52840 bootloader
if(NOT EXOS_FLASH_START STREQUAL "0")
	set(EXOS_BOARD_UF2_FAMILY 0xADA52840)
	set(EXOS_BOARD_UF2_BASE ${EXOS_FLASH_START})
endif()
