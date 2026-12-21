# Bundled ExOS host examples. Built only when ExOS is the top-level project.
#
# Each is an ordinary executable that runs the whole OS on the virtual board.
#   ./blink           two threads blinking LEDs (POSIX pthreads)
#   ./hello_service   a background service registered at kernel init

exos_add_app(blink         SOURCES blink/main.c)
exos_add_app(hello_service SOURCES hello_service/main.c hello_service/service.c)

# Firmware only: never returns (a host process has its console already).
#   console         prints a counter and echoes its input, to try a board's console
if(CMAKE_CROSSCOMPILING)
	exos_add_app(console SOURCES console/main.c)
	#   epaper_demo     draws a page on the board's e-paper panel
	if(EXOS_BOARD_HAS_EPAPER)
		exos_add_app(epaper_demo SOURCES epaper_demo/main.c
			${EXOS_K}/support/epaper/ssd1677.c
			${EXOS_K}/modules/gfx/font.c ${EXOS_K}/modules/gfx/mono.c)
	endif()
else()
	# no host executable, only the <name>-<board> firmware targets
	exos_add_firmware_targets(console SOURCES console/main.c)
endif()
