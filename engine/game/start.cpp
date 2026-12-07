#include "game/start.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "assets/vfs.h"
#include "core/file.h"
#include "game/coords.h"
#include "gamedata/bin_tables.h"
#include "gamedata/creatures.h"
#include "gamedata/gamedata.h"
#include "gamedata/hero_template.h"
#include "script/interpreter.h"
#include "script/script_tree.h"

namespace sacred::game {
namespace {

using namespace sacred::script;

// Host, der nichts tut außer die Startposition zu merken. Abfragen antworten wie ein frisches Spiel ohne
// Kreaturen: keine Gruppe tot, keine Bedingung erfüllt, Einzelspieler.
class StartHost final : public ScriptHost {
public:
    StartPosition pos;

    void create_npc(const NpcSpawn&, const CallContext&) override {}
    void create_object(const ObjectSpawn&, const CallContext&) override {}
    void remove_object(const std::string&, const CallContext&) override {}
    void teleport(const std::string&, const ScriptPosition&, const CallContext&) override {}
    void npc_goto(const std::string&, const ScriptPosition&, const CallContext&) override {}
    void give_experience(int32_t, const CallContext&) override {}
    void give_gold(int32_t, const CallContext&) override {}
    void play_sound(const std::string&, const CallContext&) override {}
    void set_start_position(int32_t x, int32_t y, int32_t layer) override {
        pos.found = true;
        pos.x = x;
        pos.y = y;
        pos.floor = layer;
    }
    void quest_log(int32_t, int32_t, const std::string&) override {}
    void quest_event(int32_t, QuestEvent) override {}
    void dialog_text(const std::string&, const CallContext&) override {}
    void dialog_button(const std::string&, const std::string&, const CallContext&) override {}
    void open_dialog(const std::string&, const CallContext&) override {}
    void remove_dialog(const CallContext&) override {}
    bool group_is_dead(int32_t) override { return false; }
    bool block_selected(int, const CallContext&) override { return false; }
    bool test_condition(const Operand&, const CallContext&) override { return false; }
    bool network_game() override { return false; }
    bool creature_position(const std::string&, ScriptPosition&) override { return false; }
    int32_t random() override {
        seed_ = seed_ * 214013u + 2531011u;  // wie rand() der C-Bibliothek
        return int32_t((seed_ >> 16) & 0x7FFF);
    }
    void world_record(const Record&, const CallContext&) override {}

private:
    uint32_t seed_ = 1;
};

}  // namespace

HeroSetup load_hero_setup(const Vfs& vfs, int template_index) {
    HeroSetup h;
    char name[40];
    std::snprintf(name, sizeof(name), "Templates/Hero%02d.ptx", template_index);
    const HeroTemplate tpl = HeroTemplate::load(vfs.require(name));
    h.hero_class = tpl.summary.hero_class;
    const CreatureTable creatures = CreatureTable::load(vfs.require("PAK/Creature.pak"));
    const std::vector<uint8_t> bal = read_file(vfs.require("bin/Balance.bin"));
    const BalanceTable balance = BalanceTable::parse(ByteView(bal.data(), bal.size()));
    h.game_speed = balance.f32(BalanceTable::kGameSpeed);
    if (const CreatureRecord* c = creatures.find(h.hero_class)) {
        h.walk_table = c->speed_walk;
        h.run_table = c->speed_run;
    }
    // Tempo wie 0x4F75F0 (game/coords.h move_speed).
    if (h.run_table) h.run_speed = move_speed(h.run_table, h.game_speed, int(h.pace));
    if (h.walk_table) h.walk_speed = move_speed(h.walk_table, h.game_speed, int(h.pace));
    h.clip_rate = h.game_speed * h.pace / 100.0;
    h.ok = h.hero_class == 1 && h.run_table != 0;  // Modell und Skriptbaum sind nur für die Seraphim belegt
    return h;
}

const char* hero_tree_name(uint32_t hero_class) {
    switch (hero_class) {
        case 1:
            return "TYPE_NPC_SERAPHIM";
        case 2:
            return "TYPE_NPC_GLADIATOR";
        case 3:
            return "TYPE_NPC_MAGICIAN";
        case 4:
            return "TYPE_NPC_DARKELVE";
        case 5:
            return "TYPE_NPC_ELVE";
        case 6:
            return "TYPE_NPC_VAMPIRELADY";
        case 8:
            return "TYPE_NPC_ZWERG";
        case 9:
            return "TYPE_NPC_DAEMONIN";
        default:
            return "";
    }
}

std::string hero_script_tree(uint32_t hero_class, bool underworld) {
    const std::string n = hero_tree_name(hero_class);
    if (n.empty()) return std::string();
    return (underworld ? "bin/Addon/" : "bin/") + n;
}

HeroSetup make_hero_setup(const GameData& gd, uint32_t hero_class, bool underworld) {
    HeroSetup h;
    h.hero_class = hero_class;
    h.game_speed = gd.balance.f32(BalanceTable::kGameSpeed);
    if (const CreatureRecord* c = gd.creatures.find(hero_class)) {
        h.walk_table = c->speed_walk;
        h.run_table = c->speed_run;
    }
    if (h.run_table) h.run_speed = move_speed(h.run_table, h.game_speed, int(h.pace));
    if (h.walk_table) h.walk_speed = move_speed(h.walk_table, h.game_speed, int(h.pace));
    h.clip_rate = h.game_speed * h.pace / 100.0;
    if (hero_class < gd.items.size()) {
        std::string m = gd.items[hero_class].name();
        const size_t dot = m.rfind('.');
        if (dot != std::string::npos) m = m.substr(0, dot);
        if (!m.empty()) h.model = m;
    }
    h.script_tree = hero_script_tree(hero_class, underworld);
    h.ok = h.run_table != 0 && !h.script_tree.empty();
    return h;
}

StartPosition read_start_position(const std::string& tree_dir) {
    const auto t0 = std::chrono::steady_clock::now();
    ScriptTree tree = ScriptTree::load_dir(tree_dir);
    StartHost host;
    Interpreter it(tree, host);
    it.set_step_limit(20000);
    it.run_start_script();
    StartPosition p = host.pos;
    p.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return p;
}

}  // namespace sacred::game
