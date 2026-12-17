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
    enum class Area { Mix, Master, Idea };

    Area area = Area::Mix;
    std::string id;       // stabil, z. B. "eq:200-315" (für "Erledigt" / "Nicht mein Stil")
    std::string track;    // z. B. "Summe"
    std::string tool;     // z. B. "EQ", "Limiter"
    std::string action;   // kurze Anweisung
    std::string detail;   // exakte Einstellwerte (z. B. Kompressor: Threshold, Ratio, Attack ...), kann leer sein
    std::string why;      // Begründung
    // Anzeige (wird von finishReport() aus den Feldern oben abgeleitet)
    std::string headline; // kurze Überschrift, z. B. "Bass: EQ absenken"
    std::string fix;      // die Lösung als eine Zeile, z. B. "Bell -3,0 dB bei 80 Hz, Q 3,1" (farbig)
    std::string brief;    // Begründung kurz und einfach
    std::string more;     // ausführliche Begründung (hinter dem (i))
    std::string trend;    // Vergleich mit dem Durchlauf davor: "neu", "noch da", "besser", "schlechter" (leer = kein Vergleich)
    std::string recommend;// Werkzeug-Empfehlung: Art und passendes Plugin, z. B. "Werkzeug: Parametrischer EQ, z. B. FabFilter Pro-Q 4"
    int slot = -1;        // Kanal (Platz im Hub), der geändert werden soll; -1 = keiner
    float severity = 0.0f;
    bool isGood = false;  // "passt" - nur zur Bestätigung
    int bandLo = -1, bandHi = -1; // betroffene Bänder (für den Lerneffekt)

    // Für die Zuordnung zu Kanälen (nur EQ-Hinweise)
    std::string shape;            // "Bell", "Low-Shelf", "High-Shelf", "Hochpass"
    float freqHz = 0.0f, q = 0.0f, mixGainDb = 0.0f;
    float meanDiffDb = 0.0f;
};

// 0 = dringend, 1 = mittel, 2 = kann warten
inline int priorityOf (float severity) { return severity >= 12.0f ? 0 : severity >= 6.0f ? 1 : 2; }

struct Report
{
    bool voiceFound = false;
    float voiceRatioDb = 0.0f;        // Stimme minus Rest im Präsenzbereich (2 bis 5 kHz)
    bool enoughData = false;
    float score = 0.0f;               // 0..100, "Nähe zu deinem Sound"
    BandArray diff = makeBandArray (0.0f);   // eigener Mix minus Ziel (dB, normalisiert)
    std::vector<Advice> advice;       // nach Wichtigkeit sortiert
};

constexpr double kMinAnalysedSeconds = 25.0;   // so lange wird gemessen, bevor die ersten Hinweise kommen

Report analyse (const Snapshot& mine, const Target& target, const std::string& trackLabel = "MASTER");

// Ordnet die EQ- und Stereo-Hinweise den Kanälen zu, die sie verursachen (Daten der Abbassy Connectors).
// Ohne Kanäle bleibt der Report unverändert.
void attributeToChannels (Report& rep, const Snapshot& mine, const std::vector<ChannelInfo>& channels);

// --- Rollen, Sidechain, Hall/Delay -------------------------------------------------------------------------
struct ChannelTimeline { int slot = -1; std::vector<TimelineBin> bins; };

// Kompressor-Werte, abgeleitet aus Spitzenpegel, gewünschter Spitzenreduktion, Rolle und Tempo
struct CompSettings
{
    float thresholdDb = 0, ratio = 3, attackMs = 10, releaseMs = 80, kneeDb = 3, makeupDb = 0, mixPct = 100;
    bool parallel = false;
};
CompSettings compressorFor (int role, float peakDb, float reductionDb, float bpm, bool parallel);
std::string describe (const CompSettings& c);

// Pegel, Klangfarbe und Kompression je Rolle gegen das, was im Profil gelernt wurde (oder gegen Standardwerte)
void adviseRoles (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels, const Profile* profile, float bpm);
// Gleichzeitig spielende Kanäle im selben Frequenzbereich: Sidechain-Vorschläge
void adviseSidechain (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels,
                      const std::vector<ChannelTimeline>& timelines, float bpm);
// Hall-/Delay-Rückweg
void adviseEffects (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels, const Profile* profile, float bpm);
// Stimme gegen den Rest des Mixes (Stimmen-Kanäle gegen Gruppen, optional gegen eine Stimmen-Referenz)
void adviseVoice (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels,
                  const std::vector<ChannelTimeline>& timelines, const Profile* profile);
// Was bei deinen Vorher/Nachher-Paaren gelernt wurde, als Master-Ideen
void advisePairs (Report& rep, const Snapshot& master, const Profile* profile);

// Phase, Mono-Kompatibilität, Übersteuern und "Summe füllt sich voll" (Master plus Kanäle)
void advisePhase (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels);

// Labor: Arrangement-Ideen nach festen Regeln aus der Lautstärke-Hüllkurve des Songs (ein Wert je Sekunde)
struct LaborIdea { float timeSec = 0; std::string title, why; };
std::vector<LaborIdea> laborIdeas (const std::vector<float>& envelopeDb, int voiceActiveFlagsEverySec = 0, const std::vector<float>* voiceDb = nullptr);
std::string formatTime (float sec);

// Doppelte entfernen, nach Wichtigkeit sortieren
void finishReport (Report& rep);
// Stärke der "Problem"-Markierung je Hub-Platz (0..255), aus den offenen Hinweisen
void problemLevels (const std::vector<Advice>& open, uint8_t* out /* kHubSlots */);

// Werte je Rolle aus dem ganzen Song (Langzeit) für "Mix als Vorbild aufnehmen"
std::vector<RoleStat> measureRoleStats (const std::vector<ChannelInfo>& channels, const Snapshot& masterLong);

// Hilfen für die Anzeige (Komma als Dezimaltrenner, unabhängig von der Systemsprache)
std::string fmt (float value, int decimals = 1);
std::string fmtFreq (float hz);
} // namespace afg
