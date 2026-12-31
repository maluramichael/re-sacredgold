// NetScript gegen die echten Spieldaten (GOG 2.28) und mit selbst gebautem Bytecode.
// Erwartete Zahlen aus OpenSacred docs/02-data-formats.md §7 und docs/re/netscript.md, hier nachgeprüft.
// Keine Spieltexte: die Fälle prüfen Zahlen, Typen und Zustände, keine Textinhalte.
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "script/disasm.h"
#include "script/interpreter.h"
#include "script/netscript.h"
#include "script/opcodes.h"
#include "script/script_tree.h"

using namespace sacred;
using namespace sacred::script;
using sacred::test::check;

namespace {

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

// Art eines Verzeichnisses nach OpenSacred docs/02 §7.2.
enum class TreeKind { Ancaria, Underworld, Multiplayer };
TreeKind kind_of(const std::string& rel) {
    if (rel.find("Addon/NetScript") != std::string::npos && rel.find("Camp") == std::string::npos)
        return TreeKind::Multiplayer;
    if (rel == "bin/NetScript") return TreeKind::Multiplayer;
    if (rel.find("Addon/") != std::string::npos) return TreeKind::Underworld;
    return TreeKind::Ancaria;
}

std::string dir_of(const std::string& game_dir, const std::string& rel) {
    std::string d = rel;
    d = re::native_path(d);
    return path_join(game_dir, d);
}

// ---------------------------------------------------------------------------------------------------------------
// Bytecode von Hand bauen

class Rec {
public:
    explicit Rec(uint16_t op) : op_(op) {}
    Rec& marker(uint8_t tag) {
        b_.push_back(tag);
        return *this;
    }
    Rec& str(uint8_t tag, const char* s) {
        b_.push_back(tag);
        b_.insert(b_.end(), s, s + std::strlen(s) + 1);
        return *this;
    }
    Rec& i32(uint8_t tag, int32_t v) {
        b_.push_back(tag);
        put(v);
        return *this;
    }
    Rec& expr(uint8_t tag, int32_t v, const char* name) {
        b_.push_back(tag);
        put(v);
        b_.insert(b_.end(), name, name + std::strlen(name) + 1);
        return *this;
    }
    Rec& u16_body(uint16_t v) {
        b_.push_back(uint8_t(v & 0xFF));
        b_.push_back(uint8_t(v >> 8));
        return *this;
    }
    void emit(std::vector<uint8_t>& out) const {
        const uint16_t len = uint16_t(b_.size() + 4);
        out.push_back(uint8_t(op_ & 0xFF));
        out.push_back(uint8_t(op_ >> 8));
        out.push_back(uint8_t(len & 0xFF));
        out.push_back(uint8_t(len >> 8));
        out.insert(out.end(), b_.begin(), b_.end());
    }

private:
    void put(int32_t v) {
        for (int i = 0; i < 4; ++i) b_.push_back(uint8_t((uint32_t(v) >> (8 * i)) & 0xFF));
    }
    uint16_t op_;
    std::vector<uint8_t> b_;
};

std::vector<uint8_t> code(std::initializer_list<Rec> recs) {
    std::vector<uint8_t> out;
    for (const Rec& r : recs) r.emit(out);
    return out;
}

void put_u32(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(uint8_t((x >> (8 * i)) & 0xFF));
}
void put_name(std::vector<uint8_t>& v, const std::string& s) {
    for (size_t i = 0; i < 64; ++i) v.push_back(i < s.size() ? uint8_t(s[i]) : 0);
}

struct FnDef {
    std::string name;
    std::vector<uint8_t> code;
    int32_t quest;
};

// Baut FunkCode und Vectoren: Funktion 0 leer, danach die gegebenen; Quests mit ihren Kennungen.
ScriptTree make_tree(const std::vector<FnDef>& fns, const std::vector<uint32_t>& quests,
                     std::vector<uint8_t> start = {}) {
    std::vector<uint8_t> funk, vec;
    put_u32(vec, uint32_t(fns.size() + 1));
    put_name(vec, "");
    for (int i = 0; i < 5; ++i) put_u32(vec, 0);
    for (const FnDef& f : fns) {
        put_name(vec, f.name);
        put_u32(vec, uint32_t(funk.size()));
        put_u32(vec, uint32_t(f.code.size()));
        put_u32(vec, uint32_t(f.quest));
        put_u32(vec, 0);
        put_u32(vec, 0);
        funk.insert(funk.end(), f.code.begin(), f.code.end());
    }
    put_u32(vec, uint32_t(quests.size() + 1));
    for (size_t q = 0; q <= quests.size(); ++q) {
        put_u32(vec, q == 0 ? 0 : quests[q - 1]);
        put_name(vec, q == 0 ? "" : "Q" + std::to_string(quests[q - 1]));
        for (int i = 0; i < 192 / 4; ++i) put_u32(vec, 0);
        for (int i = 0; i < 8; ++i) put_u32(vec, 0);
    }
    put_u32(vec, 0);  // keine Regionen
    return ScriptTree::from_memory("synthetisch", std::move(funk), std::move(vec), std::move(start));
}

// ---------------------------------------------------------------------------------------------------------------
// Host-Attrappe: zählt Aufrufe, merkt sich ein paar Ergebnisse, beantwortet Abfragen fest.

class MockHost : public ScriptHost {
public:
    std::map<std::string, int> calls;
    std::vector<int32_t> npc_types;
    std::vector<std::pair<int32_t, int32_t>> gotos;
    std::vector<std::pair<int32_t, QuestEvent>> quest_events;
    int start_x = -1, start_y = -1, start_layer = -1;
    int unresolved_positions = 0;
    std::map<uint8_t, int> condition_tags;
    std::map<uint16_t, int> world_ops;
    bool answer_conditions = false;
    bool answer_blocks = false;
    bool groups_dead = true;
    uint32_t seed = 12345;

    void create_npc(const NpcSpawn& s, const CallContext&) override {
        ++calls["create_npc"];
        npc_types.push_back(s.creature_type);
        if (s.record && s.record->find(0x04) && !s.position.valid) ++unresolved_positions;
    }
    void create_object(const ObjectSpawn&, const CallContext&) override { ++calls["create_object"]; }
    void remove_object(const std::string&, const CallContext&) override { ++calls["remove_object"]; }
    void teleport(const std::string&, const ScriptPosition&, const CallContext&) override { ++calls["teleport"]; }
    void npc_goto(const std::string&, const ScriptPosition& p, const CallContext&) override {
        ++calls["npc_goto"];
        if (p.valid) gotos.emplace_back(p.x, p.y);
    }
    void give_experience(int32_t, const CallContext&) override { ++calls["give_experience"]; }
    void give_gold(int32_t, const CallContext&) override { ++calls["give_gold"]; }
    void play_sound(const std::string&, const CallContext&) override { ++calls["play_sound"]; }
    void set_start_position(int32_t x, int32_t y, int32_t layer) override {
        ++calls["set_start_position"];
        start_x = x;
        start_y = y;
        start_layer = layer;
    }
    void quest_log(int32_t, int32_t, const std::string&) override { ++calls["quest_log"]; }
    void quest_event(int32_t quest, QuestEvent ev) override { quest_events.emplace_back(quest, ev); }
    void dialog_text(const std::string&, const CallContext&) override { ++calls["dialog_text"]; }
    void dialog_button(const std::string&, const std::string&, const CallContext&) override {
        ++calls["dialog_button"];
    }
    void open_dialog(const std::string&, const CallContext&) override { ++calls["open_dialog"]; }
    void remove_dialog(const CallContext&) override { ++calls["remove_dialog"]; }
    bool group_is_dead(int32_t) override { return groups_dead; }
    bool block_selected(int selector, const CallContext&) override {
        ++calls["block_selected"];
        return answer_blocks || selector == 1;
    }
    bool test_condition(const Operand& op, const CallContext&) override {
        ++condition_tags[op.tag];
        return answer_conditions;
    }
    bool network_game() override { return false; }
    bool creature_position(const std::string&, ScriptPosition& out) override {
        out.x = 100;
        out.y = 200;
        return true;
    }
    int32_t random() override {
        seed = seed * 1103515245u + 12345u;
        return int32_t((seed >> 16) & 0x7FFF);
    }
    void world_record(const Record& r, const CallContext&) override {
        ++calls["world_record"];
        ++world_ops[r.op];
    }
};

int32_t var(const Interpreter& it, const char* name, int32_t def = -999) {
    int32_t v = def;
    it.get_var(name, v);
    return v;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Ohne Spieldaten: Ablauf und Variablen an selbst gebautem Bytecode

SACRED_TEST(script_flow_synthetic) {
    // IF/ELSEIF/ELSE nach docs/re/netscript.md "Control flow"
    const auto branch = [](int32_t a) {
        const std::vector<uint8_t> c = code({
            Rec(67).str(0x01, "a").i32(0x0B, a),
            Rec(58).expr(0x48, 1, "a"),
            Rec(67).str(0x01, "r").i32(0x0B, 1),
            Rec(66).expr(0x48, 2, "a"),
            Rec(67).str(0x01, "r").i32(0x0B, 2),
            Rec(59),
            Rec(67).str(0x01, "r").i32(0x0B, 3),
            Rec(67).str(0x01, "after").i32(0x0B, 1),
        });
        ScriptTree t = make_tree({}, {}, c);
        MockHost h;
        Interpreter it(t, h);
        it.run_start_script();
        return std::make_pair(var(it, "r"), var(it, "after"));
    };
    check(branch(1) == std::make_pair(1, 1),
          "IF wahr: Zweig läuft, ELSEIF im Fluss springt hinter ELSE und einen Datensatz");
    check(branch(2) == std::make_pair(2, 1), "IF falsch, ELSEIF wahr: sein Zweig, dann hinter ELSE");
    check(branch(5) == std::make_pair(3, 1), "IF und ELSEIF falsch: der eine Datensatz nach ELSE");

    // Variablen: IncVar behält den alten Wert bei Überlauf, DecVar nicht unter 0 und legt mit dem Betrag an,
    // SetVar mit zweitem Namen kopiert, Bits setzen und löschen, Vergleiche 6D/6E, Bit-Tests 49/4A.
    const std::vector<uint8_t> c = code({
        Rec(67).str(0x01, "big").i32(0x0B, 0x7FFFFFF0),
        Rec(75).str(0x01, "big").i32(0x0B, 100),
        Rec(76).str(0x01, "neu").i32(0x0B, 7),
        Rec(67).str(0x01, "z").i32(0x0B, 3),
        Rec(76).str(0x01, "z").i32(0x0B, 10),
        Rec(67).str(0x01, "kopie").str(0x01, "neu"),
        Rec(68).str(0x01, "bits").i32(0x0B, 0).i32(0x0B, 3).i32(0x0B, 35),
        Rec(69).str(0x01, "bits").i32(0x0B, 0),
        Rec(58).expr(0x49, 3, "bits").expr(0x4A, 0, "bits").expr(0x6D, 6, "kopie").expr(0x6E, 8, "kopie"),
        Rec(67).str(0x01, "ok").i32(0x0B, 1),
        Rec(59),
        Rec(67).str(0x01, "ok").i32(0x0B, 2),
        Rec(105).str(0x01, "wurf").i32(0x0B, 5).i32(0x0B, 9),
        Rec(200),
    });
    ScriptTree t = make_tree({}, {}, c);
    MockHost h;
    Interpreter it(t, h);
    it.run_start_script();
    check(var(it, "big") == 0x7FFFFFF0, "IncVar: kleinere Summe (Überlauf) behält den alten Wert");
    check(var(it, "neu") == 7, "DecVar auf fehlende Variable legt sie mit dem Betrag an (0x49CEC0)");
    check(var(it, "z") == 0, "DecVar bleibt bei 0 stehen");
    check(var(it, "kopie") == 7, "SetVar mit zweitem 01 übernimmt den Wert jener Variable (0x49B2B0)");
    check(var(it, "bits") == 8, "SetVarBit 0, 3, 35 (mod 32) und UnsetVarBit 0 ergeben 8");
    check(var(it, "ok") == 1, "IF mit mehreren Tags: alle gelten");
    const int32_t w = var(it, "wurf");
    check(w >= 5 && w <= 9, "RndVar liegt in [tief, hoch]");
    check(it.stats().unknown_ops == 1, "unbekannter Typ 200 wird gezählt und übersprungen");
}

SACRED_TEST(script_calls_quests_synthetic) {
    // Funktionen über Vectoren, +Var()-Ersetzung, DeleteFunktionBlock, Quests mit ihren Abschnitten.
    std::vector<FnDef> fns = {
        {"ziel_2", code({Rec(75).str(0x01, "treffer").i32(0x0B, 1)}), -1},
        {"einmal", code({Rec(75).str(0x01, "einmal").i32(0x0B, 1), Rec(14)}), -1},
        {"QIS_Trigger7", {}, 7},
        {"QIS_OnSetUp7", code({Rec(67).str(0x01, "setup7").i32(0x0B, 1)}), 7},
        {"QIS_OnEnter7",
         code({Rec(67).str(0x01, "enter7").i32(0x0B, 1), Rec(53).i32(0x0B, 7).i32(0x0B, 0).str(0x01, "k")}), 7},
        {"QIS_OnExit7", code({Rec(67).str(0x01, "exit7").i32(0x0B, 1)}), 7},
        {"beende7", code({Rec(15)}), 7},
        {"block",
         code({Rec(41).u16_body(2), Rec(67).str(0x01, "b2").i32(0x0B, 1), Rec(42), Rec(41).u16_body(1),
               Rec(67).str(0x01, "b1").i32(0x0B, 1), Rec(42)}),
         -1},
        {"neustart",
         code({Rec(75).str(0x01, "runden").i32(0x0B, 1), Rec(58).expr(0x6E, 3, "runden"), Rec(111), Rec(59), Rec(62)}),
         -1},
    };
    const std::vector<uint8_t> start = code({
        Rec(67).str(0x01, "nr").i32(0x0B, 2),
        Rec(22).str(0x01, "ziel_+Var(nr)"),
        Rec(22).str(0x01, "einmal"),
        Rec(22).str(0x01, "einmal"),
        Rec(22).str(0x01, "beende7"),  // Quest noch nicht eingerichtet: abgelehnt
        Rec(21).i32(0x0B, 7),
        Rec(20).i32(0x0B, 7),
        Rec(22).str(0x01, "beende7"),
        Rec(22).str(0x01, "block"),
        Rec(22).str(0x01, "neustart"),
        Rec(22).str(0x01, "gibtsnicht"),
    });
    ScriptTree t = make_tree(fns, {7}, start);
    MockHost h;
    Interpreter it(t, h);
    it.run_start_script();
    check(var(it, "treffer") == 1, "CallFunktion mit +Var(nr) ruft ziel_2");
    check(var(it, "einmal") == 1, "DeleteFunktionBlock ohne Operand: die Funktion läuft nur einmal");
    check(var(it, "setup7") == 1 && var(it, "enter7") == 1 && var(it, "exit7") == 1,
          "SetUpQuest, TriggerQuest und ExitQuest ohne Operand führen OnSetUp, OnEnter, OnExit aus");
    check(it.quest_flags(7) == (kQuestSetUp | kQuestEntered | kQuestFinished), "Questflags 1|4|2");
    check(h.calls["quest_log"] == 1 && h.quest_events.size() == 2, "Logbuchzeile und zwei Questereignisse");
    check(var(it, "b1") == 1 && var(it, "b2") == -999, "Block 41/42: nur der gewählte Block läuft");
    check(var(it, "runden") == 3, "ToBegin startet die Funktion neu, bis die Bedingung nicht mehr gilt");
    check(it.stats().missing_function == 1 && it.stats().refused >= 2,
          "unbekannter Name und abgelehnte Funktionen werden gezählt");
}

// ---------------------------------------------------------------------------------------------------------------
// Gegen die Spieldaten

SACRED_TEST_DATA(script_parse_all) {
    const auto t0 = std::chrono::steady_clock::now();
    CodeScan total;
    uint64_t total_records = 0;
    uint32_t bad_rest = 0, bad_err = 0, bad_inexact = 0;
    uint32_t trunc_other = 0;
    std::map<TreeKind, std::vector<uint32_t>> funk_records, start_records;
    size_t dirs = 0, files = 0;
    for (const std::string& rel : script_directories()) {
        const std::string dir = dir_of(game_dir, rel);
        ++dirs;
        for (const char* name : {"FunkCode.bin", "StartCode.bin", "QuestCode.bin", "QuestPoolCode.bin"}) {
            const std::vector<uint8_t> data = read_file(path_join(dir, name));
            ++files;
            const CodeScan s = scan_code({data.data(), data.size()});
            total_records += s.records;
            for (int i = 0; i < 256; ++i) total.per_op[i] += s.per_op[i];
            total.truncated += s.truncated;
            if (s.rest) ++bad_rest;
            if (s.error_tags) ++bad_err;
            if (s.inexact) ++bad_inexact;
            trunc_other += s.truncated - s.truncated_op50;
            if (std::strcmp(name, "FunkCode.bin") == 0) funk_records[kind_of(rel)].push_back(s.records);
            if (std::strcmp(name, "StartCode.bin") == 0) start_records[kind_of(rel)].push_back(s.records);
            if (std::strcmp(name, "QuestPoolCode.bin") == 0 && !data.empty()) ++bad_rest;  // in allen 20 leer
        }
    }
    int types = 0;
    for (int i = 0; i < 256; ++i)
        if (total.per_op[i]) ++types;
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("     %zu Verzeichnisse, %zu Dateien, %llu Datensätze, %d Typen in %.1f s\n", dirs, files,
                static_cast<unsigned long long>(total_records), types, secs);
    check(dirs == 20 && bad_rest == 0, "alle 80 Code-Dateien ohne Rest gelesen, QuestPoolCode.bin überall leer");
    check(bad_err == 0 && bad_inexact == 0, "kein Fehler-Tag, Typ 40 immer 80 Byte, Typ 41 immer 2 Byte");
    check(total_records == 2203278, "2.203.278 Datensätze (OpenSacred docs/02 §7.1)");
    check(types == 113, "113 Typen kommen vor (docs/02 §7.3)");
    check(total.truncated == 11 && trunc_other == 0, "11 abgeschnittene Operanden, alle in Typ 50 (TriggerPatch)");
    // Zählungen je Typ über alle 20 Verzeichnisse (docs/re/netscript.md "Operand signatures", "Control flow")
    const std::pair<int, uint32_t> expect[] = {
        {115, 455240}, {100, 229960}, {8, 170401},  {51, 106180}, {1, 99560},   {50, 77586}, {67, 67037},  {48, 64890},
        {66, 60624},   {26, 51253},   {53, 51041},  {108, 45231}, {60, 40307},  {23, 38774}, {78, 37329},  {94, 35208},
        {3, 33167},    {58, 31463},   {59, 31256},  {62, 29734},  {22, 28551},  {63, 23606}, {114, 18120}, {86, 18082},
        {64, 17564},   {20, 16978},   {118, 16830}, {31, 16830},  {122, 16830}, {32, 16830}, {40, 16460},  {41, 4950},
        {42, 4950},    {43, 4981},    {24, 915},    {44, 566},    {14, 352},    {111, 1125}, {39, 12146},
    };
    int ok = 0;
    for (const auto& e : expect) {
        if (total.per_op[e.first] == e.second) {
            ++ok;
        } else {
            std::printf("     Typ %d (%s): %u statt %u\n", e.first, opcode_name(uint16_t(e.first)),
                        total.per_op[e.first], e.second);
        }
    }
    check(ok == int(sizeof(expect) / sizeof(expect[0])),
          fmt("Zählung je Typ stimmt mit OpenSacred für %d von %zu Typen", ok, sizeof(expect) / sizeof(expect[0])));
    // Jeder vorkommende Typ hat einen Namen und liegt in der Sprungtabelle; keiner ohne Fall außer 42 und 62.
    int unnamed = 0, nocase = 0;
    for (int i = 0; i < 256; ++i) {
        if (!total.per_op[i]) continue;
        if (i > 140) ++unnamed;
        if (!original_has_case(uint16_t(i)) && i != 42 && i != 62) ++nocase;
    }
    check(unnamed == 0 && nocase == 0, "alle Typen bis 140, ohne Fall im Original kommen nur 42 und 62 vor");
    // Datensätze je Baumart (docs/02 §7.2)
    const auto range = [](const std::vector<uint32_t>& v) {
        return std::make_pair(*std::min_element(v.begin(), v.end()), *std::max_element(v.begin(), v.end()));
    };
    check(range(funk_records[TreeKind::Ancaria]) == std::make_pair(124931u, 125236u) &&
              range(start_records[TreeKind::Ancaria]) == std::make_pair(15408u, 15494u),
          "Ancaria-Bäume: FunkCode 124.931-125.236, StartCode 15.408-15.494 Datensätze");
    check(range(funk_records[TreeKind::Underworld]) == std::make_pair(66969u, 66969u) &&
              range(start_records[TreeKind::Underworld]) == std::make_pair(16073u, 16073u),
          "Underworld-Bäume: FunkCode 66.969, StartCode 16.073 Datensätze");
    check(range(funk_records[TreeKind::Multiplayer]) == std::make_pair(78733u, 78733u) &&
              range(start_records[TreeKind::Multiplayer]) == std::make_pair(16962u, 16962u),
          "Mehrspieler-Bäume: FunkCode 78.733, StartCode 16.962 Datensätze");

    // Abdeckung: in einem Ancaria-Baum geben 45 Typen 95 %, 68 Typen 99 % der Datensätze (docs/02 §7.3).
    ScriptTree glad = ScriptTree::load_dir(dir_of(game_dir, "bin/TYPE_NPC_GLADIATOR"));
    std::vector<uint32_t> counts(256, 0);
    uint64_t n = 0;
    for (ByteView v : {glad.funk(), glad.start(), glad.quest()}) {
        const CodeScan s = scan_code(v);
        for (int i = 0; i < 256; ++i) counts[size_t(i)] += s.per_op[i];
        n += s.records;
    }
    std::sort(counts.rbegin(), counts.rend());
    uint64_t acc = 0;
    int n95 = 0, n99 = 0, used = 0;
    for (size_t i = 0; i < counts.size(); ++i) {
        if (counts[i]) ++used;
        acc += counts[i];
        if (!n95 && acc * 100 >= n * 95) n95 = int(i + 1);
        if (!n99 && acc * 100 >= n * 99) n99 = int(i + 1);
    }
    check(used == 112 && n95 == 45 && n99 == 68,
          fmt("Gladiator-Baum: %d Typen, 95 %% mit %d, 99 %% mit %d Typen", used, n95, n99));
}

SACRED_TEST_DATA(script_vectoren) {
    size_t ok_dirs = 0;
    uint64_t dialog_ok = 0, dialog_all = 0;
    for (const std::string& rel : script_directories()) {
        ScriptTree t = ScriptTree::load_dir(dir_of(game_dir, rel));
        const Vectoren& v = t.vectoren();
        const TreeKind k = kind_of(rel);
        // Funktionsblöcke lückenlos ab 0, decken FunkCode genau ab, jeder Block an Datensatzgrenzen.
        int64_t pos = 0;
        size_t gaps = 0, bad_blocks = 0, bad_quest = 0;
        for (size_t i = 0; i < v.functions.size(); ++i) {
            const FunctionBlock& f = v.functions[i];
            if (f.offset != pos || f.reserved != 0) ++gaps;
            pos = int64_t(f.offset) + f.length;
            if (i > 0) {
                const ByteView c = t.function_code(int(i));
                if (for_each_record(c, [](const Record&) {}) != c.size) ++bad_blocks;
            }
            if (i > 0 && f.quest != -1 && v.find_quest(uint32_t(f.quest)) < 0) ++bad_quest;
        }
        const bool first_empty = !v.functions.empty() && v.functions[0].name.empty() && v.functions[0].length == 0;
        const size_t want_fn = k == TreeKind::Ancaria ? 23520 : k == TreeKind::Underworld ? 17208 : 18769;
        const size_t want_q = k == TreeKind::Ancaria ? 603 : k == TreeKind::Underworld ? 190 : 286;
        const size_t want_rg = k == TreeKind::Ancaria ? 22 : 0;
        // Gladiator und NetScriptCamp sind die vollen Ancaria-Bäume (23.520 Funktionen, 603 Quests); die anderen
        // sieben Klassen haben 23.478-23.495 Funktionen und 601-602 Quests (belegt 05.12.2026).
        const bool count_ok = k == TreeKind::Ancaria ? v.functions.size() <= want_fn && v.functions.size() >= 23478 &&
                                                           v.quests.size() <= want_q && v.quests.size() >= 601
                                                     : v.functions.size() == want_fn && v.quests.size() == want_q;
        // Questabschnitte: values[2..6] = Index der ersten Funktion "QIS_<Abschnitt><n>", 0 wenn es keine gibt.
        size_t sec_bad = 0, sec_all = 0, zero_bad = 0;
        static const char* kSec[5] = {"QIS_Trigger", "QIS_OnEnter", "QIS_OnSetUp", "QIS_OnExit", "QIS_OnLose"};
        for (size_t qi = 1; qi < v.quests.size(); ++qi) {
            const QuestEntry& q = v.quests[qi];
            if (!q.zero_ok) ++zero_bad;
            for (int s = 0; s < 5; ++s) {
                const int idx = v.find_function(kSec[s] + std::to_string(q.id));
                const int32_t val = q.values[2 + s];
                ++sec_all;
                if (val != (idx < 0 ? 0 : idx)) ++sec_bad;
            }
        }
        // Datensatz 40: Funktionsindex zeigt auf "Dialog:<name>" (eigene Probe 05.12.2026).
        for (ByteView c : {t.start(), t.funk()}) {
            for_each_record(c, [&](const Record& r) {
                if (r.op != kOpDialogEntry) return;
                ++dialog_all;
                const int32_t fn = r.body.read<int32_t>(68);
                if (r.body.read<int32_t>(0) == -1 && r.body.read<int32_t>(76) == 0 && fn > 0 &&
                    size_t(fn) < v.functions.size() &&
                    iequals(v.functions[size_t(fn)].name, "Dialog:" + r.body.read_string(4, 64)))
                    ++dialog_ok;
            });
        }
        const bool good = v.rest == 0 && gaps == 0 && pos == int64_t(t.funk().size) && bad_blocks == 0 &&
                          bad_quest == 0 && first_empty && count_ok && v.regions.size() == want_rg && zero_bad == 0 &&
                          sec_bad <= 1;
        if (good) {
            ++ok_dirs;
        } else {
            std::printf(
                "     %s: Rest %zu, Lücken %zu, Ende %lld/%zu, Blöcke %zu, Quest %zu, %zu Funktionen, %zu Quests,"
                " %zu Regionen, Abschnitte %zu/%zu falsch\n",
                rel.c_str(), v.rest, gaps, static_cast<long long>(pos), t.funk().size, bad_blocks, bad_quest,
                v.functions.size(), v.quests.size(), v.regions.size(), sec_bad, sec_all);
        }
    }
    check(ok_dirs == 20,
          "Vectoren.bin in allen 20 Verzeichnissen: Rest 0, Blöcke lückenlos über FunkCode, an Datensatzgrenzen, "
          "Quests der Blöcke vorhanden, Abschnittsindizes wie die Namenssuche (höchstens eine Abweichung)");
    check(dialog_all == 16460 && dialog_ok == dialog_all,
          fmt("Datensatz 40 (%llu): Funktionsindex zeigt immer auf \"Dialog:<Name>\"",
              static_cast<unsigned long long>(dialog_all)));
}

SACRED_TEST_DATA(script_defpos) {
    size_t ok = 0;
    for (const std::string& rel : script_directories()) {
        const std::vector<uint8_t> data = read_file(path_join(dir_of(game_dir, rel), "DefPos.bin"));
        const DefPosFile f = parse_defpos({data.data(), data.size()});
        bool pad = true;
        for (const auto& p : f.positions)
            if (!p.padding_ok) pad = false;
        // Underworld: 618 Dialogeinträge je Baum, die Tabelle wuchs je Neuaufbau um eine Kopie (docs/02 §7.1)
        const bool uw_ok =
            kind_of(rel) != TreeKind::Underworld || (f.dialog_entries.size() % 618 == 1 && f.dialog_entries.size() > 1);
        if (!f.client_cache && f.rest == 0 && pad && uw_ok && !f.positions.empty()) ++ok;
    }
    check(ok == 20, "DefPos.bin: 20 Dateien ohne Kennung 0x4D2, ohne Rest, Füllbytes 0xCC, Underworld 1 + 618 k");
}

SACRED_TEST_DATA(script_interpreter) {
    const auto t0 = std::chrono::steady_clock::now();
    uint64_t unknown = 0, step_limit = 0, records = 0, functions_run = 0;
    for (const char* rel : {"bin/TYPE_NPC_SERAPHIM", "bin/Addon/TYPE_NPC_SERAPHIM", "bin/NetScript"}) {
        ScriptTree t = ScriptTree::load_dir(dir_of(game_dir, rel));
        MockHost h;
        Interpreter it(t, h);
        it.set_step_limit(20000);
        it.run_start_script();
        if (std::string(rel) == "bin/TYPE_NPC_SERAPHIM") {
            // OpenSacred docs/re/netscript.md "Quests": Startzelle (3236, 2511, 1); Quest 1 eingerichtet und
            // betreten, ihr OnEnter erzeugt Kreatur 679 und schickt sie nach (3237, 2514).
            check(h.start_x == 3236 && h.start_y == 2511 && h.start_layer == 1,
                  "Seraphim: StartPosition (3236, 2511, 1)");
            check((it.quest_flags(1) & (kQuestSetUp | kQuestEntered)) == (kQuestSetUp | kQuestEntered),
                  "Seraphim: Startskript richtet Quest 1 ein und betritt sie");
            const bool novice = std::find(h.npc_types.begin(), h.npc_types.end(), 679) != h.npc_types.end();
            const bool walk = std::find(h.gotos.begin(), h.gotos.end(), std::make_pair(3237, 2514)) != h.gotos.end();
            check(novice && walk, "Seraphim: QIS_OnEnter1 erzeugt Kreatur 679 und schickt sie nach (3237, 2514)");
            check(h.unresolved_positions == 0,
                  fmt("Seraphim: alle %d CreateNPC-Positionen des Startskripts aufgelöst", h.calls["create_npc"]));
            std::printf(
                "     Seraphim-Start: %d Kreaturen, %d Objekte, %zu Variablen, %zu DefPos, %zu Dialoge, "
                "%llu Datensätze\n",
                h.calls["create_npc"], h.calls["create_object"], it.variables().size(), it.defpos().size(),
                it.dialogs().size(), static_cast<unsigned long long>(it.stats().records));
        }
        // Alle Quests einrichten und betreten, dann jeden Funktionsblock einmal ausführen (die Attrappe beantwortet
        // Weltbedingungen mit "falsch", Gruppen gelten als tot).
        const Vectoren& v = t.vectoren();
        for (size_t qi = 1; qi < v.quests.size(); ++qi) {
            it.set_up_quest(int32_t(v.quests[qi].id));
            it.trigger_quest(int32_t(v.quests[qi].id));
        }
        for (size_t i = 1; i < v.functions.size(); ++i)
            if (it.run_function(int(i))) ++functions_run;
        const InterpreterStats& s = it.stats();
        unknown += s.unknown_ops;
        step_limit += s.step_limit;
        records += s.records;
        std::printf(
            "     %s: %llu Datensätze, %llu an world_record, %llu Weltbedingungen, %llu ohne Fall, "
            "%llu offene IF, %llu Schrittlimit, %llu abgelehnt, %llu unbekannte Namen, %llu unbekannte Typen\n",
            rel, static_cast<unsigned long long>(s.records), static_cast<unsigned long long>(s.host_records),
            static_cast<unsigned long long>(s.host_conditions), static_cast<unsigned long long>(s.no_case),
            static_cast<unsigned long long>(s.open_if), static_cast<unsigned long long>(s.step_limit),
            static_cast<unsigned long long>(s.refused), static_cast<unsigned long long>(s.missing_function),
            static_cast<unsigned long long>(s.unknown_ops));
        for (const auto& u : s.unknown_detail)
            std::printf("       unbekannter Typ %u: %llu\n", u.first, static_cast<unsigned long long>(u.second));
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("     zusammen %llu Datensätze ausgeführt, %llu Funktionen bis zum Ende, %.1f s\n",
                static_cast<unsigned long long>(records), static_cast<unsigned long long>(functions_run), secs);
    check(unknown == 0, "Interpreter: kein unbekannter Typ in drei Bäumen (Start, alle Quests, alle Funktionsblöcke)");
    check(records > 100000, "Interpreter: mehr als 100.000 echte Datensätze ohne Absturz ausgeführt");
}

// Zusammenfassung für "sacred_test.exe <spiel> script_dump": je Verzeichnis die Größen, dazu ein Funktionsblock
// als Beispiel der lesbaren Ausgabe. Gibt Namen aus den Spieldaten nur auf die Konsole aus. Mit
// SACRED_SCRIPT_DUMP=<datei> zusätzlich jeder Funktionsblock aller Verzeichnisse in diese Datei (zum Durchsuchen, nie
// einchecken).
SACRED_TEST_DATA(script_dump) {
    std::ofstream file;
    if (const char* out = std::getenv("SACRED_SCRIPT_DUMP")) file.open(out, std::ios::binary);
    for (const std::string& rel : script_directories()) {
        ScriptTree t = ScriptTree::load_dir(dir_of(game_dir, rel));
        // Start and quest streams are not function blocks: the world bosses and their portals are only there.
        if (file.is_open())
            file << "== " << rel << " start\n"
                 << disassemble_stream(t.start()) << "== " << rel << " quest\n"
                 << disassemble_stream(t.quest());
        for (int i = 1; file.is_open() && i < int(t.vectoren().functions.size()); ++i)
            file << "== " << rel << "\n" << disassemble_function(t, i);
        const CodeScan f = scan_code(t.funk()), s = scan_code(t.start()), q = scan_code(t.quest());
        std::printf(
            "     %-28s Funk %7u Start %6u Quest %u | %5zu Funktionen, %3zu Quests, %2zu Regionen, DefPos %zu/%zu\n",
            rel.c_str(), f.records, s.records, q.records, t.vectoren().functions.size(), t.vectoren().quests.size(),
            t.vectoren().regions.size(), t.defpos().positions.size(), t.defpos().dialog_entries.size());
    }
    ScriptTree t = ScriptTree::load_dir(dir_of(game_dir, "bin/TYPE_NPC_SERAPHIM"));
    const int idx = t.vectoren().find_function("QIS_OnEnter1");
    const std::string listing = disassemble_function(t, idx);
    std::printf("%s", listing.c_str());
    check(idx > 0 && listing.find("CreateNPC") != std::string::npos && listing.find("NPC_Goto") != std::string::npos,
          "Disassembler: QIS_OnEnter1 der Seraphim enthält CreateNPC und NPC_Goto");
}
