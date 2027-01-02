// Zauber des Kampfmagiers (#3708): Phasen 1, Wasserform 4, Feuerspirale 11, Bannkreis 16, Fegefeuer 23,
// Fleischstein 25, Meteoritenhagel 26, Wirbelwind 29, Eissplitter 34 und Frostring 35; the leaps of 33 and the
// disarming of 28. Quelle OpenSacred docs/re/arts.md "The Mage's other spells" (Exe 0x522742 bis 0x52555A, dort
// gelesen), Töne nach docs/re/sound.md "Spells and arts". Wirkungen einfach: Ringe, Punkte, Flächen und Geschosse der
// Kunst (game/arts.h).
#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/arts_classes.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/hero_inventory.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "model/outfit.h"
#include "rules/item_rules.h"
#include "rules/loot.h"

namespace sacred::game {
namespace {

constexpr double kPi = 3.14159265358979323846;
// Bildfläche der Modelle auf dem Boden: 1,516 Welteinheiten je Einheit quer über den Schirm, 1,356 hinauf (0x5AA330).
constexpr double kAcross = 1.516, kUp = 1.356;

double unit01(Combat& c) {
    return double(c.random().next() % 1000) / 1000.0;
}

}  // namespace

bool mage_motion(int id, int /*weapon_class*/, ArtMotion& m) {
    switch (id) {
        case 1:
            m.cast_sound = 2023;  // MAGE_TELEPORT
            break;
        case 4:
            m.cast_sound = 2012;  // MAGE_SUPERFLUID
            break;
        case 11:
            m.cast_sound = 2018;  // MAGE_FIRECIRCLE_CAST
            break;
        case 16:
            m.act_sound = 2029;  // SPELL_BANNKREIS
            break;
        case 23:
            m.cast_sound = 2005;  // MAGE_HELLFIRE_CAST
            break;
        case 25:
            m.cast_sound = 2014;  // VERSTEINERUNG
            break;
        case 26:
            m.cast_sound = 2007;  // METEORSCHLAG
            break;
        case 29:
            m.cast_sound = 2015;
            break;
        case 34:
            m.act_sound = 2026;  // MAGE_ICEBULLETS
            break;
        case 35:
            m.act_sound = 2052;  // SPELL_FROSTRING
            break;
        default:
            return false;
    }
    m.style = ArtStyle::Spell;
    return true;
}

ArtOrder HeroArts::may_make_mage(uint16_t id, const Creature* t) const {
    if (id != 25) return ArtOrder::Started;
    // Fleischstein: nichts Großes, und nur Ziele bis 0,4 l + 5 L (der Test des Wurfs, wie bei der Bekehrung).
    const CreatureRecord* rec = t ? s_.data().creatures.find(uint32_t(t->type)) : nullptr;
    const HeroArt* e = find_art(hero(), id);
    const CreatureFight* f = t ? c_.ensure(t->id) : nullptr;
    if (!rec || !f || !e || (rec->flags & CreatureRecord::kBig)) return ArtOrder::Refused;
    const double need = f->level * (f->block.boss ? 1.3 : 1.0);
    return need > 0.4 * c_.hero_level() + 5.0 * level_of(*e) ? ArtOrder::Refused : ArtOrder::Started;
}

bool HeroArts::cast_mage() {
    const Hero& h = s_.game().hero();
    const int id = action_.id, L = action_.level;
    const rules::SpellRecord* s = rules::known_spell(id);
    ArtMotion known;
    if (!s || !mage_motion(id, 0, known)) return false;
    float damage[4];
    spell_damage(id, L, damage);
    const double seconds = rules::spell_value(*s, 0, L);
    const double tx = action_.px, ty = action_.py;
    auto flame = [&](double x, double y, double radius, uint32_t color, int mode) -> Area& {
        Area a;
        a.key = uint16_t(id);
        a.x = x;
        a.y = y;
        a.floor = h.floor;
        a.radius = radius;
        a.until = now_ + seconds;
        a.next = now_;
        a.mode = mode;
        a.color = color;
        std::copy(std::begin(damage), std::end(damage), std::begin(a.damage));
        areas_.push_back(a);
        return areas_.back();
    };
    switch (id) {
        case 1: {  // Phasen: Schritte zu 10 zum Punkt, der letzte begehbare ist das Ziel, nach 3,35 / 1,2 s dort
            // Steps of the exe (0x52292D to 0x522A92): water and other cells of nibble 2 are crossed, only a wall ends
            // the way (0x636A60); a cell to stand on is remembered as the landing place (0x636DB0).
            const int reach = (std::min)(200, 80 + 10 * L);
            const double dx = tx - h.x, dy = ty - h.y;
            const double len = std::hypot(dx, dy);
            if (len < 1.0) return true;
            const double sx = std::trunc(10.0 * dx / len), sy = std::trunc(10.0 * dy / len);
            double lx = h.x, ly = h.y;
            for (int i = 0; i < reach && 10.0 * i < len; ++i) {
                const double nx = h.x + sx * i, ny = h.y + sy * i;
                const int cx = unit_to_cell(nx), cy = unit_to_cell(ny);
                if (s_.terrain().walkable(cx, cy, h.floor)) {
                    lx = nx;
                    ly = ny;
                } else if (!s_.terrain().spell_passes(cx, cy, h.floor)) {
                    break;
                }
            }
            Later l;
            l.at = now_ + 3.347 / 1.2;
            l.kind = 1;
            l.x = lx;
            l.y = ly;
            l.floor = h.floor;
            later_.push_back(l);
            burst(h.x, h.y, h.floor, 0xffb0a0ffu, 60, 1.5);
            burst(lx, ly, h.floor, 0xffb0a0ffu, 60, 1.5);
            return true;
        }
        case 4: {  // Wasserform: 1,6 s nach der Tat ⌊v0⌋ s, dann 2 s Übergang unsichtbar
            Effect e;
            e.key = 4;
            e.level = L;
            e.from = now_ + 1.6 / 1.2;
            e.until = e.from + std::floor(seconds) + 2.0;
            e.flags = kEffectUnseen;
            add_effect(e);
            burst(h.x, h.y, h.floor, 0xff60b0ffu, 60, 1.0);
            return true;
        }
        case 11:  // Feuerspirale: fünf Flammen auf einer Bahn um den Ort der Tat
            for (int i = 0; i < 5; ++i) {
                Area& a = flame(h.x, h.y, 50.0, 0xffff8030u, 3);
                a.index = i;
                a.born = now_;
                a.cx = h.x;
                a.cy = h.y;
            }
            return true;
        case 16: {  // Bannkreis: acht Runen um den Helden, die Zone hält 5 Zellen um seine Zelle
            Zone z;
            z.x = h.x;
            z.y = h.y;
            z.floor = h.floor;
            z.radius = 5.0 * kCellUnits;
            z.until = now_ + seconds;
            z.level = L;
            z.kind = 2;
            zones_.push_back(z);
            for (int k = 0; k < 8; ++k)
                burst(h.x + 200.0 * std::cos(k * kPi / 4), h.y + 200.0 * std::sin(k * kPi / 4), h.floor, 0xffd0d0d0u,
                      30, 1.5);
            return true;
        }
        case 23:  // Fegefeuer: wandert 40 je Sekunde zum nächsten Gegner im Umkreis um 316, sonst zum Helden
            flame(tx, ty, 50.0, 0xffff5020u, 2).speed = 40.0;
            return true;
        case 25: {  // Fleischstein: das Ziel steht 14 + L Sekunden still
            if (!action_.target || !alive(action_.target)) return true;
            const Creature* t = c_.creature(action_.target);
            held_[t->id].hold_until = now_ + std::floor(seconds);
            burst(t->x, t->y, t->floor, 0xff909090u, 60, 1.0);
            return true;
        }
        case 26: {  // Meteoritenhagel: ⌊min(16, v0 / v1)⌋ Einschläge um den Punkt
            const double v0 = s->value_base[0] + double(s->value_step[0]) * L;
            const double v1 = s->value_base[1] + double(s->value_step[1]) * L;
            const int n = std::clamp(int(std::floor(v1 > 0 ? v0 / v1 : 1.0)), 1, 16);
            for (int i = 0; i < n; ++i) {
                const double mx = tx + 120.0 - unit01(c_) * 240.0, my = ty + 120.0 - unit01(c_) * 240.0;
                // wartet bis 0,8 s, fällt aus 500 mit 800 je Sekunde
                const double land = now_ + unit01(c_) * 0.8 + 500.0 / 800.0;
                Area& a = flame(mx, my, 65.0, 0xffff6020u, 0);
                a.next = land;
                a.until = land + 0.03;
                a.cry = unit01(c_) < 0.5 ? 2025 : 2024;  // MAGE_METEOREINSCHLAG, als er zu fallen beginnt (0x7866C0)
                a.cry_at = land - 500.0 / 800.0;
            }
            return true;
        }
        case 29: {  // Wirbelwind: ⌊v0⌋ Geschosse im Fächer, 200 je Sekunde, 2 s, treffen je Sekunde und stoßen zurück
            const int n = std::clamp(int(std::floor(seconds)), 1, 20);
            const double base = std::atan2(ty - h.y, tx - h.x);
            for (int i = 0; i < n; ++i) {
                const double th = base - 0.05 * n + 0.1 * (i + 1);
                shoot_bolt(h.x + std::cos(th) * 100.0, h.y + std::sin(th) * 100.0, 200.0, 2.0, damage, true,
                           0xffb0c8a0u, 0);
                Bolt& b = bolts_.back();
                b.rehit = 1.0;
                b.knock = rules::spell_value(*s, 1, L);
                b.level = L;
            }
            return true;
        }
        case 34: {  // Eissplitter: ⌊min(21, v0 / v1)⌋ im Fächer um 15 / d, 150 je Sekunde, 3 s
            const double v0 = s->value_base[0] + double(s->value_step[0]) * L;
            const double v1 = s->value_base[1] + double(s->value_step[1]) * L;
            const int n = std::clamp(int(std::floor(v1 > 0 ? v0 / v1 : 1.0)), 1, 20);
            const double d = std::clamp(std::hypot(tx - h.x, ty - h.y), 50.0, 300.0);
            const double base = std::atan2(ty - h.y, tx - h.x);
            for (int i = 0; i < n; ++i) {
                const double th = base + (15.0 / d) * (i + 1 - n / 2.0);
                shoot_bolt(h.x + std::cos(th) * 100.0, h.y + std::sin(th) * 100.0, 150.0, 3.0, damage, true,
                           0xffa0e0ffu, 0);
                Bolt& b = bolts_.back();
                b.rehit = 1.0;
                b.radius = 40.0;
            }
            return true;
        }
        case 35: {   // Frostring: acht Eisberge in 170 um den Helden, nur wo man stehen kann, 25 s
            Zone z;  // foes in the cells about the caster's run slower (0x59F960)
            z.x = h.x;
            z.y = h.y;
            z.floor = h.floor;
            z.until = now_ + seconds;
            z.level = L;
            z.kind = 3;
            zones_.push_back(z);
            for (int k = 0; k < 8; ++k) {
                const double a = kPi - 0.5 + k * kPi / 4.0;
                const double x = std::floor(h.x + 170.0 * std::sin(a)), y = std::floor(h.y + 170.0 * std::cos(a));
                if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), h.floor)) continue;
                flame(x, y, 60.0, 0xff9fd8ffu, 0);
            }
            return true;
        }
        default:
            return false;
    }
}

// Bewegte Flächen, Zonen und verzögerte Taten.
void HeroArts::tick_mage(double dt) {
    const Hero& h = s_.game().hero();
    for (Area& a : areas_) {
        if (a.mode == 3) {  // Feuerspirale: v steigt mit 150 je Sekunde bis 175, der Winkel mit 3,054 je Sekunde
            const double t = now_ - a.born;
            const double v = (std::min)(175.0, std::floor(150.0 * t));
            const double ang = std::fmod(3.054 * t, 2.0 * kPi);
            const double r = v / 175.0 * (80.0 + 40.0 * std::cos(ang));
            const double th = ang + a.index * 2.0 * kPi / 5.0;
            const double fx = -r * std::sin(th), fy = r * std::cos(th);
            a.x = a.cx + kAcross * 0.70711 * fx + kUp * 0.70711 * fy;
            a.y = a.cy - kAcross * 0.70711 * fx + kUp * 0.70711 * fy;
        } else if (a.mode == 2) {  // Fegefeuer
            double gx = h.x, gy = h.y;
            const std::vector<uint32_t> near = foes_within(a.x, a.y, 316.0, FoeReach::Center);
            if (!near.empty()) {
                const Creature* t = c_.creature(near.front());
                gx = t->x;
                gy = t->y;
            }
            const double d = std::hypot(gx - a.x, gy - a.y);
            if (d > 1.0) {
                const double step = (std::min)(d, a.speed * dt);
                const double nx = a.x + (gx - a.x) / d * step, ny = a.y + (gy - a.y) / d * step;
                if (!s_.terrain().walkable(unit_to_cell(nx), unit_to_cell(ny), a.floor))
                    a.until = now_;  // endet an einer Zelle, die es nicht passieren kann
                else {
                    a.x = nx;
                    a.y = ny;
                }
            }
        }
    }
    for (const Zone& z : zones_) {
        if (z.kind != 3 || now_ >= z.until) continue;
        // 0x59F960: closer than 5 cells on both axes, effect 15 for a second with M / 15 L, doubled for a boss and for
        // creature class 10, between 0.3 and 0.8.
        const int cx = unit_to_cell(z.x), cy = unit_to_cell(z.y);
        for (const uint32_t id : foes_within(z.x, z.y, 10.0 * kCellUnits, FoeReach::Center)) {
            const CreatureFight* f = c_.ensure(id);
            const Creature* cr = c_.creature(id);
            if (!f || !cr || std::abs(cr->cell_x() - cx) >= 5 || std::abs(cr->cell_y() - cy) >= 5) continue;
            const CreatureRecord* rec = s_.data().creatures.find(uint32_t(cr->type));
            float factor = float(f->level) / float(15 * z.level);
            if (f->block.boss) factor *= 2.0f;
            if (rec && rec->creature_class == 10) factor *= 2.0f;
            Held& held = held_[id];
            held.slow_until = now_ + 1.0;
            held.slow = std::clamp(factor, 0.3f, 0.8f);
        }
    }
    for (Zone& z : zones_) {
        if (z.kind != 2 || now_ >= z.until) continue;
        for (const uint32_t id : foes_within(z.x, z.y, z.radius, FoeReach::Center)) {
            CreatureFight* f = c_.ensure(id);
            Creature* cr = c_.creature(id);
            if (!f || !cr || f->block.boss || f->level > 5 * z.level + 3) continue;
            Held& held = held_[id];
            if (held.slide > 0) continue;  // läuft schon hinaus
            const double d = (std::max)(1.0, std::hypot(cr->x - z.x, cr->y - z.y));
            held.dx = (cr->x - z.x) / d;
            held.dy = (cr->y - z.y) / d;
            held.slide = 700.0;
            held.hold_until = now_ + 1.0;
        }
    }
    zones_.erase(std::remove_if(zones_.begin(), zones_.end(), [&](const Zone& z) { return now_ >= z.until; }),
                 zones_.end());
    for (size_t i = 0; i < later_.size();) {
        const Later l = later_[i];  // a leap appends the next one
        if (now_ < l.at || (l.kind != 1 && l.kind != 6)) {
            ++i;
            continue;
        }
        later_.erase(later_.begin() + ptrdiff_t(i));
        if (c_.hero_dead()) continue;
        if (l.kind == 1) {
            s_.game().move_hero(l.x, l.y);
            burst(l.x, l.y, l.floor, 0xffb0a0ffu, 60, 1.0);
            continue;
        }
        // 0x5B46CA: the nearest hostile creature within a squared 100,000 of the last one, itself left out.
        for (const uint32_t id : foes_within(l.x, l.y, 316.0, FoeReach::Center))
            if (id != l.goal) {
                chain_strike(id, l);
                break;
            }
    }
}

// The bolt runs in segments of 30, at most 19 of them, and needs every one of their starts passable.
bool HeroArts::chain_reaches(double x, double y, const Creature& t, int floor) {
    const double d = std::hypot(t.x - x, t.y - y);
    const int n = int(std::ceil(d / 30.0));
    if (n > 19) return false;
    for (int i = 0; i < n; ++i) {
        const double px = x + (t.x - x) / d * 30.0 * i, py = y + (t.y - y) / d * 30.0 * i;
        const int cx = unit_to_cell(px), cy = unit_to_cell(py);
        if (!s_.terrain().walkable(cx, cy, floor) && !s_.terrain().spell_passes(cx, cy, floor)) return false;
    }
    for (int i = 1; i <= n; ++i) {
        const double k = double(i) / n;
        burst(x + (t.x - x) * k, y + (t.y - y) * k, floor, 0xffbfd8ffu, 8, 0.2);
    }
    return true;
}

// One strike of the chain lightning; 0.2 s later it leaps on.
void HeroArts::chain_strike(uint32_t id, const Later& leap) {
    const Creature* t = c_.creature(id);
    if (!t || !alive(id) || !chain_reaches(leap.x, leap.y, *t, t->floor)) return;
    Later next = leap;
    next.at = now_ + 0.2;
    next.x = t->x;
    next.y = t->y;
    next.floor = t->floor;
    next.goal = id;
    next.type = leap.type - 1;
    float damage[4];
    spell_damage(33, leap.arg, damage);
    burst(t->x, t->y, t->floor, 0xffbfd8ffu, 45, 0.35);
    fx_art_ = 33;
    sure_strike(id, damage);
    fx_art_ = 0;
    if (next.type > 0) later_.push_back(next);
}

// 0x4E9900, rolled by the gust at each of its strikes (0x5ACFEF): sure at level 0 or above the creature's level M by
// more than 3, else 1 in 3 (M - L + 6) + 1. A follower keeps its things. The weapon of the right hand, else of the
// left, else the armour, else the helmet lands beside it; A and physical resistance fall to a fifth, D to a third.
void HeroArts::disarm_roll(uint32_t id, int level) {
    const CreatureFight* before = c_.ensure(id);
    Creature* cr = c_.creature(id);
    if (!before || !cr || cr->follows() || cr->remote || !alive(id)) return;
    const int own = before->level;
    if (level != 0 && level <= own + 3 && c_.random().next() % (3 * (own - level + 6) + 1) != 0) return;
    const GameData& g = s_.data();
    const OutfitSlots hands = creature_hands(g.items, g.weapons, cr->equipment);
    uint32_t type = hands[rules::kRightHand] ? hands[rules::kRightHand] : hands[rules::kLeftHand];
    for (const int category : {rules::cat::Armour, rules::cat::Helmet})
        for (const int32_t t : cr->equipment)
            if (!type && t > 0 && size_t(t) < g.items.size() && g.items[size_t(t)].category() == category)
                type = uint32_t(t);
    const auto held = std::find(cr->equipment.begin(), cr->equipment.end(), int32_t(type));
    if (!type || held == cr->equipment.end()) return;
    cr->equipment.erase(held);

    ThrownWeapon w;
    w.item = make_inventory_item(g, type);
    const rules::DifficultyRules dr = rules::difficulty_rules(c_.balance(), c_.difficulty_);
    const int bronze = rules::bronze_level(own, dr.off_level_proz, dr.base_off_level);
    const rules::MadeItem made = rules::make_item(c_.loot_, c_.random(), type, bronze, c_.difficulty_, 0);
    w.item.values = made.values;
    w.item.name_key = made.name_key;
    // ponytail: the item lies where its throw would end (about a second at up to 100 a second), without the flight.
    w.x = cr->x + double(c_.random().next() % 201 - 100);
    w.y = cr->y + double(c_.random().next() % 201 - 100);
    w.floor = cr->floor;
    if (!s_.terrain().walkable(unit_to_cell(w.x), unit_to_cell(w.y), w.floor)) w.x = cr->x, w.y = cr->y;
    WorldObject o;
    o.type = int32_t(type);
    o.origin = Origin::Script;
    o.has_point = true;
    o.floor = w.floor;
    o.heading = double(s_.types().get(o.type).angle);
    o.lying = true;
    o.cx = unit_to_cell(w.x);
    o.cy = unit_to_cell(w.y);
    o.x = cell_center_units(o.cx);
    o.y = cell_center_units(o.cy);
    w.object = s_.population().add_object(o).id;
    thrown_.push_back(std::move(w));

    c_.refresh_block(id);  // the values anew of what it holds now
    CreatureFight* f = c_.ensure(id);
    f->block.attack *= 0.2f;
    f->block.defense /= 3.0f;
    f->block.resistance[rules::kPhysical] *= 0.2f;
}

}  // namespace sacred::game
