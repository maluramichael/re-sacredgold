// Heldendateien save/heroNN.pax und die Charakterliste des Unterwelt-Feldzugs (gamedata/hero_save.h,
// ui/hero_list_screen.cpp). Gegen die zwei Helden, die die GOG-Fassung unter __support/save/save mitbringt; die Werte
// des Originals dazu aus OpenSacred docs/02-data-formats.md §9.
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "game/combat.h"
#include "game/hero_character.h"
#include "game/savegame.h"
#include "game/session.h"
#include "gamedata/am_container.h"
#include "gamedata/gamedata.h"
#include "gamedata/hero_save.h"
#include "hud/hud_text.h"
#include "ui/frontend.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string heroes_dir(const std::string& game_dir) {
    return path_join(game_dir, "__support/save/save");
}

// Ein Klick (Druck in einem Bild, Loslassen im nächsten) auf die Mitte eines virtuellen Rechtecks, 1024x768.
void click(Frontend& fe, const RectF& v) {
    UiInput in;
    in.mouse_x = v.x + v.w / 2;
    in.mouse_y = v.y + v.h / 2;
    in.dt = 0.02;
    fe.frame(nullptr, 1024, 768, in);
    in.mouse_down = in.mouse_pressed = true;
    fe.frame(nullptr, 1024, 768, in);
    in.mouse_down = in.mouse_pressed = false;
    in.mouse_released = true;
    fe.frame(nullptr, 1024, 768, in);
}

const FrontendEvent* start_event(const std::vector<FrontendEvent>& ev) {
    for (const FrontendEvent& e : ev)
        if (e.kind == FrontendEvent::Kind::StartGame) return &e;
    return nullptr;
}

HeroSave made_up(int slot, uint32_t hero_class, uint32_t level) {
    HeroSave h;
    h.slot = slot;
    h.path = "held" + std::to_string(slot);
    h.summary.hero_class = hero_class;
    h.summary.level = level;
    h.summary.name = "H";
    return h;
}

}  // namespace

SACRED_TEST(hero_save_difficulties_by_wins) {
    HeroSummary s;
    check(hero_save_difficulties(s) == 2, "ohne Sieg Bronze und Silber");
    s.wins[0] = 1;
    check(hero_save_difficulties(s) == 2, "Bronze gewonnen: bis Silber");
    s.wins[1] = 3;
    check(hero_save_difficulties(s) == 3, "Silber gewonnen: bis Gold");
    s.wins[4] = 1;
    check(hero_save_difficulties(s) == 5, "höchstens bis Niob");
}

SACRED_TEST(hero_list_flow) {
    const std::vector<HeroSave> saves = {made_up(2, 1, 24), made_up(6, 8, 25)};
    FontCache cache;
    FrontendData data;
    data.hero_saves = &saves;
    Frontend fe(Look::Underworld, cache, data);
    click(fe, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[1]));
    check(fe.screen() == Screen::Hero && fe.hero_list() && fe.figures().size() == 8,
          "Unterwelt-Feldzug öffnet die Charakterliste mit acht Sockeln");
    click(fe, fe.figures()[0].window);
    click(fe, Frontend::hero_start_rect());
    check(fe.hero_chosen() < 0 && fe.screen() == Screen::Hero, "freier Sockel: keine Wahl, Start Game aus");
    click(fe, fe.figures()[2].window);
    check(fe.hero_chosen() < 0, "Held unter Stufe 25 wird nicht gewählt");
    click(fe, fe.figures()[6].window);
    fe.take_events();
    click(fe, Frontend::hero_start_rect());
    const std::vector<FrontendEvent> ev = fe.take_events();
    const FrontendEvent* e = start_event(ev);
    check(e && e->hero_class == 8 && e->underworld_campaign && e->hero_file == "held6" && e->name == "H" &&
              e->difficulty == 0 && fe.screen() == Screen::Loading,
          "Stufe 25 gewählt: Start Game nennt Datei, Klasse und Namen");
    fe.open_hero_list();
    click(fe, Frontend::hero_back_rect());
    check(fe.screen() == Screen::Main, "Back führt ins Hauptmenü");
    click(fe, Frontend::menu_entry_rect(fe.menu_entries(Screen::Main)[0]));
    check(fe.screen() == Screen::Hero && !fe.hero_list(), "Ancaria-Feldzug zeigt weiter die Klassen");
}

SACRED_TEST(hero_name_field_rules) {
    FontCache cache;
    FrontendData data;
    Frontend fe(Look::Underworld, cache, data);
    fe.open_hero(true, true);
    click(fe, fe.figures()[1].window);
    const std::string def = fe.hero_name();
    UiInput del;
    del.key_delete = true;
    fe.frame(nullptr, 1024, 768, del);
    UiInput in;
    in.typed = "\\/:<>|*?\"\xc3\xa4\xc3\xb6\xc3\xbc";
    fe.frame(nullptr, 1024, 768, in);
    check(fe.hero_name() == in.typed, "alle Zeichen und Umlaute landen im Namen: " + fe.hero_name());
    const std::string typed = fe.hero_name();
    click(fe, fe.figures()[1].window);
    check(fe.hero_name() == typed, "Klick auf dieselbe Figur lässt den Namen stehen");
    click(fe, fe.figures()[3].window);
    click(fe, fe.figures()[1].window);
    check(fe.hero_name() == def, "andere Figur: zurück auf die Vorgabe");
    fe.frame(nullptr, 1024, 768, del);
    fe.take_events();
    click(fe, Frontend::hero_start_rect());
    const std::vector<FrontendEvent> ev = fe.take_events();
    check(start_event(ev) != nullptr, "Start Game auch mit leerem Namen");
}

SACRED_TEST_DATA(hero_save_gog_files) {
    const std::vector<HeroSave> saves = load_hero_saves(heroes_dir(game_dir));
    check(saves.size() == 2, "zwei Heldendateien der GOG-Fassung: " + std::to_string(saves.size()));
    if (saves.size() != 2) return;
    struct Want {
        int slot;
        uint32_t cls;
        const char* name;
        int worn;
        uint32_t gold;
        size_t backpack;
    };
    const Want want[2] = {{6, 8, "Dwarf", 15, 977384, 33}, {7, 9, "Daemon", 14, 979644, 39}};
    Vfs vfs(game_dir, "");
    const GameData gd = GameData::load(vfs);
    for (int i = 0; i < 2; ++i) {
        const HeroSave& h = saves[size_t(i)];
        const Want& w = want[i];
        const int worn = int(
            std::count_if(h.summary.equipment.begin(), h.summary.equipment.end(), [](uint32_t t) { return t != 0; }));
        check(h.slot == w.slot && h.summary.hero_class == w.cls && h.summary.level == 29 && h.summary.name == w.name,
              std::string(w.name) + ": Platz, Klasse, Stufe 29 und Name aus der Übersicht");
        check(worn == w.worn && hero_save_difficulties(h.summary) == 2,
              std::string(w.name) + ": " + std::to_string(worn) + " getragene Typen, Bronze und Silber");
        const HeroTemplate t = HeroTemplate::load(h.path);
        check(t.stats.level == 29 && t.stats.experience == 1800000 && t.stats.gold == w.gold &&
                  t.backpack.cells.size() == w.backpack,
              std::string(w.name) + ": Erfahrung, Gold und Rucksack der Datei");

        const game::HeroCharacter c(gd, t, h.summary.name);
        int equipped = 0;
        for (uint32_t id : c.inventory().worn()) equipped += id ? 1 : 0;
        bool sets = !t.backpack.weapon_sets.empty();
        for (uint32_t id : t.backpack.weapon_sets) sets = sets && c.inventory().item(id) != nullptr;
        check(c.level() == 29 && c.inventory().gold() == w.gold && equipped == w.worn && sets &&
                  c.health() == c.max_health(),
              std::string(w.name) + ": Held aus der Datei mit " + std::to_string(equipped) +
                  " getragenen Gegenständen, alle Waffensätze dabei, volles Leben");
        check(c.inventory().items().size() >= size_t(w.worn) + w.backpack,
              std::string(w.name) + ": " + std::to_string(c.inventory().items().size()) + " Gegenstände");
        // Fertigkeiten: der Anteil der Items steht in der Datei getrennt (@1033); er muss aus der Ausrüstung folgen,
        // sonst wäre es falsch, nur die Basis zu nehmen.
        std::string skills;
        bool bonus = true;
        for (int k = 0; k < 8; ++k) {
            if (!t.stats.skills[k]) continue;
            int sum = 0;
            for (const ItemValues& v : c.inventory().worn_values())
                for (int e = 0; e < 8; ++e)
                    if (int(v.bonus_effect[e] & 0xFFFF) == 599 + t.stats.skills[k]) sum += v.bonus_value[e];
            skills += " " + std::to_string(t.stats.skills[k]) + ":" + std::to_string(sum) + "/" +
                      std::to_string(t.stats.skill_bonus[k]);
            bonus = bonus && sum == t.stats.skill_bonus[k];
        }
        check(bonus, std::string(w.name) + ": Itemanteil der Fertigkeiten (Ausrüstung/Datei):" + skills);
        // Statistikfenster wie das Original: Basis plus Items (OpenSacred character.md, 0x6A9790).
        const hud::StatsView view = hud::stats_view(c);
        bool shown = !view.skills.empty();
        for (size_t k = 0; k < view.skills.size() && k < 8; ++k)
            shown = shown && view.skills[k].level == t.stats.skill_base[k] + t.stats.skill_bonus[k] &&
                    view.skills[k].raised == (t.stats.skill_bonus[k] > 0);
        check(shown, std::string(w.name) + ": Statistikfenster zeigt Basis plus Items, erhöhte blau");
        // Attribute mit Items: die Datei hält die Werte, die das Original gerechnet hat (0xC7 @997).
        std::string detail;
        bool same = true;
        for (int a = 0; a < 6; ++a) {
            detail +=
                " " + std::to_string(c.block().attributes[size_t(a)]) + "/" + std::to_string(t.stats.attributes[a]);
            same = same && c.block().attributes[size_t(a)] == t.stats.attributes[a];
        }
        check(same, std::string(w.name) + ": Attribute wie vom Original gerechnet (Engine/Datei):" + detail);
    }
}

SACRED_TEST_DATA(hero_save_start_and_reload) {
    const std::vector<HeroSave> saves = load_hero_saves(heroes_dir(game_dir));
    if (saves.empty()) {
        check(false, "keine Heldendateien");
        return;
    }
    Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = saves[0].summary.hero_class;
    cfg.hero.name = saves[0].summary.name;
    cfg.hero.underworld = true;
    cfg.hero.hero_file = saves[0].path;
    cfg.sector_functions = false;
    size_t items = 0;
    std::vector<uint8_t> state;
    {
        game::GameSession s(vfs, cfg);
        s.load_all();
        items = s.character().inventory().items().size();
        const game::CellPos st = s.start_cell();
        check(s.character().level() == 29 && items > 40 && st.x == 6265 && st.y == 3864,
              "Unterwelt mit dem Zwerg der Datei: Stufe 29, Start aus dem Startskript (" + std::to_string(st.x) + ", " +
                  std::to_string(st.y) + ")");
        state = game::save_session(s);
    }
    // Ein Spielstand trägt den Helden selbst: Laden ohne die Heldendatei.
    cfg.hero.hero_file.clear();
    game::GameSession s(vfs, cfg);
    s.load_all();
    std::string err;
    const bool ok = game::load_session_state(s, ByteView(state.data(), state.size()), &err);
    check(ok && s.character().level() == 29 && s.character().inventory().items().size() == items,
          "Spielstand mit dem Helden lädt ohne die Datei: " + err);
}

// A hero file whose summary carries the hardcore flag (0xC3 +0xF3, 0x6058A0): his death is for good (0x541073).
SACRED_TEST_DATA(hero_save_hardcore_death) {
    const std::vector<HeroSave> saves = load_hero_saves(heroes_dir(game_dir));
    if (saves.empty()) {
        check(false, "no hero files");
        return;
    }
    std::vector<uint8_t> file = read_file(saves[0].path);
    for (const AmEntry& e : am_directory(ByteView(file.data(), file.size())).entries)
        if (e.tag == 0xC3) file.at(e.offset + 0xF3) = 1;
    const Vfs vfs(game_dir, "");
    game::SessionConfig cfg;
    cfg.hero.hero_class = saves[0].summary.hero_class;
    cfg.hero.underworld = true;
    cfg.hero.hero_file = path_join(temp_directory(), "sacred_hardcore.pax");
    cfg.sector_functions = false;
    write_file(cfg.hero.hero_file, file);
    std::vector<uint8_t> state;
    {
        game::GameSession s(vfs, cfg);
        s.load_all();
        std::remove(cfg.hero.hero_file.c_str());
        check(s.character().hardcore(), "the flag comes from the file");
        s.combat().script_health(0, 0);
        check(s.combat().hero_dead(), "the hero dies");
        for (int i = 0; i < 8 * 60; ++i) s.update(1.0 / 60.0);
        check(s.combat().hero_dead() && s.character().health() == 0, "a hardcore hero still lies dead after 8 s");
        state = game::save_session(s);
    }
    cfg.hero.hero_file.clear();
    game::GameSession s(vfs, cfg);
    s.load_all();
    check(!s.character().hardcore(), "a new hero is not hardcore");
    std::string err;
    check(game::load_session_state(s, ByteView(state.data(), state.size()), &err), "our save loads: " + err);
    for (int i = 0; i < 8 * 60; ++i) s.update(1.0 / 60.0);
    check(s.character().hardcore() && s.combat().hero_dead(), "our save keeps the flag and the death");
}
