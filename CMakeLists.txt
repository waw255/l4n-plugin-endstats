cmake_minimum_required(VERSION 3.20)
project(l4n_srcstats VERSION 0.2.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Build with MSVC for Windows x86 (-A Win32).")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/utf-8 /W4 /permissive-)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
add_library(srcstats_core STATIC src/core.cpp)
target_include_directories(srcstats_core PUBLIC include)
add_library(detours STATIC third_party/detours/src/detours.cpp third_party/detours/src/disasm.cpp third_party/detours/src/modules.cpp third_party/detours/src/image.cpp third_party/detours/src/creatwth.cpp)
target_include_directories(detours PUBLIC third_party/detours/src)
target_compile_options(detours PRIVATE /W0)
add_library(native_blocks STATIC src/native_blocks.cpp)
target_include_directories(native_blocks PUBLIC src)
add_library(l4n_srcstats SHARED src/plugin.cpp src/game.cpp src/platform.cpp src/exports.def)
target_include_directories(l4n_srcstats PRIVATE include src)
target_link_libraries(l4n_srcstats PRIVATE srcstats_core native_blocks detours bcrypt user32)
target_compile_options(l4n_srcstats PRIVATE /wd4100)
set_target_properties(l4n_srcstats PROPERTIES PREFIX "")
enable_testing()
add_executable(core_tests tests/core_tests.cpp)
target_link_libraries(core_tests PRIVATE srcstats_core)
add_test(NAME core COMMAND core_tests)
add_executable(native_load_test tests/native_load_test.cpp)
target_include_directories(native_load_test PRIVATE include)
target_compile_options(native_load_test PRIVATE /wd4100)
add_test(NAME native_load COMMAND native_load_test $<TARGET_FILE:l4n_srcstats>)
add_executable(native_eight_tests tests/native_eight_tests.cpp src/platform.cpp)
target_include_directories(native_eight_tests PRIVATE src)
target_compile_definitions(native_eight_tests PRIVATE SRCSTATS_NATIVE_TESTING)
target_link_libraries(native_eight_tests PRIVATE srcstats_core native_blocks detours bcrypt user32)
add_test(NAME native_eight COMMAND native_eight_tests)
add_custom_target(package ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/Release/bin/neko/plugins"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:l4n_srcstats>" "${CMAKE_SOURCE_DIR}/Release/bin/neko/plugins/l4n_srcstats.dll"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/README.md" "${CMAKE_SOURCE_DIR}/Release/README.md"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/detours/LICENSE.md" "${CMAKE_SOURCE_DIR}/Release/Detours-LICENSE.txt"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_SOURCE_DIR}/Release/validation"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:core_tests>" "$<TARGET_FILE:native_load_test>" "$<TARGET_FILE:native_eight_tests>" "${CMAKE_SOURCE_DIR}/tools/test-release.ps1" "${CMAKE_SOURCE_DIR}/Release/validation"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/docs/VALIDATION.md" "${CMAKE_SOURCE_DIR}/Release/VALIDATION.md"
  DEPENDS l4n_srcstats core_tests native_load_test native_eight_tests)
