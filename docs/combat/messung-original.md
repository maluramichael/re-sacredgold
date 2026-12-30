# combat: Messungen gegen das Original

Teil von [module-combat.md](../module-combat.md).

## S9: Der erste Kampf gegen die Exe

Gegner am Start einer neuen Seraphim (belegt an `bin/TYPE_NPC_SERAPHIM`): vier Goblinkrieger 76 in `Sector51039Init` (3317,2518 bis 3295,2543), zwei Diebe in `Sector50040Init` (314 mit dem Dolch 1712, 313 mit dem kurzen Bogen 1732), Hasen 516 aus den Füllungen; Sektorstufen 1 bis 4, keine dieser Kreaturen mit Stufenmarke `1F`. Wölfe kommen erst in den Sektoren der Stufen 25 bis 38 im Westen und Norden (übernommen, `spawning.md` "The start of the Seraphim").

### Zufall je Schlag

Selbst in der GOG-Exe 2.28 gelesen (Disassembly), für einen Schlag ohne Kunst und ohne Wirkungen aus Gegenständen:

| Nr | Wurf | Stelle |
|---|---|---|
| 1 | Schaden des Getroffenen, je Schadensart mit verschiedenen Enden einer (wird nicht gelesen) | `0x56B6CC` ruft `0x568D70`, Würfe `0x569FA6`.. |
| 2 | Schaden des Angreifers ebenso, auch wenn er danach verfehlt | `0x56B965` |
| 3 | Treffer: `(rand() % 1001) * 0,001f <= Chance` | `0x56C10A`..`0x56C12E` |
| 4 | nur nach Treffer mit einer Waffe: `rand() % 100` (Betäubung 862, auch ohne die Wirkung) | `0x56D685` |
| 5 | Gift nur bei Giftschaden über dem Widerstand (`0x56DFCF`); gegen den Helden `rand() & 1` für den Niederschlag | `0x56DFFC`, `0x56E3B4` |

Um den Schlag herum, ebenfalls selbst gelesen: am Anfang jedes Schlags des Helden ein bis zwei Würfe der Angriffsvariante (oben); am Anfang eines Schlags ohne Kette `rand() & 3` jeder Kreatur (Parade, `0x4E4ED9`); an seinem Ende `rand() & 3` nur für Typen mit Marke, nach den Proben von Ziel, Sicht und Abstand (`0x4E7CB1`); beim Tod nach Beute und Erfahrung die Todesbewegung (`0x53EF90`) und, für Kreaturen, die bluten, `rand() % 101` (`0x53F38F`).

`rules::resolve_strike` zieht in dieser Folge (`rules_strike_order`). Gleich ist damit das Ergebnis eines Schlags bei gleichem Zustand des Zufalls an seinem Anfang. Die Folge über einen ganzen Kampf ist nicht erreichbar: das Original teilt einen `rand()`-Zustand mit KI, Effekten und Ton, und die Engine zieht dazu eigene Würfe (Stimme des Helden).

### Gleich befunden

Trefferchance A / (A + D), Schaden nach Widerstand und Dämpfung, Faktoren der Schwierigkeit, Schadensgrenze, Niederschlag, Kampfwerte von Seraphim, Wolf und Goblinkrieger (an `Creature.pak` und `Weapon.pak`: `rules_creatures`, `rules_heroes`), Erfahrung und Stufenaufstieg, Beutechance 350 Promille und Mischung, Trefferzeitpunkt aus `MOTIONS.PAK`, Reichweite R, Wecken, Kette des Helden.

### Korrigiert

Würfe je Schlag (oben), Treffer bei Wurf gleich Chance, Schadensenden doppelt genau abgeschnitten (3,33f gibt 332 Hundertstel), `WaffenAll` nach der Stufe des Angreifers ohne Umrechnung auf Bronze, Gift ohne Wurf bei p <= q, Reichweite der Trefferprobe (war vertauscht), Kette nach Marke, Lauf oder Gang, Flucht ohne Klasse 1 und 5, Todesbewegung, Beute vor Erfahrung, Hasen und andere friedliche Tiere nicht angreifbar, `CreateNPC`-Stufe beim Höchsten des Sektors gehalten, Stufe der Füllungen, Champions nur aus Füllungen, Typwahl der Beute nach der Stufe der Kreatur vor der Itemstufe, "mindestens 1" der Itemstufe mit zweitem Wurf.

### Beute: Arten und Würfe

Selbst gelesen (`0x55A391`..`0x55A7D0`, `0x5598B0`), je Durchgang nach dem Qualitätsschlüssel:

| Nr | Art | Wurf |
|---|---|---|
| 1 | Trank | `rand() % 1000 < DropSaft` |
| 2 | Rune, nicht für Tiere (Klasse 6) und nicht, wenn diese Kreatur die letzte Rune gemacht hat (`0xAD3FFC`) | `rand() % 1000 < r * UpgradeDrop`, dann `rand() % 123` aus der Tabelle `0x9565A0`; die Kreaturtypen 516, 592, 593 und eine Rune ohne Kunst (Items.pak `+0x6A`) geben einen Trank |
| 3 | Gold | `rand() % 1000 < DropGold`, Tiere immer; sonst ein zweiter Wurf, den nur Geister (Klasse 11) lesen: `< 600` |
| 4 | Waffe | `rand() % 1000 < DropWaffe` (auch für Geister gezogen, die keine bekommen), dann `rand() % 3` (ungleich 0: ohne Prüfung der Satzstufe) und `rand() & 1` (0: nur Teile der Heldenklasse) |
| 5 | Rüstung | `rand() % 1000 < DropRuestung`, dann `rand() % 3`, `rand() % 11` (Zaumzeug einmal neu), `rand() & 1` |
| 6 | Schmuck, sonst Dolch 1712 | hat diese Kreatur den letzten Schmuck gemacht (`0xAD4000`): Dolch ohne Wurf; sonst `rand() % 3` (1 Amulett, sonst Ring), `rand() & 1` |

r (`rules::rune_factor`): x = Heldenstufe mal `RunenProLevel` der Klasse (Sprungtabelle `0x559BC8`) durch (getragene Runen / 3 + Summe der Kunststufen); x^5 bei x > 1 oder Boss und Champion, sonst x^4 mal der Gewichtung der Kreaturstufe; in 0,01 bis 2, für Boss und Champion mal 1,5. Gold: der Haufen würfelt `rand() % 13` auch unter Stufe 5. Belegt (`rules_runes`): ohne Runen und Künste 8,3 % der Beute Runen, je Kreatur höchstens eine Rune und ein Schmuck. Nicht gezählt: Runen im Lager (die Engine hat keins). Vermutet: die Merker `0xAD3FFC` und `0xAD4000` stehen nicht im Spielstand (die Engine speichert sie nicht). Die Typwahl selbst (`0x5C7FA0`) steht in `module-rules.md`.

### Offen, für den Ausgang des ersten Kampfs wichtig

- **Waffen:** die Goblinkrieger von 51,39 halten nichts (übernommen, `items.md` "Example: a goblin's dagger"); Füllungen oben, "Waffen und Rüstung der Füllungen". Es fehlen Fernkampf und die Haltung bewaffneter Kreaturen.
- **Abwehr der Kreaturen** (`0x4E4ECF`): der Wurf `rand() & 3` am Anfang jedes Schlags ohne Kette wird gezogen. Nicht gebaut ist die Folge: bei 1, kämpfendem Helden und Platz 53 + c im Modell schlägt die Kreatur nicht, spielt die Abwehr und hat D mal 2 (braucht die Plätze des Modells aus der Szene). Für die ersten Gegner und den Wolf ändert das nichts (belegt an `models.pak`: Goblinkrieger und Wolf ohne Platz 53, die Diebe haben nur 53 und 54 und brauchen mit Dolch den fehlenden 58), dort ist der Wurf allein genau. Ebenso die Abwehr des Helden mit Umschalt.
- **Klick des Helden:** im Original beginnt der Schlag zwei Takte nach dem Klick (`ai.md`, gemessen), hier im nächsten.
- **Zeitpunkt der Stufe:** im Original beim Erzeugen, bei Füllungen eine Stufe je Lauf; hier je Kreatur beim ersten Kampfkontakt. Die Stufenmarke `1F` von `CreateNPC` wird nicht gespeichert (am Start trägt sie kein Gegner). Ein Sektor ohne Spawnwerte gibt im Original Stufe 0.
- **Beute im Kleinen:** keine Beute von den Typen 71 und 75, Unikate und Setteile als eigene Schlüssel.
- **KI im Kleinen:** der zweite Wurf beim Herankommen fällt im Original erst am nächsten Takt und nur, solange die Kreatur läuft (hier zusammen mit dem ersten), Zurückweichen näher als R - 15 und Wegschieben durch den Helden, Plätze für den zweiten bis vierten Gegner, Leine bei 2.500, Flucht nur auf gerader Linie (ist sie verbaut, bleibt die Kreatur und kämpft weiter), große Typen mit 0,357 der Trefferweite (`0x4EA281`), Todesplätze 229 bis 233, Modelle ohne Platz 174 (dort ohne den Wurf für 228), ein weiterer Wurf der Typen 140 bis 146.
- **Trefferbewegung:** im Original auch bei Fehlschlägen und über dem eigenen Schlag, beim Helden nur im Stand; mit Gewicht über der laufenden Bewegung.

## Ist der Kampf zu hart? Gemessen gegen das laufende Original

Karte 3608, 07.12.2026, Seraphim auf Bronze, Orakel unter Wine (`docs/slice.md`). Die Heldin wurde per Maus von der Kapelle über die Straße bis in die Festung der Orks gefahren, das Leben bei Bedarf im Speicher aufgefüllt, gelesen wurde aus `/proc/<pid>/mem`: Objekttabelle bei `[0xAD5C40]`, Kreaturen mit der vtable `0x891184`, Typ `+0x10`, Lage `+0x1C`/`+0x20`, KI-Zustand `+0xFC`, Ziel `+0x104`, Aktion `+0x150`, Seite `+0x1F0`, Gruppe `+0x249`, Stufe `+0x3FE`, A `+0x402`, D `+0x406`, physischer Schaden `+0x42E` bis `+0x41E` mal Faktor `+0x43E` plus `+0x44E`, Faktoren für A und D `+0x48E`, `+0x492`, Leben `+0x4D8` von `+0x4D4`.

**Ergebnis: Werte, Schaden, Regeneration und Tränke sind nicht härter als im Original.** Ausnahme ist der Takt: nach einem Schlag ohne Kette schlägt eine Kreatur hier etwa ein Zehntel früher wieder (offen, Karte 3615).

| Größe | Original | Engine |
|---|---|---|
| Heldin Stufe 1: Leben, A, D, Waffe | 119, 28, 26, 30 bis 33 | 119, 28,5, 26,4, 29,8 bis 32,6 |
| Goblinkrieger 76 (Stufen 1 bis 6), 128 (5), Ork 38 (5, 6): Leben, A, D, Schaden unbewaffnet | wie die Engine, A und D als Grundwert mal Faktor abgeschnitten | z. B. 76 Stufe 4: 82, 25, 29, 15,1 bis 27,9 |
| bewaffnete Orks der Festung (Stufe 6) | Schaden 40 bis 125 | 45 bis 121 |
| Treffer der Heldin an Goblins Stufe 1 | 24 bis 27 | 25 bis 27 |
| Treffer der Goblins an der Heldin Stufe 1 | 7 bis 11 (small sample; counted later: 6 to 11, `module-combat.md` "Counted fights") | 7 bis 10 |
| Schläge eines Goblins neben der Heldin | etwa alle 1,5 s | alle 1,3 bis 1,4 s |
| Regeneration ohne Feind (Stufe 1) | 1 Leben je 0,73 s | 1,38 je Sekunde |
| kleiner Heiltrank, Zahl am Start | füllt von 20 auf 174 von 174, 3 Stück | voll, 3 Stück |
| gleichzeitige Angreifer | bis 14 hinter der laufenden Heldin | bis 5 |
| feindliche Kreaturen in 9 Sektoren der Goblinlager | mindestens 130 | 147, nach den Rudeln 135 |

Auf demselben Stück (3303,2545 bis 3207,2770) nahm die Heldin im Original 1.478 Schaden, in der Engine (schon ab der Kapelle gezählt) 568, bei etwa gleich vielen eigenen Treffern (71 und 69). Der Fahrer des Orakels wehrt sich schlechter als der Autopilot; die Zahl sagt nur, dass das Original dort nicht leichter ist.

Geändert: die Rudel der Füllungen (`module-flow.md` "FillSector"), die größte belegte Abweichung zu Lasten der Heldin.

Offen:

- Gezählt waren am laufenden Original 10 bewaffnete von 36 Goblinkriegern der Stufen 3 bis 7. Das widerspricht dem Code nicht, wenn die Gezählten aus `CreateNPC` kamen: eine Füllung der Lager gibt jedem Goblinkrieger eine Waffe (Regel mit 100 % auf Pool 71, Anlegen oben, kein weiterer Weg, der sie nimmt, in `0x47C610`, `0x47F8E0` und `0x480D40`). Die Sektoren des befahrenen Stücks haben aber keine Goblinfüllung (erst Spalte 49 westlich davon): im Skriptbaum der Seraphim hat kein `FillSector` der Spalten 50 bis 52 (Zeilen 38 bis 45) den Typ 76, dort stehen die 44 Goblinkrieger der `Init`-Funktionen (Sektoren 50 bis 52, Zeilen 39 bis 42), von denen nur 20 einen Gegenstand haben (45 %). Vermutet, nicht bewiesen: Ort und Herkunft der Gezählten sind nicht festgehalten. Entscheiden würde eine Zählung, die je Goblin die Lage `+0x1C`/`+0x20`, die Füllmarke Bit `0x80` von `+0x2B8` (setzt nur der Kreaturenmacher der Füllungen, `0x4811B7`) und beide Handplätze liest, `+0x1D4` (Schild, Bogen) und `+0x1D8` (übrige Waffen): tragen alle mit Marke eine Waffe, stimmt die Erklärung.
- Vermutet, nicht gemessen: der leichte Anfang eines Spielers kommt aus dem, was der Autopilot nicht tut: Beute anlegen, Heiltränke sammeln, Kampfkünste (und bis Karte 3717 Punkte verteilen).
