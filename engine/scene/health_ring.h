#pragma once
// Lebensring unter einer Figur (OpenSacred fight.md "The health rings", 0x599910): flach am Boden, unter Schatten und
// Modell; Füllung bis zum Lebensanteil (texture.pak 682), darüber der Rahmen (683).
#include "game/combat.h"
#include "game/coords.h"
#include "game/game.h"
#include "gfx/renderer.h"
#include "model/render.h"
#include "scene/texture_pages.h"

namespace sacred::scene {

// Fußpunkt (fx, fy, height) wie beim Modell; half: halbe Kantenlänge in Modelleinheiten.
struct RingSpot {
    const game::View& view;
    double fx, fy, height;
    float half;
};
struct RingArt {
    const TextureLookup& lookup;
    TexturePages& pages;
};
void draw_health_ring(Renderer& r, const RingSpot& at, const game::Combat::HealthRing& ring, const RingArt& art);

}  // namespace sacred::scene
