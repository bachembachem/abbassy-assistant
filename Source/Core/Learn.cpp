#include "Learn.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <set>
#include <sstream>

namespace afg
{
namespace
{
const WeaknessInfo kInfos[] = {
    { "comp", "Zu wenig Kompression / Dichte",
      "Deine Spuren und der Mix sind dynamischer als deine Referenzen. Dadurch klingt der Mix weniger dicht und nicht so \"fertig\".",
      "Drum-Bus: Ratio 3:1, Attack 20 ms, Release 100 ms, Threshold so, dass 2 bis 4 dB Gain Reduction entstehen.\n"
      "Parallelkompression: Drums auf einen Return schicken, dort Ratio 6:1, Attack 1 bis 5 ms, Release 60 ms, 8 bis 10 dB Gain Reduction, den Return bei -10 dB zumischen (oder Mix-Regler im Kompressor auf 25 bis 30 %). Bei FabFilter Pro-C 2 geht das mit dem Mix-Regler.\n"
      "Stimme: Ratio 3:1, Attack 15 ms, Release auto, 3 bis 5 dB Gain Reduction, danach Makeup so, dass der Pegel gleich bleibt.",
      "Übung: Nimm einen Song, den du schon gemixt hast. Setze nur auf der Drum-Gruppe die Parallelkompression wie oben, vergleiche mit Ein/Aus und achte darauf, ob die Drums mehr Druck bekommen, ohne die Transienten zu verlieren." },
    { "mud", "Zu viel in den unteren Mitten (matschig)",
      "Im Bereich 125 bis 400 Hz ist dein Mix lauter als deine Referenzen. Das macht ihn dumpf und eng.",
      "Auf den Kanälen mit dem größten Anteil: Bell -2 bis -3 dB bei 250 Hz, Q 1,0. Bei Bass und Stimme zusätzlich Hochpass bei den Spuren, die dort nichts tragen (Hochpass 100 bis 150 Hz bei Gitarre, Harmonium, Hi-Hats).",
      "Übung: Schalte nacheinander jeden Kanal solo und frage dich, ob er unter 250 Hz etwas Nützliches beiträgt. Wenn nein: Hochpass setzen." },
    { "bass", "Bass-Balance",
      "Der Bass (unter 125 Hz) weicht deutlich von deinen Referenzen ab, zu viel oder zu wenig.",
      "Bass und Kick: Sidechain-Kompressor auf dem Bass (Auslöser Kick), Ratio 4:1, Attack 5 ms, Release 80 ms, 3 bis 5 dB Gain Reduction. Dann Bass im Pegel mit der Kick abstimmen; Tiefbass-Regler (Shelf bei 80 Hz) nur um höchstens 3 dB bewegen.",
      "Übung: Höre deinen Referenzsong und deinen Mix auf Kopfhörer und Handy gegeneinander. Passe den Bass-Pegel erst auf dem Handy an, dann auf dem Kopfhörer." },
    { "harsh", "Spitze Mitten / Höhen",
      "Im Bereich 2 bis 6 kHz ist dein Mix lauter als deine Referenzen. Das klingt auf Dauer anstrengend.",
      "Auf der Summe oder den lautesten Kanälen: dynamischer EQ oder Bell -2 dB bei 3,5 kHz, Q 1,5. Bei Stimme und Hi-Hats zusätzlich De-Esser (Frequenz 6 bis 8 kHz).",
      "Übung: Mix 10 Minuten leise hören. Wenn du die Ohren schnell müde merkst, ist es zu spitz." },
    { "air", "Höhen fehlen",
      "Über 8 kHz ist dein Mix leiser als deine Referenzen. Er klingt dumpf.",
      "High-Shelf +1,5 dB ab 8 kHz auf der Summe oder auf Stimme und Percussion einzeln. Nicht über 3 dB gehen.",
      "Übung: Vergleiche mit A/B-Umschaltung die Höhen deines Mixes mit der Referenz, bei gleicher Lautstärke." },
    { "mono", "Mono-Kompatibilität / Phase",
      "In Mono (Handy, Strandbox) geht bei deinem Mix zu viel verloren oder Kanäle löschen sich aus.",
      "Bass unter 120 Hz mono (Multiband-Breite 0 %). Bei verdächtigen Kanälen Polarität (Ø) umschalten. Stereo-Widener nur auf den Höhen.",
      "Übung: Stelle den Mix im Reiter Simulation auf Handy und prüfe, ob Stimme und Beat gleich laut bleiben." },
    { "width", "Stereobreite",
      "Die Breite deines Mixes weicht von deinen Referenzen ab.",
      "Mit einem Imager (z. B. Waves S1 Stereo Width) in kleinen Schritten von 5 bis 10 % ändern, dann das Tool neu messen lassen.",
      "Übung: Pane jede Begleitspur bewusst, statt alles in die Mitte zu legen. Stimme, Kick und Bass bleiben in der Mitte." },
    { "voice", "Stimme im Mix",
      "Die Stimme sitzt nicht so, wie sie in deinen Stimmen-Referenzen sitzt, oder wird verdeckt.",
      "Dynamischer EQ auf den verdeckenden Spuren: Bell -2 dB bei 2,5 bis 4 kHz, Q 1,2, nur wenn die Stimme singt (Sidechain von der Stimme). Stimme selbst: Bell +1,5 dB bei 3 kHz, High-Shelf +1 dB ab 10 kHz.",
      "Übung: Schalte die Begleitung abwechselnd an und aus und höre, bei welchem Instrument die Stimme zuerst verschwindet." },
    { "level", "Pegelverhältnisse der Kanäle",
      "Einzelne Kanäle liegen im Pegel deutlich anders als in deinen Referenzen.",
      "Beginne mit Kick, Bass, Stimme auf feste Pegel, danach den Rest dazuziehen. Fader-Änderungen in Schritten von 1 dB.",
      "Übung: Mixe einmal nur mit den Fadern (ohne EQ), bis die Balance stimmt, erst dann EQ." },
    { "loud", "Lautheit und Limiter",
      "Lautheit, Spitzenpegel oder Limiter-Arbeit weichen von deinem Ziel ab.",
      "Ceiling -1,0 dBTP, Limiter-Gain so, dass höchstens 3 bis 4 dB Gain Reduction entstehen. Wenn mehr nötig ist, vorher Spitzen im Mix zähmen (Drum-Kompressor, Clipper).",
      "Übung: Mastere denselben Song einmal auf -14 und einmal auf -9 LUFS und höre, was die Lautheit kostet." },
    { "clip", "Übersteuern auf Kanälen",
      "Kanäle erreichen Vollaussteuerung. Das klingt kratzig.",
      "Kanal-Gain vor dem Connector um 3 bis 6 dB senken, Plugin-Ausgänge prüfen. Faustregel: jede Spur bei höchstens -6 dBFS Spitze.",
      "Übung: Stelle bei jeder neuen Spur zuerst den Gain so ein, dass die Spitzen bei -6 dB liegen." },
    { "space", "Hall und Delay",
      "Hall und Delay passen nicht zu deinen Referenzen (zu viel, zu wenig, falsches Timing).",
      "Hall auf einem Return: Pre-Delay 20 bis 40 ms, Decay 1,2 bis 1,8 s, Low-Cut 200 Hz, High-Cut 8 kHz, Mix 100 % (Return), Pegel dann mit dem Fader. Delay: Zeit nach Tempo (1/8 punktiert), Feedback 25 %, High-Cut 5 kHz.",
      "Übung: Stimme erst trocken mixen, danach den Hall so leise zumischen, dass du ihn nur hörst, wenn du ihn wegnimmst." },
    { "sidechain", "Platz zwischen Kick und Bass (Sidechain)",
      "Kick, Bass oder Percussion überdecken sich.",
      "Kompressor auf dem Bass mit Sidechain von der Kick: Ratio 4:1, Attack 3 bis 10 ms, Release 60 bis 120 ms, Sidechain-Filter Hochpass 60 Hz, 3 bis 5 dB Gain Reduction.",
      "Übung: Stelle Release so ein, dass der Bass genau mit der nächsten Kick wieder zurück ist." },
};

bool startsWith (const std::string& s, const char* p) { return s.rfind (p, 0) == 0; }
} // namespace

const std::vector<std::string>& allWeaknessIds()
{
    static const std::vector<std::string> ids = [] { std::vector<std::string> v; for (auto& i : kInfos) v.push_back (i.id); return v; }();
    return ids;
}

const WeaknessInfo& weaknessInfo (const std::string& id)
{
    for (auto& i : kInfos)
        if (i.id == id)
            return i;
    return kInfos[0];
}

std::map<std::string, float> categoriesOf (const Report& rep, int kind)
{
    std::map<std::string, float> out;
    auto put = [&] (const char* cat, float sev) { out[cat] = std::max (out[cat], sev); };
    for (auto& a : rep.advice)
    {
        if (a.isGood || a.id.rfind ("info:", 0) == 0 || a.id.rfind ("idea:", 0) == 0)
            continue;
        if ((a.area == Advice::Area::Master) != (kind == 1))
            continue;
        const float sev = a.severity;
        if (startsWith (a.id, "dyn:") || a.id == "master:headroom" || a.id == "master:lra") put ("comp", sev);
        else if (startsWith (a.id, "eq:") || startsWith (a.id, "roleeq:") || startsWith (a.id, "pair:band"))
        {
            if (a.bandLo >= 0 && a.bandHi <= 8) put ("bass", sev);
            else if (a.bandLo >= 7 && a.bandHi <= 13 && a.mixGainDb < 0) put ("mud", sev);
            else if (a.bandLo >= 16 && a.bandHi <= 23 && a.mixGainDb < 0) put ("harsh", sev);
            else if (a.bandLo >= 24 && a.mixGainDb > 0) put ("air", sev);
        }
        else if (startsWith (a.id, "mono:") || startsWith (a.id, "phase:") || a.id == "stereo:low") put ("mono", sev);
        else if (a.id == "stereo:width" || a.id == "pair:width") put ("width", sev);
        else if (startsWith (a.id, "voice:")) put ("voice", sev);
        else if (startsWith (a.id, "lvl:")) put ("level", sev);
        else if (startsWith (a.id, "master:loudness") || a.id == "master:peak") put ("loud", sev);
        else if (startsWith (a.id, "dist:") || startsWith (a.id, "sum:crowd")) put (startsWith (a.id, "dist:") ? "clip" : "mud", sev);
        else if (startsWith (a.id, "fx:")) put ("space", sev);
        else if (startsWith (a.id, "sc:")) put ("sidechain", sev);
    }
    return out;
}

void LearnLog::add (const LearnEntry& e)
{
    // gleicher Durchlauf (gleicher Zeitstempel und Art) wird ersetzt
    for (auto& x : entries)
        if (std::fabs (x.stamp - e.stamp) < 0.5 && x.kind == e.kind && x.songId == e.songId)
        {
            x = e;
            return;
        }
    entries.push_back (e);
    lastSong = std::max (lastSong, e.songId);
}

std::vector<WeaknessStat> LearnLog::stats() const
{
    // je Song und Art: erster und letzter Durchlauf
    struct Span { const LearnEntry* first = nullptr; const LearnEntry* last = nullptr; };
    std::map<std::pair<int, int>, Span> songs;
    for (auto& e : entries)
    {
        auto& s = songs[{ e.songId, e.kind }];
        if (s.first == nullptr || e.stamp < s.first->stamp) s.first = &e;
        if (s.last == nullptr || e.stamp > s.last->stamp) s.last = &e;
    }
    std::map<std::string, WeaknessStat> m;
    std::set<int> songIds;
    for (auto& kv : songs) songIds.insert (kv.first.first);
    for (auto& kv : songs)
    {
        const auto& sp = kv.second;
        for (auto& c : sp.first->cats)
        {
            auto& st = m[c.first];
            st.id = c.first;
            ++st.songsSeen;
            st.avgSeverity += c.second;
            if (sp.last != sp.first && sp.last->cats.find (c.first) == sp.last->cats.end())
                ++st.fixedCount;
        }
    }
    std::vector<WeaknessStat> out;
    for (auto& kv : m)
    {
        kv.second.avgSeverity /= (float) std::max (1, kv.second.songsSeen);
        kv.second.songsTotal = (int) songIds.size();
        out.push_back (kv.second);
    }
    std::sort (out.begin(), out.end(), [] (const WeaknessStat& a, const WeaknessStat& b)
               { return a.songsSeen != b.songsSeen ? a.songsSeen > b.songsSeen : a.avgSeverity > b.avgSeverity; });
    return out;
}

std::string LearnLog::serialise() const
{
    std::ostringstream o;
    o << "abbassy-lernen 1\n";
    for (auto& e : entries)
    {
        o << "E\t" << (long long) e.stamp << "\t" << e.songId << "\t" << e.kind << "\t" << e.style << "\t";
        bool first = true;
        for (auto& c : e.cats) { o << (first ? "" : ",") << c.first << "=" << c.second; first = false; }
        o << "\n";
    }
    return o.str();
}

LearnLog LearnLog::parse (const std::string& text)
{
    LearnLog log;
    std::istringstream in (text);
    std::string line;
    while (std::getline (in, line))
    {
        if (line.rfind ("E\t", 0) != 0)
            continue;
        std::vector<std::string> f;
        std::string cur;
        for (char ch : line) { if (ch == '\t') { f.push_back (cur); cur.clear(); } else cur += ch; }
        f.push_back (cur);
        if (f.size() < 6)
            continue;
        LearnEntry e;
        e.stamp = std::atof (f[1].c_str());
        e.songId = std::atoi (f[2].c_str());
        e.kind = std::atoi (f[3].c_str());
        e.style = f[4];
        std::istringstream cs (f[5]);
        std::string item;
        while (std::getline (cs, item, ','))
        {
            const auto eq = item.find ('=');
            if (eq != std::string::npos)
                e.cats[item.substr (0, eq)] = (float) std::atof (item.c_str() + eq + 1);
        }
        log.add (e);
    }
    return log;
}

std::string LearnLog::markdown() const
{
    std::ostringstream o;
    o << "# Lernprotokoll (Abbassy Assistant)\n\n";
    o << "Wird automatisch geschrieben. Jeder Abschnitt ist ein Song mit den Schwachstellen im ersten und im letzten Durchlauf.\n\n";
    const auto st = stats();
    if (! st.empty())
    {
        o << "## Wiederkehrende Schwachstellen\n\n";
        for (auto& s : st)
        {
            const auto& w = weaknessInfo (s.id);
            o << "### " << w.title << " (" << s.songsSeen << " von " << s.songsTotal << " Songs";
            if (s.fixedCount > 0) o << ", davon " << s.fixedCount << "x im Lauf des Mixes behoben";
            o << ")\n\n" << w.explain << "\n\n**So machst du es:**\n\n" << w.template_ << "\n\n" << w.practice << "\n\n";
        }
    }
    o << "## Protokoll je Durchlauf\n\n";
    for (auto& e : entries)
    {
        std::time_t t = (std::time_t) e.stamp;
        char buf[32];
        std::tm tmv {};
#ifdef _WIN32
        localtime_s (&tmv, &t);
#else
        localtime_r (&t, &tmv);
#endif
        std::strftime (buf, sizeof buf, "%d.%m.%Y %H:%M", &tmv);
        o << "- " << buf << " · Song " << e.songId << " · " << (e.kind == 0 ? "Mix" : "Master") << " · Stil " << e.style << ": ";
        if (e.cats.empty()) o << "keine Auffälligkeiten";
        bool first = true;
        for (auto& c : e.cats) { o << (first ? "" : ", ") << weaknessInfo (c.first).title; first = false; }
        o << "\n";
    }
    return o.str();
}
} // namespace afg
