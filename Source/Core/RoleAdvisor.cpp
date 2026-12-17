#include <cctype>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include "PluginCatalog.h"

#include "Advisor.h"
#include "Roles.h"

// Hinweise je Rolle (Pegel, Klangfarbe, Kompression), Sidechain und Hall/Delay.
// Alle Texte sind UTF-8. Es ist keine künstliche Intelligenz im Spiel, sondern Regeln plus das, was aus deinen
// aufgenommenen Songs gelernt wurde.
namespace afg
{
namespace
{
// "Shaker" + Name "Shaker 2" -> nur "Shaker 2"; sonst Rolle + "Name"
std::string nameWithLabel (int role, const char* label)
{
    const std::string rn = roleName (role);
    if (label == nullptr || label[0] == 0)
        return rn;
    const std::string lb = label;
    if (lb.rfind (rn, 0) == 0)
        return lb;
    return rn + " \"" + lb + "\"";
}
}

namespace
{
float roundTo (float v, float step) { return std::round (v / step) * step; }

std::string signedFmt (float v, int d = 1) { return (v > 0.0f ? "+" : "") + fmt (v, d); }

double powerOf (float db) { return std::pow (10.0, db / 10.0); }
float dbOf (double p) { return (float) (10.0 * std::log10 (std::max (p, 1.0e-12))); }

float effectiveBpm (float bpm) { return bpm >= 40.0f && bpm <= 300.0f ? bpm : 120.0f; }
std::string tempoNote (float bpm)
{
    return bpm >= 40.0f && bpm <= 300.0f ? "Tempo " + fmt (bpm, 0) + " BPM"
                                         : "Tempo vom Host nicht lesbar, 120 BPM angenommen";
}

float qForOctaves (float bwOct)
{
    const float x = std::pow (2.0f, bwOct);
    return std::sqrt (x) / (x - 1.0f);
}

struct RoleAgg
{
    int role = 0;
    int n = 0;
    const ChannelInfo* main = nullptr;     // lautester Kanal dieser Rolle
    float lufs = -70, tp = -100, lra = 0, lufsL = -70, tpL = -100, lraL = 0, durL = 0, dur = 0;
    BandArray bands = makeBandArray (kDbFloor), bandsL = makeBandArray (kDbFloor);
    std::string name;
};

// Fasst alle Kanäle einer Rolle zusammen. Einzelspuren haben Vorrang vor Gruppen (Gruppen enthalten ja die Spuren).
std::vector<RoleAgg> aggregate (const std::vector<ChannelInfo>& all)
{
    std::vector<RoleAgg> out;
    for (int role = 0; role < kNumRoles; ++role)
    {
        std::vector<const ChannelInfo*> tracks, groups;
        for (auto& c : all)
            if (c.role == role && c.valid && c.durationSec >= 3.0f)
                (c.level == 0 ? tracks : groups).push_back (&c);
        const auto& use = tracks.empty() ? groups : tracks;
        if (use.empty())
            continue;

        RoleAgg a;
        a.role = role;
        a.n = (int) use.size();
        double pl = 0, plL = 0;
        std::array<double, kNumBands> pb {}, pbL {};
        for (auto* c : use)
        {
            if (a.main == nullptr || c->lufs > a.main->lufs) a.main = c;
            pl += powerOf (c->lufs);
            plL += powerOf (c->lufsLong);
            a.tp = std::max (a.tp, c->truePeakDb);
            a.tpL = std::max (a.tpL, c->truePeakLong);
            a.lra = std::max (a.lra, c->lra);
            a.lraL = std::max (a.lraL, c->lraLong);
            a.dur = std::max (a.dur, c->durationSec);
            a.durL = std::max (a.durL, c->durationLong);
            for (size_t b = 0; b < pb.size(); ++b) { pb[b] += powerOf (c->bandDb[b]); pbL[b] += powerOf (c->bandDbLong[b]); }
        }
        a.lufs = dbOf (pl);
        a.lufsL = dbOf (plL);
        for (size_t b = 0; b < pb.size(); ++b) { a.bands[b] = dbOf (pb[b]); a.bandsL[b] = dbOf (pbL[b]); }
        a.name = a.n == 1 ? nameWithLabel (role, a.main->label)
                         : std::string (roleName (role)) + " (" + std::to_string (a.n) + " Kanäle, lautester: " + nameWithLabel (role, a.main->label) + ")";
        out.push_back (a);
    }
    return out;
}

// Typische Spitze-minus-Lautheit (PLR) je Rolle, solange noch nichts aus deinen Songs gelernt ist
float defaultPlr (int role)
{
    switch (role)
    {
        case RoleVocal: return 11.0f;
        case RoleBacking: return 10.5f;
        case RoleBass: return 9.0f;
        case Role808: return 8.0f;
        case RoleKick: return 13.0f;
        case RoleSnare: return 14.0f;
        case RoleHiHat: case RoleOpenHat: case RoleCrash: return 14.0f;
        case RoleDrumsAll: return 12.0f;
        case RolePercAll: case RoleTabla: case RoleDholak: case RoleDhol: case RoleDarbuka: case RoleConga:
        case RoleDaira: case RoleTambourine: case RoleToms: return 14.0f;
        case RoleReverbReturn: return 12.0f;
        default: return 12.0f;
    }
}

bool isRhythmic (int r)
{
    return r == RoleKick || r == RoleSnare || r == RoleBass || r == Role808 || r == RoleToms || roleIsParallelCandidate (r)
        || r == RoleHiHat || r == RoleOpenHat || r == RoleDaira || r == RoleTambourine || r == RoleCrash;
}

std::string pct (double v) { return fmt ((float) (v * 100.0), 0) + " %"; }
} // namespace

// ---------------------------------------------------------------------------------------------
CompSettings compressorFor (int role, float peakDb, float reductionDb, float bpm, bool parallel)
{
    CompSettings c;
    c.parallel = parallel;
    const float beat16 = 60000.0f / effectiveBpm (bpm) / 4.0f;      // Länge einer 16tel-Note in ms

    // Grundwerte je Rolle
    switch (role)
    {
        case RoleVocal:    c.ratio = 3.0f; c.attackMs = 12.0f; c.releaseMs = 80.0f; c.kneeDb = 6.0f; break;
        case RoleBacking:  c.ratio = 3.0f; c.attackMs = 18.0f; c.releaseMs = 100.0f; c.kneeDb = 6.0f; break;
        case RoleBass:     c.ratio = 4.0f; c.attackMs = 25.0f; c.releaseMs = 100.0f; c.kneeDb = 4.0f; break;
        case Role808:      c.ratio = 3.0f; c.attackMs = 30.0f; c.releaseMs = 120.0f; c.kneeDb = 3.0f; break;
        case RoleKick:     c.ratio = 4.0f; c.attackMs = 18.0f; c.releaseMs = 60.0f; c.kneeDb = 2.0f; break;
        case RoleSnare:    c.ratio = 4.0f; c.attackMs = 10.0f; c.releaseMs = 70.0f; c.kneeDb = 3.0f; break;
        case RoleToms:     c.ratio = 4.0f; c.attackMs = 15.0f; c.releaseMs = 80.0f; c.kneeDb = 3.0f; break;
        case RoleHiHat: case RoleOpenHat: case RoleCrash:
                           c.ratio = 2.0f; c.attackMs = 6.0f; c.releaseMs = 60.0f; c.kneeDb = 3.0f; break;
        case RoleDrumsAll: case RolePercAll:
                           c.ratio = 2.0f; c.attackMs = 30.0f; c.releaseMs = 90.0f; c.kneeDb = 4.0f; break;
        case RoleTabla: case RoleDholak: case RoleDhol: case RoleDarbuka: case RoleConga: case RoleDaira: case RoleTambourine:
                           c.ratio = 3.0f; c.attackMs = 9.0f; c.releaseMs = 70.0f; c.kneeDb = 3.0f; break;
        default:           c.ratio = 2.5f; c.attackMs = 25.0f; c.releaseMs = 150.0f; c.kneeDb = 6.0f; break;
    }
    // Release so wählen, dass der Kompressor vor dem nächsten Schlag wieder offen ist
    if (isRhythmic (role))
        c.releaseMs = std::clamp (std::min (c.releaseMs, 0.8f * beat16 * (role == RoleBass || role == Role808 ? 2.0f : 1.0f)), 40.0f, 160.0f);

    const float g = std::clamp (reductionDb, 1.0f, 12.0f);
    if (parallel)
    {
        // Parallel: hart und schnell komprimieren, dann unter das Original mischen. Das hebt Körper und Sustain an.
        c.ratio = 8.0f;
        c.attackMs = 3.0f;
        c.releaseMs = std::clamp (0.5f * beat16, 40.0f, 80.0f);
        c.kneeDb = 0.0f;
        const float deepGr = 12.0f;
        c.thresholdDb = roundTo (peakDb - deepGr * c.ratio / (c.ratio - 1.0f), 0.5f);
        c.makeupDb = roundTo (0.5f * deepGr, 0.5f);
        c.mixPct = std::clamp (roundTo (20.0f + 5.0f * g, 5.0f), 30.0f, 50.0f);
        return c;
    }

    c.thresholdDb = roundTo (peakDb - g * c.ratio / (c.ratio - 1.0f), 0.5f);
    c.makeupDb = roundTo (0.5f * g, 0.5f);
    return c;
}

std::string pairReason (int trig, int target)
{
    auto isBass = [] (int r) { return r == RoleBass || r == Role808; };
    if (trig == RoleKick && target == RoleBass)
        return "Kick und Bass teilen sich den Bereich 40 bis 100 Hz. Die Kick bekommt den Vorrang, weil sie kurz ist; der Bass darf danach sofort zurückkommen, deshalb kurzes Release.";
    if (trig == RoleKick && target == Role808)
        return "Kick und 808 liegen fast im gleichen Ton- und Zeitbereich. Beim 808 ist das Ducken nötig, sonst addieren sich beide zu einem Brei im Tiefbass; Release etwas länger als beim normalen Bass.";
    if (trig == RoleTabla && isBass (target))
        return "Die Tabla hat ihren Schlag und die Resonanz (Bayan) im Bass-Bereich. Ein kurzes Ducken lässt den Schlag durch, ohne dass der Bass sichtbar pumpt.";
    if (trig == RoleDholak && isBass (target))
        return "Der Bayan (tiefe Seite) der Dholak liegt im Bass-Bereich. Ducke den Bass nur leicht (2 bis 3 dB), damit die Dholak sich durchsetzt, aber der Bass trägt.";
    if (trig == RoleVocal)
        return "Die Stimme soll vor der Begleitung stehen. Weniger Reduktion (2 bis 3 dB) und weiches Knie, damit man das Ducken nicht hört.";
    return "Das Ducken schafft Platz genau dann, wenn der Auslöser spielt, und lässt die Spur sonst unverändert. Ein normaler EQ würde den Platz dauerhaft wegnehmen.";
}

std::string describe (const CompSettings& c)
{
    // Drei kurze Zeilen, damit nichts mitten in einem Wert umbricht
    std::string s = "Threshold " + fmt (c.thresholdDb, 1) + " dB  ·  Ratio " + fmt (c.ratio, c.ratio == std::floor (c.ratio) ? 0 : 1)
                  + ":1  ·  Attack " + fmt (c.attackMs, 0) + " ms\nRelease " + fmt (c.releaseMs, 0) + " ms  ·  Knee "
                  + fmt (c.kneeDb, 0) + " dB  ·  Makeup " + signedFmt (c.makeupDb, 1) + " dB";
    if (c.parallel)
        s += "\nAnteil " + fmt (c.mixPct, 0) + " %  (Mix-Regler)";
    if (hasInstalledPlugin ("Pro-C"))
        s += std::string ("\nFabFilter Pro-C 2: Makeup = oberer Regler neben AUTO GAIN (Auto Gain AUS, Wert in dB), Mix = Zahl unten links (nur in %), ")
           + "Output nicht zusätzlich ändern, Input Level auf 0 dB lassen.";
    return s;
}

// ---------------------------------------------------------------------------------------------
std::vector<RoleStat> measureRoleStats (const std::vector<ChannelInfo>& channels, const Snapshot& masterLong)
{
    std::vector<RoleStat> out;
    if (! masterLong.valid)
        return out;
    for (auto& a : aggregate (channels))
    {
        if (a.durL < 20.0f)
            continue;
        RoleStat r;
        r.role = a.role;
        r.count = 1;
        r.relLevelDb = a.lufsL - masterLong.lufs;
        r.plr = a.tpL - a.lufsL;
        r.lra = a.lraL;
        r.norm = normalisedBands (a.bandsL);
        out.push_back (r);
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
void adviseRoles (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels, const Profile* profile, float bpm)
{
    if (! master.valid || ! rep.enoughData)
        return;
    const auto aggs = aggregate (channels);
    const std::string tempo = tempoNote (bpm);

    for (auto& a : aggs)
    {
        if (a.dur < 10.0f)
            continue;
        // Gelernte Werte plus Instrument-Referenzen (z. B. das Klavier aus einem Referenzsong)
        RoleStat statCopy;
        const RoleStat* stat = nullptr;
        bool haveLevel = false;
        if (profile != nullptr && profile->effectiveRole (a.role, statCopy))
        {
            stat = &statCopy;
            const auto* base = profile->findRole (a.role);
            haveLevel = base != nullptr && base->count > 0;
        }
        const bool learned = stat != nullptr && stat->count > 0;
        const int slot = a.main->slot;
        const float trim = a.n == 1 ? a.main->trimDb : 0.0f;
        const std::string where = a.n == 1 ? "Pegel-Regler im Abbassy Connector dieses Kanals"
                                           : "Pegel des lautesten Kanals dieser Rolle (" + std::string (a.main->label[0] ? a.main->label : "ohne Namen") + ")";

        // ---- Pegel gegenüber dem ganzen Mix ----------------------------------------------------
        if (learned && haveLevel)
        {
            const float rel = a.lufs - master.lufs;
            const float delta = stat->relLevelDb - rel;
            const float tol = a.role == RoleReverbReturn || a.role == RoleFx ? 3.0f : 1.5f;
            if (std::fabs (delta) > tol)
            {
                const float change = roundTo (delta, 0.5f);
                Advice v;
                v.area = Advice::Area::Mix;
                v.id = "lvl:" + std::to_string (a.role);
                v.track = a.name;
                v.tool = "Pegel";
                v.slot = slot;
                v.severity = std::fabs (delta) * 4.0f;
                v.action = a.name + " " + fmt (std::fabs (change), 1) + " dB " + (change > 0 ? "lauter" : "leiser");
                v.detail = where + ": " + (a.n == 1 ? fmt (trim, 1) + " dB → " + fmt (trim + change, 1) + " dB" : signedFmt (change, 1) + " dB");
                v.why = "In deinen " + std::to_string (stat->count) + " aufgenommenen Vorbild-Mixen liegt " + roleName (a.role) + " im Schnitt "
                      + fmt (stat->relLevelDb, 1) + " LU zur Gesamtlautheit, in diesem Mix " + fmt (rel, 1) + " LU. Differenz: "
                      + signedFmt (delta, 1) + " dB.";
                rep.advice.push_back (v);
            }
        }

        // ---- Klangfarbe gegenüber dem Gelernten --------------------------------------------------
        if (learned)
        {
            const BandArray norm = normalisedBands (a.bands);
            float peakBand = -200.0f;
            for (float x : a.bands) peakBand = std::max (peakBand, x);
            std::array<float, kNumBands> d {};
            std::vector<float> mids;
            for (int b = kNormLo; b <= kNormHi; ++b)
            {
                d[(size_t) b] = norm[(size_t) b] - stat->norm[(size_t) b];
                mids.push_back (d[(size_t) b]);
            }
            std::sort (mids.begin(), mids.end());
            const float med = 0.5f * (mids[(mids.size() - 1) / 2] + mids[mids.size() / 2]);
            for (int b = 0; b < kNumBands; ++b)
                d[(size_t) b] = norm[(size_t) b] - stat->norm[(size_t) b] - med;

            const float tol = 3.5f;
            int bestLo = -1, bestHi = -1;
            double bestW = 0.0;
            int b = 0;
            while (b < kNumBands)
            {
                const bool audible = a.bands[(size_t) b] > peakBand - 40.0f;
                if (! audible || std::fabs (d[(size_t) b]) <= tol) { ++b; continue; }
                const bool pos = d[(size_t) b] > 0;
                int e = b;
                double w = 0.0;
                while (e < kNumBands && a.bands[(size_t) e] > peakBand - 40.0f && std::fabs (d[(size_t) e]) > tol && (d[(size_t) e] > 0) == pos)
                {
                    w += std::fabs (d[(size_t) e]) - tol;
                    ++e;
                }
                if (w > bestW) { bestW = w; bestLo = b; bestHi = e - 1; }
                b = e;
            }
            if (bestLo >= 0)
            {
                double ms = 0, ws = 0, lsum = 0;
                for (int k = bestLo; k <= bestHi; ++k)
                {
                    ms += d[(size_t) k];
                    const double w = std::fabs (d[(size_t) k]);
                    ws += w; lsum += w * std::log (kBandCenters[k]);
                }
                const float meanD = (float) (ms / (bestHi - bestLo + 1));
                const float centre = (float) std::exp (lsum / std::max (ws, 1e-9));
                const float gain = std::clamp (roundTo (-0.75f * meanD, 0.5f), -6.0f, 6.0f);
                if (std::fabs (gain) >= 1.0f)
                {
                    bool dup = false;
                    for (auto& o : rep.advice)
                        if (o.tool == "EQ" && o.slot == slot && o.bandLo <= bestHi && o.bandHi >= bestLo) dup = true;
                    if (! dup)
                    {
                        const float bw = std::max (0.67f, (bestHi - bestLo + 1) / 3.0f);
                        Advice e;
                        e.area = Advice::Area::Mix;
                        e.id = "roleeq:" + std::to_string (a.role) + ":" + std::to_string (bestLo) + "-" + std::to_string (bestHi);
                        e.track = a.name; e.tool = "EQ"; e.slot = slot;
                        e.bandLo = bestLo; e.bandHi = bestHi;
                        e.shape = "Bell"; e.freqHz = centre; e.q = qForOctaves (bw); e.mixGainDb = gain; e.meanDiffDb = meanD;
                        e.severity = (float) bestW * 1.5f;
                        e.action = "Auf " + a.name + ": Bell " + signedFmt (gain, 1) + " dB bei " + fmtFreq (centre) + ", Q " + fmt (e.q, 1);
                        e.why = a.name + " liegt zwischen " + fmtFreq (kBandCenters[bestLo] / 1.122f) + " und " + fmtFreq (kBandCenters[bestHi] * 1.122f)
                              + " im Schnitt " + signedFmt (meanD, 1) + " dB neben dem, was bei dieser Rolle in deinen " + std::to_string (stat->count)
                              + " Vorbild-Mixen typisch ist.";
                        rep.advice.push_back (e);
                    }
                }
            }
        }

        // ---- Dynamik und Kompression ---------------------------------------------------------------
        if (a.role != RoleReverbReturn && a.tp > -90.0f && a.lufs > -60.0f)
        {
            const float plr = a.tp - a.lufs;
            const float target = learned ? stat->plr : defaultPlr (a.role);
            const float diff = plr - target;
            const float trigger = learned ? 2.5f : 4.0f;
            if (diff > trigger)
            {
                const float g = std::clamp (roundTo (0.8f * diff, 0.5f), 2.0f, 8.0f);
                const bool parallel = roleIsParallelCandidate (a.role) && g >= 3.0f;
                const auto cs = compressorFor (a.role, a.tp - trim, g, bpm, parallel);
                Advice v;
                v.area = Advice::Area::Mix;
                v.id = "dyn:" + std::to_string (a.role);
                v.track = a.name; v.tool = parallel ? "Parallel-Kompressor" : "Kompressor"; v.slot = slot;
                v.severity = diff * 2.5f;
                v.action = std::string (parallel ? "Parallel komprimieren: " : "Komprimieren: ") + a.name;
                v.detail = describe (cs);
                v.why = "Die Spitzen von " + a.name + " ragen " + fmt (plr, 1) + " dB über die durchschnittliche Lautstärke heraus ("
                      + (learned ? "bei deinen Vorbild-Mixen etwa " : "üblich sind etwa ") + fmt (target, 1) + " dB). "
                      + "Das heißt: Einzelne Anschläge sind deutlich lauter als der Rest. Der Klang wirkt dadurch unruhig und lässt wenig Platz für andere Instrumente. "
                      + "Der Kompressor soll die lautesten Spitzen (aktuell " + fmt (a.tp, 1) + " dBTP) um etwa " + fmt (g, 1) + " dB senken. "
                      + "Der Threshold, also die Schwelle, ist so berechnet, dass genau diese Spitzen erwischt werden und leisere Stellen unberührt bleiben. "
                      + "Die Ratio bestimmt, wie stark das Signal über der Schwelle gebremst wird. "
                      + "Attack und Release passen zu " + tempo + ", damit der Kompressor im Takt arbeitet. "
                      + (parallel ? "Parallel bedeutet: Du mischst eine stark komprimierte Kopie zum Original dazu. So bleiben die Anschläge knackig, und Körper und Sustain werden lauter. "
                                  : "Das Makeup hebt die Lautstärke danach wieder an, etwa um die Hälfte der Reduktion. Prüfe danach die Lautheit mit dem Pegel-Regler. ")
                      + "Höre danach gegen: Wirkt es flacher, als du es magst, nimm die Reduktion zurück, also Threshold höher oder Ratio kleiner.";
                rep.advice.push_back (v);
            }
            else if (learned && diff < -3.0f)
            {
                Advice v;
                v.area = Advice::Area::Mix;
                v.id = "dyn:" + std::to_string (a.role);
                v.track = a.name; v.tool = "Kompressor"; v.slot = slot;
                v.severity = -diff * 1.5f;
                v.action = a.name + " weniger stark komprimieren";
                v.detail = "Threshold etwa " + fmt (std::min (6.0f, -diff), 1) + " dB höher oder Ratio kleiner, Attack etwas länger";
                v.why = a.name + " ist platter als in deinen Vorbild-Mixen: Die Spitzen ragen nur " + fmt (plr, 1) + " dB heraus, bei dir sind es sonst etwa "
                      + fmt (target, 1) + " dB (aus " + std::to_string (stat->count) + " Mixen). "
                      + "Das heißt, der Kanal ist stärker komprimiert, als du es sonst magst, und verliert dadurch Lebendigkeit und Anschlag. "
                      + "Hebe den Threshold etwas an oder senke die Ratio, dann kommen die Spitzen wieder durch. "
                      + "Ein längerer Attack lässt zusätzlich den Anschlag des Instruments durch. Höre gegen, bis es wieder so lebendig klingt wie in deinen Referenzen.";
                rep.advice.push_back (v);
            }
        }
    }

    if (profile == nullptr || profile->roleStats.empty())
    {
        if (! aggs.empty())
        {
            Advice v;
            v.area = Advice::Area::Idea;
            v.id = "idea:learnroles";
            v.tool = "Lernen"; v.severity = 1.0f;
            v.action = "Mix als Vorbild aufnehmen";
            v.why = "Dein Profil kennt noch keine Pegel und Klangfarben je Instrument. Wenn dir ein Mix gefällt, nimm ihn im Reiter Profile mit \"Mix als Vorbild aufnehmen\" auf. "
                    "Dann sage ich dir danach zum Beispiel, wenn die Kick 2 dB zu leise ist oder die Snare stärker komprimiert werden sollte.";
            rep.advice.push_back (v);
        }
    }
}

// ---------------------------------------------------------------------------------------------
void adviseSidechain (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels,
                      const std::vector<ChannelTimeline>& timelines, float bpm)
{
    if (! master.valid || ! rep.enoughData)
        return;

    struct Rule { int trigger; std::vector<int> targets; int group; };
    const std::vector<Rule> rules = {
        { RoleKick, { RoleBass, Role808 }, 0 },
        { RoleVocal, { RoleHarmonium, RoleRubab, RoleAfghan, RoleGuitar, RolePiano, RoleSynth, RoleStrings, RoleReverbReturn }, 2 } };
    const int groupBandLo[kTlGroups] = { 0, 7, 13, 20 }, groupBandHi[kTlGroups] = { 6, 12, 19, 28 };
    const char* groupText[kTlGroups] = { "Tiefbass und Bass (unter etwa 110 Hz)", "untere Mitten (etwa 110 bis 450 Hz)",
                                         "Mitten (etwa 450 Hz bis 2,2 kHz)", "Höhen (über 2,2 kHz)" };

    auto timelineOf = [&] (int slot) -> const ChannelTimeline*
    {
        for (auto& t : timelines) if (t.slot == slot) return &t;
        return nullptr;
    };

    struct Pair { const ChannelInfo* trig; const ChannelInfo* target; int group; double overlap, severity; };
    std::vector<Pair> found;
    const float beat16 = 60000.0f / effectiveBpm (bpm) / 4.0f;

    for (auto& rule : rules)
    {
        for (auto& tc : channels)
        {
            if (tc.role != rule.trigger || ! tc.valid || tc.level != 0) continue;
            const auto* tt = timelineOf (tc.slot);
            if (tt == nullptr || tt->bins.size() < 80) continue;
            for (auto& gc : channels)
            {
                if (std::find (rule.targets.begin(), rule.targets.end(), gc.role) == rule.targets.end() || ! gc.valid || &gc == &tc) continue;
                const auto* gt = timelineOf (gc.slot);
                if (gt == nullptr || gt->bins.size() < 80) continue;

                // Anteil beider Kanäle am Frequenzbereich des gesamten Mixes
                double mp = 0, tp = 0, gp = 0;
                for (int b = groupBandLo[rule.group]; b <= groupBandHi[rule.group]; ++b)
                {
                    mp += powerOf (master.bandDb[(size_t) b]);
                    tp += powerOf (tc.bandDb[(size_t) b]);
                    gp += powerOf (gc.bandDb[(size_t) b]);
                }
                const double shareT = tp / std::max (mp, 1e-30), shareG = gp / std::max (mp, 1e-30);
                if (shareT < 0.10 || shareG < 0.10) continue;

                // Gemeinsame Abschnitte
                std::map<int, float> a, b;
                for (auto& x : tt->bins) a[x.id] = x.db[rule.group];
                for (auto& x : gt->bins) b[x.id] = x.db[rule.group];
                auto percentile = [] (std::vector<float> v, double q) { std::sort (v.begin(), v.end()); return v[(size_t) (q * (double) (v.size() - 1))]; };
                std::vector<float> va, vb;
                for (auto& kv : a) if (b.count (kv.first)) { va.push_back (kv.second); vb.push_back (b[kv.first]); }
                if (va.size() < 80) continue;
                const float ta = std::max (percentile (va, 0.9), -70.0f) - 12.0f, tb = std::max (percentile (vb, 0.9), -70.0f) - 12.0f;
                int actA = 0, both = 0;
                for (size_t i = 0; i < va.size(); ++i)
                {
                    const bool xa = va[i] > ta, xb = vb[i] > tb;
                    actA += xa ? 1 : 0;
                    both += (xa && xb) ? 1 : 0;
                }
                if (actA < 12) continue;
                const double overlap = (double) both / (double) actA;
                if (overlap < 0.45) continue;
                found.push_back ({ &tc, &gc, rule.group, overlap, 5.0 + 8.0 * overlap + 10.0 * std::min (shareT, shareG) });
            }
        }
    }

    std::sort (found.begin(), found.end(), [] (const Pair& x, const Pair& y) { return x.severity > y.severity; });
    int emitted = 0;
    std::set<int> usedTargets;
    for (auto& p : found)
    {
        if (emitted >= 3 || usedTargets.count (p.target->slot)) continue;
        usedTargets.insert (p.target->slot);
        ++emitted;

        const bool voice = p.trig->role == RoleVocal;
        const std::string trig = nameWithLabel (p.trig->role, p.trig->label);
        const std::string tgt = nameWithLabel (p.target->role, p.target->label);

        const float ratio = voice ? 2.0f : 4.0f;
        const float attack = voice ? 10.0f : (p.group == 0 ? 3.0f : 5.0f);
        const float release = std::clamp (voice ? beat16 * 1.2f : beat16 * 0.8f, 60.0f, 200.0f);
        const float startThr = roundTo (p.trig->truePeakDb - (voice ? 5.0f : 8.0f), 0.5f);

        Advice v;
        v.area = Advice::Area::Idea;
        v.id = "sc:" + std::to_string (p.trig->role) + "-" + std::to_string (p.target->role) + ":" + std::to_string (p.group);
        v.track = tgt; v.tool = "Sidechain"; v.slot = p.target->slot;
        v.severity = (float) p.severity;
        v.action = tgt + " per Sidechain von " + trig + " ducken";
        const bool lowPair = p.group == 0;
        v.detail = "Auslöser (Sidechain-Eingang): " + trig + "  ·  gedrückt wird: " + tgt
                 + "\nThreshold Startwert " + fmt (startThr, 1) + " dB  ·  Ratio " + fmt (ratio, 0) + ":1  ·  Attack " + fmt (attack, 0) + " ms"
                 + "\nRelease " + fmt (release, 0) + " ms  ·  Knee " + (voice ? "6" : "0") + " dB  ·  Ziel: " + (voice ? "2 bis 3" : "3 bis 6")
                 + " dB Gain Reduction"
                 + "\nSidechain-Filter: Hochpass " + (lowPair ? "60" : "150") + " Hz  ·  Anteil (Mix) 100 %"
                 + (voice ? "  ·  besser als Dynamik-EQ nur bei 500 Hz bis 2 kHz" : "");
        v.why = trig + " und " + tgt + " spielen in " + pct (p.overlap) + " der Zeit gleichzeitig im Bereich " + groupText[p.group]
              + " und beide tragen dort deutlich zum Gesamtmix bei. Wenn beide zusammen laufen, verdecken sie sich gegenseitig"
              + (p.group == 0 ? " und fressen Headroom im Tiefbass." : " und die Verständlichkeit leidet.")
              + " In FL Studio: Sende den Kanal von " + trig + " per Send auf den Kanal von " + tgt + " und stelle im Kompressor dort den Sidechain-Eingang auf diesen Kanal. "
              + (voice ? "Besser noch als Multiband- oder Dynamic-EQ nur im Bereich 500 Hz bis 2 kHz. " : "") + "Release passt zu " + tempoNote (bpm) + ". "
              + pairReason (p.trig->role, p.target->role);
        rep.advice.push_back (v);
    }
}

// ---------------------------------------------------------------------------------------------
void adviseEffects (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels, const Profile* profile, float bpm)
{
    if (! master.valid || ! rep.enoughData)
        return;
    const auto aggs = aggregate (channels);
    const RoleAgg* fx = nullptr;
    for (auto& a : aggs) if (a.role == RoleReverbReturn) fx = &a;

    if (fx == nullptr)
    {
        if (aggs.size() >= 3)
        {
            Advice v;
            v.area = Advice::Area::Idea;
            v.id = "fx:none"; v.tool = "Hall / Delay"; v.severity = 1.5f;
            v.action = "Hall oder Delay messen lassen";
            v.why = "Ich sehe noch keinen Hall- oder Delay-Rückweg. Wenn du Hall oder Delay über einen eigenen Kanal im Mixer fährst, setze dort einen Abbassy Connector mit der Rolle "
                    "\"Hall / Delay (Return)\". Dann kann ich Menge, Hoch- und Tiefpass und das Ducken von der Stimme vorschlagen.";
            rep.advice.push_back (v);
        }
        return;
    }

    const bool learned = profile != nullptr && profile->findRole (RoleReverbReturn) != nullptr;
    const float rel = fx->lufs - master.lufs;
    const int slot = fx->main->slot;

    if (! learned && rel > -12.0f)
    {
        const float change = roundTo (-12.0f - rel - 3.0f, 0.5f);
        Advice v;
        v.area = Advice::Area::Mix; v.id = "fx:level"; v.track = fx->name; v.tool = "Hall / Delay"; v.slot = slot;
        v.severity = (rel + 12.0f) * 3.0f + 4.0f;
        v.action = "Hall/Delay-Anteil um " + fmt (-change, 1) + " dB senken";
        v.detail = "Return-Pegel (Pegel-Regler im Connector oder Send-Pegel): " + signedFmt (change, 1) + " dB";
        v.why = "Der Rückweg liegt " + fmt (rel, 1) + " LU zum Gesamtmix. Üblich sind etwa 15 bis 25 LU darunter, sonst klingt der Mix verwaschen und die Stimme verliert Nähe. "
                "Sobald du einen Mix als Vorbild aufnimmst, vergleiche ich mit deinem eigenen Wert.";
        rep.advice.push_back (v);
    }

    // Tiefen und Höhen im Rückweg
    double all = 0, low = 0, high = 0;
    for (int b = 0; b < kNumBands; ++b)
    {
        const double p = powerOf (fx->bands[(size_t) b]);
        all += p;
        if (b <= 10) low += p;
        if (b >= 25) high += p;
    }
    if (all > 0 && low / all > 0.25)
    {
        Advice v;
        v.area = Advice::Area::Mix; v.id = "fx:hp"; v.track = fx->name; v.tool = "EQ"; v.slot = slot;
        v.severity = (float) (low / all) * 20.0f;
        v.action = "Auf " + fx->name + ": Hochpass bei 250 Hz";
        v.why = pct (low / all) + " der Energie des Rückwegs liegt unter 280 Hz. Hall und Delay in den Tiefen machen den Mix matschig und kosten Headroom. "
                "Ein Hochpass bei 200 bis 300 Hz hält den Raum sauber.";
        rep.advice.push_back (v);
    }
    if (all > 0 && high / all > 0.10)
    {
        Advice v;
        v.area = Advice::Area::Mix; v.id = "fx:lp"; v.track = fx->name; v.tool = "EQ"; v.slot = slot;
        v.severity = (float) (high / all) * 15.0f;
        v.action = "Auf " + fx->name + ": Tiefpass bei 8 kHz";
        v.why = pct (high / all) + " der Energie des Rückwegs liegt über 8 kHz. Zischelnder Hall klingt hart und lenkt von der Stimme ab. Ein Tiefpass zwischen 6 und 9 kHz macht ihn weicher.";
        rep.advice.push_back (v);
    }

    // Zeitwerte aus dem Tempo
    {
        const float b = effectiveBpm (bpm);
        const float beat = 60000.0f / b;
        Advice v;
        v.area = Advice::Area::Idea; v.id = "fx:timing"; v.track = fx->name; v.tool = "Hall / Delay"; v.severity = 2.0f;
        v.action = "Zeitwerte passend zum Tempo";
        v.detail = "Delay: 1/4 = " + fmt (beat, 0) + " ms  ·  1/8 = " + fmt (beat / 2.0f, 0) + " ms  ·  1/8 punktiert = " + fmt (beat * 0.75f, 0)
                 + " ms\nHall: Pre-Delay " + fmt (std::clamp (beat / 16.0f, 15.0f, 40.0f), 0) + " ms  ·  Decay " + fmt (2.0f * beat / 1000.0f, 1)
                 + " s  ·  Size mittel (40 bis 60 %)  ·  Diffusion 70 %\nDamping / High-Cut 7 kHz  ·  Low-Cut 200 Hz  ·  Early Reflections leise  ·  Mix/Wet 100 % (Return)"
                 + "\nDelay: Feedback 25 %  ·  Filter 4 bis 6 kHz  ·  Mix 100 % (Return)"
                 + "\nValhalla Room: Predelay, Decay, Size, Diff, HighCut, LowCut  ·  Fruity Reverb 2: Predelay, Room size, Diffusion, Decay, Low cut, High cut, Dry/Wet  ·  Fruity Delay 3: Time, Feedback, Cutoff";
        v.why = "Delay-Zeiten im Takt verschmelzen mit dem Rhythmus, statt ihn zu stören. Ein kurzes Pre-Delay hält die Stimme vor dem Hall, und ein Decay von etwa zwei Schlägen "
                "klingt aus, bevor die nächste Zeile beginnt (" + tempoNote (bpm) + "). Das sind Startwerte zum Hören.";
        rep.advice.push_back (v);
    }
}

// ---------------------------------------------------------------------------------------------
namespace
{
bool startsWith (const std::string& s, const char* p) { return s.rfind (p, 0) == 0; }

std::string firstSentence (const std::string& s, size_t maxLen)
{
    size_t end = s.find (". ");
    std::string out = end == std::string::npos ? s : s.substr (0, end + 1);
    if (out.size() > maxLen)
    {
        out.resize (maxLen);
        const auto sp = out.find_last_of (' ');
        if (sp != std::string::npos && sp > maxLen / 2)
            out.resize (sp);
        out += "...";
    }
    return out;
}

void polish (Advice& a)
{
    a.headline = a.action;
    a.fix.clear();
    a.more = a.why;
    if (a.tool == "Sidechain")
        a.more += " Warum Sidechain und kein normaler EQ: Der EQ nimmt den Platz dauerhaft weg, der Sidechain nur dann, wenn der Auslöser wirklich spielt. Wenn beide Spuren dauernd gleichzeitig klingen, ist ein EQ (Platz zuweisen) die bessere Wahl; bei kurzen Schlägen wie Kick oder Tabla ist Sidechain besser.";
    else if (a.tool == "Dynamischer EQ")
        a.more += " Warum dynamischer EQ und kein statischer: Der Eingriff passiert nur, wenn die Stimme singt, sonst bleibt die Begleitung voll. Ein statischer EQ würde die Begleitung immer dünner machen.";
    else if (a.tool == "Kompressor" || a.tool == "Parallel-Kompressor")
        a.more += " Warum Kompressor: Er verkleinert die Unterschiede zwischen leisen und lauten Stellen, das macht die Spur dichter und stabiler. Parallelkompression (Mix 25 bis 35 %) ist besser, wenn die Spitzen erhalten bleiben sollen und nur die leisen Anteile hochkommen sollen.";
    else if (a.tool == "Hall / Delay")
        a.more += " Warum ein Rückweg (Return): Mehrere Spuren teilen sich einen Raum, das klingt zusammenhängend. Hall direkt in jede Spur würde mehr Rechenleistung kosten und den Raum uneinheitlich machen.";
    else if (a.tool == "Stereo")
        a.more += " Warum Stereo-Eingriff: Breite entsteht aus Unterschieden zwischen links und rechts; zu viel davon verschwindet in Mono (Handy, Strandbox). Breite deshalb nur in den Höhen.";

    std::string body = a.action, who = a.track;
    if (startsWith (body, "Auf "))
    {
        const auto colon = body.find (": ");
        if (colon != std::string::npos)
        {
            who = body.substr (4, colon - 4);
            body = body.substr (colon + 2);
        }
    }
    const bool isEq = startsWith (body, "Bell") || startsWith (body, "Low-Shelf") || startsWith (body, "High-Shelf")
                      || startsWith (body, "Hochpass") || startsWith (body, "Tiefpass");
    if (isEq)
    {
        if (who.empty()) who = "Summe";
        bool cut = false;   // Vorzeichen des ersten dB-Werts entscheidet (nicht der Bindestrich in "Low-Shelf")
        for (size_t i = 0; i + 1 < body.size(); ++i)
            if ((body[i] == '-' || body[i] == '+') && std::isdigit ((unsigned char) body[i + 1]))
            {
                cut = body[i] == '-';
                break;
            }
        if (startsWith (body, "Hochpass") || startsWith (body, "Tiefpass"))
            cut = false;
        const bool filter = startsWith (body, "Hochpass") || startsWith (body, "Tiefpass");
        a.headline = who + ": " + (filter ? (startsWith (body, "Hochpass") ? "Hochpass setzen" : "Tiefpass setzen") : (cut ? "EQ absenken" : "EQ anheben"));
        a.fix = body;
    }
    else if (startsWith (a.action, "Limiter-Gain"))
    {
        a.headline = "Master: Limiter-Gain anpassen";
        a.fix = a.action;
    }
    else if (startsWith (a.action, "Ceiling auf"))
    {
        a.headline = "Master: Ceiling setzen";
        a.fix = a.action;
    }
    else if (! a.detail.empty())
        a.fix = a.detail;

    a.brief = firstSentence (a.why, 130);
    if (! a.shape.empty() && std::fabs (a.meanDiffDb) > 0.05f)
    {
        char buf[160];
        std::snprintf (buf, sizeof buf, "Dort ist dein Mix im Schnitt %.1f dB %s als deine Referenzen.", (double) std::fabs (a.meanDiffDb),
                       a.meanDiffDb > 0 ? "lauter" : "leiser");
        for (char* p = buf; *p; ++p) if (*p == '.' && p[1] >= '0' && p[1] <= '9') *p = ',';
        a.brief = buf;
    }
    if (a.more == a.brief)
        a.more.clear();
}
}

void finishReport (Report& rep)
{
    std::set<std::string> seen;
    std::vector<Advice> out;
    for (auto& a : rep.advice)
    {
        const std::string key = a.tool + "|" + a.track + "|" + a.action;
        if (! seen.insert (key).second || ! seen.insert ("id|" + a.id).second)
            continue;
        out.push_back (a);
    }
    rep.advice = std::move (out);
    for (auto& a : rep.advice)
    {
        polish (a);
        if (! a.isGood)
        {
            const auto kind = kindOfAdvice (a.tool, a.shape, a.action);
            a.recommend = recommendTool (kind);
        }
    }
    std::stable_sort (rep.advice.begin(), rep.advice.end(),
                      [] (const Advice& x, const Advice& y) { return x.severity > y.severity; });
}

void problemLevels (const std::vector<Advice>& open, uint8_t* out)
{
    for (int i = 0; i < kHubSlots; ++i)
        out[i] = 0;
    for (auto& a : open)
    {
        if (a.isGood || a.slot < 0 || a.slot >= kHubSlots)
            continue;
        const int level = (int) std::clamp (80.0f + a.severity * 6.0f, 80.0f, 255.0f);
        out[a.slot] = (uint8_t) std::max<int> (out[a.slot], level);
    }
}
} // namespace afg
