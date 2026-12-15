#pragma once
#include <juce_core/juce_core.h>

#include "Profile.h"

// Verwaltet die Profile auf der Festplatte. Alles liegt in EINEM Datenordner (Standard: Dokumente/Abbassy Assistant,
// änderbar; Umgebungsvariable ABBASSY_DATA_DIR überschreibt ihn):
//   <Datenordner>/Messwerte/<Stil>.afgprofile        Messwerte je Stil
//   <Datenordner>/Referenzsongs/<Stil>/<Song>.wav    Kopien der Referenzsongs je Stil
// Der ganze Ordner kann gezippt und auf einem anderen Rechner wieder ausgewählt werden.
class ProfileStore
{
public:
    ProfileStore();

    juce::File directory() const;                        // <Datenordner>/Messwerte
    juce::File rootDirectory() const;                    // der Datenordner
    juce::File songsDirectory (const juce::String& profileName) const;   // <Datenordner>/Referenzsongs/<Stil>
    bool setRootDirectory (const juce::File& newRoot);   // wechselt den Datenordner (kopiert die aktuellen Messwerte mit, falls neu/leer)
    juce::File resolveSongPath (const std::string& stored) const;        // relativ zum Datenordner oder absolut; leer = nicht gefunden
    std::string storedSongPath (const juce::File& file) const;           // relativ, wenn die Datei im Datenordner liegt
    static juce::File copyIntoFolder (const juce::File& source, const juce::File& destDir);  // Kopie mit eindeutigem Namen
    juce::File notesDirectory() const;                   // <Datenordner>/Notizen (lesbare Markdown-Dateien je Stil)
    void exportMarkdown (int index) const;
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
