#include "Hub.h"

#include <atomic>
#include <chrono>
#include <cstring>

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
constexpr uint32_t kMagic = 0x41424231;   // "ABB1"
constexpr uint32_t kVersion = 1;
const char* const kName = "/abbassy_hub_v1";    // macOS erlaubt höchstens 31 Zeichen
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

    std::atomic<uint32_t> magic;
    std::atomic<uint32_t> version;
    std::atomic<uint32_t> resetGen;
    std::atomic<int64_t> masterBeatMs;
    Slot slots[kHubSlots];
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
    HANDLE h = CreateFileMappingA (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD) mapSize, "Local\\abbassy_hub_v1");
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
                return i;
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
        out.push_back (copy);
    }
    return out;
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
