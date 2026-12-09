#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>
#include <memory>

#include "Analyzer.h"
#include "Dsp.h"
#include "Hub.h"
#include "Roles.h"

// Abbassy Connector: kommt auf jede Spur oder Gruppe. Reicht das Audio unverändert durch, misst es
// und schickt die Messwerte an den Abbassy Assistant auf dem Master.
class ConnectorProcessor : public juce::AudioProcessor
{
public:
    ConnectorProcessor();
    ~ConnectorProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Abbassy Connector"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void updateTrackProperties (const TrackProperties& properties) override;

    // Einstellungen (Message-Thread schreibt, Analyse-Thread liest)
    std::atomic<int> role { 0 };
    std::atomic<int> level { 0 };               // 0 = Spur, 1 = Gruppe
    std::atomic<float> trimDb { 0.0f };         // Pegel-Regler (der FL-Fader sitzt hinter den Plugins). 0 dB = unverändert
    juce::String getLabel() const;               // eigener Name, sonst Spurname vom Host
    void setLabel (const juce::String& s);
    juce::String hostTrackName() const;

    // Anzeige
    afg::Snapshot getSnapshot() const;
    bool hubAvailable() const { return afg::Hub::get().available(); }
    bool assistantPresent() const;
    int slotIndex() const { return slot.load(); }
    std::atomic<bool> hostPlaying { false };
    int problemLevel() const { return afg::Hub::get().problemOf (slot.load()); }   // 0 = alles gut
    void resetAnalysis() { resetRequested = true; }

private:
    class AnalysisThread;
    friend class AnalysisThread;

    void pushToAnalysis (const float* l, const float* r, int n);

    std::unique_ptr<AnalysisThread> analysisThread;
    juce::AbstractFifo fifo { 1 << 18 };
    std::vector<float> fifoL, fifoR;
    std::atomic<bool> resetRequested { false };
    std::atomic<double> hostSampleRate { 0.0 };
    mutable juce::SpinLock snapLock;
    afg::Snapshot published;
    afg::Snapshot publishedLong;
    bool wasPlaying = false;
    afg::BandEnvelope envelope;
    bool envelopeRunning = false;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> trimGain { 1.0f };

    mutable juce::CriticalSection labelLock;
    juce::String label, trackName;

    uint64_t instanceId = 0;
    std::atomic<int> slot { -1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConnectorProcessor)
};
