// Wrapper for gta4-recomp's generated gta4_init.h on Windows (found first via the
// include path; forwards with #include_next).
//
// The recompiled game exports guest functions named after Win32 file APIs
// (CloseHandle, ReadFile, ...) with extern "C" linkage. Their declarations clash
// with <windows.h>. Include <windows.h> first, then rename the guest versions only
// while the generated header is parsed. Host code keeps the real Win32 functions;
// nothing in the app layer calls these guest functions by name.
#pragma once

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#pragma push_macro("CloseHandle")
#define LSS_GUEST_RENAME(name) rex_guest_##name
#define CloseHandle        LSS_GUEST_RENAME(CloseHandle)
#define CreateDirectoryA   LSS_GUEST_RENAME(CreateDirectoryA)
#define CreateFileA        LSS_GUEST_RENAME(CreateFileA)
#define DeleteFileA        LSS_GUEST_RENAME(DeleteFileA)
#define FindFirstFileA     LSS_GUEST_RENAME(FindFirstFileA)
#define FlushFileBuffers   LSS_GUEST_RENAME(FlushFileBuffers)
#define GetFileAttributesA LSS_GUEST_RENAME(GetFileAttributesA)
#define GetFileSize        LSS_GUEST_RENAME(GetFileSize)
#define GetFileSizeEx      LSS_GUEST_RENAME(GetFileSizeEx)
#define MoveFileA          LSS_GUEST_RENAME(MoveFileA)
#define ReadFile           LSS_GUEST_RENAME(ReadFile)
#define SetEndOfFile       LSS_GUEST_RENAME(SetEndOfFile)
#define SetFileAttributesA LSS_GUEST_RENAME(SetFileAttributesA)
#define SetFilePointer     LSS_GUEST_RENAME(SetFilePointer)
#define SetFileTime        LSS_GUEST_RENAME(SetFileTime)
#define WriteFile          LSS_GUEST_RENAME(WriteFile)
#endif

#include_next "gta4_init.h"

#if defined(_WIN32)
#undef CloseHandle
#undef CreateDirectoryA
#undef CreateFileA
#undef DeleteFileA
#undef FindFirstFileA
#undef FlushFileBuffers
#undef GetFileAttributesA
#undef GetFileSize
#undef GetFileSizeEx
#undef MoveFileA
#undef ReadFile
#undef SetEndOfFile
#undef SetFileAttributesA
#undef SetFilePointer
#undef SetFileTime
#undef WriteFile
#undef LSS_GUEST_RENAME
#pragma pop_macro("CloseHandle")
#endif
