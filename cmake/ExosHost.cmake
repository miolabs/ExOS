# ExosHost.cmake -- build ExOS as a host "virtual board" library.
#
# Including this file (it is pulled in by the repo-root CMakeLists.txt) defines:
#
#   exos::host            STATIC lib: the kernel + POSIX layer + host machine
#                         glue. Link this to run ExOS as an ordinary process.
#   exos::virtual_board   STATIC lib: the default virtual board (console on
#                         stdout, no-op LEDs). Optional -- supply your own board
#                         instead by not linking it.
#   exos_add_app(<name> <sources...>)
#                         Convenience: builds an executable whose main() becomes
#                         the kernel's initial thread and links it against the
#                         virtual board. Write a normal int main(); it just runs.
#                         With EXOS_FIRMWARE_BOARDS set it also adds targets
#                         that build and flash the same app as firmware (see
#                         "firmware from the host project" below).
#
# Two-tier include strategy (the crux of the host port):
#   * Portable kernel/POSIX TUs compile WITH exos's freestanding libc
#     (exos/include) so bool == int and they use exos's own string/stdio/etc.
#   * The host machine glue compiles WITHOUT exos/include, against the system
#     headers, so it gets a real ucontext and LP64-correct stdint, reaching the
#     kernel only through exos/kernel/*.h.
# Both tiers agree on the shared struct ABI (thread_t, io_entry_t, ...), which
# use only plain int/long/pointer types.

# EXOS_SDK_ROOT, EXOS_K and the portable source list (shared with the firmware
# build, see ExosTarget.cmake).
include(${CMAKE_CURRENT_LIST_DIR}/ExosSources.cmake)

# Flags shared by every ExOS TU and re-exported to apps (see INTERFACE below).
#  -fms-extensions : exos uses anonymous struct members (node_t;).
#  -fno-builtin    : exos ships its own libc; clang must not assume builtin
#                    semantics for malloc/memcpy/printf/... (matches ARM build).
set(EXOS_HOST_CFLAGS
	-fms-extensions
	-fno-builtin
	-Wno-deprecated-declarations
	-Wno-pointer-to-int-cast
	-Wno-int-to-pointer-cast
	-Wno-pointer-sign)
# clang-only silencers; gcc (Linux CI) rejects unknown -Wno- options once any
# other diagnostic fires, so keep them out of its command line.
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
	list(APPEND EXOS_HOST_CFLAGS
		-Wno-macro-redefined
		-Wno-microsoft-anon-tag
		-Wno-incompatible-library-redeclaration
		# Xcode's default warning set; the kernel stores sizes in unsigned on
		# purpose (it is a 32-bit OS), the host is just wider.
		-Wno-shorten-64-to-32)
endif()

# Defines for the in-library build (not needed by app code):
#  STDOUT_STREAM    : the device the POSIX stdio layer opens for stdout.
#  EXOS_OLD_TICK_API: selects the __kernel_tick entry the host idle loop pumps.
#  EXOS_NO_NET      : the host port builds without the network stack.
#  EXOS_APP_MAIN    : startup.c calls this instead of main() (the process owns
#                     the real main; the app's main is renamed to match -- see
#                     exos_add_app below).
set(EXOS_HOST_DEFS
	STDOUT_STREAM="/dev/console"
	EXOS_OLD_TICK_API
	EXOS_NO_NET
	EXOS_APP_MAIN=exos_app_main)

# --- portable kernel + POSIX (tier A) -------------------------------------

add_library(exos_host_portable OBJECT ${EXOS_PORTABLE_SRCS})
target_include_directories(exos_host_portable PRIVATE
	${EXOS_K}/include ${EXOS_K} ${EXOS_K}/support)
target_compile_definitions(exos_host_portable PRIVATE ${EXOS_HOST_DEFS})
target_compile_options(exos_host_portable PRIVATE ${EXOS_HOST_CFLAGS})

# --- host machine glue (tier B: system headers) ---------------------------

set(EXOS_MACHINE_SRCS
	${EXOS_K}/kernel/machine/host/machine_host.c
	${EXOS_K}/kernel/machine/host/host_start.c)

add_library(exos_host_machine OBJECT ${EXOS_MACHINE_SRCS})
target_include_directories(exos_host_machine PRIVATE ${EXOS_K})   # kernel headers only
target_compile_definitions(exos_host_machine PRIVATE EXOS_OLD_TICK_API)
target_compile_options(exos_host_machine PRIVATE ${EXOS_HOST_CFLAGS})

# --- default virtual board (tier A) ---------------------------------------

add_library(exos_virtual_board_obj OBJECT ${EXOS_K}/bsp/host_virtual/board_virtual.c)
target_include_directories(exos_virtual_board_obj PRIVATE
	${EXOS_K}/include ${EXOS_K} ${EXOS_K}/support ${EXOS_K}/bsp/host_virtual)
target_compile_definitions(exos_virtual_board_obj PRIVATE EXOS_OLD_TICK_API EXOS_NO_NET)
target_compile_options(exos_virtual_board_obj PRIVATE ${EXOS_HOST_CFLAGS})

# The object libraries are implementation detail: keep them out of the Xcode
# scheme list so an app project only shows its own executables.
set_target_properties(exos_host_portable exos_host_machine exos_virtual_board_obj
	PROPERTIES XCODE_GENERATE_SCHEME OFF)

# --- consumer-facing aggregate targets ------------------------------------
#
# ExOS is delivered to the application as a set of OBJECT libraries whose object
# files are spliced *directly* into the executable, rather than as a STATIC
# archive. This is deliberate and load-bearing:
#
#  * Drivers/services register themselves passively via EXOS_INITIALIZER, which
#    only deposits a pointer in the __exos_ctors section. Nothing references
#    their object, so an archive link would cull them and they would silently
#    never run. Object-library objects are always included.
#  * startup.c carries __weak no-op defaults (e.g. __services_init) next to the
#    reference site. With an archive, the linker satisfies the reference from
#    that in-object weak def and never pulls the strong override; with direct
#    objects the strong definition wins -- exactly as in a plain object link.
#
# Linking object libraries (even transitively through these INTERFACE targets)
# adds their objects to the final executable, so no -force_load / --whole-archive
# is needed. That also keeps the Xcode and Visual Studio generators working,
# which do not reliably build a STATIC lib assembled purely from $<TARGET_OBJECTS>.

# exos::host -- the OS core (kernel + POSIX + host machine glue). The object
# files are injected into the consumer as INTERFACE sources via $<TARGET_OBJECTS>
# (the reliable way to splice object-library output into a linking target across
# generators and directory boundaries); the include dirs and flags ride along as
# the usual INTERFACE usage requirements.
add_library(exos_host INTERFACE)
add_library(exos::host ALIAS exos_host)
target_sources(exos_host INTERFACE
	$<TARGET_OBJECTS:exos_host_portable>
	$<TARGET_OBJECTS:exos_host_machine>)
# What an application needs to compile against ExOS: exos's libc + kernel
# headers, and the same dialect flags.
target_include_directories(exos_host INTERFACE
	${EXOS_K}/include ${EXOS_K} ${EXOS_K}/support)
target_compile_options(exos_host INTERFACE ${EXOS_HOST_CFLAGS})

# exos::virtual_board -- the default board (console on stdout, no-op LEDs) on
# top of exos::host. Link this to get a runnable OS; supply your own board by
# linking exos::host plus your own board object instead. Its object rides along
# as an INTERFACE source, and it pulls in exos::host transitively.
add_library(exos_virtual_board INTERFACE)
add_library(exos::virtual_board ALIAS exos_virtual_board)
target_sources(exos_virtual_board INTERFACE $<TARGET_OBJECTS:exos_virtual_board_obj>)
target_link_libraries(exos_virtual_board INTERFACE exos_host)
target_include_directories(exos_virtual_board INTERFACE ${EXOS_K}/bsp/host_virtual)

# --- app helper -----------------------------------------------------------

# exos_add_app(<name> [SOURCES] <sources...>)
# Builds an executable that runs on the virtual board. The app's main() is
# renamed to exos_app_main so the kernel (which owns the process main) can call
# it as the initial thread -- so just write a normal main().
function(exos_add_app TARGET)
	cmake_parse_arguments(APP "" "" "SOURCES" ${ARGN})
	if(NOT APP_SOURCES)
		set(APP_SOURCES ${APP_UNPARSED_ARGUMENTS})
	endif()
	add_executable(${TARGET} ${APP_SOURCES})
	target_compile_definitions(${TARGET} PRIVATE main=exos_app_main)
	target_link_libraries(${TARGET} PRIVATE exos::virtual_board)
	exos_add_firmware_targets(${TARGET} SOURCES ${APP_SOURCES})
endfunction()

# --- firmware from the host project ---------------------------------------
#
# An IDE project generated for the host (Xcode in particular) cannot hold a
# cross-compiled target: the Xcode generator only drives Apple's toolchain. So
# the firmware of an application is built by a second, nested CMake build
# (Ninja + cmake/toolchains/arm-none-eabi.cmake) of the same source tree, and
# the host project gets two utility targets per application and board that
# run it:
#
#   <name>-<board>         configure + build the firmware (.elf/.hex/.uf2)
#   <name>-<board>-flash   the same, then flash it (cmake/tools/uf2_flash.py)
#
# In Xcode they show up as schemes; "Build" (cmd-B) runs them. "Run" (cmd-R) on
# the <name>-<board> scheme builds, flashes and then relays the board's console
# to the Xcode console until stopped: the scheme's executable is the flash tool
# (there is nothing of the firmware a Mac could launch or debug).
# The nested build tree is <build dir>/firmware/<board>/<config>.
#
# EXOS_FIRMWARE_BOARDS lists the boards to create targets for (directories of
# exos/bsp with a board.cmake); empty, the default, creates none.

set(EXOS_FIRMWARE_BOARDS "" CACHE STRING
	"Boards to add <app>-<board> / <app>-<board>-flash firmware targets for (e.g. xiao_nrf52840)")

# Full paths: an IDE build does not have the shell's PATH (no /opt/homebrew/bin)
find_program(EXOS_NINJA NAMES ninja ninja-build
	PATHS /opt/homebrew/bin /usr/local/bin
	DOC "Ninja, for the nested firmware builds")

find_program(EXOS_PYTHON NAMES python3
	PATHS /opt/homebrew/bin /usr/local/bin
	DOC "Python 3, to flash firmware from the IDE")

# The executable of the firmware schemes: a small host tool that runs the flash
# tool as a child process (see cmake/tools/spawn_wait.c for why not directly).
# NOTE: one fixed location for every configuration, schemes hold a plain path
if(EXOS_FIRMWARE_BOARDS AND NOT TARGET exos_spawn_wait)
	add_executable(exos_spawn_wait ${EXOS_SDK_ROOT}/cmake/tools/spawn_wait.c)
	set(_tools_dir "${CMAKE_BINARY_DIR}/firmware/tools")
	set_target_properties(exos_spawn_wait PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "${_tools_dir}"
		FOLDER "firmware"
		XCODE_GENERATE_SCHEME OFF)
	foreach(_config IN LISTS CMAKE_CONFIGURATION_TYPES)
		string(TOUPPER "${_config}" _config)
		set_target_properties(exos_spawn_wait PROPERTIES
			RUNTIME_OUTPUT_DIRECTORY_${_config} "${_tools_dir}")
	endforeach()
	set(EXOS_SPAWN_WAIT "${_tools_dir}/exos_spawn_wait" CACHE INTERNAL "")
endif()

# exos_add_firmware_targets(<name> [SOURCES <sources...>])
# Called by exos_add_app(); call it directly for an application that only
# exists as firmware (no host executable). SOURCES are only listed, so that
# the IDE shows them under the target.
function(exos_add_firmware_targets NAME)
	cmake_parse_arguments(FW "" "" "SOURCES" ${ARGN})
	foreach(BOARD IN LISTS EXOS_FIRMWARE_BOARDS)
		if(NOT EXISTS "${EXOS_K}/bsp/${BOARD}/board.cmake")
			message(FATAL_ERROR "EXOS_FIRMWARE_BOARDS: '${BOARD}' has no ${EXOS_K}/bsp/${BOARD}/board.cmake")
		endif()

		# NOTE: one tree per configuration, the nested generator is single-config
		set(_fw_dir "${CMAKE_BINARY_DIR}/firmware/${BOARD}/$<IF:$<BOOL:$<CONFIG>>,$<CONFIG>,Debug>")
		if(EXOS_NINJA)
			set(_fw_generator -G Ninja -DCMAKE_MAKE_PROGRAM=${EXOS_NINJA})
		else()
			set(_fw_generator -G "Unix Makefiles")
		endif()
		set(_fw_configure ${CMAKE_COMMAND}
			-S ${CMAKE_SOURCE_DIR} -B ${_fw_dir} ${_fw_generator}
			-DCMAKE_TOOLCHAIN_FILE=${EXOS_SDK_ROOT}/cmake/toolchains/arm-none-eabi.cmake
			-DEXOS_BOARD=${BOARD}
			-DCMAKE_BUILD_TYPE=$<IF:$<BOOL:$<CONFIG>>,$<CONFIG>,Debug>)

		add_custom_target(${NAME}-${BOARD}
			COMMAND ${_fw_configure}
			COMMAND ${CMAKE_COMMAND} --build ${_fw_dir} --target ${NAME}
			COMMENT "Firmware ${NAME} for ${BOARD}"
			SOURCES ${FW_SOURCES}
			USES_TERMINAL
			VERBATIM)
		add_custom_target(${NAME}-${BOARD}-flash
			COMMAND ${_fw_configure}
			COMMAND ${CMAKE_COMMAND} --build ${_fw_dir} --target ${NAME}-flash
			COMMENT "Flashing ${NAME} to ${BOARD}"
			SOURCES ${FW_SOURCES}
			USES_TERMINAL
			VERBATIM)
		set_target_properties(${NAME}-${BOARD} ${NAME}-${BOARD}-flash PROPERTIES
			FOLDER "firmware/${BOARD}")
		if(EXOS_PYTHON)
			add_dependencies(${NAME}-${BOARD} exos_spawn_wait)
			set_target_properties(${NAME}-${BOARD} PROPERTIES
				XCODE_SCHEME_EXECUTABLE "${EXOS_SPAWN_WAIT}"
				XCODE_SCHEME_ARGUMENTS "${EXOS_PYTHON};${EXOS_SDK_ROOT}/cmake/tools/uf2_flash.py;--find;${CMAKE_BINARY_DIR}/firmware/${BOARD};--name;${NAME};--monitor")
		endif()
	endforeach()
endfunction()
