// Stufenaufstieg (Karte 3717): Punkte je Stufe wie 0x57E160, Verteilen über die "+" des Statistikfensters, offene
// Wahl neuer Fertigkeiten im Spielstand und der Autopilot, der die Punkte nur mit der Maus verteilt.
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "flow/autopilot.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/viewport.h"
#include "hud/hud.h"
#include "interact/interaction.h"
#include "re/inflate.h"
#include "rules/character.h"
#include "ui/font.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::unique_ptr<game::GameSession> make_session(Vfs& vfs) {
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.sector_functions = false;
    auto s = std::make_unique<game::GameSession>(vfs, cfg);
    s->load_all();
    return s;
}

// Erfahrung bis in die Stufe.
void raise_to(game::HeroCharacter& h, int level) {
    h.add_experience(rules::experience_for_level(level - 1) - h.experience());
}

// Die Oberfläche ohne Fenster, mit Klicks auf benannte Ziele.
struct Screen {
    FontCache fonts;
    Ui ui{fonts};
    hud::Hud hud;
    UiScale us;
    Screen(int w, int h) : us(make_ui_scale(w, h)) { ui.begin(nullptr, us, UiInput()); }
    void click(game::HeroCharacter& hero, const std::string& target) {
        hud::HudInput in;
        hud::Hud::target(target, us, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y);
        in.left_pressed = true;
        hud.frame(ui, in, hero, 720);
    }
};

}  // namespace

SACRED_TEST_DATA(levelup_points) {
    Vfs vfs(game_dir, "");
    const GameData g = GameData::load(vfs);
    game::HeroCharacter h(g, 1);
    check(h.sheet().skills.size() == 2 && !h.has_points(), "Seraphim beginnt mit zwei Fertigkeiten ohne Punkte");
    raise_to(h, 2);
    check(h.level() == 2 && h.attribute_points() == 1 && h.skill_points() == 1 && h.skills_to_learn() == 0,
          "Stufe 2: 1 Attributpunkt, ceil(2/2) = 1 Fertigkeitspunkt");
    raise_to(h, 3);
    check(h.attribute_points() == 2 && h.skill_points() == 3 && h.skills_to_learn() == 1,
          "Stufe 3 (skilllearn1): n = 3, also 2 Punkte, eine Wahl offen");
    raise_to(h, 6);
    check(h.attribute_points() == 5 && h.skill_points() == 9 && h.skills_to_learn() == 2,
          "bis Stufe 6: 9 Fertigkeitspunkte, zwei Wahlen");
    game::HeroCharacter jump(g, 1);
    raise_to(jump, 6);
    check(jump.attribute_points() == 5 && jump.skill_points() == 9 && jump.skills_to_learn() == 2,
          "ein Sprung von 1 auf 6 gibt dasselbe");
    // Angebot der Seraphim (Creature.pak +0x16 ohne die zwei gehaltenen).
    const std::vector<int> want = {12, 25, 1, 3, 4, 10, 9, 22};
    check(h.learnable_skills() == want, "die ersten acht Fertigkeiten zur Wahl");
}

SACRED_TEST_DATA(levelup_hud) {
    Vfs vfs(game_dir, "");
    const GameData g = GameData::load(vfs);
    const int res[][2] = {{1024, 768}, {1920, 1080}, {800, 600}};
    for (const auto& r : res) {
        game::HeroCharacter h(g, 1);
        raise_to(h, 3);
        h.set_health(100);
        Screen sc(r[0], r[1]);
        sc.click(h, "points");
        const bool opened = sc.hud.inventory_open() && sc.hud.character_open() && !sc.hud.showing_attributes();

        // Fertigkeit: Grundstufe 1 steigt bis zur Heldenstufe 3, dann kein Punkt mehr.
        const int first = h.sheet().skills[0].level, free = h.skill_points();
        sc.click(h, "plus:0");
        sc.click(h, "plus:0");
        sc.click(h, "plus:0");
        const bool capped = first == 1 && h.sheet().skills[0].level == 3 && h.skill_points() == free - 2;

        // Erster freier Platz: Lernmodus, dann die erste angebotene Fertigkeit.
        sc.click(h, "plus:2");
        const bool learning = sc.hud.learning_skill();
        const int offered = h.learnable_skills().front();
        sc.click(h, "plus:0");
        const bool learnt = h.sheet().skills.size() == 3 && h.sheet().skills[2].id == offered &&
                            h.sheet().skills[2].level == 1 && h.skills_to_learn() == 0 && !sc.hud.learning_skill();

        // Attribute: erst nach der Kopfleiste, die Werte steigen, das Leben bleibt.
        sc.click(h, "header");
        const int strength = h.block().attributes[rules::kStrength], most = h.max_health();
        sc.click(h, "plus:0");
        sc.click(h, "plus:0");
        sc.click(h, "plus:0");  // nur zwei Punkte frei
        const bool spent = h.sheet().stats.spent[rules::kStrength] == 2 && h.attribute_points() == 0 &&
                           h.block().attributes[rules::kStrength] == strength + 2 && most == 155 &&
                           h.max_health() == 161 && h.health() == 100;
        sc.click(h, "close");
        check(opened && capped && learning && learnt && spent && !sc.hud.character_open(),
              std::to_string(r[0]) + "x" + std::to_string(r[1]) +
                  ": + öffnet das Fenster, Fertigkeit bis zur Heldenstufe, neue lernen, Attribute verteilen");
    }
}

SACRED_TEST_DATA(levelup_save) {
    Vfs vfs(game_dir, "");
    std::vector<uint8_t> buf;
    int skill_points = 0;
    {
        auto s = make_session(vfs);
        game::HeroCharacter& h = s->character();
        raise_to(h, 6);
        check(h.spend_attribute(rules::kDexterity) && h.raise_skill(1) && h.learn_skill(h.learnable_skills().front()),
              "ein Punkt je Art verteilt");
        skill_points = h.skill_points();
        buf = game::save_session(*s);
    }
    const auto same = [&](const game::HeroCharacter& h) {
        return h.attribute_points() == 4 && h.skill_points() == skill_points && h.skills_to_learn() == 1 &&
               h.sheet().stats.spent[rules::kDexterity] == 1 && h.sheet().skills.size() == 3 &&
               h.sheet().skills[1].level == 2 && h.sheet().skills[2].level == 1;
    };
    std::string err;
    auto q = make_session(vfs);
    check(game::load_session_state(*q, ByteView(buf.data(), buf.size()), &err) && same(q->character()),
          "verteilte und freie Punkte, Fertigkeiten und offene Wahl aus dem Stand " + err);

    // Stand von früher ohne den Abschnitt LERN.
    const ByteView body = game::find_save_section(ByteView(buf.data(), buf.size()), game::save_tag('L', 'E', 'R', 'N'));
    check(body.data != nullptr, "der Stand hat den Abschnitt LERN");
    if (!body.data) return;
    std::vector<uint8_t> old = buf;
    const size_t at = size_t(body.data - buf.data()) - 8;
    old.erase(old.begin() + std::ptrdiff_t(at), old.begin() + std::ptrdiff_t(at + 8 + body.size));
    const uint32_t crc = re::crc32(old.data(), old.size() - 12);
    std::memcpy(old.data() + old.size() - 4, &crc, 4);
    auto o = make_session(vfs);
    check(game::load_session_state(*o, ByteView(old.data(), old.size()), &err) && same(o->character()),
          "alter Stand: die offene Wahl folgt aus Stufe und Fertigkeiten " + err);
}

namespace {

// Der Autopilot sieht eine echte Sitzung und die echte Oberfläche; seine Eingaben gehen nur als Maus hinein.
struct PilotView final : flow::AutopilotView {
    game::GameSession& s;
    interact::Interaction& in;
    Screen screen{1024, 768};
    game::View view;
    std::vector<scene::ActorHit> none;
    PilotView(game::GameSession& session, interact::Interaction& i) : s(session), in(i) {}
    flow::State state() const override { return flow::State::Playing; }
    game::GameSession* session() override { return &s; }
    const interact::Interaction* interaction() override { return &in; }
    const game::View& camera() const override { return view; }
    int width() const override { return 1024; }
    int height() const override { return 768; }
    bool target(const std::string& name, float& x, float& y) override {
        if (name.compare(0, 4, "hud:") != 0) return false;
        const game::HeroCharacter& h = s.character();
        return hud::Hud::target(name.substr(4), screen.us, h.hero_class(), h.level(), x, y);
    }
    flow::AutopilotPick pick(float, float) override { return {}; }
    const std::vector<scene::ActorHit>& hits() override { return none; }
    bool item_label(uint32_t, float&, float&) override { return false; }
    bool dialog_point(int, float&, float&) override { return false; }
    bool inventory_open() const override { return screen.hud.inventory_open(); }
    bool showing_attributes() const override { return screen.hud.showing_attributes(); }
    bool learning_skill() const override { return screen.hud.learning_skill(); }
};

}  // namespace

SACRED_TEST_DATA(levelup_pilot) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    interact::Interaction in(s);
    s.load_all();
    for (int i = 0; i < 20 && in.window_open(); ++i) in.choose(0);
    game::HeroCharacter& h = s.character();
    raise_to(h, 3);
    const std::string here = std::to_string(s.game().hero().cell_x()) + " " + std::to_string(s.game().hero().cell_y());
    flow::Autopilot pilot({flow::parse_route("probe", "walk " + here)}, "", [](const std::string&) {});
    PilotView v(s, in);
    bool left = false, commands = false;
    for (int i = 0; i < 3000 && pilot.result() == flow::AutopilotResult::Running; ++i) {
        const flow::ScriptFrame f = pilot.frame(v);
        hud::HudInput hi;
        hi.mouse_x = f.mouse_x;
        hi.mouse_y = f.mouse_y;
        hi.left_pressed = f.left && !left;
        left = f.left;
        commands = commands || !f.game.empty();
        v.screen.hud.frame(v.screen.ui, hi, h, 720);
    }
    int spent = 0;
    for (const int n : h.sheet().stats.spent) spent += n;
    check(pilot.result() == flow::AutopilotResult::Done && !commands && !h.has_points() && spent == 2 &&
              h.sheet().skills.size() == 3 && !v.screen.hud.inventory_open(),
          "Autopilot: alle Punkte per Maus verteilt, Fertigkeit gelernt, Fenster wieder zu (frei " +
              std::to_string(h.attribute_points()) + "/" + std::to_string(h.skill_points()) + "/" +
              std::to_string(h.skills_to_learn()) + ")");
}
