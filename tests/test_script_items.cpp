// Skriptbefehle um Gegenstände und Belohnungen (docs/module-script.md "Gegenstände, Belohnungen und Karte"):
// SetDrop, SetOnKill und SetOnCollect an den Räubern der ersten Quest der Seraphim, dazu Klickflächen, SetCV,
// GiveStat, GiveSkill, Gewinn und das Speichern.
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/bytes.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "rules/runes.h"
#include "script/interpreter.h"

using namespace sacred;
using sacred::test::check;

namespace {

constexpr double kDt = 1.0 / 60.0;

// Ein Datensatz wie in FunkCode.bin: u16 Typ, u16 Länge, Operanden.
struct Rec {
    std::vector<uint8_t> b;
    explicit Rec(uint16_t op) : b{uint8_t(op), uint8_t(op >> 8), 0, 0} {}
    Rec& tag(uint8_t t) {
        b.push_back(t);
        return *this;
    }
    Rec& num(uint8_t t, int32_t v) {
        tag(t);
        for (int i = 0; i < 4; ++i) b.push_back(uint8_t(uint32_t(v) >> (8 * i)));
        return *this;
    }
    Rec& str(uint8_t t, const std::string& s) {
        tag(t);
        b.insert(b.end(), s.begin(), s.end());
        b.push_back(0);
        return *this;
    }
    Rec& pos(int x, int y, int floor) {
        num(0x04, x);
        for (int v : {y, floor})
            for (int i = 0; i < 4; ++i) b.push_back(uint8_t(uint32_t(v) >> (8 * i)));
        return *this;
    }
};

struct World {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit World(const std::string& dir) : vfs(dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.hero.name = "Testheldin";
        cfg.seed = 3705;
        cfg.sync_sectors = true;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        s->combat().set_hero_protected(true);
        s->combat().set_cheat_kill(true);
    }
    void exec(Rec r) {
        r.b[2] = uint8_t(r.b.size());
        r.b[3] = uint8_t(r.b.size() >> 8);
        s->interpreter().run_stream(ByteView(r.b.data(), r.b.size()), script::CallContext());
    }
    void run(double seconds) {
        for (long i = 0, n = std::lround(seconds / kDt); i < n; ++i) {
            s->update(kDt);
            in->update(kDt);
        }
    }
    game::Creature* creature(uint32_t id) {
        for (game::Creature& c : s->population().creatures())
            if (c.id == id) return &c;
        return nullptr;
    }
    // Die Räuber des Startskripts (Gruppe 10).
    std::vector<uint32_t> raiders() const {
        std::vector<uint32_t> out;
        for (const game::Creature& c : s->population().creatures())
            if (c.group == 10 && c.origin == game::Origin::Start) out.push_back(c.id);
        return out;
    }
    void kill(uint32_t id) {
        const game::Creature* c = creature(id);
        if (!c) return;
        s->game().place_hero(game::CellPos{game::unit_to_cell(c->x) + 2, game::unit_to_cell(c->y), 0});
        s->run_pending_sectors();
        s->combat().attack_until_dead(id);
        for (int i = 0; i < 90 * 60; ++i) {
            const game::Creature* now = creature(id);
            if (!now || now->dead) break;
            run(kDt);
        }
        run(0.2);
    }
    int32_t var(const char* name) const {
        int32_t v = 0;
        s->interpreter().get_var(name, v);
        return v;
    }
    uint32_t ground(uint32_t type) const {
        for (const interact::GroundItem& g : in->ground_items())
            if (g.item.type == type) return g.object;
        return 0;
    }
    bool line(const std::string& key) const {
        for (const interact::InfoLine& l : in->info_lines())
            if (l.key == key || (key.empty() && !l.literal.empty())) return true;
        return false;
    }
};

}  // namespace

SACRED_TEST_DATA(script_items) {
    World w(game_dir);
    const uint32_t xp = w.s->character().experience();
    w.exec(Rec(17).str(0x01, "HERO").num(0x0B, 50));
    check(w.s->character().experience() == xp + 50, "AddExp kommt beim Helden an");
    const game::ItemScripts& items = w.s->host().item_scripts();
    check(!items.map_icons.empty(), "SetMapIcon: das Startskript hat Kartenzeichen angelegt");
    size_t stashes = 0;
    for (const auto& kv : w.in->mouse_events()) stashes += kv.second.flags == 2;
    check(w.in->mouse_events().size() > 1000 && stashes > 0, "MouseEvent und MachVersteck aus dem Startskript");

    w.s->interpreter().run_function("exit01");  // Quest 9: ihre Funktion tot1 zählt in 09gruppe
    const std::vector<uint32_t> r = w.raiders();
    check(r.size() >= 4, "die Räuber der ersten Quest stehen");
    const int32_t type = w.creature(r[0])->type;
    constexpr int32_t kItem = 1376;  // Questgegenstand der Quest 10250
    uint32_t second = 0, spare = 0;  // ein zweiter Räuber desselben Typs und einer für den Tod ohne Töter
    for (size_t i = 1; i < r.size(); ++i) {
        if (!second && w.creature(r[i])->type == type)
            second = r[i];
        else if (second && !spare && w.creature(r[i])->type == type)
            spare = r[i];
    }
    check(second && spare, "drei Räuber desselben Typs");

    // SetDrop und SetOnKill (zwei Tötungen), SetOnCollect mit dem Kreaturtyp statt des Gegenstands.
    w.exec(Rec(137).num(0x02, kItem).num(0x0B, 100).num(0x02, type));  // Reihenfolge der Typen egal
    check(w.s->host().drop_of(type) && w.s->host().drop_of(type)->item == kItem, "SetDrop je Kreaturtyp");
    w.exec(Rec(135).num(0x02, type).num(0x0B, 2).str(0x05, "tot1"));
    w.exec(Rec(136).num(0x02, type).num(0x0B, 1).str(0x41, "tot1"));

    // Ein Tod ohne Töter zählt nicht.
    w.s->combat().script_health(spare, 0);
    w.run(0.2);
    check(items.on_kill.size() == 1 && items.on_kill[0].left == 2, "SetHP 0 zählt für SetOnKill nicht");

    int32_t before = w.var("09gruppe");
    w.kill(r[0]);
    check(items.on_kill.size() == 1 && items.on_kill[0].left == 1, "die erste Tötung zählt");
    check(w.var("09gruppe") == before + 1, "nur die Todesfunktion lief");
    check(w.line(""), "Zählzeile über dem Bild");
    check(w.ground(kItem) != 0, "SetDrop: der Räuber lässt den Questgegenstand fallen");

    // Speichern und Laden behält Zähler, Beute und Klickflächen.
    const std::vector<uint8_t> saved = interact::save_game(*w.s, *w.in);
    const size_t events = w.in->mouse_events().size();
    w.exec(Rec(135).num(0x02, type).num(0x0B, 0));
    w.exec(Rec(137).num(0x02, type).num(0x0B, 0));
    check(items.on_kill.empty() && !w.s->host().drop_of(type), "Zahl und Chance 0 nehmen die Einträge heraus");
    w.in->clear_mouse_events();
    std::string error;
    check(interact::load_game(*w.s, *w.in, ByteView(saved.data(), saved.size()), &error), "Stand geladen: " + error);
    check(items.on_kill.size() == 1 && items.on_kill[0].left == 1 && items.on_collect.size() == 1 &&
              w.s->host().drop_of(type) && w.in->mouse_events().size() == events,
          "Zähler, Beute und Klickflächen stehen wieder");

    before = w.var("09gruppe");
    w.kill(second);
    check(items.on_kill.empty() && w.var("09gruppe") == before + 2, "SetOnKill läuft mit der letzten Tötung");
    check(w.line("res:17631"), "Meldung zum vollen Zähler");

    // Aufheben: der Eintrag mit dem Kreaturtyp zählt den Gegenstand seines SetDrop.
    const uint32_t loot = w.ground(kItem);
    const size_t carried = w.s->character().inventory().items().size();
    before = w.var("09gruppe");
    check(loot != 0 && w.in->use_now(loot), "Questgegenstand aufgehoben");
    check(items.on_collect.empty() && w.var("09gruppe") == before + 1, "SetOnCollect läuft");
    check(w.s->character().inventory().items().size() == carried,
          "ein gezählter Gegenstand geht nicht in den Rucksack");

    // Klickfläche an der Zelle des Helden, einmal.
    const game::Hero& h = w.s->game().hero();
    const game::CellPos here{h.cell_x(), h.cell_y(), h.floor};
    w.exec(Rec(94).pos(here.x, here.y, here.floor).str(0x1E, "TEST").str(0x41, "tot1").tag(0x66));
    before = w.var("09gruppe");
    check(w.in->click_cell(here) && w.var("09gruppe") == before + 1, "MouseEvent läuft beim Klick");
    check(!w.in->event_at(here), "mit 66 ist die Fläche danach weg");

    // Klickfläche auf einer gesperrten Zelle (Luft-Element, Quest 61): der Zeiger auf dem Bildpunkt der Zelle löst sie
    // aus, obwohl screen_to_cell nur begehbare Zellen findet (0x617A20: nur das Klickbit, keine Begehbarkeit).
    {
        game::Terrain& t = w.s->terrain();
        game::View v;
        v.width = 1024;
        v.height = 768;
        v.center_on_units(h.x, h.y);
        game::CellPos blocked{-1, -1, h.floor};
        for (int dy = -8; dy <= 8 && blocked.x < 0; ++dy)
            for (int dx = -8; dx <= 8 && blocked.x < 0; ++dx) {
                const int cx = here.x + dx, cy = here.y + dy;
                if (t.ground(cx, cy) && !t.walkable(cx, cy, h.floor)) blocked = game::CellPos{cx, cy, h.floor};
            }
        check(blocked.x >= 0, "eine gesperrte Zelle in der Nähe");
        w.exec(Rec(94).pos(blocked.x, blocked.y, blocked.floor).str(0x1E, "TEST").str(0x41, "tot1"));
        double sx = 0, sy = 0;
        game::cell_to_screen(t, v, blocked.x, blocked.y, blocked.floor, sx, sy);
        game::CellPos seen;
        const bool found = game::screen_to_cell(t, v, sx, sy, h.floor, seen);
        check(!found || seen.x != blocked.x || seen.y != blocked.y, "screen_to_cell trifft die gesperrte Zelle nicht");
        before = w.var("09gruppe");
        check(w.in->click_event_at(v, sx, sy, found ? &seen : nullptr),
              "Klick auf die gesperrte Zelle löst die Fläche aus");
        w.run(6);
        check(w.var("09gruppe") == before + 1, "ihre Funktion läuft");

        // Ein Klick prüft nur Flächen unter dem Zeiger: eine ferne darf keinen Sektor nachladen, sonst verschiebt
        // jeder Klick die geladenen Sektoren und damit den Spielverlauf.
        w.exec(Rec(94).pos(857, 1755, h.floor).str(0x1E, "TEST").str(0x41, "tot1"));
        const uint64_t loads = t.store().sync_loads();
        w.in->click_event_at(v, sx, sy, nullptr);
        check(t.store().sync_loads() == loads, "der Klick lädt keinen fernen Sektor");
    }

    // SetCV senkt den Grundwert einer lebenden Kreatur, ihr Leben behält den Anteil.
    uint32_t named = 0;
    std::string name;
    for (const game::Creature& c : w.s->population().creatures())
        if (!named && !c.gone && !c.dead && !c.name.empty() && w.s->population().find_creature(c.name) == &c &&
            w.s->data().creatures.find(uint32_t(c.type)))
            named = c.id, name = c.name;
    const game::CreatureFight* f = w.s->combat().ensure(named);
    check(f && f->block.max_health > 1, "Kreatur mit Namen und Werten");
    const int most = f ? f->block.max_health : 0;
    for (int32_t index : {0, 3}) w.exec(Rec(103).str(0x01, name).num(0x0B, index).num(0x0B, 5));
    f = w.s->combat().fight(named);
    check(f && f->block.max_health < most && f->health > 0, "SetCV: weniger Leben, Anteil bleibt");

    const int attribute = w.s->character().attribute_points(), skill = w.s->character().skill_points();
    w.exec(Rec(138).num(0x0B, 2));
    w.exec(Rec(139).num(0x0B, 3));
    check(w.s->character().attribute_points() == attribute + 2 && w.s->character().skill_points() == skill + 3,
          "GiveStat und GiveSkill geben freie Punkte");

    // Gewinn: Art 1 Gold, Art 4 ein Gegenstand vor der Heldin.
    const uint32_t gold = w.s->character().inventory().gold();
    const size_t sink_gold = size_t(w.in->bag().gold());
    const size_t lying = w.in->ground_items().size();
    const int level = w.s->character().level();
    w.exec(Rec(125).num(0x0B, 1 | 4).num(0x0B, 1).num(0x0B, 5));
    const int64_t paid = w.in->external_sink() ? int64_t(w.s->character().inventory().gold()) - int64_t(gold)
                                               : w.in->bag().gold() - int64_t(sink_gold);
    check(paid == int64_t(25 * 1 + 100) * (level / 2 + 1), "Gewinn: Gold nach Stufe");
    check(w.in->ground_items().size() == lying + 1, "Gewinn: ein Gegenstand");
}

// Gewinn kind 64 gives a rune from the list of the hero's class (0x45F410).
SACRED_TEST_DATA(script_items_reward_runes) {
    const Vfs vfs(game_dir, "");
    for (const int hero_class : {1, 2, 3, 4, 5, 6, 8, 9}) {
        game::SessionConfig cfg;
        cfg.hero.hero_class = hero_class;
        cfg.hero.name = "Runes";
        cfg.seed = 9350;
        cfg.sync_sectors = true;
        game::GameSession s(vfs, cfg);
        const interact::Interaction in(s);
        s.load_all();
        const size_t lying = in.ground_items().size();
        Rec reward(125);
        reward.num(0x0B, 64).num(0x0B, 1).num(0x0B, 0);
        reward.b[2] = uint8_t(reward.b.size());
        for (int i = 0; i < 100; ++i)
            s.interpreter().run_stream(ByteView(reward.b.data(), reward.b.size()), script::CallContext());
        // The original's lists hold five runes of another class.
        const std::set<uint32_t> known = {5377, 5397, 5403, 5409, 5417};
        std::string foreign;
        int runes = 0;
        for (size_t i = lying; i < in.ground_items().size(); ++i, ++runes) {
            const uint32_t type = in.ground_items()[i].item.type;
            const int art = s.data().items[type].rune();
            if (!art || (!rules::art_kind_for(art, hero_class) && !known.count(type)))
                foreign += " " + std::to_string(type);
        }
        check(runes == 100 && foreign.empty(),
              "class " + std::to_string(hero_class) + ": " + std::to_string(runes) + " runes, foreign:" + foreign);
    }
}
