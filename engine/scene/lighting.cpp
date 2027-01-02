#include "scene/lighting.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "game/arts.h"
#include "game/clock.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"

namespace sacred::scene {
namespace {

// Settings.cfg NIGHT_DARKNESS 50 als Bruchteil mal 64 (0x418895, 0x4188BC).
constexpr double kDarkness = 32.0;
// Fackeln in der Hand, TORCH_SMALL_ON und TORCH_LARGE_ON (OpenSacred docs/re/daynight.md).
constexpr uint32_t kTorchSmall = 0x1600, kTorchLarge = 0x1601;
// Weite der Gitterzellen in Weltpixeln: etwa der Eckenabstand der Bodenrauten, an dem das Original das Licht rechnet.
constexpr double kGridStep = 24.0;

}  // namespace

int light_level(const std::vector<LightSource>& lights, double wx, double wy) {
    int level = kDarkLevel;
    const int x = int(wx), y = int(wy);
    for (const LightSource& l : lights) {
        const int dy = int(l.y) - y;
        if (std::abs(dy) > l.radius) continue;
        const int dx = int(l.x) - x;
        const int reach = l.radius - int(std::sqrt(double(dx) * dx + double(dy) * dy));
        if (reach <= 0) continue;
        level += (std::min)(reach, 255 - kDarkLevel);
        if (level >= 255) return 255;
    }
    return level;
}

uint32_t light_colour(int level, int night, bool dungeon) {
    if (dungeon) {
        const uint32_t g = uint32_t(level * 0.75 + 64.0);
        return 0xff000000u | g << 16 | g << 8 | g;
    }
    const auto channel = [night](double ramp) { return uint32_t((std::min)(255, int(ramp) + 255 - night)); };
    const uint32_t red = channel(level * 0.25 + kDarkness + 64.0);
    const uint32_t blue = channel(level / 3.0 + kDarkness + 64.0);
    return 0xff000000u | red << 16 | red << 8 | blue;
}

int hero_light_radius(int hero_class, bool torch, int night, bool dungeon) {
    if (dungeon) return torch ? 300 : 200;
    if (night <= 0) return 700;
    int r = 1000 - night * 700 / 255;
    if (hero_class == 5 || hero_class == 7) r *= 2;  // Waldelfe, Vampirin bei Nacht
    if (torch) r += r / 2;
    return r;
}

WorldLight world_light(const game::View& v, game::GameSession& s, const std::vector<LightSource>& statics,
                       int minute_of_day) {
    WorldLight light;
    const game::Hero& h = s.game().hero();
    const game::SectorData* sector = s.store().peek(h.cell_x() / kSectorCells, h.cell_y() / kSectorCells);
    light.dungeon = sector && sector->ls.sector.dungeon;
    light.night = game::night_level(minute_of_day);
    if (!light.dark()) return light;

    bool torch = false;
    int hero_class = 0;
    if (s.has_character()) {
        hero_class = s.character().hero_class();
        if (s.has_combat() && s.combat().arts().night_form()) hero_class = rules::kVampiressNight;
        for (uint32_t type : s.character().inventory().worn_types())
            torch = torch || type == kTorchSmall || type == kTorchLarge;
    }
    // Nur die Quellen, die ins Bild reichen.
    const double x0 = v.world_x(0), x1 = v.world_x(v.width), y0 = v.world_y(0), y1 = v.world_y(v.height);
    std::vector<LightSource>& lights = light.lights;
    for (const LightSource& l : statics)
        if (l.x + l.radius >= x0 && l.x - l.radius <= x1 && l.y + l.radius >= y0 && l.y - l.radius <= y1)
            lights.push_back(l);
    const double lift = s.game().hero_height() * game::kModelPixels * game::kViewCos;
    const int radius = hero_light_radius(hero_class, torch, light.night, light.dungeon);
    const float bonus = s.has_character() ? s.character().block().effects.light : 0;
    lights.push_back({game::units_to_px_x(h.x, h.y), game::units_to_px_y(h.x, h.y) - lift,
                      int(radius + double(radius) * bonus * 0.01f)});
    if (const int glow = s.has_combat() ? s.combat().arts().art_light() : 0)  // art 20
        lights.push_back({lights.back().x, lights.back().y, glow});
    return light;
}

uint32_t WorldLight::at(double wx, double wy) const {
    return dark() ? light_colour(light_level(lights, wx, wy), night, dungeon) : 0xFFFFFFFFu;
}

void draw_world_light(Renderer& r, const game::View& v, const WorldLight& light) {
    if (!light.dark()) return;
    const float step = float((std::max)(12.0, kGridStep * v.zoom));
    const int nx = int(std::ceil(float(v.width) / step)), ny = int(std::ceil(float(v.height) / step));
    std::vector<uint32_t> above(size_t(nx) + 1), below(size_t(nx) + 1);
    const auto row = [&](int j, std::vector<uint32_t>& out) {
        for (int i = 0; i <= nx; ++i) out[size_t(i)] = light.at(v.world_x(i * step), v.world_y(j * step));
    };
    std::vector<Vertex> tri;
    tri.reserve(size_t(nx) * ny * 6);
    row(0, above);
    for (int j = 0; j < ny; ++j) {
        row(j + 1, below);
        const float top = j * step, bottom = top + step;
        for (int i = 0; i < nx; ++i) {
            const float left = i * step, right = left + step;
            const Vertex a{left, top, 0, 0, 0, above[size_t(i)]}, b{right, top, 0, 0, 0, above[size_t(i) + 1]};
            const Vertex c{left, bottom, 0, 0, 0, below[size_t(i)]}, d{right, bottom, 0, 0, 0, below[size_t(i) + 1]};
            for (const Vertex& p : {a, b, c, b, d, c}) tri.push_back(p);
        }
        above.swap(below);
    }
    r.set_alpha_test(false);
    r.draw_triangles(0, tri.data(), int(tri.size()), BlendMode::Multiply, DepthMode::Off);
}

void draw_world_light(Renderer& r, const game::View& v, game::GameSession& s, const std::vector<LightSource>& statics,
                      int minute_of_day) {
    draw_world_light(r, v, world_light(v, s, statics, minute_of_day));
}

}  // namespace sacred::scene
