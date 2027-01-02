#include "game/combat.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "assets/vfs.h"
#include "events/events.h"
#include "game/actor_ai.h"
#include "game/actors.h"
#include "game/arts.h"
#include "game/creature_spells.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/horses.h"
#include "game/path.h"
#include "game/session.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "model/mdl.h"
#include "model/outfit.h"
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
// Sichtfunktion (CreateNPC 60, sdk_WAKE 0x59F580): Held unter 600 entlang x und 400 entlang y (0x59F610,
// 0x59F628), unter 1 rad um die Blickrichtung auf der Fläche des Bildschirms (0x59F810, 0x89066C) und auf geradem Weg
// (0x4FCC80).
constexpr double kSightX = 600.0, kSightY = 400.0, kSightAngle = 1.0;
constexpr double kAwakeX = 1500.0, kAwakeY = 1000.0;
// Aufgeben (fight.md "Melee: the AI's state 4"): Ziel weiter als 2.000. Leine (0x4E4023): über 5.000 von zu
// Hause (die Bedingungen der Leine bei 2.500 sind nicht nachgebaut).
constexpr double kGiveUp = 2000.0;
constexpr double kLeash = 5000.0;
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
// Fernkampf (fight.md "The hero's attack", gesehen: aus 107 und 537 sofort geschossen): bis 800 von der Stelle aus,
// von weiter bis 450 heran (Band der Schützen, für den Helden vermutet).
constexpr double kShootRange = 800.0, kComeOnRange = 450.0;
// Trefferprobe beim Zuschlagen (selbst gelesen, 0x4E6706..0x4E6720 und 0x4EA334): der Angreifer mit Kennung bis 16
// (Spieler) trifft bis 1,5 R, jede Kreatur bis 3 R (Grundlage R als Hypothese der Quelle).
constexpr double kHitReachPlayer = 1.5, kHitReachCreature = 3.0;
// Stimme getroffen: CRITICALHIT, wenn das Ziel unter 26 % Leben hat (sound.md "The fight's sounds").
constexpr double kCriticalVoice = 0.26;

// 0x68530F, 0x685318 draw chance and pitch before profile lookup, even for a forced line.
void roll_creature_voice(rules::Random& random) {
    random.next();
    random.below(10);
}

bool is_down(const CreatureFight& f) {
    return f.phase == CreatureFight::Phase::Dying || f.phase == CreatureFight::Phase::Dead;
}

// Wer eine Leiche hält (0x542937): Flag 0x2000 (Tag 45), ein Eintrag in der Funktionsliste oder ein Dialog.
bool body_held(const Creature& c) {
    return (c.flags & 0x2000u) != 0 || c.dialog || !c.dialog_name.empty() || !c.death_function.empty();
}

double dist(double ax, double ay, double bx, double by) {
    const double dx = ax - bx, dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

// Heldenstimmen (sound.md "The fight's sounds"): je Klasse zwei Profile, das Original wählt eines zufällig; hier
// das erste (vermutet ausreichend).
uint32_t hero_voice(int hero_class) {
    switch (hero_class) {
        case 1:
            return 1008;
        case 2:
            return 1002;
        case 3:
            return 1006;
        case 4:
            return 1000;
        case 5:
            return 1004;
        case 6:
            return 1010;
        case 7:
            return 1012;
        case 8:
            return 1013;
        case 9:
            return 1015;
        default:
            return 0;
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

// Typen mit Marke +0x25F (fight.md "The strike's end and its chain"): sie ketten nur in einem von vier Fällen,
// alle anderen immer. Daten aus der Quelle, kein Code.
bool Combat::chain_marked(int32_t t) {
    static const int ranges[][2] = {
        {34, 35},   {41, 48},   {52, 53},   {55, 68},   {70, 76},   {80, 81},   {88, 88},   {94, 94},   {96, 98},
        {100, 103}, {105, 105}, {118, 118}, {125, 127}, {130, 130}, {133, 133}, {140, 141}, {143, 146}, {182, 187},
        {190, 192}, {195, 195}, {202, 208}, {212, 212}, {216, 216}, {218, 219}, {247, 256}, {258, 258}, {262, 271},
        {304, 306}, {311, 312}, {319, 321}, {326, 326}, {329, 333}, {335, 336}, {342, 344}, {348, 348}, {350, 354},
        {363, 363}, {512, 512}, {567, 571}, {573, 583}, {693, 693}, {697, 697}, {700, 701}};
    for (const auto& r : ranges)
        if (t >= r[0] && t <= r[1]) return true;
    return false;
}

// Lauf beim Herankommen (selbst gelesen): rand() % 11 > 3 beim Entscheiden (0x4E13CD), am nächsten Takt für jede
// Kreatur, die nicht der Klasse 5 ist, noch einmal rand() % 3 != 0 (0x4E2130).
bool Combat::come_on_runs(rules::Random& r, int creature_class) {
    bool run = r.next() % 11 > 3;
    if (creature_class != 5 && r.next() % 3 != 0) run = true;
    return run;
}

// Todesbewegung (selbst gelesen, 0x53EF90..0x53F2B5): 174 bei rand() % 100 + 1 >= 20 (>= 50 ohne Platz 228),
// sonst 173; hat das Modell 228, gilt sie in fünf von sechs Würfen, dann folgt rand() & 1 und bei 1 noch
// rand() % 5 für einen der Plätze 229 bis 233 (die Plätze selbst sind nicht nachgebaut, es bleibt 228).
int Combat::death_clip_slot(rules::Random& r, bool has_228) {
    int slot = r.next() % 100 + 1 >= (has_228 ? 20 : 50) ? 174 : 173;
    if (has_228 && r.next() % 6 != 0) {
        slot = 228;
        if (r.next() & 1) r.next();
    }
    return slot;
}

// Angriffsvariante (selbst gelesen, 0x546AF9..0x546BC1, nur Figuren mit +0x200 Bit 6, die Helden): bei mehr als
// einem Platz ein Wurf rand() / 32767 <= 0,2, nur dann ein zweiter für eine der anderen Varianten,
// _ftol(rand() / 32767 * (n - 1) + 1). Kreaturen würfeln nicht (0x546BCE).
int Combat::attack_variant_roll(rules::Random& r, int variants) {
    if (variants <= 1) return 0;
    constexpr float kUnit = 1.0f / 32767.0f;  // 0x890718
    if (double(r.next()) * double(kUnit) > double(0.2f)) return 0;
    return int(double(r.next()) * double(kUnit) * double(variants - 1) + 1.0);
}

// Wer beim Tod eine Blutfontäne würfeln kann (0x4281F0, effects.md "The blood fountain"): nicht die Klasse 5, nicht
// die Teilesätze 3 und 4 (Items.pak +0x6F), nicht die Helden 1 bis 7 und die Typen der Liste (Daten der Quelle).
bool Combat::bleeds(int32_t t, int creature_class, int gib_set) {
    if (creature_class == 5 || gib_set == 3 || gib_set == 4) return false;
    return !((t >= 1 && t <= 7) || t == 46 || t == 52 || t == 53 || t == 55 || t == 63 || t == 74 || t == 88 ||
             (t >= 100 && t <= 103) || t == 125 || t == 126 || t == 130 || t == 700 || t == 706);
}

Combat::Combat(GameSession& s, uint32_t seed) : s_(s), random_(seed) {
    const GameData& g = s_.data();
    balance_ = rules::Balance(g.balance);
    loot_ = rules::LootTables(g);
    difficulty_ = rules::Difficulty(std::clamp(s_.config().hero.difficulty, 0, 4));
    home_ = s_.start_cell();
    hero_.voice = hero_voice(int(s_.hero_setup().hero_class));
    update_weapon();
    arts_ = std::make_unique<HeroArts>(*this, s_);
    spells_ = std::make_unique<CreatureSpells>(*this, s_);
}

Combat::~Combat() = default;

CombatSnapshot Combat::snapshot() const {
    CombatSnapshot s;
    s.hero = hero_;
    s.fights.reserve(fights_.size());
    for (const auto& kv : fights_) s.fights.push_back(kv.second);
    std::sort(s.fights.begin(), s.fights.end(),
              [](const CreatureFight& a, const CreatureFight& b) { return a.id < b.id; });
    s.stats = stats_;
    s.random_state = random_.state();
    s.time = time_;
    s.tick_acc = tick_acc_;
    s.look_acc = look_acc_;
    s.home = home_;
    return s;
}

void Combat::restore(CombatSnapshot s) {
    hero_ = s.hero;
    hero_.held = false;
    fights_.clear();
    for (CreatureFight& f : s.fights) fights_[f.id] = std::move(f);
    for (Creature& c : s_.population().creatures()) {
        const auto it = fights_.find(c.id);
        c.dead = it != fights_.end() &&
                 (it->second.phase == CreatureFight::Phase::Dying || it->second.phase == CreatureFight::Phase::Dead);
    }
    calls_.clear();
    index_.clear();
    events_.clear();
    numbers_.clear();
    drops_.clear();
    stats_ = s.stats;
    random_.seed(s.random_state);
    time_ = s.time;
    tick_acc_ = s.tick_acc;
    look_acc_ = s.look_acc;
    home_ = s.home;
    arts_->reset();
    spells_->reset();
}

const rules::CombatBlock& Combat::hero_block() const {
    return thrown_block_ ? *thrown_block_ : s_.character().block();
}
int Combat::hero_health() const {
    return s_.character().health();
}
int Combat::hero_max_health() const {
    return s_.character().max_health();
}
int Combat::roll_fill_level(int lowest, int highest) {
    return (std::max)(1, rules::fill_level(balance_, random_, hero_level(), lowest, highest, difficulty_));
}

const GameData& Combat::data() const {
    return s_.data();
}

bool Combat::model_has_motion(int32_t type, int slot) {
    if (!model_pak_) model_pak_ = std::make_shared<ModelPak>(s_.vfs().require("PAK/models.pak"));
    auto it = model_of_.find(type);
    if (it == model_of_.end()) it = model_of_.emplace(type, model_pak_->find(s_.types().get(type).model)).first;
    const int e = it->second;
    if (e < 0) return false;
    const MdlEntry& m = model_pak_->entry(uint32_t(e));
    return size_t(slot) < m.slots.size() && m.slots[size_t(slot)] != 0;
}

uint32_t Combat::pick_fill_item(int category, int weapon_kind, int level, uint32_t& seed) const {
    const rules::RequirementInput hero = s_.character().requirements();
    rules::Random r(seed);
    const uint32_t type = rules::choose_item_type(loot_, r, category, level, 14, 0, &hero, weapon_kind);
    seed = r.state();
    return type;
}

int Combat::hero_level() const {
    return s_.character().level();
}

void Combat::set_hero_health(int h) {
    HeroCharacter& ch = s_.character();
    ch.set_health(h);
    // Niederschlag: die Merker gelten bis zur nächsten vollen Heilung (fight.md, 0x56E366).
    if (ch.health() >= ch.max_health()) hero_.knockdown = rules::KnockdownState();
}

void Combat::shot_sound() {
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::Woosh, 0, hero_.target, 0, h.x, h.y, h.floor, hero_.weapon_profile, 3);
}

int32_t Combat::hero_type() const {
    return arts_ && arts_->night_form() ? int32_t(rules::kVampiressNight) : int32_t(s_.hero_setup().hero_class);
}

void Combat::update_weapon() {
    // Waffe aus der Ausrüstung (HeroInventory): rechte Hand, sonst linke (kein Schild); Klasse = Waffenart
    // (0x546F80, 14 zählt als 12); Tonprofil Items.pak +0x24 der Waffe, Fäuste 502 (sound.md, 0x425EC0).
    const GameData& g = s_.data();
    const HeroInventory& inv = s_.character().inventory();
    const InventoryItem* right = inv.item(inv.equipped(rules::kRightHand));
    const InventoryItem* left = inv.item(inv.equipped(rules::kLeftHand));
    const InventoryItem* w = right ? right : (left && left->category != rules::cat::Shield ? left : nullptr);
    hero_.weapon_type = w ? w->type : 0;
    hero_.weapon_class = w ? w->weapon_kind : 0;
    hero_.gun_kind = w && (w->weapon_kind == 13 || w->weapon_kind == 14) ? w->weapon_kind : 0;
    if (hero_.weapon_class == 14) hero_.weapon_class = 12;
    const uint32_t p = w && w->type < g.items.size() ? g.items[w->type].sound_profile() : 0;
    hero_.weapon_profile = p ? p : 502;
    // In the night form she moves with class 0, the claws (0x5467C9), and a bow does not shoot (0x4E03AD). The equipped
    // weapon keeps its type: damage, bonuses and skill still come from it (0x5796A0 asks 0x546F80, which knows no
    // form).
    if (hero_type() == rules::kVampiressNight) hero_.weapon_class = hero_.gun_kind = 0;
}

bool Combat::holds_weapon(uint32_t type) const {
    const GameData& g = s_.data();
    return type != 0 && type < g.items.size() && g.items[type].category() == rules::cat::Weapon;
}

uint32_t Combat::creature_weapon(const Creature& c) const {
    const OutfitSlots hands = creature_hands(s_.data().items, s_.data().weapons, c.equipment);
    const uint32_t right = hands[rules::kRightHand];
    if (right) return right;
    return holds_weapon(hands[rules::kLeftHand]) ? hands[rules::kLeftHand] : 0;
}

int Combat::creature_weapon_class(const Creature& c) const {
    const WeaponRecord* w = s_.data().weapons.find(creature_weapon(c));
    if (!w) return 0;
    return w->weapon_kind == 14 ? 12 : w->weapon_kind;
}

// Tonprofil der Waffe (Items.pak +0x24), Fäuste 502, wie beim Helden.
uint32_t Combat::creature_weapon_profile(const Creature& c) const {
    const uint32_t t = creature_weapon(c);
    const uint32_t p = t && t < s_.data().items.size() ? s_.data().items[t].sound_profile() : 0;
    return p ? p : 502;
}

// Die Gegenstände eines CreateNPC macht das Original beim Erzeugen auf der Stufe der Kreatur (auf Bronze-Maßstab,
// 0x5522D0) mit zwei Würfen rand() & 3 vor dem Macher (selbst gelesen, 0x484995..0x4849EA; der zweite ist der
// Qualitätsschlüssel). Hier wie die Stufe beim ersten Kampfkontakt.
void Combat::make_creature_block(const Creature& c, const CreatureRecord& rec, CreatureFight& f, bool champion) {
    const GameData& g = s_.data();
    const rules::DifficultyRules dr = rules::difficulty_rules(balance_, difficulty_);
    std::vector<ItemValues> made;
    for (const int32_t t : c.equipment) {
        if (t <= 0 || !g.weapons.find(uint32_t(t))) continue;
        random_.next();  // an argument the maker never reads
        const int key = random_.next() & 3;
        const int level = rules::bronze_level(f.level, dr.off_level_proz, dr.base_off_level);
        made.push_back(rules::make_item(loot_, random_, uint32_t(t), level, difficulty_, key).values);
    }
    CreatureRecord own = rec;  // SetCV: eigene Grundwerte der Kreatur
    const auto& changed = s_.host().item_scripts().base_values;
    const auto base = changed.find(c.id);
    if (base != changed.end())
        for (size_t i = 0; i < 6; ++i)
            if (base->second[i] >= 0) own.base[i] = uint8_t(base->second[i]);
    // The raise for a foe starts from the record and replaces what SetCV wrote (0x579B46, 0x579BCF).
    if (rules::foe_bonus(difficulty_, c.hostile).raised) own.base[rules::kPhysRegen] = rec.base[rules::kPhysRegen];
    rules::CreatureGear gear;
    for (const ItemValues& v : made) gear.items.push_back(&v);
    const OutfitSlots hands = creature_hands(g.items, g.weapons, c.equipment);
    const int kind = creature_weapon_class(c);
    gear.armed = kind != 0 || hands[rules::kRightHand] != 0;
    gear.ranged = kind == 7 || kind == 12 || kind == 13;
    const WeaponRecord* w = g.weapons.find(creature_weapon(c));
    int family = 0;
    for (const ItemValues& v : made)
        if (w && v.type == w->id()) family = int((v.flags >> 8) & 0xFF);
    gear.weapon_skill = rules::weapon_skill_for(
        kind, family, holds_weapon(hands[rules::kRightHand]) && holds_weapon(hands[rules::kLeftHand]));
    gear.burden = rules::gear_burden(g, gear.items);
    f.block = rules::compute_creature_block(balance_, own, f.level, difficulty_, false, champion, gear, c.hostile);
    // 0x569030 also counts mark 8 (0x43C700) as ranged, even without a bow.
    const CasterKind caster = caster_kind(c.type);
    if (caster == CasterKind::Mage || caster == CasterKind::Sharifa) f.block.ranged = true;
}

// Mit dem Start der Todesbewegung (0x53F38F): rand() % 101 für die Blutfontäne. Gezeichnet wird sie nicht (im
// Original nur mit "Darstellung von Gewalt").
void Combat::roll_blood(int32_t type) {
    const GameData& g = s_.data();
    const CreatureRecord* rec = g.creatures.find(uint32_t(type));
    const int gib = type > 0 && size_t(type) < g.items.size() ? g.items[size_t(type)].gib_set() : 0;
    if (bleeds(type, rec ? rec->creature_class : 0, gib)) random_.next();
}

void Combat::index_creatures() const {
    index_.clear();
    const std::vector<Creature>& cs = s_.population().creatures();
    for (size_t i = 0; i < cs.size(); ++i)
        if (!cs[i].gone) index_.emplace_back(cs[i].id, i);
    // Built every frame: a sorted vector keeps its memory, a map allocated a node per creature.
    if (!std::is_sorted(index_.begin(), index_.end())) std::sort(index_.begin(), index_.end());
}

size_t Combat::slot_of(uint32_t id) const {
    // Der Index stammt vom Anfang des Bildes; später erzeugte oder verschobene Kreaturen (Skript, Füllung,
    // compact) findet ein Neuaufbau.
    const std::vector<Creature>& cs = s_.population().creatures();
    for (int pass = 0; pass < 2; ++pass) {
        const auto it = std::lower_bound(index_.begin(), index_.end(), std::make_pair(id, size_t(0)));
        if (it != index_.end() && it->first == id && it->second < cs.size() && cs[it->second].id == id)
            return cs[it->second].gone ? SIZE_MAX : it->second;
        if (pass == 0) index_creatures();
    }
    return SIZE_MAX;
}

Creature* Combat::creature(uint32_t id) {
    const size_t i = slot_of(id);
    return i == SIZE_MAX ? nullptr : &s_.population().creatures()[i];
}

const Creature* Combat::creature(uint32_t id) const {
    const size_t i = slot_of(id);
    return i == SIZE_MAX ? nullptr : &s_.population().creatures()[i];
}

MotionTiming Combat::timing(int32_t type, FightMotion kind, int weapon_class, int variant) const {
    if (motions_) {
        MotionTiming t = motions_(type, kind, weapon_class, variant);
        if (t.valid && t.duration > 0.01) return t;
    }
    MotionTiming t;  // Vorgaben ohne Modell (vermutet)
    t.duration = kind == FightMotion::Death ? 1.5
                 : kind == FightMotion::Hit ? 1.5
                 : kind == FightMotion::Run ? 0.8
                                            : 1.0;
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
    const bool hostile = c->hostile;
    // Stufe nach den Spawnwerten des Sektors (SpawnValues, docs/module-flow.md): CreateNPC ohne Marke
    // (rules::spawn_level, 0x482510) oder FillSector (rules::fill_level, 0x47C610); ohne Werte Stufe 1 (vermutet).
    const bool filled = c->origin == Origin::Fill;
    int level = 1, lowest = 0, highest = 0;
    const auto& sv = s_.host().spawn_values();
    auto v = sv.find(c->sector_y() * 100 + c->sector_x());
    if (v != sv.end() && v->second.set && v->second.highest > 0) {
        lowest = v->second.lowest;
        highest = v->second.highest;
        // Füllungen bringen die Stufe ihres Laufs mit; ältere Stände haben keine.
        if (!filled)
            level = rules::spawn_level(balance_, random_, hero_level(), lowest, highest, difficulty_);
        else if (c->level <= 0)
            level = roll_fill_level(lowest, highest);
    }
    if (filled && c->level > 0) level = c->level;
    level = (std::max)(1, level);
    // Champions macht nur FillSector (0x47E6B7), CreateNPC nie; ihre Stufe richtet sich nach dem Gegner (0x550E50).
    const bool champion = filled && hostile && rec && rules::roll_champion(balance_, random_);
    if (champion) level = rules::champion_level(balance_, hero_level(), lowest, highest, false, difficulty_);
    return enlist(*c, level, champion);
}

CreatureFight* Combat::enlist(const Creature& c, int level, bool champion) {
    const GameData& g = s_.data();
    const CreatureRecord* rec = g.creatures.find(uint32_t(c.type));
    CreatureFight f;
    f.id = c.id;
    f.level = level;
    f.hostile = c.hostile;  // a blow on a friend does nothing (0x531E62): the animals of side 6 are friends
    f.attackable = rec != nullptr && f.hostile;
    if (rec) make_creature_block(c, *rec, f, champion);
    f.health = (std::max)(1, f.block.max_health);
    const uint32_t p = uint32_t(c.type) < g.items.size() ? g.items[size_t(c.type)].sound_profile() : 0;
    f.voice = p >= 1000 ? p : 0;  // Items.pak +0x24 als Stimme (vermutet, das Original nimmt eine Tabelle 0x68BBD0)
    f.size = type_size(c.type, creature_weapon(c) != 0);
    return &fights_.insert_or_assign(c.id, f).first->second;
}

void Combat::reinstate(uint32_t id, int level, bool champion, int health) {
    const Creature* c = creature(id);
    if (!c) return;
    CreatureFight* f = enlist(*c, (std::max)(1, level), champion);
    if (health > 0) f->health = (std::min)(f->health, health);
}

int Combat::reach_to(uint32_t creature_id) const {
    const Creature* c = creature(creature_id);
    const int a = type_size(hero_type(), hero_.weapon_type != 0);
    const int b = c ? type_size(c->type, creature_weapon(*c) != 0) : 130;
    return (a + b) / 2;
}

bool Combat::sees(const Creature& c) const {
    const Hero& h = s_.game().hero();
    return sees_cell(c, h.cell_x(), h.cell_y());
}

bool Combat::sees_cell(const Creature& c, int cx, int cy) const {
    return straight_line(s_.terrain(), CellPos{c.cell_x(), c.cell_y(), c.floor}, CellPos{cx, cy, -1}, nullptr);
}

bool Combat::hero_unseen() const {
    return cheat_unseen_ || arts_->unseen();
}

int Combat::cheat_kill_in_sight() {
    if (hero_dead()) return 0;
    const Hero& h = s_.game().hero();
    std::vector<uint32_t> ids;
    for (const Creature& c : s_.population().creatures()) {
        if (c.gone || c.dead || c.remote || c.floor != h.floor || !c.hostile) continue;
        if (std::fabs(c.x - h.x) >= kSightX || std::fabs(c.y - h.y) >= kSightY) continue;
        if (!s_.store().loaded(c.sector_x(), c.sector_y()) || s_.data().creatures.find(uint32_t(c.type)) == nullptr)
            continue;
        if (sees(c)) ids.push_back(c.id);
    }
    int killed = 0;
    for (uint32_t id : ids) {
        Creature* c = creature(id);
        CreatureFight* f = ensure(id);
        if (!c || !f || !f->attackable) continue;
        if (f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead) continue;
        kill(*c, *f, Slayer::Hero);
        ++killed;
    }
    return killed;
}

bool Combat::catches_sight(const Creature& c) const {
    const Hero& h = s_.game().hero();
    // Wer weckt: das Umsehen des Helden, feindliche mit Bit 0 bis 800 (400, solange er läuft), friedliche, solange er
    // nicht kämpft (0x547839, 0x547B3F).
    if (c.hostile) {
        if ((c.flags & 1u) == 0) return false;
        if (dist(c.x, c.y, h.x, h.y) > (h.gait != Gait::Stand ? kWakeMoving : kWake)) return false;
    } else if (hero_.phase != HeroFight::Phase::Idle) {
        return false;
    }
    return c.floor == h.floor && std::fabs(c.x - h.x) < kSightX && std::fabs(c.y - h.y) < kSightY &&
           s_.store().loaded(c.sector_x(), c.sector_y()) &&
           screen_angle_between(c.dir_x, c.dir_y, h.x - c.x, h.y - c.y) < kSightAngle && sees(c);
}

std::vector<Combat::ScriptCall> Combat::take_script_calls() {
    std::vector<ScriptCall> out;
    out.swap(calls_);
    return out;
}

int Combat::weapon_woosh_profile(int weapon_class) const {
    // sound.md "The fight's sounds" (0x4EA6FD): WOOSH nach Klasse 0/5 503, 1/2/8 500, 3 509, 4 505, 6 504, 9/10 506.
    switch (weapon_class) {
        case 1:
        case 2:
        case 8:
            return 500;
        case 3:
            return 509;
        case 4:
            return 505;
        case 6:
            return 504;
        case 9:
        case 10:
            return 506;
        default:
            return 503;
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
        if (!c.hostile) continue;
        const CreatureFight* f = fight(c.id);
        if (f && (f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead)) continue;
        if (!s_.store().loaded(c.sector_x(), c.sector_y())) continue;
        // Körper als Rechteck über dem Fußpunkt: Breite 0,7 und Höhe 1,2 der Größe in Modelleinheiten (eigene
        // Festlegung; das Original prüft gegen das gezeichnete Modell, nicht nachgebaut).
        const double size = type_size(c.type, false);
        const double fx = v.screen_x(units_to_px_x(c.x, c.y));
        const double foot =
            v.screen_y(units_to_px_y(c.x, c.y)) - t.stand_height(c.x, c.y, c.floor) * kModelPixels * kViewCos * v.zoom;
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
    if (hero_dead() || spells_->hero_held()) return false;
    CreatureFight* f = ensure(id);
    if (!f || !f->attackable || arts_->converted(id) || f->phase == CreatureFight::Phase::Dying ||
        f->phase == CreatureFight::Phase::Dead)
        return false;
    // fight.md "The hero's attack": ein Klick gibt einen Schlag, gehalten schlägt der Held weiter; ein Klick während
    // eines Schlags wartet ihn ab.
    if (hero_.target != id) {
        hero_.until_dead = false;
        hero_.come_on = false;
    }
    hero_.target = id;
    if (hero_.strikes_left < 1) hero_.strikes_left = 1;
    if (hero_.phase == HeroFight::Phase::Idle) {
        hero_.phase = HeroFight::Phase::Approach;
        hero_.phase_time = 0;
        hero_.repath = 0;
        hero_.sought_x = hero_.sought_y = -1;
    }
    return true;
}

bool Combat::attack_here(double x, double y, uint32_t id) {
    if (hero_dead()) return false;
    if (hero_.phase == HeroFight::Phase::Strike) return true;  // der laufende Schlag endet erst
    if (id && !attackable(id)) id = 0;
    Creature* t = id ? creature(id) : nullptr;
    cancel();
    s_.game().stop();
    hero_.target = id;
    hero_.aim_x = t ? t->x : x;
    hero_.aim_y = t ? t->y : y;
    face_hero_to(hero_.aim_x, hero_.aim_y);
    hero_start_strike(id);
    return true;
}

Combat::HealthRing Combat::health_ring(uint32_t id) const {
    HealthRing r;
    double until = hero_.ring;
    if (!id) {
        if (hero_dead()) return r;
        r.share = float(hero_health()) / float((std::max)(1, hero_max_health()));
        r.fill = 0xff8030u;  // Healthbar und Healthborder der Balance (#2505 der Quelle)
        r.frame = 0xff8030u;
    } else {
        const auto it = fights_.find(id);
        const Creature* c = creature(id);
        if (it == fights_.end() || !c || !c->hostile || arts_->converted(id)) return r;
        const CreatureFight& f = it->second;
        if (f.phase == CreatureFight::Phase::Dying || f.phase == CreatureFight::Phase::Dead) return r;
        until = f.ring;
        r.share = float(f.health) / float((std::max)(1, f.block.max_health));
        r.fill = rules::ring_colour(balance_, f.level, hero_level());
        r.frame = 0xff0000u;
        r.reach = type_size(c->type, false);
    }
    const double left = until - time_;
    if (left <= 0) return HealthRing();
    r.alpha = left >= 0.5 ? 255u : uint32_t(512.0 * left);
    r.share = std::clamp(r.share, 0.0f, 1.0f);
    return r;
}

void Combat::hover_ring(uint32_t id) {
    // Nur bekannte Kämpfer: ensure() würfelt Stufe, Champion und Waffe, bloßes Zeigen darf den Zufall nicht bewegen.
    const auto it = fights_.find(id);
    if (it != fights_.end()) it->second.ring = (std::max)(it->second.ring, time_ + 1.0);
}

bool Combat::attackable(uint32_t id) {
    const Creature* c = creature(id);
    if (!c || !c->hostile || arts_->converted(id)) return false;
    if (s_.data().creatures.find(uint32_t(c->type)) == nullptr) return false;
    const CreatureFight* f = fight(id);
    return !f || (f->phase != CreatureFight::Phase::Dying && f->phase != CreatureFight::Phase::Dead);
}

bool Combat::attack_until_dead(uint32_t id) {
    if (!attack(id)) return false;
    hero_.until_dead = true;
    return true;
}

void Combat::cancel() {
    if (hero_dead()) return;
    arts_->cancel_order();
    hero_.target = 0;
    hero_.strikes_left = 0;
    hero_.until_dead = false;
    if (hero_.phase == HeroFight::Phase::Approach) hero_.phase = HeroFight::Phase::Idle;
}

void Combat::cut_for_walk() {
    cancel();
    if (hero_.phase != HeroFight::Phase::Strike) return;  // also a dead hero
    hero_.phase = HeroFight::Phase::Idle;
    hero_.phase_time = 0;
}

uint32_t Combat::nearest_enemy(double radius) const {
    const Hero& h = s_.game().hero();
    uint32_t best = 0;
    double best_d = radius;
    for (const Creature& c : s_.population().creatures()) {
        if (c.gone || c.floor != h.floor || !c.hostile) continue;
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

void Combat::script_health(uint32_t id, int percent) {
    percent = std::clamp(percent, 0, 100);
    if (id == 0) {
        if (hero_dead()) return;
        set_hero_health(int(int64_t(hero_max_health()) * percent / 100));
        if (hero_health() <= 0) hero_dies();
        return;
    }
    CreatureFight* f = ensure(id);
    Creature* c = creature(id);
    if (!f || !c) return;
    // Ohne Höchstwert setzt die Exe erst (Stufe + 1) * 100 (0x48E443).
    if (f->block.max_health < 1) f->block.max_health = (f->level + 1) * 100;
    f->health = int(int64_t(f->block.max_health) * percent / 100);
    if (!is_down(*f)) {
        if (f->health <= 0) kill(*c, *f, Slayer::None);
    } else if (f->health >= 2) {
        rise(*c, *f);  // ab 2 Leben, darunter tut der Halt nichts (0x54E6D0)
    }
}

bool Combat::vanish_body(uint32_t id) {
    Creature* c = creature(id);
    if (!c) return true;  // gone already
    if (body_held(*c)) return false;
    c->gone = true;
    return true;
}

void Combat::refresh_block(uint32_t id) {
    auto it = fights_.find(id);
    Creature* c = creature(id);
    if (it == fights_.end() || !c) return;
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c->type));
    if (!rec) return;
    CreatureFight& f = it->second;
    const int share = f.block.max_health > 0 ? int(int64_t(f.health) * 100 / f.block.max_health) : 0;
    make_creature_block(*c, *rec, f, f.block.champion);
    // Wer lebt, behält mindestens 1 (wie ensure bei einem Höchstwert unter 1).
    if (f.health > 0) f.health = (std::max)(1, int(int64_t(f.block.max_health) * share / 100));
}

// SetNPCState computes the values anew (0x462BAC). The life stays, held at the new maximum (0x565D43).
void Combat::change_side_values(uint32_t id, CreatureFight& f) {
    const int health = f.health;
    refresh_block(id);
    f.health = (std::min)(health, (std::max)(1, f.block.max_health));
}

void Combat::rise(Creature& c, CreatureFight& f) {
    stand_down(c, f);
    f.hit_clip = -1;
    c.dead = false;
    if (f.second_life == SecondLife::Pending)
        f.second_life = rules::rises_once(c.type) ? SecondLife::Used : SecondLife::Unused;
}

void Combat::finish_death(uint32_t id) {
    auto it = fights_.find(id);
    Creature* c = creature(id);
    if (it == fights_.end() || !c || it->second.health <= 0) return;
    if (is_down(it->second)) rise(*c, it->second);
    it->second.health = it->second.block.max_health;
}

void Combat::script_morph(uint32_t id) {
    auto it = fights_.find(id);
    Creature* c = creature(id);
    if (it == fights_.end() || !c || is_down(it->second)) return;  // eine Leiche bleibt, wie sie ist
    stand_down(*c, it->second);
    fights_.erase(it);
}

void Combat::script_break_off(uint32_t id) {
    auto it = fights_.find(id);
    Creature* c = creature(id);
    if (it == fights_.end() || !c || is_down(it->second)) return;
    stand_down(*c, it->second);
}

void Combat::script_attack(uint32_t attacker, uint32_t target) {
    if (attacker == target) return;
    if (target != 0) {
        const CreatureFight* t = ensure(target);
        if (!t || !creature(target) || is_down(*t)) return;
    } else if (hero_dead()) {
        return;
    }
    CreatureFight* f = ensure(attacker);  // nach dem Ziel: ensure kann die Tabelle umbauen
    Creature* c = creature(attacker);
    if (!f || !c || is_down(*f)) return;
    if (target == 0) {
        // Ein Gegner des Helden muss ihm feind sein, sonst lässt die Exe ihn beim ersten Entscheiden fallen (0x4E0A06).
        c->hostile = true;
        f->hostile = true;
        f->attackable = s_.data().creatures.find(uint32_t(c->type)) != nullptr;
    }
    f->target = target;
    f->phase = CreatureFight::Phase::Engaged;
    f->phase_time = 0;
    f->fled = false;
    f->order_x = f->order_y = 0;
    c->fighting = true;
    c->scripted = false;
    c->goto_pending = false;
    c->way.clear();
    c->way_floor.clear();
    c->next = 0;
    c->stride = Stride::Stand;
    ++stats_.engagements;
}

void Combat::stand_down(Creature& c, CreatureFight& f) {
    f.phase = CreatureFight::Phase::Idle;
    f.phase_time = 0;
    f.target = 0;
    c.fighting = false;
}

void Combat::add_experience(uint32_t xp) {
    HeroCharacter& ch = s_.character();
    const int before = ch.level();
    // HeroCharacter::add_experience: Stufe neu, Leben voll, Punkte (0x57E160, 0x564D60).
    ch.add_experience(xp);
    if (ch.level() <= before) return;
    hero_.knockdown = rules::KnockdownState();
    stats_.level_ups += uint64_t(ch.level() - before);
    s_.events().emit(events::LevelUp{before, ch.level()});
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::LevelUp, 0, 0, ch.level(), h.x, h.y, h.floor);
}

std::vector<LootDrop> Combat::take_drops() {
    std::vector<LootDrop> out;
    out.swap(drops_);
    return out;
}

// ---- Posen ---------------------------------------------------------------------------------------------------

FightPose Combat::hero_pose() const {
    FightPose p;
    p.weapon_class = hero_.weapon_class;
    if (!hero_dead() && arts_->playing()) return arts_->pose();
    switch (hero_.phase) {
        case HeroFight::Phase::Strike:
            p.action = FightPose::Action::Attack;
            p.time = hero_.phase_time * hero_.strike_rate;
            p.variant = hero_.attack_variant;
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
    if (c) p.weapon_class = creature_weapon_class(*c);
    switch (f->phase) {
        case CreatureFight::Phase::Strike:
            p.action = FightPose::Action::Attack;
            p.time = f->phase_time * f->strike_rate;
            if (f->cast.spell && f->cast.slot != kPlainClip && c) {
                p.action = FightPose::Action::Art;
                p.variant = f->cast.slot ? f->cast.slot : cast_slot(f->cast.spell, c->type);
            }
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

    arts_->tick(dt, tick);
    spells_->tick(dt);           // after the arts: its sights go on top of theirs
    if (spells_->hero_held()) {  // stone or cage: no step, no strike
        s_.game().stop();
        cancel();
    }
    update_hero(dt, tick);
    if (tick) tick_potions(kTick);

    const Hero& h = s_.game().hero();
    const bool hero_moving = h.gait != Gait::Stand;
    std::vector<Creature>& cs = s_.population().creatures();
    for (Creature& c : cs) {
        if (c.gone || c.remote) continue;  // Abbilder führt der Host (coop/net_world.h)
        auto it = fights_.find(c.id);
        CreatureFight* f = it == fights_.end() ? nullptr : &it->second;
        if (f) {
            // Die Seite kann ein Skript geändert haben (SetNPCState und SetGroupState 08/0E).
            const bool changed = f->hostile != c.hostile;
            f->hostile = c.hostile;
            // The side counts in the values only where foes get a bonus.
            if (changed && rules::raises_foes(difficulty_)) change_side_values(c.id, *f);
            f->attackable = f->hostile && s_.data().creatures.find(uint32_t(c.type)) != nullptr;
        }
        if (!f || f->phase == CreatureFight::Phase::Idle) {
            // Die Sichtfunktion läuft einmal, bevor die geweckte Kreatur sich ein Ziel nimmt.
            if (look && c.sight_pending && !hero_dead() && catches_sight(c)) {
                c.sight_pending = false;
                if (!c.sight_function.empty()) calls_.push_back({c.id, c.sight_function});
            }
            // Wecken beim Umsehen des Helden: feindlich, wach, nah, Kampftest, Sichtlinie.
            const bool wake = look && !hero_dead() && !c.scripted && !c.goto_pending && c.hostile && !c.grazes() &&
                              !arts_->holds(c.id) && !hero_unseen() && !arts_->converted(c.id) && c.floor == h.floor &&
                              std::fabs(c.x - h.x) <= kAwakeX && std::fabs(c.y - h.y) <= kAwakeY &&
                              s_.store().loaded(c.sector_x(), c.sector_y()) &&
                              dist(c.x, c.y, h.x, h.y) <= (hero_moving ? kWakeMoving : kWake) &&
                              s_.data().creatures.find(uint32_t(c.type)) != nullptr;
            if (wake) {
                if (!f) f = ensure(c.id);
                const rules::DifficultyRules dr = rules::difficulty_rules(balance_, difficulty_);
                const int bronze = f ? rules::bronze_level(f->level, dr.off_level_proz, dr.base_off_level) : 1;
                if (f && terror(c, *f, bronze)) continue;
                if (f &&
                    (f->block.champion || f->block.boss || rules::creature_engages(balance_, bronze, hero_level())) &&
                    sees(c)) {
                    f->phase = CreatureFight::Phase::Engaged;
                    f->phase_time = 0;
                    f->target = 0;
                    f->fled = false;
                    c.fighting = true;
                    ++stats_.engagements;
                    alarm_group(c, 0, 2);  // 0x5442DC: beim Aufnehmen eines Ziels
                }
            }
            if (look && !remote_.empty() && (!f || f->phase == CreatureFight::Phase::Idle))
                f = wake_for_remote(c, f);  // Mehrspieler: auch die Helden der Spieler wecken (combat_remote.cpp)
            if (!f) continue;
        }
        update_creature(c, *f, dt * c.time_factor, tick, look);
    }
    finish_splits();
    // Kampfzustände entfernter Kreaturen (Sektor verlassen, Leiche verschwunden) löschen.
    for (auto it = fights_.begin(); it != fights_.end();) {
        if (slot_of(it->first) == SIZE_MAX) {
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
                if (!c.gone && c.hostile && std::fabs(c.x - h.x) < kEnemyNear && std::fabs(c.y - h.y) < kEnemyNear) {
                    const CreatureFight* f = fight(c.id);
                    if (f && (f->phase == CreatureFight::Phase::Dying || f->phase == CreatureFight::Phase::Dead))
                        continue;
                    nearest = (std::min)(nearest, dist(c.x, c.y, h.x, h.y));
                }
        rules::RegenSituation sit = rules::RegenSituation::NoEnemy;
        if (nearest <= kStanceRange || time_ < hero_.fight_until)
            sit = rules::RegenSituation::InFight, hero_.survived += kTick;
        else if (nearest <= kEnemyNear)
            sit = rules::RegenSituation::EnemyNear;
        float factor = 1.0f;
        for (const rules::SkillSlot& sk : s_.character().sheet().skills)
            if (sk.id == 10 && sk.level > 0)
                factor = 1.0f + rules::skill_curve(balance_.curve(rules::bal::HP_VW), sk.level) * 0.01f;
        factor *= arts_->health_regen_factor();
        const int value = rules::regeneration_value(hero_block().attributes[rules::kPhysRegen], factor);
        const int gain = hero_.regen.tick(value, rules::regeneration_rate(balance_, sit), float(kTick), hero_health(),
                                          hero_max_health());
        if (gain > 0) set_hero_health(hero_health() + gain);
    }
    for (auto& kv : fights_) {
        CreatureFight& f = kv.second;
        if (f.phase == CreatureFight::Phase::Dying || f.phase == CreatureFight::Phase::Dead) continue;
        const int value =
            rules::regeneration_value(f.block.attributes[rules::kPhysRegen], 1.0f, difficulty_, f.hostile);
        const int gain = f.regen.tick(value, rules::regeneration_rate(balance_, rules::RegenSituation::InFight),
                                      float(kTick), f.health, f.block.max_health);
        f.health = (std::min)(f.block.max_health, f.health + gain);
    }
}

void Combat::face_hero_to(double x, double y) {
    const Hero& h = s_.game().hero();
    s_.game().face(x - h.x, y - h.y);
}

void Combat::update_hero(double dt, bool tick) {
    update_weapon();  // die Haltung folgt der Ausrüstung, nicht erst dem nächsten Schlag
    hero_.phase_time += dt;
    if (hero_.hit_clip >= 0) {
        hero_.hit_clip += dt;
        if (hero_.hit_clip * kHitClipRate >= timing(hero_type(), FightMotion::Hit, 0, 0).duration) hero_.hit_clip = -1;
    }
    if (hero_.phase == HeroFight::Phase::Dying) {
        if (hero_.phase_time * s_.types().clip_rate() >= hero_.death_len) hero_.phase = HeroFight::Phase::Dead;
    }
    if (hero_dead()) {
        // phase_time zählt ab dem Tod. A hardcore hero stays down (0x541073).
        if (hero_.phase_time >= kHeroLie && !s_.character().hardcore()) respawn();
        return;
    }
    // Ring des Helden: 4 s, solange er kämpft, sonst 1 s mit einem Feind in der Nähe (350, mit Fernwaffe 1.000).
    if (hero_.target || arts_->playing())
        hero_.ring = time_ + 4.0;
    else if (tick && nearest_enemy(hero_ranged() ? 1000.0 : 350.0))
        hero_.ring = time_ + 1.0;
    if (arts_->act(dt, tick)) return;
    if (!hero_.target) {
        if (hero_.phase != HeroFight::Phase::Strike) hero_.phase = HeroFight::Phase::Idle;
    }
    Creature* t = hero_.target ? creature(hero_.target) : nullptr;
    CreatureFight* f = t ? ensure(hero_.target) : nullptr;
    const bool target_alive =
        t && f && f->phase != CreatureFight::Phase::Dying && f->phase != CreatureFight::Phase::Dead;

    bool chain = false;
    if (hero_.phase == HeroFight::Phase::Strike) {
        // A hit falls on the world's tick, the first one after its share of the motion (0x5375C0). The end of a last
        // strike does too, but the next strike of a chain waits as a queued motion and starts in the very frame in
        // which the running one has no more left than the blend time (0x594763): blows 0.867 s apart on average, seen
        // as 0.8 or 0.9 s (docs/module-combat.md "Counted fights").
        if (tick) hero_strike_hits(target_alive ? t : nullptr);
        // The blend time is 0.2 / (speed / 100) s (0x593320).
        chain =
            target_alive && (hero_.held || hero_.until_dead) && hero_.hits_done >= (hero_.second_hit_at > 0 ? 2 : 1);
        const double lead = chain ? 0.2 / (std::max)(0.01, double(hero_block().attack_speed) / 100.0) : 0.0;
        if ((tick || chain) && hero_.phase_time >= hero_.strike_len - lead) {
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
    hero_approach(*t, dt, tick, chain);
}

// The hits of the hero's running strike on the world's tick; target: the one he strikes while it lives, else null.
void Combat::hero_strike_hits(Creature* target) {
    if (!hero_.hits_done && hero_.phase_time >= hero_.hit_at) {
        hero_.hits_done = 1;
        if (hero_ranged()) {  // der Pfeil verlässt die Sehne (arrow trifft, was zuerst im Weg steht)
            arts_->loose_arrow(target ? target->x : hero_.aim_x, target ? target->y : hero_.aim_y);
        } else if (target) {
            hero_land_hit(*target);
        }
    }
    if (hero_.hits_done == 1 && hero_.second_hit_at > 0 && hero_.phase_time >= hero_.second_hit_at) {
        hero_.hits_done = 2;
        if (target) hero_land_hit(*target);
    }
}

// Herankommen: Band bis R + 45 (fight.md "The hero's attack").
void Combat::hero_approach(Creature& t, double dt, bool tick, bool chain) {
    Game& g = s_.game();
    const Hero& h = g.hero();
    const double d = dist(t.x, t.y, h.x, h.y);
    // Unter 1018 und 1019 schießt der Held (game/arts.h).
    if (d < 600.0 && t.floor == h.floor && arts_->shoots(d) && sees_cell(t, h.cell_x(), h.cell_y())) {
        if (tick) {
            g.stop();
            arts_->begin_shot(t);
            hero_.phase = HeroFight::Phase::Idle;
            if (hero_.strikes_left > 0) --hero_.strikes_left;
        }
        return;
    }
    double band = reach_to(t.id) + 45.0;
    if (hero_ranged()) {
        const bool seen = sees_cell(t, h.cell_x(), h.cell_y());
        if (d > kShootRange || !seen) hero_.come_on = true;
        band = !seen ? 0.0 : (hero_.come_on ? kComeOnRange : kShootRange);
    }
    if (d > band || t.floor != h.floor) {
        hero_follow(t, dt);
        return;
    }
    g.stop();
    hero_.come_on = false;
    face_hero_to(t.x, t.y);
    if (tick || chain) hero_start_strike(t.id);  // the first strike of a chain starts on the tick
}

// The hero walks after a foe beyond his band.
void Combat::hero_follow(const Creature& t, double dt) {
    Game& g = s_.game();
    hero_.repath -= dt;
    // A new order only for a foe that has moved: the melee just writes his place (0x4E4726), and the walk searches
    // again for another place alone (0x4F5EF3). Each search can turn him round beside a corner.
    const bool moved = t.x != hero_.sought_x || t.y != hero_.sought_y;
    const bool due = (hero_.repath <= 0 && moved) || g.hero().gait == Gait::Stand;
    if (!due) return;
    hero_.repath = 0.3;
    hero_.sought_x = t.x, hero_.sought_y = t.y;
    if (!g.walk_to(t.x, t.y, t.floor)) cancel();
}

void Combat::hero_start_strike(uint32_t target) {
    update_weapon();
    // Je Schlag, auch in der Kette, wählt das Original die Bewegung neu (0x4E500A, 0x4E7D15), mit eigenem
    // Trefferzeitpunkt je Variante.
    const int32_t ht = hero_type();
    MotionTiming m = timing(ht, FightMotion::Attack, hero_.weapon_class, 0);
    hero_.attack_variant = attack_variant_roll(random_, m.variants);
    if (hero_.attack_variant) m = timing(ht, FightMotion::Attack, hero_.weapon_class, hero_.attack_variant);
    // Tempo der Schlagbewegung (0x584FE0, 0x4E5229): Angriffstempo / 100 * Kette 1,0 * GameSpeed * Eigenfaktor.
    hero_.strike_rate =
        rules::attack_clip_rate(balance_, hero_block().attack_speed, 1.0f, m.speed > 0 ? m.speed : 1.0f);
    if (hero_.strike_rate <= 0.01) hero_.strike_rate = 1.0;
    hero_.strike_len = m.duration / hero_.strike_rate;
    hero_.hit_at = double(m.hit > 0 ? m.hit : 0.5f) * hero_.strike_len;
    // Zweiter Treffer (MotionDesc +0xA4) nur für die Klasse der Helden (fight.md "The second hit is the heroes'
    // class's alone").
    hero_.second_hit_at = m.hit2 > 0 && !hero_ranged() ? double(m.hit2) * hero_.strike_len : -1;
    hero_.hits_done = 0;
    hero_.phase = HeroFight::Phase::Strike;
    hero_.phase_time = 0;
    if (hero_.strikes_left > 0) --hero_.strikes_left;
    hero_.fight_until = time_ + 2.0;
    ++stats_.hero_strikes;
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::Swing, 0, target, 0, h.x, h.y, h.floor);
}

void Combat::hero_land_hit(Creature& c, const rules::StrikeContext* art, float arrow) {
    CreatureFight* f = ensure(c.id);
    if (!f) return;
    const Hero& h = s_.game().hero();
    const double d = dist(c.x, c.y, h.x, h.y);
    const int r = reach_to(c.id);
    if (!art && arrow == 0 && d > kHitReachPlayer * r) return;  // außer Reichweite: dieser Schlag trifft nichts
    const bool spell = art && art->spell;
    const uint32_t weapon_profile = spell ? 0 : hero_.weapon_profile;
    if (!spell && arrow == 0)  // der Schwung eines Schusses klingt beim Loslassen
        emit(CombatEvent::Kind::Woosh, 0, c.id, 0, c.x, c.y, c.floor,
             uint32_t(weapon_woosh_profile(hero_.weapon_class)), 5);
    rules::StrikeContext ctx;
    ctx.difficulty = difficulty_;
    ctx.attacker_player = true;
    ctx.attacker_weapon = holds_weapon(hero_.weapon_type);
    if (art) ctx = *art;
    ctx.survival_minutes = hero_.survival_minutes();
    ctx.event_factor *= (arrow > 0 ? arrow : 1.0f) * arts_->berserk_factor() * arts_->death_call_factor();
    if (c.remote && strike_hook_) {  // Mehrspieler: der Host rechnet
        if (cheat_kill_) ctx.fixed_damage[0] = 60000.0f;
        // ponytail: the packet has no field for the minutes, so the bonus goes after the resistance instead of before
        // it. Send them with the next change of the protocol.
        ctx.event_factor *= rules::survival_damage_factor(balance_, ctx.survival_minutes);
        f->ring = time_ + kRingShow;
        hero_.fight_until = time_ + 2.0;
        strike_hook_(c.id, ctx);
        return;
    }
    rules::StrikeResult res = rules::resolve_strike(balance_, random_, hero_block(), f->block, ctx);
    ctx.distance = int(d);
    if (res.hit) strike_items(c, *f, res, ctx);
    if (res.hit) res.damage = arts_->bloodlust_strike(res.damage);
    if (res.hit) arts_->frenzy_strike();
    if (cheat_kill_) {
        res.hit = true;
        res.damage = (std::max)(res.damage, f->health);
    }
    f->ring = time_ + kRingShow;
    hero_.fight_until = time_ + 2.0;
    turn_on_hero(c, *f);
    if (!res.hit) {
        emit(CombatEvent::Kind::Parade, 0, c.id, 0, c.x, c.y, c.floor, weapon_profile, 2);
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
    emit(CombatEvent::Kind::Hit, 0, c.id, res.damage, c.x, c.y, c.floor, weapon_profile, 1);
    if (f->health <= 0) {
        roll_creature_voice(random_);  // hit line at 0x532161 before the undead and DEATH rolls
        const rules::LastBlow blow = hero_blow(res, !spell && (art || arrow > 0));
        kill(c, *f, Slayer::Hero, &blow);
        return;
    }
    if (!ctx.periodic && rules::open_wound(random_, hero_block()))
        arts_->wound(c.id, res.damage, 10 * rules::difficulty_factor(difficulty_));
    if (hero_block().fireball_chance && random_.below(100) < hero_block().fireball_chance)
        arts_->queue_set_fireball(c.id);
    const bool low = double(f->health) < kCriticalVoice * double(f->block.max_health);
    if (f->voice) emit(CombatEvent::Kind::Hit, 0, c.id, 0, c.x, c.y, c.floor, f->voice, low ? 3 : 2);
    if (f->phase != CreatureFight::Phase::Strike) f->hit_clip = 0;
}

void Combat::kill(Creature& c, CreatureFight& f, Slayer by, const rules::LastBlow* blow) {
    f.health = 0;
    const bool for_good = !blow || !falls_to_rise(c, f, *blow);
    const uint32_t prey = f.target;
    f.target = 0;
    f.phase = CreatureFight::Phase::Dying;
    f.phase_time = 0;
    f.hit_clip = -1;
    c.fighting = true;
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
    roll_creature_voice(random_);  // DEATH at 0x533504 precedes the drops
    if (f.voice)
        emit(CombatEvent::Kind::Death, 0, c.id, 0, c.x, c.y, c.floor, f.voice, 7);
    else
        emit(CombatEvent::Kind::Death, 0, c.id, 0, c.x, c.y, c.floor);
    if (hero_.target == c.id) {
        hero_.target = 0;
        hero_.until_dead = false;
        hero_.strikes_left = 0;
    }
    if (for_good) credit_kill(c, f, by);
    // Die Sterbeaktion würfelt ihre Bewegung erst, nachdem Beute und Erfahrung vergeben sind (0x533BA8, 0x53ECA0).
    f.death_slot = death_clip_slot(random_, timing(c.type, FightMotion::Death, 0, 228).valid);
    f.death_len = timing(c.type, FightMotion::Death, 0, f.death_slot).duration;
    roll_blood(c.type);
    if (for_good && by != Slayer::None) count_kill(c);
    // Todesfunktion nach Beute und Erfahrung (0x53E915, 0x52F769): der erste Eintrag der Kreatur (0x4A71F0), vorher
    // gehen ihre Einträge für Tod und Sicht aus der Liste (0x464330), außer denen mit "wegw".
    c.dead = true;
    alarm_group(c, prey, 1);  // 0x5337CE: der Tod ruft die Gruppe immer
    if (c.death_function.empty()) return;
    calls_.push_back({c.id, c.death_function, true});
    if (!survives_death(c.death_function)) c.death_function.clear();
    if (!survives_death(c.sight_function)) {
        c.sight_function.clear();
        c.sight_pending = false;
    }
}

void Combat::credit_kill(Creature& c, CreatureFight& f, Slayer by) {
    const bool by_hero = by == Slayer::Hero;
    if (by_hero) ++stats_.kills;
    s_.events().emit(events::Kill{c.type, f.level, by_hero && !killer_player_, f.block.boss, f.block.champion});
    if ((by_hero && !killer_player_) || by == Slayer::Follower) {
        const float defense = rules::creature_defense(balance_, f.block, difficulty_);
        s_.character().set_last_foe({uint32_t(c.type), int(std::clamp(defense, 0.0f, 65535.0f))});
    }
    // Beute und Erfahrung nur für den Helden und die Seinen (ohne Töter vermutet nichts davon).
    if (by == Slayer::Hero || by == Slayer::Follower) {
        count_region_kill(c);
        if (const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c.type))) reward(c, f, *rec);
    }
}

// SetOnKill counts after the loot and before the death function, whoever killed (0x534795).
void Combat::count_kill(const Creature& c) {
    const std::string counted = s_.host().count_kill(c.type);
    if (!counted.empty()) calls_.push_back({0, counted, false});
}

int Combat::own_greed() const {
    return arts_ ? arts_->greed() : 0;
}

const CreatureRecord& Combat::paying_record(const Creature& c, const CreatureRecord& rec) const {
    const int32_t own = arts_ ? arts_->changed_from(c.id) : -1;
    const CreatureRecord* pay = own >= 0 ? s_.data().creatures.find(uint32_t(own)) : nullptr;
    return pay ? *pay : rec;
}

// Beute, dann Erfahrung (0x533BA8, items.md "Who drops"): die Beute rechnet noch mit der Stufe vor dem Aufstieg.
void Combat::reward(Creature& c, const CreatureFight& f, const CreatureRecord& rec) {
    // Beute (rules::roll_drops): Gegenstände an der Leiche (items.md "On the ground").
    rules::DropContext dc;
    dc.creature_type = uint32_t(c.type);
    dc.creature_class = rec.creature_class;
    dc.creature_level = f.level;
    // Schlägt ein Spieler zu (Mehrspieler), würfeln seine Stufe, Klasse und sein Glück die Beute; Fertigkeiten, Runen,
    // Künste und getragene Teile des Spielers kennt der Host nicht (Annahme: keine).
    const RemoteHero* killer = killer_player_ ? remote_hero(killer_player_) : nullptr;
    dc.hero_level = killer ? killer->block.level : hero_level();
    dc.hero_class = killer ? int(killer->hero_class) : s_.character().hero_class();
    if (!killer) {
        dc.hero_skills = s_.character().requirements().skills;
        dc.alchemy = hero_block().effects.alchemy;
    }
    dc.exp_b = rec.exp_b;
    dc.boss = f.block.boss;
    dc.champion = f.block.champion;
    dc.difficulty = difficulty_;
    dc.player_kill = true;
    dc.creature_id = c.id;
    dc.memory = &drop_memory_;
    if (!killer) {
        for (const auto& kv : s_.character().inventory().items())
            if (kv.second.category == rules::cat::Rune) ++dc.runes_carried;  // 0x5599B8
        for (const HeroArt& art : s_.character().arts()) dc.art_levels += art.level;
        for (uint32_t t : s_.character().inventory().worn_types())
            if (t) dc.worn.push_back(t);
    }
    if (!killer) dc.fight_minutes = hero_.survival_minutes();
    dc.luck = killer ? killer->block.luck : hero_block().luck;  // 840
    dc.greed = killer ? 0 : own_greed();                        // the Dwarf's 55 (effect 42)
    if (const ScriptDrop* sd = s_.host().drop_of(c.type)) {     // SetDrop (0x4B06D0)
        dc.script_item = uint32_t(sd->item);
        dc.script_chance = sd->chance;
    }
    dc.doll_exists = doll_exists();
    for (const rules::DropItem& d : rules::kill_drops(loot_, random_, dc)) lay_down(c, d);
    pay_experience(c, f, rec, killer);
}

// The voodoo doll comes once: not while one lies in the world or is carried (0x533E2E, cases 136 and 137).
bool Combat::doll_exists() const {
    for (const WorldObject& o : s_.population().objects())
        if (o.type == int32_t(rules::kVoodooDoll) && !o.gone) return true;
    const auto& carried = s_.character().inventory().items();
    return std::any_of(carried.begin(), carried.end(),
                       [](const auto& entry) { return entry.second.type == rules::kVoodooDoll; });
}

// Ort: die Kreatur (items.md "On the ground": durch einen Fehler des Originals landet die Beute etwa eine Einheit
// neben der Leiche); den Wurf auf den Boden macht das Paket interact.
void Combat::lay_down(const Creature& c, const rules::DropItem& item) {
    LootDrop drop;
    drop.item = item;
    drop.x = c.x;
    drop.y = c.y;
    drop.floor = c.floor;
    drop.from_creature = c.id;
    drop.time = time_;
    drops_.push_back(drop);
    ++stats_.drops;
    emit(CombatEvent::Kind::Loot, 0, c.id, int(drops_.size() - 1), c.x, c.y, c.floor);
}

void Combat::drop_weapon(Creature& c, const CreatureFight& f) {
    const uint32_t type = creature_weapon(c);
    if (!type) return;
    const rules::DifficultyRules dr = rules::difficulty_rules(balance_, difficulty_);
    rules::DropItem item;
    item.type = type;
    item.category = item.rolled_category = rules::cat::Weapon;
    item.level = rules::bronze_level(f.level, dr.off_level_proz, dr.base_off_level);
    const rules::MadeItem made = rules::make_item(loot_, random_, type, item.level, difficulty_, 0);
    item.values = made.values;
    item.name_key = made.name_key;
    lay_down(c, item);
    c.equipment.erase(std::remove(c.equipment.begin(), c.equipment.end(), int32_t(type)), c.equipment.end());
    refresh_block(c.id);
}

// Erfahrung (rules::kill_experience, 0x57D860).
void Combat::pay_experience(const Creature& c, const CreatureFight& f, const CreatureRecord& rec,
                            const RemoteHero* killer) {
    const rules::DifficultyRules dr = rules::difficulty_rules(balance_, difficulty_);
    rules::KillContext k;
    k.creature_level_bronze = rules::bronze_level(f.level, dr.off_level_proz, dr.base_off_level);
    k.hero_level = killer ? killer->block.level : hero_level();
    // A changeling pays by its own type, though it drops by the animal's (0x57D860 reads the stats' type).
    const CreatureRecord& pay = paying_record(c, rec);
    k.exp_a = pay.exp_a;
    k.exp_b = pay.exp_b;
    k.difficulty = difficulty_;
    k.boss = f.block.boss;
    k.champion = f.block.champion;
    const rules::CombatBlock& kb = killer ? killer->block : hero_block();
    k.bonus_percent = kb.experience_percent;                         // 843
    k.blue_potion = !killer && s_.character().potions().mentor > 0;  // another player sends it in his block
    const uint32_t xp = uint32_t(float(rules::kill_experience(balance_, k)) * kb.experience_factor);
    share_experience(c, f.raised ? 0 : xp, killer_player_);
}

void Combat::hero_dies() {
    const Hero& h = s_.game().hero();
    s_.character().set_health(0);
    hero_.phase = HeroFight::Phase::Dying;
    hero_.phase_time = 0;
    hero_.hit_clip = -1;
    hero_.target = 0;
    hero_.strikes_left = 0;
    hero_.until_dead = false;
    hero_.fight_until = time_;
    const int32_t ht = hero_type();
    hero_.death_slot = death_clip_slot(random_, timing(ht, FightMotion::Death, 0, 228).valid);
    hero_.death_len = timing(ht, FightMotion::Death, 0, hero_.death_slot).duration;
    roll_blood(ht);
    s_.game().stop();
    arts_->reset();
    s_.character().potions() = HeroPotions();
    // Goldverlust (0x53E4A8): 1/20 Bronze .. 1/2 Niob.
    HeroInventory& inv = s_.character().inventory();
    inv.set_gold(inv.gold() - rules::death_gold_toll(inv.gold(), difficulty_));
    ++hero_.deaths;
    hero_.survived = 0;  // 0x4246D0
    ++stats_.hero_deaths;
    s_.events().emit(events::HeroDeath{hero_level()});
    emit(CombatEvent::Kind::HeroDeath, 0, 0, 0, h.x, h.y, h.floor, hero_.voice, 7);
    // Kreaturen lassen ab.
    for (auto& kv : fights_) {
        CreatureFight& f = kv.second;
        if (f.target == 0 && (f.phase == CreatureFight::Phase::Engaged || f.phase == CreatureFight::Phase::Strike ||
                              f.phase == CreatureFight::Phase::Flee)) {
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

void Combat::lay_hero_dead() {
    hero_.phase = HeroFight::Phase::Dead;
    hero_.phase_time = 0;
}

void Combat::respawn() {
    // An den Heimatpunkt (+0x2B9, Sprung bei 0x5413ED) mit vollem Leben; Stufe, Erfahrung und Gegenstände bleiben.
    s_.game().place_hero(home_);
    hero_.phase = HeroFight::Phase::Idle;
    hero_.phase_time = 0;
    set_hero_health(hero_max_health());
    hero_.regen = rules::RegenAccumulator();
    hero_.fight_until = 0;
    const Hero& h = s_.game().hero();
    emit(CombatEvent::Kind::Respawn, 0, 0, hero_health(), h.x, h.y, h.floor);
}

void Combat::update_corpse(Creature& c, CreatureFight& f) {
    if (f.second_life == SecondLife::Pending) {
        rise_when_due(c, f);
        return;
    }
    // Leiche verschwindet nach 20 s ab dem Tod (Todesbewegung eingerechnet).
    if (!body_held(c) && f.phase_time + f.death_len / s_.types().clip_rate() >= kCorpseVanish) c.gone = true;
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
            update_corpse(c, f);
            return;
        case CreatureFight::Phase::Idle:
            return;
        default:
            break;
    }
    // Verwirrt oder zurückgestoßen (game/arts.h): kein Weg, keine Entscheidung, ein Schlag bricht ab.
    if (arts_->holds(c.id) || (hero_unseen() && !f.target)) {
        c.way.clear();
        c.way_floor.clear();
        c.next = 0;
        c.stride = Stride::Stand;
        if (f.phase == CreatureFight::Phase::Strike || f.phase == CreatureFight::Phase::Flee) {
            f.phase = CreatureFight::Phase::Engaged;
            f.phase_time = 0;
        }
        return;
    }
    // Mehrspieler: wer einen Helden angreift, hält sich an den nächsten (Wechsel nur zwischen den Takten des Schlags).
    if (!remote_.empty() && tick && f.phase == CreatureFight::Phase::Engaged &&
        (f.target == 0 || is_remote_hero_id(f.target)))
        f.target = pick_player_target(c, f);
    const FoeSpot foe = foe_spot(c, f);
    if (f.target && foe.lost && f.phase != CreatureFight::Phase::Strike) {
        stand_down(c, f);
        return;
    }
    if (f.phase == CreatureFight::Phase::Strike) {
        if (tick) update_strike(c, f, foe);  // Treffer, Ende und Kette auf dem Takt der Welt, wie beim Helden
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
    if (f.pause) {
        f.pause = false;
        return;
    }
    decide_engaged(c, f, foe);
}

// Ort und Zustand des Gegners: der Held, ein Held eines Spielers oder die Kreatur eines Attack.
Combat::FoeSpot Combat::foe_spot(const Creature& c, const CreatureFight& f) const {
    const Hero& h = s_.game().hero();
    FoeSpot foe;
    foe.x = h.x, foe.y = h.y;
    foe.cell_x = h.cell_x(), foe.cell_y = h.cell_y(), foe.floor = h.floor;
    foe.reach = reach_to(c.id);
    foe.lost = hero_dead();
    if (is_remote_hero_id(f.target)) {
        const RemoteHero* rh = remote_hero(uint8_t(f.target - kRemoteHeroBase));
        foe.lost = !rh || rh->dead || !rh->has_block;
        if (rh) {
            foe.x = rh->x, foe.y = rh->y;
            foe.cell_x = unit_to_cell(rh->x), foe.cell_y = unit_to_cell(rh->y), foe.floor = rh->floor;
            foe.reach = reach_to_remote(c, *rh);
        }
    } else if (f.target) {
        const Creature* t = creature(f.target);
        const CreatureFight* tf = fight(f.target);
        foe.lost = !t || (tf && is_down(*tf));
        if (t) {
            foe.x = t->x, foe.y = t->y;
            foe.cell_x = t->cell_x(), foe.cell_y = t->cell_y(), foe.floor = t->floor;
            foe.reach = (type_size(c.type, creature_weapon(c) != 0) + type_size(t->type, creature_weapon(*t) != 0)) / 2;
        }
    }
    foe.dist = dist(c.x, c.y, foe.x, foe.y);
    return foe;
}

void Combat::update_strike(Creature& c, CreatureFight& f, const FoeSpot& foe) {
    if (!f.hit_done && f.phase_time >= f.hit_at) {
        f.hit_done = true;
        if (arts_->confused(c.id)) {
            // confused mid-strike: nothing lands
        } else if (f.cast.spell) {
            spells_->act(c, f);
            if (f.phase != CreatureFight::Phase::Strike) return;  // the hero fell by it
        } else if (f.target) {
            strike_creature(c, f);
            if (f.phase != CreatureFight::Phase::Strike) return;  // das Ziel ist gefallen
        } else {
            creature_land_hit(c, f);
            if (hero_dead()) return;
            if (f.swoop) {
                land_flyer(c, f);
                return;
            }
        }
    }
    if (f.phase_time >= f.strike_len) end_strike(c, f, foe);
}

void Combat::end_strike(Creature& c, CreatureFight& f, const FoeSpot& foe) {
    // Kette (fight.md "The strike's end and its chain"): Ziel lebt, steht näher als R + 30 und ist zu sehen;
    // Typen mit Marke dann in einem von vier Fällen, alle anderen immer.
    const bool chain = !f.cast.spell && !foe.lost && !arts_->confused(c.id) && foe.dist < foe.reach + 30.0 &&
                       sees_cell(c, foe.cell_x, foe.cell_y) && (!chain_marked(c.type) || (random_.next() & 3) == 0);
    if (chain) {
        creature_start_strike(c, f, true);
        return;
    }
    // Die KI braucht danach zwei Takte (Zustand 4: Unterzustand 6, dann 2; übernommen, fight.md).
    f.pause = !f.cast.spell || f.cast.spell == kBowShot;  // the shot: 0x4DCB80, 0x53AB6F
    // An ally's cast ends idle: she has no fight to stay in (creature_specials.cpp).
    const bool ally_cast = f.cast.spell && !f.hostile;
    if (ally_cast) f.target = 0;
    f.cast.spell = 0;
    f.phase = ally_cast ? CreatureFight::Phase::Idle : CreatureFight::Phase::Engaged;
    f.phase_time = 0;
}

void Combat::decide_engaged(Creature& c, CreatureFight& f, const FoeSpot& foe) {
    // Der Befehl eines Skripts gegen eine Kreatur hält keine Leine zur Heimat (eigene Festlegung).
    const double home = f.target && !is_remote_hero_id(f.target) ? 0.0 : dist(c.x, c.y, c.home_x, c.home_y);
    if (foe.lost || foe.dist > kGiveUp || home > kLeash || c.floor != foe.floor) {
        stand_down(c, f);
        s_.brain().order_walk(c, c.home_x, c.home_y, Stride::Walk);
        return;
    }
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c.type));
    const int creature_class = rec ? rec->creature_class : 0;
    if (try_flee(c, f, foe.dist, creature_class)) return;
    const bool confused = arts_->confused(c.id);  // it comes on and stands, no strike and no cast (0x4E0509)
    if (!confused && spells_->decide(c, f, foe.dist, foe.reach)) return;
    if (!f.target && !f.swoop && hero_block().effects.cage > 0 && rules::swooping_type(c.type))
        f.swoop = random_.below(4) == 3;
    if (foe.dist > foe.reach + 15.0) {
        // Herankommen (fight.md "Places"): Ziel ist der Ort des Helden, neu, wenn er sich weiter als 20 bewegt hat.
        const bool moved = dist(f.order_x, f.order_y, foe.x, foe.y) > 20.0;
        if (!c.moving() || moved) {
            const Stride st = come_on_runs(random_, creature_class) ? Stride::Run : Stride::Walk;
            if (s_.brain().order_walk(c, foe.x, foe.y, st, !c.moving())) {
                f.order_x = foe.x;
                f.order_y = foe.y;
            }
        }
        // Am Rand des Bandes anhalten.
        return;
    }
    if (confused || !sees_cell(c, foe.cell_x, foe.cell_y)) {
        if (confused) c.stride = Stride::Stand;
        return;
    }
    creature_start_strike(c, f, false);
}

// Flucht, nicht für die Klassen 1 und 5 (fight.md "Melee: the AI's state 4").
bool Combat::try_flee(Creature& c, CreatureFight& f, double d, int creature_class) {
    const bool flees = !f.target && !f.fled && !f.block.boss && creature_class != 1 && creature_class != 5 &&
                       f.health * 3 <= f.block.max_health && d < kFleeRange &&
                       hero_.phase != HeroFight::Phase::Strike && random_.next() % 8 == 0;
    if (!flees) return false;
    const Hero& h = s_.game().hero();
    const double ax = (c.x - h.x) / (std::max)(d, 1.0), ay = (c.y - h.y) / (std::max)(d, 1.0);
    if (!s_.brain().order_walk(c, c.x + ax * kFleeDistance, c.y + ay * kFleeDistance, Stride::Run)) return false;
    f.fled = true;
    f.phase = CreatureFight::Phase::Flee;
    f.phase_time = 0;
    ++stats_.flights;
    return true;
}

void Combat::creature_start_strike(Creature& c, CreatureFight& f, bool chained) {
    f.cast.spell = 0;
    c.way.clear();
    c.way_floor.clear();
    c.next = 0;
    c.stride = Stride::Stand;
    const Hero& h = s_.game().hero();
    const Creature* t = f.target ? creature(f.target) : nullptr;
    double px = t ? t->x : h.x, py = t ? t->y : h.y;
    if (is_remote_hero_id(f.target)) remote_target_point(f.target, &px, &py);
    const double dx = px - c.x, dy = py - c.y, l = std::sqrt(dx * dx + dy * dy);
    if (l > 1e-6) {
        c.dir_x = dx / l;
        c.dir_y = dy / l;
    }
    const MotionTiming m = timing(c.type, FightMotion::Attack, creature_weapon_class(c), 0);
    f.strike_rate = rules::attack_clip_rate(balance_, f.block.attack_speed, 1.0f, m.speed > 0 ? m.speed : 1.0f);
    if (f.strike_rate <= 0.01) f.strike_rate = 1.0;
    f.strike_len = m.duration / f.strike_rate;
    f.hit_at = double(m.hit > 0 ? m.hit : 0.5f) * f.strike_len;  // Kreaturen: ein Treffer je Schlag
    f.hit_done = false;
    f.chained = chained;
    // Parade (0x4E4ECF..0x4E4EED): jede Kreatur würfelt am Anfang eines Schlags ohne Kette rand() & 3; bei 1 pariert
    // sie, wenn der Held selbst kämpft und ihr Modell den Abwehrplatz hat (die Abwehr selbst ist nicht nachgebaut).
    if (!chained) random_.next();
    f.phase = CreatureFight::Phase::Strike;
    f.phase_time = 0;
    f.hit_clip = -1;
    ++stats_.creature_strikes;
    // Stimme ATTACK nur bei einem Schlag ohne Kette (0x4E52D1).
    if (!chained && f.voice) emit(CombatEvent::Kind::Swing, c.id, f.target, 0, c.x, c.y, c.floor, f.voice, 1);
}

// Schlag einer Kreatur gegen eine andere: dieselbe Auflösung wie gegen den Helden, ohne Spieler auf einer Seite.
void Combat::strike_creature(Creature& c, CreatureFight& f) {
    if (is_remote_hero_id(f.target)) {
        strike_remote_hero(c, f);
        return;
    }
    Creature* t = creature(f.target);
    CreatureFight* tf = t ? ensure(f.target) : nullptr;
    if (!tf || is_down(*tf)) return;
    const int r = (type_size(c.type, creature_weapon(c) != 0) + type_size(t->type, creature_weapon(*t) != 0)) / 2;
    if (dist(c.x, c.y, t->x, t->y) > kHitReachCreature * r) return;
    emit(CombatEvent::Kind::Woosh, c.id, t->id, 0, t->x, t->y, t->floor,
         uint32_t(weapon_woosh_profile(creature_weapon_class(c))), 5);
    rules::StrikeContext ctx;
    ctx.difficulty = difficulty_;
    ctx.attacker_weapon = creature_weapon(c) != 0;
    const rules::StrikeResult res = rules::resolve_strike(balance_, random_, f.block, tf->block, ctx);
    // Das Ziel erfährt vom Befehl nichts und wehrt sich aus eigenem Antrieb, hier nach dem ersten Schlag.
    if (tf->phase == CreatureFight::Phase::Idle) {
        tf->target = c.id;
        tf->phase = CreatureFight::Phase::Engaged;
        tf->phase_time = 0;
        t->fighting = true;
    }
    alarm_group(*t, tf->target, 3);
    if (!res.hit) {
        emit(CombatEvent::Kind::Parade, c.id, t->id, 0, t->x, t->y, t->floor, creature_weapon_profile(c), 2);
        return;
    }
    arts_->on_creature_strike(c.id, t->id, (std::min)(res.damage, (std::max)(0, tf->health)));
    tf->health -= res.damage;
    emit(CombatEvent::Kind::Hit, c.id, t->id, res.damage, t->x, t->y, t->floor, creature_weapon_profile(c), 1);
    if (tf->health <= 0) {
        const rules::LastBlow blow = blow_of(res);
        kill(*t, *tf, c.follows() || arts_->converted(c.id) ? Slayer::Follower : Slayer::Other, &blow);
        arts_->raised_kill(c.id, t->id);
        stand_down(c, f);
    } else if (tf->phase != CreatureFight::Phase::Strike) {
        tf->hit_clip = 0;
    }
}

void Combat::creature_land_hit(Creature& c, CreatureFight& f) {
    if (hero_dead()) return;
    const Hero& h = s_.game().hero();
    const double d = dist(c.x, c.y, h.x, h.y);
    const int r = reach_to(c.id);
    if (d > kHitReachCreature * r) return;
    if (arts_->spares_hero()) return;
    const int kind = creature_weapon_class(c);
    if ((kind == 7 || kind == 12 || kind == 13) && arts_->turns_arrow(f.level)) return;
    emit(CombatEvent::Kind::Woosh, c.id, 0, 0, h.x, h.y, h.floor,
         uint32_t(weapon_woosh_profile(creature_weapon_class(c))), 5);
    rules::StrikeContext ctx;
    ctx.difficulty = difficulty_;
    ctx.defender_player = true;
    ctx.attacker_weapon = creature_weapon(c) != 0;
    ctx.gold = s_.character().inventory().gold();
    const rules::StrikeResult res = rules::resolve_strike(balance_, random_, f.block, hero_block(), ctx);
    if (res.gold_spent) s_.character().inventory().spend_gold(res.gold_spent);
    hero_.fight_until = (std::max)(hero_.fight_until, time_ + 2.0);
    if (!res.hit) {
        emit(CombatEvent::Kind::Parade, c.id, 0, 0, h.x, h.y, h.floor, creature_weapon_profile(c), 2);
        return;
    }
    hero_takes_damage(c.id, f.level, res.damage, creature_weapon_profile(c));
}

void Combat::number_on_hero(int damage) {
    const Hero& h = s_.game().hero();
    DamageNumber n;
    n.x = h.x;
    n.y = h.y;
    n.height = s_.game().hero_height();
    n.floor = h.floor;
    n.value = damage;
    n.by_hero = false;
    numbers_.push_back(n);
}

void Combat::hero_burns(int damage) {
    stats_.damage_taken += damage;
    set_hero_health(hero_health() - damage);
    number_on_hero(damage);
}

void Combat::hero_drained(int damage) {
    if (protected_ && damage >= hero_health()) {
        ++saves_;
        set_hero_health(hero_max_health());
        return;
    }
    hero_burns(damage);
    if (hero_health() <= 0) hero_dies();
}

void Combat::hero_takes_damage(uint32_t attacker, int attacker_level, int damage, uint32_t profile) {
    const Hero& h = s_.game().hero();
    int knocked = damage;
    if (rules::knockdown(random_, attacker_level, hero_level(), damage, hero_health(), hero_.knockdown, knocked))
        damage = knocked;
    damage = arts_->guard(damage);  // die Wächterfledermäuse (0x54E350), vor der Todesprüfung
    // Ein tödlicher Schlag auf den Reiter lässt ihm 1 Leben und tötet das Pferd (0x56F8DB, docs/module-horses.md).
    if (s_.has_horses()) s_.horses().absorb_lethal(damage, hero_health());
    if (protected_ && damage >= hero_health()) {
        ++saves_;
        set_hero_health(hero_max_health());
        damage = 0;
    }
    ++stats_.creature_hits;
    stats_.damage_taken += damage;
    set_hero_health(hero_health() - damage);
    number_on_hero(damage);
    emit(CombatEvent::Kind::Hit, attacker, 0, damage, h.x, h.y, h.floor, profile, 1);
    if (hero_health() <= 0) {
        hero_dies();
        return;
    }
    // Stimme des Helden beim Treffer (vermutet: in einem von drei Fällen, Gruppe NORMALHIT).
    if (hero_.voice && random_.next() % 3 == 0) {
        const bool low = double(hero_health()) < kCriticalVoice * double(hero_max_health());
        emit(CombatEvent::Kind::Hit, attacker, 0, 0, h.x, h.y, h.floor, hero_.voice, low ? 3 : 2);
    }
    if (hero_.phase != HeroFight::Phase::Strike) hero_.hit_clip = 0;
}

void Combat::footsteps(double dt) {
    (void)dt;
    // Schritte (sound.md, 0x68EB90, 0x639080): Profil 102, 103 für die Typen 1, 6, 7, 9; Gruppe nach Boden (Gras 1,
    // Stein 5, Holz 7 ...), zu den Fußzeitpunkten der Laufbewegung. Boden: draußen Gras, in Stockwerken Holz
    // (vermutet, die Bodenart der Zelle ist nicht gelesen).
    const Hero& h = s_.game().hero();
    if (h.gait == Gait::Stand || hero_dead()) {
        hero_.step_phase = -1;
        return;
    }
    const int32_t ht = hero_type();
    const FightMotion gait = h.gait == Gait::Walk ? FightMotion::Walk : FightMotion::Run;
    const MotionTiming m = timing(ht, gait, hero_.weapon_class, 0);
    if (m.duration <= 0.01) return;
    const double frac = std::fmod(h.clip_time, m.duration) / m.duration;
    if (hero_.step_phase >= 0) {
        for (int i = 0; i < 2; ++i) {
            const double f = m.feet[i];
            if (motion_passed(hero_.step_phase, frac, f)) {
                const uint32_t profile = (ht == 1 || ht == 6 || ht == 7 || ht == 9) ? 103 : 102;
                emit(CombatEvent::Kind::Footstep, 0, 0, i, h.x, h.y, h.floor, profile, h.floor > 0 ? 7 : 1);
            }
        }
    }
    hero_.step_phase = frac;
}

}  // namespace sacred::game
