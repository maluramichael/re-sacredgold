#include "game/hero_character.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/log.h"
#include "gamedata/gamedata.h"
#include "rules/loot.h"
#include "rules/runes.h"
#include "rules/smith.h"

namespace sacred::game {

InventoryItem make_inventory_item(const GameData& gd, uint32_t type, const ItemValues* values) {
    InventoryItem it;
    it.type = type;
    it.category = type < gd.items.size() ? gd.items[type].category() : 0;
    const WeaponRecord* w = gd.weapons.find(type);
    it.weapon_kind = w ? w->weapon_kind : 0;
    it.size = rules::item_footprint(type, it.category, w);
    // Ohne eigene Werte der Satz, mit der Stufe nach den Werten wie im Original (rules::record_values).
    it.values = values ? *values : rules::record_values(gd, type);
    return it;
}

HeroCharacter::HeroCharacter(const GameData& gd, uint32_t hero_class, std::string name)
    : gd_(gd), name_(std::move(name)), inv_(int(hero_class)) {
    // Vampirin bei Nacht (7) hat die Vorlage der Vampirin (6).
    const uint32_t tmpl_class = hero_class == 7 ? 6 : hero_class;
    const HeroTemplate* t = nullptr;
    for (const HeroTemplate& h : gd.heroes)
        if (h.stats.hero_class == tmpl_class) t = &h;
    if (!t) throw std::runtime_error("Keine Heldenvorlage für Klasse " + std::to_string(hero_class));
    load(*t, hero_class, false);
    // Künste der Vorlage mit gesetztem Bit 0 lehrt eine Rune; ein neues Spiel kennt sie nicht (die Seraphim
    // beginnt nur mit 1071, nicht mit Zauber 18; OpenSacred arts.md "The heroes' starting arts").
    arts_.erase(std::remove_if(arts_.begin(), arts_.end(), [](const HeroArt& a) { return (a.flags & 1) != 0; }),
                arts_.end());
    // Ein neues Spiel beginnt ohne Gold: die Vorlagen tragen 5.000, die Stände eines neuen Spiels des Originals
    // haben 0 (Feld cCreature +0x3EE, 0xC7 @1051; docs/module-savegame.md "Spielstände des Originals").
    inv_.set_gold(0);
    recompute();
}

HeroCharacter::HeroCharacter(const GameData& gd, const HeroTemplate& saved, std::string name)
    : gd_(gd), name_(std::move(name)), inv_(int(saved.stats.hero_class)) {
    load(saved, saved.stats.hero_class, true);
}

void HeroCharacter::load(const HeroTemplate& t, uint32_t hero_class, bool other_weapon_sets) {
    class_record_ = gd_.creatures.find(hero_class);
    if (!class_record_) throw std::runtime_error("Kein Creature.pak-Satz für Klasse " + std::to_string(hero_class));
    sheet_ = rules::sheet_from_template(t, *class_record_);
    sheet_.hero_class = int(hero_class);
    arts_ = t.stats.arts;
    combos_ = t.stats.combos;
    art_bar_ = ArtBar();
    std::copy(t.backpack.art_slots.begin(), t.backpack.art_slots.end(), art_bar_.ids);
    std::copy(t.backpack.night_art_slots.begin(), t.backpack.night_art_slots.end(), art_bar_.other);
    art_bar_.selected = t.backpack.art_selected;
    attribute_points_ = t.stats.attribute_points;
    skill_points_ = t.stats.skill_points;
    skills_to_learn_ = t.stats.skills_to_learn;
    inv_.set_gold(t.stats.gold);

    auto find_item = [&](uint32_t obj) -> const HeroItem* {
        for (const HeroItem& it : t.items)
            if (it.object_id == obj) return &it;
        return nullptr;
    };
    auto to_item = [&](const HeroItem& h) {
        InventoryItem it = make_inventory_item(gd_, h.type, &h.values);
        it.id = h.object_id;
        it.name_key = h.name_key;
        it.socketed = h.socketed;
        return it;
    };
    // Ausrüstung über die Objektkennungen in 0xC7 @435 (docs/module-gamedata.md, Seraphim: 7901 in Platz 13).
    for (int slot = 0; slot < rules::kEquipSlots; ++slot)
        if (const HeroItem* h = find_item(t.stats.equipment[slot])) inv_.add_equipped(to_item(*h), slot);
    // Rucksack 0xCA: Zellen mit der Objektkennung und dem Index der oberen linken Zelle.
    const int w = std::max<int>(1, t.backpack.width());
    for (const BackpackCell& c : t.backpack.cells)
        if (const HeroItem* h = find_item(c.object_id))
            inv_.add_item_at(to_item(*h), int(c.index) % w, int(c.index) / w);
    // Waffen der Sätze, die nicht in den Händen sind: an die erste freie Stelle des Rucksacks.
    if (other_weapon_sets)
        for (uint32_t id : t.backpack.weapon_sets) {
            const HeroItem* h = find_item(id);
            if (h && !inv_.item(id) && !inv_.add_item(to_item(*h)))
                log_line("Held: kein Platz im Rucksack für Gegenstand %u eines Waffensatzes", h->type);
        }
    recompute();
    health_ = block_.max_health;
}

rules::RequirementInput HeroCharacter::requirements() const {
    rules::RequirementInput in;
    in.hero_class = sheet_.hero_class;
    in.level = sheet_.level;
    in.attributes = block_.attributes;
    // Learned plus worn, like every check of the original (0x582450).
    for (const rules::SkillSlot& s : block_.skills) in.skills.push_back({s.id, s.level});
    return in;
}

rules::HeroInput hero_input_with_hands(const rules::CharacterSheet& sheet, const HeroInventory& inv) {
    // Waffenfertigkeit, Fern- und Schildkampf hängen an dem, was in den Händen ist (0x578ED0, wie bei den Kreaturen):
    // die Waffe rechts, sonst die links, Klasse 14 zählt als 12.
    rules::HeroInput in = rules::hero_input(sheet);
    const InventoryItem* right = inv.item(inv.equipped(rules::kRightHand));
    const InventoryItem* left = inv.item(inv.equipped(rules::kLeftHand));
    const InventoryItem* w = right ? right : (left && left->category != rules::cat::Shield ? left : nullptr);
    const int kind = !w ? 0 : (w->weapon_kind == 14 ? 12 : w->weapon_kind);
    const bool two = right && left && right->category == rules::cat::Weapon && left->category == rules::cat::Weapon;
    in.weapon_skill = rules::weapon_skill_for(kind, w ? int((w->values.flags >> 8) & 0xFF) : 0, two);
    in.ranged = kind == 7 || kind == 12 || kind == 13;
    in.shield = left && left->category == rules::cat::Shield;
    return in;
}

// The speed boost scales attack speed and pace; the frenzy is added to the attack speed after the rest, the sum held
// at 220 (0x584FFC).
static void apply_speed_boost(rules::CombatBlock& block, const HeroBoost& boost) {
    if (boost.speed != 0) {
        block.attack_speed = std::clamp(int(float(block.attack_speed) * (1.0f + boost.speed)), 100, 220);
        block.pace = int(float(block.pace) * (1.0f + boost.speed));
    }
    if (boost.attack_speed_add != 0) block.attack_speed = (std::min)(220, block.attack_speed + boost.attack_speed_add);
}

void HeroCharacter::recompute() {
    sheet_.equipped = inv_.worn_values();
    // Die Teile in den Sockeln zählen nur mit ihren Bonusplätzen: Schaden, Widerstände, A und D stecken schon im Wert
    // des Gegenstands (0x579DFF, 0x57A19C, docs/module-smith.md).
    for (uint32_t id : inv_.worn()) {
        const InventoryItem* it = inv_.item(id);
        if (!it) continue;
        for (size_t i = 0; i < it->socketed.size() && i < 8; ++i)
            if (it->values.sockets[i]) sheet_.equipped.push_back(rules::bonuses_only(it->socketed[i]));
    }
    sheet_.equipment_types = inv_.worn_types();
    sheet_.gold = inv_.gold();
    const rules::Balance b(gd_.balance);
    rules::HeroInput in = hero_input_with_hands(sheet_, inv_);
    in.sets = count_sets();
    // Die Nachtform der Vampirin rechnet mit den Grundwerten des Creature.pak-Satzes 7 (0x557977..0x5579E2); der Bogen
    // selbst (und damit der Spielstand) behält die der Tagesform.
    const CreatureRecord* record = class_record_;
    const CreatureRecord* night = boost_.night ? gd_.creatures.find(rules::kVampiressNight) : nullptr;
    if (night) {
        record = night;
        for (size_t i = 0; i < rules::kAttributes; ++i) in.stats.base[i] = night->base[i];
        in.night_form = true;
    }
    block_ = rules::compute_hero_block(b, *record, in);
    rules::apply_rider(b, rider_,
                       block_);  // im Sattel: Reitfaktor auf A, Lebensanteil des Pferdes (docs/module-horses.md)
    rules::apply_art_bonuses(arts_, sheet_.hero_class, block_.art_bonus, block_.set_art_bonus, block_.all_arts);
    // Wirkungen laufender Kampfkünste: auf die Faktoren von A und D, die Widerstände und das Tempo.
    if (block_.attack_factor > 0) block_.attack *= (block_.attack_factor + boost_.attack) / block_.attack_factor;
    if (block_.defense_factor > 0) block_.defense *= (block_.defense_factor + boost_.defense) / block_.defense_factor;
    for (int i = 0; i < 4; ++i) block_.resistance[i] += boost_.resist[i];
    for (int k = 0; k < 4; ++k) {
        if (boost_.damage[k] == 0 || block_.damage_factor[k] <= 0) continue;
        const float factor = block_.damage_factor[k];
        const float raised = (factor + boost_.damage[k]) / factor;
        block_.damage_min[k] *= raised;
        block_.damage_max[k] *= raised;
        block_.damage_factor[k] += boost_.damage[k];
        block_.spell_factor[k] += boost_.damage[k];
    }
    if (boost_.fire_flat != 0) {
        block_.damage_min[rules::kFire] += boost_.fire_flat;
        block_.damage_max[rules::kFire] += boost_.fire_flat;
    }
    if (boost_.convert > 0 && boost_.convert_to > 0) {  // the first effect 53 (0x57CA45): part * end + 0.5, truncated
        const int to = boost_.convert_to;
        const auto moved = [&](float end) { return std::floor(boost_.convert * end + 0.5f); };
        const auto least = moved(float(block_.damage_min[rules::kPhysical]));
        const auto most = moved(float(block_.damage_max[rules::kPhysical]));
        block_.damage_min[rules::kPhysical] -= least;
        block_.damage_max[rules::kPhysical] -= most;
        block_.damage_min[to] += least;
        block_.damage_max[to] += most;
    }
    apply_speed_boost(block_, boost_);
    seen_revision_ = inv_.revision();
}

// Getragene Teile je Set und was sie geben (0x5711F0, 0x571710).
rules::SetSums HeroCharacter::count_sets() {
    const rules::SetIndex sets(gd_.sets);
    std::vector<uint32_t> backpack, socketed;
    std::vector<int> full;  // Sets 60..65: drei Teile desselben Sets in den Sockeln eines seiner Teile
    for (const auto& kv : inv_.items()) {
        const InventoryItem& it = kv.second;
        const ItemPlace place = inv_.place_of(kv.first);
        if (place == ItemPlace::Backpack) backpack.push_back(it.type);
        if (place != ItemPlace::Equipped) continue;
        const int set = sets.set_of(it.type);
        int same = 0;
        for (size_t k = 0; k < it.socketed.size(); ++k) {
            socketed.push_back(it.socketed[k].type);
            if (set && k < 3 && sets.set_of(it.socketed[k].type) == set) ++same;
        }
        if (same == 3) full.push_back(set);
    }
    set_counts_ = sets.count_worn(sheet_.equipment_types, backpack, socketed);
    return rules::set_sums(set_counts_, difficulty_, full);
}

void HeroCharacter::set_difficulty(rules::Difficulty d) {
    if (d == difficulty_) return;
    difficulty_ = d;
    recompute();
    health_ = std::min(health_, block_.max_health);
}

bool HeroCharacter::read_rune(uint32_t item_id) {
    const InventoryItem* it = inv_.item(item_id);
    if (!it || it->category != rules::cat::Rune || inv_.place_of(item_id) != ItemPlace::Backpack) return false;
    if (rules::check_requirements(it->values, requirements()) != rules::RequirementResult::Ok) return false;
    const int art = it->type < gd_.items.size() ? gd_.items[it->type].rune() : 0;
    if (!rules::read_rune(arts_, art, sheet_.hero_class)) return false;
    inv_.remove(item_id);
    recompute();
    return true;
}

bool HeroBoost::operator==(const HeroBoost& o) const {
    return attack == o.attack && defense == o.defense && speed == o.speed && night == o.night &&
           fire_flat == o.fire_flat && convert == o.convert && convert_to == o.convert_to && damage[0] == o.damage[0] &&
           damage[1] == o.damage[1] && damage[2] == o.damage[2] && damage[3] == o.damage[3] &&
           attack_speed_add == o.attack_speed_add && resist[0] == o.resist[0] && resist[1] == o.resist[1] &&
           resist[2] == o.resist[2] && resist[3] == o.resist[3];
}

void HeroCharacter::set_boost(const HeroBoost& b) {
    art_bar_.show(b.night);
    if (b == boost_) return;
    boost_ = b;
    recompute();
    health_ = std::min(health_, block_.max_health);
}

void HeroCharacter::set_rider(const rules::RiderBonus& r) {
    if (r.on == rider_.on && r.cls == rider_.cls && r.horse_level == rider_.horse_level) return;
    rider_ = r;
    recompute();
    health_ = std::min(health_, block_.max_health);  // das Leben bleibt, gehalten am Höchstwert (0x5658F0)
}

void HeroCharacter::refill_combos() {
    for (HeroCombo& c : combos_) c.done = c.wait;
}

void HeroCharacter::learn_art(uint32_t kind, uint16_t id, uint8_t level) {
    for (const HeroArt& a : arts_)
        if (a.id == id) return;
    HeroArt a;
    a.kind = kind;
    a.id = id;
    a.level = level;
    a.flags = 1;
    a.factor = 1.0f;
    arts_.push_back(a);
}

bool HeroCharacter::refresh() {
    if (seen_revision_ == inv_.revision()) return false;
    recompute();
    health_ = std::min(health_, block_.max_health);
    return true;
}

void HeroCharacter::set_health(int h) {
    health_ = std::clamp(h, 0, block_.max_health);
}

void HeroCharacter::add_experience(uint32_t xp) {
    const int old = sheet_.level;
    sheet_.experience = rules::clamp_experience(uint64_t(sheet_.experience) + xp);
    const int now = rules::level_for_experience(sheet_.experience);
    if (now <= old) return;
    const rules::LevelPoints p =
        rules::points_for_levels(rules::Balance(gd_.balance), old, now, int(sheet_.skills.size()), skills_to_learn_);
    attribute_points_ += p.attribute;
    skill_points_ += p.skill;
    skills_to_learn_ += p.to_learn;
    sheet_.level = now;
    sheet_.stats.level = now;
    recompute();
    health_ = block_.max_health;
}

void HeroCharacter::restore(Restore r) {
    sheet_ = std::move(r.sheet);
    arts_ = std::move(r.arts);
    combos_ = r.combos;
    art_bar_ = r.art_bar;
    last_foe_ = r.last_foe;
    potions_ = r.potions;
    boost_ = HeroBoost();
    attribute_points_ = r.attribute_points;
    skill_points_ = r.skill_points;
    skills_to_learn_ = r.skills_to_learn;
    inv_ = std::move(r.inventory);
    recompute();
    health_ = std::clamp(r.health, 0, block_.max_health);
}

bool HeroCharacter::spend_attribute(int attribute) {
    if (attribute < 0 || attribute >= rules::kAttributes || attribute_points_ <= 0 ||
        sheet_.stats.spent[size_t(attribute)] >= 255)
        return false;
    ++sheet_.stats.spent[size_t(attribute)];
    --attribute_points_;
    recompute();
    health_ = std::min(health_, block_.max_health);
    return true;
}

bool HeroCharacter::can_raise_skill(int slot) const {
    if (slot < 0 || slot >= int(sheet_.skills.size()) || skill_points_ <= 0) return false;
    const int base = sheet_.skills[size_t(slot)].level;
    return base < sheet_.level && base < rules::kSkillBaseCap;
}

bool HeroCharacter::raise_skill(int slot) {
    if (!can_raise_skill(slot)) return false;
    ++sheet_.skills[size_t(slot)].level;
    --skill_points_;
    recompute();
    health_ = std::min(health_, block_.max_health);
    return true;
}

std::vector<int> HeroCharacter::learnable_skills() const {
    if (skills_to_learn_ <= 0 || int(sheet_.skills.size()) >= rules::kSkillSlots) return {};
    return rules::learnable_skills(*class_record_, sheet_.skills);
}

bool HeroCharacter::learn_skill(int skill) {
    const std::vector<int> open = learnable_skills();
    if (std::find(open.begin(), open.end(), skill) == open.end()) return false;
    sheet_.skills.push_back({skill, 1});
    --skills_to_learn_;
    recompute();
    health_ = std::min(health_, block_.max_health);
    return true;
}

uint32_t HeroCharacter::give_item(uint32_t type, const ItemValues* values) {
    return inv_.add_item(make_inventory_item(gd_, type, values));
}

}  // namespace sacred::game
