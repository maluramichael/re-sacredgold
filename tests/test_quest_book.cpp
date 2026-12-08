// Fenster des Questbuchs (engine/hud/quest_book, docs/module-hud.md "Questbuch"): Öffnen, Wählen und Schließen ohne
// Fenster, dann gezeichnet mit dem Software-Rasterer. Mit SACRED_HUD_DUMP=<ordner> werden die Bilder als PNG
// geschrieben. Spieltexte erscheinen nur auf der Konsole.
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/item_pictures.h"
#include "hud/quest_book.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "model/render.h"
#include "script/interpreter.h"
#include "ui/font.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

SACRED_TEST_DATA(quest_book_window) {
    Vfs vfs(game_dir, "");
    FontLibrary lib;
    lib.add(path_join(game_dir, "font/ANTQS__.TTF"));
    lib.add(path_join(game_dir, "font/CAROLING.TTF"));
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    game::GameSession s(vfs, cfg);
    interact::Interaction in(s);
    s.load_all();
    auto step = [&] {
        for (int i = 0; i < 12; ++i) {
            if (!in.paused()) s.update(1.0 / 60.0);
            in.update(1.0 / 60.0);
            s.run_pending_sectors();
        }
        for (int i = 0; i < 8 && in.window_open(); ++i) in.choose(0);
    };
    step();
    // Der Brief an Treville (Karte 3689) und zwei Nebenquests neben denen des Starts.
    s.interpreter().run_function("QIS_OnEnter22");
    step();
    for (int quest : {2301, 2413}) {
        s.interpreter().set_up_quest(quest);
        s.interpreter().trigger_quest(quest);
        step();
    }
    for (const interact::QuestRecord* q : in.journal().accepted())
        std::printf("     Quest %d, Kapitel %d, %s, %zu Zeilen: %s\n", q->id, q->chapter,
                    q->state == interact::QuestState::Open ? "offen" : "beendet", q->line_keys.size(),
                    in.display_text(q->title_key).c_str());

    game::HeroCharacter& hero = s.character();
    FontCache fonts;
    Ui ui(fonts);
    hud::Hud h;
    hud::QuestBookWindow book;
    for (const auto& res : {std::make_pair(1024, 768), std::make_pair(1920, 1080)}) {
        const UiScale us = make_ui_scale(res.first, res.second);
        ui.begin(nullptr, us, UiInput());
        book.reset();
        auto run = [&](hud::HudInput input) {
            const hud::QuestBookFrame f = book.before_hud(ui, input, h, in, hero);
            const hud::HudFrame hf = h.frame(ui, input, hero, 720);
            return std::make_pair(f, hf);
        };
        auto click = [&](const std::string& target) {
            hud::HudInput input;
            const bool found =
                book.target(target, us, input.mouse_x, input.mouse_y) ||
                hud::Hud::target(target, us, hero.hero_class(), hero.level(), input.mouse_x, input.mouse_y);
            check(found, "Ziel " + target);
            input.left_pressed = true;
            return run(input);
        };
        hud::HudInput l, i, esc;
        l.key_book = true;
        i.key_inventory = true;
        esc.key_escape = true;

        run(i);
        const auto opened = run(l);
        check(book.is_open() && !h.inventory_open() && opened.first.sounds.size() == 2,
              "L öffnet das Buch und schließt das Inventar");
        check(!book.rows().empty() && !book.title().empty() && !book.text().empty(), "Einträge, Titel und Zeilen");
        int entries = 0;
        for (const hud::QuestBookRow& r : book.rows()) entries += r.id != 0;
        check(entries >= 2, "mindestens zwei Quests auf der Seite: " + std::to_string(entries));
        const std::vector<std::string> first = book.title();
        const auto clicked = click("book:row:1");
        check(clicked.first.click_used && clicked.first.over_ui && book.title() != first,
              "Klick wählt den zweiten Eintrag");
        click("book:tab:1");
        check(book.tab() == 1 && book.rows().size() == 1 && book.rows()[0].id == 6100 && !book.title().empty(),
              "Reiter des Helden zeigt den Brief");
        click("book:tab:0");
        const auto escaped = run(esc);
        check(!book.is_open() && escaped.first.escape_used && !escaped.second.escape_used, "Esc schließt das Buch");
        click("book");
        check(book.is_open(), "Knopf der Leiste öffnet");
        click("book:close");
        check(!book.is_open(), "Schließen im Buch");
        click("book");
        click("inventory");
        check(!book.is_open() && h.inventory_open(), "Knopf Inventar schließt das Buch");
        run(i);
    }

    // Bilder in der Auflösung des Originals.
    TextureArchive tex(vfs.require("PAK/texture.pak"));
    ModelPak models(vfs.require("PAK/models.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    hud::ItemPictures pictures(models, lookup, s.data());
    SoftRenderer r(1024, 768);
    hud::HudImages images;
    images.load(tex, r);
    check(images.missing() == 0, "alle Texturen des Buchs");
    h.set_images(&images);
    h.set_pictures(&pictures);
    book.set_images(&images);
    book.set_pictures(&pictures);
    book.reset();
    const UiScale us = make_ui_scale(1024, 768);
    const char* dump = std::getenv("SACRED_HUD_DUMP");
    auto shot = [&](const char* name, hud::HudInput input) {
        ui.begin(nullptr, us, UiInput());
        book.before_hud(ui, input, h, in, hero);
        r.begin_frame(0xff1c2a18u);
        ui.begin(&r, us, UiInput());
        h.draw(ui, hero, 720);
        book.draw(ui, hero);
        Image img;
        r.end_frame(&img);
        check(img.at(512, 400) != 0xff1c2a18u, std::string("Buch gezeichnet: ") + name);
        if (dump) write_file(std::string(dump) + "/" + name + ".png", encode_png(img));
    };
    hud::HudInput l;
    l.key_book = true;
    shot("questbuch-quests", l);
    hud::HudInput pick;
    book.target("book:row:1", us, pick.mouse_x, pick.mouse_y);
    pick.left_pressed = true;
    shot("questbuch-quests-zweiter-eintrag", pick);
    hud::HudInput tab;
    book.target("book:tab:1", us, tab.mouse_x, tab.mouse_y);
    tab.left_pressed = true;
    shot("questbuch-gegenstaende", tab);
    images.release(r);
}
