// Künste des Dunkelelfen (#3708): Natter 1042, Panther 1043, Seelenfänger 1044, Pfeil- und Zauberschutz 1045 und
// 1046, Testosteron 1047, Adrenalin 1048 und die Fallen 1049 bis 1053. Quelle OpenSacred docs/re/arts.md "The Dark
// Elf's" (Exe 0x506770, dort gelesen). Wirkungen einfach: Ringe, Funken, Flächen; die Wurfbahn der Kugel und das
// Vergehen der Leichen (Seelen) sind genähert.
#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/arts_classes.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"

namespace sacred::game {

bool dark_elf_motion(int id, int /*weapon_class*/, ArtMotion& m) {
    switch (id) {
        case 1042:  // Natter (0x509DEE)
            m.slot = 148;
            break;
        case 1043:  // Panther (0x509E7B): Tempo nach der Weite
            m.slot = 182;
            m.start_sound = 2081;  // SPELL_TURBOBOOST
            break;
        case 1044:  // Seelenfänger (0x50A09F)
        case 1047:
        case 1048:
            m.slot = 180;
            break;
        case 1045:  // Pfeilschutz (0x509E28)
            m.slot = 146;
            break;
        case 1046:  // Zauberschutz (0x509E62)
            m.slot = 147;
            break;
        case 1049:  // Fallen: der erste Platz 109, 84, 79, den das Modell hat (0x50A0FC)
        case 1050:
        case 1051:
        case 1052:
        case 1053:
            m.slot = 109;
            break;
        default:
            return false;
    }
    m.style = ArtStyle::Special;
    m.rate = 1.0f;
    m.attack_speed = false;
    return true;
}

ArtOrder HeroArts::may_make_dark_elf(uint16_t id, const Creature* /*t*/) const {
    // Gesperrt, solange die eigene Wirkung hält (0x51D840, Tabelle 0x51E0A0).
    if (id >= 1044 && id <= 1048 && effect_left(id) > 0) return ArtOrder::Locked;
    return ArtOrder::Started;
}

float HeroArts::special_rate(float factor) const {
    if (action_.id == 1043) {
        // Panther: Tempo 5 unter 10, sonst 6 - 0,0101 r bis 500, darüber 1 (0x509FF5).
        const Hero& h = s_.game().hero();
        const double r = std::hypot(action_.px - h.x, action_.py - h.y);
        return float(r < 10 ? 5.0 : r <= 500 ? 6.0 - 0.0101 * r : 1.0);
    }
    return factor;
}

int HeroArts::special_slot(int slot) const {
    if (action_.id < 1049 || action_.id > 1053) return slot;
    const int32_t type = int32_t(s_.hero_setup().hero_class);
    for (const int candidate : {109, 84, 79})
        if (c_.model_has_motion(type, candidate)) return candidate;
    return slot;
}

bool HeroArts::kick_roll(uint32_t id, double chance_level) {
    const CreatureFight* f = c_.ensure(id);
    const Creature* cr = c_.creature(id);
    if (!f || !cr || !alive(id)) return false;
    double chance = 100.0 * 5.0 * chance_level / (std::max)(1, f->level);
    if (f->block.boss) chance *= 0.769;
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(cr->type));
    if (rec && (rec->flags & CreatureRecord::kBig)) chance *= 0.833;
    return double(c_.random().next() % 100) < chance;
}

bool HeroArts::run_dark_elf(double u, bool end) {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id);
    if (!w) return false;
    const int L = a.level;
    switch (a.id) {
        case 1042:  // Natter: bei 0,8 der Bewegung das Ziel und jede Kreatur im Umkreis 148 + 2 L um es, je mit Wurf
            if (!a.acted && u >= 0.8) {
                a.acted = true;
                const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
                const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
                const double seconds = w->b_base + w->b_step * L;
                std::vector<uint32_t> ids = foes_within(tx, ty, w->factor_base + w->factor_step * L, FoeReach::Center);
                if (t && std::find(ids.begin(), ids.end(), a.target) == ids.end()) ids.push_back(a.target);
                for (const uint32_t id : ids) {
                    if (!kick_roll(id, L)) continue;
                    held_[id].hold_until = (std::max)(held_[id].hold_until, now_ + seconds);
                    const Creature* cr = c_.creature(id);
                    burst(cr->x, cr->y, cr->floor, 0xff8050c0u, 40, seconds);
                }
                start_regen();
            }
            return true;
        case 1043:  // Panther: bei 0,3 der Bewegung ein Sprung zum Punkt, höchstens 400 + 50 L weit, halbe Bewegung
            if (!a.acted && u > 0.3) {
                a.acted = true;
                const double reach = std::floor(w->factor_base + w->factor_step * L);
                double dx = a.px - h.x, dy = a.py - h.y;
                const double d = std::hypot(dx, dy);
                if (d > reach) {
                    dx *= reach / d;
                    dy *= reach / d;
                }
                // Der letzte begehbare Punkt auf dem Weg (der Flug endet an einer Zelle, die er nicht passiert).
                const double span = std::hypot(dx, dy);
                double lx = h.x, ly = h.y;
                for (double s = 10.0; span > 1.0 && s <= span + 5.0; s += 10.0) {
                    const double k = (std::min)(1.0, s / span);
                    if (!s_.terrain().walkable(unit_to_cell(h.x + dx * k), unit_to_cell(h.y + dy * k), h.floor)) break;
                    lx = h.x + dx * k;
                    ly = h.y + dy * k;
                }
                a.from_x = h.x;
                a.from_y = h.y;
                a.to_x = lx;
                a.to_y = ly;
                a.aux[3] = 0.5;
                a.fly = 0;
                start_regen();
            }
            return true;
        case 1044:  // Seelenfänger: gleich beim ersten Lauf, 39 + L Sekunden, höchstens 90
            if (!a.acted) {
                a.acted = true;
                start_regen();
                Effect e;
                e.key = 1044;
                e.level = L;
                e.from = now_;
                e.until = now_ + (std::min)(90, 39 + L);
                add_effect(e);
                burst(h.x, h.y, h.floor, 0xff6040a0u, 70, 1.0);
            }
            return true;
        case 1045:  // Pfeilschutz und Zauberschutz: 44 + L Sekunden, Schutz 1 + 0,05 L (bei 0,8 der Bewegung)
        case 1046:
            if (!a.acted && u >= 0.8) {
                a.acted = true;
                Effect e;
                e.key = a.id;
                e.level = L;
                e.from = now_;
                e.until = now_ + w->factor_base + w->factor_step * L;
                if (a.id == 1045) e.deflect = L;  // Pfeile ablenken wie das Lichtschild (Wirkung 0x19)
                add_effect(e);                    // 1046: die Zauber ablenken die Kreaturen noch nicht (nur die Frist)
                start_regen();
                burst(h.x, h.y, h.floor, 0xff8050c0u, 60, 0.8);
            }
            return true;
        case 1047:  // Testosteron: A + 0,3 + 0,2 L (Gift fehlt); Adrenalin: D + 0,3 + 0,2 L und Regeneration
        case 1048:
            if (!a.acted && u > (a.id == 1048 ? 0.8 : 0.7)) {
                a.acted = true;
                Effect e;
                e.key = a.id;
                e.level = L;
                e.from = now_;
                e.until = now_ + w->c_base + w->c_step * L;
                const float v = w->factor_base + w->factor_step * float(L);
                if (a.id == 1047) {
                    e.attack = v;  // die Wirkung 6 (Gift) hat hier keinen Ort
                } else {
                    e.defense = v;
                    e.health_regen = 1.0f + w->b_base + w->b_step * float(L);  // Wirkung 12, als Faktor vermutet
                }
                add_effect(e);
                start_regen();
                burst(h.x, h.y, h.floor, 0xffffc040u, 60, 0.8);
            }
            return true;
        case 1049:  // die Fallen: bei 0,3 fliegt die Kugel in 2/3 s zum Punkt und legt dort die Falle
        case 1050:
        case 1051:
        case 1052:
        case 1053:
            if (!a.acted && u > 0.3) {
                a.acted = true;
                start_regen();
                Later l;
                l.at = now_ + 2.0 / 3.0;
                l.kind = 3;
                l.x = a.px;
                l.y = a.py;
                l.floor = h.floor;
                l.arg = L;
                l.key = a.id;
                later_.push_back(l);
                burst(h.x, h.y, h.floor, 0xff8050c0u, 30, 0.5);
            }
            return true;
        default:
            (void)end;
            return false;
    }
}

// Die Falle liegt am Punkt (0x5B2600): Faktor F = 1 + (WK-Kurve der Fertigkeit 2) / 100 + a2 / BalanceGeschick, die
// Fertigkeit 26 der Fallen fehlt hier (Annahme).
void HeroArts::land_trap(int id, int L, double x, double y, int floor) {
    float wk = 0;
    for (const rules::SkillSlot& sk : hero().block().skills)
        if (sk.id == 2 && sk.level > 0) wk = rules::skill_curve(c_.balance().curve(rules::bal::WK), sk.level);
    const double F = 1.0 + wk / 100.0 + hero().block().attributes[rules::kDexterity] / 200.0;
    auto make = [&](double phys, double fire, double magic, double poison) {
        const double base[4] = {phys, fire, magic, poison};
        Area a;
        a.key = uint16_t(id);
        a.x = x;
        a.y = y;
        a.floor = floor;
        a.next = now_;
        a.born = now_;
        for (int k = 0; k < 4; ++k)
            a.damage[k] = float((std::min)(65534.0, std::floor(base[k] * hero().block().spell_factor[size_t(k)] * F)));
        return a;
    };
    Area a;
    switch (id) {
        case 1049:  // Bombe: einmal 6 + 9 L physisch und 12 + 18 L Feuer, Umkreis 80
            a = make(6 + 9 * L, 12 + 18 * L, 0, 0);
            a.radius = 80;
            a.once = true;
            a.until = now_ + 0.2;
            a.color = 0xffff6020u;
            break;
        case 1050:  // Pentagramm: 2 s unscharf, dann Stufe bis 2 sofort tot, sonst 12 + 18 L Feuer und Gift
            a = make(0, 12 + 18 * L, 0, 12 + 18 * L);
            a.radius = 50;
            a.once = true;
            a.sudden = 2;
            a.next = now_ + 2.0;
            a.until = now_ + (std::min)(24 + L, 50);
            a.color = 0xffc02020u;
            break;
        case 1051:  // Verwirrung: jede Sekunde Wirkung 13 oder 14 auf Ziele im Umkreis 160
            a = make(0, 0, 0, 0);
            a.radius = 160;
            a.mode = 4;
            a.index = L;
            a.speed = now_;
            a.next = 1e18;
            a.until = now_ + (std::min)(19 + L, 50);
            a.color = 0xffd070ffu;
            break;
        case 1052:  // Giftboden: 4 + 5 L physisch und Gift je Sekunde, Umkreis 80
            a = make(4 + 5 * L, 0, 0, 4 + 5 * L);
            a.radius = 80;
            a.until = now_ + (std::min)(24 + L, 50);
            a.color = 0xff60c040u;
            break;
        default:  // 1053 Nebel: Zone 5 Zellen, Gegner bis Stufe 5 L + 3 stehen jede Sekunde still
            a = make(0, 0, 0, 0);
            a.radius = 5.0 * kCellUnits;
            a.mode = 5;
            a.index = L;
            a.next = 1e18;
            a.until = now_ + (std::min)(19 + L, 60);
            a.color = 0xff909090u;
            break;
    }
    areas_.push_back(a);
    burst(x, y, floor, a.color, a.radius, 0.6);
    if (id == 1049) sound(2056, x, y, floor);
}

// Seelen, Verwirrung und Nebel; die Landung der Fallen.
void HeroArts::tick_dark_elf() {
    const Hero& h = s_.game().hero();
    for (auto it = later_.begin(); it != later_.end();) {
        if (now_ < it->at || (it->kind != 2 && it->kind != 3)) {
            ++it;
            continue;
        }
        if (it->kind == 2 && !c_.hero_dead()) {
            c_.set_hero_health((std::min)(c_.hero_max_health(), hero().health() + 10 + 30 * it->arg));
            burst(h.x, h.y, h.floor, 0xff80ff80u, 50, 0.8);
        } else if (it->kind == 3) {
            land_trap(it->key, it->arg, it->x, it->y, it->floor);
        }
        it = later_.erase(it);
    }
    // Seelenfänger: jede Kreatur, die im Umkreis 550 stirbt, schickt nach 2 s eine Seele, die 10 + 30 L heilt.
    int soul_level = 0;
    for (const Effect& e : effects_)
        if (e.key == 1044 && now_ < e.until) soul_level = e.level;
    if (soul_level == 0) {
        souls_seen_.clear();
    } else if (!c_.hero_dead()) {
        for (const Creature& cr : s_.population().creatures()) {
            if (cr.gone || cr.floor != h.floor || std::hypot(cr.x - h.x, cr.y - h.y) > 550.0) continue;
            if (std::find(souls_seen_.begin(), souls_seen_.end(), cr.id) != souls_seen_.end()) continue;
            const CreatureFight* f = c_.fight(cr.id);
            if (!f || (f->phase != CreatureFight::Phase::Dying && f->phase != CreatureFight::Phase::Dead)) continue;
            souls_seen_.push_back(cr.id);
            Later l;
            l.at = now_ + 2.0;
            l.kind = 2;
            l.arg = soul_level;
            later_.push_back(l);
        }
    }
    for (Area& a : areas_) {
        if (a.mode != 4 && a.mode != 5) continue;
        if (a.mode == 4 && now_ < a.speed) continue;
        if (a.mode == 4) a.speed = now_ + 1.0;
        for (const uint32_t id : foes_within(a.x, a.y, a.radius, FoeReach::Body)) {
            CreatureFight* f = c_.ensure(id);
            Creature* cr = c_.creature(id);
            if (!f || !cr || f->block.boss || f->block.champion) continue;
            Held& held = held_[id];
            if (a.mode == 5) {
                if (f->level <= 5 * a.index + 3) held.calm_until = (std::max)(held.calm_until, now_ + 1.0);
            } else if (now_ >= held.calm_until && now_ >= held.convert_until) {
                // Zufall: Wirkung 14 (Bekehrung, bei geradem Wurf) oder 13 (Irritation), 3 min(1, 5 L / M) Sekunden.
                const double seconds = 3.0 * (std::min)(1.0, 5.0 * a.index / (std::max)(1, f->level));
                if (c_.random().next() % 2 == 0) {
                    held.convert_until = now_ + seconds;
                    if (f->phase == CreatureFight::Phase::Engaged || f->phase == CreatureFight::Phase::Strike)
                        c_.stand_down(*cr, *f);
                } else {
                    held.calm_until = now_ + seconds;
                }
            }
        }
    }
}

}  // namespace sacred::game
