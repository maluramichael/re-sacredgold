#pragma once
// Seite "Kampfkünste" des Inventars (docs/module-hud.md "Reiter des Inventars"): hinter dem zweiten Reiter liegen die
// Künste und Zauber der Klasse auf festen Plätzen über drei Hintergrundbildern, gelernte kräftig, die übrigen grau.
// Plätze und Bilder nach OpenSacred docs/re/arts.md "The spells page" (am Code der GOG-Exe 2.28 gelesen und im Original
// gesehen; die Bildtabelle 1487 bis 1510 und 174 selbst an der Exe gelesen), kein Code übernommen.
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"

namespace sacred::hud {

// Ein Platz der Seite: Kunst und obere linke Ecke relativ zur Seite (0, 0 ist die Ecke des Inventars).
struct ArtSpot {
    uint16_t id = 0;
    float x = 0, y = 0;
};
constexpr float kArtIcon = 64;

// Plätze der Seite für die Klasse (1 Seraphim ... 9 Dämonin). night: die Vampirin in der Nachtform (die ersten acht
// Plätze zeigen dann ihre Nachtkünste).
std::vector<ArtSpot> art_page_spots(int hero_class, bool night);
// Erstes der drei Hintergrundbilder (256, 256 und 129 Pixel breit), 0 ohne.
int art_page_background(int hero_class);
// Tönung der Hintergründe (die Waldelfe etwas kräftiger).
uint32_t art_page_tint(int hero_class);
// Bilder der Kunst (Zauber oder Waffenkunst, die Nummern sind getrennt); {0, 0, 0} für unbekannte.
ArtImages art_page_images(uint16_t id);
// Bei Tag oder Nacht nicht zu machen (nur die Vampirin: Tagformen 1022 bis 1028 gerade, Nachtformen sonst, arts.md).
bool art_refused(int hero_class, uint16_t id, bool night);
// Platz unter dem Punkt (Seitenkoordinaten) oder nullptr.
const ArtSpot* art_spot_at(const std::vector<ArtSpot>& spots, float x, float y);

// Ziele des Testskripts für Reiter und Seite: tab:N (Lage wie zuletzt gerechnet), sort, spot:ID (Mitte des Platzes der
// Kunst in Tag- oder Nachtanordnung). false, wenn es das Ziel nicht gibt.
bool page_target(const std::string& name, const UiScale& us, int hero_class, float& sx, float& sy);

}  // namespace sacred::hud
