# Änderungen

Schema: **Hauptversion.Neue Funktion.Fehlerkorrektur**, zum Beispiel 1.3.0 (neue Funktion) und 1.3.1 (nur Fehler behoben).
Jede veröffentlichte Version steht unter *Releases* auf GitHub und bleibt dauerhaft zum Download erhalten.

## 1.9.0
Wichtig: Beide Plugins (Assistant und Connector) auf 1.9.0 aktualisieren. Der gemeinsame Speicher hat sich geändert, eine Mischung aus 1.8 und 1.9 funktioniert nicht.
- **Durchläufe**: Ein Durchlauf endet bei Stopp, nach etwa 10 s Stille oder wenn der Song von vorn startet. Dann friert der Stand ein (auch bei geschlossenem Fenster), bis der nächste Durchlauf genug Daten hat. Ab dem 2. Durchlauf steht auf jeder Karte: neu, noch da, besser oder schlechter. Zwei Knöpfe: "Einen Schritt zurück" (letzten Durchlauf verwerfen) und "Alles zurücksetzen". Sortiert wird erst am Ende eines Durchlaufs.
- **Nah dran**: neuer mittlerer Knopf mit Auswahl (zu laut, zu leise, noch zu spitz, zu viel, zu wenig, Spitzen noch da) oder eigenem Text. Die Karte bleibt, der Grund steht im Protokoll.
- **Navigation**: Hauptreiter Mix, Master, Profile, Kanäle, Labor, darunter Unterpunkte (Mix > Stimme, Master > Simulation, Profile > Referenzen und Lernen, Kanäle > Phase & Summe). Die Mindestgröße des Fensters ist jetzt 1000 x 640.
- **Simulation** (Master): Vorhersage für Auto, Handy, JBL/Strandbox, Overears und Club/PA (was pro Frequenz leiser wird oder fehlt, auch durch Mono). "Probehören" färbt den Ton wie das Gerät, nur zum Hören, standardmäßig aus, wird nicht im Projekt gespeichert. Typische Näherungen, keine Messung echter Geräte.
- **Phase & Summe** (Kanäle): Mono-Verlust (Master), gegenphasige Kanäle, Übersteuern je Spur, "Summe füllt sich voll" und eine Schätzung für Auslöschung im Bass zwischen zwei Spuren. Dafür meldet der Connector jetzt Korrelation, Seitenanteil je Band und Übersteuern.
- **Lernen** (Profile): protokolliert nach jedem Durchlauf die Schwachstellen (Mix und Master), zählt über mehrere Songs und zeigt Vorlagen mit konkreten Reglerwerten und einer Übung. Datei: `Lernen/Lernprotokoll.md` im Datenordner.
- **Kanalnamen**: Kanäle ohne Namen werden je Rolle nummeriert (Shaker 2). Karten nennen bei mehreren Kanälen einer Rolle den lautesten.
- "+ Neuer Stil" im Stil-Menü und im Reiter Referenzen. Referenzen klarer beschriftet (gilt je Stil, "Das nutzt der Assistant"; die Notiz wird nur gespeichert, nicht ausgewertet). "Ideen & Vorschläge" hat wieder eine verschiebbare Trennlinie.
- Konkretere Hinweise: Sidechain mit Auslöser, Threshold, Ratio, Attack, Release, Gain Reduction, Filter und Begründung je Paar (Kick-Bass, Kick-808, Tabla-Bass, Dholak-Bass, Stimme). Hall/Delay mit allen Reglern. FabFilter Pro-C 2: Makeup, Mix, Auto Gain. Das (i) erklärt, warum dieses Werkzeug und nicht ein anderes. Plugin-Alternativen mit "nicht in deiner Liste".
- Fehler behoben: "EQ absenken" bei Shelf mit positivem Wert, Lautheits-Hinweise bei Stille ("+61 dB"), zwei widersprüchliche Lautheits-Hinweise, "Prozentpunkte" bei der Breite, Dynamik-Hinweis ohne Handlung.

## 1.8.0
Wichtig: Beide Plugins (Assistant und Connector) auf 1.8.0 aktualisieren.
- "Ideen & Vorschläge" steht wieder unten links. Das Fenster ist mindestens 1280 x 780 groß, damit alle Reiter Platz haben.
- Wichtigkeit: jede Karte trägt einen Marker (dringend / mittel / kann warten). "Sortieren" bei den Schritten: wichtigste zuerst oder Reihenfolge wie zuvor. Im Reiter Kanäle: wichtigste zuerst, wie im Mixer, "passt schon" zuerst. Die Wahl lässt sich als Standard merken.
- Hilfe (?): Themenliste links, Suchfeld oben, Text rechts. Neue Themen zu allem, was in dieser Version dazukommt.
- Werkzeug-Empfehlung: unter der Einstellung steht die Art des Werkzeugs (parametrischer EQ, dynamischer EQ, Kompressor mit Sidechain, Imager ...) und ein passendes Plugin aus deiner Liste. Die Liste entsteht aus einem Scan der VST3/AU-Ordner und der Textdatei "Meine Plugins.txt" im Datenordner (vorbefüllt mit deinen Plugins, frei ergänzbar, z. B. SSL).
- Neuer Reiter **Referenzen**: Songs mit Zweck (Gesamt / Beat / Stimme), Art (Mix / Mastering), Lieblingsstern und Merkmal. Der Zweck steuert, wofür ein Song im Profil zählt: Beat-Songs nur für Tiefen und Rhythmus, Stimmen-Referenzen nur für die Stimmenanalyse, Lautheit und Dynamik bevorzugt aus Mastering-Referenzen.
- Vorher/Nachher-Paare: dein Mix und die fertige Fassung vom Ingenieur. Der Assistant misst beide und leitet Master-Ideen ab (Lautheit, Spitze, Breite, Klang in vier Bereichen).
- Stilnotiz: freier Text je Stil (Reiter Referenzen oder Doppelklick auf den Stil im Reiter Profile). Wird im Profil gespeichert und zusätzlich als lesbare Markdown-Datei in `Notizen/` (für Obsidian).
- Instrument aus Referenz übernehmen: Klangfarbe und Dynamik eines Instruments (z. B. Klavier) aus einem Stem oder Song messen; der Connector vergleicht dein Instrument mit diesem Vorbild und nennt Werkzeug und Werte.
- Neuer Reiter **Stimme**: Stimme gegen Mix. Erkennt, wenn die Stimme im Bereich 2 bis 5 kHz von anderen Spuren verdeckt wird, nennt die Konkurrenten (dynamischer EQ mit Sidechain von der Stimme) und vergleicht Präsenz, Glanz und Körper mit einer Stimmen-Referenz.
- Neuer Reiter **Labor** (Test): Arrangement-Ideen nach festen Regeln aus der Lautstärke deines Songs mit Zeitmarke und Begründung (Aufbau vor lautem Einsatz, kurze Pause, Abwechslung in gleichförmigen Strecken).

## 1.7.0
- Bereiche verschiebbar: Trennlinien zwischen Referenz-Player und Frequenzbild, zwischen Frequenzbild und Schritten, und zwischen "Nächste Schritte" und "Ideen & Vorschläge" (die Ideen stehen jetzt rechts unter den Schritten). Die Größen werden im Projekt gespeichert.
- Kompressor-Einstellungen stehen in drei kurzen Zeilen, nichts bricht mehr mitten im Wert um.
- Begründungen: kurzer Satz auf der Karte ("Die Spitzen von Rubab ragen 17,4 dB heraus, üblich sind etwa 12 dB"), die ausführliche Erklärung mit allen Werten steht hinter dem (i). Der Begriff "Spitze minus Lautheit" ist aus den Hinweisen raus.

## 1.6.0
- Frequenzbild: Zielbereich, Dein Mix und Jetzt (live) lassen sich per Klick auf die Legende ein- und ausschalten (wird im Projekt gespeichert). Das Live-Spektrum bewegt sich ruhiger.
- Ruhige Vorschläge: erscheinen erst nach etwa 12 Sekunden stabiler Messung, bleiben danach stehen und behalten ihre Reihenfolge. Zahlen in einer Karte werden höchstens alle 30 Sekunden aktualisiert. Neuer Schalter "Vorschläge einfrieren".
- Neue Karten: Überschrift ("Bass: EQ absenken"), darunter die Lösung in Farbe ("Bell -3,0 dB bei 80 Hz, Q 3,1"), darunter eine kurze Begründung. Ein (i) öffnet die ausführliche Begründung als Sprechblase direkt daneben.
- Kanäle: statt "stört: Kompressor" steht jetzt "Kompressor anwenden" (entsprechend für EQ, Pegel, Sidechain, Hall/Delay).
- Bei gestopptem Lied pulsiert nichts mehr: Assistant und Connector zeigen die roten Markierungen ruhig und unverändert an.
- Fenstergröße: Assistant und Connector lassen sich am Eck kleiner und größer ziehen (Assistant ab 1120 x 680).

## 1.5.0
- Fester Datenordner (Standard: Dokumente/Abbassy Assistant). Darin: `Messwerte/` (ein .afgprofile je Stil) und `Referenzsongs/<Stil>/` (Kopien deiner Songs). Neue Stile bekommen automatisch einen eigenen Unterordner.
- "Songs hinzufügen" kopiert den Song in den Ordner des Stils (das Original bleibt unberührt) und misst die Kopie. Gleichnamige Dateien werden nie überschrieben.
- Pfade werden relativ zum Datenordner gespeichert. Ordner zippen, auf einem anderen Rechner entpacken, im Reiter Profile unter "Datenordner" auswählen: alles ist sofort da.
- Reiter Profile > Datenordner: Ordner im Finder zeigen, neue Songs aus dem Stil-Ordner einlesen (Songs, die du von Hand hineingelegt hast), anderen Datenordner wählen.
- Alte Messwerte (aus Application Support) werden beim ersten Start einmal in den neuen Ordner kopiert.

## 1.4.0
Wichtig: Beide Plugins (Assistant und Connector) auf 1.4.0 aktualisieren. Ältere Connectors sprechen nicht mit dem neuen Assistant.
- Messung läuft jetzt gleitend: erste Hinweise nach 25 Sekunden, danach laufend neu berechnet aus den letzten 60 Sekunden. Nichts wird gelöscht. "Von vorn messen beim Start" ist standardmäßig aus. "Neu messen" bleibt.
- Frequenzbild: dB-Achse, Hz/kHz-Achse bis 30 kHz (über der halben Abtastrate grau), weiche Kurven, flüssige Live-Kurve mit etwa 60 Bildern pro Sekunde.
- Neue Rollen im Connector: 808, Conga / Bongo, Open Hat, Crash / Ride, Darbuka (getrennt von Dholak), Hall / Delay (Return). Hi-Hat heißt jetzt nur noch Hi-Hat.
- Connector: Pegel-Regler (-24 bis +12 dB, bei 0 dB bit-genau unverändert) für den Pegel vor dem FL-Fader. Rotes Pulsieren, wenn der Kanal den Mix stört.
- Hinweise nennen immer den Grund. Kompressor-Hinweise mit Threshold, Ratio, Attack, Release, Knee, Makeup und Parallel-Kompression (Anteil), passend zu Rolle, Spitzenpegel und Tempo.
- Lernen je Rolle: "Mix als Vorbild aufnehmen" speichert Pegel, Klangfarbe und Dynamik je Rolle im Profil. Danach z. B. "Kick 2 dB lauter", "Snare stärker komprimieren".
- Ideen & Vorschläge (links unten): Sidechain-Vorschläge (z. B. Kick gegen Bass, Stimme gegen Begleitung) aus dem gleichzeitigen Verlauf der Kanäle, Hall/Delay-Tipps (Pegel, Hoch-/Tiefpass, Zeitwerte nach Tempo).
- Protokoll (Knopf neben "Mix: nächste Schritte"): Erledigt und "Nicht mein Stil" mit Uhrzeit, Rückgängig bringt den Hinweis zurück. Wird im Projekt gespeichert.
- Kanäle-Reiter scrollt bei vielen Kanälen. "Summe" heißt jetzt "MASTER".
- Profile: Knopf "Titelliste" (Zwischenablage oder .txt-Datei), Rollen-Werte werden mit dem Profil geteilt (weiterhin nur Messwerte, kein Audio).
- Hilfe-Knopf (?) erklärt, wo die Plugins hingehören (Connector ans Ende der Kette), Setze/Zu und den Pegel-Regler.
- Layout: mehr Platz bei "Stil-Profil" und "Klingen wie", feste Schriftgröße der Knöpfe, größeres Fenster.

## 1.3.0
- Abbassy Connector: neue Rollen Kick, Snare / Clap, Hi-Hat / Becken, Toms, Dholak / Darbuka, Dhol, Daira / Riq, Tambourine / Shaker. Das Rollenmenü ist in Gruppen sortiert.
- Versionsnummer wird in beiden Plugins angezeigt.

## 1.2.0
- Profile teilen: Autor, Beschreibung, Export ohne Dateipfade (nur Messwerte), Zusammenführen zweier Profile.

## 1.1.0
- Neues Plugin Abbassy Connector für Spuren und Gruppen, Reiter "Kanäle", Hinweise nennen den Verursacher.
- MA-Studios-Logo.

## 1.0.0
- Erste Version: Master-Check, Profile, Lernen, A/B-Player.
