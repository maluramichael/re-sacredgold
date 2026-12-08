// Pools, Regionen und Questauswahl (docs/module-script.md): Befehle 35, 37, 96, 108, 109, 112, 113, 116, 117, 124, 133
// an den Skripten der Seraphim, und dass ihr Zustand den Spielstand übersteht.
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/sector_store.h"
#include "game/session.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"

using namespace sacred;
using sacred::test::check;

namespace {

struct Run {
    game::GameSession session;
    interact::Interaction interaction;
    Run(const Vfs& vfs, const game::SessionConfig& cfg) : session(vfs, cfg), interaction(session) {
        while (!session.load_step()) {
        }
    }
};

size_t pool_size(const script::Interpreter& it, const std::string& name) {
    size_t n = 0;
    for (const auto& p : it.pools()) n += script::iequals(p.name, name);
    return n;
}

// Records zu einem Strom (wie FunkCode) zusammensetzen.
struct Code {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> body;
    Code& num(uint8_t tag, int32_t v) {
        body.push_back(tag);
        for (int i = 0; i < 4; ++i) body.push_back(uint8_t(uint32_t(v) >> (8 * i)));
        return *this;
    }
    Code& mark(uint8_t tag) {
        body.push_back(tag);
        return *this;
    }
    Code& str(uint8_t tag, const std::string& s) {
        body.push_back(tag);
        body.insert(body.end(), s.begin(), s.end());
        body.push_back(0);
        return *this;
    }
    Code& pair(const std::string& a, const std::string& b) {
        str(0x92, a);
        body.insert(body.end(), b.begin(), b.end());
        body.push_back(0);
        return *this;
    }
    // Tags mit drei Zahlen (04, 0C, 0D, 19, 34 mit zweien, 35).
    Code& three(uint8_t tag, int32_t a, int32_t b, int32_t c) {
        num(tag, a);
        for (int32_t v : {b, c})
            for (int i = 0; i < 4; ++i) body.push_back(uint8_t(uint32_t(v) >> (8 * i)));
        return *this;
    }
    Code& op(uint16_t type) {
        const uint16_t len = uint16_t(body.size() + 4);
        for (uint16_t v : {type, len}) bytes.push_back(uint8_t(v)), bytes.push_back(uint8_t(v >> 8));
        bytes.insert(bytes.end(), body.begin(), body.end());
        body.clear();
        return *this;
    }
};

}  // namespace

SACRED_TEST_DATA(script_pools_regions) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    Run a(vfs, cfg);
    script::Interpreter& it = a.session.interpreter();
    game::GameScriptHost& host = a.session.host();
    game::Population& pop = a.session.population();

    // Startskript: drei Äcker (SetRG) und die Verstecke (AddPoolPos).
    check(host.script_world().rects.size() == 3, "SetRG: drei Rechtecke vom Startskript");
    const size_t hiding = pool_size(it, "Versteck_1");
    check(hiding > 1, "AddPoolPos: das Startskript füllt den Pool der Verstecke");

    // Ein Zug wie in SetzeVersteck: eine Stelle des Pools wird zur DefPos "PoolPosition".
    host.begin(game::Origin::Script);
    Code draw;
    draw.str(0x01, "Versteck_1").str(0x01, "PoolPosition").op(109);
    it.run_stream({draw.bytes.data(), draw.bytes.size()}, {});
    const script::Interpreter::DefPosEntry* drawn = it.find_defpos("PoolPosition");
    check(drawn && drawn->v[0] > 0 && drawn->v[1] > 0, "GetPoolPos: eine Stelle des Pools");
    check(pool_size(it, "Versteck_1") == hiding - 1, "GetPoolPos nimmt die Stelle aus dem Pool");
    int32_t empty = -1;
    check(it.get_var("PoolEmpty", empty) && empty == 0, "PoolEmpty 0");
    // Die Funktion zieht für jedes Gebiet MaxVerstecke_r<n> Stellen und endet bei 28.
    const size_t all = it.pools().size();
    const uint64_t limit = it.stats().step_limit;
    it.run_function("SetzeVersteck");
    check(it.stats().step_limit == limit && it.pools().size() + 500 < all, "SetzeVersteck zieht und endet");

    // Flächen und Richtungen (laufen in 2.28 nur in dynamischen Quests, daher eigener Code).
    Code c;
    c.str(0x01, "R").num(0x0B, 1).num(0x0B, 2).num(0x0B, 3).num(0x0B, 4).num(0x0B, 5).num(0x0B, 6).op(112);
    c.str(0x01, "R").str(0x01, "a").str(0x01, "b").str(0x01, "c").op(113);
    c.str(0x01, "D2").num(0x0B, 20).num(0x0B, 21).op(108);
    c.str(0x01, "D3").num(0x0B, 30).num(0x0B, 31).op(108);
    c.str(0x01, "D").three(0x04, 2, 3, 0).pair("dir1", "z1").pair("dir2", "z2").op(133);
    it.run_stream({c.bytes.data(), c.bytes.size()}, {});
    const auto* pa = it.find_defpos("a");
    const auto* pb = it.find_defpos("b");
    const auto* pc = it.find_defpos("c");
    check(pa && pb && pc && pa->v[0] == 1 && pb->v[1] == 4 && pc->v[0] == 5, "GetPoolRgn: Ecken und Punkt");
    check(pool_size(it, "R") == 0, "GetPoolRgn nimmt die Fläche aus dem Pool");
    int32_t d1 = 0, d2 = 0;
    it.get_var("dir1", d1);
    it.get_var("dir2", d2);
    const auto* z1 = it.find_defpos("z1");
    check(d1 + d2 == 5 && z1 && z1->v[0] == d1 * 10, "GetPoolPosition: je Richtung ein Ort, keine doppelt");
    check(pool_size(it, "D2") == 1, "GetPoolPosition lässt die Pools stehen");

    // RegionFrei über die Funktion, die die Nebenquests von Gebiet 1 zählt.
    it.set_var("befriedet_rg1", 4);
    it.run_function("befriedet_rg1");
    check(host.script_world().pacified.count(1) == 1, "RegionFrei 1");

    // Soldaten im Gebiet 4: RegionChange (GoodToBad) macht aus 279 die feindlichen 276.
    int sx = -1, sy = -1;
    const SectorArchive& sectors = a.session.store().archive();
    for (uint32_t i = 0; i < sectors.count() && sx < 0; ++i) {
        const SectorKey& k = sectors.key(i);
        if (k.area == 4) sx = k.x, sy = k.y;
    }
    check(sx >= 0, "Gebiet 4 hat Sektoren");
    game::Creature soldier;
    soldier.type = 279;
    soldier.x = game::cell_center_units(sx * 64 + 32);
    soldier.y = game::cell_center_units(sy * 64 + 32);
    const uint32_t turned = pop.add_creature(soldier).id;
    game::Creature elsewhere = soldier;
    elsewhere.x = elsewhere.y = 0;
    const uint32_t stays = pop.add_creature(elsewhere).id;
    it.run_function("GoodToBad");
    for (const game::Creature& cr : pop.creatures()) {
        if (cr.id == turned) check(cr.type == 276 && cr.hostile && cr.flags == 1, "RegionChange: Typ, Seite, Flagwort");
        if (cr.id == stays) check(cr.type == 279 && !cr.hostile, "RegionChange: nur im Gebiet");
    }
    const std::vector<game::SpawnReplacement>& swaps = host.script_world().replacements;
    check(!swaps.empty() && swaps[0].flags == 1 && swaps[0].side == 1, "ReplaceSpawn merkt sich die Paare (08 12)");
    Code guard;  // 08 46: feindlich im Wachmodus; ein Gebiet, das es nicht gibt
    guard.str(0x69, "250").num(0x02, 1).num(0x02, 2).mark(0x08).mark(0x46).op(96);
    it.run_stream({guard.bytes.data(), guard.bytes.size()}, {});
    check(swaps.back().flags == 0x4000 && swaps.back().side == 1, "ReplaceSpawn: Flagwort 0x4000 von 46");

    // ... und die nächste Füllung eines Enter im Gebiet nimmt statt 279 die 276; FillRegion füllt ein Rechteck.
    bool filled = false, region = false;
    for (uint32_t i = 0; i < sectors.count() && !(filled && region); ++i) {
        const SectorKey& k = sectors.key(i);
        if (k.area != 4) continue;
        size_t before = pop.creatures().size();
        Code fill;
        fill.three(0x35, 1, 1, 4096).three(0x19, 279, 1, 0).op(51);
        host.begin(game::Origin::Enter, k.x, k.y);
        it.run_stream({fill.bytes.data(), fill.bytes.size()}, {});
        if (!filled && pop.creatures().size() > before) {
            filled = true;
            const game::Creature& made = pop.creatures().back();
            check(made.type == 276 && made.hostile, "ReplaceSpawn ändert Typ und Seite der Füllung");
        }
        before = pop.creatures().size();
        Code rect;
        rect.three(0x0C, k.x * 64, k.y * 64, 0).three(0x0D, k.x * 64 + 31, k.y * 64 + 31, 0);
        rect.three(0x35, 1, 1, 200).three(0x19, 32, 1, 0).op(35);
        host.begin(game::Origin::Script);
        it.run_stream({rect.bytes.data(), rect.bytes.size()}, {});
        if (!region && pop.creatures().size() > before) {
            region = true;
            const game::Creature& made = pop.creatures().back();
            check(made.type == 32 && made.cell_x() >= k.x * 64 && made.cell_x() < k.x * 64 + 32 &&
                      made.origin == game::Origin::Script,
                  "FillRegion füllt im Rechteck, die Kreaturen bleiben");
        }
    }
    check(filled && region, "beide Füllungen haben Kreaturen gemacht");

    // ActivateQuest: der Kompass folgt einer angenommenen Hauptquest.
    const int32_t first = a.interaction.journal().active_main();
    check(first == 1, "Quest 1 ist beim Start aktiv");
    interact::QuestJournal j;
    j.event(3, script::QuestEvent::Entered);
    j.event(20, script::QuestEvent::Entered);
    check(j.active_main() == 20 && !j.activate(30) && j.activate(3) && j.active_main() == 3,
          "ActivateQuest nur für angenommene Quests");

    const std::vector<uint8_t> save = interact::save_game(a.session, a.interaction);
    Run b(vfs, cfg);
    std::string error;
    check(interact::load_game(b.session, b.interaction, {save.data(), save.size()}, &error), error.c_str());
    check(b.session.host().script_world().pacified == host.script_world().pacified, "befriedet übersteht das Laden");
    check(b.session.host().script_world().rects.size() == 3, "Rechtecke überstehen das Laden");
    check(b.session.host().script_world().replacements.size() == host.script_world().replacements.size(),
          "ReplaceSpawn übersteht das Laden");
    check(b.session.interpreter().pools().size() == it.pools().size(), "Pools überstehen das Laden");
    check(b.interaction.journal().active_main() == first, "aktive Quest übersteht das Laden");
}
