// Picked up items go straight on (HeroInventory::equip_picked, hud::HeroItemSink; docs/module-hud.md, 0x558080).
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/combo_master.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "hud/hero_item_sink.h"
#include "hud/hud.h"
#include "ui/font.h"
#include "ui/key_binds.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr uint32_t kHair = 4007;  // a stock piece of the Seraphim

bool stock(uint32_t type) {
    return type == kHair;
}

game::InventoryItem piece(uint32_t type, int category, int weapon_kind = 0) {
    game::InventoryItem it;
    it.type = type;
    it.category = category;
    it.weapon_kind = weapon_kind;
    it.values.type = type;
    return it;
}

rules::RequirementInput hero(int hero_class, int level = 1) {
    rules::RequirementInput in;
    in.hero_class = hero_class;
    in.level = level;
    return in;
}

size_t worn_count(const game::HeroInventory& inv) {
    size_t n = 0;
    for (const uint32_t id : inv.worn()) n += id != 0;
    return n;
}

struct SlotKind {
    int hero, category, weapon_kind;
    std::vector<int> slots;  // filled one after the other, then the backpack takes it
};

void fill(const SlotKind& k) {
    game::HeroInventory inv(k.hero);
    const game::InventoryItem it = piece(3000, k.category, k.weapon_kind);
    for (const int slot : k.slots)
        check(inv.equip_picked(it, hero(k.hero), stock) && inv.equipped(slot), "picked up into its free slot");
    check(!inv.equip_picked(it, hero(k.hero), stock) && worn_count(inv) == k.slots.size(),
          "no free slot left: backpack");
}

// The hero without a window, his items and the ground.
struct ThrowPlay {
    Vfs vfs;
    game::GameSession s;
    interact::Interaction in;
    static game::SessionConfig config() {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        return cfg;
    }
    explicit ThrowPlay(const std::string& game_dir) : vfs(game_dir, ""), s(vfs, config()), in(s) { s.load_all(); }
    game::HeroInventory& inv() { return s.character().inventory(); }
};

void run_collect(ThrowPlay& p, int filter) {
    p.in.collect(filter);
    for (int i = 0; i < 300 && p.in.pending() != interact::ActionKind::None; ++i) {
        p.s.update(1.0 / 60);
        p.in.update(1.0 / 60);
    }
}

}  // namespace

SACRED_TEST(inventory_pickup_slots) {
    using namespace rules;
    const std::vector<SlotKind> kinds = {
        {kSeraphim, cat::Helmet, 0, {kHelmet}},
        {kSeraphim, cat::Armour, 0, {kArmour}},
        {kSeraphim, cat::Belt, 0, {kBelt}},
        {kSeraphim, cat::Boots, 0, {kBoots}},
        {kGladiator, cat::Gloves, 0, {kGloves}},
        {kSeraphim, cat::Arms, 0, {kArms}},
        {kSeraphim, cat::Amulet, 0, {kAmulet1}},
        {kMage, cat::Amulet, 0, {kAmulet1, kAmulet2}},
        {kWoodElf, cat::Ring, 0, {kRing1, kRing2, kRing3, kRing4}},
        {kDwarf, cat::Cannon, 0, {kCannon}},
        {kSeraphim, cat::Shoulder, 0, {kShoulder}},
        {kGladiator, cat::Greaves, 0, {kGreaves}},
        {kSeraphim, cat::Wings, 0, {kWings}},
        {kSeraphim, cat::Weapon, 2, {kRightHand}},
        {kSeraphim, cat::Weapon, 12, {kLeftHand}},  // a bow
        {kSeraphim, cat::Shield, 0, {}},            // no hand is filled by a shield
        {kSeraphim, cat::Potion, 0, {}},
    };
    for (const SlotKind& k : kinds) fill(k);
}

SACRED_TEST(inventory_pickup_rules) {
    game::HeroInventory inv(rules::kSeraphim);
    game::InventoryItem helm = piece(3005, rules::cat::Helmet);
    helm.values.required_level = 5;
    const uint32_t hair = inv.add_equipped(piece(kHair, rules::cat::Helmet), rules::kHelmet);
    check(!inv.equip_picked(helm, hero(rules::kSeraphim), stock) && inv.equipped(rules::kHelmet) == hair,
          "unusable: backpack");
    check(inv.equip_picked(helm, hero(rules::kSeraphim, 5), stock) && !inv.item(hair) &&
              inv.item(inv.equipped(rules::kHelmet))->type == 3005,
          "the stock piece gives way and is gone");
    inv.add_equipped(piece(3010, rules::cat::Shield), rules::kLeftHand);
    check(!inv.equip_picked(piece(1726, rules::cat::Weapon, 2), hero(rules::kSeraphim), stock) &&
              !inv.equipped(rules::kRightHand),
          "a weapon only into a hand while both are empty");
}

// The sink with the game data: a picked up helmet goes on the head, over a stock piece of Items.pak.
SACRED_TEST_DATA(inventory_pickup_helmet) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = rules::kSeraphim;
    cfg.sector_functions = false;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const ItemTable& items = s.data().items;
    interact::LootItem helm;
    for (uint32_t t = 1; t < items.size() && !helm.type; ++t)
        if (items[t].category() == rules::cat::Helmet && !(items[t].flags_word() & 0x2000000u)) helm.type = t;
    hud::HeroItemSink sink(s);
    const game::HeroInventory& inv = s.character().inventory();
    check(helm.type && sink.take_item(helm) && inv.item(inv.equipped(rules::kHelmet))->type == helm.type,
          "picked up helmet is worn");
}

SACRED_TEST_DATA(hud_collect) {
    ThrowPlay p(game_dir);
    hud::HeroItemSink sink(p.s);
    p.in.set_sink(&sink);
    for (int i = 0; i < 120; ++i) {
        if (p.in.window_open()) p.in.choose(0);
        p.s.update(1.0 / 60);
        p.in.update(1.0 / 60);
    }
    check(!p.in.blocks_world() && !p.s.host().cinema(), "hero can collect after the opening dialogue");
    const auto& hero = p.s.game().hero();
    interact::LootItem potion;
    potion.category = rules::cat::Potion;
    potion.type = 5171;
    potion.values = p.s.data().weapons.find(potion.type)->values;
    for (const int dx : {-50, 50, 250}) p.in.drop_loot({potion}, hero.x + dx, hero.y, hero.floor);
    const size_t before = p.inv().backpack().items().size();
    FontCache fonts;
    Ui ui(fonts);
    const UiScale scale = make_ui_scale(1280, 720);
    ui.begin(nullptr, scale, UiInput());
    hud::Hud h;
    hud::HudInput input;
    check(hud::Hud::target("collect", scale, 1, 1, input.mouse_x, input.mouse_y), "Collect button");
    input.left_pressed = true;
    const auto frame = h.frame(ui, input, p.s.character(), 720);
    check(frame.click_used && frame.collect, "Collect received the click");
    if (frame.collect) run_collect(p, 0);
    check(p.inv().backpack().items().size() == before + 3, "Collect takes all three potions");

    interact::LootItem gold, rune;
    gold.type = 5132;
    gold.gold = 21;
    rune.category = rules::cat::Rune;
    rune.type = game::exchange_runes(p.s.data(), 1).at(0);
    const auto coins = p.inv().gold();
    p.in.drop_loot({gold, rune, potion}, hero.x, hero.y, hero.floor);
    const auto picked = p.in.stats().picked;
    hud::HudInput key;
    key.key_collect = key_active(KeyBinds{}, KeyAction::Collect, 0x79, [](int vk) { return vk == 'A'; });
    if (h.frame(ui, key, p.s.character(), 720).collect) run_collect(p, 2);
    check(p.inv().gold() == coins + 21 && p.in.stats().picked == picked + 1, "A with filter 2 takes just gold");
    const auto left = p.in.ground_items().back().object;
    interact::LootItem blade;
    blade.type = 7901;
    blade.category = rules::cat::Weapon;
    blade.values.flags = 7u << 16;
    p.in.drop_loot({blade}, hero.x, hero.y, hero.floor);
    run_collect(p, 1);
    check(p.in.stats().picked == picked + 3 && p.in.ground_item(left),
          "filter 1 takes the rune and quality 7 weapon at level one and leaves the small potion");
    while (p.inv().add_item(game::make_inventory_item(p.s.data(), potion.type, nullptr))) {
    }
    run_collect(p, 0);
    const auto line = p.in.take_collect_voice();
    check(line >= 18156 && line <= 18166 && !p.in.take_collect_voice() && p.in.ground_item(left) &&
              p.in.pending() == interact::ActionKind::None,
          "full backpack stops Collect, leaves the potion and queues one Seraphim voice line");
}

// Full backpack and an item on the pointer: a click into the world asks for the throw (0x6176CE) and no longer tries
// the backpack.
SACRED_TEST_DATA(hud_throw_asked) {
    ThrowPlay p(game_dir);
    const uint32_t blade = p.inv().equipped(rules::kRightHand);
    check(blade && p.inv().pick_up(blade) == game::InventoryResult::Ok, "the blade hangs on the pointer");
    while (p.inv().add_item(game::make_inventory_item(p.s.data(), 5171, nullptr))) {
    }
    check(p.inv().stow_held() == game::InventoryResult::NoRoom, "the backpack is full");
    FontCache fonts;
    Ui ui(fonts);
    ui.begin(nullptr, make_ui_scale(1280, 720), UiInput());
    hud::Hud h;
    hud::HudInput world;
    world.mouse_x = 640;
    world.mouse_y = 288;
    world.left_pressed = true;
    const hud::HudFrame f = h.frame(ui, world, p.s.character(), 720);
    check(f.drop_held && f.click_used && p.inv().held() == blade, "the click asks for the throw");
}

// The item lands on the free cell beside the hero towards the click (0x611620) and stays the same.
SACRED_TEST_DATA(hud_throw_held) {
    ThrowPlay p(game_dir);
    const game::InventoryItem was = *p.inv().item(p.inv().equipped(rules::kRightHand));
    p.inv().remove(was.id);
    const game::Hero& hero = p.s.game().hero();
    for (const auto& d : {std::pair<int, int>{1, 0}, {0, 1}, {-1, 0}, {0, -1}}) {
        const game::CellPos want{hero.cell_x() + d.first, hero.cell_y() + d.second, hero.floor};
        check(p.s.terrain().walkable(want.x, want.y, want.floor),
              "free cell at " + std::to_string(d.first) + "," + std::to_string(d.second));
        p.inv().hold_item(was);
        const bool thrown = hud::throw_held(p.inv(), p.in, hero.x + d.first * 400.0, hero.y + d.second * 400.0);
        const interact::GroundItem& g = p.in.ground_items().back();
        check(thrown && !p.inv().held() && g.floor == want.floor && game::unit_to_cell(g.x) == want.x &&
                  game::unit_to_cell(g.y) == want.y,
              "it lies there, the pointer is empty");
        check(g.item.type == was.type && g.item.name_key == was.name_key && g.item.values.price == was.values.price &&
                  g.item.socketed.size() == was.socketed.size(),
              "type, values, name and sockets stay");
    }
    check(!hud::throw_held(p.inv(), p.in, hero.x, hero.y), "an empty hand throws nothing");
}
