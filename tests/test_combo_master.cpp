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
constexpr uint16_t kAttack = 1070, kDoubleStrike = 1071;  // two weapon arts of the Seraphim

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
        s->character().learn_art(2, kAttack, 1);
        s->character().learn_art(2, kDoubleStrike, 2);
    }
    void close_windows() {
        for (int i = 0; i < 16 && in->window_open(); ++i) in->choose(0);
    }
    void run(int frames) {
        for (int i = 0; i < frames; ++i) {
            if (!in->paused()) s->update(1.0 / 60.0);
            in->update(1.0 / 60.0);
        }
    }
    uint32_t visit_master() {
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
        last = window.before_hud(ui, in, h, *p.in, p.s->character());
        h.frame(ui, in, p.s->character(), 720);
    }
    void press(const std::string& name, bool right = false) {
        hud::HudInput in;
        const game::HeroCharacter& hero = p.s->character();
        if (!hud::MasterWindow::target(name, us, in.mouse_x, in.mouse_y))
            check(hud::Hud::target(name, us, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y),
                  "target " + name);
        (right ? in.right_pressed : in.left_pressed) = true;
        step(in);
    }
};

uint32_t rune_type(const GameData& gd, int hero_class) {
    const std::vector<uint32_t> list = game::exchange_runes(gd, hero_class);
    return list.empty() ? 0 : list.front();
}

const int kResolutions[][2] = {{1024, 768}, {1920, 1080}, {3840, 2160}, {1280, 1024}};

}  // namespace

SACRED_TEST_DATA(hud_combos_page) {
    Play p(game_dir);
    game::HeroCharacter& hero = p.s->character();
    check(game::set_combo(hero, 1, {{{kAttack, 1}, {kDoubleStrike, 2}}}), "combo 2 set");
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
        sc.press("combo:1", true);
        check(hero.art_bar().ids[1] == kComboId + 1, "the right button puts it into the selected slot" + at);
    }
    const std::vector<hud::TipLine> lines = hud::combo_lines(hero.data(), hero.combos()[1], true);
    check(lines.size() == 3, "two steps and the time (" + num(int(lines.size())) + " lines)");
}

SACRED_TEST_DATA(hud_combat_master) {
    Play p(game_dir);
    const uint32_t id = p.visit_master();
    check(id != 0, "the combat master stands at 3258,2851");
    if (!id) return;
    for (const game::Creature& c : p.s->population().creatures())
        if (c.id == id) check(p.in->can_click(c), "the pointer picks him");
    check(p.in->click_creature(id), "click on the master");
    for (int i = 0; i < 900 && !p.in->mastering(); ++i) {
        p.close_windows();
        p.run(1);
    }
    check(p.in->mastering() && !p.in->trading() && !p.in->smithing(), "his window");
    p.in->end_master();
    game::HeroCharacter& hero = p.s->character();
    game::HeroInventory& inv = hero.inventory();
    const GameData& gd = hero.data();
    const uint32_t lotto[3] = {100, 500, 2000};

    for (const auto& res : kResolutions) {
        const std::string at = " at " + num(res[0]) + "x" + num(res[1]);
        Front sc(p, res[0], res[1]);
        check(game::set_combo(hero, 0, {}), "combo 1 empty again");
        inv.set_gold(0);
        check(p.in->talk_now(id), "talk" + at);
        sc.step(hud::HudInput{});
        check(sc.window.is_open() && sc.h.inventory_open() && sc.h.page() == 2 && sc.window.page() == 0,
              "window, inventory and combos page" + at);

        // COMBO: symbol in, two arts into the steps, too little gold, then the gold.
        sc.press("tab:2");
        sc.press("combo:0");
        sc.press("master:symbol");
        game::ComboBench& b = p.in->master().combo;
        check(b.combo == 0 && sc.h.held_combo() == -1 && sc.h.page() == 1, "the symbol in, the arts shown" + at);
        sc.press("spot:" + num(kAttack));
        check(sc.h.held_art() == kAttack, "art on the pointer" + at);
        sc.press("master:step:0");
        check(b.steps[0].art == kAttack && b.steps[0].level == 1 && !sc.h.held_art(), "into the first step" + at);
        sc.press("spot:" + num(kDoubleStrike));
        sc.press("master:step:1");
        sc.press("master:step:0");  // the step's art back onto the pointer
        check(sc.h.held_art() == kAttack && !b.steps[0].art, "a left press takes the step's art" + at);
        sc.press("master:step:2");
        check(b.steps[2].art == kAttack && !sc.h.held_art(), "and puts it into the third" + at);
        sc.press("master:step:2", true);
        check(!b.steps[2].art, "the right button empties a step" + at);
        sc.press("spot:" + num(kAttack));
        sc.press("master:step:0");
        const uint32_t price = 2u * 100u * uint32_t(b.steps[0].level + b.steps[1].level);
        check(b.steps[1].art == kDoubleStrike && game::combo_price(b) == price,
              "price: two arts times 100 x level of both (" + num(game::combo_price(b)) + ")" + at);
        sc.press("master:button");
        check(hero.combos()[0].arts[0] == 0 && !game::combo_can_press(hero, b), "too little gold: nothing" + at);
        inv.set_gold(price);
        check(game::combo_can_press(hero, b), "gold equal to the price lights the button" + at);
        sc.press("master:button");
        check(hero.combos()[0].arts[0] == 0 && inv.gold() == price, "but makes nothing" + at);
        inv.set_gold(price + 1);
        sc.press("master:button");
        check(hero.combos()[0].arts[0] == kAttack && hero.combos()[0].arts[1] == kDoubleStrike && inv.gold() == 1 &&
                  b.combo == -1 && sc.h.page() == 2 && sc.last.sounds == std::vector<uint32_t>({7100, 7000}),
              "made, the price taken" + at);

        // The made combo back in: unchanged steps cost nothing; out again gives the symbol back.
        sc.press("combo:0");
        sc.press("master:symbol");
        check(b.steps[1].art == kDoubleStrike && game::combo_price(b) == 0, "loaded, price 0" + at);
        sc.press("master:symbol");
        check(sc.h.held_combo() == 0 && b.combo == -1, "the symbol back onto the pointer" + at);
        sc.press("tab:2");
        sc.h.set_held_combo(-1);

        // EXCHANGE
        sc.press("master:tab:1");
        check(sc.window.page() == 1 && sc.h.page() == 0, "exchange with the backpack" + at);
        game::RuneExchange& x = p.in->master().exchange;
        const uint32_t type = rune_type(gd, hero.hero_class());
        const size_t items = inv.items().size();
        auto hold_rune = [&] { return inv.hold_item(game::make_inventory_item(gd, type)) != 0; };
        for (int n = 2; n <= 4; ++n) {
            for (int i = 0; i < n; ++i) {
                check(hold_rune(), "rune on the pointer" + at);
                sc.press("master:slot:" + num(i));
            }
            check(x.count() == n && !inv.held() && game::exchange_price(gd, x) == lotto[n - 2],
                  num(n) + " runes cost " + num(lotto[n - 2]) + at);
            inv.set_gold(lotto[n - 2] - 1);
            sc.press("master:button");
            check(!x.made && x.count() == n, "too little gold: no rune" + at);
            inv.set_gold(lotto[n - 2]);
            uint32_t chosen = 0;
            if (n == 4) {
                const uint32_t first = game::exchange_choice(gd, hero.hero_class(), x);
                sc.press("master:right");
                chosen = game::exchange_choice(gd, hero.hero_class(), x);
                sc.press("master:left");
                check(chosen != first && game::exchange_choice(gd, hero.hero_class(), x) == first, "arrows" + at);
                sc.press("master:right");
            }
            sc.press("master:button");
            check(x.made && x.count() == 0 && inv.gold() == 0, "rune made of " + num(n) + at);
            if (!x.made) return;
            check(x.made->category == rules::cat::Rune, "it is a rune" + at);
            if (n >= 3)
                check(rules::art_kind_for(gd.items[x.made->type].rune(), hero.hero_class()) != 0,
                      "of the hero's class" + at);
            if (n == 4) check(x.made->type == chosen, "the chosen one" + at);
            sc.press("master:result", true);
            check(!x.made, "the right button puts it into the backpack" + at);
        }
        check(inv.items().size() == items + 3, "three runes in the backpack" + at);
        // A rune left in a slot goes back into the backpack as the window hides.
        check(hold_rune(), "rune" + at);
        sc.press("master:slot:2");
        check(x.count() == 1 && game::exchange_price(gd, x) == 0, "one rune costs nothing" + at);
        hud::HudInput esc;
        esc.key_escape = true;
        sc.step(esc);
        sc.step(hud::HudInput{});
        check(!sc.window.is_open() && !p.in->mastering() && inv.items().size() == items + 4,
              "Esc closes, the rune is back" + at);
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
    game::HeroCharacter& hero = p.s->character();
    ModelPak models(p.vfs.require("PAK/models.pak"));
    TextureArchive tex(p.vfs.require("PAK/texture.pak"));
    TextureArchive extra(p.vfs.require("PAK/texture03.pak"));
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
    auto shot = [&](const std::string& name, const std::string& hover) {
        hud::HudInput in;
        if (!hover.empty() && !hud::MasterWindow::target(hover, sc.us, in.mouse_x, in.mouse_y))
            hud::Hud::target(hover, sc.us, 1, hero.level(), in.mouse_x, in.mouse_y);
        for (int i = 0; i < 4; ++i) {
            soft.begin_frame(0xff000000u);
            sc.ui.begin(&soft, sc.us, UiInput());
            hud::HudInput copy = in;
            sc.window.before_hud(sc.ui, copy, sc.h, *p.in, hero);
            sc.window.draw(sc.ui, *p.in, hero);
            sc.h.frame(sc.ui, copy, hero, 720);
            sc.window.draw_overlay(sc.ui, sc.h, *p.in, hero);
            sc.h.draw_cursor(sc.ui, &hero, in.mouse_x, in.mouse_y);
            Image img;
            soft.end_frame(&img);
            if (i == 3) save_bmp(std::string(dir) + "/" + name + ".bmp", img);
        }
    };
    hero.inventory().set_gold(0);
    shot("01-combos-page", "");
    shot("02-symbol-tooltip", "master:symbol");
    sc.press("tab:2");
    sc.press("combo:0");
    sc.press("master:symbol");
    sc.press("spot:" + num(kDoubleStrike));
    sc.press("master:step:0");
    sc.press("spot:" + num(kDoubleStrike));
    sc.press("master:step:1");
    shot("03-two-steps-no-gold", "");
    hero.inventory().set_gold(5000);
    sc.press("master:button");
    sc.press("combo:0", true);
    shot("04-made", "combo:0");
    shot("05-bar-tooltip", "art:0");
    sc.press("master:tab:1");
    const uint32_t type = rune_type(p.s->data(), 1);
    for (int i = 0; i < 4; ++i) {
        hero.inventory().hold_item(game::make_inventory_item(p.s->data(), type));
        sc.press("master:slot:" + num(i));
    }
    shot("06-exchange-four", "master:slot:1");
}
