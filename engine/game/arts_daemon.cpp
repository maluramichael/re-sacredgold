// Künste der Dämonin (#3708): Höllendiskus 60, Ruf des Todes 62, Höllenfeuer 64, Tentakel 65, Chor 66, Kampfsturm 1091,
// Dämonengestalt 1094, die Formen 1097 bis 1100 und ihre zweiten Künste 1101 bis 1103. Quelle OpenSacred
// docs/re/arts.md "The Daemon's" und "The Daemon's spells" (Exe 0x5192E0, 0x527BA9 bis 0x528566, dort gelesen).
// Die Höllenfurcht 67 senkt A und D der Kreaturen für 1 s (HeroArts::weaken, Wirkungen 1 und 2); die Formen wandeln
// Schaden um und heben einen Faktor (HeroArts::apply_boost, Wirkung 53), die Flächen sind einfach gehalten.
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

namespace {

// The seconds of 1101 and 1102, S = floor((+0x60 + +0x64 L) / (+0x68 + +0x6C L)) of the weapon art's record: 93 + 122 L
// over 50 + 20 L (3 s at level 1, 5 at level 10; the rules table holds the first pair only, the divisor is read in the
// exe's table, 0x5192E0's record).
int ring_seconds(int level) {
    return int(std::floor((93.0 + 122.0 * level) / (50.0 + 20.0 * level)));
}

// n of 1103: floor((176 + 160 L) / (311 + 25 L)) at most 13: 1 from level 1 to 4, 2 at 5, 3 at 10.
int emperor_pairs(int level) {
    return std::clamp(int(std::floor((176.0 + 160.0 * level) / (311.0 + 25.0 * level))), 1, 13);
}

constexpr uint16_t kDemonCast = 2122;  // DEMON_CAST
constexpr double kBreathSpeed = 150.0;
constexpr double kBreathReach = 650.0;
constexpr double kLineEvery = 0.15;  // a pair of fires this often once the breath has stopped
constexpr double kLineStep = 30.0;   // assumption: the spread grows by 200 a second, 30 per pair
constexpr double kLineMost = 200.0;

}  // namespace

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
            m.cast_sound = 2122;               // DEMON_CAST (62 bis 65 und 67, docs/re/sound.md)
            if (id == 67) m.act_sound = 2117;  // DEMON_SCHREI (0x522480)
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
                // His landing (0x519EF0), then the blast FX_KAMIKAZE (0x7C17E7), which replaces it at once.
                s_.shake().quake(45, "the Daemon's landing 1091");
                s_.shake().quake(30, "the Daemon's blast 1091");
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
                sound(kDemonCast, h.x, h.y, h.floor);  // the form's object 1014 (0x7B27D0)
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
                for (const uint32_t id : foes_within(h.x, h.y, 350.0, FoeReach::Body))
                    add_dot(id, ring_seconds(L), damage);
                burst(h.x, h.y, h.floor, 0xff60c040u, 350, 1.0);
                s_.shake().quake(30, "the Daemon's poison ring 1101");  // 0x7AF5A7
            }
            return true;
        case 1102:  // Feuerhauch: the breath flies to the point (at most 650) at 150 a second; who it meets burns once
                    // for S seconds; where it stops it lays a pair of fires every 0.15 s (0x51AD2B, OpenSacred arts.md)
            if (!a.acted && u > 0.7) {
                a.acted = true;
                start_regen();
                const double dx = a.px - h.x, dy = a.py - h.y;
                const double reach = (std::min)(kBreathReach, std::hypot(dx, dy));
                float damage[4] = {0, float(std::floor((10.0 + 10.0 * L) * fire)), 0, 0};
                if (reach > 1.0) {
                    shoot_bolt(a.px, a.py, kBreathSpeed, reach / kBreathSpeed, damage, true, 0xffff6020u, 0);
                    Bolt& b = bolts_.back();
                    b.art = 1102;
                    b.level = L;
                    b.radius = 50.0;
                    const double angle = std::atan2(dy, dx);
                    for (int k = 0; k <= int(kLineMost / kLineStep); ++k) {
                        Later l;
                        l.at = now_ + reach / kBreathSpeed + kLineEvery * (k + 1);
                        l.kind = 8;
                        l.x = h.x + std::cos(angle) * reach;
                        l.y = h.y + std::sin(angle) * reach;
                        l.floor = h.floor;
                        l.arg = L;
                        l.key = uint16_t(k);
                        l.type = int(damage[1]);
                        l.life = angle;
                        later_.push_back(l);
                    }
                }
            }
            return true;
        case 1103:  // Kaiser: 2 n + 1 Blitze im Fächer um 25 / d, 300 je Sekunde, 1,14 s, je 10 + 10 L Magie
            if (!a.acted && u > 0.7) {
                a.acted = true;
                start_regen();
                sound(kDemonCast, h.x, h.y, h.floor);  // the executor's own (0x51B227)
                const int n = emperor_pairs(L);
                const double d = std::clamp(std::hypot(a.px - h.x, a.py - h.y), 50.0, 300.0);
                const double base = std::atan2(a.py - h.y, a.px - h.x);
                float damage[4] = {0, 0, float(std::floor((10.0 + 10.0 * L) * magic)), 0};
                for (int i = 0; i <= 2 * n; ++i) {
                    const double th = base + ((2 * n + 1) * 25.0 / d) * (double(i) / (2 * n) - 0.5);
                    shoot_bolt(h.x + std::cos(th) * 100.0, h.y + std::sin(th) * 100.0, 300.0, 1.14, damage, false,
                               0xffc080ffu, 0);
                    bolts_.back().art = 1103;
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
        case 63: {  // Höllenkraft: two objects 1173 on the bearer, each gives for v0 seconds the effects 4, 59 and 1
                    // (apply_boost reads them by the key, counted twice as the original's start does)
            Effect e;
            e.key = 63;
            e.level = L;
            e.from = now_;
            e.until = now_ + seconds;
            add_effect(e);
            burst(h.x, h.y, h.floor, 0xffff9a40u, 70, 1.0);
            return true;
        }
        case 66: {  // Chor: die ersten 20 Gegner im Umkreis 179 leiden je Sekunde und werden langsamer
            int n = 0;
            for (const uint32_t cid : foes_within(h.x, h.y, 179.0, FoeReach::Center)) {
                const Creature* cr = c_.creature(cid);
                const CreatureRecord* rec = cr ? s_.data().creatures.find(uint32_t(cr->type)) : nullptr;
                if (!rec || (rec->flags & CreatureRecord::kBig) || n >= 20) continue;
                add_dot(cid, seconds, damage);
                // Effect 15 for v0 seconds: the creature's time times clamp(2 M / (15 L), 0.5, 1), M its level (a
                // boss's times 1.3), as the Mage's ring of frost, so the weak ones are slowed most.
                if (const CreatureFight* cf = c_.ensure(cid)) {
                    Held& held = held_[cid];
                    held.slow_until = now_ + seconds;
                    held.slow =
                        float(std::clamp(2.0 * cf->level * (cf->block.boss ? 1.3 : 1.0) / (15.0 * L), 0.5, 1.0));
                }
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
    release_weak(false);      // ein abgelaufener Eintrag dieser Kreatur wird zuerst zurückgesetzt
    it = weak_.find(id);      // release_weak may have erased it
    if (it != weak_.end()) {  // an entry of another art still holds: its values come back before the new one takes
        if (f->block.attack == it->second.a1) f->block.attack = it->second.a0;
        if (f->block.defense == it->second.d1) f->block.defense = it->second.d0;
        weak_.erase(it);
    }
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
    lay_fire_lines();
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

// The breath's fires (FX_WALLOFFIRE_LINE): every 0.15 s two at the spread (k + 1) * 30, at most 200, either side of
// where it stopped and across its way, on walkable ground; each burns the creatures it meets once for S seconds and
// spares those that burn already.
void HeroArts::lay_fire_lines() {
    for (size_t i = 0; i < later_.size();) {
        const Later l = later_[i];
        if (l.kind != 8 || now_ < l.at) {
            ++i;
            continue;
        }
        later_.erase(later_.begin() + ptrdiff_t(i));
        const double spread = (std::min)(kLineMost, kLineStep * (l.key + 1));
        for (const double side : {-1.0, 1.0}) {
            const double x = l.x - std::sin(l.life) * spread * side, y = l.y + std::cos(l.life) * spread * side;
            if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), l.floor)) continue;
            Area a;
            a.key = 1102;
            a.x = x;
            a.y = y;
            a.floor = l.floor;
            a.radius = 40.0;
            a.until = now_ + 10.0;
            a.next = now_;
            a.damage[1] = float(l.type);
            a.index = l.arg;  // the level: the burn lasts S seconds of it
            a.color = 0xffff6020u;
            areas_.push_back(a);
        }
    }
}

// Who the breath meets in flight burns once for S seconds.
void HeroArts::touch_breath(const Bolt& b, const std::vector<uint32_t>& found) {
    for (const uint32_t id : found) {
        if (is_burning(id)) continue;
        add_dot(id, ring_seconds(b.level), b.damage);
        if (const Creature* cr = c_.creature(id)) burst(cr->x, cr->y, cr->floor, 0xffff6020u, 40, 0.6);
    }
}

bool HeroArts::is_burning(uint32_t id) const {
    for (const Dot& d : dots_)
        if (d.id == id && now_ < d.until) return true;
    return false;
}

// What the Daemon's forms and the force of hell do to her stats (HeroCharacter::recompute applies them):
//  - 1097: effect 3, the physical damage factor, by the same (15 + 5 L) / 100 as A (0x51A6C9; effect 7 is in e.resist);
//  - 1098 to 1100: effect 53 turns the share 1 - 0.871^L of the physical damage into fire, poison or magic, and the
//    recompute raises a damage factor by 0.02 L (0x57B5C8, 0x57B623, 0x57B67E: the fire form raises the poison's, as
//    the original does, assumption: a slip of the original);
//  - 63: two objects each give effect 4 (fire factor (25 + 5 L) / 100), effect 59 (4 + L fire) and effect 1 (A by
//    (20 + 20 L) / 100), counted twice (0x5283B4).
void HeroArts::apply_daemon_boost(HeroBoost& b, const Effect& e) {
    const float level = float(e.level);
    switch (e.key) {
        case 1097:
            b.damage[rules::kPhysical] += e.attack;
            break;
        case 1098:
        case 1099:
        case 1100:
            b.convert = 1.0f - std::pow(0.871f, level);
            b.convert_to = e.key == 1098 ? rules::kFire : e.key == 1099 ? rules::kPoison : rules::kMagic;
            b.damage[e.key == 1100 ? rules::kMagic : rules::kPoison] += 0.02f * level;
            break;
        case 63:
            b.damage[rules::kFire] += 2.0f * (25.0f + 5.0f * level) / 100.0f;
            b.fire_flat += 2.0f * (4.0f + level);
            b.attack += 2.0f * (20.0f + 20.0f * level) / 100.0f;
            break;
        default:
            break;
    }
}

}  // namespace sacred::game
