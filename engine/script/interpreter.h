#pragma once
// Interpreter-Kern für NetScript: Ablauf (Funktionen über Vectoren, Bedingungen, Blöcke, Ende, Neustart),
// Variablen, Questzustand und die Tabellen DefPos und Dialoge. Alles, was die Welt betrifft, geht an einen
// ScriptHost, den spätere Pakete (world, game, ui, audio) füllen. Ohne Windows-Header, ohne Fenster testbar.
//
// Ablaufmodell nach OpenSacred docs/re/netscript.md "Control flow" (Walker 0x475680, Funktionsläufer 0x46BA90),
// "Quests" (0x46DB20, 0x48F030, 0x48EE20, 0x46CBE0, 0x48E600), "Variables and groups" (0x49B840, 0x49C160,
// 0x49C930, 0x4987B0) und eigener Lesung der GOG-Exe für SetVar (0x49B2B0) und DecVar (0x49CEC0), siehe
// docs/module-script.md. Eigene Umsetzung, kein Code aus der Exe.
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "script/netscript.h"
#include "script/script_tree.h"

namespace sacred::script {

// Aufrufzusammenhang: laufende Funktion, ihre Quest, die sprechende oder auslösende Kreatur (0 = keine).
struct CallContext {
    int function = -1;      // Index in Vectoren, -1 für StartCode/QuestCode
    int32_t quest = -1;     // Questkennung der Funktion, -1 keine
    uint32_t creature = 0;  // vom Host vergebene Kennung
    int depth = 0;
};

// Eine aufgelöste Position. Zellen in Weltzellen, Ebene 0..16.
struct ScriptPosition {
    bool valid = false;
    std::string name;  // Name aus dem Datensatz (DefPos oder "CPOS:..."), leer bei einer Zelle
    bool from_defpos = false;
    bool world_point = false;  // Tag 20: Punkt in Welteinheiten statt Zelle
    int32_t x = 0, y = 0, layer = 0;
    int32_t radius = 0;  // DefPos: Zellen um den Ort, aus denen der Host würfelt (0x474528)
};

struct NpcSpawn {
    std::string name;                // 01: Kennung, meist "res:<n>"
    int32_t creature_type = -1;      // erstes 02: Kreaturtyp (= Slot in Items.pak)
    std::vector<int32_t> equipment;  // weitere 02
    ScriptPosition position;         // 04, sonst 20
    int32_t heading = -1;            // 03 in Grad, -1 ohne (Original würfelt rand() % 361)
    int32_t group = 0;               // 11
    std::string death_function;      // 05: läuft beim Tod der Kreatur (0x4827F4)
    std::string sight_function;      // 60: läuft, wenn sie den Helden zum ersten Mal sieht (0x482835)
    const Record* record = nullptr;  // alle übrigen Operanden (Marken, Dialog, Stufe ...)
};

struct ObjectSpawn {
    std::string name;          // 01
    int32_t object_type = -1;  // 02
    ScriptPosition position;   // 04
    ScriptPosition world;      // 20, wenn vorhanden
    int32_t heading = -1;      // 03
    std::string trigger;       // 29
    std::string contents;      // 41: Funktion, die den Inhalt füllt oder beim Aufheben läuft
    bool to_hero = false;      // 61 oder 62 ohne 8E außerhalb der Funktion 41: Gegenstand direkt an den Helden
    bool quest_item = false;   // 8E
    std::string queue_of;      // second 01: the creature in whose queue the object is made (anim mode, kind 11)
    const Record* record = nullptr;
};

enum class QuestEvent : uint8_t { Entered, Finished, Lost, Untriggered };

// Schnittstelle zur Welt. Alle Methoden rein virtuell, damit ein Host nichts vergisst; die Attrappe in
// tests/test_script.cpp zeigt eine Minimalumsetzung.
class ScriptHost {
public:
    virtual ~ScriptHost() = default;

    // Welt verändern
    virtual void create_npc(const NpcSpawn& spawn, const CallContext& ctx) = 0;
    virtual void create_object(const ObjectSpawn& spawn, const CallContext& ctx) = 0;
    virtual void remove_object(const std::string& name, const CallContext& ctx) = 0;                      // 55
    virtual void teleport(const std::string& who, const ScriptPosition& to, const CallContext& ctx) = 0;  // 46
    virtual void npc_goto(const std::string& who, const ScriptPosition& to, const CallContext& ctx) = 0;  // 72
    // GroupGoto (74): die Gruppe geht zu einem Ort, mit 7B (jump) steht sie gleich dort. Ohne Wirkung als Vorgabe.
    virtual void group_goto(int32_t group, const ScriptPosition& to, bool jump, const CallContext& ctx) {
        (void)group, (void)to, (void)jump, (void)ctx;
    }
    virtual void give_experience(int32_t amount, const CallContext& ctx) = 0;      // 17
    virtual void give_gold(int32_t amount, const CallContext& ctx) = 0;            // 18
    virtual void play_sound(const std::string& name, const CallContext& ctx) = 0;  // 104
    // 104 mit zweitem 01: true, wenn der Ton in der Warteschlange dieser Kreatur wartet (Anim-Modus).
    virtual bool queue_sound(const std::string& name, const std::string& who, const CallContext& ctx) {
        (void)name, (void)who, (void)ctx;
        return false;
    }
    // 22 with a second 01: true if the call waits in this creature's queue (anim mode, kind 12).
    virtual bool queue_call(const std::string& function, const std::string& who, const CallContext& ctx) {
        (void)function, (void)who, (void)ctx;
        return false;
    }
    virtual void set_start_position(int32_t x, int32_t y, int32_t layer) = 0;  // 45

    // Quests und Dialoge
    virtual void quest_log(int32_t quest, int32_t kind, const std::string& text_key) = 0;  // 53
    virtual void quest_event(int32_t quest, QuestEvent ev) = 0;
    virtual void dialog_text(const std::string& text_key, const CallContext& ctx) = 0;  // 26
    // Erweiterung Paket interact: Text (26) mit der Marke 7C, die anfügt statt zu ersetzen (OpenSacred
    // docs/re/netscript.md "The dialogue's run"). Vorgabe: dialog_text ohne die Marke, bestehende Hosts bleiben.
    virtual void dialog_text_append(const std::string& text_key, bool append, const CallContext& ctx) {
        (void)append;
        dialog_text(text_key, ctx);
    }
    virtual void dialog_button(const std::string& text_key, const std::string& function,
                               const CallContext& ctx) = 0;                         // 60
    virtual void open_dialog(const std::string& name, const CallContext& ctx) = 0;  // 95
    virtual void remove_dialog(const CallContext& ctx) = 0;                         // 44

    // Abfragen
    virtual bool group_is_dead(int32_t group) = 0;  // 24
    // 41: gilt das Questbit 1 << (selector - 1) der Kreatur? (OpenSacred: Questtabelle +0x31C, Flags +0x10)
    virtual bool block_selected(int selector, const CallContext& ctx) = 0;
    // Bedingungs-Tags, die keine Variablen sind (7D Kreaturklasse, 52, 8F, 47, 40 Gefolge, 3A Questgegenstand,
    // 48 mit LOC_RG-Namen ...).
    virtual bool test_condition(const Operand& op, const CallContext& ctx) = 0;
    virtual bool network_game() = 0;  // 91, A0
    // "CPOS:hero" und "CPOS:RES:<n>": Zelle und Ebene einer Kreatur (0x474222). false, wenn es sie nicht gibt.
    virtual bool creature_position(const std::string& cpos, ScriptPosition& out) = 0;
    // Zufallszahl wie rand() der C-Bibliothek (0..32767), für RndVar.
    virtual int32_t random() = 0;

    // Alle übrigen Datensätze, die die Welt betreffen (Auslöser, Spawns, Zustände, Kompass, Musik ...).
    virtual void world_record(const Record& rec, const CallContext& ctx) = 0;
    // Ein Typ mit eigener Methode oben (oder ein Questbefehl) wurde ausgeführt: nur für die Zählung (docs/progress.md).
    virtual void typed_done(uint16_t op) { (void)op; }
};

// Questflags wie im Original (+0x120 des Questeintrags, docs/re/netscript.md "Quests").
enum QuestFlag : uint32_t { kQuestSetUp = 1, kQuestFinished = 2, kQuestEntered = 4, kQuestSettingUp = 8 };

struct ScriptVariable {
    std::string name;  // höchstens 31 Zeichen
    int32_t value = 0;
};

struct InterpreterStats {
    uint64_t records = 0;  // ausgeführte Datensätze
    uint64_t per_op[256] = {};
    uint64_t unknown_ops = 0;       // Typen über 140
    uint64_t no_case = 0;           // Typen ohne Fall im Original, übersprungen
    uint64_t host_records = 0;      // an world_record übergeben
    uint64_t host_conditions = 0;   // Bedingungstags an test_condition übergeben
    uint64_t open_if = 0;           // IF/ELSEIF ohne Ende
    uint64_t step_limit = 0;        // Läufe, die am Schrittlimit abbrachen
    uint64_t depth_limit = 0;       // Aufrufe über der Tiefengrenze
    uint64_t refused = 0;           // abgelehnte Funktionen (dynamische Quests, erledigt, Quest nicht eingerichtet)
    uint64_t missing_function = 0;  // CallFunktion auf einen unbekannten Namen
    std::map<uint16_t, uint64_t> unknown_detail;
};

class Interpreter {
public:
    Interpreter(const ScriptTree& tree, ScriptHost& host);

    // Startskript (StartCode.bin), danach QuestCode.bin, beide als Strom wie eine Funktion.
    void run_start_script();
    // Funktion nach Index; true, wenn sie bis zu ihrem Ende lief (0x46BA90).
    bool run_function(int index, const CallContext& caller = {});
    bool run_function(const std::string& name, const CallContext& caller = {});
    // Einen beliebigen Strom ausführen (z. B. einen Ausschnitt), ctx.function sollte -1 sein.
    bool run_stream(ByteView code, const CallContext& ctx);

    // Quests
    void set_up_quest(int32_t id, const CallContext& ctx = {});
    void trigger_quest(int32_t id, const CallContext& ctx = {});
    void end_quest(int32_t id, bool lost, const CallContext& ctx = {});
    void untrigger_quest(int32_t id);
    uint32_t quest_flags(int32_t id) const;

    // Variablen (Name ohne Rücksicht auf Groß- und Kleinschreibung)
    bool get_var(const std::string& name, int32_t& value) const;
    void set_var(const std::string& name, int32_t value);
    const std::vector<ScriptVariable>& variables() const { return vars_; }
    // Ersetzt "+Var(NAME)" durch den Wert der Variable (ConstructVar 0x460720).
    std::string expand(const std::string& s) const;
    // Zahl eines Operanden: Wert, oder bei Namen (0B mit 0xFFED2979, 9F, 1F) der Wert der Variable.
    int32_t number(const Operand& op) const;
    // Position eines Operanden 04/0C/0D/3C/20.
    ScriptPosition position(const Operand& op);

    // Tabellen
    struct DefPosEntry {
        std::string name;
        int32_t v[4] = {0, 0, 0, 0};  // x, y, Radius, Ebene
        int count = 0;
        std::string alias;  // Form "01 01": zweiter Name (Bedeutung vermutet)
    };
    const std::vector<DefPosEntry>& defpos() const { return defpos_; }
    const DefPosEntry* find_defpos(const std::string& name) const;
    const std::vector<std::vector<uint8_t>>& dialogs() const { return dialogs_; }
    // Pools (AddPoolPos 108, AddPoolRgn 112; pools.cpp): im Original Einträge der Art 2 (Ort) und 3 (Fläche) in
    // derselben Liste wie DefPos. Spielstand: eigener Abschnitt (game/script_world.h), nicht Teil von StateSnapshot.
    struct PoolEntry {
        int32_t kind = 2;
        std::string name;
        int32_t v[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    };
    const std::vector<PoolEntry>& pools() const { return pools_; }
    void set_pools(std::vector<PoolEntry> p) { pools_ = std::move(p); }
    bool function_done(int index) const;

    // Spielstand (game/savegame.h): Variablen, Questflags, erledigte Funktionen, DefPos- und Dialogtabelle. Das
    // Zurückspielen führt keine Skripte aus. Die Zahl der Quests und Funktionen muss zum Skriptbaum passen.
    struct StateSnapshot {
        std::vector<ScriptVariable> vars;
        std::vector<uint32_t> quest_flags;
        std::vector<uint8_t> done;
        std::vector<DefPosEntry> defpos;
        std::vector<std::vector<uint8_t>> dialogs;
    };
    StateSnapshot snapshot() const;
    // false und nichts geändert, wenn Quest- oder Funktionszahl nicht zum Skriptbaum passen.
    bool restore(StateSnapshot s);
    size_t quest_count() const { return quest_flags_.size(); }
    size_t function_count() const { return done_.size(); }

    const InterpreterStats& stats() const { return stats_; }
    void set_step_limit(uint64_t n) { step_limit_ = n; }

private:
    enum class Step : uint8_t { Stop = 0, Continue = 1, Done = 2, Restart = 3 };
    struct Frame {
        ByteView code;
        size_t cursor = 0;
        bool skip = false;  // 41-Block überspringt bis 42
        CallContext ctx;
    };

    bool walk(ByteView code, const CallContext& ctx);
    Step step(Frame& f, const Record& r);
    bool condition(const Record& r, const CallContext& ctx);
    Step if_false(Frame& f);
    Step elseif_reached(Frame& f);
    Step skip_after_else(Frame& f);
    bool refuse_name(const std::string& name) const;
    int quest_index(int32_t id) const;
    int section_function(int32_t id, const char* prefix) const;

    void op_set_var(const Record& r);
    void op_set_var_bit(const Record& r, const CallContext& ctx);
    void op_unset_var_bit(const Record& r, const CallContext& ctx);
    void op_inc_dec_var(const Record& r, bool dec);
    void op_rnd_var(const Record& r);
    void op_defpos(const Record& r);
    // Poolbefehle 108, 109, 112, 113, 133 (pools.cpp); true, wenn der Datensatz etwas geändert hat.
    bool op_pool(const Record& r);
    // DefPos-Eintrag dieses Namens mit zwei Nullen, neu oder geleert (Ziel eines Pools).
    DefPosEntry& pool_target(const std::string& name);
    void op_end_quests(const Record& r, bool lost, const CallContext& ctx);
    void op_create_npc(const Record& r, const CallContext& ctx);
    void op_create_obj(const Record& r, const CallContext& ctx);
    bool host_typed(const Record& r, const CallContext& ctx);

    ScriptVariable* find_var(const std::string& name);
    const ScriptVariable* find_var(const std::string& name) const;
    void add_var(const std::string& name, int32_t value);

    const ScriptTree& tree_;
    ScriptHost& host_;
    std::vector<ScriptVariable> vars_;
    std::unordered_map<std::string, size_t> var_index_;     // kleingeschriebener Name -> Index
    std::unordered_map<std::string, size_t> defpos_index_;  // kleingeschriebener Name -> Index
    std::vector<uint32_t> quest_flags_;                     // parallel zu Vectoren::quests
    std::unordered_map<int32_t, int> quest_by_id_;
    std::vector<uint8_t> done_;  // je Funktion: erledigt (+0x50)
    std::vector<DefPosEntry> defpos_;
    std::vector<PoolEntry> pools_;
    std::vector<std::vector<uint8_t>> dialogs_;  // 80-Byte-Einträge, Index 0 doppelt (OpenSacred "Quests")
    InterpreterStats stats_;
    uint64_t step_limit_ = 2000000;
    uint64_t steps_in_run_ = 0;
    int top_depth_ = 0;
};

constexpr int kMaxCallDepth = 32;

}  // namespace sacred::script
