#include "PluginEditor.h"
#include "Roles.h"

using namespace ui;

namespace
{
juce::String U (const char* s) { return juce::String::fromUTF8 (s); }
juce::String utf8s (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
} // namespace

//==============================================================================
// Hilfe
std::vector<HelpTopic> abbassyHelpTopics()
{
    std::vector<HelpTopic> t;
    auto add = [&] (const char* title, const char* body) { t.push_back ({ U (title), U (body) }); };

    add ("Wo kommen die Plugins hin?",
         "Abbassy Assistant: auf den Master (Mixer-Spur \"Master\"), am besten ans ENDE der Effektkette, also nach EQ, Kompressor und Limiter. "
         "Dann misst er genau das, was du später exportierst, und der A/B-Vergleich mit der Referenz klingt wie der fertige Song.\n\n"
         "Abbassy Connector: auf jede Spur oder Gruppe, die du messen lassen willst, ebenfalls ans ENDE der Effektkette dieser Spur. "
         "Er misst dann das Signal, das tatsächlich in den Mix geht. Gib ihm im Plugin die passende Rolle (Stimme, Kick, Tabla, ...).\n\n"
         "Wichtig: Beide Plugins müssen dieselbe Version haben. Nach einem Update immer beide ersetzen.");
    add ("Pegel-Regler im Connector",
         "Der Fader im FL-Mixer sitzt hinter allen Plugins der Spur. Deshalb hat der Connector einen eigenen Pegel-Regler (Bereich -24 bis +12 dB). "
         "Bei 0 dB bleibt das Signal unverändert. Die Hinweise nennen oft den Zielwert für diesen Regler. Weil der Connector das Signal nach dem Regler misst, siehst du sofort die Wirkung.");
    add ("Messung und Hinweise",
         "Die ersten Hinweise kommen nach etwa 25 Sekunden Wiedergabe. Danach misst das Plugin laufend weiter. Die Hinweise beruhen auf dem Durchschnitt der letzten 60 Sekunden, nichts wird gelöscht oder neu begonnen. "
         "\"Alles zurücksetzen\" beginnt bewusst von vorn. In der Frequenzkurve zeigt die helle Fläche \"Jetzt (live)\", die kräftige Linie ist der 60-Sekunden-Durchschnitt.\n\n"
         "Jeder Hinweis nennt, warum. Das (i) zeigt die ausführliche Begründung. Die farbige Zeile ist die Einstellung, die du direkt am Plugin einträgst. "
         "Bei Kompressoren stehen Threshold, Ratio, Attack, Release, Knee und Makeup dabei (bei Parallel-Kompression auch der Anteil).");
    add ("Ruhige Vorschläge und Einfrieren",
         "Ein Vorschlag erscheint erst, wenn er etwa 12 Sekunden stabil gemessen wurde, und bleibt danach stehen (bis zu 60 Sekunden, auch wenn die Messung kurz schwankt). "
         "Mit \"Vorschläge einfrieren\" (links unten) hältst du die Liste ganz an.\n\n"
         "Die Kurven im Frequenzbild kannst du ausschalten: einfach auf Zielbereich, Dein Mix oder Jetzt (live) in der Legende klicken. "
         "Wenn das Lied gestoppt ist, hört das Pulsieren auf und die roten Markierungen bleiben ruhig stehen.");
    add ("Wichtigkeit und Sortieren",
         "Jede Karte trägt oben rechts einen Marker: dringend (rot), mittel (orange) oder kann warten (grau). Er zeigt, wie weit dein Mix an dieser Stelle von deinem Ziel liegt.\n\n"
         "Über \"Sortieren\" bei den Nächsten Schritten wählst du: Wichtigste zuerst oder Reihenfolge wie zuvor (ruhig, nichts springt). "
         "Im Reiter Kanäle: wichtigste zuerst (Problemkanäle oben), wie im Mixer, oder \"passt schon\" zuerst. "
         "Mit \"Als Standard merken\" im selben Menü gilt deine Wahl auch für neue Projekte.");
    add ("Werkzeug-Empfehlung (Plugins)",
         "Unter der farbigen Einstellung steht, welche Art von Werkzeug du brauchst (z. B. parametrischer EQ, dynamischer EQ, Kompressor mit Sidechain) und ein passendes Plugin aus deiner Liste.\n\n"
         "Die Liste entsteht aus zwei Quellen: einem Scan der Plugin-Ordner auf dem Mac (VST3 und AU) und der Textdatei \"Meine Plugins.txt\" im Datenordner. "
         "Einzelne Waves-Plugins sieht der Scan nicht (sie stecken in \"WaveShell\"), deshalb stehen sie in der Textdatei. "
         "Öffne sie im Reiter Referenzen über \"Meine Plugins bearbeiten\", ergänze deine Plugins (z. B. SSL) und speichere. Danach schlägt der Assistant sie vor.\n\n"
         "Plugins in fremden Plugins einstellen kann Abbassy nicht, das erlaubt FL Studio nicht. Du trägst die Werte selbst ein.");
    add ("Setze / Zu (Marker 1 bis 4)",
         "Das gilt für den REFERENZSONG, den du im Player links geladen hast.\n\n"
         "Setze 1 bis 4 merkt sich die Stelle, an der der Referenzsong gerade steht (z. B. der Refrain). Zu 1 bis 4 springt zu der gemerkten Stelle. "
         "Mit Marker 1 und 2 kannst du einen Bereich als Loop abspielen. FL Studio selbst kann das Plugin nicht steuern: Den eigenen Song musst du in FL Studio an die passende Stelle setzen.");
    add ("Erledigt, Nicht mein Stil, Protokoll",
         "Erledigt blendet den Hinweis aus. Nicht mein Stil blendet ihn aus und macht das Plugin in diesem Frequenzbereich toleranter. "
         "Im Protokoll (Knopf neben der Überschrift) steht beides mit Uhrzeit. Mit Rückgängig kommt der Hinweis zurück und der Lerneffekt wird zurückgenommen. "
         "Das Protokoll gehört zum Projekt: ein neues Projekt beginnt leer.");
    add ("Mix als Vorbild aufnehmen",
         "Wenn dir ein Mix gefällt: ganz abspielen, dann \"Mix als Vorbild aufnehmen\". Das Profil merkt sich den Gesamtklang und, wenn Connectors verbunden sind, "
         "auch Pegel, Klangfarbe und Dynamik je Rolle (Kick, Snare, Stimme, ...). Danach kann der Assistant sagen, wenn zum Beispiel die Kick 2 dB zu leise ist.");
    add ("Rot pulsierende Kanäle",
         "Im Reiter Kanäle und im Connector-Fenster pulsiert ein Kanal sanft rot, wenn ein offener Hinweis diesen Kanal betrifft.");
    add ("Ideen & Vorschläge (unten links)",
         "Hier stehen Sidechain-Vorschläge (z. B. Kick gegen Bass), Hall/Delay-Tipps und Zeitwerte nach Tempo. Das ist keine künstliche Intelligenz, sondern Regeln, "
         "die mit deinen gemessenen Kanälen und deinen Vorbild-Mixen arbeiten.");
    add ("Referenzen mit Zweck",
         "Im Reiter Referenzen legst du je Song fest, wofür er zählt: Gesamt (ganzer Klang), Beat (nur Tiefen und Rhythmus, bis etwa 400 Hz) oder Stimme (nur die Stimme wird verglichen). "
         "Dazu die Art: Mix-Referenz oder Mastering-Referenz (Lautheit, Dynamik und Breite kommen bevorzugt aus Mastering-Referenzen). "
         "Mit dem Stern markierst du Lieblinge. Das Merkmal ist frei, z. B. \"traditionell\" oder \"traditionell + westlich\".\n\n"
         "Tipp: Gibt es einen Stem (nur Stimme oder nur Beat), lade ihn, das ist genauer als der ganze Song.");
    add ("Vorher / Nachher",
         "Hier legst du Paare an: dein eigener Mix und die fertige Fassung vom Mixing- oder Mastering-Ingenieur. Der Assistant misst beide und lernt, "
         "was der Ingenieur verändert hat: Lautheit, Spitzen, Breite und die Klangfarbe in vier Bereichen (Tiefbass, untere Mitten, Mitten, Höhen). "
         "Daraus entstehen Master-Ideen, z. B. \"Höhen anheben\". Je mehr Paare, desto verlässlicher. Alles bleibt auf deinem Rechner.");
    add ("Stimme gegen Mix",
         "Im Reiter Stimme prüft der Assistant laufend, wie die Stimme im Mix sitzt: Liegt sie im Bereich 2 bis 5 kHz unter dem Rest, wird sie verdeckt (maskiert) und klingt hinten oder aufgesetzt. "
         "Dann nennt er, welche Spuren ihr dort im Weg sind, und schlägt einen dynamischen EQ vor, der nur absenkt, solange die Stimme singt.\n\n"
         "Hast du eine Stimmen-Referenz (Zweck: Stimme), vergleicht er zusätzlich Präsenz, Glanz und Körper der Stimme mit ihr. "
         "Dafür muss auf der Stimmenspur ein Connector mit der Rolle Stimme sitzen.");
    add ("Instrument aus Referenz übernehmen",
         "Beispiel Klavier: Lade einen Stem (nur das Klavier) oder den Song, wähle die Rolle, und der Assistant misst Klangfarbe und Dynamik. "
         "Danach vergleicht er dein Klavier im Mix mit diesem Vorbild und nennt Werkzeug und Werte. Du trägst sie selbst ein, "
         "denn fremde Plugins kann Abbassy in FL Studio nicht automatisch einstellen.");
    add ("Notiz zum Stil und Datenordner",
         "Im Reiter Referenzen (oder per Doppelklick auf einen Stil im Reiter Profile) schreibst du frei auf, was bei diesem Stil wichtig ist, "
         "z. B. bei Mahali: Tabla und Dholak vorne, Bass trifft härter. Die Notiz liegt im Profil (Datenordner/Messwerte) und zusätzlich als lesbare Markdown-Datei "
         "(Datenordner/Notizen), die du in Obsidian öffnen oder weitergeben kannst.");
    add ("Labor (Test)",
         "Das Labor macht Arrangement-Vorschläge nach festen Regeln aus der Lautstärke deines Songs, mit Zeitmarke und Begründung: "
         "ein Aufbau vor einem lauten Einsatz (Reverse-Hall, Riser), eine kurze Pause davor oder weniger Elemente in langen gleichförmigen Strecken. "
         "Das ist ein Test und keine künstliche Intelligenz. Spiele den Song einmal ab Anfang bis Ende, dann stehen die Ideen da.");
    add ("Profile teilen",
         "Der Export enthält nur Messwerte und die Songtitel, kein Audio und keine Dateipfade. \"Titelliste\" kopiert alle Titel des Profils oder speichert sie als Textdatei. "
         "Der ganze Datenordner kann gezippt und auf einem anderen Rechner wieder ausgewählt werden.");
    add ("Durchläufe: einfrieren und vergleichen",
         "Ein Durchlauf endet, wenn du in FL Studio stoppst, wenn der Song etwa 10 Sekunden still ist oder wenn er wieder von vorn startet. Dann friert der Stand ein: Hinweise und Werte bleiben stehen, auch wenn du das Fenster schließt und wieder öffnest, bis der nächste Durchlauf genug Daten hat. "
         "Während des Abspielens siehst du die Hinweise live; sortiert wird erst am Ende eines Durchlaufs.\n\n"
         "Ab dem zweiten Durchlauf steht auf jeder Karte, ob der Punkt neu ist, noch da ist, besser oder schlechter geworden ist. Für ein aussagekräftiges Ergebnis spiele mindestens etwa 1:30 Minuten. "
         "\"Einen Schritt zurück\" verwirft den letzten Durchlauf, \"Alles zurücksetzen\" vergisst alle Durchläufe dieses Songs und beginnt einen neuen Song im Lernprotokoll.\n\n"
         "Grenze: Das Tool sieht nur das Ergebnis im Master oder Kanal, nicht die Reglerstellung in deinem EQ.");
    add ("Erledigt, Nah dran, Nicht mein Stil",
         "Erledigt: der Hinweis verschwindet. Nicht mein Stil: er verschwindet und das Tool lernt, dort toleranter zu sein. "
         "Nah dran: die Karte bleibt sichtbar. Du wählst, was noch nicht passt (zu laut, zu leise, noch zu spitz, zu viel, zu wenig, Spitzen noch da) oder schreibst einen eigenen Text. Das steht im Protokoll und wird beim nächsten Durchlauf mitgerechnet. Du passt selbst an.");
    add ("Navigation",
         "Oben stehen die Hauptreiter Mix, Master, Profile, Kanäle und Labor. Darunter erscheinen die Unterpunkte: Mix > Stimme, Master > Simulation, Profile > Referenzen und Lernen, Kanäle > Phase & Summe. "
         "Das Fenster lässt sich in der Größe ziehen. Die Trennlinie über \"Ideen & Vorschläge\" (links unten) lässt sich nach oben und unten ziehen.\n\n"
         "Ob ein Plugin-Fenster in FL Studio vor oder hinter dem Hauptfenster liegt, steuert FL Studio, nicht das Plugin.");
    add ("Simulation: Auto, Handy, Strandbox, Kopfhörer, PA",
         "Unter Master > Simulation siehst du die Vorhersage, was auf einem Gerät pro Frequenz leiser wird oder fehlt, auch durch Mono. Das ändert deinen Ton nicht. "
         "\"Probehören\" färbt den Ton so, wie das Gerät klingen würde. Es ist nur zum Hören und standardmäßig aus. VOR DEM EXPORT AUSSCHALTEN. Es wird nicht im Projekt gespeichert.\n\n"
         "Die Geräte sind typische Näherungen, keine Messung deines echten Autos oder deiner Box. Sie zeigen die Richtung, ein Hörtest bleibt nötig.");
    add ("Phase, Mono, Übersteuern, Summe",
         "Unter Kanäle > Phase & Summe: Mono-Verlust (Bass unter 120 Hz sollte mono sein, Breite nur in den Höhen), gegenphasige Kanäle, Übersteuern je Spur und Bereiche, in denen sich die Summe zu voll füllt. "
         "Der Hinweis auf Auslöschung im Bass (z. B. Kick gegen Bass) ist eine Schätzung aus den Pegeln: höre mit dem Ø-Schalter (Polarität) gegen, weil auch Fader und Sends den Wert beeinflussen. "
         "Echte Phasenmessung zwischen zwei Spuren braucht den Ton selbst und ist in dieser Version nicht eingebaut.\n\n"
         "Damit Kanäle einzeln erkannt werden, braucht jede Spur einen Abbassy Connector. Ohne Namen bekommt der Kanal eine Nummer (z. B. Shaker 2).");
    add ("Lernen: deine Schwachstellen",
         "Nach jedem Durchlauf protokolliert das Tool, was bei Mix und Master auffällt, und zählt über mehrere Songs. Unter Profile > Lernen siehst du, was bei mehreren Songs wiederkehrt, mit einer Vorlage mit konkreten Reglerwerten und einer Übung. "
         "Ein Song zählt mit seinem ersten Durchlauf (deine Gewohnheit); wenn es im letzten Durchlauf weg ist, gilt es als im Mix behoben. Ein neuer Song beginnt mit \"Alles zurücksetzen\" oder nach über 6 Stunden Pause.\n\n"
         "Die Datei liegt im Datenordner unter Lernen/Lernprotokoll.md. Grenze: Das Tool schließt aus dem Signal (z. B. zu viel Dynamik) auf zu wenig Kompression, es sieht nicht, welche Plugins du benutzt hast.");
    add ("Hall und Delay richtig einrichten",
         "Setze einen Abbassy Connector auf die Return-Spur des Halls oder Delays selbst, ans Ende der Kette, mit der Rolle \"Hall / Delay (Return)\". "
         "Die Hauptstimme bekommt auf ihrer eigenen Spur einen Connector mit der Rolle Stimme. Dann kann das Tool Menge, Hochpass, Tiefpass und Zeitwerte nach Tempo vorschlagen.");
    add ("Kompressor-Regler bei FabFilter Pro-C 2",
         "Makeup: der obere Drehregler neben AUTO GAIN (in dB). Wenn du Makeup von Hand setzt, Auto Gain ausschalten. Mix: die Zahl unten links (in %, 100 % = nur komprimiert, bei Parallelkompression z. B. 30 %). "
         "Input Level steht auf 0 dB, Output Level ändere nicht zusätzlich, sonst stimmen die genannten Pegel nicht mehr.");
    return t;
}

HelpPanel::HelpPanel()
{
    setOpaque (true);
    addAndMakeVisible (search);
    search.setTextToShowWhenEmpty (U ("Suchen ..."), dim);
    search.setFont (font (14.0f));
    search.onTextChange = [this] { applyFilter(); };
    addAndMakeVisible (list);
    list.setRowHeight (30);
    addAndMakeVisible (body);
    body.setMultiLine (true, true);
    body.setReadOnly (true);
    body.setCaretVisible (false);
    body.setScrollbarsShown (true);
    body.setFont (font (14.0f));
    body.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff181a1e));
    body.setColour (juce::TextEditor::outlineColourId, line);
    body.setIndents (16, 12);
    addAndMakeVisible (closeButton);
    closeButton.setButtonText (U ("Schließen"));
    closeButton.onClick = [this] { if (onClose) onClose(); };
}

void HelpPanel::setTopics (std::vector<HelpTopic> t)
{
    topics = std::move (t);
    applyFilter();
}

void HelpPanel::applyFilter()
{
    const auto q = search.getText().trim();
    shown.clear();
    for (int i = 0; i < (int) topics.size(); ++i)
        if (q.isEmpty() || topics[(size_t) i].title.containsIgnoreCase (q) || topics[(size_t) i].body.containsIgnoreCase (q))
            shown.push_back (i);
    list.updateContent();
    list.repaint();
    if (! shown.empty())
        list.selectRow (0);
    else
        body.setText (q.isEmpty() ? juce::String() : U ("Nichts gefunden für \"") + q + "\".", juce::dontSendNotification);
}

void HelpPanel::selectedRowsChanged (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size()))
        return;
    const auto& t = topics[(size_t) shown[(size_t) row]];
    body.setText (t.title.toUpperCase() + "\n\n" + t.body, juce::dontSendNotification);
    body.moveCaretToTop (false);
}

void HelpPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size()))
        return;
    if (selected)
    {
        g.setColour (accent.withAlpha (0.22f));
        g.fillRect (0, 0, w, h);
    }
    g.setColour (selected ? text : textSoft);
    g.setFont (font (13.5f));
    g.drawText (topics[(size_t) shown[(size_t) row]].title, 12, 0, w - 18, h, juce::Justification::centredLeft, true);
}

void HelpPanel::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (font (15.0f, true));
    g.drawText ("HILFE", 0, 6, 120, 28, juce::Justification::centredLeft);
}

void HelpPanel::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (38);
    closeButton.setBounds (top.removeFromRight (124).reduced (0, 4));
    top.removeFromLeft (70);
    search.setBounds (top.reduced (6, 5));
    r.removeFromTop (6);
    list.setBounds (r.removeFromLeft (std::min (260, getWidth() / 3)));
    r.removeFromLeft (8);
    body.setBounds (r);
}

//==============================================================================
ListPanel::ListPanel()
{
    setOpaque (true);
    addAndMakeVisible (list);
}

void ListPanel::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    auto r = getLocalBounds().reduced (20, 0);
    g.setColour (text);
    g.setFont (font (16.0f, true));
    g.drawText (headerTitle, r.removeFromTop (34), juce::Justification::centredLeft);
    g.setColour (textSoft);
    g.setFont (font (12.5f));
    juce::AttributedString s;
    s.setWordWrap (juce::AttributedString::byWord);
    s.append (headerInfo, font (12.5f), textSoft);
    juce::TextLayout tl;
    tl.createLayout (s, (float) r.getWidth());
    tl.draw (g, r.removeFromTop ((int) std::ceil (tl.getHeight()) + 4).toFloat());
    if (status.isNotEmpty())
    {
        g.setColour (accent);
        g.setFont (font (13.0f, true));
        g.drawText (status, r.removeFromTop (28), juce::Justification::centredLeft);
    }
}

void ListPanel::resized()
{
    auto r = getLocalBounds().reduced (20, 0);
    r.removeFromTop (34);
    juce::AttributedString s;
    s.setWordWrap (juce::AttributedString::byWord);
    s.append (headerInfo, font (12.5f), textSoft);
    juce::TextLayout tl;
    tl.createLayout (s, (float) r.getWidth());
    r.removeFromTop ((int) std::ceil (tl.getHeight()) + 4);
    r.removeFromTop (status.isNotEmpty() ? 28 : 8);
    list.setBounds (r.withTrimmedBottom (12));
}

//==============================================================================
ReferencesPanel::ReferencesPanel (AbbassyProcessor& p) : proc (p)
{
    setOpaque (true);
    for (auto* l : { &songList, &pairList, &instList })
    {
        addAndMakeVisible (l);
        l->setRowHeight (34);
    }
    songList.setRowHeight (40);
    addAndMakeVisible (note);
    note.setMultiLine (true, true);
    note.setReturnKeyStartsNewLine (true);
    note.setFont (font (14.0f));
    note.setTextToShowWhenEmpty (U ("Was ist bei diesem Stil wichtig? Zum Beispiel: Tabla und Dholak vorne, Bass trifft härter, Stimme kraftvoll ..."), dim);
    note.setIndents (12, 10);
    note.onTextChange = [this] { noteDirty = true; noteChanged = juce::Time::getMillisecondCounterHiRes(); };
    note.onFocusLost = [this] { flushNote(); };
    for (auto* b : { &addButton, &propsButton, &listenButton, &removeButton, &addPairButton, &removePairButton, &addInstButton,
                     &removeInstButton, &notesFolderButton, &pluginsButton, &newStyleButton })
        addAndMakeVisible (b);
    newStyleButton.setButtonText (U ("+ Neuer Stil"));
    newStyleButton.onClick = [this] { if (onNewStyle) onNewStyle(); };

    addButton.setButtonText (U ("Hinzufügen..."));
    addPairButton.setButtonText (U ("Paar hinzufügen..."));
    addInstButton.setButtonText (U ("Instrument übernehmen..."));
    addButton.onClick = [this] { addMenu(); };
    propsButton.onClick = [this] { songMenu (songList.getSelectedRow()); };
    listenButton.onClick = [this] { if (onListen) onListen (songList.getSelectedRow()); };
    removeButton.onClick = [this]
    {
        auto* pr = profile();
        const int row = songList.getSelectedRow();
        if (pr == nullptr || ! juce::isPositiveAndBelow (row, (int) pr->songs.size()))
            return;
        pr->songs.erase (pr->songs.begin() + row);
        pr->recompute();
        proc.profiles.save (proc.selectedProfileIndex());
        reload();
        if (onChanged) onChanged();
    };
    addPairButton.onClick = [this] { if (onAddPair) onAddPair(); };
    removePairButton.onClick = [this]
    {
        auto* pr = profile();
        const int row = pairList.getSelectedRow();
        if (pr == nullptr || ! juce::isPositiveAndBelow (row, (int) pr->pairs.size()))
            return;
        pr->pairs.erase (pr->pairs.begin() + row);
        proc.profiles.save (proc.selectedProfileIndex());
        reload();
        if (onChanged) onChanged();
    };
    addInstButton.onClick = [this] { if (onAddInstrument) onAddInstrument(); };
    removeInstButton.onClick = [this]
    {
        auto* pr = profile();
        const int row = instList.getSelectedRow();
        if (pr == nullptr || ! juce::isPositiveAndBelow (row, (int) pr->instruments.size()))
            return;
        pr->instruments.erase (pr->instruments.begin() + row);
        proc.profiles.save (proc.selectedProfileIndex());
        reload();
        if (onChanged) onChanged();
    };
    notesFolderButton.onClick = [this]
    {
        flushNote();
        proc.profiles.notesDirectory().createDirectory();
        proc.profiles.notesDirectory().revealToUser();
    };
    pluginsButton.onClick = [this]
    {
        proc.refreshPluginList();
        const auto f = proc.pluginListFile();
        if (f.existsAsFile())
            f.revealToUser();
    };
}

afg::Profile* ReferencesPanel::profile() const
{
    const int i = proc.selectedProfileIndex();
    return i >= 0 ? &proc.profiles.get (i) : nullptr;
}

void ReferencesPanel::reload()
{
    auto* pr = profile();
    note.setText (pr != nullptr ? utf8s (pr->note) : juce::String(), juce::dontSendNotification);
    note.setEnabled (pr != nullptr);
    noteDirty = false;
    songList.updateContent(); pairList.updateContent(); instList.updateContent();
    songList.repaint(); pairList.repaint(); instList.repaint();
    repaint();
}

void ReferencesPanel::flushNote()
{
    if (! noteDirty)
        return;
    noteDirty = false;
    if (auto* pr = profile())
    {
        pr->note = note.getText().toStdString();
        proc.profiles.save (proc.selectedProfileIndex());
    }
}

int ReferencesPanel::Model::getNumRows()
{
    auto* pr = owner.profile();
    if (pr == nullptr) return 0;
    return kind == 0 ? (int) pr->songs.size() : kind == 1 ? (int) pr->pairs.size() : (int) pr->instruments.size();
}

void ReferencesPanel::Model::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    auto* pr = owner.profile();
    if (pr == nullptr || row < 0 || row >= getNumRows())
        return;
    if (selected)
    {
        g.setColour (accent.withAlpha (0.2f));
        g.fillRect (0, 0, w, h);
    }
    g.setColour (juce::Colour (0xff23262b));
    g.drawHorizontalLine (h - 1, 0.0f, (float) w);
    juce::String l1, l2;
    if (kind == 0)
    {
        const auto& s = pr->songs[(size_t) row];
        const char* purposes[3] = { "Gesamt", "Beat", "Stimme" };
        l1 = (s.favorite ? juce::String (juce::CharPointer_UTF8 ("\xe2\x98\x85 ")) : juce::String()) + utf8s (s.name);
        l2 = juce::String (purposes[juce::jlimit (0, 2, s.purpose)]) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "))
             + (s.kind == afg::KindMaster ? "Mastering" : "Mix")
             + (s.tag.empty() ? juce::String() : juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + utf8s (s.tag));
    }
    else if (kind == 1)
    {
        const auto& p = pr->pairs[(size_t) row];
        l1 = utf8s (p.name);
        l2 = juce::String (p.before.snap.lufs, 1) + " > " + juce::String (p.after.snap.lufs, 1) + " LUFS";
    }
    else
    {
        const auto& i = pr->instruments[(size_t) row];
        l1 = juce::String (afg::roleName (i.role)) + ": " + utf8s (i.name);
        l2 = "Spitze minus Lautheit " + juce::String (i.plr, 1) + " dB";
    }
    g.setColour (text);
    g.setFont (font (13.5f, true));
    g.drawText (l1, 10, 2, w - 16, h / 2, juce::Justification::centredLeft, true);
    g.setColour (dim);
    g.setFont (font (11.5f));
    g.drawText (l2, 10, h / 2, w - 16, h / 2 - 2, juce::Justification::centredLeft, true);
}

void ReferencesPanel::Model::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (kind == 0 && e.mods.isPopupMenu())
    {
        owner.songList.selectRow (row);
        owner.songMenu (row);
    }
}

void ReferencesPanel::addMenu()
{
    juce::PopupMenu m;
    m.addItem (1, U ("Mix-Referenz (Gesamtklang)"));
    m.addItem (2, U ("Mastering-Referenz (Gesamtklang)"));
    m.addItem (3, U ("Beat-Referenz (nur Tiefen und Rhythmus)"));
    m.addItem (4, U ("Stimmen-Referenz (nur die Stimme)"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addButton), [this] (int r)
    {
        if (r == 0 || ! onAddSongs) return;
        onAddSongs (r == 3 ? afg::PurposeBeat : r == 4 ? afg::PurposeVoice : afg::PurposeAll, r == 2 ? afg::KindMaster : afg::KindMix);
    });
}

void ReferencesPanel::songMenu (int row)
{
    auto* pr = profile();
    if (pr == nullptr || ! juce::isPositiveAndBelow (row, (int) pr->songs.size()))
        return;
    const auto s = pr->songs[(size_t) row];
    juce::PopupMenu m;
    m.addSectionHeader (U ("Zweck"));
    m.addItem (11, "Gesamt", true, s.purpose == 0);
    m.addItem (12, "Beat (nur Tiefen und Rhythmus)", true, s.purpose == 1);
    m.addItem (13, "Stimme (nur die Stimme)", true, s.purpose == 2);
    m.addSectionHeader ("Art");
    m.addItem (21, "Mix-Referenz", true, s.kind == 0);
    m.addItem (22, "Mastering-Referenz", true, s.kind == 1);
    m.addSeparator();
    m.addItem (31, U ("Lieblingsreferenz"), true, s.favorite);
    m.addItem (32, U ("Merkmal bearbeiten ..."));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&propsButton), [this, row] (int r)
    {
        auto* p2 = profile();
        if (r == 0 || p2 == nullptr || ! juce::isPositiveAndBelow (row, (int) p2->songs.size()))
            return;
        auto& song = p2->songs[(size_t) row];
        auto finish = [this] { auto* q = profile(); if (q) q->recompute(); proc.profiles.save (proc.selectedProfileIndex()); reload(); if (onChanged) onChanged(); };
        if (r >= 11 && r <= 13) { song.purpose = r - 11; finish(); }
        else if (r == 21 || r == 22) { song.kind = r - 21; finish(); }
        else if (r == 31) { song.favorite = ! song.favorite; finish(); }
        else if (r == 32 && onAskText)
            onAskText (U ("Merkmal"), U ("Frei, zum Beispiel: traditionell, traditionell + westlich, Tabla vorne"), utf8s (song.tag),
                       [this, row, finish] (juce::String t)
                       {
                           auto* q = profile();
                           if (q && juce::isPositiveAndBelow (row, (int) q->songs.size()))
                               q->songs[(size_t) row].tag = t.trim().toStdString();
                           finish();
                       });
    });
}

juce::String ReferencesPanel::learnedText() const
{
    auto* pr = profile();
    if (pr == nullptr || pr->pairs.empty())
        return U ("Noch kein Paar. Lege dein Mix und die fertige Fassung an, dann lernt der Assistant, was der Ingenieur ändert.");
    const auto pl = pr->pairLearning();
    auto sg = [] (float v, int d) { return (v > 0 ? juce::String ("+") : juce::String()) + (d == 0 ? juce::String ((int) std::lround (v)) : juce::String (v, d)); };
    return U ("Gelernt aus ") + juce::String (pl.count) + U (" Paar(en): Lautheit ") + sg (pl.dLufs, 1) + " LU, Spitze " + sg (pl.dTruePeak, 1)
           + " dB, Breite " + sg (pl.dWidth, 0) + U (" Punkte. Klang: Tiefbass ") + sg (pl.dGroup[0], 1) + ", untere Mitten " + sg (pl.dGroup[1], 1)
           + ", Mitten " + sg (pl.dGroup[2], 1) + U (", Höhen ") + sg (pl.dGroup[3], 1) + " dB.";
}

void ReferencesPanel::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    auto r = getLocalBounds();
    const int colW = (r.getWidth() - 3 * 16) / 3;
    auto title = [&] (juce::Rectangle<int> a, const juce::String& t, const juce::String& sub)
    {
        g.setColour (dim);
        g.setFont (font (11.5f, true));
        g.drawText (t, a.removeFromTop (22), juce::Justification::centredLeft);
        if (sub.isNotEmpty())
        {
            g.setFont (font (11.5f));
            juce::AttributedString s;
            s.setWordWrap (juce::AttributedString::byWord);
            s.append (sub, font (11.5f), textSoft);
            juce::TextLayout tl;
            tl.createLayout (s, (float) a.getWidth());
            tl.draw (g, a.removeFromTop (40).toFloat());
        }
    };
    const int x0 = 16;
    const auto* pr = profile();
    const auto name = pr != nullptr ? utf8s (pr->name) : juce::String();
    title ({ x0, 10, colW, 70 }, U ("NOTIZ ZUM STIL: ") + name.toUpperCase(),
           U ("Nur für dich: wird gespeichert (auch als lesbare Datei für Obsidian), aber vom Assistant nicht ausgewertet. Gilt für diesen Stil in jedem FL-Projekt."));
    title ({ x0 + colW + 16, 10, colW, 70 }, U ("REFERENZSONGS"),
           U ("Gilt je Stil, nicht je Projekt. Das nutzt der Assistant: Zielkurve, Lautheit, Dynamik, Breite. Rechtsklick = Zweck (Gesamt, Beat, Stimme) und Art (Mix, Mastering)."));
    title ({ x0 + 2 * (colW + 16), 10, colW, 70 }, U ("VORHER / NACHHER"),
           U ("Gilt je Stil. Das nutzt der Assistant: wie der Ingenieur Pegel, Bass, Höhen und Breite verändert hat. Dein Mix = vorher, fertige Fassung = nachher."));
    g.setColour (dim);
    g.setFont (font (11.5f, true));
    g.drawText (U ("INSTRUMENTE AUS REFERENZEN (z. B. das Klavier aus einem Referenzsong)"), x0 + 2 * (colW + 16), instLabelY, colW, 22, juce::Justification::centredLeft);
    if (! learnedArea.isEmpty())
    {
        g.setColour (juce::Colour (0xff1f2226));
        g.fillRoundedRectangle (learnedArea.toFloat(), 6.0f);
        juce::AttributedString s;
        s.setWordWrap (juce::AttributedString::byWord);
        s.append (learnedText(), font (11.5f), teal);
        juce::TextLayout tl;
        tl.createLayout (s, (float) learnedArea.getWidth() - 16.0f);
        tl.draw (g, learnedArea.reduced (8, 6).toFloat());
    }
}

void ReferencesPanel::resized()
{
    newStyleButton.setBounds (getWidth() - 16 - 120, 6, 120, 24);
    auto r = getLocalBounds().reduced (16, 0);
    const int colW = (getWidth() - 3 * 16) / 3;
    auto c1 = r.removeFromLeft (colW);
    r.removeFromLeft (16);
    auto c2 = r.removeFromLeft (colW);
    r.removeFromLeft (16);
    auto c3 = r;

    c1.removeFromTop (74);
    auto b1 = c1.removeFromBottom (30);
    c1.removeFromBottom (8);
    notesFolderButton.setBounds (b1.removeFromLeft (b1.getWidth() / 2 - 3));
    b1.removeFromLeft (6);
    pluginsButton.setBounds (b1);
    note.setBounds (c1.withTrimmedBottom (4));

    c2.removeFromTop (74);
    auto b2 = c2.removeFromBottom (30);
    c2.removeFromBottom (8);
    const int bw = (b2.getWidth() - 3 * 6) / 4;
    addButton.setBounds (b2.removeFromLeft (bw)); b2.removeFromLeft (6);
    propsButton.setBounds (b2.removeFromLeft (bw)); b2.removeFromLeft (6);
    listenButton.setBounds (b2.removeFromLeft (bw)); b2.removeFromLeft (6);
    removeButton.setBounds (b2);
    songList.setBounds (c2.withTrimmedBottom (4));

    c3.removeFromTop (74);
    const int h = c3.getHeight();
    auto top = c3.removeFromTop ((h - 70) * 40 / 100);
    auto tb = top.removeFromBottom (30);
    top.removeFromBottom (8);
    addPairButton.setBounds (tb.removeFromLeft (tb.getWidth() * 2 / 3 - 3));
    tb.removeFromLeft (6);
    removePairButton.setBounds (tb);
    pairList.setBounds (top);
    c3.removeFromTop (8);
    learnedArea = c3.removeFromTop (74);
    c3.removeFromTop (14);
    auto label = c3.removeFromTop (22);
    juce::ignoreUnused (label);
    auto ib = c3.removeFromBottom (30);
    c3.removeFromBottom (8);
    addInstButton.setBounds (ib.removeFromLeft (ib.getWidth() * 2 / 3 - 3));
    ib.removeFromLeft (6);
    removeInstButton.setBounds (ib);
    instList.setBounds (c3);
    instLabelY = instList.getY() - 22;
}

//==============================================================================
SimulationPanel::SimulationPanel (AbbassyProcessor& p) : proc (p)
{
    setOpaque (true);
    for (int i = 0; i < afg::kNumDevices; ++i)
    {
        auto& b = deviceButtons[i];
        b.setButtonText (juce::String::fromUTF8 (afg::deviceInfo (i).name));
        b.setClickingTogglesState (false);
        b.onClick = [this, i]
        {
            device = i;
            if (proc.simDevice.load() >= 0)
                proc.simDevice.store (i);
            refreshState();
            recompute();
        };
        addAndMakeVisible (b);
    }
    listenButton.setButtonText (juce::String::fromUTF8 ("Probehören"));
    listenButton.setClickingTogglesState (false);
    listenButton.onClick = [this]
    {
        proc.simDevice.store (proc.simDevice.load() >= 0 ? -1 : device);
        refreshState();
    };
    addAndMakeVisible (listenButton);
    refreshState();
}

void SimulationPanel::refreshState()
{
    for (int i = 0; i < afg::kNumDevices; ++i)
        deviceButtons[i].setToggleState (i == device, juce::dontSendNotification);
    listenButton.setToggleState (proc.simDevice.load() >= 0, juce::dontSendNotification);
    listenButton.setButtonText (juce::String::fromUTF8 (proc.simDevice.load() >= 0 ? "Probehören AUS schalten" : "Probehören EIN"));
    repaint();
}

void SimulationPanel::recompute()
{
    result = afg::simulateDevice (snap, device);
    repaint();
}

void SimulationPanel::resized()
{
    auto r = getLocalBounds().reduced (20, 0);
    r.removeFromTop (34);
    r.removeFromTop (46);                     // Erklärtext
    auto row = r.removeFromTop (34);
    const int w = std::max (70, std::min (150, (row.getWidth() - 6 * afg::kNumDevices) / (afg::kNumDevices + 1)));
    for (int i = 0; i < afg::kNumDevices; ++i)
    {
        deviceButtons[i].setBounds (row.removeFromLeft (w));
        row.removeFromLeft (6);
    }
    listenButton.setBounds (row.removeFromLeft (std::min (row.getWidth(), 190)));
    r.removeFromTop (30);                     // Warnzeile
    chartArea = r.removeFromTop (std::max (80, r.getHeight() / 2)).reduced (0, 4);
    notesArea = r.reduced (0, 4);
}

void SimulationPanel::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    auto r = getLocalBounds().reduced (20, 0);
    g.setColour (text);
    g.setFont (font (16.0f, true));
    g.drawText (juce::String::fromUTF8 ("SIMULATION: SO KLINGT DEIN MIX AUF ANDEREN GERÄTEN"), r.removeFromTop (34), juce::Justification::centredLeft);
    g.setColour (textSoft);
    g.setFont (font (12.5f));
    g.drawFittedText (juce::String::fromUTF8 ("Die Vorhersage rechnet aus deiner Messung (Master), was bei dem Gerät leiser wird oder fehlt. Dein Ton wird dabei nicht verändert. "
                                              "Die Geräte sind typische Näherungen, keine Messung deines echten Autos oder deiner Box."),
                      r.removeFromTop (46), juce::Justification::topLeft, 3);
    // Warnzeile
    const bool on = proc.simDevice.load() >= 0;
    auto warn = juce::Rectangle<int> (20, 34 + 46 + 34, getWidth() - 40, 30);
    g.setFont (font (13.0f, true));
    g.setColour (on ? bad : dim);
    g.drawFittedText (juce::String::fromUTF8 (on ? "ACHTUNG: Probehören ist an. Der Ton wird verändert. VOR DEM EXPORT AUSSCHALTEN!"
                                                 : "Probehören ist aus (Standard). Es verändert den Ton nur, solange es an ist."),
                      warn, juce::Justification::centredLeft, 2);

    if (! result.valid)
    {
        g.setColour (dim);
        g.setFont (font (13.0f));
        g.drawFittedText (juce::String::fromUTF8 ("Noch keine Messung. Spiele den Song im Master ab (Abbassy Assistant am Ende der Master-Kette)."),
                          chartArea.reduced (0, 20), juce::Justification::centredTop, 2);
        return;
    }
    // Balkendiagramm: Änderung je Band in dB
    g.setColour (panelDark);
    g.fillRoundedRectangle (chartArea.toFloat(), 6.0f);
    auto c = chartArea.reduced (10, 18);
    const float range = 20.0f;
    const float zeroY = (float) c.getCentreY();
    g.setColour (line);
    g.drawHorizontalLine ((int) zeroY, (float) c.getX(), (float) c.getRight());
    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawText (juce::String::fromUTF8 ("Änderung je Frequenz in dB (nach oben lauter, nach unten leiser)"), chartArea.getX() + 10, chartArea.getY() + 2, chartArea.getWidth() - 20, 14, juce::Justification::left);
    const float bw = (float) c.getWidth() / (float) afg::kNumBands;
    for (int b = 0; b < afg::kNumBands; ++b)
    {
        const float v = std::clamp (result.changeDb[(size_t) b], -range, range);
        const float h = std::abs (v) / range * ((float) c.getHeight() * 0.5f);
        g.setColour (v < -6.0f ? bad : v > 3.0f ? teal : accent);
        g.fillRect (juce::Rectangle<float> ((float) c.getX() + b * bw + 1.0f, v >= 0 ? zeroY - h : zeroY, bw - 2.0f, std::max (1.0f, h)));
        if (b % 4 == 0)
        {
            const int f = (int) std::lround (afg::kBandCenters[b]);
            g.setColour (dim);
            g.drawText (f >= 1000 ? juce::String (f / 1000.0, 1) + "k" : juce::String (f), (int) ((float) c.getX() + b * bw - 10), c.getBottom() + 2, 40, 12, juce::Justification::left);
        }
    }
    // Aussagen
    g.setColour (text);
    g.setFont (font (13.0f));
    juce::AttributedString s;
    s.setWordWrap (juce::AttributedString::byWord);
    for (auto& n : result.notes)
        s.append (juce::String::fromUTF8 (("• " + n + "\n\n").c_str()), font (13.0f), text);
    juce::TextLayout tl;
    tl.createLayout (s, (float) notesArea.getWidth());
    tl.draw (g, notesArea.toFloat());
}
