// Die Welt aus Spielständen des Originals (gamedata/original_save.h OriginalWorld, game/original_load.h,
// interact/original_world.h). Mit den Ständen unter <spiel>/../oracle/saves (oder SACRED_ORACLE/saves; nie
// eingecheckt, ohne sie übersprungen). Was in ihnen geschehen ist, steht in docs/module-savegame.md "Die Teststände"
// und tools/oracle/scenarios/save-world.txt.
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/original_load.h"
#include "game/session.h"
#include "gamedata/original_save.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "interact/original_world.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string world_save(const std::string& game_dir, const char* file) {
    const char* env = std::getenv("SACRED_ORACLE");
    const std::string base = env && *env ? std::string(env) : path_join(game_dir, "../oracle");
    return path_join(path_join(base, "saves"), file);
}

// Sitzung mit Interaktion, auf die ein Stand angewendet ist, wie in app/save_play.
struct Loaded {
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    OriginalSave save;
    explicit operator bool() const { return s != nullptr; }
};

Loaded load(const Vfs& vfs, const std::string& game_dir, const char* file) {
    Loaded l;
    const std::string path = world_save(game_dir, file);
    if (!file_exists(path)) {
        std::printf("     übersprungen, Spielstand fehlt: %s\n", path.c_str());
        return l;
    }
    const std::vector<uint8_t> data = read_file(path);
    l.save = read_original_save(ByteView(data.data(), data.size()));
    game::SessionConfig cfg;
    cfg.hero.hero_class = l.save.info.hero_class;
    cfg.hero.name = l.save.info.summary.name;
    l.s = std::make_unique<game::GameSession>(vfs, cfg);
    l.in = std::make_unique<interact::Interaction>(*l.s);
    l.s->load_all();
    std::vector<std::string> notes;
    std::string error;
    check(game::apply_original_save(*l.s, l.save, notes, &error), std::string(file) + " angewendet: " + error);
    interact::drop_pending(*l.in);
    interact::apply_original_world(*l.s, *l.in, l.save, notes);
    for (const std::string& n : notes) std::printf("     %s: %s\n", file, n.c_str());
    return l;
}

const game::WorldObject* object_at(const game::GameSession& s, int32_t type, int cx, int cy) {
    for (const game::WorldObject& o : s.population().objects())
        if (!o.gone && o.type == type && o.cx == cx && o.cy == cy) return &o;
    return nullptr;
}

}  // namespace

SACRED_TEST_DATA(original_world_containers) {
    Vfs vfs(game_dir, "");
    {
        // Spielbeginn: nichts geleert.
        const Loaded l = load(vfs, game_dir, "GAME01.PAK");
        if (l) {
            const game::WorldObject* chest = object_at(*l.s, 5201, 3232, 2512);
            check(chest && !l.in->container_emptied(*chest) && l.in->usable_object(*chest), "Truhe am Start voll");
        }
    }
    // Truhe der Kapelle und das Fass im Hof geöffnet.
    const Loaded l = load(vfs, game_dir, "GAME00-gold.PAK");
    if (!l) return;
    const game::WorldObject* chest = object_at(*l.s, 5201, 3232, 2512);
    const game::WorldObject* barrel = object_at(*l.s, 5207, 3225, 2522);
    const game::WorldObject* other = object_at(*l.s, 5209, 3225, 2528);
    check(chest && barrel && other, "Behälter stehen");
    if (!chest || !barrel || !other) return;
    check(l.in->container_emptied(*chest) && l.in->container_emptied(*barrel), "Truhe und Fass sind geleert");
    check(!l.in->container_emptied(*other), "das ungeöffnete Fass nicht");
    check(chest->pose == 170 && barrel->pose == 170, "sie stehen offen");
    check(!l.in->usable_object(*chest), "die leere Truhe ist nicht anklickbar");
    const size_t before = l.in->ground_items().size();
    check(!l.in->use_now(chest->id) && !l.in->use_now(barrel->id), "keine Beute ein zweites Mal");
    check(l.in->ground_items().size() == before, "nichts Neues am Boden");
}
