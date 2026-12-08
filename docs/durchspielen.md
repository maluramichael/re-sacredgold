# Durchspielen: der Autopilot

Stand 07.12.2026, Karten 3543, 3592, 3601, 3602, 3605, 3607, 3611, 3612 und 3613. Der Autopilot spielt den Slice vom Programmstart an in einem Lauf, nur mit dem, was ein Spieler hat (re-playbook Handbuch Abschnitte 30 und 31). Er liest den Spielzustand und die gezeichneten Rahmen, um Ziele zu finden, und gibt ausschließlich Maus und Tasten zurück: dieselben Eingaben, die auch ein Testskript liefert, ohne dessen Spielbefehle (`tp`, `spawn`, `attack`, `walk`, `save`, `load`). Weg und Quellen: `docs/loesungsweg.md`.

## Aufruf

```
pwsh -File tools/autopilot.ps1 [-Build] [-To 02_kapelle] [-Png <ordner>] [-Seed 2] [-Explore]
sacred.exe -autopilot [-data <spiel>] [-routes <ordner>] [-autopilot-out <ordner>] [-autopilot-seed <n>]
```

Die Abkürzungen der Engine (`-tp`, `-load`, `-class`, `-script`, `-host`, `-join`) lehnt er ab.

Kopflos: Fenster im Hintergrundmodus, kein Ton, feste Schritte von 1/60 s, gezeichnet wird jedes 30. Bild und jedes, auf dem er hinsieht. Der ganze Lauf dauert auf dem Arbeitsrechner sechs Minuten (360 s am 08.12.2026). Original-Modus (1024x768, Wegsuche der Exe), Vorgaben statt `sacred.ini`, eigener Ordner für Spielstände (`.local/autopilot/save`), keine Spielstände des Originals.

Ausgaben unter `.local/autopilot/` (Schaufenster: `.local/showcase/`): `autopilot.txt` (Bericht), `sacred.log`, `shots/` (Bilder der Wegmarken). Exitcode 0 durch, 2 Hänger, 3 an einer vermerkten Lücke beendet, 4 eine vermerkte Lücke ist geschlossen (Zeile `gap` entfernen). Bei einem Hänger stehen Lage, Fenster, Quests mit Ziel, Figuren in der Nähe und Besitz im Bericht, dazu `shots/haenger.bmp`.

Läuft als Testfall `autopilot_playthrough` in `sacred_test` (so in `tools/build.ps1`; nicht unter ASan und Debug-Heap) und im Pre-Push (`tools/autopilot.ps1 -Build -IfData`). Ohne Spieldaten, also in der CI, wird er übersprungen; die Fälle `autopilot_routes_only_player_commands`, `autopilot_ends` und `autopilot_showcase_window` laufen auch dort.

## Weite Wege

`march <cx> <cy> [r]` und `march <Name> [r]` planen den Weg über die ganze Karte (`engine/flow/autopilot_march.cpp`, A* auf Zellen mit Stockwerken, Aufschlag neben Hindernissen) und klicken ihn dann ab wie `walk` (Karte 3706). Die Planung liest eigene Sektoren aus den Spieldaten, lädt also in der Sitzung nichts, und fragt dieselben Auslöser der Skripte ab wie das Spiel. Türen, die ein Klick öffnet, plant er ein und klickt sie auf dem Weg an. Bleibt er hängen, plant er neu und meidet die Stelle. Gibt es keinen Weg, stehen die Zellen um das Ziel im Bericht. Ein Teleporter oder Verlieseingang verbindet für `march` nichts: dafür bleibt `gate` (auch mit dem Namen des Objekts).

## Erkundungslauf

`-Explore` fährt mit Cheats (ein Treffer tötet, Tempo 3x) und zusätzlich die Abschnitte unter `tests/playthrough/erkundung/`. Er beweist nichts, zeigt aber, ob Skripte und Wege tragen. Am 08.12.2026 läuft er durch alle 22 Abschnitte (160 s).

## Wo er von einem normalen Start abweicht

- Original-Modus mit den Vorgaben, nicht die Einstellungen des Spielers.
- Die Sektorfunktionen laden ihren Sektor selbst (`SessionConfig::sync_sectors`), statt auf den Lader der Darstellung im Hintergrund zu warten. Sie laufen dadurch ein paar Bilder früher oder später als bei einem normalen Start, dafür hängt der Lauf nicht an der Uhr.
- Kopflos zeichnet er mit Direct3D 9 in sein Fenster außerhalb des Bildschirms; die Vorschau in der Taskleiste zeigt den Lauf. Ohne Direct3D-Gerät (Bildschirm gesperrt oder aus) rastert der Software-Rückfall nur die Bilder, die er speichert (`Renderer::set_raster`): so braucht der volle Lauf auch dann rund 3,5 statt 65 Minuten (Karte 3704). Die Prüfsummen der Abschnitte sind in beiden Fällen dieselben (08.12.2026).
- Er speichert und lädt einmal über die Menüs (`06_speichern`), nicht nach jedem Abschnitt, und hat kein `PLAY_FROM` (anders als Handbuch Abschnitt 30): das Laden von Zwischenständen als Abkürzung ist ausgeschlossen.
- Nach einem Klick zum Laufen wartet er, solange der Held läuft (höchstens 2 s), wie ein Spieler, der zusieht.
- Punkte eines Aufstiegs verteilt er von sich aus, nur mit der Maus (Karte 3717): in `walk`, `march`, `gate`, `loot`, `open` und `touch`, wenn kein Gegner in 8 Zellen kämpft. "+" neben der Bildnisspalte, Attribute reihum Stärke, Geschick, Stärke, körperliche Regeneration, die niedrigste Fertigkeit, bei offener Wahl die erste angebotene (eigene Festlegung), dann Fenster zu. Test `levelup_pilot`.

## Hilfen

Erlaubt ist nur die Unverwundbarkeit (`protect on` in einer Route): ein Treffer, der den Helden töten würde, füllt stattdessen sein Leben und wird gezählt. Heiltränke trinkt er mit der Leertaste wie ein Spieler (vier im jetzigen Lauf).

**Zurzeit 238 Hilfen** (08.12.2026, Startwert 1, mit verteilten Punkten): 33 auf der Straße nach Porto Vallum (`09_porto`), 20 in `10_wilbur`, 26 in `11_valor`, 87 auf dem Weg nach Westen (`12_krahfels`), 16 in `13_demordrey`, 17 auf dem Weg zum Hauptmann (`15_hauptmann`), 3 beim Verrat und 36 in `17_wilburs_tod`. Beute legt sie weiterhin nicht an. Die Startwerte 2 und 3 sind mit diesem Stand nicht neu gefahren. Zum früheren Anstieg in `12_krahfels` (Karte 3688): er kam mit der Änderung zu `GroupGoto` und Wiederaufstehen (`9a42624`), ein Mechanismus dafür ist nicht belegt. Ziel bleibt null. Die Zahlen des Kampfs sind gegen das Original gemessen und nicht härter (`module-combat.md` "Ist der Kampf zu hart?"). Die Zahl der Hilfen schwankt mit jeder Änderung am Zufall um ein Dutzend je Abschnitt. Ohne Hilfe überlebt die Seraphim die Straße nicht verlässlich: mit Jagen Rudel für Rudel (`hunt`, `loot`) kam sie höchstens bis 2900,2811 und fiel dabei siebenmal, und jede kleine Änderung an der Route warf den Kampfverlauf um. Wer weit draußen fällt, steht wieder in der Kapelle (der Heimatpunkt, den die Skripte versetzen, ist von dort aus zu weit weg für die Wegmarken) und findet mit den Wegmarken nicht zurück.

## Frisch Gebautes ausprobieren

`pwsh -File tools/try.ps1` zeigt eine Liste und startet das Spiel direkt an der Stelle, um die es geht (Questbuch, Nacht, Händler, Goblinlager, Verlies), mit echter Maus und Tastatur. `alle` öffnet jede Stelle in einem eigenen Fenster, `zuschauen` stellt mehrere Autopiloten mit verschiedenen Startwerten als Kacheln nebeneinander. Mit `-Shot` läuft eine Stelle unsichtbar und legt ein Bild ab. Wer etwas Neues baut, ergänzt dort eine Zeile.

Läuft ein Test oder der Autopilot im Hintergrund, holt ein Klick auf sein Symbol in der Taskleiste das Fenster auf den Bildschirm; Schließen schickt es wieder weg, der Lauf geht weiter.

## Schaufenster

```
sacred.exe -showcase [-showcase-window x,y,b,h] [-showcase-speed n|max] [-showcase-sound] [-showcase-hold]
pwsh -File ../re-playbook/tools/showcase.ps1 -Games sacred
```

Derselbe Lauf sichtbar. Das Fenster liegt genau auf der Kachel, nimmt keinen Fokus (`WS_EX_NOACTIVATE`), ist nicht dauerhaft oben, geht nie ins Vollbild, fängt keine Maus und liest und schreibt keine `sacred.ini`. Oben steht "Schritt S<n>, Hilfen k, Tempo 4x"; am Ende bleibt das Ergebnis 10 Sekunden stehen (`-showcase-hold`: bis zum Schließen). Echte Eingaben ändern den Lauf nicht, außer den Tempotasten; Esc und Schließen beenden. Die Tastatur bekommt das Fenster erst mit einem Klick in seine Zeichenfläche (`SetForegroundWindow` in `WM_LBUTTONDOWN`, `engine/platform/window.cpp`). Gezeichnet wird in der Größe der Kachel; Klickpunkte und damit die Wege können sich deshalb leicht vom kopflosen Lauf unterscheiden. Geprüft nur mit minimiertem Fenster (Kacheln 3840x2088, 1280x1400 und 960x560, damals bis zur Brücke; auf dem längeren Weg noch nicht wieder) und über `autopilot_showcase_window`; sichtbar noch nicht angesehen.

### Tempo

`-showcase-speed` nimmt 1 bis 128 oder `max`. Im Fenster verdoppeln `+` und halbieren `-` (auch Ziffernblock) in den Stufen 1x 2x 4x bis 128x, darüber `max` (ohne Warten). Die Logik läuft immer in festen Schritten von 1/60 s; das Tempo bestimmt nur das Warten und das Zeichnen (`engine/flow/showcase.h`). Ab 4x liegen in Spiel und Filmen zwischen zwei Bildern mindestens 7 ms und mindestens die doppelte Zeit des letzten Bildes (höchstens 0,25 s), das Zeichnen nimmt also höchstens ein Drittel der Zeit; dazu kommt jedes Bild, das der Autopilot braucht (Eingabe, Blick, Wegmarke); Menüs und Ladebilder zeichnen immer, weil sie Klicks beim Zeichnen auswerten. Filme laufen ohne Ton mindestens 16x (die Route überspringt sie ohnehin nach 30 Bildern mit Esc, es sind dieselben Takte wie im Test). Nach dem Ende läuft das Schlussbild in Echtzeit. `-showcase-sound` gilt nur bei Tempo 1 (sonst bleibt der Lauf stumm); mit Ton gibt es weder Tempotasten noch Film-Zeitraffer. Was die Maschine wirklich schafft, begrenzt jedes Tempo nach oben; ein Spielbild kostet in 1024x768 9 bis 17 ms (RTX 3090, `Bilder/s` im Log), 2x kann deshalb darunter bleiben, weil bis 2x jedes Bild gezeichnet wird.

Geprüft sind die Tempologik (`autopilot_showcase_speed`) und die Tasten als Fensternachrichten an ein verstecktes Fenster (`autopilot_showcase_window`). Klick, Esc, Tasten und Taskleisteneintrag am sichtbaren Fenster sind nicht geprüft.

## Stand je Abschnitt

| Abschnitt | Schritt | Inhalt | Stand |
|---|---|---|---|
| `01_start` | S1 bis S5 | Logos, Hauptmenü, Optionen auf und zu, Feldzug Ancaria, Seraphim, Ladebild, Intro | läuft |
| `02_kapelle` | S6 | Begrüßung und Hilfefenster, Novizin, Quest 9 angenommen, Truhe, zwei Gegenstände | läuft |
| `03_hinaus` | S8 | aus der Kapelle auf den Platz und um die Abtei | läuft |
| `04_raeuber` | S9 | sieben Räuber, Beute aufheben, Stufe 2 | läuft, ohne Hilfe |
| `05_inventar` | S10 | Inventar, Flügel anlegen | läuft |
| `06_speichern` | S7 | Menü im Spiel, speichern, Hauptmenü, "Load Game", laden, Zustand gleich | läuft |
| `07_quest` | nach S10 (S11) | zurück zur Novizin, Sieg melden, Quest 11 | läuft |
| `08_romata` | S11 | in die Garnison zu Kommandant Romata, Quest 11 abgeben, Quest 22 mit 2.300 Gold | läuft |
| `09_porto` | S11 | über die Steinbrücke und die Straße nach Porto Vallum zu Sergeant Treville, Quest 22 abgeben, Quest 43 | läuft, 33 Hilfen |
| `10_wilbur` | S11 | in die Festung der Orks, den Anführer besiegen, mit Wilbur sprechen | läuft, 20 Hilfen |
| `11_valor` | S11 | zurück zu Prinz Valor, Quest 43 abgeben, Quest 44 | läuft, 26 Hilfen |
| `12_krahfels` | S11 | die Rune bei Valor aufheben, durch das Tor zur Festung, die Straße rund 1.070 Zellen nach Westen bis vor Krähenfels | läuft, 87 Hilfen |
| `13_demordrey` | S11 | rund 720 Zellen nach Norden bis in den Hof von Baron DeMordrey | läuft, 16 Hilfen |
| `14_baron` | S11 | Quest 44 abgeben, Quest 45 | läuft |
| `15_hauptmann` | S11 | rund 950 Zellen zu DeMordreys Hauptmann | läuft, 17 Hilfen |
| `16_verrat` | S11 | der Hauptmann greift an, Wilbur fällt | läuft, 3 Hilfen |
| `17_wilburs_tod` | S11 | Wilbur ansprechen (`touch`), Film des zweiten Akts, Quest 45 abgeben, Quest 51 | läuft, 36 Hilfen |

### Erkundung (noch nicht im Beweislauf)

| Abschnitt | Inhalt | Stand |
|---|---|---|
| `18_lindwurmpass` | Quest 51 am Brückenwächter, weiter zum sterbenden Soldaten (rund 2.200 Zellen) | Erkundung läuft |
| `19_wasser` | Wasser holen, Quest 52 abgeben, Quest 53 | Erkundung läuft |
| `20_vilya` | Vilya aus ihrem Haus holen, Quest 54, den Hauptmann am Westtor besiegen | Erkundung läuft |
| `21_waldfeste` | zur Waldfeste, Quest 55, das Tor in die Wüste | Erkundung läuft |
| `22_khorad_nur` | Torwächter und Orkschamane von Khorad-Nur | Erkundung läuft, Quest 55 bleibt offen |

## Lücken

Zurzeit hält keine Zeile `gap` den Lauf auf: er endet nach `17_wilburs_tod` mit offener Quest 51.

- Die Abschnitte ab 18 passen nicht in den Beweislauf: ohne Cheats ist die Heldin dort viel zu schwach. `18_lindwurmpass` lief am 08.12.2026 ohne Cheats durch, brauchte aber rund 7.700 s Spielzeit, `19_wasser` riss danach seine Zeitgrenze; zusammen über 900 Hilfen und eine Laufzeit über den 900 s von Testfall und Skript. Nächster Schritt: die Heldin Beute anlegen und Kampfkünste nutzen lassen (oder Wegpunkte), dann die Abschnitte wieder hochziehen.
- Nach dem Orkschamanen steht das Dämonenhorn als Kreatur `res:18238` da; sein Dialog `Cinematic2` beginnt Quest 56 und entfernt sie. `talk` meldet dann "keine Kreatur mit dem Namen": der Befehl muss das Verschwinden nach dem Klick als Erfolg nehmen (`Autopilot::step_talk`).

### Auferstehung und Wegpunkte im Lauf noch ungenutzt

Seit Karte 3606 steht ein gefallener Held am Heimatpunkt auf, den die Skripte versetzen (`module-combat.md` "Auferstehungspunkt"), und die Wegpunkte lassen sich benutzen (`module-interact.md` "Wegpunkte"). Die Routen sind damit nicht neu gefahren, keine nutzt ein Tor. Die Abschnitte 09 und 10 kommen dem Tor von Porto Vallum nahe; ob eine Route eine Torzelle betritt, ist nicht gefahren. Tritt der Held darauf, hält er an und die Liste geht auf; der Autopilot soll sie dann mit Esc schließen, auch das ist nicht gefahren. Für später: die Lösung macht vor Romata Nebenaufgaben um Bellevue, die Seraphim ginge dann mit höherer Stufe als jetzt (3 bis 5) auf die Straße.

### Auf dem Weg gesehen, noch ohne Folgen im Lauf

- Wer mit einem Spielstand von vor Karte 3592 schon Räuber getötet hat, kann Quest 9 dort nicht mehr abschließen: deren Todesfunktionen liefen nie.
- Wer mit einem Spielstand von vor Karte 3605 schon mit Wilbur gesprochen hat, bleibt vor Prinz Valor stehen: `Exit43` lief, ohne ihn anzuwerben, und Wilbur hat keinen Dialog mehr.
- Die Wege der Abschnitte 12 und 13 stammen aus einer groben Wegsuche über die ganze Karte, nicht aus der Komplettlösung.

## Erledigt

- Goldhaufen aus Skripten bringen Gold, und die Funktion 41 eines direkt gegebenen Gegenstands läuft (Karte 3614, `module-interact.md`).
- `GroupGoto` und Wiederaufstehen (Karte 3603, `module-script.md`): nach dem Tod der Magierin laufen die übrigen Räuber ins Lager, und eine Todesfunktion mit `SetHP` stellt ihre Kreatur wieder auf.
- Beim Verrat fällt Wilbur (Karte 3651): `SetGroupState`, `SetHP` und `Attack` wirken, seine Leiche bleibt zum Ansprechen liegen (`module-script.md`). Die Wachen sind seitdem auch dem Helden feind; der Lauf durch die Abschnitte 16 und 17 ist damit noch nicht wiederholt.
- DeMordrey stand am Boden im Mauerwerk seines Hauses (Karte 3611): die Exe führt auch das Erzeugen durch die Bewegung, die vom Mauerwerk auf Stockwerk 1 setzt (`module-game.md`).
- `SetTimer` und `DelTimer` (Karte 3612, `module-script.md` "Zeitgeber"): `Cutscene1` läuft.
- Beuteschilder lagen im Treffertest vor den Gegnern (Karte 3613): ein Gegner geht vor, mit Alt der Gegenstand (`module-interact.md`).
- Gegenstände, die Skripte in die Welt legen, lassen sich aufheben (Karte 3607), samt Funktion 41 und Bedingung 3A (`module-interact.md`).
- Wilbur folgt nicht (Karte 3605): `SetNPCState` 37, 4B, 71, 39 und 65 werben an und entlassen, Bedingung 40 fragt das Gefolge (`docs/module-game.md` "Gefolge"). Damit öffnet `OMO42BewegeSoldat42` den Weg an der Wache vorbei.
- Weg aus der Kapelle in die falsche Richtung (Karte 3593): nicht die Wegsuche, sondern der Treffertest. Er gab einem Klick vor die Tür das Stockwerk der Kapelle, das Original nimmt den Boden (`docs/module-game.md` "Zelle unter dem Mauszeiger").
- Klicks auf Brücken (Karte 3601): der Treffertest rechnete mit der gezeichneten Bodenhöhe, unter einer Brücke also mit der des Flussbetts, und ein Klick auf die Fahrbahn fand keine Zelle. Er rechnet jetzt wie die Exe mit der Standhöhe (`docs/module-game.md` "Zelle unter dem Mauszeiger").
- Gegenstände, die ein Skript dem Helden direkt gibt (Karte 3602): Romatas Brief an Treville (Typ 6100) ging seitdem in den Rucksack; seit Karte 3689 steht er wie im Original nur für das Questbuch vor (`module-interact.md`).
