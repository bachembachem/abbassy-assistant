#pragma once
#include "ConnectorProcessor.h"
#include "UiCommon.h"

class ConnectorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ConnectorEditor (ConnectorProcessor&);
    ~ConnectorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    ui::AbbassyLook look;
    ConnectorProcessor& proc;

    juce::ComboBox roleBox, levelBox;
    juce::TextEditor nameEdit;
    juce::TextButton resetButton { "Neu messen" };

    afg::Snapshot snap;
    bool assistant = false;
    bool hub = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConnectorEditor)
};
