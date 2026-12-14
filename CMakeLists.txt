cmake_minimum_required(VERSION 3.14)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
project(BoatGame C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Disable building examples and games in raylib
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.0.tar.gz
    URL_HASH SHA256=98f049b9ea2a9c40a14e4e543eeea1a7ec3090ebdcd329c4ca2cf98bc9793482
)
FetchContent_MakeAvailable(raylib)

add_executable(BoatGame src/main.cpp src/shaders.h)

if(MSVC)
    target_compile_options(BoatGame PRIVATE /W4)
else()
    target_compile_options(BoatGame PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Link against raylib (mark its headers SYSTEM so third-party warnings don't pollute ours)
target_link_libraries(BoatGame PRIVATE raylib)
get_target_property(RAYLIB_INCLUDE_DIRS raylib INTERFACE_INCLUDE_DIRECTORIES)
if(RAYLIB_INCLUDE_DIRS)
    target_include_directories(BoatGame SYSTEM PRIVATE ${RAYLIB_INCLUDE_DIRS})
endif()

# The model is loaded at runtime, so keep it beside the executable for every
# CMake generator (not just an already-configured local build directory).
add_custom_command(TARGET BoatGame POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/boat.obj
        $<TARGET_FILE_DIR:BoatGame>/boat.obj
)
