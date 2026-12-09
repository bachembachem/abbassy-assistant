#pragma once
// Vergleicht die Messung des aktuellen Mixes mit dem Ziel und erzeugt konkrete Schritte (auf Deutsch).
#include <string>
#include <vector>

#include "Hub.h"
#include "Profile.h"

namespace afg
{
struct Advice
{
    enum class Area { Mix, Master };

    Area area = Area::Mix;
    std::string id;       // stabil, z. B. "eq:200-315" (für "Erledigt" / "Nicht mein Stil")
    std::string track;    // z. B. "Summe"
    std::string tool;     // z. B. "EQ", "Limiter"
    std::string action;   // kurze Anweisung
    std::string why;      // Begründung
    float severity = 0.0f;
    bool isGood = false;  // "passt" - nur zur Bestätigung
    int bandLo = -1, bandHi = -1; // betroffene Bänder (für den Lerneffekt)

    // Für die Zuordnung zu Kanälen (nur EQ-Hinweise)
    std::string shape;            // "Bell", "Low-Shelf", "High-Shelf", "Hochpass"
    float freqHz = 0.0f, q = 0.0f, mixGainDb = 0.0f;
    float meanDiffDb = 0.0f;
};

struct Report
{
    bool enoughData = false;
    float score = 0.0f;               // 0..100, "Nähe zu deinem Sound"
    BandArray diff = makeBandArray (0.0f);   // eigener Mix minus Ziel (dB, normalisiert)
    std::vector<Advice> advice;       // nach Wichtigkeit sortiert
};

constexpr double kMinAnalysedSeconds = 12.0;

Report analyse (const Snapshot& mine, const Target& target, const std::string& trackLabel = "Summe");

// Ordnet die EQ- und Stereo-Hinweise den Kanälen zu, die sie verursachen (Daten der Abbassy Connectors).
// Ohne Kanäle bleibt der Report unverändert.
void attributeToChannels (Report& rep, const Snapshot& mine, const std::vector<ChannelInfo>& channels);

// Hilfen für die Anzeige (Komma als Dezimaltrenner, unabhängig von der Systemsprache)
std::string fmt (float value, int decimals = 1);
std::string fmtFreq (float hz);
} // namespace afg
