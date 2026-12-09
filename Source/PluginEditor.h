#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <memory>
#include <set>
#include <vector>

#include "Advisor.h"
#include "PluginProcessor.h"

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

//==============================================================================
// Frequenzbild: eigener Mix gegen den Zielbereich des Profils
class SpectrumView : public juce::Component
{
public:
    void setData (const afg::Target& t, const afg::Report& r, const afg::Snapshot& s)
    {
        target = t; report = r; snap = s;
        repaint();
    }
    void paint (juce::Graphics& g) override;

private:
    afg::Target target;
    afg::Report report;
    afg::Snapshot snap;
};

//==============================================================================
// Wellenform der Referenz mit Abspielposition, Markern und Loop; Klick = springen
class PositionBar : public juce::Component
{
public:
    explicit PositionBar (AbbassyProcessor& p) : proc (p) {}
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override { seekTo (e); }
    void mouseDrag (const juce::MouseEvent& e) override { seekTo (e); }

private:
    void seekTo (const juce::MouseEvent& e);
    AbbassyProcessor& proc;
};

//==============================================================================
class AdviceCard : public juce::Component
{
public:
    AdviceCard (const afg::Advice& a);
    int heightFor (int width);
    void resized() override;
    void paint (juce::Graphics& g) override;

    std::function<void()> onDone, onReject;
    afg::Advice advice;

private:
    void buildLayout (float width);
    juce::TextLayout layout;
    juce::TextButton doneButton { "Erledigt" }, rejectButton { "Nicht mein Stil" };
};

class AdviceList : public juce::Component
{
public:
    AdviceList();
    void setAdvice (const std::vector<afg::Advice>& list);
    void resized() override;

    std::function<void (const afg::Advice&)> onDone, onReject;

private:
    struct Content : public juce::Component { void paint (juce::Graphics&) override {} };
    void layoutCards();

    juce::Viewport viewport;
    Content content;
    juce::OwnedArray<AdviceCard> cards;
    juce::String signature;
};

//==============================================================================
class AbbassyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AbbassyEditor (AbbassyProcessor&);
    ~AbbassyEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // von den Listen-Modellen benutzt
    void profileRowSelected (int row);
    void songRowSelected (int row);
    int numProfiles() const { return proc.profiles.size(); }
    juce::String profileRowText (int row) const;
    int numSongs() const;
    juce::String songRowText (int row) const;

private:
    enum Tab { MixTab = 0, MasterTab = 1, ProfileTab = 2 };

    class ProfileListModel : public juce::ListBoxModel
    {
    public:
        explicit ProfileListModel (AbbassyEditor& e) : editor (e) {}
        int getNumRows() override { return editor.numProfiles(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override { if (row >= 0) editor.profileRowSelected (row); }
    private:
        AbbassyEditor& editor;
    };

    class SongListModel : public juce::ListBoxModel
    {
    public:
        explicit SongListModel (AbbassyEditor& e) : editor (e) {}
        int getNumRows() override { return editor.numSongs(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override { editor.songRowSelected (row); }
    private:
        AbbassyEditor& editor;
    };

    void timerCallback() override;
    void refresh();
    void setTab (int tab);
    void updateTabVisibility();
    void rebuildProfileBox();
    void rebuildTargetBox();
    void showToast (const juce::String& message);
    void drawTile (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& value,
                   const juce::String& sub, juce::Colour colour);
    void drawPanelTitle (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title);
    juce::Colour toleranceColour (float deviation, float good, float ok) const;

    // Aktionen
    void chooseReference();
    void setMarker (int i);
    void jumpMarker (int i);
    void updateLoop();
    void askForText (const juce::String& title, const juce::String& message, const juce::String& initial,
                     const juce::String& okText, std::function<void (juce::String)> onOk);
    void addSongFiles (const juce::Array<juce::File>& files);
    void addCurrentMix();
    void learnReject (const afg::Advice& a);
    int currentProfileIndex() const { return proc.selectedProfileIndex(); }
    void profileChanged();

    ui::AbbassyLook look;
    AbbassyProcessor& proc;

    // Daten (Message-Thread)
    afg::Snapshot snap;
    afg::Target target;
    afg::Report report;
    std::set<std::string> dismissed;
    double lastDuration = 0.0;
    juce::String toast;
    double toastUntil = 0.0;
    int ticks = 0;

    // Kopfzeile
    juce::TextButton tabButtons[3];
    juce::ComboBox profileBox, targetBox;

    // Mitte
    SpectrumView spectrum;
    juce::TextButton resetButton { "Neu messen" };
    juce::ToggleButton autoResetButton { "Beim Start von vorn messen" };

    // Rechts
    AdviceList adviceList;
    juce::TextButton addMixButton { "Song ins Profil aufnehmen" };

    // Links: Referenz-Player
    juce::TextButton loadRefButton { "Referenz laden..." };
    PositionBar positionBar;
    juce::TextButton abA { "A  Mein Mix" }, abB { "B  Referenz" };
    juce::TextButton playButton { "Abspielen" };
    juce::ToggleButton loopButton { "Loop zwischen Marker 1 und 2" };
    juce::TextButton markerSet[4], markerJump[4];
    juce::ToggleButton matchButton { "Lautstaerke angleichen" };
    juce::Slider trimSlider;
    std::unique_ptr<juce::FileChooser> chooser;

    // Profil-Reiter
    ProfileListModel profileModel { *this };
    SongListModel songModel { *this };
    juce::ListBox profileList { "profiles" }, songList { "songs" };
    juce::TextButton newProfileButton { "Neu" }, deleteProfileButton { "Loeschen" },
                     importProfileButton { "Importieren" }, exportProfileButton { "Exportieren" };
    juce::TextButton addSongsButton { "Songs hinzufuegen..." }, removeSongButton { "Entfernen" },
                     listenSongButton { "Als B-Referenz laden" }, addMixButton2 { "Aktuellen Mix aufnehmen" },
                     resetLearnedButton { "Gelerntes zuruecksetzen" };

    juce::Rectangle<int> leftArea, centerArea, rightArea, headerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AbbassyEditor)
};
