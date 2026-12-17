#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <algorithm>

//==============================================================================
// Hintergrund-Thread: holt die Audiodaten aus dem FIFO und misst. Der Audio-Thread rechnet nichts.
class AbbassyProcessor::AnalysisThread : public juce::Thread
{
public:
    explicit AnalysisThread (AbbassyProcessor& o) : juce::Thread ("Abbassy Analyse"), owner (o) {}

    // Stand des laufenden Durchlaufs sichern. Gleicher Durchlauf (gleiche Generation) wird ersetzt, nicht doppelt gespeichert.
    void capture (afg::Analyzer& analyzer, bool freeze = false)
    {
        const auto lng = analyzer.snapshot();
        if (! lng.valid || lng.durationSec < afg::kMinAnalysedSeconds)
            return;
        PassData d;
        d.snap = lng;
        d.channels = afg::Hub::get().readAll();
        for (auto& c : d.channels)
            if (c.slot >= 0)
            {
                afg::ChannelTimeline t;
                t.slot = c.slot;
                t.bins = afg::Hub::get().readTimeline (c.slot);
                d.timelines.push_back (std::move (t));
            }
        d.generation = generation;
        d.stamp = (double) juce::Time::currentTimeMillis() / 1000.0;
        {
            const juce::ScopedLock sl (owner.passLock);
            if (! owner.passes.empty() && owner.passes.back().generation == generation)
                owner.passes.back() = std::move (d);
            else
            {
                owner.passes.push_back (std::move (d));
                if (owner.passes.size() > 8)
                    owner.passes.erase (owner.passes.begin());
            }
        }
        capturedGeneration = generation;
        if (freeze)
            owner.passFrozen = true;
        ++owner.passCount;
    }

    void run() override
    {
        std::vector<float> bl (4096), br (4096);
        afg::Analyzer analyzer;
        double fs = 0.0;
        double lastPublish = 0.0;

        while (! threadShouldExit())
        {
            const double want = owner.hostSampleRate.load();
            if (want > 0.0 && want != fs)
            {
                fs = want;
                analyzer.prepare (fs);
            }
            if (owner.resetRequested.exchange (false))
            {
                if (owner.passEndRequested.exchange (false))
                    capture (analyzer);
                analyzer.reset();
                ++generation;
            }
            {
                // Ende eines Durchlaufs: Stopp oder etwa 10 s Stille
                const bool playing = owner.hostPlaying.load();
                const double nowMs = juce::Time::getMillisecondCounterHiRes();
                if (wasPlayingHere && ! playing)
                    capture (analyzer, true);
                if (playing)
                {
                    float mom;
                    { const juce::SpinLock::ScopedLockType sl (owner.snapLock); mom = owner.published.momentaryLufs; }
                    if (mom > -60.0f) { silentSince = 0.0; silenceHandled = false; }
                    else if (silentSince == 0.0) silentSince = nowMs;
                    else if (! silenceHandled && nowMs - silentSince > 10000.0) { capture (analyzer, true); silenceHandled = true; }
                    if (owner.passFrozen.load())
                    {
                        const auto lng = analyzer.snapshot();
                        if (generation == capturedGeneration || lng.durationSec >= afg::kMinAnalysedSeconds)
                            if (mom > -60.0f)
                                owner.passFrozen = false;
                    }
                }
                wasPlayingHere = playing;
            }
            afg::Hub::get().masterBeat();     // meldet den Connectors: der Assistant ist da

            int ready = owner.fifo.getNumReady();
            while (ready > 0 && fs > 0.0)
            {
                const int num = std::min (ready, 4096);
                int s1, z1, s2, z2;
                owner.fifo.prepareToRead (num, s1, z1, s2, z2);
                if (z1 + z2 <= 0)
                    break;
                std::copy (owner.fifoL.begin() + s1, owner.fifoL.begin() + s1 + z1, bl.begin());
                std::copy (owner.fifoL.begin() + s2, owner.fifoL.begin() + s2 + z2, bl.begin() + z1);
                std::copy (owner.fifoR.begin() + s1, owner.fifoR.begin() + s1 + z1, br.begin());
                std::copy (owner.fifoR.begin() + s2, owner.fifoR.begin() + s2 + z2, br.begin() + z1);
                owner.fifo.finishedRead (z1 + z2);
                analyzer.process (bl.data(), br.data(), z1 + z2);
                ready -= z1 + z2;
            }

            const double now = juce::Time::getMillisecondCounterHiRes();
            if (fs > 0.0 && now - lastPublish > 100.0)
            {
                lastPublish = now;
                const auto snap = analyzer.snapshot (afg::kWindowSeconds);
                const auto snapLong = analyzer.snapshot();
                {
                    const juce::SpinLock::ScopedLockType sl (owner.snapLock);
                    owner.published = snap;
                    owner.publishedLong = snapLong;
                }

                // Lautstärke der Referenz an den eigenen Mix angleichen
                float g = 0.0f;
                const float rl = owner.refLufs.load();
                if (owner.matchLoudness.load() && snap.valid && snap.durationSec >= 8.0 && rl > -69.0f)
                    g = juce::jlimit (-18.0f, 18.0f, snap.lufs - rl);
                owner.matchGainDb = g;
            }
            wait (15);
        }
    }

private:
    AbbassyProcessor& owner;
    int generation = 1, capturedGeneration = 0;
    bool wasPlayingHere = false, silenceHandled = false;
    double silentSince = 0.0;
};

//==============================================================================
AbbassyProcessor::AbbassyProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    afg::Hub::get();      // gemeinsamen Speicher jetzt öffnen, nicht erst im Audio-Thread
    formatManager.registerBasicFormats();
    fifoL.assign ((size_t) fifo.getTotalSize(), 0.0f);
    fifoR.assign ((size_t) fifo.getTotalSize(), 0.0f);
    retired.reserve (16);
    clearLabor();
    {   // Standard für die Sortierung (falls gewählt)
        const auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                           .getChildFile ("Abbassy Assistant").getChildFile ("einstellungen.txt");
        juce::StringArray lines;
        f.readLines (lines);
        for (auto& l : lines)
        {
            if (l.startsWith ("sortSteps=")) sortSteps = l.fromFirstOccurrenceOf ("=", false, false).getIntValue();
            if (l.startsWith ("sortChannels=")) sortChannels = l.fromFirstOccurrenceOf ("=", false, false).getIntValue();
        }
    }
    {   // Lernprotokoll laden
        const auto f = learnDirectory().getChildFile ("lernen.txt");
        if (f.existsAsFile())
        {
            learnLog = afg::LearnLog::parse (f.loadFileAsString().toStdString());
            for (auto& e : learnLog.entries) lastLearnStamp = std::max (lastLearnStamp, e.stamp);
        }
    }
    refreshPluginList();

    if (profiles.size() > 0)
        selectedProfile = juce::String (profiles.get (0).name);

    analysisThread = std::make_unique<AnalysisThread> (*this);
    analysisThread->startThread (juce::Thread::Priority::low);
}

void AbbassyProcessor::saveSortDefaults() const
{
    const auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("Abbassy Assistant").getChildFile ("einstellungen.txt");
    f.getParentDirectory().createDirectory();
    f.replaceWithText ("sortSteps=" + juce::String (sortSteps.load()) + "\nsortChannels=" + juce::String (sortChannels.load()) + "\n");
}

juce::File AbbassyProcessor::pluginListFile() const
{
    return profiles.rootDirectory().getChildFile ("Meine Plugins.txt");
}

void AbbassyProcessor::refreshPluginList()
{
    std::vector<std::string> names;
    juce::StringArray seen;
    auto add = [&] (const juce::String& n)
    {
        if (n.isNotEmpty() && ! seen.contains (n, true)) { seen.add (n); names.push_back (n.toStdString()); }
    };
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    const juce::File dirs[] = { juce::File ("/Library/Audio/Plug-Ins/VST3"), home.getChildFile ("Library/Audio/Plug-Ins/VST3"),
                                juce::File ("/Library/Audio/Plug-Ins/Components"), home.getChildFile ("Library/Audio/Plug-Ins/Components"),
                                juce::File ("/Library/Audio/Plug-Ins/VST"), home.getChildFile ("Library/Audio/Plug-Ins/VST") };
    for (auto& d : dirs)
        if (d.isDirectory())
            for (auto& f : d.findChildFiles (juce::File::findFilesAndDirectories, false))
                if (! f.getFileName().startsWith ("Abbassy"))
                    add (f.getFileNameWithoutExtension());

    // Eigene Liste: für Plugins, die ein Ordner-Scan nicht sieht (z. B. einzelne Waves-Plugins stecken in "WaveShell")
    const auto list = pluginListFile();
    if (profiles.rootDirectory().isDirectory() && ! list.existsAsFile())
        list.replaceWithText (juce::String::fromUTF8 (
            "# Meine Plugins - eine Zeile pro Plugin. Zeilen mit # werden ignoriert.\n"
            "# Der Ordner-Scan sieht einzelne Waves-Plugins nicht (sie stecken in WaveShell). Darum stehen sie hier.\n"
            "# Ergänze alles, was du hast (z. B. SSL). Der Assistant nennt dann bei jedem Hinweis ein passendes Plugin aus dieser Liste.\n"
            "FabFilter Pro-Q 4\nFabFilter Pro-Q 3\nFabFilter Pro-Q 2\nFabFilter Pro-C 2\nFabFilter Pro-DS\n"
            "Waves S1 Stereo Imager\nWaves LoAir\nWaves R-Bass\nWaves C1 Gate\nWaves Doubler\nWaves Vocal Bender\n"
            "Waves Butch Vig Vocals\nWaves R-Verb\nWaves Chris Lord-Alge Guitar\nAntares Auto-Tune\n"
            "Kilohertz Multipass\niZotope Ozone 12\nSSL\n"
            "Fruity Parametric EQ 2\nFruity Multiband Compressor\nFruity Limiter\nFruity Soft Clipper\nFruity Reverb 2\nFruity Delay 3\n"));
    if (list.existsAsFile())
        for (auto& n : afg::parsePluginList (list.loadFileAsString().toStdString()))
            add (juce::String::fromUTF8 (n.c_str()));
    afg::setInstalledPlugins (names);
}

std::vector<float> AbbassyProcessor::getLaborEnvelope() const
{
    int last = -1;
    for (int i = kLaborSeconds - 1; i >= 0; --i)
        if (laborEnv[(size_t) i].load() > -99.0f) { last = i; break; }
    std::vector<float> out;
    float prev = -100.0f;
    for (int i = 0; i <= last; ++i)
    {
        float v = laborEnv[(size_t) i].load();
        if (v <= -99.0f) v = prev;
        out.push_back (v);
        prev = v;
    }
    return out;
}

AbbassyProcessor::~AbbassyProcessor()
{
    alive->store (false);
    cancelJobs = true;
    pool.removeAllJobs (true, 5000);
    analysisThread->stopThread (2000);
}

bool AbbassyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void AbbassyProcessor::prepareToPlay (double sampleRate, int)
{
    simFilter.prepare (sampleRate);
    hostRate = sampleRate;
    hostSampleRate = sampleRate;
    abMix.reset (sampleRate, 0.02);
    abMix.setCurrentAndTargetValue (abIsB.load() ? 1.0f : 0.0f);
    refGain.reset (sampleRate, 0.05);
    refGain.setCurrentAndTargetValue (1.0f);
    // Kein Zurücksetzen hier: Messungen sollen nicht verloren gehen, wenn der Host das Plugin neu startet.
    // (Bei geänderter Abtastrate setzt der Analyse-Thread selbst zurück.)
}

void AbbassyProcessor::pushToAnalysis (const float* l, const float* r, int n)
{
    int s1, z1, s2, z2;
    fifo.prepareToWrite (n, s1, z1, s2, z2);
    if (z1 > 0)
    {
        std::copy (l, l + z1, fifoL.begin() + s1);
        std::copy (r, r + z1, fifoR.begin() + s1);
    }
    if (z2 > 0)
    {
        std::copy (l + z1, l + z1 + z2, fifoL.begin() + s2);
        std::copy (r + z1, r + z1 + z2, fifoR.begin() + s2);
    }
    fifo.finishedWrite (z1 + z2);
}

static inline float hermite (const float* d, int len, double pos)
{
    const int i = (int) pos;
    const float f = (float) (pos - i);
    auto at = [d, len] (int k) { return d[juce::jlimit (0, len - 1, k)]; };
    const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

void AbbassyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = buffer.getNumChannels();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (nch == 0 || n == 0)
        return;

    // Wiedergabe von vorn gestartet -> neu messen
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            const bool playing = pos->getIsPlaying();
            hostPlaying = playing;
            if (const auto bpm = pos->getBpm())
                hostBpm = *bpm;
            if (playing && ! wasPlaying && autoReset.load())
            {
                const auto t = pos->getTimeInSeconds();
                if (! t.hasValue() || *t < 0.25)
                {
                    passEndRequested = true;   // Song läuft von vorn: Stand des letzten Durchlaufs sichern
                    resetRequested = true;
                    afg::Hub::get().bumpReset();
                }
            }
            wasPlaying = playing;
            // Labor: Lautstärke je Sekunde der Songposition
            if (playing)
                if (const auto t = pos->getTimeInSeconds())
                {
                    const int sec = (int) std::floor (*t);
                    if (sec >= 0 && sec < kLaborSeconds)
                    {
                        if (sec != laborSecond) { laborSecond = sec; laborPow = 0.0; laborN = 0; }
                        const float* l = buffer.getReadPointer (0);
                        const float* r = buffer.getReadPointer (nch > 1 ? 1 : 0);
                        double acc = 0.0;
                        for (int i = 0; i < n; ++i) acc += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]);
                        laborPow += acc;
                        laborN += n;
                        const double mean = laborPow / (double) std::max<long> (laborN, 1);
                        laborEnv[(size_t) sec].store ((float) (10.0 * std::log10 (std::max (mean, 1.0e-10))));
                    }
                }
        }
    }

    // Gemessen wird immer der eigene Mix (Eingang), auch wenn gerade die Referenz zu hören ist.
    pushToAnalysis (buffer.getReadPointer (0), buffer.getReadPointer (nch > 1 ? 1 : 0), n);
    liveTap.push (buffer.getReadPointer (0), buffer.getReadPointer (nch > 1 ? 1 : 0), n);

    processReference (buffer);

    // Probehören: Klangfärbung eines Geräts, nur zum Hören (Messung oben ist davon unberührt)
    {
        const int dev = simDevice.load();
        simFilter.setDevice (dev);
        if (dev >= 0)
            simFilter.process (buffer.getWritePointer (0), buffer.getWritePointer (nch > 1 ? 1 : 0), n);
    }
}

void AbbassyProcessor::processReference (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();

    if (refVersion.load() != audioRefVersion)
    {
        const juce::SpinLock::ScopedTryLockType tl (refLock);
        if (tl.isLocked())
        {
            if (audioRef != nullptr && retired.size() < retired.capacity())
                retired.push_back (std::move (audioRef));
            audioRef = pendingRef;
            audioRefVersion = refVersion.load();
            refPos = 0.0;
        }
    }

    if (audioRef == nullptr)
    {
        abMix.setCurrentAndTargetValue (0.0f);
        return;
    }

    const double sr = audioRef->sampleRate;
    const int len = audioRef->audio.getNumSamples();

    const double seek = seekRequestSec.exchange (-1.0);
    if (seek >= 0.0)
        refPos = juce::jlimit (0.0, (double) (len - 1), seek * sr);

    abMix.setTargetValue (abIsB.load() ? 1.0f : 0.0f);
    refGain.setTargetValue (juce::Decibels::decibelsToGain (matchGainDb.load() + refTrimDb.load()));

    bool playing = refPlaying.load();
    if (! playing && ! abMix.isSmoothing() && abMix.getTargetValue() == 0.0f)
    {
        refPosSec = refPos / sr;
        return;
    }

    const double ratio = sr / hostRate;
    const float* rl = audioRef->audio.getReadPointer (0);
    const float* rr = audioRef->audio.getReadPointer (1);
    float* outL = buffer.getWritePointer (0);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    const double loopA = loopStartSec.load() * sr, loopB = loopEndSec.load() * sr;
    const bool loopValid = refLoop.load() && (loopB - loopA) > 0.1 * sr;

    for (int i = 0; i < n; ++i)
    {
        const float m = abMix.getNextValue();
        const float g = refGain.getNextValue();
        float sl = 0.0f, sr_ = 0.0f;

        if (playing)
        {
            sl = hermite (rl, len, refPos);
            sr_ = hermite (rr, len, refPos);
            refPos += ratio;
            if (loopValid && refPos >= loopB)
            {
                while (refPos >= loopB)
                    refPos -= (loopB - loopA);
            }
            else if (refPos >= (double) (len - 1))
            {
                playing = false;
                refPlaying = false;
                refPos = 0.0;
            }
        }

        if (m > 0.0f)
        {
            outL[i] = outL[i] * (1.0f - m) + sl * g * m;
            if (outR != nullptr)
                outR[i] = outR[i] * (1.0f - m) + sr_ * g * m;
        }
    }
    refPosSec = refPos / sr;
}

//==============================================================================
afg::Snapshot AbbassyProcessor::getSnapshot() const
{
    const juce::SpinLock::ScopedLockType sl (snapLock);
    return published;
}

afg::Snapshot AbbassyProcessor::getLongSnapshot() const
{
    const juce::SpinLock::ScopedLockType sl (snapLock);
    return publishedLong;
}

std::vector<AbbassyProcessor::LogEntry> AbbassyProcessor::getLog() const
{
    const juce::ScopedLock sl (logLock);
    return log;
}

void AbbassyProcessor::addLog (const LogEntry& e)
{
    const juce::ScopedLock sl (logLock);
    log.erase (std::remove_if (log.begin(), log.end(), [&] (const LogEntry& x) { return x.id == e.id; }), log.end());
    log.push_back (e);
}

bool AbbassyProcessor::removeLog (const juce::String& id, LogEntry* removed)
{
    const juce::ScopedLock sl (logLock);
    for (size_t i = 0; i < log.size(); ++i)
        if (log[i].id == id)
        {
            if (removed != nullptr)
                *removed = log[i];
            log.erase (log.begin() + (long) i);
            return true;
        }
    return false;
}

bool AbbassyProcessor::isLogged (const juce::String& id) const
{
    const juce::ScopedLock sl (logLock);
    for (auto& e : log)
        if (e.id == id && e.type != 2)   // "Nah dran" blendet die Karte nicht aus
            return true;
    return false;
}

afg::Target AbbassyProcessor::currentTarget() const
{
    const int pi = profiles.indexOfName (selectedProfile);
    if (pi < 0)
        return {};
    const auto& p = profiles.get (pi);
    if (selectedTargetSong >= 0 && selectedTargetSong < (int) p.songs.size())
        return afg::Target::fromSong (p.songs[(size_t) selectedTargetSong], p.userTolBoost);
    return afg::Target::fromProfile (p);
}

juce::String AbbassyProcessor::takeLoadError()
{
    const juce::ScopedLock sl (errorLock);
    auto e = loadError;
    loadError.clear();
    return e;
}

void AbbassyProcessor::clearRetired()
{
    const juce::SpinLock::ScopedLockType sl (refLock);
    retired.clear();
}

void AbbassyProcessor::setReference (std::shared_ptr<RefData> ref)
{
    const auto old = currentRef;
    {
        const juce::SpinLock::ScopedLockType sl (refLock);
        pendingRef = ref;
        ++refVersion;
    }
    currentRef = ref;
    refLufs = ref != nullptr ? ref->snap.lufs : -70.0f;
    refPosSec = 0.0;
    refPlaying = false;

    if (ref != nullptr)
    {
        const bool restoring = pendingStateRefFile != juce::File() && pendingStateRefFile.getFullPathName() == ref->path;
        if (! restoring && (old == nullptr || old->path != ref->path))
        {
            markers.fill (-1.0);
            loopStartSec = 0.0;
            loopEndSec = ref->lengthSeconds();
        }
        if (restoring)
            pendingStateRefFile = juce::File();
        if (loopEndSec.load() <= 0.0)
            loopEndSec = ref->lengthSeconds();
    }
}

void AbbassyProcessor::loadReferenceAsync (const juce::File& file)
{
    if (loadingRef.exchange (true))
    {
        const juce::ScopedLock sl (errorLock);
        loadError = "Es wird gerade noch eine Datei geladen. Bitte kurz warten.";
        return;
    }
    loadProgressValue = 0.0f;

    pool.addJob ([this, file, aliveCopy = alive]
    {
        juce::String err;
        auto ref = ReferenceLoader::load (file, formatManager, cancelJobs,
                                          [this] (float p) { loadProgressValue = p; }, &err);
        juce::MessageManager::callAsync ([this, ref, err, aliveCopy]
        {
            if (! aliveCopy->load())
                return;
            loadingRef = false;
            if (ref != nullptr)
                setReference (ref);
            else if (err.isNotEmpty())
            {
                const juce::ScopedLock sl (errorLock);
                loadError = err;
            }
        });
    });
}

//==============================================================================
juce::AudioProcessorEditor* AbbassyProcessor::createEditor()
{
    return new AbbassyEditor (*this);
}

void AbbassyProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("AbbassyState");
    xml.setAttribute ("stateVersion", 2);
    xml.setAttribute ("profile", selectedProfile);
    xml.setAttribute ("targetSong", selectedTargetSong);
    xml.setAttribute ("tab", activeTab);
    xml.setAttribute ("autoReset", autoReset.load());
    xml.setAttribute ("showTarget", showTarget.load());
    xml.setAttribute ("showMine", showMine.load());
    xml.setAttribute ("showLive", showLive.load());
    xml.setAttribute ("freezeAdvice", freezeAdvice.load());
    xml.setAttribute ("layoutLeftW", layoutLeftW.load());
    xml.setAttribute ("layoutRightW", layoutRightW.load());
    xml.setAttribute ("layoutIdeaFrac", (double) layoutIdeaFrac.load());
    xml.setAttribute ("sortSteps", sortSteps.load());
    xml.setAttribute ("sortChannels", sortChannels.load());
    xml.setAttribute ("match", matchLoudness.load());
    xml.setAttribute ("trim", (double) refTrimDb.load());
    xml.setAttribute ("loop", refLoop.load());
    xml.setAttribute ("loopStart", loopStartSec.load());
    xml.setAttribute ("loopEnd", loopEndSec.load());
    for (size_t i = 0; i < markers.size(); ++i)
        xml.setAttribute ("marker" + juce::String ((int) i), markers[i]);
    if (currentRef != nullptr)
        xml.setAttribute ("refPath", currentRef->path);
    {
        const juce::ScopedLock sl (logLock);
        for (auto& e : log)
        {
            auto* x = xml.createNewChildElement ("Log");
            x->setAttribute ("t", juce::String (e.timeMs));
            x->setAttribute ("id", e.id);
            x->setAttribute ("track", e.track);
            x->setAttribute ("action", e.action);
            x->setAttribute ("type", e.type);
            x->setAttribute ("reason", e.reason);
            x->setAttribute ("lo", e.bandLo);
            x->setAttribute ("hi", e.bandHi);
            x->setAttribute ("boost", (double) e.boost);
            x->setAttribute ("profile", e.profile);
        }
    }
    copyXmlToBinary (xml, destData);
}

void AbbassyProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("AbbassyState"))
        return;

    const auto profile = xml->getStringAttribute ("profile");
    if (profiles.indexOfName (profile) >= 0)
        selectedProfile = profile;
    selectedTargetSong = xml->getIntAttribute ("targetSong", -1);
    activeTab = xml->getIntAttribute ("tab", 0);
    // Ältere Stände (vor 1.4.0) hatten "von vorn messen" an; ab jetzt läuft die Messung gleitend weiter
    showTarget = xml->getBoolAttribute ("showTarget", true);
    showMine = xml->getBoolAttribute ("showMine", true);
    showLive = xml->getBoolAttribute ("showLive", true);
    freezeAdvice = xml->getBoolAttribute ("freezeAdvice", false);
    layoutLeftW = xml->getIntAttribute ("layoutLeftW", 262);
    layoutRightW = xml->getIntAttribute ("layoutRightW", 336);
    layoutIdeaFrac = (float) xml->getDoubleAttribute ("layoutIdeaFrac", 0.34);
    sortSteps = xml->getIntAttribute ("sortSteps", sortSteps.load());
    sortChannels = xml->getIntAttribute ("sortChannels", sortChannels.load());
    autoReset = xml->getIntAttribute ("stateVersion", 1) >= 2 ? xml->getBoolAttribute ("autoReset", false) : false;
    matchLoudness = xml->getBoolAttribute ("match", true);
    refTrimDb = (float) xml->getDoubleAttribute ("trim", 0.0);
    refLoop = xml->getBoolAttribute ("loop", false);
    loopStartSec = xml->getDoubleAttribute ("loopStart", 0.0);
    loopEndSec = xml->getDoubleAttribute ("loopEnd", 0.0);
    for (size_t i = 0; i < markers.size(); ++i)
        markers[i] = xml->getDoubleAttribute ("marker" + juce::String ((int) i), -1.0);

    {
        const juce::ScopedLock sl (logLock);
        log.clear();
        for (auto* x : xml->getChildWithTagNameIterator ("Log"))
        {
            LogEntry e;
            e.timeMs = x->getStringAttribute ("t").getLargeIntValue();
            e.id = x->getStringAttribute ("id");
            e.track = x->getStringAttribute ("track");
            e.action = x->getStringAttribute ("action");
            e.type = x->getIntAttribute ("type", 0);
            e.reason = x->getStringAttribute ("reason");
            e.bandLo = x->getIntAttribute ("lo", -1);
            e.bandHi = x->getIntAttribute ("hi", -1);
            e.boost = (float) x->getDoubleAttribute ("boost", 0.0);
            e.profile = x->getStringAttribute ("profile");
            log.push_back (e);
        }
    }

    const juce::File refFile (xml->getStringAttribute ("refPath"));
    if (refFile.existsAsFile())
    {
        pendingStateRefFile = refFile;
        loadReferenceAsync (refFile);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AbbassyProcessor();
}

void AbbassyProcessor::addLearnForPass (double stamp, const afg::Report& rep)
{
    const juce::ScopedLock sl (learnLock);
    if (stamp <= lastLearnStamp)
        return;
    lastLearnStamp = stamp;
    if (learnLog.currentSong() == 0)
        learnLog.newSong();
    else if (! learnLog.entries.empty() && stamp - learnLog.entries.back().stamp > 6.0 * 3600.0)
        learnLog.newSong();
    for (int kind = 0; kind < 2; ++kind)
    {
        afg::LearnEntry e;
        e.stamp = stamp;
        e.songId = learnLog.currentSong();
        e.kind = kind;
        e.style = selectedProfile.toStdString();
        e.cats = afg::categoriesOf (rep, kind);
        if (! e.cats.empty())
            learnLog.add (e);
    }
    const auto dir = learnDirectory();
    dir.createDirectory();
    dir.getChildFile ("lernen.txt").replaceWithText (juce::String::fromUTF8 (learnLog.serialise().c_str()));
    dir.getChildFile ("Lernprotokoll.md").replaceWithText (juce::String::fromUTF8 (learnLog.markdown().c_str()));
}
