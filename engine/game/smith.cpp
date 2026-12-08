#include "game/smith.h"

#include <algorithm>

#include "gamedata/gamedata.h"
#include "rules/balance.h"
#include "rules/item_rules.h"

namespace sacred::game {
namespace {

// Preis eines Satzes (+0x08); ohne ihn der Wert nach den Regeln.
uint32_t record_price(const HeroCharacter& hero, const InventoryItem& it) {
    if (it.values.price) return it.values.price;
    return rules::item_worth(rules::Balance(hero.data().balance), it.values, it.category);
}

// Stufe eines Teils, wie 0x5D3AB0 sie bei gelöschter Marke schätzt; Runen 1 (0x5D4897).
int part_level(const GameData& gd, const InventoryItem& it) {
    if (it.category == rules::cat::Rune) return 1;
    const WeaponModTemplate* t = rules::find_template_for_item(gd.wpmod, gd.weapons, it.type);
    return rules::estimate_item_level(it.values, t ? int(t->words[6]) : 0);
}

InventoryItem upgrade_item(const HeroCharacter& hero, uint32_t type) {
    InventoryItem it = make_inventory_item(hero.data(), type);
    it.values.type = type;
    return it;
}

void stow(HeroCharacter& hero, InventoryItem it, std::vector<InventoryItem>& leftover) {
    it.id = 0;
    if (!hero.inventory().add_item(it)) leftover.push_back(std::move(it));
}

// Ein Teil kommt vom Sockel an den Zeiger: ein Upgrade nur als Typ.
void to_cursor(HeroCharacter& hero, SmithBench& b, InventoryItem it, std::vector<InventoryItem>& leftover) {
    if (it.category == rules::cat::Upgrade) {
        b.upgrade = it.type;
        return;
    }
    it.id = 0;
    if (!hero.inventory().hold_item(it)) stow(hero, std::move(it), leftover);
}

void return_waiting(HeroCharacter& hero, SmithBench& b, std::vector<InventoryItem>& leftover) {
    for (auto& w : b.waiting) {
        if (w && w->category != rules::cat::Upgrade) stow(hero, std::move(*w), leftover);
        w.reset();
    }
}

}  // namespace

int SmithBench::sockets() const {
    return work ? std::min(rules::socket_count(work->values), rules::kSmithSockets) : 0;
}

int SmithBench::filled() const {
    return work ? std::min(int(work->socketed.size()), sockets()) : 0;
}

bool SmithBench::anything_waits() const {
    return std::any_of(waiting.begin(), waiting.end(), [](const auto& w) { return w.has_value(); });
}

int smithing_skill(const HeroCharacter& hero) {
    for (const rules::SkillSlot& s : hero.block().skills)
        if (s.id == rules::kSkillSmithing) return s.level;
    return 0;
}

bool smith_allows(const HeroCharacter& hero, const SmithBench& b) {
    if (!b.dwarf) return true;
    const int skill = smithing_skill(hero);
    if (b.work && !rules::dwarf_allows(b.work->values.level, hero.level(), skill)) return false;
    for (const auto& w : b.waiting)
        // Ein Upgrade besteht die Prüfung (vermutet: sein Satz trägt Stufe 0).
        if (w && w->category != rules::cat::Upgrade && !rules::dwarf_allows(w->values.level, hero.level(), skill))
            return false;
    return true;
}

uint32_t smith_price(const HeroCharacter& hero, const SmithBench& b) {
    if (!b.work) return 0;
    uint64_t sum = 0;
    for (int i = b.filled(); i < rules::kSmithSockets; ++i) {
        const auto& w = b.waiting[size_t(i)];
        if (w) sum += w->category == rules::cat::Rune ? 2000u : record_price(hero, *w);
    }
    const float f = b.dwarf ? rules::dwarf_price_factor(smithing_skill(hero)) : 1.0f;
    return rules::smith_price(record_price(hero, *b.work), sum, rules::socket_count(b.work->values), f);
}

bool smith_can_work(const HeroCharacter& hero, const SmithBench& b) {
    return b.work && b.sockets() > 0 && b.anything_waits() && smith_allows(hero, b) &&
           hero.inventory().gold() >= smith_price(hero, b);
}

bool smith_work(HeroCharacter& hero, SmithBench& b) {
    if (!smith_can_work(hero, b) || !hero.inventory().spend_gold(smith_price(hero, b))) return false;
    const GameData& gd = hero.data();
    InventoryItem& item = *b.work;
    for (auto& w : b.waiting) {
        if (!w) continue;
        ItemValues part = w->values;
        part.type = w->type;
        part.price = record_price(hero, *w);
        rules::fill_socket(item.values, item.socketed, part, b.tier, part_level(gd, *w));
        w.reset();
    }
    item.values.price = rules::item_worth(rules::Balance(gd.balance), item.values, item.category);
    return true;
}

SmithPress smith_press_grid(HeroCharacter& hero, SmithBench& b, int cell_x, int cell_y) {
    SmithPress out;
    if (b.upgrade) return out;  // das Raster nimmt kein Upgrade
    HeroInventory& inv = hero.inventory();
    const InventoryItem* held = inv.held_item();
    if (!held) {
        if (!b.work) return out;
        return_waiting(hero, b, out.leftover);
        InventoryItem it = std::move(*b.work);
        b.work.reset();
        to_cursor(hero, b, std::move(it), out.leftover);
        out.done = true;
        return out;
    }
    if (!rules::smith_takes(held->category, held->values) || held->size.width > kBenchWidth ||
        held->size.height > kBenchHeight)
        return out;
    InventoryItem in;
    inv.remove(held->id, &in);
    return_waiting(hero, b, out.leftover);
    b.work_x = std::clamp(cell_x - (in.size.width - 1) / 2, 0, kBenchWidth - in.size.width);
    b.work_y = std::clamp(cell_y - (in.size.height - 1) / 2, 0, kBenchHeight - in.size.height);
    std::optional<InventoryItem> old = std::move(b.work);
    b.work = std::move(in);
    if (old) to_cursor(hero, b, std::move(*old), out.leftover);
    out.done = true;
    return out;
}

SmithPress smith_press_socket(HeroCharacter& hero, SmithBench& b, int i) {
    SmithPress out;
    if (!b.work || i < 0 || i >= b.sockets()) return out;
    HeroInventory& inv = hero.inventory();
    const InventoryItem* held = inv.held_item();
    if (i < b.filled()) {
        // Gefüllt (0x6A27B0): nur mit leerem Zeiger, kostenlos, alle Sockel werden leer.
        if (held || b.upgrade) return out;
        InventoryItem part =
            make_inventory_item(hero.data(), b.work->socketed[size_t(i)].type, &b.work->socketed[size_t(i)]);
        part.values = rules::empty_sockets(b.work->values, b.work->socketed, size_t(i));
        // Wartende Teile gehen hier in den Rucksack; das Original verliert sie (docs/abweichungen.md).
        return_waiting(hero, b, out.leftover);
        if (part.category != rules::cat::Upgrade) to_cursor(hero, b, std::move(part), out.leftover);
        out.done = true;
        return out;
    }
    std::optional<InventoryItem>& slot = b.waiting[size_t(i)];
    std::optional<InventoryItem> in;
    if (b.upgrade) {
        in = upgrade_item(hero, b.upgrade);
        b.upgrade = 0;
    } else if (held) {
        if (!rules::socketable(held->type, held->category)) return out;
        in.emplace();
        inv.remove(held->id, &*in);
    } else if (!slot) {
        return out;
    }
    std::optional<InventoryItem> old = std::move(slot);
    slot = std::move(in);
    if (old) to_cursor(hero, b, std::move(*old), out.leftover);
    out.done = true;
    return out;
}

bool smith_press_button(const HeroCharacter& hero, SmithBench& b, int button) {
    if (button < 0 || button >= rules::kUpgradeButtons || hero.inventory().held()) return false;
    b.upgrade = rules::upgrade_type(button, b.tier, b.dwarf);
    return true;
}

std::vector<InventoryItem> smith_put_back(HeroCharacter& hero, SmithBench& b) {
    std::vector<InventoryItem> leftover;
    if (b.work) stow(hero, std::move(*b.work), leftover);
    b.work.reset();
    return_waiting(hero, b, leftover);
    b.upgrade = 0;
    return leftover;
}

}  // namespace sacred::game
