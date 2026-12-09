#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

namespace ui
{
const juce::Colour bg (0xff15171a), panel (0xff1b1e22), panelDark (0xff181a1e), field (0xff121416),
                   line (0xff2a2d33), text (0xffe9e7e2), textSoft (0xffb5b2ab), dim (0xff9a9da3),
                   accent (0xffe8a33d), teal (0xff3fb6a8), good (0xff4cc38a), bad (0xffe5675c);

inline juce::Font font (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

class AbbassyLook : public juce::LookAndFeel_V4
{
public:
    // feste Schriftgröße für alle Knöpfe (kein Schrumpfen je nach Platz)
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (12.5f); }

    AbbassyLook()
    {
        setColour (juce::ComboBox::backgroundColourId, field);
        setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff33373e));
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, dim);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1f2226));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.3f));
        setColour (juce::PopupMenu::highlightedTextColourId, text);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2d33));
        setColour (juce::TextButton::buttonOnColourId, accent);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, bg);
        setColour (juce::ToggleButton::textColourId, textSoft);
        setColour (juce::ToggleButton::tickColourId, accent);
        setColour (juce::ToggleButton::tickDisabledColourId, dim);
        setColour (juce::ListBox::backgroundColourId, field);
        setColour (juce::ListBox::outlineColourId, line);
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff3a3e45));
        setColour (juce::Slider::thumbColourId, accent);
        setColour (juce::Slider::trackColourId, accent.withAlpha (0.6f));
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff2a2d33));
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff1f2226));
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, line);
        setColour (juce::TextEditor::backgroundColourId, field);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, line);
        setColour (juce::ProgressBar::foregroundColourId, accent);
        setColour (juce::ProgressBar::backgroundColourId, juce::Colour (0xff2a2d33));
    }
};
} // namespace ui
