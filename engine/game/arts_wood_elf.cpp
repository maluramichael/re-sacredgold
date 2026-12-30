// Künste der Waldelfe (#3708): die Pfeile 1004, 1006, 1007 und 1008, der Multipfeil 1005 und die Zauber Einhorn 3,
// Verwandlung 36, Tarnung 38, Dornen 39, Pflanzenkäfig 40 und Verlorene Seelen 41. Quelle OpenSacred docs/re/arts.md
// "The Wood Elf's" und "The Wood Elf's spells" (Exe 0x50AC00, 0x525C8C bis 0x5268E5, dort gelesen). Die Pfeile fliegen
// hier als Geschosse der Kunst; Spinnenpfeil 1006 und Einhorn 3 rufen Kreaturen
// (game/arts_summons.cpp).
#include <algorithm>
#include <cmath>
#include <iterator>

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
namespace {

constexpr double kPi = 3.14159265358979323846;
// The 14 animals of the changeling (0x5848A8: a rabbit, a pig, a deer, a sheep, a chicken and their kin) and the flag
// word of a farm animal.
constexpr int32_t kAnimals[] = {516, 520, 521, 522, 531, 532, 533, 544, 560, 561, 562, 563, 565, 566};
constexpr uint32_t kFarmAnimal = 0x20;
constexpr double kSoulsReach = 316.0;  // Umkreis, in dem die Seelen und Lenkpfeile ein Ziel suchen

bool ranged(int weapon_class) {
    return weapon_class == 7 || weapon_class == 12;  // Bogen, Armbrust
}

}  // namespace

bool wood_elf_motion(int id, int /*weapon_class*/, ArtMotion& m) {
    m.assumed = id == 1006 || id == 3;  // was die Gerufenen tun, ist vermutet (arts_summons.cpp)
    switch (id) {
        case 1004:  // Pfeile: der Schuss spielt die Bewegung des Angriffs
        case 1006:
        case 1007:
        case 1008:
            m.slot = 0;
            m.attack_speed = true;
            m.style = ArtStyle::Special;
            return true;
        case 1005:  // Multipfeil: ohne Bewegung (0x50C585)
            m.slot = -1;
            m.style = ArtStyle::Special;
            return true;
        case 3:                   // Einhorn rufen (Platz 160, Anteil 0,9 in arts_classes.cpp)
            m.cast_sound = 2059;  // HELF_CAST
            m.act_sound = 2002;   // the summoning's object 777 (0x76A440)
            break;
        case 36:
            m.cast_sound = 2059;  // HELF_CAST
            break;
        case 38:
            break;
        case 39:
            m.act_sound = 2061;  // HELF_PFLANZENKONTROLLE
            break;
        case 40:
            m.cast_sound = 2059;
            m.act_sound = 2061;
            break;
        case 41:
            m.cast_sound = 2065;  // HELF_CAST_LANG
            break;
        default:
            return false;
    }
    m.style = ArtStyle::Spell;
    return true;
}

ArtOrder HeroArts::may_make_wood_elf(uint16_t id, const Creature* t) const {
    if (id == 1004 || id == 1006 || id == 1007 || id == 1008)
        return ranged(c_.hero_.weapon_class) ? ArtOrder::Started : ArtOrder::Refused;
    if (id == 1005) return effect_left(id) > 0 ? ArtOrder::Locked : ArtOrder::Started;
    if (id != 40) return ArtOrder::Started;
    // Pflanzenkäfig: nichts Großes und nur Ziele bis 0,4 l + 5 L (wie Fleischstein).
    const CreatureRecord* rec = t ? s_.data().creatures.find(uint32_t(t->type)) : nullptr;
    const HeroArt* e = find_art(hero(), id);
    const CreatureFight* f = t ? c_.ensure(t->id) : nullptr;
    if (!rec || !f || !e || (rec->flags & CreatureRecord::kBig)) return ArtOrder::Refused;
    const double need = f->level * (f->block.boss ? 1.3 : 1.0);
    return need > 0.4 * c_.hero_level() + 5.0 * level_of(*e) ? ArtOrder::Refused : ArtOrder::Started;
}

bool HeroArts::run_wood_elf(double u, bool end) {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id);
    if (!w) return false;
    const int L = a.level;
    switch (a.id) {
        case 1004:
        case 1006:
        case 1007:
        case 1008:
            if (!a.acted && u >= a.points[0]) {
                a.acted = true;
                const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
                const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
                float none[4] = {};
                const double speed = a.id == 1008 ? 400.0 : 600.0;
                const double life = a.id == 1008 ? w->factor_base + w->factor_step * L : 1.5;
                shoot_bolt(tx, ty, speed, life, none, a.id == 1008, a.id == 1004 ? 0xffff8030u : 0xffd0e090u, 0);
                Bolt& b = bolts_.back();
                b.level = L;
                if (a.id == 1004) b.strike_factor = rules::weapon_art_damage_factor(*w, L);  // 2,35 + 0,35 L
                if (a.id == 1006) {  // Spinnenpfeil: endet am ersten Treffer ohne Schlag, dort die Spinnen (tick)
                    b.strike_factor = 0;
                    b.speed = 600.0;
                }
                if (a.id == 1007) {
                    b.strike_factor = 1.0f;  // ein gewöhnlicher Schuss, davor der Rückstoß 15
                    b.knock = w->c_base > 0 ? w->c_base : 15.0;
                }
                if (a.id == 1008) {  // lenkt sich auf das Ziel, trifft höchstens alle 0,5 s mit 0,7 + 0,05 L
                    b.strike_factor = float(w->b_base + w->b_step * L);
                    b.home = a.target;
                    b.rehit = 0.5;
                }
                start_regen();
                burst(h.x, h.y, h.floor, 0xffd0e090u, 25, 0.3);
                c_.shot_sound();
            }
            return true;
        case 1005:  // Multipfeil: 20 s lang, ⌊(50 + 144 L) / (77 + 20 L)⌋ Pfeile je Schuss (HeroArts::loose_arrow)
            if (!a.acted) {
                a.acted = true;
                Effect e;
                e.key = 1005;
                e.level = L;
                e.from = now_;
                e.until = now_ + w->c_base + w->c_step * L;
                const double per = w->b_base + double(w->b_step) * L;
                e.arrows = per > 0 ? int((w->factor_base + double(w->factor_step) * L) / per) : 1;
                add_effect(e);
                start_regen();
                burst(h.x, h.y, h.floor, 0xff80ff80u, 40, 0.6);
            }
            return true;
        default:
            (void)end;
            return false;
    }
}

uint32_t HeroArts::next_home(uint32_t struck, uint32_t current) {
    const Creature* s = c_.creature(struck);
    if (!s) return current;
    for (const uint32_t id : foes_within(s->x, s->y, kSoulsReach, FoeReach::Center))
        if (id != struck && id != current) return id;
    return current;
}

bool HeroArts::cast_wood_elf() {
    const Hero& h = s_.game().hero();
    const int id = action_.id, L = action_.level;
    const rules::SpellRecord* s = rules::known_spell(id);
    ArtMotion known;
    if (!s || !wood_elf_motion(id, 0, known) || known.style != ArtStyle::Spell) return false;
    float damage[4];
    spell_damage(id, L, damage);
    const double tx = action_.px, ty = action_.py;
    auto raw = [&](int j) { return double(s->value_base[j]) + double(s->value_step[j]) * L; };
    auto area = [&](double x, double y, double radius, double seconds, uint32_t color) -> Area& {
        Area a;
        a.key = uint16_t(id);
        a.x = x;
        a.y = y;
        a.floor = h.floor;
        a.radius = radius;
        a.until = now_ + seconds;
        a.next = now_;
        a.color = color;
        std::copy(std::begin(damage), std::end(damage), std::begin(a.damage));
        areas_.push_back(a);
        return areas_.back();
    };
    switch (id) {
        case 3: {  // Einhorn rufen: 1,5 s nach der Tat steht am Punkt ein Einhorn (Typ 72) der Stufe v0 (5 L, höchstens
                   // 250) als ihr Gefolge; eines zugleich, ein neues lässt das alte sterben
            const int level = int((std::min)(250.0, std::floor(raw(0))));
            SummonOrder unicorn;
            unicorn.art = 3;
            unicorn.type = 72;
            unicorn.x = tx;
            unicorn.y = ty;
            unicorn.floor = h.floor;
            unicorn.level = level;
            unicorn.delay = 1.5;
            queue_summon(unicorn);
            burst(tx, ty, h.floor, 0xff48ff48u, 60, 1.5);
            return true;
        }
        case 36: {  // Verwandlung: die ersten 20 Gegner im Umkreis 179 bis Stufe 0,4 l + 5 L werden v0 s lang zu einem
                    // von 14 Tieren (ein Drittel bei Bossen), ohne ihre Sachen (0x5848A8, 0x525C8C)
            const double seconds = rules::spell_value(*s, 0, L);
            int n = 0;
            for (const uint32_t cid : foes_within(h.x, h.y, 179.0, FoeReach::Center)) {
                CreatureFight* f = c_.ensure(cid);
                Creature* cr = c_.creature(cid);
                const CreatureRecord* rec = cr ? s_.data().creatures.find(uint32_t(cr->type)) : nullptr;
                if (!f || !rec || (rec->flags & CreatureRecord::kBig) || rec->creature_class == 10 || n >= 20) continue;
                if (f->level * (f->block.boss ? 1.3 : 1.0) >= 0.4 * c_.hero_level() + 5.0 * L) continue;
                Held& held = held_[cid];
                if (held.changed_until > now_) continue;  // schon verwandelt: die Wirkung 20 trägt es
                const double span = f->block.boss ? seconds / 3 : seconds;
                // Das Tier hat den Typ, das Flagwort 0x20 eines Hoftiers; Seite, Stufe, Leben und Ziel bleiben, es ist
                // weiter Feind und kämpft nicht (der Zwischenruf der Verwandelten: calm_until). It gives its fight up
                // and runs the farm animals' behaviour (CreatureBrain::decide); struck, it is engaged again and stands.
                f->phase = CreatureFight::Phase::Idle;
                f->target = 0;
                cr->fighting = false;
                cr->way.clear();
                cr->way_floor.clear();
                cr->next = 0;
                held.real_type = cr->type;
                held.real_flags = cr->flags;
                cr->type = kAnimals[c_.random().next() % std::size(kAnimals)];
                cr->flags = kFarmAnimal;
                cr->flags_set = true;
                held.changed_until = now_ + span;
                held.calm_until = (std::max)(held.calm_until, held.changed_until);
                sound(2064, cr->x, cr->y, cr->floor);  // HELF_VERWANDLUNG_HIT (0x795E20)
                burst(cr->x, cr->y, cr->floor, 0xffe0a0ffu, 40, 1.0);
                ++n;
            }
            sound(2063, h.x, h.y, h.floor);  // HELF_VERWANDLUNG_CAST, am Ring
            for (int k = 0; k < 16; ++k)
                burst(h.x + 200.0 * std::sin(k * kPi / 8), h.y + 200.0 * std::cos(k * kPi / 8), h.floor, 0xffe0a0ffu,
                      20, 1.0);
            return true;
        }
        case 38: {  // Tarnung: eine Blase fliegt 100 je Sekunde 7,35 s, trifft alle 0,5 s im Umkreis 25 und fliegt
                    // weiter
            shoot_bolt(tx, ty, 100.0, 7.35, damage, true, 0xff60e060u, 0);
            Bolt& b = bolts_.back();
            b.rehit = 0.5;
            b.radius = 25.0;
            return true;
        }
        case 39: {  // Dornen: ⌊min(10, v0 / v2)⌋ Pflanzen im Umkreis 75 um das Ziel, je Sekunde im Umkreis 50
            const int n = std::clamp(int(std::floor(raw(0) / (std::max)(1.0, raw(2)))), 1, 10);
            const double seconds = rules::spell_value(*s, 1, L);
            for (int i = 0; i < n; ++i) {
                for (int tries = 0; tries < 8; ++tries) {
                    const double x = tx + 75.0 - double(c_.random().next() % 1000) / 1000.0 * 150.0;
                    const double y = ty + 75.0 - double(c_.random().next() % 1000) / 1000.0 * 150.0;
                    if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), h.floor)) continue;
                    area(x, y, 50.0, seconds, 0xff40a040u);
                    break;
                }
            }
            return true;
        }
        case 40: {  // Pflanzenkäfig: nach 0,67 s hält die Wirkung 15 das Ziel v0 Sekunden
            if (!action_.target || !alive(action_.target)) return true;
            const Creature* t = c_.creature(action_.target);
            held_[t->id].hold_until = now_ + 0.667 + std::floor(rules::spell_value(*s, 0, L));
            burst(t->x, t->y, t->floor, 0xff40a040u, 60, 1.0);
            return true;
        }
        case 41: {  // Verlorene Seelen: ⌊min(8, v0 / v2)⌋ Seelen um sie, v1 Sekunden hinter dem nächsten Gegner her
            const int n = std::clamp(int(std::floor(raw(0) / (std::max)(1.0, raw(2)))), 1, 8);
            const double seconds = rules::spell_value(*s, 1, L);
            Effect e;
            e.key = 41;
            e.level = L;
            e.from = now_;
            e.until = now_ + seconds;
            add_effect(e);
            for (int i = 0; i < n; ++i) {
                const double ang = 2.0 * kPi * i / n + kPi - 0.5;
                const double x = h.x + 50.0 * std::sin(ang), y = h.y + 50.0 * std::cos(ang);
                if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), h.floor)) continue;
                Area& a = area(x, y, 20.0, seconds, 0xffa0a0ffu);
                a.mode = 2;
                a.speed = 150.0;
            }
            return true;
        }
        default:
            return false;
    }
}

// Lenkpfeile: höchstens 5 Bogenmaß je Sekunde zum Ziel, mit Ziel aus dem Tritt ist der Pfeil zu Ende.
void HeroArts::tick_wood_elf(double dt) {
    for (Bolt& b : bolts_) {
        if (!b.home || b.art == 1033) continue;  // the skull steers by itself (tick_skulls)
        const Creature* t = alive(b.home) ? c_.creature(b.home) : nullptr;
        if (!t) {
            b.until = now_;
            continue;
        }
        const double want = std::atan2(t->y - b.y, t->x - b.x), have = std::atan2(b.dy, b.dx);
        double diff = std::fmod(want - have + 3.0 * kPi, 2.0 * kPi) - kPi;
        diff = std::clamp(diff, -5.0 * dt, 5.0 * dt);
        b.dx = std::cos(have + diff);
        b.dy = std::sin(have + diff);
    }
}

}  // namespace sacred::game
