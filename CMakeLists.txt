cmake_minimum_required(VERSION 3.25)
project(lemonade-tycoon-native LANGUAGES CXX)

set(LT_CXX_STANDARD 26 CACHE STRING "C++ dialect: 26 (preview) or 23")
set_property(CACHE LT_CXX_STANDARD PROPERTY STRINGS 26 23)
if(NOT LT_CXX_STANDARD MATCHES "^(23|26)$")
  message(FATAL_ERROR "LT_CXX_STANDARD must be 23 or 26")
endif()
set(CMAKE_CXX_STANDARD "${LT_CXX_STANDARD}")
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(LT_BUILD_GAME "Build the SDL front end" ON)
include(CTest)

find_package(ZLIB REQUIRED)
add_library(lemonade-core STATIC src/game.cpp src/save.cpp src/replay.cpp src/festival.cpp src/festival_policy.cpp)
target_link_libraries(lemonade-core PRIVATE ZLIB::ZLIB)
target_include_directories(lemonade-core PUBLIC src)
target_compile_options(lemonade-core PRIVATE -Wall -Wextra)

if(LT_BUILD_GAME)
  find_package(SDL3 3.4 CONFIG REQUIRED)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(JSONCPP REQUIRED IMPORTED_TARGET jsoncpp)
  find_package(PNG REQUIRED)

  add_executable(lemonade-tycoon-native src/main.cpp src/mcp_game.cpp src/mcp_festival.cpp src/mcp_transport.cpp)
  target_link_libraries(lemonade-tycoon-native PRIVATE lemonade-core SDL3::SDL3 PNG::PNG PkgConfig::JSONCPP)
  target_compile_options(lemonade-tycoon-native PRIVATE -Wall -Wextra)
  add_custom_command(TARGET lemonade-tycoon-native POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E create_symlink "${CMAKE_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:lemonade-tycoon-native>/assets"
    VERBATIM)
endif()

add_executable(festival-sim tools/festival_sim.cpp)
target_link_libraries(festival-sim PRIVATE lemonade-core)
target_compile_options(festival-sim PRIVATE -Wall -Wextra)

if(BUILD_TESTING)
  add_executable(lemonade-tests tests/core_tests.cpp)
  target_link_libraries(lemonade-tests PRIVATE lemonade-core ZLIB::ZLIB)
  target_compile_options(lemonade-tests PRIVATE -Wall -Wextra)
  set(golden_save "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/cxx17-campaign-v1.sav")
  add_executable(festival-tests tests/festival_tests.cpp)
  target_link_libraries(festival-tests PRIVATE lemonade-core)
  add_test(NAME festival-rules COMMAND festival-tests all)
  # Deterministic balance smoke test: 200 weeks per policy; idle must never clear, nobody goes bankrupt.
  add_test(NAME festival-sim-smoke COMMAND festival-sim --split tuning --seeds 200)
  set_tests_properties(festival-sim-smoke PROPERTIES
    PASS_REGULAR_EXPRESSION "\\| idle \\| 0\\.0 \\("
    FAIL_REGULAR_EXPRESSION "\\| [a-z-]+ \\| [0-9.]+ \\([^)]*\\) \\| [$][0-9.]+ \\| [$][0-9.]+ \\| [$][0-9.]+ \\| [1-9]"
    TIMEOUT 60)
  add_test(NAME gameplay-rules COMMAND lemonade-tests rules)
  add_test(NAME v1-save-codec COMMAND lemonade-tests saves "${golden_save}")
  add_test(NAME replay-codec COMMAND lemonade-tests replay)
  if(LT_BUILD_GAME)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
      add_test(NAME live-mcp-campaign COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/mcp_play.py" "$<TARGET_FILE:lemonade-tycoon-native>"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets")
      set_tests_properties(live-mcp-campaign PROPERTIES TIMEOUT 25)
    else()
      message(STATUS "Python 3 not found: live MCP integration test disabled")
    endif()
    add_test(NAME festival-ui-clean COMMAND "${CMAKE_COMMAND}" -E remove_directory
      "${CMAKE_CURRENT_BINARY_DIR}/festival-ui-test")
    set_tests_properties(festival-ui-clean PROPERTIES FIXTURES_SETUP festival_ui)
    add_test(NAME festival-ui-playtest COMMAND "${CMAKE_COMMAND}" -E env
      SDL_VIDEODRIVER=dummy "LT_DATA_DIR=${CMAKE_CURRENT_BINARY_DIR}/festival-ui-test/saves"
      "$<TARGET_FILE:lemonade-tycoon-native>" --festival-playtest "${CMAKE_CURRENT_BINARY_DIR}/festival-ui-test/shots")
    set_tests_properties(festival-ui-playtest PROPERTIES TIMEOUT 45 FIXTURES_REQUIRED festival_ui)
    add_test(NAME sdl-campaign COMMAND "${CMAKE_COMMAND}"
      "-DGAME=$<TARGET_FILE:lemonade-tycoon-native>"
      "-DASSETS=${CMAKE_CURRENT_SOURCE_DIR}/assets"
      "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/campaign-test"
      "-DGOLDEN_SAVE=${golden_save}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/campaign.cmake")
  endif()
endif()
