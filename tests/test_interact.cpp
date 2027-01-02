// Paket interact: Interaktion mit der Welt gegen die echten Spieldaten (GOG 2.28), ohne Fenster. Behälter öffnen
// und Gegenstände aufheben, Dialoge der Start-NPCs mit Testantworten, Höhleneingang über Auslösefläche und
// Teleport, Türen mit Skript-Auslöser. Herkunft und Zahlen in docs/module-interact.md. Namen und Textschlüssel
// aus den Spieldaten erscheinen nur auf der Konsole.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "flow/autopilot_march.h"
#include "game/path.h"
#include "game/session.h"
#include "hud/hero_item_sink.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "script/interpreter.h"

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

// Beute am Boden ohne die Gegenstände, die Skripte selbst hingelegt haben (das Startskript legt zwei in die Welt).
std::vector<interact::GroundItem> loot_on_ground(const interact::Interaction& in) {
    std::vector<interact::GroundItem> out;
    for (const interact::GroundItem& g : in.ground_items())
        if (!g.scripted) out.push_back(g);
    return out;
}

struct Play {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    Play(const std::string& game_dir, uint32_t cls) : vfs(game_dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = cls;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);  // vor dem Laden, damit das Startskript ankommt
        s->load_all();
    }
    // Spielzeit in Bildern zu 1/60 s, bis cond gilt oder max Sekunden vergangen sind.
    template <typename F>
    bool run_until(double max_s, F cond) {
        for (int i = 0; i < int(max_s * 60); ++i) {
            if (cond()) return true;
            if (!in->paused()) s->update(1.0 / 60.0);
            in->update(1.0 / 60.0);
            s->run_pending_sectors();
        }
        return cond();
    }
    void step(double secs) {
        run_until(secs, [] { return false; });
    }
    game::WorldObject* object_at(int32_t type, int cx, int cy) {
        for (game::WorldObject& o : s->population().objects())
            if (!o.gone && o.type == type && o.cx == cx && o.cy == cy) return &o;
        return nullptr;
    }
    game::Creature* creature_named(const char* name) { return s->population().find_creature(name); }
    // Schließt alle Fenster mit dem ersten Knopf (Testantwort), höchstens n.
    int close_windows(int n) {
        int k = 0;
        while (in->window_open() && k < n) {
            in->choose(0);
            ++k;
            step(0.1);
        }
        return k;
    }
    void print_window(const char* what) {
        const interact::DialogWindow& w = in->window();
        std::printf("     %s: Fenster %s, Sprecher %u (%s), Dialog %s, %zu Texte, %zu Knöpfe, %zu Töne\n", what,
                    w.open ? "offen" : "zu", w.speaker, in->text(w.speaker_key).c_str(), w.dialog.c_str(),
                    w.text_keys.size(), w.buttons.size(), w.sounds.size());
        for (const std::string& k : w.text_keys) {
            const std::string t = in->display_text(k);
            std::printf("       Text %s: %.70s%s\n", k.c_str(), t.c_str(), t.size() > 70 ? "..." : "");
        }
        for (const interact::DialogButton& b : w.buttons)
            std::printf("       Knopf %s (%s) -> %s\n", b.label_key.c_str(), in->text(b.label_key).c_str(),
                        b.function.c_str());
    }
};

}  // namespace

// Truhe am Start der Waldelfe (fillchest_helf: zwei FillChest mit Typ 02) und ein Fass mit Wert am Start der
// Seraphim (chestR1_30, im Original ein Gegenstand, docs/re/containers.md "Seen in the running original").
SACRED_TEST_DATA(interact_chest) {
    {
        Play p(game_dir, 5);
        game::WorldObject* chest = p.object_at(5201, 3434, 2695);
        check(chest != nullptr && chest->contents == "fillchest_helf", "Truhe 5201 der Waldelfe bei (3434, 2695)");
        if (!chest) return;
        check(!p.s->terrain().walkable(3434, 2695, 0), "Zelle der Truhe ist zu (TriggerPatch, Auslöser geschlossen)");
        check(p.in->usable_object(*chest), "Truhe ist benutzbar");
        p.close_windows(8);  // Begrüßung der Elfe (Popup des Startskripts)
        const uint32_t id = chest->id;
        check(p.in->click_object(id), "Klick auf die Truhe: der Held läuft hin");
        const bool opened = p.run_until(10, [&] { return p.in->stats().opened > 0; });
        const game::Hero& h = p.s->game().hero();
        check(opened, fmt("Truhe geöffnet, Held bei (%d, %d)", h.cell_x(), h.cell_y()));
        const game::WorldObject* c2 = p.object_at(5201, 3434, 2695);
        check(c2 && c2->pose == 170 && p.in->container_emptied(*c2), "Deckel auf (Bewegung 170), Truhe geleert");
        const std::vector<interact::GroundItem> items = loot_on_ground(*p.in);
        bool t5418 = false, t7907 = false;
        for (const interact::GroundItem& g : items) {
            t5418 |= g.item.type == 5418;
            t7907 |= g.item.type == 7907;
            const game::WorldObject* o = nullptr;
            for (const game::WorldObject& w : p.s->population().objects())
                if (w.id == g.object) o = &w;
            std::printf("     liegt: Typ %u (%s), Modell %s, Stufe %d, Preis %u, bei %.0f,%.0f\n", g.item.type,
                        p.in->item_name(g.item).c_str(), p.s->types().get(int32_t(g.item.type)).model.c_str(),
                        g.item.level, g.item.values.price, o ? o->px : 0.0, o ? o->py : 0.0);
        }
        check(items.size() == 2 && t5418 && t7907,
              fmt("Inhalt: die Typen 5418 und 7907 liegen am Boden (%zu)", items.size()));
        check(!p.in->click_object(id), "zweiter Klick auf die geleerte Truhe tut nichts");
        // Aufheben per Klick.
        while (!loot_on_ground(*p.in).empty()) {
            const uint32_t gi = loot_on_ground(*p.in).front().object;
            p.close_windows(4);  // Tipp der Truhe (Auslösefläche TT_Kiste)
            const size_t before = loot_on_ground(*p.in).size();
            const bool ok = p.in->click_object(gi);
            std::printf("     Klick auf Gegenstand %u: %d, Held (%.0f, %.0f)\n", gi, ok, p.s->game().hero().x,
                        p.s->game().hero().y);
            p.run_until(5, [&] { return loot_on_ground(*p.in).size() < before; });
            if (loot_on_ground(*p.in).size() >= before) break;
        }
        check(p.in->bag().items().size() == 2 && loot_on_ground(*p.in).empty(),
              fmt("beide Gegenstände aufgehoben und in der Ablage (%zu)", p.in->bag().items().size()));
    }
    {
        Play p(game_dir, 1);
        p.close_windows(8);
        game::WorldObject* barrel = p.object_at(5207, 3225, 2522);
        check(barrel != nullptr, "Fass 5207 der Seraphim bei (3225, 2522)");
        if (!barrel) return;
        std::printf("     Fass: Inhalt %s, Auslöser %s\n", barrel->contents.c_str(), barrel->trigger.c_str());
        check(p.in->use_now(barrel->id), "Fass geöffnet (ohne Hinlaufen)");
        int gold = 0, things = 0;
        for (const interact::GroundItem& g : p.in->ground_items()) {
            if (g.item.gold > 0)
                gold += g.item.gold;
            else
                ++things;
            std::printf("     liegt: Typ %u Kategorie %d (%s), Stufe %d, Gold %d\n", g.item.type, g.item.category,
                        p.in->item_name(g.item).c_str(), g.item.level, g.item.gold);
        }
        check(p.in->stats().fill_records >= 1 && gold + things > 0,
              fmt("Fass mit Wert gibt Beute: %d Gegenstände, %d Gold (FillChest mit 53)", things, gold));
    }
}

// Begrüßung (Popup Pre_Tutorial des Startskripts), Hilfetext und der Dunkelelf am Start der Waldelfe
// (QIS_OnEnter1: res:17442 mit Dialog auftrag1). Testantwort: immer der erste Knopf.
SACRED_TEST_DATA(interact_dialog) {
    Play p(game_dir, 5);
    p.step(0.1);
    check(p.in->window_open() && p.in->window().speaker == 0 && p.in->window().buttons.size() == 2,
          "Startskript: Popup Pre_Tutorial öffnet ein Fenster des Helden mit zwei Knöpfen");
    p.print_window("Begrüßung");
    check(!p.in->window().text_keys.empty() && !p.in->display_text(p.in->window().text_keys[0]).empty() &&
              !p.in->text(p.in->window().buttons[0].label_key).empty(),
          "Text und Knopf der Begrüßung stehen in global.res");
    p.in->choose(0);  // Tutorial_Trigger -> Popup Hilfetext
    p.step(0.1);
    p.print_window("Hilfe");
    check(p.in->window_open() && p.in->window().dialog == "Hilfetext", "erster Knopf: Hilfetext als nächstes Fenster");
    check(p.in->paused(), "Hilfetext hält die Spielzeit an (GameActive 0)");
    p.close_windows(4);
    check(!p.in->window_open() && !p.in->paused(), "Hilfetext geschlossen, Spielzeit läuft (GameActive 1)");
    game::Creature* elf = p.creature_named("res:17442");
    check(elf && elf->dialog_name == "auftrag1" && p.in->talk_icon(*elf) != -2,
          "Dunkelelf res:17442 aus QIS_OnEnter1 mit Dialog auftrag1");
    if (!elf) return;
    std::printf("     Elf: Typ %d, Zelle (%d, %d), Name %s, Symbol %d\n", elf->type, elf->cell_x(), elf->cell_y(),
                p.in->creature_name(*elf).c_str(), p.in->talk_icon(*elf));
    const interact::QuestRecord* q1 = p.in->journal().find(1);
    check(q1 && q1->entered() && !q1->title_key.empty() && q1->goal.object == "res:17442",
          "Quest 1 angenommen, Titel im Logbuch, Kompass auf den Elfen");
    check(p.in->click_creature(elf->id) || p.in->window_open(), "Klick auf den Elfen: der Held läuft hin");
    p.run_until(10, [&] { return p.in->window_open(); });
    p.print_window("Elf");
    check(p.in->window_open() && p.in->window().speaker == elf->id && !p.in->window().buttons.empty() &&
              !p.in->creature_name(*elf).empty(),
          "Dialog auftrag1: Fenster mit Name, Text und Knopf");
    check(!p.in->window().sounds.empty(), "Dialog verlangt eine Sprachaufnahme (PlaySound)");
    p.in->choose(0);  // exit01: Dialog auftrag10, Quest 1 erledigt, Quest 10 eingerichtet und betreten
    p.step(0.2);
    const interact::QuestRecord* q10 = p.in->journal().find(10);
    q1 = p.in->journal().find(1);
    check(q1 && q1->state == interact::QuestState::Finished, "Quest 1 erledigt (ExitQuest)");
    check(q10 && q10->entered() && q10->state == interact::QuestState::Open, "Quest 10 angenommen");
    elf = p.creature_named("res:17442");
    // exit01 gives him auftrag10, then QIS_OnEnter10 hires him and takes it away again (SetNPCState 4B 0A:0).
    check(elf && elf->dialog_name.empty() && !elf->dialog, "quest 10 takes the elf's dialogue (0A:0)");
    const auto acc = p.in->journal().accepted();
    std::printf("     Questliste:");
    for (const interact::QuestRecord* q : acc)
        std::printf(" %d(%s, %zu Zeilen)", q->id, q->state == interact::QuestState::Open ? "offen" : "fertig",
                    q->line_keys.size());
    std::printf("\n");
    check(acc.size() >= 2 && acc[0]->id == 1, "Questliste in Reihenfolge der Annahme");
    if (elf) {
        elf->dialog = true;  // given back by hand, for DelDlg in Dialog:auftrag10
        elf->dialog_name = "auftrag10";
        check(p.in->talk_now(elf->id), "zweites Gespräch: auftrag10");
        p.print_window("Elf 2");
        check(elf->dialog_name.empty() && p.in->window().removed, "auftrag10 nimmt dem Elfen den Dialog (DelDlg)");
        p.close_windows(2);
    }
    // Dunkelelfe: ihre Begleiterin am Start (Waldelfe res:17459).
    Play d(game_dir, 4);
    d.close_windows(8);
    game::Creature* sorc = d.creature_named("res:17459");
    check(sorc && !sorc->dialog_name.empty(), "Dunkelelfe: Elfe res:17459 am Start hat einen Dialog");
    if (sorc && d.in->talk_now(sorc->id)) {
        d.print_window("Elfe");
        check(d.in->window().buttons.size() >= 1, "Dialog der Elfe mit Knopf");
        d.close_windows(4);
    }
}

// Höhleneingang bei den Elfen (3431, 2697): Klick auf die Zelle daneben lenkt treppe.bin auf die Auslöserzelle, der
// Schritt darauf löst tprein2HQ_HE_3_3_1 aus, dessen Funktion den Helden in die Höhle teleportiert.
// Zwei 0C ohne 0D sind die beiden Ecken (teleportTrigger12_rg1 aus dem Startskript, so auch im Stand des Originals).
SACRED_TEST_DATA(interact_box_corners) {
    Play p(game_dir, 1);
    const interact::TriggerBox* box = p.in->triggers().box_at(4824, 387, 0);
    check(box && box->name == "teleportTrigger12_rg1" && box->x1 == 4825, "Fläche über beide Zellen");
}

SACRED_TEST_DATA(interact_cave) {
    Play p(game_dir, 5);
    p.close_windows(8);
    game::CellPos to;
    check(p.in->stair_target(game::CellPos{3432, 2697, 0}, to) && to.x == 3431 && to.y == 2697,
          fmt("treppe.bin: (3432, 2697) -> (%d, %d)", to.x, to.y));
    check(p.s->terrain().walkable(3431, 2697, 0), "Auslöserzelle des Eingangs ist begehbar");
    const interact::TriggerBox* box = p.in->triggers().box_at(3431, 2697, 0);
    check(box && box->name == "tprein2HQ_HE_3_3_1", "Auslösefläche tprein2HQ_HE_3_3_1 aus dem Startskript");
    const game::Path path = game::find_path(p.s->terrain(), p.s->game().hero().cell(), game::CellPos{3431, 2697, 0});
    check(path.found && !path.partial, fmt("Weg vom Start zum Eingang (%zu Zellen)", path.cells.size()));
    check(p.in->click_cell(game::CellPos{3432, 2697, 0}), "Klick auf den Höhleneingang");
    const bool in_cave = p.run_until(15, [&] { return p.s->game().hero().cell_x() > 5000; });
    const game::Hero& h = p.s->game().hero();
    check(in_cave, fmt("Held in der Höhle: (%d, %d, %d)", h.cell_x(), h.cell_y(), h.floor));
    bool fired = false;
    for (const std::string& f : p.in->fired()) {
        std::printf("     ausgelöst: %s\n", f.c_str());
        fired |= f == "tprein2HQ_HE_3_3_1";
    }
    check(fired, "die Fläche des Eingangs hat ausgelöst");
    check(p.s->terrain().walkable(h.cell_x(), h.cell_y(), h.floor), "Zelle in der Höhle ist begehbar");
    // In der Höhle laufen: eine begehbare Zelle einige Schritte entfernt erreichen.
    int reached = 0;
    for (int d = 3; d <= 8 && !reached; ++d)
        for (int k = 0; k < 4 && !reached; ++k) {
            const int x = h.cell_x() + (k == 0 ? d : k == 1 ? -d : 0), y = h.cell_y() + (k == 2 ? d : k == 3 ? -d : 0);
            if (!p.s->terrain().walkable(x, y, 0)) continue;
            const game::Path q = game::find_path(p.s->terrain(), h.cell(), game::CellPos{x, y, 0});
            if (q.found && !q.partial) reached = d;
        }
    check(reached > 0, fmt("Wegsuche in der Höhle: Zelle %d Schritte entfernt erreichbar", reached));
}

// Haustür in 50,40 (Seraphim-Start): Sector50040Init legt den Auslöser 740 geschlossen an und patcht (3256, 2578),
SACRED_TEST_DATA(interact_deferred_unlock) {
    Play p(game_dir, 1);
    p.step(0.1);
    p.close_windows(8);
    check(p.s->interpreter().run_function("rg24_goodie1"), "set up the quest giver");
    const auto* start = p.creature_named("res:17549");
    if (!start) {
        check(false, "quest giver missing");
        return;
    }
    const game::CellPos town{start->cell_x() + 1, start->cell_y(), 0};
    const auto giver_id = start->id;
    p.s->game().place_hero(town);
    p.step(0.5);
    check(p.in->talk_now(giver_id), "ask for the quest");
    p.step(0.2);
    p.close_windows(4);
    check(p.s->interpreter().quest_flags(2411) & script::kQuestEntered, "quest 2411 accepted");
    check(!p.object_at(5700, 2487, 6058), "the quest starts before the door exists");
    const auto saved = interact::save_game(*p.s, *p.in);
    Play q(game_dir, 1);
    std::string error;
    check(interact::load_game(*q.s, *q.in, ByteView(saved.data(), saved.size()), &error), error);
    script::Record state;
    state.op = 2;
    state.operands.resize(2);
    state.operands[0].tag = 1;
    state.operands[0].s = "R24NQ11_T\xFCr";
    state.operands[1].tag = 6;
    q.in->hook_world_record(state, {});  // the first request must survive a second one
    q.s->combat().set_hero_protected(true);
    q.s->game().place_hero(game::CellPos{2485, 6057, 0});
    q.step(1.0);
    const auto* door = q.object_at(5700, 2487, 6058);
    check(door && door->trigger == "519" && q.in->use_now(door->id), "open the unlocked quest door");
    const auto* item = q.object_at(4099, 2485, 6063);
    check(item && q.in->use_now(item->id), "take the quest item");
    q.step(0.5);
    q.s->game().place_hero(town);
    q.step(1.0);
    const auto* giver = q.creature_named("res:17549");
    check(giver && q.in->talk_now(giver->id), "return to the quest giver");
    q.step(0.2);
    q.close_windows(4);
    check(q.s->interpreter().quest_flags(2411) & script::kQuestFinished, "quest 2411 finished");
}

// Sector50040Enter setzt die Tür 5672 mit diesem Auslöser.
SACRED_TEST_DATA(interact_door) {
    Play p(game_dir, 1);
    p.close_windows(8);
    const interact::ScriptTrigger* t = p.in->triggers().find("740");
    check(t && !t->open() && !t->cells.empty(), "Auslöser 740 geschlossen mit Zelle");
    check(!p.s->terrain().walkable(3256, 2578, 0), "Türzelle (3256, 2578) zu");
    game::WorldObject* door = p.object_at(5672, 3257, 2578);
    check(door && door->trigger == "740" && p.in->usable_object(*door), "Tür 5672 mit Auslöser 740");
    if (!door) return;
    const game::Path blocked =
        game::find_path(p.s->terrain(), game::CellPos{3256, 2581, 0}, game::CellPos{3253, 2573, 1});
    std::printf("     Weg ins Haus bei geschlossener Tür: gefunden %d, Teilweg %d\n", blocked.found, blocked.partial);
    check(p.in->click_object(door->id), "Klick auf die Tür: der Held läuft hin");
    const bool opened = p.run_until(40, [&] { return p.in->stats().doors > 0; });
    const game::Hero& h = p.s->game().hero();
    check(opened, fmt("Tür geöffnet, Held bei (%d, %d)", h.cell_x(), h.cell_y()));
    door = p.object_at(5672, 3257, 2578);
    check(door && door->pose == 170, "Tür spielt MOTION_ACTIVATE (170)");
    check(p.s->terrain().walkable(3256, 2578, 0), "Türzelle begehbar");
    const game::Path in = game::find_path(p.s->terrain(), h.cell(), game::CellPos{3253, 2573, 1});
    check(in.found && !in.partial, fmt("Weg ins Haus durch die offene Tür (%zu Zellen)", in.cells.size()));
    check(p.in->use_now(door->id) && !p.s->terrain().walkable(3256, 2578, 0) && door->pose == 171,
          "zweiter Klick schließt die Tür (171), Zelle wieder zu");
}

// Karten 3602 und 3689: CreateObj mit 61 oder 62 legt kein Objekt an. Romatas Brief an Treville (Typ 6100) aus
// QIS_OnEnter22 kommt weder in den Rucksack noch auf den Boden, die Exe führt ihn nur im Questbuch (0x5D8280).
SACRED_TEST_DATA(interact_given_item) {
    Play p(game_dir, 1);
    hud::HeroItemSink sink(*p.s);
    p.in->set_sink(&sink);
    p.close_windows(8);
    const size_t before = p.s->character().inventory().items().size();
    check(p.s->interpreter().run_function("QIS_OnEnter22"), "QIS_OnEnter22 gibt es");
    p.step(0.2);
    const size_t after = p.s->character().inventory().items().size();
    check(after == before && loot_on_ground(*p.in).empty() && p.s->host().stats().objects_to_hero > 0,
          fmt("Brief gegeben, aber nicht im Rucksack und nicht am Boden (%zu Stücke)", after));

    // Karte 3681: er steht mit Typ und Namensschlüssel in der Liste des Questbuchs, je Typ nur einmal.
    const std::vector<interact::QuestItem>& items = p.in->journal().items();
    check(items.size() == 1 && items[0].type == 6100 && !items[0].key.empty(),
          fmt("Liste der Hauptquest-Gegenstände: %zu", items.size()));
    if (items.size() != 1) return;
    std::printf("     Schlüssel %s: %s\n", items[0].key.c_str(), p.in->display_text(items[0].key).c_str());
    p.s->interpreter().run_function("QIS_OnEnter22");
    p.step(0.2);
    check(items.size() == 1, "zweimal gegeben steht er einmal da");

    const std::vector<uint8_t> saved = interact::save_game(*p.s, *p.in);
    Play q(game_dir, 1);
    std::string error;
    check(interact::load_game(*q.s, *q.in, ByteView(saved.data(), saved.size()), &error), error);
    check(q.in->journal().items().size() == 1 && q.in->journal().items()[0].type == 6100 &&
              q.in->journal().items()[0].key == items[0].key,
          "nach dem Laden steht er wieder da");

    // Stand von früher: ohne den vierten (je Quest vier Byte Kapitel, Anzahl, Typ und Schlüssel) und den fünften Anhang
    // (aktive Hauptquest).
    game::SaveSection old = interact::save_interaction(*p.in);
    old.data.resize(old.data.size() - (4 * p.in->journal().all().size() + 4 + 4 + 4 + items[0].key.size() + 4));
    const std::vector<uint8_t> older = game::save_session(*p.s, {old});
    check(interact::load_game(*q.s, *q.in, ByteView(older.data(), older.size()), &error), error);
    check(q.in->journal().items().empty() && q.in->journal().all().size() == p.in->journal().all().size(),
          "ein älterer Stand lädt, die Liste ist leer");
}

// Kapitel (SetQuestInfo) und Liste: ein neuer Eintrag übernimmt das Kapitel der neuesten Hauptquest.
SACRED_TEST(interact_quest_chapter) {
    interact::QuestJournal j;
    j.event(1, script::QuestEvent::Entered);
    j.set_chapter(1, 2);
    j.event(500, script::QuestEvent::Entered);
    j.event(2, script::QuestEvent::Entered);
    j.set_chapter(2, 3);
    j.event(501, script::QuestEvent::Entered);
    check(j.find(500)->chapter == 2 && j.find(501)->chapter == 3, "Kapitel der neuesten Hauptquest");
    j.add_item(6100, "res:1");
    j.add_item(6100, "res:2");
    j.add_item(6101, "");
    j.add_item(6102, "res:3");
    check(j.items().size() == 3 && j.items()[0].key == "res:1", "je Typ der erste Eintrag");
}

// Karte 3607: was ein Skript mit CreateObj in die Welt legt, lässt sich aufheben. Die Rune nach Quest 44 trägt ihren
// Namen (Bedingung 3A) und ihre Funktion 41; mit beidem entstehen die Tore zwischen Lager und Festung.
SACRED_TEST_DATA(interact_script_item) {
    const auto rune = [](const interact::Interaction& in) {
        uint32_t id = 0;
        for (const interact::GroundItem& g : in.ground_items())
            if (g.item.type == 6023) id = g.object;
        return id;
    };
    const auto gates = [](const game::GameSession& s) {
        int n = 0;
        for (const game::WorldObject& o : s.population().objects()) n += !o.gone && o.type == 802;
        return n;
    };
    Play p(game_dir, 1);
    p.close_windows(8);
    check(p.s->interpreter().run_function("Init44"), "Init44 gibt es");
    p.step(0.2);
    check(rune(*p.in) != 0, "die Rune liegt");

    const std::vector<uint8_t> lying = interact::save_game(*p.s, *p.in);
    Play q(game_dir, 1);
    std::string error;
    check(interact::load_game(*q.s, *q.in, ByteView(lying.data(), lying.size()), &error), error);
    check(rune(*q.in) != 0 && q.in->use_now(rune(*q.in)), "nach dem Laden aufheben");
    check(rune(*q.in) == 0 && q.in->bag().items().size() == 1, "sie ist im Rucksack");

    const std::vector<uint8_t> held = interact::save_game(*q.s, *q.in);
    Play r(game_dir, 1);
    check(interact::load_game(*r.s, *r.in, ByteView(held.data(), held.size()), &error), error);
    const int before = gates(*r.s);
    r.close_windows(8);
    r.s->game().place_hero(game::CellPos{2873, 3165, 0});
    r.step(0.3);
    check(r.s->game().walk_to_cell(game::CellPos{2869, 3165, 0}), "über die Linie");
    r.step(2.0);
    check(gates(*r.s) == before + 2, fmt("zwei Tore (%d statt %d)", gates(*r.s), before + 2));
}

// Karte 3614: die Funktion 41 eines direkt gegebenen Gegenstands läuft; gibt sie ihn selbst, liegt er in der Welt.
SACRED_TEST_DATA(interact_given_function) {
    const auto lies = [](const interact::Interaction& in) {
        int n = 0;
        for (const interact::GroundItem& g : in.ground_items()) n += g.item.type == 6082;
        return n;
    };
    Play p(game_dir, 1);
    p.close_windows(8);
    script::Interpreter& it = p.s->interpreter();
    it.set_up_quest(2301);
    it.trigger_quest(2301);
    p.close_windows(8);
    it.set_var("2301", (1 << 1) | (1 << 30));
    check(it.run_function("QIS_OnEnter2301"), "QIS_OnEnter2301 gibt es");
    int32_t bits = 0;
    check(it.get_var("2301", bits) && !(bits & (1 << 31)), "take2301 noch nicht gelaufen");
    p.step(0.2);
    check(it.get_var("2301", bits) && (bits & (1 << 31)), "take2301 ist gelaufen");
    check(p.in->bag().items().empty() && lies(*p.in) == 0, "kein Stück im Rucksack und keins in der Welt");

    it.set_var("2301", 1 << 1);
    check(it.run_function("take2301"), "take2301");
    p.step(0.2);
    check(p.in->bag().items().empty() && lies(*p.in) == 1, "in der eigenen Funktion liegt er in der Welt");
}

// Karte 3614: ein Goldhaufen aus einem Skript bringt den Preis seines Datensatzes.
SACRED_TEST_DATA(interact_script_gold) {
    Play p(game_dir, 1);
    p.close_windows(8);
    p.s->interpreter().set_up_quest(2413);
    p.s->interpreter().trigger_quest(2413);
    p.close_windows(8);
    p.s->interpreter().set_var("2413", 1 << 2);
    check(p.s->interpreter().run_function("change2413"), "change2413");
    p.step(0.2);
    uint32_t pile = 0;
    int64_t amount = 0;
    for (const interact::GroundItem& g : p.in->ground_items())
        if (g.item.type == 5135 && g.scripted) pile = g.object, amount = g.item.gold;
    check(pile != 0 && amount == 600, fmt("Haufen 5135 mit 600 Gold (%lld)", static_cast<long long>(amount)));
    const int64_t before = p.in->bag().gold();
    check(p.in->use_now(pile), "aufheben");
    check(p.in->bag().gold() == before + 600, "600 Gold mehr");
    check(p.in->bag().items().empty(), "nichts im Rucksack");
}

// Gloomoor-Arena (Quest 2002, Vladimir res:17240, Karte 3864). Das Türskript auf die Kampffläche (OMO-1tpraus20.2c)
// löscht Bit 0 der Variablen "2002" auch ohne Annahme: danach hat Dialog:auftrag2002 keinen Zweig mehr, Vladimir
// schweigt, und 2002 und 5001 (ab fünf Kämpfen) sind verloren. So steht es in den Skriptdaten, wir behalten es.
struct Arena : Play {
    explicit Arena(const std::string& game_dir) : Play(game_dir, 1) {
        step(0.1);
        close_windows(4);
        at(3788, 1581);  // erst draußen in Region 20 (Region20Init), dann hinein
    }
    void at(int x, int y) {
        s->game().place_hero(game::CellPos{x, y, 0});
        step(1.0);
    }
    // Spricht Vladimir an und wählt den Knopf (0 annehmen, 1 ablehnen); false: er hat nichts zu sagen.
    bool talk(int button) {
        at(5973, 1431);
        const game::Creature* v = creature_named("res:17240");
        if (!v || !in->talk_now(v->id)) return false;
        step(0.2);
        in->choose(button);
        step(0.5);
        close_windows(4);
        return true;
    }
    void door() {
        s->host().begin(game::Origin::Script, 40, 40);
        s->interpreter().run_function(s->tree().vectoren().find_function("OMO-1tpraus20.2c"));
        step(1.0);
    }
    int fighters() {
        int n = 0;
        for (const game::Creature& c : s->population().creatures())
            if (!c.dead && c.cell_x() > 3920 && c.cell_x() < 3965 && c.cell_y() > 1685 && c.cell_y() < 1725) ++n;
        return n;
    }
};

SACRED_TEST_DATA(interact_arena) {
    Arena look(game_dir);
    check(look.talk(1), "Region 20: Vladimir res:17240 bietet die Arena an");
    const int empty = look.fighters();
    check(look.talk(1), "nach \"Reject\" bietet er sie weiter an");
    look.door();
    check(look.fighters() == empty, "nur angesehen: hinter der Tür kein Gegner");
    check(!look.talk(0), "nur angesehen: Vladimir hat danach keinen Dialog mehr (Guides: nicht nur ansehen)");

    Arena fight(game_dir);
    const int before = fight.fighters();
    check(fight.talk(0), "annehmen");
    fight.door();
    const int spawned = fight.fighters() - before;
    check(spawned == 3, fmt("angenommen: drei Gegner auf der Kampffläche (%d)", spawned));
}

// Glubba in Shaddar-Nur (Hauptquest 67, #3865): nach dem Keller legt schon das Öffnen seines Dialogs das Schwarze
// Buch (res:18311) zu den Questgegenständen, vor Accept oder Reject. Glubba-Jar (Quest 670) bleibt freiwillig.
SACRED_TEST_DATA(interact_glubba) {
    Play p(game_dir, 1);
    p.step(0.1);
    p.close_windows(4);
    p.s->host().begin(game::Origin::Script, 40, 40);
    p.s->interpreter().run_function(p.s->tree().vectoren().find_function("glubba"));  // Sprungmarke: Keller geräumt
    p.step(1.0);
    p.close_windows(4);
    const auto books = [&] {
        int n = 0;
        for (const interact::QuestItem& q : p.in->journal().items())
            if (q.type == 6110) ++n;
        return n;
    };
    check(books() == 0, "vorher kein Schwarzes Buch");
    game::Creature* g = p.creature_named("res:18308");
    if (!g) return check(false, "Glubba steht im Turm");
    check(p.in->talk_now(g->id), "Glubba hat nach dem Keller etwas zu sagen");
    p.step(0.2);
    check(books() == 1, "das Buch ist da, bevor der Held antwortet");
    p.in->choose(1);  // Reject
    p.step(0.5);
    check(books() == 1, "Reject nimmt es nicht zurück");
}

// Xarana in Moorbrook (Quest 2202, #3867): mit der Hexe tauschen oder sie töten und das Mädchen zu Sir Jost bringen.
struct Xarana : Play {
    explicit Xarana(const std::string& dir) : Play(dir, 1) {
        step(0.1);
        close_windows(4);
        s->combat().set_hero_protected(true);
        at(4179, 2170);
    }
    void at(int x, int y) {
        s->game().place_hero(game::CellPos{x, y, 0});
        step(1.0);
    }
    bool talk(const char* name, int button) {
        const game::Creature* c = creature_named(name);
        if (!c) return false;
        at(c->cell_x() + 1, c->cell_y() + 1);
        c = creature_named(name);
        if (!c || !in->talk_now(c->id)) return false;
        step(0.2);
        in->choose(button);
        step(0.5);
        close_windows(4);
        return true;
    }
    // Die ersten drei Gespräche: Auftrag annehmen, das Mädchen, dann die Hexe (0 tauschen, 1 ablehnen).
    bool begin(int witch) { return talk("res:17255", 0) && talk("res:17256", 0) && talk("res:17257", witch); }
    // Tötet die Hexe, hebt den Käfigschlüssel auf (res:17258, Typ 6079) und führt das Mädchen zu Sir Jost.
    bool rescue() {
        const game::Creature* w = creature_named("res:17257");
        if (!w) return false;
        const uint32_t id = w->id;
        at(w->cell_x() + 2, w->cell_y());
        s->combat().attack_until_dead(id);
        const auto dead = [&] {
            const game::Creature* c = creature_named("res:17257");
            return !c || c->dead;
        };
        if (!run_until(600.0, dead)) return false;
        step(1.0);
        for (const game::WorldObject& o : s->population().objects()) {
            if (o.gone || o.type != 6079) continue;
            at(o.cx, o.cy);
            in->use_now(o.id);
            step(1.0);
            return talk("res:17256", 0);
        }
        return false;
    }
    int var() const {
        int32_t v = -1;
        s->interpreter().get_var("2202", v);
        return v;
    }
    int64_t xp() const { return int64_t(s->character().experience()); }
};

SACRED_TEST_DATA(interact_xarana) {
    Xarana trade(game_dir);
    check(trade.begin(0), "Region 22: Sir Jost, das Mädchen und Xarana haben ihre Dialoge");
    const game::Creature* jost = trade.creature_named("res:17255");
    check(jost && jost->hostile, "nach dem Tausch greift Sir Jost an");
    const size_t lying = trade.in->ground_items().size();
    check(trade.talk("res:17257", 0), "nach dem Tausch bietet Xarana ihren Lohn");
    check(trade.var() == (1 | 2 | 8 | 64), fmt("Seite der Hexe: Quest 2202 beendet (var %d)", trade.var()));
    check(trade.in->ground_items().size() == lying + 1 && trade.in->bag().gold() == 0,
          "Lohn der Hexe: ein Gegenstand (Rune), kein Gold");
    const int64_t reward = trade.xp();
    check(reward > 0, "Lohn der Hexe: Erfahrung");

    Xarana save(game_dir);
    check(save.begin(1), "Xarana abgelehnt: sie greift an");
    check(save.rescue(), "Hexe getötet, Käfigschlüssel aufgehoben, das Mädchen folgt");
    const int64_t fought = save.xp();
    check(save.talk("res:17255", 0), "Sir Jost nimmt sein Mädchen in Empfang");
    check(save.var() == (1 | 2 | 16 | 32), fmt("gerettet: Quest 2202 beendet (var %d)", save.var()));
    check(save.in->bag().gold() > 0, "Lohn von Sir Jost: Gold");
    check(save.xp() - fought == reward, "beide Löhne geben gleich viel Erfahrung");
}

// Die Wegplanung meidet Flächen, die den Helden versetzen (#3873): ein Streifen mit dem Skript eines echten
// Ausgangs liegt quer über der Strecke, der Weg geht außen herum.
SACRED_TEST_DATA(interact_march_teleport) {
    Play p(game_dir, 1);
    p.s->game().place_hero(game::CellPos{3237, 2527, 0});
    p.step(1.0);
    // Erreicht, und wie viele Zellen des Wegs im Streifen x 3247, y 2525..2529 liegen.
    const auto plan = [&p] {
        const flow::MarchDoors doors(*p.s, *p.in);
        const flow::MarchPlan way = flow::plan_march(p.vfs, &doors, p.s->game().hero().cell(), 3257, 2527, 0, {});
        size_t on = 0;
        for (const game::CellPos& c : way.cells) on += c.x == 3247 && c.y >= 2525 && c.y <= 2529;
        return std::make_pair(way.reached, on);
    };
    check(plan() == std::make_pair(true, size_t(1)), "ohne Fläche führt der gerade Weg durch den Streifen");
    script::ScriptPosition a;
    a.valid = true;
    a.x = 3247;
    a.y = 2525;
    script::ScriptPosition b = a;
    b.y = 2529;
    constexpr bool kTwoCorners = true;
    const_cast<interact::TriggerSet&>(p.in->triggers()).add_box("tprausHQ_5.7.3", a, b, kTwoCorners);
    check(plan() == std::make_pair(true, size_t(0)), "mit dem Teleporter dort geht der Weg außen herum");
    // Ein Ziel in der Fläche selbst (Eingang betreten) bleibt ohne Umweg erreichbar.
    const flow::MarchDoors doors(*p.s, *p.in);
    const flow::MarchPlan in = flow::plan_march(p.vfs, &doors, p.s->game().hero().cell(), 3247, 2527, 0, {});
    check(in.reached && in.end.x == 3247 && in.end.y == 2527 && in.expanded < 2000,
          "Ziel im Teleporter: erreicht nach " + std::to_string(in.expanded) + " Zellen");
    // Behind a portal he looks for the way back next to him.
    game::CellPos portal;
    check(doors.portal_near(p.s->game().hero().cell(), 10, portal) && portal.x == 3247, "the portal ten cells away");
    check(!doors.portal_near(p.s->game().hero().cell(), 9, portal), "none within nine cells");
}

// Half across the map: the search keeps a fixed number of sectors, and few of them have to come back (SAC-6352).
SACRED_TEST_DATA(interact_march_memory) {
    const Vfs vfs(game_dir, "");
    const flow::MarchPlan way = flow::plan_march(vfs, nullptr, game::CellPos{4415, 2993, 0}, 3374, 2541, 0, {});
    check(way.reached && way.cells.size() > 2000,
          std::to_string(way.cells.size()) + " cells, " + std::to_string(way.expanded) + " searched");
    check(way.most_sectors <= 110 && way.sector_loads < 600, "at most " + std::to_string(way.most_sectors) +
                                                                 " sectors at a time, " +
                                                                 std::to_string(way.sector_loads) + " loads");
}

// "wary": a way that passes enemies goes round them, and straight on where they stand at the goal itself (SAC-6294).
SACRED_TEST_DATA(interact_march_round_enemies) {
    Play p(game_dir, 1);
    p.s->game().place_hero(game::CellPos{3237, 2527, 0});
    const game::CellPos foe{3247, 2527, 0};
    // Reached, and how close the way comes to the enemy.
    const auto plan = [&p, foe](const std::vector<game::CellPos>& foes, int goal_x) {
        const flow::MarchPlan way =
            flow::plan_march(p.vfs, nullptr, p.s->game().hero().cell(), goal_x, 2527, 0, {}, -1, foes);
        int closest = 1000;
        for (const game::CellPos& c : way.cells)
            closest = (std::min)(closest, (std::max)(std::abs(c.x - foe.x), std::abs(c.y - foe.y)));
        return std::make_pair(way.reached, closest);
    };
    const auto straight = plan({}, 3257);
    check(straight.first && straight.second <= 2, "without enemies straight on");
    const auto round = plan({foe}, 3257);
    check(round.first && round.second >= 4, "round the enemy, " + std::to_string(round.second) + " cells away");
    const auto onto = plan({foe}, foe.x);
    check(onto.first && onto.second == 0, "an enemy at the goal does not keep him away");
}

// 93: Gold des Helden mindestens N (Exe 0x498C3C), samt AddGold, das noch nicht in der Ablage ist. 95 ist in der Exe
// immer falsch (0x49981A).
SACRED_TEST_DATA(interact_gold_condition) {
    const Play p(game_dir, 1);
    hud::HeroItemSink sink(*p.s);
    p.in->set_sink(&sink);
    script::Operand op;
    op.tag = 0x93;
    op.v[0] = 100;
    const script::CallContext ctx;
    p.s->character().inventory().set_gold(99);
    check(!p.s->host().test_condition(op, ctx), "99 Gold reichen nicht für 93:100");
    p.s->character().inventory().set_gold(100);
    check(p.s->host().test_condition(op, ctx), "100 Gold reichen für 93:100");
    op.tag = 0x95;
    check(!p.s->host().test_condition(op, ctx), "95 ist falsch");
}
