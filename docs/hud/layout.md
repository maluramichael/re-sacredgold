# Layout, Töne und hohe Auflösungen

Teil von [module-hud.md](../module-hud.md).

## Layout

Alle Lagen in virtuellen Pixeln der 1024 x 768-Fläche, dort deckungsgleich mit dem Original. Auf anderen Schirmen bleibt jede Gruppe an ihrem Rand (eigene Festlegung): Leiste `Anchor::Bottom`, Bildnisspalte und Statistik `Anchor::TopRight`, Rucksack `Anchor::BottomLeft`, Ausrüstung `Anchor::TopRight` (eine Spalte mit der Statistik: unten verankert schob sie sich bei Faktor 2 auf 1440 Zeilen unter die Gold-Zeile, Test `hud_layout_no_overlap`). Maßstab wie die Menüs (`fe_->ui_scale`, Einstellung `ui_scale` in `sacred.ini`).

| Teil | Lage | Herkunft |
|---|---|---|
| Plätze je Seite | 1, 2 ab Stufe 2, 3 ab 8, 4 ab 16, 5 ab 30 (`0x95703C`) | interface.md; Test |
| Waffenplatz i | (394 + 66 (i - n), 691), 64 x 64; Grund 515 gewählt, 635 sonst; Ring 103 gewählt, 102 sonst | interface.md, dort gemessen; belegt durch das Bild des Originals (VRN2OlSrp4s, Stufe 2: zwei Plätze an derselben Stelle) |
| Kunstplatz i | (640 + 66 i, 691); Platz 0 mit dem kräftigen Bild der ersten Kunst der Vorlage (Waffenkunst vor Zauber), sonst 479 bzw. 635 | interface.md; welche Kunst im Platz liegt, ist vermutet (die Plätze stehen in `0xCA` hinter dem Raster, nicht gelesen) |
| Schiene | Enden 5 bei (362 - 66 n, 747) und 8 bei (570 + 64 n, 747), Mittelstücke 6/7 links bis 397, 9/10 rechts ab 570 + 64 n - 64 | interface.md; Wahl der Mittelstücke mit eigenem Zufall statt `rand()` |
| Gehäuse 11 | (397, 680), 231 x 87 | interface.md, gemessen |
| Scheibe | Viereck ±27,5 gedreht um Minuten · 0,004363323, als Ellipse 110 x 55 um (513, 710,5), Runenring darüber ungedreht | interface.md; Uhr: `game/clock.h`, Start 08:00, 24 Spielsekunden je Sekunde (übernommen, daynight.md) |
| Knöpfe | Inventar (399, 705), Optionen (434, 729), Karte (558, 729), Buch (594, 705) zu 34 x 34; Einsammeln (496, 743) 36 x 26; gedrückt das Bild darunter | interface.md, gemessen |
| Gürtel | (435, 667), (465, 653), (497, 649), (530, 653), (560, 667), 32 x 32 | interface.md, gemessen |
| Kompassnadel 101 | dreht um (512, 710) zur neuesten offenen Hauptquest: φ = atan2(dx − dy, −(dx + dy)) mit der Richtung vom Helden zum Ziel in Welteinheiten | interface.md "The compass" (`0x6E3F70`), am Start gegen das Orakel (Novizin, Nadel deckungsgleich) |
| "+" der Boni | Bild 110 bei (1000, 34), 16 x 16 | interface.md, im Orakel am Start zu sehen; seine Liste fehlt |
| Mausfläche der Leiste | x 384 - 80 n bis 640 + 80 n, y 676 bis 768 | interface.md |
| Lebensring | (932, 16), 96 x 108; grau 42 über die oberen g = floor(97 (1 - f) + 11) Zeilen, darunter rot 41 | interface.md, gemessen; Test |
| Bildnis | (941, 34), 64 x 71 auf 64 x 74 gestreckt; 1255 Seraphim, 1257 Gladiator, 1256 Kampfmagier, 1260 Dunkelelf, 1261 Waldelfe, 1259 Vampirin, 1438 Zwerg, 1437 Dämonin | interface.md (`0x435D30`); Bildnummern selbst in der Tabelle geprüft |
| Erfahrung | Rahmen 66 bei (940, 122) 73 x 10, Füllung 67 bei (940, 124), Breite floor(73 e) | interface.md, gemessen |
| Inventar | Fenster (0, 388) 640 x 256, Raster ab (0, 392), Zellen 32, Grund 165, Tönung Alpha `0x40`: Gegenstand blau, frei grün, Tausch lila, passt nicht oder nicht benutzbar rot | inventory.md §2 und §3 |
| Reiter | Bild 108 über dem Fenster, Breite Text + 44, mindestens 128 | inventory.md §2; Höhe der Reiter geschätzt; klickbar seit 21.12.2026 (Karte 5569) |
| Ausrüstung | Fenster (656, 388) 256 x 256, Ornament 376 mit Alpha `0x9F`, Rahmen je Platz (146 Helm ... 164 Flügel, 1611 Kanone) an den Ecken der Tabelle in inventory.md §4; Rahmen weiß, mit gehaltenem Gegenstand grün oder rot | inventory.md §4 |
| Statistik | Fenster (656, 0) 256 x 388, Grund 376 und 380 mit `0x9FFFFFFF`, Schließen 132 bei (242, 10), Kopfleiste 1605/1604 bei (9, 49), Trennlinien `0xFFAC8A67` bei 48, 222, 263, 305, 365, Zeilen bei 24, 67/69 + 19 i, 181, 200, 222, 241, 264, 283, 306, 325, 344, 365 | character.md; Grundlinie je Zeile (Oberkante + 15) geschätzt, belegt durch das Bild des Originals (Zeilen decken sich) |
| Tooltip | Grund schwarz Alpha 0,5, Rand 21/34/55, Zeilen zu 20 Pixeln ab 4 Pixel innen, 16 Pixel vom Schirmrand; Gegenstand rechts neben seinem Rechteck, Knopftexte mittig 20 über dem Knopf | interface.md "The tooltip" |
| Mauszeiger | `MOUSE_MAIN.TGA` 64 x 64 bei Maßstab 1, Spitze am Punkt; mit gehaltenem Gegenstand dessen Bild mittig am Zeiger, ohne Pfeil | cursor.md, inventory.md §6; Windows-Zeiger im Spiel ausgeblendet |

Tasten: I öffnet und schließt Inventar, Ausrüstung und Statistik zusammen (inventory.md §1); C nur die Statistik (eigene Ergänzung, das Original hat keine Taste dafür); Esc schließt zuerst offene Fenster, erst dann öffnet es das Esc-Menü (eigene Festlegung nach der Reihenfolge des Originals für das Hilfefenster, interface.md "The help screen"); Leertaste trinkt einen Heiltrank (inventory.md §7). Der Knopf Optionen öffnet das Esc-Menü; Der Knopf Buch öffnet das Questbuch; The map button opens the world map. Collect (default A) sends the hero to nearby loot using `pickup_auto` (0x4EC330, 0x4EC560).

## Töne der Oberfläche

`HudFrame::sounds`, gespielt in `app/game_shell.cpp` (übernommen, `sound.md` "Items, gold and levels" und "(14, 2)", dort am Original mitgeschnitten):

| Anlass | Ton |
|---|---|
| Gegenstand ins Raster oder in einen Platz gelegt | nach Kategorie (`put_sound`): Stoff 7116, Ring 7007, Trank 7019, Schild 7115, Schlüssel 7114, Buch 7107, Helm 7113, Amulett 7020, sonst Metall 7005 |
| Waffensatz nehmen oder belegen | 7005 |
| Heiltrank getrunken | 7003, 7001 oder 7008 (Original: `rand() % 3`, `0x5CAA60`), dann 7006 |
| Knopf der Leiste | 7000 |
| Inventar von Hand geöffnet | 7112 |

Aufnehmen an den Zeiger ist im Original stumm, hier ebenso. Fehlt: Ton beim vergeblichen Ablegen (7004), die übrigen Fensterseiten.

## Minikarte (Engine, Karte 3350)

Kein Teil des Originals: Einstellung `minimap` (Vorgabe 0, internes Menü Reiter Spiel, Launcher), nie im Original-Modus. `draw_minimap` (`engine/hud/overview_map.cpp`) zeichnet mit der Lupe der Übersichtskarte (`draw_lens`, halber Maßstab) ein Fenster 208 x 156 bei (800, 112) oben rechts unter dem Porträt: Boden aus `MINIMAP<x><y>`, Kriegsnebel, Kreaturen, Questzeichen ohne Titel, Held in der Mitte. Verdeckt, solange Übersichts- oder Weltkarte, Inventar oder Questbuch offen sind. Klicks gehen durch auf die Welt. Zoomstufen und andere Lagen gibt es nicht.

## Hohe Auflösungen (15.12.2026, #4012)

Belegt: Das Original kennt im Spiel nur 1024 x 768 (`docs/plan.md`; in der Exe findet eine Suche nach den Wortpaaren 800 x 600, 1280 x 1024, 1600 x 1200 und 1920 x 1080 keine Modustabelle, die Treffer bei 1024 x 768 sind Bitmap-Köpfe von Bildpuffern). Bei großen Schirmen gibt es also kein Original-Bild; Soll ist das 1024 x 768-Bild, mit dem Faktor der Oberfläche vergrößert, ohne dass sich Fenster überdecken.

Gemessen bei 2560 x 1440 (Faktor 2, ganzzahlig) gegen die Engine bei 1024 x 768 und das Original-Bild `hud-inventory-darkelf-1024x768.jpg`: Das Inventar zeigt den Rucksack ohne dichten Grund, Rahmen oben und unten, die senkrechte Zierleiste bei x 640 (bei Faktor 2 die Bildmitte) und gestufte Randstücke oben; das ist im Original-Bild genauso. Die Schrift wird in der Zielgröße gerastert, nicht gestreckt. Behoben: die Ausrüstung hing unten rechts und schob sich bei Faktor 2 auf 1440 Zeilen (1536 virtuelle Zeilen) unter die Gold-Zeile der Statistik (Helm- und Schulterplatz verdeckt), bei 1280 x 1024 klaffte ein Spalt. Jetzt hängen Statistik und Ausrüstung beide oben rechts (Test `hud_layout_no_overlap`, neun Auflösungen).

### Eigene Oberfläche bei großen Schirmen (Karte #4012, 15.12.2026, Abweichung vom Original gewollt)

- Vorgabe `ui_scale` 1,5 (Höchstfaktor, `UiSettings::ui_scale`): bei 1920 x 1080 bleibt es beim Einpassen (1,41), ab 2560 x 1440 gilt 1,5. Die Einstellung bleibt änderbar (auto, 1x, 1,5x, 2x oder ein Wert in `sacred.ini`). `make_ui_scale` rundet im ganzzahligen Modus nicht mehr über den Höchstfaktor.
- Rahmen: Rucksack, Ausrüstung und Statistik haben rundum eine glatte Leiste (`draw_window_frame`, `draw_bar_h`, `draw_bar_v`, Bild 22 in gleichen Stücken, senkrecht um 90 Grad gedreht) und einen dunklen Grund (Alpha 0xB4) hinter den Bildern. Die versetzten Randstücke des Originals (22 bis 27, 3, 13 bis 19) und die senkrechte Zierleiste (28 bis 33) werden im Rucksack nicht mehr gezeichnet; die Statistik behält ihre Kopfleiste, die Seiten sind jetzt dieselben Leisten und gehen in die der Ausrüstung über.
- Texte in Knöpfen und Reitern: `Ui::text_fit` setzt Text in eine Breite (erst ohne zusätzliche Laufweite, dann bis 60 % kleiner, `Ui::fitted`, Test `ui_text_fit`). Reiter (`draw_tab`, Bild 108: Rucksack, Händler) setzen die Grundlinie auf die Mitte der Pille (vorher stand sie auf ihrer Unterkante und lief in die Leiste), der Rucksack-Reiter wird um den Text 44 breiter statt 24. Ebenso Knöpfe (`draw_button`, Auswahl), Pferdefenster, Ja/Nein des Händlers und das interne Menü (Reiter, Zeilen, Werte).
- Nicht geprüft: deutsche Texte im Bild (kein deutsches Spielverzeichnis hier), nur der Messtest mit langen Wörtern.
