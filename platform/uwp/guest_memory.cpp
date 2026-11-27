#include "guest_memory.h"

#include <windows.h>
#include <atomic>

// AddVectoredExceptionHandler is exported by WindowsApp.lib (errorhandling api set) but
// errhandlingapi.h hides it outside the desktop partition, so declare it here.
#if !WINAPI_FAMILY_PARTITION(WINAPI_PARTITION_DESKTOP)
extern "C" __declspec(dllimport) PVOID WINAPI AddVectoredExceptionHandler(
    ULONG First, LONG(NTAPI* Handler)(PEXCEPTION_POINTERS));
#endif

GuestMemory g_guestMemory;

namespace
{
std::atomic<size_t> s_committed{0};

LONG CALLBACK CommitOnDemandHandler(PEXCEPTION_POINTERS info)
{
    auto* rec = info->ExceptionRecord;
    if (rec->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || rec->NumberParameters < 2)
        return EXCEPTION_CONTINUE_SEARCH;

    auto* fault = reinterpret_cast<uint8_t*>(rec->ExceptionInformation[1]);
    if (!g_guestMemory.Contains(fault))
        return EXCEPTION_CONTINUE_SEARCH;

    // Guest page 0 stays inaccessible so null derefs still crash loudly.
    size_t offset = static_cast<size_t>(fault - g_guestMemory.Base());
    if (offset < GuestMemory::kChunk)
        return EXCEPTION_CONTINUE_SEARCH;

    if (!g_guestMemory.Commit(static_cast<uint32_t>(offset & ~(GuestMemory::kChunk - 1)),
                              GuestMemory::kChunk))
        return EXCEPTION_CONTINUE_SEARCH;

    return EXCEPTION_CONTINUE_EXECUTION;
}
} // namespace

bool GuestMemory::Reserve(size_t size)
{
    // VirtualAllocFromApp is the UWP-allowed variant of VirtualAlloc.
    m_base = static_cast<uint8_t*>(
        VirtualAllocFromApp(reinterpret_cast<void*>(0x100000000ull), size, MEM_RESERVE, PAGE_READWRITE));
    if (!m_base)
        m_base = static_cast<uint8_t*>(VirtualAllocFromApp(nullptr, size, MEM_RESERVE, PAGE_READWRITE));
    if (!m_base)
        return false;

    m_reserved = size;
    return true;
}

bool GuestMemory::Commit(uint32_t guestAddr, size_t size)
{
    if (!m_base || size_t(guestAddr) + size > m_reserved)
        return false;

    if (!VirtualAllocFromApp(m_base + guestAddr, size, MEM_COMMIT, PAGE_READWRITE))
        return false;

    // Re-committing an already committed range is harmless but over-counts;
    // good enough for budget telemetry.
    m_committed = s_committed.fetch_add(size) + size;
    return true;
}

bool GuestMemory::EnableCommitOnDemand()
{
    // TODO(console): confirm AddVectoredExceptionHandler is available to UWP on Xbox.
    // If not, fall back to committing the regions the game's heaps report via the
    // kernel shims (NtAllocateVirtualMemory / MmAllocatePhysicalMemoryEx).
    if (!m_veh)
        m_veh = AddVectoredExceptionHandler(1, CommitOnDemandHandler);
    return m_veh != nullptr;
}
