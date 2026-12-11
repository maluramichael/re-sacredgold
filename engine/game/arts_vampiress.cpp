// Künste der Vampirin (#3708): Wandlung 1022 und 1023, Beherrschung 1024 und 1025, Sturm 1028 und 1029, Blutbiss
// 1030, Meisterbiss 1031, Klauensprung 1032 und Todeskuss 1033, dazu die Regel von Tag und Nacht. Quelle OpenSacred
// docs/re/arts.md "The Vampiress's" (Exe 0x50E6C0, dort gelesen). Die Nachtform ist hier nur die Wirkung 22 (oder die
// Klasse 7): Modell, Werte und Waffen wechseln nicht, und die Tageszeit der Uhr wird nicht gelesen. Wolfsruf 1026
// und 1027, Erweckung 1034 und die Fledermäuse 1035 bis 1037 rufen Kreaturen (game/arts_summons.cpp).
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

bool vampiress_motion(int id, int /*weapon_class*/, ArtMotion& m) {
    switch (id) {
        case 1022:  // Wandlung (Platz 144, Tempo 0,7)
        case 1023:
            m.slot = 144;
            m.rate = 0.7f;
            break;
        case 1024:  // Beherrschung (0x513868)
        case 1025:
            m.slot = 149;
            break;
        case 1028:  // Sturm: Tempo 5
        case 1029:
            m.slot = 144;
            m.rate = 5.0f;
            m.start_sound = 2081;  // SPELL_TURBOBOOST
            break;
        case 1026:  // Wolfsruf (0x513C6D: Platz 147, Ton 0x820)
        case 1027:
            m.slot = 147;
            m.start_sound = 2080;
            break;
        case 1034:  // Erweckung (0x513868: Platz 150, Ton 0x81E)
            m.slot = 150;
            m.start_sound = 2078;
            break;
        case 1035:  // Fledermäuse (Platz 145)
        case 1036:
        case 1037:
            m.slot = 145;
            break;
        case 1030:
            m.slot = 144;
            m.start_sound = 2076;  // VAMP_BLUTBISS
            break;
        case 1031:
            m.slot = 154;
            break;
        case 1032:  // Klauensprung
            m.slot = 153;
            m.rate = 3.0f;
            m.start_sound = 2083;  // VAMP_SPRUNG
            break;
        case 1033:  // Todeskuss
            m.slot = 148;
            break;
        default:
            return false;
    }
    m.style = ArtStyle::Special;
    m.attack_speed = false;
    return true;
}

bool HeroArts::night_form() const {
    return hero().hero_class() == rules::kVampiressNight || effect_left(1022) > 0;
}

ArtOrder HeroArts::may_make_vampiress(uint16_t id, const Creature* t) const {
    const bool night = night_form();
    switch (id) {
        case 1022:  // die Tagesformen nur am Tag, die Nachtformen und die Künste der Klauen nur bei Nacht (0x51327F)
        case 1024:
        case 1026:
        case 1028:
            return night ? ArtOrder::Refused : ArtOrder::Started;
        case 1034: {  // Erweckung: eine Leiche (Kennung über 16) ohne Meister, Dialog, Klasse 10, Typ 55, bis 400 weit
            if (!night) return ArtOrder::Refused;
            const CreatureRecord* rec = t ? s_.data().creatures.find(uint32_t(t->type)) : nullptr;
            const Hero& h = s_.game().hero();
            if (!t || !rec || rec->creature_class == 10 || t->type == 55 || t->dialog || !t->dialog_name.empty() ||
                t->follows() || t->floor != h.floor || std::hypot(t->x - h.x, t->y - h.y) > 400.0)
                return ArtOrder::Refused;
            return ArtOrder::Started;
        }
        case 1023:
        case 1025:
        case 1027:
        case 1029:
        case 1030:
        case 1031:
        case 1032:
        case 1033:
        case 1035:
        case 1036:
        case 1037:
        case 1038:
        case 1039:
        case 1040:
        case 1041:
            return night || id == 1023 ? ArtOrder::Started : ArtOrder::Refused;
        default:
            return ArtOrder::Started;
    }
}

bool HeroArts::run_vampiress(double u, bool end) {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id);
    if (!w) return false;
    const int L = a.level;
    CreatureFight* f = a.target && alive(a.target) ? c_.ensure(a.target) : nullptr;
    Creature* t = f ? c_.creature(a.target) : nullptr;
    switch (a.id) {
        case 1022:  // bei der halben Bewegung die Nachtform 24 + 6 L Sekunden (Wirkung 22)
            if (!a.acted && u >= 0.5) {
                a.acted = true;
                Effect e;
                e.key = 1022;
                e.level = L;
                e.from = now_;
                // Außerhalb des Tages hält sie doppelt so lange (0x5128C3).
                const double stretch = day_phase(s_.day_minute()) == DayPhase::Day ? 1.0 : 2.0;
                e.until = now_ + (w->factor_base + w->factor_step * L) * stretch;
                add_effect(e);
                start_regen();
                burst(h.x, h.y, h.floor, 0xff8030a0u, 80, 1.0);
                sound(2085, h.x, h.y, h.floor);
            }
            return true;
        case 1023:  // zurück in die Tagesform
            if (!a.acted && u >= 0.5) {
                a.acted = true;
                effects_.erase(
                    std::remove_if(effects_.begin(), effects_.end(), [](const Effect& e) { return e.key == 1022; }),
                    effects_.end());
                apply_boost();
                start_regen();
                burst(h.x, h.y, h.floor, 0xffd0a0a0u, 80, 1.0);
                sound(2085, h.x, h.y, h.floor);
            }
            return true;
        case 1024:  // Beherrschung: kein Boss, kein Champion; 17 + 3 L und 21 + 4 L Sekunden, mal 5 L / M über 5 L
        case 1025:
            if (!a.acted && u > 0.4) {
                a.acted = true;
                if (t && !f->block.boss && !f->block.champion) {
                    const double M = (std::max)(1, f->level);
                    const double seconds = (w->factor_base + w->factor_step * L) * (M > 5.0 * L ? 5.0 * L / M : 1.0);
                    held_[a.target].calm_until = (std::max)(held_[a.target].calm_until, now_ + seconds);
                    burst(t->x, t->y, t->floor, 0xff8030a0u, 50, 1.0);
                }
                start_regen();
            }
            return true;
        case 1026:  // Wolfsruf: unter 0,6 übrig der erste Punkt (20 bis 200 in Schritten von 20) um den Punkt der
                    // Order, den eine gerade Linie erreicht; 1,5 s danach steht dort ein Wolf (Typ 588) der Stufe ⌊0,4
                    // l + ⌊k L⌋⌋ (k 2,5 am Tag, 3,0 bei Nacht); ohne Punkt entsteht keiner, die Wartezeit läuft doch
        case 1027:
            if (!a.acted && u > 0.4) {
                a.acted = true;
                start_regen();
                for (int r = 20; r <= 200; r += 20) {
                    const double x = a.px - r / 2.0 + double(c_.random().next() % unsigned(r + 1));
                    const double y = a.py - r / 2.0 + double(c_.random().next() % unsigned(r + 1));
                    if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), h.floor) ||
                        !straight_line(s_.terrain(), CellPos{h.cell_x(), h.cell_y(), h.floor},
                                       CellPos{unit_to_cell(x), unit_to_cell(y), -1}, nullptr))
                        continue;
                    const double k = a.id == 1027 ? 3.0 : 2.5;
                    const int level = int((std::min)(250.0, std::floor(0.4 * c_.hero_level() + std::floor(k * L))));
                    SummonOrder wolf;
                    wolf.art = a.id;
                    wolf.type = 588;
                    wolf.x = x;
                    wolf.y = y;
                    wolf.floor = h.floor;
                    wolf.level = level;
                    wolf.delay = 1.5;
                    queue_summon(wolf);
                    burst(x, y, h.floor, 0xffff4848u, 60, 1.5);
                    break;
                }
            }
            return true;
        case 1034:  // Erweckung: unter 0,6 übrig steht die Leiche als Gefolge auf, Stufe ⌊3 L + 0,4 l⌋, 2 (27 + 3 L) s
            if (!a.acted && u > 0.4) {
                a.acted = true;
                start_regen();
                raise_dead(a.target, int(std::floor(3.0 * L + 0.4 * c_.hero_level())), 2.0 * (27.0 + 3.0 * L));
            }
            return true;
        case 1035:  // Fledermäuse: unter 0,87 übrig eine Fledermaus (594, 595, 596) neben ihr, ältere der Art über die
                    // Zahl hinaus sterben; Zahl 5 L (1035) oder ⌊(34 L + 8) / (7 L + 35)⌋ (1036, 1037)
        case 1036:
        case 1037:
            if (!a.acted && u > 0.13) {
                a.acted = true;
                start_regen();
                const int most = a.id == 1035 ? int(w->factor_base + w->factor_step * L)
                                              : int(std::floor((34.0 * L + 8.0) / (7.0 * L + 35.0)));
                end_summons(a.id, (std::max)(0, most - 1));
                const double x = h.x + double(c_.random().next() % 101 - 50);
                const double y = h.y + double(c_.random().next() % 101 - 50);
                SummonOrder bat;
                bat.art = a.id;
                bat.type = 594 + (a.id - 1035);
                bat.x = x;
                bat.y = y;
                bat.floor = h.floor;
                bat.level = bat_level();
                queue_summon(bat);
            }
            return true;
        case 1028:  // Sturm: bei 0,2 der Bewegung auf der Linie zum Punkt, höchstens 400 + 25 L, 500 + 50 L weit
        case 1029:
            if (!a.acted && u > 0.2) {
                a.acted = true;
                const double reach = double(w->c_base + w->c_step * L);
                double dx = a.px - h.x, dy = a.py - h.y;
                const double d = std::hypot(dx, dy);
                if (d > reach) {
                    dx *= reach / d;
                    dy *= reach / d;
                }
                const double span = std::hypot(dx, dy);
                double lx = h.x, ly = h.y;
                for (double s = 30.0; span > 1.0 && s <= span + 29.0; s += 30.0) {  // Figuren alle 30 Schritte
                    const double k = (std::min)(1.0, s / span);
                    const double nx = h.x + dx * k, ny = h.y + dy * k;
                    if (!s_.terrain().walkable(unit_to_cell(nx), unit_to_cell(ny), h.floor)) break;
                    burst(lx, ly, h.floor, 0xff842222u, 30, 1.5);
                    lx = nx;
                    ly = ny;
                }
                s_.game().move_hero(lx, ly);
                start_regen();
            }
            return true;
        case 1030:  // Blutbiss: bei 0,1 der Bewegung 4,4 s Starre, fester Schaden 10 + 20 L, sie heilt um ebenso viel
            if (!a.acted && u > 0.1) {
                a.acted = true;
                const float value = float((std::min)(65534.0, double(w->factor_base + w->factor_step * L)));
                c_.set_hero_health((std::min)(c_.hero_max_health(), hero().health() + int(value)));
                if (t) {
                    held_[a.target].hold_until = (std::max)(held_[a.target].hold_until, now_ + 4.4);
                    const float damage[4] = {value, 0, 0, 0};
                    sure_strike(a.target, damage);
                    burst(t->x, t->y, t->floor, 0xffc02020u, 40, 0.6);
                }
                start_regen();
            }
            return true;
        case 1031:  // Meisterbiss: ein schwaches Ziel (unter 0,4 l + 5 L, nichts Großes) wird 12 + 3 L Sekunden zum
                    // Freund
            if (!a.acted && u > 0.4) {
                a.acted = true;
                const CreatureRecord* rec = t ? s_.data().creatures.find(uint32_t(t->type)) : nullptr;
                if (rec && !(rec->flags & CreatureRecord::kBig)) {
                    start_regen();
                    if (f->level * (f->block.boss ? 1.3 : 1.0) < 0.4 * c_.hero_level() + 5.0 * L) {
                        held_[a.target].convert_until = now_ + w->b_base + w->b_step * L;
                        if (f->phase == CreatureFight::Phase::Engaged || f->phase == CreatureFight::Phase::Strike)
                            c_.stand_down(*t, *f);
                        burst(t->x, t->y, t->floor, 0xff8030a0u, 50, 1.0);
                    }
                }
            }
            return true;
        case 1032:  // Klauensprung: Flug bei 0,8 übrig, Landung bei 0,35 übrig: Gegner im Umkreis 190 + 10 L 5 + 10 L
                    // fest
            if (a.fly < 0 && !a.acted && u > 0.2 && t) {
                const double d = std::hypot(t->x - h.x, t->y - h.y);
                const double stop = (std::min)(d, c_.reach_to(a.target) * 0.5);
                a.from_x = h.x;
                a.from_y = h.y;
                a.to_x = d > 1.0 ? t->x - (t->x - h.x) / d * stop : h.x;
                a.to_y = d > 1.0 ? t->y - (t->y - h.y) / d * stop : h.y;
                a.aux[3] = 0.45;
                a.fly = 0;
                start_regen();
            }
            if (!a.acted && u > 0.65) {
                a.acted = true;
                if (a.fly >= 0) s_.game().move_hero(a.to_x, a.to_y);
                const double radius = w->factor_base + w->factor_step * L;
                const float value = float(w->b_base + w->b_step * L);
                for (const uint32_t id : foes_within(h.x, h.y, radius, FoeReach::Body)) {
                    if (kick_roll(id, L)) held_[id].hold_until = (std::max)(held_[id].hold_until, now_ + 3.0);
                    const float damage[4] = {value, 0, 0, 0};
                    sure_strike(id, damage);
                }
                burst(h.x, h.y, h.floor, 0xffd0c090u, 90, 0.5);
            }
            return true;
        case 1033:  // Todeskuss: der Schädel verflucht das Ziel und die nächsten bis 1.000: 5 s lang 10 + L je Sekunde
            if (!a.acted && u > 0.4) {
                a.acted = true;
                start_regen();
                const float value = float(10 + L);
                const float damage[4] = {value, 0, 0, 0};
                std::vector<uint32_t> ids;
                if (t) ids.push_back(a.target);
                for (const uint32_t id : foes_within(t ? t->x : a.px, t ? t->y : a.py, 1000.0, FoeReach::Center))
                    if (ids.size() < 3 && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
                for (const uint32_t id : ids) {
                    add_dot(id, 5.0, damage);
                    const Creature* cr = c_.creature(id);
                    burst(cr->x, cr->y, cr->floor, 0xffa040c0u, 40, 1.0);
                }
            }
            return true;
        default:
            (void)end;
            return false;
    }
}

}  // namespace sacred::game
