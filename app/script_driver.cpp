#include "script_driver.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <optional>

#include "app.h"
#include "core/file.h"
#include "core/log.h"
#include "flow/soundtrack.h"
#include "gfx/renderer.h"
#include "hud/horse_window.h"
#include "hud/hud.h"
#include "hud/master_window.h"
#include "hud/merchant_window.h"
#include "hud/quest_book.h"
#include "hud/shared_chest_window.h"
#include "hud/smith_window.h"
#include "hud/world_map.h"
#include "interact/interaction.h"
#include "net_play.h"
#include "save_play.h"
#include "ui/frontend.h"
#include "world_effects.h"

namespace sacred {

using flow::ScriptStep;

namespace {

// A row of the menu in the game (menus.md): rows at 8, 44, 80, 116, 152 in the window (380, 284), 264 x 32 each.
RectF esc_menu_row(int row) {
    return RectF{380, 284 + 8 + 36 * float(row), 264, 32};
}

// The targets of the frontend that always lie at the same place.
std::optional<RectF> window_rect(const std::string& t) {
    if (t == "options:cancel") return Frontend::options_cancel_rect();
    if (t == "esc:save") return esc_menu_row(1);
    if (t.compare(0, 10, "saves:row:") == 0) return Frontend::saves_group_rect(std::atoi(t.c_str() + 10));
    if (t == "saves:save") return Frontend::saves_save_rect();
    if (t == "saves:load") return Frontend::saves_load_rect();
    if (t == "start") return Frontend::hero_start_rect();
    if (t == "back") return Frontend::hero_back_rect();
    if (t == "resume") return esc_menu_row(4);
    if (t == "menu" || t == "quit") return esc_menu_row(3);
    if (t == "yes") return Frontend::quit_ok_rect();
    if (t == "refresh") return Frontend::mp_refresh_rect();
    if (t == "join") return Frontend::mp_join_rect();
    if (t == "create") return Frontend::mp_create_rect();
    if (t == "direct") return Frontend::mp_direct_rect();
    if (t == "ok") return Frontend::mp_panel_ok_rect();
    if (t == "cancel") return Frontend::mp_panel_cancel_rect();
    return std::nullopt;
}

}  // namespace

void ScriptDriver::read_args() {
    if (const char* sc = arg_value("-script")) {
        std::string text = sc;
        if (text.size() > 1 && text[0] == '@') {
            const std::vector<uint8_t> file = read_file(text.substr(1));
            text = flow::script_from_lines(std::string(file.begin(), file.end()));
        }
        player_ = std::make_unique<flow::ScriptPlayer>(flow::parse_script(text));
        log_line("Sitzung: Testskript mit %zu Schritten", player_->size());
    }
    window_input_ = arg_flag("-script-input");
}

flow::ScriptFrame ScriptDriver::frame(double flow_ms, const std::string& state) {
    now_ms_ = int64_t(flow_ms);
    flow::ScriptFrame f = player_->frame(int32_t(flow_ms), state,
                                         [this](const ScriptStep& s, float& x, float& y) { return locate(s, x, y); });
    for (const std::string& m : f.messages) log_line("%s", m.c_str());
    return f;
}

void ScriptDriver::run_commands(const std::vector<ScriptStep>& steps) {
    for (const ScriptStep& st : steps) run_command(st);
}

void ScriptDriver::run_command(const ScriptStep& st) {
    switch (st.kind) {
        case ScriptStep::Kind::Walk:
            walk(st);
            break;
        case ScriptStep::Kind::Camera:
            parts_.follow = false;
            parts_.view.center_on_units(game::cell_center_units(int(st.v[0])), game::cell_center_units(int(st.v[1])));
            break;
        case ScriptStep::Kind::Follow:
            parts_.follow = true;
            break;
        case ScriptStep::Kind::Zoom:
            parts_.view.zoom = (std::max)(0.25, st.v[0]);
            break;
        case ScriptStep::Kind::Say:
            parts_.net->say(st.text);
            log_line("say %s", st.text.c_str());
            break;
        case ScriptStep::Kind::Attack:
            attack(st);
            break;
        case ScriptStep::Kind::Spawn:
            spawn(st);
            break;
        case ScriptStep::Kind::Weather:
            parts_.effects.set_weather(st.text, int(st.v[0]));
            log_line("weather %s %d", st.text.c_str(), int(st.v[0]));
            break;
        case ScriptStep::Kind::Effect:
            emit_effect(st);
            break;
        case ScriptStep::Kind::Teleport:
            parts_.teleport(game::CellPos{int(st.v[0]), int(st.v[1]), st.count > 2 ? int(st.v[2]) : 0});
            break;
        case ScriptStep::Kind::Save:
            parts_.saves.save(int(st.v[0]), "SKRIPT " + std::to_string(int(st.v[0])), parts_.session.get(),
                              parts_.interaction.get());
            break;
        case ScriptStep::Kind::Load:
            parts_.begin_load(int(st.v[0]));
            break;
        case ScriptStep::Kind::Trace:
            trace(st);
            break;
        default:
            break;
    }
}

void ScriptDriver::walk(const ScriptStep& st) {
    const bool ok = parts_.session->game().walk_to_cell(
        game::CellPos{int(st.v[0]), int(st.v[1]), st.count > 2 ? int(st.v[2]) : -1});
    log_line("walk %d,%d: %s", int(st.v[0]), int(st.v[1]), ok ? "Weg" : "kein Weg");
}

// The next creature that can be attacked, until it is dead.
void ScriptDriver::attack(const ScriptStep& st) {
    game::GameSession& s = *parts_.session;
    if (!s.has_combat()) return;
    const uint32_t id = s.combat().nearest_enemy(st.count > 0 ? st.v[0] : 1500.0);
    const bool ok = id && s.combat().attack_until_dead(id);
    log_line("attack: Kreatur %u %s", id, ok ? "angegriffen" : "keine");
}

// Hostile creatures around a cell (for pictures; their level comes from the spawn values of the sector).
void ScriptDriver::spawn(const ScriptStep& st) {
    game::GameSession& s = *parts_.session;
    const int floor = s.game().hero().floor;
    const int n = (std::max)(1, std::atoi(st.text.c_str()));
    int made = 0;
    for (int i = 0; i < n * 8 && made < n; ++i) {
        const int cx = int(st.v[1]) + (i % 5) - 2, cy = int(st.v[2]) + (i / 5) % 5 - 2;
        if (!s.terrain().walkable(cx, cy, floor)) continue;
        game::Creature c;
        c.type = int32_t(st.v[0]);
        c.hostile = true;
        c.flags = 1;
        c.flags_set = true;
        c.origin = game::Origin::Script;
        c.x = c.home_x = game::cell_center_units(cx) + made * 7.0;
        c.y = c.home_y = game::cell_center_units(cy);
        c.floor = c.home_floor = floor;
        s.population().add_creature(c);
        ++made;
    }
    log_line("spawn %d x Typ %d um %d,%d", made, int(st.v[0]), int(st.v[1]), int(st.v[2]));
}

// A system of the particle command at the hero (for pictures and to try it out).
void ScriptDriver::emit_effect(const ScriptStep& st) {
    game::ParticleRequest q;
    q.name = "hero";
    q.n[2] = int32_t(uint32_t(st.v[1]) & 0xFFFFFFu);
    q.n[3] = int32_t(st.v[0]);
    q.count = 4;
    q.statue = int(st.v[0]) == 2;
    parts_.effects.emit(*parts_.session, {q}, parts_.soundtrack, parts_.bank != nullptr);
    log_line("fx %d: %zu Systeme", int(st.v[0]), parts_.effects.particle_systems());
}

void ScriptDriver::trace(const ScriptStep& st) {
    if (st.text == "off")
        trace_.close();
    else if (!trace_.open(st.text, st.count > 0 ? int(st.v[0]) : -1))
        log_line("trace %s: nicht zu öffnen", st.text.c_str());
}

void ScriptDriver::trace_frame() {
    if (!trace_.on()) return;
    game::GameSession& s = *parts_.session;
    trace_.frame(s, now_ms_, s.has_combat() ? s.combat().hero_pose().weapon_class : 0, parts_.view.cam_x,
                 parts_.view.cam_y);
}

bool ScriptDriver::target(const std::string& name, float& x, float& y) const {
    if (!parts_.frontend) return false;
    if (name.compare(0, 4, "hud:") == 0) return locate_hud(name.substr(4), x, y);
    if (name.compare(0, 5, "hero:") == 0) return locate_figure(std::atoi(name.c_str() + 5), x, y);
    if (const std::optional<RectF> r = window_rect(name)) return center(*r, x, y);
    return locate_menu_entry(name, x, y);
}

bool ScriptDriver::locate(const ScriptStep& s, float& x, float& y) const {
    switch (s.kind) {
        case ScriptStep::Kind::VClick:
            return center(RectF{float(s.v[0]), float(s.v[1]), 0, 0}, x, y);
        case ScriptStep::Kind::Hero:
            return locate_figure(int(s.v[0]), x, y);
        case ScriptStep::Kind::Cell: {
            game::GameSession* session = parts_.session.get();
            if (!session || !session->loaded()) return false;
            double px = 0, py = 0;
            game::cell_to_screen(session->terrain(), parts_.view, int(s.v[0]), int(s.v[1]),
                                 session->game().hero().floor, px, py);
            x = float(px);
            y = float(py);
            return true;
        }
        case ScriptStep::Kind::Target:
            return target(s.text, x, y);
        default:
            return false;
    }
}

// The middle of a rectangle of the virtual menu area 1024x768.
bool ScriptDriver::center(const RectF& v, float& x, float& y) const {
    const RectF p = parts_.frontend->ui_scale(parts_.renderer->width(), parts_.renderer->height()).place(v);
    x = p.x + p.w * 0.5f;
    y = p.y + p.h * 0.5f;
    return true;
}

// A figure of the hero choice, 0 is the left one.
bool ScriptDriver::locate_figure(int i, float& x, float& y) const {
    const std::vector<FigureDef>& figs = parts_.frontend->figures();
    if (i < 0 || size_t(i) >= figs.size()) return false;
    return center(figs[size_t(i)].window, x, y);
}

bool ScriptDriver::locate_hud(const std::string& name, float& x, float& y) const {
    const game::GameSession* session = parts_.session.get();
    if (!session || !session->loaded() || !session->has_character()) return false;
    const UiScale us = parts_.frontend->ui_scale(parts_.renderer->width(), parts_.renderer->height());
    const game::HeroCharacter& h = session->character();
    return parts_.book.target(name, us, x, y) || hud::SmithWindow::target(name, us, x, y) ||
           hud::MasterWindow::target(name, us, x, y) || hud::HorseWindow::target(name, us, x, y) ||
           hud::MerchantWindow::target(name, us, x, y) || hud::SharedChestWindow::target(name, us, x, y) ||
           hud::WorldMapWindow::target(name, us, x, y) || hud::Hud::target(name, us, h.hero_class(), h.level(), x, y);
}

bool ScriptDriver::locate_menu_entry(const std::string& name, float& x, float& y) const {
    if (name == "credits") {
        const std::vector<MenuEntry>& extras = parts_.frontend->menu_entries(Screen::Extras);
        return !extras.empty() && center(Frontend::menu_entry_rect(extras[0]), x, y);
    }
    static const char* const main_menu[] = {"campaign", "underworld", "multiplayer", "options",
                                            "load",     "extras",     "exit"};
    const std::vector<MenuEntry>& m = parts_.frontend->menu_entries(Screen::Main);
    const size_t i = size_t(std::find(std::begin(main_menu), std::end(main_menu), name) - std::begin(main_menu));
    if (i >= std::size(main_menu) || i >= m.size()) return false;
    return center(Frontend::menu_entry_rect(m[i]), x, y);
}

}  // namespace sacred
