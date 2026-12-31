#pragma once
// The internal menu (F10, ui/internal_menu.h) in the application: its key, the keys and the wheel it takes, its
// settings, commands and jumps, and the loot filter switch. The menu itself changes nothing in the game, this class
// does it for the shell (docs/module-ui.md "Internes Menü").
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "autopilot_host.h"
#include "flow/cheats.h"
#include "flow/flow.h"
#include "flow/script.h"
#include "game/session.h"
#include "input_frame.h"
#include "ui/frontend.h"
#include "ui/internal_menu.h"
#include "ui/settings.h"

namespace sacred {

class AchievementPlay;
class AutosavePlay;
class InteractView;
class NetPlay;
class PerformancePlay;
class SharedChestPlay;
class Vfs;
class WorldEffects;
namespace flow {
class Soundtrack;
}
namespace hud {
enum class TipLanguage : uint8_t;
}

// The parts of the shell the menu reaches. They live as long as the shell; what a unique_ptr holds comes and goes.
struct MenuParts {
    // Only read.
    const Vfs& vfs;
    const std::string& ini;
    const bool& original;
    const AutopilotOptions& autopilot;
    const flow::ScriptFrame& script_frame;
    const AchievementPlay& achievements;
    const std::unique_ptr<Window>& window;
    const std::unique_ptr<Renderer>& renderer;
    const std::unique_ptr<NetPlay>& net;
    const std::unique_ptr<game::GameSession>& session;
    const std::unique_ptr<Frontend>& frontend;
    const std::unique_ptr<Ui>& game_ui;
    // Changed by the menu.
    flow::SessionFlow& flow;
    KeyEdges& keys;
    UiSettings& settings;
    Cheats& cheats;
    flow::Soundtrack& soundtrack;
    PerformancePlay& performance;
    AutosavePlay& autosave;
    SharedChestPlay& chest;
    InteractView& interact_view;
    WorldEffects& effects;
    hud::TipLanguage& tip_language;
    bool& jumped;                             // this session was reached by a jump: no saves of its own
    bool& follow;                             // the camera follows the hero
    int& turbo;                               // every n-th frame of the game is drawn
    int& day_start;                           // minutes on the clock of a new game
    std::function<bool()> manual;             // mouse and keys of the window count
    std::function<bool()> scripted;           // a test script steers, not the autopilot
    std::function<bool()> other_window_open;  // a window that does not stand beside the shared chest
};

class MenuPlay {
public:
    explicit MenuPlay(MenuParts parts) : parts_(std::move(parts)) {}

    // -menukey NAME|NUMBER and -loot-filter off|dim|hide for this run; before the frontend, which takes the settings.
    void read_menu_key_arg();
    void read_loot_arg();
    // At the start, after the other switches: language, permission (never in background mode or under the autopilot),
    // the developer tabs and the values of their rows. weather_arg: the value of -weather or nullptr.
    void init_menu(const char* weather_arg);

    bool is_open() const { return menu_.is_open(); }
    bool german() const { return menu_.language() == MenuLanguage::German; }
    bool over(float x, float y) const { return menu_.over(x, y); }
    void close() { menu_.close(); }
    bool back() { return menu_.back(); }
    void show_autosave_status();

    // The menu key, tab keys and the wheel of this frame.
    MenuKeys menu_input(bool may_open, bool keys, int wheel);
    // Over the main menu: fills to_frontend, which holds nothing but the pointer while the menu is open.
    MenuKeys main_menu_keys(const UiInput& in, UiInput& to_frontend);
    void draw_menu(Ui& ui, const UiInput& in, const MenuKeys& keys);
    // A minimized window draws no frame: the open menu still takes its keys.
    void menu_without_frame(const UiInput& in, const MenuKeys& keys);

    // They hold at once where they can (volumes, size of the interface, options of the game) and go into the same
    // sacred.ini as those of the options window. What needs a restart (vsync) is in the file then.
    void apply_menu_settings(const UiSettings& changed);
    // Settings changed past the menu: an open menu shows them.
    void reload(const UiSettings& s) {
        if (menu_.is_open()) menu_.load(s);
    }
    // The labels on the ground, in every frame: the settings loot_*, never in original mode; loot_key held shows all.
    void apply_loot_filter();

    // A jump through a new game waits until that is loaded. true: there was one and the hero has landed.
    bool finish_jump();
    void cancel_jump() { jump_.reset(); }

private:
    bool menu_key(bool keys, MenuKeys& out);  // true: the menu key was pressed in this frame
    void toggle_menu();
    void load_menu_places();
    void apply_menu_command(const MenuCommand& c, bool drawn);
    void quick_slot(bool load, bool drawn);
    // Teleporter rows: a jump in a running game, or through a new one; arrive_jump does the landing.
    void jump(const MenuCommand& c);
    void arrive_jump(const MenuCommand& c);

    MenuParts parts_;
    InternalMenu menu_;
    std::optional<MenuCommand> jump_;  // waits for the new game to load
};

}  // namespace sacred
