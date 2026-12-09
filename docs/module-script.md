# Paket script: NetScript-Bytecode

Stand 05.12.2026. Grundlage für Meilenstein 9 (Quests und Skripte): Leser für alle Skriptdateien der 20 Verzeichnisse unter `bin/`, Disassembler, Interpreter-Kern mit Host-Schnittstelle. Ohne Windows-Header, ohne Fenster testbar.

| Datei | Inhalt |
|---|---|
| `engine/script/netscript.h/.cpp` | Datensätze und Operanden (Tag-Tabelle), `decode_record`, `for_each_record`, `scan_code` |
| `engine/script/opcodes.h/.cpp` | 141 Typen mit Namen, Herkunft des Namens, Behandlung, Kurzbeschreibung; `original_has_case` |
| `engine/script/vectoren.h/.cpp` | `Vectoren.bin`: Funktionsblöcke, Quests, Regionen; Namenssuche ohne Rücksicht auf Groß- und Kleinschreibung |
| `engine/script/defpos.h/.cpp` | `DefPos.bin` so weit belegt (Positionen, Dialogeinträge roh) |
| `engine/script/script_tree.h/.cpp` | ein Verzeichnis laden (Pfad, `Vfs` mit Mod-Überlagerung oder Speicher), Liste der 20 Verzeichnisse |
| `engine/script/disasm.h/.cpp` | lesbare Ausgabe je Datensatz, Funktionsblock oder Strom |
| `engine/script/interpreter.h/.cpp` | `Interpreter` (Ablauf, Variablen, Quests, Tabellen) und `ScriptHost` (abstrakt, alles Weltbezogene) |
| `tests/test_script.cpp` | 7 Fälle: 2 ohne Spieldaten (selbst gebauter Bytecode), 5 gegen alle Dateien der GOG-Fassung |

Aufruf: `sacred_test.exe <spiel> script_` führt alle Fälle aus, `sacred_test.exe <spiel> script_dump` druckt je Verzeichnis die Größen und als Beispiel das Listing von `QIS_OnEnter1` des Seraphim-Baums (nur Konsole, Namen und Textschlüssel aus den Spieldaten kommen nicht in Repo-Dateien).

## Quellen und Kürzel

Nur gelesen, kein Code übernommen. Herkunft in den Tabellen:

- **[OS]** OpenSacred (`_extern/zarcsis-OpenSacred`, Apache-2.0/MIT): `docs/02-data-formats.md` §7, `docs/re/netscript.md`. Am Code der GOG-Exe 2.28 gelesen, Adressen gelten für unsere Referenz-Exe.
- **[OH]** openheilig (`_extern/openheilig-research`, MIT): `formats/script-bytecode.md`, `formats/generated/script-opcode-names.tsv`, `script-opcodes-behaviour.md`. Teilweise aus einer Linux-Fassung (Adressen `0x08xxxxxx`) und aus Datenprofilen erschlossen.
- **[D]** an den Spieldaten geprüft (`tests/test_script.cpp` oder Probeauswertung mit `uv run --no-project python -I`, Skripte nicht im Repo).
- **[E]** an der GOG-Exe selbst nachgelesen (Ghidra 12.1.4 über REA, 05.12.2026), Adresse dabei.
- **[V]** vermutet.

kirides/sacred-bild (GPL-3.0) wurde für dieses Paket nicht gebraucht. bssth/sacred-sdk (MIT, nicht geklont) übersetzt Lua nach `FunkCode.bin`; seine Begriffe heißen anders ("tag" für den Datensatztyp, "opcode" für das Markenbyte).

## Formate

### Datensatz (belegt)

`u16 Typ, u16 Länge` (die Länge zählt die 4 Kopfbytes mit), danach Operanden: je ein Markenbyte (Tag) und die Nutzlast, die der Tag festlegt [OS][OH]. Es gibt keine Sprungziele als Stellen: Verzweigungen laufen über Namen (Vectoren) und über das Weiterlesen nach Datensatzlängen [OS].

Ausnahmen ohne Tag-Strom [OS], belegt an allen Vorkommen [D]:

- Typ 40: 80-Byte-Rumpf `{i32 -1; char name[64]; i32 Funktionsindex; i32 Bild; i32 0}`, ein Eintrag der Dialogtabelle. Der Funktionsindex zeigt in allen 16.460 Datensätzen auf die Funktion `Dialog:<name>` [D]. Das vierte Feld ist vermutlich die Art des Dialogsymbols (Werte 8, 10, 11, 13, 14, 15, 126, 1043 ...; OpenSacred beschreibt die Bilder zu 8, 13, 126 in "The icons over the creatures") [V].
- Typ 41: Rumpf ein `u16` 1..5 (Blockwähler), in allen 4.950 Datensätzen [D].

### Tag-Tabelle (belegt)

Nach OpenSacred "Operand reader `FUN_00472BC0`" (Bytetabelle `0x4755D4`, 40 Handler über `0x475534`). Damit verbraucht jeder Datensatz aller 20 Bäume seinen Rumpf genau, bis auf 11 Datensätze vom Typ 50 [D].

| Breite | Tags |
|---|---|
| ohne Nutzlast | 06 07 08 0E 0F 10 12 13 14 1A 1B 23-27 2B-32 39 3F 42-46 4C 4E-51 58-5C 61 62 64-66 70 71 72 74 78 7B 7C 80 85 8A 8D 8E 91 96-9A 9E A0 A1 |
| u8 | 28 8B |
| u16 | 03 0A 6B 6C 93 9B 9C |
| u16 x 2 / x 4 | 84 / 15 |
| i32 | 02 11 1C 1D 36 3B 53-57 73 75 7E 7F 86 8C 90 |
| i32 x 2 | 33 34 79 87 88 89 |
| i32 x 3 | 19 20 2A 35 4D |
| i32 x 4 | 3D |
| Zeichenkette | 01 05 09 16 1E 29 3E 40 41 47 52 60 63 67 68 69 6A 77 7D 81 82 83 8F 95 9D |
| zwei Zeichenketten | 3A 92 |
| i32 und Zeichenkette | 6F 7A |
| i32, Name, bei negativem i32 und folgendem Nicht-Null-Byte ein Ausdruck | 48 49 4A 5D 5E 6D 6E (62 Ausdrücke kommen vor [D]) |
| drei i32 oder `FE FF FF FF` und ein Positionsname | 04 0C 0D 3C (60.881 Namen [D]) |
| i32 oder `79 29 ED FF` und ein Variablenname | 0B 38 5F (60 Namen [D]) |
| u8, bei 1 eine Zeichenkette | 37 4B |
| i32 oder Verweis `9F EF BE ED FE name` | 1F (kommt nicht vor [D]) |
| Verweis, der am Tag beginnt | 9F (2.100 Mal [D]) |
| Abbruch | 00 17 18 21 22 76 94 A2-FF (kommen nicht vor [D]) |

Die 11 abgeschnittenen Datensätze sind ein `TriggerPatch` (50) mit Tag 2A ohne Nutzlast im Startskript der 9 Underworld- und der 2 Mehrspieler-Bäume; das Original liest dort 12 Bytes hinter dem Datensatz aus seinem Puffer [OS]. Unser Leser liest nie über das Datensatzende, setzt die Werte auf 0 und markiert den Operanden (`Operand::truncated`).

### Vectoren.bin (belegt)

Drei gezählte Tabellen hintereinander bis zum Dateiende [OS], in allen 20 Dateien ohne Rest [D]:

1. `u32 n`, n x 84 Byte `{char name[64]; i32 Stelle; i32 Länge; i32 Quest; i32 Region; i32 0}`: die Funktionsblöcke von `FunkCode.bin`. Lückenlos ab 0, zusammen genau die Datei, jeder Block beginnt und endet an einer Datensatzgrenze [D]. Eintrag 0 ist leer (Name leer, Länge 0, Quest 0), sonst ist Quest -1 oder die Kennung einer Quest aus Tabelle 2 [D]. Region ist 0, in den Ancaria-Bäumen 1..23, bei den Funktionen `Belohnung:` und `Strafe:` ein Wert mit gesetztem Bit 31 (z. B. `0x80010001`), Bedeutung offen [D].
2. `u32 n`, n x 292 Byte `{u32 Kennung; char name[64]; 192 Nullbytes; i32 werte[8]}`: die Quests, Eintrag 0 leer [OS][D]. **Neu belegt:** `werte[2..6]` sind die Funktionsindizes von `QIS_Trigger<n>`, `QIS_OnEnter<n>`, `QIS_OnSetUp<n>`, `QIS_OnExit<n>`, `QIS_OnLose<n>`, 0 wenn es keine solche Funktion gibt; das entspricht den Feldern `+0x10C..+0x11C` des Questeintrags im Original [OS]. In 38.374 von 38.385 Abschnitten aller 20 Bäume gleich der Namenssuche; die Abweichung (je eine in 11 Bäumen) ist Quest 301, die zwei Funktionen `QIS_OnLose301` hat: die Datei nennt die zweite, die Namenssuche findet die erste [D]. `werte[0]` (meist 15 oder 0), `werte[1]` und `werte[7]` sind offen.
3. `u32 n` Regionen `{u32 Kennung; char name[64]; i32 werte[5]; 3 x (u32 k; u32 liste[k]); u32 m; m x (u32 k; u32 liste[k]; i32 werte[4]; u8 rest[8])}`: 22 in den Ancaria-Bäumen, sonst keine [OS][D]. Bedeutung offen, roh gehalten.

| Baum | Funktionen | Quests | Regionen |
|---|---|---|---|
| `TYPE_NPC_GLADIATOR`, `NetScriptCamp` | 23.520 | 603 | 22 |
| übrige sieben `TYPE_NPC_*` | 23.478-23.495 | 601-602 | 22 |
| `Addon/TYPE_NPC_*`, `Addon/NetScriptCamp` | 17.208 | 190 | 0 |
| `NetScript`, `Addon/NetScript` | 18.769 | 286 | 0 |

### DefPos.bin (so weit belegt)

Ein Zwischenspeicher des Originals: es nimmt die Datei nur, wenn das erste `u32` `0x4D2` ist (`0x46FC5C`), sonst baut es die Tabellen aus den Skripten neu (DefPos-Datensätze 23, Dialogeinträge 40) [OS]. Keine der 20 ausgelieferten Dateien trägt die Kennung [D], das Original liest sie also nicht. Gelesen wird nur der ausgelieferte Aufbau `u32 n; n x 100 Byte {u32 0; char name[64]; i32 x; i32 y; i32 -1; i32 -1; 16 x 0xCC}; u32 m; m x 80 Byte` [OS], der in allen 20 Dateien ohne Rest aufgeht, alle Positionen mit den Füllbytes [D]. Die Underworld-Dateien haben 1 + 618 k Dialogeinträge (k = 1..8) [D], wie OpenSacred es als Wachstum je Neuaufbau deutet [V]. Die Engine braucht die Datei nicht: der Interpreter baut beide Tabellen aus dem Startskript wie das Original.

### QuestCode.bin, QuestPoolCode.bin (belegt)

`QuestCode.bin` enthält 1-3 Datensätze (Variablen und Questbits für den Start) in den Ancaria- und Mehrspieler-Bäumen und ist in den 9 Underworld-Bäumen leer; `QuestPoolCode.bin` ist in allen 20 Verzeichnissen leer (0 Byte) [OS][D]. Ohne Questpool macht das Original keine dynamischen Quests [OS].

### Zahlen der 20 Verzeichnisse (belegt)

Alle 80 Code-Dateien ohne Rest: 2.203.278 Datensätze, 113 verschiedene Typen, kein Fehler-Tag [D], wie OpenSacred docs/02 §7.1 und §7.3. Die Zählungen je Typ stimmen für alle 39 geprüften Typen mit OpenSacred überein (`script_parse_all`). Ancaria-Bäume: FunkCode 124.931-125.236 und StartCode 15.408-15.494 Datensätze; Underworld 66.969 und 16.073; Mehrspieler 78.733 und 16.962 [D]. Im Gladiator-Baum (Funk, Start, Quest) kommen 112 Typen vor, 45 Typen decken 95 %, 68 Typen 99 % der Datensätze ab [D]; Underworld 87 Typen (29 für 95 %), Mehrspieler 96 Typen (34 für 95 %) [D].

## Typen (Opcodes)

Namen: Schlüsselwörter des im Original eingebauten Skriptübersetzers. "S" heißt: in beiden Quellen (OpenSacred liest fünf Auflöser `0x451BE0`, `0x452370`, `0x452130`, `0x452200`, `0x4522C0`; openheilig zwei Schlüsselworttabellen, 120 gemeinsame Typen stimmen überein). "S (OS)" heißt: nur OpenSacred (Questdirektiven, Questabschnitte, Dialogbefehle). "eigen": im Original ohne Schlüsselwort, Name von uns. Datensätze: Summe über alle 80 Code-Dateien [D]. "kein Fall": die Sprungtabelle des Walkers `0x4784C0` zeigt für diesen Typ auf den Standardfall `0x4784B3`, der nur weiterliest; das sind genau 18 Typen [E]. Gemeinsame Fälle: 0 und 43 (`0x476387`), 35 und 51 (`0x477BB5`), 65 und 67 (`0x477372`) [E].

| Typ | Name | Name aus | Datensätze | Behandlung | Bedeutung und Herkunft |
|---|---|---|---|---|---|
| 0 | `Ende` | eigen | 0 | Ablauf | beendet die Funktion, teilt den Fall mit 43 [OS][E] |
| 1 | `CreateNPC` | S | 99.560 | Host | erzeugt eine Kreatur: 02 Typ, weitere 02 Ausrüstung, 04 Zelle oder DefPos-Name, 03 Richtung, 01 Name, 11 Gruppe [OS] |
| 2 | `SetObjState` | S | 2.425 | Host | Zustand eines Objekts (lock, unlock, open, close ...) [OH] |
| 3 | `SetNPCState` | S | 33.167 | Host | Zustand einer Kreatur: Dialog (09), Modus-Marken, Gruppe, Besitzer [OS] |
| 4 | `SetBaseTrigger` | S | 13.483 | Host | Auslösefläche: 01 Name, 0C und 0D Ecken [OS] |
| 5 | `DelBaseTrigger` | S | 6.906 | Host | entfernt eine Auslösefläche nach Namen [OH] |
| 6 | `TalkTo` | S | 0 | kein Fall | kein Fall im Original [E] |
| 7 | `EquipNPC` | S | 2.956 | Host | rüstet eine Kreatur aus: 01 Name, 02 Gegenstand [OS] |
| 8 | `CreateObj` | S | 170.401 | Host | erzeugt ein Objekt: 02 Typ, 04 Zelle, 20 Weltpunkt, 03 Richtung, 29 Auslöser, 41 Inhalt; mit 61/62 ohne 8E Gegenstand an den Helden [OS] |
| 9 | `StartScript` | S | 0 | kein Fall | kein Fall im Original [E] |
| 10 | `QuestDone` | S | 0 | Quest | Wächter: beendet die Funktion, wenn die Quest nicht erledigt ist; kommt nicht vor [OS][V] |
| 11 | `QuestNotDone` | S | 0 | Quest | Wächter, Gegenteil von 10; kommt nicht vor [OS][V] |
| 12 | `QuestInProgress` | S | 0 | Quest | Wächter: Quest läuft; kommt nicht vor [OS][V] |
| 13 | `QuestNotInProgress` | S | 0 | Quest | Wächter: Quest läuft nicht; kommt nicht vor [OS][V] |
| 14 | `DeleteFunktionBlock` | S | 352 | Ablauf | markiert benannte Funktionen als erledigt (dann Ende) oder ohne Operand die laufende [OS] |
| 15 | `ExitQuest` | S | 7.897 | Quest | beendet eine laufende Quest erfolgreich (OnExit), ohne Operand die der Funktion [OS] |
| 16 | `MoveOver` | S | 0 | kein Fall | kein Fall im Original [E] |
| 17 | `AddExp` | S | 1.023 | Host | Erfahrung für den Helden: 0B Menge [OS][OH] |
| 18 | `AddGold` | S | 1.473 | Host | Gold für den Helden: 0B Menge, auch negativ [OS][OH] |
| 19 | `AddGems` | S | 0 | Host | kommt nicht vor [OH] |
| 20 | `TriggerQuest` | S | 16.978 | Quest | betritt eine eingerichtete Quest: Trigger, dann Logbuch und OnEnter [OS] |
| 21 | `SetUpQuest` | S | 8.710 | Quest | richtet eine Quest einmal ein: OnSetUp und Trigger [OS] |
| 22 | `CallFunktion` | S | 28.551 | Aufruf | ruft eine Funktion nach Namen auf (01, mit +Var()-Ersetzung) [OS] |
| 23 | `DefPos` | S | 38.774 | Tabelle | benannte Position: 01 Name, bis zu vier 0B (x, y, Radius, Stufe); gleicher Name ersetzt [OS] |
| 24 | `GroupIsDead` | S | 915 | Ablauf | Wächter: beendet die Funktion, solange ein Mitglied der Gruppe 0B lebt [OS] |
| 25 | `CheckForQuestPool` | S | 198 | Host | dynamische Quests: ohne Vorlagen wirkungslos (`0x490A30`) [OS][E] |
| 26 | `Text` | S | 51.253 | Host | Dialogtext (1E Textschlüssel), zugleich Questabschnitt 'Text:' [OS][OH] |
| 27 | `MaxOffen` | S (OS) | 0 | kein Fall | Questdirektive, kein Fall im Original [OS][E] |
| 28 | `Delay` | S (OS) | 0 | kein Fall | Questdirektive, kein Fall im Original [OS][E] |
| 29 | `Rettungsmission` | S (OS) | 0 | kein Fall | Questdirektive, kein Fall im Original [OS][E] |
| 30 | `ToDoBloecke` | S (OS) | 0 | kein Fall | Questdirektive, kein Fall im Original [OS][E] |
| 31 | `Dialog` | S (OS) | 16.830 | Vorlage | Questvorlage, Abschnitt 'Dialog:' (1C, 16 Angebot) [OS] |
| 32 | `Belohnungen` | S (OS) | 16.830 | Vorlage | Questvorlage, Abschnitt 'Belohnungen:' (1C 0B 0B) [OS] |
| 33 | `HideTmpToDo` | S (OS) | 16.830 | Vorlage | Questvorlage, Abschnitt 'HideTmpToDo:' [OS] |
| 34 | `Schatzsuche` | S (OS) | 0 | kein Fall | Questdirektive, kein Fall im Original [OS][E] |
| 35 | `FillRegion` | S | 29 | Host | füllt das Rechteck 0C-0D, Fall gemeinsam mit 51 [OS][E] |
| 36 | `AddHandel` | S | 11 | Host | ohne Wirkung im Original (0x48E4D0) [E] |
| 37 | `SetRG` | S | 60 | Host | benanntes Rechteck (vier 0B, 01) [E] |
| 38 | `UnsetRG` | S | 0 | Host | nimmt das Rechteck zurück, Funktion wie 37 (`0x48F330`) [E] |
| 39 | `TriggerId` | eigen | 12.146 | Host | bindet eine Zahl 0B an einen Auslösernamen 01 [OS][OH] |
| 40 | `DialogEintrag` | eigen | 16.460 | Tabelle | 80-Byte-Eintrag der Dialogtabelle {-1, Name[64], Funktionsindex, Bild, 0} [OS][D] |
| 41 | `BlockWahl` | eigen | 4.950 | Ablauf | Blockwähler 1..5 (u16): überspringt bis 42, wenn das Questbit der Kreatur fehlt [OS] |
| 42 | `BlockEnde` | eigen | 4.950 | Ablauf | Ende eines 41-Blocks, sonst kein Fall [OS][E] |
| 43 | `ExitDlg` | S (OS) | 4.981 | Ablauf | Dialogbefehl: beendet die Funktion [OS] |
| 44 | `DelDlg` | S (OS) | 566 | Ablauf | Dialogbefehl: nimmt der Kreatur den Dialog und beendet die Funktion [OS] |
| 45 | `StartPosition` | S | 18 | Host | Startzelle des Helden: 0B x, 0B y, optional 0B Ebene [OS][OH] |
| 46 | `Teleport` | S | 11.197 | Host | setzt eine Kreatur sofort an eine Zelle (01, 04) [OS] |
| 47 | `Op47` | eigen | 0 | Host | Fall vorhanden, kommt nicht vor [OH][E] |
| 48 | `CreateTrigger` | S | 64.890 | Host | Auslöser: 01 Name, 28 Art, Zustandsmarken; immer gefolgt von 50 [OH] |
| 49 | `SetTriggerState` | S | 1.824 | Host | Zustand eines Auslösers (01 oder 0B, Marken, 04) [OH] |
| 50 | `TriggerPatch` | S | 77.586 | Host | Zelle eines Auslösers: 01 Name, 2A (x, y, Ebene) [OS][OH] |
| 51 | `FillSector` | S | 106.180 | Host | Zufallsspawn eines Sektors: 36, 34, 35, 33, bis zu 100 Einträge 19 (Typ, Gewicht, feindlich) [OS] |
| 52 | `SetHP` | S | 978 | Host | Lebenspunkte (01 Kreatur, 0B) [OS] |
| 53 | `QuestBook` | S | 51.041 | Host | Logbuchzeile: 0B Quest, 0B Art (0 Titel, 1 Zeile), 01 Textschlüssel [OH] |
| 54 | `LoseQuest` | S | 7.993 | Quest | beendet eine laufende Quest als verloren (OnLose), ohne Operand die der Funktion [OS] |
| 55 | `DelNPC` | S | 4.648 | Host | entfernt Kreatur oder Objekt nach Namen (auch DelOBJ) [OS] |
| 56 | `SetTimer` | S | 1.717 | Host | Zeitgeber: 0B Kennung, 38 Minuten, 01 Funktion [OS] |
| 57 | `DelTimer` | S | 1.012 | Host | löscht einen Zeitgeber (0B Kennung) [OH] |
| 58 | `IF` | S | 31.463 | Ablauf | Bedingung, alle Tags müssen gelten; falsch: weiter bis zum ersten wahren ELSEIF oder ELSE [OS] |
| 59 | `ELSE` | S | 31.256 | Ablauf | im Fluss erreicht: überspringt genau einen Datensatz [OS] |
| 60 | `SetButton` | S | 40.307 | Host | Dialogknopf: 01 Text, 01 Funktion [OS][OH] |
| 61 | `ChDlgText` | S | 0 | Host | kommt nicht vor [OH] |
| 62 | `NOP` | S | 29.734 | kein Fall | ohne Wirkung, kein Fall im Original [OS][E] |
| 63 | `QuestKompassPos` | S | 23.606 | Host | Questkompass auf eine Zelle [OS] |
| 64 | `QuestKompassObj` | S | 17.564 | Host | Questkompass auf ein Objekt [OS] |
| 65 | `DefNum` | S | 22 | Variable | wie SetVar, gleicher Fall [E] |
| 66 | `ELSEIF` | S | 60.624 | Ablauf | im Fluss erreicht: weiter hinter den Datensatz nach dem nächsten ELSE [OS] |
| 67 | `SetVar` | S | 67.037 | Variable | Variable setzen: 01 Name, 0B Wert oder zweites 01 (Wert dieser Variable) [E] |
| 68 | `SetVarBit` | S | 15.791 | Variable | ODER 1 << (n mod 32) je 0B, legt fehlende Variable an [OS] |
| 69 | `UnsetVarBit` | S | 1.934 | Variable | löscht das Bit des letzten 0B, fehlende Variable bleibt fehlend [OS] |
| 70 | `SetFocus` | S | 117 | Host | Blickpunkt (01 Name, hero) [OH] |
| 71 | `NPC_TalkTo` | S | 40 | Host | Kreatur spricht (01, 09) [OH] |
| 72 | `NPC_Goto` | S | 2.272 | Host | schickt eine Kreatur zu einer Zelle (01, 04 oder 20, 66) [OS] |
| 73 | `SetGroupState` | S | 1.152 | Host | Zustand einer Gruppe [OS] |
| 74 | `GroupGoto` | S | 340 | Host | schickt eine Gruppe zu einer Zelle (11, 04) [OH] |
| 75 | `IncVar` | S | 3.675 | Variable | addiert, behält den alten Wert, wenn die Summe kleiner wäre; fehlend: angelegt [OS] |
| 76 | `DecVar` | S | 6.430 | Variable | subtrahiert, nicht unter 0; fehlend: mit dem Betrag angelegt [E] |
| 77 | `UnTriggerQuest` | S | 0 | Quest | nimmt Bit 4 (betreten) und den Logeintrag zurück [OS] |
| 78 | `FillChest` | S | 37.329 | Host | Inhalt eines Behälters (53, 02 ...) [OS] |
| 79 | `Morph` | S | 430 | Host | (01 Text, 02 Zahl) [OH] |
| 80 | `SetST` | S | 0 | kein Fall | kein Fall im Original [E] |
| 81 | `SetGS` | S | 0 | kein Fall | kein Fall im Original [E] |
| 82 | `SetWI` | S | 0 | kein Fall | kein Fall im Original [E] |
| 83 | `SetRP` | S | 0 | kein Fall | kein Fall im Original [E] |
| 84 | `SetRM` | S | 0 | kein Fall | kein Fall im Original [E] |
| 85 | `SetCH` | S | 0 | kein Fall | kein Fall im Original [E] |
| 86 | `SetIcon` | S | 18.082 | Host | Symbol über einer Kreatur (01 Name, 0B Art) [OS] |
| 87 | `SetQuestInfo` | S | 561 | Host | Questart (0B) [OH] |
| 88 | `SetAnimMode` | S | 1.038 | Host | Animationsmodus an, Kreaturen sammeln Befehle in Warteschlangen [OS] |
| 89 | `SetPlayMode` | S | 1.160 | Host | Animationsmodus aus [OS] |
| 90 | `Wait` | S | 432 | Host | Warten in der Warteschlange einer Kreatur (58-5F Bedingung) [OS] |
| 91 | `PlayAnim` | S | 637 | Host | Animation einer Kreatur (01, 0B) [OH] |
| 92 | `Attack` | S | 1.951 | Host | Angriff zwischen Gruppen oder Kreaturen (11/01) [OS] |
| 93 | `ActObj` | S | 11 | Host | Objekt betätigen (01, 01) [OH] |
| 94 | `MouseEvent` | S | 35.208 | Host | Klickfläche: 1E Text, 04 Zelle, 41 Funktion [OS] |
| 95 | `Popup` | S | 5.092 | Host | öffnet einen Dialog nach Namen (01) [OS] |
| 96 | `ReplaceSpawn` | S | 3.321 | Host | ersetzt Typen späterer Füllungen eines Gebiets (69, 02 02) [OS] |
| 97 | `SetMapIcon` | S | 7.595 | Host | Kartensymbol (0B 0B 0B) [OH] |
| 98 | `SecInfo` | S | 0 | Host | kommt nicht vor [OH] |
| 99 | `Partikel` | S | 2.294 | Host | Partikeleffekt oder Bildschirmtext mit Farbe [OH] |
| 100 | `SpawnValues` | S | 229.960 | Host | Dichte und Stufen eines Sektors: drei 0B [OS] |
| 101 | `Toete_NPC` | S (OS) | 0 | kein Fall | Questdirektive, kein Fall im Original [OS][E] |
| 102 | `Begleite` | S (OS) | 0 | kein Fall | Questdirektive, kein Fall im Original [OS][E] |
| 103 | `SetCV` | S | 1.934 | Host | Grundwert einer Kreatur (01 Name, 0B Nummer, 0B Wert) [OS] |
| 104 | `PlaySound` | S | 14.994 | Host | Ton nach Namen (01) [OS] |
| 105 | `RndVar` | S | 3.298 | Variable | Variable = rand() % (hoch - tief + 1) + tief [OS] |
| 106 | `SetRgnDialog` | S | 2.560 | Host | Tabelle Dialognummer zu Name (02, 09) [OH] |
| 107 | `BalanceSpawnItem` | S | 20 | Host | acht 0B [OH] |
| 108 | `AddPoolPos` | S | 45.231 | Host | Zelle in einen benannten Pool (01, 0B, 0B) [OS][E] |
| 109 | `GetPoolPos` | S | 3.001 | Host | Zelle aus einem Pool als DefPos (01 Pool, 01 Ziel) [E] |
| 110 | `RenPos` | S | 0 | Host | kommt nicht vor [OH] |
| 111 | `ToBegin` | S (OS) | 1.125 | Ablauf | Dialogbefehl: startet die Funktion von vorn [OS] |
| 112 | `AddPoolRgn` | S | 792 | Host | Fläche in einen Pool (01, sechs 0B) [E] |
| 113 | `GetPoolRgn` | S | 990 | Host | Fläche aus einem Pool (01 Pool, bis zu drei Ziele) [E] |
| 114 | `Waffenpool` | S | 18.120 | Host | Gegenstand in einen Waffenpool (0B Pool, 02 Gegenstand) [OS] |
| 115 | `MakeGroup` | S | 455.240 | Host | Ausrüstungsregel für FillSector-Kreaturen [OS] |
| 116 | `RegionChange` | S | 360 | Host | Kreaturen und Objekte eines Gebiets tauschen den Typ [OS] |
| 117 | `ActivateQuest` | S | 106 | Host | aktive Quest für den Kompass (0B) [E] |
| 118 | `SetClientVars` | S | 16.830 | Vorlage | Questvorlage, Beginn der Kette [OS][OH] |
| 119 | `GetClientVars` | S | 990 | Host | Werte einer dynamischen Quest, wirkungslos [OS][E] |
| 120 | `GameEnd` | S | 9 | Host | Spielende, Film (0B) [OH] |
| 121 | `AutoSave` | S | 428 | Host | automatisches Speichern (1D) [OH] |
| 122 | `SolveTime` | S (OS) | 16.830 | Vorlage | Questvorlage, Abschnitt 'SolveTime:' (1C, 38 Minuten) [OS][D] |
| 123 | `Strafen` | S (OS) | 16.830 | Vorlage | Questvorlage, Abschnitt 'Strafen:' (1C 0B 0B) [OS][D] |
| 124 | `RegionFrei` | S | 264 | Host | Gebiet 0B ist befriedet [OS][E] |
| 125 | `Gewinn` | S | 5.666 | Host | Belohnung (drei 0B) [OS] |
| 126 | `RejectQuest` | S | 40 | Host | Spruch des Helden beim Ablehnen [OS][E] |
| 127 | `PlayMusic` | S | 204 | Host | Musik (01, 0B) [OS] |
| 128 | `PlayJingle` | S | 99 | Host | kurze Musik (01) [OH] |
| 129 | `SetScriptSoundControle` | S | 329 | Host | Tonsteuerung (0B) [OH] |
| 130 | `Teleporter` | S | 597 | Host | Teleporter freischalten (0B) [OH] |
| 131 | `GameActive` | S | 27 | Host | Simulation anhalten (0) oder fortsetzen (1) [OH] |
| 132 | `InfoPlayer` | S | 5.936 | Host | Meldung an den Spieler (0B Art, 01 Text) [OH] |
| 133 | `GetPoolPosition` | S | 396 | Host | Orte aus Pools je Richtung (01, 04, 92) [E] |
| 134 | `SetCinemaMode` | S | 104 | Host | Kinobalken [OH] |
| 135 | `SetOnKill` | S | 271 | Host | Funktion beim Tod einer Kreatur (02, 0B, 05) [OS] |
| 136 | `SetOnCollect` | S | 439 | Host | Funktion beim Aufheben (02, 0B, 41) [OS] |
| 137 | `SetDrop` | S | 1.204 | Host | Beute: Kreaturtyp, Chance in Prozent, Gegenstandstyp (02 0B 02) [OS] |
| 138 | `GiveStat` | S | 33 | Host | Attribut (0B) [OH] |
| 139 | `GiveSkill` | S | 99 | Host | Fertigkeit (0B) [OH] |
| 140 | `MachVersteck` | S | 668 | Host | Versteck (vier 01) [OH] |

## Ablaufmodell des Interpreters

Umgesetzt in `engine/script/interpreter.cpp` nach OpenSacred "Control flow" (Walker `0x475680`, Funktionsläufer `0x46BA90`) und "Quests". Eigene Umsetzung.

### Belegt (Quelle liest den Code der GOG-Exe, wir setzen es so um)

- **Ein Datensatz je Schritt.** Der Walker liest Kopf und Länge, rückt hinter den Datensatz und behandelt ihn; Antwort 1 weiter, 0 Ende der Funktion, 2 Funktion erledigt (läuft nie wieder) und weiter, 3 von vorn [OS].
- **Funktion ausführen** (`run_function`): nicht für Index 0, negativ oder außerhalb; nicht für erledigte; für eine Funktion mit Quest nur, wenn die Quest eingerichtet ist (Flag 1); nie für die Funktionen der dynamischen Quests (`InitRg...Pools`, `InitRg...(DQ_Quest)`, `DQTrgRegion...`, `DQStartRegion...`). Antwort: lief bis zum Ende [OS].
- **IF (58)**: Bedingung wahr, der nächste Datensatz läuft. Falsch: nach Längen weiter bis zum ersten ELSEIF (66), dessen Bedingung gilt, oder bis zum ersten ELSE (59); innere IF zählen nicht. Typ 0, Typ über 140 oder das Ende vorher: "IF mit offenem Ende", die Funktion endet [OS].
- **ELSEIF im Fluss**: weiter bis zum nächsten ELSE und hinter den einen Datensatz danach; ohne ELSE Ende [OS]. **ELSE im Fluss** überspringt genau einen Datensatz [OS].
- **Bedingungen** (`0x4987B0`): alle Tags eines IF/ELSEIF müssen gelten. 48 Variable gleich Zahl (Name mit `LOC_RG` in einer anderen Tabelle: an den Host), 49 Bit gesetzt, 4A Bit gelöscht, 6D größer, 6E kleiner, fehlende Variable immer falsch; A0 Einzelspieler, 91 Netzspiel; der Ausdruck nach negativem i32 ersetzt die Zahl durch den Wert der Variable, deren Name er nach `+Var()`-Ersetzung nennt [OS]. Alle anderen Tags (7D, 52, 8F, 47, 40, 3A, 7A, 93, 95-9A, 9B, 9C, 78) gehen an `ScriptHost::test_condition`; 9B und 9C (Questbit des Helden gesetzt oder nicht) beantwortet der Host selbst, siehe "Questauswahl, Händler, Questbits und Waffenpools".
- **Blöcke 41/42**: 41 schaltet Überspringen ein, außer das Questbit 1 << (Wähler - 1) der Kreatur gilt (`ScriptHost::block_selected`); 42 schaltet es aus [OS].
- **Wächter**: GroupIsDead (24) beendet die Funktion, solange ein Mitglied lebt; ExitDlg (43) und Typ 0 beenden sie; DelDlg (44) nimmt der Kreatur den Dialog und beendet sie; DeleteFunktionBlock (14) markiert benannte Funktionen (01) oder mit 0B die laufende als erledigt und beendet, ohne solchen Operanden antwortet er 2; ToBegin (111) antwortet 3 [OS].
- **Quests**: Flags 1 eingerichtet, 4 betreten, 2 beendet, 8 während des Einrichtens. SetUpQuest (21) einmalig: Flags 1 und 8, OnSetUp, Trigger (Antwort ohne Bedeutung), Flag 8 weg. TriggerQuest (20) braucht Flag 1, führt den Trigger aus und betritt die Quest, wenn er durchläuft (Logbuch, Flag 4, OnEnter), außer sie ist schon betreten. ExitQuest (15) und LoseQuest (54) brauchen Flag 4 ohne 2, führen OnExit oder OnLose aus und setzen 2; ihre Operanden nennen Quests per Nummer oder Namen, ohne Treffer gilt die Quest der laufenden Funktion. UnTriggerQuest (77) nimmt Flag 4 und den Logeintrag zurück [OS]. Abschnittsfunktionen werden wie im Lader `0x465690` nach Namen gesucht [OS].
- **Variablen**: Einträge zu 0x24 Byte (Name 32 Byte, Wert), Suche ohne Rücksicht auf Groß- und Kleinschreibung [OS]. SetVarBit (68) verodert `1 << (n mod 32)` je 0B und legt fehlende an; UnsetVarBit (69) löscht das Bit des letzten 0B, fehlende bleiben fehlend; IncVar (75) behält den alten Wert, wenn die Summe kleiner wäre, fehlende werden mit dem Betrag angelegt; RndVar (105) `rand() % (hoch - tief + 1) + tief` [OS].
- **SetVar/DefNum (65, 67)**, eigene Lesung von `0x49B2B0` [E]: der erste 01 ist das Ziel, jeder weitere 01 setzt den Wert auf den der genannten Variable (falls es sie gibt), jedes 0B auf seine Zahl; dann setzen oder anhängen. Damit ist die Form `01 01` (10.444 Datensätze) eine Kopie.
- **DecVar (76)**, eigene Lesung von `0x49CEC0` [E]: Betrag wie bei SetVar ermittelt, Ergebnis unter 0 wird 0; eine fehlende Variable wird mit dem **positiven** Betrag angelegt (der angehängte Eintrag ist derselbe Puffer, in dem der Betrag steht).
- **Zeichenketten mit `+Var(NAME)`** in den Tags 01 29 63 68 69 6A 9D und 1E ersetzt der Leser durch den Variablenwert (`ConstructVar 0x460720`) [OS]; der Interpreter tut das für Funktionsnamen, Dialogknöpfe, Texte und Namen, die er an den Host gibt (`Interpreter::expand`).
- **DefPos (23)**: Name und bis zu vier Zahlen (x, y, Radius, Ebene), gleicher Name ersetzt [OS]. Positionsoperanden 04/0C/0D/3C mit Namen: `CPOS:` an den Host (`creature_position`), sonst die DefPos-Tabelle; vierte Zahl ist die Ebene, unter 0 wird 0; mit Radius würfelt das Original bis zu zehn freie Zellen um den Ort, das bleibt beim Host (`ScriptPosition::radius`) [OS].
- **Typen ohne Fall** (18, siehe Tabelle) werden übersprungen wie im Original [E]; Typen über 140 ebenso, aber gezählt (`InterpreterStats::unknown_ops`).

### Vermutet

- Questwächter 10-13 (kommen nicht vor): Bedeutung nach Namen, Operand 0B Quest.
- Fehlender Trigger einer Quest zählt als durchgelaufen (in den Daten hat jede Quest einen).
- Ein nicht gefundener Variablenname in `+Var()` oder in 0B/9F ergibt 0 (das Original liest dann an der Stelle weiter, an der sonst die Zahl stünde [OS]).
- DefPos in der Form `01 01` (3.132 Datensätze): der zweite Name wird als Verweis auf einen anderen Eintrag behandelt.
- Dialogtabelle: Index 0 doppelt den ersten Eintrag (OpenSacred "Quests" für die GOG-Fassung); openheilig beschreibt für die Linux-Fassung einen leeren Eintrag 0.
- CallFunktion (22) mit zweitem 01 (705 Datensätze, meist `res:<n>`): der zweite Name ist vermutlich die Kreatur, für die die Funktion läuft; der Interpreter reicht nur die aufrufende Kreatur weiter.
- StartCode läuft vor QuestCode; die Reihenfolge ist nicht gelesen.

### Host-Schnittstelle

`ScriptHost` ist rein abstrakt. Vorverdaut werden: `create_npc` (Typ, Ausrüstung, Position, Richtung, Gruppe), `create_object` (Typ, Zelle, Weltpunkt, Richtung, Auslöser, Inhaltsfunktion, "an den Helden"), `remove_object`, `teleport`, `npc_goto`, `give_experience`, `give_gold`, `play_sound`, `set_start_position`, `quest_log`, `quest_event`, `dialog_text`, `dialog_button`, `open_dialog`, `remove_dialog`; Abfragen `group_is_dead`, `block_selected`, `test_condition`, `network_game`, `creature_position`, `random`. Alles Übrige, das die Welt betrifft (Auslöser, Spawns, Zustände, Kompass, Musik, Zeitgeber, Kino ...), kommt als ganzer `Record` an `world_record`. Jede Methode bekommt den `CallContext` (Funktion, Quest, Kreatur), damit Dialoge und Questfunktionen ihren Sprecher kennen.

Schutz: Schrittlimit je Lauf von außen (Standard 2 Millionen Datensätze, wegen ToBegin-Schleifen) und Aufruftiefe 32. Beides wird gezählt, nicht still verschluckt.

### Ergebnis an den Spieldaten (`script_interpreter`)

Seraphim-Baum: das Startskript (16.386 Datensätze) setzt die Startzelle (3236, 2511, Ebene 1), erzeugt 464 Kreaturen und 2.005 Objekte, legt 687 Variablen, 1.434 DefPos-Einträge und 1.022 Dialogeinträge an, richtet Quest 1 ein und betritt sie; deren `QIS_OnEnter1` erzeugt Kreatur 679 an der DefPos-Stelle und schickt sie nach (3237, 2514), wie OpenSacred es beschreibt [D]. Alle 464 Positionen lösen auf. Danach werden in drei Bäumen (Seraphim, Underworld-Seraphim, NetScript) alle Quests eingerichtet und betreten und jeder Funktionsblock einmal ausgeführt: 429.879 Datensätze in 0,1 s, 59.246 Funktionen laufen bis zum Ende, **0 unbekannte Typen**, 0 offene IF. Je Baum gehen 53-56 % der ausgeführten Datensätze an `world_record`, 1-2 Läufe enden am Schrittlimit (ToBegin-Schleifen mit festen Antworten der Attrappe), 3-121 Aufrufe nennen eine Funktion, die es nicht gibt (OpenSacred kennt falsch geschriebene Namen, "Misspelt function names").

## Zeitgeber (`SetTimer` 56, `DelTimer` 57)

Karte 3612, selbst an der Exe gelesen; die Einordnung der Felder deckt sich mit OpenSacred `docs/re/netscript.md` "`SetTimer`'s minutes and the calendar".

- `SetTimer` (`0x4982D0`) liest `01` Funktion, `0B` Kennung, `38` Zeit in Spielminuten; von jedem gilt das letzte. Kennung beginnt bei -1, Zeit bei 0, und ohne Namen, mit Kennung unter 0 oder Zeit bis 0 entsteht nichts (`0x49839A` bis `0x4983BB`). Anders als OpenSacred liest die Engine daraus, dass ein Datensatz ohne `38` keinen Zeitgeber stellt (die Zeit ist an `0x498315` mit 0 vorbelegt).
- Gespeichert werden Kennung, Zeit, Moment und Funktion (`0x417710`, 0x4C Byte); gleiche Kennung wird an ihrer Stelle ersetzt. Der Moment ist `((((Jahr*12 + Monat)*30 + Tag)*24 + Stunde)*60 + Minute)` der Uhr.
- Die Uhr (`0x416F00`) sieht die Liste an jeder vollendeten Minute an, außer an der, mit der ein Tag endet (`0x416FD3` kehrt vorher zurück). Der erste Eintrag, dessen Zeit um ist, läuft, wenn die Quest seiner Funktion nicht erledigt ist (Flag 2, `0x417151`); danach gehen alle Einträge seiner Kennung (`0x4171D5`) und die Suche beginnt von vorn.
- `DelTimer` (`0x4985E0`) nimmt den ersten Eintrag der Kennung heraus, der letzte rückt nach.

Umsetzung: `GameScriptHost` führt die Liste, `GameSession::run_timers` lässt sie laufen, die Minute kommt aus der Spielzeit der Sitzung (`game/clock.h`), der Spielstand hat den Abschnitt `TMRS`. Nicht umgesetzt: Kennungen ab `0x10000000`, die im Original eine Kreatur als Zusammenhang nennen (`0x41715F`). Belegt an den Daten (`follow_timer_cutscene`): das erste Gespräch mit dem sterbenden Wilbur stellt Zeitgeber 550 auf 2 Minuten, danach läuft `Cutscene1` mit dem Film des zweiten Akts.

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
- `Attack` (92, `0x4A2B40`): das erste `01` oder `11` greift an, das folgende ist das Ziel; bei einer Gruppe als Ziel bekommt jeder Angreifer ein gewürfeltes Mitglied (Gruppen aus der Tabelle `+0x7510`). Der Angreifer bekommt das Ereignis `0x100` mit dem Ziel (`0x4A31EC`), das Ziel nichts.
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

- `Attack` mit `67` (Kampfkunst oder Zauber) und mit Ortsangabe: Kreaturen wirken noch nichts.
- Die Seiten (`0x548FB0`, Seite 13 bei einem Paar ohne Feindschaft) gibt es nicht, nur Freund oder Feind des Helden.
- Die Warteschlange im Animationsmodus: die Befehle wirken sofort.
- `SetGroupState` `51` (Mitglieder vernichten) und die übrigen Tags; `SetNPCState` `0A` (Dialog nehmen) ohne `80`.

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
- Tötungen zählen, gleich wer tötet, nach der Beute und vor der Todesfunktion (`0x534795`), nicht beim Tod ohne Töter (`SetHP` 0) und nicht bei Klasse 5 (`0x5337AB`).
- Jeder Schritt zeigt `<Typname>:<erreicht> <COUNT_MIDDLE> <verlangt>`, der letzte den Text 17631 (Töten) oder 17643 (Aufheben) und führt die Funktion aus. Ein gezählter Gegenstand geht unter die Questgegenstände statt in den Rucksack.
- Je Aufruf der Beute ersetzt der Gegenstand aus `SetDrop` die gewürfelte.
- `Gewinn` (125, `0x4AC940`): bis zu drei Zahlen (`0B`, `9F`) Art, Wert, Stufe 0 bis 5, nicht in der Funktion einer erledigten Quest. Art 1 Gold `(G[s] * v + 100) * (H / 2 + 1)`, Art 2 Erfahrung `(m + 2) * (E[s] * v + 100) / 2` mal Schwierigkeit (1, 2, 10, 20, 30), Arten 4, 8, 16, 32 je eine Kategorienliste (höchstens ein Gegenstand), 64 oder kein Typ eine Rune; der Gegenstand liegt 40 Einheiten vor dem Helden.
- `SetCV` (103, `0x48DF30`): Kreatur nach Namen, Grundwert 0 bis 5, Wert auf 0 bis 100; Kampfwerte neu, das Leben behält seinen Anteil.
- `MouseEvent` (94, `0x4A6950`): `04` Zelle, `1D`/`1E` Text, `41` Funktion, `0C`/`0D` Rechteck, `10`/`0F` Art, `66` einmal. Je Zelle und Ebene bleibt der erste Eintrag. Mit Rechteck wird nur das Rechteck getroffen, sonst die Zelle auf der Ebene des Helden. Der Held geht hin (näher als zwei Zellen sofort), dann läuft die Funktion.
- `MachVersteck` (140): Text, Pool, Funktion, Zählervariable; so viele Plätze zufällig aus dem Pool, je eine einmalige Klickfläche.
- `SetMapIcon` (97, `0x4A81F0`): mit Text und vier Zahlen ein Ortsname (Zelle, Krümmung, Winkel), sonst ein Ort der Lupe (Zelle, Art).

### Umsetzung

- Zähler, Beute, Karte und `SetCV` im Host (`script_ops_items.cpp`, `game/script_items.h`), Klickflächen, `Gewinn`, `GiveStat` und `GiveSkill` in der Interaktion (`interact/item_records.cpp`). Spielstandabschnitt `ITEM`; ältere Stände behalten, was das Startskript angelegt hat.
- Die Plätze der Verstecke liest die Interaktion selbst aus `AddPoolPos`, nur Pools mit "Versteck" am Anfang.
- `FillChest` war schon umgesetzt; `progress_script` hatte nie einen Behälter geöffnet und öffnet jetzt vorher einen.

### Vermutet (eigene Festlegung)

- Funktion eines vollen Zählers ohne Kreatur als Zusammenhang.
- `Gewinn`: Typwahl mit Qualität 15, Gegenstand ohne den Qualitätswurf der Exe, Rune aus der Liste der Beute statt der Klassenliste (`0x45F410`), Sektorstufen aus `SpawnValues`, Stufe des Gegenstands höchstens die niedrigste des Sektors ohne die Zuschläge der Schwierigkeit.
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
- Die Namen stehen nur in der Exe (Tabelle `0x964870`). `engine/audio/sound_names.cpp` führt Kennung und Name der Töne, die die ausgelieferten Skripte nennen (selbst ausgelesen): von 1.059 Namen haben 843 einen Ton, alle Kennungen liegen in `sound.pak`, nur `JINGLE_WATER` (6528) ist eine Musikdatei.
- `AutoSave` (121, `0x4AC740`, selbst gelesen): nur die Tags `16`, `1D`, `1E` geben die Nummer (`0x4AC781`); die 88 Datensätze mit `01` speichern also nicht. Gespeichert wird in den ersten freien Platz, benannt nach dem Text.
- `SetFocus` (70, `0x49DAF0`, selbst gelesen): Ereignis 1 der Engine mit der Kennung, die Engine merkt sie als ihre geführte Kreatur (`+0x13C`, `0x619055`); `hero` ist der eigene Held.
- `Partikel` (99, `0x4A8BB0`): bis zu fünf Zahlen (Zelle, Farbe, Variante, Stockwerk) und Namen.

### Umsetzung und eigene Festlegungen

- Eingereiht werden `NPC_Goto`, `Teleport`, `Wait`, `PlayAnim`, `ActObj`, `Morph` und `PlaySound`. Modi, Blickpunkt und Schlangen stehen im Spielstand (Abschnitt `SCEN`), laufende Clips nicht.
- Der Held hat keine Schlange: seine Datensätze wirken sofort oder, bei `Wait` und `PlayAnim`, gar nicht.
- `CallFunktion` mit Kreatur läuft weiter sofort (im Original eingereiht, Art 12), damit kein Questschritt an einer Schlange hängt. Folge: in `QIS_OnEnter56` kehrt die Kamera schon vor der Szene zum Helden zurück.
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
- `RejectQuest` (126, `0x47603D`): liest die Operanden und ignoriert sie, ruft `0x696060`: `rand() % 11` über `REJECTNQ<KLASSE>01` bis `11` für die Klassen mit Zeilen im Ton, Zwerg und Dämonin sagen nichts (ihre Zeilen stehen in der Tabelle) [OS]. Die 66 Namen und Kennungen der sechs Klassen sind aus der Tabelle der Exe (`0x964870`) gelesen und in `audio/sound_names.cpp`: SERA ab 18339, GLAD ab 17206, MAGE ab 17952, DELF ab 16815, HELF ab 17575, VAMP ab 18716 [Exe].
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

## Widersprüche der Quellen und wie sie entschieden sind

| Frage | OpenSacred | openheilig | Entscheidung |
|---|---|---|---|
| Tag-Tabelle | GOG-Leser `0x472BC0`, jeder Datensatz genau | Linux-Fassung, 8 Abweichungen (1F 3 Byte, 9F 3 Byte, 92 eine Zeichenkette, 37/4B, 71, 0B/38/5F ohne Namensform, 6F ohne i32, Rest endet an 00) | OpenSacred: mit seiner Tabelle gehen alle 2.203.278 Datensätze genau auf [D] |
| 122, 123 | `SolveTime:`, `Strafen:` (Questabschnitte, Auflöser `0x452200`) | `if IsInRgn`, `SelfTriggerQuest` (aus Laufzeittexten) | OpenSacred: beide stehen nur in der Kette 118, 31, 122, 32, 123, 33 der Questvorlagen (je 16.830 Mal), 122 trägt `1C 38` mit 1.440 (Minuten eines Tages), 123 dieselbe Form wie 32 `Belohnungen`, und Vectoren hat Funktionen `Belohnung:` und `Strafe:` [D] |
| Sprünge | keine Stellen, Weiterlesen nach Längen | sacred-sdk: Einfügen verschiebt Sprungstellen | OpenSacred, belegt durch das Fehlen jeglicher Stellen in den Operanden [D] |
| 8, 100, 115 | haben Handler (`0x485C10` usw.) | "werden übersprungen" (zweistufige Verteilung nach letztem Tag, Linux-Fassung) | OpenSacred für die GOG-Fassung: die Sprungtabelle `0x4784C0` hat für alle drei eigene Fälle [E] |
| Typ 42 | kein Fall, beendet den 41-Block | kein Fall | übereinstimmend, an der Sprungtabelle bestätigt [E] |
| Dialogtabelle Index 0 | erster Eintrag doppelt | leerer Eintrag | offen, OpenSacred übernommen [V] |

## Offene Punkte

- Bedeutung der meisten Host-Typen im Einzelnen (Operanden von SetNPCState, CreateTrigger, TriggerPatch, FillSector, MakeGroup, MouseEvent ...). OpenSacred `docs/re/netscript.md` und die Fachdokumente (`spawning.md`, `containers.md`, `interface.md`) beschreiben viele davon; die Pakete world und game übernehmen sie beim Füllen des Hosts.
- Quest 301 mit zwei `QIS_OnLose301`: welche das Original nimmt (Datei nennt die zweite, die Suche `0x460590` ist nicht gelesen).
- `werte[0]`, `werte[1]`, `werte[7]` der Questeinträge, die Regionstabelle, das Regionsfeld mit Bit 31.
- Animationsmodus (88/89) und Warteschlangen der Kreaturen (Wait 90, PlayAnim 91 ...) laufen im Original über Zeit; der Interpreter reicht sie an den Host weiter, die Zeitsteuerung gehört zu game.
- Zeitgeber (SetTimer 56): Minuten des Spielkalenders, Rückruf über einen Funktionsnamen [OH]; Kalender und Rückruf gehören zu game.
- `Funks Vector Korrektur` beim Laden (openheilig: Funktionstabelle wird in mehreren Durchläufen korrigiert) ist nicht gelesen; wir nehmen Vectoren.bin wie geliefert.
- Bekannte Fehler der Originaldaten (OpenSacred `docs/decisions/netscript.md`, z. B. falsch geschriebene Funktionsnamen, Quest 10260) sind nicht repariert; das wäre eine Entscheidung für Meilenstein 9.
- Kein Speichern des Interpreterzustands (Variablen, Questflags, erledigte Funktionen, DefPos, Dialoge); gehört zu Meilenstein 13.

## Integration

- **Keine bestehende Datei geändert.** Das Modul liegt in `engine/script/` (Glob in `engine/CMakeLists.txt`), die Tests in `tests/test_script.cpp` (Glob in `tests/CMakeLists.txt`). Abhängigkeiten nur nach unten: `core` (ByteView, Dateien) und `assets/vfs` (Laden mit Mod-Überlagerung).
- **Benutzung**: `ScriptTree::load(vfs, "bin/TYPE_NPC_SERAPHIM")`, einen eigenen `ScriptHost` ableiten, `Interpreter it(tree, host); it.run_start_script();`. Beim Betreten eines Sektors ruft die Welt `it.run_function("Sector<x><yyy>Enter")` bzw. `Init`, für Regionen `Region<n>Init/Enter` (openheilig `cInterpretSQW`, Namen in Vectoren [OH]); Dialoge starten über den Funktionsindex des Dialogeintrags (Datensatz 40, `Interpreter::dialogs()`), Knöpfe über `run_function(name)`.
- **Für world/game/ui**: Kreaturen und Objekte entstehen über `create_npc`/`create_object` (Typ = Slot in `Items.pak`, Zelle wie in OpenSacred docs/02 §7.3: Mittelpunkt `(zelle + 0,5) * 53,66563`), Auslöser und Spawns über `world_record` (Typen 4, 5, 48, 49, 50, 51, 100, 115 ...). Die Tag-Bedeutungen je Typ stehen in der Tabelle oben und bei OpenSacred.
- **Vorschlag für `symbols.txt`** (nicht angelegt, damit parallele Pakete nicht kollidieren; nur Belegtes): `NetScript_WalkerJumpTable 0x4784C0 l`, `NetScript_WalkerDefault 0x4784B3 l`, `NetScript_SetVar 0x49B2B0 f`, `NetScript_DecVar 0x49CEC0 f`, dazu aus OpenSacred `NetScript_ReadOperand 0x472BC0 f`, `NetScript_Walker 0x475680 f`, `NetScript_WorkFunktion 0x46BA90 f`, `NetScript_Condition 0x4987B0 f`.
- `docs/xp-build.md` (Aufbau, Stand) sollte der Integrations-Agent um `engine/script/` und `test_script` ergänzen.

## Einschätzung: wie viel Spielablauf steckt in NetScript, und braucht es eine eigene Skriptsprache für Mods?

**Inhalt der Welt steckt fast ganz in NetScript, die Regeln kaum.** In den Skripten stehen: Platzierung jeder Kreatur und jedes Objekts (CreateNPC, CreateObj, rund 12 % der Datensätze), die Zufallsspawns je Sektor (FillSector, MakeGroup, SpawnValues, zusammen gut ein Drittel aller Datensätze), Beute einzelner Kreaturen (SetDrop), Truhen und Verstecke, Auslöser und Türen, alle Quests mit Logbuch, Kompass, Belohnungen und Folgen, alle Dialoge mit Knöpfen, Filme, Musikwechsel, Teleporter und die Startposition. Nicht in NetScript stehen die Regeln: Kampfformeln, KI, Bewegung und Wegsuche, Gegenstandserzeugung, Fertigkeiten, Oberfläche; die liegen in der Exe und in den Tabellen (`Balance.bin`, `Items.pak` ...). Der Interpreter selbst ist klein (Ablauf, Variablen, Quests, Tabellen: etwa 30 Typen); die Arbeit liegt im Host, der rund 90 Welt-Typen umsetzen muss. Der Mod ReBorn zeigt, dass Spawns und Gleichgewicht der Welt reine Skriptdaten sind (openheilig: nur StartCode und FunkCode geändert, nur Operanden).

**NetScript als Sprache ist für neue Inhalte zu arm.** Es gibt keine Ausdrücke außer `+Var()`-Namen, keine Schleifen außer ToBegin, keine Funktionen mit Rückgabewert, nur ganzzahlige Variablen mit globalem Namen, und das Format kennt keinen Quelltext (das Original hat einen Übersetzer eingebaut, dessen Grammatik nicht gelesen ist). sacred-sdk und OpenSacred übersetzen deshalb in die andere Richtung (Lua nach FunkCode bzw. FunkCode nach Luau).

**Empfehlung für Meilenstein 15:**

1. Die Originalinhalte bleiben NetScript und laufen über diesen Interpreter; das muss ohnehin sein.
2. Erste Mod-Stufe ohne Fremdbibliothek: Mods ersetzen ganze Skriptverzeichnisse (geht heute schon über `Vfs`) oder einzelne Funktionen nach Namen in einem Textformat, das der Disassembler ausgibt und ein kleiner eigener Assembler zurückliest (Vectoren beim Laden zusammenführen). Das reicht für Spawns, Beute, Dialoge und Quests im Stil des Originals.
3. Eine eigene Skriptsprache lohnt sich, sobald Mods Logik brauchen, die NetScript nicht ausdrücken kann (Rechnen, Listen, Zustände über Zeit). Dann ist Lua 5.1 oder 5.4 die naheliegende Wahl: klein, MIT-Lizenz, in C89 und damit für v141_xp und XP problemlos, statisch einbindbar. Lua sollte dieselbe Fläche sehen wie NetScript: die `ScriptHost`-Aufrufe, Variablen und Questflags des `Interpreter` und den Aufruf von NetScript-Funktionen nach Namen, damit Mods und Originalskripte denselben Zustand teilen. Eine Übersetzung von NetScript nach Lua wie bei OpenSacred ist dafür nicht nötig.

Stufe 2 ist seit Meilenstein 15 umgesetzt: `engine/script/assembler` liest die Textform zurück, `ScriptTree` ersetzt Funktionen nach Namen aus `netscript/<verzeichnis>/*.nsa` der Mods (`docs/module-mods.md`, Anleitung `docs/mods.md`).

Die Entscheidung über Lua hängt daran, wie weit der Host bis Meilenstein 15 gefüllt ist: erst wenn die Welt-Typen umgesetzt sind, hat eine zweite Sprache etwas, das sie aufrufen kann.
