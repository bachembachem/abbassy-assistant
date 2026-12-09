#pragma once
// Rollen, die ein Abbassy Connector einer Spur oder Gruppe geben kann.
// Wichtig: Die Nummern 0..13 sind in gespeicherten Projekten abgelegt. Neue Rollen nur hinten anhängen.
namespace afg
{
constexpr int kNumRoles = 22;

// UTF-8
inline const char* roleName (int r)
{
    static const char* const names[kNumRoles] = {
        "Stimme", "Backings / Chor", "Bass", "Schlagzeug (gesamt)", "Percussion (gesamt)", "Tabla", "Harmonium",
        "Rubab / Saiteninstrument", "Afghanische Instrumente", "Gitarre", "Piano / Keys",
        "Synth / Pads", "Streicher", "FX / Sonstiges",
        "Kick", "Snare / Clap", "Hi-Hat / Becken", "Toms", "Dholak / Darbuka", "Dhol", "Daira / Riq", "Tambourine / Shaker" };
    return (r >= 0 && r < kNumRoles) ? names[r] : "Sonstiges";
}

// Reihenfolge und Gruppen für das Auswahlmenü
struct RoleGroup { const char* title; int roles[8]; int count; };
inline const RoleGroup* roleGroups (int& n)
{
    static const RoleGroup groups[] = {
        { "Gesang",                  { 0, 1 }, 2 },
        { "Schlagzeug",              { 3, 14, 15, 16, 17 }, 5 },
        { "Percussion",              { 4, 5, 18, 19, 20, 21 }, 6 },
        { "Bass",                    { 2 }, 1 },
        { "Afghanische Instrumente", { 6, 7, 8 }, 3 },
        { "Begleitung",              { 9, 10, 11, 12 }, 4 },
        { "Sonstiges",               { 13 }, 1 } };
    n = (int) (sizeof (groups) / sizeof (groups[0]));
    return groups;
}
} // namespace afg
