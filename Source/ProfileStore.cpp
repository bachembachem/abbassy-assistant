#include "ProfileStore.h"

#include <cmath>
#include <cstdlib>

#include "Roles.h"

ProfileStore::ProfileStore()
{
    reload();
    if (profiles.isEmpty())
    {
        // Startprofile für die drei Stile, über die wir gesprochen haben. Sie sind leer, bis Songs hinzukommen.
        for (auto* name : { "Mahali", "Mahali + westliche Drums", "Ballade" })
            save (create (name));
    }
}

namespace
{
juce::File settingsFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Abbassy Assistant")
               .getChildFile ("datenordner.txt");
}

juce::File oldProfilesDir()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Abbassy Assistant")
               .getChildFile ("Profiles");
}

const char* const readmeText =
    "Abbassy Assistant - Datenordner\n\n"
    "Messwerte/        Messwerte je Stil (.afgprofile)\n"
    "Referenzsongs/    Kopien deiner Referenzsongs, je Stil ein Unterordner\n\n"
    "Zum Mitnehmen oder Teilen: den ganzen Ordner zippen. Auf dem anderen Rechner im Plugin\n"
    "Reiter Profile > Datenordner > Anderen Ordner waehlen.\n";
}

juce::File ProfileStore::rootDirectory() const
{
    if (auto* env = std::getenv ("ABBASSY_DATA_DIR"))
        if (*env != 0)
            return juce::File (juce::String::fromUTF8 (env));

    const auto sf = settingsFile();
    if (sf.existsAsFile())
    {
        const juce::File chosen (sf.loadFileAsString().trim());
        if (chosen.getFullPathName().isNotEmpty() && chosen.isDirectory())
            return chosen;
    }
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Abbassy Assistant");
}

juce::File ProfileStore::directory() const
{
    return rootDirectory().getChildFile ("Messwerte");
}

juce::File ProfileStore::songsDirectory (const juce::String& profileName) const
{
    return rootDirectory().getChildFile ("Referenzsongs").getChildFile (juce::File::createLegalFileName (profileName));
}

juce::File ProfileStore::resolveSongPath (const std::string& stored) const
{
    if (stored.empty())
        return {};
    const juce::String s = juce::String::fromUTF8 (stored.c_str());
    if (juce::File::isAbsolutePath (s))
        return juce::File (s);
    return rootDirectory().getChildFile (s);
}

std::string ProfileStore::storedSongPath (const juce::File& file) const
{
    const auto root = rootDirectory();
    if (file.isAChildOf (root))
        return file.getRelativePathFrom (root).replaceCharacter ('\\', '/').toStdString();
    return file.getFullPathName().toStdString();
}

juce::File ProfileStore::copyIntoFolder (const juce::File& source, const juce::File& destDir)
{
    destDir.createDirectory();
    if (source.getParentDirectory() == destDir)
        return source;
    auto target = destDir.getChildFile (source.getFileName());
    for (int n = 2; target.exists(); ++n)
        target = destDir.getChildFile (source.getFileNameWithoutExtension() + " " + juce::String (n) + source.getFileExtension());
    return source.copyFileTo (target) ? target : juce::File();
}

bool ProfileStore::setRootDirectory (const juce::File& newRoot)
{
    if (! newRoot.createDirectory().wasOk() || ! newRoot.isDirectory())
        return false;
    const auto sf = settingsFile();
    sf.getParentDirectory().createDirectory();
    if (! sf.replaceWithText (newRoot.getFullPathName(), false, false, "\n"))
        return false;

    // Hat der neue Ordner noch keine Messwerte, nehmen wir die aktuellen mit.
    const auto target = newRoot.getChildFile ("Messwerte");
    if (target.findChildFiles (juce::File::findFiles, false, "*.afgprofile").isEmpty())
    {
        target.createDirectory();
        for (int i = 0; i < profiles.size(); ++i)
        {
            auto& e = profiles.getReference (i);
            e.file = target.getChildFile (juce::File::createLegalFileName (juce::String (e.profile.name))).withFileExtension ("afgprofile");
            e.file.replaceWithText (juce::String (e.profile.serialise()), false, false, "\n");
        }
    }
    reload();
    return true;
}

juce::File ProfileStore::fileFor (const juce::String& name) const
{
    return directory().getChildFile (juce::File::createLegalFileName (name)).withFileExtension ("afgprofile");
}

void ProfileStore::reload()
{
    profiles.clear();
    directory().createDirectory();
    rootDirectory().getChildFile ("Referenzsongs").createDirectory();
    const auto readme = rootDirectory().getChildFile ("LIES MICH.txt");
    if (! readme.existsAsFile())
        readme.replaceWithText (readmeText, false, false, "\n");

    // Übernahme aus der alten Ablage (vor 1.5.0): einmalig kopieren, wenn der neue Ordner noch leer ist.
    if (directory().findChildFiles (juce::File::findFiles, false, "*.afgprofile").isEmpty())
        for (auto& old : oldProfilesDir().findChildFiles (juce::File::findFiles, false, "*.afgprofile"))
            old.copyFileTo (directory().getChildFile (old.getFileName()));

    auto files = directory().findChildFiles (juce::File::findFiles, false, "*.afgprofile");
    files.sort();
    for (auto& f : files)
    {
        Entry e;
        if (afg::Profile::parse (f.loadFileAsString().toStdString(), e.profile))
        {
            e.file = f;
            profiles.add (std::move (e));
        }
    }
}

int ProfileStore::indexOfName (const juce::String& name) const
{
    for (int i = 0; i < profiles.size(); ++i)
        if (juce::String (profiles.getReference (i).profile.name) == name)
            return i;
    return -1;
}

juce::String ProfileStore::uniqueName (const juce::String& wanted) const
{
    auto base = wanted.trim();
    if (base.isEmpty())
        base = "Neues Profil";
    auto name = base;
    for (int n = 2; indexOfName (name) >= 0; ++n)
        name = base + " " + juce::String (n);
    return name;
}

int ProfileStore::create (const juce::String& name)
{
    Entry e;
    e.profile.name = uniqueName (name).toStdString();
    e.file = fileFor (juce::String (e.profile.name));
    songsDirectory (juce::String (e.profile.name)).createDirectory();
    profiles.add (std::move (e));
    return profiles.size() - 1;
}

void ProfileStore::save (int index)
{
    if (! juce::isPositiveAndBelow (index, profiles.size()))
        return;
    auto& e = profiles.getReference (index);
    directory().createDirectory();
    songsDirectory (juce::String (e.profile.name)).createDirectory();
    e.file = fileFor (juce::String (e.profile.name));
    e.file.replaceWithText (juce::String (e.profile.serialise()), false, false, "\n");
    exportMarkdown (index);
}

juce::File ProfileStore::notesDirectory() const { return rootDirectory().getChildFile ("Notizen"); }

// Lesbare Fassung jedes Stils für Obsidian und zum Weitergeben: Notiz, Referenzen mit Zweck, Vorher/Nachher, Instrumente
void ProfileStore::exportMarkdown (int index) const
{
    if (! juce::isPositiveAndBelow (index, profiles.size()))
        return;
    const auto& p = profiles.getReference (index).profile;
    auto u = [] (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); };
    const char* purposes[3] = { "Gesamt", "Beat", "Stimme" };
    juce::String md;
    md << "# " << u (p.name) << "\n\n";
    if (! p.author.empty()) md << "Autor: " << u (p.author) << "\n\n";
    if (! p.description.empty()) md << u (p.description) << "\n\n";
    md << "## Notiz zum Stil\n\n" << (p.note.empty() ? juce::String ("(noch leer)") : u (p.note)) << "\n\n";
    md << "## Referenzen\n\n";
    for (auto& s : p.songs)
        md << "- " << (s.favorite ? "★ " : "") << u (s.name) << " | Zweck: " << purposes[juce::jlimit (0, 2, s.purpose)]
           << " | Art: " << (s.kind == afg::KindMaster ? "Mastering" : "Mix")
           << (s.tag.empty() ? juce::String() : " | Merkmal: " + u (s.tag))
           << " | " << juce::String (s.snap.lufs, 1) << " LUFS, Breite " << juce::String ((int) std::lround (s.snap.widthPct)) << " %\n";
    if (! p.pairs.empty())
    {
        const auto pl = p.pairLearning();
        md << "\n## Vorher/Nachher\n\n";
        for (auto& q : p.pairs)
            md << "- " << u (q.name) << ": " << juce::String (q.before.snap.lufs, 1) << " → " << juce::String (q.after.snap.lufs, 1) << " LUFS\n";
        md << "\nGelernt (Schnitt aus " << pl.count << " Paaren): Lautheit " << juce::String (pl.dLufs, 1) << " dB, Spitze " << juce::String (pl.dTruePeak, 1)
           << " dB, Breite " << juce::String ((int) std::lround (pl.dWidth)) << " Prozentpunkte; Spektrum Tiefbass " << juce::String (pl.dGroup[0], 1) << ", untere Mitten "
           << juce::String (pl.dGroup[1], 1) << ", Mitten " << juce::String (pl.dGroup[2], 1) << ", Höhen " << juce::String (pl.dGroup[3], 1) << " dB.\n";
    }
    if (! p.instruments.empty())
    {
        md << "\n## Instrumente aus Referenzen\n\n";
        for (auto& i : p.instruments)
            md << "- " << afg::roleName (i.role) << ": " << u (i.name) << " (Spitze minus Lautheit " << juce::String (i.plr, 1) << " dB)\n";
    }
    notesDirectory().createDirectory();
    notesDirectory().getChildFile (juce::File::createLegalFileName (juce::String (p.name)) + ".md").replaceWithText (md, false, false, "\n");
}

void ProfileStore::remove (int index)
{
    if (! juce::isPositiveAndBelow (index, profiles.size()))
        return;
    profiles.getReference (index).file.deleteFile();
    profiles.remove (index);
}

int ProfileStore::importFrom (const juce::File& file)
{
    Entry e;
    if (! afg::Profile::parse (file.loadFileAsString().toStdString(), e.profile))
        return -1;
    e.profile.name = uniqueName (juce::String (e.profile.name)).toStdString();
    for (auto& song : e.profile.songs)
        if (song.from.empty())
            song.from = e.profile.author;
    profiles.add (std::move (e));
    const int idx = profiles.size() - 1;
    save (idx);
    return idx;
}

bool ProfileStore::exportTo (int index, const juce::File& file) const
{
    if (! juce::isPositiveAndBelow (index, profiles.size()))
        return false;
    return file.replaceWithText (juce::String (profiles.getReference (index).profile.serialise (true)), false, false, "\n");
}

int ProfileStore::mergeProfiles (int a, int b)
{
    if (! juce::isPositiveAndBelow (a, profiles.size()) || ! juce::isPositiveAndBelow (b, profiles.size()) || a == b)
        return -1;
    Entry e;
    const auto& pa = profiles.getReference (a).profile;
    const auto& pb = profiles.getReference (b).profile;
    e.profile = afg::Profile::merge (pa, pb, uniqueName (juce::String (pa.name) + " + " + juce::String (pb.name)).toStdString());
    profiles.add (std::move (e));
    const int idx = profiles.size() - 1;
    save (idx);
    return idx;
}
