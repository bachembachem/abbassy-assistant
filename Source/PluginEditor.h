#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <memory>
#include <set>
#include <vector>

#include "Advisor.h"
#include "PluginProcessor.h"
#include "UiCommon.h"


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
// Übersicht der Kanäle, die per Abbassy Connector gemeldet werden
class ChannelView : public juce::Component
{
public:
    void setData (const std::vector<afg::ChannelInfo>& c, const afg::Snapshot& master, bool hubOk)
    {
        channels = c; mix = master; hub = hubOk;
        repaint();
    }
    void paint (juce::Graphics& g) override;

private:
    std::vector<afg::ChannelInfo> channels;
    afg::Snapshot mix;
    bool hub = true;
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
    enum Tab { MixTab = 0, MasterTab = 1, ProfileTab = 2, ChannelTab = 3 };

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
    void editProfileInfo();
    void mergeWithOther();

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
    juce::TextButton tabButtons[4];
    juce::ComboBox profileBox, targetBox;

    // Mitte
    SpectrumView spectrum;
    ChannelView channelView;
    std::vector<afg::ChannelInfo> channels;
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
                     importProfileButton { "Importieren" }, exportProfileButton { "Exportieren" },
                     infoProfileButton { "Info bearbeiten" }, mergeProfileButton { "Zusammenf\u00fchren" };
    juce::TextButton addSongsButton { "Songs hinzufuegen..." }, removeSongButton { "Entfernen" },
                     listenSongButton { "Als B-Referenz laden" }, addMixButton2 { "Aktuellen Mix aufnehmen" },
                     resetLearnedButton { "Gelerntes zuruecksetzen" };

    juce::Rectangle<int> leftArea, centerArea, rightArea, headerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AbbassyEditor)
};
