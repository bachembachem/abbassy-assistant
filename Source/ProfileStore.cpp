#include "ProfileStore.h"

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

juce::File ProfileStore::directory() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Abbassy Assistant")
               .getChildFile ("Profiles");
}

juce::File ProfileStore::fileFor (const juce::String& name) const
{
    return directory().getChildFile (juce::File::createLegalFileName (name)).withFileExtension ("afgprofile");
}

void ProfileStore::reload()
{
    profiles.clear();
    directory().createDirectory();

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
    profiles.add (std::move (e));
    return profiles.size() - 1;
}

void ProfileStore::save (int index)
{
    if (! juce::isPositiveAndBelow (index, profiles.size()))
        return;
    auto& e = profiles.getReference (index);
    directory().createDirectory();
    e.file = fileFor (juce::String (e.profile.name));
    e.file.replaceWithText (juce::String (e.profile.serialise()), false, false, "\n");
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
