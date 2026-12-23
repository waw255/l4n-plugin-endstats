cmake_minimum_required(VERSION 3.20)
project(EndStats VERSION 0.4.0 LANGUAGES CXX)
enable_testing()
set(RELEASE_DIR "${CMAKE_SOURCE_DIR}/Release")
add_subdirectory(client)
add_subdirectory(server)

add_custom_target(archives
  COMMAND "${CMAKE_COMMAND}" -E tar cf "../EndStats-${PROJECT_VERSION}-client.zip" --format=zip -- bin/neko/plugins/l4n_endstats.dll bin/neko/plugins/plugin_EndStats.ini Detours-LICENSE.txt EndStats/README.md EndStats/docs/controls.png EndStats/docs/ranking.png EndStats/docs/ABI.md EndStats/docs/VALIDATION.md
  WORKING_DIRECTORY "${RELEASE_DIR}/client"
  DEPENDS package_client VERBATIM)
if(TARGET package_server)
  add_custom_target(archive_server
    COMMAND "${CMAKE_COMMAND}" -E tar cf "../EndStats-${PROJECT_VERSION}-server.zip" --format=zip -- left4dead2/addons/sourcemod/plugins/endstats.smx
    WORKING_DIRECTORY "${RELEASE_DIR}/server"
    DEPENDS package_server VERBATIM)
  add_dependencies(archives archive_server)
endif()
