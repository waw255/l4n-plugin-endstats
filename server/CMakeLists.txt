find_program(SPCOMP NAMES spcomp64 spcomp DOC "SourceMod SourcePawn compiler")
if(NOT SPCOMP)
  message(STATUS "No spcomp found, building only the client. Set -DSPCOMP=<path> to include the server.")
  return()
endif()
get_filename_component(SCRIPTING_DIR "${SPCOMP}" DIRECTORY)
set(SMX "${CMAKE_CURRENT_BINARY_DIR}/endstats.smx")
set(PLUGIN_DIR "${RELEASE_DIR}/server/left4dead2/addons/sourcemod/plugins")
add_custom_command(OUTPUT "${SMX}"
  COMMAND "${SPCOMP}" "${CMAKE_CURRENT_SOURCE_DIR}/scripting/endstats.sp" "-i${SCRIPTING_DIR}/include" "-o${SMX}"
  DEPENDS scripting/endstats.sp VERBATIM)
add_custom_target(package_server ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory "${PLUGIN_DIR}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SMX}" "${PLUGIN_DIR}/endstats.smx"
  DEPENDS "${SMX}" VERBATIM)
