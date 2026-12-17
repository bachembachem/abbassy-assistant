#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "Advisor.h"
#include "PluginCatalog.h"
#include "Roles.h"

// Stimme gegen Mix, Gelerntes aus Vorher/Nachher-Paaren und Labor-Ideen (Arrangement nach festen Regeln).
// Alle Texte sind UTF-8.
namespace afg
{
namespace
{
double pw (float db) { return std::pow (10.0, db / 10.0); }
float dbOfP (double p) { return (float) (10.0 * std::log10 (std::max (p, 1.0e-12))); }
std::string sgn (float v, int d = 1) { return (v > 0.0f ? "+" : "") + fmt (v, d); }

// Präsenzbereich der Stimme: 2 bis 5 kHz (Bänder 19..23)
constexpr int kPresLo = 19, kPresHi = 23;

double bandPower (const BandArray& b, int lo, int hi)
{
    double p = 0;
    for (int i = lo; i <= hi; ++i) p += pw (b[(size_t) i]);
    return p;
}
} // namespace

std::string formatTime (float sec)
{
    const int s = (int) std::lround (std::max (0.0f, sec));
    char buf[16];
    std::snprintf (buf, sizeof buf, "%d:%02d", s / 60, s % 60);
    return buf;
}

void adviseVoice (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels,
                  const std::vector<ChannelTimeline>& timelines, const Profile* profile)
{
    if (! master.valid || ! rep.enoughData)
        return;

    // Stimme: Einzelspuren haben Vorrang, sonst Gruppen
    const ChannelInfo* voice = nullptr;
    for (int pass = 0; pass < 2 && voice == nullptr; ++pass)
        for (auto& c : channels)
            if (c.valid && c.role == RoleVocal && c.durationSec >= 10.0f && c.level == pass
                && (voice == nullptr || c.lufs > voice->lufs))
                voice = &c;
    if (voice == nullptr)
        return;

    const std::string vname = voice->label[0] ? std::string ("Stimme \"") + voice->label + "\"" : std::string ("Stimme");

    // 1) Wie weit liegt die Stimme im Präsenzbereich über dem Rest?
    const double vp = bandPower (voice->bandDb, kPresLo, kPresHi);
    const double mp = bandPower (master.bandDb, kPresLo, kPresHi);
    const double rest = std::max (mp - vp, mp * 0.02);
    const float ratio = dbOfP (vp) - dbOfP (rest);
    rep.voiceFound = true;
    rep.voiceRatioDb = ratio;

    // 2) Gegenüber einer Stimmen-Referenz: Spektralform der Stimme
    const bool haveRef = profile != nullptr && profile->hasVoiceReference();
    float presDiff = 0.0f, airDiff = 0.0f, bodyDiff = 0.0f;
    if (haveRef)
    {
        const auto refN = profile->voiceNorm();
        const auto myN = normalisedBands (voice->bandDb);
        auto avg = [&] (int lo, int hi, const BandArray& a) { float s = 0; for (int i = lo; i <= hi; ++i) s += a[(size_t) i]; return s / (float) (hi - lo + 1); };
        presDiff = avg (kPresLo, kPresHi, myN) - avg (kPresLo, kPresHi, refN);
        airDiff = avg (24, 28, myN) - avg (24, 28, refN);
        bodyDiff = avg (8, 12, myN) - avg (8, 12, refN);
    }

    if (haveRef && presDiff < -1.5f)
    {
        const float g = std::min (4.0f, std::round (-presDiff * 0.7f * 2.0f) / 2.0f);
        Advice a;
        a.area = Advice::Area::Mix;
        a.id = "voice:presence";
        a.track = vname;
        a.tool = "EQ";
        a.slot = voice->slot;
        a.severity = 6.0f + std::fabs (presDiff);
        a.action = "Auf " + vname + ": Bell +" + fmt (g, 1) + " dB bei 3,2 kHz, Q 0,9";
        a.why = "Deine Stimme hat im Bereich 2 bis 5 kHz im Schnitt " + fmt (-presDiff, 1) + " dB weniger als deine Stimmen-Referenz. "
                "Dort sitzt die Verständlichkeit und das Durchsetzen. Wirkt die Stimme dumpf oder \"aufgesetzt\", fehlt oft genau das.";
        rep.advice.push_back (a);
    }
    if (haveRef && airDiff < -2.5f)
    {
        const float g = std::min (3.5f, std::round (-airDiff * 0.6f * 2.0f) / 2.0f);
        Advice a;
        a.area = Advice::Area::Mix;
        a.id = "voice:air";
        a.track = vname;
        a.tool = "EQ";
        a.slot = voice->slot;
        a.severity = 4.0f + std::fabs (airDiff);
        a.action = "Auf " + vname + ": High-Shelf +" + fmt (g, 1) + " dB ab 9 kHz";
        a.why = "Über 6 kHz fehlt der Stimme im Vergleich zu deiner Stimmen-Referenz etwa " + fmt (-airDiff, 1)
                + " dB. Das gibt den glasklaren Glanz. Bei Zischlauten vorher einen De-Esser setzen.";
        rep.advice.push_back (a);
    }
    if (haveRef && bodyDiff > 2.5f)
    {
        Advice a;
        a.area = Advice::Area::Mix;
        a.id = "voice:body";
        a.track = vname;
        a.tool = "EQ";
        a.slot = voice->slot;
        a.severity = 3.0f + bodyDiff;
        a.action = "Auf " + vname + ": Bell -" + fmt (std::min (3.0f, std::round (bodyDiff * 0.6f * 2.0f) / 2.0f), 1) + " dB bei 250 Hz, Q 1,2";
        a.why = "Im Bereich 160 bis 400 Hz hat deine Stimme etwa " + fmt (bodyDiff, 1) + " dB mehr als die Referenz. Das macht sie dumpf und deckt Instrumente zu.";
        rep.advice.push_back (a);
    }

    // 3) Stimme geht im Präsenzbereich unter? (ohne Referenz: allgemeine Faustregel)
    if (ratio < -6.0f)
    {
        // Wer verdeckt sie am meisten? Kanäle (keine Stimme/Backing/Hall) mit dem größten Anteil im Präsenzbereich, die oft gleichzeitig spielen
        struct Cand { const ChannelInfo* c; double share; double overlap; };
        std::vector<Cand> cands;
        auto timelineOf = [&] (int slot) -> const ChannelTimeline* { for (auto& t : timelines) if (t.slot == slot) return &t; return nullptr; };
        const auto* vt = timelineOf (voice->slot);
        for (auto& c : channels)
        {
            if (! c.valid || c.level != voice->level || &c == voice || c.role == RoleVocal || c.role == RoleBacking
                || c.role == RoleReverbReturn || c.durationSec < 10.0f)
                continue;
            const double share = bandPower (c.bandDb, kPresLo, kPresHi) / std::max (mp, 1e-30);
            if (share < 0.12)
                continue;
            double overlap = 0.5;
            if (vt != nullptr)
                if (const auto* ct = timelineOf (c.slot))
                {
                    std::map<int, float> a, b;
                    for (auto& x : vt->bins) a[x.id] = x.db[2];
                    for (auto& x : ct->bins) b[x.id] = x.db[2];
                    std::vector<float> va;
                    for (auto& kv : a) if (b.count (kv.first)) va.push_back (kv.second);
                    if (va.size() >= 80)
                    {
                        std::vector<float> s = va; std::sort (s.begin(), s.end());
                        const float thr = std::max (s[(size_t) (0.9 * (double) (s.size() - 1))], -70.0f) - 12.0f;
                        int act = 0, both = 0;
                        const float cmax = [&] { float m = -200; for (auto& kv : b) m = std::max (m, kv.second); return m; }();
                        for (auto& kv : a)
                            if (b.count (kv.first) && kv.second > thr)
                            {
                                ++act;
                                both += b[kv.first] > cmax - 12.0f ? 1 : 0;
                            }
                        overlap = act > 0 ? (double) both / (double) act : 0.0;
                    }
                }
            cands.push_back ({ &c, share, overlap });
        }
        std::sort (cands.begin(), cands.end(), [] (const Cand& x, const Cand& y) { return x.share * (0.4 + x.overlap) > y.share * (0.4 + y.overlap); });

        Advice head;
        head.area = Advice::Area::Mix;
        head.id = "voice:masked";
        head.track = vname;
        head.tool = "Pegel";
        head.slot = voice->slot;
        head.severity = 5.0f + std::min(8.0f, -ratio - 6.0f);
        const float up = std::min (2.0f, std::round (((-6.0f - ratio) * 0.5f + 0.5f) * 2.0f) / 2.0f);
        head.action = vname + " im Mix sichtbarer machen";
        head.detail = "Erst die Konkurrenz im Bereich 2 bis 5 kHz absenken (siehe unten), danach höchstens " + sgn (std::max (0.5f, up), 1) + " dB am Pegel-Regler.";
        head.why = "Im Bereich 2 bis 5 kHz liegt die Stimme " + fmt (-ratio, 1) + " dB unter allem anderen zusammen. Die Stimme wird dort von anderen Spuren verdeckt (maskiert) "
                   "und klingt dann hinten oder aufgesetzt. Besser als die Stimme lauter zu drehen: den Konkurrenten dort Platz nehmen.";
        rep.advice.push_back (head);

        int n = 0;
        for (auto& cd : cands)
        {
            if (n >= 2) break;
            Advice a;
            a.area = Advice::Area::Mix;
            a.id = "voice:mask:" + std::to_string (cd.c->role) + ":" + std::to_string (cd.c->slot);
            const std::string name = std::string (roleName (cd.c->role)) + (cd.c->label[0] ? std::string (" \"") + cd.c->label + "\"" : std::string());
            a.track = name;
            a.tool = "Dynamischer EQ";
            a.slot = cd.c->slot;
            a.severity = 4.0f + (float) (cd.share * 10.0);
            a.action = "Auf " + name + ": Bell -2,0 dB bei 3 kHz, Q 0,8 (dynamisch, nur wenn die Stimme spielt)";
            a.why = name + " hat " + fmt ((float) (cd.share * 100.0), 0) + " % der Energie im Bereich 2 bis 5 kHz und spielt "
                    + fmt ((float) (cd.overlap * 100.0), 0) + " % der Zeit gleichzeitig mit der Stimme. Genau dort braucht die Stimme Platz. "
                    "Mit einem dynamischen EQ (Sidechain von der Stimme) wird nur dann abgesenkt, wenn die Stimme singt.";
            rep.advice.push_back (a);
            ++n;
        }
    }
    else if (! haveRef || (presDiff >= -1.5f && airDiff >= -2.5f && bodyDiff <= 2.5f))
    {
        Advice a;
        a.area = Advice::Area::Mix;
        a.id = "voice:ok";
        a.track = vname;
        a.tool = "EQ";
        a.isGood = true;
        a.action = vname + " sitzt gut im Mix";
        a.why = "Im Bereich 2 bis 5 kHz liegt die Stimme " + fmt (ratio, 1) + " dB " + (ratio >= 0 ? "über" : "unter") + " dem Rest"
                + (haveRef ? " und passt zu deiner Stimmen-Referenz." : ".");
        rep.advice.push_back (a);
    }
}

void advisePairs (Report& rep, const Snapshot& master, const Profile* profile)
{
    if (profile == nullptr || ! rep.enoughData || ! master.valid)
        return;
    const auto pl = profile->pairLearning();
    if (pl.count == 0)
        return;
    const std::string src = "In deinen " + std::to_string (pl.count) + " Vorher/Nachher-Paaren";

    // Nur EIN Lautheits-Hinweis: der Master-Plan (Advisor.cpp) nennt das absolute Ziel aus dem Profil.
    // Der gelernte Unterschied aus den Paaren wird dort nur als Hintergrund ergänzt.
    for (auto& adv : rep.advice)
        if (adv.id == "master:loudness" && ! adv.isGood && std::fabs (pl.dLufs) >= 0.8f)
            adv.why += " " + src + " hat der Ingenieur die Lautheit im Schnitt um " + sgn (pl.dLufs, 1) + " LU verändert (Spitzen "
                       + sgn (pl.dTruePeak, 1) + " dB). Das Ziel oben ist der absolute Wert deiner Referenzen, nicht Pegel plus Unterschied.";
    const char* names[4] = { "Tiefbass und Bass (25 bis 100 Hz)", "untere Mitten (125 bis 400 Hz)", "Mitten (500 Hz bis 2 kHz)", "Höhen (über 2,5 kHz)" };
    const char* fix[4] = { "Low-Shelf %s dB ab 100 Hz", "Bell %s dB bei 250 Hz, Q 0,7", "Bell %s dB bei 1,2 kHz, Q 0,6", "High-Shelf %s dB ab 4 kHz" };
    for (int g = 0; g < 4; ++g)
    {
        if (std::fabs (pl.dGroup[g]) < 1.0f)
            continue;
        const float amt = std::round (std::clamp (pl.dGroup[g], -4.0f, 4.0f) * 2.0f) / 2.0f;
        char buf[96];
        std::snprintf (buf, sizeof buf, fix[g], sgn (amt, 1).c_str());
        Advice a;
        a.area = Advice::Area::Master;
        a.id = "pair:band" + std::to_string (g);
        a.track = "Master";
        a.tool = "EQ";
        a.severity = 2.5f + std::fabs (pl.dGroup[g]);
        a.action = std::string ("Auf Summe: ") + buf;
        a.why = src + " hat der Ingenieur " + names[g] + " im Schnitt um " + sgn (pl.dGroup[g], 1) + " dB " + (pl.dGroup[g] > 0 ? "angehoben" : "abgesenkt")
                + " (im Verhältnis zum Rest). Das ist das, was dein Mix vorher noch nicht hatte.";
        rep.advice.push_back (a);
    }
    if (pl.dWidth > 3.0f || pl.dWidth < -3.0f)
    {
        Advice a;
        a.area = Advice::Area::Master;
        a.id = "pair:width";
        a.track = "Master";
        a.tool = "Stereo";
        a.severity = 2.0f + std::fabs (pl.dWidth) * 0.2f;
        a.action = std::string ("Imager: Regler Width (Waves S1: Stereo Width) ") + (pl.dWidth > 0 ? "etwas erhöhen" : "etwas senken")
                   + ", bis das Tool etwa " + fmt (std::clamp (master.widthPct + pl.dWidth, 0.0f, 100.0f), 0) + " % Breite zeigt";
        a.why = src + " hat der Ingenieur die Breite im Schnitt um " + sgn (pl.dWidth, 0) + " Prozentpunkte verändert (Bass unter 120 Hz: " + sgn (pl.dLowWidth, 0)
                + "). Dein Mix liegt aktuell bei " + fmt (master.widthPct, 0) + " %.";
        rep.advice.push_back (a);
    }
}


namespace
{
std::string chanName (const ChannelInfo& c)
{
    const std::string rn = roleName (c.role);
    if (c.label[0] == 0)
        return rn;
    const std::string lb = c.label;
    return lb.rfind (rn, 0) == 0 ? lb : rn + " \"" + lb + "\"";
}
std::string hz (float f)
{
    if (f >= 1000.0f) return fmt (f / 1000.0f, 1) + " kHz";
    return std::to_string ((int) std::lround (f)) + " Hz";
}
} // namespace

void advisePhase (Report& rep, const Snapshot& master, const std::vector<ChannelInfo>& channels)
{
    if (! master.valid || ! rep.enoughData)
        return;

    // --- Mono-Kompatibilität des Masters (Handy, Strandbox, Mono-PA): was vom Seitenanteil verloren geht -------------
    auto monoLoss = [&] (int b) { return 10.0f * std::log10 (std::max (1e-3f, 1.0f - std::clamp (master.bandWidth[(size_t) b], 0.0f, 0.999f))); };
    float lowLoss = 0.0f, midLoss = 0.0f;
    int worstLow = 0;
    for (int b = 0; b <= 8; ++b)       // 25 bis 125 Hz
        if (monoLoss (b) < lowLoss) { lowLoss = monoLoss (b); worstLow = b; }
    for (int b = kNormLo; b <= kNormHi; ++b)
        midLoss += monoLoss (b) / (float) (kNormHi - kNormLo + 1);
    if (lowLoss < -3.0f || master.lowWidthPct > 25.0f)
    {
        Advice a;
        a.area = Advice::Area::Master;
        a.id = "mono:bass"; a.track = "Master"; a.tool = "Stereo";
        a.severity = std::max (4.0f, -lowLoss * 2.0f);
        a.action = "Bass unter 120 Hz in Mono: Breite des tiefsten Bands auf 0 % (Imager oder Multiband-Breite, z. B. Kilohertz Multipass Low-Band-Width 0 %)";
        a.why = "In Mono (Handy, Strandbox, kleine PA) gehen bei " + hz (kBandCenters[worstLow]) + " etwa " + fmt (-lowLoss, 1)
                + " dB verloren, weil der Bass dort seitliche Anteile hat (Breite unter 110 Hz: " + fmt (master.lowWidthPct, 0)
                + " %). Ein Bass in Mono klingt auf allen Geräten fester. Breite machst du nur in den Höhen.";
        rep.advice.push_back (a);
    }
    if (midLoss < -3.5f)
    {
        Advice a;
        a.area = Advice::Area::Master;
        a.id = "mono:mid"; a.track = "Master"; a.tool = "Stereo";
        a.severity = -midLoss * 1.6f;
        a.action = "Mitten enger machen: Breite im Imager (z. B. Waves S1 Stereo Width) senken oder Doubles und Hall-Anteil leiser";
        a.why = "In Mono verliert dein Mix im Bereich 125 Hz bis 6 kHz im Schnitt " + fmt (-midLoss, 1)
                + " dB (Seitenanteil). Stimme und Beat können auf dem Handy leiser oder dünner wirken. Prüfe den Mix mit dem Reiter Simulation (Handy).";
        rep.advice.push_back (a);
    }
    if (master.correlation < 0.05f)
    {
        Advice a;
        a.area = Advice::Area::Master;
        a.id = "phase:master"; a.track = "Master"; a.tool = "Stereo";
        a.severity = 6.0f + (0.05f - master.correlation) * 10.0f;
        a.action = "Polarität prüfen: bei Kanälen mit Stereo-Effekt den Ø-Schalter (Phase invertieren) probieren, Haas-Delays und Stereo-Widener ausschalten";
        a.why = "Links und rechts sind im Master kaum miteinander verwandt (Korrelation " + fmt (master.correlation, 2)
                + "). Negative Werte bedeuten, dass sich Anteile in Mono auslöschen.";
        rep.advice.push_back (a);
    }

    // --- Kanäle: gegenphasig, übersteuert ---------------------------------------------------------------------------
    std::vector<const ChannelInfo*> tracks;
    for (auto& c : channels)
    {
        if (c.level == 0 && c.durationLong >= 20.0f && c.lufsLong > -55.0f)
            tracks.push_back (&c);
        if (c.durationLong < 20.0f || c.lufsLong < -55.0f)
            continue;
        if (c.correlation < -0.05f)
        {
            Advice a;
            a.area = Advice::Area::Mix; a.slot = c.slot;
            a.id = "phase:ch:" + std::to_string (c.slot); a.track = chanName (c); a.tool = "Phase";
            a.severity = 7.0f + (-c.correlation) * 10.0f;
            a.action = "Polarität (Ø) umschalten oder den Stereo-Effekt auf diesem Kanal ausschalten";
            a.why = "Links und rechts sind bei diesem Kanal gegenphasig (Korrelation " + fmt (c.correlation, 2)
                    + "). In Mono löscht er sich teilweise aus. Typisch: invertierte Aufnahme oder ein Stereo-Widener.";
            rep.advice.push_back (a);
        }
        if (c.clipCount > 0 || c.truePeakLong > 0.0f)
        {
            Advice a;
            a.area = Advice::Area::Mix; a.slot = c.slot;
            a.id = "dist:ch:" + std::to_string (c.slot); a.track = chanName (c); a.tool = "Pegel";
            a.severity = 5.0f + std::min (8.0f, (float) c.clipCount * 0.3f) + std::max (0.0f, c.truePeakLong) * 4.0f;
            a.action = "Gain vor dem Connector um 3 bis 6 dB senken (Kanal-Gain, Plugin-Ausgang) und prüfen, ob ein Plugin davor übersteuert";
            a.why = "Dieser Kanal erreicht Vollaussteuerung (" + std::to_string (c.clipCount) + " Stellen, Spitze " + fmt (c.truePeakLong, 1)
                    + " dBTP). Das klingt kratzig, auch wenn der Master später begrenzt.";
            rep.advice.push_back (a);
        }
    }

    // --- Summe: Auslöschung im Bass (Schätzung) und "füllt sich voll" -----------------------------------------------
    if (tracks.size() >= 2)
    {
        auto sumDb = [&] (int b)
        {
            double p = 0;
            for (auto* c : tracks) p += pw (c->bandDbLong[(size_t) b]);
            return dbOfP (p);
        };
        auto meanDiff = [&] (int lo, int hi)
        {
            double s = 0;
            for (int b = lo; b <= hi; ++b) s += sumDb (b) - master.bandDb[(size_t) b];
            return (float) (s / (hi - lo + 1));
        };
        const float lowDiff = meanDiff (2, 8);        // 40 bis 125 Hz
        const float refDiff = meanDiff (12, 20);      // 315 Hz bis 2,5 kHz
        std::vector<std::pair<float, const ChannelInfo*>> lowSorted;
        for (auto* c : tracks)
        {
            double p = 0;
            for (int b = 2; b <= 8; ++b) p += pw (c->bandDbLong[(size_t) b]);
            lowSorted.push_back ({ dbOfP (p), c });
        }
        std::sort (lowSorted.begin(), lowSorted.end(), [] (auto& x, auto& y) { return x.first > y.first; });
        if (lowDiff - refDiff > 5.0f && lowSorted.size() >= 2 && lowSorted[0].first - lowSorted[1].first < 8.0f)
        {
            Advice a;
            a.area = Advice::Area::Mix; a.slot = lowSorted[1].second->slot;
            a.id = "phase:low"; a.track = chanName (*lowSorted[0].second) + " und " + chanName (*lowSorted[1].second); a.tool = "Phase";
            a.severity = 6.0f + (lowDiff - refDiff);
            a.action = "Polarität (Ø) bei " + chanName (*lowSorted[1].second) + " umschalten und hören, was fetter klingt; sonst Tiefbass nur von einer der beiden Spuren (Hochpass 80 Hz auf der anderen)";
            a.why = "Hinweis (Schätzung): Im Bass unter 125 Hz kommt im Master etwa " + fmt (lowDiff - refDiff, 1)
                    + " dB weniger an, als die Kanäle zusammen liefern. Das passiert, wenn sich zwei Spuren dort teilweise auslöschen (Phase), hier vor allem diese beiden. "
                      "Der Wert kann auch von Fadern oder Sends kommen, höre deshalb mit Ø gegen.";
            rep.advice.push_back (a);
        }
        // Bereiche, in denen viele Kanäle gleich laut sind
        const struct { int lo, hi; const char* name; } ranges[] = { { 7, 13, "125 bis 400 Hz" }, { 14, 20, "500 Hz bis 2,5 kHz" } };
        for (auto& r : ranges)
        {
            std::vector<std::pair<float, const ChannelInfo*>> v;
            for (auto* c : tracks) v.push_back ({ dbOfP (bandPower (c->bandDbLong, r.lo, r.hi)), c });
            std::sort (v.begin(), v.end(), [] (auto& x, auto& y) { return x.first > y.first; });
            int crowd = 0;
            for (auto& e : v) if (e.first > v[0].first - 10.0f) ++crowd;
            if (crowd >= 6)
            {
                std::string names;
                for (int i = 0; i < std::min (4, crowd); ++i) names += (i ? ", " : "") + chanName (*v[(size_t) i].second);
                Advice a;
                a.area = Advice::Area::Mix;
                a.id = std::string ("sum:crowd:") + std::to_string (r.lo); a.track = "Summe"; a.tool = "EQ";
                a.severity = 3.0f + (float) crowd;
                a.action = std::string ("Im Bereich ") + r.name + " Platz schaffen: bei den lautesten Kanälen (" + names + " ...) jeweils einen anderen Bereich betonen oder mit Hochpass bzw. Bell -2 dB freiräumen";
                a.why = std::to_string (crowd) + " Kanäle liegen im Bereich " + r.name + " nahe beieinander (innerhalb 10 dB). Dort füllt sich die Summe schnell, der Mix wird matschig und die Stimme verschwindet.";
                rep.advice.push_back (a);
            }
        }
    }
}

std::vector<LaborIdea> laborIdeas (const std::vector<float>& env, int, const std::vector<float>*)
{
    std::vector<LaborIdea> out;
    const int n = (int) env.size();
    if (n < 40)
        return out;
    auto mean = [&] (int a, int b)
    {
        a = std::max (a, 0); b = std::min (b, n);
        if (b <= a) return -100.0f;
        double s = 0; for (int i = a; i < b; ++i) s += env[(size_t) i];
        return (float) (s / (b - a));
    };

    // Regel 1: deutlicher Lautstärkesprung nach oben -> Aufbau davor
    std::vector<std::pair<float, int>> jumps;
    for (int t = 6; t < n - 6; ++t)
    {
        const float d = mean (t, t + 5) - mean (t - 5, t);
        if (d > 3.5f)
            jumps.push_back ({ d, t });
    }
    std::sort (jumps.begin(), jumps.end(), std::greater<>());
    std::vector<int> used;
    auto farFromUsed = [&] (int t) { for (int u : used) if (std::abs (u - t) < 12) return false; return true; };
    int count = 0;
    for (auto& j : jumps)
    {
        if (count >= 3 || ! farFromUsed (j.second))
            continue;
        used.push_back (j.second);
        ++count;
        LaborIdea a;
        a.timeSec = (float) std::max (0, j.second - 3);
        a.title = "Aufbau vor dem Einsatz bei " + formatTime ((float) j.second) + ": Reverse-Hall oder Riser auf der Stimme (letztes Wort)";
        a.why = "Bei " + formatTime ((float) j.second) + " springt die Lautstärke um " + fmt (j.first, 1) + " dB nach oben. Ein kurzer Aufbau davor (Reverse-Hall, Riser, "
                "Filter, der sich öffnet) macht den Einsatz größer.";
        out.push_back (a);
        LaborIdea b;
        b.timeSec = (float) std::max (0, j.second - 1);
        b.title = "Kurze Pause kurz vor " + formatTime ((float) j.second) + ": alles für einen Schlag stumm";
        b.why = "Ein Moment Stille vor einem lauten Einsatz lässt ihn härter treffen. Mit Automation der Master-Lautstärke oder einem kurzen Mute auf der Summe testen.";
        out.push_back (b);
    }

    // Regel 2: lange gleichförmige Strecke -> Abwechslung
    int start = 0;
    while (start < n - 16)
    {
        int end = start + 16;
        auto spread = [&] (int a, int b) { float lo = 1e9f, hi = -1e9f; for (int i = a; i < b; ++i) { lo = std::min (lo, env[(size_t) i]); hi = std::max (hi, env[(size_t) i]); } return hi - lo; };
        if (spread (start, end) < 2.5f && mean (start, end) > -45.0f)
        {
            while (end < n && spread (start, end + 1) < 2.5f) ++end;
            LaborIdea a;
            a.timeSec = (float) (start + (end - start) / 2);
            a.title = "Abwechslung bei " + formatTime (a.timeSec) + ": für ein bis zwei Takte alle Elemente bis auf Stimme und Tabla rausnehmen";
            a.why = "Von " + formatTime ((float) start) + " bis " + formatTime ((float) end) + " bleibt die Lautstärke fast gleich (" + std::to_string (end - start)
                    + " Sekunden). Ein Moment mit weniger Elementen, danach alles wieder rein, hält die Spannung.";
            out.push_back (a);
            start = end;
        }
        else
            start += 4;
    }

    std::sort (out.begin(), out.end(), [] (const LaborIdea& x, const LaborIdea& y) { return x.timeSec < y.timeSec; });
    if (out.size() > 8)
        out.resize (8);
    return out;
}
} // namespace afg
