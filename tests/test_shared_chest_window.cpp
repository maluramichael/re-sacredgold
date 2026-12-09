// Fenster der gemeinsamen Truhe (Karte 3349) ohne Renderer: Klicks auf den Rucksack legen ein, Klicks auf die Truhe
// nehmen heraus, der Zeiger legt ein, das Inventar schließt das Fenster. Die Vorgänge selbst prüft
// test_shared_chest_move.cpp.
#include <memory>
#include <string>
#include <utility>

#include "assets/vfs.h"
#include "check.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "gfx/viewport.h"
#include "hud/hud.h"
#include "hud/hud_layout.h"
#include "hud/shared_chest_window.h"
#include "ui/font.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

const GameData& window_game_data(const std::string& game_dir) {
    static std::unique_ptr<GameData> g;
    if (!g) {
        const Vfs vfs(game_dir, "");
        g = std::make_unique<GameData>(GameData::load(vfs));
    }
    return *g;
}

struct Rig {
    game::HeroCharacter hero;
    game::SharedChest chest;
    hud::SharedChestWindow window;
    hud::Hud hud;
    FontCache fonts;
    Ui ui{fonts};
    UiScale us;
    int chest_writes = 0, hero_saves = 0;
    game::ChestIo io;
    hud::ChestFrame last;

    Rig(const GameData& g, int w, int h) : hero(g, 1), us(make_ui_scale(w, h)) {
        io.write_chest = [this](game::SharedChest&) { return ++chest_writes > 0; };
        io.save_hero = [this]() { return ++hero_saves > 0; };
    }
    // Ein Bild: Fenster vor der Oberfläche, wie GameShell es fährt.
    hud::HudInput step(hud::HudInput in) {
        ui.begin(nullptr, us, UiInput());
        last = window.before_hud(ui, in, hud, hud::ChestSession{hero, chest, io});
        hud.frame(ui, in, hero, 720);
        return in;
    }
    hud::HudInput click(const std::string& name) {
        hud::HudInput in;
        if (!hud::SharedChestWindow::target(name, us, in.mouse_x, in.mouse_y))
            hud::Hud::target(name, us, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y);
        in.left_pressed = true;
        return step(in);
    }
};

}  // namespace

SACRED_TEST_DATA(shared_chest_window_flow) {
    const GameData& g = window_game_data(game_dir);
    for (const auto& res : {std::pair<int, int>{1024, 768}, std::pair<int, int>{1920, 1080}}) {
        const std::string at = " bei " + std::to_string(res.first) + "x" + std::to_string(res.second);
        Rig r(g, res.first, res.second);
        game::HeroInventory& inv = r.hero.inventory();
        const uint32_t potion = inv.at_cell(0, 0);
        r.window.open();
        r.step(hud::HudInput{});
        check(r.window.is_open() && r.hud.inventory_open() && potion != 0, "Fenster und Inventar offen" + at);

        // Klick auf einen Gegenstand im Rucksack: in die Truhe, der Klick gehört dem Fenster.
        const hud::HudInput used = r.click("cell:0:0");
        check(inv.at_cell(0, 0) == 0 && r.chest.items().size() == 1 && r.chest.items()[0].item.type != 0 &&
                  r.chest_writes == 1 && r.hero_saves == 1 && r.last.click_used && !used.left_pressed,
              "Rucksack anklicken legt ein, Truhe und Spielstand je einmal geschrieben" + at);
        // Klick auf einen Gegenstand der Truhe: zurück in den Rucksack (erste freie Stelle, neue Kennung).
        r.click("chest:0:0");
        check(r.chest.items().empty() && inv.at_cell(0, 0) != 0 && inv.at_cell(0, 0) != potion && r.chest_writes == 2 &&
                  r.hero_saves == 2 && r.last.over_ui,
              "Truhe anklicken nimmt heraus, wieder je einmal geschrieben" + at);

        // Leere Zelle der Truhe und Zelle ohne Gegenstand im Rucksack: nichts geschieht, nichts wird geschrieben.
        r.click("chest:9:3");
        r.click("cell:15:5");
        check(r.chest_writes == 2 && r.hero_saves == 2 && r.chest.items().empty(), "leere Zellen tun nichts" + at);

        // Gegenstand am Zeiger: ein Klick in die Truhe legt ihn ein; ein Klick im Rucksack gehört dem Rucksack.
        const uint32_t held = inv.at_cell(0, 0);
        inv.pick_up(held);
        r.click("chest:4:2");
        check(inv.held() == 0 && r.chest.items().size() == 1 && r.chest_writes == 3,
              "Gegenstand am Zeiger eingelegt" + at);
        inv.pick_up(inv.at_cell(0, 1));
        r.click("cell:6:6");
        check(inv.held() == 0 && inv.at_cell(6, 6) != 0 && r.chest.items().size() == 1,
              "Klick im Rucksack mit gehaltenem Gegenstand legt dort ab" + at);

        // Das Inventar schließt (I): das Fenster geht mit zu.
        hud::HudInput key;
        key.key_inventory = true;
        r.step(key);
        r.step(hud::HudInput{});
        check(!r.hud.inventory_open() && !r.window.is_open(), "Inventar zu: Fenster zu" + at);
    }
}
