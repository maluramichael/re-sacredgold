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

// half: halbe Kantenlänge in Modelleinheiten; (fx, fy, height): Fußpunkt wie beim Modell.
void draw_health_ring(Renderer& r, const game::View& v, double fx, double fy, double height, float half,
                      const game::Combat::HealthRing& ring, const TextureLookup& lookup, TexturePages& pages);

}  // namespace sacred::scene
