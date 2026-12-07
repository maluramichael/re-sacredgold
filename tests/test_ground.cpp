// Liegende Gegenstände: Ruhelage (interact/ground_pose.h), Zeichnen in der Welt, Spielstand.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "game/session.h"
#include "gfx/soft_renderer.h"
#include "interact/ground_pose.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "model/render.h"
#include "scene/actor_scene.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

float largest(Vec3 v) {
    return (std::fmax)(std::fabs(v.x), (std::fmax)(std::fabs(v.y), std::fabs(v.z)));
}
bool same(Vec3 a, Vec3 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

interact::LootItem loot_item(uint32_t type, int gold = 0) {
    interact::LootItem li;
    li.type = type;
    li.gold = gold;
    return li;
}

}  // namespace

SACRED_TEST(ground_pose_rules) {
    using namespace interact;
    check(lies_upright(5132) && lies_upright(5375) && !lies_upright(1724) && !lies_upright(5170),
          "aufrecht: Goldhaufen und Runen, nicht Waffen und Tränke");
    check(std::fabs(throw_seconds(0) - 1.307) < 0.001 && throw_seconds(-10) > throw_seconds(0),
          fmt("Wurf auf Boden der Höhe 0: %.3f s", throw_seconds(0)));
    check(throw_seconds(10) < 0.02, "Boden über dem ersten Schritt: liegt sofort");
    rules::Random a(7), b(7), c(7), d(7);
    const Vec3 flown = thrown_rest_angles(1724, 0, a), again = thrown_rest_angles(1724, 0, b);
    const Vec3 raised = thrown_rest_angles(1724, 10, c), gold = thrown_rest_angles(5132, 0, d);
    check(same(flown, again) && largest(flown) > 1.0f,
          fmt("gleicher Wurf, gleiche Lage (%.2f %.2f %.2f)", flown.x, flown.y, flown.z));
    check(largest(raised) <= 0.101f, "auf erhöhtem Boden fast ungedreht");
    check(largest(gold) == 0, "Gold bleibt aufrecht");
}

SACRED_TEST_DATA(ground_items_world) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    game::GameSession s(vfs, cfg);
    interact::Interaction in(s);
    s.load_all();
    WorldData world(vfs);
    SoftRenderer soft(400, 400);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureArchive extra(vfs.require("PAK/texture03.pak"));
    pages.add_archive(extra);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    lookup.add_archive(&extra);
    ModelPak models(vfs.require("PAK/models.pak"));
    scene::ActorModels cache(models);
    cache.set_load_per_frame(1000);
    scene::ActorScene actors(s, cache, lookup, pages);
    actors.draw_creatures = false;

    const game::Hero& h = s.game().hero();
    game::View v;
    v.width = v.height = 400;
    v.zoom = 3;
    const double ix = h.x + 60, iy = h.y;
    v.cam_x = game::units_to_px_x(ix, iy);
    v.cam_y = game::units_to_px_y(ix, iy) - s.game().hero_height() * game::kModelPixels * game::kViewCos;
    auto render = [&]() {
        std::vector<scene::SceneObject> objs;
        actors.collect(v, 1.0, objs);
        Image img;
        soft.begin_frame(0xff000000u);
        pages.begin_frame();
        for (const scene::SceneObject& o : objs) o.draw(soft);
        soft.end_frame(&img);
        return img;
    };

    // Schwert, Trank, Goldhaufen und Rüstungsteil einzeln: jedes ändert das Bild und hat einen Trefferrahmen.
    for (uint32_t type : {1724u, 5170u, 5132u, 3005u}) {
        const Image before = render();
        const size_t had = in.ground_items().size();
        in.drop_loot({loot_item(type, type == 5132 ? 25 : 0)}, ix, iy, h.floor);
        const Image after = render();
        int diff = 0;
        for (size_t i = 0; i < after.pixels.size(); ++i) diff += after.pixels[i] != before.pixels[i] ? 1 : 0;
        const uint32_t id = in.ground_items().size() == had + 1 ? in.ground_items().back().object : 0;
        bool framed = false;
        for (const scene::ActorHit& hit : actors.hits())
            framed = framed || (hit.kind == scene::ActorHit::Object && hit.id == id);
        const game::WorldObject* o = nullptr;
        for (const game::WorldObject& w : s.population().objects())
            if (w.id == id) o = &w;
        check(o && o->lying && framed && diff > 20 && actors.stats().missing_models == 0,
              fmt("Typ %u liegt und ist zu sehen (%d Pixel)", type, diff));
    }

    // Ein Magierstab ist in Tragehöhe modelliert: ungedreht liegt er trotzdem am Boden, nicht darüber.
    cache.preload("STAFF_MAGE.GRN", 0);
    const scene::ActorModel* staff = cache.get("STAFF_MAGE.GRN", 0);
    const float carried = staff && staff->model ? staff->model->lowest_z() : 0.0f;
    in.drop_loot({loot_item(1715)}, ix, iy, h.floor);
    const uint32_t staff_id = in.ground_items().back().object;
    for (game::WorldObject& o : s.population().objects())
        if (o.id == staff_id) o.tilt = Vec3{};
    render();
    float above = 1e9f;
    for (const scene::ActorHit& hit : actors.hits())
        if (hit.kind == scene::ActorHit::Object && hit.id == staff_id) {
            const double ground_y = v.screen_y(hit.foot_y - s.terrain().stand_height(ix, iy, h.floor) *
                                                                game::kModelPixels * game::kViewCos);
            above = float((ground_y - hit.y1) / (game::kModelPixels * v.zoom));
        }
    check(carried > 20 && above < 12,
          fmt("Magierstab (Netz ab z %.0f): unterster Bildpunkt %.1f Einheiten über dem Fußpunkt", carried, above));

    // Beute eines Todes: Gold aufrecht, die anderen nach der Bodenhöhe gedreht.
    const double ground = s.terrain().stand_height(ix, iy, h.floor);
    bool gold_upright = true, tilted = false;
    for (const interact::GroundItem& g : in.ground_items())
        for (const game::WorldObject& o : s.population().objects())
            if (o.id == g.object) {
                if (g.item.type == 5132)
                    gold_upright = largest(o.tilt) == 0;
                else
                    tilted = tilted || largest(o.tilt) > 0;
            }
    check(gold_upright && tilted, fmt("Bodenhöhe %.1f: Gold ungedreht, die übrigen gedreht", ground));

    // Spielstand: Lage bleibt.
    const std::vector<uint8_t> data = interact::save_game(s, in);
    game::GameSession s2(vfs, cfg);
    interact::Interaction in2(s2);
    s2.load_all();
    std::string error;
    check(interact::load_game(s2, in2, ByteView(data.data(), data.size()), &error), "Spielstand geladen " + error);
    size_t matched = 0;
    for (const interact::GroundItem& g : in.ground_items())
        for (const game::WorldObject& a : s.population().objects())
            for (const game::WorldObject& b : s2.population().objects())
                if (a.id == g.object && b.id == g.object && b.lying && same(a.tilt, b.tilt)) ++matched;
    check(matched == in.ground_items().size() && matched >= 4,
          fmt("nach dem Laden liegen %zu Gegenstände wie vorher", matched));
}
