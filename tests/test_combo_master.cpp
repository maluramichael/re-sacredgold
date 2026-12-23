// The combos page of the inventory (engine/hud/combos_page.cpp) and the combat master's window
// (engine/hud/master_window.cpp, engine/game/combo_master.cpp): talk to the master at 3258,2851, click through both
// windows in several resolutions, with and without the gold. SACRED_MASTER_SHOTS=<folder> writes pictures of both.
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/image_file.h"
#include "game/arts.h"
#include "game/combo_master.h"
#include "game/hero_character.h"
#include "game/session.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "gfx/viewport.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_text.h"
#include "hud/item_pictures.h"
#include "hud/master_window.h"
#include "hud/merchant_window.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "model/render.h"
#include "rules/arts.h"
#include "rules/runes.h"
#include "ui/font.h"
#include "ui/frontend_assets.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string num(long long v) {
    return std::to_string(v);
}

constexpr int kMasterX = 3258, kMasterY = 2851;
constexpr uint16_t kFirstArt = 1070, kSecondArt = 1071;  // two weapon arts of the Seraphim

struct Play {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Play(const std::string& game_dir) : vfs(game_dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = 1;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        close_windows();
        s->character().learn_art(2, kFirstArt, 1);
        s->character().learn_art(2, kSecondArt, 2);
    }
    void close_windows() const {
        for (int i = 0; i < 16 && in->window_open(); ++i) in->choose(0);
    }
    void run(int frames) const {
        for (int i = 0; i < frames; ++i) {
            if (!in->paused()) s->update(1.0 / 60.0);
            in->update(1.0 / 60.0);
        }
    }
    uint32_t visit_master() const {
        s->game().place_hero(game::CellPos{kMasterX, kMasterY + 2, 0});
        run(120);
        close_windows();
        const game::Hero& h = s->game().hero();
        for (const game::Creature& c : s->population().creatures())
            if (in->is_master(c) && std::hypot(c.x - h.x, c.y - h.y) < 500) return c.id;
        return 0;
    }
};

// The application's order: the master's window before the HUD.
struct Front {
    Play& p;
    UiScale us;
    FontCache fonts;
    Ui ui{fonts};
    hud::Hud h;
    hud::MasterWindow window;
    hud::MasterFrame last;
    Front(Play& play, int w, int ht) : p(play), us(make_ui_scale(w, ht)) {}
    void step(hud::HudInput in) {
        ui.begin(nullptr, us, UiInput());
        last = window.before_hud(ui, in, {h, *p.in, p.s->character()});
        h.frame(ui, in, p.s->character(), 720);
    }
    void press(const std::string& name) { press_with(name, &hud::HudInput::left_pressed); }
    void press_right(const std::string& name) { press_with(name, &hud::HudInput::right_pressed); }
    void press_with(const std::string& name, bool hud::HudInput::* button) {
        hud::HudInput in;
        const game::HeroCharacter& hero = p.s->character();
        if (!hud::MasterWindow::target(name, us, in.mouse_x, in.mouse_y))
            check(hud::Hud::target(name, us, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y),
                  "target " + name);
        in.*button = true;
        step(in);
    }
};

uint32_t rune_type(const GameData& gd, int hero_class) {
    const std::vector<uint32_t> list = game::exchange_runes(gd, hero_class);
    return list.empty() ? 0 : list.front();
}

constexpr int kResolutions[][2] = {{1024, 768}, {1920, 1080}, {3840, 2160}, {1280, 1024}};

}  // namespace

SACRED_TEST_DATA(hud_combos_page) {
    Play p(game_dir);
    game::HeroCharacter& hero = p.s->character();
    check(game::set_combo(hero, 1, {{{kFirstArt, 1}, {kSecondArt, 2}}}), "combo 2 set");
    for (const auto& res : kResolutions) {
        const std::string at = " at " + num(res[0]) + "x" + num(res[1]);
        Front sc(p, res[0], res[1]);
        hud::HudInput open;
        open.key_inventory = true;
        sc.step(open);
        sc.press("tab:2");
        check(sc.h.page() == 2, "combos page" + at);
        sc.press("combo:1");
        check(sc.h.held_combo() == 1, "a left press takes the combo" + at);
        sc.press("combo:1");
        check(sc.h.held_combo() == -1, "the next press lets it go" + at);
        sc.press("combo:0");
        check(sc.h.held_combo() == 0, "an empty combo can be taken too" + at);
        sc.press("art:0");
        check(hero.art_bar().ids[0] == kComboId && sc.h.held_combo() == -1, "dropped on the bar's first slot" + at);
        hero.art_bar().min_slots = 2;  // a level 1 hero has one slot
        hero.art_bar().selected = 1;
        sc.press_right("combo:1");
        check(hero.art_bar().ids[1] == kComboId + 1, "the right button puts it into the selected slot" + at);
    }
    const std::vector<hud::TipLine> lines = hud::combo_lines(hero.data(), hero.combos()[1], true);
    check(lines.size() == 3, "two steps and the time (" + num(int(lines.size())) + " lines)");
}

namespace {

// COMBO: symbol in, two arts into the steps, too little gold, then the gold.
void set_steps(Front& sc, const std::string& at) {
    sc.press("tab:2");
    sc.press("combo:0");
    sc.press("master:symbol");
    const game::ComboBench& b = sc.p.in->master().combo;
    check(b.combo == 0 && sc.h.held_combo() == -1 && sc.h.page() == 1, "the symbol in, the arts shown" + at);
    sc.press("spot:" + num(kFirstArt));
    check(sc.h.held_art() == kFirstArt, "art on the pointer" + at);
    sc.press("master:step:0");
    check(b.steps[0].art == kFirstArt && b.steps[0].level == 1 && !sc.h.held_art(), "into the first step" + at);
    sc.press("spot:" + num(kSecondArt));
    sc.press("master:step:1");
    sc.press("master:step:0");  // the step's art back onto the pointer
    check(sc.h.held_art() == kFirstArt && !b.steps[0].art, "a left press takes the step's art" + at);
    sc.press("master:step:2");
    check(b.steps[2].art == kFirstArt && !sc.h.held_art(), "and puts it into the third" + at);
    sc.press_right("master:step:2");
    check(!b.steps[2].art, "the right button empties a step" + at);
    sc.press("spot:" + num(kFirstArt));
    sc.press("master:step:0");
}

void make_combo(Front& sc, const std::string& at) {
    game::HeroCharacter& hero = sc.p.s->character();
    game::HeroInventory& inv = hero.inventory();
    const game::ComboBench& b = sc.p.in->master().combo;
    const uint32_t price = 2u * 100u * uint32_t(b.steps[0].level + b.steps[1].level);
    check(b.steps[1].art == kSecondArt && game::combo_price(b) == price,
          "price: two arts times 100 x level of both (" + num(game::combo_price(b)) + ")" + at);
    sc.press("master:button");
    check(hero.combos()[0].arts[0] == 0 && !game::combo_can_press(hero, b), "too little gold: nothing" + at);
    inv.set_gold(price);
    check(game::combo_can_press(hero, b), "gold equal to the price lights the button" + at);
    sc.press("master:button");
    check(hero.combos()[0].arts[0] == 0 && inv.gold() == price, "but makes nothing" + at);
    inv.set_gold(price + 1);
    sc.press("master:button");
    check(hero.combos()[0].arts[0] == kFirstArt && hero.combos()[0].arts[1] == kSecondArt && inv.gold() == 1,
          "made, the price taken" + at);
    check(b.combo == -1 && sc.h.page() == 2 && sc.last.sounds == std::vector<uint32_t>({7100, 7000}),
          "frame empty, combos page, sounds" + at);

    // The made combo back in: unchanged steps cost nothing; out again gives the symbol back.
    sc.press("combo:0");
    sc.press("master:symbol");
    check(b.steps[1].art == kSecondArt && game::combo_price(b) == 0, "loaded, price 0" + at);
    sc.press("master:symbol");
    check(sc.h.held_combo() == 0 && b.combo == -1, "the symbol back onto the pointer" + at);
    sc.press("tab:2");
    sc.h.set_held_combo(-1);
}

bool hold_rune(Play& p) {
    const GameData& gd = p.s->data();
    game::HeroCharacter& hero = p.s->character();
    return hero.inventory().hold_item(game::make_inventory_item(gd, rune_type(gd, hero.hero_class()))) != 0;
}

// The arrows step through the list and back; leaves the second rune chosen.
uint32_t choose_second(Front& sc, const std::string& at) {
    const GameData& gd = sc.p.s->data();
    const int cls = sc.p.s->character().hero_class();
    const game::RuneExchange& x = sc.p.in->master().exchange;
    const uint32_t first = game::exchange_choice(gd, cls, x);
    sc.press("master:right");
    const uint32_t chosen = game::exchange_choice(gd, cls, x);
    sc.press("master:left");
    check(chosen != first && game::exchange_choice(gd, cls, x) == first, "arrows" + at);
    sc.press("master:right");
    return chosen;
}

void exchange_runes_of(Front& sc, int n, const std::string& at) {
    const uint32_t lotto = n == 2 ? 100u : (n == 3 ? 500u : 2000u);
    const GameData& gd = sc.p.s->data();
    const int cls = sc.p.s->character().hero_class();
    game::HeroInventory& inv = sc.p.s->character().inventory();
    const game::RuneExchange& x = sc.p.in->master().exchange;
    for (int i = 0; i < n; ++i) {
        check(hold_rune(sc.p), "rune on the pointer" + at);
        sc.press("master:slot:" + num(i));
    }
    check(x.count() == n && !inv.held() && game::exchange_price(gd, x) == lotto,
          num(n) + " runes cost " + num(lotto) + at);
    inv.set_gold(lotto - 1);
    sc.press("master:button");
    check(!x.made && x.count() == n, "too little gold: no rune" + at);
    inv.set_gold(lotto);
    const uint32_t chosen = n == 4 ? choose_second(sc, at) : 0;
    sc.press("master:button");
    check(x.made && x.count() == 0 && inv.gold() == 0, "rune made of " + num(n) + at);
    if (!x.made) return;
    check(x.made->category == rules::cat::Rune, "it is a rune" + at);
    if (n >= 3) check(rules::art_kind_for(gd.items[x.made->type].rune(), cls) != 0, "of the hero's class" + at);
    if (chosen) check(x.made->type == chosen, "the chosen one" + at);
    sc.press_right("master:result");
    check(!x.made, "the right button puts it into the backpack" + at);
}

void exchange(Front& sc, const std::string& at) {
    sc.press("master:tab:1");
    check(sc.window.page() == 1 && sc.h.page() == 0, "exchange with the backpack" + at);
    const game::HeroInventory& inv = sc.p.s->character().inventory();
    const game::RuneExchange& x = sc.p.in->master().exchange;
    const size_t items = inv.items().size();
    for (int n = 2; n <= 4; ++n) exchange_runes_of(sc, n, at);
    check(inv.items().size() == items + 3, "three runes in the backpack" + at);
    // A rune left in a slot goes back into the backpack as the window hides.
    check(hold_rune(sc.p), "rune" + at);
    sc.press("master:slot:2");
    check(x.count() == 1 && game::exchange_price(sc.p.s->data(), x) == 0, "one rune costs nothing" + at);
    hud::HudInput esc;
    esc.key_escape = true;
    sc.step(esc);
    sc.step(hud::HudInput{});
    check(!sc.window.is_open() && !sc.p.in->mastering() && inv.items().size() == items + 4,
          "Esc closes, the rune is back" + at);
}

// The click on him walks there and opens the window.
void talk_by_click(Play& p, uint32_t id) {
    for (const game::Creature& c : p.s->population().creatures())
        if (c.id == id) check(p.in->can_click(c), "the pointer picks him");
    check(p.in->click_creature(id), "click on the master");
    for (int i = 0; i < 900 && !p.in->mastering(); ++i) {
        p.close_windows();
        p.run(1);
    }
    check(p.in->mastering() && !p.in->trading() && !p.in->smithing(), "his window");
    p.in->end_master();
}

// Draws the frames of a run of the master and writes them as BMP.
struct ShotCamera {
    Front& sc;
    SoftRenderer& soft;
    std::string dir;
    void shot(const std::string& name, const std::string& hover) {
        game::HeroCharacter& hero = sc.p.s->character();
        hud::HudInput in;
        if (!hover.empty() && !hud::MasterWindow::target(hover, sc.us, in.mouse_x, in.mouse_y))
            hud::Hud::target(hover, sc.us, 1, hero.level(), in.mouse_x, in.mouse_y);
        for (int i = 0; i < 4; ++i) {
            soft.begin_frame(0xff000000u);
            sc.ui.begin(&soft, sc.us, UiInput());
            hud::HudInput copy = in;
            sc.window.before_hud(sc.ui, copy, {sc.h, *sc.p.in, hero});
            sc.window.draw(sc.ui, *sc.p.in, hero);
            sc.h.frame(sc.ui, copy, hero, 720);
            sc.window.draw_overlay(sc.ui, sc.h, *sc.p.in, hero);
            sc.h.draw_cursor(sc.ui, &hero, in.mouse_x, in.mouse_y);
            Image img;
            soft.end_frame(&img);
            if (i == 3) save_bmp(dir + "/" + name + ".bmp", img);
        }
    }
};

void walk_through(ShotCamera& cam) {
    Front& sc = cam.sc;
    game::HeroCharacter& hero = sc.p.s->character();
    hero.inventory().set_gold(0);
    cam.shot("01-combos-page", "");
    cam.shot("02-symbol-tooltip", "master:symbol");
    sc.press("tab:2");
    sc.press("combo:0");
    sc.press("master:symbol");
    sc.press("spot:" + num(kSecondArt));
    sc.press("master:step:0");
    sc.press("spot:" + num(kSecondArt));
    sc.press("master:step:1");
    cam.shot("03-two-steps-no-gold", "");
    hero.inventory().set_gold(5000);
    sc.press("master:button");
    sc.press_right("combo:0");
    cam.shot("04-made", "combo:0");
    cam.shot("05-bar-tooltip", "art:0");
    sc.press("master:tab:1");
    for (int i = 0; i < 4; ++i) {
        hold_rune(sc.p);
        sc.press("master:slot:" + num(i));
    }
    cam.shot("06-exchange-four", "master:slot:1");
}

}  // namespace

SACRED_TEST_DATA(hud_combat_master) {
    Play p(game_dir);
    const uint32_t id = p.visit_master();
    check(id != 0, "the combat master stands at 3258,2851");
    if (!id) return;
    talk_by_click(p, id);
    for (const auto& res : kResolutions) {
        const std::string at = " at " + num(res[0]) + "x" + num(res[1]);
        Front sc(p, res[0], res[1]);
        check(game::set_combo(p.s->character(), 0, {}), "combo 1 empty again");
        p.s->character().inventory().set_gold(0);
        check(p.in->talk_now(id), "talk" + at);
        sc.step(hud::HudInput{});
        check(sc.window.is_open() && sc.h.inventory_open() && sc.h.page() == 2 && sc.window.page() == 0,
              "window, inventory and combos page" + at);
        set_steps(sc, at);
        make_combo(sc, at);
        exchange(sc, at);
    }
}

SACRED_TEST_DATA(hud_combat_master_picture) {
    const char* dir = std::getenv("SACRED_MASTER_SHOTS");
    if (!dir) return;
    Play p(game_dir);
    const uint32_t id = p.visit_master();
    if (!id || !p.in->talk_now(id)) {
        check(false, "the master");
        return;
    }
    const ModelPak models(p.vfs.require("PAK/models.pak"));
    const TextureArchive tex(p.vfs.require("PAK/texture.pak"));
    const TextureArchive extra(p.vfs.require("PAK/texture03.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    lookup.add_archive(&extra);
    SoftRenderer soft(1024, 768);
    FrontendAssets assets(p.vfs, soft, tex);
    hud::HudImages images;
    images.load(tex, soft);
    check(images.missing() == 0, "all pictures there (" + num(images.missing()) + " missing)");
    hud::ItemPictures pictures(models, lookup, p.s->data());
    Front sc(p, 1024, 768);
    sc.ui.set_images(&assets.images());
    sc.h.set_images(&images);
    sc.h.set_pictures(&pictures);
    sc.window.set_images(&images);
    sc.window.set_pictures(&pictures);
    ShotCamera cam{sc, soft, dir};
    walk_through(cam);
}
