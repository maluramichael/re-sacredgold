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
| 11 | Kommandant Romata (`res:17085`, 3349,2534) in der Garnison östlich der Abtei | gefahren, Lösung, Skript (`QIS_OnEnter11`: Kompass auf `res:17085`; `exit11` beginnt Quest 22) |
| 12 | Über die Steinbrücke östlich der Garnison und die Straße nach Porto Vallum zu Sergeant Treville (`Res:18101`, 2654,3051): Quest 22 endet, Quest 43 beginnt | gefahren (mit Unverwundbarkeit), Lösung, Skript (`posSegeantTreville`, `Dialog:SergantTreville42`, `Init43`) |
| 13 | In die Festung der Orks (Tür bei 2849,3183), den Anführer `Res:18105` besiegen, mit Wilbur (`Res:18103`) sprechen | gefahren (mit Unverwundbarkeit), Skript (`OrkChampionTot43`, `Exit43`) |
| 14 | Mit Wilbur zu Prinz Valor (`Res:18104`, 2916,3290): Quest 43 endet, Quest 44 beginnt | gefahren (mit Unverwundbarkeit), Skript (`OMO42BewegeSoldat42`, `Dialog:DlgPrinzValor44`, `Init44`) |
| 15 | Die Rune bei Valor aufheben, durch das Tor zur Festung und nach Westen bis vor Krähenfels (Auslösefläche bei 1849 bis 1853, 2976) | gefahren (mit Unverwundbarkeit), Skript (`Init44`, `TeleporterRune43`, `OMO-1TeleporterInit43`, `OMO44nachkrahfels44`) |
| 16 | Nach Norden in den Hof von Baron DeMordrey (`Res:18106`, 1676,2352) | gefahren (mit Unverwundbarkeit), Skript |
| 17 | Baron DeMordrey ansprechen: Quest 44 endet, Quest 45 beginnt | gefahren, Skript (`Dialog:DlgDeMordrey45`, `Init45`) |
| 18 | Zu DeMordreys Hauptmann (`Res:18107`, 1317,2240): erst nach Süden aus Krähenfels, dann nach Nordwesten | gefahren (mit Unverwundbarkeit), Skript (`QIS_OnEnter45`: Kompass) |
| 19 | Den Hauptmann ansprechen: er greift an, Wilbur soll fallen | gefahren (mit Unverwundbarkeit), Skript (`Dialog:DlgDeMordreysHauptmann`, `AttackHero45`, `CheckWilbursTot45`) |
| 20 | Wilbur ansprechen, Film des zweiten Akts, erneut ansprechen: Quest 45 endet, Quest 51 beginnt | gefahren (mit Unverwundbarkeit), Skript (`Dialog:DlgWillbur45`, `Cutscene1`, `Init51`) |
| 21 | Zum Wächter an der Brücke vor dem Lindwurmpass (`Res:18200`): er öffnet den Pass und greift an | gefahren (mit Unverwundbarkeit), Skript (`Dialog:DlgBrückenwächter51`, `extquest51`) |
| 22 | Der sterbende Soldat (`Res:18203`) will Wasser: Flasche bei 2775,4295 holen und zurückbringen, Quest 52 und 53 | gefahren (mit Unverwundbarkeit), Skript (`Init52`, `OMO52ZombiesBeiSterbSoldat`, `NimmtWasserflasche52`, `Init53`) |
| 23 | Baronin Vilya (`Res:18221`) in ihrem Haus in Mascarell ansprechen (Haustür anklicken), Quest 54, ein zweites Gespräch nimmt sie mit | gefahren (mit Unverwundbarkeit), Skript (`Umkleidung54`, `ZurWaldfeste54`) |
| 24 | Den Hauptmann am Westtor besiegen (`res:17668`, 1714,3409), durch die Wälder zur Waldfeste; die Auslösefläche x 1275 holt Prinz Valor dorthin; von ihm Quest 55 | gefahren (mit Unverwundbarkeit), Skript (`dropkey53`, `OMO54MeetShareefa`, `Init55`) |
| 25 | Shareefa (`Res:18237`) öffnet das Tor in die Wüste, in Khorad-Nur den Auftrag des Torwächters (`res:17500`) ablehnen, ihn besiegen, den Schlüssel nehmen, den Orkschamanen besiegen | gefahren (mit Unverwundbarkeit), Skript (`NachOrkland55`, `Dialog:auftrag_wueste`, `OrkSchamaneTot`) |
| 26 | Das Dämonenhorn beim Schamanen ansprechen (`res:18238`), Quest 56; in Braverock Lara Aisha (`Res:18239`) und ihr Verbindungsmann (`Res:18243`) | Skript (`Dialog:Cinematic2`, `NimmtDaemonenhorn`, `exit56`, `Init57`), nicht im Lauf |

Der Wegpunkt (Teleporterstein) nordöstlich der Garnison, den die Lösung vor Porto Vallum empfiehlt, nutzt der Lauf noch nicht; er geht zu Fuß.
