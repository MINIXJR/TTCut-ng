# Where development files live (tools/paths.sh), known to CMake: one variable
# per line of "paths.sh --print" (TTCUT_WORK, TTCUT_SAMPLES, ...).
#
# With TTCUT_WORK set, the build directory must lie below it. build is a link
# there (tools/dev-links.sh); "rm -rf build" removes only the link, and the
# next configure would silently create a real directory in the source tree,
# on the disk the link exists to keep free.
execute_process(
  COMMAND bash ${CMAKE_SOURCE_DIR}/tools/paths.sh --print
  OUTPUT_VARIABLE _ttcut_paths RESULT_VARIABLE _ttcut_rc
  OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _ttcut_rc EQUAL 0)
  message(FATAL_ERROR "tools/paths.sh failed (${_ttcut_rc})")
endif()
string(REPLACE "\n" ";" _ttcut_paths "${_ttcut_paths}")
foreach(_line IN LISTS _ttcut_paths)
  if(_line MATCHES "^(TTCUT_[A-Z_]+)=(.*)$")
    set(${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
  endif()
endforeach()
if(EXISTS "${TTCUT_DEV_ENV}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${TTCUT_DEV_ENV}")
endif()

if(TTCUT_WORK)
  get_filename_component(_ttcut_bin "${CMAKE_BINARY_DIR}" REALPATH)
  get_filename_component(_ttcut_work "${TTCUT_WORK}" REALPATH)
  string(FIND "${_ttcut_bin}/" "${_ttcut_work}/" _ttcut_pos)
  if(NOT _ttcut_pos EQUAL 0)
    message(FATAL_ERROR
      "build directory ${_ttcut_bin} is outside TTCUT_WORK (${_ttcut_work}): "
      "remove it and run tools/dev-links.sh")
  endif()
endif()
