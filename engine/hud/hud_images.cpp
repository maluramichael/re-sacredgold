#include "hud/hud_images.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "assets/texture.h"
#include "core/log.h"
#include "gfx/renderer.h"
#include "rules/arts.h"
#include "ui/ui.h"

namespace sacred::hud {
namespace {

// Einträge der Interface-Bildtabelle (VA 0x9ECEB0 + 0x54 * Nummer), am 05.12.2026 an der GOG-Exe 2.28 gelesen.
// Werte unverändert (links, oben, rechts, unten einschließlich). Zuordnung nach OpenSacred docs/re/interface.md,
// inventory.md, character.md.
const HudPiece kPieces[] = {
    // Leiste (interface.md "The bar")
    {5, "GUI_main_03.TGA", 0, 56, 102, 75},       // Schiene links, Ende
    {6, "GUI_main_03.TGA", 0, 76, 99, 93},        // Schiene links, Mitte A
    {7, "GUI_main_03.TGA", 0, 94, 99, 110},       // Schiene links, Mitte B
    {8, "GUI_main_03.TGA", 0, 111, 104, 130},     // Schiene rechts, Ende
    {9, "GUI_main_03.TGA", 0, 131, 99, 149},      // Schiene rechts, Mitte A
    {10, "GUI_main_03.TGA", 0, 150, 99, 168},     // Schiene rechts, Mitte B
    {11, "GUI_main_03.TGA", 0, 169, 230, 255},    // Gehäuse der Scheibe
    {101, "GUI_main_01.TGA", 0, 169, 17, 226},    // Kompassnadel
    {102, "GUI_main_01.TGA", 19, 169, 82, 232},   // Ring dunkel
    {103, "GUI_main_01.TGA", 83, 169, 146, 232},  // Ring gold (gewählt)
    {87, "GUI_main_01.TGA", 102, 0, 135, 33},     // Inventar
    {88, "GUI_main_01.TGA", 102, 34, 135, 67},    // Inventar gedrückt
    {89, "GUI_main_01.TGA", 136, 0, 169, 33},     // Optionen
    {90, "GUI_main_01.TGA", 136, 34, 169, 67},
    {91, "GUI_main_01.TGA", 170, 0, 203, 33},  // Karte
    {92, "GUI_main_01.TGA", 170, 34, 203, 67},
    {93, "GUI_main_01.TGA", 204, 0, 237, 33},  // Buch
    {94, "GUI_main_01.TGA", 204, 34, 237, 67},
    {134, "GUI_main_01.TGA", 184, 230, 219, 255},  // Einsammeln
    {135, "GUI_main_01.TGA", 220, 230, 255, 255},
    {81, "GUI_main_01.TGA", 0, 0, 33, 33},         // Punkte "+"
    {110, "GUI_main_01.TGA", 240, 0, 255, 15},     // kleines "+"
    {132, "GUI_main_01.TGA", 222, 151, 255, 183},  // Schließen (Statistik)
    {108, "GUI_main_01.TGA", 0, 126, 94, 168},     // Reiter
    {57, "GUI_main_02.TGA", 218, 0, 255, 36},      // Ecke des Händlerfensters
    // Schmiedefenster (0x6A4F30) und Knopf des Zwergs (0x6BAC80)
    {14, "GUI_main_03.TGA", 192, 0, 223, 4},
    {56, "GUI_main_02.TGA", 218, 37, 255, 73},
    {169, "GUI_main_05.TGA", 0, 0, 95, 159},
    {249, "GUI_main_10.TGA", 60, 190, 120, 249},
    {250, "GUI_main_10.TGA", 124, 190, 184, 249},
    {251, "GUI_main_10.TGA", 222, 1, 234, 21},
    // Combat master (0x6D2DF0, 0x6D49A0): step ring, symbol and rune slots, button, arrows, his portraits
    {202, "GUI_main_06.TGA", 128, 68, 191, 131},
    {246, "GUI_main_10.TGA", 128, 0, 216, 87},
    {247, "GUI_main_10.TGA", 128, 88, 216, 175},
    {253, "GUI_main_11.TGA", 61, 0, 121, 59},
    {255, "GUI_main_11.TGA", 183, 0, 243, 59},
    {357, "GUI_main_15.TGA", 0, 89, 50, 147},
    {358, "GUI_main_15.TGA", 52, 89, 103, 147},
    {833, "GUI_portraitX01.TGA", 0, 128, 95, 255},
    {256, "GUI_main_11.TGA", 0, 0, 60, 59},
    {258, "GUI_main_11.TGA", 122, 0, 182, 59},
    {259, "GUI_main_11.TGA", 0, 120, 60, 179},
    {260, "GUI_main_11.TGA", 61, 120, 121, 179},
    {261, "GUI_main_11.TGA", 122, 120, 182, 179},
    {1606, "GUI_main_11.TGA", 183, 120, 243, 179},
    {1607, "GUI_main_11.TGA", 224, 191, 255, 221},
    {1608, "GUI_main_11.TGA", 224, 224, 255, 255},
    {1609, "GUI_main_11.TGA", 191, 74, 222, 105},
    {839, "GUI_portraitX03.TGA", 0, 0, 95, 127},  // Bildnisse der Schmiede
    {896, "GUI_portraitX17.TGA", 96, 0, 191, 127},
    {1058, "GUI_portraitX57.TGA", 96, 128, 191, 255},
    {1120, "GUI_portraitX73.TGA", 96, 0, 191, 127},
    {1656, "GUI_portrait_UW_X10.TGA", 0, 128, 95, 255},
    {1672, "GUI_portrait_UW_X14.TGA", 0, 128, 95, 255},
    {1683, "GUI_portrait_UW_X17.TGA", 96, 0, 191, 127},
    {1739, "GUI_portrait_UW_X31.TGA", 96, 0, 191, 127},
    // Bildnisse der Händler (96 x 128) und das Ersatzbild 900
    {838, "GUI_portraitX02.TGA", 96, 128, 191, 255},
    {900, "GUI_portraitX18.TGA", 96, 0, 191, 127},
    {935, "GUI_portraitX27.TGA", 0, 0, 95, 127},
    {981, "GUI_portraitX38.TGA", 0, 128, 95, 255},
    {1026, "GUI_portraitX49.TGA", 96, 128, 191, 255},
    {1059, "GUI_portraitX58.TGA", 0, 0, 95, 127},
    {1621, "GUI_portrait_UW_X01.TGA", 96, 128, 191, 255},
    {1659, "GUI_portrait_UW_X11.TGA", 96, 0, 191, 127},
    {1666, "GUI_portrait_UW_X13.TGA", 0, 0, 95, 127},
    {1684, "GUI_portrait_UW_X17.TGA", 0, 128, 95, 255},
    // Bildnisse der Pferdehändler (Typen 652 bis 656, 279, 288; docs/module-horses.md): je vier 96 x 128 in einem Bild
    // GUI_portraitXnn, Nummer 839 + 4 (nn - 3) + Viertel (links oben, rechts oben, links unten, rechts unten).
    {843, "GUI_portraitX04.TGA", 0, 0, 95, 127},
    {848, "GUI_portraitX05.TGA", 96, 0, 191, 127},
    {849, "GUI_portraitX05.TGA", 0, 128, 95, 255},
    {850, "GUI_portraitX05.TGA", 96, 128, 191, 255},
    {917, "GUI_portraitX22.TGA", 0, 128, 95, 255},
    {921, "GUI_portraitX23.TGA", 0, 128, 95, 255},
    {175, "GUI_main_05.TGA", 195, 65, 226, 96},    // Gürtel: leere Flasche
    {176, "GUI_main_05.TGA", 129, 65, 160, 96},    // rot
    {177, "GUI_main_05.TGA", 129, 98, 160, 129},   // blau
    {178, "GUI_main_05.TGA", 129, 131, 160, 162},  // grün
    {179, "GUI_main_05.TGA", 129, 164, 160, 195},  // lila
    {180, "GUI_main_05.TGA", 129, 197, 160, 228},  // gelb
    {205, "GUI_main_06.TGA", 192, 240, 208, 255},  // Schadensarten: physisch, Feuer, Magie, Gift
    {206, "GUI_main_06.TGA", 208, 240, 224, 255},
    {207, "GUI_main_06.TGA", 224, 240, 240, 255},
    {208, "GUI_main_06.TGA", 240, 240, 255, 255},
    {209, "GUI_main_06.TGA", 192, 204, 208, 219},  // dieselben gerahmt (Widerstände)
    {210, "GUI_main_06.TGA", 208, 204, 224, 219},
    {211, "GUI_main_06.TGA", 224, 204, 240, 219},
    {212, "GUI_main_06.TGA", 240, 204, 255, 219},
    {479, "GUI_spell01.TGA", 192, 192, 255, 255},  // Kunstplatz leer, gewählt
    {515, "GUI_spell03.TGA", 192, 192, 255, 255},  // Waffenplatz gewählt
    {533, "GUI_spell04.TGA", 192, 192, 255, 255},  // grün (Zeiger hält Kunst)
    {635, "GUI_spell10.TGA", 192, 192, 255, 255},  // Platz nicht gewählt
    // Bildnisspalte (interface.md "The portraits' column")
    {41, "GUI_main_02.TGA", 0, 0, 95, 107},      // Ring rot (Leben)
    {42, "GUI_main_02.TGA", 96, 0, 191, 107},    // Ring grau
    {66, "GUI_main_02.TGA", 74, 123, 146, 132},  // Erfahrung: Rahmen
    {67, "GUI_main_02.TGA", 0, 119, 73, 125},    // Erfahrung: Füllung
    {1255, "GUI_PORTRAIT00.TGA", 0, 0, 63, 70},
    {1256, "GUI_PORTRAIT00.TGA", 64, 0, 127, 70},
    {1257, "GUI_PORTRAIT00.TGA", 128, 0, 191, 70},
    {1259, "GUI_PORTRAIT00.TGA", 0, 71, 63, 141},
    {1260, "GUI_PORTRAIT00.TGA", 64, 71, 127, 141},
    {1261, "GUI_PORTRAIT00.TGA", 128, 71, 192, 141},
    {1437, "GUI_PORTRAIT15.TGA", 128, 0, 191, 70},
    {1438, "GUI_PORTRAIT15.TGA", 192, 0, 255, 70},
    // Rahmen der Fenster und des Tooltips (inventory.md §2, §4, character.md, interface.md "The tooltip")
    {3, "GUI_main_03.TGA", 64, 0, 127, 17},
    {12, "GUI_main_03.TGA", 100, 146, 163, 166},
    {13, "GUI_main_03.TGA", 173, 151, 236, 168},
    {15, "GUI_main_03.TGA", 128, 0, 191, 17},
    {16, "GUI_main_03.TGA", 128, 18, 191, 38},
    {17, "GUI_main_03.TGA", 128, 39, 191, 58},
    {18, "GUI_main_03.TGA", 128, 59, 191, 77},
    {19, "GUI_main_03.TGA", 128, 78, 191, 99},
    {20, "GUI_main_03.TGA", 128, 100, 191, 111},
    {21, "GUI_main_03.TGA", 224, 0, 255, 5},
    {22, "GUI_main_03.TGA", 192, 6, 255, 16},
    {23, "GUI_main_03.TGA", 192, 17, 255, 38},
    {24, "GUI_main_03.TGA", 192, 39, 255, 57},
    {25, "GUI_main_03.TGA", 192, 58, 255, 77},
    {26, "GUI_main_03.TGA", 192, 78, 255, 98},
    {27, "GUI_main_03.TGA", 192, 99, 255, 116},
    {28, "GUI_main_03.TGA", 240, 117, 255, 148},
    {29, "GUI_main_03.TGA", 224, 117, 239, 148},
    {30, "GUI_main_03.TGA", 198, 117, 223, 148},
    {31, "GUI_main_03.TGA", 168, 117, 197, 148},
    {32, "GUI_main_03.TGA", 240, 149, 255, 164},
    {33, "GUI_main_03.TGA", 240, 165, 255, 178},
    {34, "GUI_main_03.TGA", 120, 112, 125, 143},
    {52, "GUI_main_02.TGA", 144, 219, 150, 255},
    {53, "GUI_main_02.TGA", 134, 219, 143, 255},
    {54, "GUI_main_02.TGA", 82, 198, 119, 217},
    {55, "GUI_main_02.TGA", 114, 180, 151, 197},
    {71, "GUI_main_02.TGA", 188, 124, 221, 157},  // Sortieren
    // Inventar und Ausrüstung (inventory.md §3, §4)
    {165, "GUI_main_04.TGA", 64, 192, 95, 223},    // Grund einer Zelle
    {146, "GUI_main_04.TGA", 64, 0, 127, 63},      // Helm
    {147, "GUI_main_04.TGA", 64, 64, 127, 159},    // Rüstung
    {148, "GUI_main_04.TGA", 128, 96, 191, 159},   // Gürtel 64 x 64
    {149, "GUI_main_04.TGA", 192, 0, 255, 31},     // Gürtel 64 x 32
    {150, "GUI_main_04.TGA", 0, 192, 63, 255},     // Stiefel
    {151, "GUI_main_04.TGA", 64, 160, 127, 191},   // Handschuhe
    {152, "GUI_main_04.TGA", 0, 64, 63, 127},      // Arme
    {153, "GUI_main_04.TGA", 160, 64, 191, 95},    // Amulett
    {155, "GUI_main_04.TGA", 128, 64, 159, 95},    // Ring
    {162, "GUI_main_04.TGA", 128, 0, 191, 63},     // Schulter
    {163, "GUI_main_04.TGA", 0, 128, 63, 191},     // Beinschienen
    {164, "GUI_main_04.TGA", 160, 160, 255, 255},  // Flügel
    {1611, "GUI_main_17.TGA", 1, 1, 64, 96},       // Kanone des Zwergs
    {376, "GUI_main_ornament.TGA", 0, 0, 255, 255},
    {380, "GUI_main_ornament1.TGA", 0, 0, 255, 255},
    {393, "GUI_main_icons.TGA", 1, 35, 8, 42},  // Sockel leer: Bronze, Silber, Gold
    {394, "GUI_main_icons.TGA", 10, 35, 17, 42},
    {395, "GUI_main_icons.TGA", 19, 35, 26, 42},
    {1604, "GUI_main_11.TGA", 0, 234, 202, 254},  // Kopfleiste Attribute
    {1605, "GUI_main_11.TGA", 0, 211, 202, 231},  // Kopfleiste Fertigkeiten
    // Karten (maps.md; am 08.12.2026 an der Exe gelesen): Orte, Kompassnadeln, Questzeichen, Ornament, Knöpfe,
    // Randpfeile und Rahmen der Weltkarte
    {125, "GUI_main_01.TGA", 97, 89, 127, 120},
    {126, "GUI_main_01.TGA", 99, 123, 122, 147},
    {136, "GUI_main_01.TGA", 133, 137, 149, 152},
    {137, "GUI_main_01.TGA", 133, 121, 149, 136},
    {138, "GUI_main_01.TGA", 191, 156, 212, 173},
    {139, "GUI_main_01.TGA", 195, 179, 208, 189},
    {228, "GUI_main_07.TGA", 176, 91, 255, 155},
    {229, "GUI_main_07.TGA", 176, 191, 255, 255},
    {230, "GUI_main_07.TGA", 176, 56, 209, 89},
    {231, "GUI_main_07.TGA", 210, 56, 243, 89},
    {232, "GUI_main_07.TGA", 188, 156, 221, 189},
    {233, "GUI_main_07.TGA", 222, 156, 255, 189},
    {234, "GUI_main_07.TGA", 128, 0, 140, 26},
    {235, "GUI_main_07.TGA", 142, 0, 154, 26},
    {236, "GUI_main_07.TGA", 159, 0, 184, 13},
    {237, "GUI_main_07.TGA", 186, 0, 211, 13},
    {310, "GUI_main_12.TGA", 148, 223, 188, 254},
    {311, "GUI_main_12.TGA", 190, 178, 221, 221},
    {312, "GUI_main_12.TGA", 173, 223, 148, 254},
    {313, "GUI_main_12.TGA", 190, 209, 221, 178},
    {318, "GUI_main_12.TGA", 148, 178, 188, 221},
    {319, "GUI_main_12.TGA", 188, 178, 148, 221},
    {320, "GUI_main_12.TGA", 148, 221, 188, 178},
    {321, "GUI_main_12.TGA", 188, 221, 148, 178},
#include "hud/art_pieces.inc"
    // The symbols of the four combos (read in the GOG exe 2.28 at 0x9ECEB0): grey, pale, vivid.
    {801, "GUI_combo01.TGA", 0, 128, 63, 191},
    {802, "GUI_combo01.TGA", 0, 64, 63, 127},
    {803, "GUI_combo01.TGA", 0, 0, 63, 63},
    {804, "GUI_combo01.TGA", 64, 128, 127, 191},
    {805, "GUI_combo01.TGA", 64, 64, 127, 127},
    {806, "GUI_combo01.TGA", 64, 0, 127, 63},
    {807, "GUI_combo01.TGA", 128, 128, 191, 191},
    {808, "GUI_combo01.TGA", 128, 64, 191, 127},
    {809, "GUI_combo01.TGA", 128, 0, 191, 63},
    {810, "GUI_combo01.TGA", 192, 128, 255, 191},
    {811, "GUI_combo01.TGA", 192, 64, 255, 127},
    {812, "GUI_combo01.TGA", 192, 0, 255, 64},
    // Kunstseite des Inventars (0x9ECEB0): Rahmen der Symbole (174) und die Hintergründe der Klassen (1487 bis 1510),
    // am 21.12.2026 selbst an der GOG-Exe 2.28 gelesen.
    {174, "GUI_main_05.TGA", 192, 192, 255, 255},
    {1487, "GUI_HERO_SERA1.TGA", 0, 0, 255, 255},
    {1488, "GUI_HERO_SERA2.TGA", 0, 0, 255, 255},
    {1489, "GUI_HERO_SERA3.TGA", 0, 0, 128, 255},
    {1490, "GUI_HERO_GLAD1.TGA", 0, 0, 255, 255},
    {1491, "GUI_HERO_GLAD2.TGA", 0, 0, 255, 255},
    {1492, "GUI_HERO_GLAD3.TGA", 0, 0, 128, 255},
    {1493, "GUI_HERO_MAGE1.TGA", 0, 0, 255, 255},
    {1494, "GUI_HERO_MAGE2.TGA", 0, 0, 255, 255},
    {1495, "GUI_HERO_MAGE3.TGA", 0, 0, 128, 255},
    {1496, "GUI_HERO_DELF1.TGA", 0, 0, 255, 255},
    {1497, "GUI_HERO_DELF2.TGA", 0, 0, 255, 255},
    {1498, "GUI_HERO_DELF3.TGA", 0, 0, 128, 255},
    {1499, "GUI_HERO_WELF1.TGA", 0, 0, 255, 255},
    {1500, "GUI_HERO_WELF2.TGA", 0, 0, 255, 255},
    {1501, "GUI_HERO_WELF3.TGA", 0, 0, 128, 255},
    {1502, "GUI_HERO_VAMP1.TGA", 0, 0, 255, 255},
    {1503, "GUI_HERO_VAMP2.TGA", 0, 0, 255, 255},
    {1504, "GUI_HERO_VAMP3.TGA", 0, 0, 128, 255},
    {1505, "GUI_HERO_DAE1.TGA", 0, 0, 255, 255},
    {1506, "GUI_HERO_DAE2.TGA", 0, 0, 255, 255},
    {1507, "GUI_HERO_DAE3.TGA", 0, 0, 128, 255},
    {1508, "GUI_HERO_DWA1.TGA", 0, 0, 255, 255},
    {1509, "GUI_HERO_DWA2.TGA", 0, 0, 255, 255},
    {1510, "GUI_HERO_DWA3.TGA", 0, 0, 128, 255},
    // Questbuch (quest_book.cpp), am 08.12.2026 an der GOG-Exe gelesen: Schließen, Zierleiste, Pfeile, Zeichen der
    // Einträge, Lesezeichen, Pergament und Reiter.
    {359, "GUI_main_15.TGA", 1, 149, 34, 182},
    {238, "GUI_main_08.TGA", 0, 0, 150, 24},
    {239, "GUI_main_08.TGA", 0, 28, 150, 51},
    {1170, "GUI_book_x3.TGA", 0, 192, 31, 223},
    {1171, "GUI_book_x3.TGA", 0, 224, 31, 255},
    {1172, "GUI_book_x3.TGA", 32, 192, 63, 223},
    {1173, "GUI_book_x3.TGA", 32, 224, 63, 255},
    {1174, "GUI_book_x3.TGA", 80, 192, 95, 207},
    {1175, "GUI_book_x3.TGA", 80, 208, 95, 223},
    {1176, "GUI_book_x3.TGA", 80, 224, 95, 239},
    {1178, "GUI_book_x3.TGA", 64, 208, 79, 223},
    {1179, "GUI_book_x3.TGA", 64, 224, 79, 239},
    {1180, "GUI_book_x3.TGA", 64, 240, 79, 255},
    {1181, "GUI_book_x4.TGA", 0, 0, 63, 63},
    {1182, "GUI_book_x4.TGA", 64, 0, 127, 63},
    {1183, "GUI_book_x4.TGA", 128, 0, 191, 63},
    {1184, "GUI_book_x4.TGA", 192, 0, 255, 63},
    {1185, "GUI_book_x4.TGA", 0, 64, 63, 127},
    {1186, "GUI_book_x4.TGA", 64, 64, 127, 127},
    {1187, "GUI_book_x4.TGA", 128, 64, 191, 127},
    {1188, "GUI_book_x4.TGA", 192, 64, 255, 127},
    {1189, "GUI_book_x4.TGA", 0, 128, 63, 191},
    {1190, "GUI_book_x4.TGA", 64, 128, 127, 191},
    {1195, "GUI_book_x4.TGA", 128, 192, 191, 255},
    {1196, "GUI_book_x4.TGA", 192, 192, 255, 255},
    {1201, "GUI_book_x5.TGA", 0, 64, 63, 127},
    {1202, "GUI_book_x5.TGA", 64, 64, 127, 127},
    {1203, "GUI_book_x5.TGA", 128, 64, 191, 127},
    {1204, "GUI_book_x5.TGA", 192, 64, 255, 127},
    {1205, "GUI_book_x5.TGA", 0, 128, 63, 191},
    {1207, "GUI_book_x5.TGA", 128, 128, 191, 191},
    {1208, "GUI_book_x5.TGA", 192, 128, 255, 191},
    {1209, "GUI_book_x5.TGA", 0, 192, 63, 255},
    {1210, "GUI_book_x5.TGA", 64, 192, 127, 255},
    {1212, "GUI_book_x5.TGA", 192, 192, 255, 255},
    {1229, "GUI_book_x7.TGA", 0, 0, 63, 63},
    {1230, "GUI_book_x7.TGA", 64, 0, 127, 63},
    {1233, "GUI_book_x7.TGA", 0, 64, 63, 127},
    {1234, "GUI_book_x7.TGA", 64, 64, 127, 127},
    {1447, "GUI_BOOK_SHEET1A.TGA", 0, 0, 255, 255},
    {1448, "GUI_BOOK_SHEET1B.TGA", 0, 0, 255, 255},
    {1449, "GUI_BOOK_SHEET1C.TGA", 0, 0, 127, 255},
    {1450, "GUI_BOOK_SHEET1C.TGA", 128, 0, 255, 255},
    {1451, "GUI_BOOK_SHEET2A.TGA", 0, 0, 255, 255},
    {1452, "GUI_BOOK_SHEET2B.TGA", 0, 0, 255, 255},
    {1453, "GUI_BOOK_SHEET2C.TGA", 0, 0, 127, 255},
    {1454, "GUI_BOOK_SHEET2C.TGA", 128, 0, 255, 255},
    {1463, "GUI_BOOK_TABS.TGA", 0, 0, 63, 101},
    {1464, "GUI_BOOK_TABS.TGA", 64, 0, 127, 101},
    {1465, "GUI_BOOK_TABS.TGA", 128, 0, 191, 101},
    {1466, "GUI_BOOK_TABS.TGA", 192, 0, 255, 101},
    {1467, "GUI_BOOK_TABS.TGA", 0, 153, 63, 255},
    {1468, "GUI_BOOK_TABS.TGA", 64, 153, 127, 255},
    {1469, "GUI_BOOK_TABS.TGA", 128, 153, 191, 255},
    {1470, "GUI_BOOK_TABS.TGA", 192, 153, 255, 255},
    {1472, "GUI_BOOK_TABS2.TGA", 64, 0, 127, 101},
    {1473, "GUI_BOOK_TABS2.TGA", 128, 0, 191, 101},
};

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

struct Quad {
    float u0, v0, u1, v1;
};

// Texturkoordinaten eines Stücks wie das Original (interface.md "The images' table at run time"):
// links/256 .. (rechts + 1)/256, bei gespiegelten Einträgen die Seiten vertauscht.
Quad piece_uv(const HudPiece& p, uint8_t flip) {
    const float l = std::min(p.l, p.r), r = std::max(p.l, p.r) + 1;
    const float t = std::min(p.t, p.b), b = std::min(256.0f, std::max(p.t, p.b) + 1);
    Quad q{l / 256.0f, t / 256.0f, r / 256.0f, b / 256.0f};
    const bool fx = (p.r < p.l) != ((flip & kFlipX) != 0);
    const bool fy = (p.b < p.t) != ((flip & kFlipY) != 0);
    if (fx) std::swap(q.u0, q.u1);
    if (fy) std::swap(q.v0, q.v1);
    return q;
}

void put(Vertex& v, float x, float y, float u, float vv, uint32_t c) {
    v.x = x;
    v.y = y;
    v.z = 0;
    v.u = u;
    v.v = vv;
    v.color = c;
}

void draw_uv(Ui& ui, TextureId tex, const RectF& s, const Quad& q, uint32_t color, BlendMode blend) {
    Renderer* r = ui.renderer();
    if (!r || !tex) return;
    Vertex v[6];
    put(v[0], s.x, s.y, q.u0, q.v0, color);
    put(v[1], s.x + s.w, s.y, q.u1, q.v0, color);
    put(v[2], s.x + s.w, s.y + s.h, q.u1, q.v1, color);
    v[3] = v[0];
    v[4] = v[2];
    put(v[5], s.x, s.y + s.h, q.u0, q.v1, color);
    r->draw_triangles(tex, v, 6, blend, DepthMode::Off);
}

}  // namespace

const HudPiece* hud_piece(int index) {
    for (const HudPiece& p : kPieces)
        if (p.index == index) return &p;
    return nullptr;
}

const HudPiece* hud_pieces(size_t* count) {
    if (count) *count = sizeof(kPieces) / sizeof(kPieces[0]);
    return kPieces;
}

ArtImages art_images(uint32_t kind, uint32_t id) {
    // Die Bildnummern stehen in den beiden Tabellen der Kunst (rules/arts.h).
    if (kind == 1) {
        if (const rules::SpellRecord* r = rules::known_spell(int(id)))
            return {r->images[0], r->images[1], r->images[2]};
    } else if (kind == 2) {
        if (const rules::WeaponArtRecord* r = rules::known_weapon_art(int(id)))
            return {r->images[0], r->images[1], r->images[2]};
    }
    return {};
}

ArtImages combo_images(int index) {
    const auto first = uint16_t(801 + 3 * index);
    return {first, uint16_t(first + 1), uint16_t(first + 2)};
}

std::string combo_symbol(int index) {
    return "UI_COMBO" + std::to_string(index + 1) + ".TGA";
}

int portrait_image(int hero_class) {
    switch (hero_class) {
        case 1:
            return 1255;
        case 2:
            return 1257;
        case 3:
            return 1256;
        case 4:
            return 1260;
        case 5:
            return 1261;
        case 6:
        case 7:
            return 1259;
        case 8:
            return 1438;
        case 9:
            return 1437;
        default:
            return 0;
    }
}

int merchant_portrait(int creature_type) {
    // Fälle von 0x4345C0 für die Typen, die in den Skripten die Händlermarke tragen; 900 ist der Rückfall.
    switch (creature_type) {
        case 87:
            return 1059;
        case 177:
            return 1621;
        case 227:
            return 1666;
        case 239:
            return 1659;
        case 242:
            return 1684;
        case 321:
            return 981;
        case 645:
            return 838;
        case 658:
            return 935;
        case 692:
            return 1026;
        default:
            return 900;
    }
}

TalkIconImage talk_icon_image(int icon) {
    constexpr uint32_t kYellow = 0xFFFFFF00u, kDark = 0xFF3F3F3Fu, kRed = 0xFFFF0000u;
    if (icon < 0 || icon == 8 || icon == 13 || icon == 126 || (icon >= 0x40 && icon <= 0x83)) return {};
    switch (icon) {
        case 0:
            return {"NPC_DIALOG_01.TGA", kYellow};  // "?!"
        case 1:
            return {"NPC_DIALOG_02.TGA", kYellow};  // "!"
        case 4:
            return {"NPC_DIALOG_05.TGA", kYellow};
        case 5:
            return {"NPC_DIALOG_07.TGA", kYellow};
        case 10:
            return {"NPC_DIALOG_01.TGA", kDark};
        case 11:
            return {"NPC_DIALOG_02.TGA", kDark};
        case 14:
            return {"NPC_DIALOG_05.TGA", kDark};
        case 15:
            return {"NPC_DIALOG_07.TGA", kDark};
        case 0x20:
            return {"NPC_DIALOG_SMITH.TGA", kYellow};
        case 0x21:
        case 0x23:
            return {"NPC_DIALOG_TRADER.TGA", kYellow};
        case 0x22:
            return {"NPC_DIALOG_COMBO.TGA", kYellow};
        default:
            return {"NPC_DIALOG_02.TGA", kRed};
    }
}

uint32_t talk_icon_pulse(double seconds, uint32_t creature_id) {
    const double ms = std::floor(seconds * 1000.0) + 100.0 * double(creature_id);
    const uint32_t g = uint32_t((std::sin(ms * 0.005) + 1.0) * 127.0) & 255u;
    return 0xFF000000u | g << 16 | g << 8 | g;
}

void HudImages::load(const TextureArchive& tex, Renderer& r) {
    auto add = [&](const std::string& name) {
        const std::string key = upper(name);
        if (atlases_.count(key)) return;
        const int i = tex.find(key);
        TextureId id = 0;
        if (i >= 0) id = r.create_texture(tex.decode(uint32_t(i)));
        if (!id) {
            ++missing_;
            log_line("Oberfläche: Textur %s fehlt", key.c_str());
        }
        atlases_[key] = id;
    };
    for (const HudPiece& p : kPieces) add(p.atlas);
    for (int icon = 0; icon < 0x24; ++icon)
        if (const char* t = talk_icon_image(icon).texture) add(t);
    for (int i = 1; i <= 6; ++i) add("GUI_BOOK_BASE" + std::to_string(i) + ".TGA");
    add("GUI_BOOK_CIRCLE.TGA");
    add(kDayNightDisc);
    add(kDayNightAlpha);
    add(kMouseMain);
    for (int i = 1; i <= 4; ++i) add(combo_symbol(i - 1));
    for (int i = 1; i <= 3; ++i) add("GUI_HERO_COMBO" + std::to_string(i) + ".TGA");
}

void HudImages::release(Renderer& r) {
    for (auto& kv : atlases_)
        if (kv.second) r.destroy_texture(kv.second);
    atlases_.clear();
}

TextureId HudImages::atlas(const std::string& name) const {
    auto it = atlases_.find(upper(name));
    return it == atlases_.end() ? 0 : it->second;
}

void draw_piece(Ui& ui, const HudImages& img, int index, RectF dst, Anchor a, uint32_t color, BlendMode blend,
                uint8_t flip) {
    const HudPiece* p = hud_piece(index);
    if (!p || !ui.renderer()) return;
    if (dst.w <= 0) dst.w = p->width();
    if (dst.h <= 0) dst.h = p->height();
    draw_uv(ui, img.atlas(p->atlas), ui.scale().place(dst, a), piece_uv(*p, flip), color, blend);
}

void draw_piece_part(Ui& ui, const HudImages& img, int index, float sx, float sy, float sw, float sh, RectF dst,
                     Anchor a, uint32_t color) {
    const HudPiece* p = hud_piece(index);
    if (!p || !ui.renderer() || sw <= 0 || sh <= 0) return;
    const float l = std::min(p->l, p->r), t = std::min(p->t, p->b);
    const Quad q{(l + sx) / 256.0f, (t + sy) / 256.0f, (l + sx + sw) / 256.0f, (t + sy + sh) / 256.0f};
    draw_uv(ui, img.atlas(p->atlas), ui.scale().place(dst, a), q, color, BlendMode::Alpha);
}

void draw_piece_rotated(Ui& ui, const HudImages& img, int index, float cx, float cy, float angle, Anchor a,
                        uint32_t color, float crop_w) {
    const HudPiece* p = hud_piece(index);
    if (!p || !ui.renderer()) return;
    const float cw = crop_w > 0 && crop_w < p->width() ? crop_w : p->width();
    const float hw = cw * 0.5f, hh = p->height() * 0.5f;
    const float c = std::cos(angle), s = std::sin(angle);
    const float lx[4] = {-hw, hw, hw, -hw}, ly[4] = {-hh, -hh, hh, hh};
    float x[4], y[4];
    for (int i = 0; i < 4; ++i) {
        x[i] = cx + lx[i] * c - ly[i] * s;
        y[i] = cy + lx[i] * s + ly[i] * c;
    }
    Quad q = piece_uv(*p, kFlipNone);
    q.u1 = q.u0 + (q.u1 - q.u0) * cw / p->width();  // nur die ersten cw Spalten
    const UiScale& us = ui.scale();
    Vertex v[6];
    const float u[4] = {q.u0, q.u1, q.u1, q.u0}, vv[4] = {q.v0, q.v0, q.v1, q.v1};
    Vertex corner[4];
    for (int i = 0; i < 4; ++i) {
        const RectF sp = us.place(RectF{x[i], y[i], 0, 0}, a);
        put(corner[i], sp.x, sp.y, u[i], vv[i], color);
    }
    v[0] = corner[0];
    v[1] = corner[1];
    v[2] = corner[2];
    v[3] = corner[0];
    v[4] = corner[2];
    v[5] = corner[3];
    ui.renderer()->draw_triangles(img.atlas(p->atlas), v, 6, BlendMode::Alpha, DepthMode::Off);
}

void draw_texture_quad(Ui& ui, TextureId tex, const float (&x)[4], const float (&y)[4], Anchor a, uint32_t color,
                       BlendMode blend) {
    if (!ui.renderer() || !tex) return;
    const float u[4] = {0, 1, 1, 0}, vv[4] = {0, 0, 1, 1};
    Vertex corner[4];
    for (int i = 0; i < 4; ++i) {
        const RectF sp = ui.scale().place(RectF{x[i], y[i], 0, 0}, a);
        put(corner[i], sp.x, sp.y, u[i], vv[i], color);
    }
    Vertex v[6] = {corner[0], corner[1], corner[2], corner[0], corner[2], corner[3]};
    ui.renderer()->draw_triangles(tex, v, 6, blend, DepthMode::Off);
}

void fill_rect(Ui& ui, RectF dst, Anchor a, uint32_t color) {
    if (ui.renderer()) ui.renderer()->fill_rect(ui.scale().place(dst, a), color);
}

namespace {
constexpr int kBarPiece = 22;  // 64 x 11
}

void draw_bar_h(Ui& ui, const HudImages& img, const RectF& bar, Anchor a) {
    const float h = kBarThick;
    for (int i = 0; float(i) * 64.0f < bar.w; ++i) {
        const float d = float(i) * 64.0f, w = std::min(64.0f, bar.w - d);
        draw_piece_part(ui, img, kBarPiece, 0, 0, w, h, RectF{bar.x + d, bar.y - h * 0.5f, w, h}, a);
    }
}

void draw_bar_v(Ui& ui, const HudImages& img, const RectF& bar, Anchor a) {
    constexpr float kHalfPi = 1.57079633f;
    for (int i = 0; float(i) * 64.0f < bar.h; ++i) {
        const float d = float(i) * 64.0f, w = std::min(64.0f, bar.h - d);
        draw_piece_rotated(ui, img, kBarPiece, bar.x, bar.y + d + w * 0.5f, kHalfPi, a, 0xffffffffu, w);
    }
}

void draw_tab(Ui& ui, const HudImages& img, const RectF& r, const Tab& tab) {
    constexpr float kPillMid = 14.0f;   // Mitte der Pille im Bild 108 (95 x 43, die Pille füllt die oberen 28 Zeilen)
    constexpr float kPillCaps = 28.0f;  // Rundungen links und rechts, die der Text freilässt
    draw_piece(ui, img, 108, RectF{r.x, r.y, r.w, 43}, tab.anchor, tab.active ? 0xffffffffu : 0xb0909090u);
    const float base = std::floor(r.y + kPillMid + ui.cap_height(tab.style) * 0.5f + 0.5f);
    ui.text_fit(tab.label, tab.style,
                TextSlot{r.x + r.w * 0.5f, base, r.w - kPillCaps, TextAlign::Center, 1.0f, tab.anchor});
}

}  // namespace sacred::hud
