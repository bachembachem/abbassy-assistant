// Automatische Prüfungen des Analyse-Kerns (laufen bei jedem Build auf GitHub).
#include <cstring>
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


    // ---- Hub (gemeinsamer Speicher) und Zuordnung zu Kanälen ------------------------------
    {
        auto& hub = afg::Hub::get();
        CHECK (hub.available(), "Hub verfügbar");
        const uint64_t idA = 0x1111222233334444ull, idB = 0x5555666677778888ull;
        const int sa = hub.claimSlot (idA), sb = hub.claimSlot (idB);
        CHECK (sa >= 0 && sb >= 0 && sa != sb, "zwei Plätze");
        CHECK (hub.claimSlot (idA) == sa, "gleicher Platz für gleiche ID");

        afg::ChannelInfo a;
        a.id = idA; a.role = 6; a.level = 0; a.valid = 1; a.durationSec = 30.0f; a.lufs = -20.0f;
        std::strcpy (a.label, "Lead");
        a.bandDb = afg::makeBandArray (-60.0f);
        a.bandDb[10] = -40.0f;                    // Harmonium: viel bei ca. 250 Hz
        a.heartbeatMs = afg::Hub::nowMs();
        hub.publish (sa, a);

        afg::ChannelInfo b = a;
        b.id = idB; b.role = 2; std::strcpy (b.label, "Bass");
        b.bandDb[10] = -52.0f;
        b.heartbeatMs = afg::Hub::nowMs();
        hub.publish (sb, b);

        auto all = hub.readAll();
        int found = 0;
        for (auto& c : all) if (c.id == idA || c.id == idB) ++found;
        CHECK (found == 2, "beide Kanäle lesbar");

        // alte Meldungen verschwinden
        afg::ChannelInfo old = b; old.heartbeatMs = afg::Hub::nowMs() - 10000;
        hub.publish (sb, old);
        int still = 0;
        for (auto& c : hub.readAll()) if (c.id == idB) ++still;
        CHECK (still == 0, "veralteter Kanal wird ignoriert");
        hub.publish (sb, b);

        const uint32_t g0 = hub.resetGeneration();
        hub.bumpReset();
        CHECK (hub.resetGeneration() == g0 + 1, "Reset-Zähler");

        // Mix: Bereich um 250 Hz ist zu laut, Harmonium ist der Hauptverursacher
        afg::Profile prof; prof.name = "T";
        for (int i = 0; i < 3; ++i)
        {
            afg::SongEntry e; e.name = "s"; e.snap.valid = true; e.snap.durationSec = 100.0;
            e.snap.lufs = -10.0f; e.snap.truePeakDb = -1.0f; e.snap.widthPct = 60.0f;
            for (int k = 0; k < afg::kNumBands; ++k) e.snap.bandDb[(size_t) k] = -50.0f - 0.5f * (float) k;
            prof.songs.push_back (e);
        }
        prof.recompute();
        afg::Snapshot mine = prof.songs[0].snap;
        mine.bandDb[9] += 6.0f; mine.bandDb[10] += 6.0f; mine.bandDb[11] += 6.0f;
        // Kanalenergie so setzen, dass das Harmonium den Bereich dominiert
        a.bandDb = afg::makeBandArray (-90.0f); b.bandDb = afg::makeBandArray (-90.0f);
        for (int k = 9; k <= 11; ++k)
        {
            a.bandDb[(size_t) k] = mine.bandDb[(size_t) k] - 1.0f;     // ca. 80 %
            b.bandDb[(size_t) k] = mine.bandDb[(size_t) k] - 8.0f;     // ca. 16 %
        }
        auto rep = afg::analyse (mine, afg::Target::fromProfile (prof));
        afg::attributeToChannels (rep, mine, { a, b });
        bool named = false;
        for (auto& adv : rep.advice)
            if (adv.tool == "EQ" && adv.track.find ("Harmonium") != std::string::npos
                && adv.action.find ("Auf Harmonium") == 0 && adv.action.find (" -") != std::string::npos)
                named = true;
        CHECK (named, "EQ-Hinweis nennt das Harmonium als Verursacher");

        hub.release (sa, idA);
        hub.release (sb, idB);
    }

    // ---- Profile teilen und zusammenführen --------------------------------------------------
    {
        afg::Profile a, b;
        a.name = "Mahali"; a.author = "Ich"; a.description = "Harmonium, Tabla";
        b.name = "Klassik"; b.author = "Kollege";
        for (int i = 0; i < 2; ++i)
        {
            afg::SongEntry e; e.name = "a" + std::to_string (i); e.path = "/Users/ich/Musik/geheim/a.wav";
            e.snap.valid = true; e.snap.durationSec = 100.0; e.snap.lufs = -10.0f - (float) i; e.snap.truePeakDb = -1.0f;
            e.snap.bandDb = afg::makeBandArray (-50.0f);
            a.songs.push_back (e);
        }
        afg::SongEntry e; e.name = "k0"; e.path = "/Users/kollege/x.wav";
        e.snap.valid = true; e.snap.durationSec = 90.0; e.snap.lufs = -12.0f; e.snap.truePeakDb = -1.0f;
        e.snap.bandDb = afg::makeBandArray (-55.0f);
        b.songs.push_back (e);
        a.recompute(); b.recompute();

        const std::string shared = a.serialise (true);
        CHECK (shared.find ("/Users/") == std::string::npos, "Teilen: keine Dateipfade in der Datei");
        CHECK (a.serialise (false).find ("/Users/ich") != std::string::npos, "Lokal: Pfade bleiben erhalten");
        afg::Profile back;
        CHECK (afg::Profile::parse (shared, back), "geteiltes Profil lesbar");
        CHECK (back.author == "Ich" && back.description == "Harmonium, Tabla" && back.songs.size() == 2, "Autor, Beschreibung und Songs kommen an");

        const auto m = afg::Profile::merge (a, b, "Mahali + Klassik");
        CHECK (m.songs.size() == 3, "Zusammenführen: 3 Songs");
        bool fromOk = false;
        for (auto& s : m.songs) if (s.name == "k0" && s.from == "Kollege") fromOk = true;
        CHECK (fromOk, "Zusammenführen: Herkunft der Songs bleibt erhalten");
        CHECK (afg::Profile::merge (a, a, "x").songs.size() == 2, "Zusammenführen: doppelte Songs nur einmal");

        // Altes Dateiformat ohne Autor und ohne Herkunft bleibt lesbar
        std::string old = "AFGPROFILE 1\nname\tAlt\nboost\t" + std::string ("0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0") + "\n";
        afg::Profile oldP;
        CHECK (afg::Profile::parse (old, oldP) && oldP.name == "Alt" && oldP.author.empty(), "altes Format lesbar");
    }

    if (failures == 0) std::puts ("Alle Prüfungen bestanden.");
    return failures == 0 ? 0 : 1;
}
