// The hunt of the autopilot against single foes: one he cannot hurt, one beside the picture, one he never gets to.
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "flow/autopilot.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "interact/interaction.h"

using namespace sacred;
using namespace sacred::flow;
using sacred::test::check;

namespace {

// A foe near the hero whose picture takes the clicks and that no blow hurts, as a boss behind a wall does.
struct FoeView final : AutopilotView {
    game::GameSession& s;
    game::View view;
    uint32_t foe = 0;
    std::vector<scene::ActorHit> drawn;
    const interact::Interaction* talks = nullptr;
    std::set<std::pair<int, int>> struck_from;  // cells the hero stood on when he clicked the foe
    explicit FoeView(game::GameSession& session) : s(session) { view.width = 1024, view.height = 768; }
    State state() const override { return State::Playing; }
    game::GameSession* session() override { return &s; }
    const interact::Interaction* interaction() override { return talks; }
    const game::View& camera() const override { return view; }
    int width() const override { return view.width; }
    int height() const override { return view.height; }
    bool target(const std::string&, float&, float&) override { return false; }
    AutopilotPick pick(float x, float y) override {
        AutopilotPick k;
        for (const scene::ActorHit& h : drawn)
            if (x >= h.x0 && x <= h.x1 && y >= h.y0 && y <= h.y1) k.enemy = h.id;
        return k;
    }
    const std::vector<scene::ActorHit>& hits() override { return drawn; }
    bool item_label(uint32_t, float&, float&) override { return false; }
    bool dialog_point(int, float&, float&) override { return false; }
    bool inventory_open() const override { return false; }

    void draw() {
        const game::Hero& h = s.game().hero();
        view.center_on_units(h.x, h.y);
        drawn.clear();
        for (const game::Creature& c : s.population().creatures()) {
            if (c.id != foe) continue;
            scene::ActorHit hit;
            hit.kind = scene::ActorHit::Creature;
            hit.id = foe;
            double x = 0, y = 0;
            game::cell_to_screen(s.terrain(), view, c.cell_x(), c.cell_y(), c.floor, x, y);
            hit.x0 = float(x) - 10, hit.x1 = float(x) + 10, hit.y0 = float(y) - 40, hit.y1 = float(y);
            drawn.push_back(hit);
        }
    }
};

// The Seraphim before the chapel, alone with one orc three cells away or on the cell named.
struct HuntField {
    const Vfs vfs;
    game::GameSession s;
    FoeView v{s};

    explicit HuntField(const std::string& game_dir, const game::CellPos& at) : vfs(game_dir, ""), s(vfs, config()) {
        s.load_all();
        for (game::Creature& c : s.population().creatures()) c.gone = true;
        s.population().compact();
        s.game().place_hero({3237, 2527, 0});
        game::Creature orc;
        orc.type = 76;
        orc.name = "TheLeader";
        orc.hostile = true;
        orc.x = orc.home_x = game::cell_center_units(at.x);
        orc.y = orc.home_y = game::cell_center_units(at.y);
        v.foe = s.population().add_creature(orc).id;
        s.combat().ensure(v.foe)->health = 4418;
    }

    static game::SessionConfig config() {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.exe_path_search = true;
        cfg.sector_functions = false;
        return cfg;
    }

    // A click on the ground sends him there; false: it hit none.
    bool walk_to_click(float px, float py) {
        game::CellPos c;
        if (!game::screen_to_cell(s.terrain(), v.view, px, py, 0, c)) return false;
        double x = 0, y = 0;
        game::click_point(v.view, px, py, c, x, y);
        s.combat().cancel();
        s.game().walk_to(x, y, c.floor);
        return true;
    }
};

struct HuntResult {
    AutopilotResult result = AutopilotResult::Running;
    std::string report;
    size_t cells = 0;  // from which he struck
    int beside = 0;    // clicks beside the picture, which the game does not take
};

// The hero before the chapel hunts one orc that he cannot hurt, three cells away or on the cell named. For the first
// `turned` seconds the orc is on his side (Conversion).
HuntResult hunt_unhurt(const std::string& game_dir, const std::string& route, game::CellPos at = {3240, 2527, 0},
                       double turned = 0) {
    HuntField field(game_dir, at);
    game::GameSession& s = field.s;
    FoeView& v = field.v;
    const auto turn_for = [&](double seconds) {
        game::Combat::ArtEffect conversion;
        conversion.kind = game::Combat::ArtEffect::Kind::Convert;
        conversion.amount = seconds;
        s.combat().apply_art_effect(0, v.foe, conversion);
    };
    if (turned > 0) {
        turn_for(turned);
        check(!s.combat().attackable(v.foe), "a turned foe cannot be attacked");
    }
    HuntResult out;
    Autopilot pilot({parse_route("probe", route)}, "", [&](const std::string& line) { out.report += line + "\n"; });
    constexpr double kStep = 1.0 / 60.0;
    constexpr int kFrames = 20 * 60 * 60;
    bool left = false;
    for (int i = 0; i < kFrames && pilot.result() == AutopilotResult::Running; ++i) {
        if (turned > 0 && i == int(turned / kStep)) turn_for(0);  // the clock of the arts stands still here
        v.draw();
        const ScriptFrame f = pilot.frame(v);
        game::Game& g = s.game();
        if (f.left && !left) {
            if (f.mouse_x < 0 || f.mouse_y < 0 || f.mouse_x >= v.width() || f.mouse_y >= v.height()) {
                ++out.beside;
            } else if (v.pick(f.mouse_x, f.mouse_y).enemy) {
                g.stop();
                v.struck_from.insert({g.hero().cell_x(), g.hero().cell_y()});
            } else {
                field.walk_to_click(f.mouse_x, f.mouse_y);
            }
        }
        left = f.left;
        g.update(kStep);
    }
    out.result = pilot.result();
    out.cells = v.struck_from.size();
    return out;
}

struct ToAndFro {
    AutopilotResult result = AutopilotResult::Running;
    std::string report;
    double freed = -1;  // seconds until he walked away by himself
    uint64_t kills = 0;
};

// An approach that never arrives: seven cells from the foe the way turns the hero round, until a click on the ground
// takes him elsewhere, or for ever.
enum class Turns { UntilHeWalks, ForEver };
ToAndFro hunt_to_and_fro(const std::string& game_dir, const std::string& route, Turns until) {
    const game::CellPos turns[] = {{3237, 2527, 0}, {3237, 2526, 0}};
    HuntField field(game_dir, {3237, 2534, 0});
    game::Combat& combat = field.s.combat();
    combat.ensure(field.v.foe)->health = 1;
    for (game::Creature& c : field.s.population().creatures()) c.scripted = true;  // he sleeps on
    ToAndFro out;
    Autopilot pilot({parse_route("probe", route)}, "", [&](const std::string& line) { out.report += line + "\n"; });
    constexpr double kStep = 1.0 / 60.0;
    constexpr int kFrames = 20 * 60 * 60;
    bool left = false;
    for (int i = 0; i < kFrames && pilot.result() == AutopilotResult::Running; ++i) {
        field.v.draw();
        const ScriptFrame f = pilot.frame(field.v);
        if (f.left && !left) {
            if (field.v.pick(f.mouse_x, f.mouse_y).enemy)
                combat.attack(field.v.foe);
            else if (field.walk_to_click(f.mouse_x, f.mouse_y) && out.freed < 0)
                out.freed = i * kStep;
        }
        left = f.left;
        if ((until == Turns::ForEver || out.freed < 0) && combat.hero().phase == game::HeroFight::Phase::Approach &&
            i % 6 == 0)
            field.s.game().place_hero(turns[i / 6 % 2]);
        field.s.game().update(kStep);
        combat.update(kStep);
    }
    out.result = pilot.result();
    out.kills = combat.stats().kills;
    return out;
}

}  // namespace

// Shaddar outlived the hunt in 44_vilya, and the run stopped a section later at a film that never came (SAC-7759).
SACRED_TEST_DATA(autopilot_named_hunt_needs_the_kill) {
    const HuntResult r = hunt_unhurt(game_dir, "limit 1200\nhunt 3240 2527 10 TheLeader\n");
    check(r.result == AutopilotResult::Stuck, "he lives: the section is not done");
    const size_t at = r.report.find("TheLeader");
    const std::string line = at == std::string::npos ? "" : r.report.substr(at, r.report.find('\n', at) - at);
    check(line.find("type 76") != std::string::npos && line.find("4418") != std::string::npos,
          "the report names him, his type and his health: " + line);
    check(r.report.find("Zeitgrenze") == std::string::npos, "he ends it himself, before the time limit");
    check(r.cells >= 6, "he tried the cells around him, struck from " + std::to_string(r.cells));
}

// Shaddar stood seven cells from her, 28 pixels left of the picture: 300 clicks went there, she did not take a step,
// and the hunt gave him up unhurt (Vampiress, seed 1 on a99d812, SAC-7759).
SACRED_TEST_DATA(autopilot_hunt_walks_to_a_foe_beside_the_picture) {
    const HuntResult r = hunt_unhurt(game_dir, "limit 1200\nhunt 3230 2531 10\n", {3230, 2531, 0});
    check(r.cells > 0, "he walks up to him and strikes");
    check(r.beside == 0, "no click beside the picture, there were " + std::to_string(r.beside));
}

// The Dwarf ran to and fro seven cells from the Wargh for five hours of game time, his order to strike still stood, and
// only an approach without a step counted as stuck (32_erde, seed 1 on a99d812, SAC-7761).
SACRED_TEST_DATA(autopilot_hunt_ends_a_run_to_and_fro) {
    const ToAndFro r = hunt_to_and_fro(game_dir, "limit 1200\nhunt 3237 2534 10\n", Turns::UntilHeWalks);
    check(r.freed > 55 && r.freed < 70, "after a minute he tries another side: " + std::to_string(r.freed) + " s");
    check(r.result == AutopilotResult::Done && r.kills == 1, "from there he gets to the foe and kills him");
    const ToAndFro never = hunt_to_and_fro(game_dir, "limit 1200\nhunt 3237 2534 10\n", Turns::ForEver);
    check(never.result == AutopilotResult::Done && never.kills == 0, "no side helps: he lets that one be");
    check(never.report.find("Zeitgrenze") == std::string::npos, "before the time limit");
}

SACRED_TEST_DATA(autopilot_unnamed_hunt_gives_up) {
    const HuntResult r = hunt_unhurt(game_dir, "limit 1200\nhunt 3240 2527 10\n");
    check(r.result == AutopilotResult::Done, "a foe without a name that he cannot hurt is left behind");
}

// She turned the gate keeper of Khorad-Nur with Conversion. The hunt saw nobody left to attack, his key stayed with him
// and the gate shut (22_khorad_nur, seed 3 on 4ba3a06, SAC-6744). The same with DeMordrey in 38_hohenmut and the demon
// in 41_herz (Dark Elf, seed 1, SAC-6295), so a hunt without a name waits too.
SACRED_TEST_DATA(autopilot_hunt_waits_for_a_turned_foe) {
    constexpr double kTurned = 40;
    const game::CellPos at{3240, 2527, 0};
    const HuntResult unnamed = hunt_unhurt(game_dir, "limit 1200\nhunt 3240 2527 10\n", at, kTurned);
    check(unnamed.cells > 0, "without a name he waits until the foe is one again and strikes");
    const HuntResult named = hunt_unhurt(game_dir, "limit 1200\nhunt 3240 2527 10 TheLeader\n", at, kTurned);
    check(named.cells > 0, "by name he waits until the foe is one again and strikes");
}

// An archer twelve cells off was no attacker to him: he stood still to rest until 3 of 184 health were left
// (09_porto, seed 3 on 505e4c2, SAC-6295).
SACRED_TEST_DATA(autopilot_goes_for_the_archer_instead_of_resting) {
    HuntField field(game_dir, {3249, 2527, 0});
    const interact::Interaction in(field.s);
    field.v.talks = &in;
    game::HeroCharacter& hero = field.s.character();
    const int hurt = hero.max_health() * 7 / 10;  // well enough to need no potion, ill enough to rest
    Autopilot pilot({parse_route("probe", "limit 300\nwalk 3225 2527 1\n")}, "", [](const std::string&) {});
    constexpr int kArrow = 150, kFrames = 60 * 60;  // frames between two arrows, and of the test
    bool left = false, struck = false;
    for (int i = 0; i < kFrames && !struck && pilot.result() == AutopilotResult::Running; ++i) {
        field.s.combat().ensure(field.v.foe)->phase = game::CreatureFight::Phase::Engaged;
        hero.set_health(i % kArrow == 0 ? hurt + 5 : hurt);
        field.v.draw();
        const ScriptFrame f = pilot.frame(field.v);
        if (f.left && !left) {
            struck = field.v.pick(f.mouse_x, f.mouse_y).enemy != 0;
            if (!struck) field.walk_to_click(f.mouse_x, f.mouse_y);
        }
        left = f.left;
        field.s.game().update(1.0 / 60.0);
    }
    check(struck, "he strikes the archer");
}

// In 26_bibliothek the foes drew him 40 cells along the cellar. The step "gate" compared with the cell where it had
// last run itself, took that for the teleport, and he looked for the next gate in the wrong place (seed 2, SAC-7759).
SACRED_TEST_DATA(autopilot_fight_is_no_teleport) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.exe_path_search = true;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    const interact::Interaction in(s);
    s.load_all();
    for (game::Creature& c : s.population().creatures()) c.gone = true;
    s.population().compact();
    FoeView v(s);
    v.talks = &in;
    game::Creature orc;
    orc.type = 76;
    orc.hostile = true;
    v.foe = s.population().add_creature(orc).id;
    s.combat().ensure(v.foe)->phase = game::CreatureFight::Phase::Engaged;
    s.combat().ensure(v.foe)->health = 1000;
    // The hero on this cell and the orc beside him, or far off; then a few looks of the autopilot.
    Autopilot pilot({parse_route("probe", "limit 600\ngate 3300 2527 100 100\n")}, "", [](const std::string&) {});
    const auto looks = [&](int x, bool fight) {
        s.game().place_hero({x, 2527, 0});
        for (game::Creature& c : s.population().creatures())
            c.x = game::cell_center_units(fight ? x + 1 : 10), c.y = game::cell_center_units(2527);
        --s.combat().ensure(v.foe)->health;  // his blows land, else he turns to the gate after twenty
        for (int i = 0; i < 40; ++i) {
            v.draw();
            pilot.frame(v);
        }
    };
    constexpr bool kFight = true;
    looks(3237, !kFight);
    for (int x = 3238; x < 3280; ++x) looks(x, kFight);
    looks(3280, !kFight);
    check(pilot.result() == AutopilotResult::Running, "42 cells on in a fight: the gate is still to come");
    looks(3380, kFight);
    looks(3281, kFight);
    looks(3281, !kFight);
    check(pilot.result() == AutopilotResult::Running, "through the gate and back in a fight: still to come");
    looks(3380, !kFight);
    check(pilot.result() == AutopilotResult::Done, "100 cells from one look to the next: that is the teleport");
}
