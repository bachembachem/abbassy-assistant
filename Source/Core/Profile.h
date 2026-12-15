#pragma once
// Klangprofile: Sammlung von Referenzsongs (gemessene Werte) und daraus abgeleitetes Ziel.
#include <string>
#include <vector>

#include "Analyzer.h"

namespace afg
{
struct SongEntry
{
    std::string name;
    std::string path;   // Ursprungsdatei (damit man den Song später wieder anhören kann); wird beim Teilen weggelassen
    std::string from;   // Autor des Profils, aus dem der Song stammt (beim Zusammenführen/Importieren)
    Snapshot snap;
    int purpose = 0;        // wofür der Song zählt: 0 Gesamt, 1 Beat (nur Tiefen/Rhythmus), 2 Stimme (nur Stimmenanalyse)
    int kind = 0;           // 0 Mix-Referenz, 1 Mastering-Referenz
    bool favorite = false;  // Lieblingsreferenz
    std::string tag;        // frei, z. B. Beat-Typ: "traditionell", "traditionell + westlich"
};

enum SongPurpose { PurposeAll = 0, PurposeBeat = 1, PurposeVoice = 2 };
enum SongKind { KindMix = 0, KindMaster = 1 };

// Vorher/Nachher: dein eigener Mix und die fertige Fassung vom Mixing-/Mastering-Ingenieur
struct PairEntry
{
    std::string name;
    SongEntry before, after;
};

// Instrument-Referenz: wie ein Instrument in einem Referenzsong klingt (am besten als Stem)
struct InstrumentRef
{
    int role = 0;
    std::string name;
    std::string path;
    float plr = 10.0f, lra = 4.0f;
    BandArray norm = makeBandArray (0.0f);
};

// Zusammenfassung dessen, was der Ingenieur bei deinen Vorher/Nachher-Paaren geändert hat (nachher minus vorher)
struct PairLearning
{
    int count = 0;
    float dLufs = 0, dTruePeak = 0, dPlr = 0, dWidth = 0, dLowWidth = 0;
    BandArray dNorm = makeBandArray (0.0f);   // Spektralform (ohne Pegel)
    // Mittelwerte für Tiefbass (25-100 Hz), Bass/untere Mitten (125-400 Hz), Mitten (500 Hz-2 kHz), Höhen (2,5-16 kHz)
    float dGroup[4] { 0, 0, 0, 0 };
};

// Was in deinen guten Songs für eine Rolle (Kick, Stimme ...) typisch ist. Entsteht aus "Mix als Vorbild aufnehmen".
struct RoleStat
{
    int role = 0;
    int count = 0;                              // aus wie vielen aufgenommenen Mixen
    float relLevelDb = -12.0f;                  // Lautheit der Rolle minus Lautheit des ganzen Mixes
    float plr = 10.0f;                          // Spitze minus Lautheit (Dynamik der Rolle)
    float lra = 4.0f;
    BandArray norm = makeBandArray (0.0f);      // Spektralform (ohne Pegel)
};

struct Profile
{
    std::string name = "Neues Profil";
    std::string author;        // wer das Profil gemacht hat
    std::string description;   // z. B. "Afghanische Klassik, Harmonium und Tabla im Vordergrund"
    std::vector<SongEntry> songs;
    BandArray userTolBoost = makeBandArray (0.0f);   // wird durch "Nicht mein Stil" größer (Lerneffekt)

    // Werte, die aus den Songs abgeleitet werden (recompute())
    BandArray bandMean = makeBandArray (0.0f);       // normalisierte Spektralform
    BandArray bandStd = makeBandArray (0.0f);
    BandArray widthBandMean = makeBandArray (0.0f);
    float lufsMean = -10.0f, lraMean = 0.0f, plrMean = 9.0f, tpMean = -1.0f;
    float widthMean = 60.0f, lowWidthMean = 10.0f;

    std::vector<RoleStat> roleStats;
    std::string note;                       // freier Text zum Stil (was ist hier wichtig, was soll knallen ...)
    std::vector<PairEntry> pairs;           // Vorher/Nachher-Paare
    std::vector<InstrumentRef> instruments; // Instrument-Referenzen

    void recompute();
    // Rollenwerte mit Instrument-Referenzen eingerechnet (Spektralform und Dynamik aus der Referenz, Pegel aus dem Gelernten)
    bool effectiveRole (int role, RoleStat& out) const;
    PairLearning pairLearning() const;
    const SongEntry* voiceReference() const;          // Mittel der Stimmen-Referenzen, oder nullptr
    BandArray voiceNorm() const;                      // Spektralform der Stimmen-Referenzen (0 wenn keine)
    bool hasVoiceReference() const;
    void addRoleSample (const RoleStat& sample);        // laufender Mittelwert je Rolle
    const RoleStat* findRole (int role) const;
    std::string titleList() const;                       // alle Songtitel, einer pro Zeile (zum Kopieren)

    // forSharing: ohne Dateipfade (nur Messwerte, kein Audio, keine Ordnernamen vom eigenen Rechner)
    std::string serialise (bool forSharing = false) const;
    static bool parse (const std::string& text, Profile& out);

    // Fasst zwei Profile zu einem neuen zusammen (alle Songs beider Profile, Lerneffekt gemittelt).
    static Profile merge (const Profile& a, const Profile& b, const std::string& newName);
};

// Das, womit der aktuelle Mix verglichen wird: ganzes Profil oder ein einzelner Song.
struct Target
{
    bool valid = false;
    std::string label;
    int numSongs = 0;
    BandArray bandMean = makeBandArray (0.0f);
    BandArray tol = makeBandArray (2.0f);
    BandArray widthBand = makeBandArray (0.0f);
    float lufs = -10.0f, lra = 0.0f, plr = 9.0f, tp = -1.0f, widthPct = 60.0f, lowWidthPct = 10.0f;

    static Target fromProfile (const Profile& p);
    static Target fromSong (const SongEntry& s, const BandArray& userBoost);
};

float baseTolerance (int band);
} // namespace afg
