// Fenster des Questbuchs (engine/hud/quest_book, docs/module-hud.md "Questbuch"): Öffnen, Wählen und Schließen ohne
// Fenster, dann gezeichnet mit dem Software-Rasterer. Mit SACRED_HUD_DUMP=<ordner> werden die Bilder als PNG
// geschrieben. Spieltexte erscheinen nur auf der Konsole.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "game/hero_character.h"
#include "game/savegame.h"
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

namespace {

// A type of book with a text in one of the later chapters, so that the tab has to find it; 0: none.
uint32_t later_book(const GameData& gd) {
    for (uint32_t t = 1; t < gd.items.size(); ++t)
        if (gd.items[t].book_text() && gd.items[t].raw[0x62] > 0 && gd.items[t].raw[0x62] < 5 &&
            game::make_inventory_item(gd, t).category == rules::cat::Book)
            return t;
    return 0;
}

struct BookRig {
    BookRig(const game::GameSession& session, const interact::Interaction& interaction, game::HeroCharacter& who)
        : s(session), in(interaction), hero(who), ui(fonts), us(make_ui_scale(1024, 768)) {
        ui.begin(nullptr, us, UiInput());
    }
    hud::HudFrame run(hud::HudInput input) {
        book.before_hud(ui, input, h, in, hero);
        return h.frame(ui, input, hero, 720);
    }
    void click(const std::string& target) {
        hud::HudInput input;
        check(book.target(target, us, input.mouse_x, input.mouse_y), "target " + target);
        input.left_pressed = true;
        run(input);
    }
    // Puts a book of the type into the backpack and right clicks it.
    void read(uint32_t type, const std::string& what) {
        const uint32_t id = hero.inventory().add_item(game::make_inventory_item(s.data(), type));
        hud::HudInput input;
        if (const rules::GridItem* g = hero.inventory().backpack().find(id))
            hud::Hud::target("cell:" + std::to_string(g->x) + ":" + std::to_string(g->y), us, hero.hero_class(),
                             hero.level(), input.mouse_x, input.mouse_y);
        input.right_pressed = true;
        const hud::HudFrame f = run(input);
        check(!hero.inventory().item(id), "the book is used up: " + what);
        check(std::count(f.sounds.begin(), f.sounds.end(), hud::kSoundUseItem) == 1, "sound of using it: " + what);
    }

    const game::GameSession& s;
    const interact::Interaction& in;
    game::HeroCharacter& hero;
    FontCache fonts;
    Ui ui;
    hud::Hud h;
    hud::QuestBookWindow book;
    UiScale us;
};

void dump_books(BookRig& rig, const Vfs& vfs, const std::string& path) {
    const TextureArchive tex(vfs.require("PAK/texture.pak"));
    SoftRenderer r(1024, 768);
    hud::HudImages images;
    images.load(tex, r);
    rig.h.set_images(&images);
    rig.book.set_images(&images);
    r.begin_frame(0xff1c2a18u);
    rig.ui.begin(&r, rig.us, UiInput());
    rig.h.draw(rig.ui, rig.hero, 720);
    rig.book.draw(rig.ui, rig.hero);
    Image img;
    r.end_frame(&img);
    write_file(path, encode_png(img));
    images.release(r);
}

}  // namespace

// A right click on a book in the backpack: it joins the read books and is used up (0x54AA80, 0x5CBFC0); the list is
// saved and the third tab of the quest book shows it again (0x6B04B0).
SACRED_TEST_DATA(quest_book_read_books) {
    const Vfs vfs(game_dir, "");
    FontLibrary lib;
    lib.add(path_join(game_dir, "font/ANTQS__.TTF"));
    lib.add(path_join(game_dir, "font/CAROLING.TTF"));
    game::SessionConfig cfg;
    cfg.hero.hero_class = 1;
    game::GameSession s(vfs, cfg);
    const interact::Interaction in(s);
    s.load_all();
    const uint32_t type = later_book(s.data());
    check(type != 0, "the game has a book with a text");
    BookRig rig(s, in, s.character());
    game::HeroInventory& inv = rig.hero.inventory();

    hud::HudInput bag;
    bag.key_inventory = true;
    rig.run(bag);
    rig.read(type, "new");
    rig.read(type, "read before");
    check(inv.read_books() == std::vector<uint32_t>{type}, "the book is on the list once");

    const std::vector<uint8_t> saved = game::save_session(s);
    inv.set_read_books({});
    std::string error;
    check(game::load_session_state(s, {saved.data(), saved.size()}, &error), "load: " + error);
    check(rig.hero.inventory().read_books() == std::vector<uint32_t>{type}, "the list is in the save");

    hud::HudInput open;
    open.key_book = true;
    rig.run(open);
    rig.click("book:tab:2");
    const hud::QuestBookWindow& book = rig.book;
    check(book.tab() == 2 && book.chapter() == s.data().items[type].raw[0x62], "the tab opens at the book's chapter");
    check(book.rows().size() == 1 && book.rows()[0].id == int32_t(type), "the book is listed");
    check(!book.title().empty() && !book.text().empty(), "its title and text are shown");
    if (const char* dump = std::getenv("SACRED_HUD_DUMP"))
        dump_books(rig, vfs, std::string(dump) + "/questbuch-buecher.png");
}
