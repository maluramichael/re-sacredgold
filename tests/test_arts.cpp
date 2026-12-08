// Kampfkünste und Zauber im Spiel (engine/game/arts.h, docs/module-combat.md "Kampfkünste im Spiel").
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

std::string num(double v) {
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
    ArtFixture(const std::string& dir, int hero_class) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = hero_class;
        cfg.seed = 7;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        pak = std::make_unique<ModelPak>(vfs.require("PAK/models.pak"));
        models = std::make_unique<scene::ActorModels>(*pak);
        models->set_motion_table(&s->data().motions);
        s->combat().set_motion_lookup(scene::fight_motion_lookup(*models, s->types()));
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
    uint32_t goblin(int cells, int skip = 0) {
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
                c.type = 76;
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

bool started(game::ArtOrder o) {
    return o == game::ArtOrder::Started || o == game::ArtOrder::Walking;
}

}  // namespace

// Ohne Spieldaten: die Tabellen aus der Exe, die Bilder je Kunst und die Abläufe.
SACRED_TEST(combat_arts_tables) {
    const rules::WeaponArtRecord* a = rules::known_weapon_art(1017);
    const rules::SpellRecord* s = rules::known_spell(13);
    check(a && a->regen_base == 9 && a->regen_step == 6 && a->distance == -330 && a->classes == 1,
          "1017: 9 + 6 L, Abstand -330, Seraphim");
    check(s && s->regen_base == 3 && s->regen_step == 2 && rules::spell_pair(*s, 0, 1) == 8 &&
              rules::spell_pair(*s, 2, 1) == 35,
          "Zauber 13: 3 + 2 L, 2 + 6 L physisch, 14 + 21 L magisch");
    const rules::SpellRecord* r = rules::known_spell(51);
    check(r && rules::spell_pair(*r, 0, 1) == 8 && rules::spell_pair(*r, 2, 1) == 10,
          "Geschoss 51: 5 + 3 L physisch, 6 + 4 L magisch");
    std::string missing;
    for (const int id : kSeraphimArts) {
        const bool spell = rules::known_spell(id) != nullptr;
        const hud::ArtImages img = hud::art_images(spell ? 1u : 2u, uint32_t(id));
        if (game::art_style(id) == game::ArtStyle::None || !hud::hud_piece(img.grey) || !hud::hud_piece(img.pale) ||
            !hud::hud_piece(img.vivid) || !game::art_name_text(id))
            missing += " " + std::to_string(id);
    }
    check(missing.empty(), "alle 17 Künste der Seraphim haben Ablauf, drei Bilder und Namen" + missing);
}

// Attacke der Seraphim: sieben Schläge aus den Trefferzeitpunkten ihrer Bewegung, Regeneration wie im Original.
SACRED_TEST_DATA(combat_arts_flurry) {
    ArtFixture f(game_dir, 1);
    const game::MotionTiming m = f.models->fight_timing(f.s->types().get(1).model, game::FightMotion::Slot, 1, 211);
    check(m.valid && m.n_points == 7 && std::fabs(m.points[0] - 0.137f) < 0.002 &&
              std::fabs(m.points[6] - 0.747f) < 0.002,
          "Bewegung 211: sieben Trefferzeitpunkte 0,137 bis 0,747, gefunden " + std::to_string(m.n_points));
    const uint32_t gob = f.goblin(2);
    check(gob != 0, "Goblin gesetzt");
    check(f.ch().arts().size() >= 1 && f.arts().ready(1071), "Vorlage kennt 1071, bereit");
    const game::Creature* t = f.creature(gob);
    const game::ArtOrder o = f.arts().order(gob, t->x, t->y, 0);  // rechte Taste, gewählter Platz
    check(started(o) && f.arts().current() == 1071,
          std::string("rechte Taste führt 1071 aus: ") + game::art_order_name(o));
    bool posed = false;
    for (double d = 0; d < 12 && f.arts().busy(); d += kDt) {
        f.run(kDt);
        posed = posed || f.combat().hero_pose().action == game::FightPose::Action::Art;
    }
    check(posed, "der Held spielt die Bewegung der Kunst");
    check(f.arts().strikes() == 7 && f.lost(gob) > 0, "sieben Schläge, Schaden " + std::to_string(f.lost(gob)));
    check(f.remaining(1071) > 0 && f.remaining(18) == 0, "die Waffenkunst regeneriert, der Zauber nicht");
    check(f.arts().order(gob, t->x, t->y, 0) == game::ArtOrder::Recharging, "nicht bereit: kein zweites Mal");
    f.combat().cancel();
    const int a3 = f.ch().block().attributes[rules::kPhysRegen];
    const double need = f.remaining(1071) / rules::art_regen_speed(a3);
    f.run(need - 0.5);
    check(!f.arts().ready(1071), "kurz vorher noch nicht bereit");
    f.run(1.0);
    check(f.arts().ready(1071), "bereit nach Zeit / (1 + a3 / 100), " + num(need) + " s");
}

// Alle Künste und Zauber der Seraphim an Goblins.
SACRED_TEST_DATA(combat_arts_seraphim) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    check(std::fabs(f.ch().block().spell_factor[rules::kMagic] - 1.4187f) < 0.002,
          "Faktor der Zauber 1,4187, gefunden " + num(f.ch().block().spell_factor[rules::kMagic]));
    std::string unknown;
    for (const int id : kSeraphimArts)
        if (!game::find_art(f.ch(), uint16_t(id))) unknown += " " + std::to_string(id);
    check(unknown.empty() && game::art_slot_count(f.ch()) == 5, "alle gelernt, fünf Plätze" + unknown);

    const uint32_t gob = f.goblin(2);
    const uint32_t gob2 = f.goblin(2, 1);
    check(gob && gob2, "zwei Goblins");

    game::ArtOrder o = f.make(1070, gob);
    check(started(o) && f.arts().strikes() == 1, "1070: ein Schlag");
    o = f.make(1072, gob);
    check(started(o) && f.arts().strikes() == 1, "1072: ein Tritt");
    f.run(4);  // Rückstoß vorbei
    o = f.make(1069, gob);
    int n = f.arts().strikes();
    check(started(o) && n >= 1, "1069: Rundum trifft zwei Goblins, Schläge " + std::to_string(n));
    o = f.make(1020, gob);
    n = f.arts().strikes();
    check(started(o) && n >= 1, "1020: Wirbelschlag trifft, Schläge " + std::to_string(n));
    f.run(5);
    f.home();
    o = f.make(1054, gob);
    n = f.arts().strikes();
    check(started(o) && n >= 1, "1054: Schleuderklingen treffen, Schläge " + std::to_string(n));

    f.home();
    f.clear();
    const uint32_t lone = f.goblin(2);
    o = f.make(1069, lone);
    n = f.arts().strikes();
    check(started(o) && n == 1, "1069: eine einzelne Kreatur trifft der Rundum einmal, Schläge " + std::to_string(n));

    f.home();
    f.clear();
    const uint32_t far = f.goblin(4);
    const game::Creature* t = f.creature(far);
    const double before = std::hypot(t->x - f.hero().x, t->y - f.hero().y);
    o = f.make(1017, far);
    check(started(o) && f.arts().strikes() == 1, "1017: Sprung mit einem Schlag");
    t = f.creature(far);
    const double after = std::hypot(t->x - f.hero().x, t->y - f.hero().y);
    check(after < before - 80, "1017: der Held landet beim Ziel (" + num(before) + " -> " + num(after) + ")");

    f.home();
    f.clear();
    const uint32_t g3 = f.goblin(3);
    f.combat().take_events();
    const game::ArtOrder bolt = f.make(13, g3);
    check(started(bolt) && f.lost(g3) > 0, "13: Blitz trifft sicher, Schaden " + std::to_string(f.lost(g3)));
    bool cast = false, act = false;
    for (const game::CombatEvent& e : f.combat().take_events()) {
        cast = cast || e.sound == 2034;
        act = act || e.sound == 2041;
    }
    check(cast && act, "13: Töne 2034 beim Wirken und 2041 bei der Tat");
    check(f.make(13, 0) == game::ArtOrder::NoTarget, "13 braucht ein Ziel");

    f.heal(g3);
    check(started(f.make(15, g3)), "15: Heiliges Licht");
    const int light = f.lost(g3);
    f.run(3);
    check(f.lost(g3) > light, "15: die Fläche trifft jede Sekunde");

    f.home();
    f.clear();
    check(started(f.make(17, 0)) && f.arts().effect_left(17) > 40, "17: Lichtklingen 44 + L Sekunden");
    check(f.make(17, 0) == game::ArtOrder::Locked, "17: gesperrt, solange sie halten");
    const uint32_t near = f.goblin(1);
    f.run(2.5);
    check(f.lost(near) > 0, "17: Klingen treffen nahe Gegner");

    f.arts().reset();
    f.home();
    f.clear();
    check(started(f.make(20, 0)) && f.arts().effect_left(20) > 40, "20: Licht");
    const uint32_t living = f.goblin(2);
    f.run(2.5);
    check(f.lost(living) == 0, "20: trifft nur Untote, Dämonen und Geister, keinen Goblin");

    f.arts().reset();
    f.home();
    f.clear();
    const uint32_t g18 = f.goblin(3);
    check(started(f.make(18, g18, 6)), "18: Verwirrung");
    check(f.arts().holds(g18) && f.arts().held_left(g18) <= 3.0 && f.arts().held_left(g18) > 1.0,
          "18: 3 s auf einen Goblin der Stufe 5 (im Original gesehen), noch " + num(f.arts().held_left(g18)));
    const uint64_t strikes = f.combat().stats().creature_strikes;
    f.run(1.0);
    check(f.combat().stats().creature_strikes == strikes, "18: der Verwirrte schlägt nicht");
    f.run(3);
    check(!f.arts().holds(g18), "18: danach vorbei");

    f.home();
    f.clear();
    const uint32_t a = f.goblin(2), b = f.goblin(2, 1);
    check(started(f.make(19, a, 6)) && f.arts().converted(a), "19: Bekehrung");
    check(!f.combat().attackable(a), "19: der Bekehrte ist kein Feind");
    f.run(6);
    check(f.lost(b) > 0, "19: er greift den anderen Goblin an");

    f.home();
    f.clear();
    const float attack = f.ch().block().attack;
    check(started(f.make(21, 0)), "21: Glaubensstärke");
    f.run(2);
    check(f.ch().block().attack > attack * 1.5f && f.arts().effect_left(21) > 40,
          "21: A von " + num(attack) + " auf " + num(f.ch().block().attack));
    check(started(f.make(22, 0)) && f.arts().effect_left(22) > 40, "22: Lichtschild");
    int turned = 0;
    for (int i = 0; i < 200; ++i) turned += f.arts().turns_arrow(5) ? 1 : 0;
    check(turned > 100 && turned < 160, "22: lenkt etwa 2(5L+9)/(L'+9+c) ab, " + std::to_string(turned) + " von 200");

    o = f.make(1019, 0);
    check(started(o) && f.arts().effect_left(1019) > 28, "1019: 29,5 + 0,5 L Sekunden");
    const uint32_t shot = f.goblin(5);
    check(f.arts().shoots(260), "1019: jeder Angriff ist ein Schuss");
    f.combat().attack(shot);
    f.run(4);
    check(f.lost(shot) > 0 && std::hypot(f.creature(shot)->x - f.hero().x, f.creature(shot)->y - f.hero().y) > 0,
          "1019: Geschosse treffen, Schaden " + std::to_string(f.lost(shot)));
    f.run(31);
    check(f.arts().effect_left(1019) == 0 && !f.arts().shoots(260), "1019: endet");

    f.home();
    f.clear();
    check(started(f.make(1018, 0)) && f.arts().effect_left(1018) > 24,
          "1018: BFG, 30 s ab der Tat in der Mitte der Bewegung");
    check(f.arts().shoots(260) && !f.arts().shoots(150), "1018: schießt ab 200");
    const uint32_t bfg = f.goblin(5);
    f.combat().attack(bfg);
    f.run(4);
    check(f.lost(bfg) > 0, "1018: Geschoss trifft, Schaden " + std::to_string(f.lost(bfg)));
}

// Die Künste der anderen Klassen laufen an, enden und wirken.
SACRED_TEST_DATA(combat_arts_classes) {
    for (const int cls : {2, 3, 4, 5, 6, 8, 9}) {
        ArtFixture f(game_dir, cls);
        f.arts().learn_all();
        const std::vector<HeroArt> known = f.ch().arts();
        int made = 0, hits = 0;
        std::string failed;
        for (const HeroArt& a : known) {
            if (game::art_style(a.id) == game::ArtStyle::None) continue;
            f.home();
            f.clear();
            const uint32_t gob = f.goblin(2);
            const rules::SpellRecord* s = rules::known_spell(a.id);
            const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id);
            const int launch = s ? s->launch : w->launch;
            const game::ArtOrder o = f.make(a.id, launch == rules::kLaunchEnemy || !launch ? gob : 0);
            f.run(1.5);
            if (!started(o) || f.arts().busy() || f.remaining(a.id) < 0)
                failed += " " + std::to_string(a.id) + " " + game::art_order_name(o);
            ++made;
            hits += f.lost(gob) > 0 ? 1 : 0;
        }
        check(made >= 2 && failed.empty() && hits >= 1, "Klasse " + std::to_string(cls) + ": " + std::to_string(made) +
                                                            " Künste, " + std::to_string(hits) + " mit Schaden" +
                                                            failed);
    }
}

// Plätze der Leiste: Klick wählt, rechte Taste legt die nächste Kunst darauf.
SACRED_TEST_DATA(combat_arts_bar) {
    ArtFixture f(game_dir, 1);
    f.arts().learn_all();
    game::HeroCharacter& hero = f.ch();
    game::fill_art_bar(hero);
    check(hero.art_bar().ids[0] == 1071 && hero.art_bar().selected == 0, "erster Platz: 1071, gewählt");
    FontCache fonts;
    Ui ui(fonts);
    const UiScale us = make_ui_scale(1024, 768);
    ui.begin(nullptr, us, UiInput());
    hud::Hud h;
    hud::HudInput in;
    check(hud::Hud::target("art", us, 1, hero.level(), in.mouse_x, in.mouse_y), "Ziel art");
    in.mouse_x += 66 * us.scale;  // zweiter Platz
    in.left_pressed = true;
    hud::HudFrame out = h.frame(ui, in, hero, 720);
    check(out.over_ui && hero.art_bar().selected == 1, "Klick wählt den zweiten Platz");
    const uint16_t was = hero.art_bar().ids[1];
    in.left_pressed = false;
    in.right_pressed = true;
    h.frame(ui, in, hero, 720);
    check(hero.art_bar().ids[1] != was && hero.art_bar().ids[1] != 0, "rechte Taste legt eine andere Kunst darauf");
    std::vector<uint16_t> ids(std::begin(hero.art_bar().ids), std::end(hero.art_bar().ids));
    std::sort(ids.begin(), ids.end());
    check(std::adjacent_find(ids.begin(), ids.end()) == ids.end(), "keine Kunst doppelt");
}
