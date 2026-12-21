# ExosTarget.cmake -- build ExOS as firmware for a real board.
#
# Used instead of ExosHost.cmake when cross-compiling (see the repo-root
# CMakeLists.txt): configure with the toolchain file of the board's processor
# (cmake/toolchains/arm-none-eabi.cmake, xtensa-esp-elf.cmake) and
# -DEXOS_BOARD=<board>, where <board> is a directory under exos/bsp/ holding a
# board.cmake. Defines:
#
#   exos::target          INTERFACE lib: kernel + POSIX layer + machine layer +
#                         drivers + board support, plus the compile and link
#                         flags (CPU, linker script) an application needs.
#   exos_add_firmware(<name> [SOURCES] <sources...>)
#                         Builds <name>.elf (and .hex/.bin, .uf2 when the board
#                         has a UF2 bootloader). The application's main() is the
#                         kernel's initial thread. With a UF2 bootloader also
#                         adds <name>-flash and <name>-run (flash, then show
#                         the console).
#   exos_add_app(...)     Same thing, so a CMakeLists written for the host
#                         virtual board builds unchanged for a board.
#
# A board.cmake sets (usually by including its MCU's machine.cmake):
#   EXOS_BOARD_CPU_FLAGS      -mcpu=... etc; used to compile and to link
#   EXOS_BOARD_SRCS           machine layer, drivers and board sources
#   EXOS_BOARD_DEFS           compile definitions for the ExOS sources
#   EXOS_BOARD_INCLUDE_DIRS   extra include dirs (exported to the application)
#   EXOS_BOARD_LINKER_SCRIPT  GNU ld script
#   EXOS_BOARD_LINK_DIRS      where the script's INCLUDEs are found
#   EXOS_BOARD_LINK_OPTIONS   extra link options (optional)
#   EXOS_BOARD_UF2_FAMILY, EXOS_BOARD_UF2_BASE
#                             set both to also produce a .uf2 (optional)
#   EXOS_BOARD_LINK_DEPENDS   files that the linker script INCLUDEs (default:
#                             the ARMv7-M sections.ld)
#   EXOS_BOARD_NO_LIBGCC      do not link libgcc (the machine layer has what
#                             is needed of it)
#   EXOS_BOARD_IMAGE          "esp": the firmware is an image for the ROM of
#                             an Espressif chip (EXOS_BOARD_ESP_CHIP), made
#                             and flashed with esptool: <name>.bin, and the
#                             <name>-flash and <name>-run targets

include(${CMAKE_CURRENT_LIST_DIR}/ExosSources.cmake)

set(EXOS_BOARD_DIR "${EXOS_K}/bsp/${EXOS_BOARD}")
if(NOT EXISTS "${EXOS_BOARD_DIR}/board.cmake")
	file(GLOB _boards RELATIVE "${EXOS_K}/bsp" "${EXOS_K}/bsp/*/board.cmake")
	list(TRANSFORM _boards REPLACE "/board.cmake$" "")
	message(FATAL_ERROR
		"EXOS_BOARD='${EXOS_BOARD}' is not a firmware board. Available: ${_boards}")
endif()
include("${EXOS_BOARD_DIR}/board.cmake")

# Same dialect flags as the host build (and the SEGGER projects):
#  -fms-extensions : exos uses anonymous struct members (node_t;).
#  -fno-builtin    : exos ships its own libc.
set(EXOS_TARGET_CFLAGS
	${EXOS_BOARD_CPU_FLAGS}
	-fms-extensions
	-fno-builtin
	-ffunction-sections
	-fdata-sections
	-Wno-deprecated-declarations
	-Wno-pointer-to-int-cast
	-Wno-int-to-pointer-cast
	-Wno-pointer-sign)

# The ExOS sources themselves are built like the SEGGER projects build them:
# unoptimized with DEBUG (asserts, stack fill patterns) for Debug, -O1 for
# anything else. The kernel has hand written context switch and syscall code,
# so it does not follow the application's optimization level.
set(EXOS_TARGET_PRIVATE_CFLAGS
	$<IF:$<CONFIG:Debug>,-O0;-g3,-O1;-g>)

# NOTE: empty means the board's default, so that a board.cmake can tell (and
# a change of its default reaches build trees that are already configured)
set(EXOS_STDOUT "" CACHE STRING
	"Device the POSIX stdio layer opens for stdout (empty: the board's default)")
if(EXOS_STDOUT)
	set(_stdout "${EXOS_STDOUT}")
else()
	set(_stdout "${EXOS_BOARD_STDOUT}")
endif()
message(STATUS "ExOS stdout: ${_stdout}")

#  EXOS_OLD_TICK_API: periodic tick (SysTick) calling __kernel_tick.
#  EXOS_NO_NET      : no network stack in this build.
set(EXOS_TARGET_DEFS
	EXOS_OLD_TICK_API
	EXOS_NO_NET
	STDOUT_STREAM="${_stdout}"
	$<$<CONFIG:Debug>:DEBUG>
	${EXOS_BOARD_DEFS})

set(EXOS_TARGET_INCLUDE_DIRS
	${EXOS_K}/include
	${EXOS_K}
	${EXOS_K}/support
	${EXOS_K}/kernel/driver
	${EXOS_BOARD_DIR}
	${EXOS_BOARD_INCLUDE_DIRS})

# --- portable kernel + POSIX ----------------------------------------------

add_library(exos_target_portable OBJECT ${EXOS_PORTABLE_SRCS})

# --- machine layer, drivers, board support ----------------------------------

add_library(exos_target_board OBJECT ${EXOS_BOARD_SRCS})

foreach(_lib exos_target_portable exos_target_board)
	target_include_directories(${_lib} PRIVATE ${EXOS_TARGET_INCLUDE_DIRS})
	target_compile_definitions(${_lib} PRIVATE ${EXOS_TARGET_DEFS})
	target_compile_options(${_lib} PRIVATE ${EXOS_TARGET_CFLAGS} ${EXOS_TARGET_PRIVATE_CFLAGS})
endforeach()

# --- consumer-facing target -----------------------------------------------
#
# As in the host build, the objects are spliced directly into the executable
# (not archived): EXOS_INITIALIZER nodes and the vector table are referenced by
# nothing, and weak defaults must lose against strong definitions.

add_library(exos_target INTERFACE)
add_library(exos::target ALIAS exos_target)
target_sources(exos_target INTERFACE
	$<TARGET_OBJECTS:exos_target_portable>
	$<TARGET_OBJECTS:exos_target_board>)
target_include_directories(exos_target INTERFACE ${EXOS_TARGET_INCLUDE_DIRS})
target_compile_options(exos_target INTERFACE ${EXOS_TARGET_CFLAGS})
# NOTE: -L has to come before -T, the script INCLUDEs files from those dirs
set(_link_dirs ${EXOS_BOARD_LINK_DIRS})
list(TRANSFORM _link_dirs PREPEND "-L")
target_link_options(exos_target INTERFACE
	${EXOS_BOARD_CPU_FLAGS}
	-nostdlib
	-nostartfiles
	LINKER:--gc-sections
	${_link_dirs}
	-T${EXOS_BOARD_LINKER_SCRIPT}
	${EXOS_BOARD_LINK_OPTIONS})
# compiler support routines (64 bit division, etc.); exos has its own libc
if(NOT EXOS_BOARD_NO_LIBGCC)
	target_link_libraries(exos_target INTERFACE gcc)
endif()
if(NOT EXOS_BOARD_LINK_DEPENDS)
	set(EXOS_BOARD_LINK_DEPENDS ${EXOS_K}/kernel/machine/armv7m/sections.ld)
endif()

# esptool: makes and flashes the image of a board with EXOS_BOARD_IMAGE "esp"
if(EXOS_BOARD_IMAGE STREQUAL "esp")
	find_program(ESPTOOL NAMES esptool esptool.py
		HINTS "$ENV{HOME}/.espressif/exos/venv/bin"
		DOC "Espressif's esptool (pip install esptool)")
	if(NOT ESPTOOL)
		message(WARNING "esptool not found: no flashable image or flash targets "
			"(python3 -m venv ~/.espressif/exos/venv && ~/.espressif/exos/venv/bin/pip install esptool)")
	endif()
endif()

find_package(Python3 COMPONENTS Interpreter QUIET)

# --- firmware helper --------------------------------------------------------

# exos_add_firmware(<name> [SOURCES] <sources...>)
function(exos_add_firmware TARGET)
	cmake_parse_arguments(FW "" "" "SOURCES" ${ARGN})
	if(NOT FW_SOURCES)
		set(FW_SOURCES ${FW_UNPARSED_ARGUMENTS})
	endif()

	add_executable(${TARGET} ${FW_SOURCES})
	set_target_properties(${TARGET} PROPERTIES SUFFIX ".elf")
	target_link_libraries(${TARGET} PRIVATE exos::target)
	target_link_options(${TARGET} PRIVATE
		LINKER:-Map=$<TARGET_FILE_DIR:${TARGET}>/${TARGET}.map)
	set_property(TARGET ${TARGET} APPEND PROPERTY LINK_DEPENDS
		${EXOS_BOARD_LINKER_SCRIPT} ${EXOS_BOARD_LINK_DEPENDS})

	set(_out "$<TARGET_FILE_DIR:${TARGET}>/${TARGET}")
	if(EXOS_BOARD_IMAGE STREQUAL "esp")
		# NOTE: no .hex / .bin with objcopy: code and data are far apart
		add_custom_command(TARGET ${TARGET} POST_BUILD
			COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${TARGET}>
			VERBATIM)
		if(ESPTOOL)
			# the image that the chip's ROM loads from the start of the flash
			add_custom_command(TARGET ${TARGET} POST_BUILD
				COMMAND ${ESPTOOL} --chip ${EXOS_BOARD_ESP_CHIP} elf2image
					--flash-mode dio --flash-freq 80m
					-o ${_out}.bin $<TARGET_FILE:${TARGET}>
				VERBATIM)
			if(Python3_Interpreter_FOUND)
				set(_flash ${Python3_EXECUTABLE} ${EXOS_SDK_ROOT}/cmake/tools/esp_flash.py
					${_out}.bin --esptool=${ESPTOOL} --chip=${EXOS_BOARD_ESP_CHIP})
				if(EXOS_SERIAL_PORT)
					list(APPEND _flash --port=${EXOS_SERIAL_PORT})
				endif()
				add_custom_target(${TARGET}-flash
					COMMAND ${_flash}
					DEPENDS ${TARGET}
					USES_TERMINAL
					VERBATIM)
				add_custom_target(${TARGET}-run
					COMMAND ${_flash} --monitor
					DEPENDS ${TARGET}
					USES_TERMINAL
					VERBATIM)
			endif()
		endif()
		return()
	endif()
	add_custom_command(TARGET ${TARGET} POST_BUILD
		COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${TARGET}> ${_out}.hex
		COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${TARGET}> ${_out}.bin
		COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${TARGET}>
		VERBATIM)

	if(EXOS_BOARD_UF2_FAMILY AND Python3_Interpreter_FOUND)
		add_custom_command(TARGET ${TARGET} POST_BUILD
			COMMAND ${Python3_EXECUTABLE} ${EXOS_SDK_ROOT}/cmake/tools/bin2uf2.py
				--base ${EXOS_BOARD_UF2_BASE} --family ${EXOS_BOARD_UF2_FAMILY}
				${_out}.bin ${_out}.uf2
			VERBATIM)

		# <name>-flash: copy the .uf2 to the board's bootloader drive, asking
		# the running firmware for the bootloader first (see uf2_flash.py)
		# NOTE: no generator expressions for the options: an empty one is still
		# passed to the tool, as an empty argument
		set(_flash ${Python3_EXECUTABLE} ${EXOS_SDK_ROOT}/cmake/tools/uf2_flash.py ${_out}.uf2)
		if(EXOS_UF2_VOLUME)
			list(APPEND _flash --volume=${EXOS_UF2_VOLUME})
		endif()
		if(EXOS_SERIAL_PORT)
			list(APPEND _flash --port=${EXOS_SERIAL_PORT})
		endif()
		add_custom_target(${TARGET}-flash
			COMMAND ${_flash}
			DEPENDS ${TARGET}
			USES_TERMINAL
			VERBATIM)
		# <name>-run: the same, then show the board's console until interrupted
		add_custom_target(${TARGET}-run
			COMMAND ${_flash} --monitor
			DEPENDS ${TARGET}
			USES_TERMINAL
			VERBATIM)
	endif()
endfunction()

# Host-compatible spelling: exos_add_app(<name> [SOURCES] <sources...>)
function(exos_add_app)
	exos_add_firmware(${ARGN})
endfunction()

set(EXOS_UF2_VOLUME "" CACHE PATH
	"Mount point of the UF2 bootloader drive for the <name>-flash targets (auto-detected if empty)")
set(EXOS_SERIAL_PORT "" CACHE FILEPATH
	"Serial port of the board's usb console for the <name>-flash / -run targets (auto-detected if empty)")
