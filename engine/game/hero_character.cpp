#include "game/hero_character.h"

#include <algorithm>
#include <stdexcept>

#include "gamedata/gamedata.h"

namespace sacred::game {

InventoryItem make_inventory_item(const GameData& gd, uint32_t type, const ItemValues* values) {
    InventoryItem it;
    it.type = type;
    it.category = type < gd.items.size() ? gd.items[type].category() : 0;
    const WeaponRecord* w = gd.weapons.find(type);
    it.weapon_kind = w ? w->weapon_kind : 0;
    it.size = rules::item_footprint(type, it.category, w);
    if (values) it.values = *values;
    else if (w) it.values = w->values;
    else it.values.type = type;
    return it;
}

HeroCharacter::HeroCharacter(const GameData& gd, uint32_t hero_class, std::string name)
    : gd_(gd), name_(std::move(name)), inv_(int(hero_class)) {
    // Vampirin bei Nacht (7) hat die Vorlage der Vampirin (6).
    const uint32_t tmpl_class = hero_class == 7 ? 6 : hero_class;
    const HeroTemplate* t = nullptr;
    for (const HeroTemplate& h : gd.heroes)
        if (h.stats.hero_class == tmpl_class) t = &h;
    class_record_ = gd.creatures.find(hero_class);
    if (!t || !class_record_)
        throw std::runtime_error("Keine Heldenvorlage oder kein Creature.pak-Satz für Klasse " +
                                 std::to_string(hero_class));
    sheet_ = rules::sheet_from_template(*t, *class_record_);
    sheet_.hero_class = int(hero_class);
    arts_ = t->stats.arts;
    attribute_points_ = t->stats.attribute_points;
    skill_points_ = t->stats.skill_points;
    inv_.set_gold(t->stats.gold);

    auto find_item = [&](uint32_t obj) -> const HeroItem* {
        for (const HeroItem& it : t->items)
            if (it.object_id == obj) return &it;
        return nullptr;
    };
    auto to_item = [&](const HeroItem& h) {
        InventoryItem it = make_inventory_item(gd, h.type, &h.values);
        it.id = h.object_id;
        it.name_key = h.name_key;
        it.socketed = h.socketed;
        return it;
    };
    // Ausrüstung über die Objektkennungen in 0xC7 @435 (docs/module-gamedata.md, Seraphim: 7901 in Platz 13).
    for (int slot = 0; slot < rules::kEquipSlots; ++slot)
        if (const HeroItem* h = find_item(t->stats.equipment[slot])) inv_.add_equipped(to_item(*h), slot);
    // Rucksack 0xCA: Zellen mit der Objektkennung und dem Index der oberen linken Zelle.
    const int w = std::max<int>(1, t->backpack.width());
    for (const BackpackCell& c : t->backpack.cells)
        if (const HeroItem* h = find_item(c.object_id))
            inv_.add_item_at(to_item(*h), int(c.index) % w, int(c.index) / w);
    recompute();
    health_ = block_.max_health;
}

rules::RequirementInput HeroCharacter::requirements() const {
    rules::RequirementInput in;
    in.hero_class = sheet_.hero_class;
    in.level = sheet_.level;
    in.attributes = block_.attributes;
    for (const rules::SkillSlot& s : sheet_.skills) in.skills.push_back({s.id, s.level});
    return in;
}

void HeroCharacter::recompute() {
    sheet_.equipped = inv_.worn_values();
    sheet_.equipment_types = inv_.worn_types();
    sheet_.gold = inv_.gold();
    const rules::Balance b(gd_.balance);
    block_ = rules::compute_hero_block(b, *class_record_, rules::hero_input(sheet_));
    seen_revision_ = inv_.revision();
}

bool HeroCharacter::refresh() {
    if (seen_revision_ == inv_.revision()) return false;
    recompute();
    health_ = std::min(health_, block_.max_health);
    return true;
}

void HeroCharacter::set_health(int h) { health_ = std::clamp(h, 0, block_.max_health); }

void HeroCharacter::add_experience(uint32_t xp) {
    const int old = sheet_.level;
    sheet_.experience = rules::clamp_experience(uint64_t(sheet_.experience) + xp);
    const int now = rules::level_for_experience(sheet_.experience);
    if (now <= old) return;
    for (int l = old; l < now; ++l) {
        attribute_points_ += 1;
        skill_points_ += rules::skill_points_for_level(int(sheet_.skills.size()));
    }
    sheet_.level = now;
    sheet_.stats.level = now;
    recompute();
    health_ = block_.max_health;
}

void HeroCharacter::restore(Restore r) {
    sheet_ = std::move(r.sheet);
    arts_ = std::move(r.arts);
    attribute_points_ = r.attribute_points;
    skill_points_ = r.skill_points;
    inv_ = std::move(r.inventory);
    recompute();
    health_ = std::clamp(r.health, 0, block_.max_health);
}

uint32_t HeroCharacter::give_item(uint32_t type, const ItemValues* values) {
    return inv_.add_item(make_inventory_item(gd_, type, values));
}

}  // namespace sacred::game
