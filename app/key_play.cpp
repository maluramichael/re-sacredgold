#include "key_play.h"

#include <cstdio>

#include "core/file.h"
#include "core/folders.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "hud/hud_images.h"
#include "platform/window.h"
#include "ui/widgets.h"

namespace sacred {

KeyLayout KeyPlay::layout() const {
    return parts_.original ? KeyLayout::Original : parts_.settings.key_layout;
}

KeyBinds KeyPlay::binds() const {
    const UiSettings& s = parts_.settings;
    return keys_in_layout(s.keys, s.key_layout, layout(), s.loot_key);
}

bool KeyPlay::pressed(KeyAction a) {
    return key_active(binds(), a, parts_.settings.menu_key,
                      [this](int vk) { return edge(parts_.edges, vk) && !chord_held(vk); });
}

bool KeyPlay::edge(KeyEdges& edges, int vk) const {
    return edges.edge(*parts_.window, vk) || parts_.script.vk == vk;
}

bool KeyPlay::held(int vk) const {
    return parts_.window->key_down(vk) || (vk == VK_CONTROL ? parts_.script.ctrl : parts_.script.shift);
}

// Ctrl+B, F, X and Z of the original layout (0x618090): the letter alone does not count then.
bool KeyPlay::chord_held(int vk) const {
    return layout() == KeyLayout::Original && held(VK_CONTROL) && (vk == 'B' || vk == 'F' || vk == 'X' || vk == 'Z');
}

KeyRequests KeyPlay::read(hud::HudInput& hud, bool manual, bool alone) {
    KeyRequests out;
    manual = manual || parts_.script.vk != 0;
    const auto key = [&](KeyAction a) { return pressed(a) && manual; };
    hud.key_inventory = key(KeyAction::Inventory);
    hud.key_character = key(KeyAction::Character);
    hud.key_book = key(KeyAction::QuestBook);
    hud.key_collect = key(KeyAction::Collect);
    hud.key_arts = key(KeyAction::ArtsPage);
    hud.key_combos = key(KeyAction::CombosPage);
    for (int i = 0; i < 6; ++i)
        if (key(KeyAction(int(KeyAction::ArtKey1) + i))) hud.art_key = i + 1;
    read_potions(hud, manual);
    out.heal_follower = key(KeyAction::PotionFollower) && !paused_;
    out.quick_save = key(KeyAction::QuickSave);
    out.quick_load = key(KeyAction::QuickLoad);
    out.save_now = key(KeyAction::SaveNow);
    out.map = key(KeyAction::Map) && !paused_;
    out.options = key(KeyAction::Options);
    out.save_window = key(KeyAction::SaveMenu);
    if (key(KeyAction::Help)) help_ = !help_;
    if (key(KeyAction::Pause) && alone) paused_ = !paused_;
    read_chords(out, manual);
    return out;
}

void KeyPlay::read_potions(hud::HudInput& hud, bool manual) {
    hud.shift = manual && held(VK_SHIFT);
    for (int kind = 1; kind <= 4; ++kind)
        if (pressed(KeyAction(int(KeyAction::PotionUndead) + kind - 1)) && manual) hud.potion_kind = kind;
    if (!pressed(KeyAction::Potion) || !manual) return;
    // Shift and the key of the healing potion: concentration in the original (0x612FA0).
    if (hud.shift && layout() == KeyLayout::Original)
        hud.potion_kind = 4;
    else
        hud.key_potion = true;
}

void KeyPlay::read_chords(KeyRequests& out, bool manual) {
    if (layout() != KeyLayout::Original) return;
    const bool ctrl = manual && held(VK_CONTROL);
    const auto chord = [&](int vk) { return edge(chords_, vk) && ctrl; };
    out.screenshot = chord('B');
    out.next_performance_level = chord('F');
    out.quick_save = chord('Z') || out.quick_save;
    out.quick_load = chord('X') || out.quick_load;
}

double KeyPlay::zoom(double zoom, double base, double dt) {
    const Window& w = *parts_.window;
    const bool shift = w.key_down(VK_SHIFT);
    game::ZoomKey held = game::ZoomKey::None;
    if (!shift && w.key_down(VK_SUBTRACT)) held = game::ZoomKey::Minus;
    if (!shift && w.key_down(VK_ADD)) held = game::ZoomKey::Plus;
    return zoom_.step(zoom, base, held, dt);
}

void KeyPlay::draw(Ui& ui, const GameData& gd, hud::HelpScreen screen) const {
    if (help_) hud::draw_help(ui, gd, screen);
    if (!paused_) return;
    const RectF box{320, 320, 384, 128};  // the busy dialog's (frontend.cpp)
    hud::fill_rect(ui, box, Anchor::Center, 0xaf000000u);
    draw_frame(ui, box);
    ui.text(gd.texts.text_by_name("UI_BUSY_PAUSE"), style_font1(), 512, 389, TextAlign::Center);
}

std::string next_screenshot_path() {
    const std::string dir = player_file("Capture");
    re::make_dirs(re::native_path(dir));
    for (int i = 0; i < 10000; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "shot%04d.bmp", i);
        const std::string path = path_join(dir, name);
        if (!file_exists(path)) return path;
    }
    return std::string();
}

}  // namespace sacred
