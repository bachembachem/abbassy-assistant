// Automatische Prüfungen des Analyse-Kerns (laufen bei jedem Build auf GitHub).
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Advisor.h"
#include "PluginCatalog.h"
#include "Analyzer.h"
#include "Dsp.h"
#include "Profile.h"
#include "Roles.h"
#include "Simulation.h"
#include "Learn.h"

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

    // ---- Gleitendes Fenster -----------------------------------------------------------------------
    {
        // 30 s laut bei 1 kHz, danach 30 s leiser bei 100 Hz: Fenster 20 s sieht nur den zweiten Teil
        const size_t m = (size_t) (fs * 60);
        std::vector<float> x (m);
        for (size_t i = 0; i < m; ++i)
            x[i] = i < m / 2 ? (float) (0.3 * std::sin (2.0 * kPi * 1000.0 * (double) i / fs))
                             : (float) (0.05 * std::sin (2.0 * kPi * 100.0 * (double) i / fs));
        afg::Analyzer a; a.prepare (fs);
        for (size_t pos = 0; pos < m; pos += 480) a.process (x.data() + pos, x.data() + pos, (int) std::min<size_t> (480, m - pos));
        const auto all = a.snapshot(), win = a.snapshot (20.0);
        CHECK (win.durationSec > 17.0 && win.durationSec < 21.0, "Fenster: Dauer etwa 20 s");
        CHECK (all.bandDb[16] > all.bandDb[6] - 30.0f, "Langzeit enthält den 1-kHz-Teil");
        CHECK (win.bandDb[16] < win.bandDb[6] - 20.0f, "Fenster enthält nur den 100-Hz-Teil");
        CHECK (win.lufs < all.lufs - 3.0f, "Fenster: Lautheit niedriger als Langzeit");
        CHECK (win.truePeakDb < -20.0f && all.truePeakDb > -12.0f, "Fenster: True Peak nur aus dem Fenster");
    }

    // ---- Spektrumanzeige ---------------------------------------------------------------------------
    {
        std::vector<float> x (afg::LiveSpectrum::kN);
        for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.1 * std::sin (2.0 * kPi * 1000.0 * (double) i / fs));
        afg::LiveSpectrum ls;
        std::vector<float> out (afg::LiveSpectrum::kPoints);
        ls.compute (x.data(), fs, out.data());
        int best = 0;
        for (int i = 0; i < afg::LiveSpectrum::kPoints; ++i) if (out[(size_t) i] > out[(size_t) best]) best = i;
        NEAR (afg::LiveSpectrum::pointFreq (best), 1000.0, 90.0, "Live-Spektrum: Spitze bei 1 kHz");
        CHECK (out[(size_t) afg::LiveSpectrum::kPoints - 1] <= afg::kDbFloor + 0.1f, "Oberhalb der halben Abtastrate: kein Signal");
    }

    // ---- Frequenzgruppen-Verlauf -----------------------------------------------------------------
    {
        afg::BandEnvelope env; env.prepare (fs);
        std::vector<float> x ((size_t) fs * 2);
        for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.2 * std::sin (2.0 * kPi * 60.0 * (double) i / fs));
        int bins = 0; float g0 = -200, g3 = 0;
        env.process (x.data(), x.data(), (int) x.size(), 10.0, [&] (int id, const float* db) { ++bins; if (id > 215) { g0 = db[0]; g3 = db[3]; } });
        CHECK (bins >= 38 && bins <= 41, "Verlauf: 40 Abschnitte in 2 s");
        CHECK (g0 > -20.0f && g3 < g0 - 40.0f, "Verlauf: 60 Hz landet in der Tiefbass-Gruppe");
    }

    // ---- Hub: Verlauf und Problem-Markierung ------------------------------------------------------
    {
        auto& hub = afg::Hub::get();
        const uint64_t id = 0xabcdef0123456789ull;
        const int s = hub.claimSlot (id);
        const float db[4] = { -20.0f, -30.0f, -40.0f, -50.0f };
        for (int i = 0; i < 100; ++i) hub.writeBin (s, id, 1000 + i, db);
        const auto tl = hub.readTimeline (s);
        CHECK (tl.size() == 100 && tl.front().id == 1000 && tl.back().id == 1099, "Hub-Verlauf: 100 Abschnitte");
        NEAR (tl[5].db[1], -30.0, 0.6, "Hub-Verlauf: Wert");
        uint8_t lv[afg::kHubSlots] {};
        lv[s] = 200;
        hub.setProblems (lv);
        CHECK (hub.problemOf (s) == 200, "Problem-Markierung");
        hub.release (s, id);
    }

    // ---- Rollen: Lernen, Pegel, Kompressor, Sidechain ----------------------------------------------
    {
        const auto c = afg::compressorFor (afg::RoleVocal, -3.0f, 4.0f, 120.0f, false);
        NEAR (c.thresholdDb, -3.0 - 4.0 * 3.0 / 2.0, 0.26, "Kompressor: Threshold aus Spitze, Reduktion, Ratio");
        CHECK (c.ratio == 3.0f && c.attackMs > 5.0f, "Kompressor: Gesang 3:1");
        const auto pc = afg::compressorFor (afg::RoleSnare, -4.0f, 4.0f, 120.0f, true);
        CHECK (pc.parallel && pc.ratio == 8.0f && pc.mixPct >= 30.0f && pc.mixPct <= 50.0f, "Parallel-Kompressor: 8:1, Anteil 30 bis 50 %");
        CHECK (afg::describe (pc).find ("Anteil") != std::string::npos, "Beschreibung nennt den Anteil");

        // Profil mit Kick-Wert: Kick liegt im Vorbild -8 LU zum Mix, aktuell -14 LU
        afg::Profile prof; prof.name = "P";
        afg::RoleStat rs; rs.role = afg::RoleKick; rs.relLevelDb = -8.0f; rs.plr = 12.0f; rs.norm = afg::makeBandArray (0.0f);
        prof.addRoleSample (rs); prof.addRoleSample (rs);
        CHECK (prof.findRole (afg::RoleKick) != nullptr && prof.findRole (afg::RoleKick)->count == 2, "RoleStat: Mittelwert aus 2 Mixen");
        afg::Profile back;
        CHECK (afg::Profile::parse (prof.serialise (true), back) && back.findRole (afg::RoleKick) != nullptr, "RoleStat: Datei-Rundlauf");
        NEAR (back.findRole (afg::RoleKick)->relLevelDb, -8.0, 0.01, "RoleStat: Wert nach Rundlauf");

        afg::Snapshot master; master.valid = true; master.durationSec = 60; master.lufs = -10.0f; master.truePeakDb = -1.0f;
        master.bandDb = afg::makeBandArray (-50.0f);
        afg::ChannelInfo kick; kick.id = 1; kick.role = afg::RoleKick; kick.valid = 1; kick.slot = 3; kick.durationSec = 60;
        kick.lufs = -24.0f; kick.truePeakDb = -4.0f; kick.bandDb = afg::makeBandArray (-60.0f); kick.durationLong = 60;
        kick.trimDb = 1.0f;
        afg::Report rep; rep.enoughData = true;
        afg::adviseRoles (rep, master, { kick }, &back, 120.0f);
        bool lvl = false, dyn = false;
        for (auto& a : rep.advice)
        {
            if (a.id == "lvl:14" && a.action.find ("lauter") != std::string::npos && a.slot == 3 && a.detail.find ("1,0 dB") != std::string::npos) lvl = true;
            if (a.id == "dyn:14" && a.tool == "Parallel-Kompressor" && a.detail.find ("Threshold") != std::string::npos && ! a.why.empty()) dyn = true;
        }
        CHECK (lvl, "Rolle: Kick zu leise, mit Pegel-Regler-Angabe");
        CHECK (dyn, "Rolle: Kick-Spitzen, Parallel-Kompressor mit Begründung");

        // Wiedergabe der Werte für "Mix als Vorbild"
        afg::Snapshot ml = master;
        afg::ChannelInfo k2 = kick; k2.lufsLong = -18.0f; k2.truePeakLong = -5.0f; k2.bandDbLong = afg::makeBandArray (-60.0f); k2.durationLong = 60;
        const auto stats = afg::measureRoleStats ({ k2 }, ml);
        CHECK (stats.size() == 1 && std::fabs (stats[0].relLevelDb + 8.0f) < 0.01f && std::fabs (stats[0].plr - 13.0f) < 0.01f, "Rollen-Werte für das Profil");

        // Sidechain: Kick und Bass spielen gleichzeitig im Tiefbass
        afg::ChannelInfo bass = kick; bass.id = 2; bass.role = afg::RoleBass; bass.slot = 4; bass.lufs = -18.0f; bass.truePeakDb = -8.0f;
        kick.bandDb = afg::makeBandArray (-90.0f); bass.bandDb = afg::makeBandArray (-90.0f); master.bandDb = afg::makeBandArray (-90.0f);
        for (int b = 0; b <= 6; ++b) { kick.bandDb[(size_t) b] = -40.0f; bass.bandDb[(size_t) b] = -38.0f; master.bandDb[(size_t) b] = -35.0f; }
        afg::ChannelTimeline tk, tb; tk.slot = 3; tb.slot = 4;
        for (int i = 0; i < 200; ++i)
        {
            afg::TimelineBin a; a.id = 500 + i; for (auto& v : a.db) v = -90.0f;
            auto b = a;
            if (i % 8 < 3) a.db[0] = -20.0f;           // Kick-Schläge
            if (i % 8 < 6) b.db[0] = -22.0f;           // Bass spielt länger
            tk.bins.push_back (a); tb.bins.push_back (b);
        }
        afg::Report r2; r2.enoughData = true;
        afg::adviseSidechain (r2, master, { kick, bass }, { tk, tb }, 120.0f);
        bool sc = false;
        for (auto& a : r2.advice)
            if (a.tool == "Sidechain" && a.slot == 4 && a.detail.find ("Ratio 4:1") != std::string::npos && a.why.find ("FL Studio") != std::string::npos) sc = true;
        CHECK (sc, "Sidechain: Kick ducked Bass, mit Werten und Begründung");

        // Ohne Überlappung kein Hinweis
        afg::ChannelTimeline tb2 = tb;
        for (size_t i = 0; i < tb2.bins.size(); ++i) { tb2.bins[i].db[0] = (i % 8 >= 4) ? -22.0f : -90.0f; }
        for (size_t i = 0; i < tk.bins.size(); ++i) tk.bins[i].db[0] = (i % 8 < 3) ? -20.0f : -90.0f;
        afg::Report r3; r3.enoughData = true;
        afg::adviseSidechain (r3, master, { kick, bass }, { tk, tb2 }, 120.0f);
        CHECK (r3.advice.empty(), "Sidechain: kein Hinweis ohne gleichzeitiges Spielen");

        // Problem-Markierung aus offenen Hinweisen
        uint8_t lv[afg::kHubSlots];
        afg::problemLevels (r2.advice, lv);
        CHECK (lv[4] > 0 && lv[3] == 0, "Problem-Markierung nur am betroffenen Kanal");
    }

    // ---- Hall / Delay ------------------------------------------------------------------------------
    {
        afg::Snapshot master; master.valid = true; master.durationSec = 60; master.lufs = -10.0f; master.bandDb = afg::makeBandArray (-50.0f);
        afg::ChannelInfo fx; fx.id = 7; fx.role = afg::RoleReverbReturn; fx.valid = 1; fx.slot = 9; fx.durationSec = 60; fx.lufs = -14.0f; fx.truePeakDb = -8.0f;
        fx.bandDb = afg::makeBandArray (-60.0f);
        for (int b = 0; b <= 10; ++b) fx.bandDb[(size_t) b] = -50.0f;
        afg::Report rep; rep.enoughData = true;
        afg::adviseEffects (rep, master, { fx }, nullptr, 100.0f);
        bool lvl = false, hp = false, timing = false;
        for (auto& a : rep.advice)
        {
            if (a.id == "fx:level") lvl = true;
            if (a.id == "fx:hp") hp = true;
            if (a.id == "fx:timing" && a.detail.find ("600 ms") != std::string::npos) timing = true;   // 1/4 bei 100 BPM
        }
        CHECK (lvl && hp && timing, "Hall: Pegel, Hochpass und Zeitwerte aus dem Tempo");
    }

    // ---- Titelliste ------------------------------------------------------------------------------
    {
        afg::Profile p; p.name = "Liste"; p.author = "Ich";
        for (int i = 0; i < 3; ++i) { afg::SongEntry e; e.name = "Titel " + std::to_string (i + 1); p.songs.push_back (e); }
        const auto txt = p.titleList();
        CHECK (txt.find ("1. Titel 1\n2. Titel 2\n3. Titel 3") != std::string::npos, "Titelliste: nummeriert, ein Titel pro Zeile");
    }

    // ---- 1.8.0: Zweck, Vorher/Nachher, Stilnotiz, Instrument, Stimme, Plugins, Labor -----------------------
    {
        auto mk = [] (float lufs, float hi)
        {
            afg::SongEntry e; e.name = "S"; e.snap.valid = true; e.snap.lufs = lufs; e.snap.truePeakDb = lufs + 9; e.snap.durationSec = 100;
            e.snap.bandDb = afg::makeBandArray (-40.0f);
            for (int b = 20; b < afg::kNumBands; ++b) e.snap.bandDb[(size_t) b] = -40.0f + hi;
            return e;
        };
        afg::Profile p; p.name = "Neu"; p.note = "Tabla vorne\nBass hart\tTab";
        auto s1 = mk (-9.0f, 0.0f); s1.favorite = true; s1.tag = "traditionell"; s1.kind = afg::KindMaster;
        auto s2 = mk (-14.0f, 0.0f); s2.purpose = afg::PurposeVoice;
        p.songs = { s1, s2 };
        afg::PairEntry pe; pe.name = "Lied A"; pe.before = mk (-16.0f, 0.0f); pe.after = mk (-10.0f, 4.0f);
        p.pairs.push_back (pe);
        afg::InstrumentRef ir; ir.role = afg::RolePiano; ir.name = "Klavier"; ir.plr = 12.0f; p.instruments.push_back (ir);
        p.recompute();
        NEAR (p.lufsMean, -9.0, 0.01, "Lautheit nur aus Mastering-Referenz mit Zweck Gesamt");
        CHECK (p.hasVoiceReference(), "Stimmen-Referenz erkannt");
        afg::Profile q;
        CHECK (afg::Profile::parse (p.serialise(), q), "Profil mit Neuerungen lesbar");
        CHECK (q.songs.size() == 2 && q.songs[0].favorite && q.songs[0].tag == "traditionell" && q.songs[0].kind == afg::KindMaster
               && q.songs[1].purpose == afg::PurposeVoice, "Zweck, Favorit, Art und Merkmal bleiben erhalten");
        CHECK (q.note == p.note.substr (0, 11) + "\n" + "Bass hart    Tab" || q.note.find ("Tabla vorne\nBass hart") == 0, "Stilnotiz bleibt erhalten (Zeilenumbruch)");
        CHECK (q.pairs.size() == 1 && q.pairs[0].name == "Lied A" && q.pairs[0].after.snap.valid && q.pairs[0].before.snap.valid, "Vorher/Nachher bleibt erhalten");
        CHECK (q.instruments.size() == 1 && q.instruments[0].role == afg::RolePiano, "Instrument-Referenz bleibt erhalten");
        const auto pl = q.pairLearning();
        NEAR (pl.dLufs, 6.0, 0.01, "Gelernt: Lautheit +6");
        CHECK (pl.dGroup[3] > 2.0f, "Gelernt: Höhen angehoben");
        afg::RoleStat rs;
        CHECK (q.effectiveRole (afg::RolePiano, rs) && rs.plr > 11.9f, "Instrument-Referenz ersetzt Dynamik der Rolle");

        afg::Snapshot master; master.valid = true; master.durationSec = 60; master.lufs = -13.0f; master.bandDb = afg::makeBandArray (-40.0f);
        afg::Report rep; rep.enoughData = true;
        afg::Advice la; la.id = "master:loudness"; la.action = "Limiter-Gain +3,0 dB"; la.why = "Ziel.";
        rep.advice.push_back (la);
        afg::advisePairs (rep, master, &q);
        bool lufs = false, hf = false; int loud = 0;
        for (auto& a : rep.advice) { if (a.id == "pair:lufs") lufs = true; if (a.id == "master:loudness") ++loud; if (a.id == "pair:band3") hf = true; }
        CHECK (! lufs && loud == 1 && hf, "Master-Ideen aus Vorher/Nachher, nur ein Lautheits-Hinweis");
        CHECK (rep.advice[0].why.find ("absolute") != std::string::npos, "Paar-Unterschied nur als Hintergrund im Lautheits-Hinweis");
    }
    {
        // Stimme verdeckt: Gitarre dominiert im Präsenzbereich
        afg::Snapshot master; master.valid = true; master.durationSec = 60; master.lufs = -12.0f; master.bandDb = afg::makeBandArray (-40.0f);
        afg::ChannelInfo v; v.id = 1; v.role = afg::RoleVocal; v.valid = 1; v.slot = 1; v.durationSec = 60; v.lufs = -16.0f; v.bandDb = afg::makeBandArray (-60.0f);
        afg::ChannelInfo g; g.id = 2; g.role = afg::RoleGuitar; g.valid = 1; g.slot = 2; g.durationSec = 60; g.lufs = -14.0f; g.bandDb = afg::makeBandArray (-60.0f);
        for (int b = 19; b <= 23; ++b) { v.bandDb[(size_t) b] = -55.0f; g.bandDb[(size_t) b] = -40.0f; master.bandDb[(size_t) b] = -39.0f; }
        afg::Report rep; rep.enoughData = true;
        afg::adviseVoice (rep, master, { v, g }, {}, nullptr);
        bool head = false, comp = false;
        for (auto& a : rep.advice) { if (a.id == "voice:masked") head = true; if (a.id.rfind ("voice:mask:", 0) == 0) comp = true; }
        CHECK (head && comp, "Stimme: Maskierung erkannt und Konkurrent benannt");
        afg::finishReport (rep);
        bool rec = false;
        for (auto& a : rep.advice) if (a.id.rfind ("voice:mask:", 0) == 0 && ! a.recommend.empty()) rec = true;
        CHECK (rec, "Plugin-Empfehlung an Hinweis");
    }
    {
        afg::setInstalledPlugins (afg::parsePluginList ("# Kommentar\nFabFilter Pro-Q 4\n  Waves S1 Imager  \n"));
        CHECK (afg::installedPlugins().size() == 2, "Plugin-Liste lesen");
        CHECK (afg::recommendTool (afg::ToolKind::EqParametric).find ("Pro-Q 4") != std::string::npos, "EQ-Empfehlung nutzt installiertes Plugin");
        CHECK (afg::recommendTool (afg::ToolKind::Imager).find ("S1") != std::string::npos, "Imager-Empfehlung");
        CHECK (afg::recommendTool (afg::ToolKind::Reverb).find ("Fruity Reverb") != std::string::npos, "Rückfall auf FL-eigenes Plugin");
        afg::setInstalledPlugins ({});
        std::vector<float> env (120, -20.0f);
        for (size_t i = 60; i < env.size(); ++i) env[i] = -12.0f;
        const auto ideas = afg::laborIdeas (env);
        bool jump = false;
        for (auto& i : ideas) if (i.title.find ("1:00") != std::string::npos) jump = true;
        CHECK (jump, "Labor: Sprung bei 1:00 erkannt");
    }


    // 1.9: Geräte-Simulation und Shelf-Überschrift
    {
        afg::Snapshot m; m.valid = true; m.durationSec = 100; m.lufs = -12;
        for (int b = 0; b < afg::kNumBands; ++b) { m.bandDb[(size_t) b] = -40.0f; m.bandWidth[(size_t) b] = 0.5f; }
        const auto ph = afg::simulateDevice (m, 1);
        CHECK (ph.valid, "Handy-Simulation gültig");
        CHECK (ph.lowLossDb < -12.0f, "Handy: Bass fehlt deutlich");
        NEAR (ph.sideLossDb, 10.0 * std::log10 (0.5), 0.1, "Handy: Mono-Verlust bei 50 % Seitenanteil");
        const auto car = afg::simulateDevice (m, 0);
        CHECK (car.lowLossDb > 0.0f, "Auto: Bass wird mehr");
        CHECK (afg::deviceGainDb (1, 1000.0f) > -1.0f && afg::deviceGainDb (1, 1000.0f) < 6.0f, "Handy: 1 kHz bleibt");
        afg::DeviceFilter f; f.prepare (48000.0); f.setDevice (1);
        std::vector<float> l (48000), r (48000);
        for (size_t i = 0; i < l.size(); ++i) { l[i] = r[i] = (float) (0.3 * std::sin (2.0 * kPi * 60.0 * (double) i / 48000.0)); }
        f.process (l.data(), r.data(), (int) l.size());
        double e = 0; for (size_t i = 24000; i < l.size(); ++i) e += (double) l[i] * l[i];
        CHECK (e / 24000.0 < 0.0045 * 0.1, "Filter: 60 Hz wird auf dem Handy stark gedämpft");

        afg::Advice a; a.action = "Auf Summe: Low-Shelf +1,0 dB ab 100 Hz"; a.track = "Summe";
        afg::Report rep; rep.advice.push_back (a);
        afg::finishReport (rep);
        CHECK (rep.advice[0].headline.find ("anheben") != std::string::npos, "Low-Shelf +1,0 dB heisst anheben");
        afg::Advice c; c.action = "Auf Bass: High-Shelf -2,0 dB ab 4 kHz"; c.track = "Bass";
        afg::Report rep2; rep2.advice.push_back (c);
        afg::finishReport (rep2);
        CHECK (rep2.advice[0].headline.find ("absenken") != std::string::npos, "High-Shelf -2,0 dB heisst absenken");
    }


    // 1.9: Phase, Mono, Übersteuern, Summe
    {
        afg::Snapshot m; m.valid = true; m.durationSec = 100; m.lufs = -12; m.correlation = 0.5f; m.lowWidthPct = 40.0f;
        for (int b = 0; b < afg::kNumBands; ++b) { m.bandDb[(size_t) b] = -40.0f; m.bandWidth[(size_t) b] = b < 9 ? 0.6f : 0.3f; }
        afg::Report rep; rep.enoughData = true;
        std::vector<afg::ChannelInfo> chs;
        for (int i = 0; i < 2; ++i)
        {
            afg::ChannelInfo c; c.role = i == 0 ? afg::RoleKick : afg::RoleBass; c.slot = i; c.durationLong = 60; c.lufsLong = -20; c.valid = 1;
            c.bandDbLong = afg::makeBandArray (-50.0f);
            for (int b = 2; b <= 8; ++b) c.bandDbLong[(size_t) b] = -36.0f;      // starker Bass in beiden
            c.correlation = i == 1 ? -0.4f : 0.9f;
            c.clipCount = i == 0 ? 5 : 0;
            chs.push_back (c);
        }
        for (int b = 2; b <= 8; ++b) m.bandDb[(size_t) b] = -50.0f;              // Master hat dort viel weniger (Auslöschung)
        afg::advisePhase (rep, m, chs);
        bool monoBass = false, phaseCh = false, clip = false, phaseLow = false;
        for (auto& a : rep.advice)
        {
            if (a.id == "mono:bass") monoBass = true;
            if (a.id == "phase:ch:1") phaseCh = true;
            if (a.id == "dist:ch:0") clip = true;
            if (a.id == "phase:low") phaseLow = true;
        }
        CHECK (monoBass, "Mono-Verlust im Bass wird gemeldet");
        CHECK (phaseCh, "gegenphasiger Kanal wird gemeldet");
        CHECK (clip, "Übersteuern wird gemeldet");
        CHECK (phaseLow, "Auslöschung im Bass wird gemeldet");
        // Zähler für Vollaussteuerung
        afg::Analyzer an; an.prepare (48000.0);
        std::vector<float> x (48000, 0.1f);
        for (int i = 1000; i < 1010; ++i) x[(size_t) i] = 1.0f;
        for (int i = 5000; i < 5004; ++i) x[(size_t) i] = 1.0f;
        for (size_t pos = 0; pos < x.size(); pos += 480) an.process (x.data() + pos, x.data() + pos, 480);
        CHECK (an.snapshot().clipCount == 4, "Analyzer zählt zwei Stellen je Kanal (links und rechts)");
        // Kanalnamen: ohne Namen wird nummeriert
    }


    // 1.9: Lernbereich
    {
        afg::Report r1; afg::Advice a; a.id = "dyn:3"; a.severity = 8; r1.advice.push_back (a);
        afg::Advice e; e.id = "eq:200-315"; e.severity = 6; e.bandLo = 9; e.bandHi = 11; e.mixGainDb = -3.0f; r1.advice.push_back (e);
        afg::Advice g; g.id = "eq:ok"; g.isGood = true; r1.advice.push_back (g);
        const auto cats = afg::categoriesOf (r1, 0);
        CHECK (cats.count ("comp") == 1 && cats.count ("mud") == 1 && cats.size() == 2, "Kategorien aus Hinweisen");
        afg::LearnLog log;
        const int s1 = log.newSong();
        afg::LearnEntry a1; a1.stamp = 1000; a1.songId = s1; a1.cats = cats; a1.style = "Mahali"; log.add (a1);
        afg::LearnEntry a2; a2.stamp = 2000; a2.songId = s1; a2.cats["mud"] = 5.0f; a2.style = "Mahali"; log.add (a2);
        const int s2 = log.newSong();
        afg::LearnEntry b1; b1.stamp = 3000; b1.songId = s2; b1.cats = cats; b1.style = "Mahali"; log.add (b1);
        const auto st = log.stats();
        bool compTwo = false, compFixed = false;
        for (auto& x : st) if (x.id == "comp") { compTwo = x.songsSeen == 2; compFixed = x.fixedCount == 1; }
        CHECK (compTwo, "Kompression fiel in 2 Songs auf");
        CHECK (compFixed, "Kompression wurde im 1. Song behoben");
        const auto back = afg::LearnLog::parse (log.serialise());
        CHECK (back.entries.size() == 3 && back.stats().size() == st.size(), "Lernprotokoll lässt sich speichern und laden");
        CHECK (log.markdown().find ("Parallelkompression") != std::string::npos, "Lernprotokoll enthält Vorlage");
    }

    if (failures == 0) std::puts ("Alle Prüfungen bestanden.");
    return failures == 0 ? 0 : 1;
}
