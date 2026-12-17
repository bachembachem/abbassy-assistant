#pragma once
// Gemeinsamer Speicher, über den Abbassy Connector (auf den Spuren) und Abbassy Assistant (auf dem Master)
// Messwerte austauschen. Funktioniert zwischen verschiedenen Plugins im selben Rechner, auch über
// Prozessgrenzen hinweg (POSIX shm auf Mac/Linux, Dateizuordnung auf Windows).
// Bewusst ohne JUCE geschrieben, damit er auch ohne Plugin getestet werden kann.
#include <cstdint>
#include <string>
#include <vector>

#include "Analyzer.h"
#include "Dsp.h"

namespace afg
{
constexpr int kHubSlots = 48;
constexpr int kLabelChars = 40;
constexpr int kTlBins = 512;            // 25,6 s Verlauf je Kanal

struct ChannelInfo
{
    uint64_t id = 0;
    int32_t role = 0;           // Index in kRoleNames
    int32_t level = 0;          // 0 = Spur, 1 = Gruppe
    char label[kLabelChars] {};
    int32_t valid = 0;
    int32_t slot = -1;          // wird beim Lesen gesetzt
    // Gleitendes Fenster (letzte ~60 s): damit werden die Hinweise berechnet
    float durationSec = 0.0f;
    float lufs = -70.0f;
    float truePeakDb = -100.0f;
    float lra = 0.0f;
    float widthPct = 0.0f;
    float lowWidthPct = 0.0f;
    BandArray bandDb = makeBandArray (kDbFloor);
    // Ganzer Song seit dem Zurücksetzen: damit werden Profile ("Mix als Vorbild") aufgenommen
    float durationLong = 0.0f;
    float lufsLong = -70.0f;
    float truePeakLong = -100.0f;
    float lraLong = 0.0f;
    BandArray bandDbLong = makeBandArray (kDbFloor);
    BandArray liveDb = makeBandArray (kDbFloor);    // für die Anzeige
    float trimDb = 0.0f;        // Pegel-Regler des Connectors
    float correlation = 1.0f;   // Korrelation links/rechts (1 = Mono, 0 = unabhängig, negativ = gegenphasig)
    int32_t clipCount = 0;      // Stellen mit Vollaussteuerung
    BandArray bandWidth = makeBandArray (0.0f);   // Seitenanteil je Band (0..1)
    int64_t heartbeatMs = 0;

    float plr() const { return truePeakDb - lufs; }
    float plrLong() const { return truePeakLong - lufsLong; }
};

// Ein 50-ms-Abschnitt des Frequenzgruppen-Verlaufs
struct TimelineBin
{
    int32_t id = -1;
    float db[kTlGroups] {};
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
    void writeBin (int slot, uint64_t id, int32_t binId, const float* dbGroups);   // auch vom Audio-Thread nutzbar
    uint8_t problemOf (int slot) const;                  // 0 = alles gut, 1..255 = stört den Mix (Stärke)

    // Assistant
    std::vector<ChannelInfo> readAll (int64_t maxAgeMs = 2500);
    std::vector<TimelineBin> readTimeline (int slot);    // nach Abschnitt-Nummer sortiert
    void setProblems (const uint8_t* levels);            // kHubSlots Werte, schreibt der Assistant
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
