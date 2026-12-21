# Toolchain file: Espressif's GNU toolchain for Xtensa (xtensa-esp-elf), bare
# metal. For the ESP32-S3 (the compiler driver is xtensa-esp32s3-elf-gcc).
#
#   cmake -S . -B build-fw -G Ninja \
#       -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/xtensa-esp-elf.cmake \
#       -DEXOS_BOARD=<board>
#
# The compiler is searched for in XTENSA_TOOLCHAIN_DIR (cache or environment
# variable; the directory holding xtensa-esp32s3-elf-gcc, or its parent), then
# in PATH, then where Espressif's installer and this project's README put it.
# It comes from https://github.com/espressif/crosstool-NG/releases

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR xtensa)

if(NOT XTENSA_TOOLCHAIN_DIR AND DEFINED ENV{XTENSA_TOOLCHAIN_DIR})
	set(XTENSA_TOOLCHAIN_DIR "$ENV{XTENSA_TOOLCHAIN_DIR}")
endif()

file(GLOB _xtensa_dirs
	"$ENV{HOME}/.espressif/exos/tools/xtensa-esp-elf/bin"
	"$ENV{HOME}/.espressif/tools/xtensa-esp-elf/*/xtensa-esp-elf/bin")
list(SORT _xtensa_dirs COMPARE NATURAL ORDER DESCENDING)

find_program(XTENSA_ESP32S3_GCC xtensa-esp32s3-elf-gcc
	HINTS "${XTENSA_TOOLCHAIN_DIR}" "${XTENSA_TOOLCHAIN_DIR}/bin"
	PATHS ${_xtensa_dirs})
if(NOT XTENSA_ESP32S3_GCC)
	message(FATAL_ERROR
		"xtensa-esp32s3-elf-gcc not found. Get xtensa-esp-elf for your machine from\n"
		"    https://github.com/espressif/crosstool-NG/releases\n"
		"unpack it in ~/.espressif/exos/tools, or point XTENSA_TOOLCHAIN_DIR at the\n"
		"directory that contains the compiler.")
endif()
get_filename_component(_xtensa_bin "${XTENSA_ESP32S3_GCC}" DIRECTORY)

set(CMAKE_C_COMPILER "${XTENSA_ESP32S3_GCC}")
set(CMAKE_ASM_COMPILER "${XTENSA_ESP32S3_GCC}")
set(CMAKE_AR "${_xtensa_bin}/xtensa-esp32s3-elf-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB "${_xtensa_bin}/xtensa-esp32s3-elf-ranlib" CACHE FILEPATH "")
set(CMAKE_OBJCOPY "${_xtensa_bin}/xtensa-esp32s3-elf-objcopy" CACHE FILEPATH "")
set(CMAKE_OBJDUMP "${_xtensa_bin}/xtensa-esp32s3-elf-objdump" CACHE FILEPATH "")
set(CMAKE_SIZE "${_xtensa_bin}/xtensa-esp32s3-elf-size" CACHE FILEPATH "")

# no libc and no startup files to link a test program with
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
