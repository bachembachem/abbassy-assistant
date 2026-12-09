#pragma once
// Rollen, die ein Abbassy Connector einer Spur oder Gruppe geben kann.
namespace afg
{
constexpr int kNumRoles = 14;

// UTF-8
inline const char* roleName (int r)
{
    static const char* const names[kNumRoles] = {
        "Stimme", "Backings / Chor", "Bass", "Schlagzeug", "Percussion", "Tabla", "Harmonium",
        "Rubab / Saiteninstrument", "Afghanische Instrumente", "Gitarre", "Piano / Keys",
        "Synth / Pads", "Streicher", "FX / Sonstiges" };
    return (r >= 0 && r < kNumRoles) ? names[r] : "Sonstiges";
}
} // namespace afg
