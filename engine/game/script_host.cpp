#include "game/script_host.h"
#include "gamedata/gamedata.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>

#include "events/events.h"
#include "game/clock.h"
#include "game/combat.h"
#include "game/creature_spells.h"
#include "game/fill_packs.h"
#include "game/forge.h"
#include "game/horses.h"
#include "game/kept_creatures.h"
#include "game/sector_store.h"
#include "game/terrain.h"
#include "gamedata/sound_names.h"

namespace sacred::game {
namespace {

using script::CallContext;
using script::Operand;
using script::Record;
using script::ScriptPosition;

// Erledigt (nicht verloren) meldet die Quest dem Ereignisbus (Karte #3344).
void publish_quest(events::Bus* bus, int32_t quest, script::QuestEvent ev) {
    if (bus && ev == script::QuestEvent::Finished) bus->emit(events::QuestSolved{quest});
}

bool iequal(const std::string& a, const char* b) {
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return i == a.size() && b[i] == 0;
}

bool istarts(const std::string& a, const char* p) {
    size_t i = 0;
    for (; p[i]; ++i)
        if (i >= a.size() ||
            std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(p[i])))
            return false;
    return true;
}

// Gefolge-Tags von SetNPCState (Leser 0x48BB40) als dessen zweites Zustandswort, in der Reihenfolge der Operanden:
// 37 anwerben (0x100), 4B mitkämpfend (0x300), 71 mit Questmarke (0x900), 39 und 65 entlassen (0x400).
uint32_t follow_bits(const Record& r) {
    uint32_t b = 0;
    for (const Operand& o : r.operands) {
        if (o.tag == 0x37) b |= 0x100;
        if (o.tag == 0x4B) b |= 0x300;
        if (o.tag == 0x71) b |= 0x900;
        if (o.tag == 0x39) b = (b & ~0x300u) | 0x400;
        if (o.tag == 0x65) b = (b & ~0x200u) | 0x400;
    }
    return b;
}

// Die Art des Gefolges beim Anwerben: 0x200 im Zustandswort heißt mitkämpfend.
Follow follow_kind(uint32_t bits) {
    return (bits & 0x200) != 0 ? Follow::Fighter : Follow::Companion;
}

// Marken 23 Schmied, 24 Händler, 25 Kampfmeister von CreateNPC und SetNPCState (game/actors.h).
uint32_t service_bits(const Record& r) {
    return (r.find(0x23) ? kServiceSmith : 0) | (r.find(0x24) ? kServiceTrader : 0) |
           (r.find(0x25) ? kServiceMaster : 0) | (r.find(0x64) ? kServiceHorseTrader : 0);
}

std::vector<uint8_t> marker_tags(const Record& r) {
    std::vector<uint8_t> tags;
    for (const Operand& o : r.operands)
        if (o.kind == script::TagKind::Marker) tags.push_back(o.tag);
    return tags;
}

// Is the creature of a CreateNPC a foe of the heroes? Its reader takes 08 as hostile and 0E and the modes 2B, 2E, 30,
// 32 and 42 as peaceful, the last tag counts. Without any, the modes 46 and 4C are peaceful (0x483616), 85 is side 2
// (0x48344E), the rest keeps its class's side. Not followed: 8D (peaceful until its clip of rising ends), as the clip
// is not played.
bool npc_hostile(const Record* r, uint32_t flags, uint8_t creature_class) {
    int stated = -1;
    if (r)
        for (const uint8_t t : marker_tags(*r)) {
            if (t == 0x08) stated = 1;
            if (t == 0x0E || t == 0x2B || t == 0x2E || t == 0x30 || t == 0x32 || t == 0x42) stated = 0;
        }
    if (stated < 0 && (flags & 0xC000u)) stated = 0;
    if (stated >= 0) return stated == 1;
    return (flags & 0x2000000u) != 0 || side_hostile(creature_class);
}

int key_of(int sx, int sy) {
    return sy * 100 + sx;
}

}  // namespace

GameScriptHost::GameScriptHost(Population& pop, ActorTypes& types, CreatureBrain& brain, Terrain& terrain)
    : pop_(pop), types_(types), brain_(brain), terrain_(terrain) {}

void GameScriptHost::set_combat(Combat* combat) {
    combat_ = combat;
    // Nach dem Startskript liest der Start des Originals wea.bin über die Pools (0x470B20): jede der 256 Listen wird
    // der ganze Pool, eine leere leert ihn (docs/module-script.md "Waffenpools").
    if (combat_) {
        const std::vector<std::vector<uint32_t>>& lists = combat_->data().wea.lists;
        if (weapon_pools_.size() < lists.size()) weapon_pools_.resize(lists.size());
        for (size_t i = 0; i < lists.size(); ++i) weapon_pools_[i] = lists[i];
    }
    std::vector<FightOrder> waiting;
    waiting.swap(orders_);
    for (const FightOrder& o : waiting) order(o);
}

void GameScriptHost::order(const FightOrder& o) {
    if (!combat_) {
        orders_.push_back(o);
        return;
    }
    switch (o.kind) {
        case FightOrder::Kind::Health:
            combat_->script_health(o.creature, o.percent);
            break;
        case FightOrder::Kind::Attack:
            combat_->script_attack(o.creature, o.target);
            break;
        case FightOrder::Kind::BreakOff:
            combat_->script_break_off(o.creature);
            break;
        case FightOrder::Kind::Morph:
            combat_->script_morph(o.creature);
            break;
    }
}

void GameScriptHost::begin(Origin origin, int sx, int sy) {
    origin_ = origin;
    sx_ = sx;
    sy_ = sy;
}

int32_t GameScriptHost::random() {
    seed_ = seed_ * 214013u + 2531011u;  // wie rand() der C-Bibliothek
    return int32_t((seed_ >> 16) & 0x7FFF);
}

void GameScriptHost::create_npc(const script::NpcSpawn& s, const CallContext&) {
    if (!s.position.valid || s.creature_type <= 0) {
        ++stats_.npcs_unresolved;
        return;
    }
    Creature c;
    c.name = s.name;
    c.type = s.creature_type;
    c.equipment = s.equipment;
    c.group = s.group;
    c.origin = origin_;
    c.origin_sx = sx_;
    c.origin_sy = sy_;
    if (s.record) {
        c.flags = creature_mode_flags(marker_tags(*s.record), nullptr);
        c.services = service_bits(*s.record);
        if (const Operand* o = s.record->find(0x67)) c.spell = scripted_spell(o->s);
        c.dialog = s.record->find(0x09) != nullptr;
        if (const Operand* d = s.record->find(0x09)) c.dialog_name = d->s;
    }
    c.hostile = npc_hostile(s.record, c.flags, types_.get(c.type).creature_class);
    if (s.record) {
        // CreateNPC (0x484774): 4B wirbt wie SetNPCState an, 37 und 71 setzen nur die 4 dazu (Ereignis 0x10B).
        const uint32_t b = follow_bits(*s.record);
        if (b & 0x200)
            hire(c, Follow::Fighter);
        else if (b & 0x100)
            c.flags |= kFollowCompanion;
    }
    c.death_function = s.death_function;
    c.sight_function = s.sight_function;
    c.sight_pending = !s.sight_function.empty();
    c.flags_set = c.flags != 0 || (origin_ != Origin::Enter && origin_ != Origin::Fill);
    // Lage: Mitte der Zelle (docs/02 §7.3, (Zelle + 0,5) * 53,66563); ein Weltpunkt (20) ohne Zelle wird zur Zelle
    // darunter. Der Radius einer DefPos-Stelle (das Original würfelt bis zu zehn freie Zellen darum, 0x474528)
    // bleibt hier unberücksichtigt (vermutet unkritisch, eigene Festlegung).
    if (s.position.world_point) {
        c.x = std::fabs(double(s.position.x));
        c.y = std::fabs(double(s.position.y));
    } else {
        c.x = cell_center_units(s.position.x);
        c.y = cell_center_units(s.position.y);
    }
    c.floor = (std::max)(0, s.position.layer);
    c.home_x = c.x;
    c.home_y = c.y;
    c.home_floor = c.floor;
    const int heading = s.heading >= 0 ? s.heading : random() % 361;
    heading_to_grid(double(heading), c.dir_x, c.dir_y);
    c.clip_phase = double(random() % 1000) / 100.0;
    // Bei geladenem Sektor gleich, damit ein folgender Befehl (NPC_Goto) das Stockwerk schon sieht; sonst holt es
    // die KI nach, wenn der Sektor da ist.
    if (s.record) note_keep_type(*s.record, pop_.next_id());
    Creature& added = pop_.add_creature(std::move(c));
    if (horses_ && s.record) horses_->note_state(added, *s.record);  // Pferdeklasse, Stufe und Händler (game/horses.h)
    brain_.settle(added);
    ++stats_.npcs;
}

void GameScriptHost::create_object(const script::ObjectSpawn& s, const CallContext& ctx) {
    if (s.to_hero) {
        // Kein Objekt, also braucht es keinen Ort (0x4866D0).
        if (s.object_type <= 0) {
            ++stats_.objects_unresolved;
            return;
        }
        GivenItem g;
        g.type = s.object_type;
        g.name = s.name;
        g.function = s.contents;
        g.creature = ctx.creature;
        given_.push_back(g);
        ++stats_.objects_to_hero;
        return;
    }
    WorldObject o;
    o.name = s.name;
    o.type = s.object_type;
    o.origin = origin_;
    o.origin_sx = sx_;
    o.origin_sy = sy_;
    o.trigger = s.trigger;
    o.contents = s.contents;
    if (s.world.valid) {
        // 20: Weltpunkt in Welteinheiten (docs/02 §7.3: "which the handler keeps negated"; Betrag genommen).
        o.has_point = true;
        o.px = std::fabs(double(s.world.x));
        o.py = std::fabs(double(s.world.y));
    }
    if (s.position.valid && !s.position.world_point) {
        o.cx = s.position.x;
        o.cy = s.position.y;
        o.floor = (std::max)(0, s.position.layer);
    } else if (o.has_point) {
        o.cx = unit_to_cell(o.px);
        o.cy = unit_to_cell(o.py);
        o.floor = (std::max)(0, s.world.layer);
    } else {
        ++stats_.objects_unresolved;  // ohne Zelle und Weltpunkt macht das Original nichts (0x487695)
        return;
    }
    if (o.type <= 0) {
        ++stats_.objects_unresolved;
        return;
    }
    o.x = cell_center_units(o.cx);
    o.y = cell_center_units(o.cy);
    // Richtung nur über 0, sonst der Winkel des Typs (Items.pak +0x57, docs/02 §7.3, 0x485C10).
    o.heading = s.heading > 0 ? double(s.heading) : double(types_.get(o.type).angle);
    if (queue_object(s, o)) return;
    place_object(std::move(o), s.contents, s.quest_item);
}

// In the anim mode a second name is the creature whose queue makes the object (0x486CB2): quest 72's five elements.
// No shipped record of that kind has a trigger (29) or contents (41), so a step carries neither.
bool GameScriptHost::queue_object(const script::ObjectSpawn& s, const WorldObject& o) {
    if (!scene_.anim || s.queue_of.empty() || !s.trigger.empty() || !s.contents.empty() || s.quest_item) return false;
    Creature* maker = pop_.find_creature(s.queue_of);
    if (!maker) return false;
    SceneStep step;
    step.kind = SceneStep::Kind::Object;
    step.value = o.type;
    step.other = o.has_point ? 1 : 0;
    step.x = o.has_point ? o.px : o.x;
    step.y = o.has_point ? o.py : o.y;
    step.floor = o.floor;
    step.from_x = o.heading;
    step.text = o.name;
    enqueue(*maker, step);
    return true;
}

void GameScriptHost::place_object(WorldObject o, const std::string& contents, bool quest_item) {
    const std::string name = o.name;
    if (is_forge_element(o.type) && clock_) o.pose_time = *clock_;  // it fades in from here (game/forge.h)
    const uint32_t id = pop_.add_object(std::move(o)).id;
    ++stats_.objects;
    if (hooks_) hooks_->hook_object_placed(id, name, contents, quest_item);
}

void GameScriptHost::remove_object(const std::string& name, const CallContext&) {
    stats_.removed += uint64_t(pop_.remove_named(name));
    if (hooks_) hooks_->hook_remove_object(name);
}

void GameScriptHost::teleport(const std::string& who, const ScriptPosition& to, const CallContext&) {
    if (!to.valid) return;
    ++stats_.teleports;
    const double ux = to.world_point ? std::fabs(double(to.x)) : cell_center_units(to.x);
    const double uy = to.world_point ? std::fabs(double(to.y)) : cell_center_units(to.y);
    // Ohne Namen der Held des Spielers (OpenSacred docs/re/netscript.md "Base triggers": "hero, or none, the
    // local player's hero"; so die Höhleneingänge, z. B. OMO-1tprein2HQ_HE_3_3_1 der Elfen).
    if (who.empty() || iequal(who, "hero")) {
        hero_teleport_ = true;
        hero_target_ = CellPos{unit_to_cell(ux), unit_to_cell(uy), (std::max)(0, to.layer)};
        ++stats_.handled_ops[46];
        return;
    }
    if (Creature* c = pop_.find_creature(who)) {
        put_creature(*c, ux, uy, (std::max)(0, to.layer));
        ++stats_.handled_ops[46];
    }
}

void GameScriptHost::put_creature(Creature& c, double ux, double uy, int floor) {
    if (scene_.anim) {  // waits in the creature's queue (kind 9)
        SceneStep s;
        s.kind = SceneStep::Kind::Teleport;
        s.x = ux;
        s.y = uy;
        s.floor = floor;
        enqueue(c, s);
        return;
    }
    brain_.place(c, ux, uy, floor);
    c.goto_pending = false;
}

void GameScriptHost::npc_goto(const std::string& who, const ScriptPosition& to, const CallContext&) {
    if (!to.valid) return;
    Creature* c = pop_.find_creature(who);
    if (!c) return;
    ++stats_.gotos;
    if (scene_.anim) {  // wartet in der Schlange (Art 1)
        SceneStep s;
        s.x = to.world_point ? std::fabs(double(to.x)) : cell_center_units(to.x);
        s.y = to.world_point ? std::fabs(double(to.y)) : cell_center_units(to.y);
        s.floor = to.layer > 0 ? to.layer : -1;  // -1: die beim Losgehen
        enqueue(*c, s);
        return;
    }
    // Erst im nächsten Takt mit geladenen Sektoren (Startskript läuft vor dem Laden der Welt).
    c->scripted_clip = 0;  // ein Laufbefehl bricht die Skriptbewegung ab
    c->goto_pending = true;
    c->goto_x = to.world_point ? std::fabs(double(to.x)) : cell_center_units(to.x);
    c->goto_y = to.world_point ? std::fabs(double(to.y)) : cell_center_units(to.y);
    // Ebene 0 meint die der Kreatur, wenn der Datensatz läuft (0x49E210).
    c->goto_floor = to.layer > 0 ? to.layer : c->floor;
}

void GameScriptHost::group_goto(int32_t group, const ScriptPosition& to, bool jump, const CallContext&) {
    // 0x49FC50: jedes Mitglied bekommt den Laufbefehl (Ereignis 4, KI-Zustand 2, auch aus einem Kampf, 0x52F13D). Das
    // erste geht zum Ort selbst, die Mitglieder 1 bis 4 um (20, 20) Einheiten daneben, 5 bis 12 um (40, 40), die
    // übrigen um (60, 60), je um rand() % 360 Grad gedreht (mit Pi = 3,1415). Mit 7B stehen sie sofort in einem Raster
    // aus drei Spalten um die Zelle. Eine Zelle (04) gilt auf dem Stockwerk der Kreatur, ein Weltpunkt (20) auf seinem.
    if (!to.valid || group <= 0) return;
    const double ux = to.world_point ? std::fabs(double(to.x)) : cell_center_units(to.x);
    const double uy = to.world_point ? std::fabs(double(to.y)) : cell_center_units(to.y);
    int next = 0;
    for (Creature& c : pop_.creatures()) {
        if (c.gone || c.group != group) continue;
        const int k = next++;
        if (c.dead) continue;
        FightOrder stop;
        stop.kind = FightOrder::Kind::BreakOff;
        stop.creature = c.id;
        order(stop);
        c.way.clear();
        c.way_floor.clear();
        c.next = 0;
        c.stride = Stride::Stand;
        c.scripted = false;
        const int floor = to.world_point ? (std::max)(0, to.layer) : c.floor;
        ++stats_.gotos;
        if (jump) {
            brain_.place(c, cell_center_units(unit_to_cell(ux) + k % 3 - 1),
                         cell_center_units(unit_to_cell(uy) + k / 3 - 1), floor);
            c.goto_pending = false;
            continue;
        }
        double x = ux, y = uy;
        if (k > 0) {
            const double r = k < 5 ? 20.0 : k < 13 ? 40.0 : 60.0;
            const double a = double(random() % 360) * 3.1415 / 180.0;
            x = std::trunc(ux + (std::cos(a) - std::sin(a)) * r);
            y = std::trunc(uy + (std::sin(a) + std::cos(a)) * r);
        }
        c.goto_pending = true;
        c.goto_x = x;
        c.goto_y = y;
        c.goto_floor = floor;
    }
}

void GameScriptHost::give_experience(int32_t amount, const CallContext&) {
    experience_ += amount;
    // 0x48D480: addExperience ohne Faktor der Schwierigkeit. Ohne Namen gilt die Kreatur der Funktion; hier immer der
    // Held (Annahme: Abgabefunktionen laufen für den, der spricht).
    if (combat_ && amount > 0) combat_->add_experience(uint32_t(amount));
}
void GameScriptHost::give_gold(int32_t amount, const CallContext&) {
    gold_ += amount;
}

void GameScriptHost::play_sound(const std::string& name, const CallContext& ctx) {
    ++stats_.sounds;
    sounds_.push_back(name);
    if (script_sound_id(name)) ++stats_.handled_ops[104];  // ein unbekannter Name bleibt stumm
    if (hooks_) hooks_->hook_play_sound(name, ctx);
}

void GameScriptHost::set_start_position(int32_t x, int32_t y, int32_t layer) {
    start_found_ = true;
    start_ = CellPos{x, y, (std::max)(0, layer)};
}

void GameScriptHost::quest_log(int32_t quest, int32_t kind, const std::string& text_key) {
    log_[quest].emplace_back(kind, text_key);
    if (hooks_) {
        hooks_->hook_quest_log(quest, kind, text_key);
        ++stats_.handled_ops[53];
    }
}

void GameScriptHost::quest_event(int32_t quest, script::QuestEvent ev) {
    quest_states_[quest] = ev;
    if (hooks_) hooks_->hook_quest_event(quest, ev);
    publish_quest(events_, quest, ev);
}

void GameScriptHost::dialog_text(const std::string& key, const CallContext& ctx) {
    dialog_text_append(key, false, ctx);
}

void GameScriptHost::dialog_text_append(const std::string& key, bool append, const CallContext& ctx) {
    ++stats_.dialogs;
    if (hooks_) {
        hooks_->hook_dialog_text(key, append, ctx);
        ++stats_.handled_ops[26];
    }
}

void GameScriptHost::dialog_button(const std::string& label, const std::string& function, const CallContext& ctx) {
    if (hooks_) {
        hooks_->hook_dialog_button(label, function, ctx);
        ++stats_.handled_ops[60];
    }
}

void GameScriptHost::open_dialog(const std::string& name, const CallContext& ctx) {
    if (hooks_) {
        hooks_->hook_open_dialog(name, ctx);
        ++stats_.handled_ops[95];
    }
}

void GameScriptHost::remove_dialog(const CallContext& ctx) {
    // DelDlg (44, 0x477CA7 laut OpenSacred docs/re/netscript.md "The dialogue's run"): die Kreatur des laufenden
    // Dialogs verliert ihren Dialog.
    for (Creature& c : pop_.creatures())
        if (ctx.creature && c.id == ctx.creature) {
            c.dialog = false;
            c.dialog_name.clear();
        }
    if (hooks_) {
        hooks_->hook_remove_dialog(ctx);
        ++stats_.handled_ops[44];
    }
}

int32_t GameScriptHost::free_group_number() {
    for (;;) {
        const int32_t n = 5000 + random() % 5001;
        if (group_is_dead(n)) return n;
    }
}

bool GameScriptHost::group_is_dead(int32_t group) {
    for (const Creature& c : pop_.creatures())
        if (!c.gone && !c.dead && c.group == group) return false;  // Leben 0 heißt tot (0x549080)
    return true;
}

bool GameScriptHost::block_selected(int selector, const CallContext&) {
    // Questbits der Kreaturen gibt es noch nicht; Block 1 gilt als Anfangszustand jedes Dialogs (vermutet).
    return selector == 1;
}

bool GameScriptHost::test_condition(const Operand& op, const CallContext& ctx) {
    if (hooks_) {
        const int v = hooks_->hook_condition(op, ctx);
        if (v >= 0) return v == 1;
    }
    if (op.tag == 0x9B || op.tag == 0x9C) {
        // Questbit des Helden in der aktuellen Schwierigkeit gesetzt (9B) oder nicht gesetzt (9C), 0x4987B0, 0x424D50.
        return hero_qbit(op.v[0]) == (op.tag == 0x9B);
    }
    // Spielstufe: 96 Bronze, 97 Silber, 98 Gold, 99 Platin, 9A Niob (0x498B2B bis 0x498B87 vergleichen 0x182EE44).
    if (op.tag >= 0x96 && op.tag <= 0x9A) return difficulty_ == op.tag - 0x96;
    if (op.tag == 0x40) {
        // Die genannte Kreatur ist im Gefolge des Helden (0x4989B8); Reittiere gibt es noch nicht.
        const Creature* c = pop_.find_creature(op.s);
        return c && c->follows();
    }
    // 95 ist in der Exe immer falsch (0x49981A: beide Zweige enden mit al=0). Unbekannte Tags ebenso.
    return false;
}

bool GameScriptHost::creature_position(const std::string& cpos, ScriptPosition& out) {
    const std::string who = cpos.size() > 5 ? cpos.substr(5) : std::string();
    if (iequal(who, "hero")) {
        if (!hero_) return false;
        out.x = hero_->cell_x();
        out.y = hero_->cell_y();
        out.layer = hero_->floor;
        return true;
    }
    if (const Creature* c = pop_.find_creature(who)) {
        out.x = c->cell_x();
        out.y = c->cell_y();
        out.layer = c->floor;
        return true;
    }
    return false;
}

void GameScriptHost::typed_done(uint16_t op) {
    // 26, 44, 53, 60 und 95 zählen ihre Methoden selbst (nur mit Empfänger), 104 nur mit bekanntem Tonnamen.
    if (op != 26 && op != 44 && op != 53 && op != 60 && op != 95 && op != 104) ++stats_.handled_ops[op];
}

void GameScriptHost::world_record(const Record& r, const CallContext& ctx) {
    ++stats_.world_ops[r.op];
    bool handled = true;
    switch (r.op) {
        case 100: {  // SpawnValues: 0B Dichte, 0B niedrigste, 0B höchste Stufe
            if (sx_ < 0) {
                handled = false;
                break;
            }
            SpawnValues v;
            int k = 0;
            for (const Operand& o : r.operands)
                if (o.tag == 0x0B) {
                    if (k == 0)
                        v.density = o.v[0];
                    else if (k == 1)
                        v.lowest = o.v[0];
                    else if (k == 2)
                        v.highest = o.v[0];
                    ++k;
                }
            v.set = true;
            spawn_values_[key_of(sx_, sy_)] = v;
            break;
        }
        case 51:
            fill_replaced(r);
            break;
        case 115:
            make_group(r);
            break;
        case 3:
            set_npc_state(r);
            break;
        case 73:
            set_group_state(r);
            break;
        case 52:
            set_hp(r, ctx);
            break;
        case 92:
            handled = attack(r);
            break;
        case 56:
            set_timer(r);
            break;
        case 57:
            delete_timer(r);
            break;
        case 7: {  // EquipNPC: 01 Kreatur, 02 Gegenstand
            const Operand* n = r.find(0x01);
            const Operand* it = r.find(0x02);
            Creature* c = n ? pop_.find_creature(n->s) : nullptr;
            if (c && it)
                c->equipment.push_back(it->v[0]);
            else
                handled = false;
            break;
        }
        case 127:    // PlayMusic: 01 Name, 0B
        case 128: {  // PlayJingle: 01 Name
            MusicRequest m;
            m.jingle = r.op == 128;
            if (const Operand* n = r.find(0x01)) {
                m.name = n->s;
                if (istarts(m.name, "SOUND_FX_")) m.name = m.name.substr(9);
            }
            if (const Operand* n = r.find(0x0B)) m.id = uint32_t(n->v[0]);
            music_.push_back(m);
            if (!m.jingle && (!m.name.empty() || m.id)) playing_ = m;
            break;
        }
        case 129: {  // SetScriptSoundControle: 0B, die letzte Zahl zählt (unteres Wort), ohne Zahl 0 (0x6791C0)
            MusicRequest m;
            const Operand* n = r.find_last(0x0B);
            m.control = n && (n->v[0] & 0xFFFF) ? 1 : 0;
            music_.push_back(m);
            break;
        }
        case 132: {  // InfoPlayer: 0B Art. Filme laut OpenSacred (docs/module-video.md): 23 Intro, 24/25 Underworld,
                     // 100 bis 103 Akte 1 bis 4.
            const Operand* m = r.find(0x0B);
            const int mode = m ? m->v[0] : -1;
            if (mode == 23)
                movies_.push_back(1);
            else if (mode == 24)
                movies_.push_back(12);
            else if (mode == 25)
                movies_.push_back(11);
            else if (mode >= 100 && mode <= 103)
                movies_.push_back(3 + mode - 100);
            else if (mode == 6)  // 0x4AE350 calls 0x756250, the leave routine (GAMEEND_WIRKLICH81)
                leave_game_ = campaign_over_ = true;
            else
                handled = false;
            break;
        }
        case 120:
            movies_.push_back(2);
            break;  // GameEnd: Abspannfilm
        default:
            handled = ops_pools(r, ctx) || ops_actors(r, ctx) || ops_items(r, ctx) || ops_quests(r, ctx);
            break;
    }
    // Erweiterung Paket interact: alles, was der Host selbst nicht umsetzt, darf der Empfänger nehmen
    // (Auslöser, Behälter, Dialogtabellen, Meldungen); InfoPlayer mit Textmodus geht zusätzlich hin.
    if (hooks_ && (!handled || r.op == 132) && hooks_->hook_world_record(r, ctx)) handled = true;
    if (handled) ++stats_.handled_ops[r.op];
}

void GameScriptHost::set_npc_state(const Record& r) {
    const Operand* n = r.find(0x01);
    if (n && iequal(n->s, "hero")) {
        // 4D (0x46174E): der Heimatpunkt, an dem der Held nach dem Tod aufsteht (docs/module-combat.md).
        const Operand* h = r.find_last(0x4D);
        if (h && !h->named && h->count >= 2 && hero_home_)
            *hero_home_ = CellPos{h->v[0], h->v[1], (std::max)(0, h->v[2])};
        return;
    }
    if (Creature* c = n ? pop_.find_creature(n->s) : nullptr) {
        apply_state(*c, r, true);
        if (const Operand* o = r.find(0x67)) c->spell = scripted_spell(o->s);
    }
}

void GameScriptHost::set_group_state(const Record& r) {
    // 0x49E760: Marken, Seite (08/0E), Dialog (09) und Funktionen (05, 60) wie SetNPCState, für jedes Mitglied; die
    // Tags des Gefolges kennt der Datensatz nicht.
    const Operand* g = r.find(0x11);
    if (!g || g->v[0] <= 0) return;
    // 51 destroys the living members, the dead are skipped (0x49F0BD); no other tag of the record counts (0x49ED3A).
    if (r.find(0x51)) {
        stats_.removed += uint64_t(pop_.remove_living_group(g->v[0]));
        return;
    }
    for (Creature& c : pop_.creatures())
        if (!c.gone && !c.dead && c.group == g->v[0]) apply_state(c, r, false);
}

void GameScriptHost::set_hp(const Record& r, const CallContext& ctx) {
    // 0x48E280: das letzte 01 ("hero" der Held, ohne Namen die Kreatur der Funktion), das letzte 0B, 0 bis 100.
    const Operand* n = r.find_last(0x01);
    const Operand* v = r.find_last(0x0B);
    if (v && v->named) return;  // Variablenform kommt bei SetHP nicht vor
    FightOrder o;
    o.percent = v ? v->v[0] : 0;
    if (!n || n->s.empty())
        o.creature = ctx.creature;
    else if (const Creature* c = pop_.find_creature(n->s))
        o.creature = c->id;
    else if (!iequal(n->s, "hero"))
        return;
    if (o.creature == 0 && (!n || !iequal(n->s, "hero"))) return;
    order(o);
}

bool GameScriptHost::attack(const Record& r) {
    // 0x4A2B40: das erste 01 oder 11 greift an, das nächste (zuletzt genannte) ist das Ziel; "HERO" ist der Held.
    // With 67 the record orders an art or a spell; only the teleport to a place is implemented.
    if (const Operand* art = r.find_last(0x67)) return iequal(art->s, "ECS_TELEPORT") && cast_teleport(r);
    const Operand* who = nullptr;
    const Operand* whom = nullptr;
    for (const Operand& o : r.operands)
        if (o.tag == 0x01 || o.tag == 0x11) (who ? whom : who) = &o;
    if (!who || !whom) return true;
    const auto party = [this](const Operand& o) {
        std::vector<uint32_t> ids;
        if (o.tag == 0x01) {
            const Creature* c = pop_.find_creature(o.s);
            if (c && !c->dead) ids.push_back(c->id);
        } else if (o.v[0] > 0) {
            for (const Creature& c : pop_.creatures())
                if (!c.gone && !c.dead && c.group == o.v[0]) ids.push_back(c.id);
        }
        return ids;
    };
    const bool hero = whom->tag == 0x01 && iequal(whom->s, "hero");
    const std::vector<uint32_t> targets = hero ? std::vector<uint32_t>{0} : party(*whom);
    if (targets.empty()) return true;
    for (uint32_t id : party(*who)) {
        FightOrder o;
        o.kind = FightOrder::Kind::Attack;
        o.creature = id;
        o.target = targets.size() == 1 ? targets[0] : targets[size_t(random()) % targets.size()];
        order(o);
    }
    return true;
}

bool GameScriptHost::cast_teleport(const Record& r) {
    // Attack with 67 ECS_TELEPORT (art 1) and a cell (04). The handler turns the cell into units with its sign,
    // (cell + 0.5) * 53.6656 (0x4A3DBB). A creature at rest is put there at once, by the absolute values (0x4A3E19 to
    // 0x4A3E75); an active one casts the spell, whose executor also takes the absolute values when both are negative
    // and then lands exactly (0x522742 to 0x52277F). So the cell -1556 is the cell 1555, not 1556.
    // Own simplification: the spell towards a positive cell is cut off by its range (0x4D26B0), here it lands exactly.
    const Operand* who = r.find(0x01);
    const Operand* to = r.find_last(0x04);
    if (!who || !to || to->named || to->count < 2) return false;
    Creature* c = pop_.find_creature(who->s);
    if (!c || c->dead) return true;
    put_creature(*c, std::fabs(cell_center_units(to->v[0])), std::fabs(cell_center_units(to->v[1])),
                 to->count > 2 ? std::abs(to->v[2]) : 0);
    return true;
}

// 09 gives the dialogue of that name, 0A takes it away; both write one value, so the last one counts (0x461DEB). 0A
// looks for the entry of the dialogue table with that id (0x48C146), but all of them carry the id -1, so every number
// ends as "none". SetNPCState without either keeps the dialogue (-2, 0x461DF6); SetGroupState starts with the same -2
// (0x49E7FC) but never asks for it, so it takes the dialogue then too (0x49F5B9).
void GameScriptHost::set_dialog(Creature& c, const Record& r, bool one) {
    const Operand* last = nullptr;
    for (const Operand& o : r.operands)
        if (o.tag == 0x09 || o.tag == 0x0A) last = &o;
    if (!last && one) return;
    c.dialog = last && last->tag == 0x09;
    c.dialog_name = c.dialog ? last->s : std::string();
}

namespace {
// Marken, die das Verhalten (Flagwort) neu setzen.
bool is_mode_tag(uint8_t t) {
    return (t >= 0x12 && t <= 0x14) || t == 0x2B || (t >= 0x2E && t <= 0x32) || (t >= 0x42 && t <= 0x46) || t == 0x4C;
}
}  // namespace

void GameScriptHost::apply_state(Creature& creature, const Record& r, bool one) {
    Creature* c = &creature;
    if (horses_) horses_->note_state(creature, r);
    set_dialog(creature, r, one);
    // 80 lässt eine Leiche los (0x462180): das Flag 0x2000 und der Dialog gehen.
    const std::vector<uint8_t> tags = marker_tags(r);
    if (one && std::find(tags.begin(), tags.end(), uint8_t(0x80)) != tags.end()) {
        c->flags &= ~0x2000u;
        c->dialog = false;
        c->dialog_name.clear();
    }
    int hostile = -1;
    const uint32_t f = creature_mode_flags(tags, &hostile);
    if (std::any_of(tags.begin(), tags.end(), is_mode_tag)) {
        c->flags = f | (c->flags & kFollowMask);  // das Gefolge bleibt (0x461695)
        c->flags_set = true;
    }
    // Sides alone decide who is a foe (0x461776: 85 is side 2, then 08/0E); 12 (bit 0) only wakes.
    if (f & 0x2000000u) c->hostile = true;
    if (hostile >= 0) c->hostile = hostile == 1;
    // SetNPCState 11: the creature joins the group (0x4629D7), so that GroupIsDead waits for it. SetGroupState names
    // with 11 the group it works on.
    const Operand* group = one ? r.find_last(0x11) : nullptr;
    if (group && group->v[0] > 0) c->group = group->v[0];
    c->services |= service_bits(r);
    // 05 nimmt erst die Funktionen für Tod und Sicht heraus (0x461FBC), außer denen mit "wegw" am Anfang
    // (0x464330), und trägt dann die neue ein; 60 kommt dazu und setzt Bit 0x400000 (0x46204B). Von mehreren
    // Einträgen läuft immer der erste (0x4A71F0).
    if (const Operand* d = r.find_last(0x05)) {
        if (!survives_death(c->death_function)) c->death_function = d->s;
        if (!survives_death(c->sight_function)) {
            c->sight_function.clear();
            c->sight_pending = false;
        }
    }
    if (const Operand* v = r.find_last(0x60)) {
        if (c->sight_function.empty()) c->sight_function = v->s;
        c->sight_pending = true;
    }
    // Zuletzt Anwerben oder Entlassen (0x462A1F); die Nummer 0 der Tags meint den Helden des Spielers.
    const uint32_t b = one ? follow_bits(r) : 0;
    if (b & 0x100)
        hire(*c, follow_kind(b));
    else if (b & 0x400)
        dismiss(*c);
}

void GameScriptHost::set_timer(const Record& r) {
    // 0x4982D0: von 01, 0B und 38 gilt jeweils das letzte; ohne Namen, mit Kennung unter 0 oder Zeit bis 0 (ein
    // Datensatz ohne 38) entsteht nichts. Ein Zeitgeber gleicher Kennung wird an seiner Stelle ersetzt (0x417710).
    const Operand* name = r.find_last(0x01);
    const Operand* id = r.find_last(0x0B);
    const Operand* time = r.find_last(0x38);
    if (!name || name->s.empty() || !id || id->v[0] < 0 || !time || time->v[0] <= 0) return;
    ScriptTimer t;
    t.id = id->v[0];
    t.minutes = time->v[0];
    t.set_at = clock_ ? game_minutes(*clock_) : 0;
    t.function = name->s;
    for (ScriptTimer& old : timers_)
        if (old.id == t.id) {
            old = std::move(t);
            return;
        }
    timers_.push_back(std::move(t));
}

void GameScriptHost::delete_timer(const Record& r) {
    // DelTimer (57, 0x4985E0, 0x4177E0): der erste mit der Kennung, der letzte rückt an seine Stelle.
    const Operand* id = r.find_last(0x0B);
    if (!id) return;
    for (ScriptTimer& t : timers_)
        if (t.id == id->v[0]) {
            t = timers_.back();
            timers_.pop_back();
            return;
        }
}

bool GameScriptHost::due_timer(int64_t now, ScriptTimer& out) const {
    for (const ScriptTimer& t : timers_)
        if (now - t.set_at >= t.minutes) {
            out = t;
            return true;
        }
    return false;
}

void GameScriptHost::remove_timers(int32_t id) {
    timers_.erase(std::remove_if(timers_.begin(), timers_.end(), [id](const ScriptTimer& t) { return t.id == id; }),
                  timers_.end());
}

// Die erste Regel des laufenden Enter, die den Typ nennt, gilt, auch wenn sie nichts gibt; ohne Regel der allgemeine
// Macher (0x47F8E0). level: die Stufe des Laufs, höchstens 300.
std::vector<int32_t> GameScriptHost::fill_items(int32_t type, int level) {
    if (!combat_) return {};
    const GameData& data = combat_->data();
    level = (std::min)((std::max)(level, 1), 300);
    ItemMaker maker;
    maker.rand = [this] { return random(); };
    maker.motion = [this, type](int slot) { return combat_->model_has_motion(type, slot); };
    maker.pick = [this, level](int category, int kind) {
        return combat_->pick_fill_item(category, kind, level, seed_);
    };
    maker.weapon_kind = [&data](uint32_t item) {
        const WeaponRecord* w = data.weapons.find(item);
        return w ? int(w->weapon_kind) : -1;
    };
    maker.worn = [&data, type](uint32_t item) { return armour_switch(data, type, item); };
    for (const GroupRule& g : rules_) {
        if (std::find(g.types.begin(), g.types.end(), type) == g.types.end()) continue;
        return rule_items(type, g.pool, g.chance, weapon_pools_, maker);
    }
    return general_items(type, level < combat_->hero_level(), maker);
}

void GameScriptHost::make_group(const Record& r) {
    GroupRule g;
    for (const Operand& o : r.operands) {
        switch (o.tag) {
            case 0x02:
                g.types.push_back(o.v[0]);
                break;
            case 0x87:
            case 0x88:
            case 0x89:
                g.pool[o.tag - 0x87] = o.v[0];
                g.chance[o.tag - 0x87] = o.v[1];
                break;
            case 0x1D:
            case 0x1E:
            case 0x16:
                g.name = o.s.empty() ? std::to_string(o.v[0]) : o.s;
                break;
            case 0x67:
                g.spells.push_back(o.s);
                break;
            default:
                break;
        }
    }
    rules_.push_back(std::move(g));
}

bool GameScriptHost::fill_cell(int sx, int sy, int& cx, int& cy) {
    // docs/re/spawning.md "FillSector" Schritt 6: bis zu 50 Versuche, eine begehbare Zelle mit drei weiteren in
    // Folge entlang +x, -x, +y oder -y. Hier nur innerhalb des Sektors (kein Laden der Nachbarn).
    static const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (int tries = 0; tries < 50; ++tries) {
        const int lx = random() % 64, ly = random() % 64;
        const int x = sx * 64 + lx, y = sy * 64 + ly;
        if (!terrain_.walkable(x, y, 0)) continue;
        for (const auto& d : dirs) {
            const int ex = lx + 3 * d[0], ey = ly + 3 * d[1];
            if (ex < 0 || ey < 0 || ex > 63 || ey > 63) continue;
            bool ok = true;
            for (int k = 1; k <= 3 && ok; ++k) ok = terrain_.walkable(x + k * d[0], y + k * d[1], 0);
            if (ok) {
                cx = x;
                cy = y;
                return true;
            }
        }
    }
    return false;
}

bool GameScriptHost::may_fill(int sx, int sy) {
    return !kept_ || kept_->begin_fill({key_of(sx, sy), terrain_.store().area(sx, sy)});
}

void GameScriptHost::fill_sector(const Record& r) {
    // docs/re/spawning.md "FillSector" (0x47C610), vereinfacht: Dichte, Faktor, Zahl, Typ nach Gewicht, Zelle,
    // Rudel, Varianten der Hasen und Krähen, Seite, Richtung, Waffen und Rüstung (fill_items).
    struct Line {
        int32_t type, weight;
        int hostile;
    };
    std::vector<Line> lines;
    int a = 0, b = 0, area = 4096;
    int sx = sx_, sy = sy_;
    int side = -1;
    for (const Operand& o : r.operands) {
        switch (o.tag) {
            case 0x35:
                a = o.v[0];
                b = o.v[1];
                area = o.v[2] > 0 ? o.v[2] : 4096;
                break;
            case 0x34:
                sx = o.v[0];
                sy = o.v[1];
                break;
            case 0x19:
                lines.push_back(Line{o.v[0], o.v[1], o.v[2]});
                break;
            case 0x08:
                side = 1;
                break;
            case 0x0E:
                side = 0;
                break;
            default:
                break;
        }
    }
    if (lines.empty() || sx < 0 || sy < 0 || !may_fill(sx, sy)) return;
    ++stats_.fills;
    const SpawnValues& sv = spawn_values_[key_of(sx, sy)];
    // 1. Dichte nach der Stufe des Helden (fill_density); ohne SpawnValues 50 % und der untere Wert.
    const int hero = combat_ ? combat_->hero_level() : 1;
    double density = fill_density(a, b, sv.set ? sv.density : 50, hero, sv.set ? sv.lowest : hero,
                                  sv.set ? sv.highest : hero, [this] { return random(); });
    // Eine Stufe für den ganzen Lauf (0x47D1AF).
    const int level = combat_ && sv.set && sv.highest > 0 ? combat_->roll_fill_level(sv.lowest, sv.highest) : 0;
    // 2. SpawnAnimalsSP 0,8 bei Klasse 3, 4, 6 der ersten Zeile, sonst SpawnEnemysSP 1,2 (Werte laut OpenSacred,
    //    die Stellen in Balance.bin sind hier nicht gelesen).
    const uint8_t cls = types_.get(lines[0].type).creature_class;
    density *= (cls == 3 || cls == 4 || cls == 6) ? 0.8 : 1.2;
    // 3. Zahl: Zellen des Gebiets mal Dichte durch area, mindestens 1.
    const int count = (std::max)(1, int(4096.0 * density / double(area)));
    int32_t sum = 0;
    for (const Line& l : lines) sum += l.weight;
    // 5. Rudel (fill_packs.h): ein Lauf stellt nur seinen ersten Anführer auf, jeder weitere fällt weg.
    PackCounters counters;
    const SectorData* sector = terrain_.store().get(sx, sy);
    const bool dungeon = sector && sector->ls.sector.dungeon;
    const std::function<int32_t()> roll = [this] { return random(); };
    std::vector<Creature> made;
    size_t leader = SIZE_MAX;
    int slots = 0;
    for (int i = 0; i < count; ++i) {
        // 4. Typ nach Gewicht: r unter der Summe, die erste Zeile, deren Gewichte bis dahin r erreichen.
        const Line* pick = &lines[0];
        if (sum > 0) {
            const int32_t rr = random() % sum;
            int32_t acc = 0;
            for (const Line& l : lines) {
                acc += l.weight;
                if (acc >= rr) {
                    pick = &l;
                    break;
                }
            }
        }
        int32_t type = pick->type;
        // Die Ausrüstung kommt gleich nach der Typwahl, auch für einen Anführer, der danach wegfällt (0x47D625).
        std::vector<int32_t> items = fill_items(type, level);
        const int own = pack_slots(counters, type, types_.get(type).creature_class, roll, dungeon);
        if (own > 0 && leader != SIZE_MAX) continue;
        // 8. Varianten: ein Viertel der Hasen 516 wird 592 oder 593, ein Neuntel der Krähen 513 wird 589 oder 590.
        if (type == 516 && random() % 4 == 0)
            type = (random() & 1) ? 593 : 592;
        else if (type == 513 && random() % 9 == 0)
            type = (random() & 1) ? 590 : 589;
        int cx = 0, cy = 0;
        if (!fill_cell(sx, sy, cx, cy)) continue;
        Creature c;
        c.type = type;
        c.origin = Origin::Fill;
        c.level = level;
        c.origin_sx = sx;
        c.origin_sy = sy;
        c.hostile = side >= 0
                        ? side == 1
                        : pick->hostile > 0 || (pick->hostile < 0 && side_hostile(types_.get(type).creature_class));
        // 9. Feindlich setzt Bit 0, friedliche Tiere bekommen die Flags ihrer Liste.
        c.flags = c.hostile ? 1u : fill_animal_flags(type);
        c.flags_set = c.flags != 0;
        c.x = cell_center_units(cx);
        c.y = cell_center_units(cy);
        c.home_x = c.x;
        c.home_y = c.y;
        heading_to_grid(double(random() % 361), c.dir_x, c.dir_y);
        c.clip_phase = double(random() % 1000) / 100.0;
        if (own > 0) leader = made.size(), slots = own;
        c.equipment = std::move(items);
        made.push_back(std::move(c));
    }
    // 7. Solange der Anführer Plätze hat, rückt wer seine Klasse teilt auf eine begehbare Zelle höchstens zwei
    //    Zellen neben ihm (50 Versuche, 0x47E14E..0x47E3C7); die anderen bleiben, wo sie stehen.
    if (leader != SIZE_MAX) {
        const int lx = made[leader].cell_x(), ly = made[leader].cell_y();
        const uint8_t pack_class = types_.get(made[leader].type).creature_class;
        for (size_t i = 0; i < made.size() && slots > 0; ++i) {
            Creature& c = made[i];
            if (i == leader || types_.get(c.type).creature_class != pack_class) continue;
            for (int tries = 0; tries < 50; ++tries) {
                const int x = lx + random() % 5 - 2, y = ly + random() % 5 - 2;
                if (!terrain_.walkable(x, y, 0)) continue;
                c.x = c.home_x = cell_center_units(x);
                c.y = c.home_y = cell_center_units(y);
                --slots;
                // Beide in eine Gruppe, deren Nummer erst das erste Mitglied würfelt (0x47E298..0x47E3A4).
                if (made[leader].group == 0) made[leader].group = free_group_number();
                c.group = made[leader].group;
                break;
            }
        }
    }
    for (Creature& c : made) {
        pop_.add_creature(std::move(c));
        ++stats_.fill_creatures;
    }
}

std::vector<MusicRequest> GameScriptHost::take_music() {
    std::vector<MusicRequest> r;
    r.swap(music_);
    return r;
}

std::vector<int> GameScriptHost::take_movies() {
    std::vector<int> r;
    r.swap(movies_);
    return r;
}

bool GameScriptHost::take_leave_game() {
    const bool r = leave_game_;
    leave_game_ = false;
    return r;
}

std::vector<std::string> GameScriptHost::take_sounds() {
    std::vector<std::string> r;
    r.swap(sounds_);
    return r;
}

std::vector<GivenItem> GameScriptHost::take_given_items() {
    std::vector<GivenItem> r;
    r.swap(given_);
    return r;
}

bool GameScriptHost::take_hero_teleport(CellPos& out) {
    if (!hero_teleport_) return false;
    hero_teleport_ = false;
    out = hero_target_;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------

HostSnapshot GameScriptHost::snapshot() const {
    HostSnapshot h;
    h.seed = seed_;
    h.origin = origin_;
    h.sx = sx_;
    h.sy = sy_;
    h.start_found = start_found_;
    h.start = start_;
    h.gold = gold_;
    h.experience = experience_;
    h.log = log_;
    h.quest_states = quest_states_;
    h.spawn_values = spawn_values_;
    h.rules = rules_;
    h.music = playing_;
    h.timers = timers_;
    h.scene = scene_;
    return h;
}

void GameScriptHost::restore(HostSnapshot s) {
    seed_ = s.seed;
    origin_ = s.origin;
    sx_ = s.sx;
    sy_ = s.sy;
    start_found_ = s.start_found;
    start_ = s.start;
    gold_ = s.gold;
    experience_ = s.experience;
    log_ = std::move(s.log);
    quest_states_ = std::move(s.quest_states);
    spawn_values_ = std::move(s.spawn_values);
    rules_ = std::move(s.rules);
    playing_ = std::move(s.music);
    timers_ = std::move(s.timers);
    scene_ = std::move(s.scene);
    for (Creature& cr : pop_.creatures()) cr.queued = scene_.queues.count(cr.id) != 0;
    hero_stop_ = false;
    particles_.clear();
    autosaves_.clear();
    music_.clear();
    movies_.clear();
    sounds_.clear();
    given_.clear();
    orders_.clear();
    hero_teleport_ = false;
    notices_.clear();
}

SectorRunner::SectorRunner(script::Interpreter& it, const script::ScriptTree& tree, GameScriptHost& host,
                           Population& pop, SectorStore& store)
    : it_(it), tree_(tree), host_(host), pop_(pop), store_(store) {}

std::string SectorRunner::function_name(int sx, int sy, const char* what) {
    // Namen wie das Original: "Sector%d%3.3dInit" (Zeichenketten bei 0x94F088, docs/re/spawning.md).
    char buf[48];
    std::snprintf(buf, sizeof(buf), "Sector%d%03d%s", sx, sy, what);
    return buf;
}

void SectorRunner::set_center(int sx, int sy) {
    if (sx == cx_ && sy == cy_) return;
    cx_ = sx;
    cy_ = sy;
    apply_centers();
}

void SectorRunner::set_extra_centers(std::vector<std::pair<int, int>> centers) {
    std::sort(centers.begin(), centers.end());
    centers.erase(std::unique(centers.begin(), centers.end()), centers.end());
    if (centers == extra_) return;
    extra_ = std::move(centers);
    if (cx_ != -1000) apply_centers();  // vor dem ersten Mittelpunkt gilt noch nichts
}

bool SectorRunner::is_active(int sx, int sy) const {
    return active_.count(key_of(sx, sy)) != 0;
}

void SectorRunner::apply_centers() {
    std::set<int> now;
    std::vector<std::pair<int, int>> centers = extra_;
    centers.emplace_back(cx_, cy_);
    for (const auto& c : centers)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int x = c.first + dx, y = c.second + dy;
                if (x < 0 || y < 0 || x >= 100 || y >= 100) continue;
                now.insert(key_of(x, y));
            }
    for (int k : active_) {
        if (now.count(k)) continue;
        // Verlassen (0x4954C0): Objekte der Enter-Funktionen und Füllungen des Sektors gehen.
        ++stats_.exits;
        if (kept_) kept_->leave({k, store_.area(k % 100, k / 100)}, pop_, *types_, *combat_);
        stats_.removed += uint64_t(pop_.remove_sector_transients(k % 100, k / 100));
        pending_.erase(std::remove(pending_.begin(), pending_.end(), k), pending_.end());
    }
    for (int k : now)
        if (!active_.count(k)) pending_.push_back(k);
    active_ = now;
    pop_.compact();
}

RunnerSnapshot SectorRunner::snapshot() const {
    RunnerSnapshot r;
    r.cx = cx_;
    r.cy = cy_;
    r.active.assign(active_.begin(), active_.end());
    r.pending = pending_;
    r.init_done.assign(init_done_.begin(), init_done_.end());
    r.regions = regions_;
    return r;
}

void SectorRunner::restore(const RunnerSnapshot& s) {
    cx_ = s.cx;
    cy_ = s.cy;
    active_ = std::set<int>(s.active.begin(), s.active.end());
    pending_ = s.pending;
    init_done_ = std::set<int>(s.init_done.begin(), s.init_done.end());
    regions_ = s.regions;
    region_ = -1;
}

void SectorRunner::run_init(int sx, int sy) {
    region_init(sx, sy);
    if (!init_done_.insert(key_of(sx, sy)).second) return;
    const int f = tree_.vectoren().find_function(function_name(sx, sy, "Init"));
    if (f <= 0) {
        ++stats_.missing;
        return;
    }
    host_.begin(Origin::Init, sx, sy);
    it_.run_function(f);
    host_.begin(Origin::Script);
    ++stats_.inits;
}

int SectorRunner::pump(int max, bool force) {
    int done = 0;
    for (size_t i = 0; i < pending_.size() && (max < 0 || done < max);) {
        const int k = pending_[i];
        const int sx = k % 100, sy = k / 100;
        if (!force && !store_.loaded(sx, sy)) {
            ++i;
            continue;
        }
        if (force) store_.get(sx, sy);
        pending_.erase(pending_.begin() + std::ptrdiff_t(i));
        const script::Vectoren& v = tree_.vectoren();
        run_init(sx, sy);
        // Vor dem Enter des Sektors (0x493A27), auch wenn der keines hat; das Verlassen (0x4954E2) danach.
        region_enter();
        region_exit();
        const int f = v.find_function(function_name(sx, sy, "Enter"));
        if (f > 0) {
            // Vor jedem Enter werden die MakeGroup-Regeln geleert (docs/re/spawning.md).
            host_.clear_group_rules();
            host_.begin(Origin::Enter, sx, sy);
            it_.run_function(f);
            ++stats_.enters;
        }
        if (kept_) kept_->come_back(k, pop_, *combat_);
        host_.begin(Origin::Script);
        ++done;
    }
    return done;
}

}  // namespace sacred::game
