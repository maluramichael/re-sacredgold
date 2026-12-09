// Mehrspieler: geteilte Beute (coop/net_world.h, docs/module-net.md "Beute"). Der Host legt die Beute auf den Boden und
// entscheidet, wer einen Gegenstand bekommt; beim Spieler liegen Abbilder dieser Gegenstände, ein Klick darauf ist ein
// Anspruch beim Host.
#include <algorithm>
#include <cmath>

#include "interact/interaction.h"

namespace sacred::interact {

void Interaction::remove_ground(uint32_t object_id) {
    const auto it = ground_index_.find(object_id);
    if (it == ground_index_.end()) return;
    if (game::WorldObject* o = object(object_id)) o->gone = true;
    ground_.erase(ground_.begin() + std::ptrdiff_t(it->second));
    ground_index_.clear();
    for (size_t i = 0; i < ground_.size(); ++i) ground_index_[ground_[i].object] = i;
}

bool Interaction::add_remote_item(uint32_t remote, const LootItem& item, double x, double y, int floor) {
    for (const GroundItem& g : ground_)
        if (g.remote == remote) return false;
    add_ground_item(item, x, y, floor, Vec3{});
    ground_.back().remote = remote;
    --stats_.items_dropped;  // gezählt wird, was diese Engine selbst fallen lässt
    return true;
}

bool Interaction::remove_remote_item(uint32_t remote) {
    for (const GroundItem& g : ground_)
        if (g.remote == remote) {
            remove_ground(g.object);
            claims_.erase(remote);
            return true;
        }
    return false;
}

void Interaction::remove_all_remote_items() {
    for (size_t i = ground_.size(); i-- > 0;)
        if (ground_[i].remote) remove_ground(ground_[i].object);
    claims_.clear();
}

void Interaction::detach_remote_items() {
    for (GroundItem& g : ground_) g.remote = 0;
    claims_.clear();
}

void Interaction::finish_claim(uint32_t remote, bool granted, const LootItem& item) {
    claims_.erase(remote);
    // Gewährt wird auch, wenn der Gegenstand inzwischen nicht mehr bei diesem Spieler liegt.
    remove_remote_item(remote);
    if (!granted) return;
    int64_t gold = item.gold;
    if (gold <= 0 && is_gold_type(item.type)) gold = int64_t(item.values.price);
    if (gold > 0) {
        sink_->take_gold(gold);
    } else if (!sink_->take_item(item)) {  // kein Platz: der Gegenstand fällt zu den Füßen des Spielers
        const game::Hero& h = s_.game().hero();
        add_ground_item(item, h.x, h.y, h.floor, Vec3{});
        return;
    }
    ++stats_.picked;
}

bool Interaction::hand_over_item(uint32_t object_id, double px, double py, int floor, double reach, LootItem* out) {
    const auto it = ground_index_.find(object_id);
    if (it == ground_index_.end()) return false;
    const GroundItem& g = ground_[it->second];
    if (g.scripted || g.quest || g.remote) return false;  // Skript- und Questgegenstände bleiben beim Host
    if (g.floor != floor || std::hypot(g.x - px, g.y - py) > reach) return false;
    *out = g.item;
    remove_ground(object_id);
    ++stats_.picked;
    return true;
}

}  // namespace sacred::interact
