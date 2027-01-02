# script: Funktionen der Skripte

Teil von [module-script.md](../module-script.md).

## Funktionen der Kreaturen (05 und 60)

Stand 07.12.2026, Karte 3592. Selbst an der GOG-Exe gelesen (capstone), den Weg dorthin zeigte OpenSacred `docs/re/netscript.md` "The deaths' functions" und `ai.md` "Dormant and awake".

### Belegt

- Der Skriptmanager (`0xAACF80`) führt bei `+0x358` eine Liste von Sätzen zu 68 Byte: Kennung des Objekts und Funktionsname (64 Byte), angehängt über `0x4B9740`.
- `CreateNPC` (`0x482510`): `05` (Fall `0x4827F4`) merkt den Namen, `60` (Fall `0x482835`) den Namen mit Vorsatz `See:`; beide kommen mit der Kennung der neuen Kreatur in die Liste (`0x4838F6`, `0x4839C0`). `60` setzt außerdem Bit `0x400000` des Flagworts `+0x1F4` (`0x4839E2`).
- `SetNPCState`: `05` nimmt erst die Einträge der Kreatur für Tod und Sicht heraus (`0x461FBC` ruft `0x464330`) und hängt dann den neuen an (`0x462038`), `60` hängt seinen an (ab `0x46204B`).
- `0x464330` (mit gesetztem drittem Wert) entfernt die Einträge ohne `:` und die mit `See:`, nicht aber Namen mit `wegw` am Anfang (`0x464482`). Mit gelöschtem dritten Wert entfernt es `Take:` und `Use:`.
- Tod (`0x53E915` im Zustand 9 der KI, `0x52F769` im Ereignisempfänger): `0x4A71F0` mit leerem Namen liefert den ersten Eintrag der Kreatur, der nicht mit `Take:`, `See:` oder `Use:` beginnt. Gibt es einen, gehen die Einträge aus der Liste und `0x46BF40` führt die Funktion dieses Namens mit der Kreatur als Zusammenhang aus (`0x46BA90`, also nur bei eingerichteter Quest). Hat die Kreatur danach Leben, steht sie wieder auf (`0x53E460`).
- Leben heißt: KI nicht im Zustand 9, Handlung nicht 6, Leben nicht 0 (`0x549080`).
- Sicht (`0x59F580`, "Wecken"): bei gesetztem Bit `0x400000`, wenn der Held unter 600 entlang x und 400 entlang y steht (`0x59F610`, `0x59F628`), unter 1,0 rad (`0x89066C`) um die Blickrichtung auf der Fläche des Bildschirms (`0x59F810`) und auf geradem Weg (`0x4FCC80`). Dann läuft der erste `See:`-Eintrag, das Bit geht weg (`0x59F78F`), der Eintrag bleibt.
- Die Liste steht im Spielstand des Originals (`0x466ACC`, siehe `module-savegame.md`).

### Umsetzung

- `NpcSpawn::death_function` und `sight_function`, an der Kreatur `Creature::death_function`, `sight_function`, `sight_pending` (statt der Liste; mehr als den ersten Eintrag je Art führt das Original nie aus).
- `Combat::kill` merkt die Todesfunktion vor, `GameSession::update` führt sie nach dem Kampfschritt aus (eigene Festlegung: gleiches Bild, aber ohne dass ein erzeugendes Skript die laufende Schleife trifft). Die Sichtfunktion prüft `Combat::update` beim Umsehen des Helden (alle 0,3 s).
- `GroupIsDead` zählt Leichen als tot.
- Quest 9 der Seraphim hängt daran: sechs Räuber tragen `tot1`, die Magierin `tot1_1` (ruft `tot1`) und `onseeall_1` (ein Ton, einmal). `tot1` zählt `09gruppe` und setzt beim siebten Bit 2 von `09`.

### Offen

- Die übrigen Wecker von `0x59F580` (Erzeugen, `SetNPCState`, Gruppenalarm, Anwerben): bei uns weckt nur das Umsehen.

## SetHP, Attack und SetGroupState

Karte 3651, an der GOG-Exe gelesen (capstone).

### Belegt

- `SetHP` (52, `0x48E280`): das letzte `01` nennt die Kreatur, `hero` den Helden, ohne `01` gilt die Kreatur der laufenden Funktion (zweiter Wert des Aufrufs, `0x48E3EA`; der Walker gibt dort seine Kreatur weiter, `0x475680`). Das letzte `0B` wird auf 0 bis 100 gehalten. Ein Höchstwert unter 1 wird `(Stufe + 1) * 100`, das Leben `Höchstwert * n / 100` ohne Rest (Werte `+0x4D4` und `+0x4D8`, Zugriff `0x549460`, `0x549480`).
- `SetGroupState` (73, `0x49E760`) gilt für jedes Mitglied der Gruppe (`11`): die Modus-Marken wie bei `SetNPCState` (`12` bis `14` ab `0x49EA26`), `08` und `0E` für die Seite, `09`, `05` (nimmt erst die alten Einträge heraus, `0x49F741`, `0x49F7C5`) und `60`.
- `12` wakes a creature (flag bit 0); it does not change sides (the abbess of quest 59, `ScriptAni50`). Hostility is decided by the sides alone: `docs/module-combat.md`, "Seiten".
- `Attack` (92, `0x4A2B40`): das erste `01` oder `11` greift an, das folgende ist das Ziel; bei einer Gruppe als Ziel bekommt jeder Angreifer ein gewürfeltes Mitglied (Gruppen aus der Tabelle `+0x7510`). Der Angreifer bekommt das Ereignis `0x100` mit dem Ziel (`0x4A31EC`), das Ziel nichts.
- `SetNPCState` mit `11` trägt die Kreatur in die Gruppe ein (`0x4629D7`, Nummer in `+0x249`); `GroupIsDead` wartet dann auf sie. So bei den drei Lords der Quest 7608, Test `uw_quest_demon_lords`.
- `0A` nimmt den Dialog, bei `SetNPCState` (Leser ab `0x48C146`, Wirkung ab `0x461DEB`) und `SetGroupState` (`0x49EB48`, `0x49F5B3`). Es schreibt denselben Wert wie `09`, bei beiden im Datensatz gilt das letzte. Eine Zahl ungleich 0 sucht den Eintrag der Dialogtabelle mit dieser Kennung (erstes i32); alle 16.460 Einträge tragen dort -1, also findet keine Zahl einen Eintrag und jede nimmt den Dialog. Die Skripte schreiben nur `0A:0` (11.121-mal in `SetNPCState`, 119-mal in `SetGroupState`, alle 20 Verzeichnisse gezählt).
- Ohne `09` und `0A` behält `SetNPCState` den Dialog (Vorgabe -2, `0x461DF6`). `SetGroupState` beginnt auch mit -2 (`0x49E7FC`), fragt aber nie danach und nimmt jedem Mitglied den Dialog (`0x49F5B9`). Umgesetzt in `GameScriptHost::set_dialog`, Tests `uw_state_takes_dialogue` und `uw_quest_demon_lords`.
- `SetGroupState` with `51` (`0x49EC01`, branch `0x49ED3A`) destroys every living member (`0x49F0BD`, `0x49FAF0`) and applies no other tag of the record, whatever else it says. Dead members are skipped: the body, its dialogue and its functions stay. The object manager frees the member itself (`0x5FBDB0`), the handler calls no death function, and `GroupIsDead` holds afterwards. Implemented in `Population::remove_living_group`, test `uw_group_state_removes_group`.
- Eine Leiche bleibt liegen, solange ihr Flagwort `0x2000` trägt (Tag `45`), ein Eintrag in der Funktionsliste für sie steht oder sie einen Dialog hat (`0x542937` bis `0x5429D0`).

### Umsetzung

- Der Host gibt `SetHP` und `Attack` an den Kampf (`Combat::script_health`, `script_attack`); Befehle des Startskripts warten, bis es ihn gibt.
- Ein Kampfzustand kennt seinen Gegner (`CreatureFight::target`, 0 der Held; Spielstandabschnitt `CTGT`). Schläge zwischen Kreaturen laufen über dieselbe Auflösung wie die gegen den Helden.
- Wer ohne Zutun des Helden stirbt (`SetHP` 0, Schlag einer Kreatur), gibt weder Beute noch Erfahrung (vermutet).
- `SetNPCState` `80` nimmt das Flag `0x2000` und den Dialog (`0x462252` bis `0x46226A`) und stellt bei einer Leiche den Todeszeitpunkt zurück, sodass sie etwa eine Sekunde später geht (ab `0x46226F`); hier geht sie sofort, sobald ihre 20 s um sind.
- Eigene Festlegungen: ein Ziel wehrt sich nach dem ersten Schlag, ein Befehl gegen eine Kreatur hält keine Leine zur Heimat, ein vom Helden getroffener Gegner wendet sich ihm zu, ein befohlener Gegner des Helden wird feindlich.
- Beim Verrat in Porto Vallum nimmt `AttackHero45` Wilbur 85 % und hetzt die Gruppe 45 auf ihn; er fällt in Sekunden, spätestens durch den Zeitgeber 45. Dessen Weg ruft `WillbursTot45`, das mit `SetHP` 0 tötet, und der Tod ruft dieselbe Funktion noch einmal: ihre Kreaturen entstehen dann doppelt. Das ist das Verhalten des Originals und bleibt so. Belegt an der Exe: `SetHP` (`0x48E280`) setzt nur das Leben (`0x549480`) und ruft keine Funktion; den Eintrag aus `05` entfernen nur ein neues `05` (`0x461FBC`) und der Tod selbst; beide Todeswege holen ihn (`0x4A71F0` bei `0x53E915` und, ohne Angreifer, bei `0x52F769`) und rufen ihn über `0x46BF40`, das die Funktion nach dem Namen startet, ohne zu prüfen, ob sie schon lief. Der direkte Aufruf aus `CheckWilbursTot45` lässt den Eintrag stehen. Fällt Wilbur durch die Wachen, läuft die Funktion nur einmal (Bit 6 ist nicht gesetzt, der Zeitgeber wird gelöscht).
- Tests `follow_betrayal` und `follow_betrayal_timer`.

### Offen

- `Attack` mit `67` (Kampfkunst oder Zauber) und mit Ortsangabe: umgesetzt ist nur `ECS_TELEPORT` (seit 22.12.2026, `GameScriptHost::cast_teleport`, Belege in `docs/abweichungen.md` Abschnitt 5), andere Zauber wirken Kreaturen noch nicht.
- Die Seiten (`0x548FB0`, Seite 13 bei einem Paar ohne Feindschaft) gibt es nicht, nur Freund oder Feind des Helden.
- Die Warteschlange im Animationsmodus: die Befehle wirken sofort.
- The effect `SetGroupState` `51` shows at the place of each member it removes (object type `0x30C`, `0x49ED51`), and the remaining tags of `SetGroupState`.

## Wiederaufstehen und `GroupGoto`

Karte 3603, an der GOG-Exe gelesen (capstone).

### Belegt

- Hat die Kreatur nach ihrer Todesfunktion Leben (`+0x4D8`), ruft die Exe `0x53E460` (`0x53E915`): KI-Zustand 0 und Leben gleich Höchstwert (`+0x4D4`). Der Anteil eines `SetHP` aus dieser Funktion zählt also nur als "mehr als 0".
- `SetHP` hält danach eine Kreatur an, die Leben hat und nicht lebt (`0x54E6D0`); unter 2 Leben tut der Halt nichts (`0x54E70C`). So hebt `SetHP` aus jeder Funktion eine Leiche auf ihren Anteil.
- `GroupGoto` (74, `0x49FC50`): `11` Gruppe, `04` Zelle oder `20` Weltpunkt, `7B`, `8A`. Das erste Mitglied geht zum Ort selbst, die Mitglieder 1 bis 4 um den gedrehten Versatz (20, 20) daneben, 5 bis 12 um (40, 40), die übrigen um (60, 60); der Winkel ist `rand() % 360`, mit Pi = 3,1415 (`0x890E18`), das Ergebnis wird abgeschnitten. Mit einer Zelle gilt das Stockwerk der Kreatur, mit einem Weltpunkt das seine.
- Mit `7B` werden die Mitglieder in ein Raster aus drei Spalten um die Zelle gesetzt (`0x49FE70`), mit `8A` entsteht an ihnen ein Effekt (Objekt `0x358`).
- Der Laufbefehl ist das Ereignis 4; es setzt den KI-Zustand 2 und ersetzt damit auch einen Kampf (`0x52F13D`).

### Umsetzung

- `Combat::finish_death` nach der Todesfunktion, noch im selben Bild: die Kreatur legt sich nie hin.
- `GameScriptHost::group_goto` bricht den Kampf der Mitglieder ab und gibt jedem den Laufweg wie `NPC_Goto`.
- Eigene Festlegung: wer auf einem Skriptweg ist, wird beim Umsehen des Helden nicht geweckt, sonst kehrten die Räuber sofort um. Ein Schlag des Helden beendet den Weg.
- Tests `creature_functions_rise` und `creature_functions_group_goto`. Zwei weit entfernte Räuber enden wie bei `NPC_Goto` am Ende des gefundenen Teilwegs.

### Offen

- Der Effekt von `8A`.

## Gegenstände, Belohnungen und Karte

Karte 3705. "Exe" heißt selbst an der GOG-Exe 2.28 gelesen (capstone), [OS] heißt aus OpenSacred `docs/re/` übernommen (`netscript.md`, `containers.md`, `items.md`, `maps.md`) und nicht nachgeprüft. Zahlen der Datensätze am Baum der Seraphim gezählt [D].

### Belegt (Exe)

- Fälle des Läufers: 135 `0x475DE5` ruft `0x4AF190`, 136 `0x4AF8C0`, 137 `0x4AFFF0`, 138 `0x4B0790`, 139 `0x4B0970`, 140 `0x4B0C00`.
- `SetDrop` (`0x4AFFF0`): zwei `02` und ein `0B`. Ist nur der zweite Typ eine Kreatur, werden sie getauscht. Kreatur heißt Items.pak-Kategorie 2, 3 oder 32 (`0x426610`). Chance 0 nimmt den vorhandenen Eintrag der Kreatur heraus (der letzte rückt nach, `0x4B0262`); ein neuer Eintrag entsteht mit beiden Typen, auch mit Chance 0 (`0x4B01D7`).
- Wurf (`0x4B06D0`): erster Eintrag des Typs, `rand() % 100 + 1 <= Chance`.
- Aufheben (`0x4AAAE0`): zuerst bekommt jeder Eintrag von `SetOnCollect`, dessen Typ eine Kreatur ist, den Gegenstand aus ihrem `SetDrop` (`0x4AAB2D` bis `0x4AABC1`); dann zählt der Eintrag des Gegenstandstyps herunter.
- `GiveStat` (`0x4B0790`): letztes `0B`, größer 0: so oft `0x580E90(7)`, ein freier Attributpunkt (`+0x23`) des Helden.
- `GiveSkill` (`0x4B0970`): letztes `0B`, größer 0: zum Wort `+0x3EA` des Helden (freie Fertigkeitspunkte).
- `AddHandel` (`0x48E4D0`): liest den Namen, sucht die Kreatur und schreibt nichts. Die Engine tut dasselbe (siehe "Questauswahl, Händler, Questbits und Waffenpools") und zählt den Befehl als umgesetzt, wenn der Name auf den Helden oder eine Kreatur trifft.

### Übernommen [OS]

- `SetOnKill` und `SetOnCollect`: erstes `02`, erstes `0B`, Funktion aus `05` oder `41`. Ein vorhandener Typ bekommt die neue Zahl (0 entfernt) und den neuen Namen, ein neuer braucht einen Namen.
- Tötungen zählen, gleich wer tötet, nach der Beute und vor der Todesfunktion (`0x534795`), nicht beim Tod ohne Töter (`SetHP` 0) und nicht beim ersten Tod eines Untoten, der wieder aufsteht (`0x534775` bis `0x534786`, [module-combat.md](../module-combat.md) "The undead that rise again"). All other undead (class 5) count at once. None of the 20 script trees names a type of class 5 in `SetOnKill` (SAC-9339).
- Jeder Schritt zeigt `<Typname>:<erreicht> <COUNT_MIDDLE> <verlangt>`, der letzte den Text 17631 (Töten) oder 17643 (Aufheben) und führt die Funktion aus. Ein gezählter Gegenstand geht unter die Questgegenstände statt in den Rucksack.
- Je Aufruf der Beute ersetzt der Gegenstand aus `SetDrop` die gewürfelte.
- `Gewinn` (125, `0x4AC940`): bis zu drei Zahlen (`0B`, `9F`) Art, Wert, Stufe 0 bis 5, nicht in der Funktion einer erledigten Quest. Art 1 Gold `(G[s] * v + 100) * (H / 2 + 1)`, Art 2 Erfahrung `(m + 2) * (E[s] * v + 100) / 2` mal Schwierigkeit (1, 2, 10, 20, 30), Arten 4, 8, 16, 32 je eine Kategorienliste (höchstens ein Gegenstand), 64 oder kein Typ eine Rune aus der Liste der Heldenklasse (`0x45F410`, `rules/reward_runes.cpp`; see "Reward runes" below); der Gegenstand liegt 40 Einheiten vor dem Helden.
- `SetCV` (103, `0x48DF30`): Kreatur nach Namen, Grundwert 0 bis 5, Wert auf 0 bis 100; Kampfwerte neu, das Leben behält seinen Anteil.
- `MouseEvent` (94, `0x4A6950`): `04` Zelle, `1D`/`1E` Text, `41` Funktion, `0C`/`0D` Rechteck, `10`/`0F` Art, `66` einmal. Je Zelle und Ebene bleibt der erste Eintrag. Mit Rechteck wird nur das Rechteck getroffen, sonst die Zelle auf der Ebene des Helden. Der Held geht hin (näher als zwei Zellen sofort), dann läuft die Funktion.
- `MachVersteck` (140): Text, Pool, Funktion, Zählervariable; so viele Plätze zufällig aus dem Pool, je eine einmalige Klickfläche.
- `SetMapIcon` (97, `0x4A81F0`): mit Text und vier Zahlen ein Ortsname (Zelle, Krümmung, Winkel), sonst ein Ort der Lupe (Zelle, Art).

### Reward runes

`0x45F410` switches over the hero type and draws one entry from a fixed list (16, 12, 21, 17, 16, 16, 16, 13 runes for Seraphim, Gladiator, Battle Mage, Dark Elf, Wood Elf, Vampiress, Dwarf, Daemon). A draw is repeated, at most five times, when the type names no art (`Items.pak +0x6A` is 0) or its weapon record has flag `0x40` (`values +0x04`); in the lists that is 5383, 5564, 5622, 5635, 5769 and 5776. Five entries cannot be read by their class, in the original too: 5409 (Seraphim), 5377 and 5397 (Battle Mage), 5417 (Dark Elf) and 5403 (Wood Elf) name a spell of another class. The other caller of `0x45F410`, `0x45FC60`, is not built.

### Umsetzung

- Zähler, Beute, Karte und `SetCV` im Host (`script_ops_items.cpp`, `game/script_items.h`), Klickflächen, `Gewinn`, `GiveStat` und `GiveSkill` in der Interaktion (`interact/item_records.cpp`). Spielstandabschnitt `ITEM`; ältere Stände behalten, was das Startskript angelegt hat.
- Die Plätze der Verstecke liest die Interaktion selbst aus `AddPoolPos`, nur Pools mit "Versteck" am Anfang.
- `FillChest` war schon umgesetzt; `progress_script` hatte nie einen Behälter geöffnet und öffnet jetzt vorher einen.

### Vermutet (eigene Festlegung)

- Funktion eines vollen Zählers ohne Kreatur als Zusammenhang.
- `Gewinn`: Typwahl mit Qualität 15, Gegenstand ohne den Qualitätswurf der Exe, Sektorstufen aus `SpawnValues`, Stufe des Gegenstands höchstens die niedrigste des Sektors ohne die Zuschläge der Schwierigkeit.
- Klickfläche: statt des geraden Wegs zum Punkt genügen 300 Einheiten; Zufall der Verstecke aus dem Startwert der Sitzung.

### Offen

- `Waffenpool` (114): alle 906 Datensätze stehen im Startskript [D], danach ersetzt `bin\wea.bin` jeden Pool (`0x470B20` [OS]). Seit #3705 führt der Host die Pools mit (siehe "Questauswahl, Händler, Questbits und Waffenpools").
- `GiveStat`, `GiveSkill`: der einzige Datensatz je Baum steht in der Kopfgeldbelohnung hinter der Bedingung `9C:7`; seit #3705 gilt sie (Questbits des Helden), der Fortschrittslauf erreicht sie mit dem Stand "20 Kopfgelder erledigt" (Test `script_quest_bits`).
- Die Funktion `VERSTECK` legt ihren Fund mit `CreateObj` ohne Typ (Zufallsgegenstand, `0x4863D4` [OS]); das kann `CreateObj` noch nicht, ein Versteck gibt also nichts her.
- Zeiger, Mouseover-Text und Blinken der Klickflächen (die Kartenzeichen zeichnen die Karten, `module-hud.md` "Karten").
- `Gewinn`: Setteil nach Questzähler, Abfall der Erfahrung hoher Helden (`0x57E050`), Rune nach Nebenquests.

## Verhalten, Animation, Ton und Szene

`engine/game/script_ops_actors.cpp`, Zustand in `script_scene.h`, Tests `script_actors_sounds`, `script_actors_scene` und `script_actors_novice`.

### Belegt

Aus OpenSacred `docs/re/netscript.md` ("The anim mode and the creatures' queues", "The other kinds, the waits and the cinema"), `sound.md` und `saves.md`, dort am Code der GOG-Exe gelesen und hier übernommen, soweit nichts anderes steht:

- `SetAnimMode` (88, `0x47738B`) setzt ein Bit; solange es steht, warten Datensätze, die eine Kreatur nennen, in deren Schlange (`+0x588`). Je Welttakt (0,1 s) geht höchstens ein Eintrag, eine Schlange über 500 wird geleert. Solange sie nicht leer ist, ruht das eigene Verhalten der Kreatur.
- `SetCinemaMode` (134, `0x47740E`) setzt dazu das Kinobit: der Held hält an, die Welt nimmt keine Maus an (`0x6172ED`), die Oberfläche weicht zwei schwarzen Balken, die mit 30 Zeilen je Sekunde bis 64 von 768 wachsen (`0x758ED0`).
- `SetPlayMode` (89, `0x4A4040`) nimmt beide Bits sofort zurück. Keiner der 1.160 Datensätze nennt eine Kreatur.
- `Wait` (90, `0x59CAA5`): nur im Modus. `58` solange der Modus steht, `59` bis `5C` solange die andere kämpft, lebt, steht beziehungsweise bis sie steht, `5F` Sekunden (negativ Hundertstel) ab dem Datensatz. In den Daten kommen nur `58`, `5C` und `5F` vor.
- `PlayAnim` (91, `0x4A2550`): im Modus eingereiht (wartet, solange ein Skriptclip läuft, spielt einmal), außerhalb nimmt ihn nur Shaddar (Typ 700, `0x52E8AB`).
- `ActObj` (93, `0x4A4310`): erstes `01` Kreatur oder Held, zweites Objekt; die Marken `07 0F 26 2D` öffnen (Vorgabe), `06 10 27 2C` schließen.
- `Morph` (79, `0x4A15A0`): dasselbe Objekt mit neuem Typ; Name, Ort, Gruppe, Dialog, Funktionen und Ausrüstung bleiben, die Werte entstehen neu.
- `PlaySound` (104, `0x4A9730`): spielt sofort als eine Zeile zur Zeit; ohne `SOUND_FX` am Anfang kommt `SOUND_FX_` davor, ein unbekannter Name bleibt stumm, das Schließen des Fensters beendet die Zeile (`0x693FB0`). Mit zweitem `01` im Modus wartet der Ton in der Schlange dieser Kreatur.
- Die Namen stehen nur in der Exe (Tabelle `0x964870`). `engine/gamedata/sound_names.cpp` führt Kennung und Name der Töne, die die ausgelieferten Skripte nennen (selbst ausgelesen): von 1.059 Namen haben 843 einen Ton, alle Kennungen liegen in `sound.pak`, nur `JINGLE_WATER` (6528) ist eine Musikdatei.
- `AutoSave` (121, `0x4AC740`, selbst gelesen): nur die Tags `16`, `1D`, `1E` geben die Nummer (`0x4AC781`); die 88 Datensätze mit `01` speichern also nicht. Gespeichert wird in den ersten freien Platz, benannt nach dem Text.
- `SetFocus` (70, `0x49DAF0`, selbst gelesen): Ereignis 1 der Engine mit der Kennung, die Engine merkt sie als ihre geführte Kreatur (`+0x13C`, `0x619055`); `hero` ist der eigene Held.
- `Partikel` (99, `0x4A8BB0`): bis zu fünf Zahlen (Zelle, Farbe, Variante, Stockwerk) und Namen.

### Umsetzung und eigene Festlegungen

- Queued are `NPC_Goto`, `Teleport`, `Wait`, `PlayAnim`, `ActObj`, `Morph`, `PlaySound`, and since SAC-6025 `CreateObj` (kind 11, second `01` names the creature, `0x486CB2`) and `CallFunktion` with a creature (kind 12, `0x4813D0`). Modes, focus and queues are saved (section `SCEN`), running clips are not. A queued `CreateObj` with a trigger (`29`) or contents (`41`) would act at once: no shipped record has both.
- Der Held hat keine Schlange: seine Datensätze wirken sofort oder, bei `Wait` und `PlayAnim`, gar nicht.
- A queued call runs after the queue step, in the session (`take_calls`). Quest 72 needs both kinds: `ScriptAnimShareef` lays the five elements one by one as Shareefa reaches each place, and `AnimEnd72` (`Init73`, the sacred symbol) comes last; before, all of it happened at once (test `script_actors_forge`). `QIS_OnEnter56` now also turns the camera back after its scene.
- `Attack` wirkt auch im Modus sofort. Im Original wartet er und kämpft ohne `67` gar nicht (`0x59E3D6`).
- Ein eingereihter Weg ohne Ebene nimmt die beim Losgehen, nicht die beim Datensatz. So kommt die erste Novizin wie bisher an der Treppe (3237, 2524) an (`script_actors_novice`).
- Ein Weg in nicht geladene Sektoren gilt für die Schlange als erledigt, die KI holt ihn nach.
- Ein eingereihtes `Morph` setzt die Werte neu wie das sofortige (im Original behält es Stufe und Leben).
- Wartezeiten laufen mit der Spielzeit statt mit der Uhr des Rechners.
- `AutoSave` richtet sich nach der Option "autosave" und speichert nicht im Mehrspieler und nicht unter dem Autopiloten. Der Auto-Save der Engine (Karte 3343, `docs/module-savegame.md` "Auto-Save der Engine") ist ein anderes Ding mit eigenen Schlüsseln; am Befehl hat sich nichts geändert, nur sucht "der erste freie Platz" jetzt in 1 bis 89, weil 90 bis 99 dem Auto-Save gehören.
- `SetFocus` führt nur die Kamera, Klicks gehen weiter an den Helden.
- Clips laufen mit Tempo 1; ohne Darstellung (Tests) dauern sie 1,5 s.
- `ActObj` geht als `SetObjState` an die Interaktion und spielt die Bewegung auch an einer schon offenen Tür.
- `Partikel` wird gesammelt (`take_particles`) und in `scene/particles.h` gezeichnet (docs/module-game.md "Partikel"). Es zählt als umgesetzt für die Varianten 1, 2, 4, 10 und die Statuen-Form (zwei Zahlen, kein Name: heilt den Helden ganz, hält ihn an, goldene Funken, Ton 7002); Variante 0, 3, 5, `n0` -2 und ein zweiter Name nicht.

### Offen

- Partikel: die Wirkung 33 der Statuen (`statue_ok`) samt Niederknien, die Varianten 0, 3, 5 und 6 bis 12, Zauberblicke (`n0` -2), die Warteschlange und das Löschen nach Name.
- `PlayAnim` 255 (Vilya tragen) und das Festhalten von Shaddars Clip 163.
- `PlaySound` mit Tag `16` (Name aus dem Interpreter, 11 Datensätze) und `JINGLE_WATER`.
- Nicht gehört und nicht im Fenster gesehen: Zeilen, Balken, Kamera, Clips.
- `progress_script_host` (`tests/test_progress.cpp`) läuft in zwei Sitzungen (Grundspiel und Add-on, je mit dem Baum der Seraphim). Je Sitzung: Start, jede Funktion einmal, dann jede Quest eingerichtet und betreten und jede Funktion noch einmal. Erst dann stehen die Kreaturen und Objekte, die `SetFocus`, `Wait` und `ActObj` nennen (`SetFocus` kommt im Grundbaum der Seraphim nicht vor, nur im Add-on, bei der Gladiatorin und in den gemeinsamen Bäumen).

## Pools

Karte 3705, an der GOG-Exe gelesen (capstone). Umsetzung `engine/script/pools.cpp`.

### Belegt

- `AddPoolPos` (108, `0x4790C0`) und `AddPoolRgn` (112, `0x47B480`) hängen Einträge zu 100 Byte an die DefPos-Liste des Skriptmanagers (`+0x334`): Art 2 oder 3 bei `+0`, Name bei `+4`, bis zu vier oder acht Zahlen ab `+0x44`. Ohne Namen oder ohne die ersten zwei (Ort) oder sechs (Fläche) Zahlen entsteht nichts; -1 gilt als fehlend.
- `GetPoolPos` (109, `0x4793D0`): nur mit Namen werden alle Orte des Pools gelöscht. Mit Ziel wird die DefPos des Ziels angelegt oder genullt, ein Ort gewürfelt (nur bei mehr als einem), hineinkopiert und aus dem Pool genommen; die Variable `PoolEmpty` wird 1, wenn keiner da war, sonst 0. Heißt das Ziel `PoolEmpty`, wird nur die Variable auf 0 gesetzt (`0x479839`).
- `GetPoolRgn` (113, `0x47B770`): wie 109 für Flächen, mit bis zu drei Zielen (erste Ecke, zweite Ecke, Punkt mit drittem Wert).
- `GetPoolPosition` (133, `0x47A0C0`): Pools, deren Name den ersten Namen enthält, die Zahl danach ist die Richtung. Mit `04` (kleinste, größte Richtung) würfelt jedes `92` eine noch nicht gezogene Richtung und schreibt sie in seine erste Variable, sonst nennt diese die Richtung; der Ort kommt unter den zweiten Namen. Die Pools bleiben. `PoolEmpty` wird 1, wenn nichts mehr da war.
- `ConstructVar` (`0x460720`) streicht auch jedes `+`, dem kein `VAR(` folgt; die Poolbefehle tun das, `Interpreter::expand` sonst nicht.
- In 2.28 lebt davon: das Startskript füllt die Pools `Versteck_<Gebiet>` [D]. Aus ihnen zieht `MachVersteck` (140, `0x4B0C00`) selbst: es sucht Einträge der Art 2 (`0x4B0ECC`) und nimmt sie heraus (`0x4B0FD8`) [E]. Die Skriptfunktion `SetzeVersteck` tut dasselbe, aber weder ein Skript des Seraphim-Baums noch eine Zeichenkette der Exe nennt sie [D][E]. Die übrigen Pools gehören zu den dynamischen Quests, die nie laufen.

### Eigene Festlegungen und Offen

- Die Pools stehen in einer eigenen Liste neben den DefPos (Spielstand `SWLD`).
- Ist bei 133 die verlangte Richtung leer, meldet die Engine `PoolEmpty`; das Original würfelt dort endlos.
- Die Bedingung `47` ("PoolEmpty") und `48` mit `LOC_RG`-Namen sind nicht umgesetzt. `SetzeVersteck` fragt dagegen mit `4A` die Variable `PoolEmpty` ab, das geht.

## Regionen und Questauswahl

Karte 3705. Umsetzung `engine/game/script_ops_pools.cpp`; "Gebiet" ist das Sektorbyte `+0x2C0` der `sectors.keyx`.

### Belegt

- `RegionChange` (116, `0x4ABB60`, `0x4ABFE0`, OpenSacred `netscript.md`): Paare `02` (alt, neu), Gebiet aus der Zeichenkette `69`. Alles im Gebiet nimmt den neuen Typ, Kreaturen auch Flagwort (außer `0x2000`), Seite (`08`, `0E`) und die getauschte Ausrüstung. Händler und Kreaturen mit `CreateNPC` `6B` über 0 bleiben. Solche Kreaturen mit einem ersetzten Typ gibt es in den Daten (`CreateNPC` mit `6B` 1), der Host merkt sie sich.
- `ReplaceSpawn` (96, `0x4A79D0`, Leser `0x47CF39`): zwei `02` ohne `19` sind ein Paar. Die Einträge wirken auf Füllungen eines `Enter` im Gebiet; ein geänderter Lauf bekommt Seite und Flagwort des Eintrags [OS].
- `FillRegion` (35) teilt Fall und Funktion mit `FillSector` (`0x47C610`), Gebiet ist das Rechteck `0C`/`0D` [OS][E].
- `SetRG` (37, `0x48F330`, dieselbe Funktion ohne Eintragen: `UnsetRG` 38) legt ein Rechteck mit Namen ab (`0x462CA0`, Skriptmanager `+0x348`) [E]. Jeder Datensatz der Fassung nennt `RES:1` (Acker) [D]; gelesen wird das nur von einem toten Zweig der KI [OS] (`ai.md`).
- `RegionFrei` (124, `0x475C70`): setzt Byte `+2` des Eintrags der Gebietstabelle (`0x61D450`, 256 zu 24 Byte) auf 100 (`0x61D540`) und meldet `REGIONPACIFIED` an den Ton [OS][E].
- `ActivateQuest` (117, `0x48D930`): macht eine Quest, die schon im Logbuch steht, zur aktiven (Hauptquests `+0x3A4`, andere `+0x3A8` je Spieler). Das Betreten einer Quest setzt denselben Platz (`0x46C316`, `0x46C34F`); die Kompassnadel liest `+0x3A4` (`0x4A5A2F`) [E].
- Die Tabelle Gebiet nach Region liegt bei `0x95CBFC` (ein Byte je Gebiet, Leser `0x602250`): ab Gebiet 0 `0 1 2 3 4 7 10 9 8 111 6 5 0 25 26 24 24 24 24 0 15 12 13 0 110` [E].

### Ohne Wirkung im Original

- `CheckForQuestPool` (25, `0x490A30`): sucht eine Vorlage in `0xAAC738`; alle `QuestPoolCode.bin` sind leer.
- `GetClientVars` (119, `0x490500`): liest nur für Kreaturen einer dynamischen Quest (`+0x94` nicht -1), die es nicht gibt.
- `RejectQuest` (126, `0x47603D`, `0x696060`): ein Spruch des Helden (`SOUND_FX_REJECTNQ<KLASSE>01` bis `11`), umgesetzt in `script_ops_quests.cpp`.
- Alle drei stehen im Abschnitt "Questauswahl, Händler, Questbits und Waffenpools" unten.

### Eigene Festlegungen und Offen

- `FillRegion` ohne Rudel und Typvarianten.
- `RegionChange` lässt das Gefolge des Helden aus und führt die Typliste je Gebiet für spätere `CreateNPC` mit `6B` 0 nicht: der einzige solche Datensatz (`Help11`, Typ 700) steht in keinem Paar.
- Kompass: nur Hauptquests; die verfolgte Nebenquest (`+0x3A8`) hat noch keine Anzeige.
- Befriedete Gebiete werden gespeichert, aber weder auf der Karte gezeigt noch angesagt.
- `Region<n>Init`, `Enter` und `Exit` laufen (siehe unten); dort entstehen unter anderem Figuren von Nebenquests und das einzige `FillRegion` mit Zahlen.

### Regionsfunktionen Region<n>Init, Enter und Exit (#3756)

Gebaut in `engine/game/region_runner.cpp`, geprüft in `tests/test_regions.cpp`.

- Region eines Sektors: sein Gebiet (keyx `+0x2C0`, im Speicher Byte `+0xD7` der Sektorinformation, `0x622D50`) durch die Tabelle `0x95CBFC` (`0x602250`) [E].
- `Region<n>Init` (`0x492880`) läuft vor dem Init eines Sektors (Aufruf `0x4936A7`), im Einzelspiel einmal je Region. Gelaufene Regionen stehen im Baum bei `+0x350` des Interpreters; auch eine Region ohne Funktion wird eingetragen (`0x492BF3` springt nur beim Index 0, die erfolglose Suche gibt -1) [E].
- `Region<n>Enter` (`0x492C90`) läuft am Anfang jedes Sektor-Enter (`0x493A27`) für die Region des Heldensektors, solange deren Zeichen "betreten" fehlt. Gibt es noch keine laufende Region (`0x94E088` < 0), wird es die erste schon betretene [E].
- `Region<n>Exit` (`0x493040`) läuft beim Verlassen eines Sektors (`0x4954E2`), wenn die laufende Region nicht die des Helden ist: Exit der laufenden, ihr Zeichen "betreten" fällt, laufend wird die des Helden [E].
- Doppelte Namen (der Baum hat viele): die Exe merkt sich den ersten und den letzten Index (`0x46A68F`) und führt erst den letzten, dann den ersten aus; ein mittlerer läuft nie [E].
- Was diese Funktionen erzeugen, bleibt stehen: die Marke für das Entfernen setzt `CreateNPC` nur während eines Sektor-Enter (`0x484FE8`, Byte `+0x12`), das Regions-Enter setzt nur `+0x10` [E].
- Der Spielstand des Originals hält den Baum mit beiden Zeichen (Schreiben `0x4670B9`, Lesen `0x469FB8`), nicht die laufende Region [E]. Unser Stand hat dafür den Abschnitt `REGN`; ältere Stände holen die Inits beim nächsten Sektorwechsel nach.
- Eigene Festlegung: das Original wechselt je Nachbarplatz zwischen Enter und Exit, hier erst Enter, dann Exit. Beim Laden eines Originalstands laufen die Regionsfunktionen mit den Sektorfunktionen neu, der gespeicherte Baum wird nicht gelesen.

## Questauswahl, Händler, Questbits und Waffenpools

Karte 3705 (Rest). Umsetzung `engine/game/script_ops_quests.cpp` (25, 36, 68 und 69 mit `HeroQBit`, 119, 126) und `script_ops_items.cpp` (114), Tests `script_quest_bits`, `script_reject_quest`, `script_quest_inert` und `script_weapon_pools`. "Exe" heißt selbst an der GOG-Exe 2.28 gelesen (capstone), [OS] aus OpenSacred `docs/re/` übernommen, [D] an den Daten gezählt.

### Belegt

- Bedingung `9C` (Fall der Sprungtabelle `0x499B2C`/`0x499AAC` zu `0x498BDB`, [Exe]): ruft `0x424D50(Schwierigkeit, Bit)`; ist das Bit gesetzt, ist die Bedingung falsch, sonst wahr (ein Bit ab 160 gilt als nicht gesetzt). `9B` ist laut OpenSacred `docs/re/fight.md` die Gegenseite (gesetzt = wahr) [OS], die Fälle nebenan habe ich nicht einzeln gelesen. Das Bit liegt je Schwierigkeit in 5 mal 160 Bits (`+0x5724` des Helden, 0x424D50 nimmt `[Schwierigkeit * 5 + Bit / 32]`); `SetVarBit` mit dem Namen `HeroQBit` setzt es (`0x424DA0`), `UnsetVarBit` löscht es (`0x49C160`) [OS].
- Die Daten fragen sie als "einmalige Belohnung" ab: `IF 9C:n`, Belohnung, `SetVarBit "HeroQBit" 0B:n` [D]. Die Kopfgeldbelohnung der Seraphim (`btn_Kopfgeldbelohnung`) gibt so beim 21. Kopfgeld `GiveStat 2`, `GiveSkill 2` und `Gewinn`, danach nur noch den kleineren `Gewinn` im ELSE. Im Grundbaum der Seraphim fragen 10 Datensätze `9C` ab (Bits 6, 7 und 8), im Add-on 18 `9C` und 5 `9B` (Bits 0 bis 4, 6 bis 9, 11, 101 bis 106) [D]; die Bäume der Klassen gleichen sich darin.
- `AddHandel` (36, `0x48E4D0`): liest sein `01`, die Kreatur dieses Namens oder der Held bei `hero`, schreibt nichts [OS][E]. Der einzige Datensatz je Baum (`lose901`) nennt den Helden.
- `GetClientVars` (119, `0x490500`): schreibt die Werte der dynamischen Quest der Kreatur in die genannten Variablen, nur wenn die Kreatur eine hat (`+0x94` nicht -1) [OS][E]. Die Auftraggeber macht allein `DQTrgRegion<n>`, die das Original schon am Namen ablehnt (`0x46BB72`), also gibt es keine solche Kreatur [OS][D].
- `CheckForQuestPool` (25, `0x490A30`): nennt eine Vorlage nach `01` oder `0B` und ruft `0x46EDD0`; ohne Vorlage (alle `QuestPoolCode.bin` sind leer) findet es nichts. Die 198 Datensätze sind 22 je Baum in 9 Bäumen und stehen in `DQStartRegion<n>` (Stichprobe `DQStartRegion1` und `2`), die das Original ablehnt: in der Praxis läuft der Befehl nie [OS][D].
- `RejectQuest` (126, `0x47603D`): liest die Operanden und ignoriert sie, ruft `0x696060`: `rand() % 11` über `REJECTNQ<KLASSE>01` bis `11` für die Klassen mit Zeilen im Ton, Zwerg und Dämonin sagen nichts (ihre Zeilen stehen in der Tabelle) [OS]. Die 66 Namen und Kennungen der sechs Klassen sind aus der Tabelle der Exe (`0x964870`) gelesen und in `gamedata/sound_names.cpp`: SERA ab 18339, GLAD ab 17206, MAGE ab 17952, DELF ab 16815, HELF ab 17575, VAMP ab 18716 [Exe].
- `Waffenpool` (114, `0x475F1A` [OS]): der letzte `02` kommt in den Pool `0B` (0 bis 254) des Interpreters, Doppelte bleiben. Nach dem Startskript liest der Start `wea.bin` über die Pools (`0x470B20`): jede Liste wird der ganze Pool, eine leere leert ihn [OS]. Die 906 Datensätze stehen im Startskript [D].

### Umsetzung

- `hero_qbit`, `set_difficulty` und `set_hero_class` am Host. Die Bits stehen in `ScriptWorld::hero_qbits` (Schlüssel Schwierigkeit mal 160 plus Bit) und im Spielstandabschnitt `SWLD` als Zählung am Ende; ältere Stände ohne sie laden ohne Bits.
- Der Host führt `weapon_pools()`; `set_combat` ersetzt sie nach dem Start durch `wea.bin` je Liste, `fill_items` liest von dort (vorher direkt aus `wea.bin`, gleiches Ergebnis).
- `RejectQuest` legt den Tonnamen in die Töne des Hosts (`take_sounds`, `last_reject`); gespielt wird er wie jeder Skriptton.
- `CheckForQuestPool` zählt als umgesetzt (`HostStats::quest_pool_checks`), wenn es keine Vorlagen gibt; `GetClientVars` (`client_var_reads`) und `AddHandel` zählen, weil das Original genau das tut: nachsehen und nichts ändern.
- Fortschrittslauf (`tests/test_progress.cpp`): zwei Sitzungen, alle Quests eingerichtet und betreten, `Kopfgeld5` auf 20 gesetzt (der Stand nach 20 Kopfgeldern) und die Ströme von `DQStartRegion<n>` direkt ausgeführt, die der Interpreter wie das Original ablehnt. `CheckForQuestPool` zählt nur dank dieses letzten Schritts.

### Vermutet (eigene Festlegung)

- Die Questbits liegen im Weltzustand des Skripthosts statt am Helden (Original `+0x5724`). Spielstände des Originals bringen sie nicht mit: nach dem Laden eines Originalstands kann eine einmalige Belohnung noch einmal fallen.
- Sprachqualität (`SOUNDQUALITY`, `+0x82`): die Engine kennt keine, der Spruch spielt immer. Der Zufall von `RejectQuest` ist der Zufall des Hosts (`random()`), ein Test mit festem Startwert verschiebt sich dadurch, wenn davor ein Befehl mehr würfelt.
- `CheckForQuestPool` mit Vorlagen (nur ein Mod kann `QuestPoolCode.bin` füllen): nicht umgesetzt, der Befehl zählt dann nicht.
- `9B` und die Bits 101 bis 106 des Add-ons (Quest "Baur", Kette 11101 bis 11110) sind an den Daten gelesen, nicht im Spiel gesehen.
