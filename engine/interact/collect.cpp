#include "interact/interaction.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <utility>

#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "rules/item_rules.h"

namespace sacred::interact {
namespace {

// 0x4EC330: sockets can qualify an item even below the quality threshold.
bool selected(const LootItem& item, int level) {
    const uint32_t type = item.type;
    if (item.category == rules::cat::Rune || type == 3999 || type == 5058 || (type >= 5137 && type <= 5141))
        return true;
    if (item.category == rules::cat::Potion) return false;
    const int quality = int((item.values.flags >> 16) & 15);
    const auto& sockets = item.values.sockets;
    if (level < 10) return quality >= 7 || sockets[0];
    const bool pair = sockets[0] && sockets[1];
    if (level < 25) return quality >= 10 || pair;
    const int best = std::max(sockets[0], sockets[1]);
    if (level < 35) return quality >= 12 || (pair && best >= 2);
    return quality >= 13 || (pair && best >= 3 && sockets[2]);
}

bool counted_item(const game::GameScriptHost& host, uint32_t type) {
    for (const auto& entry : host.item_scripts().on_collect) {
        if (entry.type == int32_t(type)) return true;
        const auto* drop = host.drop_of(entry.type);
        if (drop && drop->item == int32_t(type)) return true;
    }
    return false;
}

bool bypass_filter(const GameData& data, uint32_t type) {
    if (type >= data.items.size()) return false;
    const auto& row = data.items[type];
    return (row.flags_word() & 0x1000000u) && (row.raw[0x61] || row.raw[0x62] || row.book_text());
}

bool fits(const game::GameSession& s, const LootItem& item) {
    const auto size = rules::item_footprint(item.type, item.category, s.data().weapons.find(item.type));
    int x = 0, y = 0;
    return s.character().inventory().backpack().find_free(size, x, y);
}

// Sound event (8,3) at 0x559092, CANTCARRYMORE01..11 per class at 0x680FE2.
uint32_t full_backpack_line(game::GameSession& s) {
    constexpr uint32_t kFirst[] = {0, 18156, 17037, 17787, 16637, 17407, 18545, 18545, 21256, 20905};
    const auto cls = s.hero_setup().hero_class;
    if (!cls || cls >= std::size(kFirst)) return 0;
    return kFirst[cls] + uint32_t(s.host().random()) % 11;
}

bool accepts(const game::GameSession& s, const GroundItem& g, int filter, bool& full) {
    const auto& item = g.item;
    if (g.quest || is_gold_type(item.type) || counted_item(s.host(), item.type)) return true;
    if (filter && !bypass_filter(s.data(), item.type) && (filter == 2 || !selected(item, s.character().level())))
        return false;
    if (fits(s, item)) return true;
    full = true;
    return false;
}

}  // namespace

// 0x4EC560 scans square rings around the current cell again after each pickup.
void Interaction::collect(int filter) {
    if (blocks_world() || !s_.has_character() || s_.host().cinema()) return;
    if (s_.has_combat() && s_.combat().hero_dead()) return;
    const auto& hero = s_.game().hero();
    const game::WorldObject* next = nullptr;
    int ring = 20;
    bool full = false;
    for (const auto& o : s_.population().objects()) {
        if (!o.lying || o.gone || o.lift > 0 || o.floor != hero.floor) continue;
        const int distance = std::max(std::abs(o.cx - hero.cell_x()), std::abs(o.cy - hero.cell_y()));
        if (distance >= ring) continue;
        const GroundItem* g = ground_item(o.id);
        if (!g || (g->remote && claims_.count(g->remote))) continue;
        if (!accepts(s_, *g, filter, full)) continue;
        next = &o;
        ring = distance;
    }
    if (!next) {
        if (full) collect_voice_ = full_backpack_line(s_);
        return;
    }
    const double x = next->has_point ? next->px : next->x, y = next->has_point ? next->py : next->y;
    const uint32_t id = next->id;
    if (hero_distance(x, y) > kPickRange && !walk_near(x, y, next->floor)) return;
    collect_filter_ = filter;
    action_ = ActionKind::Collect;
    target_ = id;
}

uint32_t Interaction::take_collect_voice() {
    return std::exchange(collect_voice_, 0u);
}

}  // namespace sacred::interact
