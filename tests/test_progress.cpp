// Fortschrittszahlen, die nicht schon ein anderer Fall liefert (tools/progress.py, docs/progress.md).
//
// script_host: Anteil aller Skript-Datensätze der 20 Skriptbäume, deren Typ die Engine mit Wirkung ausführt.
// Gewicht je Typ = Zahl seiner Datensätze in allen FunkCode/StartCode/QuestCode-Dateien. Als ausgeführt zählen
// Typen, die der Interpreter selbst erledigt (Ablauf, Variablen, Aufrufe, Tabellen), Typen, die auch das Original
// nie ausführt (Questvorlagen, Typen ohne Fall in der Sprungtabelle), und Welt- und Questtypen nur dann, wenn der
// Skript-Host sie in zwei Seraphim-Sitzungen (Grundspiel und Add-on) mit Wirkung umgesetzt hat
// (HostStats::handled_ops): Start, jede Funktion einmal, jede Quest eingerichtet und betreten, jede Funktion noch
// einmal, dazu der Stand "20 Kopfgelder" und die Ströme von DQStartRegion<n>, die der Interpreter wie das Original
// ablehnt.
#include <algorithm>
#include <cstdio>
#include <set>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/session.h"
#include "interact/interaction.h"
#include "script/netscript.h"
#include "script/opcodes.h"
#include "script/script_tree.h"

using namespace sacred;
using sacred::test::check;

SACRED_TEST_DATA(progress_script_host) {
    uint64_t per_op[256] = {};
    uint64_t total = 0;
    for (const std::string& rel : script::script_directories()) {
        std::string d = rel;
        std::replace(d.begin(), d.end(), '/', '\\');
        const std::string dir = path_join(game_dir, d);
        for (const char* name : {"FunkCode.bin", "StartCode.bin", "QuestCode.bin"}) {
            const std::vector<uint8_t> data = read_file(path_join(dir, name));
            const script::CodeScan s = script::scan_code({data.data(), data.size()});
            for (int i = 0; i < 256; ++i) per_op[i] += s.per_op[i];
            total += s.records;
        }
    }

    Vfs vfs(game_dir, "");
    // Ein Durchlauf einer Sitzung (Grundspiel oder Add-on, je mit dem Baum der Seraphim). Er liefert die Typen, die der
    // Host mit Wirkung umgesetzt hat. Zwei Sitzungen, weil SetFocus nur in den Bäumen des Add-ons, der Gladiatorin und
    // der gemeinsamen Bäume vorkommt, nicht im Grundbaum der Seraphim.
    const auto walk = [&](bool underworld) {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        cfg.hero.underworld = underworld;
        game::GameSession session(vfs, cfg);
        // Paket interact: Auslöser, Dialogtabellen und Meldungen des Startskripts zählen mit, wenn sie Wirkung haben.
        interact::Interaction interaction(session);
        while (!session.load_step()) {
        }
        // Beim Start läuft nur ein kleiner Teil der Typen. Danach jede Funktion des Baums einmal, mit den echten
        // Operanden: ein Typ zählt, wenn er dabei mindestens einmal Wirkung hatte (und nebenbei darf nichts abstürzen).
        // FillChest wirkt nur, während ein Behälter geöffnet wird (seine Funktion hat sonst kein Objekt): erst eine
        // Truhe auf dem normalen Weg öffnen, vor dem Durchlauf, der Funktionen als erledigt zurücklassen kann.
        for (const game::WorldObject& o : session.population().objects()) {
            if (o.gone || o.contents.find("ill") == std::string::npos) continue;
            interaction.use_now(o.id);
            if (session.host().stats().handled_ops.count(78)) break;
        }
        const script::Vectoren& vec = session.tree().vectoren();
        const int functions = int(vec.functions.size());
        const auto run_all = [&] {
            for (int i = 1; i < functions; ++i) {
                session.host().begin(game::Origin::Script, 40, 40);
                session.interpreter().run_function(i);
            }
        };
        run_all();
        // Zweiter Durchlauf wie ein Spiel, das alle Quests aufgenommen hat: jede Quest eingerichtet und betreten (ihre
        // Figuren und Objekte stehen), dann jede Funktion noch einmal. Ohne das lehnt der Interpreter alle Funktionen
        // der Quests ab (sie sind nicht eingerichtet), und kein Befehl findet seine Kreatur oder sein Objekt.
        for (size_t q = 1; q < vec.quests.size(); ++q) session.interpreter().set_up_quest(int32_t(vec.quests[q].id));
        for (size_t q = 1; q < vec.quests.size(); ++q) {
            session.host().begin(game::Origin::Script, 40, 40);
            session.interpreter().trigger_quest(int32_t(vec.quests[q].id));
        }
        run_all();
        // Kopfgeldbelohnung: der Knopf zählt Kopfgeld5 hoch und gibt bei 21 (und noch nicht gesetztem Questbit 7)
        // Attribut- und Fertigkeitspunkte. Der Stand "20 Kopfgelder erledigt" bringt ihn dorthin.
        session.interpreter().set_var("Kopfgeld5", 20);
        session.host().begin(game::Origin::Script, 40, 40);
        session.interpreter().run_function("btn_Kopfgeldbelohnung");
        // DQStartRegion<n> (CheckForQuestPool) lehnt das Original schon am Namen ab (0x46BB72), der Interpreter auch.
        // Hier läuft ihr Strom trotzdem, damit der Befehl seine (leere) Vorlagenliste durchsucht.
        for (int i = 1; i < functions; ++i) {
            if (vec.functions[size_t(i)].name.compare(0, 13, "DQStartRegion") != 0) continue;
            session.host().begin(game::Origin::Script, 40, 40);
            script::CallContext ctx;
            ctx.function = i;
            session.interpreter().run_stream(session.tree().function_code(i), ctx);
        }
        std::set<uint16_t> ops;
        for (const auto& e : session.host().stats().handled_ops) ops.insert(e.first);
        return ops;
    };
    std::set<uint16_t> handled = walk(false);
    const std::set<uint16_t> addon = walk(true);
    handled.insert(addon.begin(), addon.end());

    uint64_t done = 0;
    int types_done = 0, types_used = 0;
    for (int op = 0; op < 256; ++op) {
        if (!per_op[op]) continue;
        ++types_used;
        const script::Handling h = script::opcode_info(uint16_t(op)).handling;
        bool ok = false;
        switch (h) {
            case script::Handling::Flow:
            case script::Handling::Variable:
            case script::Handling::Call:
            case script::Handling::Table:
            case script::Handling::Template:
            case script::Handling::NoCase:
                ok = true;
                break;
            case script::Handling::Quest:
            case script::Handling::Host:
                ok = handled.count(uint16_t(op)) > 0;
                break;
        }
        if (!ok)
            std::printf(
                "     fehlt %3d %-24s %7llu"
                "\n",
                op, script::opcode_name(uint16_t(op)), (unsigned long long)per_op[op]);
        if (ok) {
            done += per_op[op];
            ++types_done;
        }
    }
    std::printf("     Skript-Typen mit Wirkung: %d von %d, Datensätze %llu von %llu\n", types_done, types_used,
                (unsigned long long)done, (unsigned long long)total);
    check(total == 2203278, "alle 2.203.278 Skript-Datensätze gezählt (docs/module-script.md)");
    check(done > 0 && done <= total, "Anteil der ausgeführten Skript-Datensätze bestimmt");
    sacred::test::progress("script_host", (long long)done, (long long)total);
    sacred::test::progress("script_types", types_done, types_used);
}
