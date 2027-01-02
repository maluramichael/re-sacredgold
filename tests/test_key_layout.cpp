// The keys of the original (ui/key_binds.h, SAC-9356): every key of its table does in the original layout what it does
// there, and what the player has chosen stays when the layout changes.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/bytes.h"
#include "flow/script.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/follower_potion.h"
#include "game/hero_character.h"
#include "game/key_zoom.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "hud/help_screens.h"
#include "hud/hud.h"
#include "ui/font.h"
#include "ui/internal_menu.h"
#include "ui/key_binds.h"
#include "ui/settings.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

struct OriginalKey {
    uint8_t vk;
    KeyAction action;
};
constexpr uint8_t kF1 = 0x70, kF6 = 0x75, kF8 = 0x77, kF9 = 0x78;
// Read at 0x618090 (potions, collect, pause, F8, F9), 0x757840 (windows), 0x6E1BC0 (6 to 0) and 0x6C1F30 (F1 to F6).
constexpr OriginalKey kOriginal[] = {
    {'I', KeyAction::Inventory},
    {'F', KeyAction::ArtsPage},
    {'C', KeyAction::CombosPage},
    {'L', KeyAction::QuestBook},
    {'M', KeyAction::Map},
    {'O', KeyAction::Options},
    {'S', KeyAction::SaveMenu},
    {'H', KeyAction::Help},
    {'P', KeyAction::Pause},
    {'A', KeyAction::Collect},
    {' ', KeyAction::Potion},
    {'Q', KeyAction::PotionUndead},
    {'W', KeyAction::PotionMentor},
    {'E', KeyAction::PotionAntidote},
    {'R', KeyAction::PotionConcentration},
    {'B', KeyAction::PotionFollower},
    {'6', KeyAction::Art1},
    {'7', KeyAction::Art2},
    {'8', KeyAction::Art3},
    {'9', KeyAction::Art4},
    {'0', KeyAction::Art5},
    {kF1, KeyAction::ArtKey1},
    {uint8_t(kF1 + 1), KeyAction::ArtKey2},
    {uint8_t(kF1 + 2), KeyAction::ArtKey3},
    {uint8_t(kF1 + 3), KeyAction::ArtKey4},
    {uint8_t(kF1 + 4), KeyAction::ArtKey5},
    {kF6, KeyAction::ArtKey6},
    {kF8, KeyAction::QuickLoad},
    {kF9, KeyAction::QuickSave},
};

uint8_t first_key(const KeyBinds& binds, KeyAction a) {
    return binds.vk[size_t(a)][0];
}

std::string doubled_key(const KeyBinds& binds) {
    std::vector<uint8_t> seen;
    for (const auto& slots : binds.vk)
        for (const uint8_t vk : slots) {
            if (vk == 0) continue;
            if (std::find(seen.begin(), seen.end(), vk) != seen.end()) return std::to_string(vk);
            seen.push_back(vk);
        }
    return "";
}

const GameData& game_data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        const Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

struct Pages {
    game::HeroCharacter hero;
    FontCache fonts;
    Ui ui{fonts};
    hud::Hud h;
    UiScale scale = make_ui_scale(1280, 720);
    explicit Pages(const GameData& g) : hero(g, 1) {
        hero.learn_art(1, 21, 1);
        ui.begin(nullptr, scale, UiInput());
    }
    void key(bool hud::HudInput::* which) {
        hud::HudInput in;
        in.*which = true;
        h.frame(ui, in, hero, 720);
    }
    void art_key(int key, const std::string& over = "") {
        hud::HudInput in;
        if (!over.empty()) hud::Hud::target(over, scale, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y);
        in.art_key = key;
        h.frame(ui, in, hero, 720);
    }
    bool shows(int page) const { return h.inventory_open() && h.page() == page; }
};

std::unique_ptr<game::GameSession> session(const Vfs& vfs) {
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = 9356;
    cfg.sync_sectors = true;
    auto s = std::make_unique<game::GameSession>(vfs, cfg);
    s->load_all();
    return s;
}

}  // namespace

SACRED_TEST(key_layout_original_table) {
    const KeyBinds original(KeyLayout::Original);
    size_t bound = 0;
    for (const KeyActionInfo& a : kKeyActions) bound += a.original != 0;
    for (const OriginalKey& k : kOriginal)
        check(first_key(original, k.action) == k.vk, std::string(kKeyActions[size_t(k.action)].en) + " on " +
                                                         std::to_string(k.vk) + " as in the original, ours " +
                                                         std::to_string(first_key(original, k.action)));
    check(bound == std::size(kOriginal), "and nothing else has a key there");
    check(doubled_key(original).empty(), "one action per key, original: " + doubled_key(original));
    check(doubled_key(KeyBinds()).empty(), "one action per key, ours: " + doubled_key(KeyBinds()));
    const KeyBinds ours;
    check(first_key(ours, KeyAction::Horse) == 'H' && first_key(ours, KeyAction::Character) == 'C' &&
              first_key(ours, KeyAction::SaveNow) == kF6 && first_key(ours, KeyAction::PotionUndead) == 'Q',
          "our layout keeps its keys and gives the new actions the free ones");
}

SACRED_TEST(key_layout_keeps_chosen_keys) {
    KeyBinds mine;
    mine.vk[size_t(KeyAction::Inventory)][0] = 'F';
    mine.vk[size_t(KeyAction::Follow)][0] = 0;
    mine.vk[size_t(KeyAction::Map)][1] = 'P';
    const KeyBinds original = keys_in_layout(mine, KeyLayout::Modern, KeyLayout::Original, 'Q');
    check(first_key(original, KeyAction::Inventory) == 'F' && original.vk[size_t(KeyAction::Map)][1] == 'P',
          "chosen keys stay");
    check(first_key(original, KeyAction::ArtsPage) == 0 && first_key(original, KeyAction::Pause) == 0 &&
              first_key(original, KeyAction::PotionUndead) == 0,
          "a default gives way to them and to loot_key");
    check(first_key(original, KeyAction::Help) == 'H' && first_key(original, KeyAction::Horse) == 0,
          "the others follow the layout");

    // A file from before the new actions: E collects, Q shows the names of the loot.
    const UiSettings old = parse_settings("key_collect = E\nloot_key = Q\nkey_horse = H\n");
    check(old.key_layout == KeyLayout::Modern && first_key(old.keys, KeyAction::Collect) == 'E' &&
              first_key(old.keys, KeyAction::PotionAntidote) == 0 &&
              first_key(old.keys, KeyAction::PotionUndead) == 0 && first_key(old.keys, KeyAction::PotionMentor) == 'W',
          "new actions take no key the player uses");
    const UiSettings fresh = parse_settings("key_layout = original\nkey_map = Esc\n");
    check(fresh.keys == KeyBinds(KeyLayout::Original), "without lines the layout gives the keys");
    check(parse_settings(format_settings(fresh)) == fresh, "file and back");
}

SACRED_TEST(key_layout_in_menu) {
    InternalMenu m;
    UiSettings s;
    s.keys.vk[size_t(KeyAction::Horse)][0] = 'J';
    m.load(s);
    m.open();
    m.set_value("key_layout", int(KeyLayout::Original));
    UiSettings changed;
    check(m.take_settings(&changed) && changed.key_layout == KeyLayout::Original &&
              first_key(changed.keys, KeyAction::Help) == 'H' && first_key(changed.keys, KeyAction::Horse) == 'J' &&
              first_key(changed.keys, KeyAction::CombosPage) == 'C',
          "the rows move, the chosen horse key stays");
    check(m.menu().value("key_help") == 'H', "and the menu shows it");
    m.set_value("key_layout", int(KeyLayout::Modern));
    check(m.take_settings(&changed) && changed.keys == s.keys, "and back");
}

SACRED_TEST(key_press_of_script) {
    const flow::KeyPress f1 = flow::parse_key_press("F1"), shot = flow::parse_key_press("ctrl+b"),
                         space = flow::parse_key_press("shift+Space");
    check(f1.vk == kF1 && !f1.ctrl && shot.vk == 'B' && shot.ctrl && space.vk == ' ' && space.shift,
          "names and chords");
    check(flow::parse_key_press("nokey").vk == 0, "an unknown name presses nothing");
}

SACRED_TEST(key_zoom_steps) {
    game::KeyZoom keys;
    constexpr double kBase = 2, kFrame = 0.01;
    check(keys.step(1.7, kBase, game::ZoomKey::None, kFrame) == 1.7, "without a key the zoom stays");
    double zoom = kBase;
    for (int i = 0; i < 10; ++i) zoom = keys.step(zoom, kBase, game::ZoomKey::Plus, kFrame);
    check(std::fabs(kBase / zoom - 0.85) < 1e-9, "plus: 1.5 of the extent in a second");
    for (int i = 0; i < 100; ++i) zoom = keys.step(zoom, kBase, game::ZoomKey::None, kFrame);
    check(zoom == 2 * kBase, "and on to the double size");
    for (int i = 0; i < 300; ++i) zoom = keys.step(zoom, kBase, game::ZoomKey::Minus, kFrame);
    check(zoom == kBase / 2, "minus held: down to half the size");
}

SACRED_TEST_DATA(key_pages_of_inventory) {
    Pages p(game_data(game_dir));
    p.key(&hud::HudInput::key_arts);
    check(p.shows(hud::kPageArts), "F opens the combat arts");
    p.key(&hud::HudInput::key_combos);
    check(p.shows(hud::kPageCombos), "C turns to the combos");
    p.key(&hud::HudInput::key_inventory);
    check(p.shows(hud::kPageBackpack), "I to the backpack");
    p.key(&hud::HudInput::key_inventory);
    check(!p.h.inventory_open(), "the key of the open page closes");
}

SACRED_TEST_DATA(key_bound_arts) {
    Pages p(game_data(game_dir));
    const auto& keys = p.hero.art_bar().keys;
    p.key(&hud::HudInput::key_arts);
    p.art_key(1, "spot:21");
    check(keys[0] == 21, "F1 over a learned art binds it");
    p.art_key(2, "spot:21");
    check(keys[0] == 0 && keys[1] == 21, "an art has one key");
    p.art_key(2, "spot:21");
    check(keys[1] == 0, "the same key again frees it");
    p.art_key(1, "spot:21");
    p.key(&hud::HudInput::key_arts);
    game::put_art_in_slot(p.hero, 0, 1071);
    p.art_key(1);
    check(p.hero.art_bar().ids[p.hero.art_bar().selected] == 21, "F1 puts it into the chosen slot");
}

SACRED_TEST_DATA(key_follower_potion_and_save) {
    const Vfs vfs(game_dir, "");
    const auto s = session(vfs);
    std::vector<game::Creature*> people;
    for (game::Creature& c : s->population().creatures())
        if (!c.hostile && !c.dead && !c.gone && people.size() < 2 && s->combat().ensure(c.id)) people.push_back(&c);
    if (people.size() < 2) return check(false, "two people near the start");
    game::HeroInventory& inv = s->character().inventory();
    const std::vector<rules::GridItem> all = inv.backpack().items();
    for (const rules::GridItem& i : all) inv.remove(i.object_id);
    s->character().give_item(5171);

    check(game::follower_for_potion(*s) == 0, "no follower, no potion");
    const int full[2] = {1000, 400}, left[2] = {100, 300};
    for (int i = 0; i < 2; ++i) {
        people[size_t(i)]->flags |= game::kFollowFighter;
        game::CreatureFight& f = *s->combat().ensure(people[size_t(i)]->id);
        f.block.max_health = full[i];
        f.health = full[i];
    }
    check(game::heal_follower(*s) == 0 && inv.backpack().items().size() == 1, "nobody is hurt: the potion stays");
    for (int i = 0; i < 2; ++i) s->combat().ensure(people[size_t(i)]->id)->health = left[i];
    check(game::heal_follower(*s) == 5171 && inv.backpack().items().empty(), "a potion is used up");
    check(s->combat().ensure(people[1]->id)->health > 300 && s->combat().ensure(people[0]->id)->health == 100,
          "by the hurt follower with the smallest full health");

    s->character().learn_art(1, 21, 1);
    game::bind_art_key(s->character(), 5, 21);
    const std::vector<uint8_t> save = game::save_session(*s);
    const auto again = session(vfs);
    std::string error;
    check(game::load_session_state(*again, ByteView(save.data(), save.size()), &error), "loads " + error);
    check(again->character().art_bar().keys[5] == 21, "F6 keeps its art in the save");
}

SACRED_TEST_DATA(key_help_screens_have_texts) {
    const GameData& g = game_data(game_dir);
    for (int i = 0; i <= int(hud::HelpScreen::RuneExchange); ++i)
        for (const hud::HelpText& t : hud::help_texts(hud::HelpScreen(i)))
            check(!g.texts.text_by_number(t.number).empty() && t.x >= 0 && t.x + t.width <= 1050 && t.y < 768,
                  "help screen " + std::to_string(i) + ", text " + std::to_string(t.number));
}
