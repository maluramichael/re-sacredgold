// Kampf im Spiel (engine/game/combat, docs/module-combat.md) gegen die echten Spieldaten (GOG 2.28), ohne Fenster,
// mit festem Zufallsstart: der Held tötet Kreaturen in der Zahl Schläge, die die Regeln ergeben, Kreaturen greifen
// an, Erfahrung und Stufenaufstieg über HeroCharacter, Beute über das Paket interact auf dem Boden, Tod und
// Rückkehr des Helden, Regeneration, Tonereignisse.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "flow/soundtrack.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/creature_spells.h"
#include "game/fill_packs.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "hud/map_view.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "model/outfit.h"
#include "rules/character.h"
#include "rules/combat.h"
#include "scene/actor_models.h"
#include "scene/scene_outfit.h"
#include "world/sectors.h"
#undef nearby  // der Mischer (flow/soundtrack.h) bringt windows.h mit
#undef distant

using namespace sacred;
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

constexpr double kDt = 1.0 / 60.0;

// Sitzung der Seraphim mit Kampfbewegungen aus models.pak und der Interaktion (legt die Beute ab); der Held steht
// auf dem Platz vor der Kapelle (Ebene 0).
struct Fixture {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    std::unique_ptr<ModelPak> pak;
    std::unique_ptr<scene::ActorModels> models;
    explicit Fixture(const std::string& dir, uint32_t seed) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.seed = seed;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        pak = std::make_unique<ModelPak>(vfs.require("PAK/models.pak"));
        models = std::make_unique<scene::ActorModels>(*pak);
        models->set_motion_table(&s->data().motions);
        s->combat().set_motion_lookup(scene::fight_motion_lookup(*models, s->types()));
        s->game().place_hero(game::CellPos{3237, 2527, 0});
    }
    game::Combat& combat() { return s->combat(); }
    game::HeroCharacter& ch() { return s->character(); }
    const game::Hero& hero() { return s->game().hero(); }
    void step() {
        if (!in->paused()) s->update(kDt);
        in->update(kDt);
    }
    void run(double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) step();
    }
    // Kreatur auf einer begehbaren Zelle etwa cells Zellen vom Helden mit freier Sichtlinie.
    uint32_t spawn(int32_t type, bool hostile, int cells, bool sight = true) {
        const game::Hero& h = hero();
        game::Terrain& t = s->terrain();
        static const int dx[8] = {1, 0, -1, 0, 1, -1, 1, -1}, dy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
        for (int r = cells; r < cells + 6; ++r)
            for (int k = 0; k < 8; ++k) {
                const int cx = h.cell_x() + dx[k] * r, cy = h.cell_y() + dy[k] * r;
                if (!t.walkable(cx, cy, 0)) continue;
                if (sight && !game::straight_line(t, game::CellPos{cx, cy, 0},
                                                  game::CellPos{h.cell_x(), h.cell_y(), -1}, nullptr))
                    continue;
                game::Creature c;
                c.type = type;
                c.hostile = hostile;
                c.flags = hostile ? 1u : 0x40u;
                c.flags_set = true;
                c.origin = game::Origin::Script;
                c.x = c.home_x = game::cell_center_units(cx);
                c.y = c.home_y = game::cell_center_units(cy);
                c.floor = c.home_floor = 0;
                return s->population().add_creature(c).id;
            }
        return 0;
    }
    game::Creature* creature(uint32_t id) {
        for (game::Creature& c : s->population().creatures())
            if (c.id == id && !c.gone) return &c;
        return nullptr;
    }
    // Alle anderen Kreaturen um den Helden aus dem Weg (sie würden mitkämpfen oder fliehen).
    void clear_around(double radius) {
        const game::Hero& h = hero();
        for (game::Creature& c : s->population().creatures())
            if (std::fabs(c.x - h.x) < radius && std::fabs(c.y - h.y) < radius) c.gone = true;
        s->population().compact();
    }
    // Macht eine schon angelegte Kreatur friedlich: sie bleibt angreifbar, schlägt aber nicht zurück und zieht
    // keinen Zufall (Testhilfe).
    void hold(uint32_t id) {
        game::CreatureFight* f = combat().ensure(id);
        game::Creature* c = creature(id);
        if (!f || !c) return;
        f->hostile = false;
        c->hostile = false;
        c->flags = 0;
        c->fighting = true;
    }
    uint32_t weapon_test(uint32_t first, uint32_t second = 0, int type = 512) {
        auto& inv = ch().inventory();
        game::InventoryItem sword;
        check(inv.remove(inv.equipped(rules::kRightHand), &sword), "Take the starting sword");
        sword.values.bonus_effect[0] = first;
        sword.values.bonus_effect[1] = second;
        sword.values.bonus_value[0] = first == 863 ? 10000 : 101;
        sword.values.bonus_value[1] = 101;
        check(inv.add_equipped(sword, rules::kRightHand) != 0, "Equip the modified sword");
        ch().refresh();
        constexpr bool kHostile = true;
        const uint32_t target = spawn(type, kHostile, 3);
        hold(target);
        return target;
    }
    bool alive(uint32_t id) {
        const game::CreatureFight* f = combat().fight(id);
        return f && f->phase != game::CreatureFight::Phase::Dying && f->phase != game::CreatureFight::Phase::Dead;
    }
    // Greift an, bis die Kreatur tot ist; Rückgabe: Sekunden (höchstens limit).
    double kill(uint32_t id, double limit = 40) {
        combat().attack_until_dead(id);
        double t = 0;
        while (t < limit && alive(id) && !combat().hero_dead()) {
            step();
            t += kDt;
        }
        return t;
    }
};

std::map<game::CombatEvent::Kind, int> count_events(const std::vector<game::CombatEvent>& ev) {
    std::map<game::CombatEvent::Kind, int> m;
    for (const game::CombatEvent& e : ev) ++m[e.kind];
    return m;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Ohne Spieldaten

// Dichte eines Füllungslaufs (0x47CDF5, 0x47D3D4).
SACRED_TEST(combat_fill_density) {
    const std::function<int32_t()> top = [] { return int32_t(32767); };
    check(game::fill_density(10, 20, 50, 1, 5, 9, top) == 15, "auf oder unter der niedrigsten Stufe der untere Wert");
    check(game::fill_density(10, 20, 50, 9, 5, 9, top) == 30, "ab der höchsten der obere");
    const int mid = game::fill_density(10, 20, 50, 7, 5, 9, top);
    check(mid >= 15 && mid <= 30, "dazwischen ein Wurf");
    check(game::fill_density(8, 8, 50, 1, 5, 9, top) == 10 && game::fill_density(8, 8, 50, 9, 5, 9, top) == 12,
          "bei a = b zählt unten nur die halbe Dichte");
    check(game::fill_density(8, 8, -50, 1, 5, 9, top) == 4 && game::fill_density(8, 8, -50, 9, 5, 9, top) == 6,
          "bei negativer Dichte oben");
}

// Gegenstände der Füllungen (selbst gelesen, 0x47F8E0).
namespace {

// Macher ohne Spieldaten: jeder Wurf ist value, Waffen 100 bis 199 haben die Art kind, das getragene Stück bleibt.
struct FakeMaker {
    int value = 0, rolls = 0, kind = 1;
    std::set<int> motions;
    std::vector<std::pair<int, int>> picks;
    game::ItemMaker maker;
    FakeMaker() {
        maker.rand = [this] {
            ++rolls;
            return value;
        };
        maker.motion = [this](int slot) { return motions.count(slot) != 0; };
        maker.pick = [this](int category, int weapon_kind) {
            picks.emplace_back(category, weapon_kind);
            return uint32_t(category == 13 ? 200 : 100);
        };
        maker.weapon_kind = [this](uint32_t) { return kind; };
        maker.worn = [](uint32_t item) { return item; };
    }
};

}  // namespace

SACRED_TEST(combat_rule_items) {
    const std::vector<std::vector<uint32_t>> pools = {{}, {100}, {200, 201}, {1801}, {300}};
    const int32_t pool[3] = {1, 2, -1}, always[3] = {100, 100, 0}, never[3] = {0, 100, 0};
    FakeMaker f;
    check(game::rule_items(76, pool, always, pools, f.maker) == std::vector<int32_t>({100, 200}) && f.rolls == 4,
          "beide Plätze: drei Würfe auf die Chancen, einer im Pool mit zwei Einträgen");
    f.kind = 7;
    check(game::rule_items(76, pool, always, pools, f.maker) == std::vector<int32_t>({100}), "kein zweiter nach Bogen");
    f.kind = 1;
    check(game::rule_items(76, pool, never, pools, f.maker).empty(), "ohne ersten gibt es keinen zweiten");
    const int32_t worn[3] = {-1, 0, 4}, third[3] = {0, 0, 100};
    check(game::rule_items(76, worn, third, pools, f.maker) == std::vector<int32_t>({300}),
          "das getragene Stück kommt auch ohne Waffe");
    const int32_t club[3] = {3, 0, -1}, first[3] = {100, 0, 0};
    f.value = 3;
    check(game::rule_items(76, club, first, pools, f.maker) == std::vector<int32_t>({1801}) &&
              game::rule_items(38, club, first, pools, f.maker) == std::vector<int32_t>({1720}) &&
              game::rule_items(39, club, first, pools, f.maker) == std::vector<int32_t>({1803}) &&
              game::rule_items(49, club, first, pools, f.maker) == std::vector<int32_t>({1801}),
          "Ogerwaffen: Goblins behalten sie, andere tauschen, Oger und Trolle würfeln aus ihrer Liste");
}

SACRED_TEST(combat_general_items) {
    FakeMaker none;
    check(game::general_items(516, true, none.maker).empty() && none.rolls == 0,
          "ohne Angriffsbewegung und ohne Liste nichts und kein Wurf");
    FakeMaker sword;
    sword.motions = {0x54};
    sword.value = 2;  // rand() % 5 == 2: einhändige Waffe, rand() & 3 == 2: kein Schild aus dem ersten Wurf
    check(game::general_items(274, false, sword.maker) == std::vector<int32_t>({100}) && sword.rolls == 2 &&
              sword.picks == std::vector<std::pair<int, int>>({{5, 1}}),
          "einhändige Waffe nach der Bewegung 0x54");
    sword.value = 17;  // 17 % 5 == 2, 17 & 3 == 1: Schild
    check(game::general_items(274, false, sword.maker) == std::vector<int32_t>({100, 200}), "mit Schild");
    FakeMaker goblin;
    goblin.value = 2;
    check(game::general_items(76, false, goblin.maker) == std::vector<int32_t>({3091}) && goblin.rolls == 1,
          "Goblin ohne Regel: nur ein Stück seiner Liste");
    goblin.value = 6;
    check(game::general_items(76, false, goblin.maker).empty(), "über die Liste hinaus nichts (rand() % 21)");
    FakeMaker elf;
    elf.motions = {0x72};
    elf.value = 1;
    elf.kind = 7;
    check(game::general_items(319, false, elf.maker).front() == 100 &&
              elf.picks == std::vector<std::pair<int, int>>({{5, 7}}),
          "Elf mit Bogenbewegung: bei ungeradem Wurf ein Bogen");
}

// Verlies nach dem Anhang des Sektors: der Teleportsektor 75,6 ist eins, Startgebiet und Goblinlager nicht.
SACRED_TEST_DATA(combat_dungeon_packs) {
    Vfs vfs(game_dir, "");
    game::WorldArchives archives(vfs);
    const auto dungeon = [&archives](int sx, int sy) {
        const SectorKey* key = archives.sectors.find(sx, sy);
        return key &&
               game::load_sector_data(archives.sectors, archives.statics, archives.floors, *key)->ls.sector.dungeon;
    };
    check(dungeon(75, 6) && !dungeon(50, 39) && !dungeon(46, 43), "Verlies am Anhang erkannt");
    const auto zero = [] { return 0; };
    game::PackCounters open, deep;
    const int full = game::pack_slots(open, 76, 0, zero);
    const int half = game::pack_slots(deep, 76, 0, zero, true);
    check(full == 4 && half == 2 && deep.tribes == 2, "Goblinrudel im Verlies: halbe Plätze, auch im Zähler");
}

SACRED_TEST(combat_pack_slots) {
    rules::Random r(7);
    const std::function<int32_t()> rand = [&r] { return int32_t(r.next()); };
    game::PackCounters c;
    bool order = true;
    for (int pack = 0; pack < 200; ++pack) {
        const int slots = game::pack_slots(c, 76, 8, rand);
        order = order && (slots == 4 || slots == 5);
        for (int i = 0; i < slots; ++i) order = order && game::pack_slots(c, i % 2 ? 76 : 118, 8, rand) == 0;
    }
    check(order, "Goblinkrieger: einer führt, die nächsten 4 oder 5 folgen, dann führt wieder einer");
    game::PackCounters shared;
    const int lead = game::pack_slots(shared, 76, 8, rand);
    check(lead > 0 && game::pack_slots(shared, 319, 0, rand) == 0 && game::pack_slots(shared, 313, 0, rand) > 0 &&
              game::pack_slots(shared, 512, 6, rand) > 0,
          "Goblins und Dunkelelfen teilen einen Zähler, Diebe und Wölfe haben eigene");
    bool never = true, always = true, bands = true;
    for (int i = 0; i < 300; ++i) {
        game::PackCounters fresh;
        never = never && game::pack_slots(c, 128, 8, rand) == 0 && game::pack_slots(c, 38, 8, rand) == 0;
        const int always_slots = game::pack_slots(c, 67, 8, rand);
        always = always && always_slots >= 3 && always_slots <= 6;
        const int band = game::pack_slots(fresh, 280, 14, rand);
        bands = bands && (band == 3 || band == 4);
    }
    check(never && always && bands, "Typen 128 und 38 führen nie, 67 immer (3 bis 6), Klasse 14 mit 3 oder 4 Plätzen");
}

// Ein Lauf stellt nur seinen ersten Anführer auf (0x47DEE5) und rückt dessen Rudel zu ihm (0x47E14E). Gezählt an den
// neun Sektoren der Goblinlager an der Straße nach Porto Vallum (45 bis 47, 42 bis 44): im laufenden Original standen
// dort mindestens 130 feindliche Kreaturen (in dreien der Sektoren war schon gekämpft worden), ohne den Ausfall der
// Anführer macht die Engine 147.
SACRED_TEST_DATA(combat_fill_packs) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = 11;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    s.load_all();
    s.game().place_hero(game::CellPos{46 * 64 + 32, 43 * 64 + 32, 0});
    for (int i = 0; i < 120; ++i) s.update(kDt);
    int total = 0, packed = 0;
    std::map<int, std::vector<const game::Creature*>> sectors;
    for (const game::Creature& c : s.population().creatures()) {
        if (c.origin != game::Origin::Fill || !c.hostile) continue;
        if (c.origin_sx < 45 || c.origin_sx > 47 || c.origin_sy < 42 || c.origin_sy > 44) continue;
        sectors[c.origin_sy * 100 + c.origin_sx].push_back(&c);
        ++total;
    }
    for (const auto& kv : sectors) {
        int best = 0;
        for (const game::Creature* a : kv.second) {
            int near_a = 0;
            for (const game::Creature* b : kv.second)
                if (std::abs(a->cell_x() - b->cell_x()) <= 2 && std::abs(a->cell_y() - b->cell_y()) <= 2) ++near_a;
            best = (std::max)(best, near_a);
        }
        packed += best >= 4;
    }
    check(sectors.size() == 9 && total >= 115 && total <= 140,
          fmt("Füllungen der neun Sektoren: %d feindliche Kreaturen (Original 130)", total));
    check(packed >= 6, fmt("Rudel: in %d von %zu Sektoren stehen mindestens vier beieinander", packed, sectors.size()));
    // Eine Stufe je Lauf (0x47D1AF): ein Sektor hat höchstens so viele Stufen wie Läufe, nicht eine je Kreatur.
    size_t most = 0;
    bool levelled = true;
    for (const auto& kv : sectors) {
        std::set<int> levels;
        for (const game::Creature* c : kv.second) levels.insert(c->level), levelled = levelled && c->level > 0;
        most = (std::max)(most, levels.size());
    }
    check(levelled && most <= 3, fmt("Stufen der Läufe: höchstens %zu verschiedene je Sektor", most));
    // Waffen nach MakeGroup: die Regel dieser neun Sektoren gibt jedem Goblinkrieger zu 100 % eine aus Pool 71.
    const std::vector<uint32_t>& pool = s.data().wea.lists.at(71);
    int goblins = 0, armed = 0;
    for (const auto& kv : sectors)
        for (const game::Creature* c : kv.second)
            if (c->type == 76) {
                ++goblins;
                armed += !c->equipment.empty() &&
                         std::find(pool.begin(), pool.end(), uint32_t(c->equipment[0])) != pool.end();
            }
    check(goblins > 10 && armed == goblins, fmt("Goblinkrieger mit Waffe aus ihrem Pool: %d von %d", armed, goblins));
}

// Gruppenalarm (0x46AE70): ein Rudel teilt eine Nummer (0x47E298), der Tod eines Mitglieds schickt die anderen.
SACRED_TEST_DATA(combat_group_alarm) {
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = 11;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    s.load_all();
    s.game().place_hero(game::CellPos{46 * 64 + 32, 43 * 64 + 32, 0});
    for (int i = 0; i < 120; ++i) s.update(kDt);
    std::map<int32_t, std::vector<uint32_t>> packs;
    for (const game::Creature& c : s.population().creatures())
        if (c.origin == game::Origin::Fill && c.hostile && c.group) packs[c.group].push_back(c.id);
    check(!packs.empty(), fmt("Rudel mit Gruppennummer: %zu", packs.size()));
    if (packs.empty()) return;
    const std::vector<uint32_t>& pack = packs.begin()->second;
    check(packs.begin()->first >= 5000 && packs.begin()->first <= 10000 && pack.size() >= 2,
          fmt("Gruppe %d mit %zu Mitgliedern", packs.begin()->first, pack.size()));
    s.combat().script_health(pack[0], 0);
    size_t called = 0;
    for (size_t i = 1; i < pack.size(); ++i) {
        const game::CreatureFight* f = s.combat().fight(pack[i]);
        called += f && f->phase != game::CreatureFight::Phase::Idle;
    }
    check(called == pack.size() - 1, fmt("Nach dem Tod eines Mitglieds kämpfen %zu von %zu", called, pack.size() - 1));
}

// Waffen und Rüstung der Füllungen an den echten Daten: der Rüstungswechsel aus Rust.bin, die Bewegungen aus
// models.pak und die Typwahl nach Waffenart.
SACRED_TEST_DATA(combat_fill_armour) {
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    cfg.seed = 11;
    cfg.sync_sectors = true;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const GameData& g = s.data();
    for (const uint32_t t : g.wea.lists.at(71)) check(g.items[t].category() == 5, fmt("Pool 71: %u ist eine Waffe", t));
    // Pool 19 (dritter Platz der Goblinregel): der Wechsel gibt dem Goblin sein Stück oder nichts.
    int kept = 0, changed = 0, dropped = 0;
    bool stable = true;
    for (const uint32_t t : g.wea.lists.at(19)) {
        const uint32_t piece = game::armour_switch(g, 76, t);
        piece == 0 ? ++dropped : piece == t ? ++kept : ++changed;
        stable = stable && (!piece || g.weapons.find(piece)) && piece == game::armour_switch(g, 128, t);
    }
    std::printf("     Pool 19 für Goblins: %d behalten, %d getauscht, %d nichts\n", kept, changed, dropped);
    check(stable && kept + changed > 0, "Goblins tragen Stücke aus Pool 19, 128 wie 76");
    int own = 0;
    for (uint32_t t = 3089; t <= 3094; ++t) own += game::armour_switch(g, 76, t) != 0;
    check(own == 6, fmt("die eigene Liste der Goblins besteht den Wechsel: %d von 6", own));
    game::Combat& c = s.combat();
    check(c.model_has_motion(76, 0x54) && !c.model_has_motion(516, 0x54) && !c.model_has_motion(516, 0x72),
          "Goblinkrieger schlägt einhändig, der Hase nicht");
    uint32_t seed = 5;
    bool kinds = true;
    for (int i = 0; i < 40; ++i) {
        const uint32_t t = c.pick_fill_item(5, i % 2 ? 7 : 1, 5, seed);
        const WeaponRecord* w = g.weapons.find(t);
        kinds = kinds && w && w->weapon_kind == (i % 2 ? 7 : 1);
    }
    check(kinds, "Typwahl hält die Waffenart");
    // Die Goblinlager: jeder Goblinkrieger bewaffnet, ein Teil mit Rüstung.
    s.game().place_hero(game::CellPos{46 * 64 + 32, 43 * 64 + 32, 0});
    for (int i = 0; i < 120; ++i) s.update(kDt);
    int goblins = 0, worn = 0;
    std::map<int, std::pair<int, int>> by_type;  // Typ -> (Kreaturen, mit Gegenstand)
    for (const game::Creature& m : s.population().creatures()) {
        if (m.origin != game::Origin::Fill || !m.hostile) continue;
        ++by_type[m.type].first;
        by_type[m.type].second += !m.equipment.empty();
        if (m.type != 76) continue;
        ++goblins;
        for (const int32_t t : m.equipment)
            if (g.items[size_t(t)].category() != 5 && g.items[size_t(t)].category() != 13) {
                ++worn;
                break;
            }
    }
    for (const auto& kv : by_type)
        std::printf("     Füllung Typ %d: %d, davon mit Gegenstand %d\n", kv.first, kv.second.first, kv.second.second);
    check(goblins > 20 && worn > 0 && worn < goblins / 2,
          fmt("Rüstung der Goblinkrieger (Chance 25 %%): %d von %d", worn, goblins));
}

SACRED_TEST(combat_exe_rolls) {
    check(game::Combat::chain_marked(76) && game::Combat::chain_marked(512) && !game::Combat::chain_marked(313) &&
              !game::Combat::chain_marked(314),
          "Marke +0x25F: Goblinkrieger und Wolf ketten in einem von vier Fällen, die Diebe immer");
    bool gait = true, death = true;
    for (uint32_t s = 1; s <= 500; ++s) {
        rules::Random a(s), b(s);
        const bool run = game::Combat::come_on_runs(a, 2);
        const bool first = b.next() % 11 > 3, second = b.next() % 3 != 0;
        gait = gait && run == (first || second) && a.state() == b.state();
        rules::Random c(s), d(s);
        const bool undead = game::Combat::come_on_runs(c, 5);
        gait = gait && undead == (d.next() % 11 > 3) && c.state() == d.state();
        rules::Random e(s), g(s);
        const int slot = game::Combat::death_clip_slot(e, false);
        death = death && slot == (g.next() % 100 + 1 >= 50 ? 174 : 173) && e.state() == g.state();
        rules::Random h(s), i(s);
        const int with = game::Combat::death_clip_slot(h, true);
        const int base = i.next() % 100 + 1 >= 20 ? 174 : 173;
        const bool other = i.next() % 6 != 0;
        if (other && (i.next() & 1)) i.next();
        death = death && with == (other ? 228 : base) && h.state() == i.state();
    }
    check(game::Combat::bleeds(76, 8, 0) && game::Combat::bleeds(8, 1, 0) && !game::Combat::bleeds(1, 1, 0) &&
              !game::Combat::bleeds(32, 5, 0) && !game::Combat::bleeds(52, 10, 0) && !game::Combat::bleeds(76, 8, 3),
          "Blutfontäne: Goblin und Zwerg ja; Seraphim, Untote, Drachen, Teilesatz 3 nein (0x4281F0)");
    check(gait, "Herankommen: rand() % 11 > 3, dann rand() % 3 != 0 außer für Klasse 5");
    check(death, "Todesbewegung: Schwelle 50 ohne Platz 228, sonst 20, 228 in fünf von sechs mit ihren Folgewürfen");
    bool variants = true;
    int other = 0, of_three[3] = {};
    rules::Random seeds(5);  // kleine Startwerte hätten fast denselben ersten Wurf
    for (int n = 0; n < 2000; ++n) {
        const uint32_t s = uint32_t(seeds.next()) * 65537u + uint32_t(seeds.next());
        rules::Random a(s), b(s);
        const int k = game::Combat::attack_variant_roll(a, 2);
        const bool second = b.next() <= 6553;  // 6553 / 32767 <= 0,2 < 6554 / 32767
        if (second) b.next();
        variants = variants && k == (second ? 1 : 0) && a.state() == b.state();
        other += k;
        rules::Random c(s);
        ++of_three[game::Combat::attack_variant_roll(c, 3)];
        rules::Random d(s);
        variants = variants && game::Combat::attack_variant_roll(d, 1) == 0 && d.state() == s;
    }
    check(variants && other > 320 && other < 480 && of_three[1] > 100 && of_three[2] > 100,
          fmt("Angriffsvariante (0x546B6E): ohne Auswahl kein Wurf, in einem von fünf Fällen ein zweiter (%d von 2000)",
              other));
}

SACRED_TEST(combat_reach_sizes) {
    check(game::Combat::type_size(1, true) == 100 && game::Combat::type_size(2, false) == 120 &&
              game::Combat::type_size(4, true) == 110 && game::Combat::type_size(4, false) == 80 &&
              game::Combat::type_size(512, false) == 130 && game::Combat::type_size(52, false) == 480,
          "Größen für die Reichweite (0x4DBC60): Seraphim 100, Gladiator 120, Dunkelelfe 80/110, sonst 130");
    check((game::Combat::type_size(1, true) + game::Combat::type_size(512, false)) / 2 == 115,
          "Reichweite Seraphim gegen Wolf: ganzzahliges Mittel 115");
}

// ---------------------------------------------------------------------------------------------------------------
// Mit Spieldaten

SACRED_TEST_DATA(combat_motions) {
    Vfs vfs(game_dir, "");
    const GameData gd = GameData::load(vfs);
    ModelPak pak(vfs.require("PAK/models.pak"));
    scene::ActorModels am(pak);
    am.set_motion_table(&gd.motions);
    // MOTIONS.PAK: Satz o gehört zur Bewegung o (Feld +0x00 = o); die Felder der MotionDesc in models.pak sind bei
    // vielen Bewegungen leer (alle Angriffe der Stichprobe), wo sie gefüllt sind, stimmen sie mit dem Satz überein.
    int index_ok = 0, filled = 0, filled_same = 0, desc_empty_pak_set = 0;
    for (size_t o = 0; o < gd.motions.size(); ++o)
        if (gd.motions[o].index == o) ++index_ok;
    for (uint32_t i = pak.model_count() + 1; i < pak.count(); ++i) {
        const MdlEntry& e = pak.entry(i);
        const uint32_t ordinal = i - pak.model_count();
        if (e.data_size == 0 || ordinal >= gd.motions.size()) continue;
        float v = 0;
        pak.pak().read(e.offset + 0xA0, &v, 4);
        const float r = gd.motions[ordinal].hit_fraction(0);
        if (v != 0) {
            ++filled;
            if (v == r) ++filled_same;
        } else if (r != 0) {
            ++desc_empty_pak_set;
        }
    }
    std::printf(
        "     MOTIONS.PAK: Feld +0x00 = Satz bei %d von %zu; MotionDesc +0xA0 gefüllt bei %d (davon gleich %d), "
        "leer bei gesetztem Satz %d\n",
        index_ok, gd.motions.size(), filled, filled_same, desc_empty_pak_set);
    check(index_ok == int(gd.motions.size()), "MOTIONS.PAK Satz o hat die Kennung o");
    check(filled_same == filled && desc_empty_pak_set > 500,
          "Trefferzeitpunkt: MotionDesc leer oder gleich MOTIONS.PAK, die Werte stehen in MOTIONS.PAK");
    const int sera = pak.find("SERAPHIM");
    check(sera >= 0, "SERAPHIM in models.pak");
    // Waffe der Seraphim: Bastardschwert 7901, Waffenart 1 (einhändig), Angriffsplätze 79 + 5.
    const game::MotionTiming atk = am.fight_timing("SERAPHIM", game::FightMotion::Attack, 1, 0);
    const game::MotionTiming hit = am.fight_timing("SERAPHIM", game::FightMotion::Hit, 0, 0);
    const game::MotionTiming die = am.fight_timing("SERAPHIM", game::FightMotion::Death, 0, 174);
    const game::MotionTiming run = am.fight_timing("SERAPHIM", game::FightMotion::Run, 0, 0);
    const int slot = am.fight_slot(pak.entry(uint32_t(sera)), game::FightMotion::Attack, 1, 0);
    std::printf(
        "     Seraphim: Angriff Platz %d %.3f s Treffer %.3f/%.3f Faktor %.3f; Treffer %.3f s; Tod %.3f s; "
        "Laufen %.3f s Füße %.3f/%.3f\n",
        slot, atk.duration, atk.hit, atk.hit2, atk.speed, hit.duration, die.duration, run.duration, run.feet[0],
        run.feet[1]);
    check(slot == 84 || slot == 89 || slot == 79, fmt("Angriffsplatz der Klasse 1: 84 oder Rückfall (%d)", slot));
    check(atk.valid && atk.duration > 0.3 && atk.hit > 0.05f && atk.hit < 0.95f,
          "Angriffsbewegung der Seraphim mit Trefferzeitpunkt aus MOTIONS.PAK (+0x66 = MotionDesc +0xA0)");
    check(hit.valid && die.valid && run.valid, "Treffer (175), Tod (174) und Laufen vorhanden");
    const game::MotionTiming second = am.fight_timing("SERAPHIM", game::FightMotion::Attack, 1, 1);
    std::printf("     Seraphim: %d Angriffsvarianten, zweite %.3f s Treffer %.3f\n", atk.variants, second.duration,
                second.hit);
    check(atk.variants == 2 && am.fight_slot(pak.entry(uint32_t(sera)), game::FightMotion::Attack, 1, 1) == 85 &&
              second.valid && second.hit > 0.05f && second.hit < 0.95f,
          "Bastardschwert: zwei Angriffsplätze 84 und 85, jeder mit eigenem Trefferzeitpunkt");
    const game::MotionTiming wolf = am.fight_timing("WOLF", game::FightMotion::Attack, 0, 0);
    std::printf("     Wolf: Angriff %.3f s Treffer %.3f Faktor %.3f\n", wolf.duration, wolf.hit, wolf.speed);
    check(wolf.valid && wolf.hit > 0, "Angriffsbewegung des Wolfs");
}

SACRED_TEST_DATA(combat_item_flyer) {
    Fixture f(game_dir, 2026);
    f.clear_around(1500);
    const uint32_t lizard = f.weapon_test(855, 0, 35);
    auto* flyer = f.combat().ensure(lizard);
    flyer->phase = game::CreatureFight::Phase::Strike;
    flyer->hit_at = 0;
    flyer->swoop = true;
    f.run(0.15);
    check(!flyer->swoop && f.combat().arts().holds(lizard), "855 grounds and cages a swooping flight lizard");
}

SACRED_TEST_DATA(combat_item_exorcism) {
    for (const int effect : {0, 863}) {
        Fixture f(game_dir, 2026);
        f.clear_around(1500);
        const uint32_t skeleton = f.weapon_test(effect, 0, 32);
        f.combat().ensure(skeleton)->health = 1;
        f.combat().attack_until_dead(skeleton);
        for (int i = 0; i < 600 && !f.combat().stats().hero_hits; ++i) f.step();
        const int body = f.creature(skeleton)->type;
        check(effect ? body == 32 && f.combat().stats().kills == 1
                     : body == 112 && f.combat().fight(skeleton)->second_life == game::SecondLife::Pending,
              fmt("863 before the warrior rise roll, effect %d, body %d", effect, body));
    }
}

SACRED_TEST_DATA(combat_item_sight_stonewall) {
    Fixture f(game_dir, 2026);
    f.clear_around(1500);
    const uint32_t wolf = f.weapon_test(853, 861);
    auto* target = f.creature(wolf);
    target->hostile = true;
    target->x = f.hero().x + 900;
    target->y = f.hero().y;
    const auto map = hud::collect_map_scene(*f.s, f.in.get(), 720);
    check(std::any_of(map.dots.begin(), map.dots.end(),
                      [&](const auto& dot) { return dot.x == target->x && dot.y == target->y; }),
          "853 shows a hostile creature beyond the normal day radius");
    game::Combat::HeroHit hit;
    hit.attacker = wolf;
    hit.knock = 50;
    hit.hold = 3;
    f.combat().random().seed(115);
    const auto x = f.hero().x;
    f.combat().apply_remote_hit(hit);
    check(f.hero().x == x && !f.combat().spells().hero_held(), "861 blocks both knockback and its hold");
}

SACRED_TEST_DATA(combat_item_split_gold) {
    Fixture f(game_dir, 2026);
    f.clear_around(1500);
    const uint32_t wolf = f.weapon_test(846, 856);
    auto* victim = f.combat().ensure(wolf);
    victim->block.max_health = victim->health = 10000;
    const auto count = f.s->population().creatures().size();
    f.combat().attack_until_dead(wolf);
    for (int i = 0; i < 600 && !f.combat().stats().hero_hits; ++i) f.step();
    check(f.combat().fight(wolf)->split && f.s->population().creatures().size() == count + 1,
          "846 splits a target once");
    check(f.combat().stats().drops == 1, "856 drops gold before a kill");
    auto& arts = f.combat().arts();
    for (int i = 0; i < 10000; ++i) arts.queue_set_fireball(wolf);
    constexpr bool kBetweenTicks = false;
    arts.tick(0.001, kBetweenTicks);
    check(arts.visuals().size() == 32, "Set 61 limits ten thousand requests to 32 live missiles");
}

SACRED_TEST_DATA(combat_item_leech) {
    Fixture f(game_dir, 2026);
    f.clear_around(1500);
    const uint32_t wolf = f.weapon_test(841);
    f.combat().attack_until_dead(wolf);
    for (int i = 0; i < 600 && !f.combat().stats().hero_hits; ++i) {
        f.ch().set_health(30);
        f.step();
    }
    check(f.combat().stats().hero_hits == 1, "The sword hit");
    check(f.ch().health() > 31, "841 heals the attacker on the hit");
}

SACRED_TEST_DATA(combat_hero_kills) {
    Fixture f(game_dir, 2026);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const game::HeroFight& hf = cb.hero();
    const rules::CombatBlock& hb = f.ch().block();
    std::printf(
        "     Seraphim: Stufe %d, Leben %d, A %.2f D %.2f, phys %.2f-%.2f, Tempo %d, Waffe %u Klasse %d Profil %u\n",
        f.ch().level(), f.ch().health(), hb.attack, hb.defense, hb.damage_min[0], hb.damage_max[0], hb.attack_speed,
        hf.weapon_type, hf.weapon_class, hf.weapon_profile);
    check(f.ch().health() == 119 && hb.attack_speed == 154 && hf.weapon_type == 7901,
          "Heldin über HeroCharacter: Leben 119, Tempo 154, Bastardschwert 7901 in der Hand (rules_heroes)");
    // Wolf, der festgehalten wird: der Test zählt die Schläge und rechnet mit den Regeln nach (ohne Gegenschläge
    // zieht nur der Schlag der Heldin am Zufall).
    const uint32_t wolf = f.spawn(512, true, 3);
    check(wolf != 0, "Wolf neben der Heldin");
    game::CreatureFight* wf = cb.ensure(wolf);
    check(wf && wf->attackable, "Wolf ist angreifbar");
    f.hold(wolf);
    const int wolf_health = wf->health;
    const rules::CombatBlock wolf_block = wf->block;
    rules::Random r = cb.random();
    int left = wolf_health, expect = 0;
    while (left > 0 && expect < 100) {
        rules::StrikeContext ctx;
        ctx.attacker_player = true;
        ctx.attacker_weapon = true;
        game::Combat::attack_variant_roll(r, 2);  // je Schlag vor seiner Auflösung
        const rules::StrikeResult res = rules::resolve_strike(cb.balance(), r, hb, wolf_block, ctx);
        ++expect;
        if (res.hit) left -= res.damage;
    }
    const uint64_t strikes0 = cb.stats().hero_strikes;
    const double t = f.kill(wolf, 30);
    const int strikes = int(cb.stats().hero_strikes - strikes0);
    std::printf("     Wolf: Stufe %d, Leben %d, tot nach %d Schlägen (%llu Treffer) in %.2f s; Regeln: %d Schläge\n",
                wf->level, wolf_health, strikes, (unsigned long long)cb.stats().hero_hits, t, expect);
    check(!f.alive(wolf) && strikes == expect,
          fmt("Wolf stirbt nach %d Schlägen, wie die Regeln mit gleichem Zufall (%d)", strikes, expect));
    // Leiche: Todesbewegung, dann liegt sie, nach 20 s weg.
    f.run(4.0);
    check(cb.fight(wolf) && cb.fight(wolf)->phase == game::CreatureFight::Phase::Dead &&
              cb.pose(wolf).action == game::FightPose::Action::Dead,
          "nach der Todesbewegung liegt die Leiche");
    f.run(17.0);
    check(f.creature(wolf) == nullptr, "die Leiche ist nach 20 s verschwunden (fight.md \"The bodies' end\")");
    const auto ev = count_events(cb.take_events());
    check(ev.count(game::CombatEvent::Kind::Swing) && ev.count(game::CombatEvent::Kind::Woosh) &&
              ev.count(game::CombatEvent::Kind::Death) && ev.count(game::CombatEvent::Kind::Experience),
          "Ereignisse: Schlag, Woosh, Tod, Erfahrung");
    // Ein Hase (Seite 6, Freund der Helden) lässt sich nicht angreifen (fight.md "Sides").
    const uint32_t hare = f.spawn(516, false, 3);
    check(hare != 0 && !cb.attackable(hare) && !cb.attack(hare) && cb.nearest_enemy(600) != hare,
          "Hase: friedlich, nicht angreifbar");
}

// The walk order in a stroke (0x52F13D, 0x4EE030; oracle tools/oracle/scenarios/stroke-walk.txt): the stroke ends at
// once and its hit does not fall.
SACRED_TEST_DATA(combat_walk_cuts_the_stroke) {
    Fixture f(game_dir, 5);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    constexpr bool kHostile = true;
    const uint32_t wolf = f.spawn(512, kHostile, 3);
    game::CreatureFight* wf = cb.ensure(wolf);
    check(wf != nullptr, "a wolf beside the hero");
    if (!wf) return;
    f.hold(wolf);
    const int health = wf->health;
    check(cb.attack_until_dead(wolf), "the hero attacks");
    for (int i = 0; i < 600 && cb.hero().phase != game::HeroFight::Phase::Strike; ++i) f.step();
    check(cb.hero().phase == game::HeroFight::Phase::Strike, "the stroke has begun");
    const double x = f.hero().x, y = f.hero().y;
    cb.cut_for_walk();
    check(cb.hero().phase == game::HeroFight::Phase::Idle && cb.hero().target == 0, "stroke and attack are over");
    const double away = x < f.creature(wolf)->x ? -200 : 200;
    check(f.s->game().walk_to(x + away, y, 0), "a way from the wolf");
    f.run(2.0);
    check(std::fabs(f.hero().x - x) > 100, "the hero has walked");
    check(wf->health == health, "the wolf was not hit");
}

// Varianten und Treffer im Takt: eine festgehaltene Kreatur mit viel Leben, nur die Heldin würfelt.
SACRED_TEST_DATA(combat_variants_and_ticks) {
    Fixture f(game_dir, 11);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const uint32_t wolf = f.spawn(512, true, 2);
    game::CreatureFight* wf = cb.ensure(wolf);
    check(wf != nullptr, "Wolf neben der Heldin");
    f.hold(wolf);
    wf->health = wf->block.max_health = 1000000;
    cb.take_events();
    rules::Random r = cb.random();
    cb.attack_until_dead(wolf);
    uint64_t strikes = 0;
    int start = 0, first = 0, hits = 0, off_tick = 0, off_chain = 0, varied = 0, wrong = 0;
    // Takte zu 0,1 s sind sechs Bilder zu 1/60 s; Rundung verschiebt einen um höchstens ein Bild.
    const auto on_grid = [](int frames) { return frames % 6 == 0 || frames % 6 == 1 || frames % 6 == 5; };
    for (int frame = 0; frame < 60 * 40; ++frame) {
        f.step();
        if (cb.stats().hero_strikes != strikes) {
            strikes = cb.stats().hero_strikes;
            // 1.9 s / 1.925 less the blend of 0.2 s / 1.54: 52 frames, as measured in the original (SAC-3416).
            if (start && std::abs(frame - start - 52) > 1) ++off_chain;
            start = frame;
            if (!first) first = frame;
            const int want = game::Combat::attack_variant_roll(r, 2);
            if (cb.hero_pose().variant != want) ++wrong;
            varied += want;
            rules::StrikeContext ctx;
            ctx.attacker_player = true;
            ctx.attacker_weapon = true;
            rules::resolve_strike(cb.balance(), r, f.ch().block(), wf->block, ctx);
        }
        for (const game::CombatEvent& e : cb.take_events())
            if (e.kind == game::CombatEvent::Kind::Woosh) {
                ++hits;
                if (!on_grid(frame - first)) ++off_tick;
            }
    }
    std::printf(
        "     %llu strikes, %d of the second variant, %d hits, %d off the tick, %d starts not after 52 frames\n",
        (unsigned long long)strikes, varied, hits, off_tick, off_chain);
    check(strikes > 30 && wrong == 0 && varied > 0 && varied < int(strikes),
          "Variante je Schlag aus demselben Zufall wie die Regeln, beide kommen vor");
    check(hits >= int(strikes) - 1 && off_tick == 0, "hits fall on the world's tick of 0.1 s");
    check(off_chain == 0, "a chained strike starts in the frame the blend begins, not on the tick (0x594763)");
    const double per = strikes > 1 ? double(start - first) * kDt / double(strikes - 1) : 0.0;
    check(per > 0.855 && per < 0.88, fmt("%.3f s from strike to strike (original 0.867)", per));
}

SACRED_TEST_DATA(combat_creature_attacks) {
    Fixture f(game_dir, 7);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    // Feindlicher Wolf in 6 Zellen (etwa 320 Einheiten): bemerkt die stehende Heldin (bis 800), kommt heran, beißt.
    const uint32_t wolf = f.spawn(512, true, 6);
    check(wolf != 0, "Wolf in der Nähe");
    const int h0 = f.ch().health();
    double t = 0, engaged_at = -1, first_strike = -1;
    while (t < 20 && !cb.hero_dead()) {
        f.step();
        t += kDt;
        const game::CreatureFight* wf = cb.fight(wolf);
        if (wf && engaged_at < 0 && wf->phase != game::CreatureFight::Phase::Idle) engaged_at = t;
        if (cb.stats().creature_strikes > 0 && first_strike < 0) first_strike = t;
        if (cb.stats().creature_hits >= 3) break;
    }
    const game::CreatureFight* wf = cb.fight(wolf);
    std::printf(
        "     Wolf: Stufe %d, Leben %d, A %.2f, bemerkt nach %.2f s, erster Biss nach %.2f s, %llu Bisse, %llu "
        "Treffer, Schaden %lld, Heldin %d -> %d\n",
        wf ? wf->level : 0, wf ? wf->health : 0, wf ? wf->block.attack : 0.0f, engaged_at, first_strike,
        (unsigned long long)cb.stats().creature_strikes, (unsigned long long)cb.stats().creature_hits,
        (long long)cb.stats().damage_taken, h0, f.ch().health());
    check(engaged_at >= 0 && engaged_at < 0.5, "der Wolf bemerkt die Heldin beim Umsehen (alle 0,3 s, bis 800)");
    check(first_strike > 0 && cb.stats().creature_strikes >= 3, "er kommt heran und beißt");
    check(cb.stats().creature_hits >= 1 && f.ch().health() < h0, "Bisse ziehen der Heldin Leben ab (HeroCharacter)");
    check(f.creature(wolf) && f.creature(wolf)->fighting, "die KI des Wolfs ruht, der Kampf führt");
    const game::Creature* wc = f.creature(wolf);
    const double d = std::hypot(wc->x - f.hero().x, wc->y - f.hero().y);
    check(d <= cb.reach_to(wolf) + 15.0 + 1.0,
          fmt("er steht im Band R + 15 (Abstand %.0f, R %d)", d, cb.reach_to(wolf)));
    t = f.kill(wolf, 30);
    check(!cb.hero_dead() && !f.alive(wolf), fmt("die Heldin tötet den Wolf in %.1f s (Leben %d)", t, f.ch().health()));
    // Die KI eines Wildtiers bleibt: ein Hase flieht vor der Heldin wie bisher (actor_ai), der Kampf greift nicht ein.
    const uint32_t hare = f.spawn(516, false, 3);
    f.run(1.0);
    check(cb.fight(hare) == nullptr && f.creature(hare) && !f.creature(hare)->fighting,
          "Hase ohne Kampfzustand, die Tier-KI führt");
}

SACRED_TEST_DATA(combat_experience_loot) {
    Fixture f(game_dir, 99);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const int max0 = f.ch().max_health();
    // Erfahrung je Tötung gleich rules::kill_experience.
    const uint32_t gob = f.spawn(76, true, 3);
    game::CreatureFight* gf = cb.ensure(gob);
    check(gf != nullptr, "Goblinkrieger angelegt");
    rules::KillContext k;
    k.creature_level_bronze = gf->level;
    k.hero_level = 1;
    k.exp_a = f.s->data().creatures.find(76)->exp_a;
    k.exp_b = f.s->data().creatures.find(76)->exp_b;
    const uint32_t expect_xp = rules::kill_experience(cb.balance(), k);
    f.kill(gob);
    std::printf("     Goblinkrieger Stufe %d: Erfahrung %u (Regeln %u), Heldin Leben %d\n", gf->level,
                f.ch().experience(), expect_xp, f.ch().health());
    check(!f.alive(gob) && f.ch().experience() == expect_xp && expect_xp > 0,
          fmt("Erfahrung nach rules::kill_experience in HeroCharacter: %u", f.ch().experience()));
    // Stufenaufstieg: knapp unter die Grenze von Stufe 1, dann eine Tötung.
    cb.add_experience(rules::experience_for_level(1) - f.ch().experience() - 1);
    check(f.ch().level() == 1, "knapp unter 300 noch Stufe 1");
    const uint32_t gob2 = f.spawn(76, true, 3);
    f.kill(gob2);
    std::printf("     Stufe %d, Erfahrung %u, Höchstleben %d -> %d, Leben %d, Punkte %d/%d\n", f.ch().level(),
                f.ch().experience(), max0, f.ch().max_health(), f.ch().health(), f.ch().attribute_points(),
                f.ch().skill_points());
    check(f.ch().level() == 2 && cb.stats().level_ups == 1, "Stufe 2 nach der Tötung");
    check(f.ch().max_health() > max0 && f.ch().health() == f.ch().max_health(),
          "Höchstleben steigt, Leben voll (0x564D60)");
    check(f.ch().attribute_points() == 1 && f.ch().skill_points() >= 1, "ein Attributpunkt, Fertigkeitspunkte");
    // Beute: Goblins nacheinander, bis drei Gegenstände am Boden liegen (0,35 je gewöhnlicher Kreatur).
    int kills = 2;
    bool loot_first = true;
    while (cb.stats().drops < 3 && kills < 60 && !cb.hero_dead()) {
        const uint32_t g = f.spawn(76, true, 3);
        if (!g) break;
        cb.take_events();
        f.kill(g);
        int loot_at = -1, xp_at = -1, i = 0;
        for (const game::CombatEvent& e : cb.take_events()) {
            if (e.kind == game::CombatEvent::Kind::Loot && loot_at < 0) loot_at = i;
            if (e.kind == game::CombatEvent::Kind::Experience) xp_at = i;
            ++i;
        }
        if (loot_at >= 0) loot_first = loot_first && loot_at < xp_at;
        ++kills;
        f.run(0.5);
        if (f.ch().health() < f.ch().max_health() / 2) f.run(40);  // erholen
    }
    std::vector<interact::GroundItem> gi;  // ohne die Gegenstände, die Skripte selbst hingelegt haben
    for (const interact::GroundItem& g : f.in->ground_items())
        if (!g.scripted) gi.push_back(g);
    int gold = 0, items = 0, nearby = 0;
    for (const interact::GroundItem& g : gi) {
        if (g.item.gold > 0)
            ++gold;
        else
            ++items;
        for (const game::WorldObject& o : f.s->population().objects())
            if (o.id == g.object && !o.gone && std::hypot(o.px - f.hero().x, o.py - f.hero().y) < 400) ++nearby;
    }
    std::printf("     %d Tötungen, %llu Beutestücke, %zu am Boden (Gold %d, Gegenstände %d), %d nahe, Stufe %d\n",
                kills, (unsigned long long)cb.stats().drops, gi.size(), gold, items, nearby, f.ch().level());
    check(cb.stats().drops >= 3 && gi.size() == cb.stats().drops && cb.drops().empty(),
          "Beute (rules::roll_drops) legt die Interaktion vollständig als Bodengegenstände ab");
    check(nearby == int(gi.size()), "jedes Stück liegt bei seiner Leiche");
    check(loot_first, "die Beute fällt vor der Erfahrung (0x533BA8)");
    check(!cb.hero_dead(), "die Heldin überlebt die Goblins");
}

SACRED_TEST_DATA(combat_hero_death) {
    Fixture f(game_dir, 5);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    check(f.ch().inventory().gold() == 0, "ein neues Spiel beginnt ohne Gold");
    const uint32_t gold0 = 5000;
    f.ch().inventory().set_gold(gold0);
    // Ein Goblinkrieger auf Stufe 40 ist zu stark für die Heldin auf Stufe 1.
    const uint32_t gob = f.spawn(76, true, 4);
    game::CreatureFight* gf = cb.ensure(gob);
    gf->level = 40;
    gf->block = rules::compute_creature_block(cb.balance(), *f.s->data().creatures.find(76), 40);
    gf->health = gf->block.max_health;
    double t = 0;
    while (t < 60 && !cb.hero_dead()) {
        f.step();
        t += kDt;
    }
    std::printf("     Heldin stirbt nach %.1f s (%llu Treffer, Schaden %lld), Gold %u -> %u\n", t,
                (unsigned long long)cb.stats().creature_hits, (long long)cb.stats().damage_taken, gold0,
                f.ch().inventory().gold());
    check(cb.hero_dead() && cb.stats().hero_deaths == 1 && f.ch().health() == 0, "die Heldin stirbt");
    check(f.ch().inventory().gold() == gold0 - gold0 / 20, "Goldverlust 1/20 auf Bronze (0x53E4A8): 5.000 -> 4.750");
    check(cb.hero_pose().action == game::FightPose::Action::Dying, "Todesbewegung");
    f.run(4.0);
    check(cb.hero_dead() && cb.hero_pose().action == game::FightPose::Action::Dead, "nach 4 s liegt sie noch");
    check(cb.fight(gob)->phase == game::CreatureFight::Phase::Idle, "der Goblin lässt ab");
    f.run(1.2);
    const game::CellPos st = f.s->start_cell();
    check(!cb.hero_dead() && f.ch().health() == f.ch().max_health() && f.hero().cell_x() == st.x &&
              f.hero().cell_y() == st.y && f.hero().floor == st.floor,
          fmt("nach 5 s an der Startzelle (%d, %d, %d) mit vollem Leben", f.hero().cell_x(), f.hero().cell_y(),
              f.hero().floor));
    const auto ev = count_events(cb.take_events());
    check(ev.count(game::CombatEvent::Kind::HeroDeath) == 1 && ev.count(game::CombatEvent::Kind::Respawn) == 1,
          "Ereignisse Tod und Rückkehr");
    check(f.ch().level() == 1 && f.ch().experience() == 0, "Stufe und Erfahrung bleiben");
}

SACRED_TEST_DATA(combat_regeneration) {
    Fixture f(game_dir, 11);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    f.ch().set_health(60);
    // Ohne Feind (RegNoEnemy 128): Wert 2 a3, Gewinn acc >> 12 je 4.096 (rules::RegenAccumulator).
    f.run(10.0);
    const int h = f.ch().health();
    const int value = 2 * f.ch().block().attributes[rules::kPhysRegen];
    const double per_s = double(value) * 128.0 / 4096.0;
    std::printf("     Regeneration ohne Feind: 60 -> %d in 10 s (Wert %d, Rate 128: etwa %.2f je Sekunde)\n", h, value,
                per_s);
    check(h > 60 && std::fabs(double(h - 60) - per_s * 10.0) <= 2.0, "Leben steigt mit RegNoEnemy");
    // Mit einem wachen Feind in der Nähe (RegEnemyNear 48) langsamer.
    f.ch().set_health(60);
    const uint32_t gob = f.spawn(76, true, 16, false);  // etwa 860 bis 1.000 Einheiten: über der Weckweite 800
    check(gob != 0, "Goblin in 16 Zellen");
    if (!gob) return;
    f.creature(gob)->fighting = true;  // KI fest, er greift nicht an
    f.run(10.0);
    const int h2 = f.ch().health();
    std::printf("     mit Feind bis 1.000: 60 -> %d in 10 s (Rate 48: etwa %.2f je Sekunde)\n", h2,
                value * 48.0 / 4096.0);
    check(h2 > 60 && h2 - 60 < h - 60, "RegEnemyNear langsamer als RegNoEnemy");
    (void)cb;
}

SACRED_TEST_DATA(combat_sound_events) {
    Fixture f(game_dir, 3);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    // Schritte beim Laufen: Profil 103 (Seraphim, Typ 1), Gruppe Gras.
    cb.take_events();
    f.s->game().walk_to(game::cell_center_units(3237), game::cell_center_units(2537), 0);
    f.run(2.0);
    int steps = 0;
    uint32_t step_profile = 0;
    for (const game::CombatEvent& e : cb.take_events())
        if (e.kind == game::CombatEvent::Kind::Footstep) {
            ++steps;
            step_profile = e.profile;
        }
    std::printf("     Schritte in 2 s Laufen: %d, Profil %u\n", steps, step_profile);
    check(steps >= 2 && step_profile == 103, "Schritte der Seraphim mit Profil 103 (sound.md, Typen 1, 6, 7, 9)");
    // Kampfgeräusche: Wolf greift an, die Heldin schlägt zurück.
    const uint32_t wolf = f.spawn(512, true, 3);
    std::map<int, int> groups;
    std::map<uint32_t, int> profiles;
    double t = 0;
    while (t < 15 && !cb.hero_dead()) {
        f.step();
        t += kDt;
        for (const game::CombatEvent& e : cb.take_events())
            if (e.profile) {
                ++groups[e.group];
                ++profiles[e.profile];
            }
        if (t > 4 && f.alive(wolf)) cb.attack_until_dead(wolf);
    }
    std::string list;
    for (const auto& p : profiles) list += fmt(" %u:%d", p.first, p.second);
    std::printf("     Tonprofile im Kampf:%s\n", list.c_str());
    check(groups[5] > 0 && (groups[1] > 0 || groups[2] > 0), "WOOSH (5) und HIT (1) bzw. PARADE (2) im Kampf");
    check(profiles.count(500) > 0 && profiles.count(503) > 0,
          "Woosh nach Waffenklasse: 500 (einhändig, Heldin), 503 (unbewaffnet, Wolf)");
}

SACRED_TEST_DATA(combat_hit_reach) {
    // Der Schlag eines Spielers trifft bis 1,5 R, der einer Kreatur bis 3 R (0x4E6706): bei 2 R trifft nur sie.
    Fixture f(game_dir, 21);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const uint32_t gob = f.spawn(76, true, 2);
    f.hold(gob);
    cb.attack(gob);
    for (int i = 0; i < 600 && cb.hero().phase != game::HeroFight::Phase::Strike; ++i) f.step();
    check(cb.hero().phase == game::HeroFight::Phase::Strike, "die Heldin schlägt zu");
    const double distant = 2.0 * cb.reach_to(gob);
    f.creature(gob)->x = f.hero().x + distant;
    f.creature(gob)->y = f.hero().y;
    const int health = cb.fight(gob)->health;
    cb.take_events();
    f.run(1.5);
    check(count_events(cb.take_events())[game::CombatEvent::Kind::Woosh] == 0 && cb.fight(gob)->health == health,
          "Heldin: Ziel bei 2 R wird nicht getroffen");
    f.creature(gob)->gone = true;
    const uint32_t gob2 = f.spawn(76, true, 2);
    for (int i = 0; i < 600 && (!cb.fight(gob2) || cb.fight(gob2)->phase != game::CreatureFight::Phase::Strike); ++i)
        f.step();
    check(cb.fight(gob2) && cb.fight(gob2)->phase == game::CreatureFight::Phase::Strike, "der Goblin schlägt zu");
    f.creature(gob2)->x = f.hero().x + 2.0 * cb.reach_to(gob2);
    f.creature(gob2)->y = f.hero().y;
    cb.take_events();
    f.run(1.0);
    check(count_events(cb.take_events())[game::CombatEvent::Kind::Woosh] >= 1, "Goblin: Ziel bei 2 R wird getroffen");
}

SACRED_TEST_DATA(combat_thief_chains) {
    // Die Diebe des Starts (313, mit Dolch) tragen keine Marke: solange die Heldin nah steht, ketten sie jeden Schlag.
    Fixture f(game_dir, 31);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const uint32_t thief = f.spawn(313, true, 3);
    check(thief != 0, "Dieb neben der Heldin");
    uint64_t seen = 0;
    int chained = 0, fresh = 0;
    for (int i = 0; i < 20 * 60 && seen < 6; ++i) {
        f.step();
        f.ch().set_health(f.ch().max_health());
        const game::CreatureFight* tf = cb.fight(thief);
        if (cb.stats().creature_strikes != seen && tf) {
            seen = cb.stats().creature_strikes;
            (tf->chained ? chained : fresh)++;
        }
    }
    check(seen >= 6 && fresh == 1 && chained == int(seen) - 1,
          fmt("%llu Schläge, davon %d gekettet", (unsigned long long)seen, chained));
}

// Ein Schlag über die KI kommt zwei Takte nach dem Ende des vorigen, ein geketteter sofort: im Original 89 bis 93
// gegen 77 bis 82 Bilder zwischen den Anfängen.
SACRED_TEST_DATA(combat_unchained_pause) {
    Fixture f(game_dir, 31);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    const uint32_t gob = f.spawn(76, true, 2);  // mit Marke: kettet in einem von vier Fällen
    uint64_t seen = 0;
    int last = -1, chained_max = 0, fresh_min = 100000;
    for (int i = 0; i < 90 * 60 && seen < 20; ++i) {
        f.step();
        f.ch().set_health(f.ch().max_health());
        const game::CreatureFight* g = cb.fight(gob);
        if (cb.stats().creature_strikes == seen || !g) continue;
        seen = cb.stats().creature_strikes;
        if (last >= 0 && i - last < 150) {  // längere Lücken: er musste erst wieder herankommen
            if (g->chained)
                chained_max = (std::max)(chained_max, i - last);
            else
                fresh_min = (std::min)(fresh_min, i - last);
        }
        last = i;
    }
    check(chained_max > 0 && fresh_min - chained_max >= 11,
          fmt("Schlagabstand: gekettet höchstens %d, über die KI mindestens %d Bilder", chained_max, fresh_min));
}

// Gegner zeigen ihre Rüstung: jedes Teil mit Modell bekommt seinen Platz, die Waffe die rechte Hand.
SACRED_TEST_DATA(creature_armour_drawn) {
    const Fixture f(game_dir, 3);
    const GameData& g = f.s->data();
    const auto first = [&](int category) {
        for (size_t t = 1; t < g.items.size(); ++t)
            if (g.items[t].category() == category && !g.items[t].name().empty()) return int32_t(t);
        return int32_t(0);
    };
    const int32_t armour = first(rules::cat::Armour), helmet = first(rules::cat::Helmet);
    const OutfitSlots slots = scene::creature_slots(g.items, g.weapons, {1712, armour, helmet});
    check(armour && helmet && slots[rules::kArmour] == uint32_t(armour) && slots[rules::kHelmet] == uint32_t(helmet) &&
              slots[rules::kRightHand] == 1712,
          "Rüstung, Helm und Dolch liegen in ihren Plätzen");
    check(hero_outfit(g.items, 0, slots).size() == 3, "alle drei Teile werden gezeichnet");
}

// Die zwei Diebe aus Sector50040Init: 314 hält den Dolch 1712, 313 den kurzen Bogen 1732. Schaden, A und Bewegung
// kommen von der Waffe, die waffenlosen Boni aus Creature.pak fallen weg.
SACRED_TEST_DATA(combat_thief_weapons) {
    Fixture f(game_dir, 3);
    f.s->game().place_hero(game::CellPos{3224, 2612, 0});
    f.run(0.5);
    game::Combat& cb = f.combat();
    const GameData& g = f.s->data();
    int found = 0, drawn = 0;
    for (const game::Creature& c : f.s->population().creatures()) {
        if (c.gone || (c.type != 313 && c.type != 314) || c.equipment.empty()) continue;
        if (std::abs(c.cell_x() - 3222) > 6 || std::abs(c.cell_y() - 2621) > 6) continue;
        const uint32_t type = c.type == 314 ? 1712u : 1732u;
        const int hand = c.type == 314 ? 13 : 12;  // der Bogen sitzt links
        const WeaponRecord* w = g.weapons.find(type);
        const std::vector<OutfitPiece> pieces =
            hero_outfit(g.items, 0, creature_hands(g.items, g.weapons, c.equipment));
        if (pieces.size() == 1 && pieces[0].slot == hand && pieces[0].type == type && f.pak->find(pieces[0].model) >= 0)
            ++drawn;
        const game::CreatureFight* cf = cb.ensure(c.id);
        if (!cf || !w) continue;
        const CreatureRecord* rec = g.creatures.find(uint32_t(c.type));
        const rules::CombatBlock bare = rules::compute_creature_block(cb.balance(), *rec, cf->level);
        const std::string model = f.s->types().get(c.type).model;
        const int wc = cb.pose(c.id).weapon_class;
        const int slot =
            f.models->fight_slot(f.pak->entry(uint32_t(f.pak->find(model))), game::FightMotion::Attack, wc, 0);
        std::printf(
            "     Dieb %d, Stufe %d, %s Klasse %d: phys %.1f-%.1f (waffenlos %.1f-%.1f), A %.1f (%.1f), Tempo %d, "
            "Angriffsplatz %d\n",
            c.type, cf->level, g.items[type].name().c_str(), wc, cf->block.damage_min[0], cf->block.damage_max[0],
            bare.damage_min[0], bare.damage_max[0], cf->block.attack, bare.attack, cf->block.attack_speed, slot);
        if (cf->block.damage_max[0] > 0 && cf->block.damage_max[0] != bare.damage_max[0] &&
            cf->block.attack > bare.attack && wc == int(w->weapon_kind) && slot == 79 + 5 * wc &&
            f.models->fight_timing(model, game::FightMotion::Attack, wc, 0).valid)
            ++found;
    }
    check(found == 2, fmt("beide Diebe rechnen mit ihrer Waffe und haben dafür eine Angriffsbewegung (%d)", found));
    check(drawn == 2, "der Dolch hängt in der rechten, der Bogen in der linken Hand");
}

SACRED_TEST(combat_weapon_skill) {
    using rules::weapon_skill_for;
    check(weapon_skill_for(0, 0, false) == 24 && weapon_skill_for(1, 2, false) == 4 &&
              weapon_skill_for(1, 5, false) == 5 && weapon_skill_for(2, 21, false) == 3 &&
              weapon_skill_for(7, 25, false) == 7 && weapon_skill_for(10, 2, false) == 13 &&
              weapon_skill_for(1, 2, true) == 6,
          "Fertigkeit zur Waffe (0x578ED0)");
}

SACRED_TEST_DATA(combat_champion_and_flight) {
    Fixture f(game_dir, 41);
    f.clear_around(1500);
    game::Combat& cb = f.combat();
    // Champions nur aus Füllungen (0x47E6B7), mit der Stufe des Gegners + 2 (0x550E50).
    int script = 0, fill = 0;
    bool level = true;
    for (int i = 0; i < 800; ++i) {
        game::Creature c;
        c.type = 76;
        c.hostile = true;
        c.flags = 1u;
        c.flags_set = true;
        c.origin = i < 400 ? game::Origin::Init : game::Origin::Fill;
        c.x = c.home_x = f.hero().x + 3000;
        c.y = c.home_y = f.hero().y + 3000;
        const uint32_t id = f.s->population().add_creature(c).id;
        const game::CreatureFight* g = cb.ensure(id);
        if (g && g->block.champion) {
            (i < 400 ? script : fill)++;
            level = level && g->level == 3;
        }
        f.creature(id)->gone = true;
    }
    check(script == 0 && fill > 0 && level,
          fmt("Champions: %d von 400 aus CreateNPC, %d von 400 aus FillSector, Stufe 3", script, fill));
    f.s->population().compact();
    // Flucht bei einem Drittel des Lebens, nicht für die Klasse 5 (Untote).
    int32_t undead = 0;
    for (int32_t t = 30; t < 60 && !undead; ++t) {
        const CreatureRecord* rec = f.s->data().creatures.find(uint32_t(t));
        if (rec && rec->creature_class == 5) undead = t;
    }
    check(undead != 0, "ein Typ der Klasse 5");
    auto flights = [&](int32_t type) {
        // Eine Richtung, in der der Fluchtweg (700 Einheiten) frei ist: sonst bleibt die Kreatur stehen.
        const uint32_t id = f.spawn(type, true, 2);
        game::Creature* c = f.creature(id);
        game::Terrain& t = f.s->terrain();
        const int hx = f.hero().cell_x(), hy = f.hero().cell_y();
        static const int dx[8] = {1, 0, -1, 0, 1, -1, 1, -1}, dy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
        for (int k = 0; k < 8 && c; ++k) {
            const game::CellPos near_cell{hx + 2 * dx[k], hy + 2 * dy[k], 0};
            const game::CellPos far_cell{hx + 15 * dx[k], hy + 15 * dy[k], -1};
            if (!t.walkable(near_cell.x, near_cell.y, 0) || !game::straight_line(t, near_cell, far_cell, nullptr))
                continue;
            c->x = c->home_x = game::cell_center_units(near_cell.x);
            c->y = c->home_y = game::cell_center_units(near_cell.y);
            break;
        }
        if (!cb.ensure(id)) return uint64_t(0);
        const uint64_t before = cb.stats().flights;
        for (int i = 0; i < 60 * 60 && cb.stats().flights == before; ++i) {
            f.step();
            f.ch().set_health(f.ch().max_health());
            if (cb.fight(id)) cb.ensure(id)->health = (std::max)(1, cb.fight(id)->block.max_health / 4);
        }
        f.creature(id)->gone = true;
        f.run(0.2);
        return cb.stats().flights - before;
    };
    const uint64_t goblin = flights(76), skeleton = flights(undead);
    check(goblin >= 1 && skeleton == 0, fmt("Flucht: Goblin %llu, Untoter Typ %d %llu", (unsigned long long)goblin,
                                            undead, (unsigned long long)skeleton));
}

// Was die Musik vom Kampf sieht (flow::survey_foes): ein Goblin neben dem Helden zählt als beteiligt, sobald er
// angreift; die Erhebung legt selbst keine Kampfzustände an und würfelt nicht.
SACRED_TEST_DATA(combat_music_survey) {
    Fixture f(game_dir, 3);
    f.clear_around(3000);
    flow::FoeSurvey foes = flow::survey_foes(*f.s);
    check(foes.engaged == 0 && !foes.threat && foes.hero_level == 1, "ohne Kreaturen kein Kampf");
    const uint32_t gob = f.spawn(76, true, 3);
    check(gob != 0, "Goblin in 3 Zellen");
    if (!gob) return;
    const uint32_t before = f.combat().random().state();
    foes = flow::survey_foes(*f.s);
    check(foes.threat && !f.combat().fight(gob) && f.combat().random().state() == before,
          "ein Feind in der Nähe: bedrohlich, ohne Kampfzustand und ohne Wurf");
    f.combat().set_hero_protected(true);
    f.run(2.0);
    foes = flow::survey_foes(*f.s);
    check(foes.engaged == 1 && foes.highest >= 1,
          fmt("er greift an: beteiligt %d, Stufe %d", foes.engaged, foes.highest));
    f.creature(gob)->gone = true;
    f.s->population().compact();
    foes = flow::survey_foes(*f.s);
    check(foes.engaged == 0 && !foes.threat, "fort: wieder Ruhe");
    // Der ganze Weg wie in der Hauptschleife, ohne Gerät: eine Horde bringt die Kampfmusik, ist sie fort, endet sie.
    flow::Soundtrack sound;
    flow::FlowRequest enter;
    enter.kind = flow::FlowRequest::Kind::EnterGame;
    sound.follow(enter);
    const auto play = [&](double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) {
            f.step();
            sound.combat(f.combat().take_events());
            const SectorKey* sector =
                f.s->store().archive().find(f.hero().cell_x() / kSectorCells, f.hero().cell_y() / kSectorCells);
            sound.update(kDt, sector, {12 * 60, flow::survey_foes(*f.s)});
        }
    };
    play(1.0);
    const std::string calm = sound.music();
    std::vector<uint32_t> horde;
    horde.reserve(10);
    for (int i = 0; i < 10; ++i) horde.push_back(f.spawn(76, true, 2 + i % 3));
    play(12.0);
    std::printf("     Horde: %d beteiligt, %s -> %s\n", flow::survey_foes(*f.s).engaged, calm.c_str(),
                sound.music().c_str());
    check(sound.fighting() && sound.music().compare(0, 11, "MUSIC_FIGHT") == 0, "Kampfmusik bei der Horde");
    for (uint32_t id : horde)
        if (game::Creature* c = f.creature(id)) c->gone = true;
    f.s->population().compact();
    play(1.0);
    check(!sound.fighting() && sound.music() == calm, "ohne Gegner zurück zur Atmosphäre (" + sound.music() + ")");
}
