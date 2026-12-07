# Durchspielen: der Autopilot

Stand 07.12.2026, Karte 3543. Der Autopilot spielt den Slice vom Programmstart an in einem Lauf, nur mit dem, was ein Spieler hat (re-playbook Handbuch Abschnitte 30 und 31). Er liest den Spielzustand und die gezeichneten Rahmen, um Ziele zu finden, und gibt ausschließlich Maus und Tasten zurück: dieselben Eingaben, die auch ein Testskript liefert, ohne dessen Spielbefehle (`tp`, `spawn`, `attack`, `walk`, `save`, `load`). Weg und Quellen: `docs/loesungsweg.md`.

## Aufruf

```
pwsh -File tools/autopilot.ps1 [-Build] [-To 02_kapelle] [-Png <ordner>]
sacred.exe -autopilot [-data <spiel>] [-routes <ordner>] [-autopilot-out <ordner>]
```

Die Abkürzungen der Engine (`-tp`, `-load`, `-class`, `-script`, `-host`, `-join`) lehnt er ab.

Kopflos: Fenster im Hintergrundmodus, kein Ton, feste Schritte von 1/60 s, gezeichnet wird jedes 30. Bild und jedes, auf dem er hinsieht. Der ganze Lauf dauert auf dem Arbeitsrechner rund 25 Sekunden. Original-Modus (1024x768, Wegsuche der Exe), Vorgaben statt `sacred.ini`, eigener Ordner für Spielstände (`.local/autopilot/save`), keine Spielstände des Originals.

Ausgaben unter `.local/autopilot/`: `autopilot.txt` (Bericht), `sacred.log`, `shots/` (Bilder der Wegmarken). Exitcode 0 durch, 2 Hänger, 3 an einer vermerkten Lücke beendet, 4 eine vermerkte Lücke ist geschlossen (Zeile `gap` entfernen). Bei einem Hänger stehen Lage, Fenster, Quests mit Ziel, Figuren in der Nähe und Besitz im Bericht, dazu `shots/haenger.bmp`.

Läuft als Testfall `autopilot_playthrough` in `sacred_test` (so in `tools/build.ps1`; nicht unter ASan und Debug-Heap) und im Pre-Push (`tools/autopilot.ps1 -Build -IfData`). Ohne Spieldaten, also in der CI, wird er übersprungen; die Fälle `autopilot_routes_only_player_commands`, `autopilot_ends` und `autopilot_showcase_window` laufen auch dort.

## Hilfen

Erlaubt ist nur die Unverwundbarkeit (`protect on` in einer Route): ein Treffer, der den Helden töten würde, füllt stattdessen sein Leben und wird gezählt. **Zurzeit nutzt keine Route sie: 0 Hilfen.** Heiltränke trinkt er mit der Leertaste wie ein Spieler (im jetzigen Lauf keinen).

## Schaufenster

```
sacred.exe -showcase [-showcase-window x,y,b,h] [-showcase-speed n] [-showcase-sound] [-showcase-hold]
pwsh -File ../re-playbook/tools/showcase.ps1 -Games sacred
```

Derselbe Lauf sichtbar. Das Fenster liegt genau auf der Kachel, nimmt keinen Fokus (`WS_EX_NOACTIVATE`), ist nicht dauerhaft oben, geht nie ins Vollbild, fängt keine Maus und liest und schreibt keine `sacred.ini`. Oben steht "Schritt S<n>, Hilfen k"; am Ende bleibt das Ergebnis 10 Sekunden stehen (`-showcase-hold`: bis zum Schließen). Echte Eingaben ändern den Lauf nicht; Esc (nach einem Klick ins Fenster) und Schließen beenden. Gezeichnet wird in der Größe der Kachel; Klickpunkte und damit die Wege können sich deshalb leicht vom kopflosen Lauf unterscheiden. Geprüft nur mit minimiertem Fenster und über `autopilot_showcase_window`; sichtbar noch nicht angesehen.

## Stand je Abschnitt

| Abschnitt | Schritt | Inhalt | Stand |
|---|---|---|---|
| `01_start` | S1 bis S5 | Logos, Hauptmenü, Optionen auf und zu, Feldzug Ancaria, Seraphim, Ladebild, Intro | läuft |
| `02_kapelle` | S6 | Begrüßung und Hilfefenster, Novizin, Quest 9 angenommen, Truhe, zwei Gegenstände | läuft |
| `03_hinaus` | S8 | aus der Kapelle auf den Platz und um die Abtei | läuft |
| `04_raeuber` | S9 | sieben Räuber, Beute aufheben, Stufe 2 | läuft, ohne Hilfe |
| `05_inventar` | S10 | Inventar, Flügel anlegen | läuft |
| `06_speichern` | S7 | Menü im Spiel, speichern, Hauptmenü, "Load Game", laden, Zustand gleich | läuft |
| `07_quest` | nach S10 (S11) | zurück zur Novizin, Sieg melden, Quest 11 | **Lücke der Engine** |

## Lücken

### Todesfunktionen der Kreaturen laufen nicht

Die sieben Räuber des Startskripts tragen im Datensatz `CreateNPC` den Operanden `05` mit dem Namen einer Funktion (`tot1`, die Magierin `tot1_1`), die beim Tod der Kreatur laufen soll. Die Engine liest ihn nicht (`engine/script/interpreter.cpp` `op_create_npc`, `Creature` ohne Feld dafür, `Combat::kill` ruft nichts auf). `tot1` zählt die Variable `09gruppe` und setzt nach dem siebten Räuber das Questbit 2 von `09`. Ohne sie bleibt Quest 9 nach sieben Tötungen offen, die Meldungszeilen je Räuber fehlen, der Kompass zeigt weiter auf das Lager, die Novizin sagt weiter den Text für die offene Quest (`Dialog:auftrag09`), und Quest 11 beginnt nie. Der Operand `60` (`onseeall_1` an der Magierin) wird ebenso nicht gelesen; seine Wirkung ist nicht untersucht.
