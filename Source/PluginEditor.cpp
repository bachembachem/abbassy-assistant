#include "PluginEditor.h"
#include "BinaryData.h"
#include "Roles.h"

#include <cmath>

using namespace ui;

namespace
{
juce::String timeText (double seconds)
{
    const int s = (int) std::max (0.0, seconds);
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

juce::String db (float v, int decimals = 1) { return juce::String::fromUTF8 (afg::fmt (v, decimals).c_str()); }
juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
} // namespace


//==============================================================================
void ChannelView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (field);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

    auto area = getLocalBounds().reduced (14, 12);

    if (channels.empty())
    {
        g.setColour (text);
        g.setFont (font (15.0f, true));
        g.drawText (hub ? juce::String::fromUTF8 ("Noch keine Kanäle verbunden") : juce::String::fromUTF8 ("Kein gemeinsamer Speicher verfügbar"),
                    area.removeFromTop (28), juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (13.0f));
        g.drawFittedText (hub ? juce::String::fromUTF8 ("Setze das Plugin \"Abbassy Connector\" auf Spuren oder Gruppen in FL Studio. "
                                                         "Gib jeder Spur eine Rolle (zum Beispiel Stimme, Bass oder Tabla) und spiele den Song ab. "
                                                         "Dann erscheinen die Kanäle hier, und die Hinweise rechts nennen den Kanal, den du ändern sollst.")
                          : juce::String::fromUTF8 ("Dein System erlaubt den Austausch zwischen den Plugins nicht. Die Kanal-Erkennung ist dann nicht möglich."),
                          area, juce::Justification::topLeft, 6);
        return;
    }

    // Kopfzeile der Tabelle
    g.setColour (dim);
    g.setFont (font (11.0f));
    auto head = area.removeFromTop (20);
    const int specW = std::max (120, area.getWidth() / 4);
    auto hSpec = head.removeFromRight (specW);
    g.drawText ("SPEKTRUM", hSpec.withTrimmedLeft (16), juce::Justification::centredLeft);
    auto hLevel = head.removeFromRight (110);
    g.drawText ("LAUTHEIT", hLevel, juce::Justification::centredRight);
    g.drawText ("KANAL", head, juce::Justification::centredLeft);

    // Lauteste zuerst
    auto sorted = channels;
    std::sort (sorted.begin(), sorted.end(), [] (const afg::ChannelInfo& a, const afg::ChannelInfo& b) { return a.lufs > b.lufs; });

    const int rowH = 46;
    const int maxRows = std::max (1, area.getHeight() / rowH);
    float loudest = -70.0f;
    for (auto& c : sorted) loudest = std::max (loudest, c.lufs);

    int shown = 0;
    for (auto& c : sorted)
    {
        if (shown >= maxRows)
            break;
        auto row = area.removeFromTop (rowH).reduced (0, 2);
        g.setColour (juce::Colour (0xff1f2226));
        g.fillRoundedRectangle (row.toFloat(), 6.0f);

        auto inner = row.reduced (10, 4);
        auto spec = inner.removeFromRight (specW).withTrimmedLeft (16);
        auto lev = inner.removeFromRight (110);

        g.setColour (c.level == 1 ? teal : accent);
        g.fillEllipse ((float) inner.getX(), (float) inner.getCentreY() - 4.0f, 8.0f, 8.0f);
        auto nameArea = inner.withTrimmedLeft (18);
        g.setColour (text);
        g.setFont (font (13.5f, true));
        g.drawText (juce::String::fromUTF8 (afg::roleName (c.role)), nameArea.removeFromTop (nameArea.getHeight() / 2), juce::Justification::bottomLeft, true);
        g.setColour (dim);
        g.setFont (font (11.5f));
        const juce::String label = juce::String::fromUTF8 (c.label);
        g.drawText ((c.level == 1 ? juce::String ("Gruppe") : juce::String ("Spur")) + (label.isNotEmpty() ? juce::String::fromUTF8 ("  ·  ") + label : juce::String()),
                    nameArea, juce::Justification::topLeft, true);

        g.setColour (c.valid ? text : dim);
        g.setFont (font (14.0f, true));
        g.drawText (c.valid ? db (c.lufs) + " LUFS" : juce::String::fromUTF8 ("–"), lev.removeFromTop (lev.getHeight() / 2), juce::Justification::centredRight);
        if (c.valid)
        {
            const float rel = juce::jlimit (0.0f, 1.0f, (c.lufs - (loudest - 24.0f)) / 24.0f);
            auto bar = lev.reduced (0, 6).withTrimmedLeft (10);
            g.setColour (juce::Colour (0xff2a2d33));
            g.fillRoundedRectangle (bar.toFloat().withHeight (4.0f).withY ((float) bar.getY()), 2.0f);
            g.setColour (c.level == 1 ? teal : accent);
            g.fillRoundedRectangle (bar.toFloat().withHeight (4.0f).withY ((float) bar.getY()).withWidth ((float) bar.getWidth() * rel), 2.0f);
        }

        if (c.valid)
        {
            const float bw = (float) spec.getWidth() / afg::kNumBands;
            float peak = -200.0f;
            for (auto v : c.liveDb) peak = std::max (peak, v);
            for (int b = 0; b < afg::kNumBands; ++b)
            {
                const float r = juce::jlimit (0.0f, 1.0f, (c.liveDb[(size_t) b] - (peak - 50.0f)) / 50.0f);
                const float h = std::max (1.0f, r * (float) spec.getHeight());
                g.setColour ((c.level == 1 ? teal : accent).withAlpha (0.8f));
                g.fillRect ((float) spec.getX() + (float) b * bw + 1.0f, (float) spec.getBottom() - h, std::max (1.0f, bw - 2.0f), h);
            }
        }
        ++shown;
    }

    if ((int) sorted.size() > shown)
    {
        g.setColour (dim);
        g.setFont (font (12.0f));
        g.drawText (juce::String ("+ ") + juce::String ((int) sorted.size() - shown) + juce::String::fromUTF8 (" weitere Kanäle"), area.removeFromTop (22), juce::Justification::centredLeft);
    }
}

//==============================================================================
void SpectrumView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (field);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

    auto plot = bounds.reduced (14.0f, 12.0f);
    plot.removeFromTop (16.0f);
    plot.removeFromLeft (26.0f);
    plot.removeFromBottom (18.0f);
    if (plot.getWidth() < 50.0f || plot.getHeight() < 40.0f)
        return;

    constexpr int N = afg::kNumBands;
    std::array<float, N> mine {}, lo {}, hi {};
    const bool haveMine = snap.valid;
    const bool haveTarget = target.valid;

    if (haveTarget)
        for (size_t b = 0; b < N; ++b) { lo[b] = target.bandMean[b] - target.tol[b]; hi[b] = target.bandMean[b] + target.tol[b]; }
    if (haveMine)
    {
        if (haveTarget)
            for (size_t b = 0; b < N; ++b) mine[b] = target.bandMean[b] + report.diff[b];
        else
            mine = afg::normalisedBands (snap.bandDb);
    }

    float vmin = 1.0e9f, vmax = -1.0e9f;
    for (size_t b = 1; b < N; ++b)
    {
        if (haveTarget) { vmin = std::min (vmin, lo[b]); vmax = std::max (vmax, hi[b]); }
        if (haveMine)   { vmin = std::min (vmin, mine[b]); vmax = std::max (vmax, mine[b]); }
    }
    if (vmin > vmax) { vmin = -40.0f; vmax = 10.0f; }
    vmin = std::floor ((vmin - 3.0f) / 5.0f) * 5.0f;
    vmax = std::ceil ((vmax + 3.0f) / 5.0f) * 5.0f;
    if (vmax - vmin < 30.0f) vmax = vmin + 30.0f;

    auto X = [&] (float b) { return plot.getX() + plot.getWidth() * (b + 0.5f) / (float) N; };
    auto Y = [&] (float v) { return plot.getBottom() - (v - vmin) / (vmax - vmin) * plot.getHeight(); };

    // Raster
    g.setFont (font (10.5f));
    for (float v = vmin; v <= vmax + 0.01f; v += 5.0f)
    {
        g.setColour (juce::Colour (0xff23262b));
        g.drawHorizontalLine ((int) Y (v), plot.getX(), plot.getRight());
        if (std::fmod (std::fabs (v), 10.0f) < 0.01f)
        {
            g.setColour (dim);
            g.drawText (juce::String ((int) v), (int) bounds.getX() + 4, (int) Y (v) - 7, 28, 14, juce::Justification::centredRight);
        }
    }
    const std::pair<float, const char*> marks[] = { { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" },
                                                    { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" } };
    for (auto& m : marks)
    {
        const float x = X (16.0f + 10.0f * std::log10 (m.first / 1000.0f));
        g.setColour (juce::Colour (0xff23262b));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (dim);
        g.drawText (m.second, (int) x - 20, (int) plot.getBottom() + 3, 40, 14, juce::Justification::centred);
    }

    // Legende
    g.setFont (font (11.5f));
    g.setColour (teal.withAlpha (0.45f));
    g.fillRoundedRectangle (bounds.getX() + 36.0f, bounds.getY() + 14.0f, 16.0f, 8.0f, 2.0f);
    g.setColour (dim);
    g.drawText ("Zielbereich", (int) bounds.getX() + 58, (int) bounds.getY() + 9, 90, 18, juce::Justification::centredLeft);
    g.setColour (accent);
    g.fillRect (bounds.getX() + 150.0f, bounds.getY() + 17.0f, 16.0f, 2.5f);
    g.setColour (dim);
    g.drawText ("Dein Mix", (int) bounds.getX() + 172, (int) bounds.getY() + 9, 90, 18, juce::Justification::centredLeft);

    // Bereiche mit Handlungsbedarf
    if (haveMine && haveTarget && report.enoughData)
    {
        for (auto& a : report.advice)
        {
            if (a.bandLo < 0 || a.isGood)
                continue;
            const float x0 = X ((float) a.bandLo - 0.5f), x1 = X ((float) a.bandHi + 0.5f);
            g.setColour (accent.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (x0, plot.getY(), x1 - x0, plot.getHeight()));
            float m = 0.0f;
            for (int b = a.bandLo; b <= a.bandHi; ++b) m += report.diff[(size_t) b];
            m /= (float) (a.bandHi - a.bandLo + 1);
            g.setColour (accent);
            g.setFont (font (11.5f, true));
            g.drawText ((m > 0 ? "+" : "") + db (m) + " dB", (int) ((x0 + x1) / 2) - 40, (int) plot.getY() + 2, 80, 14, juce::Justification::centred);
        }
    }

    // Zielband
    if (haveTarget)
    {
        juce::Path band;
        band.startNewSubPath (X (0), Y (hi[0]));
        for (int b = 1; b < N; ++b) band.lineTo (X ((float) b), Y (hi[(size_t) b]));
        for (int b = N - 1; b >= 0; --b) band.lineTo (X ((float) b), Y (lo[(size_t) b]));
        band.closeSubPath();
        g.setColour (teal.withAlpha (0.22f));
        g.fillPath (band);
        g.setColour (teal.withAlpha (0.55f));
        g.strokePath (band, juce::PathStrokeType (1.0f));
    }

    // Eigener Mix
    if (haveMine)
    {
        juce::Path p;
        p.startNewSubPath (X (0), Y (mine[0]));
        for (int b = 1; b < N; ++b) p.lineTo (X ((float) b), Y (mine[(size_t) b]));
        g.setColour (accent);
        g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setColour (dim);
        g.setFont (font (14.0f));
        g.drawFittedText ("Spiele deinen Song in FL Studio ab. Dann erscheint hier dein Frequenzbild.",
                          plot.toNearestInt().reduced (30), juce::Justification::centred, 3);
    }
}

//==============================================================================
void PositionBar::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (field);
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (line);
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);

    auto ref = proc.getReference();
    if (ref == nullptr || ref->audio.getNumSamples() == 0)
    {
        g.setColour (dim);
        g.setFont (font (12.0f));
        g.drawText ("Noch keine Referenz geladen", getLocalBounds(), juce::Justification::centred);
        return;
    }

    const double len = ref->lengthSeconds();
    const int w = getWidth();
    const float mid = b.getCentreY();
    const float half = b.getHeight() * 0.40f;
    float peak = 0.05f;
    for (float v : ref->overview) peak = std::max (peak, std::fabs (v));
    const int columns = (int) ref->overview.size() / 2;

    g.setColour (teal.withAlpha (0.8f));
    for (int x = 2; x < w - 2; ++x)
    {
        const int c = juce::jlimit (0, columns - 1, (int) ((juce::int64) x * columns / w));
        const float lo = ref->overview[(size_t) c * 2] / peak, hi = ref->overview[(size_t) c * 2 + 1] / peak;
        g.drawVerticalLine (x, mid - hi * half - 0.5f, mid - lo * half + 0.5f);
    }

    auto xOf = [&] (double sec) { return (float) (sec / len * w); };

    if (proc.refLoop.load() && proc.loopEndSec.load() > proc.loopStartSec.load())
    {
        g.setColour (accent.withAlpha (0.18f));
        g.fillRect (xOf (proc.loopStartSec.load()), b.getY(), xOf (proc.loopEndSec.load()) - xOf (proc.loopStartSec.load()), b.getHeight());
    }
    g.setFont (font (10.5f, true));
    for (size_t i = 0; i < proc.markers.size(); ++i)
    {
        if (proc.markers[i] < 0.0)
            continue;
        const float x = xOf (proc.markers[i]);
        g.setColour (accent);
        g.drawVerticalLine ((int) x, b.getY(), b.getBottom());
        g.drawText (juce::String ((int) i + 1), (int) x + 2, (int) b.getY() + 1, 12, 12, juce::Justification::topLeft);
    }
    const float px = xOf (proc.refPosSec.load());
    g.setColour (juce::Colours::white);
    g.drawVerticalLine ((int) px, b.getY(), b.getBottom());

    g.setColour (text.withAlpha (0.85f));
    g.setFont (font (11.0f));
    g.drawText (timeText (proc.refPosSec.load()) + " / " + timeText (len), getLocalBounds().reduced (6, 2),
                juce::Justification::bottomRight);
}

void PositionBar::seekTo (const juce::MouseEvent& e)
{
    auto ref = proc.getReference();
    if (ref == nullptr || getWidth() <= 0)
        return;
    const double frac = juce::jlimit (0.0, 1.0, (double) e.x / (double) getWidth());
    proc.seekReference (frac * ref->lengthSeconds());
}

//==============================================================================
AdviceCard::AdviceCard (const afg::Advice& a) : advice (a)
{
    const bool buttons = ! a.isGood && a.id.rfind ("info:", 0) != 0;
    if (buttons)
    {
        addAndMakeVisible (doneButton);
        addAndMakeVisible (rejectButton);
        doneButton.setColour (juce::TextButton::buttonColourId, accent);
        doneButton.setColour (juce::TextButton::textColourOffId, bg);
        doneButton.onClick = [this] { if (onDone) onDone(); };
        rejectButton.onClick = [this] { if (onReject) onReject(); };
    }
}

void AdviceCard::buildLayout (float width)
{
    juce::AttributedString s;
    s.setWordWrap (juce::AttributedString::byWord);
    s.setLineSpacing (2.0f);
    s.append (utf8 (advice.action) + "\n", font (15.5f, true), text);
    s.append (utf8 (advice.why), font (12.5f), textSoft);
    layout.createLayout (s, width);
}

int AdviceCard::heightFor (int width)
{
    buildLayout ((float) width - 28.0f);
    const bool buttons = ! advice.isGood && advice.id.rfind ("info:", 0) != 0;
    return 12 + 18 + (int) std::ceil (layout.getHeight()) + 10 + (buttons ? 34 : 0) + 8;
}

void AdviceCard::resized()
{
    buildLayout ((float) getWidth() - 28.0f);
    auto r = getLocalBounds().reduced (12, 0).removeFromBottom (42).withTrimmedBottom (8);
    doneButton.setBounds (r.removeFromLeft (r.getWidth() / 2 - 4));
    r.removeFromLeft (8);
    rejectButton.setBounds (r);
}

void AdviceCard::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff1f2226));
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (advice.isGood ? good.withAlpha (0.5f) : line);
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);

    g.setColour (advice.isGood ? good : accent);
    g.fillEllipse (14.0f, 16.0f, 7.0f, 7.0f);
    g.setColour (dim);
    g.setFont (font (11.5f));
    auto head = utf8 (advice.tool);
    if (advice.track.size() > 0 && ! advice.isGood)
        head += juce::String::fromUTF8 ("  ·  ") + utf8 (advice.track);
    g.drawText (head, 28, 8, getWidth() - 40, 22, juce::Justification::centredLeft);

    layout.draw (g, juce::Rectangle<float> (14.0f, 32.0f, (float) getWidth() - 28.0f, layout.getHeight() + 4.0f));
}

//==============================================================================
AdviceList::AdviceList()
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
}

void AdviceList::setAdvice (const std::vector<afg::Advice>& list)
{
    juce::String sig;
    for (auto& a : list)
        sig << utf8 (a.id) << "|" << utf8 (a.action) << "|" << utf8 (a.why) << "\n";
    if (sig == signature)
        return;
    signature = sig;

    cards.clear();
    for (auto& a : list)
    {
        auto* card = cards.add (new AdviceCard (a));
        content.addAndMakeVisible (card);
        card->onDone = [this, a] { if (onDone) onDone (a); };
        card->onReject = [this, a] { if (onReject) onReject (a); };
    }
    layoutCards();
}

void AdviceList::resized()
{
    viewport.setBounds (getLocalBounds());
    layoutCards();
}

void AdviceList::layoutCards()
{
    const int w = std::max (50, viewport.getWidth() - viewport.getScrollBarThickness() - 2);
    int y = 0;
    for (auto* c : cards)
    {
        const int h = c->heightFor (w);
        c->setBounds (0, y, w, h);
        y += h + 10;
    }
    content.setSize (w, std::max (y, viewport.getHeight()));
}

//==============================================================================
void AbbassyEditor::ProfileListModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (selected)
    {
        g.setColour (accent.withAlpha (0.22f));
        g.fillRect (0, 0, w, h);
    }
    g.setColour (text);
    g.setFont (font (14.0f));
    g.drawText (editor.profileRowText (row), 10, 0, w - 16, h, juce::Justification::centredLeft, true);
}

void AbbassyEditor::SongListModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (selected)
    {
        g.setColour (accent.withAlpha (0.22f));
        g.fillRect (0, 0, w, h);
    }
    g.setColour (text);
    g.setFont (font (13.5f));
    g.drawText (editor.songRowText (row), 10, 0, w - 16, h, juce::Justification::centredLeft, true);
}

//==============================================================================
AbbassyEditor::AbbassyEditor (AbbassyProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p), positionBar (p)
{
    setLookAndFeel (&look);
    setResizable (true, true);
    setResizeLimits (1040, 640, 1800, 1100);

    // --- Reiter -------------------------------------------------------------------------------
    const char* tabNames[4] = { "Mix", "Master", "Profile", "Kan\u00e4le" };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = tabButtons[i];
        b.setButtonText (juce::String::fromUTF8 (tabNames[i]));
        b.setClickingTogglesState (true);
        b.setRadioGroupId (101);
        b.onClick = [this, i] { setTab (i); };
        addAndMakeVisible (b);
    }
    tabButtons[juce::jlimit (0, 3, proc.activeTab)].setToggleState (true, juce::dontSendNotification);

    addAndMakeVisible (profileBox);
    addAndMakeVisible (targetBox);
    profileBox.onChange = [this]
    {
        const int idx = profileBox.getSelectedId() - 1;
        if (juce::isPositiveAndBelow (idx, proc.profiles.size()))
        {
            proc.selectedProfile = juce::String (proc.profiles.get (idx).name);
            proc.selectedTargetSong = -1;
            profileChanged();
        }
    };
    targetBox.onChange = [this] { proc.selectedTargetSong = targetBox.getSelectedId() - 2; };

    // --- Mitte --------------------------------------------------------------------------------
    addAndMakeVisible (spectrum);
    addChildComponent (channelView);
    addAndMakeVisible (resetButton);
    resetButton.onClick = [this] { proc.resetAnalysis(); dismissed.clear(); };
    addAndMakeVisible (autoResetButton);
    autoResetButton.setToggleState (proc.autoReset.load(), juce::dontSendNotification);
    autoResetButton.onClick = [this] { proc.autoReset = autoResetButton.getToggleState(); };

    // --- Rechts -------------------------------------------------------------------------------
    addAndMakeVisible (adviceList);
    adviceList.onDone = [this] (const afg::Advice& a) { dismissed.insert (a.id); };
    adviceList.onReject = [this] (const afg::Advice& a) { learnReject (a); };
    addAndMakeVisible (addMixButton);
    addMixButton.onClick = [this] { addCurrentMix(); };

    // --- Referenz-Player ----------------------------------------------------------------------
    addAndMakeVisible (loadRefButton);
    loadRefButton.onClick = [this] { chooseReference(); };
    addAndMakeVisible (positionBar);
    for (auto* b : { &abA, &abB })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (102);
        addAndMakeVisible (b);
    }
    abA.setToggleState (true, juce::dontSendNotification);
    abA.onClick = [this] { proc.abIsB = false; };
    abB.onClick = [this]
    {
        if (proc.getReference() == nullptr)
        {
            abA.setToggleState (true, juce::dontSendNotification);
            showToast (juce::String::fromUTF8 ("Lade zuerst eine Referenz."));
            return;
        }
        proc.abIsB = true;
    };
    addAndMakeVisible (playButton);
    playButton.onClick = [this]
    {
        if (proc.getReference() == nullptr) { showToast (juce::String::fromUTF8 ("Lade zuerst eine Referenz.")); return; }
        proc.refPlaying = ! proc.refPlaying.load();
    };
    addAndMakeVisible (loopButton);
    loopButton.setToggleState (proc.refLoop.load(), juce::dontSendNotification);
    loopButton.onClick = [this] { proc.refLoop = loopButton.getToggleState(); updateLoop(); };
    for (int i = 0; i < 4; ++i)
    {
        markerSet[i].setButtonText ("Setze " + juce::String (i + 1));
        markerJump[i].setButtonText ("Zu " + juce::String (i + 1));
        markerSet[i].onClick = [this, i] { setMarker (i); };
        markerJump[i].onClick = [this, i] { jumpMarker (i); };
        addAndMakeVisible (markerSet[i]);
        addAndMakeVisible (markerJump[i]);
    }
    addAndMakeVisible (matchButton);
    matchButton.setToggleState (proc.matchLoudness.load(), juce::dontSendNotification);
    matchButton.onClick = [this] { proc.matchLoudness = matchButton.getToggleState(); };
    addAndMakeVisible (trimSlider);
    trimSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    trimSlider.setRange (-12.0, 12.0, 0.5);
    trimSlider.setTextValueSuffix (" dB");
    trimSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    trimSlider.setDoubleClickReturnValue (true, 0.0);
    trimSlider.setValue (proc.refTrimDb.load(), juce::dontSendNotification);
    trimSlider.onValueChange = [this] { proc.refTrimDb = (float) trimSlider.getValue(); };

    // --- Profil-Reiter ------------------------------------------------------------------------
    addAndMakeVisible (profileList);
    profileList.setModel (&profileModel);
    profileList.setRowHeight (30);
    addAndMakeVisible (songList);
    songList.setModel (&songModel);
    songList.setRowHeight (30);
    for (auto* b : { &newProfileButton, &deleteProfileButton, &importProfileButton, &exportProfileButton,
                     &infoProfileButton, &mergeProfileButton, &addSongsButton, &removeSongButton, &listenSongButton, &addMixButton2, &resetLearnedButton })
        addAndMakeVisible (b);

    newProfileButton.onClick = [this]
    {
        askForText ("Neues Profil", juce::String::fromUTF8 ("Wie soll das Profil oder der Stil heißen? (z. B. Mahali, Ballade, The Weeknd)"), "", "Anlegen",
                    [this] (juce::String name)
                    {
                        const int idx = proc.profiles.create (name);
                        proc.profiles.save (idx);
                        proc.selectedProfile = juce::String (proc.profiles.get (idx).name);
                        proc.selectedTargetSong = -1;
                        profileChanged();
                    });
    };
    deleteProfileButton.onClick = [this]
    {
        const int idx = currentProfileIndex();
        if (idx < 0) return;
        const auto name = juce::String (proc.profiles.get (idx).name);
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle (juce::String::fromUTF8 ("Profil löschen"))
                                          .withMessage ("Soll das Profil \"" + name + juce::String::fromUTF8 ("\" mit allen gemessenen Songs gelöscht werden?"))
                                          .withButton (juce::String::fromUTF8 ("Löschen"))
                                          .withButton ("Abbrechen"),
                                      [this, name] (int result)
                                      {
                                          if (result != 1) return;
                                          const int i = proc.profiles.indexOfName (name);
                                          if (i < 0) return;
                                          proc.profiles.remove (i);
                                          proc.selectedProfile = proc.profiles.size() > 0 ? juce::String (proc.profiles.get (0).name) : juce::String();
                                          proc.selectedTargetSong = -1;
                                          profileChanged();
                                      });
    };
    infoProfileButton.setButtonText (juce::String::fromUTF8 ("Info bearbeiten"));
    mergeProfileButton.setButtonText (juce::String::fromUTF8 ("Zusammenführen"));
    infoProfileButton.onClick = [this] { editProfileInfo(); };
    mergeProfileButton.onClick = [this] { mergeWithOther(); };
    importProfileButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Profil importieren", juce::File(), "*.afgprofile");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (! f.existsAsFile()) return;
                                  const int idx = proc.profiles.importFrom (f);
                                  if (idx < 0) { showToast (juce::String::fromUTF8 ("Das ist keine gültige Profil-Datei.")); return; }
                                  proc.selectedProfile = juce::String (proc.profiles.get (idx).name);
                                  proc.selectedTargetSong = -1;
                                  profileChanged();
                                  const auto& ip = proc.profiles.get (idx);
                                  showToast (juce::String::fromUTF8 ("Profil importiert: ") + utf8 (ip.name)
                                             + (ip.author.empty() ? juce::String() : juce::String::fromUTF8 (" (von ") + utf8 (ip.author) + ")")
                                             + ", " + juce::String ((int) ip.songs.size()) + " Songs.");
                              });
    };
    exportProfileButton.onClick = [this]
    {
        const int idx = currentProfileIndex();
        if (idx < 0) return;
        const auto def = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                             .getChildFile (juce::File::createLegalFileName (juce::String (proc.profiles.get (idx).name)))
                             .withFileExtension ("afgprofile");
        chooser = std::make_unique<juce::FileChooser> ("Profil exportieren", def, "*.afgprofile");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, idx] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f == juce::File()) return;
                                  if (proc.profiles.exportTo (idx, f.withFileExtension ("afgprofile")))
                                      showToast (juce::String::fromUTF8 ("Profil exportiert. Die Datei enthält nur Messwerte, kein Audio."));
                              });
    };
    addSongsButton.onClick = [this]
    {
        if (currentProfileIndex() < 0) { showToast (juce::String::fromUTF8 ("Lege zuerst ein Profil an.")); return; }
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Referenzsongs auswählen"), juce::File(),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc) { addSongFiles (fc.getResults()); });
    };
    removeSongButton.onClick = [this]
    {
        const int pi = currentProfileIndex(), row = songList.getSelectedRow();
        if (pi < 0 || row < 0 || row >= (int) proc.profiles.get (pi).songs.size()) return;
        auto& prof = proc.profiles.get (pi);
        prof.songs.erase (prof.songs.begin() + row);
        prof.recompute();
        proc.profiles.save (pi);
        proc.selectedTargetSong = -1;
        profileChanged();
    };
    listenSongButton.onClick = [this]
    {
        const int pi = currentProfileIndex(), row = songList.getSelectedRow();
        if (pi < 0 || row < 0 || row >= (int) proc.profiles.get (pi).songs.size()) return;
        const juce::File f (utf8 (proc.profiles.get (pi).songs[(size_t) row].path));
        if (! f.existsAsFile()) { showToast (juce::String::fromUTF8 ("Die Originaldatei wurde nicht gefunden (verschoben oder gelöscht).")); return; }
        proc.loadReferenceAsync (f);
        showToast (juce::String::fromUTF8 ("Wird als B-Referenz geladen ..."));
    };
    addMixButton2.onClick = [this] { addCurrentMix(); };
    resetLearnedButton.onClick = [this]
    {
        const int pi = currentProfileIndex();
        if (pi < 0) return;
        proc.profiles.get (pi).userTolBoost = afg::makeBandArray (0.0f);
        proc.profiles.save (pi);
        showToast (juce::String::fromUTF8 ("Gelerntes zurückgesetzt."));
    };

    deleteProfileButton.setButtonText (juce::String::fromUTF8 ("Löschen"));
    addSongsButton.setButtonText (juce::String::fromUTF8 ("Songs hinzufügen..."));
    matchButton.setButtonText (juce::String::fromUTF8 ("Lautstärke angleichen"));
    resetLearnedButton.setButtonText (juce::String::fromUTF8 ("Gelerntes zurücksetzen"));

    rebuildProfileBox();
    updateTabVisibility();
    setSize (1120, 720);
    startTimerHz (10);
    refresh();
}

AbbassyEditor::~AbbassyEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
juce::String AbbassyEditor::profileRowText (int row) const
{
    if (! juce::isPositiveAndBelow (row, proc.profiles.size()))
        return {};
    const auto& p = proc.profiles.get (row);
    return utf8 (p.name) + "   (" + juce::String ((int) p.songs.size()) + (p.songs.size() == 1 ? " Song)" : " Songs)");
}

int AbbassyEditor::numSongs() const
{
    const int pi = currentProfileIndex();
    return pi < 0 ? 0 : (int) proc.profiles.get (pi).songs.size();
}

juce::String AbbassyEditor::songRowText (int row) const
{
    const int pi = currentProfileIndex();
    if (pi < 0 || ! juce::isPositiveAndBelow (row, (int) proc.profiles.get (pi).songs.size()))
        return {};
    const auto& s = proc.profiles.get (pi).songs[(size_t) row];
    const auto& prof = proc.profiles.get (pi);
    const juce::String origin = (! s.from.empty() && s.from != prof.author) ? juce::String::fromUTF8 ("  (von ") + utf8 (s.from) + ")" : juce::String();
    return utf8 (s.name) + origin + "     " + db (s.snap.lufs) + juce::String::fromUTF8 (" LUFS  ·  PLR ") + db (s.snap.plr()) + juce::String::fromUTF8 (" dB  ·  Breite ")
           + juce::String ((int) std::lround (s.snap.widthPct)) + " %";
}

void AbbassyEditor::profileRowSelected (int row)
{
    if (! juce::isPositiveAndBelow (row, proc.profiles.size()))
        return;
    const auto name = juce::String (proc.profiles.get (row).name);
    if (name == proc.selectedProfile)
        return;
    proc.selectedProfile = name;
    proc.selectedTargetSong = -1;
    profileChanged();
}

void AbbassyEditor::songRowSelected (int) { repaint(); }

void AbbassyEditor::profileChanged()
{
    rebuildProfileBox();
    profileList.updateContent();
    songList.updateContent();
    const int idx = currentProfileIndex();
    if (idx >= 0)
        profileList.selectRow (idx, false, true);
    repaint();
}

void AbbassyEditor::rebuildProfileBox()
{
    profileBox.clear (juce::dontSendNotification);
    for (int i = 0; i < proc.profiles.size(); ++i)
        profileBox.addItem (utf8 (proc.profiles.get (i).name), i + 1);
    const int idx = currentProfileIndex();
    if (idx >= 0)
        profileBox.setSelectedId (idx + 1, juce::dontSendNotification);
    else if (proc.profiles.size() > 0)
        profileBox.setSelectedId (1, juce::dontSendNotification);
    rebuildTargetBox();
}

void AbbassyEditor::rebuildTargetBox()
{
    targetBox.clear (juce::dontSendNotification);
    targetBox.addItem (juce::String::fromUTF8 ("Ganzes Profil (Durchschnitt)"), 1);
    const int pi = currentProfileIndex();
    if (pi >= 0)
    {
        const auto& songs = proc.profiles.get (pi).songs;
        for (size_t i = 0; i < songs.size(); ++i)
            targetBox.addItem (utf8 (songs[i].name), (int) i + 2);
        if (proc.selectedTargetSong >= (int) songs.size())
            proc.selectedTargetSong = -1;
    }
    targetBox.setSelectedId (proc.selectedTargetSong + 2, juce::dontSendNotification);
}

//==============================================================================
void AbbassyEditor::setTab (int tab)
{
    proc.activeTab = tab;
    updateTabVisibility();
    refresh();
    resized();
    repaint();
}

void AbbassyEditor::updateTabVisibility()
{
    const bool profile = proc.activeTab == ProfileTab;
    const bool channelsTab = proc.activeTab == ChannelTab;
    spectrum.setVisible (! profile && ! channelsTab);
    channelView.setVisible (channelsTab);
    for (auto* c : std::initializer_list<juce::Component*> { &resetButton, &autoResetButton, &adviceList, &addMixButton,
                                                              &loadRefButton, &positionBar, &abA, &abB, &playButton, &loopButton,
                                                              &matchButton, &trimSlider })
        c->setVisible (! profile);
    for (int i = 0; i < 4; ++i)
    {
        markerSet[i].setVisible (! profile);
        markerJump[i].setVisible (! profile);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &profileList, &songList, &newProfileButton, &deleteProfileButton,
                                                              &importProfileButton, &exportProfileButton, &infoProfileButton,
                                                              &mergeProfileButton, &addSongsButton,
                                                              &removeSongButton, &listenSongButton, &addMixButton2, &resetLearnedButton })
        c->setVisible (profile);
    if (profile)
        profileChanged();
}

void AbbassyEditor::showToast (const juce::String& message)
{
    toast = message;
    toastUntil = juce::Time::getMillisecondCounterHiRes() + 4500.0;
    repaint();
}

void AbbassyEditor::editProfileInfo()
{
    const int idx = currentProfileIndex();
    if (idx < 0) { showToast (juce::String::fromUTF8 ("Wähle zuerst ein Profil.")); return; }
    const auto name = juce::String (proc.profiles.get (idx).name);
    auto* w = new juce::AlertWindow (juce::String::fromUTF8 ("Profil-Info"),
                                     juce::String::fromUTF8 ("Diese Angaben werden beim Teilen mit dem Profil weitergegeben."),
                                     juce::MessageBoxIconType::QuestionIcon, this);
    w->addTextEditor ("author", utf8 (proc.profiles.get (idx).author), juce::String::fromUTF8 ("Dein Name:"));
    w->addTextEditor ("desc", utf8 (proc.profiles.get (idx).description), juce::String::fromUTF8 ("Beschreibung (Stil, Instrumente, Besonderheiten):"));
    w->addButton ("Speichern", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, name] (int result)
                        {
                            if (result != 1) return;
                            const int i = proc.profiles.indexOfName (name);
                            if (i < 0) return;
                            proc.profiles.get (i).author = w->getTextEditorContents ("author").trim().toStdString();
                            proc.profiles.get (i).description = w->getTextEditorContents ("desc").trim().toStdString();
                            proc.profiles.save (i);
                            repaint();
                        }),
                        true);
}

void AbbassyEditor::mergeWithOther()
{
    const int idx = currentProfileIndex();
    if (idx < 0 || proc.profiles.size() < 2)
    {
        showToast (juce::String::fromUTF8 ("Zum Zusammenführen braucht es mindestens zwei Profile."));
        return;
    }
    const auto baseName = juce::String (proc.profiles.get (idx).name);
    juce::PopupMenu menu;
    menu.addSectionHeader (juce::String::fromUTF8 ("\"") + baseName + juce::String::fromUTF8 ("\" zusammenführen mit ..."));
    for (int i = 0; i < proc.profiles.size(); ++i)
        if (i != idx)
            menu.addItem (i + 1, utf8 (proc.profiles.get (i).name) + "  (" + juce::String ((int) proc.profiles.get (i).songs.size()) + " Songs)");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mergeProfileButton),
                        [this, baseName] (int result)
                        {
                            if (result <= 0) return;
                            const int a = proc.profiles.indexOfName (baseName);
                            const int m = proc.profiles.mergeProfiles (a, result - 1);
                            if (m < 0) return;
                            proc.selectedProfile = juce::String (proc.profiles.get (m).name);
                            proc.selectedTargetSong = -1;
                            profileChanged();
                            showToast (juce::String::fromUTF8 ("Neues Profil: ") + utf8 (proc.profiles.get (m).name)
                                       + ", " + juce::String ((int) proc.profiles.get (m).songs.size()) + " Songs. Die Originale bleiben unverändert.");
                        });
}

void AbbassyEditor::askForText (const juce::String& title, const juce::String& message, const juce::String& initial,
                                const juce::String& okText, std::function<void (juce::String)> onOk)
{
    auto* w = new juce::AlertWindow (juce::String::fromUTF8 (title.toRawUTF8()), juce::String::fromUTF8 (message.toRawUTF8()),
                                     juce::MessageBoxIconType::QuestionIcon, this);
    w->addTextEditor ("text", initial, juce::String::fromUTF8 ("Name:"));
    w->addButton (okText, 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, onOk] (int result)
                        {
                            if (result == 1)
                            {
                                const auto name = w->getTextEditorContents ("text").trim();
                                if (name.isNotEmpty())
                                    onOk (name);
                            }
                        }),
                        true);
}

void AbbassyEditor::chooseReference()
{
    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Referenzsong auswählen"), juce::File(),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                                  proc.loadReferenceAsync (f);
                          });
}

void AbbassyEditor::setMarker (int i)
{
    if (proc.getReference() == nullptr) { showToast (juce::String::fromUTF8 ("Lade zuerst eine Referenz.")); return; }
    proc.markers[(size_t) i] = proc.refPosSec.load();
    updateLoop();
}

void AbbassyEditor::jumpMarker (int i)
{
    if (proc.markers[(size_t) i] < 0.0)
    {
        showToast (juce::String::fromUTF8 ("Marker ") + juce::String (i + 1) + juce::String::fromUTF8 (" ist noch nicht gesetzt."));
        return;
    }
    proc.seekReference (proc.markers[(size_t) i]);
}

void AbbassyEditor::updateLoop()
{
    auto ref = proc.getReference();
    if (ref == nullptr)
        return;
    const double a = proc.markers[0], b = proc.markers[1];
    if (a >= 0.0 && b >= 0.0 && std::fabs (a - b) > 0.2)
    {
        proc.loopStartSec = std::min (a, b);
        proc.loopEndSec = std::max (a, b);
    }
    else
    {
        proc.loopStartSec = 0.0;
        proc.loopEndSec = ref->lengthSeconds();
    }
}

void AbbassyEditor::addSongFiles (const juce::Array<juce::File>& files)
{
    const int pi = currentProfileIndex();
    if (pi < 0 || files.isEmpty())
        return;
    const auto profileName = juce::String (proc.profiles.get (pi).name);

    auto* p = &proc;
    auto alive = proc.aliveFlag();
    juce::Component::SafePointer<AbbassyEditor> safe (this);
    const int total = files.size();
    proc.jobsRunning += 1;
    proc.jobProgress = 0.0f;

    proc.jobs().addJob ([p, alive, safe, files, profileName, total]
    {
        for (int i = 0; i < total; ++i)
        {
            if (p->cancelJobs.load())
                break;
            afg::Snapshot measured;
            juce::String err;
            const auto file = files[i];
            const bool ok = ReferenceLoader::measure (file, p->formatManager, measured, p->cancelJobs,
                                                      [p, i, total] (float pr) { p->jobProgress = ((float) i + pr) / (float) total; }, &err);
            juce::MessageManager::callAsync ([p, alive, safe, file, measured, ok, err, i, total, profileName]
            {
                if (! alive->load())
                    return;
                const int idx = p->profiles.indexOfName (profileName);
                if (ok && idx >= 0)
                {
                    afg::SongEntry e;
                    e.name = file.getFileNameWithoutExtension().toStdString();
                    e.path = file.getFullPathName().toStdString();
                    e.snap = measured;
                    auto& prof = p->profiles.get (idx);
                    prof.songs.push_back (e);
                    prof.recompute();
                    p->profiles.save (idx);
                    p->jobStatus = juce::String::fromUTF8 ("Fertig: ") + file.getFileNameWithoutExtension();
                }
                else if (! ok)
                    p->jobStatus = err;
                if (i == total - 1)
                {
                    p->jobsRunning -= 1;
                    p->jobProgress = 1.0f;
                }
                if (safe != nullptr)
                    safe->profileChanged();
            });
        }
    });
}

void AbbassyEditor::addCurrentMix()
{
    const int pi = currentProfileIndex();
    if (pi < 0) { showToast (juce::String::fromUTF8 ("Lege zuerst im Reiter \"Profil & Referenzen\" ein Profil an.")); return; }
    if (! snap.valid || snap.durationSec < afg::kMinAnalysedSeconds)
    {
        showToast (juce::String::fromUTF8 ("Spiele den Song zuerst mindestens 12 Sekunden ab, damit er gemessen werden kann."));
        return;
    }
    const auto copy = snap;
    const auto profileName = juce::String (proc.profiles.get (pi).name);
    askForText ("Song ins Profil aufnehmen", juce::String::fromUTF8 ("Wie heißt dieser Song? Er wird Teil des Profils \"") + profileName + "\".",
                "Mein Song", "Aufnehmen",
                [this, copy, profileName] (juce::String name)
                {
                    const int idx = proc.profiles.indexOfName (profileName);
                    if (idx < 0) return;
                    afg::SongEntry e;
                    e.name = name.toStdString();
                    e.snap = copy;
                    auto& prof = proc.profiles.get (idx);
                    prof.songs.push_back (e);
                    prof.recompute();
                    proc.profiles.save (idx);
                    profileChanged();
                    showToast (juce::String::fromUTF8 ("Aufgenommen. Das Profil kennt jetzt ") + juce::String ((int) prof.songs.size()) + " Songs.");
                });
}

void AbbassyEditor::learnReject (const afg::Advice& a)
{
    dismissed.insert (a.id);
    const int pi = currentProfileIndex();
    if (pi >= 0 && a.bandLo >= 0)
    {
        auto& prof = proc.profiles.get (pi);
        for (int b = a.bandLo; b <= a.bandHi; ++b)
            prof.userTolBoost[(size_t) b] = std::min (6.0f, prof.userTolBoost[(size_t) b] + 1.0f);
        proc.profiles.save (pi);
        showToast (juce::String::fromUTF8 ("Gemerkt: In diesem Frequenzbereich bist du ab jetzt toleranter."));
    }
    else
        showToast (juce::String::fromUTF8 ("Okay, dieser Hinweis wird ausgeblendet."));
}

//==============================================================================
void AbbassyEditor::timerCallback()
{
    refresh();
}

void AbbassyEditor::refresh()
{
    ++ticks;
    snap = proc.getSnapshot();
    target = proc.currentTarget();
    report = snap.valid ? afg::analyse (snap, target) : afg::Report {};
    channels = proc.getChannels();
    if (snap.valid)
        afg::attributeToChannels (report, snap, channels);
    channelView.setData (channels, snap, afg::Hub::get().available());

    if (snap.durationSec + 1.0 < lastDuration)
        dismissed.clear();
    lastDuration = snap.durationSec;

    // Hinweise für den aktiven Reiter
    std::vector<afg::Advice> list;
    const bool masterTab = proc.activeTab == MasterTab;
    if (! target.valid)
    {
        afg::Advice a;
        a.id = "info:profile"; a.tool = "Profil";
        a.action = "Noch kein Ziel gewählt";
        a.why = "Lege im Reiter \"Profil & Referenzen\" ein Profil an und füge Songs hinzu, die für dich perfekt klingen. Daraus entsteht dein Ziel.";
        list.push_back (a);
    }
    else if (! snap.valid)
    {
        afg::Advice a;
        a.id = "info:play"; a.tool = "Messung";
        a.action = "Spiele deinen Song ab";
        a.why = "Sobald Audio durch das Plugin läuft, erscheinen hier konkrete Schritte. Starte die Wiedergabe in FL Studio, am besten von Anfang an.";
        list.push_back (a);
    }
    else
    {
        for (auto& a : report.advice)
        {
            if (dismissed.count (a.id))
                continue;
            const bool isMaster = a.area == afg::Advice::Area::Master;
            if (a.id.rfind ("info:", 0) == 0 || isMaster == masterTab)
                list.push_back (a);
        }
    }
    adviceList.setAdvice (list);

    // Referenz-Player
    const bool hasRef = proc.getReference() != nullptr;
    abA.setToggleState (! proc.abIsB.load(), juce::dontSendNotification);
    abB.setToggleState (proc.abIsB.load(), juce::dontSendNotification);
    playButton.setButtonText (proc.refPlaying.load() ? "Pause" : "Abspielen");
    loopButton.setToggleState (proc.refLoop.load(), juce::dontSendNotification);
    abB.setEnabled (hasRef);
    playButton.setEnabled (hasRef);

    const auto err = proc.takeLoadError();
    if (err.isNotEmpty())
        showToast (err);
    if (ticks % 20 == 0)
        proc.clearRetired();

    if (proc.jobsRunning.load() == 0 && proc.jobStatus.isNotEmpty() && ticks % 50 == 0)
        proc.jobStatus.clear();

    spectrum.setData (target, report, snap);
    repaint();
}

//==============================================================================
juce::Colour AbbassyEditor::toleranceColour (float deviation, float goodTol, float okTol) const
{
    const float d = std::fabs (deviation);
    return d <= goodTol ? good : d <= okTol ? accent : bad;
}

void AbbassyEditor::drawPanelTitle (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    g.setColour (dim);
    g.setFont (font (11.5f, true));
    g.drawText (title, r, juce::Justification::centredLeft);
}

void AbbassyEditor::drawTile (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& value,
                              const juce::String& sub, juce::Colour colour)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    auto in = r.reduced (12, 6);
    g.setColour (dim);
    g.setFont (font (11.5f));
    g.drawText (title, in.removeFromTop (15), juce::Justification::centredLeft);
    g.setColour (text);
    g.setFont (font (21.0f, true));
    g.drawText (value, in.removeFromTop (27), juce::Justification::centredLeft);
    g.setColour (colour);
    g.setFont (font (11.5f));
    g.drawText (sub, in, juce::Justification::topLeft, true);
}

void AbbassyEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    // Kopfzeile
    g.setColour (panel);
    g.fillRect (headerArea);
    g.setColour (line);
    g.drawHorizontalLine (headerArea.getBottom() - 1, 0.0f, (float) getWidth());

    {
        static const juce::Image logo = juce::ImageCache::getFromMemory (BinaryData::ma_logo_png, BinaryData::ma_logo_pngSize);
        auto logoArea = juce::Rectangle<float> (14.0f, 10.0f, 44.0f, 44.0f);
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
    g.drawText ("ABBASSY ASSISTANT", 68, 12, 220, 28, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (font (11.0f));
    g.drawText ("Version " ABBASSY_VERSION, 68, 38, 160, 16, juce::Justification::centredLeft);

    g.setColour (dim);
    g.setFont (font (11.0f));
    g.drawText (juce::String::fromUTF8 ("Stil-Profil"), profileBox.getX(), 8, 120, 14, juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("Klingen wie"), targetBox.getX(), 8, 120, 14, juce::Justification::centredLeft);

    // Ähnlichkeit
    {
        auto r = juce::Rectangle<int> (getWidth() - 160, 6, 144, 52);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText (juce::String::fromUTF8 ("Nähe zu deinem Sound"), r.removeFromTop (14), juce::Justification::centredRight);
        const bool have = target.valid && snap.valid && report.enoughData;
        g.setColour (have ? (report.score >= 80 ? good : report.score >= 55 ? accent : bad) : dim);
        g.setFont (font (28.0f, true));
        g.drawText (have ? juce::String ((int) std::lround (report.score)) + " %" : juce::String::fromUTF8 ("–"), r,
                    juce::Justification::centredRight);
    }

    const bool profileTab = proc.activeTab == ProfileTab;

    // Seitenpanels
    g.setColour (panelDark);
    g.fillRect (leftArea);
    g.fillRect (rightArea);
    g.setColour (line);
    g.drawVerticalLine (leftArea.getRight(), (float) leftArea.getY(), (float) leftArea.getBottom());
    g.drawVerticalLine (rightArea.getX(), (float) rightArea.getY(), (float) rightArea.getBottom());

    if (! profileTab)
    {
        drawPanelTitle (g, leftArea.reduced (14, 0).removeFromTop (34), juce::String::fromUTF8 ("REFERENZ-PLAYER (A/B)"));
        drawPanelTitle (g, rightArea.reduced (14, 0).removeFromTop (34),
                        proc.activeTab == MasterTab ? juce::String::fromUTF8 ("MASTERING: NÄCHSTE SCHRITTE") : juce::String::fromUTF8 ("MIX: NÄCHSTE SCHRITTE"));
        const bool channelsTab = proc.activeTab == ChannelTab;
        drawPanelTitle (g, centerArea.reduced (14, 0).removeFromTop (34),
                        channelsTab ? juce::String::fromUTF8 ("KANÄLE (ABBASSY CONNECTOR)") : juce::String::fromUTF8 ("FREQUENZBILD"));

        // Referenzinfo
        auto ref = proc.getReference();
        auto info = leftArea.reduced (14, 0);
        info.setY (loadRefButton.getBottom() + 4);
        info.setHeight (34);
        g.setColour (ref != nullptr ? text : dim);
        g.setFont (font (12.5f, true));
        if (proc.isLoadingReference())
            g.drawText ("Lade ... " + juce::String ((int) (proc.loadProgress() * 100.0f)) + " %", info.removeFromTop (17), juce::Justification::centredLeft);
        else
            g.drawText (ref != nullptr ? ref->name : juce::String::fromUTF8 ("Keine Referenz"), info.removeFromTop (17), juce::Justification::centredLeft, true);
        g.setColour (dim);
        g.setFont (font (11.5f));
        if (ref != nullptr && ! proc.isLoadingReference())
            g.drawText (db (ref->snap.lufs) + juce::String::fromUTF8 (" LUFS  ·  Angleichung ") + (proc.matchGainDb.load() >= 0 ? "+" : "") + db (proc.matchGainDb.load()) + " dB",
                        info, juce::Justification::centredLeft);

        g.setColour (dim);
        g.setFont (font (11.5f));
        g.drawText ("Trim Referenz", matchButton.getX(), trimSlider.getY() - 18, 200, 16, juce::Justification::centredLeft);

        if (! channelsTab)
        {
            // Kennzahlen
            const auto tileArea = juce::Rectangle<int> (centerArea.getX() + 14, centerArea.getBottom() - 156, centerArea.getWidth() - 28, 146);
            const int gap = 10, tw = (tileArea.getWidth() - gap) / 2, th = (tileArea.getHeight() - gap) / 2;
            const bool ok = snap.valid && snap.durationSec >= 3.0;
            const bool t = target.valid;
            auto tile = [&] (int i) { return juce::Rectangle<int> (tileArea.getX() + (i % 2) * (tw + gap), tileArea.getY() + (i / 2) * (th + gap), tw, th); };

            drawTile (g, tile (0), "LAUTHEIT (INTEGRIERT)", ok ? db (snap.lufs) + " LUFS" : juce::String::fromUTF8 ("–"),
                      t ? "Ziel " + db (target.lufs) + juce::String::fromUTF8 (" LUFS  ·  Kurzzeit ") + db (snap.shortTermLufs) : "Kurzzeit " + db (snap.shortTermLufs),
                      ok && t ? toleranceColour (snap.lufs - target.lufs, 1.0f, 3.0f) : dim);
            drawTile (g, tile (1), "DYNAMIK (PLR)", ok ? db (snap.plr()) + " dB" : juce::String::fromUTF8 ("–"),
                      t ? "Ziel " + db (target.plr) + juce::String::fromUTF8 (" dB  ·  LRA ") + db (snap.lra) + " LU" : "LRA " + db (snap.lra) + " LU",
                      ok && t ? toleranceColour (snap.plr() - target.plr, 1.5f, 4.0f) : dim);
            drawTile (g, tile (2), "STEREOBREITE", ok ? juce::String ((int) std::lround (snap.widthPct)) + " %" : juce::String::fromUTF8 ("–"),
                      t ? "Ziel " + juce::String ((int) std::lround (target.widthPct)) + juce::String::fromUTF8 (" %  ·  Tiefbass ") + juce::String ((int) std::lround (snap.lowWidthPct)) + " %"
                        : "Tiefbass " + juce::String ((int) std::lround (snap.lowWidthPct)) + " %",
                      ok && t ? toleranceColour (snap.widthPct - target.widthPct, 12.0f, 25.0f) : dim);
            drawTile (g, tile (3), "SPITZENPEGEL (TRUE PEAK)", ok ? db (snap.truePeakDb) + " dBTP" : juce::String::fromUTF8 ("–"),
                      juce::String::fromUTF8 ("Empfohlen höchstens −1,0 dBTP"),
                      ok ? (snap.truePeakDb <= -1.0f ? good : snap.truePeakDb <= 0.0f ? accent : bad) : dim);

            g.setColour (dim);
            g.setFont (font (11.5f));
            g.drawText (ok ? juce::String::fromUTF8 ("Gemessen: ") + juce::String ((int) snap.durationSec) + " s"
                           : juce::String::fromUTF8 ("Noch keine Messung"),
                        resetButton.getX() - 210, resetButton.getY(), 200, resetButton.getHeight(), juce::Justification::centredRight);
        }
    }
    else
    {
        drawPanelTitle (g, leftArea.reduced (14, 0).removeFromTop (34), "PROFILE (STILE)");
        drawPanelTitle (g, centerArea.reduced (14, 0).removeFromTop (34), juce::String::fromUTF8 ("REFERENZSONGS IM PROFIL"));
        drawPanelTitle (g, rightArea.reduced (14, 0).removeFromTop (34), "ZUSAMMENFASSUNG");

        const int pi = currentProfileIndex();
        auto r = rightArea.reduced (16, 0);
        r.removeFromTop (44);
        if (pi < 0)
        {
            g.setColour (dim);
            g.setFont (font (13.0f));
            g.drawFittedText (juce::String::fromUTF8 ("Noch kein Profil. Lege mit \"Neu\" einen Stil an."), r.removeFromTop (60), juce::Justification::topLeft, 3);
        }
        else
        {
            const auto& p = proc.profiles.get (pi);
            g.setColour (text);
            g.setFont (font (18.0f, true));
            g.drawText (utf8 (p.name), r.removeFromTop (28), juce::Justification::centredLeft, true);
            g.setColour (dim);
            g.setFont (font (12.0f));
            g.drawText (p.author.empty() ? juce::String::fromUTF8 ("Autor: nicht angegeben") : juce::String::fromUTF8 ("Autor: ") + utf8 (p.author),
                        r.removeFromTop (20), juce::Justification::centredLeft, true);
            if (! p.description.empty())
                g.drawFittedText (utf8 (p.description), r.removeFromTop (44), juce::Justification::topLeft, 3);
            r.removeFromTop (6);
            g.setColour (textSoft);
            g.setFont (font (13.0f));
            auto line1 = [&] (const juce::String& s) { g.drawText (s, r.removeFromTop (22), juce::Justification::centredLeft, true); };
            line1 (juce::String ((int) p.songs.size()) + (p.songs.size() == 1 ? " Referenzsong" : " Referenzsongs"));
            if (! p.songs.empty())
            {
                line1 (juce::String::fromUTF8 ("Ø Lautheit: ") + db (p.lufsMean) + " LUFS");
                line1 (juce::String::fromUTF8 ("Ø Dynamik (PLR): ") + db (p.plrMean) + " dB");
                line1 (juce::String::fromUTF8 ("Ø Stereobreite: ") + juce::String ((int) std::lround (p.widthMean)) + " %");
                line1 (juce::String::fromUTF8 ("Ø Spitzenpegel: ") + db (p.tpMean) + " dBTP");
            }
            int learned = 0;
            for (float v : p.userTolBoost) if (v > 0.0f) ++learned;
            r.removeFromTop (8);
            g.setColour (dim);
            g.setFont (font (12.0f));
            g.drawFittedText (p.songs.size() < 3
                                  ? juce::String::fromUTF8 ("Tipp: Mit 3 bis 5 Songs wird das Profil deutlich zuverlässiger, weil Zufälle einzelner Songs herausgemittelt werden.")
                                  : juce::String::fromUTF8 ("Je mehr Songs, desto genauer kennt das Tool deinen Sound."),
                              r.removeFromTop (54), juce::Justification::topLeft, 4);
            line1 (juce::String::fromUTF8 ("Gelernt: ") + juce::String (learned) + " Frequenzbereiche angepasst");
        }

        // Fortschritt / Status
        if (proc.jobsRunning.load() > 0)
        {
            g.setColour (accent);
            g.setFont (font (12.0f, true));
            g.drawText (juce::String::fromUTF8 ("Analysiere ... ") + juce::String ((int) (proc.jobProgress.load() * 100.0f)) + " %",
                        rightArea.getX() + 16, resetLearnedButton.getY() - 30, rightArea.getWidth() - 32, 22, juce::Justification::centredLeft);
        }
        else if (proc.jobStatus.isNotEmpty())
        {
            g.setColour (dim);
            g.setFont (font (12.0f));
            g.drawFittedText (proc.jobStatus, rightArea.getX() + 16, resetLearnedButton.getY() - 40, rightArea.getWidth() - 32, 34,
                              juce::Justification::centredLeft, 2);
        }
    }

    // Hinweis-Einblendung
    if (toast.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() < toastUntil)
    {
        auto r = juce::Rectangle<int> (centerArea.getCentreX() - 260, getHeight() - 56, 520, 38);
        g.setColour (juce::Colour (0xee2a2d33));
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (accent);
        g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.0f);
        g.setColour (text);
        g.setFont (font (12.5f));
        g.drawFittedText (toast, r.reduced (12, 2), juce::Justification::centred, 2);
    }
}

void AbbassyEditor::resized()
{
    auto r = getLocalBounds();
    headerArea = r.removeFromTop (64);
    leftArea = r.removeFromLeft (262);
    rightArea = r.removeFromRight (336);
    centerArea = r;

    // Kopfzeile
    {
        int x = 250;
        const int widths[4] = { 60, 72, 74, 72 };
        for (int i = 0; i < 4; ++i)
        {
            tabButtons[i].setBounds (x, 16, widths[i], 32);
            x += widths[i] + 6;
        }
        const int right = getWidth() - 170;
        targetBox.setBounds (right - 160, 26, 160, 28);
        profileBox.setBounds (right - 160 - 12 - 130, 26, 130, 28);
    }

    // Referenz-Player links
    {
        auto a = leftArea.reduced (14, 0);
        a.removeFromTop (34);
        loadRefButton.setBounds (a.removeFromTop (30));
        a.removeFromTop (42);   // Name + Info (gemalt)
        positionBar.setBounds (a.removeFromTop (76));
        a.removeFromTop (10);
        auto ab = a.removeFromTop (40);
        abA.setBounds (ab.removeFromLeft (ab.getWidth() / 2 - 3));
        ab.removeFromLeft (6);
        abB.setBounds (ab);
        a.removeFromTop (10);
        playButton.setBounds (a.removeFromTop (32));
        a.removeFromTop (8);
        loopButton.setBounds (a.removeFromTop (24));
        a.removeFromTop (6);
        auto row = a.removeFromTop (28);
        const int bw = (row.getWidth() - 3 * 6) / 4;
        for (int i = 0; i < 4; ++i) { markerSet[i].setBounds (row.removeFromLeft (bw)); row.removeFromLeft (6); }
        a.removeFromTop (6);
        row = a.removeFromTop (28);
        for (int i = 0; i < 4; ++i) { markerJump[i].setBounds (row.removeFromLeft (bw)); row.removeFromLeft (6); }
        a.removeFromTop (12);
        matchButton.setBounds (a.removeFromTop (24));
        a.removeFromTop (22);   // Beschriftung "Trim Referenz"
        trimSlider.setBounds (a.removeFromTop (26));
        a.removeFromTop (14);
        autoResetButton.setBounds (a.removeFromTop (24));
    }

    // Mitte (Mix / Master)
    {
        auto c = centerArea.reduced (14, 0);
        auto top = c.removeFromTop (34);
        resetButton.setBounds (top.removeFromRight (110).reduced (0, 4));
        top.removeFromRight (8);
        channelView.setBounds (c);
        c.removeFromBottom (162);
        spectrum.setBounds (c);
    }

    // Rechts (Mix / Master)
    {
        auto c = rightArea.reduced (14, 0);
        c.removeFromTop (34);
        addMixButton.setBounds (c.removeFromBottom (36).withTrimmedTop (0));
        c.removeFromBottom (10);
        adviceList.setBounds (c);
    }

    // Profil-Reiter
    {
        auto l = leftArea.reduced (14, 0);
        l.removeFromTop (34);
        auto buttons = l.removeFromBottom (106);
        profileList.setBounds (l.withTrimmedBottom (8));
        auto b1 = buttons.removeFromTop (30);
        newProfileButton.setBounds (b1.removeFromLeft (b1.getWidth() / 2 - 3));
        b1.removeFromLeft (6);
        deleteProfileButton.setBounds (b1);
        buttons.removeFromTop (8);
        auto b2 = buttons.removeFromTop (30);
        importProfileButton.setBounds (b2.removeFromLeft (b2.getWidth() / 2 - 3));
        b2.removeFromLeft (6);
        exportProfileButton.setBounds (b2);
        buttons.removeFromTop (8);
        auto b3 = buttons.removeFromTop (30);
        infoProfileButton.setBounds (b3.removeFromLeft (b3.getWidth() / 2 - 3));
        b3.removeFromLeft (6);
        mergeProfileButton.setBounds (b3);

        auto c = centerArea.reduced (14, 0);
        c.removeFromTop (34);
        auto cb = c.removeFromBottom (74);
        songList.setBounds (c.withTrimmedBottom (8));
        auto r1 = cb.removeFromTop (32);
        addSongsButton.setBounds (r1.removeFromLeft (r1.getWidth() / 2 - 3));
        r1.removeFromLeft (6);
        addMixButton2.setBounds (r1);
        cb.removeFromTop (8);
        auto r2 = cb.removeFromTop (32);
        listenSongButton.setBounds (r2.removeFromLeft (r2.getWidth() / 2 - 3));
        r2.removeFromLeft (6);
        removeSongButton.setBounds (r2);

        auto rr = rightArea.reduced (16, 0);
        resetLearnedButton.setBounds (rr.removeFromBottom (44).withTrimmedBottom (10));
    }
    adviceList.resized();
}
