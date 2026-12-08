#pragma once
// Lichtquellen, Nacht und Verliesdunkel (#3713, docs/module-game.md "Lichtquellen und Verliesdunkel"). Die Farbe
// eines Punkts nach 0x41B510: Lichtstufe 32 plus je Quelle in Reichweite Radius minus Abstand (0x41D860), höchstens
// 255; daraus bei Nacht die blaugraue, im Verlies die graue Rampe (0x4188BC bis 0x41894D).
#include <cstdint>
#include <vector>

#include "game/game.h"
#include "gfx/renderer.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::scene {

struct LightSource {
    double x = 0, y = 0;  // Weltpixel
    int radius = 0;
};

constexpr int kDarkLevel = 32;  // Lichtstufe fern jeder Quelle

int light_level(const std::vector<LightSource>& lights, double wx, double wy);
// 0xFFRRGGBB, mit dem die Welt dort multipliziert wird. night: Stufe der Nacht (game::night_level).
uint32_t light_colour(int level, int night, bool dungeon);
// Radius des Lichts um den Helden (0x54A7B0).
int hero_light_radius(int hero_class, bool torch, int night, bool dungeon);

// Legt Nacht oder Verliesdunkel über die fertige Welt. statics: die Quellen aus WorldScene::lights(); das Licht des
// Helden kommt hier dazu. Am Tag draußen geschieht nichts.
void draw_world_light(Renderer& r, const game::View& v, game::GameSession& s, const std::vector<LightSource>& statics,
                      int minute_of_day);

}  // namespace sacred::scene
