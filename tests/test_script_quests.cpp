// Skriptbefehle der Questauswahl, des Handels, der Questbits und der Waffenpools (engine/game/script_ops_quests.cpp,
// script_ops_items.cpp, docs/module-script.md "Questauswahl, Händler, Questbits und Waffenpools"): CheckForQuestPool,
// AddHandel, GetClientVars, RejectQuest, HeroQBit mit den Bedingungen 9B und 9C (so geben GiveStat und GiveSkill
// ihre Punkte nur einmal) und Waffenpool.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/bytes.h"
#include "core/file.h"
#include "game/hero_character.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gamedata/sound_names.h"
#include "gamedata/sound_pak.h"
#include "interact/interaction.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

// Ein Datensatz wie in FunkCode.bin: u16 Typ, u16 Länge, Operanden.
struct Rec {
    std::vector<uint8_t> b;
    explicit Rec(uint16_t op) : b{uint8_t(op), uint8_t(op >> 8), 0, 0} {}
    Rec& num(uint8_t t, int32_t v) {
        b.push_back(t);
        for (int i = 0; i < 4; ++i) b.push_back(uint8_t(uint32_t(v) >> (8 * i)));
        return *this;
    }
    Rec& str(uint8_t t, const std::string& s) {
        b.push_back(t);
        b.insert(b.end(), s.begin(), s.end());
        b.push_back(0);
        return *this;
    }
};

struct World {
    Vfs vfs;
    game::SessionConfig cfg;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit World(const std::string& dir, uint32_t hero_class = 1) : vfs(dir, "") {
        cfg.hero.hero_class = hero_class;
        cfg.hero.name = "Testheldin";
        cfg.seed = 3705;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        while (!s->load_step()) {
        }
    }
    void exec(Rec r) const {
        r.b[2] = uint8_t(r.b.size());
        r.b[3] = uint8_t(r.b.size() >> 8);
        s->host().begin(game::Origin::Script, 40, 40);
        s->interpreter().run_stream(ByteView(r.b.data(), r.b.size()), script::CallContext());
    }
    game::GameScriptHost& host() const { return s->host(); }
};

// Wie oft der Host einen Typ mit Wirkung umgesetzt hat.
uint64_t handled(game::GameScriptHost& host, uint16_t op) {
    const auto it = host.stats().handled_ops.find(op);
    return it == host.stats().handled_ops.end() ? 0 : it->second;
}

}  // namespace

// HeroQBit mit den Bedingungen 9B (gesetzt) und 9C (nicht gesetzt), je Schwierigkeit; an der Kopfgeldbelohnung der
// Seraphim (0x4987B0 Fall 9C, 0x424D50, 0x424DA0): der Knopf gibt beim 21. Kopfgeld einmal je zwei Punkte.
SACRED_TEST_DATA(script_quest_bits) {
    const World w(game_dir);
    game::GameScriptHost& host = w.host();
    check(!host.hero_qbit(7) && !host.hero_qbit(-1) && !host.hero_qbit(160), "frisches Spiel: kein Questbit gesetzt");

    // Bedingung 9C auf einem Strom: "IF 9C:7, SetVar Erst 1, ELSE, SetVar Zweit 1", 9B dazu.
    const auto cond = [&](uint8_t tag, int bit) {
        std::vector<uint8_t> code;
        const auto add = [&code](Rec r) {
            r.b[2] = uint8_t(r.b.size());
            r.b[3] = uint8_t(r.b.size() >> 8);
            code.insert(code.end(), r.b.begin(), r.b.end());
        };
        Rec iff(58);
        iff.b.push_back(tag);
        iff.b.push_back(uint8_t(bit));
        iff.b.push_back(0);
        add(iff);
        add(Rec(65).str(0x01, "QBitProbe").num(0x0B, 1));
        add(Rec(59));
        add(Rec(65).str(0x01, "QBitProbe").num(0x0B, 2));
        w.s->interpreter().set_var("QBitProbe", 0);
        host.begin(game::Origin::Script, 40, 40);
        w.s->interpreter().run_stream(ByteView(code.data(), code.size()), script::CallContext());
        int32_t v = 0;
        w.s->interpreter().get_var("QBitProbe", v);
        return v == 1;
    };
    check(cond(0x9C, 7) && !cond(0x9B, 7), "ungesetztes Bit: 9C wahr, 9B falsch");
    w.exec(Rec(68).str(0x01, "heroqbit").num(0x0B, 7));
    check(host.hero_qbit(7) && !cond(0x9C, 7) && cond(0x9B, 7), "SetVarBit HeroQBit 7: 9B wahr, 9C falsch");
    check(!host.hero_qbit(6), "ein anderes Bit bleibt aus");
    host.set_difficulty(1);
    check(!host.hero_qbit(7) && cond(0x9C, 7), "das Bit gilt je Schwierigkeit: Silber sieht Bronzes Bit nicht");
    host.set_difficulty(0);
    w.exec(Rec(69).str(0x01, "HeroQBit").num(0x0B, 7));
    check(!host.hero_qbit(7), "UnsetVarBit HeroQBit 7 löscht es");

    // Die Kopfgeldbelohnung der Seraphim: erst mit Kopfgeld5 gleich 21, und nur einmal. Die Punkte selbst prüft der
    // Strom darunter (der Gewinn des Knopfes bringt auch Erfahrung und damit Stufen); am Knopf zählt, ob GiveStat
    // und GiveSkill mit Wirkung liefen.
    const auto button = [&](int32_t counter) {
        w.s->interpreter().set_var("Kopfgeld5", counter);
        host.begin(game::Origin::Script, 40, 40);
        return w.s->interpreter().run_function("btn_Kopfgeldbelohnung");
    };
    button(5);
    check(handled(host, 138) == 0 && !host.hero_qbit(7), "5 Kopfgelder: keine Punkte, Bit 7 aus");
    button(20);
    check(handled(host, 138) == 1 && handled(host, 139) == 1 && host.hero_qbit(7),
          "21. Kopfgeld: GiveStat und GiveSkill laufen, Bit 7 ist gesetzt");
    button(20);
    check(handled(host, 138) == 1 && handled(host, 139) == 1, "ein zweites Mal nicht mehr (9C ist falsch)");
    const int attribute = w.s->character().attribute_points(), skill = w.s->character().skill_points();
    w.exec(Rec(138).num(0x0B, 2));
    w.exec(Rec(139).num(0x0B, 3));
    check(w.s->character().attribute_points() == attribute + 2 && w.s->character().skill_points() == skill + 3,
          "GiveStat 2 und GiveSkill 3 geben freie Punkte");
}

// Spielstand: das Bit bleibt, und ein Stand ohne die Zählung am Ende des Abschnitts SWLD lädt ohne Bits.
SACRED_TEST_DATA(script_quest_bits_save) {
    const World w(game_dir);
    w.exec(Rec(68).str(0x01, "heroqbit").num(0x0B, 7));
    const std::vector<uint8_t> buf = game::save_session(*w.s);
    const World t(game_dir);
    std::string err;
    check(game::load_session_state(*t.s, ByteView(buf.data(), buf.size()), &err), "Spielstand laden: " + err);
    check(t.host().hero_qbit(7) && !t.host().hero_qbit(6), "das Questbit steht im Spielstand");
    game::SaveWriter sw;
    game::write_script_world(sw, game::ScriptWorld(), {});
    std::vector<uint8_t> old = sw.data();
    old.resize(old.size() - 4);  // ältere Stände enden hinter den Pools
    game::SaveReader sr(ByteView(old.data(), old.size()));
    game::ScriptWorld loaded;
    std::vector<script::Interpreter::PoolEntry> pools;
    game::read_script_world(sr, loaded, pools);
    sr.expect_end();
    check(loaded.hero_qbits.empty(), "SWLD ohne die Questbits am Ende bleibt lesbar");
}

// RejectQuest: ein Spruch des Helden je Klasse (0x696060); der Zwerg und die Dämonin sagen nichts.
SACRED_TEST_DATA(script_reject_quest) {
    const World w(game_dir, 1);
    game::GameScriptHost& host = w.host();
    host.take_sounds();
    w.exec(Rec(126).num(0x0B, 0));
    const std::string said = host.last_reject();
    check(said.compare(0, 21, "SOUND_FX_REJECTNQSERA") == 0 && said.size() == 23, "Seraphim: REJECTNQSERA01 bis 11");
    check(script_sound_id(said) != 0, "der Name hat eine Tonkennung");
    const std::vector<std::string> sounds = host.take_sounds();
    check(sounds.size() == 1 && sounds[0] == said && host.stats().rejects == 1, "der Spruch kommt als Ton");
    // Alle 66 Zeilen liegen in sound.pak (Kennungen aus der Tabelle der Exe).
    const SoundPak pak(path_join(game_dir, "PAK/sound.pak"));
    size_t empty = 0;
    for (const char* cls : {"SERA", "GLAD", "MAGE", "DELF", "HELF", "VAMP"})
        for (int n = 1; n <= 11; ++n) {
            char name[40];
            std::snprintf(name, sizeof name, "SOUND_FX_REJECTNQ%s%02d", cls, n);
            const uint32_t id = script_sound_id(name);
            if (!id || pak.kind(id) == SoundKind::Empty) ++empty;
        }
    check(empty == 0, "alle 66 Zeilen der sechs Klassen haben einen Ton");

    // Die Stimme folgt der Klasse; der Zwerg und die Dämonin sagen nichts.
    host.set_hero_class(2);
    w.exec(Rec(126));
    check(host.last_reject().compare(0, 21, "SOUND_FX_REJECTNQGLAD") == 0, "Gladiatorin: GLAD");
    for (const uint32_t cls : {8u, 9u}) {
        host.set_hero_class(cls);
        host.take_sounds();
        w.exec(Rec(126));
        check(host.take_sounds().empty(), "Zwerg und Dämonin sagen nichts");
    }
    // Die Knöpfe der Dialoge rufen es: "nq_ablehnen" ist ein einziger Datensatz RejectQuest.
    host.set_hero_class(3);
    host.begin(game::Origin::Script, 40, 40);
    w.s->interpreter().run_function("nq_ablehnen");
    check(host.last_reject().compare(0, 21, "SOUND_FX_REJECTNQMAGE") == 0, "nq_ablehnen: Spruch der Magierin");
}

// CheckForQuestPool, GetClientVars und AddHandel: im Original ohne sichtbare Wirkung, hier durchlaufen sie ihre Suche
// und lassen Welt und Variablen, wie sie sind.
SACRED_TEST_DATA(script_quest_inert) {
    const World w(game_dir);
    game::GameScriptHost& host = w.host();
    const size_t creatures = w.s->population().creatures().size();
    const size_t vars = w.s->interpreter().variables().size();

    w.exec(Rec(25).num(0x0B, 1));
    check(host.stats().quest_pool_checks == 1 && host.stats().handled_ops.count(25), "CheckForQuestPool sucht (0B)");
    w.exec(Rec(25).str(0x01, "gibt_es_nicht"));
    check(host.stats().quest_pool_checks == 2, "CheckForQuestPool sucht (01)");
    w.exec(Rec(25));
    check(host.stats().quest_pool_checks == 2, "ohne Namen und Nummer geschieht nichts");

    w.s->interpreter().set_var("DQ_Quest", 77);
    w.exec(Rec(119).str(0x01, "DQ_Quest").str(0x01, "DQ_Zeit").str(0x01, "DQ_TypNPC"));
    check(host.stats().client_var_reads == 1 && host.stats().handled_ops.count(119), "GetClientVars liest");
    int32_t v = 0;
    check(w.s->interpreter().get_var("DQ_Quest", v) && v == 77, "GetClientVars schreibt ohne dynamische Quest nichts");

    std::string name;
    for (const game::Creature& c : w.s->population().creatures())
        if (name.empty() && !c.name.empty()) name = c.name;
    check(!name.empty() && !host.stats().handled_ops.count(36),
          "eine benannte Kreatur gefunden, AddHandel lief noch nicht");
    w.exec(Rec(36).str(0x01, "hero").num(0x0B, -8));
    check(handled(host, 36) == 1, "AddHandel auf den Helden");
    w.exec(Rec(36).str(0x01, name));
    check(handled(host, 36) == 2, "AddHandel auf eine Kreatur");
    w.exec(Rec(36).str(0x01, "gibt_es_nicht_und_nie"));
    check(handled(host, 36) == 2, "AddHandel auf einen unbekannten Namen zählt nicht");
    check(w.s->population().creatures().size() == creatures && w.s->interpreter().variables().size() == vars,
          "Kreaturen und Variablen unverändert");
}

// Waffenpool (114): jeder Datensatz fügt den letzten Gegenstand dem Pool an (Doppelte bleiben); nach dem Start ersetzt
// wea.bin die Pools (0x470B20).
SACRED_TEST_DATA(script_weapon_pools) {
    const World w(game_dir);
    game::GameScriptHost& host = w.host();
    const GameData gd = GameData::load(w.vfs);
    check(host.weapon_pools().size() >= gd.wea.lists.size(), "256 Pools");
    bool same = true;
    for (size_t i = 0; i < gd.wea.lists.size(); ++i) same = same && host.weapon_pools()[i] == gd.wea.lists[i];
    check(same, "nach dem Start stehen die Listen von wea.bin in den Pools");
    check(host.stats().handled_ops.count(114) && handled(host, 114) == 906, "906 Datensätze im Startskript");

    const size_t pool0 = host.weapon_pools()[250].size();
    w.exec(Rec(114).num(0x0B, 250).num(0x02, 1723));
    w.exec(Rec(114).num(0x0B, 250).num(0x02, 1723));
    const std::vector<uint32_t>& p = host.weapon_pools()[250];
    check(p.size() == pool0 + 2 && p[p.size() - 1] == 1723 && p[p.size() - 2] == 1723,
          "zwei Datensätze, Doppelte bleiben");
    w.exec(Rec(114).num(0x0B, 255).num(0x02, 1723));
    w.exec(Rec(114).num(0x0B, 3));
    check(handled(host, 114) == 908, "Pool 255 und ein Datensatz ohne Gegenstand sind kein Waffenpool");
}
