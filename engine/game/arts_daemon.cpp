// Künste der Dämonin (#3708): Höllendiskus 60, Ruf des Todes 62, Höllenfeuer 64, Tentakel 65, Chor 66, Kampfsturm 1091,
// Dämonengestalt 1094, die Formen 1097 bis 1100 und ihre zweiten Künste 1101 bis 1103. Quelle OpenSacred
// docs/re/arts.md "The Daemon's" und "The Daemon's spells" (Exe 0x5192E0, 0x527BA9 bis 0x528566, dort gelesen).
// Die Höllenfurcht 67 senkt A und D der Kreaturen für 1 s (HeroArts::weaken, Wirkungen 1 und 2); die Formen wandeln
// keinen Schaden um (Wirkung 53), die Flächen sind einfach gehalten.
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
bool daemon_motion(int id, int /*weapon_class*/, ArtMotion& m) {
    switch (id) {
        case 60:
            m.cast_sound = 2118;  // 0x51E110 (docs/re/sound.md)
            m.style = ArtStyle::Spell;
            return true;
        case 62:
        case 64:
        case 65:
        case 67:
            m.cast_sound = 2122;  // DEMON_CAST (62 bis 65 und 67, docs/re/sound.md)
            m.style = ArtStyle::Spell;
            return true;
        case 66:
            m.cast_sound = 2121;
            m.style = ArtStyle::Spell;
            return true;
        case 1091:  // Kampfsturm: sein Lauf (0x51B68A), die Form macht 148
            m.slot = 148;
            break;
        case 1094:  // Dämonengestalt
            m.slot = 150;
            break;
        case 1097:  // die Formen (0x51BEF5)
        case 1098:
        case 1099:
        case 1100:
            m.slot = 160;
            break;
        case 1101:
            m.slot = 155;
            break;
        case 1102:
            m.slot = 157;
            break;
        case 1103:
            m.slot = 144;
            break;
        default:
            return false;
    }
    m.style = ArtStyle::Special;
    m.rate = 1.0f;
    m.attack_speed = false;
    return true;
}

ArtOrder HeroArts::may_make_daemon(uint16_t id, const Creature* /*t*/) const {
    switch (id) {
        case 1091:  // nur in der Gestalt 1094 (die rechte Taste macht sonst 1094)
            return effect_left(1094) > 0 ? ArtOrder::Started : ArtOrder::Refused;
        case 1094:
            if (effect_left(1094) > 0) return ArtOrder::Locked;
            return on_building_cell() ? ArtOrder::Refused : ArtOrder::Started;  // 0x51DE62
        case 1097:  // the forms would drop her into the water (0x51DAD1)
        case 1098:
        case 1099:
        case 1100:
            return over_the_void() ? ArtOrder::Refused : ArtOrder::Started;
        case 1101:  // die zweiten Künste der Formen Gift, Feuer und Energie
            return effect_left(1099) > 0 ? ArtOrder::Started : ArtOrder::Refused;
        case 1102:
            return effect_left(1098) > 0 ? ArtOrder::Started : ArtOrder::Refused;
        case 1103:
            return effect_left(1100) > 0 ? ArtOrder::Started : ArtOrder::Refused;
        default:
            return ArtOrder::Started;
    }
}

bool HeroArts::run_daemon(double u, bool end) {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id);
    if (!w) return false;
    const int L = a.level;
    const float poison = hero().block().spell_factor[rules::kPoison];
    const float fire = hero().block().spell_factor[rules::kFire];
    const float magic = hero().block().spell_factor[rules::kMagic];
    switch (a.id) {
        case 1091: {  // Kampfsturm: nach dem Einblenden (0,25) fliegt er in d / 1400 s zum Ziel, dann Schlag und
                      // Druckwelle
            const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
            if (!t) {  // das Ziel ist weg: vor dem Flug endet die Kunst, danach ist alles getan
                if (!a.acted) finish();
                return true;
            }
            if (a.fly < 0 && u > 0.25) {
                const double d = std::hypot(t->x - h.x, t->y - h.y);
                const double stop = (std::min)(d, c_.reach_to(a.target) * 0.5);
                a.from_x = h.x;
                a.from_y = h.y;
                a.to_x = d > 1.0 ? t->x - (t->x - h.x) / d * stop : h.x;
                a.to_y = d > 1.0 ? t->y - (t->y - h.y) / d * stop : h.y;
                a.aux[0] = d / 1400.0;
                a.aux[3] = (std::max)(0.02, a.aux[0] / a.len);
                a.fly = 0;
            }
            if (a.fly >= 0 && !a.acted && a.fly >= a.aux[0]) {
                a.acted = true;
                s_.game().move_hero(a.to_x, a.to_y);
                // Die Gestalt endet mit dem Schlag (0x519D41).
                end_flight();
                apply_boost();
                start_regen();
                const float factor = rules::weapon_art_damage_factor(*w, L);
                if (a.target) strike(a.target, factor);
                // Druckwelle um ihn: R = 150 + 2 L (höchstens 400), nach drei Vierteln R am Ende; je Gegner einmal.
                const double R = (std::min)(400.0, double(w->b_base + w->b_step * L));
                for (const uint32_t id : foes_within(h.x, h.y, R * 0.75, FoeReach::Body)) {
                    const Creature* cr = c_.creature(id);
                    const double d = std::hypot(cr->x - h.x, cr->y - h.y);
                    if (id != a.target) strike(id, float((R - d) / R * (std::max)(1.0f, factor / 2.0f)));
                    knock(id, 20.0 + 4.0 * L, L, false);
                }
                burst(h.x, h.y, h.floor, 0xffc08040u, R * 0.75, 0.8);
            }
            return true;
        }
        case 1094:  // Gestalt: bei 0,3 der Bewegung D + 0,1 + 0,05 L, Angriffstempo und Gang 1,08 + 0,02 L
            if (!a.acted && u > 0.7) {
                a.acted = true;
                for (const int key : {1097, 1098, 1099, 1100})
                    effects_.erase(
                        std::remove_if(effects_.begin(), effects_.end(), [&](const Effect& e) { return e.key == key; }),
                        effects_.end());
                Effect e;
                e.key = 1094;
                e.level = L;
                e.from = now_;
                e.until = now_ + (std::min)(180.0, double(w->factor_base + w->factor_step * L));
                e.defense = float(w->b_base + w->b_step * L);
                e.speed = float((w->c_base + w->c_step * L) / 100.0 - 1.0);
                add_effect(e);
                start_flight();
                start_regen();
                burst(h.x, h.y, h.floor, 0xff802060u, 70, 1.0);
            }
            return true;
        case 1097:  // Formen: bei 0,7 der Bewegung die Wirkungen der Form 44 + L Sekunden (die Umwandlung fehlt)
        case 1098:
        case 1099:
        case 1100:
            if (!a.acted && u > 0.7) {
                a.acted = true;
                for (const int key : {1094, 1097, 1098, 1099, 1100})
                    effects_.erase(
                        std::remove_if(effects_.begin(), effects_.end(), [&](const Effect& e) { return e.key == key; }),
                        effects_.end());
                Effect e;
                e.key = a.id;
                e.level = L;
                e.from = now_;
                e.until = now_ + (std::min)(180.0, double(w->factor_base + w->factor_step * L));
                const float resist = float(w->b_base + w->b_step * L);
                if (a.id == 1097) {
                    e.attack = float((w->c_base + w->c_step * L) / 100.0);
                    e.resist[rules::kPhysical] = resist;
                } else {
                    e.resist[a.id == 1098 ? rules::kFire : a.id == 1099 ? rules::kPoison : rules::kMagic] = resist;
                }
                add_effect(e);
                start_regen();
                burst(h.x, h.y, h.floor,
                      a.id == 1098   ? 0xffff6020u
                      : a.id == 1099 ? 0xff60c040u
                                     : 0xffa080ffu,
                      80, 1.0);
            }
            return true;
        case 1101:  // Giftring: Gift (10 + 10 L) m für S Sekunden auf jeden Gegner im Umkreis 350
            if (!a.acted && u > 0.7) {
                a.acted = true;
                start_regen();
                float damage[4] = {0, 0, 0, float(std::floor((10.0 + 10.0 * L) * poison))};
                for (const uint32_t id : foes_within(h.x, h.y, 350.0, FoeReach::Body)) add_dot(id, 2.0 + L, damage);
                burst(h.x, h.y, h.floor, 0xff60c040u, 350, 1.0);
            }
            return true;
        case 1102:  // Feuerhauch: ein Feuerstrahl von höchstens 650, wer ihn trifft, brennt (Linien am Ende fehlen)
            if (!a.acted && u > 0.7) {
                a.acted = true;
                start_regen();
                const double px = a.px, py = a.py;
                float damage[4] = {0, float(std::floor((10.0 + 10.0 * L) * fire)), 0, 0};
                shoot_bolt(px, py, 150.0, 650.0 / 150.0, damage, true, 0xffff6020u, 0);
                Bolt& b = bolts_.back();
                b.rehit = 1.0;
                b.radius = 50.0;
            }
            return true;
        case 1103:  // Kaiser: 2 n + 1 Blitze im Fächer um 25 / d, 300 je Sekunde, 1,14 s, je 10 + 10 L Magie
            if (!a.acted && u > 0.7) {
                a.acted = true;
                start_regen();
                const int n = (std::min)(6, 1 + L / 5);
                const double d = std::clamp(std::hypot(a.px - h.x, a.py - h.y), 50.0, 300.0);
                const double base = std::atan2(a.py - h.y, a.px - h.x);
                float damage[4] = {0, 0, float(std::floor((10.0 + 10.0 * L) * magic)), 0};
                for (int i = 0; i <= 2 * n; ++i) {
                    const double th = base + ((2 * n + 1) * 25.0 / d) * (double(i) / (2 * n) - 0.5);
                    shoot_bolt(h.x + std::cos(th) * 100.0, h.y + std::sin(th) * 100.0, 300.0, 1.14, damage, false,
                               0xffc080ffu, 0);
                }
            }
            return true;
        default:
            (void)end;
            return false;
    }
}

bool HeroArts::cast_daemon() {
    const Hero& h = s_.game().hero();
    const int id = action_.id, L = action_.level;
    const rules::SpellRecord* s = rules::known_spell(id);
    ArtMotion known;
    if (!s || !daemon_motion(id, 0, known) || known.style != ArtStyle::Spell) return false;
    float damage[4];
    spell_damage(id, L, damage);
    const double seconds = rules::spell_value(*s, 0, L);
    auto raw = [&](int j) { return double(s->value_base[j]) + double(s->value_step[j]) * L; };
    switch (id) {
        case 60: {  // Höllendiskus: 250 je Sekunde auf den nächsten Gegner, trifft einmal je Sekunde
            Area a;
            a.key = 60;
            a.x = h.x;
            a.y = h.y;
            a.floor = h.floor;
            a.radius = 50.0;
            a.until = now_ + seconds;
            a.next = now_;
            a.mode = 2;
            a.speed = 250.0;
            a.color = 0xffff8030u;
            std::copy(std::begin(damage), std::end(damage), std::begin(a.damage));
            areas_.push_back(a);
            return true;
        }
        case 62: {  // Ruf des Todes: der Schadensfaktor steigt mit jedem Tod bis 1 + v1 / 1000 und fällt je Sekunde
            Effect e;
            e.key = 62;
            e.level = L;
            e.from = now_;
            e.until = now_ + seconds;
            e.kword = raw(1);
            e.kfall = raw(2) / 1000.0;
            e.klast = now_;
            e.kills0 = c_.stats().kills;
            add_effect(e);
            burst(h.x, h.y, h.floor, 0xff802020u, 60, 0.8);
            return true;
        }
        case 64: {  // Höllenfeuer: wächst 2 s, dann je Sekunde ein Treffer auf einen Gegner im Umkreis 800 des Helden
            Zone z;
            z.x = action_.px;
            z.y = action_.py;
            z.floor = h.floor;
            z.radius = 800.0;
            z.kind = 64;
            z.level = L;
            z.next = now_ + 2.0;
            z.until = now_ + (std::max)(seconds, 2.0) + 2.0;
            std::copy(std::begin(damage), std::end(damage), std::begin(z.damage));
            zones_.push_back(z);
            burst(z.x, z.y, z.floor, 0xffff4020u, 120, 2.0);
            return true;
        }
        case 65: {  // Tentakel: unter der Wirkung richtet jeder Tod im Umkreis ein Tentakel auf
            Effect e;
            e.key = 65;
            e.level = L;
            e.from = now_;
            e.until = now_ + seconds;
            add_effect(e);
            kills_seen_.clear();
            burst(h.x, h.y, h.floor, 0xff60a040u, 60, 0.8);
            return true;
        }
        case 66: {  // Chor: die ersten 20 Gegner im Umkreis 179 leiden je Sekunde (die Verlangsamung fehlt)
            int n = 0;
            for (const uint32_t cid : foes_within(h.x, h.y, 179.0, FoeReach::Center)) {
                const Creature* cr = c_.creature(cid);
                const CreatureRecord* rec = cr ? s_.data().creatures.find(uint32_t(cr->type)) : nullptr;
                if (!rec || (rec->flags & CreatureRecord::kBig) || n >= 20) continue;
                add_dot(cid, seconds, damage);
                burst(cr->x, cr->y, cr->floor, 0xffa060ffu, 40, 1.0);
                ++n;
            }
            return true;
        }
        case 67: {  // Höllenfurcht: fünf Stellen 160 um ihn (0,733 + k 2 pi / 5), je v0 = 25 s; wer im Umkreis 150
                    // steht und die Wirkung nicht trägt, verliert für 1 s A und D auf 100 / (110 + 10 L)
            const double angle0 = 0.733;
            for (int k = 0; k < 5; ++k) {
                Area a;
                a.key = 67;
                a.x = h.x + 160.0 * std::cos(angle0 + k * 2.0 * 3.14159265358979 / 5.0);
                a.y = h.y + 160.0 * std::sin(angle0 + k * 2.0 * 3.14159265358979 / 5.0);
                a.floor = h.floor;
                a.radius = 150.0;
                a.until = now_ + seconds;
                a.next = now_;
                a.weaken = 100.0 / (110.0 + 10.0 * L) - 1.0;
                a.color = 0xffff8246u;
                areas_.push_back(a);
            }
            burst(h.x, h.y, h.floor, 0xffff8246u, 160, 1.0);
            return true;
        }
        default:
            return false;
    }
}

// A und D einer Kreatur senken (Wirkungen 1 und 2 der Höllenfurcht, OpenSacred "The Daemon's spells"): mal
// (Faktor + Wert) / Faktor wie bei den Wirkungen des Helden (HeroCharacter), für seconds; wer die Wirkung schon
// trägt, bleibt ungeändert.
bool HeroArts::weaken(uint32_t id, uint16_t key, double value, double seconds) {
    CreatureFight* f = alive(id) ? c_.ensure(id) : nullptr;
    if (!f) return false;
    auto it = weak_.find(id);
    if (it != weak_.end() && it->second.key == key && now_ < it->second.until) return false;
    release_weak(false);  // ein abgelaufener Eintrag dieser Kreatur wird zuerst zurückgesetzt
    Weak w;
    w.key = key;
    w.until = now_ + seconds;
    w.a0 = f->block.attack;
    w.d0 = f->block.defense;
    const float fa = f->block.attack_factor > 0 ? f->block.attack_factor : 1.0f;
    const float fd = f->block.defense_factor > 0 ? f->block.defense_factor : 1.0f;
    f->block.attack = w.a0 * float((fa + value) / fa);
    f->block.defense = w.d0 * float((fd + value) / fd);
    w.a1 = f->block.attack;
    w.d1 = f->block.defense;
    weak_[id] = w;
    return true;
}

// Setzt A und D der Kreaturen zurück, deren Wirkung vorbei ist (all: alle).
void HeroArts::release_weak(bool all) {
    for (auto it = weak_.begin(); it != weak_.end();) {
        if (!all && now_ < it->second.until && alive(it->first)) {
            ++it;
            continue;
        }
        const auto fight = c_.fights_.find(it->first);  // nichts neu anlegen (ensure würfelt die Stufe)
        if (fight != c_.fights_.end()) {
            CreatureFight& f = fight->second;
            if (f.block.attack == it->second.a1) f.block.attack = it->second.a0;
            if (f.block.defense == it->second.d1) f.block.defense = it->second.d0;
        }
        it = weak_.erase(it);
    }
}

// Zonen des Höllenfeuers, Tentakel, Ruf des Todes.
void HeroArts::tick_daemon(double dt) {
    release_weak(false);
    const Hero& h = s_.game().hero();
    for (Zone& z : zones_) {
        if (z.kind != 64 || now_ < z.next || now_ >= z.until - 2.0 || c_.hero_dead()) continue;
        z.next = now_ + 1.0;
        const std::vector<uint32_t> near = foes_within(h.x, h.y, z.radius, FoeReach::Center);
        if (near.empty()) continue;
        const uint32_t pick = near[c_.random().next() % near.size()];
        const Creature* cr = c_.creature(pick);
        burst(cr->x, cr->y, cr->floor, 0xffff4020u, 50, 0.4);
        sure_strike(pick, z.damage);
    }
    float tentacle[4] = {};
    int tentacle_level = 0;
    for (Effect& e : effects_) {
        if (now_ >= e.until) continue;
        if (e.key == 65) tentacle_level = e.level;
        if (e.key == 62) {
            const uint64_t kills = c_.stats().kills;
            for (uint64_t k = e.kills0; k < kills; ++k) e.kvalue += (e.kword - 1000.0 * (e.kvalue - 1.0)) / 3000.0;
            e.kills0 = kills;
            e.kvalue = (std::max)(1.0, e.kvalue - e.kfall * dt);
        }
    }
    if (tentacle_level > 0) {
        spell_damage(65, tentacle_level, tentacle);
        for (const Creature& cr : s_.population().creatures()) {
            if (cr.gone || cr.floor != h.floor) continue;
            if (std::find(kills_seen_.begin(), kills_seen_.end(), cr.id) != kills_seen_.end()) continue;
            const CreatureFight* f = c_.fight(cr.id);
            if (!f || (f->phase != CreatureFight::Phase::Dying && f->phase != CreatureFight::Phase::Dead)) continue;
            kills_seen_.push_back(cr.id);
            Area a;
            a.key = 65;
            a.x = cr.x;
            a.y = cr.y;
            a.floor = cr.floor;
            a.radius = 120.0;
            a.until = now_ + 10.0;
            a.next = now_;
            a.color = 0xff60a040u;
            std::copy(std::begin(tentacle), std::end(tentacle), std::begin(a.damage));
            areas_.push_back(a);
        }
    } else {
        kills_seen_.clear();
    }
}

}  // namespace sacred::game
