#pragma once
#include "Core/Simulation.h"
#include "Core/Learn.h"
#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
#include <map>
#include <atomic>
#include <memory>
#include <vector>

#include "Advisor.h"
#include "PluginCatalog.h"
#include "Dsp.h"
#include "Hub.h"
#include "ProfileStore.h"
#include "ReferenceLoader.h"

class AbbassyProcessor : public juce::AudioProcessor
{
public:
    AbbassyProcessor();
    ~AbbassyProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Abbassy Assistant"; }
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

    //==============================================================================
    // Messung des eigenen Mixes
    afg::Snapshot getSnapshot() const;            // gleitender Durchschnitt der letzten 60 s (für die Hinweise)
    afg::Snapshot getLongSnapshot() const;        // ganzer Song seit "Neu messen" (für "Mix als Vorbild aufnehmen")
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<bool> hostPlaying { false };      // läuft die Wiedergabe in FL Studio?
    afg::LiveTap liveTap;                          // für die flüssige Spektrumanzeige
    double sampleRate() const { return hostSampleRate.load(); }
    void resetAnalysis() { resetRequested = true; afg::Hub::get().bumpReset(); clearLabor(); }   // setzt auch alle Connectors zurück
    std::vector<afg::ChannelInfo> getChannels() const { return afg::Hub::get().readAll(); }

    // --- Durchläufe: ein Durchlauf endet bei Stopp, bei etwa 10 s Stille oder wenn der Song von vorn startet.
    // Dann wird der Stand eingefroren und bleibt (auch bei geschlossenem Fenster), bis der nächste Durchlauf genug Daten hat.
    struct PassData
    {
        afg::Snapshot snap;
        std::vector<afg::ChannelInfo> channels;
        std::vector<afg::ChannelTimeline> timelines;
        int generation = 0;
        double stamp = 0.0;                         // Unix-Zeit in Sekunden
        std::map<std::string, float> severities;    // Hinweis-Kennung -> Gewicht (vom Editor nachgetragen)
        bool haveSeverities = false;
    };
    std::atomic<bool> passFrozen { false };
    std::atomic<int> passCount { 0 };               // steigt bei jedem gespeicherten oder geänderten Durchlauf
    std::vector<PassData> getPasses() const { const juce::ScopedLock sl (passLock); return passes; }
    bool getLastPass (PassData& out) const { const juce::ScopedLock sl (passLock); if (passes.empty()) return false; out = passes.back(); return true; }
    void setPassSeverities (int index, const std::map<std::string, float>& m)
    {
        const juce::ScopedLock sl (passLock);
        if (index >= 0 && index < (int) passes.size()) { passes[(size_t) index].severities = m; passes[(size_t) index].haveSeverities = true; }
    }
    void clearPasses() { { const juce::ScopedLock sl (passLock); passes.clear(); } passFrozen = false; ++passCount; }
    void discardLastPass() { { const juce::ScopedLock sl (passLock); if (! passes.empty()) passes.pop_back(); if (passes.empty()) passFrozen = false; } ++passCount; }
    // --- Lernbereich: Schwachstellen je Durchlauf protokollieren
    void addLearnForPass (double stamp, const afg::Report& rep);   // Mix- und Master-Auffälligkeiten dieses Durchlaufs
    afg::LearnLog getLearn() const { const juce::ScopedLock sl (learnLock); return learnLog; }
    void newLearnSong() { const juce::ScopedLock sl (learnLock); learnLog.newSong(); }
    juce::File learnDirectory() const { return profiles.rootDirectory().getChildFile ("Lernen"); }
    void notePassEnd() { passEndRequested = true; }   // vor dem Zurücksetzen: Stand des Durchlaufs sichern
    std::atomic<bool> showTarget { true }, showMine { true }, showLive { true };   // Kurven im Frequenzbild
    std::atomic<int> layoutLeftW { 262 }, layoutRightW { 336 };   // Breite der Seitenbereiche (verschiebbar)
    std::atomic<float> layoutIdeaFrac { 0.34f };
    std::atomic<bool> freezeAdvice { false };     // Vorschläge einfrieren
    // Sortierung: Schritte 0 = Reihenfolge wie zuvor, 1 = wichtigste zuerst; Kanäle 0 = wichtigste zuerst, 1 = wie im Mixer, 2 = "passt schon" zuerst
    std::atomic<int> sortSteps { 1 }, sortChannels { 0 };
    // Simulation (Probehören): -1 = aus. Wird bewusst NICHT im Projekt gespeichert, damit sie nie versehentlich an bleibt.
    std::atomic<int> simDevice { -1 };
    void saveSortDefaults() const;                // als Standard für neue Projekte merken

    // Plugin-Liste (Ordner-Scan plus "Meine Plugins.txt" im Datenordner) für die Werkzeug-Empfehlungen
    void refreshPluginList();
    juce::File pluginListFile() const;
    int pluginCount() const { return (int) afg::installedPlugins().size(); }

    // Labor: Lautstärke-Hüllkurve des Master-Signals, ein Wert je Sekunde der Songposition (dB, -100 = unbekannt)
    static constexpr int kLaborSeconds = 3600;
    std::vector<float> getLaborEnvelope() const;
    void clearLabor() { for (auto& v : laborEnv) v.store (-100.0f); laborSecond = -1; laborPow = 0; laborN = 0; }
    std::atomic<bool> autoReset { false };      // beim Start der Wiedergabe von vorn messen (aus: die Messung läuft gleitend weiter)

    // Protokoll der erledigten Schritte und der Schritte, die nicht zu deinem Stil passen (wird im Projekt gespeichert)
    struct LogEntry
    {
        juce::int64 timeMs = 0;
        juce::String id, track, action;
        int type = 0;                 // 0 = Erledigt, 1 = Nicht mein Stil, 2 = Nah dran (Karte bleibt sichtbar)
        int bandLo = -1, bandHi = -1; // für das Rückgängigmachen des Lerneffekts
        float boost = 0.0f;           // wie stark die Toleranz angehoben wurde
        juce::String profile;
        juce::String reason;          // nur bei type 2 ("Nah dran"): Grund
    };
    std::vector<LogEntry> getLog() const;
    void addLog (const LogEntry& e);
    bool removeLog (const juce::String& id, LogEntry* removed = nullptr);
    bool isLogged (const juce::String& id) const;

    // Referenz-Player (A = eigener Mix, B = Referenzsong)
    void loadReferenceAsync (const juce::File& file);
    std::shared_ptr<RefData> getReference() const { return currentRef; }
    bool isLoadingReference() const { return loadingRef.load(); }
    float loadProgress() const { return loadProgressValue.load(); }
    juce::String takeLoadError();                // leer, wenn kein Fehler
    void seekReference (double seconds) { seekRequestSec = seconds; }
    void clearRetired();                          // Message-Thread: alte Referenzen freigeben

    std::atomic<bool> refPlaying { false };
    std::atomic<bool> abIsB { false };
    std::atomic<bool> refLoop { false };
    std::atomic<bool> matchLoudness { true };
    std::atomic<float> refTrimDb { 0.0f };
    std::atomic<double> refPosSec { 0.0 };
    std::atomic<double> loopStartSec { 0.0 }, loopEndSec { 0.0 };
    std::atomic<float> matchGainDb { 0.0f };
    std::array<double, 4> markers { { -1.0, -1.0, -1.0, -1.0 } };   // nur Message-Thread

    // Profile & Ziel
    ProfileStore profiles;
    juce::String selectedProfile;
    int selectedTargetSong = -1;                  // -1 = ganzes Profil
    int activeTab = 0;
    juce::AudioFormatManager formatManager;
    afg::Target currentTarget() const;
    int selectedProfileIndex() const { return profiles.indexOfName (selectedProfile); }

    // Hintergrundjobs (Profil-Analyse)
    juce::ThreadPool& jobs() { return pool; }
    std::atomic<bool> cancelJobs { false };
    std::shared_ptr<std::atomic<bool>> aliveFlag() const { return alive; }
    std::atomic<float> jobProgress { 0.0f };
    std::atomic<int> jobsRunning { 0 };
    juce::String jobStatus;                       // nur Message-Thread

private:
    class AnalysisThread;
    friend class AnalysisThread;

    void pushToAnalysis (const float* l, const float* r, int n);
    void processReference (juce::AudioBuffer<float>& buffer);
    void setReference (std::shared_ptr<RefData> ref);

    // Analyse
    std::unique_ptr<AnalysisThread> analysisThread;
    juce::AbstractFifo fifo { 1 << 18 };
    std::vector<float> fifoL, fifoR;
    std::atomic<bool> resetRequested { false };
    std::atomic<bool> passEndRequested { false };
    mutable juce::CriticalSection learnLock;
    afg::LearnLog learnLog;
    double lastLearnStamp = 0.0;
    mutable juce::CriticalSection passLock;
    std::vector<PassData> passes;
    std::array<std::atomic<float>, kLaborSeconds> laborEnv;
    int laborSecond = -1;
    double laborPow = 0.0;
    long laborN = 0;
    std::atomic<double> hostSampleRate { 0.0 };
    mutable juce::SpinLock snapLock;
    afg::Snapshot published, publishedLong;
    bool wasPlaying = false;
    mutable juce::CriticalSection logLock;
    std::vector<LogEntry> log;

    // Referenz
    juce::ThreadPool pool { 1 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::shared_ptr<RefData> currentRef;              // Message-Thread
    std::shared_ptr<RefData> pendingRef;              // unter refLock
    std::shared_ptr<RefData> audioRef;                // Audio-Thread
    std::vector<std::shared_ptr<RefData>> retired;    // unter refLock
    juce::SpinLock refLock;
    std::atomic<int> refVersion { 0 };
    int audioRefVersion = 0;
    std::atomic<float> refLufs { -70.0f };
    std::atomic<double> seekRequestSec { -1.0 };
    std::atomic<bool> loadingRef { false };
    std::atomic<float> loadProgressValue { 0.0f };
    juce::CriticalSection errorLock;
    juce::String loadError;

    double refPos = 0.0;                              // Audio-Thread, in Samples der Referenz
    double hostRate = 44100.0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> abMix { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> refGain { 1.0f };
    juce::File pendingStateRefFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AbbassyProcessor)
    afg::DeviceFilter simFilter;
};
