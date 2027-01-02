// Skriptbefehle: Pools, Regionen und Questauswahl (docs/module-script.md "Regionen"). Die Poolbefehle selbst führt der
// Interpreter (script/pools.cpp), ActivateQuest das Questbuch (interact). Ohne Wirkung, wie in der Fassung 2.28 auch:
// CheckForQuestPool (keine Vorlagen) und GetClientVars (keine dynamischen Quests).
#include <algorithm>
#include <cstdlib>

#include "game/combat.h"
#include "game/fill_packs.h"
#include "game/save_io.h"
#include "game/script_host.h"
#include "game/sector_store.h"
#include "game/terrain.h"

namespace sacred::game {
namespace {

using script::Operand;
using script::Record;

// Marken als Bits eines Flagworts, addiert (RegionChange, ReplaceSpawn 0x4A7B1D); 14 löscht die untere Hälfte.
uint32_t flag_word(const Record& r) {
    uint32_t word = 0;
    for (const Operand& o : r.operands) {
        if (o.kind != script::TagKind::Marker) continue;
        if (o.tag == 0x14)
            word &= 0xFFFF0000u;
        else
            word |= creature_mode_flags({o.tag}, nullptr);
    }
    return word;
}

// 69 ist eine Zeichenkette, die als Zahl gelesen wird.
int area_of(const Record& r, int def) {
    const Operand* a = r.find_last(0x69);
    return a ? std::atoi(a->s.c_str()) : def;
}

}  // namespace

bool GameScriptHost::ops_pools(const Record& r, const script::CallContext& ctx) {
    (void)ctx;
    switch (r.op) {
        case 35:
            return fill_region(r);
        case 37:    // SetRG
        case 38: {  // UnsetRG: dieselbe Funktion 0x48F330 ohne Eintragen
            std::vector<int32_t> v;
            for (const Operand& o : r.operands)
                if (o.tag == 0x0B) v.push_back(o.v[0]);
            const Operand* name = r.find_last(0x01);
            if (v.size() != 4 || !name || name->s.empty()) return false;
            const ScriptRect q{(std::min)(v[0], v[2]), (std::min)(v[1], v[3]), (std::max)(v[0], v[2]),
                               (std::max)(v[1], v[3]), name->s};
            const auto same = [&q](const ScriptRect& o) {
                return o.x0 == q.x0 && o.y0 == q.y0 && o.x1 == q.x1 && o.y1 == q.y1;
            };
            if (r.op == 37) {
                world_.rects.push_back(q);
                return true;
            }
            const auto at = std::remove_if(world_.rects.begin(), world_.rects.end(), same);
            const bool any = at != world_.rects.end();
            world_.rects.erase(at, world_.rects.end());
            return any;
        }
        case 96:
            return replace_spawn(r);
        case 116:
            return region_change(r);
        case 124: {  // RegionFrei (0x475C70): das letzte 0B, 0 bis 255, gilt als befriedet (Gebietstabelle +2 = 100)
            const Operand* n = r.find_last(0x0B);
            if (!n || n->v[0] < 0 || n->v[0] > 255) return false;
            world_.pacified.insert(n->v[0]);
            return true;
        }
        default:
            return false;
    }
}

void GameScriptHost::note_keep_type(const Record& r, uint32_t id) {
    const Operand* o = r.find_last(0x6B);
    if (o && o->v[0] > 0) world_.keep_type.insert(id);
}

bool GameScriptHost::replace_spawn(const Record& r) {
    // 0x4A79D0: genau zwei 02 ohne 19 sind ein Paar (alt, neu), sonst zählt nur ein Datensatz mit 19.
    SpawnReplacement e;
    e.area = area_of(r, -1);
    if (const Operand* s = r.find(0x04)) {
        e.sx = s->v[0];  // kommt in keinem Baum vor; Sektorraster angenommen
        e.sy = s->v[1];
    }
    for (const Operand& o : r.operands) {
        if (o.tag == 0x02 && e.from.size() < 4) e.from.push_back(o.v[0]);
        if (o.tag == 0x19 && e.to.size() < 4) e.to.push_back({o.v[0], o.v[1], o.v[2]});
    }
    if (e.to.empty()) {
        if (r.count(0x02) != 2) return false;
        e.to.push_back({e.from[1], -1, -1});
        e.from.resize(1);
    }
    e.flags = flag_word(r);
    e.side = r.find(0x08) ? 1 : 0;
    // Gleiche Einträge werden überschrieben und der neue trotzdem angehängt (auch doppelt, wie im Original).
    for (SpawnReplacement& old : world_.replacements)
        if (old.sx == e.sx && old.sy == e.sy && old.area == e.area && old.from == e.from) old = e;
    world_.replacements.push_back(std::move(e));
    return true;
}

void GameScriptHost::fill_replaced(const Record& r) {
    // Leser 0x47CF39: nur während eines Enter, die Einträge in ihrer Reihenfolge.
    if (origin_ != Origin::Enter || world_.replacements.empty()) {
        fill_sector(r);
        return;
    }
    int sx = sx_, sy = sy_;
    if (const Operand* s = r.find(0x34)) {
        sx = s->v[0];
        sy = s->v[1];
    }
    const SectorKey* key = terrain_.store().archive().find(sx, sy);
    Record run = r;
    const SpawnReplacement* last = nullptr;
    for (const SpawnReplacement& e : world_.replacements) {
        if (!(e.sx == sx && e.sy == sy) && !(key && e.area == int(key->area))) continue;
        for (Operand& line : run.operands) {
            if (line.tag != 0x19) continue;
            for (size_t i = 0; i < e.from.size() && i < e.to.size(); ++i) {
                if (line.v[0] != e.from[i]) continue;
                line.v[0] = e.to[i].type;
                if (e.to[i].weight >= 0) line.v[1] = e.to[i].weight;
                if (e.to[i].hostile >= 0) line.v[2] = e.to[i].hostile;
                last = &e;
                break;
            }
        }
    }
    if (!last) {
        fill_sector(r);
        return;
    }
    // Der Lauf bekommt Seite und Flagwort des letzten Eintrags, der eine Zeile geändert hat.
    run.operands.erase(std::remove_if(run.operands.begin(), run.operands.end(),
                                      [](const Operand& o) { return o.tag == 0x08 || o.tag == 0x0E; }),
                       run.operands.end());
    Operand side;
    side.tag = last->side ? 0x08 : 0x0E;
    run.operands.push_back(side);
    const size_t before = pop_.creatures().size();
    fill_sector(run);
    for (size_t i = before; i < pop_.creatures().size(); ++i) {
        Creature& c = pop_.creatures()[i];
        // Ein friedliches Tier mit einem Flagwort verliert die Tierbits (0x481048).
        c.flags = last->flags && !c.hostile ? last->flags : c.flags | last->flags;
        c.flags_set = c.flags != 0;
    }
}

bool GameScriptHost::fill_region(const Record& r) {
    // FillRegion teilt den Fall mit FillSector (0x47C610), das Gebiet ist hier das Rechteck von 0C bis 0D.
    // ponytail: ohne Rudel und Varianten; wer die braucht, zieht die Schleife mit fill_sector zusammen.
    const Operand* p = r.find(0x0C);
    const Operand* q = r.find(0x0D);
    const Operand* d = r.find(0x35);
    std::vector<const Operand*> lines;
    int32_t sum = 0;
    for (const Operand& o : r.operands)
        if (o.tag == 0x19) {
            lines.push_back(&o);
            sum += o.v[1];
        }
    if (!p || !q || p->named || q->named || !d || lines.empty()) return false;
    const int x0 = (std::min)(p->v[0], q->v[0]), x1 = (std::max)(p->v[0], q->v[0]);
    const int y0 = (std::min)(p->v[1], q->v[1]), y1 = (std::max)(p->v[1], q->v[1]);
    const int floor = (std::max)(0, p->v[2]);
    if (x0 < 0 || y0 < 0 || x1 - x0 > 640 || y1 - y0 > 640) return false;
    if (!may_fill(x0 >> 6, y0 >> 6)) return true;
    SpawnValues sv;
    const auto found = spawn_values_.find((y0 >> 6) * 100 + (x0 >> 6));
    if (found != spawn_values_.end()) sv = found->second;
    const int hero = combat_ ? combat_->hero_level() : 1;
    double density = fill_density(d->v[0], d->v[1], sv.set ? sv.density : 50, hero, sv.set ? sv.lowest : hero,
                                  sv.set ? sv.highest : hero, [this] { return random(); });
    const uint8_t cls = types_.get(lines[0]->v[0]).creature_class;
    density *= (cls == 3 || cls == 4 || cls == 6) ? 0.8 : 1.2;
    const int per = d->v[2] > 0 ? d->v[2] : 4096;
    const int count = (std::max)(1, int(double(x1 - x0 + 1) * double(y1 - y0 + 1) * density / double(per)));
    const int level = combat_ && sv.set && sv.highest > 0 ? combat_->roll_fill_level(sv.lowest, sv.highest) : 0;
    const int side = r.find(0x08) ? 1 : r.find(0x0E) ? 0 : -1;
    bool any = false;
    for (int i = 0; i < count; ++i) {
        const Operand* pick = lines[0];
        if (sum > 0) {
            const int32_t roll = random() % sum;
            int32_t acc = 0;
            for (const Operand* l : lines) {
                acc += l->v[1];
                if (acc >= roll) {
                    pick = l;
                    break;
                }
            }
        }
        int x = 0, y = 0, tries = 0;
        do {
            x = x0 + random() % (x1 - x0 + 1);
            y = y0 + random() % (y1 - y0 + 1);
        } while (!terrain_.walkable(x, y, floor) && ++tries < 50);
        if (tries >= 50) continue;
        Creature c;
        c.type = pick->v[0];
        c.origin = origin_ == Origin::Enter ? Origin::Fill : origin_;
        c.origin_sx = x >> 6;
        c.origin_sy = y >> 6;
        c.level = level;
        c.hostile = side >= 0 ? side == 1
                              : pick->v[2] > 0 || (pick->v[2] < 0 && side_hostile(types_.get(c.type).creature_class));
        c.flags = c.hostile ? 1u : fill_animal_flags(c.type);
        c.flags_set = c.flags != 0;
        c.x = c.home_x = cell_center_units(x);
        c.y = c.home_y = cell_center_units(y);
        c.floor = c.home_floor = floor;
        heading_to_grid(double(random() % 361), c.dir_x, c.dir_y);
        c.clip_phase = double(random() % 1000) / 100.0;
        c.equipment = fill_items(c.type, c.level);
        brain_.settle(pop_.add_creature(std::move(c)));
        ++stats_.fill_creatures;
        any = true;
    }
    return any;
}

bool GameScriptHost::region_change(const Record& r) {
    // 0x4ABB60, 0x4ABFE0: alles im Gebiet (Sektorbyte keyx +0x2C0) nimmt die Paare (02 alt, 02 neu) in ihrer
    // Reihenfolge; ein späteres Paar kann ein früheres weiterdrehen. Händler und 6B-Kreaturen bleiben.
    // Nicht geführt: die Typliste je Gebiet für spätere CreateNPC mit 6B 0; der einzige solche Datensatz (Help11,
    // Typ 700) steht in keinem Paar.
    std::vector<std::pair<int32_t, int32_t>> pairs;
    int32_t from = -1;
    bool have_from = false;
    for (const Operand& o : r.operands) {
        if (o.tag != 0x02) continue;
        if (have_from) pairs.emplace_back(from, o.v[0]);
        from = o.v[0];
        have_from = !have_from;
    }
    if (pairs.empty()) return false;
    const int area = area_of(r, 0);
    const uint32_t word = flag_word(r);
    const int side = r.find(0x08) ? 1 : r.find(0x0E) ? 0 : -1;
    const auto in_area = [this, area](int cx, int cy) {
        const SectorKey* k = terrain_.store().archive().find(cx >> 6, cy >> 6);
        return k && int(k->area) == area;
    };
    const auto turn = [&pairs](int32_t& type) {
        bool any = false;
        for (const auto& p : pairs)
            if (type == p.first && p.second) {
                type = p.second;
                any = true;
            }
        return any;
    };
    bool any = false;
    for (Creature& c : pop_.creatures()) {
        // Gefolge bleibt (eigene Festlegung).
        if (c.gone || c.follows() || (c.services & (kServiceSmith | kServiceTrader | kServiceMaster)) ||
            world_.keep_type.count(c.id) || !in_area(c.cell_x(), c.cell_y()))
            continue;
        if (!turn(c.type)) continue;
        for (int32_t& item : c.equipment) turn(item);
        if (word) {
            c.flags = word | (c.flags & 0x2000u);
            c.flags_set = true;
        }
        if (side >= 0) c.hostile = side == 1;
        any = true;
    }
    for (WorldObject& o : pop_.objects())
        if (!o.gone && in_area(o.cx, o.cy) && turn(o.type)) any = true;
    return any;
}

// ---------------------------------------------------------------------------------------------------------------
// Spielstand

void write_script_world(SaveWriter& w, const ScriptWorld& s, const std::vector<script::Interpreter::PoolEntry>& pools) {
    w.count(s.rects.size());
    for (const ScriptRect& q : s.rects) {
        w.i32(q.x0), w.i32(q.y0), w.i32(q.x1), w.i32(q.y1);
        w.str(q.name);
    }
    w.count(s.pacified.size());
    for (int32_t n : s.pacified) w.i32(n);
    w.count(s.replacements.size());
    for (const SpawnReplacement& e : s.replacements) {
        w.i32(e.sx), w.i32(e.sy), w.i32(e.area);
        w.count(e.from.size());
        for (int32_t t : e.from) w.i32(t);
        w.count(e.to.size());
        for (const SpawnReplacement::Line& l : e.to) w.i32(l.type), w.i32(l.weight), w.i32(l.hostile);
        w.u32(e.flags);
        w.i32(e.side);
    }
    w.count(s.keep_type.size());
    for (uint32_t id : s.keep_type) w.u32(id);
    w.count(pools.size());
    for (const script::Interpreter::PoolEntry& p : pools) {
        w.i32(p.kind);
        w.str(p.name);
        for (int32_t v : p.v) w.i32(v);
    }
    w.count(s.hero_qbits.size());  // Ende des Abschnitts, in älteren Ständen nicht da
    for (const int32_t b : s.hero_qbits) w.i32(b);
}

void read_script_world(SaveReader& r, ScriptWorld& s, std::vector<script::Interpreter::PoolEntry>& pools) {
    s.rects.resize(r.count(20));
    for (ScriptRect& q : s.rects) {
        q.x0 = r.i32(), q.y0 = r.i32(), q.x1 = r.i32(), q.y1 = r.i32();
        q.name = r.str();
    }
    for (size_t i = r.count(4); i > 0; --i) s.pacified.insert(r.i32());
    s.replacements.resize(r.count(28));
    for (SpawnReplacement& e : s.replacements) {
        e.sx = r.i32(), e.sy = r.i32(), e.area = r.i32();
        e.from.resize(r.count(4));
        for (int32_t& t : e.from) t = r.i32();
        e.to.resize(r.count(12));
        for (SpawnReplacement::Line& l : e.to) l.type = r.i32(), l.weight = r.i32(), l.hostile = r.i32();
        e.flags = r.u32();
        e.side = r.i32();
    }
    for (size_t i = r.count(4); i > 0; --i) s.keep_type.insert(r.u32());
    pools.resize(r.count(40));
    for (script::Interpreter::PoolEntry& p : pools) {
        p.kind = r.i32();
        p.name = r.str();
        for (int32_t& v : p.v) v = r.i32();
    }
    if (r.remaining() >= 4)
        for (size_t i = r.count(4); i > 0; --i) s.hero_qbits.insert(r.i32());
}

}  // namespace sacred::game
