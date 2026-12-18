cmake_minimum_required(VERSION 3.16)
project(lemonade-tycoon-native CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
pkg_check_modules(SDL2TTF REQUIRED SDL2_ttf)
find_package(PNG REQUIRED)
find_package(ZLIB REQUIRED)

add_executable(lemonade-tycoon-native src/main.cpp)
target_include_directories(lemonade-tycoon-native PRIVATE src ${SDL2_INCLUDE_DIRS} ${SDL2TTF_INCLUDE_DIRS} ${PNG_INCLUDE_DIRS})
target_link_libraries(lemonade-tycoon-native PRIVATE ${SDL2_LIBRARIES} ${SDL2TTF_LIBRARIES} PNG::PNG ZLIB::ZLIB m)
target_compile_options(lemonade-tycoon-native PRIVATE -Wall -Wextra -O2)

# Make the assets visible next to the binary in the build dir.
add_custom_command(TARGET lemonade-tycoon-native POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E create_symlink ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:lemonade-tycoon-native>/assets)
