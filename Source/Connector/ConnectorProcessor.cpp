#include "ConnectorProcessor.h"

#include "ConnectorEditor.h"

//==============================================================================
class ConnectorProcessor::AnalysisThread : public juce::Thread
{
public:
    explicit AnalysisThread (ConnectorProcessor& o) : juce::Thread ("Abbassy Connector Analyse"), owner (o) {}

    void run() override
    {
        std::vector<float> bl (4096), br (4096);
        afg::Analyzer analyzer;
        double fs = 0.0;
        double lastPublish = 0.0;
        uint32_t seenReset = afg::Hub::get().resetGeneration();

        while (! threadShouldExit())
        {
            const double want = owner.hostSampleRate.load();
            if (want > 0.0 && want != fs)
            {
                fs = want;
                analyzer.prepare (fs);
            }

            // Der Assistant kann alle Connectors gleichzeitig zurücksetzen
            const uint32_t gen = afg::Hub::get().resetGeneration();
            if (gen != seenReset)
            {
                seenReset = gen;
                analyzer.reset();
            }
            if (owner.resetRequested.exchange (false))
                analyzer.reset();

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
            if (fs > 0.0 && now - lastPublish > 150.0)
            {
                lastPublish = now;
                const auto snap = analyzer.snapshot();
                {
                    const juce::SpinLock::ScopedLockType sl (owner.snapLock);
                    owner.published = snap;
                }

                auto& hub = afg::Hub::get();
                if (hub.available())
                {
                    int slot = owner.slot.load();
                    if (slot < 0)
                    {
                        slot = hub.claimSlot (owner.instanceId);
                        owner.slot = slot;
                    }
                    if (slot >= 0)
                    {
                        afg::ChannelInfo info;
                        info.id = owner.instanceId;
                        info.role = owner.role.load();
                        info.level = owner.level.load();
                        const auto text = owner.getLabel().toUTF8();
                        std::strncpy (info.label, text.getAddress(), afg::kLabelChars - 1);
                        info.valid = snap.valid ? 1 : 0;
                        info.durationSec = (float) snap.durationSec;
                        info.lufs = snap.lufs;
                        info.truePeakDb = snap.truePeakDb;
                        info.widthPct = snap.widthPct;
                        info.lowWidthPct = snap.lowWidthPct;
                        info.bandDb = snap.bandDb;
                        info.liveDb = snap.liveBandDb;
                        info.heartbeatMs = afg::Hub::nowMs();
                        hub.publish (slot, info);
                    }
                }
            }
            wait (15);
        }
    }

private:
    ConnectorProcessor& owner;
};

//==============================================================================
ConnectorProcessor::ConnectorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    fifoL.assign ((size_t) fifo.getTotalSize(), 0.0f);
    fifoR.assign ((size_t) fifo.getTotalSize(), 0.0f);

    juce::Random rnd;
    rnd.setSeedRandomly();
    instanceId = ((uint64_t) (uint32_t) rnd.nextInt() << 32) ^ (uint64_t) (uint32_t) rnd.nextInt()
               ^ (uint64_t) juce::Time::currentTimeMillis();
    if (instanceId == 0)
        instanceId = 1;

    analysisThread = std::make_unique<AnalysisThread> (*this);
    analysisThread->startThread (juce::Thread::Priority::low);
}

ConnectorProcessor::~ConnectorProcessor()
{
    analysisThread->stopThread (2000);
    afg::Hub::get().release (slot.load(), instanceId);
}

bool ConnectorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ConnectorProcessor::prepareToPlay (double sampleRate, int)
{
    hostSampleRate = sampleRate;
    resetRequested = true;
}

void ConnectorProcessor::pushToAnalysis (const float* l, const float* r, int n)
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

void ConnectorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = buffer.getNumChannels();
    if (nch == 0 || n == 0)
        return;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            const bool playing = pos->getIsPlaying();
            if (playing && ! wasPlaying)
            {
                const auto t = pos->getTimeInSeconds();
                if (! t.hasValue() || *t < 0.25)
                    resetRequested = true;
            }
            wasPlaying = playing;
        }
    }

    // Das Audio bleibt unverändert, es wird nur mitgehört.
    pushToAnalysis (buffer.getReadPointer (0), buffer.getReadPointer (nch > 1 ? 1 : 0), n);
}

afg::Snapshot ConnectorProcessor::getSnapshot() const
{
    const juce::SpinLock::ScopedLockType sl (snapLock);
    return published;
}

bool ConnectorProcessor::assistantPresent() const
{
    return afg::Hub::nowMs() - afg::Hub::get().lastMasterBeat() < 3000;
}

juce::String ConnectorProcessor::getLabel() const
{
    const juce::ScopedLock sl (labelLock);
    return label.isNotEmpty() ? label : trackName;
}

void ConnectorProcessor::setLabel (const juce::String& s)
{
    const juce::ScopedLock sl (labelLock);
    label = s.trim();
}

juce::String ConnectorProcessor::hostTrackName() const
{
    const juce::ScopedLock sl (labelLock);
    return trackName;
}

void ConnectorProcessor::updateTrackProperties (const TrackProperties& properties)
{
    const juce::ScopedLock sl (labelLock);
    trackName = properties.name.value_or (juce::String());
}

juce::AudioProcessorEditor* ConnectorProcessor::createEditor()
{
    return new ConnectorEditor (*this);
}

void ConnectorProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement xml ("AbbassyConnector");
    xml.setAttribute ("role", role.load());
    xml.setAttribute ("level", level.load());
    {
        const juce::ScopedLock sl (labelLock);
        xml.setAttribute ("label", label);
    }
    copyXmlToBinary (xml, destData);
}

void ConnectorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName ("AbbassyConnector"))
        {
            role = juce::jlimit (0, afg::kNumRoles - 1, xml->getIntAttribute ("role", 0));
            level = juce::jlimit (0, 1, xml->getIntAttribute ("level", 0));
            setLabel (xml->getStringAttribute ("label"));
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ConnectorProcessor();
}
