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

// The light over the world of one frame.
struct WorldLight {
    std::vector<LightSource> lights;  // those that reach into the picture, the hero's last
    int night = 0;
    bool dungeon = false;

    bool dark() const { return dungeon || night > 0; }
    // 0xFFRRGGBB at a point in world pixels, white by day.
    uint32_t at(double wx, double wy) const;
};
WorldLight world_light(const game::View& v, game::GameSession& s, const std::vector<LightSource>& statics,
                       int minute_of_day);

// Legt Nacht oder Verliesdunkel über die fertige Welt. statics: die Quellen aus WorldScene::lights(); das Licht des
// Helden kommt hier dazu. Am Tag draußen geschieht nichts.
void draw_world_light(Renderer& r, const game::View& v, game::GameSession& s, const std::vector<LightSource>& statics,
                      int minute_of_day);
void draw_world_light(Renderer& r, const game::View& v, const WorldLight& light);

}  // namespace sacred::scene
