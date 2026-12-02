cmake_minimum_required(VERSION 3.20)

project(r!pCORD
    VERSION 1.0.0
    DESCRIPTION "Thread execution redirection for Windows x64"
    LANGUAGES CXX
)

if(NOT WIN32)
    message(FATAL_ERROR "Ripcord targets Windows. Configure from a Windows toolchain (MSVC or MinGW).")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Ripcord is x64 only; a 32-bit toolchain cannot redirect a 64-bit thread.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(ripcord
    src/ripcord.cpp
    src/app/ripcord_cli.cpp
    src/core/conductor.cpp
    src/core/custody.cpp
    src/core/registry.cpp
    src/memory/arena.cpp
    src/memory/stack_slice.cpp
    src/payload/forge.cpp
)

target_include_directories(ripcord
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(ripcord
    PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
)

include(cmake/CompilerWarnings.cmake)
ripcord_enable_warnings(ripcord)

set_target_properties(ripcord PROPERTIES
    OUTPUT_NAME "ripcord"
)
