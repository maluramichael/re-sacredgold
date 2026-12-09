// Cheat-Menü im Spiel (#3747, engine/hud/cheat_menu, engine/flow/cheat_actions, docs/module-hud.md "Cheat-Menü"):
// das Fenster als reine Logik (Klicks, Eingabefelder), die Wirkung jedes Befehls auf eine echte Sitzung, die Marke im
// Spielstand und dass Stände ohne Cheat unberührt bleiben.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "flow/cheat_actions.h"
#include "flow/cheats.h"
#include "game/cheat_mark.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/path.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/viewport.h"
#include "hud/cheat_menu.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "scene/actor_models.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

// Ein Bild des Fensters ohne Renderer: Maus an (x, y), optional gedrückt, optional getippt.
struct MenuRig {
    FontCache fonts;
    Ui ui{fonts};
    hud::CheatMenu menu;
    Cheats state;
    UiScale scale = make_ui_scale(1280, 720);
    void frame(float x, float y, bool pressed, const std::string& typed = std::string(), bool enter = false,
               bool backspace = false) {
        UiInput in;
        in.mouse_x = x;
        in.mouse_y = y;
        in.mouse_pressed = pressed;
        in.typed = typed;
        in.key_enter = enter;
        in.key_backspace = backspace;
        ui.begin(nullptr, scale, in);
        menu.frame(ui, in, state);
    }
    // Klick auf den benannten Knopf (zwei Bilder: Lage lernen, drücken).
    bool click(const std::string& name) {
        frame(-1, -1, false);
        float x = 0, y = 0;
        if (!menu.target(name, x, y)) return false;
        frame(x, y, true);
        return true;
    }
};

constexpr double kDt = 1.0 / 60.0;

struct Fixture {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    std::unique_ptr<ModelPak> pak;
    std::unique_ptr<scene::ActorModels> models;
    Fixture(const std::string& dir, uint32_t seed) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.seed = seed;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        pak = std::make_unique<ModelPak>(vfs.require("PAK/models.pak"));
        models = std::make_unique<scene::ActorModels>(*pak);
        models->set_motion_table(&s->data().motions);
        s->combat().set_motion_lookup(scene::fight_motion_lookup(*models, s->types()));
        s->game().place_hero(game::CellPos{3237, 2527, 0});
        // Alle anderen Kreaturen um den Helden aus dem Weg.
        const game::Hero& h = s->game().hero();
        for (game::Creature& c : s->population().creatures())
            if (std::fabs(c.x - h.x) < 1500 && std::fabs(c.y - h.y) < 1500) c.gone = true;
        s->population().compact();
    }
    void run(double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) {
            if (!in->paused()) s->update(kDt);
            in->update(kDt);
        }
    }
    // Feindliche Kreatur etwa cells Zellen vom Helden mit freier Sichtlinie (wie test_combat).
    uint32_t spawn(int32_t type, int cells) {
        const game::Hero& h = s->game().hero();
        game::Terrain& t = s->terrain();
        static const int dx[8] = {1, 0, -1, 0, 1, -1, 1, -1}, dy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
        for (int r = cells; r < cells + 6; ++r)
            for (int k = 0; k < 8; ++k) {
                const int cx = h.cell_x() + dx[k] * r, cy = h.cell_y() + dy[k] * r;
                if (!t.walkable(cx, cy, 0)) continue;
                if (!game::straight_line(t, game::CellPos{cx, cy, 0}, game::CellPos{h.cell_x(), h.cell_y(), -1},
                                         nullptr))
                    continue;
                game::Creature c;
                c.type = type;
                c.hostile = true;
                c.flags = 1u;
                c.flags_set = true;
                c.origin = game::Origin::Script;
                c.x = c.home_x = game::cell_center_units(cx);
                c.y = c.home_y = game::cell_center_units(cy);
                c.floor = c.home_floor = 0;
                return s->population().add_creature(c).id;
            }
        return 0;
    }
    bool alive(uint32_t id) {
        const game::CreatureFight* f = s->combat().fight(id);
        return !f || (f->phase != game::CreatureFight::Phase::Dying && f->phase != game::CreatureFight::Phase::Dead);
    }
};

}  // namespace

SACRED_TEST(cheat_menu_window) {
    MenuRig rig;
    rig.frame(-1, -1, false);
    check(!rig.menu.is_open() && !rig.menu.over(500, 300), "zu: kein Fenster, nichts darüber");
    float x = 0, y = 0;
    check(!rig.menu.target("god", x, y), "zu: keine Knöpfe");

    rig.menu.open();
    rig.frame(-1, -1, false);
    check(rig.menu.is_open() && rig.menu.target("god", x, y) && rig.menu.over(x, y), "offen: Knopf und Fenster da");

    const struct {
        const char* name;
        CheatKind kind;
        int64_t value;
    } kButtons[] = {
        {"god", CheatKind::God, 0},           {"kill", CheatKind::Kill, 0},     {"unseen", CheatKind::Unseen, 0},
        {"speed", CheatKind::Speed, 0},       {"heal", CheatKind::Heal, 0},     {"killall", CheatKind::KillInSight, 0},
        {"level", CheatKind::Level, 0},       {"arts", CheatKind::Arts, 0},     {"attr", CheatKind::AttributePoints, 5},
        {"skill", CheatKind::SkillPoints, 5}, {"gold1", CheatKind::Gold, 1000}, {"gold2", CheatKind::Gold, 100000}};
    std::string wrong;
    for (const auto& b : kButtons) {
        rig.menu.take_commands();
        const bool found = rig.click(b.name);
        const std::vector<CheatCommand> cmds = rig.menu.take_commands();
        if (!found || cmds.size() != 1 || cmds[0].kind != b.kind || cmds[0].value != b.value)
            wrong += std::string(" ") + b.name;
    }
    check(wrong.empty(), "jeder Knopf gibt genau seinen Befehl:" + wrong);

    // Typnummer eintippen: nur Ziffern, höchstens neun, Rücktaste, Eingabe gibt den Gegenstand.
    rig.click("item_field");
    rig.frame(-1, -1, false, "30a1b5x");
    rig.frame(-1, -1, false, std::string(), false, true);  // Rücktaste: die 5 geht
    rig.frame(-1, -1, false, "75");
    rig.frame(-1, -1, false, std::string(), true);
    std::vector<CheatCommand> cmds = rig.menu.take_commands();
    check(cmds.size() == 1 && cmds[0].kind == CheatKind::Item && cmds[0].value == 30175,
          "Typnummer 30175 aus \"30a1b5x\", Rücktaste und \"75\": " +
              (cmds.empty() ? std::string("kein Befehl") : std::to_string(cmds[0].value)));
    rig.click("gold_field");
    rig.frame(-1, -1, false, "12345678901234");
    rig.click("gold_give");
    cmds = rig.menu.take_commands();
    check(cmds.size() == 1 && cmds[0].kind == CheatKind::Gold && cmds[0].value == 123456789,
          "Gold höchstens neun Ziffern, Knopf gibt");
    rig.click("item_give");
    cmds = rig.menu.take_commands();
    check(cmds.size() == 1 && cmds[0].kind == CheatKind::Item && cmds[0].value == 30175,
          "der Knopf gibt die getippte Typnummer noch einmal (das Feld bleibt)");
    MenuRig empty;
    empty.menu.open();
    empty.click("item_give");
    empty.click("gold_give");
    check(empty.menu.take_commands().empty(), "leere Felder: Geben tut nichts");

    // Ein Klick neben die Felder nimmt den Fokus: Ziffern gehen dann ins Leere.
    rig.frame(-1, -1, true);
    rig.frame(-1, -1, false, "9", true);
    check(rig.menu.take_commands().empty(), "ohne Fokus tippt nichts");

    rig.menu.set_status("Health full");
    rig.menu.close();
    rig.frame(-1, -1, false);
    check(!rig.menu.is_open() && !rig.menu.target("god", x, y) && !rig.menu.over(500, 300) &&
              rig.menu.status() == "Health full",
          "zu: wieder nichts, die Antwortzeile bleibt");
}

SACRED_TEST(cheat_speed_steps) {
    check(flow::next_cheat_speed(1.0) == 2.0 && flow::next_cheat_speed(2.0) == 3.0 &&
              flow::next_cheat_speed(3.0) == 5.0 && flow::next_cheat_speed(5.0) == 10.0 &&
              flow::next_cheat_speed(10.0) == 1.0 && flow::next_cheat_speed(4.0) == 5.0,
          "Tempo schaltet 1, 2, 3, 5, 10 und wieder 1");
}

SACRED_TEST_DATA(cheat_actions_session) {
    Fixture f(game_dir, 7);
    game::GameSession& s = *f.s;
    game::HeroCharacter& hero = s.character();
    Cheats cheats;
    check(!s.cheated(), "frische Sitzung ohne Marke");

    // Was nicht geht, setzt keine Marke.
    check(!flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Item, 999999}).empty() && !s.cheated(),
          "unbekannter Typ: Meldung, keine Marke");
    check(!flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Item, 0}).empty() && !s.cheated(),
          "Typ 0: keine Marke");
    // Kreaturen (76 Goblinkrieger) und Tore (802) sind keine Gegenstände für den Rucksack.
    const size_t before = hero.inventory().items().size();
    const std::string goblin = flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Item, 76});
    const std::string gate = flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Item, 802});
    check(goblin.find("not an item") != std::string::npos && gate.find("not an item") != std::string::npos &&
              hero.inventory().items().size() == before && !s.cheated(),
          "Typ 76 und 802: kein Gegenstand, nichts im Rucksack, keine Marke");
    check(!flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Gold, 0}).empty() && !s.cheated(),
          "Gold 0: keine Marke");
    check(!flow::apply_cheat(s, cheats, CheatCommand{CheatKind::KillInSight, 0}).empty() && !s.cheated(),
          "niemand in Sicht: keine Marke");

    // Gold, Gegenstand, Stufe, Punkte.
    const uint32_t gold0 = hero.inventory().gold();
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Gold, 1500});
    check(hero.inventory().gold() == gold0 + 1500 && s.cheated(), "Gold dazu, Marke gesetzt");
    const size_t items = hero.inventory().items().size();
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Item, 3081});
    check(hero.inventory().items().size() == items + 1, "Gegenstand 3081 liegt im Rucksack");
    const int level0 = hero.level();
    const int attr0 = hero.attribute_points(), skill0 = hero.skill_points();
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Level, 0});
    check(hero.level() == level0 + 1, "eine Stufe höher");
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::AttributePoints, 5});
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::SkillPoints, 5});
    check(hero.attribute_points() >= attr0 + 5 && hero.skill_points() >= skill0 + 5, "Punkte dazu");

    // Heilen.
    hero.set_health(1);
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Heal, 0});
    check(hero.health() == hero.max_health(), "Leben voll");

    // Tempo.
    const double run0 = s.game().config().run_speed;
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Speed, 0});
    check(cheats.speed == 2.0 && std::fabs(s.game().config().run_speed - 2.0 * run0) < 1e-9 &&
              s.config().hero_speed == 2.0,
          "Tempo 2x auch am laufenden Helden");
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Speed, 1});
    check(std::fabs(s.game().config().run_speed - run0) < 1e-9, "Tempo 1x wieder");

    // Schalter.
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::God, 0});
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Unseen, 0});
    check(cheats.god && cheats.unseen && s.combat().cheat_unseen(), "Unverwundbar und Gegner aus an");
    flow::apply_cheat(s, cheats, CheatCommand{CheatKind::Unseen, 0});
    check(!cheats.unseen && !s.combat().cheat_unseen(), "Gegner aus wieder aus");
}

SACRED_TEST_DATA(cheat_enemies_off_and_kill_all) {
    // Ohne Cheat bemerkt ein Wolf die stehende Heldin sofort (wie combat_creature_attacks) ...
    {
        Fixture f(game_dir, 7);
        const uint32_t wolf = f.spawn(512, 6);
        check(wolf != 0, "Wolf in der Nähe");
        f.run(2.0);
        const game::CreatureFight* wf = f.s->combat().fight(wolf);
        check(wf && wf->phase != game::CreatureFight::Phase::Idle, "ohne Cheat: der Wolf bemerkt die Heldin");
    }
    // ... mit "Gegner aus" bleibt er ruhig und beißt nicht.
    {
        Fixture f(game_dir, 7);
        Cheats cheats;
        flow::apply_cheat(*f.s, cheats, CheatCommand{CheatKind::Unseen, 0});
        const uint32_t wolf = f.spawn(512, 6);
        const int h0 = f.s->character().health();
        f.run(10.0);
        const game::CreatureFight* wf = f.s->combat().fight(wolf);
        check(!wf || wf->phase == game::CreatureFight::Phase::Idle, "mit Gegner aus: der Wolf bemerkt sie nicht");
        check(f.s->character().health() == h0 && f.s->combat().stats().creature_strikes == 0, "kein Biss");
    }
    // Alle in Sicht töten: Erfahrung, Zählung, Marke; wer nicht in Sicht ist, bleibt.
    {
        Fixture f(game_dir, 99);
        Cheats cheats;
        const uint32_t a = f.spawn(512, 4), b = f.spawn(512, 6), c = f.spawn(512, 8);
        check(a && b && c && a != b && b != c, "drei Wölfe");
        // Einer weit hinter der Sichtweite.
        game::Creature far;
        far.type = 512;
        far.hostile = true;
        far.flags = 1u;
        far.flags_set = true;
        far.origin = game::Origin::Script;
        far.x = far.home_x = f.s->game().hero().x + 5000;
        far.y = far.home_y = f.s->game().hero().y;
        far.floor = far.home_floor = 0;
        const uint32_t distant = f.s->population().add_creature(far).id;
        const uint32_t xp0 = f.s->character().experience();
        const uint64_t kills0 = f.s->combat().stats().kills;
        const std::string msg = flow::apply_cheat(*f.s, cheats, CheatCommand{CheatKind::KillInSight, 0});
        check(!f.alive(a) && !f.alive(b) && !f.alive(c), "alle drei im Sichtbereich sind tot: " + msg);
        check(f.alive(distant), "der Wolf weit außerhalb lebt");
        check(f.s->combat().stats().kills == kills0 + 3 && f.s->character().experience() > xp0,
              "gezählt wie Tötungen des Helden, Erfahrung vergeben");
        check(f.s->cheated(), "Marke gesetzt");
    }
}

SACRED_TEST_DATA(cheat_mark_in_save) {
    Fixture f(game_dir, 7);
    // Sauberer Stand: kein Abschnitt, keine Marke.
    const std::vector<uint8_t> clean = interact::save_game(*f.s, *f.in);
    check(!game::cheat_mark_in(ByteView(clean.data(), clean.size())), "sauberer Stand ohne Marke");
    check(game::find_save_section(ByteView(clean.data(), clean.size()), game::kCheatSaveTag).data == nullptr,
          "sauberer Stand ohne Abschnitt CHT1 (Bytes wie vorher)");

    Cheats cheats;
    flow::apply_cheat(*f.s, cheats, CheatCommand{CheatKind::Gold, 10});
    const std::vector<uint8_t> marked = interact::save_game(*f.s, *f.in);
    check(game::cheat_mark_in(ByteView(marked.data(), marked.size())) && marked.size() > clean.size(),
          "Stand nach Cheat trägt die Marke");

    // Laden: die Marke kommt mit, und sie bleibt im nächsten Spielstand.
    Fixture g(game_dir, 7);
    std::string error;
    check(!g.s->cheated(), "frische Sitzung sauber");
    check(interact::load_game(*g.s, *g.in, ByteView(marked.data(), marked.size()), &error), error);
    check(g.s->cheated(), "geladener Stand mit Marke: Sitzung markiert");
    const std::vector<uint8_t> again = interact::save_game(*g.s, *g.in);
    check(game::cheat_mark_in(ByteView(again.data(), again.size())), "die Marke überlebt das nächste Speichern");

    // Ein Stand ohne Abschnitt (älter oder sauber) lädt sauber.
    Fixture h(game_dir, 7);
    check(interact::load_game(*h.s, *h.in, ByteView(clean.data(), clean.size()), &error), error);
    check(!h.s->cheated(), "Stand ohne Abschnitt: Sitzung sauber");

    // Ein kaputter Abschnitt zählt nicht als Marke.
    check(!game::cheat_mark_in(ByteView()), "leerer Puffer: keine Marke");
}
