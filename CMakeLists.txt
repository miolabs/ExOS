# ExOS -- host "virtual board" build, and firmware for the CMake-enabled boards.
#
# This file makes ExOS consumable as a dependency: an application repository
# adds ExOS as a git submodule and does
#
#     add_subdirectory(path/to/exos)
#     exos_add_app(my_app SOURCES src/main.c)
#
# to compile and run the whole OS as an ordinary host process (no hardware).
# See cmake/ExosHost.cmake for the targets it defines (exos::host,
# exos::virtual_board, exos_add_app).
#
# The same exos_add_app() builds firmware when cross-compiling for a board:
#
#     cmake --preset xiao-nrf52840 && cmake --build --preset xiao-nrf52840
#
# i.e. cmake/toolchains/arm-none-eabi.cmake plus -DEXOS_BOARD=<board>; see
# cmake/ExosTarget.cmake. Boards without a board.cmake under exos/bsp/ are
# still built from their SEGGER Embedded Studio .emProject files.

# 3.21+: ExOS is delivered as OBJECT libraries spliced into the executable;
# transitive object propagation through INTERFACE targets is reliable from here.
cmake_minimum_required(VERSION 3.21)
project(exos C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Default to a debuggable build so IDEs (Xcode / VS Code) get symbols.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)
endif()

# group targets in IDE projects (the firmware utility targets, see ExosHost.cmake)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

set(EXOS_BOARD "host" CACHE STRING
	"Board to build for: host (virtual board) or a directory of exos/bsp with a board.cmake")

if(EXOS_BOARD STREQUAL "host")
	if(CMAKE_CROSSCOMPILING)
		message(FATAL_ERROR "Cross-compiling: select the board with -DEXOS_BOARD=<board>")
	endif()
	include(${CMAKE_CURRENT_LIST_DIR}/cmake/ExosHost.cmake)
else()
	if(NOT CMAKE_CROSSCOMPILING)
		message(FATAL_ERROR
			"EXOS_BOARD=${EXOS_BOARD} needs a cross toolchain: configure with "
			"-DCMAKE_TOOLCHAIN_FILE=${CMAKE_CURRENT_LIST_DIR}/cmake/toolchains/arm-none-eabi.cmake "
			"(xtensa-esp-elf.cmake for an ESP32 board), or use a board preset")
	endif()
	include(${CMAKE_CURRENT_LIST_DIR}/cmake/ExosTarget.cmake)
endif()

# Build the bundled examples only when ExOS is the top-level project, so a
# consuming application that add_subdirectory()s us doesn't inherit them.
if(PROJECT_IS_TOP_LEVEL)
	add_subdirectory(examples)
	# the tests run on the host virtual board
	if(EXOS_BOARD STREQUAL "host")
		enable_testing()
		add_subdirectory(test)
	endif()
endif()
