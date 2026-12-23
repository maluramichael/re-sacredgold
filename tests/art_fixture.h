#pragma once
// Gemeinsame Hilfen der Tests der Kampfkünste (test_arts.cpp, test_arts_classes.cpp).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/actors.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/path.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "rules/arts.h"
#include "scene/actor_models.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr double kDt = 1.0 / 60.0;
const int kSeraphimArts[] = {1017, 1018, 1019, 1020, 1054, 1069, 1070, 1071, 1072, 13, 15, 17, 18, 19, 20, 21, 22};

[[maybe_unused]] std::string num(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.3f", v);
    return buf;
}

// Sitzung einer Klasse auf dem Platz vor der Kapelle, mit Bewegungen aus models.pak.
struct ArtFixture {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    std::unique_ptr<ModelPak> pak;
    std::unique_ptr<scene::ActorModels> models;
    ArtFixture(const std::string& dir, int hero_class, bool sync_sectors = false, bool underworld = false)
        : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = hero_class;
        cfg.seed = 7;
        cfg.sync_sectors = sync_sectors;
        cfg.hero.underworld = underworld;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        pak = std::make_unique<ModelPak>(vfs.require("PAK/models.pak"));
        models = std::make_unique<scene::ActorModels>(*pak);
        models->set_motion_table(&s->data().motions);
        s->combat().set_motion_lookup(scene::fight_motion_lookup(*models, s->types()));
        s->combat().set_bone_lookup(scene::fight_bone_lookup(*models, s->types()));
        s->combat().set_hero_protected(true);
        home();
        clear();
    }
    game::Combat& combat() { return s->combat(); }
    game::HeroArts& arts() { return s->combat().arts(); }
    game::HeroCharacter& ch() { return s->character(); }
    const game::Hero& hero() { return s->game().hero(); }
    void home() { s->game().place_hero(game::CellPos{3237, 2527, 0}); }
    void run(double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) {
            if (!in->paused()) s->update(kDt);
            in->update(kDt);
        }
    }
    void clear() {
        const game::Hero& h = hero();
        for (game::Creature& c : s->population().creatures())
            if (std::fabs(c.x - h.x) < 3000 && std::fabs(c.y - h.y) < 3000) c.gone = true;
        s->population().compact();
        run(0.2);
    }
    game::Creature* creature(uint32_t id) {
        for (game::Creature& c : s->population().creatures())
            if (c.id == id && !c.gone) return &c;
        return nullptr;
    }
    // Goblinkrieger der Stufe 5, der nicht stirbt, cells Zellen vom Helden mit freier Sicht.
    uint32_t goblin(int cells, int skip = 0, int type = 76) {
        const game::Hero& h = hero();
        game::Terrain& t = s->terrain();
        static const int dx[8] = {1, 0, -1, 0, 1, -1, 1, -1}, dy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
        for (int r = cells; r < cells + 4; ++r)
            for (int k = 0; k < 8; ++k) {
                const int cx = h.cell_x() + dx[k] * r, cy = h.cell_y() + dy[k] * r;
                if (!t.walkable(cx, cy, 0) || !game::straight_line(t, game::CellPos{cx, cy, 0},
                                                                   game::CellPos{h.cell_x(), h.cell_y(), -1}, nullptr))
                    continue;
                if (skip-- > 0) continue;
                game::Creature c;
                c.type = type;
                c.hostile = true;
                c.flags = 1;
                c.flags_set = true;
                c.origin = game::Origin::Script;
                c.x = c.home_x = game::cell_center_units(cx);
                c.y = c.home_y = game::cell_center_units(cy);
                c.floor = c.home_floor = 0;
                const uint32_t id = s->population().add_creature(c).id;
                game::CreatureFight* f = combat().ensure(id);
                f->level = 5;
                f->block.boss = f->block.champion = false;
                f->health = f->block.max_health = 1000000;
                return id;
            }
        return 0;
    }
    int lost(uint32_t id) {
        const game::CreatureFight* f = combat().fight(id);
        return f ? f->block.max_health - f->health : 0;
    }
    void heal(uint32_t id) {
        if (game::CreatureFight* f = combat().ensure(id)) f->health = f->block.max_health;
    }
    void recharge() {
        for (HeroArt& a : ch().mutable_arts()) a.remaining = 0;
    }
    // Kunst bereit machen, befehlen, bis zum Ende laufen lassen. Gibt die Antwort auf den Befehl.
    game::ArtOrder make(int id, uint32_t target, double limit = 15) {
        recharge();
        const game::Creature* t = target ? creature(target) : nullptr;
        const double x = t ? t->x : hero().x + 80, y = t ? t->y : hero().y;
        const game::ArtOrder o = arts().make(uint16_t(id), target, x, y, 0);
        for (double d = 0; d < limit && arts().busy(); d += kDt) run(kDt);
        return o;
    }
    float remaining(int id) {
        const HeroArt* a = game::find_art(ch(), uint16_t(id));
        return a ? a->remaining : -1;
    }
};

[[maybe_unused]] bool started(game::ArtOrder o) {
    return o == game::ArtOrder::Started || o == game::ArtOrder::Walking;
}

// Flächen der Künste, die als Ringe stehen.
[[maybe_unused]] int rings(ArtFixture& f) {
    int n = 0;
    for (const game::ArtVisual& v : f.arts().visuals()) n += v.kind == game::ArtVisual::Kind::Ring ? 1 : 0;
    return n;
}

// Alles Laufende weg, der Held zurück auf den Platz, keine Kreaturen.
[[maybe_unused]] void again(ArtFixture& f) {
    f.arts().reset();
    f.home();
    f.clear();
}

}  // namespace
