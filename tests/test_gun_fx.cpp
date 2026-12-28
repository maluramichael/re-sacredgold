// The fires of the Dwarf's gun arts (engine/scene/gun_fx.h): the layers of the muzzle fires 1017 and 1018, the impact
// 1020 with its crater, and the events of the arts 1086 and 1087 they come from.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "art_fixture.h"
#include "gfx/soft_renderer.h"
#include "scene/gun_fx.h"
#include "world/world.h"

namespace {

using Kind = game::GunShot::Kind;
enum class Part : uint8_t { Fires, Craters };

bool about(double a, double b, double by = 0.01) {
    return std::fabs(a - b) <= by;
}

size_t all_sparks(const scene::GunFx& fx) {
    return fx.sparks(0) + fx.sparks(1) + fx.sparks(2) + fx.sparks(3);
}

// Seconds until the effect is over, at most `limit`.
double lasts(scene::GunFx& fx, double limit) {
    double t = 0;
    for (; t < limit && fx.any(); t += kDt) fx.update(kDt);
    return t;
}

size_t count(const std::vector<game::GunShot>& all, Kind kind) {
    return size_t(std::count_if(all.begin(), all.end(), [&](const game::GunShot& s) { return s.kind == kind; }));
}

size_t lit_pixels(const Image& img) {
    size_t n = 0;
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) n += (img.at(x, y) & 0xFFFFFFu) != 0 ? 1 : 0;
    return n;
}

}  // namespace

SACRED_TEST(gun_fx_muzzle) {
    scene::GunFx fx;
    fx.fire({}, {{0, 0, 50}, {1, 0, 0}});
    for (int i = 0; i < 9; ++i) fx.update(kDt);
    check(all_sparks(fx) > 100 && all_sparks(fx) <= 150,
          "muzzle: 0.15 s at one particle a millisecond, alive " + std::to_string(all_sparks(fx)));
    check(fx.sparks(1) > fx.sparks(2) && fx.sparks(2) > 0, "muzzle: most are sparks, a few fires, " +
                                                               std::to_string(fx.sparks(1)) + " and " +
                                                               std::to_string(fx.sparks(2)));
    for (int i = 0; i < 18; ++i) fx.update(kDt);
    check(fx.sparks(3) == 0 && fx.sparks(1) > 0, "muzzle: the streaks are gone after 0.2 s, the sparks hang");
    const double t = 27 * kDt + lasts(fx, 5);
    check(!fx.any() && t < 2.8, "muzzle: the last smoke is gone after 2.55 s and the shot with it, " + num(t));
}

SACRED_TEST(gun_fx_impact) {
    const scene::ImpactLook at0 = scene::impact_look(0);
    check(about(at0.quake, 8) && about(at0.crater_alpha, 1), "impact: the screen shakes by 8, the crater is there");
    const scene::ImpactLook early = scene::impact_look(0.2), late = scene::impact_look(0.7);
    check(about(early.flash_half, 40) && about(early.flash_alpha, 1) && about(late.flash_alpha, 0),
          "impact: the flash grows by 200 and fades past 70");
    check(about(early.cloud_half, 34) && about(early.cloud_alpha, 1 - 10 * (0.2 - 25.0 / 170.0)),
          "impact: the cloud grows by 170 and fades past 25");
    check(about(early.flames_scale, 0.8) && about(early.flames_alpha, 1) && about(late.flames_alpha, 0),
          "impact: the flames grow by 4 and fade past 1.3");
    check(about(scene::impact_look(0.9).quake, 0), "impact: the quake is over after 0.8 s");
    check(about(scene::impact_look(10).crater_alpha, 1) && about(scene::impact_look(12).crater_alpha, 0.5),
          "impact: the crater stays 10 s and fades in 4");

    scene::GunFx fx;
    fx.impact({});
    check(fx.sparks(0) == 150 && fx.sparks(1) == 30 && fx.sparks(2) == 30, "impact: 210 sparks at once");
    const Vec3 shaken = fx.shake();
    check(std::fabs(shaken.x) <= 8 && std::fabs(shaken.y) <= 8 && (shaken.x != 0 || shaken.y != 0),
          "impact: the screen is shaken");
    for (int i = 0; i < 72; ++i) fx.update(kDt);
    check(all_sparks(fx) == 0 && fx.any() && fx.shake().x == 0, "impact: after 1.2 s only the crater is left");
    const double t = 72 * kDt + lasts(fx, 20);
    check(!fx.any() && about(t, 14, 0.1), "impact: the crater is gone after 14 s, " + num(t));
}

SACRED_TEST_DATA(gun_fx_events) {
    ArtFixture f(game_dir, 8);
    f.arts().learn_all();
    f.arts().take_gun_shots();
    f.recharge();
    // At a point where nobody stands: the shell strikes the ground all the same, once.
    const double x = f.hero().x + 300, y = f.hero().y;
    check(started(f.arts().make(1086, 0, x, y, 0)), "1086: at the ground");
    double fired = -1, struck = -1;
    size_t impacts = 0, rings = 0;
    for (int i = 0; i < 240; ++i) {
        const double t = i * kDt;
        f.run(kDt);
        for (const game::GunShot& s : f.arts().take_gun_shots()) {
            if (s.kind == Kind::Muzzle) fired = t;
            if (s.kind != Kind::Impact) continue;
            struck = t;
            ++impacts;
            check(about(s.x, x, 1) && about(s.y, y, 1), "1086: the impact is at the point");
        }
        for (const game::ArtVisual& v : f.arts().visuals()) rings += v.art == 1086 ? 1 : 0;
    }
    check(fired >= 0 && impacts == 1 && about(struck - fired, 0.775, 0.06),
          "1086: one impact 0.775 s after the muzzle's fire, " + num(struck - fired));
    check(rings == 0, "1086: nothing marks the place before");

    f.recharge();
    const uint32_t gob = f.goblin(8);
    const game::Creature* t = f.creature(gob);
    check(started(f.arts().make(1087, gob, t->x, t->y, 0)), "1087: at a goblin");
    double flash = -1, hit = -1;
    for (int i = 0; i < 240; ++i) {
        const double at = i * kDt;
        f.run(kDt);
        if (count(f.arts().take_gun_shots(), Kind::Muzzle)) flash = at;
        if (hit < 0 && f.lost(gob) > 0) hit = at;
    }
    check(flash >= 0 && hit > flash, "1087: the muzzle's fire at " + num(flash) + ", the strike at " + num(hit));
}

// The pictures are in texture.pak and both effects draw, the crater on its own as well.
SACRED_TEST_DATA(gun_fx_draw) {
    const Vfs vfs(game_dir, "");
    const WorldData world(vfs);
    constexpr int kW = 640, kH = 480;
    SoftRenderer soft(kW, kH);
    scene::TexturePages pages(soft, world.textures, 256);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    for (const char* name : {"PARTICLE_SHOOT", "FX_DWARF_EXPLOSION1", "FX_DWARF_EXPLOSION2", "FX_DWARF_EXPLOSION3",
                             "FX_DWARF_EXPLOSION4", "FX_KRATER03", "FX_KRATER04"}) {
        uint32_t index = 0;
        check(lookup.locate_index(name, &index), std::string("in texture.pak: ") + name);
    }
    game::View v;
    v.width = kW;
    v.height = kH;
    v.center_on_units(1000, 1000);
    const scene::GunFx::Art art{soft, v, pages, lookup};
    const scene::GunSpot spot{1000, 1000, 0};
    const auto picture = [&](const scene::GunFx& fx, uint32_t back, Part part) {
        std::vector<scene::SceneObject> craters;
        fx.add_craters(art, craters);
        Image img;
        pages.begin_frame();
        soft.begin_frame(back);
        if (part == Part::Craters)
            for (const scene::SceneObject& o : craters) o.draw(soft);
        else
            fx.draw(art, scene::WorldLight());
        soft.end_frame(&img);
        return img;
    };
    scene::GunFx shot;
    shot.fire(spot, {{0, 0, 50}, {1, 0, 0}});
    for (int i = 0; i < 6; ++i) shot.update(kDt);
    const size_t fire = lit_pixels(picture(shot, 0xff000000u, Part::Fires));
    check(fire > 500, "muzzle: draws, " + std::to_string(fire) + " pixels");

    scene::GunFx blast;
    blast.impact(spot);
    for (int i = 0; i < 15; ++i) blast.update(kDt);
    const size_t ring = lit_pixels(picture(blast, 0xff000000u, Part::Fires));
    check(ring > 3000, "impact: draws, " + std::to_string(ring) + " pixels");
    const Image crater = picture(blast, 0xffffffffu, Part::Craters);
    size_t dark = 0;
    for (int y = 0; y < crater.height; ++y)
        for (int x = 0; x < crater.width; ++x) dark += (crater.at(x, y) & 0xFFu) < 128 ? 1 : 0;
    check(dark > 1000, "impact: the crater darkens the ground, " + std::to_string(dark) + " pixels");
}
