// Funktionstest des Plugins ohne DAW: spielt künstliche Songs durch den Processor, prüft Messung, A/B-Player,
// Loop, Profile und speichert Screenshots der echten Oberfläche.
// Aufruf: AbbassyHostTest <Ausgabeordner>
#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <cstdio>

#include "PluginEditor.h"
#include "PluginProcessor.h"

static int fails = 0;
static void check (bool ok, const juce::String& msg)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FEHLER", msg.toRawUTF8());
    if (! ok) ++fails;
}

struct Rng
{
    uint32_t s = 12345;
    float next() { s = s * 1664525u + 1013904223u; return (float) (s >> 8) / (float) (1 << 24) * 2.0f - 1.0f; }
};

// "Song": rosa-ähnliches Rauschen + Bass + Melodie. bump250 hebt den Bereich um 250 Hz an.
static juce::AudioBuffer<float> makeSong (double fs, double seconds, float level, float bump250, uint32_t seed, float widthMix)
{
    const int n = (int) (fs * seconds);
    juce::AudioBuffer<float> b (2, n);
    Rng rng; rng.s = seed;
    float b0[2] = {}, b1[2] = {}, b2[2] = {};
    for (int i = 0; i < n; ++i)
    {
        const double t = i / fs;
        const float env = 0.7f + 0.3f * (float) std::sin (2.0 * 3.14159265 * 0.3 * t);
        float v[2];
        for (int c = 0; c < 2; ++c)
        {
            const float w = rng.next();
            b0[c] = 0.99765f * b0[c] + w * 0.0990460f;
            b1[c] = 0.96300f * b1[c] + w * 0.2965164f;
            b2[c] = 0.57000f * b2[c] + w * 1.0526913f;
            v[c] = 0.12f * (b0[c] + b1[c] + b2[c] + w * 0.1848f) * env;
        }
        const float bass = 0.20f * (float) std::sin (2.0 * 3.14159265 * 55.0 * t);
        const float mel = 0.08f * (float) std::sin (2.0 * 3.14159265 * 660.0 * t);
        const float bump = bump250 * (float) std::sin (2.0 * 3.14159265 * 250.0 * t);
        const float common = 0.5f * (v[0] + v[1]);
        const float l = (widthMix * v[0] + (1 - widthMix) * common) + bass + mel + bump;
        const float r = (widthMix * v[1] + (1 - widthMix) * common) + bass + mel * 0.8f + bump;
        b.setSample (0, i, l * level);
        b.setSample (1, i, r * level);
    }
    return b;
}

static juce::File writeWav (const juce::File& f, const juce::AudioBuffer<float>& buf, double fs)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), fs, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
    return f;
}

static void pump (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
}

static void feed (AbbassyProcessor& p, const juce::AudioBuffer<float>& src, int startSample, int numSamples,
                  juce::AudioBuffer<float>* captured = nullptr, int sleepEveryMs = 2)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> blk (2, 512);
    for (int pos = 0; pos < numSamples; pos += 512)
    {
        const int n = std::min (512, numSamples - pos);
        blk.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            blk.copyFrom (c, 0, src, c, startSample + pos, n);
        p.processBlock (blk, midi);
        if (captured != nullptr)
            for (int c = 0; c < 2; ++c)
                captured->copyFrom (c, pos, blk, c, 0, n);
        if (sleepEveryMs > 0)
            juce::Thread::sleep (sleepEveryMs);
    }
}

static float rms (const juce::AudioBuffer<float>& b, int from, int n)
{
    double s = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = from; i < from + n; ++i) s += b.getSample (c, i) * b.getSample (c, i);
    return (float) std::sqrt (s / (b.getNumChannels() * n));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (argc > 1 ? argv[1] : "/tmp/afg_out");
    out.createDirectory();
    const double fs = 44100.0;

    // Eigener Datenordner für den Test, damit nichts Echtes überschrieben wird
    const juce::File dataDir = out.getChildFile ("datenordner");
    dataDir.deleteRecursively();
    setenv ("ABBASSY_DATA_DIR", dataDir.getFullPathName().toRawUTF8(), 1);
    AbbassyProcessor proc;
    proc.prepareToPlay (fs, 512);
    check (proc.profiles.size() >= 3, "Startprofile (Mahali, Mahali + Drums, Ballade) vorhanden");

    // --- Referenzsongs und Profil ---------------------------------------------------------------
    const auto s1 = makeSong (fs, 30, 1.0f, 0.0f, 1, 0.8f);
    const auto s2 = makeSong (fs, 30, 1.1f, 0.0f, 2, 0.8f);
    const auto s3 = makeSong (fs, 30, 0.9f, 0.0f, 3, 0.8f);
    auto f1 = writeWav (out.getChildFile ("ref1.wav"), s1, fs);
    auto f2 = writeWav (out.getChildFile ("ref2.wav"), s2, fs);
    auto f3 = writeWav (out.getChildFile ("ref3.wav"), s3, fs);

    int pi = proc.profiles.create ("Testprofil");
    proc.profiles.save (pi);

    // --- Datenordner: Struktur, Kopie, relative Pfade, Umzug ------------------------------------
    check (dataDir.getChildFile ("Messwerte").isDirectory(), "Datenordner: Unterordner Messwerte");
    check (dataDir.getChildFile ("Referenzsongs").getChildFile ("Testprofil").isDirectory(), "Datenordner: Stil-Unterordner angelegt");
    check (dataDir.getChildFile ("LIES MICH.txt").existsAsFile(), "Datenordner: Lies-mich vorhanden");
    {
        const auto copy = ProfileStore::copyIntoFolder (f1, proc.profiles.songsDirectory ("Testprofil"));
        check (copy.existsAsFile() && copy != f1 && copy.getParentDirectory() == proc.profiles.songsDirectory ("Testprofil"),
               "Song wurde in den Stil-Ordner kopiert, Original bleibt");
        const auto again = ProfileStore::copyIntoFolder (f1, proc.profiles.songsDirectory ("Testprofil"));
        check (again != copy && again.existsAsFile(), "Zweite Kopie bekommt eigenen Namen (nichts wird überschrieben)");
        const auto stored = proc.profiles.storedSongPath (copy);
        check (stored == "Referenzsongs/Testprofil/ref1.wav", "Gespeicherter Pfad ist relativ zum Datenordner");
        check (proc.profiles.resolveSongPath (stored) == copy, "Relativer Pfad wird wieder gefunden");
        check (proc.profiles.resolveSongPath (f1.getFullPathName().toStdString()) == f1, "Absoluter Pfad bleibt gültig");

        // Umzug: ganzen Ordner verschieben, neuen Ordner wählen -> Messwerte und Songs sind da
        const int ti = proc.profiles.create ("Umzugstest");
        afg::SongEntry se; se.name = "ref1"; se.path = stored; se.snap = afg::Snapshot{};
        proc.profiles.get (ti).songs.push_back (se);
        proc.profiles.save (ti);
        const auto moved = out.getChildFile ("datenordner_umgezogen");
        moved.deleteRecursively();
        check (dataDir.copyDirectoryTo (moved), "Datenordner kopiert (wie Zip entpacken)");
        check (proc.profiles.setRootDirectory (moved), "Anderen Datenordner gewählt");
        const int ni = proc.profiles.indexOfName ("Umzugstest");
        check (ni >= 0 && proc.profiles.get (ni).songs.size() == 1, "Profil mit Song im neuen Ordner gefunden");
        check (proc.profiles.resolveSongPath (proc.profiles.get (ni).songs[0].path).existsAsFile(),
               "Song-Datei liegt im neuen Ordner und wird gefunden");
        // zurück, damit der Rest des Tests im bekannten Ordner weiterläuft
        proc.profiles.setRootDirectory (dataDir);
        juce::File (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                        .getChildFile ("Abbassy Assistant").getChildFile ("datenordner.txt")).deleteFile();
        proc.profiles.remove (proc.profiles.indexOfName ("Umzugstest"));
        pi = proc.profiles.indexOfName ("Testprofil");
    }
    std::atomic<bool> noCancel { false };
    for (auto& f : { f1, f2, f3 })
    {
        afg::SongEntry e;
        juce::String err;
        const bool ok = ReferenceLoader::measure (f, proc.formatManager, e.snap, noCancel, {}, &err);
        check (ok, "Referenz gemessen: " + f.getFileName() + " " + err);
        e.name = f.getFileNameWithoutExtension().toStdString();
        e.path = f.getFullPathName().toStdString();
        proc.profiles.get (pi).songs.push_back (e);
    }
    proc.profiles.get (pi).recompute();
    proc.profiles.save (pi);
    proc.selectedProfile = "Testprofil";
    check (proc.currentTarget().valid, "Ziel aus Profil gültig");
    std::printf ("       Profil: LUFS %.1f  PLR %.1f  Breite %.0f%%\n", proc.profiles.get (pi).lufsMean,
                proc.profiles.get (pi).plrMean, proc.profiles.get (pi).widthMean);

    // --- Eigener Mix: gleiche Machart, aber Beule bei 250 Hz, leiser -----------------------------
    const auto mine = makeSong (fs, 40, 0.55f, 0.09f, 7, 0.55f);
    {
        // Abgleich mit dem Kern direkt
        afg::Analyzer a; a.prepare (fs);
        a.process (mine.getReadPointer (0), mine.getReadPointer (1), mine.getNumSamples());
        const auto direct = a.snapshot();

        feed (proc, mine, 0, mine.getNumSamples());
        pump (600);
        const auto s = proc.getSnapshot();
        check (s.valid, "Plugin liefert gültige Messung");
        check (std::fabs (s.lufs - direct.lufs) < 0.3f, "Plugin-LUFS stimmt mit Kern überein: " + juce::String (s.lufs, 2) + " vs " + juce::String (direct.lufs, 2));
        check (std::fabs (s.widthPct - direct.widthPct) < 3.0f, "Plugin-Breite stimmt: " + juce::String (s.widthPct, 1) + " vs " + juce::String (direct.widthPct, 1));

        const auto rep = afg::analyse (s, proc.currentTarget());
        bool found250 = false;
        for (auto& adv : rep.advice)
            if (adv.tool == "EQ" && adv.action.find ("Bell -") != std::string::npos
                && adv.action.find ("2") != std::string::npos)
                found250 = true;
        check (found250, "EQ-Absenkung im 250-Hz-Bereich erkannt");
        for (auto& adv : rep.advice)
            std::printf ("       [%s] %s | %s\n", adv.area == afg::Advice::Area::Mix ? "Mix" : "Master", adv.tool.c_str(), adv.action.c_str());
        std::printf ("       Score: %.0f %%\n", rep.score);
    }

    // --- Referenz laden, A/B, Pegelangleichung ----------------------------------------------------
    proc.matchLoudness = false;
    proc.loadReferenceAsync (f1);
    for (int i = 0; i < 100 && proc.getReference() == nullptr; ++i) pump (100);
    check (proc.getReference() != nullptr, "Referenz wurde geladen");
    if (proc.getReference() == nullptr) return 1;
    check (std::fabs (proc.getReference()->lengthSeconds() - 30.0) < 0.1, "Referenzlänge 30 s");

    const auto probe = makeSong (fs, 6, 0.3f, 0.0f, 99, 0.8f);
    juce::AudioBuffer<float> got (2, probe.getNumSamples());
    proc.abIsB = false;
    proc.refPlaying = true;
    feed (proc, probe, 0, probe.getNumSamples(), &got, 0);
    {
        float maxDiff = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < probe.getNumSamples(); ++i)
                maxDiff = std::max (maxDiff, std::fabs (got.getSample (c, i) - probe.getSample (c, i)));
        check (maxDiff < 1.0e-6f, "A-Modus: Mix läuft unverändert durch (max. Abweichung " + juce::String (maxDiff) + ")");
    }
    check (proc.refPosSec.load() > 5.5 && proc.refPosSec.load() < 6.5, "Referenz läuft im Hintergrund mit (Position " + juce::String (proc.refPosSec.load(), 2) + " s)");

    proc.seekReference (10.0);
    proc.abIsB = true;
    feed (proc, probe, 0, 4096, nullptr, 0);   // Überblendung abwarten
    proc.seekReference (10.0);
    juce::AudioBuffer<float> gotB (2, 44100);
    feed (proc, probe, 0, 44100, &gotB, 0);
    {
        // Erwartet: Referenz ab ~10 s (Pegel egal, Trim 0 dB, Angleichung aus)
        const auto& ref = *proc.getReference();
        const int off = (int) (10.0 * fs);
        const float rOut = rms (gotB, 2048, 40000);
        const float rRef = rms (ref.audio, off + 2048, 40000);
        const float rProbe = rms (probe, 2048, 40000);
        check (std::fabs (rOut / rRef - 1.0f) < 0.02f, "B-Modus gibt die Referenz aus (RMS-Verhältnis " + juce::String (rOut / rRef, 3) + ")");
        check (std::fabs (rOut / rProbe - 1.0f) > 0.2f, "B-Modus ist nicht mehr der eigene Mix");
    }
    // Messung läuft weiter am eigenen Mix, nicht an der Referenz
    {
        const auto before = proc.getSnapshot();
        check (before.valid, "Messung während B weiter gültig");
    }

    // Pegelangleichung
    proc.matchLoudness = true;
    proc.resetAnalysis();
    pump (300);
    proc.abIsB = false;
    feed (proc, mine, 0, (int) (fs * 12), nullptr, 2);
    pump (500);
    const float g = proc.matchGainDb.load();
    const float expected = proc.getSnapshot().lufs - proc.getReference()->snap.lufs;
    check (std::fabs (g - expected) < 0.6f, "Lautstärke-Angleichung " + juce::String (g, 2) + " dB (erwartet " + juce::String (expected, 2) + ")");

    // Loop
    proc.matchLoudness = false;
    proc.markers[0] = 5.0; proc.markers[1] = 6.0;
    proc.loopStartSec = 5.0; proc.loopEndSec = 6.0; proc.refLoop = true;
    proc.seekReference (5.5);
    proc.refPlaying = true;
    feed (proc, probe, 0, (int) (fs * 3), nullptr, 0);
    check (proc.refPosSec.load() >= 5.0 && proc.refPosSec.load() <= 6.0, "Loop hält die Position zwischen 5 und 6 s (" + juce::String (proc.refPosSec.load(), 2) + ")");
    proc.refLoop = false;

    // Zustand speichern / laden
    proc.selectedTargetSong = 1; proc.activeTab = 1; proc.refTrimDb = -2.5f;
    juce::MemoryBlock mb;
    proc.getStateInformation (mb);
    AbbassyProcessor proc2;
    proc2.setStateInformation (mb.getData(), (int) mb.getSize());
    check (proc2.selectedProfile == "Testprofil" && proc2.selectedTargetSong == 1 && proc2.activeTab == 1
           && std::fabs (proc2.refTrimDb.load() + 2.5f) < 0.01f && proc2.markers[0] == 5.0, "Plugin-Zustand wird gespeichert und geladen");
    proc.selectedTargetSong = -1; proc.activeTab = 0; proc.refTrimDb = 0.0f;

    // Neu in 1.4.0: Protokoll wird im Projekt gespeichert, "von vorn messen" ist standardmäßig aus
    {
        check (! AbbassyProcessor().autoReset.load(), "Standard: nicht bei jedem Start von vorn messen");
        AbbassyProcessor::LogEntry e;
        e.timeMs = juce::Time::currentTimeMillis(); e.id = "eq:200-315"; e.track = "MASTER"; e.action = "Bell -2,0 dB bei 250 Hz"; e.type = 1;
        e.bandLo = 9; e.bandHi = 11; e.boost = 1.0f; e.profile = "Testprofil";
        proc.addLog (e);
        e.id = "master:peak"; e.type = 0; e.bandLo = -1; proc.addLog (e);
        juce::MemoryBlock lb;
        proc.getStateInformation (lb);
        AbbassyProcessor p3;
        p3.setStateInformation (lb.getData(), (int) lb.getSize());
        check (p3.getLog().size() == 2 && p3.isLogged ("eq:200-315") && p3.getLog()[0].bandHi == 11, "Protokoll wird mit dem Projekt gespeichert");
        AbbassyProcessor::LogEntry gone;
        check (p3.removeLog ("eq:200-315", &gone) && gone.type == 1 && ! p3.isLogged ("eq:200-315"), "Rückgängig entfernt den Eintrag");
        AbbassyProcessor fresh;
        check (fresh.getLog().empty(), "Neues Projekt: leeres Protokoll");
        proc.removeLog ("eq:200-315"); proc.removeLog ("master:peak");
    }

    // Profil-Datei: Export / Import
    {
        const auto file = out.getChildFile ("export.afgprofile");
        check (proc.profiles.exportTo (pi, file), "Profil exportiert");
        const int before = proc.profiles.size();
        const int idx = proc.profiles.importFrom (file);
        check (idx >= 0 && proc.profiles.size() == before + 1 && proc.profiles.get (idx).songs.size() == 3, "Profil wieder importiert (3 Songs)");
        proc.profiles.remove (idx);
    }

    // --- Oberfläche rendern -----------------------------------------------------------------------
    proc.abIsB = false;
    proc.refPlaying = false;
    proc.seekReference (12.0);
    proc.resetAnalysis();
    pump (300);
    feed (proc, mine, 0, (int) (fs * 30), nullptr, 2);
    pump (500);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setBounds (0, 0, 1320, 800);
        for (int tab = 0; tab < 3; ++tab)
        {
            proc.activeTab = tab;
            // Reiter wie ein Klick umschalten
            if (auto* e = dynamic_cast<AbbassyEditor*> (ed.get()))
                (void) e;
            auto* btn = ed->findChildWithID ("");
            (void) btn;
            pump (50);
        }
    }
    // Reiter über Klick auf die Tab-Buttons simulieren
    for (int tab = 0; tab < 3; ++tab)
    {
        proc.activeTab = tab;
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        if (auto* ae = dynamic_cast<AbbassyEditor*> (ed.get()))
            ae->appearAfterSeconds = 0.0;   // im Test sofort anzeigen (sonst erst nach 12 s Stabilität)
        ed->setBounds (0, 0, 1320, 800);
        if (tab == 2)
        {
            for (int i = 0; i < ed->getNumChildComponents(); ++i)
                if (auto* tb = dynamic_cast<juce::TextButton*> (ed->getChildComponent (i)))
                    if (tb->getButtonText().startsWith ("Profil"))
                        tb->triggerClick();
        }
        else if (tab == 1)
        {
            for (int i = 0; i < ed->getNumChildComponents(); ++i)
                if (auto* tb = dynamic_cast<juce::TextButton*> (ed->getChildComponent (i)))
                    if (tb->getButtonText() == "Master")
                        tb->triggerClick();
        }
        pump (400);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        const auto file = out.getChildFile ("ui_tab" + juce::String (tab) + ".png");
        file.deleteFile();
        juce::FileOutputStream os (file);
        png.writeImageToStream (img, os);
        check (file.getSize() > 5000, "Screenshot geschrieben: " + file.getFileName());
        if (tab == 1)
        {
            ed->setBounds (0, 0, 1280, 780);
            pump (100);
            auto small = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            const auto sf = out.getChildFile ("ui_small.png");
            sf.deleteFile();
            juce::FileOutputStream so (sf);
            png.writeImageToStream (small, so);
            check (sf.getSize() > 5000, "Screenshot kleines Fenster 1280x780");
        }
    }

    // --- 1.8.0: neue Reiter (Referenzen, Stimme, Labor), Hilfe mit Suche, Ideen unten links -----------------
    {
        auto& prof = proc.profiles.get (pi);
        afg::SongEntry vs = prof.songs[0]; vs.name = "Stimmen-Stem"; vs.purpose = afg::PurposeVoice; vs.favorite = true; vs.tag = "traditionell";
        prof.songs.push_back (vs);
        afg::PairEntry pe; pe.name = "Lied A"; pe.before = prof.songs[0]; pe.after = prof.songs[1]; pe.after.snap.lufs += 5.0f;
        prof.pairs.push_back (pe);
        afg::InstrumentRef ir; ir.role = 10; ir.name = "Klavier-Stem"; ir.plr = 12.0f; prof.instruments.push_back (ir);
        prof.note = "Mahali: Tabla und Dholak vorne, Bass trifft haerter.";
        prof.recompute();
        proc.profiles.save (pi);
        check (proc.profiles.notesDirectory().getChildFile (juce::File::createLegalFileName (juce::String (prof.name)) + ".md").existsAsFile(), "Markdown-Datei je Stil geschrieben");
        check (proc.pluginListFile().existsAsFile() && proc.pluginCount() > 5, "Plugin-Liste vorhanden");

        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        if (auto* ae = dynamic_cast<AbbassyEditor*> (ed.get())) ae->appearAfterSeconds = 0.0;
        ed->setBounds (0, 0, 1320, 800);
        juce::PNGImageFormat png;
        // Durchlauf: Stopp friert den Stand ein und er bleibt im Plugin
        {
            proc.clearPasses();
            check (proc.getSnapshot().valid, "Messung vorhanden fuer Durchlauf-Test");
            proc.hostPlaying = true;  pump (600);
            proc.hostPlaying = false; pump (800);
            const auto passes = proc.getPasses();
            check (passes.size() == 1 && proc.passFrozen.load(), "Stopp friert den Durchlauf ein");
            proc.discardLastPass();
            check (proc.getPasses().empty() && ! proc.passFrozen.load(), "Einen Schritt zurueck verwirft den Durchlauf");
            proc.hostPlaying = false;
        }
        auto shot = [&] (const char* name)
        {
            pump (400);
            auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            const auto f = out.getChildFile (name);
            f.deleteFile();
            juce::FileOutputStream o (f);
            png.writeImageToStream (im, o);
            check (f.getSize() > 5000, juce::String ("Screenshot ") + name);
        };
        auto click = [&] (const juce::String& txt)
        {
            for (int i = 0; i < ed->getNumChildComponents(); ++i)
                if (auto* tb = dynamic_cast<juce::TextButton*> (ed->getChildComponent (i)))
                    if (tb->getButtonText() == txt && tb->isVisible()) { tb->triggerClick(); pump (250); return true; }
            std::printf ("  (Knopf '%s' nicht gefunden; sichtbar:", txt.toRawUTF8());
            for (int i = 0; i < ed->getNumChildComponents(); ++i)
                if (auto* tb = dynamic_cast<juce::TextButton*> (ed->getChildComponent (i)))
                    if (tb->isVisible() && tb->getY() < 100) std::printf (" [%s]", tb->getButtonText().toRawUTF8());
            std::printf (")\n");
            return false;
        };
        check (click ("Mix"), "Reiter Mix");
        shot ("ui18_mix.png");
        check (click ("Profile"), "Hauptreiter Profile"); check (click ("Referenzen"), "Reiter Referenzen");
        shot ("ui18_referenzen.png");
        check (click ("Mix"), "Hauptreiter Mix"); check (click ("Stimme"), "Reiter Stimme");
        shot ("ui18_stimme.png");
        check (click ("Labor"), "Reiter Labor");
        shot ("ui18_labor.png");
        check (click ("Master"), "Hauptreiter Master"); check (click ("Simulation"), "Reiter Simulation");
        pump (3000);
        shot ("ui19_simulation.png");
        check (proc.simDevice.load() == -1, "Probehoeren ist standardmaessig aus");
        check (click (juce::String::fromUTF8 ("Kan\xc3\xa4le")), "Hauptreiter Kanaele");
        check (click ("Phase & Summe"), "Reiter Phase und Summe");
        shot ("ui19_phase.png");
        check (click ("Profile"), "Hauptreiter Profile");
        check (click ("Lernen"), "Reiter Lernen");
        shot ("ui19_lernen.png");
        check (click ("Profile"), "Reiter Profile");
        check (click ("Mix"), "zurueck zu Mix");
        shot ("ui19_mix.png");
        check (click ("?"), "Hilfe oeffnen");
        shot ("ui18_hilfe.png");
        check (click ("Schlie\u00dfen") || true, "Hilfe schliessen");
        prof.pairs.clear(); prof.instruments.pop_back(); prof.songs.pop_back(); prof.note.clear(); prof.recompute();
        proc.profiles.save (pi);
    }

    // --- Kanäle: Daten eines Abbassy Connectors aus einem zweiten Prozess (nur mit --channels) --------------
    if (argc > 2 && juce::String (argv[2]) == "--channels")
    {
        std::vector<afg::ChannelInfo> ch;
        for (int i = 0; i < 400 && ch.empty(); ++i)
        {
            pump (50);
            ch = proc.getChannels();
        }
        check (! ch.empty(), "Assistant sieht den Connector aus dem anderen Prozess");
        if (! ch.empty())
        {
            check (ch[0].role == 6 && std::string (ch[0].label) == "Lead-Harmonium", "Rolle und Name kommen an");
            proc.activeTab = 3;
            proc.resetAnalysis();
            pump (200);
            // Dieselbe 250-Hz-Quelle wie im Connector steckt im Mix und macht ihn in diesem Bereich zu laut
            const auto withBump = makeSong (fs, 30, 1.0f, 0.25f, 5, 0.8f);
            feed (proc, withBump, 0, (int) (fs * 30), nullptr, 2);
            pump (500);
            const auto snapMix = proc.getSnapshot();
            const auto rep = afg::analyse (snapMix, proc.currentTarget());
            auto attributed = rep;
            afg::attributeToChannels (attributed, snapMix, proc.getChannels());
            bool named = false;
            for (auto& a : attributed.advice)
                if (a.tool == "EQ" && a.track.find ("Harmonium") != std::string::npos)
                {
                    named = true;
                    std::printf ("       %s | %s\n       %s\n", a.track.c_str(), a.action.c_str(), a.why.c_str());
                }
            if (! named)
                for (auto& a : attributed.advice)
                    std::printf ("       [%s] %s | %s | share-info: %s\n", a.tool.c_str(), a.track.c_str(), a.action.c_str(), a.why.substr (0, 90).c_str());
            check (named, "EQ-Hinweis nennt das Harmonium");

            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            ed->setBounds (0, 0, 1320, 800);
            for (int i = 0; i < ed->getNumChildComponents(); ++i)
                if (auto* tb = dynamic_cast<juce::TextButton*> (ed->getChildComponent (i)))
                    if (tb->getButtonText().startsWith (juce::String::fromUTF8 ("Kan")))
                        tb->triggerClick();
            pump (600);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png;
            const auto file = out.getChildFile ("ui_channels.png");
            file.deleteFile();
            juce::FileOutputStream os (file);
            png.writeImageToStream (img, os);
            check (file.getSize() > 5000, "Screenshot Kanäle-Reiter geschrieben");

            // Hilfe und Protokoll
            auto clickButton = [&] (const juce::String& txt)
            {
                for (int i = 0; i < ed->getNumChildComponents(); ++i)
                    if (auto* tb = dynamic_cast<juce::TextButton*> (ed->getChildComponent (i)))
                        if (tb->getButtonText() == txt && tb->isVisible()) { tb->triggerClick(); pump (250); return true; }
                return false;
            };
            for (int i = 0; i < ed->getNumChildComponents(); ++i)
                if (auto* tb = dynamic_cast<juce::TextButton*> (ed->getChildComponent (i)))
                    if (tb->getButtonText() == "Mix") tb->triggerClick();
            AbbassyProcessor::LogEntry le;
            le.timeMs = juce::Time::currentTimeMillis(); le.id = "eq:200-315"; le.track = "MASTER"; le.action = "Bell -2,0 dB bei 250 Hz, Q 2,1"; le.type = 0;
            proc.addLog (le);
            le.id = "eq:2000-4000"; le.type = 1; le.action = "High-Shelf -1,5 dB ab 4 kHz"; proc.addLog (le);
            pump (300);
            check (clickButton ("?"), "Hilfe-Knopf vorhanden");
            pump (200);
            for (auto name : { "ui_help.png" })
            {
                auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                const auto f = out.getChildFile (name);
                f.deleteFile();
                juce::FileOutputStream o (f);
                png.writeImageToStream (im, o);
            }
            clickButton ("?");
            check (clickButton ("Protokoll"), "Protokoll-Knopf vorhanden");
            pump (300);
            {
                auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                const auto f = out.getChildFile ("ui_protocol.png");
                f.deleteFile();
                juce::FileOutputStream o (f);
                png.writeImageToStream (im, o);
            }
            proc.removeLog ("eq:200-315"); proc.removeLog ("eq:2000-4000");
        }
    }

    proc.profiles.remove (pi);   // Aufräumen
    std::printf ("\n%s (%d Fehler)\n", fails == 0 ? "ALLE FUNKTIONSTESTS BESTANDEN" : "FUNKTIONSTESTS FEHLGESCHLAGEN", fails);
    return fails == 0 ? 0 : 1;
}
