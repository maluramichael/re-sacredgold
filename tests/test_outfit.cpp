// Zubehör des Helden: Plätze und Knochen (model/outfit.h), Sitz am Skelett, Inventarwechsel, Texturnummern über
// mehrere Archive, Zeichnen in der Welt.
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "model/equipment.h"
#include "model/mdl.h"
#include "model/outfit.h"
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

const OutfitPiece* piece_in(const std::vector<OutfitPiece>& v, int slot) {
    for (const OutfitPiece& p : v)
        if (p.slot == slot) return &p;
    return nullptr;
}

float distance(const Mat34& a, const Mat34& b) {
    const float x = a.m[3] - b.m[3], y = a.m[7] - b.m[7], z = a.m[11] - b.m[11];
    return std::sqrt(x * x + y * y + z * z);
}

}  // namespace

SACRED_TEST(outfit_rules) {
    const uint32_t defaults[10][2] = {{0, 0}, {4007, 0}, {0, 4054}, {3219, 0}, {0, 0},
                                      {0, 0}, {4028, 0}, {0, 0},    {3018, 0}, {0, 0}};
    bool ok = true;
    for (uint32_t c = 0; c < 10; ++c)
        ok = ok && class_default_item(c, 0) == defaults[c][0] && class_default_item(c, 2) == defaults[c][1];
    check(ok, "Standardteile der Klassen in den Plätzen 0 und 2 (0x426580)");
    int shown = 0;
    for (int s = 0; s < kOutfitSlots; ++s) shown += outfit_slot_shown(s) ? 1 : 0;
    check(shown == 14 && !outfit_slot_shown(8) && !outfit_slot_shown(11) && !outfit_slot_shown(18),
          "gezeigt: alle Plätze außer den vier Ringen und dem Pferd");
    const Mounting right = mounting_for(13, 7901, 5), shield = mounting_for(12, 1246, 13),
                   bow = mounting_for(12, 1743, 5), wings = mounting_for(17, 4006, 25),
                   hair = mounting_for(0, 4007, 17), fist = mounting_for(13, 4067, 5);
    check(right.socket == "Bone_weapon_01" && right.host_bones.size() == 2 && right.host_bones[1] == "Bip01 R Hand",
          "rechte Hand: Bone_weapon_01, sonst Bip01 R Hand");
    check(shield.socket == "Bone_weapon_02" && shield.host_bones.front() == "Shildbone" &&
              shield.host_bones[1] == "Bip01 L Forearm",
          "Schild: Shildbone des Zwergs, sonst linker Unterarm");
    check(bow.host_bones.size() == 2 && bow.host_bones[0] == "Bone_weapon_02" && bow.host_bones[1] == "Bip01 L Hand",
          "Waffe links: Bone_weapon_02, sonst Bip01 L Hand");
    check(wings.socket == "Bone_spine" && wings.host_bones.size() == 1 && hair.worn() && fist.worn(),
          "Flügel an Bip01 Spine2, Haar und Faustwaffen getragen");
}

SACRED_TEST_DATA(outfit_hero_world) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;  // Seraphim
    game::GameSession s(vfs, cfg);
    s.load_all();
    const ItemTable& items = s.data().items;
    game::HeroCharacter& hero = s.character();

    // Vorlage: Schwert 7901 rechts (Modell des Elterntyps), Haar als Standardteil.
    std::vector<OutfitPiece> pieces = hero_outfit(items, 1, scene::worn_slots(hero.inventory()));
    const OutfitPiece* sword = piece_in(pieces, 13);
    const OutfitPiece* hair = piece_in(pieces, 0);
    check(sword && sword->type == 7901 && sword->texture != 0 && !sword->mount.worn(),
          sword ? fmt("Seraphim: Waffe %u (%s, Textur %u) hängt rechts", sword->type, sword->model.c_str(),
                      sword->texture)
                : std::string("Seraphim ohne Waffe"));
    check(hair && hair->type == 4007 && hair->mount.worn(), "Seraphim: Haar 4007 in Platz 0, getragen");
    if (!sword || !hair) return;

    // Sitz am Skelett in der Standbewegung.
    ModelPak models(vfs.require("PAK/models.pak"));
    scene::ActorModels cache(models);
    scene::ActorModel* body = cache.preload(s.hero_setup().model, 0) ? cache.get(s.hero_setup().model, 0) : nullptr;
    check(body && body->stand, "Modell und Standbewegung der Seraphim");
    if (!body || !body->stand) return;
    body->model->set_motion(body->stand);
    body->model->pose(0.4f);
    const std::vector<scene::ScenePiece> loaded = scene::load_pieces(cache, pieces, 0);
    check(loaded.size() == pieces.size(), fmt("alle %zu Teile haben ein Modell", pieces.size()));
    const std::vector<GrnBone>& host = body->model->model().skeleton;
    for (const OutfitPiece* p : {sword, hair}) {
        cache.preload(p->model, 0);
        scene::SceneModel& m = *cache.get(p->model, 0)->model;
        const std::vector<Mat34> w =
            mounted_world(p->mount, m.model().skeleton, m.bind_world(), host, body->model->world());
        const std::string item_bone = p->mount.worn() ? "Bip01 Head" : p->mount.socket;
        const std::string host_bone = p->mount.worn()                          ? "Bip01 Head"
                                      : find_bone(host, "Bone_weapon_01") >= 0 ? "Bone_weapon_01"
                                                                               : "Bip01 R Hand";
        const int ib = find_bone(m.model().skeleton, item_bone), hb = find_bone(host, host_bone);
        const bool have = ib >= 0 && hb >= 0 && size_t(ib) < w.size();
        const float d = have ? distance(w[size_t(ib)], body->model->world()[size_t(hb)]) : -1.0f;
        check(have && d < 0.01f,
              fmt("%s: %s sitzt auf %s (Abstand %.4f)", p->model.c_str(), item_bone.c_str(), host_bone.c_str(), d));
    }

    // Inventarwechsel: Schwert an den Zeiger, Helm statt Haar, Platz leer holt das Haar zurück.
    const uint32_t sword_id = hero.inventory().equipped(13);
    hero.inventory().pick_up(sword_id);
    pieces = hero_outfit(items, 1, scene::worn_slots(hero.inventory()));
    check(!piece_in(pieces, 13) && piece_in(pieces, 0), "Waffe am Zeiger: nicht mehr in der Hand");
    hero.inventory().stow_held();
    const uint32_t helm = hero.inventory().add_equipped(game::make_inventory_item(s.data(), 3005), 0);
    pieces = hero_outfit(items, 1, scene::worn_slots(hero.inventory()));
    check(helm && piece_in(pieces, 0) && piece_in(pieces, 0)->type == 3005, "Helm 3005 ersetzt das Haar");
    hero.inventory().remove(helm);
    pieces = hero_outfit(items, 1, scene::worn_slots(hero.inventory()));
    check(piece_in(pieces, 0) && piece_in(pieces, 0)->type == 4007, "leerer Platz: das Haar ist zurück");

    // Welt: ActorScene folgt dem Inventar und zeichnet die Teile.
    check(hero.inventory().equip_from_backpack(sword_id, hero.requirements()) == game::InventoryResult::Ok,
          "Schwert wieder angelegt");
    WorldData world(vfs);
    SoftRenderer soft(400, 400);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureArchive extra(vfs.require("PAK/texture03.pak"));
    pages.add_archive(extra);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    lookup.add_archive(&extra);
    cache.set_load_per_frame(1000);
    scene::ActorScene actors(s, cache, lookup, pages);
    actors.draw_creatures = actors.draw_objects = false;
    game::View v;
    v.width = v.height = 400;
    v.zoom = 3;
    const game::Hero& h = s.game().hero();
    v.cam_x = game::units_to_px_x(h.x, h.y);
    v.cam_y = game::units_to_px_y(h.x, h.y) - (s.game().hero_height() + 50.0) * game::kModelPixels * game::kViewCos;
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
    auto differing = [](const Image& a, const Image& b) {
        int n = 0;
        for (size_t i = 0; i < a.pixels.size() && i < b.pixels.size(); ++i) n += a.pixels[i] != b.pixels[i] ? 1 : 0;
        return n;
    };
    const Image armed = render();
    const size_t armed_pieces = actors.hero_pieces().size();
    hero.inventory().pick_up(sword_id);
    const Image unarmed = render();
    check(actors.hero_pieces().size() + 1 == armed_pieces && differing(armed, unarmed) > 100,
          fmt("Welt: ohne Schwert %zu statt %zu Teile, %d Pixel anders", actors.hero_pieces().size(), armed_pieces,
              differing(armed, unarmed)));
    hero.inventory().stow_held();
    check(hero.inventory().equip_from_backpack(sword_id, hero.requirements()) == game::InventoryResult::Ok,
          "Schwert erneut angelegt");

    // Rüstung: je Platz das erste Seraphim-Teil der Tabellen, auf dem Platz vor der Kapelle, mit und ohne.
    s.game().place_hero(game::CellPos{3237, 2527, 0});
    v.cam_x = game::units_to_px_x(h.x, h.y);
    v.cam_y = game::units_to_px_y(h.x, h.y) - (s.game().hero_height() + 50.0) * game::kModelPixels * game::kViewCos;
    game::SectorStore store(vfs);
    scene::WorldScene ground(soft, world, store, pages, nullptr);
    ground.prefetch_margin = 0;
    auto in_world = [&]() {
        std::vector<scene::SceneObject> objs;
        actors.collect(v, 1.0, objs);
        Image img;
        soft.begin_frame(0xff000000u);
        ground.render(v, 0.0, objs);
        soft.end_frame(&img);
        return img;
    };
    const Image bare = in_world();
    const size_t bare_pieces = actors.hero_pieces().size();
    std::vector<uint32_t> armour;
    std::string worn_names;
    for (const int slot : {0, 1, 3, 4, 5, 6, 7, 14, 15, 16}) {
        for (uint32_t type = 1; type < items.size(); ++type) {
            std::string name = items[type].name();
            for (char& c : name) c = char(std::toupper(static_cast<unsigned char>(c)));
            if (name.rfind("SERA", 0) != 0 || type == 4007 || !cache.preload(items[type].name(), 0)) continue;
            const game::InventoryItem it = game::make_inventory_item(s.data(), type);
            if (!rules::slot_accepts(slot, it.category, type, it.weapon_kind) || !rules::class_has_slot(1, slot))
                continue;
            const uint32_t id = hero.inventory().add_equipped(it, slot);
            if (!id) continue;
            armour.push_back(id);
            worn_names += fmt(" %d:%u", slot, type);
            break;
        }
    }
    const Image armoured = in_world();
    check(armour.size() >= 4 && actors.hero_pieces().size() >= bare_pieces + 3 && differing(bare, armoured) > 500,
          fmt("Welt: %zu Rüstungsteile angelegt (%s), %zu statt %zu Teile gezeichnet, %d Pixel anders", armour.size(),
              worn_names.c_str(), actors.hero_pieces().size(), bare_pieces, differing(bare, armoured)));
    if (const char* out = std::getenv("SACRED_TEST_SHOTS")) {
        save_bmp(path_join(out, "outfit-world-bare.bmp"), bare);
        save_bmp(path_join(out, "outfit-world-armour.bmp"), armoured);
    }
    for (const uint32_t id : armour) hero.inventory().remove(id);

    // Texturnummern über texture.pak hinaus (Überlagerung Items03.pak, Typ 3999).
    const uint32_t above = items[3999].texture();
    check(above >= world.textures.count() && lookup.get_by_index(above) && pages.get(above),
          fmt("Textur %u des Typs 3999 liegt hinter texture.pak (%u Einträge) und wird geladen", above,
              world.textures.count()));
}

// Schatten der Figuren (0x406FF0, 0x407960): auf dem Boden die Gestalt, schwarz mit Alpha 170, jedes Pixel einmal,
// nach rechts oben geworfen; auf einem Stockwerk die weichen Punkte.
SACRED_TEST_DATA(game_model_shadow) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;  // Seraphim, Start auf Stockwerk 1 der Kapelle
    game::GameSession s(vfs, cfg);
    s.load_all();
    ModelPak models(vfs.require("PAK/models.pak"));
    scene::ActorModels cache(models);
    cache.set_load_per_frame(1000);
    WorldData world(vfs);
    SoftRenderer soft(400, 400);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    scene::ActorScene actors(s, cache, lookup, pages);
    actors.draw_creatures = actors.draw_objects = false;
    constexpr uint32_t kGround = 0xff969696u, kShade = 0xff323232u;  // 150 * (255 - 170) / 255 = 50
    game::View v;
    v.width = v.height = 400;
    v.zoom = 2;
    struct Shot {
        Image img;
        int shade = 0, soft_dark = 0;  // genau die Schattenfarbe; dazwischen (Punkte)
        double dx = 0, dy = 0;         // Schwerpunkt der Schattenfarbe gegen den Fußpunkt
    };
    auto shoot = [&](const game::CellPos& c) {
        s.game().place_hero(c);
        const game::Hero& h = s.game().hero();
        v.cam_x = game::units_to_px_x(h.x, h.y);
        v.cam_y = game::units_to_px_y(h.x, h.y) - s.game().hero_height() * game::kModelPixels * game::kViewCos - 40;
        std::vector<scene::SceneObject> objs;
        actors.collect(v, 1.0, objs);
        Shot r;
        soft.begin_frame(kGround);
        pages.begin_frame();
        for (const scene::SceneObject& o : objs) o.draw(soft);
        soft.end_frame(&r.img);
        const double foot_x = 200, foot_y = 200 + 40 * v.zoom;
        for (int y = 0; y < r.img.height; ++y)
            for (int x = 0; x < r.img.width; ++x) {
                const uint32_t p = r.img.pixels[size_t(y) * size_t(r.img.width) + size_t(x)];
                const int red = int((p >> 16) & 255), green = int((p >> 8) & 255), blue = int(p & 255);
                if (p == kShade) {
                    ++r.shade;
                    r.dx += x - foot_x;
                    r.dy += y - foot_y;
                } else if (red == green && green == blue && red > 52 && red < 148) {
                    ++r.soft_dark;
                }
            }
        if (r.shade) {
            r.dx /= r.shade;
            r.dy /= r.shade;
        }
        return r;
    };
    const Shot ground = shoot(game::CellPos{3237, 2527, 0});
    check(ground.shade > 800 && ground.dx > 25 && ground.dy < -5,
          fmt("Boden: %d Pixel genau im Schatten (Grund 150 -> 50), Schwerpunkt %.0f rechts und %.0f über den Füßen",
              ground.shade, ground.dx, -ground.dy));
    const Shot upstairs = shoot(game::CellPos{3236, 2511, 1});
    check(s.game().hero().floor == 1 && upstairs.shade * 10 < ground.shade && upstairs.soft_dark > 200,
          fmt("Stockwerk: weiche Punkte (%d Zwischentöne) statt der Gestalt (%d Pixel in Schattenfarbe)",
              upstairs.soft_dark, upstairs.shade));
    if (const char* out = std::getenv("SACRED_TEST_SHOTS")) {
        save_bmp(path_join(out, "shadow-ground.bmp"), ground.img);
        save_bmp(path_join(out, "shadow-floor.bmp"), upstairs.img);
    }
}

// Überblenden beim Wechsel der Bewegung (scene::MotionFade, Dauern nach dem Clip-Spieler 0x593320).
SACRED_TEST(game_motion_fade) {
    auto clip = [](float seconds) {
        auto g = std::make_shared<GrnFile>();
        g->animation.duration = seconds;
        return std::shared_ptr<const GrnFile>(g);
    };
    const std::shared_ptr<const GrnFile> stand = clip(2.0f), run = clip(0.6f), strike = clip(1.0f);
    scene::MotionFade f;
    scene::MotionFade::Mix m = f.play({stand, 0.5f, true}, 10.0, 0.15);
    check(!m.from.motion, "erste Bewegung ohne Überblenden");
    m = f.play({stand, 0.6f, true}, 10.1, 0.15);
    check(!m.from.motion, "gleiche Bewegung ohne Überblenden");
    m = f.play({run, 0.0f, true}, 10.2, 0.2);
    check(m.from.motion == stand && m.weight == 0.0f && std::fabs(m.from.t - 0.7f) < 1e-4f,
          "Wechsel: Gewicht 0, die alte läuft weiter");
    m = f.play({run, 0.1f, true}, 10.3, 0.2);
    check(m.from.motion == stand && std::fabs(m.weight - 0.5f) < 1e-4f && std::fabs(m.from.t - 0.8f) < 1e-4f,
          "nach der halben Dauer Gewicht 0,5");
    m = f.play({run, 0.25f, true}, 10.45, 0.2);
    check(!m.from.motion, "nach der Dauer nur noch die neue");
    // Ein Angriff nach dem anderen mit derselben Bewegung: die einmalige beginnt neu und blendet vom Ende.
    f.play({strike, 0.9f, false}, 10.5, 0.25);
    m = f.play({strike, 0.0f, false}, 10.9, 0.25);
    check(m.from.motion == strike && m.from.t <= 0.996f && m.from.t > 0.9f,
          "neu begonnene einmalige Bewegung: von der alten, am Ende gehalten");
    m = f.play({stand, 0.0f, true}, 20.0, 0.15);
    check(!m.from.motion, "lange nicht gezeichnet: kein Überblenden");
}

// Im Spiel: vom Stehen ins Laufen springen die Knochen des Helden ohne Überblenden, mit ihm gleiten sie.
SACRED_TEST_DATA(game_motion_blend) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    ModelPak models(vfs.require("PAK/models.pak"));
    scene::ActorModels cache(models);
    cache.set_load_per_frame(1000);
    WorldData world(vfs);
    SoftRenderer soft(400, 400);
    const char* shots = std::getenv("SACRED_TEST_SHOTS");
    soft.set_raster(shots != nullptr);  // Bilder nur auf Wunsch
    scene::TexturePages pages(soft, world.textures, 512);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    auto largest_step = [&](bool blend) {
        game::GameSession s(vfs, cfg);
        s.load_all();
        s.game().place_hero(game::CellPos{3237, 2527, 0});
        scene::ActorScene actors(s, cache, lookup, pages);
        actors.draw_creatures = actors.draw_objects = false;
        actors.blend_motions = blend;
        game::View v;
        v.width = v.height = 400;
        v.center_on_units(s.game().hero().x, s.game().hero().y);
        std::vector<Mat34> last;
        float worst = 0;
        Image strip(6 * 160, 240);  // Bilder 19 bis 29, jedes zweite
        for (int i = 0; i < 40; ++i) {
            if (i == 20) s.game().walk_to_cell(game::CellPos{3237, 2536, 0});
            s.update(1.0 / 60.0);
            std::vector<scene::SceneObject> objs;
            actors.collect(v, 1.0, objs);
            soft.begin_frame(0xff000000u);
            for (const scene::SceneObject& o : objs) o.draw(soft);
            Image frame;
            soft.end_frame(shots ? &frame : nullptr);
            if (shots && i >= 19 && i <= 29 && i % 2 == 1)
                for (int y = 0; y < 240; ++y)
                    for (int x = 0; x < 160; ++x)
                        strip.pixels[size_t(y) * size_t(strip.width) + size_t((i - 19) / 2 * 160 + x)] =
                            frame.pixels[size_t(y + 40) * size_t(frame.width) + size_t(x + 120)];
            const std::vector<Mat34>& bones = cache.get(s.hero_setup().model, 0)->model->world();
            // Nur die Bilder um das Loslaufen.
            for (size_t b = 0; i >= 20 && i < 24 && b < last.size() && b < bones.size(); ++b)
                worst = (std::max)(worst, distance(last[b], bones[b]));
            last = bones;
        }
        if (shots) save_bmp(path_join(shots, blend ? "blend-with.bmp" : "blend-without.bmp"), strip);
        return worst;
    };
    const float snapped = largest_step(false), blended = largest_step(true);
    check(snapped > 5.0f && blended < snapped * 0.6f,
          fmt("Loslaufen: größter Sprung eines Knochens je Bild %.1f ohne und %.1f mit Überblenden", snapped, blended));
}

// Innenräume mit mehreren Stockwerken (OpenSacred docs/re/drawing.md "Buildings: masks and layers"): Teile und
// Objekte nach dem Gebäudezustand, Treppen, Standhöhen.
SACRED_TEST_DATA(game_floors) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    game::GameSession s(vfs, cfg);
    s.load_all();
    game::Terrain& t = s.terrain();
    game::Game& g = s.game();
    ModelPak models(vfs.require("PAK/models.pak"));
    scene::ActorModels cache(models);
    cache.set_load_per_frame(1000);
    WorldData world(vfs);
    SoftRenderer soft(640, 480);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    scene::ActorScene actors(s, cache, lookup, pages);
    game::SectorStore store(vfs);
    scene::WorldScene sc(soft, world, store, pages, nullptr);
    sc.prefetch_margin = 0;
    sc.building_state = [&g](uint32_t bi) { return g.building_state(bi); };
    const char* shots = std::getenv("SACRED_TEST_SHOTS");
    // Bild um den Helden; name: zum Ablegen.
    auto render = [&](const char* name) {
        const game::Hero& h = g.hero();
        game::View v;
        v.width = 640;
        v.height = 480;
        v.cam_x = game::units_to_px_x(h.x, h.y);
        v.cam_y = game::units_to_px_y(h.x, h.y) - g.hero_height() * game::kModelPixels * game::kViewCos - 40;
        std::vector<scene::SceneObject> objs;
        actors.collect(v, 1.0, objs);
        Image img;
        soft.begin_frame(0xff000000u);
        sc.render(v, 0.0, objs);
        soft.end_frame(&img);
        if (shots && name) save_bmp(path_join(shots, name), img);
        return img;
    };
    auto share_differing = [](const Image& a, const Image& b) {
        size_t n = 0;
        for (size_t i = 0; i < a.pixels.size(); ++i) n += a.pixels[i] != b.pixels[i] ? 1 : 0;
        return double(n) / double(a.pixels.size());
    };
    auto walk = [&](const game::CellPos& to) {
        g.walk_to_cell(to);
        for (int i = 0; i < 900; ++i) g.update(1.0 / 60.0);
    };

    // Haus mit zwei Stockwerken bei 3334,2530: die Treppe führt hinauf und hinunter.
    const game::BuildingRef house = t.building(3334, 2530);
    check(house.valid && t.floor_count(house) == 2, "Haus bei 3334,2530 mit zwei Stockwerken");
    g.place_hero(game::CellPos{3334, 2533, 1});
    check(g.building_state(house.index) == 2, "im Erdgeschoss: Zustand 2");
    const Image below = render("floors-house-1.bmp");
    walk(game::CellPos{3334, 2526, 2});
    check(g.hero().floor == 2 && g.building_state(house.index) == 4,
          fmt("Treppe hinauf: Ebene %d, Zustand %u", g.hero().floor, g.building_state(house.index)));
    const Image above = render("floors-house-2.bmp");
    check(share_differing(below, above) > 0.5,
          fmt("Obergeschoss zeigt andere Teile (%.0f %% der Pixel anders)", share_differing(below, above) * 100));
    // Objekte des Obergeschosses nur, wenn der Zustand es zeigt (gleiche Kamera).
    const int shown_upstairs = actors.stats().objects;
    g.set_building_state(house.index, 1);
    const Image outside = render("floors-house-outside.bmp");
    const int shown_outside = actors.stats().objects;
    g.set_building_state(house.index, 4);
    check(shown_upstairs > shown_outside && share_differing(above, outside) > 0.3,
          fmt("Zustand 1: Dach und Hülle, %d statt %d Objekte", shown_outside, shown_upstairs));
    walk(game::CellPos{3334, 2533, 1});
    check(g.hero().floor == 1 && g.building_state(house.index) == 2,
          fmt("Treppe hinunter: Ebene %d, Zustand %u", g.hero().floor, g.building_state(house.index)));

    // Turm mit drei Stockwerken: Standhöhen aus Static.PAK +0x33 mal 28.
    const game::BuildingRef tower = t.building(3342, 2507);
    check(tower.valid && t.floor_count(tower) == 3, "Gebäude bei 3342,2507 mit drei Stockwerken");
    g.place_hero(game::CellPos{3342, 2507, 2});
    check(g.building_state(house.index) == 1, "versetzt: das verlassene Haus ist wieder zu (Zustand 1)");
    const double second = g.hero_height();
    check(g.building_state(tower.index) == 4, "zweites Stockwerk: Zustand 4");
    const Image two = render("floors-tower-2.bmp");
    g.place_hero(game::CellPos{3347, 2515, 3});
    check(g.building_state(tower.index) == 8 && std::fabs(g.hero_height() - second - 224.0) < 30,
          fmt("drittes Stockwerk: Zustand %u, Höhe %.0f über %.0f im zweiten", g.building_state(tower.index),
              g.hero_height(), second));
    const Image three = render("floors-tower-3.bmp");
    check(share_differing(two, three) > 0.3, "zweites und drittes Stockwerk sehen verschieden aus");
}
