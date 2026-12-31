// Künste der Vampirin (#3708): Wandlung 1022 und 1023, Beherrschung 1024 und 1025, Sturm 1028 und 1029, Blutbiss
// 1030, Meisterbiss 1031, Klauensprung 1032 und Todeskuss 1033, dazu die Regel von Tag und Nacht. Quelle OpenSacred
// docs/re/arts.md "The Vampiress's" (Exe 0x50E6C0, dort gelesen). Was die Nachtform tut (Werte, Sonne,
// Blutrausch, Ende), steht in arts_night_form.cpp; Modell und Krallen wechseln nicht. Wolfsruf 1026 und 1027,
// Erweckung 1034 und die Fledermäuse 1035 bis 1037 rufen Kreaturen (game/arts_summons.cpp).
#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/arts_classes.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/form_change.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/path.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"

namespace sacred::game {

namespace {
constexpr double kSkullSpeed = 150.0;
constexpr double kPi = 3.14159265358979323846;
}  // namespace

bool vampiress_motion(int id, int /*weapon_class*/, ArtMotion& m) {
    switch (id) {
        case 1022:  // Wandlung (Platz 144, Tempo 0,7); nur die in die Nachtform klingt (0x513D65)
        case 1023:
            m.slot = kChangeSlot;
            m.rate = 0.7f;
            if (id == 1022) m.start_sound = kChangeSound;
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
        case 1035:  // Fledermäuse (Platz 145); von den dreien klingt nur 1035 (0x513C57)
        case 1036:
        case 1037:
            m.slot = 145;
            if (id == 1035) m.start_sound = 2078;  // VAMP_SHORTCAST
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
            if (!a.acted && u >= kChangeAt) {
                a.acted = true;
                enter_night_form(L, w->factor_base + w->factor_step * L);
                start_regen();
                burst(h.x, h.y, h.floor, kToNightColor, kChangeRadius, 1.0);
            }
            return true;
        case 1023:  // zurück in die Tagesform
            if (!a.acted && u >= kChangeAt) {
                a.acted = true;
                leave_night_form();
                start_regen();
                burst(h.x, h.y, h.floor, kToDayColor, kChangeRadius, 1.0);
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
                call_wolf(L);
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
                call_bat(*w, L);
            }
            return true;
        case 1028:  // Sturm (0x50F6AD, OpenSacred "1028 and 1029"): once left < 0.8 she runs her line to the point
        case 1029:
            if (!a.acted && u > 0.2) {
                a.acted = true;
                storm(*w, L);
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
                if (t) master_bite(*w, L, *t, *f);
            }
            return true;
        case 1032:  // Klauensprung: Flug bei 0,8 übrig, Landung bei 0,35 übrig: Gegner im Umkreis 190 + 10 L 5 + 10 L
                    // fest
            if (a.fly < 0 && !a.acted && u > 0.2 && t) claw_leap(*t);
            if (!a.acted && u > 0.65) {
                a.acted = true;
                claw_land(*w, L);
            }
            return true;
        case 1033:  // Todeskuss: once left < 0.6 the skull 905 leaves her neck and the regeneration starts (no target
                    // test)
            if (!a.acted && u > 0.4) {
                a.acted = true;
                start_regen();
                send_skull(a.target, L);
            }
            return true;
        default:
            (void)end;
            return false;
    }
}

// Wolfsruf: the first point (20 to 200 in steps of 20) about the order's point that a straight line reaches.
void HeroArts::call_wolf(int level) {
    const Action& a = action_;
    const Hero& h = s_.game().hero();
    for (int r = 20; r <= 200; r += 20) {
        const double x = a.px - r / 2.0 + double(c_.random().next() % unsigned(r + 1));
        const double y = a.py - r / 2.0 + double(c_.random().next() % unsigned(r + 1));
        if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), h.floor) ||
            !straight_line(s_.terrain(), CellPos{h.cell_x(), h.cell_y(), h.floor},
                           CellPos{unit_to_cell(x), unit_to_cell(y), -1}, nullptr))
            continue;
        const double k = a.id == 1027 ? 3.0 : 2.5;
        const int wolf_level = int((std::min)(250.0, std::floor(0.4 * c_.hero_level() + std::floor(k * level))));
        SummonOrder wolf;
        wolf.art = a.id;
        wolf.type = 588;
        wolf.x = x;
        wolf.y = y;
        wolf.floor = h.floor;
        wolf.level = wolf_level;
        wolf.delay = 1.5;
        queue_summon(wolf);
        burst(x, y, h.floor, 0xffff4848u, 60, 1.5);
        break;
    }
}

// Fledermäuse: one bat beside her, older ones of the art beyond the number die.
void HeroArts::call_bat(const rules::WeaponArtRecord& w, int level) {
    const Action& a = action_;
    const Hero& h = s_.game().hero();
    const int most = a.id == 1035 ? int(w.factor_base + w.factor_step * level)
                                  : int(std::floor((34.0 * level + 8.0) / (7.0 * level + 35.0)));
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

// Sturm: she runs her line to the point.
void HeroArts::storm(const rules::WeaponArtRecord& w, int level) {
    const Action& a = action_;
    const Hero& h = s_.game().hero();
    // The first run wants a straight way to the point and that she may stand there; else the art ends with no move
    // and no regeneration.
    const int px = unit_to_cell(a.px), py = unit_to_cell(a.py);
    if (!s_.terrain().walkable(px, py, h.floor) ||
        !straight_line(s_.terrain(), CellPos{h.cell_x(), h.cell_y(), h.floor}, CellPos{px, py, -1}, nullptr))
        return;
    const double reach = double(w.c_base + w.c_step * level);
    const double dx = a.px - h.x, dy = a.py - h.y;
    const int n = int((std::max)(std::fabs(dx), std::fabs(dy)));  // one step a unit along the longer axis
    double lx = a.px, ly = a.py;
    // The count c's point is the one after c + 1 steps; at every multiple of 30 a figure stands there, but where c is
    // above her reach and she may stand there the line ends at that point, no figure.
    for (int c = 0; c < n; c += 30) {
        const double k = double(c + 1) / double(n);
        const double nx = h.x + dx * k, ny = h.y + dy * k;
        if (double(c) > reach && s_.terrain().walkable(unit_to_cell(nx), unit_to_cell(ny), h.floor)) {
            lx = nx;
            ly = ny;
            break;
        }
        burst(nx, ny, h.floor, 0xff842222u, 30, 1.5);
    }
    s_.game().move_hero(lx, ly);
    start_regen();
}

// Meisterbiss on a target that lives.
void HeroArts::master_bite(const rules::WeaponArtRecord& w, int level, Creature& t, CreatureFight& f) {
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(t.type));
    if (!rec || (rec->flags & CreatureRecord::kBig)) return;
    start_regen();
    if (f.level * (f.block.boss ? 1.3 : 1.0) < 0.4 * c_.hero_level() + 5.0 * level) {
        held_[action_.target].convert_until = now_ + w.b_base + w.b_step * level;
        if (f.phase == CreatureFight::Phase::Engaged || f.phase == CreatureFight::Phase::Strike) c_.stand_down(t, f);
        burst(t.x, t.y, t.floor, 0xff8030a0u, 50, 1.0);
    }
}

// Klauensprung: the flight toward the target.
void HeroArts::claw_leap(const Creature& t) {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    const double d = std::hypot(t.x - h.x, t.y - h.y);
    const double stop = (std::min)(d, c_.reach_to(a.target) * 0.5);
    a.from_x = h.x;
    a.from_y = h.y;
    a.to_x = d > 1.0 ? t.x - (t.x - h.x) / d * stop : h.x;
    a.to_y = d > 1.0 ? t.y - (t.y - h.y) / d * stop : h.y;
    a.aux[3] = 0.45;
    a.fly = 0;
    start_regen();
}

// Klauensprung: the landing holds and strikes the foes about her.
void HeroArts::claw_land(const rules::WeaponArtRecord& w, int level) {
    const Action& a = action_;
    const Hero& h = s_.game().hero();
    if (a.fly >= 0) s_.game().move_hero(a.to_x, a.to_y);
    const double radius = w.factor_base + w.factor_step * level;
    const float value = float(w.b_base + w.b_step * level);
    for (const uint32_t id : foes_within(h.x, h.y, radius, FoeReach::Body)) {
        if (kick_roll(id, level)) held_[id].hold_until = (std::max)(held_[id].hold_until, now_ + 3.0);
        const float damage[4] = {value, 0, 0, 0};
        sure_strike(id, damage);
    }
    burst(h.x, h.y, h.floor, 0xffd0c090u, 90, 0.5);
    s_.shake().quake(45, "the Vampiress's claw jump 1032");  // 0x512E3F
}

// The skull of 1033 (OpenSacred "The Vampiress's", object 905): w = 1 + 0.1 L, it lives 8 + 0.5 L s, never strikes and
// curses what it touches. Assumption: speed 150 (what it climbs at, the record names none) and no climb, it starts in
// her heading and turns at most 3 rad/s (0x5A0B30) toward its aim.
void HeroArts::send_skull(uint32_t target, int level) {
    const Hero& h = s_.game().hero();
    Bolt b;
    b.x = h.x;
    b.y = h.y;
    b.floor = h.floor;
    const double l = (std::max)(1e-6, std::hypot(h.dir_x, h.dir_y));
    b.dx = h.dir_x / l;
    b.dy = h.dir_y / l;
    b.speed = kSkullSpeed;
    b.until = now_ + 8.0 + 0.5 * level;
    b.radius = 20.0;
    b.level = level;
    b.art = 1033;
    b.color = 0xffa040c0u;
    b.home = target && alive(target) ? target : 0;
    bolts_.push_back(b);
}

// Its aim: its target, else the nearest creature within 316 she may fight, else her own neck jittered by 50.
void HeroArts::tick_skulls(double dt) {
    const Hero& h = s_.game().hero();
    for (Bolt& b : bolts_) {
        if (b.art != 1033) continue;
        if (c_.hero_dead()) {
            b.until = now_;
            continue;
        }
        if (b.home && !alive(b.home)) b.home = 0;
        double ax = h.x, ay = h.y;
        if (b.home) {
            const Creature* t = c_.creature(b.home);
            ax = t->x;
            ay = t->y;
        } else if (const std::vector<uint32_t> near = foes_within(b.x, b.y, 316.0, FoeReach::Center); !near.empty()) {
            const Creature* t = c_.creature(near.front());
            ax = t->x;
            ay = t->y;
        } else {
            ax += 50.0 * std::sin(now_ * 2.0);
            ay += 50.0 * std::cos(now_ * 3.0);
        }
        const double want = std::atan2(ay - b.y, ax - b.x), have = std::atan2(b.dy, b.dx);
        double diff = std::fmod(want - have + 3.0 * kPi, 2.0 * kPi) - kPi;
        diff = std::clamp(diff, -3.0 * dt, 3.0 * dt);
        b.dx = std::cos(have + diff);
        b.dy = std::sin(have + diff);
    }
}

// What the skull touches (20 and the size) and holds no effect of 1033: effects 2 and 1 of -1/w (A and D times
// 1 - 1/w) and the bleed of 10 + L (effect 23, one physical strike a second) for 5 s. Then it takes the first
// creature within 1000 that holds none, and ends where there is none.
void HeroArts::touch_skull(Bolt& b, const std::vector<uint32_t>& found) {
    const double w = 1.0 + 0.1 * b.level;
    const float bleed[4] = {float(10 + b.level), 0, 0, 0};
    bool any = false;
    for (const uint32_t id : found) {
        if (!weaken(id, 1033, -1.0 / w, 5.0)) continue;
        add_dot(id, 5.0, bleed);
        const Creature* cr = c_.creature(id);
        burst(cr->x, cr->y, cr->floor, b.color, 40, 1.0);
        any = true;
    }
    if (!any) return;
    b.home = 0;
    for (const uint32_t id : foes_within(b.x, b.y, 1000.0, FoeReach::Center)) {
        const auto it = weak_.find(id);
        if (it != weak_.end() && it->second.key == 1033 && now_ < it->second.until) continue;
        b.home = id;
        return;
    }
    b.until = now_;
}

}  // namespace sacred::game
