#pragma once
// Guest (Xbox 360) address space for the recompiled game, sized for a UWP game's
// ~5 GB RAM budget on Series X|S.
//
// Desktop recomps (UnleashedRecomp, early LibertyRecomp) commit the whole 4 GB guest
// space plus the function lookup table up front. That cannot fit next to GPU memory
// on Series S, so here we RESERVE the full range and COMMIT pages only when touched:
// either explicitly (Commit) or lazily through a vectored exception handler that
// commits the faulting 64 KB chunk on first access.
#include <cstddef>
#include <cstdint>

class GuestMemory
{
public:
    static constexpr size_t kGuestSize = 0x100000000ull;   // 4 GB guest space
    static constexpr size_t kChunk     = 0x10000;          // 64 KB commit granularity

    // Reserve `size` bytes of address space. Tries the fixed 4 GB-aligned base the
    // desktop recomps use first, then anywhere.
    bool Reserve(size_t size = kGuestSize);

    // Commit [guestAddr, guestAddr + size) as read/write.
    bool Commit(uint32_t guestAddr, size_t size);

    // Commit pages lazily on first access. Call once after Reserve.
    bool EnableCommitOnDemand();

    uint8_t* Base() const { return m_base; }
    size_t   ReservedBytes() const { return m_reserved; }
    size_t   CommittedBytes() const { return m_committed; }

    bool Contains(const void* host) const
    {
        auto p = static_cast<const uint8_t*>(host);
        return p >= m_base && p < m_base + m_reserved;
    }

private:
    uint8_t* m_base = nullptr;
    size_t   m_reserved = 0;
    size_t   m_committed = 0;
    void*    m_veh = nullptr;
};

extern GuestMemory g_guestMemory;
