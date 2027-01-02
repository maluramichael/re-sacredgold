// Gerufene Kreaturen der Künste (#3708): Spinnenpfeil 1006, Einhorn 3, Wolf 1026 und 1027, Fledermäuse 1035 bis 1037,
// Erweckung 1034. Die Kreatur entsteht als Kreatur der Welt (Population), steht dem Helden bei (nicht feindlich, nicht
// angreifbar) und greift Feinde mit den Schlägen der Kreaturen an (Combat::script_attack). Quelle OpenSacred docs/re/
// arts.md ("The special arrows", "The Wood Elf's spells", "The Vampiress's", dort an der Exe gelesen, hier nicht selbst
// nachgeprüft): eine Kreatur je Wolf und Einhorn, Spinnen mit der Wirkung 29 (15 s, dann Leben 0). Was Gefolge ohne
// Befehl tun, steht dort ("by the alert of a creature coming at her, by the tail of a strike at her, and by her own
// fight"); Gefolge folgt den Regeln von 0x4E0010 (SAC-6046): der Alarm eines Feindes, der den Herrn angreift (350,
// 600 mit Fernwaffe), im Kampf das zweitnächste Ziel der Feindesliste (innerhalb 350) sonst das Ziel des Herrn. Die
// Seite 3 und das Bit 0 des Flagworts (feindlich zu den Feinden) gibt es hier nicht: gerufene Kreaturen haben kein Bit
// 0.
#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"

namespace sacred::game {
namespace {
constexpr double kSpiderSeek = 600.0;  // Spinnen suchen den nächsten Feind in diesem Umkreis (vermutet)
constexpr double kAlert = 350.0, kAlertRanged = 600.0;  // 0x4E0010: Feinde, die auf den Helden zukommen
constexpr double kHostileList = 1000.0;                 // die Liste der Feinde des Helden (docs/re/motions.md)
}  // namespace

bool HeroArts::queue_summon(const SummonOrder& order) {
    if (!s_.data().creatures.find(uint32_t(order.type))) return false;
    Later l;
    l.kind = 5;
    l.at = now_ + order.delay;
    l.key = order.art;
    l.type = order.type;
    l.x = order.x;
    l.y = order.y;
    l.floor = order.floor;
    l.arg = order.level;
    l.life = order.life;
    l.follower = order.bond == SummonBond::Follower;
    l.goal = order.goal;
    later_.push_back(l);
    return true;
}

// Spinnenpfeil 1006 (OpenSacred "The special arrows"): am getroffenen Ziel ⌊(10 + 130 L) / (50 + 20 L)⌋ Kreaturen vom
// Typ 71 (2 auf Stufe 1, 4 auf 5, 5 auf 10, 6 ab 29), jede der Stufe min(5 L, M) (M Stufe des Helden), auf der Seite
// des Helden und 15 s lang (Wirkung 29). Dass sie das Ziel angreifen, ist dort als Vermutung vermerkt ("hypothesis").
int HeroArts::spiders(uint32_t target, int level) {
    const Creature* t = c_.creature(target);
    if (!t) return 0;
    const int n = int(std::floor((10.0 + 130.0 * level) / (50.0 + 20.0 * level)));
    const int spider_level = (std::min)(5 * level, (std::max)(1, c_.hero_level()));
    int made = 0;
    SummonOrder order;
    order.art = 1006;
    order.type = 71;
    order.floor = t->floor;
    order.level = spider_level;
    order.life = 15.0;
    order.bond = SummonBond::Aside;
    order.goal = target;
    for (int i = 0; i < n; ++i) {
        const double ang = 6.283185307179586 * i / (std::max)(1, n);
        order.x = t->x + 70.0 * std::cos(ang);
        order.y = t->y + 70.0 * std::sin(ang);
        if (queue_summon(order)) ++made;
    }
    return made;
}

std::vector<uint32_t> HeroArts::summoned(uint16_t art) const {
    std::vector<uint32_t> out;
    for (const Summon& s : summons_)
        if (s.art == art && alive(s.id)) out.push_back(s.id);
    return out;
}

int HeroArts::summon_count(uint16_t art) const {
    return int(summoned(art).size());
}

bool HeroArts::is_summoned(uint32_t creature_id) const {
    return std::any_of(summons_.begin(), summons_.end(), [&](const Summon& s) { return s.id == creature_id; });
}

void HeroArts::end_summons(uint16_t art, int keep) {
    std::vector<uint32_t> mine = summoned(art);
    for (size_t i = 0; i + size_t((std::max)(0, keep)) < mine.size(); ++i) c_.script_health(mine[i], 0);
}

uint32_t HeroArts::make_summon(const Later& l) {
    const Hero& h = s_.game().hero();
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(l.type));
    if (!rec) return 0;
    Creature c;
    c.type = l.type;
    c.origin = Origin::Script;
    c.floor = c.home_floor = h.floor;
    c.x = c.home_x = l.x;
    c.y = c.home_y = l.y;
    if (!s_.terrain().walkable(unit_to_cell(c.x), unit_to_cell(c.y), c.floor)) {  // sonst neben den Helden
        c.x = c.home_x = h.x + 60.0;
        c.y = c.home_y = h.y;
        if (!s_.terrain().walkable(unit_to_cell(c.x), unit_to_cell(c.y), c.floor)) c.x = c.home_x = h.x;
    }
    c.hostile = false;
    c.flags = 0;
    c.flags_set = true;
    c.dir_x = h.dir_x;
    c.dir_y = h.dir_y;
    c.awake = true;
    if (l.follower) hire(c, Follow::Fighter);
    const uint32_t id = s_.population().add_creature(c).id;  // kann die Liste umbauen: danach nur über die Kennung
    CreatureFight* f = c_.ensure(id);
    Creature* cr = c_.creature(id);
    if (!f || !cr) return 0;
    f->level = std::clamp(l.arg, 1, 250);
    c_.make_creature_block(*cr, *rec, *f);
    f->health = (std::max)(1, f->block.max_health);
    f->hostile = f->attackable = false;
    Summon s;
    s.id = id;
    s.art = uint16_t(l.key);
    s.until = l.life > 0 ? now_ + l.life : 0;
    s.follower = l.follower;
    s.goal = l.goal;
    summons_.push_back(s);
    burst(cr->x, cr->y, cr->floor, 0xff48ff48u, 50, 0.8);
    fx(ArtFx::Role::There, cr->x, cr->y, cr->floor, 0, 0xff48ff48u, uint16_t(l.key));
    return id;
}

// The distracting bat: what it strikes turns on it, also in the middle of its own strike (the target changes for the
// next one, the clip runs on).
void HeroArts::distract(uint32_t victim, uint32_t bat) {
    CreatureFight* vf = c_.ensure(victim);
    if (!vf) return;
    vf->target = bat;
    if (vf->phase == CreatureFight::Phase::Idle || vf->phase == CreatureFight::Phase::Flee) {
        vf->phase = CreatureFight::Phase::Engaged;
        vf->phase_time = 0;
    }
}

void HeroArts::on_creature_strike(uint32_t attacker, uint32_t victim, int damage) {
    if (c_.hero_dead()) return;
    const auto it = std::find_if(summons_.begin(), summons_.end(), [&](const Summon& s) { return s.id == attacker; });
    if (it == summons_.end()) return;
    if (it->art == 1035 && damage > 0)
        c_.set_hero_health((std::min)(c_.hero_max_health(), hero().health() + damage / 2));
    else if (it->art == 1036)
        distract(victim, attacker);
}

// The guarding bats (0x54E350, OpenSacred "The bats"), run when she is struck and before the death test: for each
// follower of the mark 0x200 in the list's order an object 862 is made at it, then (a) when what is left of the damage
// is below its health, its health falls by that and the loop ends, (b) else its whole health is taken from the damage
// and the strike sent to the bat is dropped (it loses nothing, hypothesis of the doc). What the bats took is hers
// again.
int HeroArts::guard(int damage) {
    int left = damage, taken = 0;
    for (const Summon& s : summons_) {
        if (s.art != 1037 || !alive(s.id)) continue;
        CreatureFight* f = c_.ensure(s.id);
        const Creature* cr = c_.creature(s.id);
        if (!f || !cr) continue;
        burst(cr->x, cr->y, cr->floor, 0xff6030a0u, 20, 0.6);  // the object 862 at the bat
        if (left < f->health) {
            f->health -= left;
            taken = left;
            break;
        }
        taken += f->health;
        left -= f->health;
    }
    return (std::max)(0, damage - taken);
}

uint32_t HeroArts::corpse_near(double x, double y, double radius) const {
    uint32_t best = 0;
    double best_d = radius;
    const int floor = s_.game().hero().floor;
    for (const Creature& cr : s_.population().creatures()) {
        if (cr.gone || cr.floor != floor) continue;
        const CreatureFight* f = c_.fight(cr.id);
        if (!f || (f->phase != CreatureFight::Phase::Dying && f->phase != CreatureFight::Phase::Dead)) continue;
        const double d = std::hypot(cr.x - x, cr.y - y);
        if (d < best_d) {
            best_d = d;
            best = cr.id;
        }
    }
    return best;
}

// Erweckung (OpenSacred "1034"): sdk_HIRE, Leben voll, Stufe ⌊3 L + 0,4 l⌋, Seite des Helden, die Wirkung 29 für
// 2 (27 + 3 L) s, nach der sie stirbt. A boss loses its boss bit, a champion keeps its mark and its health factor.
bool HeroArts::raise_dead(uint32_t id, int level, double seconds) {
    Creature* c = c_.creature(id);
    CreatureFight* f = c ? c_.ensure(id) : nullptr;
    const CreatureRecord* rec = c ? s_.data().creatures.find(uint32_t(c->type)) : nullptr;
    if (!c || !f || !rec || (f->phase != CreatureFight::Phase::Dying && f->phase != CreatureFight::Phase::Dead))
        return false;
    c_.rise(*c, *f);
    hire(*c, Follow::Fighter);
    f->level = std::clamp(level, 1, 250);
    f->block.boss = false;
    c_.make_creature_block(*c, *rec, *f, f->block.champion);
    f->health = (std::max)(1, f->block.max_health);
    f->hostile = f->attackable = false;
    f->phase = CreatureFight::Phase::Idle;
    f->target = 0;
    f->hit_clip = -1;
    Summon s;
    s.id = id;
    s.art = 1034;
    s.until = seconds > 0 ? now_ + seconds : 0;  // a raised dead's own raising has no timer (0x52F4CD)
    s.follower = true;
    summons_.push_back(s);
    burst(c->x, c->y, c->floor, 0xffa040c0u, 60, 1.2);
    return true;
}

// The chain (0x52F4CD to 0x52F6CA): a kill by a raised dead raises its victim in one case of two, as the hero's
// follower, its level the killer's less 1, with no timer of the effect 29, so that the raising chains. The victim is
// held to the same rules as the art's target (an id above 16, no master, no dialogue, not class 10, not type 55).
void HeroArts::raised_kill(uint32_t killer, uint32_t victim) {
    bool raised = false;
    for (const Summon& s : summons_) raised = raised || (s.id == killer && s.art == 1034);
    if (!raised || victim <= 16 || (c_.random().next() & 1u)) return;
    const Creature* v = c_.creature(victim);
    const CreatureFight* kf = c_.fight(killer);
    const CreatureRecord* rec = v ? s_.data().creatures.find(uint32_t(v->type)) : nullptr;
    if (!v || !kf || !rec || rec->creature_class == 10 || v->type == 55 || v->dialog || !v->dialog_name.empty() ||
        v->follows())
        return;
    raise_dead(victim, (std::max)(1, kf->level - 1), 0);
}

// hire (0x54CFFB): die größere von Heldenstufe und Mitte der Stufen des Sektors, ab oberer Grenze 3 (sonst 1).
int HeroArts::bat_level() const {
    const Hero& h = s_.game().hero();
    int middle = 1;
    const auto& sv = s_.host().spawn_values();
    const auto v = sv.find(h.cell_y() / 64 * 100 + h.cell_x() / 64);
    if (v != sv.end() && v->second.set && v->second.highest > 2)
        middle = v->second.lowest + (v->second.highest - v->second.lowest) / 2;
    return (std::max)(c_.hero_level(), middle);
}

// Wen eine gerufene Kreatur angreift: Spinnen das Ziel des Pfeils, dann den nächsten Feind bei sich (vermutet: dort
// steht nur "event 0x100 with the target's id"). Gefolge nach der Weise des Originals (ai.md "Followers", 0x4E0010,
// 0x4F4044): ein Feind, der auf den Helden zukommt, binnen 350 (600 mit Fernwaffe); sonst, wenn der Held kämpft, der
// zweitnächste Feind der Liste des Helden binnen 350 um ihn, wo es zwei gibt, sonst das Ziel des Helden.
uint32_t HeroArts::summon_foe(const Summon& s) const {
    const Creature* me = c_.creature(s.id);
    if (!me) return 0;
    if (s.goal && alive(s.goal) && c_.attackable(s.goal)) return s.goal;
    if (!s.follower) {
        const std::vector<uint32_t> near = foes_within(me->x, me->y, kSpiderSeek, FoeReach::Center);
        return near.empty() ? 0 : near.front();
    }
    const Hero& h = s_.game().hero();
    // The guarding bat takes only her own target: both ways that send a follower at a foe pass over its mark 0x200.
    for (const uint32_t id : s.art == 1037
                                 ? std::vector<uint32_t>()
                                 : foes_within(h.x, h.y, c_.hero_ranged() ? kAlertRanged : kAlert, FoeReach::Center)) {
        const CreatureFight* f = c_.fight(id);
        if (f && f->target == 0 &&
            (f->phase == CreatureFight::Phase::Engaged || f->phase == CreatureFight::Phase::Strike))
            return id;
    }
    if (c_.hero_.phase == HeroFight::Phase::Idle) return 0;
    const std::vector<uint32_t> list = foes_within(h.x, h.y, kHostileList, FoeReach::Center);
    if (list.size() >= 2)
        if (const Creature* second = c_.creature(list[1]);
            second && std::hypot(second->x - h.x, second->y - h.y) <= kAlert)
            return list[1];
    const uint32_t t = c_.hero_.target;
    return t && alive(t) && c_.attackable(t) ? t : 0;
}

// Was nach Ablauf der Wartezeit gerufen werden soll, entsteht jetzt.
void HeroArts::start_due_summons() {
    for (size_t i = 0; i < later_.size();) {  // make_summon legt Kreaturen an, hier hält niemand einen Zeiger
        if (later_[i].kind != 5 || now_ < later_[i].at) {
            ++i;
            continue;
        }
        const Later l = later_[i];
        later_.erase(later_.begin() + std::ptrdiff_t(i));
        if (c_.hero_dead()) continue;
        // Einhorn und Wolf: eines zugleich, das alte stirbt (Leben 0, 0x5B2600); der Wolf ist der von 1026 und 1027.
        if (l.key == 3) end_summons(3, 0);
        if (l.key == 1026 || l.key == 1027) {
            end_summons(1026, 0);
            end_summons(1027, 0);
        }
        make_summon(l);
    }
}

// Die Gerufenen: Tote und Abgelaufene (Wirkung 29) gehen aus der Liste, Untätige gehen auf einen Feind los.
void HeroArts::tend_summons() {
    for (auto it = summons_.begin(); it != summons_.end();) {
        const Summon& s = *it;
        if (!alive(s.id)) {
            it = summons_.erase(it);
            continue;
        }
        if (s.until > 0 && now_ >= s.until) {  // Wirkung 29: nach der Zeit sinkt das Leben auf 0 (0x586D80)
            c_.script_health(s.id, 0);
            it = summons_.erase(it);
            continue;
        }
        const CreatureFight* f = c_.fight(s.id);
        const bool idle = !f || (f->phase == CreatureFight::Phase::Idle) ||
                          (f->target != 0 && (!alive(f->target) || !c_.creature(f->target)));
        if (idle && !c_.hero_dead())
            if (const uint32_t foe = summon_foe(s)) c_.script_attack(s.id, foe);
        ++it;
    }
}

void HeroArts::tick_summons() {
    start_due_summons();
    tend_summons();
}

}  // namespace sacred::game
