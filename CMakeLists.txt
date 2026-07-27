cmake_minimum_required(VERSION 3.16)

project(CHIP8 LANGUAGES CXX)

# Pick a build type when the caller didn't (single-config generators only).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL2 REQUIRED)

add_executable(
    chip8

    src/main.cpp
    src/cpu.cpp
    src/renderer.cpp
    src/audio.cpp
    src/emulator.cpp
    src/ConsoleLink.cpp
    src/RemoteConsole.cpp
)

target_include_directories(chip8 PRIVATE include)

target_link_libraries(chip8 PRIVATE SDL2::SDL2 SDL2::SDL2main)

target_compile_options(chip8 PRIVATE -Wall -Wextra -Wpedantic)

# `cmake --build build --target run` builds, then runs from the project root
# so paths like roms/ resolve the way you'd type them in a shell.
add_custom_target(
    run

    COMMAND chip8
    DEPENDS chip8
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    USES_TERMINAL
)
