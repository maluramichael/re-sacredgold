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
| 23 | Baronin Vilya (`Res:18221`) in ihrem Haus in Mascarell ansprechen (Haustür anklicken), Quest 54, sie kommt nach diesem einen Gespräch mit (`Umkleidung54` ruft über `AnimEnd54` gleich `ZurWaldfeste54`, das wirbt sie an und nimmt mit `0A:0` den Dialog) | gefahren (mit Unverwundbarkeit), Skript (`Umkleidung54`, `ZurWaldfeste54`) |
| 24 | Den Hauptmann am Westtor besiegen (`res:17668`, 1714,3409), durch die Wälder zur Waldfeste; die Auslösefläche x 1275 holt Prinz Valor dorthin; von ihm Quest 55 | gefahren (mit Unverwundbarkeit), Skript (`dropkey53`, `OMO54MeetShareefa`, `Init55`) |
| 25 | Shareefa (`Res:18237`) öffnet das Tor in die Wüste, in Khorad-Nur den Auftrag des Torwächters (`res:17500`) ablehnen, ihn besiegen, den Schlüssel nehmen, den Orkschamanen besiegen | gefahren (mit Unverwundbarkeit), Skript (`NachOrkland55`, `Dialog:auftrag_wueste`, `OrkSchamaneTot`) |
| 26 | Das Dämonenhorn beim Schamanen ansprechen (`res:18238`), Quest 56; in Braverock Lara Aisha (`Res:18239`, Quest 56 endet) und ihr Verbindungsmann (`Res:18243`, Quest 57 beginnt, Kompass 2506,2194) | gefahren (mit Unverwundbarkeit), Skript (`Dialog:Cinematic2`, `NimmtDaemonenhorn`, `exit56`, `Init57`) |
| 27 | Zur Taverne der Hauptstadt (2506,2194): der Auslöser `tpreinHQ_5.6.2a` setzt in die Taverne (5084,632); `OMO57Follow1_57` bei 5087..5094,626 schickt Pry zur Tür, `OMO57Follow2_57` bei 5065,584..589 durch den Keller; über die drei Ebenen der Kanalisation (`tpreinHQ_5.6.2b` setzt bei 258,4659 ab, `5.6.2c` bei 565,4399, `5.6.2d` bei 160,4342) ins Lager der Rebellen (142,4295) | gefahren (Erkundung, mit Cheats), Skript (`OMO-1tpreinHQ_5.6.2a` bis `2d`, `Init57`) |
| 28 | Prinz Valor im Rebellenlager (`Res:18104`) ansprechen: Quest 57 endet, Quest 58 beginnt; Shareefa (`Res:18237`) ansprechen: Quest 58 endet, Quest 59 beginnt (Kompass 152,4298) | gefahren (Erkundung, mit Cheats), Skript (`Dialog:DlgPrinzValor58`, `Init58`, `Dialog:DlgMagierShareef59`, `Init59`) |
| 29 | Der Teleporter im Lager (152,4298, `MakeTeleporter59`) setzt in die Hauptstadt (2507,2200); von dort rund 2.150 Zellen zur Klosterfeste im Eisbachtal (1346,1648) und zur Oberin (`Res:18245`): Quest 59 endet, Quest 50 beginnt, Eisriesen greifen an | gefahren (Erkundung, mit Cheats), Skript (`OMO59TeleportTriggerRebellenlager`, `Dialog:DlgOberin50`, `Init50`, `ScriptAni50`) |
| 30 | Nach den Eisriesen zur Bibliothek der Ahnen (Kompass 1328,1630, Eingang `tpreinHQ_5.7`, innen um 5536,2277); das Hologramm (`Res:18213`, `DlgHologram50`) und das Buch (`NimmtBuch50`), dann zu Shareefa (`DlgShareef61`, Quest 61) | Skript, im Lauf nur der Weg bis in die Bibliothek (Erkundung) |

Der Wegpunkt (Teleporterstein) nordöstlich der Garnison, den die Lösung vor Porto Vallum empfiehlt, nutzt der Lauf noch nicht; er geht zu Fuß.

## Questwechsel 61 bis 81 laut Skripten (#3706)

Aus `bin/TYPE_NPC_SERAPHIM` gezogen: jede Funktion mit `TriggerQuest`/`ExitQuest` 6x bis 8x und ihr Auslöser im Spiel (die `kapNN`-Aufrufe sind Kapitelsprünge und zählen nicht). Noch nicht gefahren.

| Wechsel | Funktion | Auslöser |
|---|---|---|
| 50 zu 61 | `Init61` | Knopf in `Dialog:DlgShareef61`; danach die vier Elemente (`MouseEvent` an `posElementLuft1..4` 857,1755 Ebene 2, `posElementFeuer1`, `posElementWasser1` 200,3299, `posElementErde` 4513,489) |
| 65 (Nebenschritt) | `Init65`, `Exit65` | Knöpfe in `Dialog:DlgTorfstecher` (Schalter am Staudamm) |
| 61 zu 67 | `Init67` | `Dialog:DlgShareef67` |
| 67 zu 71 | `Init71` | `Dialog:DlgPrinzValor71` |
| 71 zu 72 | `Init72` | `Dialog:DlgPrinzValor72` |
| 72 zu 73 | `Init73` | `Dialog:DlgShareef73` oder am Ende der Szene (`AnimEnd72`) |
| 73 zu 74 | `Init74` | `Dialog:DlgShareef74` |
| 74 zu 81 | `Init81` | `Dialog:DlgValor81` oder `Goto_Finale81` |

## Titel und Reihenfolge der Hauptquest, an den Spieldaten geprüft

Titel aus `scripts/us/global.res` (#3876, 11.12.2026). Guides nennen für Akt III und IV je zwei Namen.

Die Aktansagen zeigt das Skript mit `InfoPlayer res:CHAP_0n` (`bin/TYPE_NPC_SERAPHIM`):

| Akt | Titel | Funktion |
|---|---|---|
| I | Paths of Destiny | `QIS_OnEnter9` |
| II | Banners of the Blood | `QIS_OnEnter51` |
| III | The Restless Dead | `QIS_OnEnter56` |
| IV | Turns of Time | `QIS_OnEnter81` |

"Blood Trail" und "The Heritage of the Ancestors" stehen in derselben Texttabelle als `res:9002` und `res:9003` (daneben `9000` "Paths of Destiny", `9001` "For the Crown", `9004` "The Turn of an Era"). Wo das Spiel diese Reihe zeigt, ist nicht geprüft.

Der Auftrag, den Romata vergibt, heißt je Klasse anders (Questbuch im Autopilot-Lauf):

| Klasse | Quest | Titel |
|---|---|---|
| Seraphim | 22 | Sword Sister of the Crown |
| Gladiator | 31 | For King and Country |
| Kampfmagier | 20 | For King and Country |
| Dunkelelfe, Waldelfe | 31 | For the Crown of Ancaria |
| Vampirin | 30 | For the Crown... Again! |
| Zwerg, Dämonin | 3 | For King and Country |

Elemente (Spieltexte zu Quest 61): Luft im Eispalast von Frostgard, Feuer bei Alkazaba noc Draco, Wasser in Verag-Nar, Erde bei den Dunkelelfen in Zhurag-Nar. Nach der Bibliothek zeigt der Kompass zuerst auf `posElementLuft1` (`OMO-1tprausHQ_5.7.4`), Luft kommt also zuerst. Ein Element "Eis" gibt es nicht: Sisslith ist der Eisdrache und "Guardian of Frostgard", also der Wächter am Ort der Luft. Ob er vor oder nach dem Aufheben des Elements fällt, ist nicht geprüft.

### The other three elements (SAC-6023, driven by the autopilot, routes `29_feuer` to `33_shareef`)

The elements lie in closed areas of the map. A flood fill over the walkable cells and the script teleports (`OMO-1tpreinHQ_6.*`, positions from `DefPos`) gives the ways; the fire and ice dragons and the dark elf come from `StartCode.bin`.

| Way | Cells | Source |
|---|---|---|
| out of the ice area: the ice dragon `res:17563` (849,1790) drops the rune `res:17565` (`eisrune61`), with it the area `eisan61` sets up the teleporter | 812,1770 to 2331,3552 | driven, script (`OMO-1eisan61`) |
| fire: caves 6.4a, 6.4b, 6.4c, 6.4d | 2065,4079; 1353,5127; 1879,4184; 784,4801 to 1708,4117; element 1740,4192 | driven, script |
| out of the fire: the fire dragon `res:17564` (795,4776) drops the rune `res:17566` (`feuerrune61`) | 1748,4233 to 2850,2649 | driven, script (`OMO-1feueran61`) |
| water needs quest 65: the peat cutter `res:18306` (3575,1386) asks to drain the sunken fortress (`Init65`) and drops the rune `res:17569` for the swamp teleporter | 3526,1353 to 3303,1155 | driven, script (`Dialog:DlgTorfstecher`, `sumpfrune61`) |
| the pump switch `res:SCHALTER_STAUDAMM`: mine 6.3a, 6.3b; out over 6.3b2, whose door the switch opens | 3289,1121; 5071,937; switch 5673,1063; 5696,1057 to 3381,1229 | driven, script (`SwitchPump65`) |
| water: caves 6.3c and 6.3d | 3564,1321; 86,3888 to 189,3270; element 200,3299 | driven, script |
| earth: cave 6.2; the door `HQ_6.2_Tür1` (4454,605) is locked, the dark elf `res:17573` (4385,652) drops the key `res:17574`; behind it the Medusa guard (4498,571) holds `Medusa_Tür` (4497,566) shut until it is dead | 3174,1145 to 4592,984; element 4513,489 | driven, script (`OMO61Delfenheim61`, `delf_schluessel61`, `delf_tueren61`, `MedusaTürAuf61`) |

Guides: Matt P's FAQ (cheatbook.de, above) names the fire dragon before the fire element, the mine with a switch that empties a pond before the water element and the dark elves before the earth element; it gives no places.

### The fifth element and DeMordrey (SAC-6024, driven by the autopilot, routes `34_stein5` to `38_hohenmut`)

Quest 67 starts with Shareefa's `DlgShareef67` (`Init67`). Positions come from `DefPos` in `StartCode.bin` of `TYPE_NPC_SERAPHIM`.

| Way | Cells | Source |
|---|---|---|
| Shaddar's tower lies in a part of the map that only the cave chain reaches on foot: 6.5a, 6.5b, its far exit, 6.5c, 6.5d | 4322,2405; 482,3664; 386,3854; 4480,2977; 5759,3576 to 4612,2876; tower door 4717,2540 to 4946,1741 | driven, script (`OMO-1tpreinHQ_6.5*`) |
| the cellar: group 67, its leader `res:17558` drops the portal rune `res:17553` (`GetRune67`), which sets up a shortcut 4790,2555 to 4336,2534 | 4943,1750 and 4954,1768 | driven; the shortcut is script only (`OMO-1ShaddarNur_Enklave67`), the route walks back without it |
| Shaddar's diary (`TagebuchShaddar67`) and the fifth element (`NimmtElementLeere`) | 4962,1754; 4966,1773 | driven, script (click areas of `ElementAbfrage`) |
| taking the element sends Shareefa and Valor to the rebel camp (`TeleportShareef67`), reached like in quest 57 through the capital's tavern and the canals | 2506,2194; 5057,581; 200,4549; 513,4386 | driven, script |
| Glubba waits at the tower door; his quest (670) is optional | 4718,2544 | script (`Dialog:DlgOgreGlubba67`), not driven |
| `DlgShareef71`, then Valor's `DlgPrinzValor71` (`Init71`) starts quest 71 | camp, 142,4303 | driven, script |
| the camp teleporter 152,4298 leads to the battle at Hohenmut; the way into the palace is its gate at 2350,2035, further east the wall closes it (the trigger areas of gate, court and throne room only delete themselves); DeMordrey (`res:18106`) and his five guards (group 95) both have to fall, then Valor offers `DlgPrinzValor72` | 2507,2200; 2350,2044; 2350,1945; 2322,1942 | driven, script (`QIS_OnEnter71`, `TotDeMordrey`, `Demordreyswachentot71`) |

### The forge and the way to the daemon (SAC-6025, driven by the autopilot, routes `39_schmiede` and `40_symbol`)

Valor's `DlgPrinzValor72` (`Init72`) starts quest 72: take Shareefa to the forge of the ancestors under the palace.

| Way | Cells | Source |
|---|---|---|
| three teleporters lead down: `tpreinHQ_7.2a`, `7.2b`, `7.2c` | 2282,1934 to 6149,2668; 6019,2499 to 6279,2350; 6287,2243 to 6225,3879 | driven, script |
| stepping over the line `AhnenSchmiede72` with Shareefa following starts `ScriptAnimShareef`: she lays the five elements one after another, then `AnimEnd72` runs `Init73` and the sacred symbol (`res:18314`) lies on the altar | 6256,3864 to 6256,3867 | driven, script (`OMO72AhnenSchmiede72`) |
| taking the symbol (`NimmtSacredSymbol73`) offers Shareefa's `DlgShareef73`; its button (`Teleport73`) puts guards into the throne hall and a gate next to the altar | symbol at the forge | driven, script |
| the gate (`ZumDaemon73`) takes hero and Shareefa to the throne hall, where she offers `DlgShareef74` | 6262,3862 to 6051,2510 | driven, script (`OMO73ZumDaemon73`) |

Two things the script relies on: Shareefa's walk and her `CreateObj` and `CallFunktion` records run one after another (queue kinds 11 and 12, `docs/script/funktionen.md`), and the engine now does so. The light pillars over the elements, the screen's quake and the beam over the altar are drawn as in the original (`docs/module-game.md`, "The forge's ritual").

### The heart, Shaddar's trap and the finale (SAC-6026, driven by the autopilot, routes `41_herz` to `45_ende`)

| Step | Cells | Source |
|---|---|---|
| `DlgShareef74` (`Init74`) starts quest 74; a click on the plinth (`PosSockelHerz74`, `HerzLiegt74`) sets the horn (`res:18238`) there | 6048,2514 | driven, script |
| horn (three stages, `HornTot74`), then the big demon (`DaemonStirbt74`) and the monster waves of `Angriff74`; the death makes the heart object (`TakeHeart74`) | 6063,2514 | driven, script |
| taking the heart creates the portal 802 (`Dungeon_Palast74`) next to the plinth; it leads up to the Hohenmut palace | 6050,2521 to about 2348,1943 | driven, script (`OMO74Dungeon_Palast74`) |
| the throne hall: walking up to Valor (`res:18104`) fires `mieseSau74`, Shaddar (`res:17548`) replaces Shareefa and offers `ShaddarMachtErnst74`; its button runs `ShaddarGeht74` (Valor dies, Vilya is taken away, Shaddar teleports) and the palace is stormed | 2319,1936 | driven, script |
| the mage Alcalata (`res:17309`) answers the first click with the film of act IV (`Cutscene3`, `InfoPlayer 103`), the second with `DlgMagier81`; quest 74 ends, quest 81 begins (`Init81`) | 2327,1946 | driven, script |
| the way to the tower door is the chain of caves of quest 67 again (the trigger area `TeleportSterntal81` is not needed); the compass of quest 81 points at the door | 4717,2540 to 4946,1741 | driven |
| inside, the area `AutoSavevorShaddar` (4966,1759 to 4971,1764) and the teleporter `tpreinHQ_Finale_2` (4969,1761) lead up to the seven priests (group 81, `PriesterTot81`) around Vilya | 6300,1425 | driven, script |
| the last priest lifts the barrier `trigger74`, Vilya goes; Shaddar (`res:17548`, death function `GAMEFINALWIN81`, set by `Init81`) falls: timers lead to `GAMEEND81` and `GAMEEND_WIRKLICH81` = `GameEnd` (movie 2, `EXTRO.WMV`) and `InfoPlayer 6` (leave to the main menu) | 6288,1431 | driven, script |

The mage's first talk needs `touch`, not `talk`: its dialog function emits no text then, so no window opens (`await movie`, `await game skip`, then `talk`).

## Fallen der Nebenquests, an den Skripten geprüft

### Arena in Gloomoor (Quest 2002 und 5001)

Die Guides warnen: die Kampffläche nie "nur ansehen". Belegt aus den Skripten (alle zehn Bäume unter `bin/`, nicht unter `bin/Addon/`) und in der Engine nachgespielt (`interact_arena`):

- Vladimir (`res:17240`, bei 5973,1429) bietet die Arena an, solange Bit 0 der Variablen `2002` gesetzt ist (`Dialog:auftrag2002`, `ELSEIF 49:0,"2002"`). "Reject" (`nq_ablehnen`, `RejectQuest` ist nur ein Spruch) ändert daran nichts.
- Die Tür auf die Kampffläche (`OMO-1tpraus20.2c`) setzt Bit 30 und löscht Bit 0, auch wenn niemand angenommen hat. Danach passt kein Zweig des Dialogs mehr: Vladimir schweigt.
- Damit ist auch Quest 5001 verloren (abgeleitet aus `sieg2002`, nicht nachgespielt): sie öffnet sich erst, wenn `2002a` über 5 liegt, also nach fünf Kämpfen in der Arena.
- Die Reihenfolge Agency (Heribert, Quest 2001) vor Vladimir ist für die Skripte ohne Bedeutung: Quest 2001 fasst die Variable `2002` nicht an.

Wir behalten das Verhalten, es steht so in den Spieldaten.

### Glubba-Jar und das Schwarze Buch von Sakkara (Hauptquest 67, Nebenquest 670)

Ein Guide nennt Glubba-Jar Pflicht für das Buch, ein anderer Nebenquest. Aus den Skripten, in der Engine geprüft (`interact_glubba`):

- Das Buch (`res:18311`, Typ 6110) kommt, sobald sich Glubbas Dialog nach geräumtem Keller öffnet (`Dialog:DlgOgreGlubba67`, `IF 49:5,"67" 4A:12,"67"` mit `CreateObj`), also vor "Accept" oder "Reject". Im selben Lauf geht die Hauptquest weiter (Shareefa und Prinz Valor wechseln in die Hauptstadt). Glubba-Jar ist freiwillig.
- Annehmen (`HirelingGlubba67`) startet Quest 670. Ohne Annahme setzt `Init81` Glubbas Leben im Finale auf 0 (`IF 4A:1,"670"`).
- Die Guides sagen, Moorbrook werde danach zum Untotendorf. In den Skripten fragt außerhalb von Quest 670 nur `Init81` ihre Variable ab, ein Umschalten des Dorfs haben wir nicht gefunden.

### Wasserflasche am Lindwurmpass (Quest 52)

Die Guides nennen zwei verschiedene Fundorte und einen Konsolencode "wasser" für den Fall, dass die Flasche fehlt. Aus den Skripten:

- Die Flasche (`res:18261`, Typ 6103) liegt immer an derselben Stelle, 2775,4295. Sie entsteht, wenn der Held den Auslöser `ZombiesBeiSterbSoldat` beim sterbenden Soldaten betritt und die Zombies kommen (`OMO52ZombiesBeiSterbSoldat`, `IF 4A:5,"52"`), zusammen mit dem Blinken (`wasserflaschentimer1_52`/`2_52`).
- Eine zweite Flasche legt `PferdTot52` an der Stelle des Pferds (`res:18204`) ab, wenn die erste schon entstanden ist.
- Wer sie vor dem Gespräch aufhebt, bekommt den Auftrag damit (`NimmtWasserflasche52` ruft dann `Init52`).
- Die Skriptfunktion `wasser` legt keine Flasche an: sie ruft `kap63` und versetzt den Helden, ein Sprung der Entwickler zum Element des Wassers. Ob die Konsole des Originals Funktionen beim Namen aufruft, haben wir nicht geprüft.

Die Engine braucht den Code nicht: die Route `tests/playthrough/19_wasser.route` hebt die Flasche auf und schließt Quest 52 ab.

### Xarana in Moorbrook (Quest 2202)

Drei Guides, drei Aussagen. Aus den Skripten, beide Ausgänge in der Engine gespielt (`interact_xarana`):

- Xarana (`res:17257`) steht immer bei 4179,2166 (`Region22Init`), Sir Jost (`res:17255`) bei 4295,2081.
- Tauschen (`change2202`): das Mädchen altert, die Hexe wird jung, Sir Jost greift an. Das nächste Gespräch mit der Hexe zahlt aus: `Gewinn` Art 66 (Erfahrung und eine Rune), Wert 60, Stufe 4.
- Ablehnen (`nochange2202`): Xarana greift an, ihr Tod legt den Käfigschlüssel `res:17258`. Mit dem Schlüssel folgt das Mädchen, Sir Jost zahlt `Gewinn` Art 3 (Gold und Erfahrung), Wert 30, Stufe 3.
- Die Questerfahrung ist in beiden Fällen gleich (Tabellenwert mal Wert ist beide Male 240). Wer sie tötet, bekommt zusätzlich die Erfahrung und Beute des Kampfs.
- Es ist eine Rune, nicht zwei. "Hexe nicht gefunden" können die Skripte nicht erklären, sie wird ohne Bedingung erzeugt.

Ausprobieren: Launcher, Reiter Try, Zeile `xarana`.

### Stand des Wegs (Erkundung, 13.12.2026)

- Quest 50 zu 61 läuft (Routen `26_bibliothek`, `27_buch`): Der Teleporter 5.8 (Zelle 1317,1521) ist vom Klosterhof nicht zu Fuß erreichbar, der Weg führt durch den Keller (rein über 5.7, raus über 5.7.3).
- Zum Luft-Element (`28_luft`): Kellerausgang 5.7.4 (1093,1753), dann westlich bis 861,1757 auf Ebene 2.
- Luft-Element (Karte 3988, 16.12.2026): Die vier Klickflächen `posElementLuft1` bis `4` (857..858, 1755..1756, Ebene 2) liegen auf gesperrten Zellen, und der ganze Streifen bis 861 ist gesperrt (Zellen 854 bis 861 der Reihen 1755 und 1756). Die Exe liest die Fläche an der Zelle des Zeigerpunkts ohne Prüfung auf Begehbarkeit (Klickbit 0x80, 0x617A20 bis 0x617A5F; der Punkt ist der Weltpunkt aus der Ansicht, nicht das Ergebnis der Suche von 0x611620). `Interaction::click_event_at` (`engine/interact/item_records.cpp`) erkennt solche Flächen jetzt am Bildpunkt ihrer Zelle (Raute 48 mal 24) und löst sie aus, auch wenn `screen_to_cell` nur begehbare Zellen kennt. 0x611620 ist der Befehl zum Gehen: er schiebt einen gesperrten Zielpunkt auf einen begehbaren Nachbarn (acht Versuche, zuerst die Richtung zum Helden, dann +1, -2, +3, ...; `shift_to_walkable`); sind alle Nachbarn gesperrt wie hier, gibt es keinen Weg, und die Funktion läuft, wenn der Held schon in Reichweite steht (300 Einheiten wie bei `walk_to_event`, hier 240). Beleg: Erkundungslauf ab `28_luft` (neuer Routenbefehl `area <cx> <cy>`, `expect area <cx> <cy> gone`): der Klick löst `NimmtElementLuft` aus (Jingle `Jingle_Air`, Fläche weg), Test `script_items`. Ob die Exe ohne Weg wirklich sofort auslöst, ist nicht am Original geprüft (Annahme).
