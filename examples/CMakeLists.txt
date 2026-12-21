# Bundled ExOS host examples. Built only when ExOS is the top-level project.
#
# Each is an ordinary executable that runs the whole OS on the virtual board.
#   ./blink           two threads blinking LEDs (POSIX pthreads)
#   ./hello_service   a background service registered at kernel init

exos_add_app(blink         SOURCES blink/main.c)
exos_add_app(hello_service SOURCES hello_service/main.c hello_service/service.c)

# Firmware only: never returns (a host process has its console already).
#   console         prints a counter and echoes its input, to try a board's console
#   nfc_reader      reads NFC cards and tags with a PN532 module on the uart
set(NFC_READER_SOURCES nfc_reader/main.c
	${EXOS_K}/support/nfc/pn532.c ${EXOS_K}/support/nfc/pn532_ecp.c)
if(CMAKE_CROSSCOMPILING)
	exos_add_app(console SOURCES console/main.c)
	exos_add_app(nfc_reader SOURCES ${NFC_READER_SOURCES})
	# also poll as an Apple VAS reader (iPhone Wallet passes), see nfc_reader/main.c
	option(NFC_READER_VAS "nfc_reader, nfc_ble: poll as an Apple VAS reader too" OFF)
	if(NFC_READER_VAS)
		target_compile_definitions(nfc_reader PRIVATE NFC_READER_VAS)
	endif()
	#   nfc_ble         the same reader, published over Bluetooth LE (see nfc_ble/ios)
	if(EXOS_BOARD_HAS_BLE)
		exos_add_app(nfc_ble SOURCES nfc_ble/main.c
			${EXOS_K}/support/nfc/pn532.c ${EXOS_K}/support/nfc/pn532_ecp.c)
		if(NFC_READER_VAS)
			target_compile_definitions(nfc_ble PRIVATE NFC_READER_VAS)
		endif()
	endif()
else()
	# no host executable, only the <name>-<board> firmware targets
	exos_add_firmware_targets(console SOURCES console/main.c)
	exos_add_firmware_targets(nfc_reader SOURCES ${NFC_READER_SOURCES})
endif()
