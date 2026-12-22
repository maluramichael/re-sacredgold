# script: Opcodes (Typen)

Teil von [module-script.md](../module-script.md).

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
| 63 | `QuestKompassPos` | S | 23.606 | Host | Questkompass auf eine Zelle: 01 Ort oder 0B x, 0B y, dann 0B Quest (`0x49A4B0`) [E] |
| 64 | `QuestKompassObj` | S | 17.564 | Host | Questkompass auf ein Objekt: 01 Name, 0B Quest (`0x49AC80`) [E] |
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
