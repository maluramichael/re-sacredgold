// Regionsfunktionen Region<n>Init, ...Enter und ...Exit (engine/game/region_runner.cpp, Karte 3756) an den Skripten
// der Seraphim: Figuren der Nebenquests, das FillRegion aus Region20Init, und dass nach dem Laden nichts doppelt läuft.
#include <cstdio>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/savegame.h"
#include "game/sector_store.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "script/vectoren.h"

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

    // Die 3 x 3 um den ersten Sektor der Region; der Held selbst bleibt stehen.
    void go(int region) {
        const SectorArchive& a = session.store().archive();
        for (uint32_t r = 0; r < a.count(); ++r) {
            const SectorKey& k = a.key(r);
            if (game::SectorRunner::region_of_area(k.area) != region) continue;
            session.sectors().set_center(k.x, k.y);
            session.run_pending_sectors();
            return;
        }
        check(false, "kein Sektor der Region " + std::to_string(region));
    }

    int named(const std::string& name) {
        int n = 0;
        for (const game::Creature& c : session.population().creatures()) n += !c.gone && script::iequals(c.name, name);
        return n;
    }

    // Kreaturen, die das FillRegion von Region20Init in sein Rechteck stellt.
    int filled() {
        int n = 0;
        for (const game::Creature& c : session.population().creatures())
            n += !c.gone && (c.type == 32 || c.type == 33 || c.type == 48) && c.cell_x() >= 4869 &&
                 c.cell_x() <= 4957 && c.cell_y() >= 1441 && c.cell_y() <= 1502;
        return n;
    }
};

}  // namespace

SACRED_TEST_DATA(script_region_functions) {
    check(game::SectorRunner::region_of_area(39) == 23 && game::SectorRunner::region_of_area(9) == 111 &&
              game::SectorRunner::region_of_area(69) == -1,
          "Gebiet -> Region (0x95CBFC)");
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    Run a(vfs, cfg);
    game::SectorRunner& sectors = a.session.sectors();
    check(!sectors.regions().empty() && sectors.stats().region_inits > 0, "schon am Start läuft Region<n>Init");

    const std::vector<std::pair<int, std::vector<std::string>>> quests = {
        {3, {"res:17033", "res:17032"}},  // Quest 301: Bauer und Tochter
        {5, {"res:17070", "res:17071"}},  // Quest 501: Lady und Lord
        {17, {"res:17215"}},              // Quest 1702: Raubritter
    };
    for (const auto& q : quests) {
        a.go(q.first);
        for (const std::string& name : q.second) {
            check(a.named(name) == 1, name + " einmal da, ist " + std::to_string(a.named(name)));
            if (const game::Creature* c = a.session.population().find_creature(name))
                std::printf("      %s bei %d,%d Ebene %d\n", name.c_str(), c->cell_x(), c->cell_y(), c->floor);
        }
    }

    check(a.filled() == 0, "vor Region 20 steht nichts im Rechteck");
    a.go(20);
    const int fill = a.filled();
    check(fill > 0, "FillRegion aus Region20Init");
    check(a.named("res:17691") == 1, "Region20Enter stellt das Lager");
    check(sectors.regions().count(20) && sectors.regions().at(20), "Region 20 gilt als betreten");

    // Hinaus und wieder hinein: Exit und Enter laufen, Init nicht, die Skripte legen nichts doppelt an.
    const game::RunnerStats before = sectors.stats();
    a.go(3);
    check(!sectors.regions().at(20) && sectors.stats().region_exits > before.region_exits,
          "Region 20 verlassen: Exit läuft");
    a.go(20);
    check(sectors.stats().region_inits == before.region_inits, "kein zweites Init");
    check(sectors.stats().region_enters > before.region_enters, "Enter läuft wieder");
    check(a.named("res:17691") == 1 && a.named("res:17033") == 1 && a.filled() == fill, "nichts doppelt");

    // Spielstand: gelaufene und betretene Regionen bleiben.
    const std::vector<uint8_t> save = game::save_session(a.session);
    Run b(vfs, cfg);
    std::string error;
    check(game::load_session_state(b.session, ByteView{save.data(), save.size()}, &error), "laden: " + error);
    check(b.session.sectors().regions() == sectors.regions(), "Regionen aus dem Stand");
    const game::RunnerStats loaded = b.session.sectors().stats();
    // Ein Sektor weiter in derselben Region und zurück: weder Init noch Enter.
    const game::RunnerSnapshot at = b.session.sectors().snapshot();
    b.session.sectors().set_center(at.cx + 1, at.cy);
    b.session.sectors().set_center(at.cx, at.cy);
    b.session.run_pending_sectors();
    check(b.session.sectors().stats().region_enters == loaded.region_enters, "nach dem Laden kein zweites Enter");
    b.go(3);
    b.go(20);
    check(b.session.sectors().stats().region_inits == loaded.region_inits, "nach dem Laden kein zweites Init");
    check(b.named("res:17033") == 1 && b.named("res:17691") == 1 && b.filled() == fill,
          "nach dem Laden nichts doppelt");
}
