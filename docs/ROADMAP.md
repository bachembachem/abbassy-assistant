# Abbassy Assistant - Roadmap

## V1 (fertig)
Master-Check gegen eigene Referenzen, Profile, A/B-Player mit Lautstaerke-Angleich.

## V2 - Kanal-Erkennung (naechster Schritt)
Problem: Auf dem Master-Kanal hoert das Plugin nur die Summe. Es weiss nicht, welcher Kanal ein Problem verursacht.

Loesung: Eine kleine Abbassy-Instanz auf jedem Kanal oder jeder Gruppe.
- Jede Instanz bekommt eine Rolle: Stimme, Bass, Schlagzeug, Percussion, Tabla, Harmonium/Rubab (afghanische Instrumente), Gitarre/Piano (Begleitung), Sonstiges.
- Alle Instanzen im selben FL-Studio-Prozess melden ihr Spektrum an die Master-Instanz (gemeinsamer Speicher).
- Die Master-Instanz zeigt links die Kanal-Gruppen mit Pegel und Spektrum.
- Die Ratschlaege nennen den Verursacher, z.B. "Zu viel bei 250 Hz - Hauptverursacher: Harmonium. EQ 250 Hz -2 dB auf Harmonium."
- Rollen bekommen eigene Soll-Werte aus den Referenzen (spaeter ueber Stems oder Lernen aus dem eigenen Mix).

## V3
Eigene EQ-/Kompressor-/Saettigungs-Module, damit die Ratschlaege 1:1 angewendet werden koennen.

## Sonstiges
- Signierung/Notarisierung fuer Mac, Windows-Build.
- JUCE-Lizenz (AGPL oder kommerziell) vor oeffentlicher Verbreitung klaeren.

## Stand 1.4.0
Gleitende Messung (60 s), Rollen-Lernen im Profil, Kompressor-/Sidechain-/Hall-Vorschläge, Protokoll, Pegel-Regler im Connector.
Noch offen und nur nach Freigabe: Repo privat stellen, Online-Profilbibliothek mit Konten und Admin, KI-Chat zu afghanischer Musik, Windows-Build, Signierung/Notarisierung.
