#pragma once
// Übersichtskarte (UI_WND_OVERVIEWMAP, cUI_OverviewMap; docs/module-hud.md "Karten"): die kleine Karte über dem
// Spiel, solange Tab oder die mittlere Maustaste gehalten ist. 700 x 525 bei (162, 120), der Held in der Mitte, der
// Boden durchscheinend, Kriegsnebel, Quests, Kreaturen, die Kompassmarken am Rand und die Schwierigkeit. Sie nimmt
// keinen Klick und hält das Spiel nicht an.
#include "gfx/types.h"

namespace sacred {
class Ui;
}

namespace sacred::hud {

class HudImages;
class MapTextures;
struct MapScene;

// map_alpha: Einstellung MINIMAP_ALPHA (0..254), fog_opaque: EXPLOREMAP.
void draw_overview_map(Ui& ui, const HudImages& img, MapTextures& tex, const MapScene& scene, int map_alpha,
                       bool fog_opaque);
// Minikarte (Engine, Einstellung minimap, Karte 3350): dieselbe Karte halb so groß oben rechts, immer zu sehen.
void draw_minimap(Ui& ui, const HudImages& img, MapTextures& tex, const MapScene& scene, bool fog_opaque);
// Alpha des Bodens: 255 - map_alpha, mindestens 96.
int overview_alpha(int map_alpha);
// Lage des Pfeils einer Kompassmarke am Rand (Mitte, virtuell) für die Richtung (Ziel minus Held in Welteinheiten);
// image: 234 oben, 235 unten, 236 links, 237 rechts. false ohne Richtung.
bool overview_arrow(double dx, double dy, float& x, float& y, int& image);

}  // namespace sacred::hud
