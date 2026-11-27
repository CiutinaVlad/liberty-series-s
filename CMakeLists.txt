cmake_minimum_required(VERSION 3.29)
project(LibertySeriesS LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Milestone 4a: blank D3D12 UWP app that clears the screen. No game code.
# Milestone 4b: flip this on to link the recompiled game library from upstream.
option(LSS_BUILD_GAME "Link the LibertyRecomp game library (needs your dump in private/)" OFF)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    message(FATAL_ERROR "Configure with the 'uwp-x64' preset (CMAKE_SYSTEM_NAME=WindowsStore).")
endif()

if(CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION VERSION_LESS 10.0.22621.0)
    message(FATAL_ERROR "Windows SDK 10.0.22621 or newer is required for Xbox UWP "
                        "(selected: ${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}).")
endif()

add_subdirectory(platform/uwp)

if(LSS_BUILD_GAME)
    message(FATAL_ERROR "LSS_BUILD_GAME is not wired up yet: see docs/PLAN.md milestone 4b.")
endif()
