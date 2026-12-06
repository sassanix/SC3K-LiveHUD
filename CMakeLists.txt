cmake_minimum_required(VERSION 3.20)
project(SC3K-LiveHUD VERSION 1.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Use static CRT (/MT / /MTd) globally across all MSVC targets so SC3K-LiveHUD.dll
# has zero VC++ redistributable runtime DLL dependencies and links cleanly with unit tests.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(SC3K_BUILD_PLUGIN "Build the 32-bit Windows GZCOM plugin DLL" ON)
option(SC3K_BUILD_TESTS "Build native C++ unit tests" ON)

# Platform-independent core library (tested natively on both Linux and Windows)
add_library(sc3k_live_hud_core STATIC
    src/PluginSettings.cpp
    src/AlertEngine.cpp
    src/HudFormatter.cpp
    src/HudLayout.cpp
    src/Logger.cpp
)
target_include_directories(sc3k_live_hud_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(MSVC)
    target_compile_options(sc3k_live_hud_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(sc3k_live_hud_core PRIVATE -Wall -Wextra)
endif()

# 32-bit Windows GZCOM plugin DLL
# NOTE: Release binaries targeting retail SC3U.exe MUST be compiled with MSVC Win32 (-A Win32)
# to guarantee identical x86 __thiscall and overloaded virtual method table layout with SC3U.exe.
if(SC3K_BUILD_PLUGIN AND WIN32)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
        message(FATAL_ERROR "SC3K-LiveHUD.dll must be built as 32-bit x86 (Win32). Pass -A Win32 with Visual Studio or use an i686 MinGW toolchain.")
    endif()

    if(MINGW)
        message(WARNING "Building SC3K-LiveHUD.dll with MinGW for cross-compile verification only. Use MSVC Win32 (-A Win32) for release binaries targeting SC3U.exe.")
    endif()

    add_library(SC3K-LiveHUD SHARED
        src/Main.cpp
        src/PluginPaths.cpp
        src/CityTelemetryReader.cpp
        src/HudOverlay.cpp
        vendor/sc3k-gzcom-dll/src/gzcom-dll/src/cRZBaseString.cpp
        vendor/sc3k-gzcom-dll/src/gzcom-dll/src/cRZCOMDllDirector.cpp
    )

    set_target_properties(SC3K-LiveHUD PROPERTIES
        PREFIX ""
        OUTPUT_NAME "SC3K-LiveHUD"
    )

    target_include_directories(SC3K-LiveHUD PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/sc3k-gzcom-dll/src/gzcom-dll/include
    )

    target_compile_definitions(SC3K-LiveHUD PRIVATE
        WIN32
        _WINDOWS
        _USRDLL
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _WIN32_WINNT=0x0601
    )

    target_link_libraries(SC3K-LiveHUD PRIVATE
        sc3k_live_hud_core
        ole32
        shell32
        uuid
        user32
    )

    if(MSVC)
        target_compile_options(SC3K-LiveHUD PRIVATE /W3 /permissive- /Zc:__cplusplus)
        target_link_options(SC3K-LiveHUD PRIVATE /SUBSYSTEM:WINDOWS)
    elseif(MINGW)
        if(CMAKE_HOST_UNIX)
            file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/mingw_compat/Windows.h" "#pragma once\n#include <windows.h>\n")
            target_include_directories(SC3K-LiveHUD PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/mingw_compat")
        endif()
        target_compile_options(SC3K-LiveHUD PRIVATE -Wall -Wextra -Wno-unknown-pragmas)
        target_link_options(SC3K-LiveHUD PRIVATE -static-libgcc -static-libstdc++ -Wl,--kill-at)
    endif()
endif()

# Native C++ unit tests
if(SC3K_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    add_executable(sc3k_live_hud_tests
        tests/test_live_hud.cpp
    )
    target_link_libraries(sc3k_live_hud_tests PRIVATE sc3k_live_hud_core)
    if(UNIX)
        find_package(Threads REQUIRED)
        target_link_libraries(sc3k_live_hud_tests PRIVATE Threads::Threads)
    endif()
    add_test(NAME sc3k_live_hud_core_tests COMMAND sc3k_live_hud_tests)
endif()
