#pragma once
// Gemeinsamer Speicher, über den Abbassy Connector (auf den Spuren) und Abbassy Assistant (auf dem Master)
// Messwerte austauschen. Funktioniert zwischen verschiedenen Plugins im selben Rechner, auch über
// Prozessgrenzen hinweg (POSIX shm auf Mac/Linux, Dateizuordnung auf Windows).
// Bewusst ohne JUCE geschrieben, damit er auch ohne Plugin getestet werden kann.
#include <cstdint>
#include <string>
#include <vector>

#include "Analyzer.h"

namespace afg
{
constexpr int kHubSlots = 48;
constexpr int kLabelChars = 40;

struct ChannelInfo
{
    uint64_t id = 0;
    int32_t role = 0;           // Index in kRoleNames
    int32_t level = 0;          // 0 = Spur, 1 = Gruppe
    char label[kLabelChars] {};
    int32_t valid = 0;
    float durationSec = 0.0f;
    float lufs = -70.0f;
    float truePeakDb = -100.0f;
    float widthPct = 0.0f;
    float lowWidthPct = 0.0f;
    BandArray bandDb = makeBandArray (kDbFloor);    // Langzeit-Energie je Band (wie Snapshot::bandDb)
    BandArray liveDb = makeBandArray (kDbFloor);    // für die Anzeige
    int64_t heartbeatMs = 0;
};

class Hub
{
public:
    static Hub& get();

    bool available() const { return shared != nullptr; }

    // Connector
    int claimSlot (uint64_t id);                         // -1, wenn kein Platz oder kein Speicher
    void publish (int slot, const ChannelInfo& info);    // info.id muss zum Platz passen
    void release (int slot, uint64_t id);

    // Assistant
    std::vector<ChannelInfo> readAll (int64_t maxAgeMs = 2500);
    void masterBeat();
    int64_t lastMasterBeat() const;
    void bumpReset();
    uint32_t resetGeneration() const;

    static int64_t nowMs();

private:
    Hub();
    ~Hub();
    struct Shared;
    Shared* shared = nullptr;
    void* handle = nullptr;
    size_t mapSize = 0;
};
} // namespace afg
