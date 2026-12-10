# ui: Menüs vor dem Spiel

Teil von [module-ui.md](../module-ui.md).

## Hauptmenü

| Wert | Herkunft |
|---|---|
| Hintergrund 4x3 Kacheln zu 256x256, Format 6: `GUI_OPTION1..12` (erstes Spiel, `texture.pak` Sätze 332 bis 343) bzw. `GUI_UW_OPTION1..12` (Addon, Sätze 344 bis 355) | belegt (Test `ui_background_tiles`). OpenSacred menus.md sagt, `texture.pak` fehle `gui_option1..12`; in der GOG 2.28 sind sie da (Widerspruch, am Datensatz entschieden) |
| Das Original 2.28 zeigt das Addon-Bild | OpenSacred menus.md, gesehen; vermutet. `-uw` wählt diese Ansicht, ohne `-uw` zeigt die Engine die des ersten Spiels |
| Himmel `UI_MAIN_SKY.TGA` (1024x256) hinter dem Bild des ersten Spiels, dessen Himmel durchsichtig ist | Textur belegt, Name in der Exe bei `0x9E3DC0` (neben `UI_MAIN_CENTER.TGA`); Lage oben ohne Bewegung ist eigene Schätzung |
| Einträge mittig um Spalte 512, Zeilenmitten 287, 319, 351, 383, 415, 447, 511 (479 leer); Texte `UI_MAINMENU_CAMPAIGN_SACRED`, `UI_MAINMENU_CAMPAIGN_ADDON`, `res:1042`, `1043`, `1045`, `1044`, `1046` | menus.md, gesehen; Texte belegt (Test). Lage belegt durch Bilder des Originals (Abgleich, Frage 3): die Grundlinie steht 2 Pixel über `Mitte + Versalhöhe / 2` (`draw_menu_item`) |
| Goldener Verlauf (245, 192, 71) nach (138, 98, 30), dunkle Kontur; unter der Maus (255, 255, 255) nach (255, 247, 197) mit weichem hellem Schein dahinter; Einblenden über 0,3 s | menus.md, gesehen; Konturbreite, Schein und Einblenddauer geschätzt |
| Mehrspieler: `UI_MAIN_LAN2`, `UI_MAIN_INET_CLOSED`, `UI_NET_OPENNET`, Zurück (Zeilenmitten 319, 351, 383, 447); Extras: `UI_MAIN_CREDITS`, `UI_MAIN_INTRO`, `UI_MAIN_INTRO_UW`, Zurück (287, 319, 351, 415) | Raster des Hauptmenüs, am Orakel gemessen (`menus/m02`, `m04`, Test `ui_submenus_vs_oracle`); die Zahlen 276, 309, ... in menus.md sind die Oberkanten der Schrift. Zurück-Text `UI_NET_BACK` vermutet |
| Beenden schließt ohne Frage; Esc im Hauptmenü fragt eine von acht Fragen `UI_BUSY_REALLY_QUIT1..8` mit OK (`res:1024`) und Abbrechen (`res:1025`) | menus.md (`0x712410`), vermutet |
| Abfrage: Schirm abgedunkelt, Kasten (288, 288)-(736, 480), Rahmen um (320, 320)-(704, 448), Frage weiß | menus.md; Knopfzeile 437 und Abdunklung 50 % geschätzt; kein Bild des Originals gefunden (weiter vermutet) |
| Fassung unten rechts klein | menus.md (dort "2.28 ASE"); hier steht der Name der Engine |
| Trefferfläche je Eintrag 320x32 mittig | eigene Festlegung (die des Originals ist nicht gelesen) |

### Einträge des Hauptmenüs an der Exe (belegt 06.12.2026, S2)

Am Code der GOG-Exe gelesen (Disassembly, ohne Ghidra-Analyse), gegen die Orakel-Bilder `slice1a` geprüft. Ersetzt die Zeilen "Goldener Verlauf" oben, die aus OpenSacred stammen.

- Klasse `cUI_StaticText64FX` (vtable `0x897758`), angelegt mit `0x754490(Name, Rechteck, Eltern, Schrift 4, Text, Klick, Flags 0x80605)` bei `0x713993` (und `0x7144E3` für Load Game); Rechteck x 384, Breite 256, Höhe 30, je 32 tiefer. Schrift 4 = Carolingia 20 Punkt (Tabelle `0xA1CDB4`). Flag 0x400 = Leuchten unter der Maus; 0x200 unbekannt. Es gibt keinen ausgegrauten Zustand: Load Game ist ohne Spielstände gleich gezeichnet.
- Zeichnen `0x754900` in vier Durchgängen. Zeit t = QueryPerformanceCounter / Frequenz in Sekunden (`[0xCD7A58]`, `0x64159B`).
  1. Schatten: Rechteck um (+4, +2), Farbe 0xA0000000.
  2. Grundschrift: Textur `fx_multiTexBase06.tga` in Bildschirmkoordinaten, u = x / 512 + sin(0,024 t), v = y / 512 + sin(0,032 t) (`0x65070A`, `0x64C5A3`, 1/512 bei `0x8906F0`), maskiert mit der Glyphenform, Farbe weiß, Mischung SRCALPHA / INVSRCALPHA.
  3. Schimmer: Textur `fx_multiTexGlow01.tga`, u = x / 512 + sin(0,033 t), v = y / 512 + sin(0,058 t), additiv (SRCALPHA / ONE).
  4. Nur mit Flag 0x400: Wert g (+0x80) wird 1, solange die Maus im Rechteck ist, sonst sinkt er um 2 je Sekunde; bei g > 0 Textur `fx_multiTexGlow02.tga`, Grauwert trunc(g * 16), 36 Kopien mit Versatz dx, dy aus {-5, -3, -1, 1, 3, 5}, additiv, UV-Verschiebung wie Durchgang 3.
- Folge: Die Farbe der Schrift kommt aus der Textur, nicht aus einem festen Verlauf. Die Texturen wandern langsam über den Schirm (Perioden 108 bis 262 s), jeder Eintrag liegt über anderen Stellen; daher leuchten im Original einzelne Einträge wechselnd auf, ohne Zufall.
- Der Kreis hinter den Einträgen pulsiert nicht: in 24 Orakel-Bildern über 32 s pixelgleich. Der Hintergrund sind 12 Kacheln `cUI_Static2` (Schleife `0x713729`) und `UI_MAIN_SKY.TGA`, Flags 5; der Pulsmodus von `cUI_Static2::Draw` (`0x7537C0`, Flags 0x20000 oder 0x20000000) ist aus.
- Vermutet: Adressmodus WRAP für die Effekt-Texturen.

Gesperrt (blass, nicht anklickbar): Spiel laden (Meilenstein 13), die drei Mehrspielereinträge (Meilenstein 17), beide Intros (Paket video). Das Original kennt keine gesperrten Einträge. Pfeiltasten wählen, Eingabe löst aus, Esc geht zurück.

## Wasser der Menüs

Umgesetzt nach OpenSacred menus.md "The water" (dort am Code `0x75E6E0`, `0x75EF40`, `0x75ED40`, `0x75F7D0` belegt), hier vermutet; Einzelheiten im Kopf von `menu_water.h`. Belegt durch Nachrechnen (Test `ui_water`): mit (A, B, C, D) = (45, 1,43, 77,5, 14,4) fällt die Gittermitte auf Zeile 619, der ferne Rand auf 499, wie OpenSacred sie gesehen hat; Tropfen alle 1,5 bis 4 Sekunden; Wellen klingen ab, Punkte außerhalb der Scheibe bleiben still.

| Bildschirm | Grund | Spiegelbild |
|---|---|---|
| Hauptmenü erstes Spiel | `UI_MAIN_CENTER.TGA` | `UI_MAIN_REF.TGA` |
| Hauptmenü Addon | `UI_UW_MAIN_CENTER.TGA` | `UI_UW_MAIN_REF.TGA` |
| Heldenwahl Ancaria | `UI_CHAR_CENTER.TGA` | `UI_CHAR_REF.TGA` |
| Heldenwahl Unterwelt | `UI_CHAR_CENTER.TGA` | keines |

Das Original zeigt beim ersten Erscheinen des Addon-Hauptmenüs das Spiegelbild des ersten Spiels (menus.md); nicht nachgebaut. Vorzeichen der Höhendifferenzen in der Normale sind dort offen und hier eigene Wahl. `Vertex` hat kein 1/w, die Texturen des Grunds werden je Dreieck affin abgebildet (bei 63x63 Zellen nicht sichtbar).

## Heldenwahl

**Figurentabelle** bei VA `0x9E3248`, 8 Einträge zu `0x50` Byte, selbst an der Exe gelesen (belegt):

| Platz | Klasse | Item-Typen (+0x04) | Lage (x, y, z), Drehung | Fenster (l, o, b, h) |
|---|---|---|---|---|
| 0 | 2 Gladiator | 1726, 0, 4054 | (-100, -82,5, -59), -30 | 35, 320, 120, 320 |
| 1 | 1 Seraphim | 4008, 0, 4004, 4002, 4007, 4001, 4005, 4006 | (-86,67, -120, -26), -45 | 170, 220, 100, 290 |
| 2 | 9 Dämonin | 1242, 1246, 1220, 1224, 1222, 1221, 1219 | (-40, -92,5, -31), 0 | 300, 230, 120, 290 |
| 3 | 8 Zwerg | 1853, 0, 3009, 3010, 3012, 3011, 3008 | (6,67, -110, -31,3), -45 | 465, 330, 125, 200 |
| 4 | 5 Waldelfe | 0, 1743 | (40, -150, -14,3), -85 | 605, 240, 65, 230 |
| 5 | 3 Kampfmagier | 1716, 0, 0, 0, 3219 | (66,67, -110, -34,3), 45 | 680, 280, 75, 260 |
| 6 | 4 Dunkelelfe | 1865, 1862 | (100, -140, -20,6), -45 | 760, 250, 90, 220 |
| 7 | 6 Vampirin | 1726, 0, 0, 0, 4028 | (93,33, -82,5, -57), 0 | 860, 345, 90, 310 |

Die drei f32 bei `+0x34` (z. B. -80, 90, 40 beim Gladiator) liest laut OpenSacred kein Code. Aufbau der Einträge nach OpenSacred docs/02 §6.8, Werte selbst gelesen.

- **Kamera** (OpenSacred equipment.md, Code `0x6F50B0`, vermutet): Auge 100 vom Ursprung, Neigung -0,0592 rad, Z oben, waagerecht 69,7°, senkrecht 0,75 davon, Nahebene 10. Belegt durch Nachrechnen (Test `ui_figures`): die Füße des Gladiators fallen auf (101, 663), die aller acht Figuren auf ihre Sockel in `GUI_UW_CHAR_01..12` (Bild geprüft). Die Winkel sind nicht seitenrichtig; die Engine rendert deshalb in ein Bild mit dem Seitenverhältnis tan(34,85°)/tan(26,14°) = 1,42 und streckt es auf 4:3.
- **Händigkeit**: die Welt des Originals ist linkshändig (X rechts, Y zur Kamera, Z oben), der Rasterer von `engine/model` rechtshändig. `HeroFigures::render` spiegelt X für die Lage und legt die Kamera in den Modellraum (Drehung um 90° minus Winkel). Die Drehrichtung ist an Bildern der Prüfansicht verglichen: mit Drehung 0 blicken alle Figuren außer der Waldelfe zur Kamera; mit umgekehrtem Vorzeichen zeigt die Waldelfe klar den Rücken und der Gladiator blickt nach außen, mit dem gewählten halb seitlich. Belegt durch Bilder des Originals (Abgleich, Fragen 1 und 2): auch dort steht die Waldelfe mit dem Rücken zur Kamera, die Hand auf der linken Bildseite in der Hüfte; Kampfmagier blickt nach links, Dunkelelf nach rechts, die übrigen zur Kamera, wie in der Engine.
- **Bewegung** je Figur aus dem Platz der Tabelle in equipment.md (Gladiator 3, Seraphim 2, Dämonin 2, Zwerg 13, Waldelfe 8, Kampfmagier 5, Dunkelelfe 22, Vampirin 16), vermutet. Modell der Klasse: Name in `Items.pak` Satz = Klasse (`+0x37`), belegt für alle acht (Test).
- **Erstes Spiel**: `GUI_CHAR_01..12` hat sechs Felsen statt acht Sockel, eine Tabelle dafür gibt es in der Exe 2.28 nicht. Die sechs Klassen des ersten Spiels stehen auf Fußpunkten, die am Bild abgelesen sind (130, 566), (268, 530), (437, 508), (590, 510), (718, 545), (875, 603), Tiefe y = -150 + 0,328 (Zeile - 457) aus den Sockeln der Tabelle angepasst, Drehung wie in der Tabelle: eigene Schätzung, weiter vermutet (kein Bild der Heldenwahl von Sacred 1.0 mit sechs Felsen gefunden, Abgleich Frage 1).
- **Leuchten**: Figuren stehen dunkel, die unter der Maus und die gewählte leuchten (menus.md, gesehen). Das kommt aus dem Licht, nicht aus einer Tönung (`docs/module-model.md`, "Licht der Heldenwahl"). Ein Zielbild je Bild, Software-Rasterer, Höhe höchstens 1080 Pixel.
- **Tafel** (menus.md, dort am Code belegt; Lage hier belegt durch das ungeskalierte Bild des Originals, Abgleich Frage 1: Rahmen, Knopfzeile und Krone decken sich ohne Verschiebung): Füllung schwarz Alpha 159 über (300, 563)-(723, 730), Rahmen um (320, 583)-(703, 710), Trennleiste Zeile 683 ab Spalte 300; Zurück (`UI_NET_BACK`, vermutet) 368..463, Spiel starten (`res:1029`) 560..655 ab Zeile 698, gesperrt bis zur Wahl; Importieren (`UI_IMPORT`) 448..575 ab 646, hier gesperrt; Namensfeld 380..643 x 575..598 mit `UI_DEFAULT_<KLASSE>`, höchstens 63 Zeichen, jedes Zeichen erlaubt (auch `\ / : < > | * ? "` und Umlaute), bei längerem Text steht das Ende da; ein Klick auf eine andere Figur setzt die Vorgabe wieder, Start geht auch mit leerem Namen (laufendes Original, 06.12.2026; bei leerem Namen setzt die Engine die Vorgabe ein); Schwierigkeit als Klappliste 448..575 x 606..642 mit `UI_DIFFICULTY_BRONZE` und `_SILVER` (einem neuen Helden offen).
- **Beschreibung** unter der Maus statt der oberen Tafel: `res:1060` bis `1067` (Gladiator, Seraphim, Dunkelelfe, Waldelfe, Kampfmagier, Vampirin, Dämonin, Zwerg), Kasten 390x150 ab (316, 562), erste Grundlinie 580, Zeilen 20, Farbe (198, 202, 187), markierte Wörter (255, 255, 128), Blocksatz; nicht für die gewählte Figur (menus.md, gesehen). Alle acht Texte und Vorgabenamen sind belegt (Test).
- **Eigene Ergänzung**: oben mittig Klassenname (Text der Klassennummer) und die sechs Grundwerte aus der Heldenvorlage (`Templates/Hero0*.ptx`, Abschnitt `0xC7` @1055) mit den Namen `res:1090` bis `1095` (OpenSacred character.md). Das Original zeigt das nicht (belegt durch die Bilder, Abgleich Frage 1).
- **Ton**: nach einer halben Sekunde auf einer Figur ihre Vorstellung (17000 Gladiator, 18120 Seraphim, 16600 Dunkelelfe, 17370 Waldelfe, 17750 Kampfmagier, 18510 Vampirin, 21219 Dämonin, 21545 Zwerg), beendet beim Verlassen (menus.md, vermutet).

Spiel starten meldet `StartGame` (Klasse, Schwierigkeit, Name) und öffnet den Ladebildschirm.

## Charakterliste (Unterwelt-Feldzug)

`engine/ui/hero_list_screen.cpp`. Der Unterwelt-Feldzug zeigt statt der Klassen die Helden aus `save/hero00.pax` bis `hero07.pax` (Leser `gamedata/hero_save.h`), ohne Spiegelbild im Wasser und ohne Importieren. Im Mehrspieler bleibt die Klassenwahl.

| Was | Wert | Beleg |
|---|---|---|
| Platz n | Datei `heroNN.pax`, Lage, Drehung und Fenster vom Eintrag n der Figurentabelle | OpenSacred underworld.md (`0x70C4A0`, `0x70C7E0`); Zwerg und Dämonin auf 6 und 7 am laufenden Original |
| Figur | Modell der Klasse, Ausrüstung der Übersicht `0xC3`; hell unter der Maus und gewählt | OpenSacred (`0x6F4E60`), Bilder |
| Haltung | nach dem, was die Hände halten: Klasse 8 für eine Waffe in jeder Hand außer Schild, sonst Waffenart (`Weapon.pak +0x1E`) rechts, sonst links (`0x546F80`); Bewegungsplatz 1 + Klasse, Klasse 13 auf 235; Vampirin und Dunkelelfe 14 + Klasse bzw. 236 | OpenSacred motions.md und equipment.md (Tabelle `0x956E40`, `0x6F4C58`); Zwerg mit Platz 235 deckt sich mit dem Bild des Originals |
| Freier Sockel | `UI_SAVE_EMPTY` ("<empty>", wörtlich) in Schrift 3, Mitte (x + b/2, y + h/2 + 17), gelb unter der Maus; Klick wirkungslos | an den Bildern gemessen |
| Schild | (x, y + h - 38, b, 43), schwarz Alpha 159, gewählt `0x7F000068`; Name und "Level: n" in Carolingia 12 | OpenSacred (`0x6F15A0`), Bilder: (760, 432) und (860, 617), 90x43 |
| Farbe je Klasse | 1 `87CEFA`, 2 `E38217`, 3 `6C4CE5`, 4 `A020F0`, 5 `228B22`, 6/7 `B75555`, 8 `00FFFF`, 9 `FF6C00` | selbst gelesen, Exe `0x43C250` (Sprungtabelle `0x43C2AC`) |
| Medaille | Bild 414 + höchste gewonnene Schwierigkeit, `GUI_main_icons.TGA` ab (137, 18) alle 17 Spalten | Bildtabelle selbst gelesen |
| Wahl | ab Stufe 25; darunter nur der rote Hinweis `UI_ADDON_MINREQ`, solange die Maus darauf steht | OpenSacred (`0x70CA30`, `0x70F450`), nicht selbst gesehen |
| Gewählt | Name im Feld nur zum Lesen (Stück 332 statt Wappen), rotes Kreuz (Bild 129, `GUI_main_01.TGA` (165, 172), 16x16) bei (680, 578), Schwierigkeit bis eine über der höchsten gewonnenen (mindestens Silber), Start Game an | Bilder; Bildtabelle selbst gelesen |

Start Game meldet `StartGame` mit der Datei (`hero_file`); die Sitzung baut den Helden aus ihr (`game::HeroCharacter`) und lädt den Unterwelt-Skriptbaum der Klasse, Startplatz und Quests kommen aus dem Startskript (wie im Original, OpenSacred underworld.md "`IMPORT_DO`"). Aus der Datei kommen Stufe, Erfahrung, Gold, Punkte, Fertigkeiten, Kampfkünste, Ausrüstung und Rucksack. Nicht übernommen: Plätze der Kampfkünste in der Leiste, gewählter Waffensatz als Satz, Welt-Zustand `0xCD`, Statistik `0xC4`/`0xCE`, Hardcore. Die Tests `hero_save_*` vergleichen die Attribute mit den Werten, die das Original in die Datei geschrieben hat. Das Statistikfenster zeigt die Fertigkeiten wie das Original mit dem Anteil der Items, erhöhte blau. Angriff und Abwehr weichen noch ab (Zwerg 232 und 169, im Original laut OpenSacred 240 und 179: die Item-Wirkungen 845 und 848 fehlen den Regeln).

## Ladebildschirm

- `PAK/loading0.bmp`, `loading1.bmp` (erstes Spiel), `PAK/LoadingUW00.bmp`, `LoadingUW01.bmp` (Addon): belegt 1024x768, 24 Bit (Test `ui_bmp_loading`, auch `loadgame.bmp`, `savegame.bmp`). Das Ladebild trägt seinen Schriftzug selbst (am Bild gesehen), die Engine schreibt keinen.
- Welches Bild: belegt an der Exe (06.12.2026) und im Orakel (`docs/slice.md`). Beim Programmstart nach den Logos nimmt das Original den Einstellungsschlüssel `GFXSTARTUP`, beim neuen Spiel `GFXLOADING`; beide mit der Vorgabe `PAK\LOADING0.BMP` (Elfe mit Bogen, Logo, "Loading ..."), bei mehreren Einträgen zufällig einen (`0x81884B`, `0x818977`). `PAK\LOADGAME.BMP` (Medaillon) zeigt es nur beim Laden eines Spielstands aus dem laufenden Spiel (`0x61BB89`; Orakel `saves-run/s10`), dort ohne Schrittnamen mit einem durchlaufenden Balken (Füllungen 106 bis 658 Pixel). Beim Laden aus dem Hauptmenü zeigt es dagegen `loading0.bmp` mit den Schritten "Mixloader", "Initgame" und "Loading savegame" bei Füllungen von 44, 67 und 751 Pixeln, also rund 3, 6 und 94,9 Prozent (`saves-run/s16`, `s7-live/loading-*`); die früheren Videos zeigten also das Laden aus dem Spiel. Die Engine nimmt `loading0.bmp` als Vorgabe (`-loading 0`) unabhängig vom Feldzug; `-loading 1` und `2` zeigen die übrigen.
- Balken und Schrittname (`ui/loading_bar.h`), belegt an `dxDriver7_drawLoadingScreen` (`0x6468A0`, GDI): bei (105, 700), 813 x 35, links der gefüllte Teil aus RT_BITMAP 113 der Exe (rot), rechts RT_BITMAP 112 (leer); gefüllte Breite 23 - ftol(Prozent * -7,67), also 23 bis 790 Pixel. Text mit DrawTextA zentriert in (105, 700, 919, 735), Times New Roman, lfHeight 20, Gewicht 400, erst schwarz um (2, 2) versetzt, dann in R 248, G 232, B 165. Die Engine liest die beiden Bilder aus `Sacred.exe` als Daten (`assets/pe_resource.h`) und zeichnet den Text mit denselben GDI-Aufrufen. Schritte beim Programmstart (`0x816E4F` bis `0x8170E2`): leer 0, TypeManager 30, TextureLoader 50, still TextureManager 60, Fonts 70, Balancing 80, Ready 100 (Zustand `startup` im Ablauf). Gegen das Orakel: außerhalb des Schriftzugs 0 abweichende Pixel (`ui_startup_loading_vs_oracle`); den Schriftzug zeichnet Wine mit einer Ersatzschrift, dieser Vergleich wartet auf den XP-Testrechner.
- Ränder breiter Schirme wie bei den Menüs (unscharfes Abbild).
