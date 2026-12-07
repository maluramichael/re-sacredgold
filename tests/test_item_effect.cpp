// Zusatzschichten der Teile mit Item-Flag 0x100000 (model/item_effect.h): Verschiebungen und Uhr wie 0x406510,
// die zusammengerechnete Unterlage, die Zustände des Rasterers und beides in Heldenwahlpfad und Welt.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "model/item_effect.h"
#include "model/mdl.h"
#include "model/outfit.h"
#include "model/render.h"
#include "scene/actor_scene.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::check;

namespace {

Image solid(int w, int h, uint32_t c) {
    Image img(w, h);
    for (uint32_t& p : img.pixels) p = c;
    return img;
}

int differing(const Image& a, const Image& b) {
    int n = 0;
    for (size_t i = 0; i < a.pixels.size() && i < b.pixels.size(); ++i) n += a.pixels[i] != b.pixels[i] ? 1 : 0;
    return n;
}

}  // namespace

SACRED_TEST(item_effect_math) {
    const EffectShift one = effect_shift(1, 16384), two = effect_shift(2, 1024), three = effect_shift(3, 1024),
                      four = effect_shift(4, 1024);
    check(one.glow && one.u == 1.0f && one.v == 1.0f && std::fabs(one.glow_u - 16384.0f / 32767.0f) < 1e-6f &&
              one.glow_v == one.glow_u,
          "Art 1: Effekt t/16384 und Glanz t/32767 in u und v (0x4065e3)");
    check(!two.glow && two.u == 0 && two.v == 0.5f && three.u == 0.5f && three.v == 0 && four.u == 1.0f && four.v == 0,
          "Arten 2 bis 4: nur der Effekt, entlang v, u und u doppelt so schnell");
    check(effect_clock(0.0) == 0 && effect_clock(1.5) == 1500 && effect_clock(65.536) == 0 && effect_clock(66.0) == 464,
          "Uhr: Millisekunden mod 65.536 (0x406592)");

    // Unterlage: linke Hälfte der Effekttextur (10, 20, 200), rechte (30, 40, 50), Glanz gleichmäßig 100.
    Image fx(2, 1);
    fx.pixels = {0xff0a14c8u, 0xff1e2832u};
    const Image glow = solid(4, 4, 0xff646464u);
    EffectShift s;
    s.glow = true;
    Image out;
    compose_effect_layer(fx, &glow, s, out);
    check(out.width == 2 && out.height == 1 && out.pixels[0] == 0xff6e78ffu && out.pixels[1] == 0xff828c96u,
          "Unterlage: Effekt plus Glanz, gesättigt, Alpha des Effekts");
    s.u = 0.5f;  // um eine halbe Breite weiter: die Hälften tauschen
    s.glow = false;
    compose_effect_layer(fx, &glow, s, out);
    check(out.pixels[0] == fx.pixels[1] && out.pixels[1] == fx.pixels[0], "Unterlage: Verschiebung mit Wiederholung");
}

SACRED_TEST(item_effect_raster) {
    RenderTarget rt(16, 16);
    // Dreieck gegen den Uhrzeigersinn (Vorderseite) über der Bildmitte.
    ModelVertex a, b, c;
    a.view = {-1, -1, -2};
    b.view = {1, -1, -2};
    c.view = {0, 1, -2};
    const Image hole = solid(1, 1, 0x00ff0000u), full = solid(1, 1, 0xffff0000u), under = solid(1, 1, 0xff0000ffu);
    const size_t mid = 8 * 16 + 8;
    ModelRasterState st;
    st.cull_back = true;
    auto passes = [&](const Image& main) {
        rt.clear(0xff000000u);
        ModelRasterState u = st;
        u.texture = &under;
        u.alpha_test = false;
        u.depth_write = false;
        draw_triangle(rt, u, a, b, c);
        const bool no_depth = rt.depth[mid] == 0;
        ModelRasterState m = st;
        m.texture = &main;
        m.alpha_test = false;
        draw_triangle(rt, m, a, b, c);
        return no_depth && rt.depth[mid] > 0;
    };
    check(passes(hole) && rt.color.pixels[mid] == 0xff0000ffu,
          "Texel mit Alpha 0: die Unterlage scheint durch, Tiefe schreibt erst das Teil");
    check(passes(full) && rt.color.pixels[mid] == 0xffff0000u, "Texel mit Alpha 255 deckt die Unterlage");
    rt.clear(0xff000000u);
    st.texture = &full;
    check(draw_triangle(rt, st, a, c, b) == 0 && draw_triangle(rt, st, a, b, c) > 0,
          "Rückseiten fallen mit cull_back weg, Vorderseiten bleiben");
}

SACRED_TEST_DATA(item_effect_seraphim) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;  // Seraphim
    game::GameSession s(vfs, cfg);
    s.load_all();
    const ItemTable& items = s.data().items;

    bool flagged = true;
    for (uint32_t t : {4001u, 4002u, 4005u, 4006u})
        flagged = flagged && items[t].effect_kind() == 1 && items[t].effect_texture() == 194;
    check(flagged && items[4004].effect_kind() == 0 && items[4017].effect_kind() == 2 &&
              items[4018].effect_kind() == 3 && items[1747].effect_kind() == 4,
          "Handschuhe, Stiefel, Gürtel, Flügel: Art 1 mit Textur 194; Rüstung ohne; Arten 2 bis 4");

    WorldData world(vfs);
    TextureArchive extra(vfs.require("PAK/texture03.pak"));
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    lookup.add_archive(&extra);
    const ItemEffect effect{items[4005].effect_kind(), items[4005].effect_texture()};
    Image layer, later;
    check(effect_layer(lookup, effect, 0, layer) && effect_layer(lookup, effect, 2000, later) && layer.width == 128 &&
              differing(layer, later) > 8000,
          "Unterlage 128 x 128 aus FX_MULTITEXBASE01 und FX_MULTITEXGLOW01, bewegt sich");

    // Gürtel im Software-Rasterer, von vorn (Modell-+x).
    ModelPak models(vfs.require("PAK/models.pak"));
    const int entry = models.find(items[4005].name());
    check(entry >= 0, "Modell des Gürtels");
    if (entry < 0) return;
    const std::vector<uint8_t> data = models.read_grn(uint32_t(entry));
    ModelInstance belt(parse_grn(ByteView(data.data(), data.size())), models.entry(uint32_t(entry)).scale[0]);
    belt.set_texture_override(lookup.get_by_index(items[4005].texture()));
    const Vec3 mid = (belt.bounds_min() + belt.bounds_max()) * 0.5f;
    Camera cam;
    cam.target = mid;
    cam.eye = mid + Vec3{length(belt.bounds_max() - belt.bounds_min()) * 2.0f, 0, 0};
    RenderTarget plain(128, 128), shine(128, 128);
    plain.clear(0xff000000u);
    belt.draw(plain, cam, lookup, DrawOptions{});
    belt.set_effect_layer(&layer);
    shine.clear(0xff000000u);
    belt.draw(shine, cam, lookup, DrawOptions{});
    int both = 0, same_depth = 0;
    for (size_t i = 0; i < plain.depth.size(); ++i)
        if (plain.depth[i] > 0 && shine.depth[i] > 0) {
            ++both;
            same_depth += plain.depth[i] == shine.depth[i] ? 1 : 0;
        }
    // Ohne Rückseiten bleibt die vorderste Fläche dieselbe: so ist die Richtung der Vorderseiten geprüft.
    check(both > 500 && same_depth * 10 > both * 9, "Vorderseiten des Gürtels: " + std::to_string(same_depth) +
                                                        " von " + std::to_string(both) + " Pixeln in gleicher Tiefe");
    check(differing(plain.color, shine.color) > 20,
          "Steinfassung zeigt die Unterlage: " + std::to_string(differing(plain.color, shine.color)) + " Pixel anders");

    // Gürtel in der Welt: mit durchsichtiger Unterlage fallen nur die Rückseiten weg, das Bild bleibt fast gleich.
    SoftRenderer small(200, 200);
    scene::TexturePages small_pages(small, world.textures, 64);
    small_pages.add_archive(extra);
    scene::SceneModel worn(parse_grn(ByteView(data.data(), data.size())), models.entry(uint32_t(entry)).scale[0]);
    worn.texture_override = int(items[4005].texture());
    game::View near_view;
    near_view.width = near_view.height = 200;
    near_view.zoom = 8;
    near_view.cam_y = -double(mid.z) * game::kModelPixels * game::kViewCos;
    auto draw_worn = [&](TextureId under) {
        Image img;
        worn.effect_layer = under;
        small.begin_frame(0xff000000u);
        small_pages.begin_frame();
        worn.draw(small, near_view, 0, 0, 0, 0, 1, lookup, small_pages);
        small.end_frame(&img);
        return img;
    };
    const Image bare = draw_worn(0), clear = draw_worn(small.create_texture(solid(4, 4, 0x00000000u)));
    // Weg fällt nur die hintere Hälfte des Rings, die man von innen sieht: was bleibt, gleicht dem Bild ohne
    // Unterlage, und es ist der größere Teil (bei falscher Richtung bliebe nur die hintere Hälfte).
    int covered = 0, shown = 0, same = 0;
    for (size_t i = 0; i < bare.pixels.size() && i < clear.pixels.size(); ++i) {
        covered += bare.pixels[i] != 0xff000000u ? 1 : 0;
        if (clear.pixels[i] == 0xff000000u) continue;
        ++shown;
        same += bare.pixels[i] == clear.pixels[i] ? 1 : 0;
    }
    check(shown > 200 && same * 10 > shown * 9 && shown * 5 > covered * 3,
          "Vorderseiten in der Welt: " + std::to_string(same) + " von " + std::to_string(shown) + " Pixeln wie ohne, " +
              std::to_string(covered) + " ohne Unterlage");

    // Welt: mit Gürtel und Flügeln ändert allein die Bildzeit das Bild.
    game::HeroCharacter& hero = s.character();
    check(hero.inventory().add_equipped(game::make_inventory_item(s.data(), 4005), 2) &&
              hero.inventory().add_equipped(game::make_inventory_item(s.data(), 4006), 17),
          "Gürtel und Flügel angelegt");
    SoftRenderer soft(400, 400);
    scene::TexturePages pages(soft, world.textures, 512);
    pages.add_archive(extra);
    scene::ActorModels cache(models);
    cache.set_load_per_frame(1000);
    scene::ActorScene actors(s, cache, lookup, pages);
    actors.draw_creatures = actors.draw_objects = false;
    game::View v;
    v.width = v.height = 400;
    v.zoom = 3;
    const game::Hero& h = s.game().hero();
    v.cam_x = game::units_to_px_x(h.x, h.y);
    v.cam_y = game::units_to_px_y(h.x, h.y) - (s.game().hero_height() + 50.0) * game::kModelPixels * game::kViewCos;
    auto render = [&](double now) {
        std::vector<scene::SceneObject> objs;
        actors.collect(v, now, objs);
        Image img;
        soft.begin_frame(0xff000000u);
        pages.begin_frame();
        for (const scene::SceneObject& o : objs) o.draw(soft);
        soft.end_frame(&img);
        return img;
    };
    const Image first = render(1.0), again = render(1.0), moved = render(4.0);
    check(differing(first, again) == 0 && differing(first, moved) > 50,
          "Welt: gleiche Zeit gleiches Bild, 3 s später " + std::to_string(differing(first, moved)) + " Pixel anders");
}
