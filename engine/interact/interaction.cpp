#include "interact/interaction.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "core/log.h"
#include "events/events.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/forge.h"
#include "game/start.h"
#include "gamedata/gamedata.h"
#include "interact/ground_pose.h"
#include "rules/item_rules.h"
#include "script/interpreter.h"
#include "script/script_tree.h"
#include "script/vectoren.h"

namespace sacred::interact {
namespace {

using script::CallContext;
using script::Operand;
using script::Record;

std::string lower(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = char(std::tolower(static_cast<unsigned char>(c)));
    return r;
}

bool istarts(const std::string& s, const char* p) {
    const size_t n = std::strlen(p);
    return s.size() >= n && lower(s.substr(0, n)) == lower(p);
}

bool all_digits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    return true;
}

// Abstände (Welteinheiten) nach OpenSacred docs/re/netscript.md "The talk's start" und docs/re/containers.md "The
// hero's order": sprechen innerhalb der 1,5-fachen Reichweite, Reichweite hier eine feste Annahme (etwa zwei
// Zellen, im Original gesehen "about 2 cells from her"); Behälter und Türen bis 300.
constexpr double kTalkReach = 100.0;
constexpr double kTalkStart = 150.0;
constexpr double kTalkEnd = 1500.0;
constexpr double kUseRange = 300.0;
constexpr double kInfoSeconds = 8.0;

// Meldet einen aufgehobenen Gegenstand dem Ereignisbus (Karte #3344), außer Gold und was nicht in den Rucksack ging.
void publish_pickup(game::GameSession& s, const LootItem& item, bool to_backpack) {
    if (!to_backpack || is_gold_type(item.type)) return;
    s.events().emit(events::ItemFound{item.type, int((item.values.flags >> 16) & 0xF), item.level});
}

}  // namespace

Interaction::Interaction(game::GameSession& s) : s_(s) {
    s_.set_hooks(this);
    s_.terrain().set_door_query(&triggers_);
}

Interaction::~Interaction() {
    if (s_.hooks() == this) s_.set_hooks(nullptr);
    if (s_.terrain().door_query() == &triggers_) s_.terrain().set_door_query(nullptr);
}

const rules::LootTables& Interaction::loot() {
    if (!loot_) loot_ = std::make_unique<rules::LootTables>(s_.data());
    return *loot_;
}

game::Creature* Interaction::creature(uint32_t id) {
    for (game::Creature& c : s_.population().creatures())
        if (c.id == id && !c.gone) return &c;
    return nullptr;
}

game::WorldObject* Interaction::object(uint32_t id) {
    for (game::WorldObject& o : s_.population().objects())
        if (o.id == id && !o.gone) return &o;
    return nullptr;
}

double Interaction::hero_distance(double ux, double uy) const {
    const game::Hero& h = s_.game().hero();
    return std::hypot(h.x - ux, h.y - uy);
}

// ---- Texte -----------------------------------------------------------------------------------------------

std::string Interaction::text(const std::string& key) const {
    if (key.empty() || !s_.loaded()) return std::string();
    const TextTable& t = s_.data().texts;
    // Kennung selbst ("0x..."): Zeilen des Questbuchs aus einem Spielstand des Originals.
    if (istarts(key, "0x")) return t.text(uint32_t(std::strtoul(key.c_str() + 2, nullptr, 16)));
    if (istarts(key, "res:")) {
        const std::string rest = key.substr(4);
        if (all_digits(rest)) return t.text_by_number(uint32_t(std::strtoul(rest.c_str(), nullptr, 10)));
        return t.text_by_name(rest);
    }
    return t.text_by_name(key);
}

std::string Interaction::display_text(const std::string& key) const {
    std::string out;
    for (const TextRun& r : display_runs(key)) out += r.text;
    return out;
}

std::vector<Interaction::TextRun> Interaction::display_runs(const std::string& key) const {
    // <n> bricht die Zeile (OpenSacred "In opensacred-game": "their <n> breaking their lines"); Farbmarken
    // einzelner Wörter (<colorw=...>) kennt der Textmaler, "<color=...>" beginnt einen neuen Abschnitt, die übrigen
    // Marken (<colorl=...>) fallen weg.
    const std::string s = text(key);
    std::vector<TextRun> runs(1);
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '<') {
            const size_t e = s.find('>', i);
            if (e != std::string::npos) {
                const std::string tag = lower(s.substr(i + 1, e - i - 1));
                if (tag == "n" || tag == "br")
                    runs.back().text += '\n';
                else if (tag.compare(0, 7, "colorw=") == 0)
                    runs.back().text += s.substr(i, e - i + 1);
                else if (tag.compare(0, 6, "color=") == 0) {
                    runs.push_back(TextRun{std::string(), uint32_t(std::strtoul(tag.c_str() + 6, nullptr, 16))});
                }
                i = e + 1;
                continue;
            }
        }
        if (s[i] != '\r') runs.back().text += s[i];
        ++i;
    }
    return runs;
}

std::string Interaction::creature_name(const game::Creature& c) const {
    // Name: Text des Schlüssels aus CreateNPC 01 ("res:17095" ist der Text von "17095"), sonst der Typname
    // (OpenSacred "The window and its buttons").
    std::string n;
    if (istarts(c.name, "res:")) n = text(c.name);
    if (n.empty() && s_.loaded()) n = s_.data().creature_name(uint32_t(c.type));
    return n;
}

std::string Interaction::item_name(const LootItem& it) const {
    if (!s_.loaded()) return std::string();
    std::string n = s_.data().weapon_name(it.type);
    if (it.gold > 0) n = std::to_string(it.gold) + (n.empty() ? std::string(" Gold") : " " + n);
    return n;
}

std::string Interaction::object_name(const game::WorldObject& o) const {
    if (const GroundItem* g = ground_item(o.id)) return item_name(g->item);
    if (!s_.loaded()) return std::string();
    return s_.data().weapon_name(uint32_t(o.type));
}

// ---- Dialogtabelle ---------------------------------------------------------------------------------------

const Interaction::DialogEntry* Interaction::dialog_entry(const std::string& name) {
    // Einträge der Tabelle (Typ 40, 80 Byte: -1, Name[64], Funktionsindex, Bild, 0; docs/module-script.md).
    const auto& raw = s_.interpreter().dialogs();
    for (; entries_from_ < raw.size(); ++entries_from_) {
        const std::vector<uint8_t>& e = raw[entries_from_];
        DialogEntry d;
        if (e.size() >= 80) {
            const char* p = reinterpret_cast<const char*>(e.data() + 4);
            d.name.assign(p, strnlen(p, 64));
            std::memcpy(&d.function, e.data() + 68, 4);
            std::memcpy(&d.image, e.data() + 72, 4);
        }
        entries_.push_back(d);
    }
    const std::string k = lower(name);
    for (const DialogEntry& d : entries_)
        if (lower(d.name) == k) return &d;
    return nullptr;
}

int Interaction::dialog_function(const std::string& name) {
    // 0x46B480: Dialog:<name>, sonst <name>, sonst der Funktionsindex des Eintrags (OpenSacred "The dialogue's run").
    const script::Vectoren& v = s_.tree().vectoren();
    int f = v.find_function("Dialog:" + name);
    if (f <= 0) f = v.find_function(name);
    if (f <= 0) {
        if (const DialogEntry* d = dialog_entry(name)) f = d->function;
    }
    return f;
}

std::string Interaction::talk_of(const game::Creature& c) const {
    if (!c.dialog_name.empty()) return c.dialog_name;
    if (c.dead) return std::string();  // eine Leiche hat nur ihren eigenen Dialog
    // SetRgnDialog (106): Dialog nach Typ für Bürger ohne eigenen (0x549920): Klasse 3, 7, 8, 12, 14 oder 15, ein
    // Bit von 0x1006DCF8 im Flagwort, nicht 0x40000, nicht feindlich. Nur Einträge ohne Region (alle 128 des
    // Seraphim-Baums haben keine).
    if (region_dialogs_.empty() || c.hostile) return std::string();
    auto it = region_dialogs_.find(c.type);
    if (it == region_dialogs_.end()) return std::string();
    const uint8_t cls = const_cast<game::GameSession&>(s_).types().get(c.type).creature_class;
    const bool cls_ok = cls == 3 || cls == 7 || cls == 8 || cls == 12 || cls == 14 || cls == 15;
    if (!cls_ok || !(c.flags & 0x1006DCF8u) || (c.flags & 0x40000u)) return std::string();
    return it->second;
}

void Interaction::restore_icon(const std::string& dialog, int image) {
    if (!dialog.empty()) icons_[lower(dialog)] = image;
}

int Interaction::talk_icon(const game::Creature& c) const {
    const std::string d = talk_of(c);
    if (d.empty()) return -1;
    int icon = 0;
    auto ic = icons_.find(lower(d));
    if (ic != icons_.end()) {
        icon = ic->second;
    } else {
        const std::string k = lower(d);
        for (const DialogEntry& e : entries_)
            if (lower(e.name) == k) {
                icon = e.image;
                break;
            }
    }
    // 0x4090D0 zeichnet für 8, 13 und 126 nichts (OpenSacred "The icons over the creatures").
    if (icon == 8 || icon == 13 || icon == 126) return -1;
    return icon;
}

bool Interaction::run_talk(uint32_t creature_id, const std::string& dialog) {
    const int f = dialog_function(dialog);
    if (f <= 0) {
        log_line("Dialog %s: keine Funktion", dialog.c_str());
        return false;
    }
    collect_ = DialogWindow();
    collect_.speaker = creature_id;
    collect_.dialog = dialog;
    if (const DialogEntry* e = dialog_entry(dialog)) collect_.image = e->image;
    if (const game::Creature* c = creature(creature_id)) {
        collect_.speaker_key = c->name;
        collect_.speaker_type = c->type;
    }
    CallContext ctx;
    ctx.creature = creature_id;
    collecting_ = true;
    s_.interpreter().run_function(f, ctx);
    collecting_ = false;
    ++stats_.talks;
    // Nach dem Lauf mit Text das Fenster, ohne Text endet das Gespräch (OpenSacred "The dialogue's run").
    if (collect_.text_keys.empty()) return false;
    collect_.open = true;
    collect_.serial = ++serial_;
    window_ = collect_;
    ++stats_.windows;
    return true;
}

bool Interaction::talk_now(uint32_t creature_id) {
    game::Creature* c = creature(creature_id);
    if (!c || window_.open) return false;
    const std::string d = talk_of(*c);
    const bool smith = is_smith(*c), trader = !smith && is_trader(*c), horse = is_horse_target(*c);
    const bool master = !smith && !trader && is_master(*c);
    if (d.empty() && !trader && !smith && !master && !horse) return false;
    // Beide wenden sich einander zu (OpenSacred "The talk's start").
    const game::Hero& h = s_.game().hero();
    const double dx = c->x - h.x, dy = c->y - h.y, l = std::hypot(dx, dy);
    if (l > 1e-6 && !c->dead) {
        c->dir_x = -dx / l;
        c->dir_y = -dy / l;
    }
    if (smith) return open_smith(creature_id);
    if (horse)
        return s_.horses().is_trader(*c) || s_.horses().for_sale(*c) ? open_horse(creature_id)
                                                                     : mount_horse_now(creature_id);
    if (master) return open_master(creature_id);
    return trader ? open_trade(creature_id) : run_talk(creature_id, d);
}

bool Interaction::popup_now(const std::string& dialog) {
    if (window_.open) return false;
    ++stats_.popups;
    return run_talk(0, dialog);
}

void Interaction::choose(int button) {
    if (!window_.open) return;
    if (window_.buttons.empty()) {
        dismiss();
        return;
    }
    if (button < 0 || button >= int(window_.buttons.size()) || button >= 4) return;
    const DialogButton b = window_.buttons[size_t(button)];
    const uint32_t speaker = window_.speaker;
    window_.open = false;
    ++stats_.buttons;
    // Der Knopf schließt das Fenster und führt seine Funktion aus (0x6E74E0, 0x499DA0); ihre Texte und Knöpfe
    // öffnen kein Fenster. Abweichung: die Funktion läuft mit dem Sprecher als Kreatur des Zusammenhangs (im
    // Original ohne Kreatur, der Sprecher bleibt aber der des Dialogs), damit DelDlg ihn trifft.
    const int f = s_.tree().vectoren().find_function(b.function);
    if (f > 0) {
        CallContext ctx;
        ctx.creature = speaker;
        s_.interpreter().run_function(f, ctx);
    } else {
        log_line("Dialogknopf: Funktion %s fehlt", b.function.c_str());
    }
}

void Interaction::dismiss() {
    if (window_.open && window_.buttons.empty()) window_.open = false;
}

// ---- Hooks ----------------------------------------------------------------------------------------------

void Interaction::hook_dialog_text(const std::string& key, bool append, const CallContext&) {
    if (!collecting_) return;
    // Ohne 7C ersetzt ein Text die Liste, mit 7C fügt er an (OpenSacred "The dialogue's run").
    if (!append) collect_.text_keys.clear();
    collect_.text_keys.push_back(key);
}

void Interaction::hook_dialog_button(const std::string& label, const std::string& function, const CallContext&) {
    if (!collecting_) return;
    // Eine Beschriftung unter zwei Zeichen fügt nichts an, ein sechster Knopf entfällt (0x499BA0).
    if (label.size() < 2 || collect_.buttons.size() >= 5) return;
    collect_.buttons.push_back(DialogButton{label, function});
}

void Interaction::hook_open_dialog(const std::string& name, const CallContext&) {
    // Popup (95): eigenes Gespräch des Helden, sobald kein Fenster mehr offen ist (OpenSacred "Other records").
    if (!name.empty()) popups_.push_back(name);
}

void Interaction::hook_remove_dialog(const CallContext&) {
    if (collecting_) collect_.removed = true;
}

void Interaction::hook_play_sound(const std::string& name, const CallContext&) {
    if (collecting_) collect_.sounds.push_back(name);
}

void Interaction::hook_quest_log(int32_t quest, int32_t kind, const std::string& key) {
    journal_.log(quest, kind, key);
}
void Interaction::hook_quest_event(int32_t quest, script::QuestEvent ev) {
    journal_.event(quest, ev);
}

int Interaction::hook_condition(const Operand& op, const CallContext&) {
    switch (op.tag) {
        case 0x52: {
            // 52 nennt den Skriptbaum der Heldenklasse ("TYPE_NPC_ELVE"), belegt an Dialog:Pre_Tutorial aller Bäume.
            const std::string mine = game::hero_tree_name(s_.config().hero.hero_class);
            std::string want = op.s;
            const size_t slash = want.find_last_of("/\\");
            if (slash != std::string::npos) want = want.substr(slash + 1);
            return lower(want) == lower(mine) ? 1 : 0;
        }
        case 0x3A:
            // Gegenstand dieses Namens beim Helden (0x4987B0); andere Kreaturen tragen hier nichts.
            return lower(op.s) == "hero" && held_.count(lower(op.s2)) ? 1 : 0;
        case 0x93:
            // Gold des Helden mindestens N (0x498C3C vergleicht cCreature +0x3EE, N ist ein u16 aus 0x473A58),
            // samt AddGold dieses Takts, das noch nicht in der Ablage ist.
            return sink_->gold() + (s_.host().gold() - last_gold_) >= op.v[0] ? 1 : 0;
        default:
            return -1;
    }
}

void Interaction::hook_object_placed(uint32_t object_id, const std::string& name, const std::string& function,
                                     bool quest_item) {
    game::WorldObject* o = object(object_id);
    if (!o) return;
    const auto pending = pending_objects_.find(lower(name));
    if (pending != pending_objects_.end()) {
        apply_object_state(*o, pending->second);
        pending_objects_.erase(pending);
    }
    adopt_item(*o, name, function, quest_item);
}

void Interaction::hook_remove_object(const std::string& name) {
    held_.erase(lower(name));
}

void Interaction::apply_object_state(game::WorldObject& o, ObjectState state) {
    const std::string& trigger = o.trigger.empty() ? o.name : o.trigger;
    if (state.lock) triggers_.set_barred(trigger, state.lock == 0x06);
    if (!state.motion) return;
    const bool open = state.motion == 0x0F;
    triggers_.ensure(trigger);
    triggers_.set_open(trigger, open);
    o.pose = open ? 170 : 171;
    o.pose_time = s_.time();
}

void Interaction::set_object_state(const Record& r) {
    const Operand* n = r.find(0x01);
    if (!n || n->s.empty()) return;
    game::WorldObject* o = s_.population().find_object(n->s);
    ObjectState state;
    for (const Operand& op : r.operands) {
        if (op.tag == 0x06 || op.tag == 0x07) state.lock = op.tag;
        if (op.tag == 0x0F || op.tag == 0x10) state.motion = op.tag;
        if (op.tag == game::kForgeSignal && o && game::is_forge_element(o->type) && o->pose < game::kForgeSignalled) {
            o->pose = game::forge_signalled_pose(s_.time() - o->pose_time);
            o->pose_time = s_.time();
        }
    }
    if (!state.lock && !state.motion) return;
    if (o) {
        apply_object_state(*o, state);
    } else if (n->s.size() < 64) {
        // SetObjState 0x48B966 keeps the first request until CreateObj 0x486BAB consumes it.
        pending_objects_.emplace(lower(n->s), state);
    }
}

bool Interaction::hook_world_record(const Record& r, const CallContext& ctx) {
    script::Interpreter& it = s_.interpreter();
    switch (r.op) {
        case 48:
            triggers_.create(r);
            return true;
        case 50:
            triggers_.patch(r);
            return true;
        case 49: {
            uint16_t word = 0;
            game::CellPos cell;
            if (!triggers_.set_state(r, &word, &cell)) {
                const game::BuildingRef b = s_.terrain().building(cell.x, cell.y);
                if (!b.valid) return false;
                s_.game().set_building_state(b.index, word);
            }
            return true;
        }
        case 2:
            set_object_state(r);
            return true;
        case 4:  // SetBaseTrigger
            return base_trigger_record(r);
        case 5: {  // DelBaseTrigger
            const Operand* n = r.find(0x01);
            if (!n) return false;
            const Operand* c = r.find(0x0C);
            if (!c) c = r.find(0x04);
            if (c) {
                const script::ScriptPosition p = it.position(*c);
                triggers_.remove_boxes(it.expand(n->s), true, p.x, p.y);
            } else {
                triggers_.remove_boxes(it.expand(n->s), false, 0, 0);
            }
            return true;
        }
        case 39: {  // TriggerId: Funktion 0B für den Namen 01
            const Operand* n = r.find(0x01);
            const Operand* f = r.find(0x0B);
            if (!n || !f) return false;
            triggers_.bind(n->s, it.number(*f));
            return true;
        }
        case 87: {  // SetQuestInfo: das letzte 0B ist das Kapitel der laufenden Quest im Questbuch (0x4A6EA0)
            const Operand* k = nullptr;
            for (const Operand& op : r.operands)
                if (op.tag == 0x0B) k = &op;
            if (!k || ctx.quest <= 0) return false;
            journal_.set_chapter(ctx.quest, it.number(*k));
            return true;
        }
        case 78:  // FillChest
            return fill_chest_record(r);
        case 107: {  // BalanceSpawnItem: acht 0B
            int k = 0;
            for (const Operand& op : r.operands)
                if (op.tag == 0x0B && k < 8) spawn_balance_.b[k++] = it.number(op);
            return k > 0;
        }
        case 71:  // NPC_TalkTo
            return talk_to_record(r);
        case 106: {  // SetRgnDialog: 02 Typ, 09 Dialog, 0B Region
            const Operand* t = r.find(0x02);
            const Operand* d = r.find(0x09);
            const Operand* g = r.find(0x0B);
            if (!t || !d) return false;
            if (g && g->v[0] != 0) return false;  // Regionen: Tabelle Gebiet -> Region fehlt
            region_dialogs_[t->v[0]] = d->s;
            return true;
        }
        case 86: {  // SetIcon: 01 Dialog (sonst der laufende), 0B Bild
            const Operand* n = r.find(0x01);
            const Operand* v = r.find(0x0B);
            if (!v) return false;
            const std::string name = n ? n->s : (collecting_ ? collect_.dialog : std::string());
            if (name.empty()) return false;
            icons_[lower(name)] = it.number(*v);
            return true;
        }
        case 131: {  // GameActive: 0 hält die Spielzeit an, jeder andere Wert lässt sie laufen
            const Operand* v = r.find(0x0B);
            paused_ = (v ? it.number(*v) : 1) == 0;
            return true;
        }
        case 132:  // InfoPlayer
            return info_player_record(r);
        case 63:  // QuestKompassPos
            return compass_record(r, ctx);
        case 64: {  // QuestKompassObj: 01 creature, 0B quest (0x49AC80), without it the running quest
            const Operand* n = r.find(0x01);
            if (!n) return false;
            const Operand* quest = r.find_last(0x0B);
            journal_.compass_object(quest ? it.number(*quest) : ctx.quest, it.expand(n->s));
            return true;
        }
        case 117: {  // ActivateQuest (0x48D930): das letzte 0B
            const Operand* n = r.find_last(0x0B);
            return n && journal_.activate(it.number(*n));
        }
        case 130:  // Teleporter: Kennungen freischalten, Auswahlfenster öffnen (portals.cpp)
            return teleporter_record(r);
        default:
            return item_record(r, ctx);
    }
}

// SetBaseTrigger: 01, Ecke 0C oder 04, zweite Ecke 0D oder ein zweites 0C
bool Interaction::base_trigger_record(const Record& r) {
    script::Interpreter& it = s_.interpreter();
    const Operand* n = r.find(0x01);
    if (!n) return false;
    script::ScriptPosition a, b;
    bool has_b = false;
    for (const Operand& o : r.operands) {
        if ((o.tag == 0x0C || o.tag == 0x04) && !a.valid)
            a = it.position(o);
        else if (o.tag == 0x0C || o.tag == 0x04 || o.tag == 0x0D) {
            b = it.position(o);
            has_b = true;
        }
    }
    triggers_.add_box(it.expand(n->s), a, b, has_b);
    return a.valid;
}

// FillChest: nur während eine Take:-Funktion für einen Behälter läuft
bool Interaction::fill_chest_record(const Record& r) {
    const script::Interpreter& it = s_.interpreter();
    ++stats_.fill_records;
    if (!filling_) return false;
    FillOrder o;
    // Der Zuschlag des Werts wird beim Öffnen mit dem Zufall des Behälters gewürfelt (siehe open_container);
    // hier nur die rohen Operanden.
    for (const Operand& op : r.operands) {
        if (op.tag == 0x53) {
            o.has_value = true;
            o.value = it.number(op);
        } else if (op.tag == 0x02) {
            o.types.push_back(uint32_t(op.v[0]));
        } else if (op.tag == 0x57) {
            o.random_items += it.number(op);
        } else if (op.tag == 0x86) {
            o.books += it.number(op);
        } else if (op.tag == 0x9E) {
            o.key15 = true;
        }
    }
    orders_.push_back(o);
    return true;
}

// NPC_TalkTo: erstes 01 bekommt den Dialog 09 und spricht mit dem zweiten (HERO)
bool Interaction::talk_to_record(const Record& r) {
    const script::Interpreter& it = s_.interpreter();
    const Operand* d = r.find(0x09);
    std::string a, b;
    int k = 0;
    for (const Operand& op : r.operands)
        if (op.tag == 0x01) (k++ == 0 ? a : b) = it.expand(op.s);
    game::Creature* c = a.empty() ? nullptr : s_.population().find_creature(a);
    if (!c || !d || !dialog_entry(d->s)) return false;
    c->dialog = true;
    c->dialog_name = d->s;
    if (lower(b) == "hero") talks_.push_back(c->id);
    return true;
}

// InfoPlayer: Modi 0 bis 3 zeigen ihren Text als Meldungszeile (OpenSacred "Other records")
bool Interaction::info_player_record(const Record& r) {
    const script::Interpreter& it = s_.interpreter();
    std::vector<std::string> keys;
    int mode = -1;
    for (const Operand& op : r.operands) {
        if (op.tag == 0x0B && mode < 0)
            mode = it.number(op);
        else if ((op.tag == 0x01 || op.tag == 0x16 || op.tag == 0x1D || op.tag == 0x1E) && !op.s.empty())
            keys.push_back(it.expand(op.s));
    }
    if (mode < 0 || mode > 3 || keys.empty()) return false;
    InfoLine l;
    l.key = keys[0];
    l.creature = 0;  // Meldungszeile; kein Datensatz zeigt Text über einem Kopf (docs/module-interact.md)
    push_info(std::move(l));
    return true;
}

// QuestKompassPos (0x49A4B0): the place is a DefPos name (01) or the first two 0B; the next 0B, or a second 01 naming a
// variable, is the quest. Without it the running quest. A name without a DefPos entry changes nothing.
bool Interaction::compass_record(const script::Record& r, const script::CallContext& ctx) {
    const script::Interpreter& it = s_.interpreter();
    int x = -1, y = -1;
    int32_t quest = ctx.quest;
    bool named = false;
    for (const script::Operand& op : r.operands) {
        if (op.tag == 0x01 && named) {
            it.get_var(it.expand(op.s), quest);
        } else if (op.tag == 0x01) {
            named = true;
            if (const auto* place = it.find_defpos(it.expand(op.s)); place && place->count >= 2) {
                x = place->v[0];
                y = place->v[1];
            }
        } else if (op.tag == 0x0B) {
            (x == -1 ? x : y == -1 ? y : quest) = it.number(op);
        }
    }
    if (x < 0 || y < 0) return false;
    journal_.compass_cell(quest, x, y, kCompassRadius);
    return true;
}

void Interaction::push_info(InfoLine l) {
    l.until = s_.time() + kInfoSeconds;
    info_.push_back(std::move(l));
    while (info_.size() > 6) info_.pop_front();
}

// ---- Auslöseflächen --------------------------------------------------------------------------------------

void Interaction::fire_box(const TriggerBox& b) {
    // Jede Funktion der Liste des Namens, ohne Liste OMO-1<Name> (OpenSacred "Base triggers").
    script::Interpreter& it = s_.interpreter();
    ++stats_.base_fired;
    triggers_.stats().fired++;
    fired_.push_back(b.name);
    if (const std::vector<int>* fs = triggers_.functions(b.name)) {
        const std::vector<int> copy = *fs;
        for (int f : copy) it.run_function(f);
        return;
    }
    const int f = s_.tree().vectoren().find_function("OMO-1" + b.name);
    if (f > 0) it.run_function(f);
}

// ---- Behälter, Türen, Gegenstände -----------------------------------------------------------------------

std::string Interaction::container_key(int32_t type, int cx, int cy, int floor) {
    // Behälter einer Enter-Funktion entstehen beim Wiederbetreten neu (neue Kennung): Typ und Zelle bleiben.
    return std::to_string(type) + ":" + std::to_string(cx) + "," + std::to_string(cy) + "," + std::to_string(floor);
}

bool Interaction::container_emptied(const game::WorldObject& o) const {
    return emptied_.count(container_key(o.type, o.cx, o.cy, o.floor)) > 0;
}

const GroundItem* Interaction::ground_item(uint32_t object_id) const {
    auto it = ground_index_.find(object_id);
    return it == ground_index_.end() ? nullptr : &ground_[it->second];
}

bool Interaction::usable_object(const game::WorldObject& o) const {
    if (o.gone || !s_.loaded()) return false;
    if (ground_item(o.id)) return true;
    const game::ActorType& t = const_cast<game::GameSession&>(s_).types().get(o.type);
    if (t.category == 4) return !container_emptied(o);  // Behälter
    if (t.category == 10) return !o.trigger.empty();    // Türen mit Auslöser
    return false;
}

void Interaction::add_ground_item(const LootItem& item, double px, double py, int floor, Vec3 tilt) {
    game::WorldObject o;
    o.type = int32_t(item.type);
    o.origin = game::Origin::Script;
    o.has_point = true;
    o.px = px;
    o.py = py;
    o.cx = game::unit_to_cell(px);
    o.cy = game::unit_to_cell(py);
    o.floor = floor;
    o.x = game::cell_center_units(o.cx);
    o.y = game::cell_center_units(o.cy);
    // Ein neues Objekt blickt in den Winkel seines Typs (Items.pak +0x57, OpenSacred drawing.md "The models' turn").
    o.heading = double(s_.types().get(o.type).angle);
    o.lying = true;
    o.tilt = tilt;
    GroundItem g;
    g.object = s_.population().add_object(o).id;
    g.item = item;
    g.x = px;
    g.y = py;
    g.floor = floor;
    list_ground_item(g);
}

void Interaction::list_ground_item(const GroundItem& g) {
    ground_index_[g.object] = ground_.size();
    ground_.push_back(g);
    ++stats_.items_dropped;
}

void Interaction::take_thrown_weapons() {
    for (game::ThrownWeapon& w : s_.combat().arts().take_thrown()) {
        if (w.landed) {
            const auto it = ground_index_.find(w.object);
            if (it == ground_index_.end()) continue;
            ground_[it->second].x = w.x;
            ground_[it->second].y = w.y;
            continue;
        }
        GroundItem g;
        g.object = w.object;
        g.item.type = w.item.type;
        g.item.category = w.item.category;
        g.item.values = w.item.values;
        g.item.name_key = w.item.name_key;
        g.item.socketed = std::move(w.item.socketed);
        g.x = w.x;
        g.y = w.y;
        g.floor = w.floor;
        g.scripted = true;  // never filtered away and nobody else's
        list_ground_item(g);
    }
}

void Interaction::drop_items(const std::vector<LootItem>& items, double from_x, double from_y) {
    // Wurf zu den Füßen des Helden: Punkt des Helden +-R(20, 50) je Achse; landet ein Gegenstand auf einer Zelle,
    // die der Held nicht betreten darf, liegt er beim Helden (0x5C9BA0, 0x603E30; docs/re/containers.md "The throw").
    // Ohne Flugbahn (eigene Festlegung): der Gegenstand liegt sofort.
    (void)from_x, (void)from_y;
    const game::Hero& h = s_.game().hero();
    rules::Random r(uint32_t(s_.time() * 1000.0) + uint32_t(ground_.size()) * 7919u + 1u);
    for (const LootItem& li : items) {
        double px = h.x + (r.below(2) ? 1 : -1) * r.roll(20, 50);
        double py = h.y + (r.below(2) ? 1 : -1) * r.roll(20, 50);
        if (!s_.terrain().walkable(game::unit_to_cell(px), game::unit_to_cell(py), h.floor)) {
            px = h.x;
            py = h.y;
        }
        add_ground_item(li, px, py, h.floor, Vec3{});  // Bogenwurf zum Helden: ungedreht
    }
}

void Interaction::drop_loot(const std::vector<LootItem>& items, double x, double y, int floor) {
    // Beute an der Leiche (OpenSacred docs/re/items.md "On the ground": durch einen Fehler des Originals landet sie
    // etwa eine Einheit neben der Leiche). Hier je Achse +-R(5, 25) um die Leiche, damit mehrere Teile einzeln
    // anklickbar bleiben (eigene Festlegung, docs/module-combat.md); auf einer nicht begehbaren Zelle an der Leiche.
    rules::Random r(uint32_t(s_.time() * 1000.0) + uint32_t(ground_.size()) * 7919u + 3u);
    for (const LootItem& li : items) {
        double px = x + (r.below(2) ? 1 : -1) * r.roll(5, 25);
        double py = y + (r.below(2) ? 1 : -1) * r.roll(5, 25);
        if (!s_.terrain().walkable(game::unit_to_cell(px), game::unit_to_cell(py), floor)) {
            px = x;
            py = y;
        }
        add_ground_item(li, px, py, floor, thrown_rest_angles(li.type, s_.terrain().stand_height(px, py, floor), r));
    }
}

bool Interaction::open_container(game::WorldObject& o) {
    if (container_emptied(o)) return false;
    emptied_.insert(container_key(o.type, o.cx, o.cy, o.floor));
    ++stats_.opened;
    // Deckel auf (Bewegung 170) und eigener Auslöser offen (docs/re/containers.md "The container (cChest3D)").
    o.pose = 170;
    o.pose_time = s_.time();
    if (!o.trigger.empty()) {
        triggers_.ensure(o.trigger);
        triggers_.set_open(o.trigger, true);
    }
    // The Take: function runs whatever its name is (0x536B10). The words Fill and Chest that 0x4A71F0 looks for only
    // decide whether the entry stays in the object's list.
    const std::string& fn = o.contents;
    if (fn.empty()) return true;
    const int f = s_.tree().vectoren().find_function(fn);
    if (f <= 0) return true;
    orders_.clear();
    filling_ = true;
    s_.interpreter().run_function(f, CallContext());
    filling_ = false;
    ChestContext cc;
    cc.hero_class = int(s_.config().hero.hero_class);
    cc.hero_level = 1;
    cc.hero_experience = s_.host().experience();
    cc.x = o.has_point ? o.px : o.x;
    cc.y = o.has_point ? o.py : o.y;
    cc.chest_id = o.id;
    cc.difficulty = rules::Difficulty(std::min(4, std::max(0, s_.config().hero.difficulty)));
    cc.luck = s_.character().block().luck;
    if (s_.has_combat()) cc.fight_minutes = s_.combat().hero().survival_minutes();
    rules::Random r(chest_seed(cc));
    std::vector<LootItem> all;
    for (FillOrder ord : orders_) {
        if (ord.has_value) ord.value += r.roll(0, ord.value / 10 + 1);
        const std::vector<LootItem> got = fill_chest(loot(), r, ord, spawn_balance_, cc);
        all.insert(all.end(), got.begin(), got.end());
    }
    orders_.clear();
    drop_items(all, cc.x, cc.y);
    return true;
}

bool Interaction::door_point(const game::WorldObject& o, double& ux, double& uy, int& floor) {
    // Punkt vor der Tür: Mitte einer Nachbarzelle ihrer Auslöserzelle, auf der Seite des Helden (begehbar, dem
    // Helden am nächsten). Das Original hat je Türtyp einen äußeren und inneren Punkt (0x43B290); OpenSacred nimmt
    // die Mitte der Türzelle eine Zelle entlang der Normalen (docs/re/ai.md "Houses and doors"), hier vereinfacht.
    const ScriptTrigger* t = triggers_.find(o.trigger);
    std::vector<game::CellPos> cells = t ? t->cells : std::vector<game::CellPos>();
    if (cells.empty()) cells.push_back(game::CellPos{o.cx, o.cy, o.floor});
    const game::Hero& h = s_.game().hero();
    double best = 1e30;
    bool found = false;
    static const int kN[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const game::CellPos& c : cells)
        for (const auto& d : kN) {
            const int x = c.x + d[0], y = c.y + d[1];
            const bool on_door = triggers_.cell_trigger(x, y, h.floor) == t && t;
            if (on_door || !s_.terrain().walkable(x, y, h.floor)) continue;
            const double px = game::cell_center_units(x), py = game::cell_center_units(y);
            const double dd = hero_distance(px, py);
            if (dd < best) {
                best = dd;
                ux = px;
                uy = py;
                floor = h.floor;
                found = true;
            }
        }
    return found;
}

bool Interaction::toggle_door(game::WorldObject& o) {
    if (o.trigger.empty()) return false;
    ScriptTrigger& t = triggers_.ensure(o.trigger);
    const bool open = !t.open();
    if (open && t.barred()) {
        log_line("Tür %s ist gesperrt", o.trigger.c_str());
        return false;
    }
    triggers_.set_open(o.trigger, open);
    // Alle Objekte mit diesem Auslöser bewegen sich (zweiflüglige Tore).
    for (game::WorldObject& w : s_.population().objects())
        if (!w.gone && w.trigger == o.trigger) {
            w.pose = open ? 170 : 171;
            w.pose_time = s_.time();
        }
    ++stats_.doors;
    return true;
}

bool Interaction::pick_up(uint32_t object_id) {
    auto it = ground_index_.find(object_id);
    if (it == ground_index_.end()) return false;
    const GroundItem found = ground_[it->second];
    const LootItem& item = found.item;
    if (found.remote) {  // Mehrspieler: der Host entscheidet, wer den Gegenstand bekommt
        if (!claim_hook_) return false;
        const auto last = claims_.find(found.remote);
        if (last == claims_.end() || s_.time() - last->second > 1.5) {  // nicht bei jedem Klick neu fragen
            claims_[found.remote] = s_.time();
            claim_hook_(found.remote);
        }
        return true;
    }
    // Ein Questgegenstand (8E) geht in die Liste der Questgegenstände, nicht in den Rucksack (0x558080). Ein Haufen
    // ohne Menge (Stand von früher) ist den Preis seines Datensatzes wert (0x5D3BDF).
    const int64_t gold = item.gold > 0 || !is_gold_type(item.type) ? item.gold : int64_t(item.values.price);
    // SetOnCollect (0x558175): ein gezählter Gegenstand geht unter die Questgegenstände statt in den Rucksack.
    std::string counted_function;
    const bool counted = !is_gold_type(item.type) && s_.host().count_collect(int32_t(item.type), counted_function);
    if (gold > 0) {
        sink_->take_gold(gold);
    } else if (!counted && !found.quest && !is_gold_type(item.type) && !sink_->take_item(item)) {
        return false;
    }
    if ((counted || found.quest) && !is_gold_type(item.type)) journal_.add_item(int32_t(item.type), found.name);
    restore_picked(object_id);
    ++stats_.picked;
    publish_pickup(s_, item, gold <= 0 && !counted && !found.quest);
    if (!found.take.empty()) s_.interpreter().run_function(found.take);  // Take: (0x4A71F0)
    if (!counted_function.empty()) {
        show_count_notices();  // die Zeile steht vor denen der Funktion
        s_.interpreter().run_function(counted_function);
    }
    return true;
}

LootItem Interaction::plain_item(int32_t type) {
    // Ein schlichter Gegenstand des Typs ohne gewürfelte Eigenschaften (eigene Festlegung).
    LootItem item;
    item.type = uint32_t(type);
    item.category = s_.types().get(type).category;
    if (const WeaponRecord* w = s_.data().weapons.find(item.type)) item.values = w->values;
    item.values.type = item.type;
    return item;
}

void Interaction::restore_held(const std::string& name) {
    held_.insert(lower(name));
}

void Interaction::restore_picked(uint32_t object_id) {
    const auto it = ground_index_.find(object_id);
    if (it == ground_index_.end()) return;
    if (!ground_[it->second].name.empty()) held_.insert(lower(ground_[it->second].name));
    if (game::WorldObject* o = object(object_id)) o->gone = true;
    // Aus der Liste nehmen und den Index neu bauen.
    ground_.erase(ground_.begin() + std::ptrdiff_t(it->second));
    ground_index_.clear();
    for (size_t i = 0; i < ground_.size(); ++i) ground_index_[ground_[i].object] = i;
}

void Interaction::receive(const game::GivenItem& given) {
    // Weder Rucksack noch Boden: die Exe trägt ihn nur in die Liste der Hauptquest-Gegenstände des Questbuchs ein
    // (0x4868F6, 0x5D8280). Der Name bleibt für die Bedingung 3A.
    journal_.add_item(given.type, given.name);
    if (!given.name.empty()) held_.insert(lower(given.name));
    if (given.function.empty()) return;
    CallContext ctx;
    ctx.creature = given.creature;
    s_.interpreter().run_function(given.function, ctx);
}

void Interaction::adopt_item(game::WorldObject& o, const std::string& name, const std::string& function,
                             bool quest_item) {
    // Aufheben lässt sich, was ein Gegenstand ist; Wegweiser (erstes Wort Bit 22, 0x43F650) nicht.
    const ItemTable& items = s_.data().items;
    if (o.gone || o.type <= 0 || size_t(o.type) >= items.size() || ground_index_.count(o.id)) return;
    const int c = s_.types().get(o.type).category;
    const bool carried = (c >= rules::cat::Weapon && c <= 9) || c == rules::cat::Shield || c == 15 ||
                         (c >= rules::cat::Book && c <= rules::cat::Upgrade) || c == rules::cat::Rune;
    if (!carried || (items[size_t(o.type)].flags_word() & 0x400000u)) return;
    o.lying = true;
    GroundItem g;
    g.object = o.id;
    g.item = plain_item(o.type);
    if (is_gold_type(g.item.type)) g.item.gold = int(g.item.values.price);  // Menge eines Haufens (0x5D3BDF)
    g.scripted = true;
    g.name = name;
    g.take = function;
    g.quest = quest_item;
    ground_index_[g.object] = ground_.size();
    ground_.push_back(g);
}

bool Interaction::use_now(uint32_t object_id) {
    game::WorldObject* o = object(object_id);
    if (!o) return false;
    if (ground_item(object_id)) return pick_up(object_id);
    const game::ActorType& t = s_.types().get(o->type);
    if (t.category == 4) return open_container(*o);
    if (t.category == 10) return toggle_door(*o);
    return false;
}

bool Interaction::walk_near(double ux, double uy, int floor) {
    goal_x_ = ux;
    goal_y_ = uy;
    goal_floor_ = floor;
    legs_ = 0;
    return s_.game().walk_to(ux, uy, floor);
}

bool Interaction::continue_walk() {
    // Ferne Ziele holt die Wegsuche in Teilzielen heran (game/path.h); am Ende eines Teilziels geht es weiter.
    if (!s_.game().last_path().leg || ++legs_ > 12) return false;
    return s_.game().walk_to(goal_x_, goal_y_, goal_floor_);
}

// ---- Befehle --------------------------------------------------------------------------------------------

bool Interaction::can_click(const game::Creature& c) const {
    return !talk_of(c).empty() || is_trader(c) || is_smith(c) || is_master(c) || is_horse_target(c);
}

bool Interaction::click_creature(uint32_t id) {
    if (window_.open) return false;
    game::Creature* c = creature(id);
    if (!c || !can_click(*c)) return false;
    close_portals();
    action_ = ActionKind::None;
    end_trade();
    end_smith();
    end_master();
    end_horse();
    if (hero_distance(c->x, c->y) <= kTalkStart) {
        s_.game().stop();
        return talk_now(id);
    }
    if (!walk_near(c->x, c->y, c->floor)) return false;
    action_ = ActionKind::Talk;
    target_ = id;
    action_time_ = s_.time();
    return true;
}

bool Interaction::click_object(uint32_t id) {
    if (window_.open) return false;
    game::WorldObject* o = object(id);
    if (!o || !usable_object(*o)) return false;
    close_portals();
    action_ = ActionKind::None;
    end_trade();
    end_smith();
    end_master();
    end_horse();
    const double ox = o->has_point ? o->px : o->x, oy = o->has_point ? o->py : o->y;
    const bool item = ground_item(id) != nullptr;
    const game::ActorType& t = s_.types().get(o->type);
    if (item) {
        if (hero_distance(ox, oy) <= kPickRange) return pick_up(id);
        if (!walk_near(ox, oy, o->floor)) return false;
        action_ = ActionKind::PickUp;
    } else if (t.category == 10) {
        double px = 0, py = 0;
        int fl = 0;
        if (hero_distance(o->x, o->y) <= kTalkStart || !door_point(*o, px, py, fl)) {
            s_.game().stop();
            return toggle_door(*o);
        }
        if (!walk_near(px, py, fl)) return false;
        action_ = ActionKind::Use;
    } else {
        // Behälter: zum Punkt des Behälters auf seiner Ebene; seine Zelle ist zu, der Weg endet daneben
        // (docs/re/containers.md "The hero's order").
        if (hero_distance(ox, oy) <= kTalkReach) {
            s_.game().stop();
            return use_now(id);
        }
        if (!walk_near(o->x, o->y, o->floor)) return false;
        action_ = ActionKind::Use;
    }
    target_ = id;
    action_time_ = s_.time();
    return true;
}

bool Interaction::stair_target(const game::CellPos& c, game::CellPos& out) const {
    if (!s_.loaded()) return false;
    const auto& pairs = s_.data().treppe.pairs;
    const uint32_t key = (uint32_t(c.floor < 0 ? 0 : c.floor) << 26) | (uint32_t(c.y) << 13) | uint32_t(c.x);
    auto it = std::lower_bound(pairs.begin(), pairs.end(), key,
                               [](const StairPair& p, uint32_t k) { return p.from.packed < k; });
    if (it == pairs.end() || it->from.packed != key) return false;
    out = game::CellPos{int(it->to.x()), int(it->to.y()), int(it->to.floor())};
    return true;
}

bool Interaction::click_cell(const game::CellPos& c, const game::WayPoint* point, game::Gait gait) {
    if (window_.open) return false;
    close_portals();
    action_ = ActionKind::None;
    end_trade();
    end_smith();
    end_master();
    end_horse();
    // treppe.bin: ein Klick auf eine Zelle vor einer Treppe oder um den Auslöser eines Höhleneingangs schickt
    // den Helden auf die gespeicherte Zelle (0x617030, OpenSacred docs/re/movement.md "The cursor's point").
    game::CellPos goal = c;
    game::CellPos to;
    if (stair_target(c, to) || (c.floor <= 0 && stair_target(game::CellPos{c.x, c.y, 0}, to))) {
        goal = to;
        point = nullptr;  // die gespeicherte Zelle gilt mit ihrer Mitte
        ++stats_.stairs_redirects;
    }
    // Klickfläche eines Skripts an der Zelle unter dem Zeiger, auf der Ebene des Helden (0x617A5B).
    const game::CellPos pointed{c.x, c.y, s_.game().hero().floor};
    if (event_at(pointed)) return click_event(pointed);
    if (point) return s_.game().walk_to(point->x, point->y, goal.floor, gait);
    return s_.game().walk_to_cell(goal, gait);
}

void Interaction::act(ActionKind k, uint32_t target) {
    action_ = ActionKind::None;
    if (k == ActionKind::Talk)
        talk_now(target);
    else if (k == ActionKind::Collect) {
        if (pick_up(target) && action_ == ActionKind::None) collect(collect_filter_);
    } else if (k == ActionKind::Use || k == ActionKind::PickUp)
        use_now(target);
}

// ---- Bild für Bild --------------------------------------------------------------------------------------

void Interaction::sync_poses() {
    // Türen und Behälter, die eine Enter-Funktion neu anlegt, zeigen den Zustand ihres Auslösers bzw. ob sie
    // geleert sind (docs/re/fight.md "The containers that an Enter makes again": geöffnet gestellt).
    for (game::WorldObject& o : s_.population().objects()) {
        if (o.gone || o.pose != 0) continue;
        const uint8_t cat = s_.types().get(o.type).category;
        bool open = false;
        if (cat == 10 && !o.trigger.empty()) {
            const ScriptTrigger* t = triggers_.find(o.trigger);
            open = t && t->open();
        } else if (cat == 4) {
            open = container_emptied(o);
        }
        if (open) {
            o.pose = 170;
            o.pose_time = s_.time() - 1000.0;  // gleich am Ende der Bewegung
        }
    }
}

void Interaction::update(double dt) {
    (void)dt;
    if (!s_.loaded()) return;
    update_portals();
    const game::Hero& h = s_.game().hero();
    // Beute des Kampfs (Paket combat) auf den Boden.
    if (s_.has_combat()) {
        take_thrown_weapons();
        for (const game::LootDrop& d : s_.combat().take_drops()) {
            LootItem li;
            li.type = d.item.type;
            li.category = d.item.category;
            li.gold = d.item.kind == rules::DropItem::Gold ? d.item.gold : 0;
            li.level = d.item.level;
            li.made = d.item.kind == rules::DropItem::Item;
            li.values = d.item.values;
            li.name_key = d.item.name_key;
            drop_loot({li}, d.x, d.y, d.floor);
        }
    }
    // Laufend betretene Zellen: Auslösefläche der Zelle (die erste ihres Sektors).
    for (const game::CellPos& c : s_.game().take_entered_cells()) {
        if (const TriggerBox* b = triggers_.box_at(c.x, c.y, c.floor)) {
            const TriggerBox copy = *b;
            fire_box(copy);
        }
    }
    // Anstehende Handlung.
    if (action_ == ActionKind::Event) {
        walk_to_event();
    } else if (action_ != ActionKind::None) {
        const bool walking = h.gait != game::Gait::Stand;
        if (action_ == ActionKind::Talk) {
            game::Creature* c = creature(target_);
            if (!c) {
                action_ = ActionKind::None;
            } else {
                const double d = hero_distance(c->x, c->y);
                if (d <= kTalkReach || (!walking && d <= kTalkStart)) {
                    s_.game().stop();
                    act(ActionKind::Talk, target_);
                } else if (!walking && !continue_walk()) {
                    action_ = ActionKind::None;  // nicht erreicht
                }
            }
        } else {
            game::WorldObject* o = object(target_);
            if (!o) {
                action_ = ActionKind::None;
            } else {
                const double ox = o->has_point ? o->px : o->x, oy = o->has_point ? o->py : o->y;
                const double d = hero_distance(ox, oy);
                const bool pickup = action_ == ActionKind::PickUp || action_ == ActionKind::Collect;
                if (pickup && d <= kPickRange) {
                    s_.game().stop();
                    act(action_, target_);
                } else if (!walking) {
                    const double limit = pickup ? kTalkStart : kUseRange;
                    if (hero_distance(o->x, o->y) <= limit || d <= limit)
                        act(action_, target_);
                    else if (!continue_walk())
                        action_ = ActionKind::None;
                }
            }
        }
    }
    // Gespräch endet, wenn die beiden weiter als 1.500 auseinander stehen oder die Kreatur fort ist.
    if (window_.open && window_.speaker) {
        const game::Creature* c = creature(window_.speaker);
        if (!c || hero_distance(c->x, c->y) > kTalkEnd) window_.open = false;
    }
    // Popups und Gespräche, die Skripte verlangt haben, sobald kein Fenster offen ist.
    while (!window_.open && !popups_.empty()) {
        const std::string name = popups_.front();
        popups_.pop_front();
        popup_now(name);
    }
    while (!window_.open && !talks_.empty()) {
        const uint32_t id = talks_.front();
        talks_.pop_front();
        if (game::Creature* c = creature(id)) {
            if (!walk_near(c->x, c->y, c->floor) || hero_distance(c->x, c->y) <= kTalkStart)
                talk_now(id);
            else {
                action_ = ActionKind::Talk;
                target_ = id;
            }
        }
    }
    check_trade();
    check_smith();
    check_master();
    check_horse();
    show_count_notices();
    for (const game::GivenItem& g : s_.host().take_given_items()) receive(g);
    // Gold der Skripte (AddGold) an die Ablage.
    const int64_t gold = s_.host().gold();
    if (gold != last_gold_) {
        sink_->take_gold(gold - last_gold_);
        last_gold_ = gold;
    }
    // Meldungen laufen ab.
    while (!info_.empty() && info_.front().until < s_.time()) info_.pop_front();
    sync_timer_ -= dt;
    if (sync_timer_ <= 0) {
        sync_timer_ = 0.5;
        sync_poses();
    }
}

bool Interaction::compass_target(double& ux, double& uy) const {
    const QuestRecord* main = journal_.find(journal_.active_main());
    if (!main)  // Stände ohne aktive Quest: die neueste
        for (const QuestRecord* q : journal_.accepted())
            if (q->main_quest()) main = q;
    if (!main || main->state != QuestState::Open) return false;
    if (main->goal.cell) {
        ux = game::cell_center_units(main->goal.x);
        uy = game::cell_center_units(main->goal.y);
        return true;
    }
    if (main->goal.object.empty()) return false;
    if (const game::Creature* c = s_.population().find_creature(main->goal.object)) {
        ux = c->x;
        uy = c->y;
        return true;
    }
    return false;
}

}  // namespace sacred::interact
