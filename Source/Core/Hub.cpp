#include "Hub.h"
#include "Roles.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>

#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

namespace afg
{
namespace
{
constexpr uint32_t kMagic = 0x41424232;   // "ABB2"
constexpr uint32_t kVersion = 2;
const char* const kName = "/abbassy_hub_v3";    // macOS erlaubt höchstens 31 Zeichen
}

struct Hub::Shared
{
    struct Slot
    {
        std::atomic<uint64_t> id;
        std::atomic<uint32_t> seq;
        uint32_t pad;
        ChannelInfo data;
    };

    struct Cell { std::atomic<int32_t> binId; std::atomic<uint32_t> packed; };

    std::atomic<uint32_t> magic;
    std::atomic<uint32_t> version;
    std::atomic<uint32_t> resetGen;
    std::atomic<int64_t> masterBeatMs;
    std::atomic<uint8_t> problem[kHubSlots];
    Slot slots[kHubSlots];
    Cell timeline[kHubSlots][kTlBins];
};

int64_t Hub::nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds> (system_clock::now().time_since_epoch()).count();
}

Hub& Hub::get()
{
    static Hub instance;
    return instance;
}

Hub::Hub()
{
    mapSize = sizeof (Shared);
#if defined(_WIN32)
    HANDLE h = CreateFileMappingA (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD) mapSize, "Local\\abbassy_hub_v3");
    if (h == nullptr)
        return;
    void* p = MapViewOfFile (h, FILE_MAP_ALL_ACCESS, 0, 0, mapSize);
    if (p == nullptr)
    {
        CloseHandle (h);
        return;
    }
    handle = h;
    shared = static_cast<Shared*> (p);
#else
    const int fd = shm_open (kName, O_CREAT | O_RDWR, 0666);
    if (fd < 0)
        return;
    struct stat st {};
    if (fstat (fd, &st) == 0 && (size_t) st.st_size < mapSize)
        if (ftruncate (fd, (off_t) mapSize) != 0) { /* der zweite Aufrufer darf scheitern, das ist harmlos */ }
    fchmod (fd, 0666);
    void* p = mmap (nullptr, mapSize, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close (fd);
    if (p == MAP_FAILED)
        return;
    shared = static_cast<Shared*> (p);
#endif
    uint32_t expected = 0;
    if (shared->magic.compare_exchange_strong (expected, kMagic))
        shared->version.store (kVersion);
    else if (shared->magic.load() != kMagic || shared->version.load() != kVersion)
    {
        // Fremder oder alter Speicher: nicht benutzen
        shared = nullptr;
    }
}

Hub::~Hub()
{
#if defined(_WIN32)
    if (shared != nullptr) UnmapViewOfFile (shared);
    if (handle != nullptr) CloseHandle ((HANDLE) handle);
#else
    if (shared != nullptr) munmap (shared, mapSize);
#endif
}

int Hub::claimSlot (uint64_t id)
{
    if (shared == nullptr || id == 0)
        return -1;
    const int64_t now = nowMs();
    for (int i = 0; i < kHubSlots; ++i)
        if (shared->slots[i].id.load() == id)
            return i;
    for (int i = 0; i < kHubSlots; ++i)
    {
        auto& s = shared->slots[i];
        uint64_t cur = s.id.load();
        const bool stale = cur != 0 && now - s.data.heartbeatMs > 4000;
        if (cur == 0 || stale)
        {
            s.data.heartbeatMs = now;        // gilt ab jetzt als lebendig, bis die erste Messung kommt
            if (s.id.compare_exchange_strong (cur, id))
            {
                for (auto& cell : shared->timeline[i]) cell.binId.store (-1);
                shared->problem[i].store (0);
                return i;
            }
        }
    }
    return -1;
}

void Hub::publish (int slot, const ChannelInfo& info)
{
    if (shared == nullptr || slot < 0 || slot >= kHubSlots)
        return;
    auto& s = shared->slots[slot];
    if (s.id.load() != info.id)
        return;
    s.seq.fetch_add (1, std::memory_order_acq_rel);          // ungerade = wird geschrieben
    std::atomic_thread_fence (std::memory_order_seq_cst);
    std::memcpy (&s.data, &info, sizeof (ChannelInfo));
    std::atomic_thread_fence (std::memory_order_seq_cst);
    s.seq.fetch_add (1, std::memory_order_acq_rel);
}

void Hub::release (int slot, uint64_t id)
{
    if (shared == nullptr || slot < 0 || slot >= kHubSlots)
        return;
    uint64_t cur = id;
    shared->slots[slot].id.compare_exchange_strong (cur, 0);
}

std::vector<ChannelInfo> Hub::readAll (int64_t maxAgeMs)
{
    std::vector<ChannelInfo> out;
    if (shared == nullptr)
        return out;
    const int64_t now = nowMs();
    for (int i = 0; i < kHubSlots; ++i)
    {
        auto& s = shared->slots[i];
        if (s.id.load() == 0)
            continue;
        ChannelInfo copy;
        bool ok = false;
        for (int attempt = 0; attempt < 6 && ! ok; ++attempt)
        {
            const uint32_t a = s.seq.load (std::memory_order_acquire);
            if (a & 1u)
                continue;
            std::atomic_thread_fence (std::memory_order_seq_cst);
            std::memcpy (&copy, &s.data, sizeof (ChannelInfo));
            std::atomic_thread_fence (std::memory_order_seq_cst);
            ok = s.seq.load (std::memory_order_acquire) == a;
        }
        if (! ok || copy.id != s.id.load() || now - copy.heartbeatMs > maxAgeMs)
            continue;
        copy.label[kLabelChars - 1] = 0;
        copy.slot = i;
        out.push_back (copy);
    }
    // Kanäle ohne Namen bekommen eine Nummer je Rolle ("Shaker 2"), damit jeder auf den Karten erkennbar ist.
    {
        int total[64] = {}, seen[64] = {};
        for (auto& c : out)
            if (c.role >= 0 && c.role < 64) ++total[c.role];
        for (auto& c : out)
        {
            if (c.role < 0 || c.role >= 64)
                continue;
            const int k = ++seen[c.role];
            if (c.label[0] == 0)
            {
                if (total[c.role] > 1)
                    std::snprintf (c.label, kLabelChars, "%s %d", roleName (c.role), k);
                else
                    std::snprintf (c.label, kLabelChars, "%s", roleName (c.role));
            }
        }
    }
    return out;
}

void Hub::writeBin (int slot, uint64_t id, int32_t binId, const float* db)
{
    if (shared == nullptr || slot < 0 || slot >= kHubSlots || shared->slots[slot].id.load (std::memory_order_relaxed) != id || binId < 0)
        return;
    auto& cell = shared->timeline[slot][binId % kTlBins];
    uint32_t packed = 0;
    for (int g = 0; g < kTlGroups; ++g)
    {
        const int v = std::clamp ((int) std::lround (db[g]), -100, 27) + 128;
        packed |= (uint32_t) v << (8 * g);
    }
    cell.binId.store (-1, std::memory_order_release);
    cell.packed.store (packed, std::memory_order_release);
    cell.binId.store (binId, std::memory_order_release);
}

std::vector<TimelineBin> Hub::readTimeline (int slot)
{
    std::vector<TimelineBin> out;
    if (shared == nullptr || slot < 0 || slot >= kHubSlots)
        return out;
    for (int i = 0; i < kTlBins; ++i)
    {
        auto& cell = shared->timeline[slot][i];
        const int32_t a = cell.binId.load (std::memory_order_acquire);
        if (a < 0)
            continue;
        const uint32_t packed = cell.packed.load (std::memory_order_acquire);
        if (cell.binId.load (std::memory_order_acquire) != a)
            continue;
        TimelineBin t;
        t.id = a;
        for (int g = 0; g < kTlGroups; ++g)
            t.db[g] = (float) ((int) ((packed >> (8 * g)) & 0xffu) - 128);
        out.push_back (t);
    }
    std::sort (out.begin(), out.end(), [] (const TimelineBin& x, const TimelineBin& y) { return x.id < y.id; });
    return out;
}

uint8_t Hub::problemOf (int slot) const
{
    return (shared != nullptr && slot >= 0 && slot < kHubSlots) ? shared->problem[slot].load (std::memory_order_relaxed) : 0;
}

void Hub::setProblems (const uint8_t* levels)
{
    if (shared == nullptr)
        return;
    for (int i = 0; i < kHubSlots; ++i)
        shared->problem[i].store (levels[i], std::memory_order_relaxed);
}

void Hub::masterBeat()
{
    if (shared != nullptr)
        shared->masterBeatMs.store (nowMs());
}

int64_t Hub::lastMasterBeat() const
{
    return shared != nullptr ? shared->masterBeatMs.load() : 0;
}

void Hub::bumpReset()
{
    if (shared != nullptr)
        shared->resetGen.fetch_add (1);
}

uint32_t Hub::resetGeneration() const
{
    return shared != nullptr ? shared->resetGen.load() : 0;
}
} // namespace afg
