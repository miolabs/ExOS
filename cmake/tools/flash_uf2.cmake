# Copy a .uf2 to the drive of a board that is in its UF2 bootloader.
#
#   cmake -DUF2=<file.uf2> [-DUF2_VOLUME=<mount point>] -P flash_uf2.cmake
#
# Without UF2_VOLUME the mounted volumes are searched for the INFO_UF2.TXT file
# every UF2 bootloader exposes.

if(NOT UF2 OR NOT EXISTS "${UF2}")
	message(FATAL_ERROR "UF2 file not found: '${UF2}'")
endif()

if(NOT UF2_VOLUME)
	file(GLOB _infos
		"/Volumes/*/INFO_UF2.TXT"
		"/media/$ENV{USER}/*/INFO_UF2.TXT"
		"/run/media/$ENV{USER}/*/INFO_UF2.TXT")
	list(LENGTH _infos _count)
	if(_count EQUAL 0)
		message(FATAL_ERROR
			"No UF2 bootloader drive found. Put the board in bootloader mode "
			"(double tap its reset button; a usb drive appears) and retry.")
	elseif(_count GREATER 1)
		message(FATAL_ERROR
			"Several UF2 drives found (${_infos}); choose one with -DEXOS_UF2_VOLUME=<mount point>")
	endif()
	get_filename_component(UF2_VOLUME "${_infos}" DIRECTORY)
endif()

message(STATUS "Copying ${UF2} to ${UF2_VOLUME}")
execute_process(
	COMMAND ${CMAKE_COMMAND} -E copy "${UF2}" "${UF2_VOLUME}/"
	RESULT_VARIABLE _result
	ERROR_VARIABLE _error)

# The bootloader resets into the new firmware as soon as the last block is
# written, which can make the copy report an error for a drive that is gone.
if(NOT _result EQUAL 0)
	if(EXISTS "${UF2_VOLUME}/INFO_UF2.TXT")
		message(FATAL_ERROR "Copy failed: ${_error}")
	endif()
	message(STATUS "The drive went away during the copy; the board has most likely restarted")
endif()
