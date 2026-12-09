#include "ConnectorEditor.h"

#include <cmath>

#include "BinaryData.h"

using namespace ui;

ConnectorEditor::ConnectorEditor (ConnectorProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);
    setResizable (true, true);
    setResizeLimits (400, 400, 900, 800);
    setSize (460, 420);

    {
        int numGroups = 0;
        const auto* groups = afg::roleGroups (numGroups);
        for (int g = 0; g < numGroups; ++g)
        {
            roleBox.addSectionHeading (juce::String::fromUTF8 (groups[g].title));
            for (int k = 0; k < groups[g].count; ++k)
                roleBox.addItem (juce::String::fromUTF8 (afg::roleName (groups[g].roles[k])), groups[g].roles[k] + 1);
        }
    }
    roleBox.setSelectedId (proc.role.load() + 1, juce::dontSendNotification);
    roleBox.onChange = [this] { proc.role = roleBox.getSelectedId() - 1; };
    addAndMakeVisible (roleBox);

    levelBox.addItem ("Einzelne Spur", 1);
    levelBox.addItem ("Gruppe (mehrere Spuren)", 2);
    levelBox.setSelectedId (proc.level.load() + 1, juce::dontSendNotification);
    levelBox.onChange = [this] { proc.level = levelBox.getSelectedId() - 1; };
    addAndMakeVisible (levelBox);

    nameEdit.setText (proc.getLabel(), juce::dontSendNotification);
    nameEdit.setTextToShowWhenEmpty (juce::String::fromUTF8 ("Name (optional), z. B. Lead-Harmonium"), dim);
    nameEdit.setFont (font (14.0f));
    nameEdit.setIndents (8, 6);
    nameEdit.onTextChange = [this] { proc.setLabel (nameEdit.getText()); };
    addAndMakeVisible (nameEdit);

    resetButton.onClick = [this] { proc.resetAnalysis(); };
    addAndMakeVisible (resetButton);

    trimSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    trimSlider.setRange (-24.0, 12.0, 0.1);
    trimSlider.setNumDecimalPlacesToDisplay (1);
    trimSlider.setTextValueSuffix (" dB");
    trimSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 24);
    trimSlider.setDoubleClickReturnValue (true, 0.0);
    trimSlider.setValue (proc.trimDb.load(), juce::dontSendNotification);
    trimSlider.onValueChange = [this] { proc.trimDb = (float) trimSlider.getValue(); };
    addAndMakeVisible (trimSlider);

    helpButton.setTooltip ("Hilfe");
    helpButton.onClick = [this]
    {
        juce::AlertWindow::showMessageBoxAsync (
            juce::MessageBoxIconType::InfoIcon, juce::String::fromUTF8 ("Hilfe: Abbassy Connector"),
            juce::String::fromUTF8 (
                "Wo gehört der Connector hin?\n"
                "Auf jede Spur oder Gruppe, die du messen lassen willst, und dort ans ENDE der Effektkette (nach EQ, Kompressor, Hall). "
                "Dann misst er genau das, was den Mix erreicht.\n\n"
                "Der Abbassy Assistant gehört auf den Master.\n\n"
                "Rolle: Sag dem Connector, was die Spur ist (Stimme, Kick, Tabla ...). Nur so kann der Assistant sagen, welche Spur etwas ändern soll.\n\n"
                "Pegel-Regler: Der Fader im FL-Mixer sitzt hinter allen Plugins, deshalb hat der Connector einen eigenen Regler. "
                "Bei 0 dB bleibt das Signal unverändert. Die Vorschläge des Assistants nennen oft den Zielwert für diesen Regler.\n\n"
                "Rotes Pulsieren: Dieser Kanal stört gerade den Mix. Der Assistant sagt dir im Hinweis, was du tun sollst."),
            "OK", this);
    };
    addAndMakeVisible (helpButton);

    startTimerHz (24);
}

ConnectorEditor::~ConnectorEditor()
{
    setLookAndFeel (nullptr);
}

void ConnectorEditor::timerCallback()
{
    snap = proc.getSnapshot();
    problem = proc.problemLevel();
    if (! trimSlider.isMouseButtonDown())
        trimSlider.setValue (proc.trimDb.load(), juce::dontSendNotification);
    assistant = proc.assistantPresent();
    hub = proc.hubAvailable();
    if (! nameEdit.hasKeyboardFocus (true) && nameEdit.getText().isEmpty() && proc.hostTrackName().isNotEmpty())
        nameEdit.setTextToShowWhenEmpty (proc.hostTrackName(), dim);
    repaint();
}

void ConnectorEditor::resized()
{
    auto r = getLocalBounds().reduced (18, 0);
    r.removeFromTop (74 + 18);
    nameEdit.setBounds (r.removeFromTop (30));
    r.removeFromTop (26);
    roleBox.setBounds (r.removeFromTop (30));
    r.removeFromTop (26);
    levelBox.setBounds (r.removeFromTop (30));
    r.removeFromTop (26);
    trimSlider.setBounds (r.removeFromTop (28));
    resetButton.setBounds (getWidth() - 18 - 110 - 40, 18 + 14, 110, 30);
    helpButton.setBounds (getWidth() - 18 - 30, 18 + 14, 30, 30);
}

void ConnectorEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (panel);
    g.fillRect (0, 0, getWidth(), 74);
    g.setColour (line);
    g.drawHorizontalLine (73, 0.0f, (float) getWidth());

    {
        static const juce::Image logo = juce::ImageCache::getFromMemory (BinaryData::ma_logo_png, BinaryData::ma_logo_pngSize);
        auto logoArea = juce::Rectangle<float> (14.0f, 15.0f, 44.0f, 44.0f);
        juce::Path clip;
        clip.addRoundedRectangle (logoArea, 8.0f);
        g.saveState();
        g.reduceClipRegion (clip);
        g.drawImage (logo, logoArea, juce::RectanglePlacement::fillDestination);
        g.restoreState();
        g.setColour (line);
        g.drawRoundedRectangle (logoArea, 8.0f, 1.0f);
    }
    g.setColour (text);
    g.setFont (font (16.0f, true));
    g.drawText ("ABBASSY CONNECTOR", 68, 10, 220, 26, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (font (11.0f));
    g.drawText ("Version " ABBASSY_VERSION, 244, 14, 90, 16, juce::Justification::centredLeft);

    // Verbindungsstatus
    const bool linked = hub && assistant;
    g.setColour (! hub ? bad : linked ? good : accent);
    g.fillEllipse (68.0f, 49.0f, 8.0f, 8.0f);
    g.setColour (dim);
    g.setFont (font (12.0f));
    g.drawText (! hub ? juce::String::fromUTF8 ("Kein gemeinsamer Speicher verfügbar")
                      : linked ? juce::String::fromUTF8 ("Verbunden mit Abbassy Assistant")
                               : juce::String::fromUTF8 ("Kein Assistant gefunden"),
                82, 43, 250, 20, juce::Justification::centredLeft);

    // Beschriftungen
    g.setColour (dim);
    g.setFont (font (11.0f));
    g.drawText (juce::String::fromUTF8 ("NAME"), 18, nameEdit.getY() - 17, 200, 14, juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("ROLLE DIESER SPUR"), 18, roleBox.getY() - 17, 200, 14, juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("EBENE"), 18, levelBox.getY() - 17, 200, 14, juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("PEGEL-REGLER (WIRKT HINTER ALLEN ANDEREN PLUGINS)"), 18, trimSlider.getY() - 17, 420, 14, juce::Justification::centredLeft);

    // Mini-Spektrum und Pegel
    auto area = juce::Rectangle<int> (18, trimSlider.getBottom() + 16, getWidth() - 36, getHeight() - trimSlider.getBottom() - 30);
    g.setColour (field);
    g.fillRoundedRectangle (area.toFloat(), 6.0f);

    if (snap.valid)
    {
        auto inner = area.reduced (8, 6);
        auto meter = inner.removeFromRight (150);
        g.setColour (text);
        g.setFont (font (20.0f, true));
        g.drawText (juce::String (snap.lufs, 1).replace (".", ",") + " LUFS", meter.removeFromTop (30), juce::Justification::centredRight);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText (juce::String ((int) snap.durationSec) + " s gemessen", meter.removeFromTop (16), juce::Justification::centredRight);

        const float bw = (float) inner.getWidth() / afg::kNumBands;
        float peak = -200.0f;
        for (auto v : snap.liveBandDb) peak = std::max (peak, v);
        for (int b = 0; b < afg::kNumBands; ++b)
        {
            const float rel = juce::jlimit (0.0f, 1.0f, (snap.liveBandDb[(size_t) b] - (peak - 60.0f)) / 60.0f);
            const float h = rel * (float) inner.getHeight();
            g.setColour (teal.withAlpha (0.85f));
            g.fillRect ((float) inner.getX() + b * bw + 1.0f, (float) inner.getBottom() - h, bw - 2.0f, h);
        }
    }
    else
    {
        g.setColour (dim);
        g.setFont (font (12.5f));
        g.drawText (juce::String::fromUTF8 ("Spiele das Lied ab, dann erscheinen hier die Messwerte."), area, juce::Justification::centred);
    }

    // Dieser Kanal stört den Mix: sanftes rotes Pulsieren
    if (problem > 0)
    {
        // Bei Stopp: kein Pulsieren, das Bild bleibt ruhig stehen, damit du siehst, was nicht stimmt
        const float phase = proc.hostPlaying.load() ? 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounterHiRes() * 0.0042f) : 0.8f;
        const float a = (0.25f + 0.55f * phase) * (0.5f + 0.5f * (float) problem / 255.0f);
        g.setColour (bad.withAlpha (a));
        g.drawRect (getLocalBounds(), 3);
        g.fillEllipse (getWidth() - 120.0f, 12.0f, 9.0f, 9.0f);
        g.setColour (bad.withAlpha (0.6f + 0.4f * phase));
        g.setFont (font (11.5f, true));
        g.drawText (juce::String::fromUTF8 ("Stört den Mix"), getWidth() - 106, 7, 100, 18, juce::Justification::centredLeft);
    }
}
