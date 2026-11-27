# UWP (Windows Store) x64 target for Xbox Series X|S in Dev Mode.
# Used with the Visual Studio 2022 generator and the ClangCL toolset, which is how
# CMake produces a deployable .appx project. Xbox UWP requires x64 and SDK 22621+.
set(CMAKE_SYSTEM_NAME WindowsStore)
set(CMAKE_SYSTEM_VERSION 10.0)
set(CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION 10.0.22621.0 CACHE STRING "" FORCE)
set(CMAKE_VS_WINDOWS_TARGET_PLATFORM_MIN_VERSION 10.0.19041.0 CACHE STRING "" FORCE)
