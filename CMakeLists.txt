cmake_minimum_required(VERSION 3.20)
project(SrcStats VERSION 0.3.0 LANGUAGES CXX)
enable_testing()
set(RELEASE_DIR "${CMAKE_SOURCE_DIR}/Release")
add_subdirectory(client)
add_subdirectory(server)

add_custom_target(archives
  COMMAND "${CMAKE_COMMAND}" -E tar cf "../SrcStats-${PROJECT_VERSION}-client.zip" --format=zip -- bin/neko/plugins/l4n_srcstats.dll bin/neko/plugins/plugin_SrcStats.ini Detours-LICENSE.txt
  WORKING_DIRECTORY "${RELEASE_DIR}/client"
  DEPENDS package_client VERBATIM)
if(TARGET package_server)
  add_custom_target(archive_server
    COMMAND "${CMAKE_COMMAND}" -E tar cf "../SrcStats-${PROJECT_VERSION}-server.zip" --format=zip -- left4dead2/addons/sourcemod/plugins/srcstats.smx
    WORKING_DIRECTORY "${RELEASE_DIR}/server"
    DEPENDS package_server VERBATIM)
  add_dependencies(archives archive_server)
endif()
