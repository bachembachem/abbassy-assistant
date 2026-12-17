#include "PluginCatalog.h"

#include <algorithm>
#include <cctype>

namespace afg
{
namespace
{
std::vector<std::string> gInstalled;

std::string lower (std::string s)
{
    for (auto& c : s)
        c = (char) std::tolower ((unsigned char) c);
    return s;
}

struct Candidate { const char* match; const char* display; };

struct Entry
{
    ToolKind kind;
    const char* type;
    std::vector<Candidate> candidates;   // bevorzugte zuerst
    const char* stock;                   // FL-Studio-eigenes Plugin als Rückfall (immer vorhanden)
};

const std::vector<Entry>& catalog()
{
    static const std::vector<Entry> c = {
        { ToolKind::EqParametric, "Parametrischer EQ",
          { { "pro-q 4", "FabFilter Pro-Q 4" }, { "pro-q 3", "FabFilter Pro-Q 3" }, { "pro-q", "FabFilter Pro-Q" }, { "ssl", "SSL EQ" } },
          "Fruity Parametric EQ 2" },
        { ToolKind::EqDynamic, "Dynamischer EQ",
          { { "pro-q 4", "FabFilter Pro-Q 4 (Band auf \"Dynamic\")" }, { "pro-q 3", "FabFilter Pro-Q 3 (Band auf \"Dynamic\")" }, { "pro-mb", "FabFilter Pro-MB" } },
          "Fruity Multiband Compressor" },
        { ToolKind::Compressor, "Kompressor",
          { { "pro-c 2", "FabFilter Pro-C 2" }, { "pro-c", "FabFilter Pro-C" }, { "ssl", "SSL Kompressor" } },
          "Fruity Compressor" },
        { ToolKind::ParallelCompressor, "Kompressor mit Mix-Regler (Parallel)",
          { { "pro-c 2", "FabFilter Pro-C 2 (Regler \"Mix\")" }, { "pro-c", "FabFilter Pro-C (Regler \"Mix\")" } },
          "Fruity Compressor auf einem Send" },
        { ToolKind::DeEsser, "De-Esser",
          { { "pro-ds", "FabFilter Pro-DS" }, { "butch vig", "Waves Butch Vig Vocals (De-Esser)" } },
          "Fruity Parametric EQ 2 (dynamisch per Automation)" },
        { ToolKind::Gate, "Gate",
          { { "c1", "Waves C1 Gate" }, { "pro-g", "FabFilter Pro-G" } },
          "Fruity Limiter (Gate-Teil)" },
        { ToolKind::Sidechain, "Kompressor mit Sidechain",
          { { "pro-c 2", "FabFilter Pro-C 2 (Sidechain-Eingang)" }, { "fruity limiter", "Fruity Limiter (Sidechain)" } },
          "Fruity Limiter (Sidechain)" },
        { ToolKind::Limiter, "Limiter",
          { { "pro-l", "FabFilter Pro-L 2" }, { "ozone", "iZotope Ozone (Maximizer)" }, { "l2", "Waves L2" } },
          "Fruity Limiter" },
        { ToolKind::SoftClipper, "Soft-Clipper / Sättigung",
          { { "ozone", "iZotope Ozone (Maximizer)" }, { "saturn", "FabFilter Saturn" } },
          "Fruity Soft Clipper" },
        { ToolKind::Imager, "Stereo-Imager",
          { { "s1", "Waves S1 Stereo Imager" }, { "ozone", "iZotope Ozone (Imager)" }, { "doubler", "Waves Doubler" } },
          "Fruity Stereo Shaper" },
        { ToolKind::BassSub, "Bass- und Sub-Verstärker",
          { { "loair", "Waves LoAir" }, { "r bass", "Waves R-Bass" }, { "rbass", "Waves R-Bass" } },
          "Fruity Parametric EQ 2 (Low-Shelf)" },
        { ToolKind::BassMono, "Multiband-Stereo (Bass mono, Höhen breiter)",
          { { "multipass", "Kilohertz Multipass" }, { "ozone", "iZotope Ozone (Imager, Bänder)" } },
          "Fruity Stereo Shaper" },
        { ToolKind::Reverb, "Hall",
          { { "rverb", "Waves R-Verb" }, { "r-verb", "Waves R-Verb" }, { "pro-r", "FabFilter Pro-R" } },
          "Fruity Reverb 2" },
        { ToolKind::Delay, "Delay",
          { { "h-delay", "Waves H-Delay" }, { "delay", "Delay-Plugin" } },
          "Fruity Delay 3" },
        { ToolKind::Level, "Pegel", {}, "Pegel-Regler im Abbassy Connector" },
        { ToolKind::Other, "", {}, "" } };
    return c;
}

const Entry& entryFor (ToolKind k)
{
    for (auto& e : catalog())
        if (e.kind == k)
            return e;
    return catalog().back();
}

bool installedContains (const char* match)
{
    const auto m = lower (match);
    for (auto& n : gInstalled)
        if (lower (n).find (m) != std::string::npos)
            return true;
    return false;
}
} // namespace

void setInstalledPlugins (const std::vector<std::string>& names) { gInstalled = names; }
const std::vector<std::string>& installedPlugins() { return gInstalled; }
bool hasInstalledPlugin (const char* f) { return installedContains (f); }

std::vector<std::string> parsePluginList (const std::string& text)
{
    std::vector<std::string> out;
    std::string line;
    for (size_t i = 0; i <= text.size(); ++i)
    {
        if (i == text.size() || text[i] == '\n')
        {
            while (! line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
                line.pop_back();
            size_t s = 0;
            while (s < line.size() && (line[s] == ' ' || line[s] == '\t'))
                ++s;
            line = line.substr (s);
            if (! line.empty() && line[0] != '#')
                out.push_back (line);
            line.clear();
        }
        else
            line += text[i];
    }
    return out;
}

std::string toolDescription (ToolKind kind)
{
    return entryFor (kind).type;
}

namespace
{
// Gute Plugins, die der Nutzer vielleicht nicht besitzt (nur Hinweis, nie Voraussetzung)
struct Extra { ToolKind kind; const char* match; const char* display; };
const Extra kExtras[] = {
    { ToolKind::Reverb, "valhalla", "Valhalla Room oder VintageVerb" },
    { ToolKind::Delay, "valhalla", "Valhalla Delay" },
    { ToolKind::Compressor, "cla-76", "Waves CLA-76" },
    { ToolKind::ParallelCompressor, "pro-c", "FabFilter Pro-C 2 (Regler Mix)" },
    { ToolKind::EqParametric, "pro-q", "FabFilter Pro-Q 4" },
    { ToolKind::Limiter, "pro-l", "FabFilter Pro-L 2" },
    { ToolKind::SoftClipper, "saturn", "FabFilter Saturn 2" },
    { ToolKind::Imager, "s1", "Waves S1 Stereo Imager" },
    { ToolKind::BassMono, "multipass", "Kilohertz Multipass" },
    { ToolKind::Sidechain, "pro-c", "FabFilter Pro-C 2 (Sidechain-Eingang)" },
};
}

std::string recommendTool (ToolKind kind)
{
    const auto& e = entryFor (kind);
    if (e.type[0] == 0)
        return {};
    if (kind == ToolKind::Level)
        return "Werkzeug: Pegel-Regler im Abbassy Connector";
    std::string main;
    for (auto& c : e.candidates)
        if (installedContains (c.match)) { main = std::string ("Werkzeug: ") + e.type + ", z. B. " + c.display; break; }
    if (main.empty())
        main = std::string ("Werkzeug: ") + e.type + ", z. B. " + e.stock + " (FL Studio)";
    for (auto& x : kExtras)
        if (x.kind == kind && ! installedContains (x.match))
        {
            main += std::string ("  ·  Alternative (nicht in deiner Liste): ") + x.display;
            break;
        }
    return main;
}

ToolKind kindOfAdvice (const std::string& tool, const std::string& shape, const std::string& action)
{
    if (tool == "EQ" || ! shape.empty())
        return ToolKind::EqParametric;
    if (tool == "Kompressor") return ToolKind::Compressor;
    if (tool == "Parallel-Kompressor") return ToolKind::ParallelCompressor;
    if (tool == "Sidechain") return ToolKind::Sidechain;
    if (tool == "Limiter") return ToolKind::Limiter;
    if (tool == "Pegel") return ToolKind::Level;
    if (tool == "Hall / Delay")
        return action.find ("Delay") != std::string::npos && action.find ("Hall") == std::string::npos ? ToolKind::Delay : ToolKind::Reverb;
    if (tool == "Stereo") return ToolKind::Imager;
    if (tool == "De-Esser") return ToolKind::DeEsser;
    if (tool == "Dynamischer EQ") return ToolKind::EqDynamic;
    if (tool == "Bass mono") return ToolKind::BassMono;
    return ToolKind::Other;
}
} // namespace afg
