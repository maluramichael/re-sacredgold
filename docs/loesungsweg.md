# Lösungsweg in Spielreihenfolge

Der Weg, den der Autopilot geht (`docs/durchspielen.md`, `tests/playthrough/*.route`). Held: Seraphim, Feldzug Ancaria, Bronze. Übernommen sind Reihenfolge und Fakten, keine Texte. Je Schritt steht der Beleg:

- **gefahren**: der Autopilot spielt ihn in der Engine.
- **Skript**: aus den Skripten der Spieldaten gelesen (`bin/TYPE_NPC_SERAPHIM`, Disassembler `engine/script/disasm.h`).
- **Lösung**: nur aus einer Komplettlösung, noch nicht geprüft.

## Quellen

- Igor Miler, "Sacred FAQ" 2.0, <https://www.supercheats.com/pc/walkthroughs/sacred-walkthrough01.txt> (gelesen 07.12.2026): Start in der Abtei bei Bellevue, die Erste Novizin meldet Räuber, sieben Räuber auf der Rückseite der Abtei, zurück zur Novizin, dann zu Kommandant Romata in die Garnison, von dort nach Porto Vallum.
- Matt P, "Sacred FAQ/Walkthrough", <https://www.cheatbook.de/wfiles/sacredb.htm> (gelesen 07.12.2026): Nebenaufgaben um Bellevue (Wolfsaugen, Schmied, Förster, Entführung, besorgte Mutter, Botin), danach Romata. Noch nicht im Lauf.
- GameFAQs, Neoseeker und SacredWiki haben die Abfrage abgewiesen (HTTP 403) und sind nicht gelesen.

## Weg

| Nr | Handlung | Beleg |
|---|---|---|
| 1 | Programmstart, Logos überspringen, Hauptmenü | gefahren |
| 2 | "Ancaria Campaign", Seraphim wählen, Spiel starten, Intro überspringen | gefahren |
| 3 | Begrüßung "Der Traum" und die Hilfefenster mit dem ersten Knopf schließen | gefahren |
| 4 | Erste Novizin (Kreatur `res:17095`, Typ 679) in der Kapelle ansprechen und annehmen: Quest 1 endet, Quest 9 beginnt, Kompass auf 3201,2473 | gefahren, Skript (`Dialog:auftrag10`, `exit01`, `QIS_OnEnter9`) |
| 5 | Truhe neben dem Start (3232,2512) öffnen und beide Gegenstände aufheben | gefahren, Skript (`fillchest_sera`) |
| 6 | Aus der Kapelle auf den Platz | gefahren |
| 7 | Die sieben Räuber hinter der Abtei töten (Typen 313, 308, 267 bei 3256,2515; 3247,2491; 3226,2475; 3215,2498; 3193,2494; 3193,2469; 3201,2473), Beute aufheben | gefahren, Lösung, Skript (Startskript `CreateNPC ... 05:"tot1"`) |
| 8 | Inventar öffnen, einen Fund anlegen | gefahren |
| 9 | Speichern im Menü im Spiel, zurück ins Hauptmenü, "Load Game", laden | gefahren |
| 10 | Zurück zur Novizin, Sieg melden, nächsten Auftrag annehmen (Quest 11) | gefahren, Skript (`tot1`, `Dialog:auftrag09`, `extquest09`) |
| 11 | Kommandant Romata (`res:17085`) in der Garnison südwestlich: die Straße entlang, über die Holzbrücke mit den zwei Wachen | gefahren, Lösung, Skript (`QIS_OnEnter11`: Kompass auf `res:17085`; `exit11` beginnt Quest 22) |
| 12 | Sergeant Treville (`Res:18101`, 2654,3051) in Porto Vallum; vorher den Wegpunkt nordöstlich der Garnison freischalten | Lösung, Skript (`posSegeantTreville`); in der Engine an der ersten Brücke offen, siehe `docs/durchspielen.md` |
