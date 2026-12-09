// Wegpunkte (Teleportersteine) und Auferstehungspunkt gegen die echten Spieldaten (GOG 2.28), ohne Fenster:
// Betreten eines Tors öffnet die Liste, Reisen zwischen freigeschalteten Zielen, Spielstand, Heimatpunkt aus dem
// Skript. Herkunft in docs/module-interact.md "Wegpunkte" und docs/module-combat.md.
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/viewport.h"
#include "hud/hud.h"
#include "hud/map_screens.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "rules/character.h"
#include "script/interpreter.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

struct Travel {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Travel(const std::string& game_dir) : vfs(game_dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        close_windows();
    }
    void step(double secs) {
        for (int i = 0; i < int(secs * 60); ++i) {
            if (!in->paused()) s->update(1.0 / 60.0);
            in->update(1.0 / 60.0);
            s->run_pending_sectors();
        }
    }
    void close_windows() {
        for (int k = 0; k < 8 && in->window_open(); ++k) {
            in->choose(0);
            step(0.1);
        }
    }
    bool at(int cx, int cy, int floor) const {
        const game::Hero& h = s->game().hero();
        return h.cell_x() == cx && h.cell_y() == cy && h.floor == floor;
    }
    // Neben das Tor setzen und hinauflaufen: nur das Laufen löst die Fläche aus.
    void step_onto(int fx, int fy, int cx, int cy) {
        s->game().place_hero(game::CellPos{fx, fy, 0});
        step(0.3);
        close_windows();
        check(in->click_cell(game::CellPos{cx, cy, 0}), "Weg auf das Tor");
        for (int i = 0; i < 80 && !in->portal_menu().open; ++i) step(0.1);
    }
    uint32_t gate_at(int cx, int cy) const {
        for (const game::WorldObject& o : s->population().objects())
            if (!o.gone && interact::is_gate_type(o.type) && o.cx == cx && o.cy == cy) return o.id;
        return 0;
    }
};

}  // namespace

SACRED_TEST_DATA(waypoint_travel) {
    Travel t(game_dir);
    check(t.in->teleporters().empty() && !t.in->portal_menu().open, "am Start nichts freigeschaltet");
    check(!t.in->use_portal(0), "ohne Fenster keine Reise");

    // Schönblick: Tor (3355, 2457), Ankunft (3357, 2459).
    t.step_onto(3355, 2460, 3355, 2457);
    check(t.in->portal_menu().open && !t.in->portal_menu().underworld, "das Tor öffnet die Liste");
    check(t.in->teleporters().count(0) == 1 && t.in->teleporters().size() == 1, "Kennung 0 freigeschaltet");
    check(t.s->game().hero().gait == game::Gait::Stand, "der Held hält an");
    check(t.gate_at(3355, 2457) != 0, "das Tor steht");
    check(!t.in->use_portal(1), "Kernland ist noch gesperrt");
    check(t.in->portal_menu().open, "die gesperrte Zeile lässt das Fenster offen");

    // Kernland: Tor und Ankunft (2642, 3057).
    t.in->close_portals();
    t.step_onto(2642, 3060, 2642, 3057);
    check(t.in->portal_menu().open && t.in->teleporters().count(1) == 1, "Kennung 1 freigeschaltet");

    // Jede Zeile hat einen Text.
    for (bool underworld : {false, true})
        for (const interact::Portal* p : interact::portal_list(underworld)) {
            const std::string text = t.in->display_text(p->label);
            check(!text.empty() && text != p->label, std::string("Text zu ") + p->label);
        }
    std::printf("     %s: %s, %s\n", t.in->display_text("UI_PORTAL_TITLE").c_str(),
                t.in->display_text("UI_PORTAL_SCHOENBLICK").c_str(), t.in->display_text("UI_PORTAL_KERNLAND").c_str());

    check(t.in->use_portal(0), "Reise nach Schönblick");
    check(t.at(3357, 2459, 0) && !t.in->portal_menu().open, "an der Ankunftszelle, Fenster zu");
    t.step(1.0);
    check(t.at(3357, 2459, 0) && !t.in->portal_menu().open, "die Ankunft löst nichts aus");

    // Klick auf das Tor: hingehen, betreten, Liste. Steht er schon darauf, öffnet der Klick sie wieder.
    check(t.in->click_gate(t.gate_at(3355, 2457)), "Klick auf das Tor");
    for (int i = 0; i < 80 && !t.in->portal_menu().open; ++i) t.step(0.1);
    check(t.in->portal_menu().open, "dort angekommen, Liste offen");
    t.in->close_portals();
    const game::Hero& h = t.s->game().hero();
    check(
        h.cell_x() == 3355 && h.cell_y() == 2457 && t.in->click_gate(t.gate_at(3355, 2457)) && t.in->portal_menu().open,
        "Klick auf dem Tor öffnet die Liste wieder");
    check(t.in->click_cell(game::CellPos{3355, 2460, 0}) && !t.in->portal_menu().open, "ein Klick weg schließt sie");

    // Spielstand.
    const std::vector<uint8_t> saved = interact::save_game(*t.s, *t.in);
    Travel u(game_dir);
    std::string error;
    check(interact::load_game(*u.s, *u.in, ByteView(saved.data(), saved.size()), &error), error);
    check(u.in->teleporters() == t.in->teleporters() && u.gate_at(3355, 2457) != 0 && u.gate_at(2642, 3057) != 0,
          "Freischaltungen und Tore bleiben im Spielstand");
}

SACRED_TEST_DATA(waypoint_resurrection) {
    Travel t(game_dir);
    const game::CellPos start = t.s->start_cell();
    game::Combat& cb = t.s->combat();
    check(cb.home().x == start.x && cb.home().y == start.y && cb.home().floor == start.floor,
          "Heimatpunkt am Start ist die Startzelle (StartPosition)");
    // SetNPCState "HERO" 4D:(3355,2534,0) beim Betreten der Quest 22.
    check(t.s->interpreter().run_function("QIS_OnEnter22"), "QIS_OnEnter22 gibt es");
    check(cb.home().x == 3355 && cb.home().y == 2534 && cb.home().floor == 0, "das Skript versetzt den Heimatpunkt");

    const std::vector<uint8_t> saved = interact::save_game(*t.s, *t.in);
    Travel u(game_dir);
    std::string error;
    check(interact::load_game(*u.s, *u.in, ByteView(saved.data(), saved.size()), &error), error);
    game::Combat& ub = u.s->combat();
    check(ub.home().x == 3355 && ub.home().y == 2534, "Heimatpunkt bleibt im Spielstand");

    // Ein Goblinkrieger auf Stufe 40 neben der Heldin (wie combat_hero_death).
    u.close_windows();
    game::Creature c;
    c.type = 76;
    c.hostile = true;
    c.flags = 1;
    c.flags_set = true;
    c.origin = game::Origin::Script;
    const game::Hero& h = u.s->game().hero();
    c.x = c.home_x = h.x + 60.0;
    c.y = c.home_y = h.y;
    c.floor = c.home_floor = h.floor;
    const uint32_t gob = u.s->population().add_creature(c).id;
    game::CreatureFight* gf = ub.ensure(gob);
    gf->level = 40;
    gf->block = rules::compute_creature_block(ub.balance(), *u.s->data().creatures.find(76), 40);
    gf->health = gf->block.max_health;
    for (int i = 0; i < 900 && !ub.hero_dead(); ++i) u.step(0.1);
    check(ub.hero_dead(), "die Heldin fällt");
    for (int i = 0; i < 100 && ub.hero_dead(); ++i) u.step(0.1);
    check(!ub.hero_dead() && u.at(3355, 2534, 0), "sie steht am Heimatpunkt wieder auf (" +
                                                      std::to_string(u.s->game().hero().cell_x()) + ", " +
                                                      std::to_string(u.s->game().hero().cell_y()) + ")");
}

// Reise-Karte (#3748, Einstellung waypoint_map): freigeschaltete Steine auf der Weltkarte wählen statt in der Liste.
SACRED_TEST_DATA(waypoint_map_list) {
    Travel t(game_dir);
    // Zwei Steine freischalten: Schönblick (0) und Kernland (1); der Held steht zuletzt auf dem Tor von Kernland.
    t.step_onto(3355, 2460, 3355, 2457);
    t.in->close_portals();
    t.step_onto(2642, 3060, 2642, 3057);
    check(t.in->portal_menu().open && t.in->teleporters().size() == 2, "zwei Steine frei, die Liste ist offen");

    FontCache fonts;
    Ui ui(fonts);
    const UiScale us = make_ui_scale(1280, 720);
    ui.begin(nullptr, us, UiInput());
    hud::Hud hud;
    hud::MapScreens maps;
    maps.open_stones(ui, hud, *t.s, *t.in);
    check(maps.world_open() && maps.world().travel(), "die Reise-Karte ist offen");

    // Bildschirmpunkt eines Steins: dort, wo die Karte seine Zelle zeichnet.
    const auto point = [&](int id, float& x, float& y) {
        const interact::Portal* p = interact::portal(id);
        maps.world().screen_of(us, game::cell_center_units(p->cx), game::cell_center_units(p->cy), x, y);
    };
    const auto click = [&](float x, float y, bool escape = false) {
        hud::HudInput hi;
        hi.mouse_x = x;
        hi.mouse_y = y;
        hi.left_pressed = !escape;
        hi.key_escape = escape;
        return maps.before_hud(ui, hi, hud::MapInput(), hud, *t.s, false);
    };
    float x = 0, y = 0;
    point(2, x, y);  // nördliche Grenzen: noch gesperrt
    check(click(x, y).stone == -1 && maps.world_open(), "ein gesperrter Stein reagiert nicht");
    point(0, x, y);
    const hud::MapFrame f = click(x, y);
    check(f.stone == 0, "ein Klick auf Schönblick meldet die Kennung 0");
    check(t.in->use_portal(f.stone) && t.at(3357, 2459, 0) && !t.in->portal_menu().open,
          "die Reise geht wie aus der Liste");
    maps.world().close();
    check(!maps.world_open() && !maps.world().travel(), "Karte zu, keine Reise-Karte mehr");

    // Esc schließt ohne Reise; die gewöhnliche Karte (M) kennt keine Steine zur Wahl.
    t.step_onto(2642, 3060, 2642, 3057);
    ui.begin(nullptr, us, UiInput());
    maps.open_stones(ui, hud, *t.s, *t.in);
    check(click(-1, -1, true).stone == -1 && !maps.world_open(), "Esc schließt die Reise-Karte");
    maps.world().open(us, 0, 0);
    check(!maps.world().travel(), "open() öffnet die gewöhnliche Karte");
    point(0, x, y);
    check(click(x, y).stone == -1, "auf der gewöhnlichen Karte wählt ein Klick keinen Stein");
}
