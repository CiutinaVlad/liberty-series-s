@echo off
rem Starts the Windows test build of GTA IV (RexGlue, DirectX 12).
rem Game data lives in D:\liberty-data (installed by gta4_install_cli).
set LIBERTY_RECOMP_ROOT=D:\liberty-data
set LSS_CRASH_LOG=D:\liberty-series-s\build\crash_stack.txt
cd /d "%~dp0..\upstream\LibertyRecomp\out\build\x64-Clang-Release\gta4_desktop"
rem Graphics settings live in D:\liberty-data\native.toml (render mode, filtering).
start "" gta4_desktop.exe %*
