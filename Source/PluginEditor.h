#pragma once
#include <map>
#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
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
    void setData (const afg::Target& t, const afg::Report& r, const afg::Snapshot& s, double sampleRate)
    {
        target = t; report = r; snap = s; nyquist = sampleRate > 0.0 ? 0.5 * sampleRate : 24000.0;
    }
    // Live-Kurve (kPoints Werte, bereits geglättet) oder leer
    void setLive (const std::vector<float>& points, bool active) { live = points; liveActive = active; }
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 3; ++i)
            if (legendRect[i].contains (e.getPosition()))
            {
                shown[i] = ! shown[i];
                if (onLegendChanged) onLegendChanged();
                repaint();
                return;
            }
    }
    bool shown[3] = { true, true, true };      // Zielbereich, Mein Mix, Live
    std::function<void()> onLegendChanged;

private:
    juce::Rectangle<int> legendRect[3];
    afg::Target target;
    afg::Report report;
    afg::Snapshot snap;
    std::vector<float> live;
    bool liveActive = false;
    double nyquist = 24000.0;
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
// Übersicht der Kanäle, die per Abbassy Connector gemeldet werden (scrollbar, störende Kanäle pulsieren rot)
class ChannelContent : public juce::Component
{
public:
    static constexpr int kRowH = 46;
    void setData (const std::vector<afg::ChannelInfo>& c, const std::array<uint8_t, afg::kHubSlots>& p,
                  const std::array<std::string, afg::kHubSlots>& t)
    {
        channels = c; problem = p; problemTool = t;
        std::sort (channels.begin(), channels.end(), [] (const afg::ChannelInfo& a, const afg::ChannelInfo& b) { return a.lufs > b.lufs; });
    }
    int neededHeight() const { return (int) channels.size() * kRowH + 4; }
    bool anyProblem() const { for (auto& c : channels) if (c.slot >= 0 && problem[(size_t) c.slot] > 0) return true; return false; }
    void paint (juce::Graphics& g) override;

private:
    std::vector<afg::ChannelInfo> channels;
    std::array<uint8_t, afg::kHubSlots> problem {};
    std::array<std::string, afg::kHubSlots> problemTool;
};

class ChannelView : public juce::Component
{
public:
    ChannelView();
    void setData (const std::vector<afg::ChannelInfo>& c, const afg::Snapshot& master, bool hubOk,
                  const std::array<uint8_t, afg::kHubSlots>& problems, const std::array<std::string, afg::kHubSlots>& tools);
    void animate();      // für das sanfte Pulsieren
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    size_t count = 0;
    bool hub = true;
    juce::Viewport viewport;
    ChannelContent content;
};

//==============================================================================
// Dünne Trennlinie zum Ziehen (verändert die Größe der Bereiche daneben)
class Splitter : public juce::Component
{
public:
    explicit Splitter (bool isVertical) : vertical (isVertical)
    {
        setMouseCursor (isVertical ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
    }
    void paint (juce::Graphics& g) override
    {
        const bool hot = isMouseOverOrDragging();
        g.setColour (juce::Colour (0xffe8a94a).withAlpha (hot ? 0.9f : 0.0f));
        if (vertical) g.fillRect (getWidth() / 2 - 1, 0, 2, getHeight());
        else          g.fillRect (0, getHeight() / 2 - 1, getWidth(), 2);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { if (onStart) onStart(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (onDrag) onDrag (vertical ? e.getDistanceFromDragStartX() : e.getDistanceFromDragStartY());
    }
    void mouseUp (const juce::MouseEvent&) override { repaint(); if (onEnd) onEnd(); }
    std::function<void()> onStart, onEnd;
    std::function<void (int)> onDrag;   // Abstand seit Beginn des Ziehens in Pixeln

private:
    bool vertical;
};

//==============================================================================
class AdviceCard : public juce::Component
{
public:
    AdviceCard (const afg::Advice& a);
    int heightFor (int width);
    void resized() override;
    void paint (juce::Graphics& g) override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void()> onDone, onReject;
    afg::Advice advice;

private:
    bool hasMore() const;
    juce::Rectangle<int> infoRect() const;
    void buildLayout (float width);
    juce::TextLayout layout;
    juce::TextButton doneButton { "Erledigt" }, rejectButton { "Nicht mein Stil" };
};

//==============================================================================
// Protokoll: erledigte Schritte und "Nicht mein Stil", jeweils mit "Rückgängig"
class ProtocolView : public juce::Component
{
public:
    explicit ProtocolView (AbbassyProcessor& p) : proc (p) {}
    void refreshList() { entries = proc.getLog(); std::reverse (entries.begin(), entries.end()); repaint(); }
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        scroll = juce::jlimit (0, std::max (0, (int) entries.size() * kRow - getHeight() + 60), scroll - (int) (w.deltaY * 160.0f));
        repaint();
    }
    std::function<void (const AbbassyProcessor::LogEntry&)> onUndo;
    std::function<void()> onClose;

private:
    static constexpr int kRow = 74;
    AbbassyProcessor& proc;
    std::vector<AbbassyProcessor::LogEntry> entries;
    int scroll = 0;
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
    void markDone (const afg::Advice& a);
    void undoLog (const AbbassyProcessor::LogEntry& e);
    void showHelp (bool show);
    void showProtocol (bool show);
    void titleListMenu();
    void dataFolderMenu();
    void updateLive();
    void layoutCombos();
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
    afg::LiveSpectrum liveSpec;
    std::vector<float> liveRaw, liveDisp, liveSamples;
    bool liveActive = false;
    std::array<uint8_t, afg::kHubSlots> problemLv {};
    std::array<std::string, afg::kHubSlots> problemTool;
    juce::String toast;
    double toastUntil = 0.0;
    int ticks = 0, frameCount = 0;

    // Kopfzeile
    juce::TextButton tabButtons[4];
    juce::ComboBox profileBox, targetBox;

    // Mitte
    SpectrumView spectrum;
    ChannelView channelView;
    std::vector<afg::ChannelInfo> channels;
    juce::TextButton resetButton { "Neu messen" };
    Splitter splitLeft { true }, splitRight { true }, splitIdeas { false };
    int leftW = 262, rightW = 336;      // Breite der Seitenbereiche
    float ideaFrac = 0.34f;             // Anteil der Ideen-Liste an der rechten Spalte
    int dragStartValue = 0;
    juce::ToggleButton freezeButton { "Vorschläge einfrieren" };

    // Ruhige Vorschläge: erscheinen erst, wenn sie ein paar Sekunden stabil da waren, und bleiben stehen
    struct Held { afg::Advice shown, latest; double firstSeen = 0, lastSeen = 0, textUpdated = 0; bool isShown = false; long order = 0; };
    std::map<std::string, Held> held;
    long heldCounter = 0;
public:
    double appearAfterSeconds = 12.0;   // (Tests setzen 0)
private:
    std::vector<afg::Advice> frozenOutput;
    std::vector<afg::Advice> stabilise (const std::vector<afg::Advice>& incoming);
    juce::ToggleButton autoResetButton { "Beim Start von vorn messen" };

    // Rechts
    AdviceList adviceList, ideaList;
    ProtocolView protocolView { proc };
    juce::TextEditor helpView;
    juce::TextButton helpButton { "?" }, protocolButton { "Protokoll" }, helpCloseButton { "Close" };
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
                     resetLearnedButton { "Gelerntes zuruecksetzen" }, titlesButton { "Titelliste" }, dataFolderButton { "Datenordner" };

    juce::Rectangle<int> leftArea, centerArea, rightArea, headerArea, ideaArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AbbassyEditor)
};
