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
    std::string path;   // Ursprungsdatei (damit man den Song später wieder anhören kann)
    Snapshot snap;
};

struct Profile
{
    std::string name = "Neues Profil";
    std::vector<SongEntry> songs;
    BandArray userTolBoost = makeBandArray (0.0f);   // wird durch "Nicht mein Stil" größer (Lerneffekt)

    // Werte, die aus den Songs abgeleitet werden (recompute())
    BandArray bandMean = makeBandArray (0.0f);       // normalisierte Spektralform
    BandArray bandStd = makeBandArray (0.0f);
    BandArray widthBandMean = makeBandArray (0.0f);
    float lufsMean = -10.0f, lraMean = 0.0f, plrMean = 9.0f, tpMean = -1.0f;
    float widthMean = 60.0f, lowWidthMean = 10.0f;

    void recompute();

    std::string serialise() const;
    static bool parse (const std::string& text, Profile& out);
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
