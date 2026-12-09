// Funktionstest des Abbassy Connectors ohne DAW: spielt ein Signal durch den Connector, prüft, dass das Audio
// unverändert bleibt, und speichert einen Screenshot. Bleibt danach noch einige Sekunden aktiv, damit ein
// zweiter Prozess (Assistant-Test) die Daten über den gemeinsamen Speicher lesen kann.
// Aufruf: AbbassyConnectorTest <Ausgabeordner> [Haltezeit in Sekunden]
#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <cstdio>

#include "Connector/ConnectorProcessor.h"

static int fails = 0;
static void check (bool ok, const juce::String& msg)
{
    std::printf ("%s %s\n", ok ? "  ok  " : "FEHLER", msg.toRawUTF8());
    if (! ok) ++fails;
}

static void pump (int ms)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
    while (juce::Time::getMillisecondCounter() < end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
}

struct TestHead : public juce::AudioPlayHead
{
    double t = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (true);
        p.setTimeInSeconds (t);
        p.setBpm (120.0);
        return p;
    }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out = argc > 1 ? juce::File (argv[1]) : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("afg_conn");
    out.createDirectory();
    const double holdSec = argc > 2 ? juce::String (argv[2]).getDoubleValue() : 5.0;

    const double fs = 44100.0;
    ConnectorProcessor proc;
    proc.setPlayConfigDetails (2, 2, fs, 512);
    proc.prepareToPlay (fs, 512);
    proc.role = afg::RoleHarmonium;
    proc.trimDb = 0.0f;
    proc.setLabel ("Lead-Harmonium");
    check (proc.hubAvailable(), "gemeinsamer Speicher verfügbar");

    TestHead head;
    proc.setPlayHead (&head);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> blk (2, 512);
    double maxDiff = 0.0;
    const int total = (int) (fs * 40.0);
    for (int pos = 0; pos < total; pos += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double t = (pos + i) / fs;
            const float v = 0.25f * (float) std::sin (2.0 * 3.14159265 * 250.0 * t);
            blk.setSample (0, i, v);
            blk.setSample (1, i, v);
        }
        juce::AudioBuffer<float> copy (blk);
        head.t = pos / fs;
        proc.processBlock (blk, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i)
                maxDiff = std::max (maxDiff, (double) std::fabs (blk.getSample (c, i) - copy.getSample (c, i)));
        juce::Thread::sleep (2);
    }
    check (maxDiff == 0.0, "Audio wird unverändert durchgereicht");

    pump (400);
    const auto snap = proc.getSnapshot();
    check (snap.valid && snap.durationSec > 20.0, "Connector misst (" + juce::String (snap.durationSec, 1) + " s)");
    check (snap.bandDb[(size_t) 10] > snap.bandDb[(size_t) 2] + 20.0f, "Spektrum: Ton bei 250 Hz erkannt");
    check (proc.slotIndex() >= 0, "Platz im gemeinsamen Speicher");

    bool seen = false;
    for (auto& c : afg::Hub::get().readAll())
        if (std::string (c.label) == "Lead-Harmonium" && c.role == 6 && c.valid)
            seen = true;
    check (seen, "Hub enthält den Kanal mit Rolle und Namen");

    // Verlauf der Frequenzgruppen im gemeinsamen Speicher (250-Hz-Ton: Gruppe 1, 112 bis 450 Hz)
    {
        const auto tl = afg::Hub::get().readTimeline (proc.slotIndex());
        check (tl.size() > 200, "Verlauf im Hub: " + juce::String ((int) tl.size()) + " Abschnitte");
        if (! tl.empty())
        {
            const auto& b = tl[tl.size() / 2];
            check (b.db[1] > b.db[3] + 20.0f && b.db[1] > b.db[0] + 10.0f, "Verlauf: 250 Hz liegt in der Gruppe untere Mitten");
            check (std::fabs (tl.back().id - (int) ((total / fs) / afg::kTlBinSec)) < 40, "Verlauf ist an die Song-Position gebunden");
        }
    }

    // Pegel-Regler: bei 0 dB unverändert, bei +6 dB doppelt so laut
    {
        proc.trimDb = 6.0f;
        juce::AudioBuffer<float> t (2, 512), orig (2, 512);
        for (int k = 0; k < 12; ++k)
        {
            for (int i = 0; i < 512; ++i) { t.setSample (0, i, 0.1f); t.setSample (1, i, 0.1f); }
            orig = t;
            proc.processBlock (t, midi);
        }
        check (std::fabs (t.getSample (0, 511) / orig.getSample (0, 511) - 1.9953f) < 0.01f, "Pegel +6 dB: Faktor 2");
        proc.trimDb = 0.0f;
        double d = 0.0;
        for (int k = 0; k < 14; ++k)
        {
            for (int i = 0; i < 512; ++i) { t.setSample (0, i, 0.1f); t.setSample (1, i, 0.1f); }
            orig = t;
            proc.processBlock (t, midi);
            if (k < 6) continue;      // Der Regler gleitet in etwa 30 ms
            for (int i = 0; i < 512; ++i) d = std::max (d, (double) std::fabs (t.getSample (0, i) - orig.getSample (0, i)));
        }
        check (d == 0.0, "Pegel 0 dB: Signal bleibt Bit für Bit gleich");
    }

    // Problem-Markierung vom Assistant
    {
        uint8_t lv[afg::kHubSlots] {};
        lv[proc.slotIndex()] = 200;
        afg::Hub::get().setProblems (lv);
        check (proc.problemLevel() == 200, "Problem-Markierung kommt im Connector an");
        lv[proc.slotIndex()] = 0;
        afg::Hub::get().setProblems (lv);
    }

    // Zustand speichern und laden
    juce::MemoryBlock mb;
    proc.getStateInformation (mb);
    ConnectorProcessor other;
    other.setStateInformation (mb.getData(), (int) mb.getSize());
    check (other.role.load() == 6 && other.getLabel() == "Lead-Harmonium", "Zustand gespeichert und geladen");

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setBounds (0, 0, ed->getWidth(), ed->getHeight());
    pump (500);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::PNGImageFormat png;
    const auto file = out.getChildFile ("connector_ui.png");
    file.deleteFile();
    juce::FileOutputStream os (file);
    png.writeImageToStream (img, os);
    check (file.getSize() > 3000, "Screenshot geschrieben");

    // Weiter Signal senden (auch nach einem Reset durch den Assistant), damit der Assistant-Test mitlesen kann
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) (holdSec * 1000.0);
    long long held = total;
    while (juce::Time::getMillisecondCounter() < end)
    {
        for (int i = 0; i < 512; ++i)
        {
            const float v = 0.25f * (float) std::sin (2.0 * 3.14159265 * 250.0 * ((double) (held + i) / fs));
            blk.setSample (0, i, v);
            blk.setSample (1, i, v);
        }
        held += 512;
        proc.processBlock (blk, midi);
        pump (4);
    }

    ed.reset();
    proc.setPlayHead (nullptr);
    std::printf ("\n%s (%d Fehler)\n", fails == 0 ? "CONNECTOR-TEST BESTANDEN" : "CONNECTOR-TEST FEHLGESCHLAGEN", fails);
    return fails == 0 ? 0 : 1;
}
