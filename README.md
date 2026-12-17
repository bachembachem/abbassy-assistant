# Abbassy Assistant

Mix- und Master-Assistent als Plugin (AU, VST3) für FL Studio auf dem Mac.
Er vergleicht deinen Mix mit **deinem eigenen Klangprofil** (aus Referenzsongs, die du selbst als perfekt einstufst)
und sagt dir konkret, was du ändern sollst.

## Was Version 1 kann

- **Messung** des Mixes (auf dem Master-Bus): Frequenzverteilung in Terzbändern, Lautheit (LUFS, nach ITU-R BS.1770),
  Dynamik (PLR, LRA), Stereobreite, True Peak.
- **Profile / Stile**: Referenzsongs vom Mac laden (WAV, AIFF, FLAC, MP3, M4A). Aus den Messungen entsteht ein Profil.
  Eigene Stile jederzeit anlegen (z. B. Mahali, Ballade, The Weeknd). Profile lassen sich exportieren und importieren.
- **Konkrete Schritte** auf Deutsch, getrennt nach Mix und Master (EQ-Bereiche mit Gain und Q, Stereo, Limiter-Gain,
  Ceiling, Dynamik).
- **Lernen**: "Nicht mein Stil" macht das Tool in diesem Frequenzbereich toleranter. "Song ins Profil aufnehmen" nimmt
  deine eigenen fertigen Songs auf.
- **A/B-Player**: Referenz laden, per Knopf zwischen Mix und Referenz umschalten (Lautstärke automatisch angeglichen),
  Marker setzen, Loop, Sprung zu beliebigen Stellen.

## Profile teilen

- **Exportieren** schreibt eine `.afgprofile`-Datei mit Messwerten, Autor und Beschreibung. Kein Audio und keine Ordnernamen vom
  eigenen Rechner sind darin.
- **Importieren** übernimmt das Profil eines Kollegen. Bei jedem Song steht, von wem er stammt.
- **Zusammenführen** macht aus zwei Profilen ein neues (z. B. eigenes Mahali + Klassik vom Kollegen). Die Originale bleiben.
- **Info bearbeiten** setzt den eigenen Namen und eine Beschreibung des Stils.

## Zwei Plugins: Assistant und Connector

- **Abbassy Assistant** kommt auf den **Master**. Er misst die Summe, vergleicht sie mit deinem Profil und gibt die Hinweise.
- **Abbassy Connector** kommt auf **jede Spur oder Gruppe**. Er lässt das Audio unverändert durch, misst es und meldet
  Rolle (Stimme, Bass, Schlagzeug, Tabla, Harmonium, ...), Name, Lautheit und Spektrum über einen gemeinsamen Speicher
  (`Source/Core/Hub.*`) an den Assistant.
- Der Assistant zeigt im Reiter **Kanäle** alle verbundenen Spuren. Seine Hinweise nennen den Verursacher, zum Beispiel
  "Auf Harmonium: Bell -2,5 dB bei 250 Hz", samt Anteil an der Energie in diesem Bereich.
- Setzt der Assistant die Messung zurück ("Neu messen"), setzen sich alle Connectors mit zurück. Sonst misst alles gleitend über die letzten 60 Sekunden.
- Der Connector gehört ans Ende der Effektkette der Spur, der Assistant ans Ende der Master-Kette.

## Bauen (macht GitHub automatisch)

Bei jedem Push baut GitHub unter *Actions > Mac-Build* die Mac-Version (Apple Silicon und Intel) und führt vorher die
automatischen Tests des Analyse-Kerns aus. Das fertige Paket steht danach unter *Artifacts* zum Download bereit.

Lokal (nur für Entwickler):

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build
```

## Aufbau

| Ordner | Inhalt |
| --- | --- |
| `Source/Core` | Analyse-Kern ohne JUCE: Messung, Profile, Empfehlungen (einzeln testbar) |
| `Source/Connector` | Abbassy Connector (Plugin für die Spuren) |
| `Source/` | Abbassy Assistant: Audio-Verarbeitung, A/B-Player, Oberfläche, Profilverwaltung |
| `Tests/` | Automatische Prüfungen des Kerns (Referenzwerte, Sinus-Tests, Profile) |
| `installer/` | Installationsskript und Anleitung für den Mac |

## Lizenz-Hinweis

Das Plugin nutzt das Framework JUCE (AGPLv3 oder kommerzielle Lizenz). Für den privaten Gebrauch und zum Testen unter
Freunden ist das unproblematisch. Wer das Plugin öffentlich verbreiten oder verkaufen will, muss entweder den
Quellcode ebenfalls unter AGPLv3 veröffentlichen oder eine JUCE-Lizenz erwerben.


## Datenordner (ab 1.5.0)
Alles liegt in einem Ordner (Standard: Dokumente/Abbassy Assistant):
`Messwerte/` (ein .afgprofile je Stil) und `Referenzsongs/<Stil>/` (Kopien der Songs). Zum Mitnehmen oder Teilen den Ordner zippen und auf dem anderen Rechner im Reiter Profile unter "Datenordner" auswählen.


## Reiter (ab 1.9.0)
Hauptreiter **Mix, Master, Profile, Kanäle, Labor** mit Unterpunkten: Mix > **Stimme**, Master > **Simulation** (Auto, Handy, Strandbox, Overears, PA), Profile > **Referenzen** und **Lernen** (Schwachstellen-Protokoll mit Vorlagen), Kanäle > **Phase & Summe**. Früher (1.8.0): Mix, Master, Profile, Kanäle, **Referenzen** (Songs mit Zweck, Vorher/Nachher, Stilnotiz, Instrument-Referenzen), **Stimme** (Stimme gegen Mix) und **Labor** (Arrangement-Ideen als Test). Die Hilfe (?) hat eine Themenliste mit Suche. Im Datenordner liegen außerdem `Notizen/` (lesbare Markdown-Dateien je Stil) und `Meine Plugins.txt` (deine Plugin-Liste für die Werkzeug-Empfehlungen).
