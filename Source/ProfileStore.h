#pragma once
#include <juce_core/juce_core.h>

#include "Profile.h"

// Verwaltet die Profile auf der Festplatte:
//   macOS: ~/Library/Application Support/Abbassy Assistant/Profiles/*.afgprofile
class ProfileStore
{
public:
    ProfileStore();

    juce::File directory() const;
    void reload();

    int size() const noexcept { return profiles.size(); }
    afg::Profile& get (int index) { return profiles.getReference (index).profile; }
    const afg::Profile& get (int index) const { return profiles.getReference (index).profile; }
    int indexOfName (const juce::String& name) const;

    int create (const juce::String& name);               // legt ein leeres Profil an (Name wird eindeutig gemacht)
    void save (int index);
    void remove (int index);
    int importFrom (const juce::File& file);              // -1 bei Fehler
    bool exportTo (int index, const juce::File& file) const;   // nur Messwerte, ohne Dateipfade
    int mergeProfiles (int a, int b);                           // neues Profil aus zwei Profilen, -1 bei Fehler

private:
    struct Entry
    {
        afg::Profile profile;
        juce::File file;
    };

    juce::File fileFor (const juce::String& name) const;
    juce::String uniqueName (const juce::String& wanted) const;

    juce::Array<Entry> profiles;
};
