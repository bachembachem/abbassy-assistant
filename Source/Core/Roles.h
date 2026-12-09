#pragma once
// Rollen, die ein Abbassy Connector einer Spur oder Gruppe geben kann.
// Wichtig: Die Nummern sind in gespeicherten Projekten und Profilen abgelegt. Neue Rollen nur hinten anhängen.
namespace afg
{
constexpr int kNumRoles = 28;

enum Role
{
    RoleVocal = 0, RoleBacking = 1, RoleBass = 2, RoleDrumsAll = 3, RolePercAll = 4, RoleTabla = 5, RoleHarmonium = 6,
    RoleRubab = 7, RoleAfghan = 8, RoleGuitar = 9, RolePiano = 10, RoleSynth = 11, RoleStrings = 12, RoleFx = 13,
    RoleKick = 14, RoleSnare = 15, RoleHiHat = 16, RoleToms = 17, RoleDholak = 18, RoleDhol = 19, RoleDaira = 20,
    RoleTambourine = 21, RoleDarbuka = 22, RoleConga = 23, Role808 = 24, RoleOpenHat = 25, RoleCrash = 26,
    RoleReverbReturn = 27
};

// UTF-8
inline const char* roleName (int r)
{
    static const char* const names[kNumRoles] = {
        "Stimme", "Backings / Chor", "Bass", "Schlagzeug (gesamt)", "Percussion (gesamt)", "Tabla", "Harmonium",
        "Rubab / Saiteninstrument", "Afghanische Instrumente", "Gitarre", "Piano / Keys",
        "Synth / Pads", "Streicher", "FX / Sonstiges",
        "Kick", "Snare / Clap", "Hi-Hat", "Toms", "Dholak", "Dhol", "Daira / Riq", "Tambourine / Shaker",
        "Darbuka", "Conga / Bongo", "808", "Open Hat", "Crash / Ride", "Hall / Delay (Return)" };
    return (r >= 0 && r < kNumRoles) ? names[r] : "Sonstiges";
}

// Reihenfolge und Gruppen für das Auswahlmenü
struct RoleGroup { const char* title; int roles[10]; int count; };
inline const RoleGroup* roleGroups (int& n)
{
    static const RoleGroup groups[] = {
        { "Gesang",                  { 0, 1 }, 2 },
        { "Schlagzeug",              { 3, 14, 15, 16, 25, 26, 17 }, 7 },
        { "Percussion",              { 4, 5, 18, 22, 19, 20, 21, 23 }, 8 },
        { "Bass",                    { 2, 24 }, 2 },
        { "Afghanische Instrumente", { 6, 7, 8 }, 3 },
        { "Begleitung",              { 9, 10, 11, 12 }, 4 },
        { "Effekt-Rückweg",          { 27 }, 1 },
        { "Sonstiges",               { 13 }, 1 } };
    n = (int) (sizeof (groups) / sizeof (groups[0]));
    return groups;
}

inline bool roleIsParallelCandidate (int r)
{
    return r == RoleDrumsAll || r == RolePercAll || r == RoleKick || r == RoleSnare || r == RoleToms || r == RoleDholak
        || r == RoleDhol || r == RoleDarbuka || r == RoleConga || r == RoleTabla;
}
} // namespace afg
