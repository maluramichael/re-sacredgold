// Todes- und Sichtfunktionen der Kreaturen (CreateNPC 05 und 60, Karte 3592, docs/module-script.md) an der ersten
// Quest der Seraphim: die sieben Räuber hinter der Abtei zählen sich über "tot1" selbst, die Magierin meldet sich beim
// ersten Sehen, und beides übersteht Speichern und Laden, auch aus Ständen ohne den Abschnitt CFUN.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/path.h"
#include "game/save_io.h"
#include "game/savegame.h"
#include "game/sector_store.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "re/inflate.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr double kDt = 1.0 / 60.0;
constexpr int32_t kRaiderGroup = 10;

struct Abbey {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Abbey(const std::string& dir) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.hero.name = "Testheldin";
        cfg.seed = 3592;
        cfg.sync_sectors = true;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        s->combat().set_hero_protected(true);
    }
    void run(double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) {
            s->update(kDt);
            in->update(kDt);
        }
    }
    // Die Räuber des Startskripts (Gruppe 10) in der Reihenfolge ihrer Datensätze.
    std::vector<uint32_t> raiders() const {
        std::vector<uint32_t> out;
        for (const game::Creature& c : s->population().creatures())
            if (c.group == kRaiderGroup && c.origin == game::Origin::Start) out.push_back(c.id);
        return out;
    }
    game::Creature* creature(uint32_t id) {
        for (game::Creature& c : s->population().creatures())
            if (c.id == id) return &c;
        return nullptr;
    }
    void hero_to(double ux, double uy) {
        s->game().place_hero(game::CellPos{game::unit_to_cell(ux), game::unit_to_cell(uy), 0});
        s->run_pending_sectors();
    }
    void kill(uint32_t id) {
        const game::Creature* c = creature(id);
        if (!c) return;
        hero_to(c->x + 2 * game::kCellUnits, c->y);
        s->combat().attack_until_dead(id);
        for (int i = 0; i < 90 * 60; ++i) {
            const game::Creature* now = creature(id);
            if (!now || now->dead) break;
            // Die Gruppe kommt nach dem ersten Tod dazu (Alarm, 0x46AE70): versperrt sie den Weg, verfällt der Befehl.
            if (s->combat().hero().target != id) s->combat().attack_until_dead(id);
            run(kDt);
        }
        run(0.2);
    }
    int32_t var(const char* name) const {
        int32_t v = -1;
        s->interpreter().get_var(name, v);
        return v;
    }
    // Wie der Knopf der Novizin: nimmt Quest 9 an.
    void accept() { s->interpreter().run_function("exit01"); }
};

}  // namespace

SACRED_TEST_DATA(creature_functions_death) {
    Abbey a(game_dir);
    const std::vector<uint32_t> ids = a.raiders();
    check(ids.size() == 7, "sieben Räuber der Gruppe 10 aus dem Startskript");
    if (ids.size() != 7) return;
    int tot1 = 0, mage = 0;
    for (const uint32_t id : ids) {
        const game::Creature* c = a.creature(id);
        tot1 += c->death_function == "tot1";
        mage += c->death_function == "tot1_1" && c->sight_function == "onseeall_1" && c->sight_pending;
    }
    check(tot1 == 6 && mage == 1, "CreateNPC 05 und 60: sechsmal tot1, die Magierin tot1_1 und onseeall_1");

    a.accept();
    check((a.s->interpreter().quest_flags(9) & script::kQuestEntered) != 0 && a.var("09gruppe") == 0,
          "Quest 9 läuft, noch kein Räuber gezählt");
    for (size_t i = 0; i < ids.size(); ++i) {
        a.kill(ids[i]);
        const game::Creature* c = a.creature(ids[i]);
        check((!c || (c->dead && c->death_function.empty())) && a.var("09gruppe") == int32_t(i + 1),
              "die Todesfunktion lief einmal: Räuber " + std::to_string(i + 1));
        check(((a.var("09") >> 2) & 1) == (i + 1 == ids.size() ? 1 : 0),
              "Questbit 2 von 09 erst nach dem siebten: Räuber " + std::to_string(i + 1));
    }
    check(a.s->host().group_is_dead(kRaiderGroup), "GroupIsDead zählt die liegenden Leichen als tot (0x549080)");
}

SACRED_TEST_DATA(creature_functions_sight) {
    Abbey a(game_dir);
    uint32_t mage = 0;
    for (const uint32_t id : a.raiders())
        if (!a.creature(id)->sight_function.empty()) mage = id;
    check(mage != 0, "die Magierin hat eine Sichtfunktion");
    if (!mage) return;
    // Nur sie steht da, still und jedes Bild in die gewünschte Richtung gewandt.
    for (game::Creature& c : a.s->population().creatures())
        if (c.id != mage && c.group == kRaiderGroup) c.gone = true;
    game::Creature* m = a.creature(mage);
    const double x = m->x, y = m->y;
    const auto facing = [&](double degrees) {
        game::Creature* c = a.creature(mage);
        c->x = c->home_x = x;
        c->y = c->home_y = y;
        c->way.clear();
        c->next = 0;
        c->fighting = true;  // die KI dreht sie nicht
        game::heading_to_grid(degrees, c->dir_x, c->dir_y);
        // Wer schon kämpft, wird nicht mehr geweckt (0x5477EF): jedes Bild wieder ohne Ziel.
        a.s->combat().ensure(mage)->phase = game::CreatureFight::Phase::Idle;
    };
    // Der Held drei Zellen neben ihr, wo ein gerader Weg zwischen beiden frei ist.
    const int mx = game::unit_to_cell(x), my = game::unit_to_cell(y);
    static const int dx[8] = {1, 0, -1, 0, 1, -1, 1, -1}, dy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
    int dir = -1;
    for (int k = 0; k < 8 && dir < 0; ++k) {
        a.hero_to(game::cell_center_units(mx + 3 * dx[k]), game::cell_center_units(my + 3 * dy[k]));
        if (game::straight_line(a.s->terrain(), game::CellPos{mx, my, 0},
                                game::CellPos{mx + 3 * dx[k], my + 3 * dy[k], -1}, nullptr))
            dir = k;
    }
    check(dir >= 0, "freier Blick zum Helden in einer Richtung");
    if (dir < 0) return;
    // Richtung zu ihm als Winkel auf dem Bildschirm (Umkehrung von heading_to_grid).
    const double toward =
        std::atan2((dx[dir] + dy[dir]) / 4.0, (dx[dir] - dy[dir]) / 2.0) * 180.0 / 3.14159265358979323846;
    for (int i = 0; i < 60; ++i) {
        facing(toward + 180);
        a.run(kDt);
    }
    const int32_t seen = a.var("onseeall");
    check(a.creature(mage)->sight_pending && (seen < 0 || (seen & 2) == 0), "im Rücken: sie sieht ihn nicht");
    for (int i = 0; i < 60 && a.creature(mage)->sight_pending; ++i) {
        facing(toward);
        a.run(kDt);
    }
    a.run(kDt);
    check(!a.creature(mage)->sight_pending && (a.var("onseeall") & 2) != 0,
          "vor ihren Augen: onseeall_1 läuft und setzt ihr Bit");
}

SACRED_TEST_DATA(creature_functions_saved) {
    std::vector<uint8_t> buf;
    std::vector<uint32_t> ids;
    {
        Abbey a(game_dir);
        ids = a.raiders();
        if (ids.size() != 7) return;
        a.accept();
        a.kill(ids[0]);
        // Eine geänderte Funktion, die nur der Stand kennen kann.
        a.creature(ids[1])->death_function = "tot1_1";
        buf = game::save_session(*a.s);
    }
    std::string err;
    {
        Abbey b(game_dir);
        check(game::load_session_state(*b.s, ByteView(buf.data(), buf.size()), &err), "Stand lädt " + err);
        const game::Creature* dead = b.creature(ids[0]);
        check(dead && dead->dead && dead->death_function.empty(), "der Tote bleibt tot und ohne Funktion");
        check(b.creature(ids[1])->death_function == "tot1_1" && b.creature(ids[2])->death_function == "tot1",
              "die Funktionen kommen aus dem Stand");
        b.kill(ids[2]);
        check(b.var("09gruppe") == 2, "nach dem Laden zählt der nächste weiter");
    }
    // Stand von früher: derselbe Puffer ohne den Abschnitt CFUN.
    const ByteView body = game::find_save_section(ByteView(buf.data(), buf.size()), game::save_tag('C', 'F', 'U', 'N'));
    check(body.data != nullptr, "der Stand hat den Abschnitt CFUN");
    if (!body.data) return;
    const size_t at = size_t(body.data - buf.data()) - 8;
    buf.erase(buf.begin() + std::ptrdiff_t(at), buf.begin() + std::ptrdiff_t(at + 8 + body.size));
    const size_t end = buf.size() - 12;
    const uint32_t crc = re::crc32(buf.data(), end);
    std::memcpy(buf.data() + end + 8, &crc, 4);
    Abbey c(game_dir);
    check(game::load_session_state(*c.s, ByteView(buf.data(), buf.size()), &err), "alter Stand lädt " + err);
    check(c.creature(ids[1])->death_function == "tot1" && c.creature(ids[2])->death_function == "tot1",
          "ohne Abschnitt gelten die Funktionen der frischen Sitzung");
    c.kill(ids[1]);
    check(c.var("09gruppe") == 2, "und die Quest zählt weiter");
}

// Karte 3603: mit der Magierin (tot1_1) schickt GroupGoto die übrigen Räuber ins Lager bei (3202, 2475), auch aus
// dem Kampf.
SACRED_TEST_DATA(creature_functions_group_goto) {
    const double gx = game::cell_center_units(3202), gy = game::cell_center_units(2475);
    {
        // Die Ziele: das erste Mitglied am Ort, die anderen (20, 20) bzw. (40, 40) gedreht daneben, die Koordinaten
        // danach abgeschnitten (bis 1,4 weiter).
        Abbey a(game_dir);
        a.accept();
        a.s->interpreter().run_function("tot1_1");
        const std::vector<uint32_t> ids = a.raiders();
        for (size_t i = 0; i < ids.size(); ++i) {
            const game::Creature* c = a.creature(ids[i]);
            const double off = std::hypot(c->goto_x - gx, c->goto_y - gy);
            check(c->goto_pending && off <= (i == 0  ? 0.01
                                             : i < 5 ? 30.0
                                                     : 58.0),
                  "Ziel von Mitglied " + std::to_string(i) + ": " + std::to_string(off));
        }
    }
    Abbey a(game_dir);
    uint32_t mage = 0;
    std::vector<uint32_t> others;
    for (const uint32_t id : a.raiders()) {
        if (a.creature(id)->death_function == "tot1_1")
            mage = id;
        else
            others.push_back(id);
    }
    check(mage != 0 && others.size() == 6, "die Magierin und sechs weitere");
    if (!mage || others.size() != 6) return;
    a.accept();
    a.kill(mage);
    std::vector<double> before;
    for (const uint32_t id : others) {
        const game::Creature* c = a.creature(id);
        const game::CreatureFight* f = a.s->combat().fight(id);
        before.push_back(std::hypot(c->x - gx, c->y - gy));
        check(!c->fighting && c->scripted && (!f || f->phase == game::CreatureFight::Phase::Idle),
              "unterwegs, kein Kampf");
    }
    a.run(20);
    int there = 0, nearer = 0;
    for (size_t i = 0; i < others.size(); ++i) {
        const game::Creature* c = a.creature(others[i]);
        const double d = std::hypot(c->x - gx, c->y - gy);
        there += d < 100.0;
        nearer += d < before[i];
    }
    // Wer weit weg stand, endet wie bei NPC_Goto am Ende des gefundenen Teilwegs. Where the raiders stand when the mage
    // falls depends on her casts while the quest is taken, so a third one may end on a partial path.
    check(nearer == 6 && there >= 3,
          "ins Lager: " + std::to_string(there) + " angekommen, " + std::to_string(nearer) + " näher");
}

// Karte 3603: gibt die Todesfunktion Leben (tot2203: SetHP 50), steht die Kreatur mit vollem Leben wieder auf.
// Außerhalb einer Todesfunktion hebt SetHP eine Leiche auf seinen Anteil.
SACRED_TEST_DATA(creature_functions_rise) {
    Abbey a(game_dir);
    // Region22Init über den Sektorläufer, damit es am Ziel nicht ein zweites Mal läuft (Karte 3756).
    const SectorArchive& arc = a.s->store().archive();
    for (uint32_t i = 0; i < arc.count(); ++i)
        if (game::SectorRunner::region_of_area(arc.key(i).area) == 22) {
            a.s->sectors().run_init(arc.key(i).x, arc.key(i).y);
            break;
        }
    a.s->interpreter().trigger_quest(2203);
    a.s->interpreter().set_var("2203", 1);
    game::Creature* t = a.s->population().find_creature("res:17260");
    check(t != nullptr, "die Kreatur aus Quest 2203");
    if (!t) return;
    const uint32_t id = t->id;
    t->death_function = "tot2203";
    a.hero_to(t->x + 3 * game::kCellUnits, t->y);
    game::Combat& cb = a.s->combat();
    cb.script_health(id, 0);
    check(a.creature(id)->dead, "SetHP 0 tötet");
    a.run(kDt);
    const game::CreatureFight* f = cb.fight(id);
    check(f && !a.creature(id)->dead && f->phase == game::CreatureFight::Phase::Idle &&
              cb.pose(id).action == game::FightPose::Action::None,
          "sie steht wieder, ohne gelegen zu haben");
    check(f && f->health == f->block.max_health, "mit vollem Leben, nicht mit den 50 % des SetHP");
    check(a.creature(id)->dialog_name == "ziel2203", "und redet");

    cb.script_health(id, 0);
    a.run(1);
    check(a.creature(id)->dead, "ohne Todesfunktion bleibt sie liegen");
    cb.script_health(id, 30);
    check(!a.creature(id)->dead && cb.fight(id)->health == cb.fight(id)->block.max_health * 30 / 100,
          "SetHP 30 hebt die Leiche auf 30 %");
}
