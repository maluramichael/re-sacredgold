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

Weitere Abschnitte in eigenen Dateien:

- [script/opcodes.md](script/opcodes.md): "Typen (Opcodes)"
- [script/funktionen.md](script/funktionen.md): "Funktionen der Kreaturen (05 und 60)", "SetHP, Attack und SetGroupState", "Wiederaufstehen und `GroupGoto`", "Gegenstände, Belohnungen und Karte", "Verhalten, Animation, Ton und Szene", "Pools", "Regionen und Questauswahl", "Questauswahl, Händler, Questbits und Waffenpools"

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

## Ablaufmodell des Interpreters

Umgesetzt in `engine/script/interpreter.cpp` nach OpenSacred "Control flow" (Walker `0x475680`, Funktionsläufer `0x46BA90`) und "Quests". Eigene Umsetzung.

### Belegt (Quelle liest den Code der GOG-Exe, wir setzen es so um)

- **Ein Datensatz je Schritt.** Der Walker liest Kopf und Länge, rückt hinter den Datensatz und behandelt ihn; Antwort 1 weiter, 0 Ende der Funktion, 2 Funktion erledigt (läuft nie wieder) und weiter, 3 von vorn [OS].
- **Funktion ausführen** (`run_function`): nicht für Index 0, negativ oder außerhalb; nicht für erledigte; für eine Funktion mit Quest nur, wenn die Quest eingerichtet ist (Flag 1); nie für die Funktionen der dynamischen Quests (`InitRg...Pools`, `InitRg...(DQ_Quest)`, `DQTrgRegion...`, `DQStartRegion...`). Antwort: lief bis zum Ende [OS].
- **IF (58)**: Bedingung wahr, der nächste Datensatz läuft. Falsch: nach Längen weiter bis zum ersten ELSEIF (66), dessen Bedingung gilt, oder bis zum ersten ELSE (59); innere IF zählen nicht. Typ 0, Typ über 140 oder das Ende vorher: "IF mit offenem Ende", die Funktion endet [OS].
- **ELSEIF im Fluss**: weiter bis zum nächsten ELSE und hinter den einen Datensatz danach; ohne ELSE Ende [OS]. **ELSE im Fluss** überspringt genau einen Datensatz [OS].
- **Bedingungen** (`0x4987B0`): alle Tags eines IF/ELSEIF müssen gelten. 48 Variable gleich Zahl (Name mit `LOC_RG` in einer anderen Tabelle: an den Host), 49 Bit gesetzt, 4A Bit gelöscht, 6D größer, 6E kleiner, fehlende Variable immer falsch; A0 Einzelspieler, 91 Netzspiel; der Ausdruck nach negativem i32 ersetzt die Zahl durch den Wert der Variable, deren Name er nach `+Var()`-Ersetzung nennt [OS]. Alle anderen Tags (7D, 52, 8F, 47, 40, 3A, 7A, 93, 95-9A, 9B, 9C, 78) gehen an `ScriptHost::test_condition`. 96 bis 9A sind die Spielstufe Bronze, Silber, Gold, Platin, Niob (belegt: Sprungtabellen `0x499AAC`/`0x499B2C`, Zweige `0x498B2B` bis `0x498B87` vergleichen `0x182EE44` mit 0 bis 4 und loggen "Gamelevel gleich ...", Texte `0x94F3B4` bis `0x94F414`); 9B und 9C (Questbit des Helden gesetzt oder nicht) beantwortet der Host selbst, siehe "Questauswahl, Händler, Questbits und Waffenpools". 3A (Gegenstand beim Helden) und 52 (Heldenklasse) beantwortet `Interaction::hook_condition`, ebenso 93: Gold des Helden mindestens N (Zweig `0x498C3C` vergleicht `cCreature +0x3EE` vorzeichenlos, N liest `0x473A58` als u16 nach `+0xA880`; `93:34464` vor `AddGold -100000` ist darum im Original eine Schwelle von 34.464). 95 (nennt eine Kreatur) ist in der Exe immer falsch: beide Ausgänge des Zweigs `0x49981A` enden mit `al = 0`.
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
