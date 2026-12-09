# Durchspielen: der Autopilot

Stand 09.12.2026, Karten 3543, 3592, 3601, 3602, 3605, 3607, 3611, 3612, 3613 und 3706. Der Autopilot spielt den Slice vom Programmstart an in einem Lauf, nur mit dem, was ein Spieler hat (re-playbook Handbuch Abschnitte 30 und 31). Er liest den Spielzustand und die gezeichneten Rahmen, um Ziele zu finden, und gibt ausschließlich Maus und Tasten zurück: dieselben Eingaben, die auch ein Testskript liefert, ohne dessen Spielbefehle (`tp`, `spawn`, `attack`, `walk`, `save`, `load`). Weg und Quellen: `docs/loesungsweg.md`.

## Aufruf

```
pwsh -File tools/autopilot.ps1 [-Build] [-To 02_kapelle] [-Png <ordner>] [-Seed 2] [-Explore] [-Class 2]
sacred.exe -autopilot [-data <spiel>] [-routes <ordner>] [-autopilot-out <ordner>] [-autopilot-seed <n>] [-autopilot-class <n>]
```

Die Abkürzungen der Engine (`-tp`, `-load`, `-class`, `-script`, `-host`, `-join`) lehnt er ab.

Kopflos: Fenster im Hintergrundmodus, kein Ton, feste Schritte von 1/60 s, gezeichnet wird jedes 30. Bild und jedes, auf dem er hinsieht. Der ganze Lauf dauert auf dem Arbeitsrechner gut zehn Minuten (636 s am 09.12.2026 bis `22_khorad_nur`, bis `17_wilburs_tod` 245 s). Original-Modus (1024x768, Wegsuche der Exe), Vorgaben statt `sacred.ini`, eigener Ordner für Spielstände (`.local/autopilot/save`), keine Spielstände des Originals.

Ausgaben unter `.local/autopilot/` (Schaufenster: `.local/showcase/`): `autopilot.txt` (Bericht), `sacred.log`, `shots/` (Bilder der Wegmarken). Exitcode 0 durch, 2 Hänger, 3 an einer vermerkten Lücke beendet, 4 eine vermerkte Lücke ist geschlossen (Zeile `gap` entfernen). Bei einem Hänger stehen Lage, Fenster, Quests mit Ziel, Figuren in der Nähe und Besitz im Bericht, dazu `shots/haenger.bmp`.

Läuft als Testfall `autopilot_playthrough` in `sacred_test` (so in `tools/build.ps1`; nicht unter ASan und Debug-Heap) und im Pre-Push (`tools/autopilot.ps1 -Build -IfData`). Ohne Spieldaten, also in der CI, wird er übersprungen; die Fälle `autopilot_routes_only_player_commands`, `autopilot_ends` und `autopilot_showcase_window` laufen auch dort.

## Weite Wege

`march <cx> <cy> [r]` und `march <Name> [r]` planen den Weg über die ganze Karte (`engine/flow/autopilot_march.cpp`, A* auf Zellen mit Stockwerken, Aufschlag neben Hindernissen) und klicken ihn dann ab wie `walk` (Karte 3706). Die Planung liest eigene Sektoren aus den Spieldaten, lädt also in der Sitzung nichts, und fragt dieselben Auslöser der Skripte ab wie das Spiel. Türen, die ein Klick öffnet, plant er ein und klickt sie auf dem Weg an. Bleibt er hängen, plant er neu und meidet die Stelle. Gibt es keinen Weg, stehen die Zellen um das Ziel im Bericht. Ein Teleporter oder Verlieseingang verbindet für `march` nichts: dafür bleibt `gate` (auch mit dem Namen des Objekts).

## Erkundungslauf

`-Explore` fährt mit Cheats (ein Treffer tötet, Tempo 3x) und zusätzlich die Abschnitte unter `tests/playthrough/erkundung/`. Er beweist nichts, zeigt aber, ob Skripte und Wege tragen. Am 09.12.2026 lief er durch alle Abschnitte bis `23_braverock` (210 s, Quest 57 offen vor der Taverne der Hauptstadt). Die Hänger auf dem Weg dorthin (Karte 3706) hatten drei Ursachen im Autopiloten, nicht in der Engine: erstens hielt `Autopilot::interrupt` bei einer Kunst, die noch zum Gegner "geht" (`arts().busy()` statt `playing()`), alle Klicks an, sobald ein Gegner in der Nähe war, den er nicht erreicht (Stillstand bei 2426,3853, über 100 Hilfen); dagegen hilft der Wechsel auf `playing()` vom selben Tag (Commit eb61766; `busy()` schließt das Herangehen ein, `engine/game/arts.h`). Das ist die vermutete Ursache, nicht belegt: der Stand vor dem Wechsel wurde nicht neu gefahren, und `busy()` allein in `interrupt` lässt den Lauf bis `18_lindwurmpass` ebenfalls durchlaufen (gleiche Prüfsumme a700e71e, 148 s): die Lage bei 2426,3853 hängt also vom Verlauf des Zufalls ab. Im Erkundungslauf (Cheats) braucht er jetzt bis `23_braverock` vier Hilfen. Zweitens blieb das Inventar, das er selbst zum Anlegen geöffnet hatte, offen, wenn dann ein Gegner kam: es deckt die Welt zu, und seine Klicks auf den Gegner trafen das Fenster (Stillstand bei 2588,4097 in `20_vilya`; jetzt schließt er es zuerst). Drittens verstellten Feinde, die nicht angriffen (Goblins bei 2761,2764), den Weg: sein seitlich versetzter Klick traf sie, der Held schlug einmal zu, der nächste Klick brach den Schlag ab, und der Lauf stand (Stillstand bei 2761,2762 in `23_braverock`; jetzt greift er einen Feind in 5 Zellen an, wenn er drei Klicks lang nicht vorankommt). Dazu kamen zwei Kleinigkeiten: `march <Name>` behält sein Ziel, wenn die Figur unterwegs fällt (der Hauptmann am Westtor), und `hunt` lässt Kreaturen, zu denen er in einer Minute nicht hinkommt (Goblin hinter den Zuschauerrängen der Arena).

## Wo er von einem normalen Start abweicht

- Original-Modus mit den Vorgaben, nicht die Einstellungen des Spielers.
- Die Sektorfunktionen laden ihren Sektor selbst (`SessionConfig::sync_sectors`), statt auf den Lader der Darstellung im Hintergrund zu warten. Sie laufen dadurch ein paar Bilder früher oder später als bei einem normalen Start, dafür hängt der Lauf nicht an der Uhr.
- Kopflos zeichnet er mit Direct3D 9 in sein Fenster außerhalb des Bildschirms; die Vorschau in der Taskleiste zeigt den Lauf. Ohne Direct3D-Gerät (Bildschirm gesperrt oder aus) rastert der Software-Rückfall nur die Bilder, die er speichert (`Renderer::set_raster`): so braucht der volle Lauf auch dann rund 3,5 statt 65 Minuten (Karte 3704). Die Prüfsummen der Abschnitte sind in beiden Fällen dieselben (08.12.2026).
- Er speichert und lädt einmal über die Menüs (`06_speichern`), nicht nach jedem Abschnitt, und hat kein `PLAY_FROM` (anders als Handbuch Abschnitt 30): das Laden von Zwischenständen als Abkürzung ist ausgeschlossen.
- Nach einem Klick zum Laufen wartet er, solange der Held läuft (höchstens 2 s), wie ein Spieler, der zusieht.
- Punkte eines Aufstiegs verteilt er von sich aus, nur mit der Maus (Karte 3717): in `walk`, `march`, `gate`, `loot`, `open` und `touch`, wenn kein Gegner in 8 Zellen kämpft. "+" neben der Bildnisspalte, Attribute reihum Stärke, Geschick, Stärke, körperliche Regeneration, die niedrigste Fertigkeit, bei offener Wahl die erste angebotene (eigene Festlegung), dann Fenster zu. Test `levelup_pilot`.

## Hilfen

Erlaubt ist nur die Unverwundbarkeit (`protect on` in einer Route): ein Treffer, der den Helden töten würde, füllt stattdessen sein Leben und wird gezählt. Heiltränke trinkt er mit der Leertaste wie ein Spieler (vier im jetzigen Lauf).

**Zurzeit 139 Hilfen** (09.12.2026, Startwert 1, mit verteilten Punkten, bis `23_braverock`, das 4 beiträgt, davor 135 bis `22_khorad_nur`; Lauf 876 s Wanduhr, Spielzeit 10.663 s; bis `17_wilburs_tod` sind es 49, im Stand vor Karte 3706 ebenfalls 49, nicht die 26 der früheren Zählung): `09_porto` 12, `10_wilbur` 4, `11_valor` 10, `12_krahfels` 17, `13_demordrey` 3, `15_hauptmann` und `16_verrat` und `17_wilburs_tod` je 1, `18_lindwurmpass` 14, `19_wasser` 37, `20_vilya` 21, `22_khorad_nur` 14, `14_baron` und `21_waldfeste` keine. Der Lauf bis 22 dauert 636 s Wanduhr (Spielzeit 9.673 s), die äußere Zeitgrenze von `tools/autopilot.ps1` und des Testfalls steht deshalb auf 1.500 s. Was sie gesenkt hat (Karte 3706, alles mit denselben Eingaben, die ein Spieler hat): Kampfkünste mit der rechten Taste (`Autopilot::use_art`: wählt mit der linken Taste den Platz der bereiten Kunst, klickt dann mit der rechten auf den Gegner, wartet eine laufende Kunst ab; im Lauf 416 Einsätze), Beute einsammeln, die sich lohnt (Gold, Heiltränke, Runen, Besseres als er trägt, bis 6 Zellen, nur in Ruhe), und Anlegen und Runenlesen mit dem Rechtsklick im Rucksack (`Autopilot::scavenge`, `tidy`; "Besser" heißt Summe aus Schaden, Angriff, Verteidigung und Widerständen, Waffen nur gegen die Waffe derselben Art, keine Bögen). Die Startwerte 2 und 3 sind mit diesem Stand nicht neu gefahren. Die Zahlen des Kampfs sind gegen das Original gemessen und nicht härter (`module-combat.md` "Ist der Kampf zu hart?"). Die Zahl der Hilfen schwankt mit jeder Änderung am Zufall um ein Dutzend je Abschnitt. Wer weit draußen fällt, steht wieder in der Kapelle (der Heimatpunkt, den die Skripte versetzen, ist von dort aus zu weit weg für die Wegmarken) und findet mit den Wegmarken nicht zurück.

## Andere Heldenklassen

Gemessen an den Skriptbäumen `bin/TYPE_NPC_*` (09.12.2026, Zeichenketten der FunkCode.bin verglichen): rund 12.970 von 13.000 Namen sind in allen acht Bäumen gleich, darunter Init43, Init44, Init45, Init51, Init55, Cinematic2, DlgPrinzValor44, DlgDeMordrey45 und Init57. Die Hauptquest ab Quest 43 ist also dieselbe; verschieden sind die ersten Aufträge je Klasse (Seraphim HQ_3_2_1_sera_*, Gladiator HQ_3_1_*_glad_*, Kampfmagier HQ_3_6_*, Dunkelelfe HQ_3_4_*, Waldelfe HQ_3_3_*, Vampirin HQ_3_5_*, Zwerg HQ_3_1_1_DWA_*, Dämonin HQ_3_1_*_DEM_*) mit eigenen Startstellen und Novizinnen, dazu HQ_3_2_2_nosera_* für alle anderen als Seraphim.

Wahl der Klasse: -autopilot-class <n> (Nummern wie -class: 1 Seraphim, 2 Gladiator, 3 Kampfmagier, 4 Dunkelelfe, 5 Waldelfe, 6 Vampirin, 8 Zwerg, 9 Dämonin), im Launcher auf dem Reiter Autopilot "Hero class", im Skript `tools/autopilot.ps1 -Class <n>`. Der Lauf nimmt dann `01_start` (die Route klickt mit hero class die Figur der Klasse) und die Abschnitte aus `tests/playthrough/klasse<n>/`. Solange es dort keine Route gibt, meldet der Start das. Für neue Klassen liefert ein Abschnitt mit einer absichtlich scheiternden `expect`-Zeile den Bericht mit Figuren, Quests, Auslöseflächen und Besitz.

**Gladiator** (`-Class 2`, Karte 3706, `tests/playthrough/klasse2/`, Skriptbaum `TYPE_NPC_GLADIATOR`, Quests `HQ_3_1_*`): `02_arena` und `03_garnison` laufen am 09.12.2026 ohne Hilfe in 44 s. Weg: Julius (`res:17086`) ansprechen (Quest 1 endet, Quest 10 beginnt); das Gitter der Arena (`GLAD_START_GITTER02`, Typ 5674) öffnet die Auslösefläche `arenator10` bei 3792..3796,336..340, die der Held betritt (`walk 3794 338`); der Gang dahinter endet in einem Teleport (`teleportTrigger14_rg1`) auf den Kampfplatz in Ancaria bei 3300,2715, wo der Löwe Kura (Typ 689, 1 Treffer) und danach der Orkwürger Aruka (Typ 86, kommt erst nach Kuras Tod, `tot1_1`) angreifen; zurück in die Arena (`teleportTrigger13_rg1` an 3290,2715), Julius ansprechen (Quest 10 endet, Quest 20 beginnt), er und die Wächter greifen an (Kampf mit `protect on`, 5 Tötungen), mit Julius' Tod endet Quest 20 (`tot2_2`) und Quest 30 beginnt; die Agentin Rocheford (`res:17089`) ansprechen, durch den Gang im Norden (3778,328: Teleport nach Ancaria bei 3338,2602, dort Goblins) und rund 150 Zellen zu Fuß zur Garnison (3385,2528, Auslösefläche `win30`). Dort bleibt Quest 30 offen, bis er Kommandant Romata (`res:17085`) anspricht (`04_romata`, 09.12.2026, ohne Hilfe, 12 s): sein Dialog `auftrag22` (Bit 0 der Variable "31", gesetzt von `QIS_OnEnter1`) beginnt Quest 31, und `QIS_OnEnter31` ruft `win30` selbst auf, das Quest 30 beendet; die Auslösefläche `win30` an der Garnison braucht es dafür nicht (für sie gibt es keine Bindung, kein `OMO30win30`, nur den Aufruf `CallFunktion win30` in `QIS_OnEnter31`). Romatas Text ist derselbe wie bei den Seraphim (Treville in Porto Vallum, Empfehlungsbrief, 2.300 Gold); Quest 31 hat dieselben Ziele wie Quest 22 der Seraphim (Treville `res:18101`, Kompass 3217,2771). Der frühere Verdacht, Quest 31 beginne über `OMO-1leave_rg1` erst mit Quest 41, war falsch (`leave_rg1` ist nach dem Textschlüssel seines Dialogs NPC_THEREISNOPLACELIKEHOME vermutlich der Weg aus der Region). Weiter ab Treville: nicht gefahren; ab Quest 43 sind die Skriptbäume gleich, die Abschnitte `09_porto` bis `23_braverock` ließen sich mit denselben Eingaben fahren, ob die Wege für den Gladiator tragen, ist nicht geprüft.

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
| `09_porto` | S11 | über die Steinbrücke und die Straße nach Porto Vallum zu Sergeant Treville, Quest 22 abgeben, Quest 43 | läuft, 10 Hilfen |
| `10_wilbur` | S11 | in die Festung der Orks, den Anführer besiegen, mit Wilbur sprechen | läuft, 3 Hilfen |
| `11_valor` | S11 | zurück zu Prinz Valor, Quest 43 abgeben, Quest 44 | läuft, 4 Hilfen |
| `12_krahfels` | S11 | die Rune bei Valor aufheben, durch das Tor zur Festung, die Straße rund 1.070 Zellen nach Westen bis vor Krähenfels | läuft, 7 Hilfen |
| `13_demordrey` | S11 | rund 720 Zellen nach Norden bis in den Hof von Baron DeMordrey | läuft, ohne Hilfe |
| `14_baron` | S11 | Quest 44 abgeben, Quest 45 | läuft |
| `15_hauptmann` | S11 | rund 950 Zellen zu DeMordreys Hauptmann | läuft, ohne Hilfe |
| `16_verrat` | S11 | der Hauptmann greift an, Wilbur fällt | läuft, 1 Hilfe |
| `17_wilburs_tod` | S11 | Wilbur ansprechen (`touch`), Film des zweiten Akts, Quest 45 abgeben, Quest 51 | läuft, 1 Hilfe |
| `18_lindwurmpass` | S11 | Quest 51 am Brückenwächter, weiter zum sterbenden Soldaten (rund 2.200 Zellen) | läuft, 14 Hilfen |
| `19_wasser` | S11 | Wasser holen, Quest 52 abgeben, Quest 53 | läuft, 37 Hilfen |
| `20_vilya` | S11 | Vilya aus ihrem Haus holen, Quest 54, den Hauptmann am Westtor besiegen | läuft, 21 Hilfen |
| `21_waldfeste` | S11 | zur Waldfeste, Quest 55, das Tor in die Wüste | läuft, ohne Hilfe |
| `22_khorad_nur` | S11 | Torwächter und Orkschamane von Khorad-Nur, Dämonenhorn: Quest 55 endet, Quest 56 beginnt | läuft, 14 Hilfen |
| `23_braverock` | S11 | Lara Aisha (`res:18239`, Quest 56 endet), der Spitzel Pry (`res:18243`), Quest 57 beginnt, zur Taverne der Hauptstadt (2506,2194) | läuft, 4 Hilfen |

### Erkundung (noch nicht im Beweislauf)

| Abschnitt | Inhalt | Stand |
|---|---|---|

## Lücken

Zurzeit hält keine Zeile `gap` den Lauf auf: er endet nach `23_braverock` mit offener Quest 57 (Quest 55 endet im Gespräch mit dem Dämonenhorn, Quest 56 beginnt, Lara Aisha und der Spitzel Pry beenden sie und beginnen Quest 57).

- `23_braverock` läuft seit dem 09.12.2026 im Beweislauf (Exitcode 0 nach 876 s, 4 Hilfen; der Weg von Khorad-Nur nach Braverock ist rund 2.200 Zellen weit). Weiter ab der Taverne: Pry geht hinein, die Auslösefläche `OMO57TaverneEingang` und `OMO57Follow1_57` bis `OMO57Follow2_57` führen den Helden hinter ihm in die Kanalisation (Skript `TYPE_NPC_SERAPHIM`, Funktionen `Init57`, `exit56`); dort ist nichts gefahren.
- `talk` und `touch` zählen den Klick, wenn die Kreatur danach weg ist (Dämonenhorn `res:18238`: `Cinematic2` beginnt Quest 56 und entfernt sie), `22_khorad_nur` nutzt es.
- Die Zahl der Hilfen ist hoch (139 bis zur Taverne in Braverock, 135 bis Khorad-Nur): Abschnitt 19 mit 37 und 20 mit 21 sind die größten Stellen. Der Held ist mit Stufe 11 bis 14 unterwegs (Spielzeit 9.700 s, rund 640 Tötungen) und kämpft sich durch dichte Goblinlager.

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
