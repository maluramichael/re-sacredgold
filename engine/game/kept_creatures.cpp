#include "game/kept_creatures.h"

#include <cmath>
#include <iterator>
#include <stdexcept>
#include <utility>

#include "game/combat.h"
#include "game/save_io.h"

namespace sacred::game {
namespace {

// Creature.pak class whose creatures the original lets go instead of keeping them (0x426A80).
constexpr uint8_t kClassNotKept = 5;
constexpr int kSectors = 100 * 100;
constexpr size_t kSectorMin = 4 + 1 + 4 + 4;
constexpr size_t kCreatureMin = 4 * 4 + 1 + 4 + 1 + 4 + 1 + 4 + 5 * 8 + 4 + 1 + 4;

// The fields of the original's record. The rest starts as in a new creature: awake to nothing, at home where it stands.
Creature record_of(const Creature& c) {
    Creature r;
    r.type = c.type;
    r.equipment = c.equipment;
    r.level = c.level;
    r.origin = Origin::Fill;
    r.hostile = c.hostile && !c.foe_by_item;
    r.flags = c.flags;
    r.flags_set = c.flags_set;
    r.services = c.services;
    r.group = c.group;
    r.spell = c.spell;
    r.x = r.home_x = c.x;
    r.y = r.home_y = c.y;
    r.floor = r.home_floor = c.floor;
    r.dir_x = c.dir_x;
    r.dir_y = c.dir_y;
    r.clip_phase = c.clip_phase;
    return r;
}

double finite(SaveReader& r) {
    const double v = r.f64();
    if (!std::isfinite(v)) throw std::runtime_error("Savegame: a kept creature has no valid place");
    return v;
}

void write_creature(SaveWriter& w, const KeptCreature& k) {
    const Creature& c = k.body;
    w.i32(c.type);
    w.count(c.equipment.size());
    for (const int32_t e : c.equipment) w.i32(e);
    w.i32(c.level);
    w.boolean(c.hostile);
    w.u32(c.flags);
    w.boolean(c.flags_set);
    w.u32(c.services);
    w.i32(c.group);
    w.u8(c.spell);
    w.f64(c.x);
    w.f64(c.y);
    w.i32(c.floor);
    w.f64(c.dir_x);
    w.f64(c.dir_y);
    w.f64(c.clip_phase);
    w.i32(k.fight_level);
    w.boolean(k.champion);
    w.i32(k.health);
}

KeptCreature read_creature(SaveReader& r) {
    KeptCreature k;
    Creature& c = k.body;
    c.origin = Origin::Fill;
    c.type = r.i32();
    c.equipment.resize(r.count(4));
    for (int32_t& e : c.equipment) e = r.i32();
    c.level = r.i32();
    c.hostile = r.boolean();
    c.flags = r.u32();
    c.flags_set = r.boolean();
    c.services = r.u32();
    c.group = r.i32();
    c.spell = r.u8();
    c.x = c.home_x = finite(r);
    c.y = c.home_y = finite(r);
    c.floor = c.home_floor = r.i32();
    c.dir_x = finite(r);
    c.dir_y = finite(r);
    c.clip_phase = finite(r);
    k.fight_level = r.i32();
    k.champion = r.boolean();
    k.health = r.i32();
    return k;
}

}  // namespace

void KeptCreatures::leave(SectorInArea from, const Population& pop, ActorTypes& types, const Combat& combat) {
    if (network_) return;
    for (const Creature& c : pop.creatures()) {
        if (c.origin != Origin::Fill || c.gone || c.dead || c.follows()) continue;
        if (c.sector_y() * 100 + c.sector_x() != from.sector || types.get(c.type).creature_class == kClassNotKept)
            continue;
        KeptCreature k;
        k.body = record_of(c);
        if (const CreatureFight* f = combat.fight(c.id)) {
            if (f->health <= 1) continue;  // 0x495848
            k.fight_level = f->level;
            k.champion = f->block.champion;
            k.health = f->health;
        }
        // Not emptied first: he may leave again before the sector was loaded and its creatures were put back.
        Sector& s = state_.sectors[from.sector];
        s.held = true;
        s.area = from.area;
        s.creatures.push_back(std::move(k));
    }
}

void KeptCreatures::come_back(int sector, Population& pop, Combat& combat) {
    const auto at = state_.sectors.find(sector);
    if (at == state_.sectors.end() || network_) return;
    const std::vector<KeptCreature> creatures = std::exchange(at->second.creatures, {});
    for (const KeptCreature& k : creatures) {
        Creature c = k.body;
        c.origin_sx = sector % 100;
        c.origin_sy = sector / 100;
        const uint32_t id = pop.add_creature(std::move(c)).id;
        if (k.fight_level > 0) combat.reinstate(id, k.fight_level, k.champion, heals_ ? 0 : k.health);
    }
}

bool KeptCreatures::begin_fill(SectorInArea at) {
    if (network_) return true;
    const bool same_area = state_.last_area == at.area;
    const auto kept = state_.sectors.find(at.sector);
    if (kept != state_.sectors.end()) {
        if (kept->second.held && same_area) return false;
        kept->second.creatures.clear();
    }
    if (same_area) return true;
    for (auto it = state_.sectors.begin(); it != state_.sectors.end();)
        it = it->second.area != at.area ? state_.sectors.erase(it) : std::next(it);
    state_.last_area = at.area;
    return true;
}

void KeptCreatures::write(SaveWriter& w, const State& s) {
    w.i32(s.last_area);
    w.count(s.sectors.size());
    for (const auto& [sector, kept] : s.sectors) {
        w.i32(sector);
        w.boolean(kept.held);
        w.i32(kept.area);
        w.count(kept.creatures.size());
        for (const KeptCreature& k : kept.creatures) write_creature(w, k);
    }
}

KeptCreatures::State KeptCreatures::read(SaveReader& r) {
    State s;
    s.last_area = r.i32();
    for (size_t n = r.count(kSectorMin); n > 0; --n) {
        const int sector = r.i32();
        if (sector < 0 || sector >= kSectors) throw std::runtime_error("Savegame: kept creatures of no sector");
        Sector& kept = s.sectors[sector];
        kept.held = r.boolean();
        kept.area = r.i32();
        kept.creatures.resize(r.count(kCreatureMin));
        for (KeptCreature& k : kept.creatures) k = read_creature(r);
    }
    return s;
}

}  // namespace sacred::game
