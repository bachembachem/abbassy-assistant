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
    proc.role = 6;                       // Harmonium
    proc.setLabel ("Lead-Harmonium");
    check (proc.hubAvailable(), "gemeinsamer Speicher verfügbar");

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
    std::printf ("\n%s (%d Fehler)\n", fails == 0 ? "CONNECTOR-TEST BESTANDEN" : "CONNECTOR-TEST FEHLGESCHLAGEN", fails);
    return fails == 0 ? 0 : 1;
}
