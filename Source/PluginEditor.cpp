#include "PluginEditor.h"
#include "BinaryData.h"
#include "Roles.h"

#include <cmath>
#include <set>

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
namespace
{
juce::String toolAction (const std::string& tool)
{
    if (tool == "Pegel") return juce::String::fromUTF8 ("Pegel anpassen");
    if (tool == "Sidechain") return juce::String::fromUTF8 ("Sidechain einsetzen");
    if (tool == "Hall / Delay") return juce::String::fromUTF8 ("Hall/Delay anpassen");
    if (tool.empty()) return juce::String::fromUTF8 ("Hinweis beachten");
    return utf8 (tool) + " anwenden";
}

bool gPulseAnimated = true;   // bei Stopp bleibt das Bild ruhig stehen

float pulsePhase()
{
    if (! gPulseAnimated)
        return 0.8f;
    return 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounterHiRes() * 0.0042f);   // etwa 0,67 Hz, sehr sanft
}
}

void ChannelContent::paint (juce::Graphics& g)
{
    const int rowH = kRowH;
    const int specW = std::max (120, getWidth() / 4);
    float loudest = -70.0f;
    for (auto& c : channels) loudest = std::max (loudest, c.lufs);
    const float pulse = pulsePhase();

    int y = 0;
    for (auto& c : channels)
    {
        auto row = juce::Rectangle<int> (0, y, getWidth(), rowH).reduced (0, 2);
        y += rowH;
        const int prob = c.slot >= 0 ? problem[(size_t) c.slot] : 0;

        g.setColour (juce::Colour (0xff1f2226));
        g.fillRoundedRectangle (row.toFloat(), 6.0f);
        if (prob > 0)
        {
            const float strength = 0.5f + 0.5f * (float) prob / 255.0f;
            g.setColour (bad.withAlpha ((0.10f + 0.20f * pulse) * strength));
            g.fillRoundedRectangle (row.toFloat(), 6.0f);
            g.setColour (bad.withAlpha ((0.35f + 0.45f * pulse) * strength));
            g.drawRoundedRectangle (row.toFloat().reduced (0.5f), 6.0f, 1.2f);
        }

        auto inner = row.reduced (10, 4);
        auto spec = inner.removeFromRight (specW).withTrimmedLeft (16);
        auto lev = inner.removeFromRight (110);

        g.setColour (c.level == 1 ? teal : accent);
        g.fillEllipse ((float) inner.getX(), (float) inner.getCentreY() - 4.0f, 8.0f, 8.0f);
        auto nameArea = inner.withTrimmedLeft (18);
        g.setColour (text);
        g.setFont (font (13.5f, true));
        auto top = nameArea.removeFromTop (nameArea.getHeight() / 2);
        if (prob > 0)
        {
            const auto tag = toolAction (problemTool[(size_t) c.slot]);
            g.setColour (bad.withAlpha (0.65f + 0.35f * pulse));
            g.setFont (font (11.5f, true));
            const int tw = std::min (150, (int) juce::GlyphArrangement::getStringWidth (font (11.5f, true), tag) + 4);
            g.drawText (tag, top.removeFromRight (tw), juce::Justification::bottomRight, true);
            g.setColour (text);
            g.setFont (font (13.5f, true));
        }
        g.drawText (juce::String::fromUTF8 (afg::roleName (c.role)), top, juce::Justification::bottomLeft, true);
        g.setColour (dim);
        g.setFont (font (11.5f));
        const juce::String label = juce::String::fromUTF8 (c.label);
        g.drawText ((c.level == 1 ? juce::String ("Gruppe") : juce::String ("Spur")) + (label.isNotEmpty() ? juce::String::fromUTF8 ("  ·  ") + label : juce::String())
                        + (std::fabs (c.trimDb) >= 0.05f ? juce::String::fromUTF8 ("  ·  Pegel ") + db (c.trimDb) + " dB" : juce::String()),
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
    }
}

ChannelView::ChannelView()
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
}

void ChannelView::setData (const std::vector<afg::ChannelInfo>& c, const afg::Snapshot&, bool hubOk,
                           const std::array<uint8_t, afg::kHubSlots>& problems, const std::array<std::string, afg::kHubSlots>& tools, int sortMode)
{
    hub = hubOk;
    const bool changedCount = c.size() != count;
    count = c.size();
    content.setData (c, problems, tools, sortMode);
    if (changedCount)
        resized();
    content.repaint();
    if (changedCount || count == 0)
        repaint();
}

void ChannelView::animate()
{
    if (content.anyProblem())
        content.repaint();
}

void ChannelView::resized()
{
    auto area = getLocalBounds().reduced (14, 12);
    if (count > 0)
        area.removeFromTop (20);
    viewport.setBounds (area);
    content.setSize (std::max (50, viewport.getWidth() - viewport.getScrollBarThickness() - 2), std::max (content.neededHeight(), viewport.getHeight()));
    viewport.setVisible (count > 0);
}

void ChannelView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (field);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

    auto area = getLocalBounds().reduced (14, 12);

    if (count == 0)
    {
        g.setColour (text);
        g.setFont (font (15.0f, true));
        g.drawText (hub ? juce::String::fromUTF8 ("Noch keine Kanäle verbunden") : juce::String::fromUTF8 ("Kein gemeinsamer Speicher verfügbar"),
                    area.removeFromTop (28), juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (13.0f));
        g.drawFittedText (hub ? juce::String::fromUTF8 ("Setze das Plugin \"Abbassy Connector\" auf Spuren oder Gruppen in FL Studio, ans Ende der Effektkette. "
                                                         "Gib jeder Spur eine Rolle (zum Beispiel Stimme, Bass oder Tabla) und spiele den Song ab. "
                                                         "Dann erscheinen die Kanäle hier, und die Hinweise rechts nennen den Kanal, den du ändern sollst.")
                          : juce::String::fromUTF8 ("Dein System erlaubt den Austausch zwischen den Plugins nicht. Die Kanal-Erkennung ist dann nicht möglich."),
                          area, juce::Justification::topLeft, 6);
        return;
    }

    g.setColour (dim);
    g.setFont (font (11.0f));
    auto head = area.removeFromTop (20);
    const int sbw = viewport.getScrollBarThickness() + 2;
    head.removeFromRight (sbw);
    const int specW = std::max (120, (area.getWidth() - sbw) / 4);
    auto hSpec = head.removeFromRight (specW);
    g.drawText ("SPEKTRUM", hSpec.withTrimmedLeft (16), juce::Justification::centredLeft);
    auto hLevel = head.removeFromRight (110);
    g.drawText ("LAUTHEIT", hLevel, juce::Justification::centredRight);
    g.drawText ("KANAL", head, juce::Justification::centredLeft);
}

//==============================================================================
namespace
{
// Weiche Kurve (Catmull-Rom) durch die Punkte, wie bei einem Analyzer-Plugin
void addSmooth (juce::Path& p, const std::vector<juce::Point<float>>& pts, bool startNew)
{
    if (pts.size() < 2)
        return;
    if (startNew)
        p.startNewSubPath (pts[0]);
    else
        p.lineTo (pts[0]);
    const auto at = [&] (int i) { return pts[(size_t) juce::jlimit (0, (int) pts.size() - 1, i)]; };
    for (int i = 0; i + 1 < (int) pts.size(); ++i)
    {
        const auto p0 = at (i - 1), p1 = at (i), p2 = at (i + 1), p3 = at (i + 2);
        p.cubicTo (p1 + (p2 - p0) / 6.0f, p2 - (p3 - p1) / 6.0f, p2);
    }
}
}

void SpectrumView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (field);
    g.fillRoundedRectangle (bounds, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);

    auto plot = bounds.reduced (14.0f, 12.0f);
    plot.removeFromTop (24.0f);
    plot.removeFromLeft (34.0f);
    plot.removeFromBottom (20.0f);
    plot.removeFromRight (6.0f);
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

    constexpr double fLo = 20.0, fHi = 30000.0;
    const double logSpan = std::log (fHi / fLo);
    auto X = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (std::max (f, fLo) / fLo) / logSpan); };
    auto Y = [&] (float v) { return plot.getBottom() - (v - vmin) / (vmax - vmin) * plot.getHeight(); };

    // --- Hintergrund über der halben Abtastrate: dort gibt es kein Signal --------------------------
    if (nyquist < fHi)
    {
        const float x0 = X (nyquist);
        auto area = juce::Rectangle<float> (x0, plot.getY(), plot.getRight() - x0, plot.getHeight());
        g.setColour (juce::Colour (0xff2a2d33).withAlpha (0.65f));
        g.fillRect (area);
        if (area.getWidth() > 38.0f)
        {
            g.setColour (dim);
            g.setFont (font (10.5f));
            g.drawFittedText (juce::String::fromUTF8 ("kein Signal über ") + db ((float) nyquist / 1000.0f) + " kHz",
                              area.toNearestInt().withSizeKeepingCentre ((int) area.getWidth() - 4, 52), juce::Justification::centred, 3);
        }
    }

    // --- Raster und Beschriftung --------------------------------------------------------------------
    g.setFont (font (10.5f));
    for (float v = vmin; v <= vmax + 0.01f; v += 5.0f)
    {
        g.setColour (juce::Colour (0xff23262b));
        g.drawHorizontalLine ((int) Y (v), plot.getX(), plot.getRight());
        if (std::fmod (std::fabs (v), 10.0f) < 0.01f)
        {
            g.setColour (dim);
            g.drawText ((v > 0.5f ? juce::String ("+") : juce::String()) + juce::String ((int) v), (int) bounds.getX() + 2, (int) Y (v) - 7, 40, 14, juce::Justification::centredRight);
        }
    }
    g.setColour (accent.withAlpha (0.85f));
    g.setFont (font (11.0f, true));
    g.drawText ("dB", (int) bounds.getX() + 6, (int) plot.getY() - 20, 30, 14, juce::Justification::centredLeft);

    struct Mark { double f; const char* text; };
    const Mark marks[] = { { 30000, "30 kHz" }, { 20, "20 Hz" }, { 50, "50 Hz" }, { 100, "100 Hz" }, { 200, "200 Hz" }, { 500, "500 Hz" },
                           { 1000, "1 kHz" }, { 2000, "2 kHz" }, { 5000, "5 kHz" }, { 10000, "10 kHz" }, { 20000, "20 kHz" } };
    std::vector<juce::Rectangle<int>> placed;
    for (auto& m : marks)
    {
        const float x = X (m.f);
        g.setColour (juce::Colour (0xff23262b));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        auto r = juce::Rectangle<int> ((int) x - 22, (int) plot.getBottom() + 4, 44, 14);
        if (m.f >= 30000.0) r = r.withRightX ((int) plot.getRight() + 4);
        if (m.f <= 20.0)    r = r.withX ((int) plot.getX() - 4);
        bool clash = false;
        for (auto& p : placed) if (p.expanded (2, 0).intersects (r)) clash = true;
        if (clash) continue;
        placed.push_back (r);
        g.setColour (dim);
        g.drawText (m.text, r, m.f >= 30000.0 ? juce::Justification::centredRight : m.f <= 20.0 ? juce::Justification::centredLeft : juce::Justification::centred);
    }

    // --- Legende (anklickbar: Kurven ein- und ausschalten) -----------------------------------------------
    {
        g.setFont (font (11.5f));
        int lx = (int) bounds.getX() + 40;
        const int ly = (int) bounds.getY() + 9;
        auto alpha = [this] (int i) { return shown[i] ? 1.0f : 0.35f; };
        legendRect[0] = { lx - 4, ly - 2, 108, 22 };
        g.setColour (teal.withAlpha (0.45f * alpha (0)));
        g.fillRoundedRectangle ((float) lx, (float) ly + 5.0f, 16.0f, 8.0f, 2.0f);
        g.setColour (dim.withAlpha (alpha (0)));
        g.drawText ("Zielbereich", lx + 22, ly, 80, 18, juce::Justification::centredLeft);
        lx += 106;
        legendRect[1] = { lx - 4, ly - 2, 150, 22 };
        g.setColour (accent.withAlpha (alpha (1)));
        g.fillRect ((float) lx, (float) ly + 8.0f, 16.0f, 2.5f);
        g.setColour (dim.withAlpha (alpha (1)));
        g.drawText (juce::String::fromUTF8 ("Dein Mix (Ø 60 s)"), lx + 22, ly, 120, 18, juce::Justification::centredLeft);
        lx += 148;
        legendRect[2] = { lx - 4, ly - 2, 104, 22 };
        g.setColour (accent.withAlpha (0.35f * alpha (2)));
        g.fillRoundedRectangle ((float) lx, (float) ly + 4.0f, 16.0f, 10.0f, 2.0f);
        g.setColour (dim.withAlpha (alpha (2)));
        g.drawText ("Jetzt (live)", lx + 22, ly, 80, 18, juce::Justification::centredLeft);
        g.setColour (dim);
        if (bounds.getWidth() >= 570.0f)
            g.drawText (juce::String::fromUTF8 ("0 dB = Durchschnitt 125 Hz bis 6,3 kHz"), (int) bounds.getRight() - 262, ly, 252, 18, juce::Justification::centredRight);
    }

    juce::Graphics::ScopedSaveState clipState (g);
    g.reduceClipRegion (plot.expanded (1.0f).toNearestInt());

    // --- Bereiche mit Handlungsbedarf -----------------------------------------------------------------
    if (shown[1] && haveMine && haveTarget && report.enoughData)
    {
        for (auto& a : report.advice)
        {
            if (a.bandLo < 0 || a.isGood)
                continue;
            const float x0 = X (afg::kBandCenters[a.bandLo] / 1.122), x1 = X (afg::kBandCenters[a.bandHi] * 1.122);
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

    // --- Zielband -----------------------------------------------------------------------------------------
    std::vector<juce::Point<float>> pHi, pLo, pMine;
    for (int b = 0; b < N; ++b)
    {
        const double f = afg::kBandCenters[b];
        if (haveTarget) { pHi.push_back ({ X (f), Y (hi[(size_t) b]) }); pLo.push_back ({ X (f), Y (lo[(size_t) b]) }); }
        if (haveMine) pMine.push_back ({ X (f), Y (mine[(size_t) b]) });
    }
    if (haveTarget && shown[0])
    {
        juce::Path band;
        addSmooth (band, pHi, true);
        std::reverse (pLo.begin(), pLo.end());
        addSmooth (band, pLo, false);
        band.closeSubPath();
        g.setColour (teal.withAlpha (0.22f));
        g.fillPath (band);
        g.setColour (teal.withAlpha (0.55f));
        g.strokePath (band, juce::PathStrokeType (1.0f));
    }

    // --- Live-Kurve (flüssig, ca. 60 Bilder pro Sekunde) ----------------------------------------------------
    if (shown[2] && liveActive && (int) live.size() == afg::LiveSpectrum::kPoints)
    {
        double acc = 0.0; int cnt = 0;
        for (int i = 0; i < afg::LiveSpectrum::kPoints; ++i)
        {
            const float f = afg::LiveSpectrum::pointFreq (i);
            if (f >= 125.0f && f <= 6300.0f) { acc += live[(size_t) i]; ++cnt; }
        }
        const float mean = cnt > 0 ? (float) (acc / cnt) : 0.0f;
        std::vector<juce::Point<float>> pts;
        for (int i = 0; i < afg::LiveSpectrum::kPoints; ++i)
        {
            if (afg::LiveSpectrum::pointFreq (i) >= (float) nyquist * 0.999f)
                break;
            const float v = std::max (live[(size_t) i] - mean, vmin - 20.0f);
            pts.push_back ({ X (afg::LiveSpectrum::pointFreq (i)), Y (v) });
        }
        if (pts.size() > 3)
        {
            juce::Path line1, fill;
            addSmooth (line1, pts, true);
            fill = line1;
            fill.lineTo (pts.back().x, plot.getBottom() + 4.0f);
            fill.lineTo (pts.front().x, plot.getBottom() + 4.0f);
            fill.closeSubPath();
            g.setColour (accent.withAlpha (0.13f));
            g.fillPath (fill);
            g.setColour (accent.withAlpha (0.50f));
            g.strokePath (line1, juce::PathStrokeType (1.2f));
        }
    }

    // --- Eigener Mix (gleitender Durchschnitt) -----------------------------------------------------------
    if (haveMine && shown[1])
    {
        juce::Path p;
        addSmooth (p, pMine, true);
        g.setColour (accent);
        g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else if (! haveMine && ! liveActive)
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
        addAndMakeVisible (nearButton);
        addAndMakeVisible (rejectButton);
        nearButton.onClick = [this] { if (onNear) onNear(); };
        doneButton.setColour (juce::TextButton::buttonColourId, accent);
        doneButton.setColour (juce::TextButton::textColourOffId, bg);
        doneButton.onClick = [this] { if (onDone) onDone(); };
        rejectButton.onClick = [this] { if (onReject) onReject(); };
    }
}

void AdviceCard::buildLayout (float width)
{
    const bool polished = ! advice.headline.empty();
    juce::AttributedString s;
    s.setWordWrap (juce::AttributedString::byWord);
    s.setLineSpacing (2.0f);
    s.append (utf8 (polished ? advice.headline : advice.action) + "\n", font (15.5f, true), text);
    if (polished && ! advice.fix.empty())
        s.append (utf8 (advice.fix) + "\n", font (14.0f, true), teal);
    if (polished && ! advice.recommend.empty())
        s.append (utf8 (advice.recommend) + "\n", font (12.0f), accent.withAlpha (0.85f));
    else if (! polished && ! advice.detail.empty())
        s.append (utf8 (advice.detail) + "\n", font (12.5f, true), teal);
    s.append (utf8 (polished && ! advice.brief.empty() ? advice.brief : advice.why), font (12.5f), textSoft);
    layout.createLayout (s, width);
}

bool AdviceCard::hasMore() const
{
    return ! advice.headline.empty() && ! advice.more.empty();
}

juce::Rectangle<int> AdviceCard::infoRect() const
{
    return { getWidth() - 34, 8, 22, 22 };
}

void AdviceCard::mouseUp (const juce::MouseEvent& ev)
{
    if (! hasMore() || ! infoRect().expanded (4).contains (ev.getPosition()))
        return;
    auto label = std::make_unique<juce::Label>();
    label->setFont (font (13.0f));
    label->setJustificationType (juce::Justification::topLeft);
    label->setColour (juce::Label::textColourId, text);
    label->setText (utf8 (advice.more), juce::dontSendNotification);
    juce::AttributedString s;
    s.setWordWrap (juce::AttributedString::byWord);
    s.append (utf8 (advice.more), font (13.0f), text);
    juce::TextLayout tl;
    tl.createLayout (s, 300.0f);
    label->setSize (320, (int) std::ceil (tl.getHeight()) + 20);
    juce::CallOutBox::launchAsynchronously (std::move (label), localAreaToGlobal (infoRect()), nullptr);
}

int AdviceCard::heightFor (int width)
{
    buildLayout ((float) width - 28.0f - (hasMore() ? 20.0f : 0.0f));
    const bool buttons = ! advice.isGood && advice.id.rfind ("info:", 0) != 0;
    return 12 + 18 + (int) std::ceil (layout.getHeight()) + 10 + (buttons ? 34 : 0) + 8;
}

void AdviceCard::resized()
{
    buildLayout ((float) getWidth() - 28.0f - (hasMore() ? 20.0f : 0.0f));
    auto r = getLocalBounds().reduced (12, 0).removeFromBottom (42).withTrimmedBottom (8);
    const int w3 = (r.getWidth() - 16) / 3;
    doneButton.setBounds (r.removeFromLeft (w3));
    r.removeFromLeft (8);
    nearButton.setBounds (r.removeFromLeft (w3));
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
    if (advice.trend.size() > 0 && ! advice.isGood)
        head += juce::String::fromUTF8 ("  ·  ") + utf8 (advice.trend);
    const bool showPill = ! advice.isGood && advice.id.rfind ("info:", 0) != 0 && advice.severity > 0.0f;
    g.drawText (head, 28, 8, getWidth() - 40 - (showPill ? 96 : 0), 22, juce::Justification::centredLeft);
    if (showPill)
    {
        const int pr = afg::priorityOf (advice.severity);
        const char* names[3] = { "dringend", "mittel", "kann warten" };
        const juce::Colour cols[3] = { bad, accent, dim };
        const int w = pr == 2 ? 78 : 64;
        auto pill = juce::Rectangle<int> (getWidth() - 34 - (hasMore() ? 0 : -22) - w - 6, 10, w, 18).toFloat();
        g.setColour (cols[pr].withAlpha (0.18f));
        g.fillRoundedRectangle (pill, 9.0f);
        g.setColour (cols[pr]);
        g.setFont (font (10.5f, true));
        g.drawText (names[pr], pill.toNearestInt(), juce::Justification::centred);
    }

    layout.draw (g, juce::Rectangle<float> (14.0f, 32.0f, (float) getWidth() - 28.0f - (hasMore() ? 20.0f : 0.0f), layout.getHeight() + 4.0f));

    if (hasMore())
    {
        const auto r = infoRect().toFloat();
        g.setColour (teal.withAlpha (0.9f));
        g.drawEllipse (r.reduced (1.0f), 1.4f);
        g.setFont (font (13.0f, true));
        g.drawText ("i", r.toNearestInt(), juce::Justification::centred);
    }
}

//==============================================================================
void ProtocolView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff181a1e));
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (line);
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);

    g.setColour (text);
    g.setFont (font (14.0f, true));
    g.drawText ("Protokoll", 14, 8, 200, 24, juce::Justification::centredLeft);

    if (entries.empty())
    {
        g.setColour (dim);
        g.setFont (font (13.0f));
        g.drawFittedText (juce::String::fromUTF8 ("Noch nichts protokolliert. Wenn du bei einem Hinweis \"Erledigt\" oder \"Nicht mein Stil\" drückst, steht er hier. "
                                                   "Mit \"Rückgängig\" kommt er zurück in die Liste. Das Protokoll gehört zu diesem Projekt."),
                          getLocalBounds().reduced (16, 50), juce::Justification::topLeft, 8);
        return;
    }

    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (0, 40, getWidth(), getHeight() - 40);
    int y = 40 - scroll;
    for (auto& e : entries)
    {
        auto row = juce::Rectangle<int> (10, y, getWidth() - 20, kRow - 6);
        y += kRow;
        if (row.getBottom() < 40 || row.getY() > getHeight())
            continue;
        g.setColour (juce::Colour (0xff1f2226));
        g.fillRoundedRectangle (row.toFloat(), 6.0f);

        const bool done = e.type == 0;
        g.setColour (e.type == 2 ? teal : done ? good : accent);
        g.fillEllipse ((float) row.getX() + 10.0f, (float) row.getY() + 12.0f, 7.0f, 7.0f);
        g.setColour (dim);
        g.setFont (font (11.0f));
        const auto t = juce::Time (e.timeMs);
        g.drawText (t.formatted ("%H:%M") + "  ·  " + (e.type == 2 ? juce::String::fromUTF8 ("Nah dran: ") + e.reason : done ? juce::String ("Erledigt") : juce::String ("Nicht mein Stil")),
                    row.getX() + 24, row.getY() + 5, row.getWidth() - 120, 18, juce::Justification::centredLeft);
        g.setColour (text);
        g.setFont (font (12.5f));
        g.drawFittedText ((e.track.isNotEmpty() ? e.track + ": " : juce::String()) + e.action,
                          juce::Rectangle<int> (row.getX() + 12, row.getY() + 24, row.getWidth() - 130, row.getHeight() - 28), juce::Justification::topLeft, 2);
        auto btn = juce::Rectangle<int> (row.getRight() - 104, row.getCentreY() - 13, 94, 26);
        g.setColour (juce::Colour (0xff2a2d33));
        g.fillRoundedRectangle (btn.toFloat(), 5.0f);
        g.setColour (text);
        g.setFont (font (12.0f));
        g.drawText (juce::String::fromUTF8 ("Rückgängig"), btn, juce::Justification::centred);
    }
}

void ProtocolView::mouseDown (const juce::MouseEvent& ev)
{
    int y = 40 - scroll;
    for (auto& e : entries)
    {
        auto row = juce::Rectangle<int> (10, y, getWidth() - 20, kRow - 6);
        y += kRow;
        auto btn = juce::Rectangle<int> (row.getRight() - 104, row.getCentreY() - 13, 94, 26);
        if (ev.y >= 40 && btn.contains (ev.getPosition()))
        {
            const auto copy = e;
            if (onUndo) onUndo (copy);
            return;
        }
    }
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
        sig << utf8 (a.id) << "|" << utf8 (a.headline) << "|" << utf8 (a.fix) << "|" << utf8 (a.action) << "|" << utf8 (a.why) << "|" << afg::priorityOf (a.severity) << "|" << utf8 (a.recommend) << "|" << a.trend << "\n";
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
        card->onNear = [this, a] { if (onNear) onNear (a); };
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
    setResizeLimits (1000, 640, 1900, 1200);

    // --- Reiter -------------------------------------------------------------------------------
    const char* tabNames[kNumTabs] = { "Mix", "Master", "Profile", "Kan\u00e4le", "Referenzen", "Stimme", "Labor", "Simulation", "Phase & Summe", "Lernen" };
    for (int i = 0; i < kNumTabs; ++i)
    {
        auto& b = tabButtons[i];
        b.setButtonText (juce::String::fromUTF8 (tabNames[i]));
        b.setClickingTogglesState (true);
        b.setRadioGroupId (101);
        b.onClick = [this, i] { setTab (i); };
        addAndMakeVisible (b);
    }
    tabButtons[juce::jlimit (0, kNumTabs - 1, proc.activeTab)].setToggleState (true, juce::dontSendNotification);
    {
        const char* mainNames[5] = { "Mix", "Master", "Profile", "Kan\u00e4le", "Labor" };
        for (int g = 0; g < 5; ++g)
        {
            auto& b = mainButtons[g];
            b.setButtonText (juce::String::fromUTF8 (mainNames[g]));
            b.setClickingTogglesState (false);
            b.onClick = [this, g]
            {
                const auto t = tabsOfGroup (g);
                if (groupOf (proc.activeTab) != g)
                {
                    for (int i = 0; i < kNumTabs; ++i)
                        tabButtons[i].setToggleState (i == t.front(), juce::dontSendNotification);
                    setTab (t.front());
                }
            };
            addAndMakeVisible (b);
        }
    }

    addAndMakeVisible (profileBox);
    addAndMakeVisible (targetBox);
    profileBox.onChange = [this]
    {
        if (profileBox.getSelectedId() == 9999)
        {
            rebuildProfileBox();          // Auswahl zurücksetzen, dann Namen abfragen
            newProfileButton.onClick();
            return;
        }
        const int idx = profileBox.getSelectedId() - 1;
        if (juce::isPositiveAndBelow (idx, proc.profiles.size()))
        {
            proc.selectedProfile = juce::String (proc.profiles.get (idx).name);
            proc.selectedTargetSong = -1;
            profileChanged();
        }
    };
    targetBox.onChange = [this] { proc.selectedTargetSong = targetBox.getSelectedId() - 2; };
    addAndMakeVisible (helpButton);
    helpButton.setTooltip ("Hilfe");
    helpButton.onClick = [this] { showHelp (! helpPanel.isVisible()); };

    // --- Mitte --------------------------------------------------------------------------------
    addAndMakeVisible (spectrum);
    addChildComponent (channelView);
    spectrum.shown[0] = proc.showTarget.load();
    spectrum.shown[1] = proc.showMine.load();
    spectrum.shown[2] = proc.showLive.load();
    spectrum.onLegendChanged = [this]
    {
        proc.showTarget = spectrum.shown[0];
        proc.showMine = spectrum.shown[1];
        proc.showLive = spectrum.shown[2];
    };
    resetButton.setButtonText (juce::String::fromUTF8 ("Alles zurücksetzen"));
    stepBackButton.setButtonText (juce::String::fromUTF8 ("Einen Schritt zurück"));
    addAndMakeVisible (resetButton);
    resetButton.setTooltip (juce::String::fromUTF8 ("Vergisst alle Durchläufe dieses Songs und misst von vorn."));
    resetButton.onClick = [this] { proc.clearPasses(); proc.newLearnSong(); proc.resetAnalysis(); held.clear(); frozenOutput.clear(); showToast (juce::String::fromUTF8 ("Alle Durchläufe vergessen. Die nächste Wiedergabe beginnt neu.")); };
    addAndMakeVisible (stepBackButton);
    stepBackButton.setTooltip (juce::String::fromUTF8 ("Verwirft den letzten Durchlauf und zeigt wieder den davor."));
    stepBackButton.onClick = [this]
    {
        proc.discardLastPass();
        held.clear(); frozenOutput.clear();
        showToast (juce::String::fromUTF8 ("Letzten Durchlauf verworfen."));
    };
    for (auto* s : { &splitLeft, &splitRight })
        addAndMakeVisible (s);
    addAndMakeVisible (ideaBackdrop);
    addAndMakeVisible (splitIdeas);
    ideaBackdrop.paintFn = [this] (juce::Graphics& g)
    {
        g.fillAll (bg);
        drawPanelTitle (g, juce::Rectangle<int> (0, 0, ideaBackdrop.getWidth(), 22), juce::String::fromUTF8 ("IDEEN & VORSCHLÄGE"));
    };
    splitIdeas.onStart = [this] { dragStartValue = ideaArea.getHeight(); };
    splitIdeas.onDrag = [this] (int d)
    {
        const int total = std::max (1, leftArea.getHeight());
        ideaFrac = (float) (dragStartValue - d) / (float) total;
        resized(); repaint();
    };
    leftW = proc.layoutLeftW.load();
    rightW = proc.layoutRightW.load();
    ideaFrac = proc.layoutIdeaFrac.load();
    splitLeft.onStart = [this] { dragStartValue = leftW; };
    splitLeft.onDrag = [this] (int d) { leftW = dragStartValue + d; resized(); repaint(); };
    splitRight.onStart = [this] { dragStartValue = rightW; };
    splitRight.onDrag = [this] (int d) { rightW = dragStartValue - d; resized(); repaint(); };
    for (auto* s : { &splitLeft, &splitRight, &splitIdeas })
        s->onEnd = [this] { proc.layoutLeftW = leftW; proc.layoutRightW = rightW; proc.layoutIdeaFrac = ideaFrac; };
    addAndMakeVisible (freezeButton);
    freezeButton.setButtonText (juce::String::fromUTF8 ("Vorschläge einfrieren"));
    freezeButton.setTooltip (juce::String::fromUTF8 ("Hält die Vorschläge an, damit sie nicht mehr wechseln."));
    freezeButton.setToggleState (proc.freezeAdvice.load(), juce::dontSendNotification);
    freezeButton.onClick = [this] { proc.freezeAdvice = freezeButton.getToggleState(); refresh(); };
    addAndMakeVisible (autoResetButton);
    autoResetButton.setToggleState (proc.autoReset.load(), juce::dontSendNotification);
    autoResetButton.onClick = [this] { proc.autoReset = autoResetButton.getToggleState(); };

    // --- Rechts -------------------------------------------------------------------------------
    addAndMakeVisible (adviceList);
    adviceList.onDone = [this] (const afg::Advice& a) { markDone (a); };
    adviceList.onReject = [this] (const afg::Advice& a) { learnReject (a); };
    adviceList.onNear = [this] (const afg::Advice& a) { markNear (a); };
    addAndMakeVisible (ideaList);
    ideaList.onDone = [this] (const afg::Advice& a) { markDone (a); };
    ideaList.onReject = [this] (const afg::Advice& a) { learnReject (a); };
    ideaList.onNear = [this] (const afg::Advice& a) { markNear (a); };
    addAndMakeVisible (protocolButton);
    protocolButton.onClick = [this] { showProtocol (! protocolView.isVisible()); };
    addChildComponent (protocolView);
    protocolView.onClose = [this] { showProtocol (false); };
    protocolView.onUndo = [this] (const AbbassyProcessor::LogEntry& e) { undoLog (e); };

    addChildComponent (helpPanel);
    helpPanel.setTopics (abbassyHelpTopics());
    helpPanel.onClose = [this] { showHelp (false); };
    addChildComponent (refPanel);
    addChildComponent (voicePanel);
    addChildComponent (laborPanel);
    addChildComponent (simPanel);
    addChildComponent (phasePanel);
    addChildComponent (learnPanel);
    phasePanel.setHeader (juce::String::fromUTF8 ("PHASE & SUMME"),
                          juce::String::fromUTF8 ("Prüft Mono-Verlust, gegenphasige Kanäle, Übersteuern und ob sich die Summe in einem Bereich zu voll füllt. "
                                                  "Damit Kanäle einzeln erkannt werden, braucht jede Spur einen Abbassy Connector. Der Bass-Auslöschungs-Hinweis ist eine Schätzung: höre mit dem Ø-Schalter gegen."));
    learnPanel.setHeader (juce::String::fromUTF8 ("LERNEN: DEINE SCHWACHSTELLEN"),
                          juce::String::fromUTF8 ("Nach jedem Durchlauf wird protokolliert, was bei deinem Mix und Master auffällt. Hier siehst du, was bei mehreren Songs wiederkehrt, mit einer Vorlage, wie du es machst. "
                                                  "Das Protokoll liegt auch als lesbare Datei im Datenordner (Lernen/Lernprotokoll.md). Das Tool sieht nur das Ergebnis im Signal, nicht deine Plugin-Einstellungen."));
    phasePanel.list.onDone = [this] (const afg::Advice& a) { markDone (a); };
    phasePanel.list.onReject = [this] (const afg::Advice& a) { learnReject (a); };
    phasePanel.list.onNear = [this] (const afg::Advice& a) { markNear (a); };
    voicePanel.setHeader (juce::String::fromUTF8 ("STIMME GEGEN MIX"),
                          juce::String::fromUTF8 ("Prüft laufend, wie die Stimme im Mix sitzt: Wird sie von anderen Spuren verdeckt? Fehlt Präsenz oder Glanz gegenüber deiner Stimmen-Referenz? "
                                                  "Dafür braucht die Stimmenspur einen Abbassy Connector mit der Rolle Stimme. Eine Stimmen-Referenz legst du im Reiter Referenzen an (Zweck: Stimme)."));
    laborPanel.setHeader (juce::String::fromUTF8 ("LABOR (TEST)"),
                          juce::String::fromUTF8 ("Arrangement-Ideen nach festen Regeln aus der Lautstärke deines Songs, mit Zeitmarke und Begründung. Das ist ein Test und keine künstliche Intelligenz. "
                                                  "Spiele den Song dafür einmal von Anfang bis Ende ab."));
    voicePanel.list.onDone = [this] (const afg::Advice& a) { markDone (a); };
    voicePanel.list.onReject = [this] (const afg::Advice& a) { learnReject (a); };
    voicePanel.list.onNear = [this] (const afg::Advice& a) { markNear (a); };
    laborPanel.list.onDone = [this] (const afg::Advice& a) { markDone (a); };
    laborPanel.list.onReject = [this] (const afg::Advice& a) { learnReject (a); };
    laborPanel.list.onNear = [this] (const afg::Advice& a) { markNear (a); };
    refPanel.onAddSongs = [this] (int purpose, int kind) { chooseSongs (purpose, kind); };
    refPanel.onAddPair = [this] { addPair(); };
    refPanel.onNewStyle = [this] { newProfileButton.onClick(); };
    refPanel.onAddInstrument = [this] { addInstrument(); };
    refPanel.onChanged = [this] { rebuildTargetBox(); songList.updateContent(); songList.repaint(); };
    refPanel.onListen = [this] (int row)
    {
        const int pi = currentProfileIndex();
        if (pi < 0 || row < 0 || row >= (int) proc.profiles.get (pi).songs.size()) { showToast (juce::String::fromUTF8 ("Wähle zuerst einen Song in der Liste.")); return; }
        const auto f = proc.profiles.resolveSongPath (proc.profiles.get (pi).songs[(size_t) row].path);
        if (f.existsAsFile()) proc.loadReferenceAsync (f);
        else showToast (juce::String::fromUTF8 ("Die Audiodatei dieses Songs wurde nicht gefunden."));
    };
    refPanel.onAskText = [this] (const juce::String& t, const juce::String& m, const juce::String& init, std::function<void (juce::String)> cb)
    {
        askForText (t, m, init, juce::String::fromUTF8 ("Speichern"), std::move (cb));
    };
    for (auto* b : { &sortStepsButton, &sortChannelsButton })
        addChildComponent (b);
    sortStepsButton.onClick = [this] { sortMenu (false); };
    sortChannelsButton.onClick = [this] { sortMenu (true); };
    addAndMakeVisible (addMixButton);
    addMixButton.setButtonText (juce::String::fromUTF8 ("Mix als Vorbild aufnehmen"));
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
                     &infoProfileButton, &mergeProfileButton, &addSongsButton, &removeSongButton, &listenSongButton, &addMixButton2, &resetLearnedButton, &titlesButton, &dataFolderButton })
        addAndMakeVisible (b);
    titlesButton.setButtonText ("Titelliste");
    titlesButton.onClick = [this] { titleListMenu(); };
    dataFolderButton.setButtonText (juce::String::fromUTF8 ("Datenordner"));
    dataFolderButton.onClick = [this] { dataFolderMenu(); };
    addMixButton2.setButtonText (juce::String::fromUTF8 ("Mix als Vorbild aufnehmen"));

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
        const juce::File f = proc.profiles.resolveSongPath (proc.profiles.get (pi).songs[(size_t) row].path);
        if (f == juce::File() || ! f.existsAsFile()) { showToast (juce::String::fromUTF8 ("Die Originaldatei wurde nicht gefunden (verschoben oder gelöscht).")); return; }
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
    setSize (1200, 780);
    liveSamples.assign ((size_t) afg::LiveSpectrum::kN, 0.0f);
    liveRaw.assign ((size_t) afg::LiveSpectrum::kPoints, afg::kDbFloor);
    liveDisp.assign ((size_t) afg::LiveSpectrum::kPoints, afg::kDbFloor);
    startTimerHz (60);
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
    profileBox.addSeparator();
    profileBox.addItem (juce::String::fromUTF8 ("+ Neuer Stil …"), 9999);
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
    targetBox.addItem (juce::String::fromUTF8 ("Ganzes Profil (Ø)"), 1);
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
int AbbassyEditor::groupOf (int tab)
{
    switch (tab)
    {
        case MixTab: case VoiceTab: return 0;
        case MasterTab: case SimTab: return 1;
        case ProfileTab: case RefTab: case LearnTab: return 2;
        case ChannelTab: case PhaseTab: return 3;
        default: return 4;
    }
}

std::vector<int> AbbassyEditor::tabsOfGroup (int group)
{
    switch (group)
    {
        case 0: return { MixTab, VoiceTab };
        case 1: return { MasterTab, SimTab };
        case 2: return { ProfileTab, RefTab, LearnTab };
        case 3: return { ChannelTab, PhaseTab };
        default: return { LaborTab };
    }
}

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
    {
        const int grp = groupOf (proc.activeTab);
        const auto members = tabsOfGroup (grp);
        for (int g = 0; g < 5; ++g)
            mainButtons[g].setToggleState (g == grp, juce::dontSendNotification);
        for (int i = 0; i < kNumTabs; ++i)
        {
            const bool in = std::find (members.begin(), members.end(), i) != members.end() && members.size() > 1;
            tabButtons[i].setVisible (in);
            tabButtons[i].setToggleState (i == proc.activeTab, juce::dontSendNotification);
        }
    }
    const bool profile = proc.activeTab == ProfileTab;
    const bool channelsTab = proc.activeTab == ChannelTab;
    spectrum.setVisible (! profile && ! channelsTab);
    channelView.setVisible (channelsTab);
    for (auto* c : std::initializer_list<juce::Component*> { &resetButton, &stepBackButton, &freezeButton, &ideaBackdrop, &splitIdeas, &autoResetButton, &adviceList, &ideaList, &protocolButton, &addMixButton,
                                                              &loadRefButton, &positionBar, &abA, &abB, &playButton, &loopButton,
                                                              &matchButton, &trimSlider })
        c->setVisible (! profile);
    for (int i = 0; i < 4; ++i)
    {
        markerSet[i].setVisible (! profile);
        markerJump[i].setVisible (! profile);
    }
    sortChannelsButton.setVisible (channelsTab);
    sortStepsButton.setVisible (! profile && ! channelsTab);
    for (auto* c : std::initializer_list<juce::Component*> { &profileList, &songList, &newProfileButton, &deleteProfileButton,
                                                              &importProfileButton, &exportProfileButton, &infoProfileButton,
                                                              &mergeProfileButton, &addSongsButton,
                                                              &removeSongButton, &listenSongButton, &addMixButton2, &resetLearnedButton, &titlesButton, &dataFolderButton })
        c->setVisible (profile);
    if (profile)
    {
        showHelp (false);
        showProtocol (false);
    }
    if (profile)
        profileChanged();
    updateOverlays();
}

void AbbassyEditor::updateOverlays()
{
    const int tab = proc.activeTab;
    if (tab != RefTab)
        refPanel.flushNote();
    refPanel.setVisible (tab == RefTab);
    voicePanel.setVisible (tab == VoiceTab);
    laborPanel.setVisible (tab == LaborTab);
    simPanel.setVisible (tab == SimTab);
    phasePanel.setVisible (tab == PhaseTab);
    learnPanel.setVisible (tab == LearnTab);
    const bool overlay = tab >= RefTab;
    ideaBackdrop.setVisible (! overlay && tab != ProfileTab);
    splitIdeas.setVisible (! overlay && tab != ProfileTab);
    if (overlay)
    {
        showProtocol (false);
        helpPanel.toFront (false);
    }
    if (tab == RefTab) { refPanel.reload(); refPanel.toFront (false); }
    if (tab == VoiceTab) voicePanel.toFront (false);
    if (tab == LaborTab) laborPanel.toFront (false);
    if (tab == SimTab) { simPanel.refreshState(); simPanel.toFront (false); }
    if (tab == PhaseTab) phasePanel.toFront (false);
    if (tab == LearnTab) learnPanel.toFront (false);
    if (helpPanel.isVisible()) helpPanel.toFront (false);
    resized();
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

void AbbassyEditor::addSongFiles (const juce::Array<juce::File>& files, int purpose, int kind)
{
    auto* store = &proc;
    measureInto (files, [store, purpose, kind] (afg::Profile& prof, int, const juce::File& file, const afg::Snapshot& snap)
    {
        afg::SongEntry e;
        e.name = file.getFileNameWithoutExtension().toStdString();
        e.path = store->profiles.storedSongPath (file);
        e.snap = snap;
        e.purpose = purpose;
        e.kind = kind;
        prof.songs.push_back (e);
    });
}

void AbbassyEditor::addCurrentMix()
{
    const int pi = currentProfileIndex();
    if (pi < 0) { showToast (juce::String::fromUTF8 ("Lege zuerst im Reiter \"Profile\" ein Profil an.")); return; }
    const auto longSnap = proc.getLongSnapshot();     // ganzer Song, nicht nur die letzten 60 Sekunden
    if (! longSnap.valid || longSnap.durationSec < afg::kMinAnalysedSeconds)
    {
        showToast (juce::String::fromUTF8 ("Spiele den Song zuerst mindestens ") + juce::String ((int) afg::kMinAnalysedSeconds)
                   + juce::String::fromUTF8 (" Sekunden ab (am besten ganz), damit er gemessen werden kann."));
        return;
    }
    const auto copy = longSnap;
    const auto roleStats = afg::measureRoleStats (proc.getChannels(), longSnap);
    const auto profileName = juce::String (proc.profiles.get (pi).name);
    askForText ("Mix als Vorbild aufnehmen", juce::String::fromUTF8 ("Wie heißt dieser Song? Er wird Teil des Profils \"") + profileName + "\".",
                "Mein Song", "Aufnehmen",
                [this, copy, profileName, roleStats] (juce::String name)
                {
                    const int idx = proc.profiles.indexOfName (profileName);
                    if (idx < 0) return;
                    afg::SongEntry e;
                    e.name = name.toStdString();
                    e.snap = copy;
                    auto& prof = proc.profiles.get (idx);
                    prof.songs.push_back (e);
                    for (auto& r : roleStats)
                        prof.addRoleSample (r);
                    prof.recompute();
                    proc.profiles.save (idx);
                    profileChanged();
                    showToast (juce::String::fromUTF8 ("Aufgenommen. Das Profil kennt jetzt ") + juce::String ((int) prof.songs.size()) + " Songs"
                               + (roleStats.empty() ? juce::String::fromUTF8 (" (ohne Kanal-Werte: kein Abbassy Connector verbunden).")
                                                    : juce::String::fromUTF8 (" und Werte für ") + juce::String ((int) roleStats.size()) + " Rollen."));
                });
}

void AbbassyEditor::markDone (const afg::Advice& a)
{
    AbbassyProcessor::LogEntry e;
    e.timeMs = juce::Time::currentTimeMillis();
    e.id = utf8 (a.id); e.track = utf8 (a.track); e.action = utf8 (a.action);
    e.type = 0;
    proc.addLog (e);
    if (protocolView.isVisible()) protocolView.refreshList();
    showToast (juce::String::fromUTF8 ("Erledigt. Im Protokoll kannst du es rückgängig machen."));
    refresh();
}

void AbbassyEditor::markNear (const afg::Advice& a)
{
    juce::PopupMenu m;
    const char* reasons[] = { "zu laut", "zu leise", "noch zu spitz", "zu viel", "zu wenig", "Spitzen noch da" };
    for (int i = 0; i < 6; ++i)
        m.addItem (i + 1, juce::String::fromUTF8 (reasons[i]));
    m.addSeparator();
    m.addItem (100, juce::String::fromUTF8 ("Eigener Text …"));
    const auto advCopy = a;
    auto store = [this, advCopy] (const juce::String& reason)
    {
        AbbassyProcessor::LogEntry e;
        e.timeMs = juce::Time::currentTimeMillis();
        e.id = utf8 (advCopy.id); e.track = utf8 (advCopy.track); e.action = utf8 (advCopy.action);
        e.type = 2;
        e.reason = reason;
        proc.addLog (e);
        if (protocolView.isVisible()) protocolView.refreshList();
        showToast (juce::String::fromUTF8 ("Notiert: nah dran (") + reason + juce::String::fromUTF8 ("). Der nächste Durchlauf rechnet das mit. Die Karte bleibt."));
        refresh();
    };
    juce::Component::SafePointer<AbbassyEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe, reasons, store] (int result)
    {
        if (safe == nullptr || result == 0)
            return;
        if (result >= 1 && result <= 6)
        {
            store (juce::String::fromUTF8 (reasons[result - 1]));
            return;
        }
        auto* w = new juce::AlertWindow (juce::String::fromUTF8 ("Nah dran"), juce::String::fromUTF8 ("Was passt noch nicht?"), juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("grund", "", juce::String::fromUTF8 ("Dein Text"));
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (juce::String::fromUTF8 ("Abbrechen"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, store] (int r)
        {
            if (r == 1)
            {
                const auto t = w->getTextEditorContents ("grund").trim();
                store (t.isEmpty() ? juce::String::fromUTF8 ("ohne Text") : t);
            }
        }), true);
    });
}

void AbbassyEditor::learnReject (const afg::Advice& a)
{
    AbbassyProcessor::LogEntry e;
    e.timeMs = juce::Time::currentTimeMillis();
    e.id = utf8 (a.id); e.track = utf8 (a.track); e.action = utf8 (a.action);
    e.type = 1;
    e.bandLo = a.bandLo; e.bandHi = a.bandHi;
    const int pi = currentProfileIndex();
    if (pi >= 0 && a.bandLo >= 0)
    {
        auto& prof = proc.profiles.get (pi);
        e.profile = utf8 (prof.name);
        float applied = 0.0f;
        for (int b = a.bandLo; b <= a.bandHi; ++b)
        {
            const float before = prof.userTolBoost[(size_t) b];
            prof.userTolBoost[(size_t) b] = std::min (6.0f, before + 1.0f);
            applied = std::max (applied, prof.userTolBoost[(size_t) b] - before);
        }
        e.boost = applied;
        proc.profiles.save (pi);
        showToast (juce::String::fromUTF8 ("Gemerkt: In diesem Frequenzbereich bist du ab jetzt toleranter. Rückgängig im Protokoll."));
    }
    else
        showToast (juce::String::fromUTF8 ("Okay, dieser Hinweis wird ausgeblendet. Rückgängig im Protokoll."));
    proc.addLog (e);
    if (protocolView.isVisible()) protocolView.refreshList();
    refresh();
}

void AbbassyEditor::undoLog (const AbbassyProcessor::LogEntry& e)
{
    AbbassyProcessor::LogEntry removed;
    if (! proc.removeLog (e.id, &removed))
        return;
    if (removed.type == 1 && removed.bandLo >= 0 && removed.boost > 0.0f)
    {
        const int pi = proc.profiles.indexOfName (removed.profile);
        if (pi >= 0)
        {
            auto& prof = proc.profiles.get (pi);
            for (int b = removed.bandLo; b <= removed.bandHi; ++b)
                prof.userTolBoost[(size_t) b] = std::max (0.0f, prof.userTolBoost[(size_t) b] - removed.boost);
            proc.profiles.save (pi);
        }
    }
    protocolView.refreshList();
    showToast (juce::String::fromUTF8 ("Rückgängig gemacht. Der Hinweis steht wieder in der Liste."));
    refresh();
}

void AbbassyEditor::showProtocol (bool show)
{
    protocolView.setVisible (show && proc.activeTab != ProfileTab);
    if (protocolView.isVisible())
    {
        protocolView.refreshList();
        protocolView.toFront (false);
    }
    protocolButton.setButtonText (show ? juce::String::fromUTF8 ("Zurück") : juce::String ("Protokoll"));
    resized();
}

void AbbassyEditor::showHelp (bool show)
{
    helpPanel.setVisible (show);
    if (show)
    {
        helpPanel.toFront (false);
        helpPanel.focusSearch();
    }
    resized();
}

void AbbassyEditor::sortMenu (bool channelsList)
{
    juce::PopupMenu m;
    if (channelsList)
    {
        const int cur = proc.sortChannels.load();
        m.addItem (1, juce::String::fromUTF8 ("Wichtigste zuerst (Problemkanäle oben)"), true, cur == 0);
        m.addItem (2, "Wie im Mixer", true, cur == 1);
        m.addItem (3, juce::String::fromUTF8 ("\"Passt schon\" zuerst"), true, cur == 2);
    }
    else
    {
        const int cur = proc.sortSteps.load();
        m.addItem (1, "Wichtigste zuerst", true, cur == 1);
        m.addItem (2, juce::String::fromUTF8 ("Reihenfolge wie zuvor (ruhig)"), true, cur == 0);
    }
    m.addSeparator();
    m.addItem (9, juce::String::fromUTF8 ("Auswahl als Standard für neue Projekte merken"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (channelsList ? &sortChannelsButton : &sortStepsButton), [this, channelsList] (int r)
    {
        if (r == 0) return;
        if (r == 9) { proc.saveSortDefaults(); showToast (juce::String::fromUTF8 ("Als Standard gemerkt.")); return; }
        if (channelsList) proc.sortChannels = r - 1;
        else proc.sortSteps = r == 1 ? 1 : 0;
        held.size();   // Reihenfolge wird beim nächsten Durchlauf neu angewendet
        refresh();
    });
}

void AbbassyEditor::profileRowDoubleClicked (int row)
{
    if (! juce::isPositiveAndBelow (row, proc.profiles.size()))
        return;
    proc.selectedProfile = juce::String (proc.profiles.get (row).name);
    proc.selectedTargetSong = -1;
    rebuildProfileBox();
    for (int i = 0; i < kNumTabs; ++i)
        tabButtons[i].setToggleState (i == RefTab, juce::dontSendNotification);
    setTab (RefTab);
    refPanel.focusNote();
}

// Misst Dateien im Hintergrund und übergibt jedes Ergebnis an "store" (läuft im Message-Thread, in Reihenfolge der Dateien)
void AbbassyEditor::measureInto (const juce::Array<juce::File>& files,
                                 std::function<void (afg::Profile&, int, const juce::File&, const afg::Snapshot&)> store)
{
    const int pi = currentProfileIndex();
    if (pi < 0 || files.isEmpty())
        return;
    const auto profileName = juce::String (proc.profiles.get (pi).name);
    const auto destDir = proc.profiles.songsDirectory (profileName);

    auto* p = &proc;
    auto alive = proc.aliveFlag();
    juce::Component::SafePointer<AbbassyEditor> safe (this);
    const int total = files.size();
    proc.jobsRunning += 1;
    proc.jobProgress = 0.0f;

    proc.jobs().addJob ([p, alive, safe, files, profileName, destDir, total, store]
    {
        for (int i = 0; i < total; ++i)
        {
            if (p->cancelJobs.load())
                break;
            afg::Snapshot measured;
            juce::String err;
            const auto original = files[i];
            auto file = ProfileStore::copyIntoFolder (original, destDir);   // Kopie in den Datenordner; gemessen wird die Kopie
            if (file == juce::File())
                file = original;
            const bool ok = ReferenceLoader::measure (file, p->formatManager, measured, p->cancelJobs,
                                                      [p, i, total] (float pr) { p->jobProgress = ((float) i + pr) / (float) total; }, &err);
            juce::MessageManager::callAsync ([p, alive, safe, file, measured, ok, err, i, total, profileName, store]
            {
                if (! alive->load())
                    return;
                const int idx = p->profiles.indexOfName (profileName);
                if (ok && idx >= 0)
                {
                    auto& prof = p->profiles.get (idx);
                    store (prof, i, file, measured);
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
                {
                    safe->profileChanged();
                    safe->refPanel.reload();
                    if (i == total - 1 && p->jobStatus.isNotEmpty())
                        safe->showToast (p->jobStatus);
                }
            });
        }
    });
}

void AbbassyEditor::chooseSongs (int purpose, int kind)
{
    if (currentProfileIndex() < 0) { showToast (juce::String::fromUTF8 ("Lege zuerst im Reiter \"Profile\" ein Profil an.")); return; }
    chooser = std::make_unique<juce::FileChooser> (purpose == afg::PurposeVoice ? juce::String::fromUTF8 ("Stimme (am besten ein Stem) wählen")
                                                   : purpose == afg::PurposeBeat ? juce::String::fromUTF8 ("Beat (am besten ein Stem) wählen")
                                                   : juce::String::fromUTF8 ("Referenzsongs wählen"),
                                                   juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this, purpose, kind] (const juce::FileChooser& fc) { addSongFiles (fc.getResults(), purpose, kind); });
}

void AbbassyEditor::addPair()
{
    if (currentProfileIndex() < 0) { showToast (juce::String::fromUTF8 ("Lege zuerst im Reiter \"Profile\" ein Profil an.")); return; }
    const auto types = juce::String ("*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a");
    chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("1/2 Vorher: dein eigener Mix"), juce::File(), types);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, types] (const juce::FileChooser& fc)
    {
        const auto before = fc.getResult();
        if (! before.existsAsFile())
            return;
        // zweiter Dialog erst nach diesem Aufruf (der erste Chooser darf nicht in seinem eigenen Callback ersetzt werden)
        juce::MessageManager::callAsync ([this, before, types]
        {
            chooser2 = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("2/2 Nachher: fertige Fassung vom Ingenieur"), before.getParentDirectory(), types);
            chooser2->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                   [this, before] (const juce::FileChooser& fc2)
            {
                const auto after = fc2.getResult();
                if (! after.existsAsFile())
                    return;
                const auto name = before.getFileNameWithoutExtension().toStdString();
                juce::Array<juce::File> files;
                files.add (before);
                files.add (after);
                measureInto (files, [name] (afg::Profile& prof, int i, const juce::File& f, const afg::Snapshot& snap)
                {
                    afg::SongEntry e;
                    e.name = f.getFileNameWithoutExtension().toStdString();
                    e.snap = snap;
                    if (i == 0)
                    {
                        afg::PairEntry pe;
                        pe.name = name;
                        pe.before = e;
                        prof.pairs.push_back (pe);
                    }
                    else if (! prof.pairs.empty() && prof.pairs.back().name == name && ! prof.pairs.back().after.snap.valid)
                        prof.pairs.back().after = e;
                });
                showToast (juce::String::fromUTF8 ("Beide Fassungen werden gemessen ..."));
            });
        });
    });
}

void AbbassyEditor::addInstrument()
{
    if (currentProfileIndex() < 0) { showToast (juce::String::fromUTF8 ("Lege zuerst im Reiter \"Profile\" ein Profil an.")); return; }
    juce::PopupMenu m;
    for (int r = 0; r < afg::kNumRoles; ++r)
        m.addItem (r + 1, juce::String::fromUTF8 (afg::roleName (r)));
    m.showMenuAsync (juce::PopupMenu::Options(), [this] (int sel)
    {
        if (sel == 0)
            return;
        const int role = sel - 1;
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Referenz mit ") + juce::String::fromUTF8 (afg::roleName (role)) + juce::String::fromUTF8 (" (am besten ein Stem)"),
                                                       juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, role] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile())
                return;
            juce::Array<juce::File> files;
            files.add (f);
            measureInto (files, [role] (afg::Profile& prof, int, const juce::File& file, const afg::Snapshot& snap)
            {
                afg::InstrumentRef r;
                r.role = role;
                r.name = file.getFileNameWithoutExtension().toStdString();
                r.path = "";
                r.plr = snap.plr();
                r.lra = snap.lra;
                r.norm = afg::normalisedBands (snap.bandDb);
                prof.instruments.push_back (r);
            });
            showToast (juce::String::fromUTF8 ("Instrument wird gemessen ..."));
        });
    });
}

void AbbassyEditor::dataFolderMenu()
{
    const auto root = proc.profiles.rootDirectory();
    juce::PopupMenu menu;
    menu.addItem (100, root.getFullPathName(), false, false);
    menu.addSeparator();
    menu.addItem (1, juce::String::fromUTF8 ("Im Finder anzeigen"));
    menu.addItem (2, juce::String::fromUTF8 ("Neue Songs aus dem Stil-Ordner einlesen"));
    menu.addItem (3, juce::String::fromUTF8 ("Anderen Datenordner wählen ..."));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&dataFolderButton),
                        [this, root] (int result)
                        {
                            if (result == 1)
                            {
                                root.revealToUser();
                            }
                            else if (result == 2)
                            {
                                const int pi = currentProfileIndex();
                                if (pi < 0) { showToast (juce::String::fromUTF8 ("Wähle zuerst ein Profil.")); return; }
                                const auto dir = proc.profiles.songsDirectory (juce::String (proc.profiles.get (pi).name));
                                juce::Array<juce::File> fresh;
                                for (auto& f : dir.findChildFiles (juce::File::findFiles, false,
                                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg"))
                                {
                                    bool known = false;
                                    for (auto& s : proc.profiles.get (pi).songs)
                                        if (proc.profiles.resolveSongPath (s.path) == f)
                                            known = true;
                                    if (! known)
                                        fresh.add (f);
                                }
                                if (fresh.isEmpty())
                                    showToast (juce::String::fromUTF8 ("Keine neuen Songs im Ordner dieses Stils gefunden."));
                                else
                                    addSongFiles (fresh);
                            }
                            else if (result == 3)
                            {
                                chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Datenordner wählen (z. B. entpackter Abbassy-Ordner)"), root);
                                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                                      [this] (const juce::FileChooser& fc)
                                                      {
                                                          const auto f = fc.getResult();
                                                          if (f == juce::File()) return;
                                                          if (proc.profiles.setRootDirectory (f))
                                                          {
                                                              proc.refreshPluginList();
                                                              profileChanged();
                                                              showToast (juce::String::fromUTF8 ("Datenordner gewechselt: ") + f.getFullPathName());
                                                          }
                                                          else
                                                              showToast (juce::String::fromUTF8 ("Dieser Ordner kann nicht benutzt werden."));
                                                      });
                            }
                        });
}

void AbbassyEditor::titleListMenu()
{
    const int pi = currentProfileIndex();
    if (pi < 0 || proc.profiles.get (pi).songs.empty())
    {
        showToast (juce::String::fromUTF8 ("Dieses Profil hat noch keine Songs."));
        return;
    }
    juce::PopupMenu menu;
    menu.addItem (1, juce::String::fromUTF8 ("In die Zwischenablage kopieren"));
    menu.addItem (2, juce::String::fromUTF8 ("Als Textdatei (.txt) speichern ..."));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&titlesButton),
                        [this, pi] (int result)
                        {
                            if (result <= 0 || ! juce::isPositiveAndBelow (pi, proc.profiles.size())) return;
                            const auto txt = utf8 (proc.profiles.get (pi).titleList());
                            if (result == 1)
                            {
                                juce::SystemClipboard::copyTextToClipboard (txt);
                                showToast (juce::String::fromUTF8 ("Titelliste kopiert. Du kannst sie jetzt überall einfügen."));
                                return;
                            }
                            const auto def = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                                                 .getChildFile (juce::File::createLegalFileName (utf8 (proc.profiles.get (pi).name) + " Titelliste"))
                                                 .withFileExtension ("txt");
                            chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Titelliste speichern"), def, "*.txt");
                            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                                                  [this, txt] (const juce::FileChooser& fc)
                                                  {
                                                      auto f = fc.getResult();
                                                      if (f == juce::File()) return;
                                                      if (f.withFileExtension ("txt").replaceWithText (txt, false, false, "\n"))
                                                          showToast (juce::String::fromUTF8 ("Titelliste gespeichert."));
                                                  });
                        });
}

//==============================================================================
void AbbassyEditor::timerCallback()
{
    // Flüssige Anzeige: Kurve und Pulsieren jedes Bild, die Hinweise (rechnerisch aufwendiger) etwa 10 Mal pro Sekunde
    ++frameCount;
    updateLive();
    if (refPanel.isVisible() && frameCount % 30 == 0)
        refPanel.flushNote();
    if (proc.activeTab == ChannelTab)
    {
        if (frameCount % 2 == 0)
            channelView.animate();
    }
    else if (proc.activeTab == MixTab || proc.activeTab == MasterTab)
        spectrum.repaint();

    if (frameCount % 6 == 0)
        refresh();
}

void AbbassyEditor::updateLive()
{
    if (proc.activeTab == ProfileTab || proc.activeTab == ChannelTab)
        return;
    const double fs = proc.sampleRate();
    if (fs <= 0.0)
        return;
    proc.liveTap.latest (liveSamples.data(), afg::LiveSpectrum::kN);
    float peak = 0.0f;
    for (float v : liveSamples) peak = std::max (peak, std::fabs (v));
    liveActive = peak > 1.0e-4f;
    if (liveActive)
    {
        liveSpec.compute (liveSamples.data(), fs, liveRaw.data());
        for (size_t i = 0; i < liveDisp.size(); ++i)
        {
            // schneller Anstieg, langsamer Abfall: ruhig, aber trotzdem reaktionsschnell
            const float want = liveRaw[i];
            const float k = want > liveDisp[i] ? 0.20f : 0.06f;
            liveDisp[i] += (want - liveDisp[i]) * k;
        }
    }
    else
        std::fill (liveDisp.begin(), liveDisp.end(), afg::kDbFloor);
    spectrum.setLive (liveDisp, liveActive);
}

std::vector<afg::Advice> AbbassyEditor::stabilise (const std::vector<afg::Advice>& incoming)
{
    const double kAppear = appearAfterSeconds;   // so lange muss ein Hinweis stabil da sein, bevor er erscheint
    constexpr double kKeep = 60.0;     // so lange bleibt er stehen, nachdem er nicht mehr gemessen wird
    constexpr double kTextRefresh = 30.0;   // Zahlen in einer angezeigten Karte werden höchstens so oft aktualisiert
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;

    if (proc.freezeAdvice.load())
    {
        std::vector<afg::Advice> out;
        for (auto& a : frozenOutput)
            if (! proc.isLogged (utf8 (a.id)))
                out.push_back (a);
        return out;
    }

    std::set<std::string> present;
    for (auto& a : incoming)
    {
        present.insert (a.id);
        auto& h = held[a.id];
        if (h.firstSeen == 0.0) h.firstSeen = now;
        h.lastSeen = now;
        h.latest = a;
        if (! h.isShown && now - h.firstSeen >= kAppear)
        {
            h.isShown = true;
            h.shown = a;
            h.textUpdated = now;
            h.order = ++heldCounter;
        }
        else if (h.isShown && now - h.textUpdated >= kTextRefresh)
        {
            h.shown = a;
            h.textUpdated = now;
        }
    }
    for (auto it = held.begin(); it != held.end();)
    {
        const double gone = now - it->second.lastSeen;
        if (! present.count (it->first) && (it->second.isShown ? gone > kKeep : gone > 5.0))
            it = held.erase (it);
        else
            ++it;
    }
    std::vector<const Held*> order;
    for (auto& kv : held)
        if (kv.second.isShown && ! proc.isLogged (utf8 (kv.first)))
            order.push_back (&kv.second);
    std::sort (order.begin(), order.end(), [] (const Held* a, const Held* b) { return a->order < b->order; });
    std::vector<afg::Advice> out;
    for (auto* h : order)
        out.push_back (h->shown);
    frozenOutput = out;
    return out;
}

afg::Report AbbassyEditor::buildReport (const afg::Snapshot& sn, const std::vector<afg::ChannelInfo>& chs, const std::vector<afg::ChannelTimeline>& timelines)
{
    const int pi = currentProfileIndex();
    const afg::Profile* prof = pi >= 0 ? &proc.profiles.get (pi) : nullptr;
    const float bpm = (float) proc.hostBpm.load();
    const auto tg = proc.currentTarget();
    afg::Report rep = sn.valid && tg.valid ? afg::analyse (sn, tg) : afg::Report {};
    if (sn.valid && ! tg.valid)
        rep.enoughData = sn.durationSec >= afg::kMinAnalysedSeconds && sn.lufs > -50.0f;
    if (sn.valid)
    {
        afg::attributeToChannels (rep, sn, chs);
        afg::adviseRoles (rep, sn, chs, prof, bpm);
        afg::adviseSidechain (rep, sn, chs, timelines, bpm);
        afg::adviseEffects (rep, sn, chs, prof, bpm);
        afg::adviseVoice (rep, sn, chs, timelines, prof);
        afg::advisePairs (rep, sn, prof);
        afg::advisePhase (rep, sn, chs);
        afg::finishReport (rep);
    }
    return rep;
}

void AbbassyEditor::refresh()
{
    ++ticks;
    snap = proc.getSnapshot();
    channels = proc.getChannels();
    // Durchlauf-Logik: Nach Stopp / Stille / Neustart bleibt der Stand des letzten Durchlaufs stehen (liegt im Plugin, nicht im Fenster)
    AbbassyProcessor::PassData lastPass;
    const bool haveLast = proc.getLastPass (lastPass);
    usingFrozen = haveLast && (proc.passFrozen.load() || snap.durationSec < afg::kMinAnalysedSeconds);
    std::vector<afg::ChannelTimeline> timelines;
    if (usingFrozen)
    {
        snap = lastPass.snap;
        channels = lastPass.channels;
        timelines = lastPass.timelines;
    }
    else
        for (auto& c : channels)
            if (c.slot >= 0)
            {
                afg::ChannelTimeline t;
                t.slot = c.slot;
                t.bins = afg::Hub::get().readTimeline (c.slot);
                timelines.push_back (std::move (t));
            }
    if (simPanel.isVisible() && snap.valid && ticks % 10 == 0)
        simPanel.setSnapshot (snap);
    target = proc.currentTarget();
    const int pi = currentProfileIndex();
    const afg::Profile* prof = pi >= 0 ? &proc.profiles.get (pi) : nullptr;
    const float bpm = (float) proc.hostBpm.load();

    report = buildReport (snap, channels, timelines);
    passNumber = proc.passCount.load();
    // Gewichte der gespeicherten Durchläufe nachtragen (für den Vergleich "neu / noch da / besser / schlechter")
    if (ticks % 10 == 1 && target.valid)
    {
        const auto all = proc.getPasses();
        for (size_t i = 0; i < all.size(); ++i)
            if (! all[i].haveSeverities)
            {
                const auto rep = buildReport (all[i].snap, all[i].channels, all[i].timelines);
                proc.addLearnForPass (all[i].stamp, rep);
                std::map<std::string, float> m;
                for (auto& a : rep.advice)
                    if (! a.isGood) m[a.id] = a.severity;
                proc.setPassSeverities ((int) i, m);
            }
    }

    // Hinweise für die Listen: Erledigtes und "Nicht mein Stil" bleiben ausgeblendet, bis es im Protokoll rückgängig gemacht wird
    std::vector<afg::Advice> list, ideas, open, voiceAdvice;
    const bool masterTab = proc.activeTab == MasterTab;
    if (! target.valid)
    {
        afg::Advice a;
        a.id = "info:profile"; a.tool = "Profil";
        a.action = "Noch kein Ziel gewählt";
        a.why = "Lege im Reiter \"Profile\" ein Profil an und füge Songs hinzu, die für dich perfekt klingen. Daraus entsteht dein Ziel. Pegel-, Sidechain- und Hall-Tipps gibt es auch ohne Profil.";
        list.push_back (a);
    }
    else if (! snap.valid)
    {
        afg::Advice a;
        a.id = "info:play"; a.tool = "Messung";
        a.action = "Spiele deinen Song ab";
        a.why = "Sobald Audio durch das Plugin läuft, erscheinen hier konkrete Schritte, nach etwa 25 Sekunden die ersten. Starte die Wiedergabe in FL Studio, am besten von Anfang an.";
        list.push_back (a);
    }
    if (snap.valid || proc.freezeAdvice.load())
    {
        std::vector<afg::Advice> candidates;
        for (auto& a : report.advice)
        {
            if (a.id.rfind ("info:", 0) == 0)
            {
                if (target.valid) list.push_back (a);
                continue;
            }
            if (! proc.isLogged (utf8 (a.id)))
                candidates.push_back (a);
        }
        // Vergleichsdurchlauf: bei eingefrorenem Stand der vorletzte Durchlauf, sonst der letzte
        const std::map<std::string, float>* prevSev = nullptr;
        const auto allPasses = proc.getPasses();
        {
            const int n = (int) allPasses.size();
            const int idx = usingFrozen ? n - 2 : n - 1;
            if (idx >= 0 && idx < n && allPasses[(size_t) idx].haveSeverities)
                prevSev = &allPasses[(size_t) idx].severities;
        }
        for (auto a : stabilise (candidates))
        {
            if (prevSev != nullptr && ! a.isGood)
            {
                const auto it = prevSev->find (a.id);
                if (it == prevSev->end()) a.trend = "neu";
                else if (a.severity < it->second - 3.0f) a.trend = "besser";
                else if (a.severity > it->second + 3.0f) a.trend = "schlechter";
                else a.trend = "noch da";
            }
            if (! a.isGood)
                open.push_back (a);
            if (a.id.rfind ("voice:", 0) == 0)
                voiceAdvice.push_back (a);
            if (a.area == afg::Advice::Area::Idea)
                ideas.push_back (a);
            else if ((a.area == afg::Advice::Area::Master) == masterTab)
                list.push_back (a);
        }
    }
    // Sortierung der Schritte: 1 = wichtigste zuerst, 0 = Reihenfolge wie zuvor (ruhig)
    if (proc.sortSteps.load() == 1 && (usingFrozen || ! hostIsPlaying()))
        std::stable_sort (list.begin(), list.end(), [] (const afg::Advice& x, const afg::Advice& y) { return x.severity > y.severity; });
    adviceList.setAdvice (list);
    ideaList.setAdvice (ideas);
    sortStepsButton.setButtonText (proc.sortSteps.load() == 1 ? juce::String::fromUTF8 ("Wichtigste") : juce::String::fromUTF8 ("Wie zuvor"));
    {
        const char* names[3] = { "Wichtigste", "Wie im Mixer", "Passt zuerst" };
        sortChannelsButton.setButtonText (juce::String::fromUTF8 (names[juce::jlimit (0, 2, proc.sortChannels.load())]));
    }

    // Reiter Phase & Summe
    if (phasePanel.isVisible())
    {
        std::vector<afg::Advice> ph;
        for (auto& a : report.advice)
            if (! a.isGood && (a.id.rfind ("mono:", 0) == 0 || a.id.rfind ("phase:", 0) == 0 || a.id.rfind ("dist:", 0) == 0 || a.id.rfind ("sum:", 0) == 0)
                && ! proc.isLogged (utf8 (a.id)))
                ph.push_back (a);
        phasePanel.list.setAdvice (ph);
        phasePanel.setStatus (ph.empty() ? juce::String::fromUTF8 ("Aktuell keine Auffälligkeit bei Phase, Mono, Übersteuern oder Summe.")
                                         : juce::String ((int) ph.size()) + juce::String::fromUTF8 (" Auffälligkeit(en)"));
    }
    // Reiter Lernen
    if (learnPanel.isVisible() && ticks % 10 == 0)
    {
        const auto lg = proc.getLearn();
        std::vector<afg::Advice> cards;
        const auto st = lg.stats();
        for (auto& s : st)
        {
            const auto& w = afg::weaknessInfo (s.id);
            afg::Advice a;
            a.area = afg::Advice::Area::Idea;
            a.id = "info:learn:" + s.id; a.tool = "Lernen";
            a.track = s.songsSeen >= 2 ? "wiederkehrend" : "erste Beobachtung";
            a.severity = 0.0f;
            a.headline = w.title + " (" + std::to_string (s.songsSeen) + " von " + std::to_string (s.songsTotal) + " Songs"
                         + (s.fixedCount > 0 ? ", " + std::to_string (s.fixedCount) + "x im Mix behoben" : std::string()) + ")";
            a.fix = w.template_;
            a.brief = w.explain;
            a.more = w.practice;
            a.action = a.headline;
            cards.push_back (a);
        }
        learnPanel.list.setAdvice (cards);
        learnPanel.setStatus (st.empty() ? juce::String::fromUTF8 ("Noch nichts protokolliert. Spiele einen Song im Mix oder Master einmal durch und stoppe.")
                                         : juce::String ((int) lg.entries.size()) + juce::String::fromUTF8 (" Durchläufe protokolliert. Wiederkehrendes steht zuerst."));
    }
    // Reiter Stimme und Labor
    if (voicePanel.isVisible() || laborPanel.isVisible())
    {
        voicePanel.list.setAdvice (voiceAdvice);
        if (report.voiceFound)
            voicePanel.setStatus (juce::String::fromUTF8 ("Stimme im Bereich 2 bis 5 kHz: ") + db (report.voiceRatioDb) + juce::String::fromUTF8 (" dB gegenüber dem Rest"));
        else
            voicePanel.setStatus (juce::String::fromUTF8 ("Noch keine Stimme gemessen. Setze auf die Stimmenspur einen Abbassy Connector mit der Rolle Stimme."));
        if (ticks % 20 == 1 || laborCache.empty())
        {
            const auto env = proc.getLaborEnvelope();
            laborCache.clear();
            for (auto& idea : afg::laborIdeas (env))
            {
                afg::Advice a;
                a.area = afg::Advice::Area::Idea;
                a.id = "labor:" + std::to_string ((int) idea.timeSec) + ":" + std::to_string (std::hash<std::string>{} (idea.title) % 100000);
                a.tool = "Labor (Test)";
                a.track = afg::formatTime (idea.timeSec);
                a.headline = idea.title;
                a.action = idea.title;
                a.brief = idea.why;
                a.why = idea.why;
                if (! proc.isLogged (utf8 (a.id)))
                    laborCache.push_back (a);
            }
            laborEnvSeconds = (int) env.size();
        }
        laborPanel.list.setAdvice (laborCache);
        laborPanel.setStatus (laborEnvSeconds < 40 ? juce::String::fromUTF8 ("Noch zu wenig Song gehört (") + juce::String (laborEnvSeconds) + juce::String::fromUTF8 (" s). Spiele ihn einmal ab Anfang durch.")
                                                   : juce::String::fromUTF8 ("Aus ") + juce::String (laborEnvSeconds) + juce::String::fromUTF8 (" Sekunden Song, sortiert nach Zeit."));
    }

    // Störende Kanäle markieren (Kanäle-Reiter und Connector-Fenster)
    {
        uint8_t lv[afg::kHubSlots];
        afg::problemLevels (open, lv);
        for (auto& t : problemTool) t.clear();
        for (auto& a : open)
            if (a.slot >= 0 && a.slot < afg::kHubSlots && problemTool[(size_t) a.slot].empty())
                problemTool[(size_t) a.slot] = a.tool;
        for (int i = 0; i < afg::kHubSlots; ++i) problemLv[(size_t) i] = lv[i];
        afg::Hub::get().setProblems (lv);
    }
    gPulseAnimated = proc.hostPlaying.load();
    channelView.setData (channels, snap, afg::Hub::get().available(), problemLv, problemTool, proc.sortChannels.load());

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

    spectrum.setData (target, report, snap, proc.sampleRate());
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
    g.drawText (juce::String::fromUTF8 ("STIL-PROFIL"), profileBox.getX(), 10, 140, 14, juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("KLINGEN WIE"), targetBox.getX(), 10, 140, 14, juce::Justification::centredLeft);

    // Ähnlichkeit
    {
        auto r = juce::Rectangle<int> (getWidth() - 176, 6, 160, 52);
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
        drawPanelTitle (g, rightArea.reduced (14, 0).removeFromTop (34).withTrimmedRight (192),
                        proc.activeTab == MasterTab ? juce::String::fromUTF8 ("MASTER: SCHRITTE") : juce::String::fromUTF8 ("MIX: SCHRITTE"));
        if (! ideaArea.isEmpty())
        {
            g.setColour (line);
            g.drawHorizontalLine (ideaArea.getY() - 5, (float) ideaArea.getX(), (float) ideaArea.getRight());
        }
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText (juce::String::fromUTF8 ("Setze: merkt die Stelle im Referenzsong"), markerSet[0].getX(), markerSet[0].getY() - 16, leftArea.getWidth() - 28, 14, juce::Justification::centredLeft);
        g.drawText (juce::String::fromUTF8 ("Zu: springt im Referenzsong dorthin"), markerJump[0].getX(), markerJump[0].getY() - 16, leftArea.getWidth() - 28, 14, juce::Justification::centredLeft);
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
            const int nPasses = (int) proc.getPasses().size();
            const juce::String passText = usingFrozen ? juce::String::fromUTF8 ("Durchlauf ") + juce::String (nPasses) + juce::String::fromUTF8 (" (eingefroren) · ")
                                                      : (nPasses > 0 ? juce::String::fromUTF8 ("Läuft · ") : juce::String());
            g.drawText (ok ? passText + juce::String::fromUTF8 ("gemessen: ") + juce::String ((int) snap.durationSec) + " s"
                           : juce::String::fromUTF8 ("Noch keine Messung"),
                        stepBackButton.getX() - 330, stepBackButton.getY(), 320, stepBackButton.getHeight(), juce::Justification::centredRight);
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
            line1 (juce::String::fromUTF8 ("Rollen gelernt: ") + juce::String ((int) p.roleStats.size())
                   + (p.roleStats.empty() ? juce::String::fromUTF8 (" (\"Mix als Vorbild aufnehmen\")") : juce::String()));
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

}

void AbbassyEditor::paintOverChildren (juce::Graphics& g)
{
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
    headerArea = r.removeFromTop (94);
    leftW = juce::jlimit (220, 420, leftW);
    rightW = juce::jlimit (280, 560, rightW);
    leftArea = r.removeFromLeft (leftW);
    rightArea = r.removeFromRight (rightW);
    centerArea = r;

    // Kopfzeile
    {
        int x = 250;
        const int mw[5] = { 54, 68, 66, 66, 58 };
        for (int g = 0; g < 5; ++g)
        {
            mainButtons[g].setBounds (x, 16, mw[g], 32);
            x += mw[g] + 6;
        }
        // Unterreiter: zweite Zeile unter den Hauptreitern
        {
            int sx = 250;
            const int sw[kNumTabs] = { 60, 76, 70, 70, 90, 66, 60, 84, 120, 70 };
            for (auto t : tabsOfGroup (groupOf (proc.activeTab)))
            {
                tabButtons[t].setBounds (sx, 64, sw[t], 26);
                sx += sw[t] + 6;
            }
        }
        const int mainEnd = x;
        // rechts: [Stil-Profil] [Klingen wie] [?] [Nähe zu deinem Sound]
        helpButton.setBounds (getWidth() - 176 - 34, 26, 30, 28);
        const int right = getWidth() - 176 - 34 - 18;
        const int avail = right - mainEnd - 8;                       // Platz zwischen Reitern und dem "?"
        const int tW = juce::jlimit (110, 196, (int) ((avail - 28) * 0.57f));
        const int pW = juce::jlimit (90, 150, avail - 28 - tW);
        targetBox.setBounds (right - tW, 28, tW, 28);
        profileBox.setBounds (right - tW - 28 - pW, 28, pW, 28);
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
        a.removeFromTop (16);   // Beschriftung "Setze (Referenzsong)"
        auto row = a.removeFromTop (26);
        const int bw = (row.getWidth() - 3 * 6) / 4;
        for (int i = 0; i < 4; ++i) { markerSet[i].setBounds (row.removeFromLeft (bw)); row.removeFromLeft (6); }
        a.removeFromTop (4);
        a.removeFromTop (16);   // Beschriftung "Zu (Referenzsong)"
        row = a.removeFromTop (26);
        for (int i = 0; i < 4; ++i) { markerJump[i].setBounds (row.removeFromLeft (bw)); row.removeFromLeft (6); }
        a.removeFromTop (10);
        matchButton.setBounds (a.removeFromTop (24));
        a.removeFromTop (20);   // Beschriftung "Trim Referenz"
        trimSlider.setBounds (a.removeFromTop (24));
        a.removeFromTop (6);
        autoResetButton.setBounds (a.removeFromTop (24));
        a.removeFromTop (2);
        freezeButton.setBounds (a.removeFromTop (24));
        // Ideen & Vorschläge: unten links; die Trennlinie darüber lässt sich ziehen (größer = deckt untere Regler ab)
        ideaFrac = juce::jlimit (0.15f, 0.8f, ideaFrac);
        const int ideaH = juce::jlimit (110, std::max (110, leftArea.getHeight() - 150), (int) (leftArea.getHeight() * ideaFrac));
        ideaArea = juce::Rectangle<int> (leftArea.getX() + 14, leftArea.getBottom() - 8 - ideaH, leftArea.getWidth() - 28, ideaH);
        ideaBackdrop.setBounds (ideaArea);
        ideaList.setBounds (ideaArea.withTrimmedTop (22));
        splitIdeas.setBounds (ideaArea.getX(), ideaArea.getY() - 12, ideaArea.getWidth(), 12);
        ideaBackdrop.toFront (false);
        ideaList.toFront (false);
        splitIdeas.toFront (false);
    }

    // Mitte (Mix / Master)
    {
        auto c = centerArea.reduced (14, 0);
        auto top = c.removeFromTop (34);
        resetButton.setBounds (top.removeFromRight (136).reduced (0, 4));
        top.removeFromRight (6);
        stepBackButton.setBounds (top.removeFromRight (150).reduced (0, 4));
        top.removeFromRight (8);
        sortChannelsButton.setBounds (top.removeFromRight (100).reduced (0, 4));
        channelView.setBounds (c);
        helpPanel.setBounds (getLocalBounds().withTrimmedTop (headerArea.getBottom()).reduced (14, 8));
        c = centerArea.reduced (14, 0);
        c.removeFromTop (34);
        c.removeFromBottom (162);
        spectrum.setBounds (c);
    }

    // Rechts (Mix / Master)
    {
        auto c = rightArea.reduced (14, 0);
        auto head = c.removeFromTop (34);
        protocolButton.setBounds (head.removeFromRight (86).reduced (0, 5));
        head.removeFromRight (6);
        sortStepsButton.setBounds (head.removeFromRight (96).reduced (0, 5));
        c.removeFromBottom (12);
        addMixButton.setBounds (c.removeFromBottom (36).withTrimmedTop (0));
        c.removeFromBottom (10);
        protocolView.setBounds (c.withTrimmedBottom (-46).withTrimmedTop (0));
        adviceList.setBounds (c);
    }

    for (auto* o : std::initializer_list<juce::Component*> { &refPanel, &voicePanel, &laborPanel, &simPanel, &phasePanel, &learnPanel })
        o->setBounds (getLocalBounds().withTrimmedTop (headerArea.getBottom()));

    // Trennlinien zwischen den Bereichen
    splitLeft.setBounds (leftArea.getRight() - 3, headerArea.getBottom(), 7, getHeight() - headerArea.getBottom());
    splitRight.setBounds (rightArea.getX() - 3, headerArea.getBottom(), 7, getHeight() - headerArea.getBottom());

    // Profil-Reiter
    {
        auto l = leftArea.reduced (14, 0);
        l.removeFromTop (34);
        l.removeFromBottom (12);
        auto buttons = l.removeFromBottom (144);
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
        buttons.removeFromTop (8);
        auto b4 = buttons.removeFromTop (30);
        titlesButton.setBounds (b4.removeFromLeft (b4.getWidth() / 2 - 3));
        b4.removeFromLeft (6);
        dataFolderButton.setBounds (b4);

        auto c = centerArea.reduced (14, 0);
        c.removeFromTop (34);
        c.removeFromBottom (12);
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
        resetLearnedButton.setBounds (rr.removeFromBottom (48).withTrimmedBottom (12));
    }
    adviceList.resized();
}
