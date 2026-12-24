// Künste des Gladiators (#3708): Rückenbrecher 1010, Hand Gottes 1012, Ehrfurcht 1014, Heldenmut 1015 und
// Klingenblick 1016. Quelle OpenSacred docs/re/arts.md "The Gladiator's" (Exe 0x4FF0B0, dort gelesen), Zahlen der
// Tabelle in rules/art_tables.inc. Effekte einfach (Ringe), die Wurfbahn und das Tragen am Hals sind genähert.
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
#include "gamedata/gamedata.h"

namespace sacred::game {

bool gladiator_motion(int id, int /*weapon_class*/, ArtMotion& m) {
    switch (id) {
        case 1010:  // Rückenbrecher: Platz 202 mit jeder Waffe (0x50317E)
            m.slot = 202;
            break;
        case 1012:  // Hand Gottes (0x502C10): Platz 146, Ruf in arts_cry.cpp
            m.slot = 146;
            m.assumed = true;  // Ton und Wirkung am Bild nicht geprüft
            break;
        case 1014:  // Ehrfurcht (0x502C2F)
            m.slot = 149;
            break;
        case 1015:  // Heldenmut (0x502C5A)
            m.slot = 151;
            break;
        case 1016:  // Klingenblick
            m.slot = 150;
            break;
        default:
            return false;
    }
    m.style = ArtStyle::Special;
    m.rate = 1.0f;
    m.attack_speed = false;
    return true;
}

ArtOrder HeroArts::may_make_gladiator(uint16_t id, const Creature* t) const {
    switch (id) {
        case 1010: {
            // Nur Klassen 5, 7, 8, 12, 14 aus Creature.pak, keine großen Typen (0x43ADC0, 0x426CB0); die Höhe 260
            // (0x428850) ist hier nicht geprüft.
            const CreatureRecord* rec = t ? s_.data().creatures.find(uint32_t(t->type)) : nullptr;
            if (!rec || (rec->flags & CreatureRecord::kBig)) return ArtOrder::Refused;
            const int c = rec->creature_class;
            return c == 5 || c == 7 || c == 8 || c == 12 || c == 14 ? ArtOrder::Started : ArtOrder::Refused;
        }
        case 1015:
        case 1016:  // gesperrt, solange die Wirkung hält (0x51DA48)
            return effect_left(id) > 0 ? ArtOrder::Locked : ArtOrder::Started;
        default:
            return ArtOrder::Started;
    }
}

void HeroArts::hang_at_hand() {
    Creature* t = alive(action_.target) ? c_.creature(action_.target) : nullptr;
    if (!t || !c_.bones_) return;
    const std::optional<Vec3> hand =
        c_.bones_(c_.hero_type(), action_.slot, "Bip01 R Hand", action_.t * action_.rate, 0, 0);
    if (!hand) return;
    const std::optional<Vec3> neck = c_.bones_(t->type, 175, "Bip01 Neck", 0.0, 0, 0);
    const Vec3 at = beside_hero(*hand);
    const Hero& h = s_.game().hero();
    t->dir_x = h.x - at.x;
    t->dir_y = h.y - at.y;
    GroundOffset off{0, 0};
    if (neck) {  // the neck sits beside the model's origin: move it so that the neck is at the hand
        double a = 1, b = 0;
        grid_dir_to_model(t->dir_x, t->dir_y, a, b);
        off = model_offset_to_units(a, b, neck->x, neck->y);
    }
    t->x = at.x - off.x;
    t->y = at.y - off.y;
    t->lift = at.z - (neck ? neck->z : 0.0f);
}

bool HeroArts::run_gladiator(double u, bool end) {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id);
    if (!w) return false;
    const int L = a.level;
    switch (a.id) {
        case 1010: {
            // Aufnehmen im ersten Lauf: das Ziel hängt (hier: steht still), betäubt 2 G + 3 - M Sekunden, 5 bis 10.
            CreatureFight* f = alive(a.target) ? c_.ensure(a.target) : nullptr;
            if (!f) {
                finish();
                return true;
            }
            if (a.aux[0] == 0) {
                a.aux[0] = 1;
                const double stun = std::clamp(2.0 * c_.hero_level() + 3.0 - f->level, 5.0, 10.0);
                held_[a.target].hold_until = now_ + stun;
                if (Creature* t = c_.creature(a.target)) t->pose_slot = 175, t->pose_time = 0;  // HIT_A, held
                burst(h.x, h.y, h.floor, 0xffd0c090u, 50, 0.4);
            }
            // Loslassen unter 0,5 der Bewegung (mit Waffenklasse 2 und 3 unter 0,7) (0x4FF0B0).
            const bool long_weapon = a.weapon_class == 2 || a.weapon_class == 3;
            if (!a.acted && u > (long_weapon ? 0.3 : 0.5)) {
                a.acted = true;
                hang_at_hand();
                Creature* t = c_.creature(a.target);
                // Wurfstärke v = max(r50, r50 + L r54 + G r58 - M r5C) (arts.md), die Bahn ist hier eine Strecke weg
                // vom Helden (Näherung: das Original wirft in der Exe zur Weltecke, dort als Fehler gelesen).
                const double v =
                    (std::max)(double(w->factor_base), double(w->factor_base) + L * w->factor_step +
                                                           c_.hero_level() * w->b_base - f->level * w->b_step);
                const double d = (std::max)(1.0, std::hypot(t->x - h.x, t->y - h.y));
                const double dx = (t->x - h.x) / d, dy = (t->y - h.y) / d;
                strike(a.target, 1.0f + 0.1f * float(L));
                if (alive(a.target)) {
                    Held& held = held_[a.target];
                    held.dx = dx;
                    held.dy = dy;
                    held.slide = v * 0.9;
                    // Let go at the hand's height, rising at 10, and lying through its dying clip (0x5016D2).
                    held.z = (std::max)(0.0f, t->lift);
                    held.vz = 10;
                    t->pose_slot = 173;
                    t->pose_time = 0;
                    // Der Zeitgeber kommt binnen 0,5 s zurück, wenn der Wurf über 100 L / M liegt (Boss mal 0,769).
                    const double keep = 100.0 * L / (std::max)(1, f->level) * (f->block.boss ? 0.769 : 1.0);
                    if (double(c_.random().next() % 100) > keep)
                        held.hold_until = (std::min)(held.hold_until, now_ + 0.5);
                }
                start_regen();
            }
            return true;
        }
        case 1012:  // am Ende der Bewegung: das Ziel und alle Gegner im Abstand der Reichweite um es
            if (!a.acted && u >= 0.65) {
                a.acted = true;
                const float factor = rules::weapon_art_damage_factor(*w, L);
                const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
                const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
                const double reach = a.target ? c_.reach_to(a.target) : 150.0;
                if (t) strike(a.target, factor);
                for (const uint32_t id : foes_within(tx, ty, reach, FoeReach::Center))
                    if (id != a.target) strike(id, factor);
                burst(tx, ty, h.floor, 0xffd0c090u, reach, 0.4);
                start_regen();
            }
            return true;
        case 1014:  // Ehrfurcht: im ersten Lauf, Gegner im Umkreis 150 + 10 L werden zurückgestoßen und gehalten
            if (!a.acted) {
                a.acted = true;
                const double radius = std::floor(w->factor_base + w->factor_step * L);
                const double value = 52.0 + 4.0 * L;  // 0x4FFB75: [+0x60] + [+0x68] - [+0x6C] + ([+0x64] + 1) L
                const double hold = w->b_base + w->b_step * L;
                for (const uint32_t id : foes_within(h.x, h.y, radius, FoeReach::Center))
                    knock(id, value, L, false, hold);
                burst(h.x, h.y, h.floor, 0xffd0c090u, radius, 0.6);
                start_regen();
            }
            return true;
        case 1015:
        case 1016:
            if (!a.acted && u > 0.7) {
                a.acted = true;
                Effect e;
                e.key = a.id;
                e.level = L;
                e.from = now_;
                e.until = now_ + w->b_base + w->b_step * L;
                const double value = w->factor_base + w->factor_step * L;
                if (a.id == 1015) {
                    e.attack = e.defense = float(value);
                } else {
                    // Wirkung 18: 3 + 7 L mal (1 + WK(Fertigkeit 2) / 100 + a0 / BalanceGeschick), ganz.
                    float wk = 0;
                    for (const rules::SkillSlot& sk : hero().block().skills)
                        if (sk.id == 2 && sk.level > 0)
                            wk = rules::skill_curve(c_.balance().curve(rules::bal::WK), sk.level);
                    const float a0 = float(hero().block().attributes[rules::kStrength]);
                    e.strike_value = int(std::floor(value * (1.0 + wk / 100.0 + a0 / 200.0)));
                    e.next_strike = now_;
                }
                add_effect(e);
                start_regen();
                burst(h.x, h.y, h.floor, a.id == 1015 ? 0xffffd040u : 0xffe0e8ffu, 70, 0.8);
            }
            return true;
        default:
            (void)end;
            return false;
    }
}

// Klingenblick: je Sekunde trifft die Wirkung 18 einen Gegner um den Träger (0x563048): innerhalb (l + 20) 10, der
// erste der Liste, jeder spätere übernimmt mit Wurf eins zu drei; je Schadensart mit eins zu vier der ganze Wert.
void HeroArts::tick_gladiator() {
    if (c_.hero_dead()) return;
    const Hero& h = s_.game().hero();
    for (Effect& e : effects_) {
        if (e.strike_value <= 0 || now_ < e.next_strike || now_ >= e.until) continue;
        const std::vector<uint32_t> near = foes_within(h.x, h.y, (c_.hero_level() + 20) * 10.0, FoeReach::Center);
        if (near.empty()) continue;
        e.next_strike = now_ + 1.0;
        uint32_t pick = near.front();
        for (size_t i = 1; i < near.size(); ++i)
            if (c_.random().next() % 3 == 0) pick = near[i];
        float damage[4];
        for (float& d : damage) d = c_.random().next() % 4 == 0 ? float((std::min)(65534, e.strike_value)) : 0.0f;
        sure_strike(pick, damage);
    }
}

}  // namespace sacred::game
