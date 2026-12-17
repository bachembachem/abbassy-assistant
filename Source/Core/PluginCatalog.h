#pragma once
// Welche Art von Werkzeug passt zu einem Hinweis, und welches der installierten Plugins des Nutzers kann das?
#include <string>
#include <vector>

namespace afg
{
enum class ToolKind
{
    EqParametric, EqDynamic, Compressor, ParallelCompressor, DeEsser, Gate, Sidechain, Limiter, SoftClipper,
    Imager, BassSub, BassMono, Reverb, Delay, Level, Other
};

// Namen der installierten Plugins (aus dem Ordner-Scan und der Textliste "Meine Plugins.txt").
// Die FL-Studio-eigenen Plugins gelten immer als vorhanden.
void setInstalledPlugins (const std::vector<std::string>& names);
const std::vector<std::string>& installedPlugins();
bool hasInstalledPlugin (const char* nameFragment);   // Teil des Namens, Groß-/Kleinschreibung egal

// Liest eine Textliste (ein Plugin pro Zeile, Zeilen mit # werden übersprungen)
std::vector<std::string> parsePluginList (const std::string& text);

// Beispiel: "Werkzeug: Parametrischer EQ, z. B. FabFilter Pro-Q 4"
std::string toolDescription (ToolKind kind);                  // nur die Art, z. B. "Parametrischer EQ"
std::string recommendTool (ToolKind kind);                    // Art plus passendes Plugin aus der Liste
ToolKind kindOfAdvice (const std::string& tool, const std::string& shape, const std::string& action);
} // namespace afg
