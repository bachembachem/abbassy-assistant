#include "Advisor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Roles.h"

namespace afg
{
std::string fmt (float value, int decimals)
{
    char buf[64];
    std::snprintf (buf, sizeof (buf), "%.*f", decimals, (double) value);
    std::string s (buf);
    for (auto& c : s)
        if (c == '.')
            c = ',';
    if (s == "-0" || s == "-0,0" || s == "-0,00")
        s.erase (0, 1);
    return s;
}

static std::string fmtSigned (float value, int decimals = 1)
{
    return (value > 0.0f ? "+" : "") + fmt (value, decimals);
}

std::string fmtFreq (float hz)
{
    if (hz >= 1000.0f)
    {
        const float k = hz / 1000.0f;
        return fmt (k, k >= 10.0f ? 0 : 1) + " kHz";
    }
    return fmt (hz, 0) + " Hz";
}

namespace
{
float roundTo (float v, float step) { return std::round (v / step) * step; }

std::string regionHint (float hz, bool tooMuch)
{
    if (hz < 60.0f)
        return tooMuch ? "Zu viel Tiefbass wirkt dröhnend und frisst Headroom."
                       : "Zu wenig Tiefbass wirkt dünn.";
    if (hz < 120.0f)
        return tooMuch ? "Zu viel Bassfundament macht den Mix schwer und dröhnend."
                       : "Dem Bass fehlt Wucht und Fundament.";
    if (hz < 300.0f)
        return tooMuch ? "Zu viel in den unteren Mitten klingt dumpf und matschig."
                       : "Zu wenig in den unteren Mitten klingt hohl und dünn.";
    if (hz < 1000.0f)
        return tooMuch ? "Zu viel klingt boxig oder nasal."
                       : "Körper und Wärme von Stimme und Instrumenten fehlen.";
    if (hz < 4000.0f)
        return tooMuch ? "Zu viel wirkt aufdringlich und hart."
                       : "Stimme und Instrumente verlieren Präsenz und Verständlichkeit.";
    if (hz < 8000.0f)
        return tooMuch ? "Zu viel klingt scharf und zischelig."
                       : "Details und Konsonanten fehlen, der Mix klingt stumpf.";
    return tooMuch ? "Zu viel Luft wirkt spitz und rau."
                   : "Zu wenig Luft: der Mix klingt dunkel und geschlossen.";
}

float qForOctaves (float bwOct)
{
    const float x = std::pow (2.0f, bwOct);
    return std::sqrt (x) / (x - 1.0f);
}
} // namespace

Report analyse (const Snapshot& mine, const Target& target, const std::string& track)
{
    Report rep;
    if (! target.valid)
        return rep;

    // Stille (nach Stopp) oder zu leises Signal: keine Hinweise rechnen (sonst z. B. "Limiter-Gain +61 dB")
    rep.enoughData = mine.valid && mine.durationSec >= kMinAnalysedSeconds && mine.lufs > -50.0f;
    if (! mine.valid)
        return rep;

    // --- Spektrum: Abweichung der Spektralform --------------------------------------------
    const BandArray norm = normalisedBands (mine.bandDb);
    for (int b = 0; b < kNumBands; ++b)
        rep.diff[(size_t) b] = norm[(size_t) b] - target.bandMean[(size_t) b];

    // Gesamtpegel herausrechnen: Median statt Mittelwert, damit ein einzelner zu lauter Bereich
    // nicht alle anderen Bereiche "zu leise" aussehen lässt.
    {
        std::vector<float> v;
        for (int b = kNormLo; b <= kNormHi; ++b)
            v.push_back (rep.diff[(size_t) b]);
        std::sort (v.begin(), v.end());
        const float median = 0.5f * (v[(v.size() - 1) / 2] + v[v.size() / 2]);
        for (auto& d : rep.diff)
            d -= median;
    }

    // --- Ähnlichkeit ----------------------------------------------------------------------
    {
        double sumAbs = 0.0;
        for (int b = 1; b < kNumBands; ++b)
            sumAbs += std::fabs (rep.diff[(size_t) b]) / (target.tol[(size_t) b] / 1.5);
        const double spectral = std::clamp (1.0 - (sumAbs / (kNumBands - 1)) / 6.0, 0.0, 1.0);
        const double loud = std::clamp (1.0 - std::fabs (mine.lufs - target.lufs) / 6.0, 0.0, 1.0);
        const double width = std::clamp (1.0 - std::fabs (mine.widthPct - target.widthPct) / 60.0, 0.0, 1.0);
        const double dyn = std::clamp (1.0 - std::fabs (mine.plr() - target.plr) / 8.0, 0.0, 1.0);
        rep.score = (float) (100.0 * (0.6 * spectral + 0.15 * loud + 0.1 * width + 0.15 * dyn));
    }

    if (! rep.enoughData)
    {
        Advice a;
        a.id = "info:more";
        a.tool = "Messung";
        a.action = "Noch zu wenig Audio gemessen";
        a.why = "Spiele den Song oder den lautesten Teil mindestens " + fmt ((float) kMinAnalysedSeconds, 0)
              + " Sekunden ab, damit das Ergebnis verlässlich ist. Danach messe ich laufend weiter (Durchschnitt der letzten "
              + fmt ((float) kWindowSeconds, 0) + " Sekunden). Bisher: " + fmt ((float) mine.durationSec, 0) + " s.";
        a.severity = 100.0f;
        rep.advice.push_back (a);
        return rep;
    }

    // --- EQ-Bereiche suchen ---------------------------------------------------------------
    std::array<float, kNumBands> excess {};
    for (int b = 0; b < kNumBands; ++b)
    {
        const float d = rep.diff[(size_t) b], tol = target.tol[(size_t) b];
        excess[(size_t) b] = std::fabs (d) > tol ? (d > 0 ? d - tol : d + tol) : 0.0f;
    }

    std::vector<Advice> eq;
    int b = 0;
    while (b < kNumBands)
    {
        if (excess[(size_t) b] == 0.0f) { ++b; continue; }
        const bool positive = excess[(size_t) b] > 0.0f;
        int e = b;
        while (e + 1 < kNumBands && excess[(size_t) (e + 1)] != 0.0f && (excess[(size_t) (e + 1)] > 0.0f) == positive)
            ++e;

        double wsum = 0.0, lsum = 0.0, dsum = 0.0;
        float peak = 0.0f;
        for (int k = b; k <= e; ++k)
        {
            const double w = std::fabs (excess[(size_t) k]);
            wsum += w;
            lsum += w * std::log (kBandCenters[k]);
            dsum += rep.diff[(size_t) k];
            if (std::fabs (rep.diff[(size_t) k]) > std::fabs (peak)) peak = rep.diff[(size_t) k];
        }
        const float centre = (float) std::exp (lsum / wsum);
        const int count = e - b + 1;
        const float meanDiffRun = (float) (dsum / count);
        float gain = roundTo (-0.75f * meanDiffRun, 0.5f);
        gain = std::clamp (gain, -6.0f, 6.0f);

        Advice a;
        a.area = Advice::Area::Mix;
        a.track = track;
        a.bandLo = b; a.bandHi = e;
        a.id = "eq:" + fmt (kBandCenters[b], 0) + "-" + fmt (kBandCenters[e], 0);
        a.tool = "EQ";
        a.severity = (float) (wsum * (1.0 + 0.2 * count));

        const float hzLo = kBandCenters[b] / 1.122f, hzHi = kBandCenters[e] * 1.122f;
        const std::string range = fmtFreq (hzLo) + " bis " + fmtFreq (hzHi);

        if (std::fabs (gain) < 1.0f)
        {
            if (! (positive && e <= 2)) { b = e + 1; continue; }
        }

        if (positive && e <= 2 && centre < 45.0f)
        {
            a.shape = "Hochpass"; a.freqHz = roundTo (hzHi, 5.0f); a.mixGainDb = gain; a.meanDiffDb = meanDiffRun;
            a.action = "Hochpass bei " + fmtFreq (roundTo (hzHi, 5.0f));
            a.why = "Unter " + fmtFreq (hzHi) + " liegt in deinem Mix " + fmt (peak, 1) + " dB mehr Energie als im Zielprofil. "
                  + "Das nimmt Headroom und bringt dem Limiter nichts.";
        }
        else if (b == 0 && count >= 4)
        {
            a.shape = "Low-Shelf"; a.freqHz = hzHi; a.mixGainDb = gain; a.meanDiffDb = meanDiffRun;
            a.action = "Low-Shelf " + fmtSigned (gain) + " dB bei " + fmtFreq (hzHi);
            a.why = "Im Bereich " + range + " liegt dein Mix im Schnitt " + fmtSigned (meanDiffRun) + " dB gegenüber dem Ziel (Toleranz ±"
                  + fmt (target.tol[(size_t) b], 1) + " dB). " + regionHint (centre, positive);
        }
        else if (e == kNumBands - 1 && count >= 3)
        {
            a.shape = "High-Shelf"; a.freqHz = hzLo; a.mixGainDb = gain; a.meanDiffDb = meanDiffRun;
            a.action = "High-Shelf " + fmtSigned (gain) + " dB ab " + fmtFreq (hzLo);
            a.why = "Im Bereich " + range + " liegt dein Mix im Schnitt " + fmtSigned (meanDiffRun) + " dB gegenüber dem Ziel (Toleranz ±"
                  + fmt (target.tol[(size_t) b], 1) + " dB). " + regionHint (centre, positive);
        }
        else
        {
            const float bwOct = std::max (0.67f, count / 3.0f);
            a.shape = "Bell"; a.freqHz = centre; a.q = qForOctaves (bwOct); a.mixGainDb = gain; a.meanDiffDb = meanDiffRun;
            a.action = "Bell " + fmtSigned (gain) + " dB bei " + fmtFreq (centre) + ", Q " + fmt (qForOctaves (bwOct), 1);
            a.why = "Im Bereich " + range + " liegt dein Mix im Schnitt " + fmtSigned (meanDiffRun) + " dB gegenüber dem Ziel (Toleranz ±"
                  + fmt (target.tol[(size_t) b], 1) + " dB). " + regionHint (centre, positive);
        }
        eq.push_back (a);
        b = e + 1;
    }
    std::sort (eq.begin(), eq.end(), [] (const Advice& x, const Advice& y) { return x.severity > y.severity; });
    if (eq.size() > 5)
        eq.resize (5);
    for (auto& a : eq)
        rep.advice.push_back (a);

    if (eq.empty())
    {
        Advice a;
        a.track = track; a.tool = "EQ"; a.id = "eq:ok"; a.isGood = true;
        a.action = "Frequenzbalance passt";
        a.why = "Keine Abweichung außerhalb deiner Toleranz.";
        rep.advice.push_back (a);
    }

    // --- Stereo ---------------------------------------------------------------------------
    {
        const float dw = mine.widthPct - target.widthPct;
        if (std::fabs (dw) > 12.0f)
        {
            Advice a;
            a.area = Advice::Area::Mix; a.track = track; a.tool = "Stereo"; a.id = "stereo:width";
            a.severity = std::fabs (dw) / 4.0f;
            a.action = dw < 0 ? "Mix breiter machen" : "Mix enger machen";
            a.why = "Stereobreite: " + fmt (mine.widthPct, 0) + " % statt " + fmt (target.widthPct, 0)
                  + " %. " + (dw < 0 ? "Begleitinstrumente weiter nach außen panen oder Raum/Doubles stärker nutzen."
                                      : "Breite Flächen zurücknehmen oder Stereo-Effekte reduzieren, damit der Mix in Mono stabil bleibt.");
            rep.advice.push_back (a);
        }
        if (mine.lowWidthPct > target.lowWidthPct + 8.0f && mine.lowWidthPct > 15.0f)
        {
            Advice a;
            a.area = Advice::Area::Mix; a.track = track; a.tool = "Stereo"; a.id = "stereo:low";
            a.severity = (mine.lowWidthPct - target.lowWidthPct) / 3.0f;
            a.action = "Bass unter 120 Hz in Mono";
            a.why = "Unter 110 Hz ist dein Mix " + fmt (mine.lowWidthPct, 0) + " % breit (Ziel " + fmt (target.lowWidthPct, 0)
                  + " %). Mono im Tiefbass klingt auf Lautsprechern fester.";
            rep.advice.push_back (a);
        }
    }

    // --- Master: Lautheit / Limiter / Dynamik -------------------------------------------------
    {
        const float ceiling = std::min (-1.0f, roundTo (target.tp, 0.1f));
        const float gain = target.lufs - mine.lufs;
        const float grNeeded = std::max (0.0f, (mine.truePeakDb + gain) - ceiling);

        Advice a;
        a.area = Advice::Area::Master; a.track = track; a.tool = "Limiter"; a.id = "master:loudness";
        if (std::fabs (gain) > 1.0f)
        {
            a.severity = std::fabs (gain) * 3.0f;
            a.action = "Limiter-Gain " + fmtSigned (gain) + " dB";
            a.why = "Dein Mix: " + fmt (mine.lufs, 1) + " LUFS, Ziel: " + fmt (target.lufs, 1)
                  + " LUFS. Ceiling auf " + fmt (ceiling, 1) + " dBTP. Erwartete Limiter-Arbeit: ca. "
                  + fmt (grNeeded, 1) + " dB Gain Reduction.";
        }
        else
        {
            a.isGood = true;
            a.action = "Lautheit passt";
            a.why = fmt (mine.lufs, 1) + " LUFS bei Ziel " + fmt (target.lufs, 1) + " LUFS (±1 dB).";
        }
        rep.advice.push_back (a);

        if (grNeeded > 6.0f)
        {
            Advice w;
            w.area = Advice::Area::Master; w.track = track; w.tool = "Dynamik"; w.id = "master:headroom";
            w.severity = grNeeded * 2.0f;
            w.action = "Spitzen im Mix zähmen";
            w.why = "Um die Ziel-Lautheit zu erreichen, müsste der Limiter ca. " + fmt (grNeeded, 1)
                  + " dB abfangen. Das klingt meist hörbar gequetscht. Kontrolliere Spitzen vorher im Mix (Drums, Bass, Stimme) mit Kompressor oder Clipper.";
            rep.advice.push_back (w);
        }

        if (mine.truePeakDb > -1.0f)
        {
            Advice p;
            p.area = Advice::Area::Master; p.track = track; p.tool = "Limiter"; p.id = "master:peak";
            p.severity = 10.0f + (mine.truePeakDb + 1.0f) * 5.0f;
            p.action = "Ceiling auf " + fmt (ceiling, 1) + " dBTP";
            p.why = "Dein Spitzenpegel liegt bei " + fmt (mine.truePeakDb, 1) + " dBTP. Darüber kann es beim Streaming oder MP3-Export übersteuern.";
            rep.advice.push_back (p);
        }

        const float dl = mine.lra - target.lra;
        if (std::fabs (dl) > 2.5f && mine.lra > 0.0f && mine.durationSec >= 90.0)   // LRA erst nach 1:30 Messung aussagekräftig
        {
            Advice d;
            d.area = Advice::Area::Master; d.track = track; d.tool = "Dynamik"; d.id = "master:lra";
            d.severity = std::fabs (dl);
            d.action = dl > 0 ? "Bus-Kompressor auf Summe: Ratio 1,5:1 bis 2:1, Attack 30 ms, Release auto, 1 bis 2 dB Gain Reduction" : "Strophen um 1 bis 2 dB leiser automatisieren (Fader der Strophen-Spuren)";
            d.why = "Lautheitsbereich (LRA): " + fmt (mine.lra, 1) + " LU statt " + fmt (target.lra, 1) + " LU. "
                  + (dl > 0 ? "Leise und laute Parts liegen weiter auseinander als in deinen Referenzen. Ein Bus-Kompressor oder Automation kann das glätten."
                            : "Dein Song ist gleichmäßiger als die Referenzen. Strophen etwas leiser oder Refrains mehr abheben.");
            rep.advice.push_back (d);
        }
    }

    std::stable_sort (rep.advice.begin(), rep.advice.end(),
                      [] (const Advice& x, const Advice& y) { return x.severity > y.severity; });
    return rep;
}

namespace
{
double bandPower (const BandArray& db, int lo, int hi)
{
    double p = 0.0;
    for (int k = lo; k <= hi; ++k)
        p += std::pow (10.0, db[(size_t) k] / 10.0);
    return p;
}

std::string channelName (const ChannelInfo& c)
{
    std::string label (c.label);
    const std::string role = roleName (c.role);
    return label.empty() ? role : role + " \"" + label + "\"";
}

std::string pct (double share) { return fmt ((float) (std::min (1.0, share) * 100.0), 0) + " %"; }
} // namespace

void attributeToChannels (Report& rep, const Snapshot& mine, const std::vector<ChannelInfo>& all)
{
    std::vector<const ChannelInfo*> ch;
    for (auto& c : all)
        if (c.valid && c.durationSec >= 3.0f)
            ch.push_back (&c);
    if (ch.empty() || ! mine.valid)
        return;

    for (auto& a : rep.advice)
    {
        if (a.isGood)
            continue;

        // ---- EQ-Hinweise ---------------------------------------------------------------
        if (a.tool == "EQ" && a.bandLo >= 0 && ! a.shape.empty())
        {
            const int lo = a.shape == "Hochpass" ? 0 : a.bandLo, hi = a.bandHi;
            const double total = bandPower (mine.bandDb, lo, hi);
            if (total <= 0.0)
                continue;

            struct Cand { const ChannelInfo* c; double share; };
            std::vector<Cand> cands;
            double covered = 0.0;
            for (auto* c : ch)
            {
                const double s = bandPower (c->bandDb, lo, hi) / total;
                cands.push_back ({ c, s });
                if (c->level == 0)
                    covered += s;
            }
            std::sort (cands.begin(), cands.end(), [] (const Cand& x, const Cand& y) { return x.share > y.share; });

            // Einzelspuren bevorzugen; eine Gruppe nur, wenn keine Spur nennenswert beiträgt
            const Cand* top = nullptr;
            for (auto& c : cands)
                if (c.c->level == 0 && c.share >= 0.15) { top = &c; break; }
            if (top == nullptr)
                top = &cands.front();
            if (top->share < 0.05)
                continue;

            const std::string name = channelName (*top->c);
            const std::string old = a.action;
            std::string newAction;

            if (a.shape == "Hochpass")
            {
                newAction = "Auf " + name + ": " + old;
            }
            else
            {
                // Wie viel muss der Kanal ändern, damit die Summe im Bereich um mixGainDb ändert?
                const double want = std::pow (10.0, a.mixGainDb / 10.0);
                double g = 1.0 + total * (want - 1.0) / (top->share * total);
                g = std::max (g, 0.15);
                float gc = (float) (10.0 * std::log10 (g));
                gc = std::clamp (roundTo (gc, 0.5f), -9.0f, 6.0f);
                if (std::fabs (gc) < 0.5f)
                    gc = a.mixGainDb < 0 ? -0.5f : 0.5f;
                const std::string gs = (gc > 0.0f ? "+" : "") + fmt (gc, 1);
                if (a.shape == "Bell")
                    newAction = "Auf " + name + ": Bell " + gs + " dB bei " + fmtFreq (a.freqHz) + ", Q " + fmt (a.q, 1);
                else if (a.shape == "Low-Shelf")
                    newAction = "Auf " + name + ": Low-Shelf " + gs + " dB bei " + fmtFreq (a.freqHz);
                else
                    newAction = "Auf " + name + ": High-Shelf " + gs + " dB ab " + fmtFreq (a.freqHz);
            }

            std::string why = name + " macht in diesem Bereich etwa " + pct (top->share) + " der Energie deines Mixes aus. ";
            // zweiter Beteiligter
            for (auto& c : cands)
                if (c.c != top->c && c.c->level == top->c->level && c.share >= std::max (0.2, 0.6 * top->share))
                {
                    why += "Auch beteiligt: " + channelName (*c.c) + " (" + pct (c.share) + "). ";
                    break;
                }
            if (top->c->level == 1)
                why += "Das ist eine Gruppe. Setze einen Connector auf die einzelnen Spuren, dann sehe ich, welche genau stört. ";
            if (covered < 0.4)
                why += "Die erfassten Spuren erklären nur " + pct (covered) + " dieses Bereichs. Setze Connectors auf weitere Spuren, damit die Zuordnung sicherer wird. ";
            why += a.why;

            a.track = name;
            a.action = newAction;
            a.why = why;
            a.slot = top->c->slot;
            continue;
        }

        // ---- Tiefbass nicht in Mono ----------------------------------------------------------
        if (a.id == "stereo:low")
        {
            const double total = std::max (1e-30, bandPower (mine.bandDb, 0, kLowBandsEnd));
            const ChannelInfo* best = nullptr;
            double bestScore = 0.0;
            for (auto* c : ch)
            {
                const double score = bandPower (c->bandDb, 0, kLowBandsEnd) / total * c->lowWidthPct;
                if (c->lowWidthPct >= 15.0f && score > bestScore) { bestScore = score; best = c; }
            }
            if (best != nullptr)
            {
                a.track = channelName (*best);
                a.action = "Auf " + a.track + ": Bass unter 120 Hz in Mono";
                a.why = a.track + " ist unter 110 Hz " + fmt (best->lowWidthPct, 0) + " % breit und trägt viel Tiefbass. " + a.why;
                a.slot = best->slot;
            }
            continue;
        }

        // ---- Spitzen ---------------------------------------------------------------------------
        if (a.id == "master:headroom")
        {
            const ChannelInfo* best = nullptr;
            for (auto* c : ch)
                if (best == nullptr || c->truePeakDb - c->lufs > best->truePeakDb - best->lufs)
                    best = c;
 if (best != nullptr)
                a.slot = best->slot;
            if (best != nullptr)
                a.why += " Die spitzesten Signale kommen von " + channelName (*best) + " (Spitze " + fmt (best->truePeakDb, 1)
                       + " dBTP bei " + fmt (best->lufs, 1) + " LUFS). Fange dort zuerst an.";
        }
    }
}
} // namespace afg
