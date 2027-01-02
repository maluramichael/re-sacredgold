#pragma once
// The keys of a running game (ui/key_binds.h): which layout applies, what a key asks for in this frame, and the small
// states that only keys switch: pause, help screens, the zoom of the keypad.
#include <memory>

#include "flow/script.h"
#include "game/key_zoom.h"
#include "hud/help_screens.h"
#include "hud/hud.h"
#include "input_frame.h"
#include "ui/key_binds.h"
#include "ui/settings.h"

namespace sacred {

class Window;

struct KeyParts {
    const std::unique_ptr<Window>& window;
    KeyEdges& edges;
    const UiSettings& settings;
    const bool& original;          // original mode
    const flow::KeyPress& script;  // the key a test script presses
};

// What the shell does for a key.
struct KeyRequests {
    bool quick_save = false, quick_load = false, save_now = false;
    bool map = false, options = false, save_window = false;
    bool heal_follower = false;
    bool next_performance_level = false, screenshot = false;  // Ctrl+F, Ctrl+B
};

class KeyPlay {
public:
    explicit KeyPlay(const KeyParts& parts) : parts_(parts) {}

    KeyLayout layout() const;
    // Original mode takes the layout of the original, the keys the player has chosen stay.
    KeyBinds binds() const;
    // The edge of an action's keys. Ask once per action and frame.
    bool pressed(KeyAction a);

    // Reads the keys of the interface into hud. manual: no text and no menu takes them; alone: no network game.
    KeyRequests read(hud::HudInput& hud, bool manual, bool alone);
    double zoom(double zoom, double base, double dt);

    bool paused() const { return paused_; }
    void resume() { paused_ = false; }
    // The help screen and the word of the pause over everything but the game's menu.
    void draw(Ui& ui, const GameData& gd, hud::HelpScreen screen) const;

private:
    bool edge(KeyEdges& edges, int vk) const;
    bool held(int vk) const;  // Ctrl, Shift
    bool chord_held(int vk) const;
    void read_chords(KeyRequests& out, bool manual);
    void read_potions(hud::HudInput& hud, bool manual);

    KeyParts parts_;
    KeyEdges chords_;
    game::KeyZoom zoom_;
    bool paused_ = false;
    bool help_ = false;
};

// The path of the next free Capture/shot0000.bmp, "" without one.
std::string next_screenshot_path();

}  // namespace sacred
