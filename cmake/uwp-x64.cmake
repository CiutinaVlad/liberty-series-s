# UWP (Windows Store) x64 target for Xbox Series X|S in Dev Mode.
# Used with a Visual Studio generator (2022 + ClangCL, or 2026 + MSVC), which is how
# CMake produces a deployable .appx project. Xbox UWP requires x64 and SDK 22621+.
set(CMAKE_SYSTEM_NAME WindowsStore)
set(CMAKE_SYSTEM_VERSION 10.0)
# The target SDK is left to CMake, which picks the newest installed one. Pin it with
# -DCMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION=10.0.xxxxx.0 if needed (22621 or newer).
set(CMAKE_VS_WINDOWS_TARGET_PLATFORM_MIN_VERSION 10.0.19041.0 CACHE STRING "" FORCE)
