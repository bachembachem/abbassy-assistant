// Automatische Prüfungen des Analyse-Kerns (laufen bei jedem Build auf GitHub).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Advisor.h"
#include "Analyzer.h"
#include "Profile.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FEHLER: %s  (%s:%d)\n", msg, __FILE__, __LINE__); ++failures; } } while (0)
#define NEAR(a, b, tol, msg) do { const double aa = (a), bb = (b); if (std::fabs (aa - bb) > (tol)) { std::printf ("FEHLER: %s: %.3f statt %.3f (Toleranz %.3f)\n", msg, aa, bb, (double) (tol)); ++failures; } } while (0)

static const double kPi = 3.14159265358979323846;

static afg::Snapshot run (double fs, const std::vector<float>& l, const std::vector<float>& r)
{
    afg::Analyzer a;
    a.prepare (fs);
    for (size_t pos = 0; pos < l.size(); pos += 480)
        a.process (l.data() + pos, r.data() + pos, (int) std::min<size_t> (480, l.size() - pos));
    return a.snapshot();
}

int main()
{
    const double fs = 48000.0;
    const size_t n = (size_t) (fs * 20);

    // 1) 1-kHz-Sinus, -20 dBFS Spitze, beide Kanäle -> -20 LUFS
    {
        std::vector<float> x (n);
        for (size_t i = 0; i < n; ++i) x[i] = (float) (0.1 * std::sin (2.0 * kPi * 1000.0 * (double) i / fs));
        const auto s = run (fs, x, x);
        NEAR (s.lufs, -20.0, 0.15, "Lautheit 1-kHz-Sinus");
        NEAR (s.samplePeakDb, -20.0, 0.05, "Spitzenpegel Sinus");
        NEAR (s.widthPct, 0.0, 0.5, "Mono-Breite");
        NEAR (s.correlation, 1.0, 0.001, "Mono-Korrelation");
        int peakBand = 0;
        for (int b = 1; b < afg::kNumBands; ++b) if (s.bandDb[(size_t) b] > s.bandDb[(size_t) peakBand]) peakBand = b;
        CHECK (peakBand == 16, "Sinus muss im 1-kHz-Band liegen");
        CHECK (s.valid, "Messung gültig");
    }
    // 2) Gegenphasig -> Breite 200 %, Korrelation -1
    {
        std::vector<float> a (n), b (n);
        for (size_t i = 0; i < n; ++i) { a[i] = (float) (0.1 * std::sin (2.0 * kPi * 1000.0 * (double) i / fs)); b[i] = -a[i]; }
        const auto s = run (fs, a, b);
        NEAR (s.widthPct, 200.0, 1.0, "gegenphasig: Breite");
        NEAR (s.correlation, -1.0, 0.01, "gegenphasig: Korrelation");
    }
    // 3) True Peak: fs/4 mit 45 Grad Phase, Samples bei -3 dB, echte Spitze bei 0 dB
    {
        std::vector<float> x (n);
        for (size_t i = 0; i < n; ++i) x[i] = (float) std::sin (2.0 * kPi * (fs / 4.0) * (double) i / fs + kPi / 4.0);
        const auto s = run (fs, x, x);
        NEAR (s.samplePeakDb, -3.01, 0.05, "Sample Peak");
        CHECK (s.truePeakDb > -0.5 && s.truePeakDb < 0.4, "True Peak muss bei etwa 0 dBTP liegen");
    }
    // 4) Stille -> keine Messung, kein Absturz
    {
        std::vector<float> x (n, 0.0f);
        const auto s = run (fs, x, x);
        CHECK (! s.valid, "Stille ist keine gültige Messung");
    }
    // 5) Leiser Anfang wird ausgeblendet (Gate): 10 s sehr leise + 10 s laut = nur der laute Teil zählt
    {
        std::vector<float> x (n);
        for (size_t i = 0; i < n; ++i) x[i] = (float) ((i < n / 2 ? 0.00001 : 0.1) * std::sin (2.0 * kPi * 1000.0 * (double) i / fs));
        const auto s = run (fs, x, x);
        NEAR (s.lufs, -20.0, 0.3, "Lautheit mit leisem Anfang");
        NEAR (s.durationSec, 10.0, 0.8, "ausgewertete Dauer");
    }
    // 6) Profil: Rundlauf + Empfehlung
    {
        afg::Profile p;
        p.name = "Test Profil";
        for (int k = 0; k < 3; ++k)
        {
            afg::SongEntry e;
            e.name = "Song " + std::to_string (k);
            e.snap.valid = true; e.snap.durationSec = 100;
            for (int b = 0; b < afg::kNumBands; ++b)
            {
                e.snap.bandDb[(size_t) b] = -30.0f - 3.0f * (float) b / 4.0f + 0.2f * (float) k;
                e.snap.bandWidth[(size_t) b] = 0.2f;
            }
            e.snap.lufs = -10.0f; e.snap.truePeakDb = -1.0f; e.snap.widthPct = 60; e.snap.lra = 5;
            p.songs.push_back (e);
        }
        p.recompute();
        afg::Profile q;
        CHECK (afg::Profile::parse (p.serialise(), q), "Profil lesbar");
        CHECK (q.songs.size() == 3 && q.name == "Test Profil", "Profil vollständig");
        NEAR (q.lufsMean, -10.0, 0.01, "Profil: mittlere Lautheit");

        // Eigener Mix: Bereich 200-315 Hz um 6 dB zu laut
        afg::Snapshot mine = p.songs[0].snap;
        mine.bandDb[9] += 6.0f; mine.bandDb[10] += 6.0f; mine.bandDb[11] += 6.0f;
        mine.lufs = -16.0f; mine.truePeakDb = -6.0f;
        const auto rep = afg::analyse (mine, afg::Target::fromProfile (q));
        CHECK (rep.enoughData, "genug Daten");
        bool foundEq = false, foundLoud = false;
        for (auto& a : rep.advice)
        {
            if (a.tool == "EQ" && a.action.find ("Bell -") != std::string::npos) foundEq = true;
            if (a.tool == "Limiter" && a.action.find ("+6") != std::string::npos) foundLoud = true;
        }
        CHECK (foundEq, "EQ-Absenkung erwartet");
        CHECK (foundLoud, "Limiter-Gain +6 dB erwartet");

        const auto same = afg::analyse (p.songs[1].snap, afg::Target::fromProfile (q));
        CHECK (same.score > 90.0f, "Referenz gegen eigenes Profil: hohe Ähnlichkeit");
    }

    if (failures == 0) std::puts ("Alle Prüfungen bestanden.");
    return failures == 0 ? 0 : 1;
}
