#include "game/arts.h"
#include "game/creature_spells.h"

#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/arts_classes.h"
#include "game/combat.h"
#include "game/game.h"
#include "game/hero_character.h"
#include "game/horses.h"
#include "game/path.h"
#include "game/session.h"
#include "game/shown_damage.h"
#include "game/terrain.h"
#include "gamedata/gamedata.h"
#include "rules/character.h"
#include "rules/item_rules.h"

namespace sacred::game {
namespace {

constexpr double kPi = 3.14159265358979323846;
// Attacke: ein Schlag trifft das Ziel bis Reichweite + 45, sonst die nächste Kreatur darin (0x5038F0).
constexpr double kFlurryReach = 45.0;
// Rückstoß (0x594D12): 400 Einheiten je Sekunde, danach 3 s still (0x531AF7).
constexpr double kSlideSpeed = 400.0, kKnockHold = 3.0;
// Steinhaut und Glaubensstärke wirken 1,6 s nach der Tat (0x7853E0), die Steinhaut im Takt des Zaubers.
constexpr double kLateBoon = 1.6;
// Geschosse unter 1018 und 1019 (0x5A6680): Abstand, ab dem 1018 schießt, und wie weit der Held zum Schuss geht.
constexpr double kStaffShot = 200.0;
constexpr uint32_t kBfgStaff = 3809;  // SeraBFG, the weapon of 1018
// Harter Schlag mit Fernwaffe (aus 1066 wird 1062, OpenSacred arts.md "The bow's arts"): die Kunst schießt, der Pfeil
// fliegt wie der des Spinnenpfeils bis 900, der Held geht nicht heran.
constexpr double kArtArrowSpeed = 600.0, kArtArrowLife = 1.5, kArtArrowRange = kArtArrowSpeed * kArtArrowLife;
// Treffergröße eines Geschosses (items.pak +0x14, 0 heißt 50).
constexpr double kBoltSize = 50.0;
// Wirkungen für die Darstellung: ein Ort näher als das am Helden ist "bei ihm", höchstens so viele Ereignisse liegen
// bereit.
constexpr double kSelfReach = 30.0;
constexpr size_t kMaxFx = 128;
// Töne (docs/re/sound.md "Spells and arts", Kennungen in sound.pak).
constexpr uint16_t kSoundLightning = 2041, kSoundFireballHit = 2001, kSoundPlasma = 2072, kSoundBfg = 2073;

double dist(double ax, double ay, double bx, double by) {
    return std::hypot(ax - bx, ay - by);
}

bool in(int v, int lo, int hi) {
    return v >= lo && v <= hi;
}

// Bewegung einer Waffenkunst nach dem, was der Held hält (OpenSacred arts.md "The arts' clips" und "The other
// classes' clips"): Platz (0 ein Angriffsschlag), Faktor und ob das Angriffstempo gilt (sonst Tempo 1).
struct Clip {
    int slot = 0;
    float rate = 1.0f;
    bool attack_speed = true;
};

Clip art_clip(int id, int c) {
    auto pick = [c](int c0, int c2, int c3, int c4, int c8, int other) {
        return c == 0 ? c0 : c == 2 ? c2 : c == 3 ? c3 : c == 4 ? c4 : c == 8 ? c8 : other;
    };
    switch (id) {
        case 1071:
            if (c == 2) return {212};
            if (c == 4) return {214};
            if (c == 8) return {216};
            return {211, 0.73f};
        case 1069:
            return {153};
        case 1072:
            return {81, 1.0f, false};
        case 1020:
            return {149, 1.0f, false};
        case 1054:
            return {148, 1.6f, false};
        case 1017:
            return {147, 1.0f, false};
        case 1018:
            return {149, 1.0f, false};
        case 1019:
            return {152, 1.0f, false};
        case 1059:
            return {pick(210, 212, 213, 211, 216, 211)};
        case 1057:
            return {pick(220, 221, 222, 220, 220, 220)};
        case 1058:
            return {pick(201, 203, 204, 202, 207, 202)};
        case 1060:
            return {148, 1.0f, false};
        case 1003:
            return {144, 1.0f, false};
        case 1013:
            return {147, 1.0f, false};
        case 1067:
            return {pick(210, 212, 211, 211, 216, 211)};
        case 1066:
            return {c == 1 ? 202 : pick(145, 203, 0, 205, 207, 0)};
        case 1065:
            return {pick(219, 221, 220, 223, 225, 220)};
        case 1068:
            return {144, 1.0f, false};
        case 1063:
            return {c == 0 ? 210 : c == 4 ? 214 : c == 5 ? 215 : 211};
        case 1062:
            return {c == 0 ? 201 : c == 4 ? 205 : c == 5 ? 206 : 202};
        case 1061:
            return {c == 0 ? 219 : c == 4 ? 223 : c == 5 ? 224 : 220};
        case 1064:
        case 1009:
            return {c == 2 || c == 3 ? 147 : 146, 1.0f, false};
        case 1002:
            return {c == 0 ? 210 : c == 4 ? 214 : c == 5 ? 215 : 211, 1.0f, false};
        case 1001:
            return {0, 1.0f, false};
        case 1000:
            return {c == 5 ? 224 : pick(219, 221, 220, 223, 225, 220), 1.0f, false};
        case 1040:
        case 1075:
            return {pick(210, 212, 211, 211, 216, 211)};
        case 1039:
        case 1074:
            return {c == 0 ? 201 : 0};
        case 1038:
        case 1073:
            return {c == 0 ? 219 : c == 8 ? 225 : 221};
        case 1041:
        case 1076:
            return {151, 1.0f, false};
        case 1080:
            return {c == 13 || c == 14 ? 248 : pick(210, 212, 213, 211, 216, 211), 1.0f, false};
        case 1079:
            return {c == 13 ? 247 : c == 14 ? 148 : pick(201, 203, 204, 202, 207, 202), 1.0f, false};
        case 1078:
            return {c == 13 || c == 14 ? 248 : pick(219, 221, 222, 220, 220, 220), 1.0f, false};
        case 1092:
            return {pick(210, 212, 213, 211, 216, 211), 1.0f, false};
        default: {
            ArtMotion m;
            if (class_motion(id, c, m) && m.style == ArtStyle::Special) return {m.slot, m.rate, m.attack_speed};
            return {};
        }
    }
}

// Bewegungsplatz eines Zaubers (0x522030).
int spell_slot(int id) {
    ArtMotion m;
    if (class_motion(id, 0, m) && m.style == ArtStyle::Spell) return m.slot;
    switch (id) {
        case 2:
        case 18:
        case 27:
            return 163;
        case 5:
        case 33:
        case 37:
        case 58:
        case 59:
            return 155;
        case 7:
            return 161;
        case 13:
        case 28:
            return 158;
        case 17:
        case 20:
        case 21:
        case 22:
        case 30:
        case 31:
        case 32:
            return 157;
        case 19:
            return 159;
        case 24:
            return 162;
        case 42:
            return 160;
        default:
            return 154;
    }
}

// Anteil der Bewegung, der noch aussteht, wenn der Zauber wirkt (0x521D60, Tabelle 0x521F04).
double spell_share(int id) {
    ArtMotion m;
    if (class_motion(id, 0, m) && m.style == ArtStyle::Spell) return m.share;
    switch (id) {
        case 42:
            return 0.9;
        case 37:
            return 0.8;
        case 24:
            return 0.7;
        case 5:
            return 0.66;
        case 15:
        case 33:
            return 0.65;
        case 2:
        case 18:
        case 19:
        case 27:
            return 0.56;
        case 7:
        case 13:
        case 28:
        case 58:
        case 63:
            return 0.5;
        case 59:
            return 0.2;
        default:
            return 0.35;  // 17, 20, 21, 22, 30, 31, 32
    }
}

// Ton zu Beginn des Wirkens (0x51E110).
uint16_t cast_sound(int id) {
    ArtMotion m;
    if (class_motion(id, 0, m)) return m.cast_sound;
    switch (id) {
        case 2:
            return 2013;
        case 5:
            return 2000;
        case 7:
            return 2086;
        case 13:
            return 2034;
        case 15:
            return 2030;
        case 17:
            return 2035;
        case 18:
            return 2038;
        case 19:
            return 2033;
        case 20:
            return 2037;
        case 21:
            return 2032;
        case 22:
            return 2039;
        case 24:
            return 2003;
        case 30:
            return 2021;
        case 31:
            return 2051;
        case 33:
            return 2043;
        case 37:
            return 2059;
        case 63:
            return 2122;
        default:
            return 0;
    }
}

// Ton bei der Tat (0x522480); 1018 beim Beginn (0x790CE0). Die eigenen Rufe der Künste stehen in arts_cry.cpp.
uint16_t act_sound(int id) {
    ArtMotion m;
    if (class_motion(id, 0, m)) return m.act_sound;
    switch (id) {
        case 7:
            return 2020;  // MAGE_HEALING, the object 784 (0x774330)
        case 13:
            return kSoundLightning;
        case 32:
            return 2042;  // the regeneration's object 836 (0x78B900)
        case 33:
            return 2011;
        case 42:
            return 2060;
        case 58:
            return 2108;
        case 59:
            return 2109;
        case 1019:
            return 2071;
        default:
            return 0;
    }
}
uint16_t start_sound(int id) {
    switch (id) {
        case 1018:
            return 2065;
        default: {
            ArtMotion m;
            if (class_motion(id, 0, m) && m.style == ArtStyle::Special) return m.start_sound;
            return cast_sound(id);
        }
    }
}

// Typen, die nie zurückgestoßen werden (0x4FC9D0).
bool never_knocked(int t) {
    static const int types[] = {52,  53,  55,  74,  88,  136, 137, 141, 144, 182, 183, 185,
                                237, 250, 251, 252, 336, 348, 360, 363, 365, 367, 701, 1249};
    if (in(t, 100, 103)) return true;
    return std::find(std::begin(types), std::end(types), t) != std::end(types);
}

}  // namespace

int weapon_art_slot(int id, int weapon_class) {
    return art_clip(id, weapon_class).slot;
}

ArtStyle art_style(int id) {
    switch (id) {
        case 1001:
        case 1039:
        case 1058:
        case 1062:
        case 1066:
        case 1070:
        case 1074:
        case 1079:
            return ArtStyle::Hardhit;
        case 1002:
        case 1040:
        case 1059:
        case 1063:
        case 1067:
        case 1071:
        case 1075:
        case 1080:
        case 1092:
            return ArtStyle::Flurry;
        case 1000:
        case 1038:
        case 1057:
        case 1061:
        case 1065:
        case 1069:
        case 1073:
        case 1078:
            return ArtStyle::Sweep;
        case 1020:
            return ArtStyle::Whirl;
        case 1041:
        case 1060:
        case 1068:
        case 1072:
        case 1076:
            return ArtStyle::Kick;
        case 1009:
        case 1064:
            return ArtStyle::ClipOnly;
        case 1003:
        case 1017:
            return ArtStyle::Jump;
        case 1013:
        case 1054:
            return ArtStyle::Blades;
        case 1018:
        case 1019:
            return ArtStyle::Boon;
        case 2:
        case 5:
        case 7:
        case 13:
        case 15:
        case 17:
        case 18:
        case 19:
        case 20:
        case 21:
        case 22:
        case 24:
        case 27:
        case 28:
        case 30:
        case 31:
        case 32:
        case 33:
        case 37:
        case 42:
        case 58:
        case 59:
        case 63:
            return ArtStyle::Spell;
        default: {
            ArtMotion m;
            return class_motion(id, 0, m) ? m.style : ArtStyle::None;
        }
    }
}

bool art_assumed(int id) {
    static const int ids[] = {24, 27, 28, 30, 31, 33, 37, 42, 58, 59, 63};
    ArtMotion m;
    if (class_motion(id, 0, m) && m.assumed) return true;
    return std::find(std::begin(ids), std::end(ids), id) != std::end(ids);
}

bool art_refused(int hero_class, uint16_t id, bool night) {
    if (hero_class != rules::kVampiressDay && hero_class != rules::kVampiressNight) return false;
    const bool day_only = id == 1022 || id == 1024 || id == 1026 || id == 1028;
    const bool night_only = id == 1025 || id == 1027 || id == 1029 || (id >= 1030 && id <= 1041);
    return night ? day_only : night_only;
}

int art_slot_count(const HeroCharacter& hero) {
    const int l = hero.level();
    const int by_level = l >= 30 ? 5 : l >= 16 ? 4 : l >= 8 ? 3 : l >= 2 ? 2 : 1;  // wie die Waffenplätze (0x95703C)
    return std::clamp((std::max)(by_level, hero.art_bar().min_slots), 1, 5);
}

const HeroArt* find_art(const HeroCharacter& hero, uint16_t id) {
    for (const HeroArt& a : hero.arts())
        if (a.id == id) return &a;
    return nullptr;
}

namespace {
// Bekannte Künste: erst Waffenkünste, dann Zauber, je in der Reihenfolge der Liste, ohne die der anderen Form.
std::vector<uint16_t> bar_order(const HeroCharacter& hero) {
    std::vector<uint16_t> out;
    for (const uint32_t kind : {2u, 1u})
        for (const HeroArt& a : hero.arts())
            if (a.kind == kind && a.id && !art_refused(hero.hero_class(), a.id, hero.art_bar().night))
                out.push_back(a.id);
    return out;
}
}  // namespace

void fill_art_bar(HeroCharacter& hero) {
    ArtBar& bar = hero.art_bar();
    const std::vector<uint16_t> order = bar_order(hero);
    for (uint16_t& id : bar.ids)
        if (id && !is_combo_slot(id) && !find_art(hero, id)) id = 0;
    for (uint16_t& slot : bar.ids) {
        if (slot) continue;
        for (const uint16_t id : order)
            if (std::find(std::begin(bar.ids), std::end(bar.ids), id) == std::end(bar.ids)) {
                slot = id;
                break;
            }
    }
    bar.selected = std::clamp(bar.selected, 0, art_slot_count(hero) - 1);
}

void cycle_art_slot(HeroCharacter& hero, int slot) {
    if (slot < 0 || slot >= 5) return;
    fill_art_bar(hero);
    ArtBar& bar = hero.art_bar();
    const std::vector<uint16_t> order = bar_order(hero);
    if (order.empty()) return;
    const auto at = std::find(order.begin(), order.end(), bar.ids[slot]);
    const uint16_t next = at == order.end() || at + 1 == order.end() ? order.front() : *(at + 1);
    // Liegt sie schon auf einem Platz, tauschen die beiden.
    for (uint16_t& other : bar.ids)
        if (other == next) other = bar.ids[slot];
    bar.ids[slot] = next;
}

bool put_art_in_slot(HeroCharacter& hero, int slot, uint16_t id) {
    if (slot < 0 || slot >= art_slot_count(hero) || (!is_combo_slot(id) && !find_art(hero, id))) return false;
    fill_art_bar(hero);
    ArtBar& bar = hero.art_bar();
    for (uint16_t& other : bar.ids)
        if (other == id) other = bar.ids[slot];
    bar.ids[slot] = id;
    bar.selected = slot;
    return true;
}

void bind_art_key(HeroCharacter& hero, int key, uint16_t id) {
    if (key < 0 || key >= 6 || !find_art(hero, id)) return;
    uint16_t(&keys)[6] = hero.art_bar().keys;
    const bool again = keys[key] == id;
    for (uint16_t& bound : keys)
        if (bound == id) bound = 0;
    keys[key] = again ? uint16_t(0) : id;
}

int art_name_text(int id) {
    if (const rules::SpellRecord* s = rules::known_spell(id)) return s->name;
    if (const rules::WeaponArtRecord* a = rules::known_weapon_art(id)) return a->name;
    return 0;
}

const char* art_order_name(ArtOrder o) {
    static const char* const names[] = {"beginnt",    "geht heran",       "noch nicht bereit",    "kein Ziel",
                                        "wirkt noch", "Held beschäftigt", "noch nicht umgesetzt", "geht nicht"};
    return names[size_t(o)];
}

HeroArts::HeroArts(Combat& combat, GameSession& session) : c_(combat), s_(session) {}

HeroCharacter& HeroArts::hero() const {
    return s_.character();
}

int HeroArts::level_of(const HeroArt& a) const {
    return (std::max)(1, int(a.level) + int(a.temp_level));
}

HeroArt* HeroArts::entry(uint16_t id) {
    for (HeroArt& a : hero().mutable_arts())
        if (a.id == id) return &a;
    return nullptr;
}

bool HeroArts::ready(uint16_t id) const {
    const HeroArt* a = find_art(hero(), id);
    return a && a->remaining <= 0.01f;  // 0x580DF0
}

void HeroArts::learn_all() {
    HeroCharacter& h = hero();
    const uint32_t bit = rules::hero_class_bit(h.hero_class());
    for (int id = 1; id < 1104; id = id == 72 ? 1000 : id + 1) {
        const rules::SpellRecord* sp = rules::known_spell(id);
        const rules::WeaponArtRecord* wa = rules::known_weapon_art(id);
        const uint32_t classes = sp ? sp->classes : wa ? wa->classes : 0;
        if ((classes & bit) && art_style(id) != ArtStyle::None) h.learn_art(sp ? 1 : 2, uint16_t(id), 1);
    }
    // Der Zwerg bekommt zum Ausprobieren eine Kanone in den Platz 14, ohne sie gehen 1085 bis 1087 nicht.
    if (h.hero_class() == rules::kDwarf && !h.inventory().equipped(14))
        h.inventory().add_equipped(make_inventory_item(s_.data(), 3015), 14);
    const ArtBar before = h.art_bar();
    h.art_bar() = ArtBar();
    std::copy(std::begin(before.keys), std::end(before.keys), h.art_bar().keys);
    h.art_bar().night = h.boost().night;
    h.art_bar().min_slots = 5;
    update_times();
    for (HeroArt& a : h.mutable_arts()) a.remaining = 0;
    fill_art_bar(h);
}

// Zeiten (0x571080, dann 0x565DC0): Wert der Stufe, mit Bonusstufen die halbe Zunahme, verkürzt durch Fertigkeiten;
// wächst eine Zeit, wächst die Restzeit mit (0x581F80).
void HeroArts::update_times() {
    std::vector<std::pair<int, int>> skills;
    for (const rules::SkillSlot& s : hero().block().skills) skills.push_back({s.id, s.level});
    for (HeroArt& a : hero().mutable_arts()) {
        const int L = a.level, b = a.temp_level;
        float t = 0;
        if (const rules::SpellRecord* s = rules::known_spell(a.id))
            t = rules::regeneration_with_bonus(rules::spell_regeneration(*s, L), rules::spell_regeneration(*s, L + b));
        else if (const rules::WeaponArtRecord* w = rules::known_weapon_art(a.id))
            t = rules::regeneration_with_bonus(rules::weapon_art_regeneration(*w, L),
                                               rules::weapon_art_regeneration(*w, L + b));
        else
            continue;
        t = rules::shortened_regeneration(c_.balance(), t, a.id, skills);
        if (a.regeneration > 0 && t > a.regeneration + 0.001f) a.remaining += t - a.regeneration;
        a.regeneration = t;
        a.remaining = std::clamp(a.remaining, 0.0f, t);
        if (a.factor <= 0) a.factor = 1.0f;
    }
}

namespace {
std::vector<rules::ArtSlot> to_slots(const std::vector<HeroArt>& arts) {
    std::vector<rules::ArtSlot> out;
    out.reserve(out.size() + arts.size());
    for (const HeroArt& a : arts) out.push_back({a.id, a.level, a.temp_level, a.regeneration, a.remaining, a.factor});
    return out;
}
}  // namespace

void HeroArts::regenerate(float dt) {
    update_times();
    const rules::CombatBlock& b = hero().block();
    float boost = 0;
    for (const Effect& e : effects_)
        if (e.from <= now_ && now_ < e.until) boost += e.arts_regen;
    const float art = rules::art_regen_speed(b.attributes[rules::kPhysRegen], boost * 100.0f + b.art_regen_bonus);
    float spell = rules::spell_regen_speed(b.attributes[rules::kMagRegen], boost * 100.0f + b.spell_regen_bonus);
    if (hero().hero_class() == rules::kDwarf) spell = art;  // 0x5796A0
    std::vector<HeroArt>& arts = hero().mutable_arts();
    std::vector<rules::ArtSlot> slots = to_slots(arts);
    rules::tick_arts(slots, spell, art, dt);
    for (size_t i = 0; i < arts.size(); ++i) arts[i].remaining = slots[i].remaining;
    regenerate_combos(dt);
}

// Benutzen (0x562470): einmal je Ausführung, die Zeit der Kunst auf alle ihrer Art.
void HeroArts::start_regen() {
    if (action_.started_regen) return;
    action_.started_regen = true;
    std::vector<HeroArt>& arts = hero().mutable_arts();
    if (combo_.run || combo_.mark) {  // the use goes to the combos, the single arts stay as they are
        if (const HeroArt* a = find_art(hero(), action_.id)) use_combos(a->regeneration);
        return;
    }
    std::vector<rules::ArtSlot> slots = to_slots(arts);
    for (size_t i = 0; i < arts.size(); ++i)
        if (arts[i].id == action_.id) rules::use_art(slots, i);
    for (size_t i = 0; i < arts.size(); ++i) arts[i].remaining = slots[i].remaining;
}

bool HeroArts::alive(uint32_t id) const {
    const CreatureFight* f = c_.fight(id);
    return c_.creature(id) &&
           (!f || (f->phase != CreatureFight::Phase::Dying && f->phase != CreatureFight::Phase::Dead));
}

double HeroArts::effect_left(uint16_t key) const {
    double left = 0;
    for (const Effect& e : effects_)
        if (e.key == key) left = (std::max)(left, e.until - now_);
    for (const Area& a : areas_)
        if (a.key == key && a.follows) left = (std::max)(left, a.until - now_);
    return left;
}

int HeroArts::art_light() const {
    for (const Area& a : areas_)
        if (a.key == 20 && a.follows && now_ < a.until) return (std::min)(700, 400 + 25 * a.index);
    return 0;
}

bool HeroArts::holds(uint32_t id) const {
    const auto it = held_.find(id);
    return it != held_.end() && (now_ < it->second.calm_until || now_ < it->second.hold_until || it->second.slide > 0);
}

bool HeroArts::confused(uint32_t id) const {
    const auto it = held_.find(id);
    return it != held_.end() && now_ < it->second.confused_until;
}

double HeroArts::held_left(uint32_t id) const {
    const auto it = held_.find(id);
    if (it == held_.end()) return 0;
    const Held& h = it->second;
    return (std::max)(0.0, (std::max)({h.calm_until, h.hold_until, h.confused_until}) - now_);
}

// The taker of effect 20 (0x586D80) gives the creature its type and flags back once the time is up.
void HeroArts::restore_changed(Creature& cr, Held& held) const {
    if (held.changed_until <= 0 || now_ < held.changed_until) return;
    cr.type = held.real_type;
    cr.flags = held.real_flags;
    held.changed_until = 0;
}

int32_t HeroArts::changed_from(uint32_t id) const {
    const auto it = held_.find(id);
    return it != held_.end() && it->second.changed_until > 0 ? it->second.real_type : -1;
}

bool HeroArts::converted(uint32_t id) const {
    const auto it = held_.find(id);
    return it != held_.end() && now_ < it->second.convert_until;
}

float HeroArts::health_regen_factor() const {
    float f = 1.0f;
    // Each record's value multiplies the regeneration value: +0x138 times 1 + v (0x57C35D).
    for (const Effect& e : effects_)
        if (e.from <= now_ && now_ < e.until && e.health_regen > 0) f *= e.health_regen;
    return f;
}

bool HeroArts::turns_arrow(int shooter_level) {
    for (const Effect& e : effects_)
        if (e.deflect > 0 && now_ < e.until) {
            const double c = 2.0 * (5.0 * e.deflect + 9.0);
            return double(c_.random().next() % 100) < 100.0 * c / (shooter_level + 9.0 + c);
        }
    return false;
}

// 0x561860: the chance c / (caster level + 9 + c) with c = 5 L + 9. Only 1046 shares the turned damage, times
// 1 + 0.05 L, among the hostile creatures within 173 (a squared 30,000); the Mage's shield wall (30) drops the spell.
bool HeroArts::turns_spell(int caster_level, int damage) {
    for (const Effect& e : effects_) {
        if (e.spell_ward <= 0 || now_ >= e.until) continue;
        const double c = 5.0 * e.spell_ward + 9.0;
        if (double(c_.random().next() % 100) >= 100.0 * c / (caster_level + 9.0 + c)) return false;
        const Hero& h = s_.game().hero();
        const std::vector<uint32_t> near = foes_within(h.x, h.y, 173.0, FoeReach::Center);
        if (e.key != 1046 || near.empty() || damage <= 0) return true;
        // ponytail: shared as magic damage; the original deals it as the spell's largest kind.
        const float share[4] = {0, 0, float(damage * (1.0 + 0.05 * e.spell_ward) / double(near.size())), 0};
        for (const uint32_t id : near) sure_strike(id, share);
        return true;
    }
    return false;
}

bool HeroArts::unseen() const {
    for (const Effect& e : effects_)
        if ((e.flags & kEffectUnseen) && e.from <= now_ && now_ < e.until) return true;
    return false;
}

bool HeroArts::shoots(double distance) const {
    for (const Effect& e : effects_)
        if (now_ < e.until && (e.bolts == 17 || (e.bolts == 16 && distance > kStaffShot))) return true;
    return false;
}

bool HeroArts::spares_hero() const {
    // While 1010 holds its target the Gladiator is spared (+0x200 bit 0x10, 0x5030AF).
    return playing() && (action_.style == ArtStyle::Jump || action_.style == ArtStyle::Boon ||
                         (action_.id == 1010 && !action_.acted));
}

FightPose HeroArts::pose() const {
    FightPose p;
    if (!playing() || action_.slot < 0) return p;
    p.action = FightPose::Action::Art;
    p.time = action_.t * action_.rate;
    p.variant = action_.slot;
    p.weapon_class = action_.weapon_class;
    return p;
}

void HeroArts::sound(uint16_t id, double x, double y, int floor) {
    if (!id) return;
    c_.emit(CombatEvent::Kind::Art, 0, 0, action_.id, x, y, floor);
    c_.events_.back().sound = id;
}

void HeroArts::burst(double x, double y, int floor, uint32_t color, double radius, double life) {
    ArtVisual v;
    v.x = x;
    v.y = y;
    v.floor = floor;
    v.color = color;
    v.radius = radius;
    v.life = life;
    v.art = fx_art();
    visuals_.push_back(v);
    const Hero& h = s_.game().hero();
    fx(dist(x, y, h.x, h.y) < kSelfReach ? ArtFx::Role::Self : ArtFx::Role::There, x, y, floor, radius, color);
}

void HeroArts::fx(ArtFx::Role role, double x, double y, int floor, double radius, uint32_t color, uint16_t art) {
    ArtFx e;
    e.art = art ? art : fx_art();
    if (!e.art) return;
    e.role = role;
    e.x = x;
    e.y = y;
    e.floor = floor;
    e.radius = radius;
    e.color = color;
    e.height = s_.terrain().stand_height(x, y, floor);
    if (fx_.size() >= kMaxFx) fx_.erase(fx_.begin());
    fx_.push_back(e);
}

GunShot& HeroArts::gun_shot(GunShot::Kind kind, double x, double y, int floor) {
    if (gun_shots_.size() >= kMaxFx) gun_shots_.erase(gun_shots_.begin());
    GunShot shot;
    shot.kind = kind;
    shot.x = x;
    shot.y = y;
    shot.height = s_.terrain().stand_height(x, y, floor);
    shot.floor = floor;
    gun_shots_.push_back(shot);
    return gun_shots_.back();
}

std::vector<GunShot> HeroArts::take_gun_shots() {
    std::vector<GunShot> out;
    out.swap(gun_shots_);
    return out;
}

std::vector<ArtFx> HeroArts::take_fx() {
    std::vector<ArtFx> out;
    out.swap(fx_);
    return out;
}

// ---- Befehl ----------------------------------------------------------------------------------------------------

ArtOrder HeroArts::order(uint32_t target, double x, double y, int floor) {
    if (c_.hero_dead()) return ArtOrder::Refused;
    if (combo_.run) return ArtOrder::Busy;  // dropped (0x530186)
    fill_art_bar(hero());
    const uint16_t id = hero().art_bar().ids[hero().art_bar().selected];
    if (is_combo_slot(id)) {
        ComboRun o;
        o.run = id - kComboId + 1;
        o.target = target;
        o.x = x;
        o.y = y;
        o.floor = floor;
        return run_combo(o);
    }
    return id ? make(id, target, x, y, floor) : ArtOrder::Refused;
}

ArtOrder HeroArts::make(uint16_t id, uint32_t target, double x, double y, int floor) {
    const int step_level = combo_.level;  // of a combo step: made at it, whether the art is ready or not
    if (combo_.run && !step_level) return ArtOrder::Busy;
    if (c_.hero_dead() || c_.spells().hero_held()) return ArtOrder::Refused;
    if (playing() && !action_.acted) return ArtOrder::Busy;
    if (!combo_.run && !action_.id) combo_.mark = 0;  // the hero was idle (0x542C91)
    update_times();
    const HeroArt* e = find_art(hero(), id);
    if (!e) return ArtOrder::Refused;
    const ArtStyle style = art_style(id);
    if (style == ArtStyle::None) return ArtOrder::Missing;
    const rules::SpellRecord* sp = rules::known_spell(id);
    const rules::WeaponArtRecord* wa = rules::known_weapon_art(id);
    if (!sp && !wa) return ArtOrder::Missing;
    const int launch = sp ? sp->launch : wa->launch;
    const int level = step_level ? step_level : level_of(*e);
    Game& g = s_.game();
    const Hero& h = g.hero();
    if (target && !c_.attackable(target)) target = 0;
    if (launch == rules::kLaunchFriend || launch == rules::kLaunchSelf) target = 0;  // auf den Helden selbst
    // Auf eine Leiche (Erweckung): die nächste beim Punkt der Order, bis 100 (eigene Festlegung, die Oberfläche kennt
    // keine Leichen unter dem Zeiger).
    if (launch == rules::kLaunchDead) {
        target = corpse_near(x, y, 100.0);
        if (!target) return ArtOrder::NoTarget;
    }
    const Creature* t = target ? c_.creature(target) : nullptr;
    if (launch == rules::kLaunchEnemy && !t) return ArtOrder::NoTarget;
    if (launch == rules::kLaunchPoint && !s_.terrain().walkable(unit_to_cell(x), unit_to_cell(y), floor))
        return ArtOrder::NoTarget;
    const int wc = c_.hero_.weapon_class;
    if ((id == 1020 || style == ArtStyle::Blades) && (wc == 7 || wc == 12)) return ArtOrder::Refused;
    if (id == 1013 && (throw_slot() < 0 || flying_.object)) return ArtOrder::Refused;  // 0x5031C6
    // Im Sattel gilt das Flagbyte der Kunst (0x4D1BE0, 0x4D25A0, docs/module-horses.md).
    if (s_.has_horses() && s_.horses().riding() &&
        !rules::art_on_horseback(sp ? sp->flags : wa->flags, wc == 7 || wc == 12 || wc == 13 || wc == 14))
        return ArtOrder::Refused;
    if (!step_level && e->remaining > 0.01f) {
        if (t) {  // nicht bereit: der Held geht hin (0x6172C0)
            c_.cancel();
            g.walk_to(t->x, t->y, t->floor);
        }
        return ArtOrder::Recharging;
    }
    // Wirkungen mit dem Zauber als Schlüssel halten ihn gesperrt (0x51D840).
    if (sp && (effect_left(id) > 0 || (id == 18 && target && holds(target)))) return ArtOrder::Locked;
    if (id == 19) {
        const CreatureFight* f = c_.ensure(target);
        const CreatureRecord* rec = s_.data().creatures.find(uint32_t(t->type));
        if (!f || !rec || (rec->flags & CreatureRecord::kBig)) return ArtOrder::Refused;
        const double need = f->level * (f->block.boss ? 1.3 : 1.0);
        if (need > 0.4 * c_.hero_level() + 5.0 * level) return ArtOrder::Refused;
        t = c_.creature(target);
    }
    if (style == ArtStyle::Jump && (!t || t->floor != h.floor ||
                                    !straight_line(s_.terrain(), CellPos{h.cell_x(), h.cell_y(), h.floor},
                                                   CellPos{t->cell_x(), t->cell_y(), -1}, nullptr)))
        return ArtOrder::Refused;
    if (const ArtOrder special = may_make_special(id, t); special != ArtOrder::Started) return special;

    const ComboRun combo = combo_;
    c_.cancel();  // gives up the fight; a step's own order does not end its combo
    combo_ = combo;
    c_.hero_.phase = HeroFight::Phase::Idle;
    c_.hero_.phase_time = 0;
    action_ = Action();
    action_.id = id;
    action_.style = style;
    action_.target = target;
    action_.level = level;
    action_.px = t ? t->x : x;
    action_.py = t ? t->y : y;
    strikes_ = 0;
    if (wa && t && wa->distance > 0) {
        action_.distance = wa->distance >= 100 && wa->distance <= 250 ? c_.reach_to(target) : wa->distance;
        if (bow_art(id) || gun_art(id) || (style == ArtStyle::Hardhit && c_.hero_ranged()))
            action_.distance = kArtArrowRange;
        if (const ArtOrder way = approach(*t); way != ArtOrder::Started) return way;
    }
    begin(true);
    return ArtOrder::Started;
}

void HeroArts::reset() {
    finish();
    if (flying_.object) land_throw(flying_.x0, flying_.y0);
    combo_ = ComboRun();
    release_weak(true);
    effects_.clear();
    held_.clear();
    areas_.clear();
    bolts_.clear();
    later_.clear();
    summons_.clear();
    kills_seen_.clear();
    zones_.clear();
    dots_.clear();
    set_fireballs_.clear();
    visuals_.clear();
    fx_.clear();
    gun_shots_.clear();
    fx_art_ = 0;
    bloodlust_ = 0;
    frenzy_ = 0;
    if (s_.has_character()) apply_boost();
}

// Beginn der Bewegung: Platz und Tempo (0x593320), Blick zum Ziel, Ton.
void HeroArts::begin(bool at_order) {
    Game& g = s_.game();
    const Hero& h = g.hero();
    Action& a = action_;
    a.approaching = false;
    a.t = 0;
    a.weapon_class = c_.hero_.weapon_class;
    if (a.target) {
        if (const Creature* t = c_.creature(a.target)) {
            a.px = t->x;
            a.py = t->y;
        }
    }
    g.stop();
    if (dist(a.px, a.py, h.x, h.y) > 1.0) g.face(a.px - h.x, a.py - h.y);
    a.face_x = g.hero().dir_x;
    a.face_y = g.hero().dir_y;

    const bool spell = a.style == ArtStyle::Spell;
    // With a bow the Seraphim's three weapon arts are shots and play the ordinary shot (action 5).
    const Clip clip = spell           ? Clip{spell_slot(a.id), 1.0f, false}
                      : bow_art(a.id) ? Clip{0}
                                      : art_clip(a.id, gun_art(a.id) ? c_.hero_.gun_kind : a.weapon_class);
    a.slot = a.style == ArtStyle::Special ? special_slot(clip.slot) : clip.slot;
    if (a.slot < 0) {  // Kunst ohne Bewegung (Multipfeil): sofort
        a.rate = 1.0;
        a.len = 0.05;
        a.points[0] = 0;
        a.n_points = 1;
        return;
    }
    const int32_t type = c_.hero_type();
    const MotionTiming m = a.slot ? c_.timing(type, FightMotion::Slot, a.weapon_class, a.slot)
                                  : c_.timing(type, FightMotion::Attack, a.weapon_class, 0);
    // Zauber im Tempo des Wirkens (+0x3E), Künste im Angriffstempo oder bei 100, alles mal GameSpeed.
    const int speed = spell ? hero().block().cast_speed : clip.attack_speed ? hero().block().attack_speed : 100;
    float factor = clip.rate;
    if (a.style == ArtStyle::Jump) {
        // Sprung (0x505C99): Tempo nach der Weite, hier mindestens 1 (das Original gibt bei 495 bis 500 die 0).
        const double d = dist(a.px, a.py, h.x, h.y);
        factor = float(d < 10 ? 5.0 : d > 500 ? 1.0 : (std::max)(1.0, 5.0 - std::floor(d / 99.0)));
    }
    if (a.style == ArtStyle::Special) factor = special_rate(factor);
    a.rate = rules::attack_clip_rate(c_.balance(), speed, factor, m.speed > 0 ? m.speed : 1.0f);
    if (a.rate <= 0.01) a.rate = 1.0;
    a.len = m.duration / a.rate;
    a.n_points = m.n_points;
    std::copy(std::begin(m.points), std::end(m.points), std::begin(a.points));
    if (a.n_points == 0) {
        a.points[0] = m.hit > 0 ? m.hit : 0.5f;
        a.n_points = 1;
    }
    sound(start_sound(a.id), h.x, h.y, h.floor);
    cry(at_order);
    // Beginn der Regeneration beim Start: Rundum (der Gladiator erst ab 0,3), Wirbelschlag, Schleuderklingen.
    if ((a.style == ArtStyle::Sweep && a.id != 1057) || a.style == ArtStyle::Whirl || a.id == 1054) start_regen();
}

bool HeroArts::act(double dt, bool world_tick) {
    if (!action_.id) return false;
    if (action_.approaching)
        walk_to_action(dt);
    else if (!cut_by_walk()) {
        run(dt, world_tick);
        take_click(world_tick);
    }
    return true;
}

// ---- Schläge und Wirkungen -------------------------------------------------------------------------------------

std::vector<uint32_t> HeroArts::foes_within(double x, double y, double radius, FoeReach reach) const {
    std::vector<std::pair<double, uint32_t>> found;
    const int floor = s_.game().hero().floor;
    for (const Creature& cr : s_.population().creatures()) {
        if (cr.gone || cr.floor != floor) continue;
        const double d = dist(cr.x, cr.y, x, y);
        if (d >= radius + 200.0) continue;  // größte Körper, bevor die Tabellen gefragt werden
        const double limit = radius + (reach == FoeReach::Body ? double(s_.types().get(cr.type).hit_size) : 0.0);
        if (d < limit && c_.attackable(cr.id)) found.push_back({d, cr.id});
    }
    std::sort(found.begin(), found.end());
    std::vector<uint32_t> out;
    out.reserve(out.size() + found.size());
    for (const auto& f : found) out.push_back(f.second);
    return out;
}

std::optional<Vec3> HeroArts::weapon_bone(bool left) const {
    const Action& a = action_;
    const auto bone_at = [&](const char* bone) {
        return c_.bones_ ? c_.bones_(c_.hero_type(), a.slot, bone, a.t * a.rate, 0, 0) : std::nullopt;
    };
    // Her body has no second bone; the exe then reads a point that was never set, here the first one stands in.
    std::optional<Vec3> at;
    if (left) at = bone_at("Bone_weapon_02");
    if (!at) at = bone_at("Bone_weapon_01");
    return at;
}

Vec3 HeroArts::beside_hero(const Vec3& bone) const {
    const Hero& h = s_.game().hero();
    double dir_a = 1, dir_b = 0;
    grid_dir_to_model(h.dir_x, h.dir_y, dir_a, dir_b);
    const GroundOffset off = model_offset_to_units(dir_a, dir_b, bone.x, bone.y);
    return Vec3{float(h.x + off.x), float(h.y + off.y), bone.z};
}

std::optional<Vec3> HeroArts::weapon_point(bool left) const {
    const std::optional<Vec3> bone = weapon_bone(left);
    if (!bone) return std::nullopt;
    return beside_hero(*bone);
}

// The "weapon_fx01" of the held weapon, without it her right hand (0x504F93..0x504FDE).
std::optional<Vec3> HeroArts::sweep_point(int hand) const {
    if (!c_.bones_) return std::nullopt;
    const HeroInventory& inv = hero().inventory();
    const InventoryItem* it = inv.item(inv.equipped(hand));
    const double t = action_.t * action_.rate;
    std::optional<Vec3> bone;
    if (it) bone = c_.bones_(c_.hero_type(), action_.slot, "weapon_fx01", t, it->type, hand);
    if (!bone) bone = c_.bones_(c_.hero_type(), action_.slot, "Bip01 R Hand", t, 0, 0);
    if (!bone) return std::nullopt;
    return beside_hero(*bone);
}

// 1054 (0x504D29): the blade is where the weapon bone of the hero's own body is. The motion 148 carries it about 350
// units straight ahead and back; it touches with its own size plus that of the creature (0x600340).
bool HeroArts::blade_at(double& x, double& y, double& radius) const {
    const HeroInventory& inv = hero().inventory();
    const InventoryItem* right = inv.item(inv.equipped(rules::kRightHand));
    const InventoryItem* held = right ? right : inv.item(inv.equipped(rules::kLeftHand));
    if (!held) return false;
    const Action& a = action_;
    std::optional<Vec3> at = weapon_point(!right);
    if (!at) {  // without models: the same way as a half sine
        const double out = 230.0 * std::sin(kPi * std::clamp((a.t / a.len - 0.27) / 0.56, 0.0, 1.0));
        double dir_a = 1, dir_b = 0;
        grid_dir_to_model(a.face_x, a.face_y, dir_a, dir_b);
        const GroundOffset off = model_offset_to_units(dir_a, dir_b, out, 0);
        const Hero& h = s_.game().hero();
        at = Vec3{float(h.x + off.x), float(h.y + off.y), 0};
    }
    x = at->x;
    y = at->y;
    radius = double(s_.types().get(int32_t(held->type)).hit_size);
    return true;
}

// Schlag einer Waffenkunst (0x4EA3F0, 0x56B130): Angriff A (1,3 + 0,125 L), Schaden mal Faktor, mit zwei Waffen
// oder der Waffenart 8 halb.
bool HeroArts::strike(uint32_t id, float factor, StrikeRoll roll) {
    const bool plain = roll == StrikeRoll::Sure;
    if (!alive(id) || !c_.attackable(id)) return false;
    Creature* t = c_.creature(id);
    const bool halved = two_weapons_held(hero().inventory());  // the equipped ones, also behind the night form's claws
    rules::StrikeContext ctx;
    ctx.difficulty = c_.difficulty();
    ctx.attacker_player = true;
    ctx.attacker_weapon = c_.holds_weapon(c_.hero_.weapon_type);
    ctx.event_factor = plain ? 1.0f : halved ? factor * 0.5f : factor;
    ctx.attack_factor = plain ? 1.0f : rules::weapon_art_attack_factor(action_.level);
    ctx.no_roll = plain;
    const double tx = t->x, ty = t->y;
    const int tfloor = t->floor;
    c_.hero_land_hit(*t, &ctx);
    ++strikes_;
    fx(ArtFx::Role::Hit, tx, ty, tfloor, 0, 0xffffffffu);
    if (action_.id == 1072 && c_.bones_ && !fx_.empty())  // her sparks fly off the kicking foot, not the target
        if (const auto bone = c_.bones_(c_.hero_type(), action_.slot, "Bip01 L Foot", action_.t * action_.rate, 0, 0)) {
            const Vec3 at = beside_hero(*bone);
            fx_.back().x = at.x;
            fx_.back().y = at.y;
            fx_.back().height += at.z;
        }
    return true;
}

// Sicherer Treffer eines Zaubers oder Geschosses (Ereignis 5, ohne Trefferwurf, 0x56B939).
void HeroArts::sure_strike(uint32_t id, const float (&damage)[4], bool periodic) {
    if (damage[0] + damage[1] + damage[2] + damage[3] <= 0 || !alive(id) || !c_.attackable(id)) return;
    rules::StrikeContext ctx;
    ctx.difficulty = c_.difficulty();
    ctx.attacker_player = true;
    ctx.spell = true;
    ctx.periodic = periodic;
    for (int k = 0; k < 4; ++k) ctx.fixed_damage[size_t(k)] = damage[k];
    Creature* t = c_.creature(id);
    const double tx = t->x, ty = t->y;
    const int tfloor = t->floor;
    c_.hero_land_hit(*t, &ctx);
    ++strikes_;
    fx(ArtFx::Role::Hit, tx, ty, tfloor, 0, 0xffffffffu);
}

// Schäden eines Zaubers (0x5ABD80): Basis + Schritt L je Art mal Faktor der Zauber, abgeschnitten, höchstens 65534.
void HeroArts::spell_damage(int spell, int level, float (&damage)[4]) const {
    const rules::SpellRecord* s = rules::known_spell(spell);
    for (int k = 0; k < 4; ++k)
        damage[k] = s ? (std::min)(65534.0f, std::floor(float(rules::spell_pair(*s, k, level)) *
                                                        hero().block().spell_factor[size_t(k)]))
                      : 0.0f;
}

// Rückstoß (0x4FC9D0, 0x594D12): Chance 100 * 5L / M Prozent, Boss * 0,769, große Typen * 0,833; Weg bei Tritten
// mal min(1, 5L / M), über 10 rutscht die Kreatur und hält 3 s still.
void HeroArts::knock(uint32_t id, double distance, double chance_level, bool scaled, double hold) {
    CreatureFight* f = c_.ensure(id);
    Creature* cr = c_.creature(id);
    if (!f || !cr || !alive(id) || never_knocked(cr->type)) return;
    const double share = 5.0 * chance_level / (std::max)(1, f->level);
    double chance = 100.0 * share;
    if (f->block.boss) chance *= 0.769;
    const CreatureRecord* rec = s_.data().creatures.find(uint32_t(cr->type));
    if (rec && (rec->flags & CreatureRecord::kBig)) chance *= 0.833;
    if (!(double(c_.random().next() % 100) < chance)) return;
    if (scaled) distance *= (std::min)(1.0, share);
    if (distance <= 10) return;
    const Hero& h = s_.game().hero();
    const double d = (std::max)(1.0, dist(cr->x, cr->y, h.x, h.y));
    // Mehrspieler: ein Abbild schiebt der Host (er führt die Kreatur), hier nur die Trefferbewegung.
    Combat::ArtEffect effect;
    effect.kind = Combat::ArtEffect::Kind::Knock;
    effect.amount = distance;
    effect.dx = (cr->x - h.x) / d;
    effect.dy = (cr->y - h.y) / d;
    if (c_.report_art_effect(id, effect)) {
        f->hit_clip = 0;
        return;
    }
    Held& held = held_[id];
    held.slide = distance;
    held.dx = (cr->x - h.x) / d;
    held.dy = (cr->y - h.y) / d;
    held.hold_until = now_ + (std::max)(hold, kKnockHold);
    f->hit_clip = 0;
}

// Mehrspieler, Host: die Wirkung der Kunst eines Spielers (coop/net_world.cpp prüft Reichweite, Maße und Takt).
// Bekehrt, wirft die Kreatur sich auf andere Feinde; an wen sie gebunden wäre, kennt nur der Host (eigene Festlegung:
// an keinen, sie kämpft für alle Helden gegen die anderen Kreaturen).
void HeroArts::apply_remote_effect(uint32_t id, int kind, double amount, double dx, double dy) {
    CreatureFight* f = c_.ensure(id);
    Creature* cr = c_.creature(id);
    if (!f || !cr || !alive(id)) return;
    Held& held = held_[id];
    if (kind == int(Combat::ArtEffect::Kind::Knock)) {
        const double l = (std::max)(1e-6, std::hypot(dx, dy));
        held.slide = amount;
        held.dx = dx / l;
        held.dy = dy / l;
        held.hold_until = now_ + kKnockHold;
        f->hit_clip = 0;
    } else if (kind == int(Combat::ArtEffect::Kind::Calm)) {
        held.confused_until = now_ + amount;
    } else if (kind == int(Combat::ArtEffect::Kind::Convert)) {
        held.convert_until = now_ + amount;
        if (f->phase == CreatureFight::Phase::Engaged || f->phase == CreatureFight::Phase::Strike)
            c_.stand_down(*cr, *f);
    }
}

// Rundum (0x500CCC, 0x504F37): each run the nearest creature within reach·percent/100 of the blade of the right hand,
// then of the left, never the one struck last. Without motions (no bone lookup) the blade runs on a circle.
void HeroArts::sweep(double angle, double reach_percent, bool knocks) {
    const rules::WeaponArtRecord* wa = rules::known_weapon_art(action_.id);
    const Hero& h = s_.game().hero();
    const HeroInventory& inv = hero().inventory();
    const auto run = [&](double bx, double by) {
        // Nur die der Klinge nächste zählt: war sie die letzte, trifft dieser Takt nichts (arts.md "A Rundum's run").
        for (const uint32_t id : foes_within(bx, by, 1000.0, FoeReach::Center)) {
            const Creature* cr = c_.creature(id);
            if (dist(cr->x, cr->y, bx, by) >= std::floor(c_.reach_to(id) * reach_percent * 0.01)) continue;
            if (id != action_.last_struck) {
                action_.last_struck = id;
                strike(id, rules::weapon_art_damage_factor(*wa, action_.level));
                if (knocks) knock(id, wa->b_base + wa->b_step * action_.level, action_.level, false);
            }
            return;
        }
    };
    const auto right = sweep_point(rules::kRightHand);
    if (!right) {
        run(h.x + std::cos(angle) * 80.0, h.y + std::sin(angle) * 80.0);
        return;
    }
    run(right->x, right->y);
    if (inv.equipped(rules::kLeftHand))
        if (const auto left = sweep_point(rules::kLeftHand)) run(left->x, left->y);
}

// Der Pfeil einer Waffenkunst mit Fernwaffe: trifft der Pfeil, schlägt er wie die Kunst (strike).
void HeroArts::shoot_art_arrow(const Action& a, float factor) {
    const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
    const float none[4] = {};
    constexpr bool kPierces = false;
    shoot_bolt(t ? t->x : a.px, t ? t->y : a.py, kArtArrowSpeed, kArtArrowLife, none, kPierces, 0xffd0c090u, 0);
    bolts_.back().strike_factor = factor;
}

void HeroArts::finish() {
    action_.id = 0;
    s_.game().lift_hero(0);  // a jump cut off lands
}

// The bow arts: the Wood Elf's own 1061 to 1063 and the Seraphim's 1069 to 1071 (0x50AC00, 0x5038F0).
bool HeroArts::bow_art(int id) const {
    return ((id >= 1069 && id <= 1071) || (id >= 1061 && id <= 1063)) && c_.hero_ranged();
}

// The Dwarf's own three with a pistol or a musket in his hand (0x514790).
bool HeroArts::gun_art(int id) const {
    return id >= 1078 && id <= 1080 && c_.hero_.gun_kind != 0;
}

// The Wood Elf's multi-shot (1005): how many arrows each of her shots looses (the effect 21's whole value).
int HeroArts::multi_shot() const {
    for (const Effect& e : effects_)
        if (e.key == 1005 && now_ < e.until) return std::clamp(e.arrows, 1, 20);
    return 1;
}

// 3068: a point every 40 while arrows fly over its cell, the first foe on it ends it.
void HeroArts::shoot_bow_ray(double tx, double ty, uint32_t target, float factor) {
    const Hero& h = s_.game().hero();
    const double l = (std::max)(1e-6, std::hypot(tx - h.x, ty - h.y));
    bool hit = false;
    for (int i = 1; i <= 25; ++i) {
        const double x = h.x + (tx - h.x) / l * 40.0 * i, y = h.y + (ty - h.y) / l * 40.0 * i;
        if (!s_.terrain().spell_passes(unit_to_cell(x), unit_to_cell(y), h.floor)) break;
        burst(x, y, h.floor, 0xffd0c090u, 10, 1.0);
        if (hit) continue;
        const std::vector<uint32_t> found = foes_within(x, y, kBoltSize, FoeReach::Body);
        if (found.empty()) continue;
        const bool aimed = std::find(found.begin(), found.end(), target) != found.end();
        strike(aimed ? target : found.front(), factor);
        hit = true;
    }
}

// 1069 to 1071 with a bow (0x5038F0, 0x4DCB80): min(L+1, 5) arrows of the types 3069 and 3079, fanned by 0.05 and
// 0.01 rad, and the ray 3068. Their hit has the factor of the Wood Elf's 1061 to 1063 (0x5BCA5B to 0x5BCB6F).
// 0, 1, 1, 2, 2 ...: how many fans of 0.05 the i-th arrow leans, alternately to each side.
static double fan_steps(int i) {
    return std::floor((i + 1) * 0.5);
}

// The point (px, py) about the hero turned by the angle.
static std::pair<double, double> turned_about(const Hero& h, double px, double py, double turn) {
    return {h.x + (px - h.x) * std::cos(turn) - (py - h.y) * std::sin(turn),
            h.y + (px - h.x) * std::sin(turn) + (py - h.y) * std::cos(turn)};
}

void HeroArts::shoot_bow_art(const Action& a) {
    // The record of the Wood Elf's art, whatever the class: 1061 to 1063 (the Seraphim's 1069 to 1071 less 8).
    const rules::WeaponArtRecord* wa = rules::known_weapon_art(a.id >= 1069 ? a.id - 8 : a.id);
    const int kind = (a.id - 1061) % 8;  // 0 the Rundum, 1 the Hardhit, 2 the Attacke
    // Under the multi-shot each of her shots looses n arrows, each of 0.83^n of the damage (docs/re/fight.md "At
    // range").
    const int n = multi_shot();
    const float factor =
        (wa ? rules::weapon_art_damage_factor(*wa, a.level) : 1.0f) * (n > 1 ? float(std::pow(0.83, n)) : 1.0f);
    const Hero& h = s_.game().hero();
    const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
    const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
    if (kind == 1) {  // the ray 3068, n of them fanned by 0.05 rad
        for (int i = 0; i < n; ++i) {
            const auto [x, y] = turned_about(h, tx, ty, ((i % 2 ? 0.05 : -0.05) * fan_steps(i)));
            shoot_bow_ray(x, y, i == 0 ? a.target : 0, factor);
        }
        return;
    }
    shoot_bow_arrows(a, kind, n, factor);
}

// The Rundum's and the Attacke's arrows (3069, 3079): min(L + 1, 5), each fanned n times.
void HeroArts::shoot_bow_arrows(const Action& a, int kind, int n, float factor) {
    const Hero& h = s_.game().hero();
    const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
    const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
    // The Rundum's further arrows go for the hero's other foes, where there are any.
    std::vector<uint32_t> others;
    if (kind == 0)
        for (const uint32_t id : foes_within(h.x, h.y, kArtArrowRange, FoeReach::Center))
            if (id != a.target) others.push_back(id);
    const double fan = kind == 0 ? 0.05 : 0.01;
    const float none[4] = {};
    constexpr bool kPierces = false;
    for (int i = 0; i < (std::min)(a.level + 1, 5); ++i) {
        // The i-th arrow's aim (its own fan, or one of the other foes), then n of them fanned about it.
        double ax = tx, ay = ty, lean = (i % 2 ? fan : -fan) * fan_steps(i);
        if (i > 0 && size_t(i) <= others.size()) {
            ax = c_.creature(others[i - 1])->x;
            ay = c_.creature(others[i - 1])->y;
            lean = 0;
        }
        for (int j = 0; j < n; ++j) {
            const auto [x, y] = turned_about(h, ax, ay, lean + (j % 2 ? 0.05 : -0.05) * fan_steps(j));
            shoot_bolt(x, y, kArtArrowSpeed, kArtArrowLife, none, kPierces, 0xffd0c090u, 0);
            bolts_.back().strike_factor = factor;
            bolts_.back().through_ghosts = true;
        }
    }
}

void HeroArts::shoot_bolt(double tx, double ty, double speed, double life, const float (&damage)[4], bool pierces,
                          uint32_t color, uint16_t hit_sound) {
    const Hero& h = s_.game().hero();
    double dx = tx - h.x, dy = ty - h.y;
    double l = std::hypot(dx, dy);
    if (l < 1e-6) {
        dx = h.dir_x;
        dy = h.dir_y;
        l = (std::max)(1e-6, std::hypot(dx, dy));
    }
    Bolt b;
    b.x = h.x;
    b.y = h.y;
    b.floor = h.floor;
    b.dx = dx / l;
    b.dy = dy / l;
    b.speed = speed;
    b.until = now_ + life;
    b.pierces = pierces;
    b.color = color;
    b.hit_sound = hit_sound;
    b.art = action_.id;
    std::copy(std::begin(damage), std::end(damage), std::begin(b.damage));
    bolts_.push_back(b);
}

void HeroArts::loose_arrow(double tx, double ty) {
    const float none[4] = {};
    int n = 1;  // Multipfeil: n Pfeile, der i-te um ⌈i/2⌉ · 0,05 rad abwechselnd gedreht, Schaden je 0,83^n
    for (const Effect& e : effects_)
        if (e.key == 1005 && now_ < e.until) n = std::clamp(e.arrows, 1, 20);
    const Hero& h = s_.game().hero();
    for (int i = 0; i < n; ++i) {
        const int step = (i + 1) / 2;
        const double turn = (i % 2 ? 0.05 : -0.05) * step;
        const double dx = tx - h.x, dy = ty - h.y;
        const double x = h.x + dx * std::cos(turn) - dy * std::sin(turn);
        const double y = h.y + dx * std::sin(turn) + dy * std::cos(turn);
        // Tempo wie der Schuss der Waldelfe (gesehen: 95 Einheiten in rund 0,16 s), Flug bis 900.
        constexpr bool kPierces = false;
        shoot_bolt(x, y, 600.0, 1.5, none, kPierces, 0xffd0c090u, 0);
        bolts_.back().art = 0;
        bolts_.back().plain = true;
        bolts_.back().strike_factor = n > 1 ? float(std::pow(0.83, n)) : 1.0f;
    }
    c_.shot_sound();
}

void HeroArts::add_effect(const Effect& e) {
    effects_.erase(std::remove_if(effects_.begin(), effects_.end(), [&](const Effect& o) { return o.key == e.key; }),
                   effects_.end());
    effects_.push_back(e);
    apply_boost();
}

void HeroArts::apply_boost() {
    HeroBoost b;
    for (const Effect& e : effects_) {
        if (now_ < e.from || now_ >= e.until) continue;
        b.attack += e.attack;
        b.defense += e.defense;
        b.speed += e.speed;
        for (int k = 0; k < 4; ++k) b.resist[k] += e.resist[k];
        b.night = b.night || e.key == kNightForm;
        // Effect 6 of 1047: the record holds no pair for it, the art's own value does (0.2 + 0.05 L).
        if (const rules::WeaponArtRecord* w = e.key == 1047 ? rules::known_weapon_art(1047) : nullptr)
            b.damage[rules::kPoison] += w->b_base + w->b_step * float(e.level);
        apply_daemon_boost(b, e);
    }
    b.attack_speed_add = frenzy_given_ = berserk_effect() ? int(frenzy_) : 0;
    s_.game().set_flying(effect_of_flight() != nullptr);  // also while an overdue flight looks for land
    // 1018 puts the staff 3809 into the right hand, 1019 empties both (0x506017); the later cast wins.
    int bolts = 0;
    for (const Effect& e : effects_)
        if (now_ >= e.from && now_ < e.until && e.bolts) bolts = e.bolts;
    HeroInventory& inv = hero().inventory();
    if (!bolts) {
        inv.hands_back();
    } else {
        const InventoryItem* right = inv.item(inv.equipped(rules::kRightHand));
        const bool staff = right && right->type == kBfgStaff;
        if (!inv.hands_aside() || staff != (bolts == 16))
            inv.set_hands_aside(bolts == 16 ? std::optional<InventoryItem>(make_inventory_item(s_.data(), kBfgStaff))
                                            : std::nullopt);
    }
    hero().refresh();
    hero().set_boost(b);
}

void HeroArts::begin_shot(Creature& target) {
    int bolts = 0, level = 1;
    for (const Effect& e : effects_)
        if (now_ < e.until && e.bolts) {
            // Mit beiden Wirkungen: die Bewegung von 1018, die Geschosse von 1019 (0x4DCD70, 0x4DD92F).
            bolts = (std::max)(bolts, e.bolts);
            level = e.level;
        }
    if (!bolts) return;
    action_ = Action();
    action_.id = bolts == 17 ? 1019 : 1018;
    action_.style = ArtStyle::Shot;
    action_.target = target.id;
    action_.level = level;
    action_.px = target.x;
    action_.py = target.y;
    action_.started_regen = true;
    Game& g = s_.game();
    g.stop();
    g.face(target.x - g.hero().x, target.y - g.hero().y);
    action_.weapon_class = c_.hero_.weapon_class;
    action_.slot = bolts == 17 ? 164 : 145;
    const MotionTiming m = c_.timing(c_.hero_type(), FightMotion::Slot, action_.weapon_class, action_.slot);
    action_.rate = rules::attack_clip_rate(c_.balance(), bolts == 17 ? 100 : hero().block().attack_speed,
                                           bolts == 17 ? 1.0f : 1.5f, m.speed > 0 ? m.speed : 1.0f);
    if (action_.rate <= 0.01) action_.rate = 1.0;
    action_.len = m.duration / action_.rate;
    action_.points[0] = m.hit > 0 ? m.hit : 0.5f;
    action_.n_points = 1;
}

void HeroArts::cast() {
    const Hero& h = s_.game().hero();
    const int id = action_.id, L = action_.level;
    const rules::SpellRecord* s = rules::known_spell(id);
    if (!s) return;
    const double seconds = rules::spell_value(*s, 0, L);
    float damage[4];
    spell_damage(id, L, damage);
    sound(act_sound(id), action_.px, action_.py, h.floor);
    if (cast_special()) return;
    auto area = [&](double x, double y, bool follows, double radius, uint32_t color) {
        Area a;
        a.key = uint16_t(id);
        a.x = x;
        a.y = y;
        a.floor = h.floor;
        a.follows = follows;
        a.radius = radius;
        a.until = now_ + seconds;
        a.next = now_;
        std::copy(std::begin(damage), std::end(damage), std::begin(a.damage));
        a.only_undead = id == 20;
        if (id == 20) a.index = L;  // for its light
        areas_.erase(
            std::remove_if(areas_.begin(), areas_.end(), [&](const Area& o) { return o.key == a.key && o.follows; }),
            areas_.end());
        areas_.push_back(a);
        burst(x, y, h.floor, color, radius, 0.6);
    };
    auto around = [&](double radius, uint32_t color) { area(h.x, h.y, true, radius, color); };
    Effect e;
    e.key = uint16_t(id);
    e.level = L;
    e.from = now_;
    e.until = now_ + seconds;
    // The record's effect pairs on the bearer (action 6 of the spell's object, 0x5B2600).
    auto pairs = [&] {
        e.attack = float(rules::spell_pair(*s, rules::kPairAttack, L)) * 0.01f;
        e.defense = float(rules::spell_pair(*s, rules::kPairDefense, L)) * 0.01f;
        for (int k = 0; k < 4; ++k) e.resist[k] = float(rules::spell_pair(*s, rules::kPairResist + k, L));
        e.speed = float(rules::spell_pair(*s, rules::kPairSpeed, L)) * 0.01f;
        e.arts_regen = float(rules::spell_pair(*s, rules::kPairMentalRegen, L)) * 0.01f;
        // Effect 12 is stored as the factor it multiplies with (1 + v, 0x57C35D).
        if (const int p = rules::spell_pair(*s, rules::kPairPhysicalRegen, L)) e.health_regen = 1.0f + float(p) * 0.01f;
    };
    switch (id) {
        case 5:  // Feuerball (0x76BE80)
            shoot_bolt(action_.px, action_.py, (std::min)(500.0, 150.0 + 10.0 * L), 2.0 + 0.5 * L, damage, false,
                       0xffff7a1au, kSoundFireballHit);
            return;
        case 13:  // Blitz (0x77D5C0)
            if (action_.target && alive(action_.target)) {
                const Creature* t = c_.creature(action_.target);
                burst(t->x, t->y, t->floor, 0xffbfd8ffu, 45, 0.35);
                sure_strike(action_.target, damage);
            }
            return;
        case 15:  // Heiliges Licht (0x7816A0): Fläche am Punkt, 150
            area(action_.px, action_.py, false, 150, 0xfffff2a0u);
            return;
        case 17:  // Lichtklingen (0x784C90): um den Helden, 110
            around(110, 0xffa8c8ffu);
            return;
        case 20:  // Licht (0x7850D0): um den Helden, 200, nur Untote, Dämonen, Geister
            around(200, 0xffffffd0u);
            return;
        case 18:    // Verwirrung (0x77FA60, Wirkung 13)
        case 19: {  // Bekehrung (0x782EF0, Wirkung 14)
            CreatureFight* f = action_.target && alive(action_.target) ? c_.ensure(action_.target) : nullptr;
            Creature* t = f ? c_.creature(action_.target) : nullptr;
            if (!t || f->block.boss || f->block.champion) return;
            const int M = (std::max)(1, f->level), caster = c_.hero_level();
            const double part = (std::min)(1.0, 5.0 * L / M);
            const double v = id == 18 && caster < M ? std::floor(seconds / (M - caster)) : seconds;
            const double t_effect = std::floor(v) * part;
            Combat::ArtEffect remote;  // Mehrspieler: das Abbild gehört dem Host, der die Wirkung ausführt
            remote.kind = id == 18 ? Combat::ArtEffect::Kind::Calm : Combat::ArtEffect::Kind::Convert;
            remote.amount = t_effect;
            if (c_.report_art_effect(t->id, remote)) {
                burst(t->x, t->y, t->floor, id == 18 ? 0xffffffffu : 0xffffd040u, 50, 0.8);
                return;
            }
            Held& held = held_[t->id];
            if (id == 18) {
                held.confused_until = now_ + t_effect;
            } else {
                held.convert_until = now_ + t_effect;
                if (f->phase == CreatureFight::Phase::Engaged || f->phase == CreatureFight::Phase::Strike)
                    c_.stand_down(*t, *f);
                if (c_.hero_.target == t->id) c_.hero_.target = 0;
            }
            burst(t->x, t->y, t->floor, id == 18 ? 0xffffffffu : 0xffffd040u, 50, 0.8);
            return;
        }
        case 7:     // Heilkraft (Ereignis 6)
        case 42: {  // vermutet wie 7
            float lore = 0;
            for (const rules::SkillSlot& sk : hero().block().skills)
                if (sk.id == 14 && sk.level > 0)
                    lore = rules::skill_curve(c_.balance().curve(rules::bal::MK), sk.level);
            c_.set_hero_health(hero().health() + int(float(seconds) * (1.0f + lore / 100.0f)));
            burst(h.x, h.y, h.floor, 0xff60ff60u, 60, 0.8);
            return;
        }
        case 33:  // Blitzschlag: the bolt at the target, then its leaps (0x5B46CA)
            if (action_.target && alive(action_.target))
                chain_strike(action_.target, Later{0, 6, h.x, h.y, h.floor, L, 33, (std::min)(2 + L, 8)});
            return;
        case 22:  // Lichtschild: Pfeile ablenken (Wirkung 0x19)
            e.deflect = L;
            break;
        case 24:  // Flammenhaut: deflects (0x19), D and fire resistance at once, fire about her once a second
            pairs();
            e.deflect = L;
            around(120, 0xffff7030u);
            break;
        case 28:  // Windböe: the twister (vtable 0x8980E4) gives 0x19 alone and no stats (start 0x788D90)
            e.deflect = L;
            around(125, 0xffc8e0d0u);
            areas_.back().index = L;  // for the disarming
            break;
        case 30:  // Schildwall: 0x19 and 0x1A at once, the resistances about a second later
            pairs();
            e.deflect = L;
            e.spell_ward = L;
            e.from = now_ + 1.0;
            break;
        default:
            pairs();
            if (id == 2 || id == 27) e.from = now_ + kLateBoon / 1.2;
            if (id == 21) e.from = now_ + kLateBoon;
            break;
    }
    add_effect(e);
    burst(h.x, h.y, h.floor, id == 21 ? 0xffffd040u : 0xffa8c8ffu, 60, 0.8);
}

// Ein Bild einer laufenden Kunst; Treffer und Taten fallen auf den Takt der Welt, wie die Schläge.
void HeroArts::run(double dt, bool world_tick) {
    Game& g = s_.game();
    Action& a = action_;
    a.t += dt;
    g.stop();
    const bool end = a.t >= a.len;
    if (a.fly >= 0) {
        a.fly += dt;
        const double f = (std::min)(1.0, a.fly / (std::max)(0.05, a.len * (a.aux[3] > 0 ? a.aux[3] : 0.25)));
        g.move_hero(a.from_x + (a.to_x - a.from_x) * f, a.from_y + (a.to_y - a.from_y) * f);
        g.lift_hero(a.arc * (1.0 - 4.0 * (f - 0.5) * (f - 0.5)));
    }
    if (a.id == 1010 && a.aux[0] == 1 && !a.acted) hang_at_hand();
    if (a.style == ArtStyle::Whirl) {  // 1.000 Grad je Sekunde (0x594C8F)
        const double turn = a.t * 1000.0 * kPi / 180.0;
        g.face(a.face_x * std::cos(turn) - a.face_y * std::sin(turn),
               a.face_x * std::sin(turn) + a.face_y * std::cos(turn));
    }
    if (!world_tick && !end) return;
    const double u = a.t / a.len;
    const rules::WeaponArtRecord* wa = rules::known_weapon_art(a.id);
    const float factor = wa ? rules::weapon_art_damage_factor(*wa, a.level) : 1.0f;
    static const rules::WeaponArtRecord kNoArt = {};
    const rules::WeaponArtRecord& w = wa ? *wa : kNoArt;  // Zauber haben keinen Satz
    const bool bow = bow_art(a.id);
    if (gun_art(a.id)) {
        run_gun(u, factor);
        if (end) finish();
        return;
    }
    switch (bow ? ArtStyle::Hardhit : a.style) {
        case ArtStyle::Hardhit:
            if (!a.acted && u >= a.points[0]) {
                a.acted = true;
                if (bow)
                    shoot_bow_art(a);
                else if (c_.hero_ranged())
                    shoot_art_arrow(a, factor);
                else
                    strike(a.target, factor);  // egal wie weit das Ziel jetzt steht
                start_regen();
            }
            break;
        case ArtStyle::Flurry:
            run_flurry(u, factor);
            break;
        case ArtStyle::Sweep: {
            if (a.id == 1057 && u < 0.3) break;
            start_regen();
            const double angle = std::atan2(a.face_y, a.face_x) + u * 4.0 * kPi;
            sweep(angle, w.c_base + w.c_step * a.level, false);
            a.acted = end;
            break;
        }
        case ArtStyle::Whirl:
            sweep(std::atan2(a.face_y, a.face_x) + a.t * 1000.0 * kPi / 180.0, w.c_base + w.c_step * a.level, true);
            a.acted = end;
            break;
        case ArtStyle::Kick:
            run_kick(u, factor, w);
            break;
        case ArtStyle::Jump:
            if (run_jump(u, factor, w)) return;
            break;
        case ArtStyle::Blades:
            run_blades(u, factor, end);
            break;
        case ArtStyle::Boon:
            run_boon(u, w);
            break;
        case ArtStyle::Spell:
            if (!a.acted && u > 1.0 - spell_share(a.id)) {
                a.acted = true;
                start_regen();
                cast();
            }
            break;
        case ArtStyle::Special:
            run_special(u, end);
            break;
        case ArtStyle::Shot:
            if (!a.acted && u >= a.points[0]) {
                a.acted = true;
                fire_shot();
            }
            break;
        default:  // ClipOnly
            a.acted = end;
            break;
    }
    if (end) finish();
}

void HeroArts::run_flurry(double u, float factor) {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    while (a.next_point < a.n_points && u >= a.points[a.next_point]) {
        ++a.next_point;
        uint32_t t = a.target;
        const Creature* cr = t && alive(t) ? c_.creature(t) : nullptr;
        if (!cr || dist(cr->x, cr->y, h.x, h.y) > c_.reach_to(t) + kFlurryReach) t = flurry_foe(h.x, h.y);
        if (!t) {
            a.next_point = a.n_points;
            break;
        }
        a.target = t;
        cr = c_.creature(t);
        s_.game().face(cr->x - h.x, cr->y - h.y);
        strike(t, factor);
        start_regen();
    }
    if (a.next_point >= a.n_points) a.acted = true;
}

// The first foe within 600 of the hero at x, y that the flurry reaches; 0: none.
uint32_t HeroArts::flurry_foe(double x, double y) const {
    for (const uint32_t id : foes_within(x, y, 600.0, FoeReach::Center)) {
        const Creature* n = c_.creature(id);
        if (dist(n->x, n->y, x, y) <= c_.reach_to(id) + kFlurryReach) return id;
    }
    return 0;
}

void HeroArts::run_kick(double u, float factor, const rules::WeaponArtRecord& w) {
    Action& a = action_;
    // Was von der Bewegung übrig ist, wenn der Tritt trifft (0x5019D6, 0x50408E, 0x507A6A, 0x5125AE).
    double left = a.id == 1072 ? 0.6 : a.id == 1068 ? 0.65 : a.id == 1060 ? 0.4 : 0.45;
    if (a.id == 1060 && (a.weapon_class == 2 || a.weapon_class == 3)) left = 0.45;
    if (!a.acted && u > 1.0 - left) {
        a.acted = true;
        if (a.target && alive(a.target)) {
            knock(a.target, w.c_base, a.level, true);
            strike(a.target, factor);
        }
        start_regen();
    }
}

// true: the hero landed and the art is over.
bool HeroArts::run_jump(double u, float factor, const rules::WeaponArtRecord& w) {
    Action& a = action_;
    if (a.fly < 0 && u > 0.25) take_off();
    if (!a.acted && u > 0.6) {
        a.acted = true;
        const Hero& h = s_.game().hero();
        s_.game().move_hero(a.to_x, a.to_y);
        if (a.id == 1017) {
            if (a.target) strike(a.target, factor);
        } else {  // 1003: im Umkreis 190 + 10 L mit dem Faktor des zweiten Werts
            for (const uint32_t id : foes_within(h.x, h.y, factor, FoeReach::Center))
                strike(id, w.b_base + w.b_step * a.level);
        }
        burst(h.x, h.y, h.floor, 0xffd0c090u, 90, 0.4);
        if (a.id == 1003) s_.shake().quake(45, "the Gladiator's jump 1003");  // 0x500770
        finish();
        return true;
    }
    return false;
}

void HeroArts::take_off() {
    Action& a = action_;
    const Hero& h = s_.game().hero();
    const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
    const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
    const double d = dist(tx, ty, h.x, h.y);
    const double stop = t ? (std::min)(d, c_.reach_to(a.target) * 0.5) : 0.0;
    a.from_x = h.x;
    a.from_y = h.y;
    a.to_x = d > 1.0 ? tx - (tx - h.x) / d * stop : h.x;
    a.to_y = d > 1.0 ? ty - (ty - h.y) / d * stop : h.y;
    // An obstacle on the line ends the flight before it (0x44DFE0, as arrows pass: 0x636A60).
    const double dx = a.to_x - a.from_x, dy = a.to_y - a.from_y;
    const int steps = int(std::hypot(dx, dy) / 10.0) + 1;
    for (int i = 1; i <= steps; ++i) {
        const double f = double(i) / steps;
        if (s_.terrain().spell_passes(unit_to_cell(a.from_x + dx * f), unit_to_cell(a.from_y + dy * f), h.floor))
            continue;
        a.to_x = a.from_x + dx * (i - 1) / steps;
        a.to_y = a.from_y + dy * (i - 1) / steps;
        break;
    }
    a.arc = d / 12.0;
    a.fly = 0;
    start_regen();
}

void HeroArts::run_blades(double u, float factor, bool end) {
    Action& a = action_;
    if (a.id == 1013) {  // thrown once 0,6 of the motion are left (0x501CF9), arts_throw.cpp
        if (!a.acted && u > 0.4) {
            a.acted = true;
            throw_weapon(factor);
            start_regen();
        }
        return;
    }
    start_regen();
    a.acted = end;
    const Hero& h = s_.game().hero();
    double bx = h.x, by = h.y, radius = 0;
    if (!blade_at(bx, by, radius)) return;
    burst(bx, by, h.floor, 0xffe0e8ffu, 8, 0.15);
    // Nur die nächste; die zuletzt getroffene zählt nicht.
    const auto nearest = foes_within(bx, by, radius, FoeReach::Body);
    if (!nearest.empty() && nearest.front() != a.last_struck) {
        a.last_struck = nearest.front();
        strike(nearest.front(), factor);
    }
}

void HeroArts::run_boon(double u, const rules::WeaponArtRecord& w) {
    Action& a = action_;
    if (!a.acted && u > (a.id == 1018 ? 0.5 : 0.65)) {
        a.acted = true;
        Effect e;
        e.key = uint16_t(a.id);
        e.level = a.level;
        e.bolts = a.id == 1018 ? 16 : 17;
        e.from = now_;
        e.until = now_ + w.b_base + w.b_step * a.level;  // 29,5 + 0,5 L
        add_effect(e);
        start_regen();
        const Hero& h = s_.game().hero();
        sound(act_sound(a.id), h.x, h.y, h.floor);
        burst(h.x, h.y, h.floor, 0xff6080ffu, 60, 0.8);
    }
}

void HeroArts::fire_shot() {
    const Action& a = action_;
    const Hero& h = s_.game().hero();
    const Creature* t = a.target && alive(a.target) ? c_.creature(a.target) : nullptr;
    const double tx = t ? t->x : a.px, ty = t ? t->y : a.py;
    float damage[4];
    if (a.id == 1019) {  // Railgun: Satz 51 mal Faktor der Zauber, zwei Geschosse
        spell_damage(51, a.level, damage);
        shoot_bolt(tx, ty, 400, 2.0, damage, false, 0xff60a0ffu, 0);
        shoot_bolt(tx, ty, 400, 2.0, damage, false, 0xff60a0ffu, 0);
        bolts_.back().x -= bolts_.back().dx * 40.0;  // 0,1 s hinter dem ersten
        bolts_.back().y -= bolts_.back().dy * 40.0;
        sound(kSoundPlasma, h.x, h.y, h.floor);
    } else {  // BFG: Satz 8 mal Faktor der Waffen, fliegt weiter
        const rules::SpellRecord* r = rules::known_spell(8);
        for (int k = 0; k < 4; ++k)
            damage[k] =
                r ? std::floor(float(rules::spell_pair(*r, k, a.level)) * hero().block().damage_factor[size_t(k)])
                  : 0.0f;
        shoot_bolt(tx, ty, 200, 3.0, damage, true, 0xff80ff80u, 0);
        sound(kSoundBfg, h.x, h.y, h.floor);
    }
}

std::vector<ArtLoop> HeroArts::loops() const {
    static const uint16_t sounds[][2] = {{28, 2017},   {30, 2022},   {31, 2028},   {1044, 2068}, {1047, 2053},
                                         {1048, 2053}, {1050, 2010}, {1051, 2067}, {1052, 2054}};  // art, sound
    std::vector<ArtLoop> out;
    auto add = [&](uint16_t key, double x, double y, int floor) {
        for (const auto& pair : sounds)
            if (pair[0] == key) out.push_back({pair[1], x, y, floor});
    };
    const Hero& h = s_.game().hero();
    for (const Effect& e : effects_)
        if (now_ < e.until) add(e.key, h.x, h.y, h.floor);
    for (const Area& a : areas_) {
        const bool armed = a.key != 1050 || now_ >= a.born + 2.0;  // the pentagram hums once armed
        if (now_ < a.until && !a.follows && armed) add(a.key, a.x, a.y, a.floor);
    }
    return out;
}

// ---- Takt ------------------------------------------------------------------------------------------------------

// What strikes the ground or goes off shakes the screen, also when nobody was there.
void HeroArts::area_over(const Area& a) {
    if (a.key == 26) s_.shake().quake(30, "a meteor 26");  // 0x786866
    if (a.key == 56) {                                     // 0x7BAE7E
        s_.shake().quake(21, "a mine 56");
        sound(2111, a.x, a.y, a.floor);
    }
}

void HeroArts::tick(double dt, bool world_tick) {
    now_ += dt;
    if (world_tick) regenerate(0.1f);  // 0x562730 auf dem Takt der Welt
    tick_combos();
    const size_t before = effects_.size();
    const bool night = effect_of_night() != nullptr;
    tick_flight();
    tick_throw(dt);
    bool starts = false;
    for (const Effect& e : effects_) starts = starts || (e.from <= now_ && e.from > now_ - dt);
    effects_.erase(std::remove_if(effects_.begin(), effects_.end(), [&](const Effect& e) { return now_ >= e.until; }),
                   effects_.end());
    if (starts || effects_.size() != before) apply_boost();
    if (night && !effect_of_night()) night_form_ran_out();
    tick_special(dt, world_tick);
    tick_held(dt, world_tick);
    tick_areas();
    for (const uint32_t id : set_fireballs_) {
        const Creature* target = c_.creature(id);
        if (!target || target->dead || target->gone) continue;
        const int level = (std::max)(1, c_.hero_level() / 3);
        float damage[4];
        spell_damage(5, level, damage);
        shoot_bolt(target->x, target->y, (std::min)(500.0, 150.0 + 10 * level), 2.0 + 0.5 * level, damage, false,
                   0xffff7a1au, kSoundFireballHit);
        bolts_.back().art = 5;
    }
    set_fireballs_.clear();
    for (Bolt& b : bolts_) fly_bolt(b, dt);
    bolts_.erase(std::remove_if(bolts_.begin(), bolts_.end(), [&](const Bolt& b) { return now_ >= b.until; }),
                 bolts_.end());
    update_visuals(dt);
}

void HeroArts::tick_held(double dt, bool world_tick) {
    for (auto it = held_.begin(); it != held_.end();) {
        Held& held = it->second;
        Creature* cr = c_.creature(it->first);
        if (!cr || !alive(it->first)) {
            if (cr) cr->pose_slot = 0, cr->lift = 0, cr->time_factor = 1.0;
            it = held_.erase(it);
            continue;
        }
        move_held(it->first, *cr, held, dt);
        cr->pose_time += dt;
        cr->time_factor = now_ < held.slow_until ? held.slow : 1.0;
        tick_turned(it->first, *cr, held, world_tick);
        restore_changed(*cr, held);
        if (now_ >= (std::max)({held.calm_until, held.hold_until, held.confused_until}) && held.slide <= 0 &&
            held.convert_until == 0 && held.z <= 0 && now_ >= held.slow_until && held.changed_until == 0) {
            cr->pose_slot = 0;
            cr->lift = 0;
            it = held_.erase(it);
        } else
            ++it;
    }
}

// A held creature slides on after a knock and falls after a throw.
void HeroArts::move_held(uint32_t id, Creature& cr, Held& held, double dt) {
    if (held.slide > 0) {
        const double step = (std::min)(held.slide, kSlideSpeed * (std::min)(dt, 0.3));
        const double nx = cr.x + held.dx * step, ny = cr.y + held.dy * step;
        if (s_.terrain().walkable(unit_to_cell(nx), unit_to_cell(ny), cr.floor)) {
            cr.x = nx;
            cr.y = ny;
        }
        held.slide -= step;
        if (held.flyer) bowl_over(id, held.dx, held.dy);
    }
    if (held.slide <= 0) held.flyer = false;
    if (held.z > 0 || held.vz > 0) {  // 1010's throw falls at 290.81 a second² (0x44DED0)
        held.vz -= 290.81 * dt;
        held.z = (std::max)(0.0, held.z + held.vz * dt);
        if (held.z <= 0) held.vz = 0;
        cr.lift = held.z;
    }
}

// A turned creature attacks on the world's tick while it lasts; at its end it forgets its target.
void HeroArts::tick_turned(uint32_t id, const Creature& cr, Held& held, bool world_tick) {
    CreatureFight* f = c_.ensure(id);
    if (held.convert_until > 0 && now_ < held.convert_until && f && world_tick && !holds(id)) {
        if (!f->target || !alive(f->target)) turned_attack(id, cr);
    } else if (held.convert_until > 0 && now_ >= held.convert_until) {
        held.convert_until = 0;
        if (f) f->target = 0;
    }
}

// Turned over (0x4EFE3F): the nearest other within 1,000 of the hero's hostiles, the turned ones among them.
void HeroArts::turned_attack(uint32_t turned, const Creature& cr) {
    uint32_t best = 0;
    double best_d = 1000.0;
    const auto consider = [&](uint32_t id) {
        const Creature* o = id != turned && alive(id) ? c_.creature(id) : nullptr;
        const double d = o ? dist(o->x, o->y, cr.x, cr.y) : best_d;
        if (d < best_d) best = id, best_d = d;
    };
    for (const uint32_t id : foes_within(cr.x, cr.y, best_d, FoeReach::Center)) consider(id);
    for (const auto& [id, other] : held_)
        if (now_ < other.convert_until) consider(id);
    if (best) c_.script_attack(turned, best);
}

void HeroArts::tick_areas() {
    const Hero& h = s_.game().hero();
    for (Area& a : areas_) {
        if (a.follows) {
            a.x = h.x;
            a.y = h.y;
            a.floor = h.floor;
        }
        if (a.cry && now_ >= a.cry_at) {
            sound(a.cry, a.x, a.y, a.floor);
            a.cry = 0;
            if (a.key == 1086) {
                gun_shot(GunShot::Kind::Impact, a.x, a.y, a.floor);
                s_.shake().quake(24, "the mortar's impact 1086");  // 0x7B70CA
            }
        }
        if (now_ < a.next || c_.hero_dead()) continue;
        strike_area(a);
    }
    for (const Area& a : areas_)
        if (now_ >= a.until) area_over(a);
    areas_.erase(std::remove_if(areas_.begin(), areas_.end(), [&](const Area& a) { return now_ >= a.until; }),
                 areas_.end());
}

void HeroArts::strike_area(Area& a) {
    fx_art_ = a.key;
    bool any = false;
    for (const uint32_t id : foes_within(a.x, a.y, a.radius, FoeReach::Body))
        if (area_hits(a, id)) any = true;
    if (any) a.next = now_ + 1.0;
    if (any && a.once) a.until = now_;
    if (any && a.key == 1050) sound(2009, a.x, a.y, a.floor);  // the pentagram bursts
    fx_art_ = 0;
}

// One creature in a beat of the area; false: the area passes it by.
bool HeroArts::area_hits(const Area& a, uint32_t id) {
    if (a.weaken != 0) {  // Höllenfurcht: A und D der Kreatur für 1 s gesenkt, nur wer die Wirkung nicht trägt
        weaken(id, a.key, a.weaken, 1.0);
        return true;
    }
    if (a.key == 1102) {  // the breath's fires: who meets one and does not burn yet burns for a.index seconds
        if (!is_burning(id)) add_dot(id, double(a.index), a.damage);
        return true;
    }
    if (a.sudden > 0) {  // Pentagramm: bis zu dieser Stufe ein sofortiger Tod
        const CreatureFight* f = c_.ensure(id);
        if (f && f->level <= a.sudden) {
            const float death[4] = {65534.0f, 0, 0, 0};
            sure_strike(id, death);
            return true;
        }
    }
    if (a.only_undead) {
        const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c_.creature(id)->type));
        if (!rec || (rec->creature_class != 5 && rec->creature_class != 9 && rec->creature_class != 11)) return false;
    }
    sure_strike(id, a.damage);
    if (a.key == 28) disarm_roll(id, a.index);  // at each beat of the gust (0x5ACFEF)
    return true;
}

void HeroArts::fly_bolt(Bolt& b, double dt) {
    b.x += b.dx * b.speed * dt;
    b.y += b.dy * b.speed * dt;
    if (!s_.terrain().walkable(unit_to_cell(b.x), unit_to_cell(b.y), b.floor)) {
        b.until = now_;
        return;
    }
    if ((b.spent && b.rehit <= 0) || now_ < b.next) return;
    const std::vector<uint32_t> found = foes_within(b.x, b.y, b.radius > 0 ? b.radius : kBoltSize, FoeReach::Body);
    if (found.empty()) return;
    if (b.art == 1102) {  // the breath: who it meets burns once, it flies on (arts_daemon.cpp)
        touch_breath(b, found);
        return;
    }
    if (b.art == 1033) {  // the skull never strikes, it curses (arts_vampiress.cpp)
        touch_skull(b, found);
        return;
    }
    if (b.plain) {
        // ponytail: ein Leuchtpunkt statt des Pfeilmodells (Objekt 3070), Modell wenn es jemandem fehlt.
        if (Creature* t = c_.creature(found.front())) c_.hero_land_hit(*t, nullptr, b.strike_factor);
        b.until = now_;
        return;
    }
    if (b.through_ghosts) {  // 3069, 3079: end at their hit, but pass a ghost and strike it again after 0.5 s
        const uint32_t id = found.front();
        const CreatureRecord* rec = s_.data().creatures.find(uint32_t(c_.creature(id)->type));
        const bool ghost = rec && rec->creature_class == 11;
        fx_art_ = b.art;
        strike(id, b.strike_factor);
        fx_art_ = 0;
        if (ghost)
            b.next = now_ + 0.5;
        else
            b.until = now_;
        return;
    }
    bolt_hits(b, found);
}

// A bolt that strikes all it meets, or the spider arrow.
void HeroArts::bolt_hits(Bolt& b, const std::vector<uint32_t>& found) {
    fx_art_ = b.art;
    sound(b.hit_sound, b.x, b.y, b.floor);
    burst(b.x, b.y, b.floor, b.color, 40, 0.3);
    if (b.art == 1006) {  // Spinnenpfeil: kein Schlag, ⌊(10 + 130 L) / (50 + 20 L)⌋ Spinnen um das Ziel (15 s)
        sound(2070, b.x, b.y, b.floor);  // HELF_SPINNENPFEIL (0x5BBF1A)
        spiders(found.front(), b.level);
        fx_art_ = 0;
        b.spent = true;
        b.until = now_;
        return;
    }
    for (const uint32_t id : found) {
        if (b.knock > 0) {
            const CreatureFight* f = c_.ensure(id);
            if (f && f->level * (f->block.boss ? 1.3 : 1.0) < 5.0 * b.level + 0.4 * c_.hero_level())
                knock(id, b.knock, b.level, false);
        }
        if (b.strike_factor > 0)
            strike(id, b.strike_factor);
        else
            sure_strike(id, b.damage);
        if (b.art == 1103) break;  // the emperor's bolt strikes the first creature alone (0x5B097E)
    }
    fx_art_ = 0;
    if (b.home) b.home = next_home(found.front(), b.home);
    if (b.rehit > 0) {
        b.next = now_ + b.rehit;
        return;
    }
    b.spent = true;
    if (!b.pierces) b.until = now_;
}

// Anzeige: kurze Funken altern, Flächen und Geschosse stehen, solange es sie gibt.
void HeroArts::update_visuals(double dt) {
    for (ArtVisual& v : visuals_) v.age += dt;
    visuals_.erase(
        std::remove_if(visuals_.begin(), visuals_.end(),
                       [](const ArtVisual& v) { return v.kind != ArtVisual::Kind::Burst || v.age >= v.life; }),
        visuals_.end());
    for (const Area& a : areas_) {
        if (a.key == 1086) continue;  // nothing shows where a shell is going to strike
        ArtVisual v;
        v.kind = ArtVisual::Kind::Ring;
        v.x = a.x;
        v.y = a.y;
        v.floor = a.floor;
        v.radius = a.radius;
        v.color = a.color ? a.color : a.key == 17 ? 0xffa8c8ffu : a.key == 20 ? 0xffffffd0u : 0xfffff2a0u;
        v.age = now_;
        v.art = a.key;
        visuals_.push_back(v);
        if (a.key == 20 && a.follows) add_glow_ball(a);
    }
    for (const Bolt& b : bolts_) {
        ArtVisual v;
        v.kind = ArtVisual::Kind::Bolt;
        v.x = b.x;
        v.y = b.y;
        v.floor = b.floor;
        v.color = b.color;
        v.radius = 10;
        v.art = b.art;
        visuals_.push_back(v);
    }
    add_own_comets();
    add_trap_balls();
    for (ArtVisual& v : visuals_) v.height = s_.terrain().stand_height(v.x, v.y, v.floor) + v.lift;
}

// 0x7850D0: a ball of 21 glow points of radius 55 round the head
void HeroArts::add_glow_ball(const Area& a) {
    for (int k = 0; k < 21; ++k) {
        const double z = 1.0 - (k + 0.5) / 10.5, r = std::sqrt(1.0 - z * z), at = 2.39996 * k;
        ArtVisual dot;
        dot.kind = ArtVisual::Kind::Bolt;
        dot.x = a.x + 55.0 * r * std::cos(at);
        dot.y = a.y + 55.0 * r * std::sin(at);
        dot.floor = a.floor;
        dot.lift = 150.0 + 55.0 * z;
        dot.color = 0xffafafffu;
        dot.radius = 10;
        visuals_.push_back(dot);
    }
}

}  // namespace sacred::game
