#include "game/horses.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "core/log.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "rules/shop.h"
#include "script/netscript.h"

namespace sacred::game {
namespace {

constexpr double kMountReach = 1879.0;  // das Pferd liegt höchstens so weit (0x53A170)
constexpr double kOwnReach = 1000.0;    // das eigene Pferd beim Händler (0x6BE6E0)
constexpr double kRestockFrom = 500.0;  // ein verkauftes Pferd steht so weit vom Platz: der Stall stellt neu (0x5375C0)
constexpr double kRestockTick = 1.0;
constexpr double kBeside = 70.0;  // Abstand beim Absteigen neben dem Reiter

}  // namespace

Horses::Horses(GameSession& s) : s_(s) {}

Creature* Horses::creature(uint32_t id) const {
    if (!id) return nullptr;
    for (Creature& c : s_.population().creatures())
        if (c.id == id && !c.gone) return &c;
    return nullptr;
}

bool Horses::is_horse(const Creature& c) const {
    return s_.types().get(c.type).creature_class == rules::kHorseCreatureClass;
}

const HorseInfo* Horses::info(uint32_t id) const {
    const auto it = info_.find(id);
    return it == info_.end() ? nullptr : &it->second;
}

int Horses::class_of(const Creature& c) const {
    const HorseInfo* i = info(c.id);
    return rules::horse_class(i ? i->cls : 0);
}

int Horses::level_of(const Creature& c) const {
    if (s_.has_combat())
        if (const CreatureFight* f = s_.combat().fight(c.id)) return std::max(f->level, 1);
    return std::max(c.level, 1);
}

bool Horses::for_sale(const Creature& c) const {
    const HorseInfo* i = info(c.id);
    return i && !i->owned && i->stamp >= kHorseTalkStamp && !c.dead;
}

int Horses::hero_skill(int skill) const {
    if (!s_.has_character()) return 0;
    for (const rules::SkillSlot& k : s_.character().block().skills)
        if (k.id == skill) return std::min(std::max(k.level, 0), 255);
    return 0;
}

// ---- Skripte ---------------------------------------------------------------------------------------------------

void Horses::note_state(Creature& c, const script::Record& r) {
    if (!is_horse(c)) return;
    HorseInfo& i = info_[c.id];
    if (const script::Operand* o = r.find(0x90)) {
        // 0x90 schreibt die Klasse und hebt die Stufe auf dieselbe Zahl (0x4854F2, docs/re/spawning.md).
        i.cls = std::min(std::max(o->v[0], 0), 255);
        c.level = std::max(c.level, i.cls);
    }
    if (const script::Operand* o = r.find(0x1F); o && o->v[0] > 0) c.level = o->v[0];
    const script::Operand* n = r.find(0x63);
    if (!n || n->s.empty()) return;
    // 0x63 (0x4624FC): erst lässt das Pferd seinen Besitzer los; "hero" gibt es dem Spieler, ein anderer Name macht die
    // Kreatur zu seinem Händler (Marke 160.000, 170.000 im Wächtermodus).
    if (i.owned && own_ == c.id) own_ = 0;
    i.owned = false;
    i.trader = 0;
    std::string lower;
    for (char ch : n->s) lower += char(std::tolower(static_cast<unsigned char>(ch)));
    if (lower == "hero") {
        release_own();
        i.owned = true;
        i.stamp = 0;
        own_ = c.id;
        return;
    }
    Creature* t = s_.population().find_creature(n->s);
    if (!t) return;
    i.trader = t->id;
    i.stamp = (t->flags & 0x4000u) ? kStampStableGuard : kStampStable;
    // Der Stall: wo das Pferd steht und was nach einem Kauf an seinen Platz kommt (0x5375C0). Ein Pferd der Sektor- und
    // Füllfunktionen kommt mit seinem Sektor wieder und braucht keinen Nachschub.
    if (c.origin == Origin::Enter || c.origin == Origin::Fill) return;
    for (Stall& st : stalls_)
        if (st.horse == c.id) return;
    Stall st;
    st.trader = t->id;
    st.type = c.type;
    st.cls = i.cls;
    st.level = std::max(c.level, 1);
    st.gear = c.equipment;
    st.x = c.x;
    st.y = c.y;
    st.floor = c.floor;
    st.horse = c.id;
    stalls_.push_back(std::move(st));
}

// ---- Preise und Fenster ----------------------------------------------------------------------------------------

HorseQuote Horses::quote(const Creature& horse) const {
    HorseQuote q;
    const BalanceTable& t = s_.data().balance;
    q.cls = class_of(horse);
    q.level = level_of(horse);
    q.base = rules::horse_base_price(t, q.cls, q.level);
    q.asking = rules::horse_asking_price(q.base, hero_skill(rules::kSkillTrading));
    q.sale = rules::horse_sale_price(q.asking);
    q.riding_needed = rules::horse_row(t, q.cls).riding;
    q.riding_skill = hero_skill(rules::kSkillRiding);
    q.pace = rules::horse_row(t, q.cls).pace;
    if (s_.has_combat())
        if (CreatureFight* f = s_.combat().ensure(horse.id)) {
            q.health = f->health;
            q.max_health = f->block.max_health;
            q.heal =
                rules::horse_heal_price(q.asking, uint32_t(std::max(q.max_health, 0)), uint32_t(std::max(q.health, 0)));
        }
    return q;
}

HorseDeal Horses::deal_state(const Creature* trader, const Creature* horse) const {
    if (!s_.has_character()) return HorseDeal::None;
    if (s_.character().hero_class() == rules::kDwarf) return HorseDeal::Dwarf;
    if (trader) {
        const Creature* own = creature(own_);
        if (!own || own->dead) return HorseDeal::NoHorse;
        const Hero& h = s_.game().hero();
        if (std::hypot(own->x - h.x, own->y - h.y) > kOwnReach) return HorseDeal::TooFar;
        return HorseDeal::TraderSell;
    }
    if (horse) {
        const HorseInfo* i = info(horse->id);
        const bool mine = i && i->owned;
        if (!mine && !rules::horse_may_ride(s_.data().balance, int(s_.character().hero_class()),
                                            hero_skill(rules::kSkillRiding), class_of(*horse)))
            return HorseDeal::CannotRide;
        return HorseDeal::HorseBuy;
    }
    return HorseDeal::None;
}

// ---- Handeln ---------------------------------------------------------------------------------------------------

void Horses::release_own() {
    if (!own_) return;
    if (own_ == mount_) return;
    if (HorseInfo* i = info_.count(own_) ? &info_[own_] : nullptr) i->owned = false;
    own_ = 0;
}

bool Horses::buy(uint32_t horse_id) {
    Creature* c = creature(horse_id);
    if (!c || !s_.has_character() || riding() || !is_horse(*c) || !for_sale(*c)) return false;
    if (deal_state(nullptr, c) != HorseDeal::HorseBuy) return false;
    const HorseQuote q = quote(*c);
    if (!s_.character().inventory().spend_gold(q.asking)) return false;
    release_own();
    HorseInfo& i = info_[horse_id];
    i.owned = true;
    i.stamp = 0;  // 0x5498F0(0): die Marke fällt, damit auch das Bit 0x80000 (0x6BE5C0)
    i.trader = 0;
    own_ = horse_id;
    log_line("Pferd gekauft: Kreatur %u, Klasse %d, Stufe %d für %u", horse_id, q.cls, q.level, q.asking);
    return true;
}

bool Horses::sell(uint32_t trader_id) {
    Creature* t = creature(trader_id);
    Creature* c = creature(own_);
    if (!t || !c || !s_.has_character() || riding() || !is_trader(*t)) return false;
    const bool alive = !c->dead;
    uint32_t pay = 0;
    if (alive) pay = quote(*c).sale;
    HorseInfo& i = info_[c->id];
    i.owned = false;
    own_ = 0;
    if (alive) {
        // Ein lebendes Pferd gehört danach dem Händler (Marke 160.000, Bit 0x80000), der Held bekommt sein Geld.
        i.trader = trader_id;
        i.stamp = kStampStable;
        s_.character().inventory().add_gold(pay);
    }
    log_line("Pferd verkauft: Kreatur %u für %u", c->id, pay);
    return true;
}

bool Horses::heal(uint32_t trader_id) {
    Creature* t = creature(trader_id);
    Creature* c = creature(own_);
    if (!t || !c || !s_.has_character() || !s_.has_combat() || !is_trader(*t) || c->dead) return false;
    const HorseQuote q = quote(*c);
    if (q.heal == 0 || !s_.character().inventory().spend_gold(q.heal)) return false;
    if (CreatureFight* f = s_.combat().ensure(c->id)) f->health = f->block.max_health;
    return true;
}

// ---- Reiten ----------------------------------------------------------------------------------------------------

MountResult Horses::can_mount(uint32_t horse_id) const {
    if (!s_.has_character()) return MountResult::Busy;
    if (riding()) return MountResult::Riding;
    if (s_.has_combat() && s_.combat().hero_dead()) return MountResult::Busy;
    if (s_.character().hero_class() == rules::kDwarf) return MountResult::Dwarf;
    const Creature* c = creature(horse_id);
    if (!c || !is_horse(*c)) return MountResult::NoHorse;
    const CreatureFight* f = s_.has_combat() ? s_.combat().fight(horse_id) : nullptr;
    if (c->dead || (f && (f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead)))
        return MountResult::Dead;
    const Hero& h = s_.game().hero();
    if (c->floor != h.floor || std::hypot(c->x - h.x, c->y - h.y) > kMountReach) return MountResult::Far;
    if (for_sale(*c)) return MountResult::ForSale;
    const HorseInfo* i = info(horse_id);
    if (i && !i->owned && i->trader) return MountResult::NotFree;  // das Pferd eines Händlers oder eines anderen
    if (!rules::horse_may_ride(s_.data().balance, int(s_.character().hero_class()), hero_skill(rules::kSkillRiding),
                               class_of(*c)))
        return MountResult::Skill;
    return MountResult::Ok;
}

void Horses::set_rider(bool on, const Creature* horse) {
    HeroCharacter& hero = s_.character();
    Game& g = s_.game();
    g.set_mounted(on && horse != nullptr);
    if (on && horse) {
        // Tempo und Takt des Pferdes (0x4F75F0): Creature.pak des Pferdetyps mal GameSpeed mal Tempo w0 der Klasse.
        const rules::Balance b(s_.data().balance);
        const ActorType& t = s_.types().get(horse->type);
        const int cls = class_of(*horse);
        if (foot_run_ <= 0) {
            foot_run_ = g.config().run_speed;
            foot_walk_ = g.config().walk_speed;
            foot_clip_ = g.config().clip_rate;
        }
        const rules::HorseRow row = rules::horse_row(s_.data().balance, cls);
        const double game_speed = double(b.f(rules::bal::GameSpeed));
        const double cheat = s_.config().hero_speed;
        g.set_speeds(rules::horse_speed(b, t.speed_run, cls) * cheat, rules::horse_speed(b, t.speed_walk, cls) * cheat,
                     game_speed * double(row.pace) / 100.0 * cheat);
        rules::RiderBonus r;
        r.on = true;
        r.cls = cls;
        r.horse_level = level_of(*horse);
        hero.set_rider(r);
    } else {
        if (foot_run_ > 0) g.set_speeds(foot_run_, foot_walk_, foot_clip_);
        foot_run_ = foot_walk_ = foot_clip_ = 0;
        hero.set_rider(rules::RiderBonus());
    }
}

bool Horses::mount_horse(uint32_t horse_id) {
    if (can_mount(horse_id) != MountResult::Ok) return false;
    Creature* c = creature(horse_id);
    release_own();
    HorseInfo& i = info_[horse_id];
    i.owned = true;
    i.stamp = 0;
    i.trader = 0;
    own_ = horse_id;
    mount_ = horse_id;
    Game& g = s_.game();
    g.stop();
    g.move_hero(c->x, c->y);  // der Reiter sitzt auf dem Pferd und nimmt seine Stelle (0x59A3E0)
    c->way.clear();
    c->next = 0;
    set_rider(true, c);
    log_line("Aufgesessen: Pferd %u, Klasse %d", horse_id, class_of(*c));
    return true;
}

void Horses::put_beside(Creature& horse) const {
    const Hero& h = s_.game().hero();
    // Neben den Reiter, auf eine Zelle, die man betreten darf; sonst an seine Stelle.
    static const double kDir[8][2] = {{1, 0},     {0, 1},      {-1, 0},      {0, -1},
                                      {0.7, 0.7}, {-0.7, 0.7}, {-0.7, -0.7}, {0.7, -0.7}};
    for (const auto& d : kDir) {
        const double x = h.x + d[0] * kBeside, y = h.y + d[1] * kBeside;
        if (!s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), h.floor)) continue;
        horse.x = x;
        horse.y = y;
        horse.floor = h.floor;
        return;
    }
    horse.x = h.x;
    horse.y = h.y;
    horse.floor = h.floor;
}

bool Horses::dismount() {
    if (!riding()) return false;
    Creature* c = creature(mount_);
    mount_ = 0;
    set_rider(false, nullptr);
    if (c) {
        put_beside(*c);
        c->stride = Stride::Stand;
        c->way.clear();
        c->next = 0;
        c->settled = false;
    }
    return true;
}

void Horses::throw_off(bool horse_dies) {
    if (!riding()) return;
    const uint32_t id = mount_;
    dismount();
    if (!horse_dies) return;
    own_ = 0;
    if (HorseInfo* i = info_.count(id) ? &info_[id] : nullptr) i->owned = false;
    if (s_.has_combat()) s_.combat().script_health(id, 0);
}

bool Horses::absorb_lethal(int& damage, int health) {
    if (!riding() || damage < health) return false;
    damage = std::max(health - 1, 0);  // 0x56F8DB: der Reiter behält 1 Leben, das Pferd fällt
    throw_off(true);
    return true;
}

bool Horses::call() {
    Creature* c = creature(own_);
    if (!c || riding() || c->dead || !s_.has_character()) return false;
    const Hero& h = s_.game().hero();
    if (h.floor != 0) return false;
    if (std::hypot(c->x - h.x, c->y - h.y) <= 1200.0) {
        if (s_.brain().order_walk(*c, h.x, h.y, Stride::Run, true, h.floor)) return true;
    }
    put_beside(*c);
    return true;
}

// ---- Je Bild ---------------------------------------------------------------------------------------------------

void Horses::update(double dt) {
    if (riding()) {
        Creature* c = creature(mount_);
        const CreatureFight* f = s_.has_combat() ? s_.combat().fight(mount_) : nullptr;
        if (!c) {
            mount_ = 0;
            set_rider(false, nullptr);
        } else if (c->dead ||
                   (f && (f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead))) {
            throw_off(true);
        } else if (s_.has_combat() && s_.combat().hero_dead()) {
            dismount();
        } else {
            const Hero& h = s_.game().hero();
            c->x = h.x;
            c->y = h.y;
            c->floor = h.floor;
            c->dir_x = h.dir_x;
            c->dir_y = h.dir_y;
            c->stride = h.anim == Gait::Run ? Stride::Run : h.anim == Gait::Walk ? Stride::Walk : Stride::Stand;
            c->clip_time = h.clip_time;
            c->way.clear();
            c->next = 0;
        }
    }
    stall_timer_ += dt;
    if (stall_timer_ >= kRestockTick) {
        stall_timer_ = 0;
        restock();
    }
}

// Ein Stall bleibt nie leer (0x5375C0): ist das Pferd fort, tot oder nicht mehr feil und 500 vom Platz entfernt, steht
// dort ein neues. Stufe nach dem Helden (vereinfacht, 0x537270 liest dazu die Sektorstufen).
void Horses::restock() {
    if (!s_.has_character()) return;
    for (Stall& st : stalls_) {
        const Creature* trader = creature(st.trader);
        if (!trader || trader->dead) continue;
        const Creature* horse = creature(st.horse);
        const bool gone = !horse || horse->dead;
        const bool left = horse && !for_sale(*horse) && std::hypot(horse->x - st.x, horse->y - st.y) >= kRestockFrom;
        if (!gone && !left) continue;
        if (!s_.store().loaded(unit_to_cell(st.x) >> 6, unit_to_cell(st.y) >> 6)) continue;
        Creature n;
        n.type = st.type;
        n.equipment = st.gear;
        n.origin = Origin::Script;
        n.flags_set = true;
        n.level = std::max(1, s_.character().level());
        n.x = st.x;
        n.y = st.y;
        n.home_x = st.x;
        n.home_y = st.y;
        n.floor = n.home_floor = st.floor;
        n.dir_x = horse ? horse->dir_x : 1;
        n.dir_y = horse ? horse->dir_y : 1;
        Creature& added = s_.population().add_creature(std::move(n));
        HorseInfo& i = info_[added.id];
        i.cls = st.cls;
        i.trader = st.trader;
        i.stamp = (trader->flags & 0x4000u) ? kStampStableGuard : kStampStable;
        st.horse = added.id;
        st.level = added.level;
    }
}

void Horses::restore_riding(uint32_t horse_id) {
    Creature* c = creature(horse_id);
    if (!c) return;
    HorseInfo& i = info_[horse_id];
    i.owned = true;
    i.stamp = 0;
    own_ = horse_id;
    mount_ = horse_id;
    set_rider(true, c);
}

bool Horses::restore_original_mount(int32_t type) {
    if (type <= 0 || s_.types().get(type).creature_class != rules::kHorseCreatureClass) return false;
    const Hero& h = s_.game().hero();
    Creature c;
    c.type = type;
    c.origin = Origin::Script;
    c.flags_set = true;
    c.level = 1;
    c.x = c.home_x = h.x;
    c.y = c.home_y = h.y;
    c.floor = c.home_floor = h.floor;
    c.dir_x = h.dir_x;
    c.dir_y = h.dir_y;
    const uint32_t id = s_.population().add_creature(std::move(c)).id;
    restore_riding(id);
    return true;
}

void Horses::reset() {
    if (riding()) set_rider(false, nullptr);
    info_.clear();
    stalls_.clear();
    own_ = mount_ = 0;
    stall_timer_ = 0;
}

}  // namespace sacred::game
