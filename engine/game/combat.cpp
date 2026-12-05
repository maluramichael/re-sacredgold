#include "game/combat.h"

#include <algorithm>
#include <cmath>

#include "game/actor_ai.h"
#include "game/actors.h"
#include "game/game.h"
#include "game/ground_items.h"
#include "game/path.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "rules/item_rules.h"

namespace sacred::game {
namespace {

// Takte (docs/re/ai.md "The world's tick", "Dormant and awake"): Entscheidungen alle 0,1 s, der Held sieht sich
// alle 0,3 s um (0x547070).
constexpr double kTick = 0.1;
constexpr double kLook = 0.3;
// Wecken (ai.md "Dormant and awake"): feindliche Kreaturen mit Bit 0 bis 800, solange der Held läuft bis 400;
// wach bis 1.500 entlang x und 1.000 entlang y (0x542B20). Angriff auf ein Ziel bis 800 mit Sichtlinie
// (fight.md "Who fights", 0x4FCC80).
constexpr double kWake = 800.0, kWakeMoving = 400.0;
constexpr double kAwakeX = 1500.0, kAwakeY = 1000.0;
// Aufgeben (fight.md "Melee: the AI's state 4"): Ziel weiter als 2.000. Leine (0x4E4023): über 5.000 von zu
// Hause (die Bedingungen der Leine bei 2.500 sind nicht nachgebaut).
constexpr double kGiveUp = 2000.0;
constexpr double kLeash = 5000.0;
// Lauf statt Gang beim Herankommen in 7 von 11 Fällen (fight.md "Melee: the AI's state 4").
constexpr int kRunOf = 7, kRunIn = 11;
// Flucht (fight.md, ai.md): bei höchstens einem Drittel des Lebens, Ziel näher als 199, kein Boss, einmal je
// Kampf, in einem von acht Takten, solange das Ziel nicht zuschlägt; flieht 700.
constexpr double kFleeRange = 199.0, kFleeDistance = 700.0;
// Leichen (fight.md "The bodies' end", DETAILLEVEL 2): verschwinden nach 20 s.
constexpr double kCorpseVanish = 20.0;
// Held tot (fight.md "The hero's death"): liegt 5 s (gesehen 4,8 s), dann an seinen Heimatpunkt mit vollem Leben.
constexpr double kHeroLie = 5.0;
// Regeneration (fight.md "Health", 0x562730): Kampfhaltung (RegInFight) mit einem Feind bis 350, RegEnemyNear bis
// 1.000, sonst RegNoEnemy; Kreaturen immer RegInFight.
constexpr double kStanceRange = 350.0, kEnemyNear = 1000.0;
// Trefferbewegung (fight.md "The struck creature's hit clip"): Platz 175, Tempo 3,0, im Original nach 0,496 s
// (Seraphim) bzw. 0,483 s (Goblinkrieger) zu Ende.
constexpr double kHitClipRate = 3.0;
// Lebensring (fight.md "The health rings"): 7 s nach einem Schlag des Helden.
constexpr double kRingShow = 7.0;
// Trefferprobe beim Zuschlagen (fight.md "Melee"): Ziel innerhalb 3 R, am Helden des Spielers 1,5 R
// (Grundlage R als Hypothese der Quelle).
constexpr double kHitReachCreature = 3.0, kHitReachHero = 1.5;
// Stimme getroffen: CRITICALHIT, wenn das Ziel unter 26 % Leben hat (sound.md "The fight's sounds").
constexpr double kCriticalVoice = 0.26;

bool hostile_mode(const Creature& c) { return c.hostile || (c.flags & 1u) != 0; }
bool wild_animal(const Creature& c) { return !c.dialog && (c.flags & (0x40u | 0x80u)) != 0; }

double dist(double ax, double ay, double bx, double by) {
    const double dx = ax - bx, dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

// Heldenstimmen (sound.md "The fight's sounds"): je Klasse zwei Profile, das Original wählt eines zufällig; hier
// das erste (vermutet ausreichend).
uint32_t hero_voice(int hero_class) {
    switch (hero_class) {
    case 1: return 1008;
    case 2: return 1002;
    case 3: return 1006;
    case 4: return 1000;
    case 5: return 1004;
    case 6: return 1010;
    case 7: return 1012;
    case 8: return 1013;
    case 9: return 1015;
    default: return 0;
    }
}

}  // namespace

// Größen der Typen für die Reichweite (fight.md, Liste zu 0x4DBC60, dort zweimal am Code gelesen); alle anderen
// 130. Daten aus der Quelle, kein Code.
int Combat::type_size(int32_t t, bool armed) {
    auto in = [t](int a, int b) { return t >= a && t <= b; };
    if (t == 5 || t == 6 || t == 333) return 70;
    if (t == 4 || in(274, 303)) return armed ? 110 : 80;
    if (t == 1 || in(32, 34) || t == 38 || t == 45 || in(48, 51) || t == 192 || t == 316 || t == 699) return 100;
    if (t == 259) return 110;
    if (t == 2 || t == 37 || t == 44 || t == 182 || t == 188 || t == 194 || t == 260 || t == 307 || t == 308 ||
        t == 315 || t == 322 || t == 670 || t == 671 || t == 689 || t == 690)
        return 120;
    if (t == 190 || t == 193 || t == 348) return 170;
    if (t == 187 || in(202, 208) || in(253, 255) || t == 344 || in(350, 352) || t == 359) return 200;
    if (t == 183) return 300;
    if (t == 55) return 420;
    if (t == 52 || t == 74 || t == 88 || in(100, 103)) return 480;
    return 130;
}

Combat::Combat(GameSession& s, uint32_t seed) : s_(s), random_(seed) {
    const GameData& g = s_.data();
    balance_ = rules::Balance(g.balance);
    loot_ = rules::LootTables(g);
    difficulty_ = rules::Difficulty(std::clamp(s_.config().hero.difficulty, 0, 4));
    home_ = s_.start_cell();
    const uint32_t cls = s_.hero_setup().hero_class;
    const CreatureRecord* rec = g.creatures.find(cls);
    const HeroTemplate* tpl = nullptr;
    for (const HeroTemplate& t : g.heroes)
        if (t.stats.hero_class == cls) tpl = &t;
    if (rec && tpl) {
        hero_.sheet = rules::sheet_from_template(*tpl, *rec);
        // Heiltränke im Rucksack der Vorlage (Zähler, bis das Paket hud das Inventar führt).
        for (const BackpackCell& cell : tpl->backpack.cells)
            if (rules::healing_potion_size(cell.type) >= 0) hero_.potions.push_back(cell.type);
    } else {
        hero_.sheet.hero_class = int(cls);
    }
    hero_.level = (std::max)(1, hero_.sheet.level);
    hero_.experience = hero_.sheet.experience;
    hero_.gold = hero_.sheet.gold;
    // Waffe: rechte Hand, sonst linke (kein Schild); Klasse = Waffenart (0x546F80, 14 zählt als 12).
    uint32_t w = hero_.sheet.equipment_types[rules::kRightHand];
    if (!w) {
        const uint32_t l = hero_.sheet.equipment_types[rules::kLeftHand];
        if (l && l < g.items.size() && g.items[l].category() != rules::cat::Shield) w = l;
    }
    hero_.weapon_type = w;
    if (w) {
        const WeaponRecord* wr = g.weapons.find(w);
        hero_.weapon_class = wr ? int(wr->weapon_kind) : 0;
        if (hero_.weapon_class == 14) hero_.weapon_class = 12;
        const uint32_t p = w < g.items.size() ? g.items[w].sound_profile() : 0;
        hero_.weapon_profile = p ? p : 502;
    }
    hero_.voice = hero_voice(int(cls));
    recompute_hero(true);
}

void Combat::recompute_hero(bool refill) {
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(hero_.sheet.hero_class));
    hero_.sheet.level = hero_.level;
    hero_.sheet.stats.level = hero_.level;
    if (rec) hero_.block = rules::compute_hero_block(balance_, *rec, rules::hero_input(hero_.sheet));
    if (hero_.block.max_health <= 0) hero_.block.max_health = 100;
    if (refill) {
        hero_.health = hero_.block.max_health;
        hero_.knockdown = rules::KnockdownState();
    } else {
        hero_.health = (std::min)(hero_.health, hero_.block.max_health);
    }
}

void Combat::index_creatures() {
    index_.clear();
    const std::vector<Creature>& cs = s_.population().creatures();
    for (size_t i = 0; i < cs.size(); ++i)
        if (!cs[i].gone) index_[cs[i].id] = i;
}

Creature* Combat::creature(uint32_t id) {
    auto it = index_.find(id);
    if (it == index_.end()) return nullptr;
    std::vector<Creature>& cs = s_.population().creatures();
    if (it->second >= cs.size() || cs[it->second].id != id || cs[it->second].gone) return nullptr;
    return &cs[it->second];
}

const Creature* Combat::creature(uint32_t id) const {
    auto it = index_.find(id);
    if (it == index_.end()) return nullptr;
    const std::vector<Creature>& cs = s_.population().creatures();
    if (it->second >= cs.size() || cs[it->second].id != id || cs[it->second].gone) return nullptr;
    return &cs[it->second];
}

MotionTiming Combat::timing(int32_t type, FightMotion kind, int weapon_class, int variant) const {
    if (motions_) {
        MotionTiming t = motions_(type, kind, weapon_class, variant);
        if (t.valid && t.duration > 0.01) return t;
    }
    MotionTiming t;  // Vorgaben ohne Modell (vermutet)
    t.duration = kind == FightMotion::Death ? 1.5 : kind == FightMotion::Hit ? 1.5 : kind == FightMotion::Run ? 0.8 : 1.0;
    return t;
}

const CreatureFight* Combat::fight(uint32_t id) const {
    auto it = fights_.find(id);
    return it == fights_.end() ? nullptr : &it->second;
}

CreatureFight* Combat::ensure(uint32_t id) {
    auto it = fights_.find(id);
    if (it != fights_.end()) return &it->second;
    if (index_.empty()) index_creatures();
    Creature* c = creature(id);
    if (!c) return nullptr;
    const GameData& g = s_.data();
    const CreatureRecord* rec = g.creatures.find(uint32_t(c->type));
    CreatureFight f;
    f.id = id;
    f.hostile = hostile_mode(*c);
    f.attackable = rec != nullptr && (f.hostile || wild_animal(*c));
    // Stufe nach den Spawnwerten des Sektors (SpawnValues, docs/module-flow.md; CreateNPC ohne Marke 0x482510:
    // rules::spawn_level); ohne Werte Stufe 1 (vermutet).
    const auto& sv = s_.host().spawn_values();
    auto v = sv.find(c->sector_y() * 100 + c->sector_x());
    if (v != sv.end() && v->second.set && v->second.highest > 0)
        f.level = rules::spawn_level(balance_, random_, hero_.level, v->second.lowest, v->second.highest, difficulty_);
    f.level = (std::max)(1, f.level);
    const bool champion = f.hostile && rec && rules::roll_champion(balance_, random_);
    if (rec) f.block = rules::compute_creature_block(balance_, *rec, f.level, difficulty_, false, champion);
    f.health = (std::max)(1, f.block.max_health);
    const uint32_t p = uint32_t(c->type) < g.items.size() ? g.items[size_t(c->type)].sound_profile() : 0;
    f.voice = p >= 1000 ? p : 0;  // Items.pak +0x24 als Stimme (vermutet, das Original nimmt eine Tabelle 0x68BBD0)
    f.size = type_size(c->type, false);
    return &fights_.emplace(id, f).first->second;
}

int Combat::reach_to(uint32_t creature_id) const {
    const Creature* c = creature(creature_id);
    const int a = type_size(int32_t(s_.hero_setup().hero_class), hero_.weapon_type != 0);
    const int b = c ? type_size(c->type, false) : 130;
    return (a + b) / 2;
}

bool Combat::sees(const Creature& c) const {
    const Hero& h = s_.game().hero();
    return straight_line(s_.terrain(), CellPos{c.cell_x(), c.cell_y(), c.floor}, CellPos{h.cell_x(), h.cell_y(), -1},
                         nullptr);
}

int Combat::weapon_woosh_profile(int weapon_class) const {
    // sound.md "The fight's sounds" (0x4EA6FD): WOOSH nach Klasse 0/5 503, 1/2/8 500, 3 509, 4 505, 6 504, 9/10 506.
    switch (weapon_class) {
    case 1: case 2: case 8: return 500;
    case 3: return 509;
    case 4: return 505;
    case 6: return 504;
    case 9: case 10: return 506;
    default: return 503;
    }
}

void Combat::emit(CombatEvent::Kind k, uint32_t actor, uint32_t target, int amount, double x, double y, int floor,
                  uint32_t profile, int group) {
    CombatEvent e;
    e.kind = k;
    e.actor = actor;
    e.target = target;
    e.amount = amount;
    e.x = x;
    e.y = y;
    e.floor = floor;
    e.profile = profile;
    e.group = group;
    events_.push_back(e);
}

std::vector<CombatEvent> Combat::take_events() {
    std::vector<CombatEvent> out;
    out.swap(events_);
    return out;
}

// ---- Befehle -----------------------------------------------------------------------------------------------

uint32_t Combat::enemy_at(const View& v, double sx, double sy) {
    if (index_.empty()) index_creatures();
    Terrain& t = s_.terrain();
    const int hero_floor = s_.game().hero().floor;
    uint32_t best = 0;
    double best_d = 1e18;
    for (const Creature& c : s_.population().creatures()) {
        if (c.gone || c.floor != hero_floor) continue;
        if (!hostile_mode(c) && !wild_animal(c)) continue;
        const CreatureFight* f = fight(c.id);
        if (f && (f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead)) continue;
        if (!s_.store().loaded(c.sector_x(), c.sector_y())) continue;
        // Körper als Rechteck über dem Fußpunkt: Breite 0,7 und Höhe 1,2 der Größe in Modelleinheiten (eigene
        // Festlegung; das Original prüft gegen das gezeichnete Modell, nicht nachgebaut).
        const double size = type_size(c.type, false);
        const double fx = v.screen_x(units_to_px_x(c.x, c.y));
        const double foot = v.screen_y(units_to_px_y(c.x, c.y)) -
                            t.stand_height(c.x, c.y, c.floor) * kModelPixels * kViewCos * v.zoom;
        const double half_w = (std::max)(18.0, 0.35 * size * kModelPixels * v.zoom);
        const double h = (std::max)(50.0, 1.2 * size) * kModelPixels * kViewCos * v.zoom;
        if (sx < fx - half_w || sx > fx + half_w || sy > foot + 12 * v.zoom || sy < foot - h) continue;
        const double cy = foot - h * 0.5;
        const double d = (sx - fx) * (sx - fx) + (sy - cy) * (sy - cy);
        if (d < best_d) {
            best_d = d;
            best = c.id;
        }
    }
    return best;
}

bool Combat::attack(uint32_t id) {
    if (hero_dead()) return false;
    CreatureFight* f = ensure(id);
    if (!f || !f->attackable || f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead)
        return false;
    // fight.md "The hero's attack": ein Klick gibt einen Schlag, gehalten schlägt der Held weiter; ein Klick während
    // eines Schlags wartet ihn ab.
    if (hero_.target != id) hero_.until_dead = false;
    hero_.target = id;
    if (hero_.strikes_left < 1) hero_.strikes_left = 1;
    if (hero_.phase == HeroFight::Phase::Idle) {
        hero_.phase = HeroFight::Phase::Approach;
        hero_.phase_time = 0;
        hero_.repath = 0;
    }
    return true;
}

bool Combat::attack_until_dead(uint32_t id) {
    if (!attack(id)) return false;
    hero_.until_dead = true;
    return true;
}

void Combat::cancel() {
    if (hero_dead()) return;
    hero_.target = 0;
    hero_.strikes_left = 0;
    hero_.until_dead = false;
    if (hero_.phase == HeroFight::Phase::Approach) hero_.phase = HeroFight::Phase::Idle;
}

uint32_t Combat::nearest_enemy(double radius) const {
    const Hero& h = s_.game().hero();
    uint32_t best = 0;
    double best_d = radius;
    for (const Creature& c : s_.population().creatures()) {
        if (c.gone || c.floor != h.floor || (!hostile_mode(c) && !wild_animal(c))) continue;
        const CreatureFight* f = fight(c.id);
        if (f && (f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead)) continue;
        if (s_.data().creatures.find(uint32_t(c.type)) == nullptr) continue;
        const double d = dist(c.x, c.y, h.x, h.y);
        if (d < best_d) {
            best_d = d;
            best = c.id;
        }
    }
    return best;
}

bool Combat::drink_potion() {
    if (hero_dead() || hero_.potions.empty()) return false;
    const int max = hero_.block.max_health;
    if (hero_.health >= max) return false;
    // inventory.md §7: der Trank mit der kleinsten Schwelle über dem fehlenden Leben in Prozent; ohne einen solchen
    // der stärkste (vermutet).
    const double missing = 100.0 * double(max - hero_.health) / double(max);
    size_t pick = hero_.potions.size(), strongest = 0;
    int pick_pct = 1 << 30, strongest_pct = -1;
    for (size_t i = 0; i < hero_.potions.size(); ++i) {
        const int sz = rules::healing_potion_size(hero_.potions[i]);
        if (sz < 0) continue;
        const int pct = rules::healing_percent(balance_, rules::PotionSize(sz), difficulty_);
        if (pct >= missing && pct < pick_pct) {
            pick_pct = pct;
            pick = i;
        }
        if (pct > strongest_pct) {
            strongest_pct = pct;
            strongest = i;
        }
    }
    if (pick == hero_.potions.size()) pick = strongest;
    const int sz = rules::healing_potion_size(hero_.potions[pick]);
    if (sz < 0) return false;
    bool used = false;
    const int before = hero_.health;
    hero_.health = rules::drink_healing(balance_, rules::PotionSize(sz), difficulty_, hero_.health, max, &used);
    if (!used) return false;
    if (hero_.health >= max) hero_.knockdown = rules::KnockdownState();
    hero_.potions.erase(hero_.potions.begin() + std::ptrdiff_t(pick));
    ++stats_.potions;
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::Potion, 0, 0, hero_.health - before, h.x, h.y, h.floor);
    return true;
}

void Combat::add_experience(uint32_t xp) {
    hero_.experience = rules::clamp_experience(uint64_t(hero_.experience) + xp);
    level_check();
}

void Combat::level_check() {
    const int target = rules::level_for_experience(hero_.experience);
    bool up = false;
    while (hero_.level < target) {
        ++hero_.level;
        // 0x57E160: ein Attributpunkt, ceil(n/2) Fertigkeitspunkte bei n Fertigkeiten.
        hero_.attribute_points += 1;
        hero_.skill_points += rules::skill_points_for_level(int(hero_.sheet.skills.size()));
        up = true;
    }
    if (!up) return;
    // fight.md "The hero's levels" (0x564D60): Werte neu, Leben auf das neue Höchstleben.
    recompute_hero(true);
    ++stats_.level_ups;
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::LevelUp, 0, 0, hero_.level, h.x, h.y, h.floor);
}

// ---- Posen ---------------------------------------------------------------------------------------------------

FightPose Combat::hero_pose() const {
    FightPose p;
    p.weapon_class = hero_.weapon_class;
    switch (hero_.phase) {
    case HeroFight::Phase::Strike:
        p.action = FightPose::Action::Attack;
        p.time = hero_.phase_time * hero_.strike_rate;
        break;
    case HeroFight::Phase::Dying:
        p.action = FightPose::Action::Dying;
        p.variant = hero_.death_slot;
        p.time = (std::min)(hero_.phase_time * s_.types().clip_rate(), hero_.death_len - 0.005);
        break;
    case HeroFight::Phase::Dead:
        p.action = FightPose::Action::Dead;
        p.variant = hero_.death_slot;
        p.time = (std::max)(0.0, hero_.death_len - 0.005);
        break;
    default:
        if (hero_.hit_clip >= 0) {
            p.action = FightPose::Action::Hit;
            p.time = hero_.hit_clip * kHitClipRate;
        } else if (hero_.target && s_.game().hero().gait == Gait::Stand) {
            p.action = FightPose::Action::Stance;
            p.time = hero_.phase_time * s_.types().clip_rate();
        }
        break;
    }
    return p;
}

FightPose Combat::pose(uint32_t id) const {
    FightPose p;
    const CreatureFight* f = fight(id);
    if (!f) return p;
    const Creature* c = creature(id);
    switch (f->phase) {
    case CreatureFight::Phase::Strike:
        p.action = FightPose::Action::Attack;
        p.time = f->phase_time * f->strike_rate;
        break;
    case CreatureFight::Phase::Dying:
        p.action = FightPose::Action::Dying;
        p.variant = f->death_slot;
        p.time = (std::min)(f->phase_time * s_.types().clip_rate(), f->death_len - 0.005);
        break;
    case CreatureFight::Phase::Dead:
        p.action = FightPose::Action::Dead;
        p.variant = f->death_slot;
        p.time = (std::max)(0.0, f->death_len - 0.005);
        break;
    default:
        if (f->hit_clip >= 0) {
            p.action = FightPose::Action::Hit;
            p.time = f->hit_clip * kHitClipRate;
        } else if (f->phase == CreatureFight::Phase::Engaged && c && !c->moving()) {
            p.action = FightPose::Action::Stance;
            p.time = f->phase_time * s_.types().clip_rate();
        }
        break;
    }
    return p;
}

// ---- Takt ----------------------------------------------------------------------------------------------------

void Combat::update(double dt) {
    time_ += dt;
    index_creatures();
    tick_acc_ += dt;
    look_acc_ += dt;
    const bool tick = tick_acc_ >= kTick;
    if (tick) tick_acc_ = std::fmod(tick_acc_, kTick);
    const bool look = look_acc_ >= kLook;
    if (look) look_acc_ = std::fmod(look_acc_, kLook);

    update_hero(dt);

    const Hero& h = s_.game().hero();
    const bool hero_moving = h.gait != Gait::Stand;
    std::vector<Creature>& cs = s_.population().creatures();
    for (Creature& c : cs) {
        if (c.gone) continue;
        auto it = fights_.find(c.id);
        CreatureFight* f = it == fights_.end() ? nullptr : &it->second;
        if (!f || f->phase == CreatureFight::Phase::Idle) {
            // Wecken beim Umsehen des Helden: feindlich, wach, nah, Kampftest, Sichtlinie.
            const bool wake = look && !hero_dead() && hostile_mode(c) && c.floor == h.floor &&
                              std::fabs(c.x - h.x) <= kAwakeX && std::fabs(c.y - h.y) <= kAwakeY &&
                              s_.store().loaded(c.sector_x(), c.sector_y()) &&
                              dist(c.x, c.y, h.x, h.y) <= (hero_moving ? kWakeMoving : kWake) &&
                              s_.data().creatures.find(uint32_t(c.type)) != nullptr;
            if (wake) {
                if (!f) f = ensure(c.id);
                const rules::DifficultyRules dr = rules::difficulty_rules(balance_, difficulty_);
                const int bronze = f ? rules::bronze_level(f->level, dr.off_level_proz, dr.base_off_level) : 1;
                if (f && (f->block.champion || f->block.boss || rules::creature_engages(balance_, bronze, hero_.level)) &&
                    sees(c)) {
                    f->phase = CreatureFight::Phase::Engaged;
                    f->phase_time = 0;
                    f->fled = false;
                    c.fighting = true;
                    ++stats_.engagements;
                }
            }
            if (!f) continue;
        }
        update_creature(c, *f, dt, tick, look);
    }
    // Kampfzustände entfernter Kreaturen (Sektor verlassen, Leiche verschwunden) löschen.
    for (auto it = fights_.begin(); it != fights_.end();) {
        if (index_.find(it->first) == index_.end()) {
            if (hero_.target == it->first) cancel();
            it = fights_.erase(it);
        } else {
            ++it;
        }
    }
    for (DamageNumber& n : numbers_) n.age += dt;
    numbers_.erase(std::remove_if(numbers_.begin(), numbers_.end(),
                                  [](const DamageNumber& n) { return n.age > DamageNumber::kLife; }),
                   numbers_.end());
    if (tick) world_tick();
    footsteps(dt);
}

void Combat::world_tick() {
    // Regeneration (rules::RegenAccumulator, 0x562730) je Takt der Welt.
    const Hero& h = s_.game().hero();
    if (!hero_dead()) {
        double nearest = 1e18;
        for (const auto& kv : fights_) {
            const CreatureFight& f = kv.second;
            if (!f.hostile || f.phase == CreatureFight::Phase::Dying || f.phase == CreatureFight::Phase::Dead) continue;
            const Creature* c = creature(kv.first);
            if (c) nearest = (std::min)(nearest, dist(c->x, c->y, h.x, h.y));
        }
        // Wache feindliche Kreaturen ohne Kampfzustand zählen für "Feind nah" mit.
        if (nearest > kEnemyNear)
            for (const Creature& c : s_.population().creatures())
                if (!c.gone && hostile_mode(c) && std::fabs(c.x - h.x) < kEnemyNear && std::fabs(c.y - h.y) < kEnemyNear) {
                    const CreatureFight* f = fight(c.id);
                    if (f && (f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead))
                        continue;
                    nearest = (std::min)(nearest, dist(c.x, c.y, h.x, h.y));
                }
        rules::RegenSituation sit = rules::RegenSituation::NoEnemy;
        if (nearest <= kStanceRange || time_ < hero_.fight_until) sit = rules::RegenSituation::InFight;
        else if (nearest <= kEnemyNear) sit = rules::RegenSituation::EnemyNear;
        float factor = 1.0f;
        for (const rules::SkillSlot& sk : hero_.sheet.skills)
            if (sk.id == 10 && sk.level > 0)
                factor = 1.0f + rules::skill_curve(balance_.curve(rules::bal::HP_VW), sk.level) * 0.01f;
        const int value = rules::regeneration_value(hero_.block.attributes[rules::kPhysRegen], factor);
        const int gain = hero_.regen.tick(value, rules::regeneration_rate(balance_, sit), float(kTick), hero_.health,
                                          hero_.block.max_health);
        hero_.health = (std::min)(hero_.block.max_health, hero_.health + gain);
        if (hero_.health >= hero_.block.max_health) hero_.knockdown = rules::KnockdownState();
    }
    for (auto& kv : fights_) {
        CreatureFight& f = kv.second;
        if (f.phase == CreatureFight::Phase::Dying || f.phase == CreatureFight::Phase::Dead) continue;
        const int value = rules::regeneration_value(f.block.attributes[rules::kPhysRegen], 1.0f, difficulty_, f.hostile);
        const int gain = f.regen.tick(value, rules::regeneration_rate(balance_, rules::RegenSituation::InFight),
                                      float(kTick), f.health, f.block.max_health);
        f.health = (std::min)(f.block.max_health, f.health + gain);
    }
}

void Combat::face_hero_to(double x, double y) {
    const Hero& h = s_.game().hero();
    s_.game().face(x - h.x, y - h.y);
}

void Combat::update_hero(double dt) {
    Game& g = s_.game();
    const Hero& h = g.hero();
    hero_.phase_time += dt;
    if (hero_.hit_clip >= 0) {
        hero_.hit_clip += dt;
        if (hero_.hit_clip * kHitClipRate >= timing(int32_t(s_.hero_setup().hero_class), FightMotion::Hit, 0, 0).duration)
            hero_.hit_clip = -1;
    }
    if (hero_.phase == HeroFight::Phase::Dying) {
        if (hero_.phase_time * s_.types().clip_rate() >= hero_.death_len) hero_.phase = HeroFight::Phase::Dead;
    }
    if (hero_dead()) {
        if (hero_.phase_time >= kHeroLie) respawn();  // phase_time zählt ab dem Tod
        return;
    }
    if (!hero_.target) {
        if (hero_.phase != HeroFight::Phase::Strike) hero_.phase = HeroFight::Phase::Idle;
    }
    Creature* t = hero_.target ? creature(hero_.target) : nullptr;
    CreatureFight* f = t ? ensure(hero_.target) : nullptr;
    const bool target_alive = t && f && f->phase != CreatureFight::Phase::Dying && f->phase != CreatureFight::Phase::Dead;

    if (hero_.phase == HeroFight::Phase::Strike) {
        if (!hero_.hits_done && hero_.phase_time >= hero_.hit_at) {
            hero_.hits_done = 1;
            if (target_alive) hero_land_hit(*t);
        }
        if (hero_.hits_done == 1 && hero_.second_hit_at > 0 && hero_.phase_time >= hero_.second_hit_at) {
            hero_.hits_done = 2;
            if (target_alive) hero_land_hit(*t);
        }
        if (hero_.phase_time >= hero_.strike_len) {
            hero_.phase = HeroFight::Phase::Idle;
            hero_.phase_time = 0;
            const bool again = target_alive && (hero_.held || hero_.until_dead || hero_.strikes_left > 0);
            if (!again) {
                hero_.target = 0;
                hero_.until_dead = false;
                hero_.strikes_left = 0;
                return;
            }
            hero_.phase = HeroFight::Phase::Approach;
        } else {
            return;
        }
    }
    if (!hero_.target) return;
    if (!target_alive) {
        hero_.target = 0;
        hero_.until_dead = false;
        hero_.strikes_left = 0;
        hero_.phase = HeroFight::Phase::Idle;
        return;
    }
    if (hero_.phase == HeroFight::Phase::Idle) {
        if (!(hero_.held || hero_.until_dead || hero_.strikes_left > 0)) return;
        hero_.phase = HeroFight::Phase::Approach;
    }
    // Herankommen: Band bis R + 45 (fight.md "The hero's attack").
    const double d = dist(t->x, t->y, h.x, h.y);
    const double band = reach_to(t->id) + 45.0;
    if (d > band || t->floor != h.floor) {
        hero_.repath -= dt;
        if (hero_.repath <= 0 || h.gait == Gait::Stand) {
            hero_.repath = 0.3;
            if (!g.walk_to(t->x, t->y, t->floor)) {
                cancel();
                return;
            }
        }
        return;
    }
    g.stop();
    face_hero_to(t->x, t->y);
    hero_start_strike(*t);
}

void Combat::hero_start_strike(Creature& target) {
    const MotionTiming m = timing(int32_t(s_.hero_setup().hero_class), FightMotion::Attack, hero_.weapon_class, 0);
    // Tempo der Schlagbewegung (0x584FE0, 0x4E5229): Angriffstempo / 100 * Kette 1,0 * GameSpeed * Eigenfaktor.
    hero_.strike_rate = rules::attack_clip_rate(balance_, hero_.block.attack_speed, 1.0f, m.speed > 0 ? m.speed : 1.0f);
    if (hero_.strike_rate <= 0.01) hero_.strike_rate = 1.0;
    hero_.strike_len = m.duration / hero_.strike_rate;
    hero_.hit_at = double(m.hit > 0 ? m.hit : 0.5f) * hero_.strike_len;
    hero_.second_hit_at = -1;  // zweiter Treffer nur mit zweitem Zeitpunkt (der Held: Klasse der Helden)
    hero_.hits_done = 0;
    hero_.phase = HeroFight::Phase::Strike;
    hero_.phase_time = 0;
    if (hero_.strikes_left > 0) --hero_.strikes_left;
    hero_.fight_until = time_ + 2.0;
    ++stats_.hero_strikes;
    const Hero& h = s_.game().hero();
    (void)target;
    emit(CombatEvent::Kind::Swing, 0, target.id, 0, h.x, h.y, h.floor);
}

void Combat::hero_land_hit(Creature& c) {
    CreatureFight* f = ensure(c.id);
    if (!f) return;
    const Hero& h = s_.game().hero();
    const double d = dist(c.x, c.y, h.x, h.y);
    const int r = reach_to(c.id);
    if (d > kHitReachCreature * r) return;  // außer Reichweite: dieser Schlag trifft nichts
    emit(CombatEvent::Kind::Woosh, 0, c.id, 0, c.x, c.y, c.floor, uint32_t(weapon_woosh_profile(hero_.weapon_class)), 5);
    rules::StrikeContext ctx;
    ctx.difficulty = difficulty_;
    ctx.attacker_player = true;
    const rules::StrikeResult res = rules::resolve_strike(balance_, random_, hero_.block, f->block, ctx);
    f->ring = time_ + kRingShow;
    hero_.fight_until = time_ + 2.0;
    if (f->hostile && f->phase == CreatureFight::Phase::Idle) {
        f->phase = CreatureFight::Phase::Engaged;
        f->phase_time = 0;
        c.fighting = true;
        ++stats_.engagements;
    }
    if (!res.hit) {
        emit(CombatEvent::Kind::Parade, 0, c.id, 0, c.x, c.y, c.floor, hero_.weapon_profile, 2);
        return;
    }
    ++stats_.hero_hits;
    stats_.damage_dealt += res.damage;
    f->health -= res.damage;
    DamageNumber n;
    n.x = c.x;
    n.y = c.y;
    n.height = s_.terrain().stand_height(c.x, c.y, c.floor);
    n.floor = c.floor;
    n.value = res.damage;
    n.by_hero = true;
    numbers_.push_back(n);
    emit(CombatEvent::Kind::Hit, 0, c.id, res.damage, c.x, c.y, c.floor, hero_.weapon_profile, 1);
    if (f->health <= 0) {
        kill(c, *f);
        return;
    }
    const bool low = double(f->health) < kCriticalVoice * double(f->block.max_health);
    if (f->voice) emit(CombatEvent::Kind::Hit, 0, c.id, 0, c.x, c.y, c.floor, f->voice, low ? 3 : 2);
    if (f->phase != CreatureFight::Phase::Strike) f->hit_clip = 0;
}

void Combat::kill(Creature& c, CreatureFight& f) {
    f.health = 0;
    f.phase = CreatureFight::Phase::Dying;
    f.phase_time = 0;
    f.hit_clip = -1;
    c.fighting = true;
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
    // Todesbewegung (fight.md "The bodies' end"): 174 bei rand() % 100 + 1 >= 20, sonst 173; 228 in fünf von sechs
    // Würfen, wenn das Modell sie hat.
    f.death_slot = (random_.next() % 100 + 1) >= 20 ? 174 : 173;
    const MotionTiming dying = timing(c.type, FightMotion::Death, 0, 228);
    if (dying.valid && random_.next() % 6 != 0) f.death_slot = 228;
    f.death_len = timing(c.type, FightMotion::Death, 0, f.death_slot).duration;
    ++stats_.kills;
    if (f.voice) emit(CombatEvent::Kind::Death, 0, c.id, 0, c.x, c.y, c.floor, f.voice, 7);
    else emit(CombatEvent::Kind::Death, 0, c.id, 0, c.x, c.y, c.floor);
    if (hero_.target == c.id) {
        hero_.target = 0;
        hero_.until_dead = false;
        hero_.strikes_left = 0;
    }
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c.type));
    if (!rec) return;
    // Erfahrung (rules::kill_experience, 0x57D860).
    const rules::DifficultyRules dr = rules::difficulty_rules(balance_, difficulty_);
    rules::KillContext k;
    k.creature_level_bronze = rules::bronze_level(f.level, dr.off_level_proz, dr.base_off_level);
    k.hero_level = hero_.level;
    k.exp_a = rec->exp_a;
    k.exp_b = rec->exp_b;
    k.difficulty = difficulty_;
    k.boss = f.block.boss;
    k.champion = f.block.champion;
    const uint32_t xp = rules::kill_experience(balance_, k);
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::Experience, 0, c.id, int(xp), h.x, h.y, h.floor);
    add_experience(xp);
    // Beute (rules::roll_drops, 0x533BA8): Gegenstände an der Leiche (items.md "On the ground").
    rules::DropContext dc;
    dc.creature_type = uint32_t(c.type);
    dc.creature_class = rec->creature_class;
    dc.creature_level = f.level;
    dc.hero_level = hero_.level;
    dc.hero_class = hero_.sheet.hero_class;
    dc.exp_b = rec->exp_b;
    dc.boss = f.block.boss;
    dc.champion = f.block.champion;
    dc.difficulty = difficulty_;
    dc.player_kill = true;
    for (const rules::DropItem& d : rules::roll_drops(loot_, random_, dc)) {
        GroundItem gi;
        gi.kind = d.kind == rules::DropItem::Gold     ? GroundItem::Kind::Gold
                  : d.kind == rules::DropItem::Potion ? GroundItem::Kind::Potion
                                                      : GroundItem::Kind::Item;
        gi.type = d.type;
        gi.gold = uint32_t((std::max)(0, d.gold));
        gi.level = d.level;
        gi.quality_key = d.quality_key;
        gi.values = d.values;
        // Flug (items.md "On the ground"): (10 R(-75, 75), 10 R(-75, 75), 190); durch den Fehler des Originals
        // landet die Beute etwa eine Einheit neben der Leiche. Hier ein Hundertstel der Geschwindigkeit als
        // Versatz, damit mehrere Teile nicht deckungsgleich liegen (eigene Festlegung, höchstens 7,5 Einheiten).
        gi.x = c.x + random_.roll(0, 150) * 0.1 - 7.5;
        gi.y = c.y + random_.roll(0, 150) * 0.1 - 7.5;
        gi.floor = c.floor;
        gi.heading = double(random_.below(360));
        gi.dropped_at = time_;
        gi.from_creature = c.id;
        const GroundItem& placed = s_.ground_items().add(gi);
        ++stats_.drops;
        emit(CombatEvent::Kind::Loot, 0, c.id, int(placed.id), gi.x, gi.y, gi.floor);
    }
}

void Combat::hero_dies() {
    const Hero& h = s_.game().hero();
    hero_.health = 0;
    hero_.phase = HeroFight::Phase::Dying;
    hero_.phase_time = 0;
    hero_.hit_clip = -1;
    hero_.target = 0;
    hero_.strikes_left = 0;
    hero_.until_dead = false;
    hero_.fight_until = time_;
    hero_.death_slot = (random_.next() % 100 + 1) >= 20 ? 174 : 173;
    const int32_t ht = int32_t(s_.hero_setup().hero_class);
    if (timing(ht, FightMotion::Death, 0, 228).valid && random_.next() % 6 != 0) hero_.death_slot = 228;
    hero_.death_len = timing(ht, FightMotion::Death, 0, hero_.death_slot).duration;
    s_.game().stop();
    // Goldverlust (0x53E4A8): 1/20 Bronze .. 1/2 Niob.
    hero_.gold -= rules::death_gold_toll(hero_.gold, difficulty_);
    ++hero_.deaths;
    ++stats_.hero_deaths;
    emit(CombatEvent::Kind::HeroDeath, 0, 0, 0, h.x, h.y, h.floor, hero_.voice, 7);
    // Kreaturen lassen ab.
    for (auto& kv : fights_) {
        CreatureFight& f = kv.second;
        if (f.phase == CreatureFight::Phase::Engaged || f.phase == CreatureFight::Phase::Strike ||
            f.phase == CreatureFight::Phase::Flee) {
            f.phase = CreatureFight::Phase::Idle;
            if (Creature* c = creature(kv.first)) {
                c->fighting = false;
                c->way.clear();
                c->way_floor.clear();
                c->next = 0;
            }
        }
    }
}

void Combat::respawn() {
    // fight.md "The hero's death": an den Heimatpunkt (+0x2B9..+0x2C5, ohne Auferstehungssteine hier die Startzelle)
    // mit vollem Leben; Stufe, Erfahrung und Gegenstände bleiben.
    s_.game().place_hero(home_);
    hero_.phase = HeroFight::Phase::Idle;
    hero_.phase_time = 0;
    hero_.health = hero_.block.max_health;
    hero_.knockdown = rules::KnockdownState();
    hero_.regen = rules::RegenAccumulator();
    hero_.fight_until = 0;
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::Respawn, 0, 0, hero_.health, h.x, h.y, h.floor);
}

void Combat::update_creature(Creature& c, CreatureFight& f, double dt, bool tick, bool look) {
    (void)look;
    f.phase_time += dt;
    if (f.hit_clip >= 0) {
        f.hit_clip += dt;
        if (f.hit_clip * kHitClipRate >= timing(c.type, FightMotion::Hit, 0, 0).duration) f.hit_clip = -1;
    }
    switch (f.phase) {
    case CreatureFight::Phase::Dying:
        if (f.phase_time * s_.types().clip_rate() >= f.death_len) {
            f.phase = CreatureFight::Phase::Dead;
        }
        return;
    case CreatureFight::Phase::Dead:
        // Leiche verschwindet nach 20 s ab dem Tod (Todesbewegung eingerechnet).
        if (f.phase_time + f.death_len / s_.types().clip_rate() >= kCorpseVanish) c.gone = true;
        return;
    case CreatureFight::Phase::Idle:
        return;
    default: break;
    }
    const Hero& h = s_.game().hero();
    const double d = dist(c.x, c.y, h.x, h.y);
    const int r = reach_to(c.id);
    if (f.phase == CreatureFight::Phase::Strike) {
        if (!f.hit_done && f.phase_time >= f.hit_at) {
            f.hit_done = true;
            creature_land_hit(c, f);
            if (hero_dead()) return;
        }
        if (f.phase_time >= f.strike_len) {
            // Kette (fight.md "Melee"): Ziel lebt und steht näher als R + 30; gezeichnete Typen in einem von vier
            // Fällen (hier für alle, vermutet).
            const bool chain = !hero_dead() && d < r + 30.0 && (random_.next() & 3) == 0 && sees(c);
            if (chain) creature_start_strike(c, f, true);
            else {
                f.phase = CreatureFight::Phase::Engaged;
                f.phase_time = 0;
            }
        }
        return;
    }
    if (f.phase == CreatureFight::Phase::Flee) {
        if (!c.moving()) {
            f.phase = CreatureFight::Phase::Engaged;
            f.phase_time = 0;
        }
        return;
    }
    // Engaged: Entscheidungen auf dem Takt der Welt.
    if (!tick) return;
    const double home = dist(c.x, c.y, c.home_x, c.home_y);
    if (hero_dead() || d > kGiveUp || home > kLeash || c.floor != h.floor) {
        f.phase = CreatureFight::Phase::Idle;
        c.fighting = false;
        s_.brain().order_walk(c, c.home_x, c.home_y, Stride::Walk);
        return;
    }
    // Flucht.
    if (!f.fled && !f.block.boss && f.health * 3 <= f.block.max_health && d < kFleeRange &&
        hero_.phase != HeroFight::Phase::Strike && random_.next() % 8 == 0) {
        const double ax = (c.x - h.x) / (std::max)(d, 1.0), ay = (c.y - h.y) / (std::max)(d, 1.0);
        if (s_.brain().order_walk(c, c.x + ax * kFleeDistance, c.y + ay * kFleeDistance, Stride::Run)) {
            f.fled = true;
            f.phase = CreatureFight::Phase::Flee;
            f.phase_time = 0;
            ++stats_.flights;
            return;
        }
    }
    if (d > r + 15.0) {
        // Herankommen (fight.md "Places"): Ziel ist der Ort des Helden, neu, wenn er sich weiter als 20 bewegt hat.
        const bool moved = dist(f.order_x, f.order_y, h.x, h.y) > 20.0;
        if (!c.moving() || moved) {
            const Stride st = random_.next() % kRunIn < kRunOf ? Stride::Run : Stride::Walk;
            if (s_.brain().order_walk(c, h.x, h.y, st, !c.moving())) {
                f.order_x = h.x;
                f.order_y = h.y;
            }
        }
        // Am Rand des Bandes anhalten.
        return;
    }
    if (!sees(c)) return;
    creature_start_strike(c, f, false);
}

void Combat::creature_start_strike(Creature& c, CreatureFight& f, bool chained) {
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
    const Hero& h = s_.game().hero();
    const double dx = h.x - c.x, dy = h.y - c.y, l = std::sqrt(dx * dx + dy * dy);
    if (l > 1e-6) {
        c.dir_x = dx / l;
        c.dir_y = dy / l;
    }
    const MotionTiming m = timing(c.type, FightMotion::Attack, 0, 0);
    f.strike_rate = rules::attack_clip_rate(balance_, f.block.attack_speed, 1.0f, m.speed > 0 ? m.speed : 1.0f);
    if (f.strike_rate <= 0.01) f.strike_rate = 1.0;
    f.strike_len = m.duration / f.strike_rate;
    f.hit_at = double(m.hit > 0 ? m.hit : 0.5f) * f.strike_len;  // Kreaturen: ein Treffer je Schlag
    f.hit_done = false;
    f.chained = chained;
    f.phase = CreatureFight::Phase::Strike;
    f.phase_time = 0;
    f.hit_clip = -1;
    ++stats_.creature_strikes;
    // Stimme ATTACK nur bei einem Schlag ohne Kette (0x4E52D1).
    if (!chained && f.voice) emit(CombatEvent::Kind::Swing, c.id, 0, 0, c.x, c.y, c.floor, f.voice, 1);
}

void Combat::creature_land_hit(Creature& c, CreatureFight& f) {
    if (hero_dead()) return;
    const Hero& h = s_.game().hero();
    const double d = dist(c.x, c.y, h.x, h.y);
    const int r = reach_to(c.id);
    if (d > kHitReachHero * r) return;
    emit(CombatEvent::Kind::Woosh, c.id, 0, 0, h.x, h.y, h.floor, uint32_t(weapon_woosh_profile(0)), 5);
    rules::StrikeContext ctx;
    ctx.difficulty = difficulty_;
    ctx.defender_player = true;
    const rules::StrikeResult res = rules::resolve_strike(balance_, random_, f.block, hero_.block, ctx);
    hero_.fight_until = (std::max)(hero_.fight_until, time_ + 2.0);
    if (!res.hit) {
        emit(CombatEvent::Kind::Parade, c.id, 0, 0, h.x, h.y, h.floor, 502, 2);
        return;
    }
    int damage = res.damage;
    int knocked = damage;
    if (rules::knockdown(random_, f.level, hero_.level, damage, hero_.health, hero_.knockdown, knocked)) damage = knocked;
    ++stats_.creature_hits;
    stats_.damage_taken += damage;
    hero_.health -= damage;
    DamageNumber n;
    n.x = h.x;
    n.y = h.y;
    n.height = s_.game().hero_height();
    n.floor = h.floor;
    n.value = damage;
    n.by_hero = false;
    numbers_.push_back(n);
    emit(CombatEvent::Kind::Hit, c.id, 0, damage, h.x, h.y, h.floor, 502, 1);
    if (hero_.health <= 0) {
        hero_dies();
        return;
    }
    // Stimme des Helden beim Treffer (vermutet: in einem von drei Fällen, Gruppe NORMALHIT).
    if (hero_.voice && random_.next() % 3 == 0) {
        const bool low = double(hero_.health) < kCriticalVoice * double(hero_.block.max_health);
        emit(CombatEvent::Kind::Hit, c.id, 0, 0, h.x, h.y, h.floor, hero_.voice, low ? 3 : 2);
    }
    if (hero_.phase != HeroFight::Phase::Strike) hero_.hit_clip = 0;
}

void Combat::footsteps(double dt) {
    (void)dt;
    // Schritte (sound.md, 0x68EB90, 0x639080): Profil 102, 103 für die Typen 1, 6, 7, 9; Gruppe nach Boden (Gras 1,
    // Stein 5, Holz 7 ...), zu den Fußzeitpunkten der Laufbewegung. Boden: draußen Gras, in Stockwerken Holz
    // (vermutet, die Bodenart der Zelle ist nicht gelesen).
    const Hero& h = s_.game().hero();
    if (h.gait != Gait::Run || hero_dead()) {
        hero_.step_phase = -1;
        return;
    }
    const int32_t ht = int32_t(s_.hero_setup().hero_class);
    const MotionTiming m = timing(ht, FightMotion::Run, 0, 0);
    if (m.duration <= 0.01) return;
    const double frac = std::fmod(h.clip_time, m.duration) / m.duration;
    if (hero_.step_phase >= 0) {
        for (int i = 0; i < 2; ++i) {
            const double f = m.feet[i];
            const bool crossed = hero_.step_phase <= frac ? (hero_.step_phase < f && f <= frac)
                                                          : (f > hero_.step_phase || f <= frac);
            if (crossed) {
                const uint32_t profile = (ht == 1 || ht == 6 || ht == 7 || ht == 9) ? 103 : 102;
                emit(CombatEvent::Kind::Footstep, 0, 0, i, h.x, h.y, h.floor, profile, h.floor > 0 ? 7 : 1);
            }
        }
    }
    hero_.step_phase = frac;
}

}  // namespace sacred::game
