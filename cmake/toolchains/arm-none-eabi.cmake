# Toolchain file: GNU Arm Embedded (arm-none-eabi-gcc), bare metal.
#
#   cmake -S . -B build-fw -G Ninja \
#       -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/arm-none-eabi.cmake \
#       -DEXOS_BOARD=<board>
#
# The compiler is searched for in ARM_TOOLCHAIN_DIR (cache or environment
# variable; the directory holding arm-none-eabi-gcc, or its parent), then in
# PATH, then in the usual install locations. CPU and float ABI flags are not
# set here: they belong to the board (see exos/bsp/<board>/board.cmake).

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

if(NOT ARM_TOOLCHAIN_DIR AND DEFINED ENV{ARM_TOOLCHAIN_DIR})
	set(ARM_TOOLCHAIN_DIR "$ENV{ARM_TOOLCHAIN_DIR}")
endif()

# Arm's macOS installer / the gcc-arm-embedded Homebrew cask
file(GLOB _arm_gnu_dirs "/Applications/ArmGNUToolchain/*/arm-none-eabi/bin")
list(SORT _arm_gnu_dirs COMPARE NATURAL ORDER DESCENDING)

find_program(ARM_NONE_EABI_GCC arm-none-eabi-gcc
	HINTS "${ARM_TOOLCHAIN_DIR}" "${ARM_TOOLCHAIN_DIR}/bin"
	PATHS ${_arm_gnu_dirs} /opt/homebrew/bin /usr/local/bin)
if(NOT ARM_NONE_EABI_GCC)
	message(FATAL_ERROR
		"arm-none-eabi-gcc not found. Install the Arm GNU Toolchain, e.g.\n"
		"    brew install --cask gcc-arm-embedded      (macOS)\n"
		"    sudo apt-get install gcc-arm-none-eabi    (Debian/Ubuntu)\n"
		"or point ARM_TOOLCHAIN_DIR at the directory that contains it.")
endif()
get_filename_component(_arm_bin "${ARM_NONE_EABI_GCC}" DIRECTORY)

set(CMAKE_C_COMPILER "${ARM_NONE_EABI_GCC}")
set(CMAKE_ASM_COMPILER "${ARM_NONE_EABI_GCC}")
set(CMAKE_AR "${_arm_bin}/arm-none-eabi-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB "${_arm_bin}/arm-none-eabi-ranlib" CACHE FILEPATH "")
set(CMAKE_OBJCOPY "${_arm_bin}/arm-none-eabi-objcopy" CACHE FILEPATH "")
set(CMAKE_OBJDUMP "${_arm_bin}/arm-none-eabi-objdump" CACHE FILEPATH "")
set(CMAKE_SIZE "${_arm_bin}/arm-none-eabi-size" CACHE FILEPATH "")

# A bare-metal executable cannot be linked without the board's linker script,
# so compiler checks only build a static library.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ARM_TOOLCHAIN_DIR)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
