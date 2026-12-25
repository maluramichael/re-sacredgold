// Picked up items go straight on (HeroInventory::equip_picked, hud::HeroItemSink; docs/module-hud.md, 0x558080).
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "hud/hero_item_sink.h"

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
