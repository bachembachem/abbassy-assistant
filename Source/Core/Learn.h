#pragma once
// Lernbereich: protokolliert nach jedem Durchlauf, welche Schwachstellen auftauchen, zählt über mehrere Songs
// und liefert Vorlagen mit konkreten Einstellungen. Ohne JUCE, damit testbar. Alle Texte UTF-8.
#include <map>
#include <string>
#include <vector>

#include "Advisor.h"

namespace afg
{
struct LearnEntry
{
    double stamp = 0.0;               // Unix-Zeit in Sekunden
    int songId = 0;                   // gleicher Song = gleiche Nummer (neuer Song nach "Alles zurücksetzen" oder langer Pause)
    int kind = 0;                     // 0 Mix, 1 Master
    std::string style;
    std::map<std::string, float> cats;   // Kategorie -> Gewicht (Stärke)
};

struct WeaknessInfo
{
    std::string id, title, explain, template_, practice;
};

struct WeaknessStat
{
    std::string id;
    int songsSeen = 0;        // in so vielen Songs beim ersten Durchlauf aufgefallen
    int songsTotal = 0;       // so viele Songs gibt es insgesamt
    int fixedCount = 0;       // davon im letzten Durchlauf nicht mehr da (= gelernt)
    float avgSeverity = 0.0f;
};

// Kategorien (feste Kennungen): comp, mud, bass, harsh, air, mono, width, voice, level, loud, clip, space, sidechain
std::map<std::string, float> categoriesOf (const Report& rep, int kind);   // kind 0 = Mix-Hinweise, 1 = Master-Hinweise
const WeaknessInfo& weaknessInfo (const std::string& id);
const std::vector<std::string>& allWeaknessIds();

class LearnLog
{
public:
    std::vector<LearnEntry> entries;

    void add (const LearnEntry& e);
    int newSong() { return ++lastSong; }
    int currentSong() const { return lastSong; }
    std::vector<WeaknessStat> stats() const;      // nach Häufigkeit sortiert, nur was vorkam
    std::string serialise() const;
    static LearnLog parse (const std::string& text);
    std::string markdown() const;                 // lesbares Protokoll mit Verbesserungsvorschlägen

private:
    int lastSong = 0;
};
} // namespace afg
