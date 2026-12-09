// Erfolge (game/achievements.h, game/achievement_defs.h, game/achievement_account.h, Karte #3344): Zähler und Ziel,
// Laden und Speichern, Definitionsdatei, Konto, nie im Original-Modus. Ohne Fenster und ohne Spieldaten.
#include <windows.h>

#include <exception>
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "events/events.h"
#include "game/achievement_account.h"
#include "game/achievement_defs.h"
#include "game/achievements.h"
#include "game/save_io.h"

using namespace sacred;
using sacred::game::AchievementDef;
using sacred::game::Achievements;
using sacred::test::check;

namespace {

AchievementDef def(const char* id, const char* counter, int64_t target) {
    AchievementDef d;
    d.id = id;
    d.title.en = id;
    d.counter = counter;
    game::parse_counter(counter, &d.spec);
    d.target = target;
    return d;
}

struct Rig {
    events::Bus bus;
    Achievements ach{bus};
    std::vector<std::string> fired;
    explicit Rig(std::vector<AchievementDef> defs) {
        ach.set_definitions(std::move(defs));
        ach.set_on_unlock([this](const AchievementDef& d) { fired.push_back(d.id); });
        ach.set_active(true);
    }
};

events::Kill kill(int type, int level) {
    events::Kill k;
    k.creature_type = type;
    k.level = level;
    k.by_hero = true;
    return k;
}

events::Kill boss_kill(int type, int level) {
    events::Kill k = kill(type, level);
    k.boss = true;
    return k;
}

events::Kill champion_kill(int type, int level) {
    events::Kill k = kill(type, level);
    k.champion = true;
    return k;
}

events::Kill foreign_kill(int type, int level) {
    events::Kill k = kill(type, level);
    k.by_hero = false;
    return k;
}

}  // namespace

SACRED_TEST(achievements_unlock_exactly_once) {
    Rig r({def("ten", "kills", 10)});
    for (int i = 0; i < 9; ++i) r.bus.emit(kill(1, 1));
    check(r.fired.empty() && r.ach.value("ten") == 9 && !r.ach.unlocked("ten"), "bei 9 von 10 noch nichts");
    r.bus.emit(kill(1, 1));
    check(r.fired.size() == 1 && r.fired[0] == "ten" && r.ach.unlocked("ten"), "beim zehnten Kill genau einmal");
    for (int i = 0; i < 5; ++i) r.bus.emit(kill(1, 1));
    check(r.fired.size() == 1 && r.ach.value("ten") == 15 && r.ach.unlocked_count() == 1,
          "danach kein zweites Mal, der Zähler läuft weiter");
}

SACRED_TEST(achievements_kill_counters) {
    Rig r({def("all", "kills", 100), def("boss", "kills_boss", 100), def("champ", "kills_champion", 100),
           def("type", "kills_type:7", 100), def("high", "kills_level:20", 100)});
    r.bus.emit(kill(7, 25));           // zählt überall außer Boss und Champion
    r.bus.emit(boss_kill(8, 5));       // Boss
    r.bus.emit(champion_kill(8, 30));  // Champion, Stufe 30
    r.bus.emit(foreign_kill(7, 40));   // nicht vom Helden: zählt nirgends
    check(r.ach.value("all") == 3 && r.ach.value("boss") == 1 && r.ach.value("champ") == 1 &&
              r.ach.value("type") == 1 && r.ach.value("high") == 2,
          "Zähler nach Typ, Stufe, Boss und Champion; Kills anderer zählen nicht");
}

SACRED_TEST(achievements_other_counters) {
    Rig r({def("deaths", "hero_deaths", 100), def("level", "level", 100), def("quests", "quests", 100),
           def("items", "items", 100), def("blue", "items_quality:5", 100), def("regions", "regions", 100),
           def("gained", "gold_gained", 100000), def("held", "gold_held", 100000)});
    r.bus.emit(events::HeroDeath{3});
    r.bus.emit(events::LevelUp{1, 2});
    r.bus.emit(events::LevelUp{9, 10});
    r.bus.emit(events::LevelUp{4, 5});  // niedriger als der Höchststand: bleibt 10
    r.bus.emit(events::QuestSolved{5});
    r.bus.emit(events::QuestSolved{5});  // dieselbe Quest zählt nicht doppelt
    r.bus.emit(events::QuestSolved{6});
    r.bus.emit(events::ItemFound{1, 0, 1});
    r.bus.emit(events::ItemFound{2, 5, 1});
    r.bus.emit(events::ItemFound{3, 15, 1});
    r.bus.emit(events::RegionEntered{1});
    r.bus.emit(events::RegionEntered{2});
    r.bus.emit(events::RegionEntered{1});
    r.bus.emit(events::GoldChanged{0, 500});
    r.bus.emit(events::GoldChanged{500, 100});  // Ausgabe: kein Zuwachs, der Höchststand bleibt
    r.bus.emit(events::GoldChanged{100, 300});
    check(r.ach.value("deaths") == 1 && r.ach.value("level") == 10 && r.ach.value("quests") == 2 &&
              r.ach.value("items") == 3 && r.ach.value("blue") == 2 && r.ach.value("regions") == 2,
          "Tode, höchste Stufe, verschiedene Quests, Gegenstände, Qualität, verschiedene Regionen");
    check(r.ach.value("gained") == 700 && r.ach.value("held") == 500, "Gold: Zuwachs summiert, Höchststand");
}

SACRED_TEST(achievements_inactive_counts_nothing) {
    Rig r({def("first", "kills", 1), def("lvl", "level", 2)});
    r.ach.set_active(false);
    r.bus.emit(kill(1, 1));
    r.bus.emit(events::LevelUp{1, 2});
    check(r.fired.empty() && r.ach.value("first") == 0 && r.ach.empty(), "aus: kein Zähler, keine Meldung, kein Stand");
    check(!game::achievements_active(true, true) && !game::achievements_active(false, false) &&
              game::achievements_active(true, false),
          "gilt nie im Original-Modus, sonst nach der Einstellung");
    r.ach.set_active(game::achievements_active(true, false));
    r.bus.emit(kill(1, 1));
    check(r.fired.size() == 1, "wieder an: zählt");
}

SACRED_TEST(achievements_save_roundtrip) {
    Rig r({def("a", "kills", 3), def("q", "quests", 5), def("r", "regions", 5)});
    for (int i = 0; i < 3; ++i) r.bus.emit(kill(1, 1));
    r.bus.emit(events::QuestSolved{9});
    r.bus.emit(events::RegionEntered{4});
    check(!r.ach.empty(), "es gibt etwas zu speichern");
    const game::SaveSection sec = r.ach.section();
    check(sec.tag == game::kAchievementSaveTag, "Kennung ACH1");

    Rig other({def("a", "kills", 3), def("q", "quests", 5), def("r", "regions", 5)});
    other.ach.apply(Achievements::read(ByteView(sec.data.data(), sec.data.size())));
    check(other.ach.value("a") == 3 && other.ach.unlocked("a") && other.ach.value("q") == 1 &&
              other.ach.stage().regions.count(4) == 1,
          "Zähler, erreichte Erfolge und Mengen kommen zurück");
    other.bus.emit(events::QuestSolved{9});
    other.bus.emit(kill(1, 1));
    check(other.ach.value("q") == 1 && other.fired.empty() && other.ach.value("a") == 4,
          "die geladene Quest zählt nicht noch einmal, ein erreichter Erfolg meldet sich nicht neu");
    other.bus.emit(events::QuestSolved{10});
    check(other.ach.value("q") == 2, "eine neue Quest zählt weiter");
}

SACRED_TEST(achievements_old_save_and_damage) {
    const Achievements::Stage none = Achievements::read(ByteView());
    check(none.value.empty() && none.unlocked.empty() && none.quests.empty(), "Stand ohne Abschnitt: leere Stage");
    Rig r({def("a", "kills", 1)});
    r.bus.emit(kill(1, 1));
    const game::SaveSection sec = r.ach.section();
    bool cut = false, version = false;
    try {
        Achievements::read(ByteView(sec.data.data(), sec.data.size() - 3));
    } catch (const std::exception&) {
        cut = true;
    }
    std::vector<uint8_t> bad = sec.data;
    bad[0] = 99;
    try {
        Achievements::read(ByteView(bad.data(), bad.size()));
    } catch (const std::exception&) {
        version = true;
    }
    check(cut && version, "abgeschnittener Abschnitt und fremde Fassung werfen, statt Unsinn zu laden");
    Rig fresh({def("a", "kills", 1)});
    check(fresh.ach.empty(), "frischer Zähler hat nichts zu speichern");
}

SACRED_TEST(achievements_unknown_ids_survive) {
    // Ein Mod, der einen Erfolg liefert, wird entfernt: der Stand behält den Eintrag, falls er zurückkommt.
    Rig r({def("modded", "kills", 2)});
    r.bus.emit(kill(1, 1));
    const game::SaveSection sec = r.ach.section();
    Rig without({def("other", "kills", 1)});
    without.ach.apply(Achievements::read(ByteView(sec.data.data(), sec.data.size())));
    check(without.ach.value("modded") == 1 && without.ach.unlocked_count() == 0, "fremder Eintrag bleibt, zählt nicht");
    const game::SaveSection again = without.ach.section();
    Rig back({def("modded", "kills", 2)});
    back.ach.apply(Achievements::read(ByteView(again.data.data(), again.data.size())));
    check(back.ach.value("modded") == 1, "und ist wieder da, wenn der Mod zurückkommt");
}

SACRED_TEST(achievements_builtin_set) {
    const std::vector<AchievementDef>& defs = game::builtin_achievements();
    std::set<std::string> ids;
    bool ok = true;
    for (const AchievementDef& d : defs) {
        game::CounterSpec spec;
        ok = ok && ids.insert(d.id).second && game::parse_counter(d.counter, &spec) && d.target >= 1 &&
             !d.title.en.empty() && !d.title.de.empty() && !d.text.en.empty() && !d.text.de.empty();
    }
    check(ok, "jede Kennung einmal, Zähler gültig, Ziel ab 1, Texte in beiden Sprachen");
    check(defs.size() >= 15 && defs.size() <= 30, "zwischen 15 und 30 eingebaute Erfolge");
}

SACRED_TEST(achievements_counter_syntax) {
    game::CounterSpec s;
    check(game::parse_counter("kills", &s) && s.kind == game::CounterKind::Kills, "kills");
    check(game::parse_counter("kills_type:12", &s) && s.kind == game::CounterKind::KillsType && s.arg == 12,
          "kills_type:12");
    check(!game::parse_counter("kills_type", &s) && !game::parse_counter("kills:3", &s) &&
              !game::parse_counter("kills_type:x", &s) && !game::parse_counter("items_quality:16", &s) &&
              !game::parse_counter("unsinn", &s) && !game::parse_counter("", &s),
          "fehlende oder überflüssige Zahl, unbekannter Name, Qualität über 15");
}

SACRED_TEST(achievements_defs_parse) {
    const std::string text =
        "# eigene Erfolge\n"
        "[goblin_bane]\n"
        "title = Goblin bane\n"
        "title_de = Goblinschreck\n"
        "text = Defeat 20 goblins.\n"
        "counter = Kills_Type:35\n"
        "target = 20\n"
        "reward = gold:500\n"
        "[broken_counter]\n"
        "title = Broken\n"
        "counter = nonsense\n"
        "target = 5\n"
        "[no_target]\n"
        "counter = kills\n"
        "[bad_target]\n"
        "counter = kills\n"
        "target = zero\n"
        "[zero_target]\n"
        "counter = kills\n"
        "target = 0\n"
        "this line has no equals sign\n"
        "[ bad id ]\n"
        "counter = kills\n"
        "target = 1\n"
        "[only_german]\n"
        "title_de = Nur deutsch\n"
        "text_de = Nur deutscher Text.\n"
        "counter = quests\n"
        "target = 2\n"
        "unknown_key = ignored\n";
    const std::vector<AchievementDef> defs = game::parse_achievement_ini(text);
    check(defs.size() == 2, "zwei brauchbare Abschnitte, Kaputtes übergangen");
    check(defs.size() == 2 && defs[0].id == "goblin_bane" && defs[0].spec.kind == game::CounterKind::KillsType &&
              defs[0].spec.arg == 35 && defs[0].target == 20 && defs[0].reward == "gold:500" &&
              defs[0].title.pick(true) == "Goblinschreck" && defs[0].title.pick(false) == "Goblin bane" &&
              defs[0].text.pick(true) == "Defeat 20 goblins.",
          "Felder, Zähler ohne Rücksicht auf Groß und Klein, Rückfall auf die andere Sprache");
    check(defs.size() == 2 && defs[1].id == "only_german" && defs[1].title.pick(false) == "Nur deutsch",
          "nur deutscher Text gilt auch im Englischen als Rückfall");
    check(game::parse_achievement_ini("").empty() && game::parse_achievement_ini("[x]\n").empty() &&
              game::parse_achievement_ini("garbage\r\n\r\n[=]\r\n").empty(),
          "leer und Müll ergeben nichts");
}

SACRED_TEST(achievements_defs_merge) {
    std::vector<AchievementDef> base = {def("a", "kills", 1), def("b", "kills", 5)};
    game::merge_achievements(base, {def("b", "kills", 50), def("c", "quests", 1)});
    check(base.size() == 3 && base[1].id == "b" && base[1].target == 50 && base[2].id == "c",
          "gleiche Kennung ersetzt an Ort und Stelle, neue kommen ans Ende");
}

SACRED_TEST(achievements_account_json) {
    game::AchievementAccount a;
    check(a.add({"first_blood", "Held", 3, 1765300000}) && !a.add({"first_blood", "Anderer", 9, 1}),
          "das erste Mal bleibt");
    a.add({"odd", std::string("Na\"me\\\x84 ") + "\xe4", 1, 5});  // Anführungszeichen, Schrägstrich, ANSI
    const std::string text = game::format_account(a);
    game::AchievementAccount back;
    check(game::parse_account(text, &back) && back.unlocked.size() == 2, "Schreiben und Lesen");
    check(back.unlocked.size() == 2 && back.unlocked[0].id == "first_blood" && back.unlocked[0].hero == "Held" &&
              back.unlocked[0].level == 3 && back.unlocked[0].time == 1765300000,
          "Felder des ersten Eintrags");
    check(back.unlocked.size() == 2 && back.unlocked[1].hero == a.unlocked[1].hero, "Zeichen und ANSI überleben");
    bool ascii = true;
    for (const char c : text) ascii = ascii && static_cast<unsigned char>(c) < 0x80;
    check(ascii, "die Datei ist reines ASCII");
    game::AchievementAccount empty;
    check(game::parse_account(game::format_account(empty), &empty) && empty.unlocked.empty(), "leeres Konto");
}

SACRED_TEST(achievements_account_lenient) {
    game::AchievementAccount a;
    check(!game::parse_account("", &a) && !game::parse_account("[1,2]", &a) && !game::parse_account("{\"a\": ", &a) &&
              !game::parse_account("{\"unlocked\": [}", &a) && a.unlocked.empty(),
          "kaputt oder kein Objekt: false und leer");
    check(game::parse_account("{\"version\": 1, \"extra\": {\"x\": [1, 2, {\"y\": null}]}, \"unlocked\": [7, "
                              "{\"id\": \"ok\"}, {\"hero\": \"ohne id\"}, {\"id\": \"two\", \"level\": 4}]}",
                              &a) &&
              a.unlocked.size() == 2 && a.unlocked[0].id == "ok" && a.unlocked[1].level == 4,
          "unbekannte Schlüssel übergangen, kaputte Einträge entfallen, die guten bleiben");
    std::string deep;
    for (int i = 0; i < 200; ++i) deep += '[';
    check(!game::parse_account(deep, &a), "zu tief verschachtelt ist kaputt, kein Absturz");
    check(game::account_path("C:\\Spiel\\sacred.ini") == "C:\\Spiel\\achievements.json" &&
              game::account_path("sacred.ini") == "achievements.json",
          "die Datei liegt neben der ini");
}

SACRED_TEST(achievements_account_file) {
    char tmp[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, tmp);
    const std::string dir = path_join(tmp, "sacred_ach_test");
    CreateDirectoryA(dir.c_str(), nullptr);
    const std::string path = game::account_path(path_join(dir, "sacred.ini"));
    DeleteFileA(path.c_str());
    game::AchievementAccount a, b;
    check(!game::load_account(path, &b) && b.unlocked.empty(), "ohne Datei: false, leer");
    a.add({"x", "Held", 2, 3});
    check(game::save_account(path, a) && !file_exists(path + ".tmp"), "atomar geschrieben, keine Hilfsdatei übrig");
    check(game::load_account(path, &b) && b.unlocked.size() == 1 && b.unlocked[0].id == "x", "zurückgelesen");
    a.add({"y", "Held", 4, 5});
    check(game::save_account(path, a) && game::load_account(path, &b) && b.unlocked.size() == 2, "überschrieben");
    DeleteFileA(path.c_str());
    RemoveDirectoryA(dir.c_str());
}
