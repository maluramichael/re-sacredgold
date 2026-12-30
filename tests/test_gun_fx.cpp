// The fires of the Dwarf's gun arts (engine/scene/gun_fx.h): the layers of the muzzle fires 1017 and 1018, the impact
// 1020 with its crater, the flames 1016, the spray 1151 at a struck creature, and the events of the arts 1085 to 1087
// they come from.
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

// Newest flame of the only stream, nullptr if none was born in the last frame.
const scene::Spark* newborn(const scene::GunFx& fx) {
    if (fx.flames().size() != 1 || fx.flames()[0].flames().empty()) return nullptr;
    const scene::Spark& s = fx.flames()[0].flames().back();
    return s.p.life > 255 - 250 * 1.01f * float(kDt) ? &s : nullptr;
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
    check(about(at0.crater_alpha, 1), "impact: the crater is there");
    const scene::ImpactLook early = scene::impact_look(0.2), late = scene::impact_look(0.7);
    check(about(early.flash_half, 40) && about(early.flash_alpha, 1) && about(late.flash_alpha, 0),
          "impact: the flash grows by 200 and fades past 70");
    check(about(early.cloud_half, 34) && about(early.cloud_alpha, 1 - 10 * (0.2 - 25.0 / 170.0)),
          "impact: the cloud grows by 170 and fades past 25");
    check(about(early.flames_scale, 0.8) && about(early.flames_alpha, 1) && about(late.flames_alpha, 0),
          "impact: the flames grow by 4 and fade past 1.3");
    check(about(scene::impact_look(10).crater_alpha, 1) && about(scene::impact_look(12).crater_alpha, 0.5),
          "impact: the crater stays 10 s and fades in 4");

    scene::GunFx fx;
    fx.impact({});
    check(fx.sparks(0) == 150 && fx.sparks(1) == 30 && fx.sparks(2) == 30, "impact: 210 sparks at once");
    for (int i = 0; i < 72; ++i) fx.update(kDt);
    check(all_sparks(fx) == 0 && fx.any(), "impact: after 1.2 s only the crater is left");
    const double t = 72 * kDt + lasts(fx, 20);
    check(!fx.any() && about(t, 14, 0.1), "impact: the crater is gone after 14 s, " + num(t));
}

SACRED_TEST(gun_fx_flame) {
    scene::GunFx fx;
    scene::GunMouth mouth{{}, {{0, 0, 50}, {1, 0, 0}}};
    fx.flame(mouth);
    double t = 0;
    const auto run = [&](double until) {
        while (t < until) {
            fx.update(kDt, mouth);
            t += kDt;
        }
    };
    run(0.99);
    const std::vector<scene::Spark>& burning = fx.flames()[0].flames();
    check(burning.size() > 325 && burning.size() <= 333,
          "flame: one every 0.003 s, after 1 s " + std::to_string(burning.size()));
    const float reach = burning.front().p.x;
    check(reach > 180 && reach < 215, "flame: the first is about 200 ahead, " + num(reach));
    size_t soot = 0;
    for (const scene::Spark& s : burning) soot += s.layer == 0 ? 1 : 0;
    check(soot > 20 && soot < 80, "flame: a seventh of them is soot, " + std::to_string(soot));

    // The muzzle turns and moves: new flames start there, old ones fly on along their own way.
    mouth.foot.ux = 100;
    mouth.muzzle = {{0, 0, 50}, {0, 1, 0}};
    const Vec3 moved = scene::between({}, mouth.foot);
    const float old_y = burning.back().p.y;
    run(1.1);
    const scene::Particle& young = fx.flames()[0].flames().back().p;
    check(about(young.x, moved.x, 4) && about(young.y, moved.y, 4) && young.vy > 150,
          "flame: follows the muzzle, " + num(young.x) + "," + num(young.y));
    check(about(old_y, 0, 5), "flame: the older ones kept their way");

    run(2.69);
    check(newborn(fx) != nullptr, "flame: still streams at 2.69 s");
    run(2.75);
    check(!newborn(fx) && !fx.flames()[0].flames().empty(), "flame: no new one after 3.25 / 1.2 s");
    run(4.5);
    check(fx.flames()[0].flames().empty() && fx.flames()[0].smoke().size() > 5, "flame: then the muzzle smokes");
    check(fx.flames()[0].smoke().front().p.z > 55, "flame: the smoke rises");
    t += lasts(fx, 5);
    check(!fx.any() && t > 6.2 && t < 6.6, "flame: all over after 6.25 / 1.2 s and the last puff, " + num(t));
}

SACRED_TEST(gun_fx_hit) {
    scene::GunFx fx;
    fx.hit({}, {{0, 0, 40}, {1, 0, 0}});
    check(fx.any() && fx.hits() == 1, "hit: there at once");
    const double t = lasts(fx, 5);
    check(!fx.any() && about(t, 255.0 / 350.0, 0.03), "hit: gone after 0.73 s, " + num(t));
}

// 1085: the stream begins at the motion's first hit point, before the burning, and is fed at the cannon in every frame
// for 3.25 / 1.2 s; the motion ends after it.
SACRED_TEST_DATA(gun_fx_flame_events) {
    ArtFixture f(game_dir, 8);
    f.arts().learn_all();
    f.recharge();
    const uint32_t gob = f.goblin(2);
    const game::Creature* t = f.creature(gob);
    check(started(f.arts().make(1085, gob, t->x, t->y, 0)), "1085: at a goblin");
    f.arts().take_fx();
    scene::GunFx fx;
    double first = -1, last = -1, motion_end = -1, burned = -1;
    size_t gaps = 0, astray = 0;
    const std::string& body = f.s->types().get(f.combat().hero_type()).model;
    for (int i = 0; i < 600; ++i) {
        const double at = i * kDt;
        f.run(kDt);
        fx.update(kDt, *f.s, *f.models);
        const game::FightPose pose = f.combat().hero_pose();
        const bool plays = pose.action == game::FightPose::Action::Art;
        if (!plays && first >= 0 && motion_end < 0) motion_end = at;
        const scene::Spark* s = newborn(fx);
        if (s && first < 0) first = at;
        if (s) last = at;
        if (burned < 0 && f.lost(gob) > 0) burned = at;
        if (first >= 0 && at < first + 2.7 && !s) ++gaps;
        const std::optional<Mat34> bone = f.models->bone_matrix(body, pose.variant, "canon_fx01", pose.time);
        if (s && plays && bone && !about(s->p.z, bone->m[11], 4)) ++astray;
    }
    check(first > 0.5 && motion_end > first,
          "1085: burns from " + num(first) + ", the motion ends at " + num(motion_end));
    check(gaps == 0, "1085: a flame in every frame of the stream, without " + std::to_string(gaps));
    check(astray == 0, "1085: they start at the bone, away from it " + std::to_string(astray));
    check(about(last - first, 3.25 / 1.2, 0.05) && last < motion_end,
          "1085: the stream lasts 2.71 s within the motion, " + num(last - first));
    check(burned > first && burned < last, "1085: the goblin burns in the stream, from " + num(burned));
    size_t general = 0;
    for (const game::ArtFx& e : f.arts().take_fx()) general += e.art == 1085 && e.role == game::ArtFx::Role::There;
    check(general == 0, "1085: no general burst beside it");
}

// 1085 called off by a walk: no flame leaves the cannon after the motion.
SACRED_TEST_DATA(gun_fx_flame_broken_off) {
    ArtFixture f(game_dir, 8);
    f.arts().learn_all();
    f.recharge();
    check(started(f.arts().make(1085, 0, f.hero().x + 200, f.hero().y, 0)), "1085: at the ground");
    scene::GunFx fx;
    for (int i = 0; i < 600 && !newborn(fx); ++i) {
        f.run(kDt);
        fx.update(kDt, *f.s, *f.models);
    }
    check(newborn(fx) != nullptr, "1085: burns");
    f.arts().reset();
    for (int i = 0; i < 2; ++i) {
        f.run(kDt);
        fx.update(kDt, *f.s, *f.models);
    }
    check(!newborn(fx) && fx.any(), "1085: no new flame without the motion, the last ones fly on");
}

// 1087: one spray per creature the shot strikes, on its way.
SACRED_TEST_DATA(gun_fx_hit_events) {
    ArtFixture f(game_dir, 8);
    f.arts().learn_all();
    f.recharge();
    const uint32_t gob = f.goblin(4);
    const game::Creature* t = f.creature(gob);
    const double dx = t->x - f.hero().x, dy = t->y - f.hero().y;
    game::Creature second = *t;
    second.x = second.home_x = f.hero().x + dx * 0.6;
    second.y = second.home_y = f.hero().y + dy * 0.6;
    const uint32_t before = f.s->population().add_creature(second).id;
    f.combat().ensure(before)->health = f.combat().ensure(before)->block.max_health = 1000000;
    t = f.creature(gob);
    f.arts().take_gun_shots();
    check(started(f.arts().make(1087, gob, t->x, t->y, 0)), "1087: at two goblins in a line");
    std::vector<uint32_t> struck;
    for (int i = 0; i < 240; ++i) {
        f.run(kDt);
        for (const game::GunShot& s : f.arts().take_gun_shots()) {
            if (s.kind != Kind::Hit) continue;
            struck.push_back(s.creature);
            check(s.toward_x * dx + s.toward_y * dy > 0, "1087: the spray goes on along the shot");
        }
    }
    std::sort(struck.begin(), struck.end());
    std::vector<uint32_t> both{gob, before};
    std::sort(both.begin(), both.end());
    check(struck == both, "1087: one spray at each, " + std::to_string(struck.size()));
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

// Where the fires are drawn: 640 x 480 around one spot of the world, without a window.
struct Stage {
    Vfs vfs;
    WorldData world;
    SoftRenderer soft{640, 480};
    scene::TexturePages pages;
    TextureLookup lookup;
    game::View view;
    scene::GunSpot spot{1000, 1000, 0};

    explicit Stage(const std::string& game_dir) : vfs(game_dir, ""), world(vfs), pages(soft, world.textures, 256) {
        lookup.add_archive(&world.textures);
        view.width = 640;
        view.height = 480;
        view.center_on_units(spot.ux, spot.uy);
    }

    Image picture(const scene::GunFx& fx, uint32_t back, Part part) {
        const scene::GunFx::Art art{soft, view, pages, lookup};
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
    }
    size_t fires(const scene::GunFx& fx) { return lit_pixels(picture(fx, 0xff000000u, Part::Fires)); }
};

SACRED_TEST_DATA(gun_fx_textures) {
    const Stage stage(game_dir);
    for (const char* name :
         {"PARTICLE_SHOOT", "FX_DWARF_EXPLOSION1", "FX_DWARF_EXPLOSION2", "FX_DWARF_EXPLOSION3", "FX_DWARF_EXPLOSION4",
          "FX_KRATER03", "FX_KRATER04", "PARTICLE_FLAMETHROWER", "PARTICLE_SMOKE04", "PARTICLE_DOTS03"}) {
        uint32_t index = 0;
        check(stage.lookup.locate_index(name, &index), std::string("in texture.pak: ") + name);
    }
}

// The muzzle's fire and the impact draw, the crater on its own as well.
SACRED_TEST_DATA(gun_fx_draw) {
    Stage stage(game_dir);
    scene::GunFx shot;
    shot.fire(stage.spot, {{0, 0, 50}, {1, 0, 0}});
    for (int i = 0; i < 6; ++i) shot.update(kDt);
    const size_t fire = stage.fires(shot);
    check(fire > 500, "muzzle: draws, " + std::to_string(fire) + " pixels");

    scene::GunFx blast;
    blast.impact(stage.spot);
    for (int i = 0; i < 15; ++i) blast.update(kDt);
    const size_t ring = stage.fires(blast);
    check(ring > 3000, "impact: draws, " + std::to_string(ring) + " pixels");
    const Image crater = stage.picture(blast, 0xffffffffu, Part::Craters);
    size_t dark = 0;
    for (int y = 0; y < crater.height; ++y)
        for (int x = 0; x < crater.width; ++x) dark += (crater.at(x, y) & 0xFFu) < 128 ? 1 : 0;
    check(dark > 1000, "impact: the crater darkens the ground, " + std::to_string(dark) + " pixels");
}

SACRED_TEST_DATA(gun_fx_draw_flame_and_hit) {
    Stage stage(game_dir);
    scene::GunFx stream;
    const scene::GunMouth mouth{stage.spot, {{0, 0, 50}, {1, 0, 0}}};
    stream.flame(mouth);
    for (int i = 0; i < 60; ++i) stream.update(kDt, mouth);
    const size_t flames = stage.fires(stream);
    check(flames > 3000, "flame: draws, " + std::to_string(flames) + " pixels");

    scene::GunFx spray;
    spray.hit(stage.spot, {{0, 0, 40}, {1, 0, 0}});
    for (int i = 0; i < 12; ++i) spray.update(kDt);
    const size_t red = stage.fires(spray);
    check(red > 500, "hit: draws, " + std::to_string(red) + " pixels");
}
