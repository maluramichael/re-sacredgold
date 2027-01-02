#include "game/hero_inventory.h"

#include <algorithm>

namespace sacred::game {

namespace {
constexpr uint32_t kOutside = 0xFFFFFFFFu;

InventoryResult from_requirement(rules::RequirementResult r) {
    switch (r) {
        case rules::RequirementResult::Ok:
            return InventoryResult::Ok;
        case rules::RequirementResult::WrongClass:
            return InventoryResult::WrongClass;
        case rules::RequirementResult::Level:
            return InventoryResult::Level;
        case rules::RequirementResult::Attribute:
            return InventoryResult::Attribute;
        case rules::RequirementResult::Skill:
            return InventoryResult::Skill;
    }
    return InventoryResult::WrongClass;
}
}  // namespace

const char* inventory_result_name(InventoryResult r) {
    switch (r) {
        case InventoryResult::Ok:
            return "ok";
        case InventoryResult::NotFound:
            return "nicht gefunden";
        case InventoryResult::HandFull:
            return "Zeiger belegt";
        case InventoryResult::HandEmpty:
            return "Zeiger leer";
        case InventoryResult::NoRoom:
            return "kein Platz";
        case InventoryResult::Blocked:
            return "Fläche belegt";
        case InventoryResult::WrongSlot:
            return "falscher Platz";
        case InventoryResult::WrongClass:
            return "falsche Klasse";
        case InventoryResult::Level:
            return "Stufe zu niedrig";
        case InventoryResult::Attribute:
            return "Attribut zu niedrig";
        case InventoryResult::Skill:
            return "Fertigkeit fehlt";
    }
    return "?";
}

HeroInventory::HeroInventory(int hero_class) : hero_class_(hero_class) {}

void HeroInventory::set_gold(uint32_t g) {
    gold_ = g;
    touch();
}

void HeroInventory::add_gold(uint32_t g) {
    const uint64_t s = uint64_t(gold_) + g;
    gold_ = s > 0xFFFFFFFFull ? 0xFFFFFFFFu : uint32_t(s);
    touch();
}

bool HeroInventory::spend_gold(uint32_t g) {
    if (g > gold_) return false;
    gold_ -= g;
    touch();
    return true;
}

const InventoryItem* HeroInventory::item(uint32_t id) const {
    auto it = items_.find(id);
    return it == items_.end() ? nullptr : &it->second;
}

int HeroInventory::slot_of(uint32_t id) const {
    if (id == 0) return -1;
    for (int s = 0; s < rules::kEquipSlots; ++s)
        if (worn_[size_t(s)] == id) return s;
    return -1;
}

ItemPlace HeroInventory::place_of(uint32_t id) const {
    if (!item(id)) return ItemPlace::None;
    if (id == held_) return ItemPlace::Held;
    if (slot_of(id) >= 0) return ItemPlace::Equipped;
    if (grid_.find(id)) return ItemPlace::Backpack;
    return ItemPlace::None;
}

uint32_t HeroInventory::equipped(int slot) const {
    return slot >= 0 && slot < rules::kEquipSlots ? worn_[size_t(slot)] : 0;
}

std::array<uint32_t, rules::kEquipSlots> HeroInventory::worn_types() const {
    std::array<uint32_t, rules::kEquipSlots> t{};
    for (int s = 0; s < rules::kEquipSlots; ++s)
        if (const InventoryItem* it = item(worn_[size_t(s)])) t[size_t(s)] = it->type;
    return t;
}

std::vector<ItemValues> HeroInventory::worn_values() const {
    std::vector<ItemValues> v;
    for (int s = 0; s < rules::kEquipSlots; ++s)
        if (const InventoryItem* it = item(worn_[size_t(s)])) v.push_back(it->values);
    return v;
}

uint32_t HeroInventory::new_id() {
    while (items_.count(next_id_)) ++next_id_;
    return next_id_++;
}

uint32_t HeroInventory::add_item(InventoryItem it) {
    int x = 0, y = 0;
    if (!grid_.find_free(it.size, x, y)) return 0;
    return add_item_at(std::move(it), x, y);
}

namespace {
// Reihenfolge der Kategorien beim Sortieren (docs/re/inventory.md "The sort", 0x5DB6B0); unbekannte zuletzt.
int sort_rank(int category) {
    static const int order[] = {28, 30, 31, 8,  20, 9, 15, 14, 16, 5,  17, 18, 19, 6, 13, 21, 22,
                                23, 24, 25, 29, 33, 0, 10, 11, 12, 27, 1,  26, 7,  2, 3,  4};
    const int* at = std::find(std::begin(order), std::end(order), category);
    return int(at - std::begin(order));
}
}  // namespace

bool HeroInventory::sort_backpack(bool by_rows) {
    std::vector<rules::GridItem> items = grid_.items();
    const auto category = [&](const rules::GridItem& g) { return sort_rank(items_.at(g.object_id).category); };
    const auto area = [](const rules::GridItem& g) { return int(g.size.width) * int(g.size.height); };
    std::stable_sort(items.begin(), items.end(), [&](const rules::GridItem& a, const rules::GridItem& b) {
        if (category(a) != category(b)) return category(a) < category(b);
        if (area(a) != area(b)) return area(a) > area(b);
        return a.object_id < b.object_id;
    });
    rules::InventoryGrid next(grid_.width(), grid_.height());
    for (const rules::GridItem& g : items) {
        bool placed = false;
        for (int i = 0; i < grid_.width() * grid_.height() && !placed; ++i) {
            const int x = by_rows ? i % grid_.width() : i / grid_.height();
            const int y = by_rows ? i / grid_.width() : i % grid_.height();
            placed = next.place(g.object_id, x, y, g.size);
        }
        if (!placed) return false;
    }
    grid_ = std::move(next);
    touch();
    return true;
}

uint32_t HeroInventory::add_item_at(InventoryItem it, int x, int y) {
    if (it.id == 0 || items_.count(it.id)) it.id = new_id();
    if (!grid_.place(it.id, x, y, it.size)) return 0;
    const uint32_t id = it.id;
    items_[id] = std::move(it);
    touch();
    return id;
}

uint32_t HeroInventory::add_equipped(InventoryItem it, int slot) {
    if (slot < 0 || slot >= rules::kEquipSlots || worn_[size_t(slot)] != 0 || hand_taken(slot)) return 0;
    if (it.id == 0 || items_.count(it.id)) it.id = new_id();
    const uint32_t id = it.id;
    worn_[size_t(slot)] = id;
    items_[id] = std::move(it);
    touch();
    return id;
}

bool HeroInventory::remove(uint32_t id, InventoryItem* out) {
    auto it = items_.find(id);
    if (it == items_.end()) return false;
    grid_.remove(id);
    const int s = slot_of(id);
    if (s >= 0) worn_[size_t(s)] = 0;
    if (held_ == id) held_ = 0;
    if (out) *out = std::move(it->second);
    items_.erase(it);
    touch();
    return true;
}

uint32_t HeroInventory::hold_item(InventoryItem it) {
    if (held_) return 0;
    if (it.id == 0 || items_.count(it.id)) it.id = new_id();
    held_ = it.id;
    items_[held_] = std::move(it);
    touch();
    return held_;
}

void HeroInventory::set_hands_aside(std::optional<InventoryItem> instead) {
    hands_back();
    const std::array<uint32_t, 2> taken{worn_[rules::kLeftHand], worn_[rules::kRightHand]};
    worn_[rules::kLeftHand] = worn_[rules::kRightHand] = 0;
    if (instead) add_equipped(std::move(*instead), rules::kRightHand);
    aside_ = taken;
    touch();
}

void HeroInventory::hands_back() {
    if (!aside_) return;
    for (const int slot : {int(rules::kLeftHand), int(rules::kRightHand)})
        if (worn_[size_t(slot)]) remove(worn_[size_t(slot)]);
    worn_[rules::kLeftHand] = (*aside_)[0];
    worn_[rules::kRightHand] = (*aside_)[1];
    aside_.reset();
    touch();
}

InventorySnapshot HeroInventory::snapshot() const {
    InventorySnapshot s;
    s.gold = gold_;
    s.next_id = next_id_;
    for (const rules::GridItem& g : grid_.items())
        if (const InventoryItem* it = item(g.object_id)) s.backpack.push_back({*it, g.x, g.y});
    for (int slot = 0; slot < rules::kEquipSlots; ++slot) {
        uint32_t id = worn_[size_t(slot)];
        if (aside_ && hand_taken(slot)) id = (*aside_)[slot == rules::kRightHand];
        if (const InventoryItem* it = item(id)) s.worn.push_back({slot, *it});
    }
    if (const InventoryItem* it = item(held_)) {
        s.has_held = true;
        s.held = *it;
    }
    return s;
}

bool HeroInventory::restore(const InventorySnapshot& s) {
    grid_ = rules::InventoryGrid(rules::InventoryGrid::kBackpackWidth, rules::InventoryGrid::kBackpackHeight);
    worn_ = {};
    aside_.reset();
    held_ = 0;
    items_.clear();
    gold_ = s.gold;
    next_id_ = s.next_id;
    bool ok = true;
    for (const InventorySnapshot::Placed& p : s.backpack)
        if (p.item.id == 0 || add_item_at(p.item, p.x, p.y) != p.item.id) ok = false;
    for (const InventorySnapshot::Worn& w : s.worn)
        if (w.item.id == 0 || add_equipped(w.item, w.slot) != w.item.id) ok = false;
    if (s.has_held) {
        if (s.held.id == 0 || items_.count(s.held.id))
            ok = false;
        else {
            items_[s.held.id] = s.held;
            held_ = s.held.id;
        }
    }
    next_id_ = s.next_id;
    touch();
    if (!ok) {
        grid_ = rules::InventoryGrid(rules::InventoryGrid::kBackpackWidth, rules::InventoryGrid::kBackpackHeight);
        worn_ = {};
        held_ = 0;
        items_.clear();
    }
    return ok;
}

InventoryResult HeroInventory::pick_up(uint32_t id) {
    if (held_) return InventoryResult::HandFull;
    if (!item(id)) return InventoryResult::NotFound;
    if (grid_.remove(id)) {
        held_ = id;
        touch();
        return InventoryResult::Ok;
    }
    const int s = slot_of(id);
    if (s < 0 || hand_taken(s)) return InventoryResult::NotFound;
    worn_[size_t(s)] = 0;
    held_ = id;
    touch();
    return InventoryResult::Ok;
}

std::vector<uint32_t> HeroInventory::covered(int x, int y, rules::ItemFootprint s, uint32_t ignore) const {
    std::vector<uint32_t> ids;
    if (x < 0 || y < 0 || x + s.width > grid_.width() || y + s.height > grid_.height()) return {kOutside};
    for (int dy = 0; dy < s.height; ++dy)
        for (int dx = 0; dx < s.width; ++dx) {
            const uint32_t c = grid_.at(x + dx, y + dy);
            if (c && c != ignore && std::find(ids.begin(), ids.end(), c) == ids.end()) ids.push_back(c);
        }
    return ids;
}

InventoryResult HeroInventory::test_drop(int x, int y, uint32_t* swap) const {
    if (swap) *swap = 0;
    const InventoryItem* h = held_item();
    if (!h) return InventoryResult::HandEmpty;
    const std::vector<uint32_t> c = covered(x, y, h->size, held_);
    if (c.empty()) return InventoryResult::Ok;
    if (c.size() == 1 && c[0] != kOutside) {
        if (swap) *swap = c[0];
        return InventoryResult::Ok;
    }
    return InventoryResult::Blocked;
}

InventoryResult HeroInventory::drop_at(int x, int y) {
    uint32_t swap = 0;
    const InventoryResult r = test_drop(x, y, &swap);
    if (r != InventoryResult::Ok) return r;
    const InventoryItem& h = items_[held_];
    // Nach der Prüfung passt der Gegenstand, sobald der getauschte heraus ist.
    if (swap) grid_.remove(swap);
    grid_.place(held_, x, y, h.size);
    held_ = swap;
    touch();
    return InventoryResult::Ok;
}

InventoryResult HeroInventory::stow_held() {
    if (!held_) return InventoryResult::HandEmpty;
    const InventoryItem& h = items_[held_];
    int x = 0, y = 0;
    if (!grid_.find_free(h.size, x, y)) return InventoryResult::NoRoom;
    grid_.place(held_, x, y, h.size);
    held_ = 0;
    touch();
    return InventoryResult::Ok;
}

InventoryResult HeroInventory::may_use(const InventoryItem& it, const rules::RequirementInput& who) {
    if (it.category == rules::cat::Weapon && !rules::class_may_wield(who.hero_class, it.weapon_kind, it.type))
        return InventoryResult::WrongClass;
    return from_requirement(rules::check_requirements(it.values, who));
}

bool HeroInventory::slot_takes(int slot, const InventoryItem& it) const {
    if (slot < 0 || slot >= rules::kEquipSlots || slot == rules::kHorse || hand_taken(slot)) return false;
    return rules::class_has_slot(hero_class_, slot) && rules::slot_accepts(slot, it.category, it.type, it.weapon_kind);
}

int HeroInventory::slot_for(const InventoryItem& it) const {
    int first = -1;
    for (int s = 0; s < rules::kEquipSlots; ++s) {
        if (!slot_takes(s, it)) continue;
        if (worn_[size_t(s)] == 0) return s;
        if (first < 0) first = s;
    }
    return first;
}

bool HeroInventory::equip_picked(const InventoryItem& it, const rules::RequirementInput& who,
                                 const std::function<bool(uint32_t type)>& stock) {
    if (may_use(it, who) != InventoryResult::Ok) return false;
    if (it.category == rules::cat::Weapon) {
        if (worn_[rules::kLeftHand] || worn_[rules::kRightHand]) return false;
        const int hand = slot_takes(rules::kRightHand, it) ? int(rules::kRightHand) : int(rules::kLeftHand);
        return slot_takes(hand, it) && add_equipped(it, hand) != 0;
    }
    for (int s = 0; s < rules::kEquipSlots; ++s) {
        if (s == rules::kLeftHand || s == rules::kRightHand || !slot_takes(s, it)) continue;
        if (const InventoryItem* old = item(worn_[size_t(s)])) {
            if (!stock(old->type)) continue;
            remove(old->id);
        }
        return add_equipped(it, s) != 0;
    }
    return false;
}

bool HeroInventory::clear_other_hand(int slot, const InventoryItem& it) {
    int other = -1;
    if (slot == rules::kRightHand && rules::two_handed(it.weapon_kind, it.type)) other = rules::kLeftHand;
    if (slot == rules::kLeftHand) {
        const InventoryItem* right = item(worn_[rules::kRightHand]);
        if (right && rules::two_handed(right->weapon_kind, right->type)) other = rules::kRightHand;
    }
    if (other < 0 || worn_[size_t(other)] == 0) return true;
    const uint32_t id = worn_[size_t(other)];
    const InventoryItem& o = items_[id];
    int x = 0, y = 0;
    if (!grid_.find_free(o.size, x, y)) return false;
    worn_[size_t(other)] = 0;
    grid_.place(id, x, y, o.size);
    return true;
}

InventoryResult HeroInventory::equip_held(int slot, const rules::RequirementInput& who) {
    const InventoryItem* h = held_item();
    if (!h) return InventoryResult::HandEmpty;
    const InventoryResult use = may_use(*h, who);
    if (use != InventoryResult::Ok) return use;
    if (!slot_takes(slot, *h)) return InventoryResult::WrongSlot;
    if (!clear_other_hand(slot, *h)) return InventoryResult::NoRoom;
    const uint32_t old = worn_[size_t(slot)];
    worn_[size_t(slot)] = held_;
    held_ = old;
    touch();
    return InventoryResult::Ok;
}

InventoryResult HeroInventory::equip_from_backpack(uint32_t id, const rules::RequirementInput& who) {
    const InventoryItem* it = item(id);
    const rules::GridItem* g = grid_.find(id);
    if (!it || !g) return InventoryResult::NotFound;
    const InventoryResult use = may_use(*it, who);
    if (use != InventoryResult::Ok) return use;
    const int slot = slot_for(*it);
    if (slot < 0) return InventoryResult::WrongSlot;
    const int cx = g->x, cy = g->y;
    const uint32_t old = worn_[size_t(slot)];
    grid_.remove(id);
    if (old) {
        // Der alte Gegenstand geht in die Zelle, die der neue frei machte (Ereignis 0x2C Art 3), sonst an die
        // erste freie Stelle; passt er nirgends, bleibt alles, wie es war.
        const rules::ItemFootprint os = items_[old].size;
        int x = cx, y = cy;
        if (!grid_.fits(x, y, os) && !grid_.find_free(os, x, y)) {
            grid_.place(id, cx, cy, it->size);
            return InventoryResult::NoRoom;
        }
        grid_.place(old, x, y, os);
    }
    worn_[size_t(slot)] = 0;
    if (!clear_other_hand(slot, *it)) {
        if (old) {
            grid_.remove(old);
            worn_[size_t(slot)] = old;
        }
        grid_.place(id, cx, cy, it->size);
        return InventoryResult::NoRoom;
    }
    worn_[size_t(slot)] = id;
    touch();
    return InventoryResult::Ok;
}

bool HeroInventory::read_book(uint32_t id) {
    const InventoryItem* book = item(id);
    if (!book || book->category != rules::cat::Book) return false;
    const uint32_t type = book->type;
    if (std::find(read_books_.begin(), read_books_.end(), type) == read_books_.end()) read_books_.push_back(type);
    return remove(id);
}

InventoryResult HeroInventory::unequip_to_backpack(int slot) {
    const uint32_t id = equipped(slot);
    if (!id || hand_taken(slot)) return InventoryResult::NotFound;
    const InventoryItem& it = items_[id];
    int x = 0, y = 0;
    if (!grid_.find_free(it.size, x, y)) return InventoryResult::NoRoom;
    worn_[size_t(slot)] = 0;
    grid_.place(id, x, y, it.size);
    touch();
    return InventoryResult::Ok;
}

}  // namespace sacred::game
