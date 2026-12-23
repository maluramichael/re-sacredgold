#pragma once
// Lage der Spieloberfläche in virtuellen Pixeln der 1024x768-Fläche (Paket hud, docs/module-hud.md "Layout").
// Reine Rechnung ohne Renderer, getestet in tests/test_hud.cpp.
//
// Herkunft: OpenSacred docs/re/interface.md (Leiste, Bildnisspalte; dort am Code der GOG-Exe 2.28 belegt und an
// Bildern des Originals in 1024x768 gemessen), inventory.md (Inventar 0, 388, 640 x 256; Ausrüstung 656, 388,
// 256 x 256; Plätze je Klasse), character.md (Statistikfenster 656, 0, 256 x 388). Übernommen, also vermutet,
// wo docs/module-hud.md nicht "belegt" sagt.
//
// Verankerung (eigene Festlegung für breite und hohe Schirme): jede Gruppe bleibt an ihrem Rand, statt mit dem
// mittigen 4:3-Rechteck zu wandern. Leiste unten mittig, Bildnisspalte oben rechts, Rucksack unten links,
// Statistik und Ausrüstung als eine Spalte oben rechts (unten verankert schöbe sich die Ausrüstung bei einer
// Fläche, die höher als der Schirm ist, unter die Statistik, und bei einer niedrigeren risse ein Spalt auf).
// In 1024x768 deckt sich alles mit dem Original.
#include <cstdint>

#include "gfx/types.h"
#include "gfx/viewport.h"

namespace sacred::hud {

enum class Panel : uint8_t { Bar, Column, Backpack, Equipment, Stats, Merchant, Book };
Anchor panel_anchor(Panel p);

// Bildschirmpunkt (Maus) in virtuelle Koordinaten der Gruppe (Umkehrung von UiScale::place mit ihrem Anker).
void to_panel(const UiScale& us, Panel p, float sx, float sy, float& vx, float& vy);
// Mittelpunkt eines virtuellen Rechtecks der Gruppe auf dem Bildschirm (Testskript, Tests).
void panel_center(const UiScale& us, Panel p, const RectF& v, float& sx, float& sy);
bool panel_contains(const UiScale& us, Panel p, const RectF& v, float sx, float sy);

// ---- Leiste (cUI_Taskbar2, Fenster 0, 676, 1024 x 92) ------------------------------------------------------
// Plätze je Seite nach der Stufe (Tabelle 0x95703C): 1 unter 2, 2 ab 2, 3 ab 8, 4 ab 16, 5 ab 30.
int bar_slots(int level);
// Waffenplatz i < n links: (394 + 66 (i - n), 691), 64 x 64; Kunstplatz rechts: (640 + 66 i, 691).
RectF weapon_slot(int i, int n);
RectF art_slot(int i);
enum class BarButton : uint8_t { Inventory, Options, Map, Book, Collect, Count };
RectF bar_button(BarButton b);
// Bild (oben, gedrückt) eines Knopfs: Inventar 87/88, Optionen 89/90, Karte 91/92, Buch 93/94, Einsammeln 134/135.
int bar_button_image(BarButton b, bool down);
// Tooltip-Text des Knopfs (global.res-Zahl): 9907, 9908, 9910, 9911, 9909.
uint32_t bar_button_text(BarButton b);
// Gürtel: fünf Flaschen zu 32 x 32 bei (435, 667), (465, 653), (497, 649), (530, 653), (560, 667).
RectF potion_slot(int k);
// Bild der gefüllten Flasche k (176 rot, 179 lila, 177 blau, 178 grün, 180 gelb), leer 175.
int potion_image(int k, bool filled);
// Fläche, die die Maus von der Welt fernhält: x 384 - 80 n bis 640 + 80 n, y 676 bis 768.
RectF bar_mouse_area(int n);
constexpr float kDiscX = 513, kDiscY = 710.5f, kDiscW = 110, kDiscH = 55;  // Tag-und-Nacht-Scheibe
constexpr float kCompassX = 512, kCompassY = 710;                          // Nadel 101 dreht hier
const RectF kHousing{397, 680, 231, 87};                                   // Bild 11
// Schiene: Enden 5 bei (362 - 66 n, 747) und 8 bei (570 + 64 n, 747), Mittelstücke dazwischen.
struct RailPiece {
    int image;
    float x, y;
};
// Stücke der Schiene in Zeichenreihenfolge; seed wählt die Mittelstücke (das Original würfelt mit rand()).
int rail_pieces(int n, uint32_t seed, RailPiece* out, int max);

// ---- Bildnisspalte (cUI_Mercenary, Fenster 932, 0, 92 x 676), Eintrag des Helden ---------------------------
const RectF kRing{932, 16, 96, 108};       // Bilder 42 grau über 41 rot
const RectF kPortrait{941, 34, 64, 74};    // 64 x 71 auf 64 x 74 gestreckt
const RectF kExpFrame{940, 122, 73, 10};   // Bild 66
const RectF kExpFill{940, 124, 73, 6};     // Bild 67, Breite floor(73 e)
const RectF kPointsPlus{898, 10, 34, 34};  // Bild 81
const RectF kBonusPlus{1000, 34, 16, 16};  // Bild 110
// Zeilen des grauen Rings über dem roten: g = floor((108 - 11)(1 - f) + 11), f Anteil des Lebens.
int ring_grey_rows(float health_share);
// Breite der Erfahrungsfüllung: floor(73 e), e Anteil der Stufe.
int exp_fill_width(float level_share);

// ---- Inventar (cUI_Inventory3 bei 0, 388, 640 x 256; Raster bei 0, 392, Zellen 32) --------------------------
const RectF kBackpackWindow{0, 388, 640, 256};
constexpr float kGridX = 0, kGridY = 392, kCell = 32;
RectF grid_cell(int x, int y);
// Zelle unter dem virtuellen Punkt (Gruppe Backpack), false außerhalb (x0 < x < x0 + 32 W wie 0x5D9D60).
bool grid_cell_at(float vx, float vy, int& cx, int& cy);
// Versatz des gehaltenen Gegenstands (0x655580): 8 w bei gerader Breite, 16 w - 16 bei ungerader; die Zelle
// eines Klicks ist die unter dem Zeiger weniger diesem Versatz.
float held_offset(int cells);
const RectF kSortButton{-2, 642, 34, 34};  // (−2, 254) im Fenster, Bild 71
// The four controls of the combos page (0x6BFCF0: (32, 32), (320, 32), (32, 140), (320, 140) in the page).
inline RectF combo_control(int i) {
    return RectF{kBackpackWindow.x + (i % 2 ? 320.0f : 32.0f), kBackpackWindow.y + (i / 2 ? 140.0f : 32.0f), 64, 64};
}

// ---- Ausrüstung (cUI_Equipment bei 656, 388, 256 x 256) --------------------------------------------------------
const RectF kEquipmentWindow{656, 388, 256, 256};
// Rahmen des Platzes (rules::EquipSlot) für die Klasse in Bildschirmkoordinaten, w = 0 wenn die Klasse ihn nicht
// hat; Hände (12, 13) und Pferd (18) haben keinen (Waffen liegen in den Waffensätzen der Leiste).
RectF equip_slot(int hero_class, int slot);
// Bild des Rahmens (146 Helm ... 1611 Kanone).
int equip_slot_image(int hero_class, int slot);
// Text des leeren Platzes (UI_SLOT_HELMET ...), Name des Textschlüssels.
const char* equip_slot_text(int slot);

// ---- Statistik (cUI_StatisticsChar bei 656, 0, 256 x 388) ----------------------------------------------------
const RectF kStatsWindow{656, 0, 256, 388};
const RectF kStatsClose{898, 10, 34, 33};  // (242, 10) im Fenster, Bild 132
// Zeilen (Grundlinien im Fenster): Name 24, Liste ab 67/69 in 19er-Schritten, Erfahrung 181, nächste Stufe 200,
// Leben 222, bis zur Stufe 241, A 264, D 283, Waffe 306, Künste 325, Widerstand 344, Gold 365.
constexpr float kStatsRowName = 24, kStatsRowList = 67, kStatsStep = 19, kStatsRowXp = 181, kStatsRowNext = 200,
                kStatsRowHealth = 222, kStatsRowToNext = 241, kStatsRowA = 264, kStatsRowD = 283, kStatsRowWeapon = 306,
                kStatsRowArts = 325, kStatsRowResist = 344, kStatsRowGold = 365;
// Die acht "+" der Liste bei (232, 72 + 19 i) im Fenster, 16 x 16, Bild 110 (0x6AC470, 0x6AC310).
constexpr int kStatsPlusCount = 8;
inline RectF stats_plus(int i) {
    return RectF{kStatsWindow.x + 232, 72 + kStatsStep * float(i), 16, 16};
}

}  // namespace sacred::hud
