#include "menu_play.h"

#include <algorithm>
#include <cstdlib>
#include <exception>

#include "achievement_play.h"
#include "app.h"
#include "assets/vfs.h"
#include "autosave_play.h"
#include "core/background.h"
#include "core/log.h"
#include "flow/cheat_actions.h"
#include "flow/soundtrack.h"
#include "flow/teleport.h"
#include "gfx/renderer.h"
#include "hud/hud_text.h"
#include "interact_view.h"
#include "net_play.h"
#include "performance_play.h"
#include "platform/args.h"
#include "platform/os.h"
#include "platform/window.h"
#include "rules/item_rules.h"
#include "shared_chest_play.h"
#include "ui/key_names.h"
#include "world_effects.h"

namespace sacred {

void MenuPlay::apply_loot_filter() {
    rules::LootFilterState st;
    st.config = parts_.settings.loot;
    st.original_mode = parts_.original;
    st.reveal = parts_.manual() && parts_.settings.loot_key != parts_.settings.menu_key &&
                parts_.window->key_down(parts_.settings.loot_key);
    parts_.interact_view.set_loot_filter(st);
}

void MenuPlay::read_loot_arg() {
    const char* m = arg_value("-loot-filter");
    if (m && !rules::parse_loot_mode(m, &parts_.settings.loot.mode))
        log_line("Sitzung: -loot-filter %s ist nicht off, dim oder hide, es bleibt %s", m,
                 rules::loot_mode_name(parts_.settings.loot.mode));
}

void MenuPlay::apply_menu_settings(const UiSettings& changed) {
    const UiSettings& s = changed;
    const bool mode_changed = s.mode != parts_.frontend->settings().mode;
    parts_.settings = s;
    parts_.frontend->set_settings(s);
    parts_.performance.apply(parts_.settings);
    parts_.soundtrack.set_music_volume(float(s.music_volume) / 100.0f);
    parts_.soundtrack.set_effects_volume(float(s.opt.sfx_volume) / 128.0f);
    if (mode_changed) {
        // DisplayControl applies the mode after the current renderer frame ends.
        parts_.frontend->request_apply_settings(s);
        return;
    }
    const bool saved = settings_file_allowed() && save_settings(parts_.ini, s);
    log_line("Menü: Einstellungen übernommen, %s", saved ? "gespeichert" : "nicht gespeichert");
}

void MenuPlay::quick_slot(bool load, bool drawn) {
    if (!parts_.flow.game_running() || !parts_.session->has_character() || parts_.net->chat_open())
        return menu_.set_status(german() ? "Kein laufendes Spiel" : "No running game");
    const bool dialog = drawn ? parts_.interact_view.dialog_open() : parts_.other_window_open();
    if (dialog) return menu_.set_status(german() ? "Dialog zuerst schließen" : "Close the dialog first");
    parts_.frontend->request_quick_slot(load);
    if (load) menu_.close();
}

void MenuPlay::apply_menu_command(const MenuCommand& c, bool drawn) {
    if (c.kind == MenuCommand::Kind::Teleport) return jump(c);
    if (c.kind != MenuCommand::Kind::Set && !parts_.session) return menu_.set_status("No game");
    switch (c.kind) {
        case MenuCommand::Kind::SaveNow:
            parts_.autosave.request_now();
            show_autosave_status();
            break;
        case MenuCommand::Kind::QuickSave:
        case MenuCommand::Kind::QuickLoad:
            quick_slot(c.kind == MenuCommand::Kind::QuickLoad, drawn);
            break;
        case MenuCommand::Kind::OpenChest: {
            const std::string why = parts_.chest.open(*parts_.session, german(), parts_.other_window_open());
            if (why.empty())
                menu_.close();
            else
                menu_.set_status(why);
            break;
        }
        case MenuCommand::Kind::Cheat: {
            const std::string msg = flow::apply_cheat(*parts_.session, parts_.cheats, c.cheat);
            menu_.set_status(msg);
            log_line("Cheat: %s", msg.c_str());
            break;
        }
        case MenuCommand::Kind::Teleport:
            break;  // jump, above
        case MenuCommand::Kind::Set:
            if (c.id == "dev_weather") {
                parts_.effects.set_weather(c.text == "sectors" ? "release" : c.text, 60);
            } else if (c.id == "dev_turbo") {
                parts_.turbo = c.text == "off" ? 1 : (std::max)(1, std::atoi(c.text.c_str()));
            } else if (c.id == "dev_daytime") {
                // Sets clock and light to the full hour, the time of the game runs on (as with -daytime).
                const int elapsed =
                    int((parts_.session ? parts_.session->time() : 0.0) * game::kGameSecondsPerSecond / 60.0);
                parts_.day_start =
                    ((c.value * 60 - elapsed) % game::kMinutesPerDay + game::kMinutesPerDay) % game::kMinutesPerDay;
            }
            log_line("Menü: %s = %s", c.id.c_str(), c.text.empty() ? std::to_string(c.value).c_str() : c.text.c_str());
            break;
    }
}

bool MenuPlay::menu_key(bool keys, MenuKeys& out) {
    if (!menu_.capturing()) return parts_.keys.edge(*parts_.window, parts_.frontend->settings().menu_key) && keys;
    // A row waits for a key: the next allowed one becomes its key (Esc ends the wait).
    for (int vk = 1; vk < 255; ++vk)
        if (menu_.capture_allowed(vk) && parts_.keys.edge(*parts_.window, vk) && keys) out.captured = vk;
    return false;
}

void MenuPlay::toggle_menu() {
    // A test script may ask for it, in background mode too.
    if (parts_.script_frame.key_f10 && parts_.scripted()) menu_.set_allowed(true);
    if (!menu_.is_open()) menu_.load(parts_.frontend->settings());
    menu_.toggle();
    log_line("Menü: %s", menu_.is_open() ? "offen" : "zu");
}

void MenuPlay::load_menu_places() {
    if (!parts_.cheats.developer || !menu_.places().empty()) return;
    try {
        menu_.set_places(flow::load_places(parts_.vfs));
        log_line("Teleporter: %zu Orte", menu_.places().size());
    } catch (const std::exception& e) {
        log_line("Teleporter: %s", e.what());
    }
}

MenuKeys MenuPlay::menu_input(bool may_open, bool keys, int wheel) {
    MenuKeys out;
    const bool toggle = menu_key(keys, out);
    if (may_open && (parts_.script_frame.key_f10 || toggle))
        toggle_menu();
    else if (toggle)
        log_line("Menü: hier nicht (Karte, Questbuch, Esc-Menü oder Beitritt)");
    menu_.set_developer(parts_.cheats.developer && !parts_.net->in_session());
    if (!menu_.is_open()) return out;
    load_menu_places();
    // Tab like the page keys: one edge per frame, backwards with shift.
    const bool k_tab = parts_.keys.edge(*parts_.window, VK_TAB), k_next = parts_.keys.edge(*parts_.window, VK_NEXT);
    const bool k_prev = parts_.keys.edge(*parts_.window, VK_PRIOR),
               shift = parts_.manual() && parts_.window->key_down(VK_SHIFT);
    out.next_tab = parts_.script_frame.page_down || (keys && (k_next || (k_tab && !shift)));
    out.prev_tab = parts_.script_frame.page_up || (keys && (k_prev || (k_tab && shift)));
    out.wheel = wheel;
    return out;
}

MenuKeys MenuPlay::main_menu_keys(const UiInput& in, UiInput& to_frontend) {
    const int wheel = parts_.manual() ? parts_.window->take_wheel() / 120 : 0;
    const bool was_open = menu_.is_open();
    const MenuKeys keys = menu_input(!parts_.net->joining(), parts_.manual(), wheel);
    if (in.key_escape && menu_.is_open()) menu_.back();
    if (was_open || menu_.is_open())
        to_frontend.mouse_x = in.mouse_x, to_frontend.mouse_y = in.mouse_y;
    else
        to_frontend = in;
    return keys;
}

void MenuPlay::draw_menu(Ui& ui, const UiInput& in, const MenuKeys& keys) {
    // Alt+Enter writes the mode to the frontend, including while F10 is open.
    if (menu_.window_mode() != parts_.frontend->settings().mode) menu_.load(parts_.frontend->settings());
    if (parts_.session) parts_.achievements.feed(menu_, *parts_.session);
    menu_.frame(ui, in, keys, parts_.cheats);
    for (const MenuCommand& cmd : menu_.take_commands()) apply_menu_command(cmd, ui.renderer() != nullptr);
    UiSettings changed;
    if (menu_.take_settings(&changed)) apply_menu_settings(changed);
}

void MenuPlay::menu_without_frame(const UiInput& in, const MenuKeys& keys) {
    if (!menu_.is_open()) return;
    parts_.game_ui->begin(nullptr, parts_.frontend->ui_scale(parts_.renderer->width(), parts_.renderer->height()), in);
    draw_menu(*parts_.game_ui, in, keys);
}

void MenuPlay::jump(const MenuCommand& c) {
    menu_.close();
    if (parts_.session && c.hero_mode != TeleportHero::NewGame) return arrive_jump(c);
    // A new hero: from the main menu always, from a game when asked for. The running game is left unsaved.
    jump_ = c;
    if (parts_.session) parts_.flow.main_menu();
    game::HeroChoice h;
    h.hero_class = c.hero_class;
    h.name = "Tester";
    parts_.flow.start_game(h);
}

void MenuPlay::arrive_jump(const MenuCommand& c) {
    if (!parts_.session) return;
    parts_.jumped = true;
    parts_.session->mark_cheated();
    if (c.hero_mode == TeleportHero::Everything) flow::give_everything(*parts_.session);
    const bool ok = flow::arrive(*parts_.session, c.x, c.y);
    parts_.follow = true;
    const game::Hero& h = parts_.session->game().hero();
    log_line("Teleporter: %s %d,%d -> %d,%d %s", c.text.c_str(), c.x, c.y, h.cell_x(), h.cell_y(),
             ok ? "ok" : "kein freier Platz");
    menu_.set_status((ok ? "Jumped to " : "No free spot at ") + c.text);
}

void MenuPlay::read_menu_key_arg() {
    const char* k = arg_value("-menukey");
    if (!k) return;
    const int vk = key_code(k);
    if (menu_key_allowed(vk))
        parts_.settings.menu_key = vk;
    else
        log_line("Sitzung: -menukey %s ist keine erlaubte Taste, es bleibt %s", k,
                 key_name(parts_.settings.menu_key).c_str());
}

void MenuPlay::init_menu(const char* weather_arg) {
    // The language of the system (the game data has a fixed one); -menulang de|en goes first.
    const char* lang = arg_value("-menulang");
    const bool german = lang ? std::string(lang) == "de" : system_language_is_german();
    menu_.set_language(german ? MenuLanguage::German : MenuLanguage::English);
    parts_.tip_language = german ? hud::TipLanguage::German : hud::TipLanguage::English;
    // Cheats and Developer stay hidden in original mode and under the autopilot, including explore runs.
    parts_.cheats.developer =
        !parts_.autopilot.on && !parts_.original && (parts_.settings.cheats || arg_flag("-cheat-menu"));
    if (parts_.cheats.developer) log_line("Cheats: Entwickler-Reiter im internen Menü freigeschaltet");
    const bool menu_test = std::getenv("SACRED_MENU_TEST") != nullptr;  // a test opens it in background mode
    menu_.set_allowed(!parts_.autopilot.on && (!background_mode() || menu_test));
    menu_.set_developer(parts_.cheats.developer);
    menu_.load(parts_.frontend->settings());
    const int turbo = parts_.turbo >= 16 ? 3 : parts_.turbo >= 8 ? 2 : parts_.turbo >= 4 ? 1 : 0;
    menu_.preset("dev_turbo", turbo);
    menu_.preset("dev_daytime", (parts_.day_start / 60) % 24);
    if (weather_arg) {
        const std::string w = weather_arg;
        const char* names[] = {"rain", "fog", "snow", "none"};
        for (int i = 0; i < 4; ++i)
            if (w.compare(0, std::string(names[i]).size(), names[i]) == 0) menu_.preset("dev_weather", i + 1);
    }
}

void MenuPlay::show_autosave_status() {
    menu_.set_status(parts_.autosave.status(german()));
}

bool MenuPlay::finish_jump() {
    if (!jump_) return false;
    arrive_jump(*jump_);
    jump_.reset();
    return true;
}

}  // namespace sacred
