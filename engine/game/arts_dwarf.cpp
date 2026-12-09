// Künste des Zwergs (#3708): Gier 55, Tellerminen 56, Eingraben 57, Abschlag 1082, Wucht 1083, Kriegsrausch 1084, die
// Kanonenkünste 1085 bis 1087 und Kriegsschrei 1089. Quelle OpenSacred docs/re/arts.md "The Dwarf's" und "The Dwarf's
// spells" (Exe 0x514790, 0x528A87 bis 0x5287A4, dort gelesen). Schüsse und Würfe sind genähert: Wirkungen als Flächen,
// Rückstöße und Brände je Sekunde.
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
#include "rules/character.h"

namespace sacred::game {
namespace {

constexpr int kCannonSlot = 14;

// Faktor g der Geschütze (0x4D21C0): 1 + a2 / BalanceGeschick + Kurve der Fertigkeit 2 / 100.
double gun_factor(const rules::CombatBlock& b, const rules::Balance& bal) {
    float wk = 0;
    for (const rules::SkillSlot& sk : b.skills)
        if (sk.id == 2 && sk.level > 0) wk = rules::skill_curve(bal.curve(rules::bal::WK), sk.level);
    return 1.0 + b.attributes[rules::kDexterity] / 200.0 + wk / 100.0;
}

// Abstand des Punkts (px, py) von der Strecke (ax, ay) bis (bx, by).
double segment_distance(double px, double py, double ax, double ay, double bx, double by) {
    const double dx = bx - ax, dy = by - ay;
    const double l2 = dx * dx + dy * dy;
    const double t = l2 > 0 ? std::clamp(((px - ax) * dx + (py - ay) * dy) / l2, 0.0, 1.0) : 0.0;
    return std::hypot(px - (ax + dx * t), py - (ay + dy * t));
}

}  // namespace

bool dwarf_motion(int id, int /*weapon_class*/, ArtMotion& m) {
    switch (id) {
        case 55:
            m.act_sound = 2106;  // DWARF_GIER
            m.style = ArtStyle::Spell;
            return true;
        case 56:
            m.style = ArtStyle::Spell;
            return true;
        case 57:
            m.act_sound = 2112;  // DWARF_EINGRABEN
            m.style = ArtStyle::Spell;
            return true;
        case 1082:  // Abschlag (0x514790)
            m.slot = 157;
            break;
        case 1083:  // Wucht
            m.slot = 201;
            break;
        case 1084:  // Kriegsrausch
            m.slot = 144;
            m.start_sound = 2107;  // DWARF_WUCHT
            break;
        case 1085:  // Flammenwerfer, Mörser, Kanone: Tempo des Wirkens 1,2
            m.slot = 147;
            m.rate = 1.2f;
            break;
        case 1086:
            m.slot = 145;
            m.rate = 1.2f;
            break;
        case 1087:
            m.slot = 146;
            m.rate = 1.2f;
            break;
        case 1089:  // Kriegsschrei
            m.slot = 154;
            break;
        default:
            return false;
    }
    m.style = ArtStyle::Special;
    m.attack_speed = false;
    return true;
}

ArtOrder HeroArts::may_make_dwarf(uint16_t id, const Creature* /*t*/) const {
    const int wc = c_.hero_.weapon_class;
    switch (id) {
        case 1083:
        case 1084:  // nur mit einer Zweihandwaffe (Marke 4, 0x51D840)
            return wc == 2 || wc == 3 ? ArtOrder::Started : ArtOrder::Refused;
        case 1085:
        case 1086:
        case 1087: {  // nur mit einer Kanone im Platz 14 (Kategorie 33)
            const InventoryItem* gun = hero().inventory().item(hero().inventory().equipped(kCannonSlot));
            return gun ? ArtOrder::Started : ArtOrder::Refused;
        }
        case 1089:
            return effect_left(id) > 0 ? ArtOrder::Locked : ArtOrder::Started;
        default:
            return ArtOrder::Started;
    }
}

float HeroArts::berserk_factor() const {
    for (const Effect& e : effects_) {
        if (e.key != 1082 || now_ >= e.until || c_.hero_dead()) continue;
        const double p = 27.0 + 3.0 * e.level;  // die Zahl der Wirkung 47 (0x56E165)
        const double health = c_.hero_health(), most = (std::max)(1, c_.hero_max_health());
        return float(1.0 + p / 100.0 * (1.0 - health / most));
    }
    return 1.0f;
}

// Ruf des Todes (62): Wert der Wirkung 46, den die Tode und die Zeit verändern (tick_daemon).
float HeroArts::death_call_factor() const {
    for (const Effect& e : effects_)
        if (e.key == 62 && now_ < e.until) return float(e.kvalue);
    return 1.0f;
}

void HeroArts::add_dot(uint32_t id, double seconds, const float (&damage)[4]) {
    dots_.erase(std::remove_if(dots_.begin(), dots_.end(), [&](const Dot& d) { return d.id == id; }), dots_.end());
    Dot d;
    d.id = id;
    d.until = now_ + seconds;
    d.next = now_;
    std::copy(std::begin(damage), std::end(damage), std::begin(d.damage));
    dots_.push_back(d);
}

bool HeroArts::run_dwarf(double u, bool end) {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id);
    if (!w) return false;
    const int L = a.level;
    const double g = gun_factor(hero().block(), c_.balance());
    // Schaden eines Geschützes: ⌊⌊(Basis + Schritt L) m⌋ g⌋ je Art (0x4D21C0).
    auto gun_damage = [&](int kind, double base, double step) {
        return float(std::floor(std::floor((base + step * L) * hero().block().spell_factor[size_t(kind)]) * g));
    };
    switch (a.id) {
        case 1082:  // Abschlag: bei 0,1 der Bewegung der Wutanfall 39 + L Sekunden
            if (!a.acted && u >= 0.1) {
                a.acted = true;
                Effect e;
                e.key = 1082;
                e.level = L;
                e.from = now_;
                e.until = now_ + w->factor_base + w->factor_step * L;
                add_effect(e);
                start_regen();
                burst(h.x, h.y, h.floor, 0xffd04020u, 60, 0.8);
            }
            return true;
        case 1083:  // Wucht: das Ziel fliegt weg und steht max(2, 2 L + 3 - M) Sekunden
            if (!a.acted && u >= a.points[0]) {
                a.acted = true;
                CreatureFight* f = a.target && alive(a.target) ? c_.ensure(a.target) : nullptr;
                Creature* t = f ? c_.creature(a.target) : nullptr;
                if (t) {
                    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(t->type));
                    const int M = (std::max)(1, f->level);
                    const bool big = rec && (rec->flags & CreatureRecord::kBig);
                    // 35 s mit s = 400 min(1, L / M), große Typen 120: etwa 750 Einheiten bei voller Kraft.
                    const double s = (big ? 120.0 : 400.0) * (big ? 1.0 : (std::min)(1.0, double(L) / M));
                    const double d = (std::max)(1.0, std::hypot(t->x - h.x, t->y - h.y));
                    Held& held = held_[a.target];
                    held.dx = (t->x - h.x) / d;
                    held.dy = (t->y - h.y) / d;
                    held.slide = s * 1.875;
                    held.hold_until = now_ + (std::max)(2.0, 2.0 * L + 3.0 - M);
                    strike(a.target, rules::weapon_art_damage_factor(*w, L));
                    burst(t->x, t->y, t->floor, 0xffffffd0u, 50, 0.6);
                }
                start_regen();
            }
            return true;
        case 1084:  // Kriegsrausch: das Ziel mit 1,35 + 0,15 L, Gegner im Umkreis 161 um das Ziel mit 0,6 davon
            if (!a.acted && u >= a.points[0]) {
                a.acted = true;
                const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
                const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
                const float factor = rules::weapon_art_damage_factor(*w, L);
                if (t) strike(a.target, factor);
                for (const uint32_t id : foes_within(tx, ty, std::sqrt(26000.0), FoeReach::Center))
                    if (id != a.target) strike(id, factor * float(w->b_step));
                burst(tx, ty, h.floor, 0xffd04020u, 160, 0.5);
                start_regen();
            }
            return true;
        case 1085:  // Flammenwerfer: bei 0,35 der Bewegung brennt, was nahe der Linie von 300 vor ihm steht
            if (!a.acted && u >= 0.35) {
                a.acted = true;
                start_regen();
                const double fx = a.face_x, fy = a.face_y, fl = (std::max)(1e-6, std::hypot(fx, fy));
                const double ex = h.x + fx / fl * 300.0, ey = h.y + fy / fl * 300.0;
                float damage[4] = {0, gun_damage(rules::kFire, w->b_base, w->b_step), 0, 0};
                const double seconds = (std::max)(2.0, 2.0 + L);  // 3 s auf Stufe 1 (die Formel ist nicht gelesen)
                for (const uint32_t id : foes_within(h.x, h.y, 360.0, FoeReach::Body)) {
                    const Creature* cr = c_.creature(id);
                    if (segment_distance(cr->x, cr->y, h.x, h.y, ex, ey) <= 50.0 + s_.types().get(cr->type).hit_size)
                        add_dot(id, seconds, damage);
                }
                burst(ex, ey, h.floor, 0xffff6020u, 80, 0.8);
            }
            return true;
        case 1086:  // Mörser: die Granate schlägt 0,775 s nach dem Wurf mit P und F im Umkreis 150 ein
            if (!a.acted && u >= a.points[0]) {
                a.acted = true;
                start_regen();
                double px = a.px, py = a.py;
                double dx = px - h.x, dy = py - h.y;
                const double d = std::hypot(dx, dy);
                if (d < 200.0) {  // mindestens 200 vom Helden, sonst entlang seiner Blickrichtung
                    const double fl = (std::max)(1e-6, std::hypot(a.face_x, a.face_y));
                    dx = d > 20.0 ? dx / d : a.face_x / fl;
                    dy = d > 20.0 ? dy / d : a.face_y / fl;
                    px = h.x + dx * 200.0;
                    py = h.y + dy * 200.0;
                }
                Area shell;
                shell.key = 1086;
                shell.x = px;
                shell.y = py;
                shell.floor = h.floor;
                shell.radius = 150.0;
                shell.next = now_ + 0.775;
                shell.until = shell.next + 0.03;
                shell.once = true;
                shell.color = 0xffff8030u;
                shell.damage[rules::kPhysical] = gun_damage(rules::kPhysical, w->factor_base, w->factor_step);
                shell.damage[rules::kFire] = gun_damage(rules::kFire, w->b_base, w->b_step);
                areas_.push_back(shell);
            }
            return true;
        case 1087: {  // Kanone: schießt, wenn nur noch 0,5 - 0,0002 d der Bewegung aussteht
            const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
            const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
            const double d = std::clamp(std::hypot(tx - h.x, ty - h.y), 100.0, 1000.0);
            if (!a.acted && u >= 0.5 + 0.0002 * d) {
                a.acted = true;
                start_regen();
                const double len = (std::max)(1.0, std::hypot(tx - h.x, ty - h.y));
                const double ux = (tx - h.x) / len, uy = (ty - h.y) / len;
                double ex = h.x, ey = h.y;
                for (int i = 1; i <= 25; ++i) {  // Schritte zu 40 bis zur ersten gesperrten Zelle
                    const double nx = h.x + ux * 40.0 * i, ny = h.y + uy * 40.0 * i;
                    if (!s_.terrain().walkable(unit_to_cell(nx), unit_to_cell(ny), h.floor)) break;
                    ex = nx;
                    ey = ny;
                }
                const float phys = gun_damage(rules::kPhysical, w->factor_base, w->factor_step);
                for (const uint32_t id : foes_within(h.x, h.y, 1100.0, FoeReach::Body)) {
                    const Creature* cr = c_.creature(id);
                    if (segment_distance(cr->x, cr->y, h.x, h.y, ex, ey) > 50.0 + s_.types().get(cr->type).hit_size)
                        continue;
                    const float share = id == a.target ? 1.0f : 0.1f;  // andere Kreaturen ein Zehntel, mindestens 1
                    float damage[4] = {(std::max)(1.0f, phys * share), 0, 0, 0};
                    sure_strike(id, damage);
                    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(cr->type));
                    if (rec && !(rec->flags & CreatureRecord::kBig)) knock(id, 100.0, L, false);
                    burst(cr->x, cr->y, cr->floor, 0xffffe0a0u, 30, 0.3);
                }
                burst(ex, ey, h.floor, 0xffffe0a0u, 20, 0.3);
            }
            return true;
        }
        case 1089:  // Kriegsschrei: A und D + 0,4 + 0,1 L für 29,5 + 0,5 L Sekunden (Gefolge fehlt)
            if (!a.acted && u > 0.8) {
                a.acted = true;
                Effect e;
                e.key = 1089;
                e.level = L;
                e.from = now_;
                e.until = now_ + (w->c_base + w->c_step * L) / 100.0;
                e.attack = e.defense = float(w->factor_base + w->factor_step * L);
                add_effect(e);
                start_regen();
                burst(h.x, h.y, h.floor, 0xffffc040u, 70, 0.8);
            }
            return true;
        default:
            (void)end;
            return false;
    }
}

bool HeroArts::cast_dwarf() {
    const Hero& h = s_.game().hero();
    const int id = action_.id, L = action_.level;
    const rules::SpellRecord* s = rules::known_spell(id);
    ArtMotion known;
    if (!s || !dwarf_motion(id, 0, known) || known.style != ArtStyle::Spell) return false;
    const double seconds = rules::spell_value(*s, 0, L);
    Effect e;
    e.key = uint16_t(id);
    e.level = L;
    e.from = now_;
    e.until = now_ + seconds;
    switch (id) {
        case 55:  // Gier: sein D durch (100 + 10 L) / 100 geteilt (die Beute der Kills fehlt)
            e.defense = float(100.0 / (100.0 + 10.0 * L) - 1.0);
            break;
        case 56: {  // Tellerminen: jede Sekunde eine, wo keine im Umkreis 50 liegt, ⌊min(11, v0 / v1)⌋ in allem
            const double v0 = s->value_base[0] + double(s->value_step[0]) * L;
            const double v1 = s->value_base[1] + double(s->value_step[1]) * L;
            const int n = std::clamp(int(std::floor(v1 > 0 ? v0 / v1 : 1.0)), 1, 11);
            e.until = now_ + n + 1.0;
            for (int i = 1; i <= n; ++i) {
                Later l;
                l.at = now_ + i;
                l.kind = 4;
                l.arg = L;
                l.key = 56;
                later_.push_back(l);
            }
            break;
        }
        case 57:  // Eingraben: Gang 0, D + (30 + 20 L) / 100, Widerstände + 5 + 25 L
            e.speed = -1.0f;
            e.defense = float((30.0 + 20.0 * L) / 100.0);
            for (float& r : e.resist) r = float(5 + 25 * L);
            break;
        default:
            return false;
    }
    add_effect(e);
    burst(h.x, h.y, h.floor, 0xffd0a060u, 60, 0.8);
    return true;
}

// Brände je Sekunde und das Legen der Minen.
void HeroArts::tick_dwarf() {
    const Hero& h = s_.game().hero();
    for (auto it = later_.begin(); it != later_.end();) {
        if (now_ < it->at || it->kind != 4) {
            ++it;
            continue;
        }
        bool near_mine = false;
        for (const Area& a : areas_) near_mine = near_mine || (a.key == 56 && std::hypot(a.x - h.x, a.y - h.y) < 50.0);
        if (!near_mine && !c_.hero_dead()) {
            float damage[4];
            spell_damage(56, it->arg, damage);
            Area mine;
            mine.key = 56;
            mine.x = h.x;
            mine.y = h.y;
            mine.floor = h.floor;
            mine.radius = 80.0;
            mine.next = now_;
            mine.until = now_ + 30.0;
            mine.once = true;
            mine.color = 0xffa0a060u;
            std::copy(std::begin(damage), std::end(damage), std::begin(mine.damage));
            areas_.push_back(mine);
        }
        it = later_.erase(it);
    }
    for (auto it = dots_.begin(); it != dots_.end();) {
        if (now_ >= it->until || !alive(it->id)) {
            it = dots_.erase(it);
            continue;
        }
        if (now_ >= it->next) {
            it->next = now_ + 1.0;
            sure_strike(it->id, it->damage);
        }
        ++it;
    }
}

}  // namespace sacred::game
