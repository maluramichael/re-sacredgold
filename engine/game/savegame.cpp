#include "game/savegame.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>

#include "game/arts.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/save_io.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "re/inflate.h"
#include "script/interpreter.h"

namespace sacred::game {
namespace {

constexpr uint32_t kTagTime = save_tag('T', 'I', 'M', 'E');
constexpr uint32_t kTagHero = save_tag('H', 'E', 'R', 'O');
constexpr uint32_t kTagChar = save_tag('C', 'H', 'A', 'R');
constexpr uint32_t kTagPop = save_tag('P', 'O', 'P', 'U');
// empty: the creatures' hostile is by their sides alone; before, flag bit 0 made a foe too
constexpr uint32_t kTagSides = save_tag('S', 'I', 'D', 'E');
constexpr uint32_t kTagCombat = save_tag('C', 'O', 'M', 'B');
constexpr uint32_t kTagScript = save_tag('S', 'C', 'R', 'P');
constexpr uint32_t kTagHost = save_tag('H', 'O', 'S', 'T');
constexpr uint32_t kTagBrain = save_tag('B', 'R', 'A', 'N');
constexpr uint32_t kTagRunner = save_tag('S', 'E', 'C', 'T');
constexpr uint32_t kTagMusic = save_tag('M', 'U', 'S', 'I');  // seit Karte 3475, fehlt in älteren Ständen
// Gang des Helden (erneute Suche, gehaltene Taste) und die Ebenen offener NPC_Goto, seit S8. Fehlt er, gilt der
// gespeicherte Weg ohne erneute Suche.
constexpr uint32_t kTagWalk = save_tag('W', 'A', 'L', 'K');
// Todes- und Sichtfunktionen der Kreaturen (Karte 3592). Fehlt er, gelten die der frisch geladenen Sitzung.
constexpr uint32_t kTagFunctions = save_tag('C', 'F', 'U', 'N');
constexpr uint32_t kTagTimers = save_tag('T', 'M', 'R', 'S');   // Zeitgeber der Skripte, seit Karte 3612
constexpr uint32_t kTagTargets = save_tag('C', 'T', 'G', 'T');  // Gegner der Kreaturen im Kampf (Attack 92)
constexpr uint32_t kTagLevels = save_tag('C', 'L', 'V', 'L');   // Stufen der Füllkreaturen (Karte 3615)
constexpr uint32_t kTagScene = save_tag('S', 'C', 'E', 'N');    // Modi und Warteschlangen der Skripte (#3705)
constexpr uint32_t kTagSpells = save_tag('C', 'S', 'P', 'L');   // the scripts' spells on creatures (+0x2B6)
// Noch zu lernende Fertigkeiten (Karte 3717). Fehlt er, folgen sie aus Stufe und gehaltenen Fertigkeiten.
constexpr uint32_t kTagLearn = save_tag('L', 'E', 'R', 'N');
constexpr uint32_t kTagClock = save_tag('C', 'L', 'C', 'K');     // the clock where it parted from the time
constexpr uint32_t kTagRisen = save_tag('R', 'I', 'S', 'E');     // undead at or after their second life; else none
constexpr uint32_t kTagSurvival = save_tag('S', 'U', 'R', 'V');  // the hero's time since his last death; else 0
constexpr uint32_t kTagHardcore = save_tag('H', 'A', 'R', 'D');  // empty, there for a hardcore hero only
constexpr uint32_t kTagCombos = save_tag('C', 'M', 'B', 'O');    // saves without it: four empty combos
constexpr uint32_t kTagBar = save_tag('A', 'B', 'A', 'R');       // the bar's art slots; without it they fill anew
constexpr uint32_t kTagNightBar = save_tag('A', 'B', 'R', '2');  // the Vampiress's night row
constexpr uint32_t kTagArts = save_tag('A', 'R', 'T', 'R');      // the running arts (arts_save.cpp)
constexpr uint32_t kTagMap = save_tag('M', 'A', 'P', 'S');       // aufgedeckte Karte (Karte 3711)
constexpr uint32_t kTagFoe = save_tag('L', 'F', 'O', 'E');       // the foe killed last; without it none
constexpr uint32_t kTagKept = save_tag('K', 'E', 'P', 'T');      // kept_creatures.h; without it none
constexpr uint32_t kTagKills = save_tag('R', 'K', 'I', 'L');     // region_kills.h; without it full counters
constexpr uint32_t kTagPotions = save_tag('P', 'O', 'T', 'N');   // potions and poison at work; without it none
constexpr uint32_t kTagArtKeys = save_tag('A', 'K', 'E', 'Y');   // the arts on F1 to F6; without it none
constexpr uint32_t kTagBooks = save_tag('B', 'O', 'O', 'K');     // the read books; without it none
constexpr uint32_t kTagCrc = save_tag('C', 'R', 'C', '0');
constexpr uint32_t kTagScriptWorld = save_tag('S', 'W', 'L', 'D');  // Pools und Regionen (script_world.h)
constexpr uint32_t kTagRegions = save_tag('R', 'E', 'G', 'N');      // gelaufene Region<n>Init (#3756)

constexpr size_t kNameLimit = 256;
constexpr size_t kTrailer = 12;  // Abschnitt CRC0: Kennung, Länge 4, Prüfsumme

[[noreturn]] void bad(const std::string& m) {
    throw std::runtime_error(m);
}

// ---- Aufzählungen prüfen ---------------------------------------------------------------------------------

uint8_t enum_u8(SaveReader& r, uint8_t max, const char* what) {
    const uint8_t v = r.u8();
    if (v > max) bad(std::string("Ungültiger Wert für ") + what);
    return v;
}

// Gegenstände schreiben und lesen write_item und read_item (game/save_io.h), auch für die gemeinsame Truhe.

// ---- Held ------------------------------------------------------------------------------------------------

void write_hero(SaveWriter& w, const Hero& h, const std::map<uint32_t, uint16_t>& states) {
    w.f64(h.x);
    w.f64(h.y);
    w.i32(h.floor);
    w.boolean(h.on_stairs);
    w.f64(h.dir_x);
    w.f64(h.dir_y);
    w.u8(uint8_t(h.gait));
    w.count(h.way.size());
    for (const WayPoint& p : h.way) {
        w.f64(p.x);
        w.f64(p.y);
    }
    w.u64(h.next);
    w.f64(h.clip_time);
    w.f64(h.distance);
    w.u32(h.building);
    w.count(states.size());
    for (const auto& kv : states) {
        w.u32(kv.first);
        w.u16(kv.second);
    }
}

void read_hero(SaveReader& r, Hero& h, std::map<uint32_t, uint16_t>& states) {
    h.x = r.f64();
    h.y = r.f64();
    h.floor = r.i32();
    h.on_stairs = r.boolean();
    h.dir_x = r.f64();
    h.dir_y = r.f64();
    const uint8_t g = r.u8();
    if (g > uint8_t(Gait::Run)) bad("Ungültige Gangart des Helden");
    h.gait = Gait(g);
    const size_t n = r.count(16);
    h.way.resize(n);
    for (WayPoint& p : h.way) {
        p.x = r.f64();
        p.y = r.f64();
    }
    h.next = size_t(r.u64());
    if (h.next > h.way.size()) bad("Wegposition des Helden außerhalb des Wegs");
    h.clip_time = r.f64();
    h.distance = r.f64();
    h.building = r.u32();
    const size_t m = r.count(6);
    for (size_t i = 0; i < m; ++i) {
        const uint32_t b = r.u32();
        states[b] = r.u16();
    }
}

void write_walk(SaveWriter& w, const Hero& h, const std::vector<Creature>& creatures) {
    w.f64(h.walk_x);
    w.f64(h.walk_y);
    w.f64(h.target_x);
    w.f64(h.target_y);
    w.i32(h.target_floor);
    w.f64(h.search_x);
    w.f64(h.search_y);
    w.f64(h.search_age);
    w.f64(h.tick);
    w.boolean(h.searched);
    w.boolean(h.cut);
    w.boolean(h.direct);
    w.f64(h.run_on);
    w.u8(uint8_t(h.moved));
    size_t n = 0;
    for (const Creature& c : creatures) n += c.goto_floor >= 0 ? 1 : 0;
    w.count(n);
    for (const Creature& c : creatures)
        if (c.goto_floor >= 0) {
            w.u32(c.id);
            w.i32(c.goto_floor);
            w.f64(c.search_age);
            w.f64(c.search_x);
            w.f64(c.search_y);
            w.boolean(c.searched);
        }
}

struct ScriptWalk {
    uint32_t id = 0;
    int floor = -1;
    double age = 0, x = 0, y = 0;
    bool searched = false;
};

void read_walk(SaveReader& r, Hero& h, std::vector<ScriptWalk>& walks) {
    h.walk_x = r.f64();
    h.walk_y = r.f64();
    h.target_x = r.f64();
    h.target_y = r.f64();
    h.target_floor = r.i32();
    h.search_x = r.f64();
    h.search_y = r.f64();
    h.search_age = r.f64();
    h.tick = r.f64();
    h.searched = r.boolean();
    h.cut = r.boolean();
    h.direct = r.boolean();
    h.run_on = r.f64();
    h.moved = Gait(enum_u8(r, uint8_t(Gait::Run), "Letzte Gangart des Helden"));
    const size_t n = r.count(33);
    walks.resize(n);
    for (ScriptWalk& s : walks) {
        s.id = r.u32();
        s.floor = r.i32();
        s.age = r.f64();
        s.x = r.f64();
        s.y = r.f64();
        s.searched = r.boolean();
    }
}

// ---- Funktionen der Kreaturen ----------------------------------------------------------------------------

struct CreatureFunctions {
    uint32_t id = 0;
    std::string death, sight;
    bool pending = false;
};

void write_functions(SaveWriter& w, const std::vector<Creature>& creatures) {
    const auto has = [](const Creature& c) { return !c.death_function.empty() || !c.sight_function.empty(); };
    w.count(size_t(std::count_if(creatures.begin(), creatures.end(), has)));
    for (const Creature& c : creatures)
        if (has(c)) {
            w.u32(c.id);
            w.str(c.death_function);
            w.str(c.sight_function);
            w.boolean(c.sight_pending);
        }
}

std::vector<CreatureFunctions> read_functions(SaveReader& r) {
    std::vector<CreatureFunctions> out(r.count(13));
    for (CreatureFunctions& f : out) {
        f.id = r.u32();
        f.death = r.str();
        f.sight = r.str();
        f.pending = r.boolean();
    }
    return out;
}

void write_levels(SaveWriter& w, const std::vector<Creature>& creatures) {
    const auto has = [](const Creature& c) { return c.level > 0; };
    w.count(size_t(std::count_if(creatures.begin(), creatures.end(), has)));
    for (const Creature& c : creatures)
        if (has(c)) {
            w.u32(c.id);
            w.i32(c.level);
        }
}

void write_spells(SaveWriter& w, const std::vector<Creature>& creatures) {
    const auto has = [](const Creature& c) { return c.spell != 0; };
    w.count(size_t(std::count_if(creatures.begin(), creatures.end(), has)));
    for (const Creature& c : creatures)
        if (has(c)) {
            w.u32(c.id);
            w.u8(c.spell);
        }
}

// ---- Charakter -------------------------------------------------------------------------------------------

void write_character(SaveWriter& w, const HeroCharacter& c) {
    const rules::CharacterSheet& s = c.sheet();
    w.i32(s.hero_class);
    w.i32(s.level);
    w.u32(s.experience);
    w.i32(s.stats.level);
    for (int v : s.stats.base) w.i32(v);
    for (int v : s.stats.spent) w.i32(v);
    for (int v : s.stats.item_attr) w.i32(v);
    w.count(s.skills.size());
    for (const rules::SkillSlot& k : s.skills) {
        w.i32(k.id);
        w.i32(k.level);
    }
    w.count(c.arts().size());
    for (const HeroArt& a : c.arts()) {
        w.u32(a.kind);
        w.u16(a.id);
        w.u8(a.level);
        w.u8(a.temp_level);
        w.u16(a.flags);
        w.f32(a.regeneration);
        w.f32(a.factor);
        w.f32(a.remaining);
    }
    w.i32(c.attribute_points());
    w.i32(c.skill_points());
    w.i32(c.health());
    const InventorySnapshot inv = c.inventory().snapshot();
    w.u32(inv.gold);
    w.u32(inv.next_id);
    w.count(inv.backpack.size());
    for (const InventorySnapshot::Placed& p : inv.backpack) {
        w.i32(p.x);
        w.i32(p.y);
        write_item(w, p.item);
    }
    w.count(inv.worn.size());
    for (const InventorySnapshot::Worn& p : inv.worn) {
        w.i32(p.slot);
        write_item(w, p.item);
    }
    w.boolean(inv.has_held);
    if (inv.has_held) write_item(w, inv.held);
}

// Liest den Charakter in "out"; base: Bogen der frischen Sitzung (abgeleitete Felder bleiben).
void read_character(SaveReader& r, const HeroCharacter& base, HeroCharacter::Restore& out) {
    out.sheet = base.sheet();
    rules::CharacterSheet& s = out.sheet;
    s.hero_class = r.i32();
    s.level = r.i32();
    if (s.level < 1 || s.level > rules::kMaxLevel) bad("Stufe des Helden außerhalb des Bereichs");
    s.experience = r.u32();
    s.stats.level = r.i32();
    for (int& v : s.stats.base) v = r.i32();
    for (int& v : s.stats.spent) v = r.i32();
    for (int& v : s.stats.item_attr) v = r.i32();
    const size_t ns = r.count(8);
    s.skills.resize(ns);
    for (rules::SkillSlot& k : s.skills) {
        k.id = r.i32();
        k.level = r.i32();
        if (k.id < 0 || k.id > 255 || k.level < 0 || k.level > 1000) bad("Ungültige Fertigkeit des Helden");
    }
    const size_t na = r.count(22);
    out.arts.resize(na);
    for (HeroArt& a : out.arts) {
        a.kind = r.u32();
        a.id = r.u16();
        a.level = r.u8();
        a.temp_level = r.u8();
        a.flags = r.u16();
        a.regeneration = r.f32();
        a.factor = r.f32();
        a.remaining = r.f32();
    }
    out.attribute_points = r.i32();
    out.skill_points = r.i32();
    out.health = r.i32();
    InventorySnapshot inv;
    inv.gold = r.u32();
    inv.next_id = r.u32();
    const size_t nb = r.count(8 + kItemMin);
    inv.backpack.resize(nb);
    for (InventorySnapshot::Placed& p : inv.backpack) {
        p.x = r.i32();
        p.y = r.i32();
        p.item = read_item(r);
    }
    const size_t nw = r.count(4 + kItemMin);
    inv.worn.resize(nw);
    for (InventorySnapshot::Worn& p : inv.worn) {
        p.slot = r.i32();
        p.item = read_item(r);
    }
    inv.has_held = r.boolean();
    if (inv.has_held) inv.held = read_item(r);
    out.inventory = HeroInventory(s.hero_class);
    if (!out.inventory.restore(inv)) bad("Das Inventar des Helden passt nicht (Platz belegt oder Kennung doppelt)");
}

void write_combos(SaveWriter& w, const HeroCombos& combos) {
    for (const HeroCombo& c : combos) {
        for (int i = 0; i < 4; ++i) {
            w.u32(c.arts[i]);
            w.u16(c.levels[i]);
        }
        w.f32(c.wait);
        w.f32(c.speed);
        w.f32(c.done);
    }
}

void read_combos(SaveReader& r, HeroCombos& out) {
    for (HeroCombo& c : out) {
        for (int i = 0; i < 4; ++i) {
            c.arts[i] = r.u32();
            c.levels[i] = r.u16();
        }
        c.wait = r.f32();
        c.speed = r.f32();
        c.done = r.f32();
        if (!std::isfinite(c.wait) || !std::isfinite(c.speed) || !std::isfinite(c.done) || c.wait <= 0)
            bad("Invalid combo of the hero");
    }
}

void write_potions(SaveWriter& w, const HeroPotions& p) {
    w.f64(p.against_undead);
    w.f64(p.mentor);
    w.f64(p.poison.seconds);
    w.f32(p.poison.value);
    w.i32(p.poison.ticker.gathered);
}

void read_potions(SaveReader& r, HeroPotions& p) {
    p.against_undead = r.f64();
    p.mentor = r.f64();
    p.poison.seconds = r.f64();
    p.poison.value = r.f32();
    p.poison.ticker.gathered = r.i32();
    const auto in = [](double v, double most) { return v >= 0 && v <= most; };  // false for NaN
    if (!in(p.against_undead, 1e6) || !in(p.mentor, 1e6) || !in(p.poison.seconds, 1e6) || !in(p.poison.value, 1e6) ||
        !in(p.poison.ticker.gathered, 1e9))
        bad("Invalid potions of the hero");
}

// ---- Population ------------------------------------------------------------------------------------------

void write_creature(SaveWriter& w, const Creature& c) {
    w.u32(c.id);
    w.str(c.name);
    w.i32(c.type);
    w.count(c.equipment.size());
    for (int32_t e : c.equipment) w.i32(e);
    w.u8(uint8_t(c.origin));
    w.i32(c.origin_sx);
    w.i32(c.origin_sy);
    w.boolean(c.hostile && !c.foe_by_item);
    w.u32(c.flags);
    w.boolean(c.flags_set);
    w.i32(c.group);
    w.boolean(c.dialog);
    w.str(c.dialog_name);
    w.boolean(c.gone);
    w.f64(c.x);
    w.f64(c.y);
    w.i32(c.floor);
    w.f64(c.home_x);
    w.f64(c.home_y);
    w.i32(c.home_floor);
    w.f64(c.dir_x);
    w.f64(c.dir_y);
    w.u8(uint8_t(c.stride));
    w.count(c.way.size());
    for (const WayPoint& p : c.way) {
        w.f64(p.x);
        w.f64(p.y);
    }
    w.count(c.way_floor.size());
    for (int f : c.way_floor) w.i32(f);
    w.u64(c.next);
    w.f64(c.clip_time);
    w.f64(c.clip_phase);
    w.f64(c.timer);
    w.boolean(c.awake);
    w.boolean(c.goto_pending);
    w.f64(c.goto_x);
    w.f64(c.goto_y);
    w.boolean(c.scripted);
    w.boolean(c.fighting);
}

constexpr size_t kCreatureMin = 100;

Creature read_creature(SaveReader& r) {
    Creature c;
    c.id = r.u32();
    c.name = r.str();
    c.type = r.i32();
    const size_t ne = r.count(4);
    c.equipment.resize(ne);
    for (int32_t& e : c.equipment) e = r.i32();
    c.origin = Origin(enum_u8(r, uint8_t(Origin::Script), "Herkunft einer Kreatur"));
    c.origin_sx = r.i32();
    c.origin_sy = r.i32();
    c.hostile = r.boolean();
    c.flags = r.u32();
    c.flags_set = r.boolean();
    c.group = r.i32();
    c.dialog = r.boolean();
    c.dialog_name = r.str();
    c.gone = r.boolean();
    c.x = r.f64();
    c.y = r.f64();
    c.floor = r.i32();
    c.home_x = r.f64();
    c.home_y = r.f64();
    c.home_floor = r.i32();
    c.dir_x = r.f64();
    c.dir_y = r.f64();
    c.stride = Stride(enum_u8(r, uint8_t(Stride::Run), "Gangart einer Kreatur"));
    const size_t nw = r.count(16);
    c.way.resize(nw);
    for (WayPoint& p : c.way) {
        p.x = r.f64();
        p.y = r.f64();
    }
    const size_t nf = r.count(4);
    c.way_floor.resize(nf);
    for (int& f : c.way_floor) f = r.i32();
    c.next = size_t(r.u64());
    if (c.next > c.way.size()) bad("Wegposition einer Kreatur außerhalb des Wegs");
    c.clip_time = r.f64();
    c.clip_phase = r.f64();
    c.timer = r.f64();
    c.awake = r.boolean();
    c.goto_pending = r.boolean();
    c.goto_x = r.f64();
    c.goto_y = r.f64();
    c.scripted = r.boolean();
    c.fighting = r.boolean();
    return c;
}

void write_object(SaveWriter& w, const WorldObject& o) {
    w.u32(o.id);
    w.str(o.name);
    w.i32(o.type);
    w.u8(uint8_t(o.origin));
    w.i32(o.origin_sx);
    w.i32(o.origin_sy);
    w.i32(o.cx);
    w.i32(o.cy);
    w.i32(o.floor);
    w.f64(o.x);
    w.f64(o.y);
    w.boolean(o.has_point);
    w.f64(o.px);
    w.f64(o.py);
    w.f64(o.heading);
    w.str(o.trigger);
    w.str(o.contents);
    w.boolean(o.gone);
    w.u16(o.pose);
    w.f64(o.pose_time);
}

constexpr size_t kObjectMin = 90;

WorldObject read_object(SaveReader& r) {
    WorldObject o;
    o.id = r.u32();
    o.name = r.str();
    o.type = r.i32();
    o.origin = Origin(enum_u8(r, uint8_t(Origin::Script), "Herkunft eines Objekts"));
    o.origin_sx = r.i32();
    o.origin_sy = r.i32();
    o.cx = r.i32();
    o.cy = r.i32();
    o.floor = r.i32();
    o.x = r.f64();
    o.y = r.f64();
    o.has_point = r.boolean();
    o.px = r.f64();
    o.py = r.f64();
    o.heading = r.f64();
    o.trigger = r.str();
    o.contents = r.str();
    o.gone = r.boolean();
    o.pose = r.u16();
    o.pose_time = r.f64();
    return o;
}

// ---- Kampf -----------------------------------------------------------------------------------------------

void write_block(SaveWriter& w, const rules::CombatBlock& b) {
    w.i32(b.level);
    w.boolean(b.hero);
    w.i32(b.creature_type);
    w.i32(b.creature_class);
    for (int v : b.attributes) w.i32(v);
    for (float v : b.damage_min) w.f32(v);
    for (float v : b.damage_max) w.f32(v);
    for (float v : b.damage_factor) w.f32(v);
    for (float v : b.resistance) w.f32(v);
    w.f32(b.attack);
    w.f32(b.defense);
    w.f32(b.attack_factor);
    w.f32(b.defense_factor);
    w.i32(b.attack_speed);
    w.i32(b.pace);
    w.i32(b.max_health);
    for (uint8_t v : b.damping) w.u8(v);
    w.boolean(b.boss);
    w.boolean(b.champion);
}

rules::CombatBlock read_block(SaveReader& r) {
    rules::CombatBlock b;
    b.level = r.i32();
    b.hero = r.boolean();
    b.creature_type = r.i32();
    b.creature_class = r.i32();
    for (int& v : b.attributes) v = r.i32();
    for (float& v : b.damage_min) v = r.f32();
    for (float& v : b.damage_max) v = r.f32();
    for (float& v : b.damage_factor) v = r.f32();
    for (float& v : b.resistance) v = r.f32();
    b.attack = r.f32();
    b.defense = r.f32();
    b.attack_factor = r.f32();
    b.defense_factor = r.f32();
    b.attack_speed = r.i32();
    b.pace = r.i32();
    b.max_health = r.i32();
    for (uint8_t& v : b.damping) v = r.u8();
    b.boss = r.boolean();
    b.champion = r.boolean();
    return b;
}

void write_combat(SaveWriter& w, const CombatSnapshot& c) {
    const HeroFight& h = c.hero;
    w.u32(h.weapon_type);
    w.i32(h.weapon_class);
    w.u32(h.weapon_profile);
    w.u32(h.voice);
    w.u8(uint8_t(h.phase));
    w.f64(h.phase_time);
    w.u32(h.target);
    w.boolean(h.until_dead);
    w.i32(h.strikes_left);
    w.f64(h.strike_len);
    w.f64(h.strike_rate);
    w.f64(h.hit_at);
    w.f64(h.second_hit_at);
    w.i32(h.hits_done);
    w.f64(h.repath);
    w.f64(h.hit_clip);
    w.i32(h.death_slot);
    w.f64(h.death_len);
    w.f64(h.fight_until);
    w.i32(h.regen.acc);
    w.boolean(h.knockdown.first);
    w.boolean(h.knockdown.second);
    w.f64(h.step_phase);
    w.i32(h.deaths);

    w.count(c.fights.size());
    for (const CreatureFight& f : c.fights) {
        w.u32(f.id);
        w.i32(f.level);
        write_block(w, f.block);
        w.i32(f.health);
        w.u8(uint8_t(f.phase));
        w.f64(f.phase_time);
        w.f64(f.strike_len);
        w.f64(f.strike_rate);
        w.f64(f.hit_at);
        w.boolean(f.hit_done);
        w.boolean(f.chained);
        w.f64(f.hit_clip);
        w.i32(f.death_slot);
        w.f64(f.death_len);
        w.boolean(f.fled);
        w.boolean(f.attackable);
        w.boolean(f.hostile);
        w.f64(f.order_x);
        w.f64(f.order_y);
        w.f64(f.ring);
        w.i32(f.regen.acc);
        w.u32(f.voice);
        w.i32(f.size);
    }

    const CombatStats& t = c.stats;
    w.u64(t.hero_strikes);
    w.u64(t.hero_hits);
    w.u64(t.creature_strikes);
    w.u64(t.creature_hits);
    w.u64(t.kills);
    w.u64(t.drops);
    w.u64(t.hero_deaths);
    w.u64(t.engagements);
    w.u64(t.flights);
    w.u64(t.level_ups);
    w.i64(t.damage_dealt);
    w.i64(t.damage_taken);
    w.u32(c.random_state);
    w.f64(c.time);
    w.f64(c.tick_acc);
    w.f64(c.look_acc);
    w.i32(c.home.x);
    w.i32(c.home.y);
    w.i32(c.home.floor);
}

constexpr size_t kFightMin = 150;

CombatSnapshot read_combat(SaveReader& r) {
    CombatSnapshot c;
    HeroFight& h = c.hero;
    h.weapon_type = r.u32();
    h.weapon_class = r.i32();
    h.weapon_profile = r.u32();
    h.voice = r.u32();
    h.phase = HeroFight::Phase(enum_u8(r, uint8_t(HeroFight::Phase::Dead), "Phase des Helden im Kampf"));
    h.phase_time = r.f64();
    h.target = r.u32();
    h.until_dead = r.boolean();
    h.strikes_left = r.i32();
    h.strike_len = r.f64();
    h.strike_rate = r.f64();
    h.hit_at = r.f64();
    h.second_hit_at = r.f64();
    h.hits_done = r.i32();
    h.repath = r.f64();
    h.hit_clip = r.f64();
    h.death_slot = r.i32();
    h.death_len = r.f64();
    h.fight_until = r.f64();
    h.regen.acc = r.i32();
    h.knockdown.first = r.boolean();
    h.knockdown.second = r.boolean();
    h.step_phase = r.f64();
    h.deaths = r.i32();

    const size_t n = r.count(kFightMin);
    c.fights.resize(n);
    uint32_t prev = 0;
    for (size_t i = 0; i < n; ++i) {
        CreatureFight& f = c.fights[i];
        f.id = r.u32();
        if (i > 0 && f.id <= prev) bad("Kampfzustände nicht nach Kennung geordnet");
        prev = f.id;
        f.level = r.i32();
        f.block = read_block(r);
        f.health = r.i32();
        f.phase = CreatureFight::Phase(enum_u8(r, uint8_t(CreatureFight::Phase::Dead), "Phase einer Kreatur im Kampf"));
        f.phase_time = r.f64();
        f.strike_len = r.f64();
        f.strike_rate = r.f64();
        f.hit_at = r.f64();
        f.hit_done = r.boolean();
        f.chained = r.boolean();
        f.hit_clip = r.f64();
        f.death_slot = r.i32();
        f.death_len = r.f64();
        f.fled = r.boolean();
        f.attackable = r.boolean();
        f.hostile = r.boolean();
        f.order_x = r.f64();
        f.order_y = r.f64();
        f.ring = r.f64();
        f.regen.acc = r.i32();
        f.voice = r.u32();
        f.size = r.i32();
    }

    CombatStats& t = c.stats;
    t.hero_strikes = r.u64();
    t.hero_hits = r.u64();
    t.creature_strikes = r.u64();
    t.creature_hits = r.u64();
    t.kills = r.u64();
    t.drops = r.u64();
    t.hero_deaths = r.u64();
    t.engagements = r.u64();
    t.flights = r.u64();
    t.level_ups = r.u64();
    t.damage_dealt = r.i64();
    t.damage_taken = r.i64();
    c.random_state = r.u32();
    c.time = r.f64();
    c.tick_acc = r.f64();
    c.look_acc = r.f64();
    c.home.x = r.i32();
    c.home.y = r.i32();
    c.home.floor = r.i32();
    return c;
}

// ---- Skript, Host, KI, Sektorläufer ------------------------------------------------------------------------

void write_script(SaveWriter& w, const script::Interpreter::StateSnapshot& s) {
    w.count(s.vars.size());
    for (const script::ScriptVariable& v : s.vars) {
        w.str(v.name);
        w.i32(v.value);
    }
    w.count(s.quest_flags.size());
    for (uint32_t f : s.quest_flags) w.u32(f);
    w.bytes(s.done);
    w.count(s.defpos.size());
    for (const script::Interpreter::DefPosEntry& e : s.defpos) {
        w.str(e.name);
        for (int32_t v : e.v) w.i32(v);
        w.i32(e.count);
        w.str(e.alias);
    }
    w.count(s.dialogs.size());
    for (const std::vector<uint8_t>& d : s.dialogs) w.bytes(d);
}

script::Interpreter::StateSnapshot read_script(SaveReader& r) {
    script::Interpreter::StateSnapshot s;
    const size_t nv = r.count(8);
    s.vars.resize(nv);
    for (script::ScriptVariable& v : s.vars) {
        v.name = r.str();
        v.value = r.i32();
    }
    const size_t nq = r.count(4);
    s.quest_flags.resize(nq);
    for (uint32_t& f : s.quest_flags) f = r.u32();
    s.done = r.bytes();
    const size_t nd = r.count(28);
    s.defpos.resize(nd);
    for (script::Interpreter::DefPosEntry& e : s.defpos) {
        e.name = r.str();
        for (int32_t& v : e.v) v = r.i32();
        e.count = r.i32();
        if (e.count < 0 || e.count > 4) bad("Ungültige Zahl der Werte einer DefPos");
        e.alias = r.str();
    }
    const size_t ng = r.count(4);
    s.dialogs.resize(ng);
    for (std::vector<uint8_t>& d : s.dialogs) d = r.bytes();
    return s;
}

void write_host(SaveWriter& w, const HostSnapshot& h) {
    w.u32(h.seed);
    w.u8(uint8_t(h.origin));
    w.i32(h.sx);
    w.i32(h.sy);
    w.boolean(h.start_found);
    w.i32(h.start.x);
    w.i32(h.start.y);
    w.i32(h.start.floor);
    w.i64(h.gold);
    w.i64(h.experience);
    w.count(h.log.size());
    for (const auto& q : h.log) {
        w.i32(q.first);
        w.count(q.second.size());
        for (const auto& line : q.second) {
            w.i32(line.first);
            w.str(line.second);
        }
    }
    w.count(h.quest_states.size());
    for (const auto& q : h.quest_states) {
        w.i32(q.first);
        w.u8(uint8_t(q.second));
    }
    w.count(h.spawn_values.size());
    for (const auto& sv : h.spawn_values) {
        w.i32(sv.first);
        w.i32(sv.second.density);
        w.i32(sv.second.lowest);
        w.i32(sv.second.highest);
        w.boolean(sv.second.set);
    }
    w.count(h.rules.size());
    for (const GroupRule& g : h.rules) {
        w.count(g.types.size());
        for (int32_t t : g.types) w.i32(t);
        for (int32_t v : g.pool) w.i32(v);
        for (int32_t v : g.chance) w.i32(v);
        w.str(g.name);
        w.count(g.spells.size());
        for (const std::string& sp : g.spells) w.str(sp);
    }
}

HostSnapshot read_host(SaveReader& r) {
    HostSnapshot h;
    h.seed = r.u32();
    h.origin = Origin(enum_u8(r, uint8_t(Origin::Script), "Herkunft im Skript-Host"));
    h.sx = r.i32();
    h.sy = r.i32();
    h.start_found = r.boolean();
    h.start.x = r.i32();
    h.start.y = r.i32();
    h.start.floor = r.i32();
    h.gold = r.i64();
    h.experience = r.i64();
    const size_t nq = r.count(8);
    for (size_t i = 0; i < nq; ++i) {
        const int32_t q = r.i32();
        const size_t nl = r.count(8);
        auto& lines = h.log[q];
        for (size_t k = 0; k < nl; ++k) {
            const int32_t kind = r.i32();
            lines.emplace_back(kind, r.str());
        }
    }
    const size_t ns = r.count(5);
    for (size_t i = 0; i < ns; ++i) {
        const int32_t q = r.i32();
        h.quest_states[q] = script::QuestEvent(enum_u8(r, uint8_t(script::QuestEvent::Untriggered), "Questzustand"));
    }
    const size_t nv = r.count(17);
    for (size_t i = 0; i < nv; ++i) {
        const int key = r.i32();
        SpawnValues v;
        v.density = r.i32();
        v.lowest = r.i32();
        v.highest = r.i32();
        v.set = r.boolean();
        h.spawn_values[key] = v;
    }
    const size_t ng = r.count(4 + 12 + 12 + 4 + 4);
    h.rules.resize(ng);
    for (GroupRule& g : h.rules) {
        const size_t nt = r.count(4);
        g.types.resize(nt);
        for (int32_t& t : g.types) t = r.i32();
        for (int32_t& v : g.pool) v = r.i32();
        for (int32_t& v : g.chance) v = r.i32();
        g.name = r.str();
        const size_t np = r.count(4);
        g.spells.resize(np);
        for (std::string& sp : g.spells) sp = r.str();
    }
    return h;
}

void write_runner(SaveWriter& w, const RunnerSnapshot& s) {
    w.i32(s.cx);
    w.i32(s.cy);
    for (const std::vector<int>* l : {&s.active, &s.pending, &s.init_done}) {
        w.count(l->size());
        for (int v : *l) w.i32(v);
    }
}

RunnerSnapshot read_runner(SaveReader& r) {
    RunnerSnapshot s;
    s.cx = r.i32();
    s.cy = r.i32();
    for (std::vector<int>* l : {&s.active, &s.pending, &s.init_done}) {
        const size_t n = r.count(4);
        l->resize(n);
        for (int& v : *l) {
            v = r.i32();
            if (v < 0 || v >= 10000) bad("Sektorkennung außerhalb des Bereichs");
        }
    }
    return s;
}

// ---- Kopf ------------------------------------------------------------------------------------------------

void write_header(SaveWriter& w, const GameSession& s) {
    const HeroChoice& c = s.config().hero;
    w.u32(kSaveMagic);
    w.u32(kSaveVersion);
    w.u32(c.hero_class);
    w.u32(c.world_class);
    w.boolean(c.underworld);
    w.u8(uint8_t(std::clamp(c.difficulty, 0, 255)));
    w.u32(s.config().seed);
    w.u32(uint32_t(std::max(0, s.character().level())));
    w.f64(s.time());
    w.str(c.name.size() > kNameLimit ? c.name.substr(0, kNameLimit) : c.name);
}

// Liest den Kopf, gibt die Länge in Bytes zurück; wirft bei Fehlern.
size_t parse_header(ByteView data, SaveHeader& h) {
    SaveReader r(data);
    if (r.u32() != kSaveMagic) bad("Kein Spielstand dieses Spiels (Kennung RSG1 fehlt)");
    h.version = r.u32();
    if (h.version != kSaveVersion) bad("Spielstandversion " + std::to_string(h.version) + " wird nicht gelesen");
    h.hero_class = r.u32();
    h.world_class = r.u32();
    h.underworld = r.boolean();
    h.difficulty = r.u8();
    h.seed = r.u32();
    h.level = int(r.u32());
    h.play_time = r.f64();
    const uint32_t n = r.u32();
    if (n > kNameLimit || n > r.remaining()) bad("Name im Kopf des Spielstands zu lang");
    h.name.resize(n);
    for (uint32_t i = 0; i < n; ++i) h.name[i] = char(r.u8());
    return r.pos();
}

// ---- Zusammenstellen und Anwenden --------------------------------------------------------------------------

// Ein Schritt braucht mindestens so viele Bytes (zur Prüfung der Anzahl).
constexpr size_t kStepMin = 1 + 4 + 4 + 8 + 8 + 4 + 4 + 8 + 8 + 4;

void write_scene(SaveWriter& w, const SceneState& s) {
    w.u8(s.anim ? 1 : 0);
    w.u8(s.cinema ? 1 : 0);
    w.u32(s.focus);
    w.f64(s.time);
    w.count(s.queues.size());
    for (const auto& q : s.queues) {
        w.u32(q.first);
        w.count(q.second.size());
        for (const SceneStep& p : q.second) {
            w.u8(uint8_t(p.kind));
            w.i32(p.value);
            w.u32(p.other);
            w.f64(p.x);
            w.f64(p.y);
            w.i32(p.floor);
            w.i32(p.tries);
            w.f64(p.from_x);
            w.f64(p.from_y);
            w.str(p.text);
        }
    }
}

SceneState read_scene(SaveReader& r) {
    SceneState s;
    s.anim = r.u8() != 0;
    s.cinema = r.u8() != 0;
    s.focus = r.u32();
    s.time = r.f64();
    const size_t n = r.count(4 + 4);
    for (size_t i = 0; i < n; ++i) {
        std::vector<SceneStep>& q = s.queues[r.u32()];
        q.resize(r.count(kStepMin));
        for (SceneStep& p : q) {
            p.kind = SceneStep::Kind(r.u8());
            p.value = r.i32();
            p.other = r.u32();
            p.x = r.f64();
            p.y = r.f64();
            p.floor = r.i32();
            p.tries = r.i32();
            p.from_x = r.f64();
            p.from_y = r.f64();
            p.text = r.str();
        }
    }
    return s;
}

void write_row(SaveWriter& w, const uint16_t (&ids)[5]) {
    for (const uint16_t id : ids) w.u16(id);
}

void read_row(SaveReader& r, uint16_t (&ids)[5]) {
    for (uint16_t& id : ids) id = r.u16();
}

void write_bar(SaveWriter& w, const ArtBar& bar) {
    write_row(w, bar.row(false));
    w.i32(bar.selected);
    w.i32(bar.min_slots);
}

// The bar is read showing the day row; the arts that load after it switch to the night row (apply_boost).
void read_bar(SaveReader& r, ArtBar& bar) {
    read_row(r, bar.ids);
    bar.selected = r.i32();
    bar.min_slots = r.i32();
    if (bar.selected < 0 || bar.selected > 4 || bar.min_slots < 0 || bar.min_slots > 5) bad("Invalid art bar");
}

struct Staged {
    double time = 0;
    Hero hero;
    std::map<uint32_t, uint16_t> building_states;
    HeroCharacter::Restore character;
    std::vector<Creature> creatures;
    std::vector<WorldObject> objects;
    uint32_t next_id = 0;
    script::Interpreter::StateSnapshot script;
    HostSnapshot host;
    CreatureBrain::Snapshot brain;
    RunnerSnapshot runner;
    CombatSnapshot combat;
    double survived = 0;
    MusicRequest music;
    Hero walk;  // nur die Felder des Abschnitts WALK
    std::vector<ScriptWalk> script_walks;
    std::vector<std::pair<uint32_t, int>> levels;  // Kennung, Stufe
    std::vector<std::pair<uint32_t, uint8_t>> spells;
    std::vector<CreatureFunctions> functions;
    std::vector<ScriptTimer> timers;
    SceneState scene;
    std::vector<std::pair<uint32_t, uint32_t>> targets;  // Kreatur, Gegner
    std::vector<std::pair<uint32_t, SecondLife>> risen;
    ScriptWorld script_world;
    std::vector<script::Interpreter::PoolEntry> pools;
    double clock = 0;
    ExploredMap map;
    std::map<int, bool> regions;  // fehlt in älteren Ständen: dort lief keine Regionsfunktion
    KeptCreatures::State kept;
    std::vector<RegionKills::Counter> region_kills;
    std::vector<uint8_t> arts;  // the section ARTR, read into the session's arts once it stands
    std::vector<uint32_t> read_books;
    // The flags stand together: spread over the members they cost 33 bytes of padding (clang-tidy).
    bool has_music = false;
    bool has_walk = false;
    bool has_functions = false;
    bool has_script_world = false;
    bool has_sides = false;
    bool has_clock = false;  // missing: the clock shows the time of the session
    bool has_map = false;
};

void append_section(SaveWriter& out, uint32_t tag, const SaveWriter& body) {
    out.u32(tag);
    out.u32(uint32_t(body.size()));
    out.append(body.data().data(), body.size());
}

// Undead whose second life is pending or used; a save without any has no such section.
void append_risen(SaveWriter& out, const CombatSnapshot& combat) {
    const auto marked = [](const CreatureFight& f) { return f.second_life != SecondLife::Unused; };
    const auto n = size_t(std::count_if(combat.fights.begin(), combat.fights.end(), marked));
    if (n == 0) return;
    SaveWriter w;
    w.count(n);
    for (const CreatureFight& f : combat.fights)
        if (marked(f)) {
            w.u32(f.id);
            w.u8(uint8_t(f.second_life));
        }
    append_section(out, kTagRisen, w);
}

void read_risen(SaveReader& r, std::vector<std::pair<uint32_t, SecondLife>>& risen) {
    risen.resize(r.count(5));
    for (auto& [id, life] : risen) {
        id = r.u32();
        life = SecondLife(enum_u8(r, uint8_t(SecondLife::Used), "second life of a creature"));
    }
}

void parse_section(uint32_t tag, ByteView body, const HeroCharacter& base, Staged& st, std::map<uint32_t, bool>& seen) {
    SaveReader r(body);
    if (seen[tag]) bad("Abschnitt doppelt im Spielstand");
    seen[tag] = true;
    if (tag == kTagTime) {
        st.time = r.f64();
    } else if (tag == kTagHero) {
        read_hero(r, st.hero, st.building_states);
    } else if (tag == kTagChar) {
        read_character(r, base, st.character);
    } else if (tag == kTagCombos) {
        read_combos(r, st.character.combos);
    } else if (tag == kTagBooks) {
        st.read_books.resize(r.count(4));
        for (uint32_t& type : st.read_books) type = r.u32();
    } else if (tag == kTagPop) {
        st.next_id = r.u32();
        const size_t nc = r.count(kCreatureMin);
        st.creatures.reserve(nc);
        for (size_t i = 0; i < nc; ++i) st.creatures.push_back(read_creature(r));
        const size_t no = r.count(kObjectMin);
        st.objects.reserve(no);
        for (size_t i = 0; i < no; ++i) st.objects.push_back(read_object(r));
        for (size_t i = 1; i < st.creatures.size(); ++i)
            if (st.creatures[i].id <= st.creatures[i - 1].id) bad("Kreaturenkennungen nicht aufsteigend");
        for (size_t i = 1; i < st.objects.size(); ++i)
            if (st.objects[i].id <= st.objects[i - 1].id) bad("Objektkennungen nicht aufsteigend");
        for (const Creature& c : st.creatures)
            if (c.id >= st.next_id) bad("Kreaturenkennung über der nächsten Kennung");
        for (const WorldObject& o : st.objects)
            if (o.id >= st.next_id) bad("Objektkennung über der nächsten Kennung");
    } else if (tag == kTagClock) {
        st.has_clock = true;
        st.clock = r.f64();
        if (std::isnan(st.clock) || st.clock < 0 || st.clock > 1e9) bad("Invalid clock");
    } else if (tag == kTagSides) {
        st.has_sides = true;
    } else if (tag == kTagCombat) {
        st.combat = read_combat(r);
    } else if (tag == kTagScript) {
        st.script = read_script(r);
    } else if (tag == kTagHost) {
        st.host = read_host(r);
    } else if (tag == kTagBrain) {
        st.brain.seed = r.u32();
        st.brain.tick_acc = r.f64();
        st.brain.look_acc = r.f64();
    } else if (tag == kTagRunner) {
        st.runner = read_runner(r);
    } else if (tag == kTagKept) {
        st.kept = KeptCreatures::read(r);
    } else if (tag == kTagKills) {
        st.region_kills = RegionKills::read(r);
    } else if (tag == kTagMap) {
        st.has_map = true;
        st.map = ExploredMap::load(r);
    } else if (tag == kTagRegions) {
        for (size_t i = r.count(5); i > 0; --i) {
            const int region = r.i32();
            st.regions[region] = r.boolean();
        }
    } else if (tag == kTagMusic) {
        st.has_music = true;
        st.music.name = r.str();
        st.music.id = r.u32();
    } else if (tag == kTagTimers) {
        const size_t n = r.count(4 + 4 + 8 + 4);
        st.timers.resize(n);
        for (ScriptTimer& t : st.timers) {
            t.id = r.i32();
            t.minutes = r.i32();
            t.set_at = r.i64();
            t.function = r.str();
        }
    } else if (tag == kTagScene) {
        st.scene = read_scene(r);
    } else if (tag == kTagScriptWorld) {
        st.has_script_world = true;
        read_script_world(r, st.script_world, st.pools);
    } else if (tag == kTagTargets) {
        st.targets.resize(r.count(8));
        for (auto& t : st.targets) {
            t.first = r.u32();
            t.second = r.u32();
        }
    } else if (tag == kTagRisen) {
        read_risen(r, st.risen);
    } else if (tag == kTagWalk) {
        st.has_walk = true;
        read_walk(r, st.walk, st.script_walks);
    } else if (tag == kTagFunctions) {
        st.has_functions = true;
        st.functions = read_functions(r);
    } else if (tag == kTagLearn) {
        st.character.skills_to_learn = r.i32();
        if (st.character.skills_to_learn < 0 || st.character.skills_to_learn > 6)
            bad("Ungültige Zahl noch zu lernender Fertigkeiten");
    } else if (tag == kTagSurvival) {
        st.survived = r.f64();
        if (std::isnan(st.survived) || st.survived < 0 || st.survived > 1e9) bad("Invalid survival time");
    } else if (tag == kTagHardcore) {
        st.character.hardcore = true;
    } else if (tag == kTagFoe) {
        LastFoe& foe = st.character.last_foe;
        foe.type = r.u32();
        foe.defense = r.i32();
        if (foe.defense < 0 || foe.defense > 0xffff) bad("defence of the last foe out of range");
    } else if (tag == kTagPotions) {
        read_potions(r, st.character.potions);
    } else if (tag == kTagBar) {
        read_bar(r, st.character.art_bar);
    } else if (tag == kTagArtKeys) {
        for (uint16_t& id : st.character.art_bar.keys) id = r.u16();
    } else if (tag == kTagNightBar) {
        read_row(r, st.character.art_bar.other);
    } else if (tag == kTagArts) {
        st.arts.assign(body.begin(), body.end());
        return;  // checked as HeroArts::load reads it
    } else if (tag == kTagSpells) {
        st.spells.resize(r.count(5));
        for (auto& s : st.spells) {
            s.first = r.u32();
            s.second = r.u8();
        }
    } else if (tag == kTagLevels) {
        st.levels.resize(r.count(8));
        for (auto& l : st.levels) {
            l.first = r.u32();
            l.second = r.i32();
        }
    }
    r.expect_end();
}

bool is_core_tag(uint32_t t) {
    return t == kTagTime || t == kTagHero || t == kTagChar || t == kTagPop || t == kTagCombat || t == kTagScript ||
           t == kTagHost || t == kTagBrain || t == kTagRunner || t == kTagMusic || t == kTagWalk ||
           t == kTagFunctions || t == kTagTimers || t == kTagTargets || t == kTagLevels || t == kTagScene ||
           t == kTagCombos || t == kTagLearn || t == kTagScriptWorld || t == kTagMap || t == kTagRegions ||
           t == kTagBar || t == kTagArts || t == kTagSpells || t == kTagNightBar || t == kTagSides ||
           t == kTagSurvival || t == kTagFoe || t == kTagClock || t == kTagKept || t == kTagKills || t == kTagRisen ||
           t == kTagPotions || t == kTagBooks || t == kTagHardcore || t == kTagArtKeys;
}

constexpr bool kFlying = true;
constexpr int kShoreRings = 64;  // own choice: farther than any stretch of water she can cross

void apply(GameSession& s, Staged& st) {
    s.restore_time(st.time);
    if (st.has_clock) s.restore_clock(st.clock);
    if (!st.has_sides)
        for (Creature& c : st.creatures) c.hostile = c.hostile || (c.flags & 1u) != 0;
    if (st.has_map) s.explored() = std::move(st.map);  // ältere Stände: nur was neu aufgedeckt wird
    if (st.has_walk) {
        const Hero& w = st.walk;
        Hero& h = st.hero;
        h.walk_x = w.walk_x;
        h.walk_y = w.walk_y;
        h.target_x = w.target_x;
        h.target_y = w.target_y;
        h.target_floor = w.target_floor;
        h.search_x = w.search_x;
        h.search_y = w.search_y;
        h.search_age = w.search_age;
        h.tick = w.tick;
        h.searched = w.searched;
        h.cut = w.cut;
        h.direct = w.direct;
        h.run_on = w.run_on;
        h.moved = w.moved;
    } else {
        // Älterer Stand: der gespeicherte Weg läuft vom Ort des Helden weiter.
        st.hero.walk_x = st.hero.x;
        st.hero.walk_y = st.hero.y;
        if (!st.hero.way.empty()) {
            st.hero.target_x = st.hero.way.back().x;
            st.hero.target_y = st.hero.way.back().y;
        }
    }
    for (const ScriptWalk& w : st.script_walks)
        for (Creature& c : st.creatures)
            if (c.id == w.id) {
                c.goto_floor = w.floor;
                c.search_age = w.age;
                c.search_x = w.x;
                c.search_y = w.y;
                c.searched = w.searched;
            }
    for (const auto& l : st.levels)
        for (Creature& c : st.creatures)
            if (c.id == l.first) c.level = l.second;
    for (const auto& sp : st.spells)
        for (Creature& c : st.creatures)
            if (c.id == sp.first) c.spell = sp.second;
    if (st.has_functions) {
        std::map<uint32_t, const CreatureFunctions*> of;
        for (const CreatureFunctions& f : st.functions) of[f.id] = &f;
        for (Creature& c : st.creatures) {
            const auto it = of.find(c.id);
            if (it == of.end()) continue;
            c.death_function = it->second->death;
            c.sight_function = it->second->sight;
            c.sight_pending = it->second->pending;
        }
    } else {
        // Älterer Stand: dieselbe Kreatur der frisch geladenen Sitzung (Kennung, Typ, Name, Herkunft) gibt ihre
        // Funktionen. Was vor dem Speichern starb, hat sie nie ausgeführt und holt das nicht nach.
        std::map<uint32_t, const Creature*> fresh;
        for (const Creature& c : s.population().creatures()) fresh[c.id] = &c;
        for (Creature& c : st.creatures) {
            const auto it = fresh.find(c.id);
            if (it == fresh.end()) continue;
            const Creature& f = *it->second;
            if (f.type != c.type || f.name != c.name || f.origin != c.origin || f.origin_sx != c.origin_sx ||
                f.origin_sy != c.origin_sy)
                continue;
            c.death_function = f.death_function;
            c.sight_function = f.sight_function;
            c.sight_pending = f.sight_pending;
        }
    }
    s.game().restore(st.hero, std::move(st.building_states));
    st.character.inventory.set_read_books(std::move(st.read_books));  // CHAR has built the inventory by now
    s.character().restore(std::move(st.character));
    s.population().restore(std::move(st.creatures), std::move(st.objects), st.next_id);
    s.interpreter().restore(std::move(st.script));
    // Ältere Stände kennen ihre Musik nicht: dann gilt die, die Startskript und Sektoren beim Laden verlangt haben.
    st.host.music = st.has_music ? st.music : s.host().music();
    st.host.timers = std::move(st.timers);  // ältere Stände haben keine
    st.host.scene = std::move(st.scene);    // ebenso
    s.host().restore(std::move(st.host));
    if (st.has_script_world) {
        s.host().restore_script_world(std::move(st.script_world));
        s.interpreter().set_pools(std::move(st.pools));
    }
    s.brain().restore(st.brain);
    st.runner.regions = std::move(st.regions);
    s.sectors().restore(st.runner);
    s.kept().restore(std::move(st.kept));
    s.region_kills().restore(st.region_kills);
    for (const auto& t : st.targets)
        for (CreatureFight& f : st.combat.fights)
            if (f.id == t.first) f.target = t.second;
    for (const auto& [id, life] : st.risen)
        for (CreatureFight& f : st.combat.fights)
            if (f.id == id) f.second_life = life;
    st.combat.hero.survived = st.survived;
    s.combat().restore(std::move(st.combat));
    if (!st.arts.empty()) {  // older saves: nothing runs
        SaveReader r({st.arts.data(), st.arts.size()});
        s.combat().arts().load(r);
        r.expect_end();
    }
    // Die Sektoren um den Helden müssen für das Laufen und die KI da sein; ihre Skripte laufen nicht noch einmal.
    const int hx = s.game().hero().cell_x() >> 6, hy = s.game().hero().cell_y() >> 6;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (s.store().exists(hx + dx, hy + dy)) s.store().get(hx + dx, hy + dy);
    // Older saves hold no effects: a Daemon saved in flight over water (art 1094) comes back on the nearest shore.
    const CellPos at = s.game().hero().cell();
    if (s.game().flying() || s.terrain().walkable(at.x, at.y, at.floor) ||
        !s.terrain().passable(at.x, at.y, at.floor, kFlying))
        return;
    const std::vector<CellPos> shore = s.game().nearest_ground(kShoreRings);
    if (shore.empty()) return;
    s.game().stop();
    s.game().move_hero(cell_center_units(shore.front().x), cell_center_units(shore.front().y));
}

}  // namespace

SaveHeader read_save_header(ByteView data) {
    SaveHeader h;
    try {
        parse_header(data, h);
        h.valid = true;
    } catch (const std::exception& e) {
        h.valid = false;
        h.error = e.what();
    }
    return h;
}

std::string verify_save(ByteView data) {
    try {
        SaveHeader h;
        const size_t head = parse_header(data, h);
        if (data.size < head + kTrailer) return "Spielstand ist abgeschnitten";
        const size_t body_end = data.size - kTrailer;
        SaveReader t(data.sub(body_end, kTrailer));
        if (t.u32() != kTagCrc || t.u32() != 4) return "Spielstand ist abgeschnitten (Prüfsumme fehlt)";
        if (t.u32() != re::crc32(data.data, body_end)) return "Prüfsumme des Spielstands stimmt nicht (beschädigt)";
    } catch (const std::exception& e) {
        return e.what();
    }
    return std::string();
}

ByteView find_save_section(ByteView data, uint32_t tag) {
    try {
        SaveHeader h;
        size_t pos = parse_header(data, h);
        if (data.size < pos + kTrailer) return ByteView();
        const size_t end = data.size - kTrailer;
        while (pos < end && end - pos >= 8) {
            SaveReader hdr(data.sub(pos, 8));
            const uint32_t t = hdr.u32();
            const uint32_t len = hdr.u32();
            if (len > end - pos - 8) return ByteView();
            if (t == tag) return data.sub(pos + 8, len);
            pos += 8 + size_t(len);
        }
    } catch (const std::exception&) {
        return ByteView();  // kaputter Stand: kein Abschnitt
    }
    return ByteView();
}

std::vector<uint8_t> save_session(const GameSession& s, const std::vector<SaveSection>& extra) {
    if (!s.loaded()) bad("Die Sitzung ist noch nicht geladen");
    SaveWriter out;
    write_header(out, s);
    {
        SaveWriter w;
        w.f64(s.time());
        append_section(out, kTagTime, w);
    }
    if (s.clock() != s.time()) {
        SaveWriter w;
        w.f64(s.clock());
        append_section(out, kTagClock, w);
    }
    {
        SaveWriter w;
        write_hero(w, s.game().hero(), s.game().building_states());
        append_section(out, kTagHero, w);
    }
    {
        SaveWriter w;
        write_walk(w, s.game().hero(), s.population().creatures());
        append_section(out, kTagWalk, w);
    }
    {
        SaveWriter w;
        write_functions(w, s.population().creatures());
        append_section(out, kTagFunctions, w);
    }
    {
        SaveWriter w;
        write_levels(w, s.population().creatures());
        append_section(out, kTagLevels, w);
    }
    {
        SaveWriter w;
        write_spells(w, s.population().creatures());
        append_section(out, kTagSpells, w);
    }
    {
        SaveWriter w;
        write_character(w, s.character());
        append_section(out, kTagChar, w);
    }
    {
        SaveWriter w;
        w.i32(s.character().skills_to_learn());
        append_section(out, kTagLearn, w);
    }
    if (s.character().hardcore()) append_section(out, kTagHardcore, SaveWriter());
    if (const double survived = s.combat().hero().survived; survived > 0) {
        SaveWriter w;
        w.f64(survived);
        append_section(out, kTagSurvival, w);
    }
    {
        SaveWriter w;
        w.u32(s.character().last_foe().type);
        w.i32(s.character().last_foe().defense);
        append_section(out, kTagFoe, w);
    }
    {
        SaveWriter w;
        write_combos(w, s.character().combos());
        append_section(out, kTagCombos, w);
    }
    if (const std::vector<uint32_t>& books = s.character().inventory().read_books(); !books.empty()) {
        SaveWriter w;
        w.count(books.size());
        for (const uint32_t type : books) w.u32(type);
        append_section(out, kTagBooks, w);
    }
    if (const HeroPotions& potions = s.character().potions(); potions.any()) {
        SaveWriter w;
        write_potions(w, potions);
        append_section(out, kTagPotions, w);
    }
    {
        SaveWriter w;
        write_bar(w, s.character().art_bar());
        append_section(out, kTagBar, w);
        SaveWriter night;
        write_row(night, s.character().art_bar().row(true));
        append_section(out, kTagNightBar, night);
        const uint16_t(&keys)[6] = s.character().art_bar().keys;
        if (std::any_of(std::begin(keys), std::end(keys), [](uint16_t id) { return id != 0; })) {
            SaveWriter bound;
            for (const uint16_t id : keys) bound.u16(id);
            append_section(out, kTagArtKeys, bound);
        }
    }
    {
        SaveWriter w;
        s.combat().arts().save(w);
        append_section(out, kTagArts, w);
    }
    {
        SaveWriter w;
        const Population& p = s.population();
        w.u32(p.next_id());
        w.count(p.creatures().size());
        for (const Creature& c : p.creatures()) write_creature(w, c);
        w.count(p.objects().size());
        for (const WorldObject& o : p.objects()) write_object(w, o);
        append_section(out, kTagPop, w);
        append_section(out, kTagSides, SaveWriter());
    }
    {
        SaveWriter w;
        const CombatSnapshot combat = s.combat().snapshot();
        write_combat(w, combat);
        append_section(out, kTagCombat, w);
        SaveWriter t;
        t.count(size_t(std::count_if(combat.fights.begin(), combat.fights.end(),
                                     [](const CreatureFight& f) { return f.target != 0; })));
        for (const CreatureFight& f : combat.fights)
            if (f.target) {
                t.u32(f.id);
                t.u32(f.target);
            }
        append_section(out, kTagTargets, t);
        append_risen(out, combat);
    }
    {
        SaveWriter w;
        write_script(w, s.interpreter().snapshot());
        append_section(out, kTagScript, w);
    }
    {
        SaveWriter w;
        write_host(w, s.host().snapshot());
        append_section(out, kTagHost, w);
    }
    {
        SaveWriter w;
        w.str(s.host().music().name);
        w.u32(s.host().music().id);
        append_section(out, kTagMusic, w);
    }
    {
        SaveWriter w;
        const CreatureBrain::Snapshot b = s.brain().snapshot();
        w.u32(b.seed);
        w.f64(b.tick_acc);
        w.f64(b.look_acc);
        append_section(out, kTagBrain, w);
    }
    {
        SaveWriter w;
        write_runner(w, s.sectors().snapshot());
        append_section(out, kTagRunner, w);
    }
    {
        SaveWriter w;
        KeptCreatures::write(w, s.kept().state());
        append_section(out, kTagKept, w);
    }
    {
        SaveWriter w;
        s.region_kills().write(w);
        append_section(out, kTagKills, w);
    }
    {
        SaveWriter w;
        const std::map<int, bool>& regions = s.sectors().regions();
        w.count(regions.size());
        for (const auto& [region, entered] : regions) {
            w.i32(region);
            w.boolean(entered);
        }
        append_section(out, kTagRegions, w);
    }
    {
        SaveWriter w;
        const std::vector<ScriptTimer>& timers = s.host().timers();
        w.count(timers.size());
        for (const ScriptTimer& t : timers) {
            w.i32(t.id);
            w.i32(t.minutes);
            w.i64(t.set_at);
            w.str(t.function);
        }
        append_section(out, kTagTimers, w);
    }
    {
        SaveWriter w;
        write_scene(w, s.host().scene());
        append_section(out, kTagScene, w);
    }
    {
        SaveWriter w;
        write_script_world(w, s.host().script_world(), s.interpreter().pools());
        append_section(out, kTagScriptWorld, w);
    }
    {
        SaveWriter w;
        s.explored().save(w);
        append_section(out, kTagMap, w);
    }
    for (const SaveSection& e : extra) {
        if (is_core_tag(e.tag) || e.tag == kTagCrc) bad("Kennung eines Zusatzabschnitts gehört dem Kern");
        out.u32(e.tag);
        out.u32(uint32_t(e.data.size()));
        out.append(e.data.data(), e.data.size());
    }
    const uint32_t crc = re::crc32(out.data().data(), out.size());
    out.u32(kTagCrc);
    out.u32(4);
    out.u32(crc);
    return out.take();
}

bool load_session_state(GameSession& s, ByteView data, std::string* error, std::vector<SaveSection>* extra) {
    try {
        if (!s.loaded()) bad("Die Sitzung ist noch nicht geladen");
        const std::string damaged = verify_save(data);
        if (!damaged.empty()) bad(damaged.c_str());
        SaveHeader h;
        const size_t head = parse_header(data, h);
        const size_t body_end = data.size - kTrailer;
        const SessionConfig& cfg = s.config();
        if (h.hero_class != cfg.hero.hero_class || h.world_class != cfg.hero.world_class ||
            h.underworld != cfg.hero.underworld || h.difficulty != cfg.hero.difficulty || h.seed != cfg.seed)
            bad("Der Spielstand gehört zu einer anderen Heldenwahl (Klasse, Feldzug, Schwierigkeit oder Startwert)");

        Staged st;
        std::map<uint32_t, bool> seen;
        std::vector<SaveSection> unknown;
        size_t pos = head;
        while (pos < body_end) {
            if (body_end - pos < 8) bad("Abschnittskopf abgeschnitten");
            SaveReader hdr(data.sub(pos, 8));
            const uint32_t tag = hdr.u32();
            const uint32_t len = hdr.u32();
            if (len > body_end - pos - 8) bad("Abschnittslänge über das Ende des Spielstands");
            const ByteView body = data.sub(pos + 8, len);
            if (tag == kTagCrc) bad("Prüfsumme mitten im Spielstand");
            if (is_core_tag(tag)) {
                parse_section(tag, body, s.character(), st, seen);
            } else {
                SaveSection e;
                e.tag = tag;
                e.data.assign(body.begin(), body.end());
                unknown.push_back(std::move(e));
            }
            pos += 8 + size_t(len);
        }
        for (uint32_t t :
             {kTagTime, kTagHero, kTagChar, kTagPop, kTagCombat, kTagScript, kTagHost, kTagBrain, kTagRunner})
            if (!seen[t]) bad("Pflichtabschnitt fehlt im Spielstand");
        // Passung zum Skriptbaum der Sitzung.
        if (st.script.quest_flags.size() != s.interpreter().quest_count() ||
            st.script.done.size() != s.interpreter().function_count())
            bad("Der Skriptzustand passt nicht zum Skriptbaum der Sitzung (andere Spieldaten?)");
        if (st.character.sheet.hero_class != int(cfg.hero.hero_class)) bad("Heldenklasse im Charakter passt nicht");

        // Älterer Stand ohne LERN: jede erreichte skilllearn-Stufe hat eine Wahl geöffnet, die Vorlagen beginnen mit
        // zwei Fertigkeiten.
        if (!seen[kTagLearn])
            st.character.skills_to_learn =
                std::max(0, rules::skills_opened(rules::Balance(s.data().balance), 1, st.character.sheet.level) -
                                (int(st.character.sheet.skills.size()) - 2));

        apply(s, st);
        if (extra) *extra = std::move(unknown);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

}  // namespace sacred::game
