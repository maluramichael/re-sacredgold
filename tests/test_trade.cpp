// Händler (docs/module-rules.md "Händler", docs/module-hud.md "Händlerfenster"): Seiten und Qualitätsschlüssel,
// Händler aus den Skripten, Füllung des Sortiments, Kaufen und Verkaufen, Fensterablauf ohne Fenster in mehreren
// Auflösungen und der Spielstand. Mit SACRED_TRADE_SHOTS=<Ordner> zeichnet trade_window_picture zusätzlich das
// Fenster in den Speicher und legt es dort ab.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/texture.h"
#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image_file.h"
#include "flow/autopilot_items.h"
#include "game/session.h"
#include "game/trade.h"
#include "gamedata/gamedata.h"
#include "gfx/soft_renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "hud/item_pictures.h"
#include "hud/trade_screen.h"
#include "interact/interact_save.h"
#include "interact/interaction.h"
#include "model/mdl.h"
#include "model/render.h"
#include "rules/item_rules.h"
#include "script/netscript.h"
#include "script/script_tree.h"
#include "ui/frontend_assets.h"
#include "ui/ui.h"

using namespace sacred;
using sacred::test::check;

namespace {

struct Play {
    Vfs vfs;
    std::unique_ptr<game::GameSession> s;
    std::unique_ptr<interact::Interaction> in;
    explicit Play(const std::string& game_dir, uint32_t cls = 1) : vfs(game_dir, "") {
        game::SessionConfig cfg;
        cfg.hero.hero_class = cls;
        s = std::make_unique<game::GameSession>(vfs, cfg);
        in = std::make_unique<interact::Interaction>(*s);
        s->load_all();
        close_windows();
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
    // Erster Händler ohne Gespräch in der Welt, 0 ohne.
    uint32_t trader() const {
        for (const game::Creature& c : s->population().creatures())
            if (in->is_trader(c)) return c.id;
        return 0;
    }
    game::Creature* creature(uint32_t id) {
        for (game::Creature& c : s->population().creatures())
            if (c.id == id) return &c;
        return nullptr;
    }
    // Der Händler am Weg zum Startgebiet (Sektor 50,40), mit geladenem Sektor.
    uint32_t visit_trader() {
        s->game().place_hero(game::CellPos{50 * 64 + 32, 40 * 64 + 32, 0});
        run(60);
        uint32_t best = 0;
        double best_d = 0;
        const game::Hero& h = s->game().hero();
        for (const game::Creature& c : s->population().creatures()) {
            const double d = std::hypot(c.x - h.x, c.y - h.y);
            if (in->is_trader(c) && (!best || d < best_d)) {
                best = c.id;
                best_d = d;
            }
        }
        if (const game::Creature* c = creature(best)) {
            s->game().place_hero(game::CellPos{c->cell_x() + 2, c->cell_y() + 2, c->floor});
            run(120);
        }
        close_windows();
        return best;
    }
};

std::string num(long long v) {
    return std::to_string(v);
}

size_t stock_size(const rules::ShopStock& s) {
    return s.page(0).items.size() + s.page(1).items.size() + s.page(2).items.size();
}

std::vector<uint32_t> stock_types(const rules::ShopStock& s) {
    std::vector<uint32_t> out;
    for (int p = 0; p < rules::kShopPages; ++p)
        for (const rules::ShopItem& i : s.page(p).items) out.push_back(i.type);
    return out;
}

// Erste Ware einer Seite mit ihrer Zelle.
bool first_ware(const rules::ShopPage& p, rules::GridItem& out) {
    if (p.items.empty()) return false;
    const rules::GridItem* g = p.grid.find(p.items.front().id);
    if (!g) return false;
    out = *g;
    return true;
}

}  // namespace

SACRED_TEST(trade_pages_and_keys) {
    check(rules::shop_page_of(rules::cat::Weapon) == 0 && rules::shop_page_of(rules::cat::Shield) == 1 &&
              rules::shop_page_of(rules::cat::Cannon) == 1 && rules::shop_page_of(rules::cat::Potion) == 2 &&
              rules::shop_page_of(rules::cat::Rune) == 2 && rules::shop_page_of(15) == 2 &&
              rules::shop_page_of(rules::cat::Creature) == -1 && rules::shop_page_of(0) == -1,
          "verkaufte Gegenstände gehen auf die Seite ihrer Kategorie");
    check(rules::shop_quality_keys(0, 1) == std::make_pair(0, 2), "ohne Handel Qualitätsschlüssel 0 bis 2");
    check(rules::shop_quality_keys(1, 1) == std::make_pair(1, 7), "Handel 1 auf Stufe 1: Schlüssel 1 bis 7");
    const auto high = rules::shop_quality_keys(100, 1);
    check(high.first == 11 && high.second == 12, "viel Handel: kleinster Schlüssel bleibt unter dem größten");
    rules::Random r(1);
    int heal = 0, small_rows = 0;
    for (int i = 0; i < 4000; ++i) {
        const uint32_t t = rules::roll_potion(r, rules::Difficulty::Bronze, 2);
        heal += t == 5171 ? 1 : 0;
        small_rows += t == 5169 ? 1 : 0;
    }
    check(heal > 2250 && heal < 2560 && small_rows == 0,
          "Händlertränke: rund 601 von 1000 Heiltränke (" + num(heal) + " von 4000), keine der ersten zwei Zeilen");
}

// Alle CreateNPC der Skriptbäume mit Marke 24: die Händler und ihre Typen.
SACRED_TEST_DATA(trade_script_marks) {
    std::map<int32_t, int> types;
    int records = 0;
    for (const std::string& rel : script::script_directories()) {
        std::string d = rel;
        std::replace(d.begin(), d.end(), '/', '\\');
        for (const char* name : {"FunkCode.bin", "StartCode.bin", "QuestCode.bin"}) {
            const std::vector<uint8_t> data = read_file(path_join(path_join(game_dir, d), name));
            script::for_each_record({data.data(), data.size()}, [&](const script::Record& r) {
                if (r.op != 1 || !r.find(0x24)) return;
                ++records;
                if (const script::Operand* t = r.find(0x02)) ++types[int32_t(t->v[0])];
            });
        }
    }
    std::string list;
    for (const auto& kv : types) list += " " + num(kv.first) + "x" + num(kv.second);
    std::printf("     CreateNPC mit Marke 24: %d, Typen:%s\n", records, list.c_str());
    check(records > 0 && types.count(692) == 1, "Händlermarke in den Skripten, auch der Typ 692");
}

SACRED_TEST_DATA(trade_merchants_and_stock) {
    Play p(game_dir);
    const uint32_t id = p.visit_trader();
    check(id != 0, "ein Händler aus den Skripten steht in der Welt");
    if (!id) return;
    const game::Creature* c = p.creature(id);
    std::printf("     Händler Typ %d, Zelle %d,%d\n", c->type, c->cell_x(), c->cell_y());
    check(c->services == game::kServiceTrader && p.in->talk_of(*c).empty(), "Marke 24 ohne Dialog");
    check(p.in->talk_now(id) && p.in->trading() && !p.in->window_open(), "Ansprechen öffnet den Handel");

    const rules::ShopStock& stock = p.in->trade().stock;
    std::printf("     Stufe %d, Waren %zu/%zu/%zu\n", stock.merchant_level(), stock.page(0).items.size(),
                stock.page(1).items.size(), stock.page(2).items.size());
    check(stock.page(0).items.size() >= 5 && stock.page(1).items.size() >= 3 && stock.page(2).items.size() >= 4,
          "alle drei Seiten haben Ware");
    bool fit = true;
    int potions = 0, healing = 0;
    for (int page = 0; page < rules::kShopPages; ++page) {
        for (const rules::ShopItem& i : stock.page(page).items) {
            fit = fit && rules::shop_page_of(i.category) == page && stock.page(page).grid.find(i.id) != nullptr;
            if (i.category == rules::cat::Potion) ++potions;
            if (rules::healing_potion_size(i.type) >= 0) ++healing;
        }
    }
    check(fit, "jede Ware liegt im Raster ihrer Seite");
    check(potions >= 4 && healing >= 1,
          "mindestens vier Tränke, Heiltränke dabei (" + num(potions) + ", " + num(healing) + ")");

    // Derselbe Händler findet seine Ware wieder (höchstens ausgedünnt und nachgefüllt), ein anderer bekommt neue.
    const std::vector<uint32_t> first = stock_types(stock);
    p.in->end_trade();
    p.in->talk_now(id);
    std::vector<uint32_t> again = stock_types(stock);
    size_t kept = 0;
    std::multiset<uint32_t> have(again.begin(), again.end());
    for (uint32_t t : first) {
        auto it = have.find(t);
        if (it == have.end()) continue;
        have.erase(it);
        ++kept;
    }
    check(kept * 10 >= first.size() * 5,
          "derselbe Händler: Ware bleibt (" + num(kept) + " von " + num(first.size()) + ")");

    // Ein Weg zum Händler: erst laufen, dann öffnet sich der Handel.
    p.in->end_trade();
    bool ordered = false, arrived = false;
    // Nicht von jeder Seite führt ein Weg bis an seinen Stand: die erste nehmen, von der es geht.
    static const int off[][2] = {{-6, 0}, {0, 6}, {6, 0}, {0, -6}, {6, 6}, {-6, -6}, {-4, 4}, {4, -4}};
    for (const auto& o : off) {
        p.in->end_trade();
        const game::Creature* m = p.creature(id);
        p.s->game().place_hero(game::CellPos{m->cell_x() + o[0], m->cell_y() + o[1], m->floor});
        p.run(2);
        p.close_windows();  // Popups der Gegend
        m = p.creature(id);
        const game::Hero& from = p.s->game().hero();
        if (std::hypot(from.x - m->x, from.y - m->y) <= 200 || !p.in->click_creature(id)) continue;
        ordered = ordered || !p.in->trading();
        for (int i = 0; i < 900 && !p.in->trading(); ++i) {
            p.close_windows();
            p.run(1);
        }
        arrived = p.in->trading();
        if (ordered && arrived) break;
    }
    check(ordered, "Klick auf den fernen Händler nimmt den Befehl an");
    check(arrived, "der Held läuft hin und der Handel öffnet sich");
    const game::Hero& h = p.s->game().hero();
    check(p.in->click_cell(game::CellPos{h.cell_x() + 2, h.cell_y(), h.floor}) && !p.in->trading(),
          "ein Klick in die Welt beendet den Handel");
}

SACRED_TEST_DATA(trade_buy_and_sell) {
    Play p(game_dir);
    const uint32_t id = p.visit_trader();
    if (!id || !p.in->talk_now(id)) {
        check(false, "Händler angesprochen");
        return;
    }
    game::HeroCharacter& hero = p.s->character();
    game::HeroInventory& inv = hero.inventory();
    rules::ShopStock& stock = p.in->trade().stock;
    rules::GridItem g;
    check(first_ware(stock.page(2), g), "Ware auf der dritten Seite");
    const uint32_t ware = g.object_id;
    const uint32_t type = stock.page(2).find(ware)->type;
    const game::InventoryItem as_item = game::shop_inventory_item(hero.data(), *stock.page(2).find(ware));
    const uint32_t price = game::trade_buy_price(hero, as_item);
    const uint32_t base = rules::item_worth(rules::Balance(hero.data().balance), as_item.values, as_item.category);
    check(price == rules::buy_price(base, 0) && price > base, "Kaufpreis nach rules::buy_price (" + num(price) + ")");

    inv.set_gold(price - 1);
    const size_t before = inv.items().size(), shelf = stock.page(2).items.size();
    check(game::buy(hero, stock, 2, ware) == game::TradeResult::NoGold && inv.gold() == price - 1 &&
              stock.page(2).items.size() == shelf,
          "zu wenig Gold: nichts ändert sich");
    inv.set_gold(price + 100);
    check(game::buy(hero, stock, 2, ware) == game::TradeResult::Ok && inv.gold() == 100 &&
              inv.items().size() == before + 1 && stock.page(2).items.size() == shelf - 1,
          "Kauf: Gold weg, Gegenstand im Rucksack, Ware fort");
    uint32_t bought = 0;
    for (const auto& kv : inv.items())
        if (kv.second.type == type && inv.place_of(kv.first) == game::ItemPlace::Backpack) bought = kv.first;
    check(bought != 0, "gekaufter Gegenstand liegt im Rucksack");

    const uint32_t back = game::trade_sell_price(hero, *inv.item(bought));
    check(back > 0 && back < price, "Verkaufspreis unter dem Kaufpreis (" + num(back) + ")");
    check(game::sell(hero, stock, p.in->loot_tables(), bought) == game::TradeResult::Ok && inv.gold() == 100 + back &&
              !inv.item(bought) && stock.page(2).items.size() == shelf,
          "Verkauf: Gold dazu, der Gegenstand liegt wieder beim Händler");

    // Voller Rucksack: mit kleinen Tränken auffüllen.
    inv.set_gold(1000000);
    while (inv.add_item(game::make_inventory_item(hero.data(), 5169))) {
    }
    check(first_ware(stock.page(2), g) && game::buy(hero, stock, 2, g.object_id) == game::TradeResult::NoRoom &&
              inv.gold() == 1000000,
          "voller Rucksack: kein Kauf, kein Gold weg");
}

// What the autopilot buys and sells (SAC-3874): the cheapest healing potion he can pay, loot but not what he wears,
// other potions only at the end, and a shelf full of them is cleared only with gold to spare.
SACRED_TEST_DATA(trade_autopilot_choices) {
    Play p(game_dir);
    const uint32_t id = p.visit_trader();
    if (!id || !p.in->talk_now(id)) {
        check(false, "Händler angesprochen");
        return;
    }
    constexpr uint32_t kHealing = 5169;
    game::HeroCharacter& hero = p.s->character();
    game::HeroInventory& inv = hero.inventory();
    rules::ShopStock& stock = p.in->trade().stock;

    const uint32_t potion = inv.add_item(game::make_inventory_item(hero.data(), kHealing));
    check(potion && game::sell(hero, stock, p.in->loot_tables(), potion) == game::TradeResult::Ok,
          "ein Heiltrank liegt beim Händler");
    inv.set_gold(0);
    flow::ShopSpot spot = flow::potion_for_sale(hero, stock);
    check(!spot.at && spot.too_dear, "ohne Gold: ein Heiltrank liegt da, ist aber zu teuer");
    inv.set_gold(1000000);
    spot = flow::potion_for_sale(hero, stock);
    check(spot.at != nullptr, "mit Gold: ein Heiltrank zu kaufen");
    if (!spot.at) return;
    const uint32_t ware = spot.at->object_id;
    for (int page = 0; page < rules::kShopPages; ++page)
        for (const rules::ShopItem& item : stock.page(page).items)
            if (rules::healing_potion_size(item.type) >= 0)
                check(game::trade_buy_price(hero, game::shop_inventory_item(hero.data(), item)) >= spot.price,
                      "kein Heiltrank ist billiger");
    const int had = flow::healing_potions(inv);
    check(game::buy(hero, stock, spot.page, ware) == game::TradeResult::Ok && inv.gold() == 1000000 - spot.price &&
              flow::healing_potions(inv) == had + 1,
          "gekauft und im Rucksack gezählt");

    int sold = 0;
    while (const uint32_t loot = flow::goods_to_sell(hero, flow::Sell::GoodsAndPotions)) {
        const game::InventoryItem* it = inv.item(loot);
        check(it && !flow::heals(it->category, it->type) && !flow::is_upgrade(hero, *it), "verkauft nur Entbehrliches");
        if (game::sell(hero, stock, p.in->loot_tables(), loot) != game::TradeResult::Ok || ++sold > 200) break;
    }
    check(!flow::goods_to_sell(hero, flow::Sell::GoodsAndPotions) && flow::goods_value(hero) == 0 &&
              flow::healing_potions(inv) == had + 1,
          "alles verkauft, die Heiltränke bleiben");

    inv.set_gold(100);
    check(!flow::potion_in_the_way(hero, stock).at, "mit wenig Gold räumt er kein Regal");
}

// Eight potions on a shelf keep fresh ones away: of the potions that do not heal he sells back only what leaves room
// for new ones, the rest he throws away (SAC-6294).
SACRED_TEST_DATA(trade_autopilot_other_potions) {
    const Vfs vfs(game_dir, "");
    game::GameSession s(vfs, game::SessionConfig());
    s.load_all();
    game::HeroCharacter& hero = s.character();
    game::HeroInventory& inv = hero.inventory();
    const rules::LootTables tables(hero.data());
    rules::ShopStock stock;
    constexpr uint32_t kUndead = 5168, kHealing = 5171;
    check(inv.add_item(game::make_inventory_item(hero.data(), kHealing)) != 0, "a healing potion");
    for (int i = 0; i < 10; ++i) inv.add_item(game::make_inventory_item(hero.data(), kUndead));
    int sold = 0;
    while (flow::room_for_other_potion(stock)) {
        const uint32_t id = flow::other_potion_carried(inv);
        if (!id || game::sell(hero, stock, tables, id) != game::TradeResult::Ok) break;
        ++sold;
    }
    check(sold == 7, "seven go back to the shelf, not " + std::to_string(sold));
    const uint32_t left = flow::other_potion_carried(inv);
    check(left && inv.item(left)->type == kUndead, "the others stay to be thrown away, not the healing potion");
}

// Der Fensterablauf, wie die Anwendung ihn fährt: TradeScreen vor Hud, ohne Renderer.
SACRED_TEST_DATA(trade_window_flow) {
    Play p(game_dir);
    const uint32_t id = p.visit_trader();
    check(id != 0, "Händler");
    if (!id) return;
    game::HeroCharacter& hero = p.s->character();
    FontCache fonts;
    Ui ui(fonts);
    static const int res[][2] = {{800, 600}, {1024, 768}, {1920, 1080}, {2560, 1080}, {3840, 2160}};
    for (const auto& r : res) {
        const UiScale us = make_ui_scale(r[0], r[1]);
        const std::string at_res = " bei " + num(r[0]) + "x" + num(r[1]);
        hud::Hud h;
        hud::TradeScreen trade;
        p.in->end_trade();
        p.in->talk_now(id);
        hud::MerchantFrame last;
        auto step = [&](hud::HudInput in) {
            ui.begin(nullptr, us, UiInput());
            last = trade.before_hud(ui, in, h, *p.in, hero);
            return h.frame(ui, in, hero, 720);
        };
        auto at = [&](const std::string& name) {
            hud::HudInput in;
            if (!hud::MerchantWindow::target(name, us, in.mouse_x, in.mouse_y))
                hud::Hud::target(name, us, hero.hero_class(), hero.level(), in.mouse_x, in.mouse_y);
            return in;
        };
        auto click = [&](const std::string& name, bool right = false, bool shift = false) {
            hud::HudInput in = at(name);
            (right ? in.right_pressed : in.left_pressed) = true;
            in.shift = shift;
            return step(in);
        };
        step(hud::HudInput{});
        check(trade.window().is_open() && h.inventory_open() && last.sounds == std::vector<uint32_t>{7109},
              "Inventar und Händlerfenster offen, Ton des Händlers" + at_res);
        click("shoptab:2");
        check(trade.window().page() == 2 && last.over_ui && last.click_used, "dritter Reiter" + at_res);

        rules::ShopStock& stock = p.in->trade().stock;
        rules::GridItem g;
        if (!first_ware(stock.page(2), g)) {
            check(false, "Ware" + at_res);
            continue;
        }
        const std::string cell = "shop:" + num(g.x) + ":" + num(g.y);
        hero.inventory().set_gold(0);
        click(cell);
        check(trade.window().ask() == hud::ShopAsk::NoGold, "ohne Gold: Hinweis" + at_res);
        click("ok");
        check(trade.window().ask() == hud::ShopAsk::None, "Weiter schließt den Hinweis" + at_res);

        hero.inventory().set_gold(1000000);
        const size_t shelf = stock.page(2).items.size();
        click(cell);
        check(trade.window().ask() == hud::ShopAsk::Buy && trade.window().ask_price() > 0, "Rückfrage" + at_res);
        click("inventory");
        check(h.inventory_open() && trade.window().ask() == hud::ShopAsk::Buy,
              "solange gefragt wird, nimmt die Oberfläche nichts an" + at_res);
        click("no");
        check(trade.window().ask() == hud::ShopAsk::None && stock.page(2).items.size() == shelf &&
                  hero.inventory().gold() == 1000000,
              "Nein kauft nichts" + at_res);
        click(cell);
        const uint32_t price = trade.window().ask_price();
        click("yes");
        check(stock.page(2).items.size() == shelf - 1 && hero.inventory().gold() == 1000000 - price &&
                  last.sounds == std::vector<uint32_t>{7100},
              "Ja kauft, die Kasse klingt" + at_res);

        // Rechtsklick kauft sofort.
        if (first_ware(stock.page(2), g)) {
            const size_t n = stock.page(2).items.size();
            click("shop:" + num(g.x) + ":" + num(g.y), true);
            check(stock.page(2).items.size() == n - 1 && trade.window().ask() == hud::ShopAsk::None,
                  "Rechtsklick kauft sofort" + at_res);
        }

        // Gegenstand am Zeiger auf die Seite: Rückfrage zum Verkauf.
        uint32_t mine = 0;
        int mx = 0, my = 0;
        for (const rules::GridItem& it : hero.inventory().backpack().items()) {
            mine = it.object_id;
            mx = it.x;
            my = it.y;
        }
        const std::string bag = "cell:" + num(mx) + ":" + num(my);
        click(bag);
        check(hero.inventory().held() == mine, "Gegenstand am Zeiger" + at_res);
        const uint32_t gold = hero.inventory().gold();
        click("shop:8:4");
        check(trade.window().ask() == hud::ShopAsk::Sell && trade.window().offering(), "Verkaufsfrage" + at_res);
        click("no");
        check(hero.inventory().held() == mine && hero.inventory().gold() == gold, "Nein: er bleibt am Zeiger" + at_res);
        click("shop:8:4");
        const uint32_t sale = trade.window().ask_price();
        click("yes");
        check(!hero.inventory().item(mine) && hero.inventory().gold() == gold + sale, "verkauft" + at_res);

        // Umschalt und Klick im Rucksack verkauft sofort.
        if (!hero.inventory().backpack().items().empty()) {
            const rules::GridItem it = hero.inventory().backpack().items().front();
            const uint32_t before = hero.inventory().gold();
            click("cell:" + num(it.x) + ":" + num(it.y), false, true);
            check(!hero.inventory().item(it.object_id) && hero.inventory().gold() > before && !hero.inventory().held(),
                  "Umschalt-Klick verkauft sofort" + at_res);
        }

        // Das Fenster liegt frei neben Rucksack, Ausrüstung und Statistik.
        const RectF w = us.place(hud::kShopWindow, Anchor::TopLeft);
        const RectF bagw = us.place(hud::kBackpackWindow, Anchor::BottomLeft);
        const RectF stats = us.place(hud::kStatsWindow, Anchor::TopRight);
        check(w.x >= 0 && w.y >= 0 && w.y + w.h <= bagw.y && w.x + w.w <= stats.x,
              "keine Überdeckung mit Rucksack und Statistik" + at_res);

        // Esc schließt Inventar und damit den Handel.
        hud::HudInput esc;
        esc.key_escape = true;
        const hud::HudFrame fe = step(esc);
        step(hud::HudInput{});
        check(fe.escape_used && !h.inventory_open() && !p.in->trading() && !trade.window().is_open(),
              "Esc schließt Inventar und Handel" + at_res);
    }
}

SACRED_TEST_DATA(trade_save_keeps_stock) {
    Play p(game_dir);
    const uint32_t id = p.visit_trader();
    if (!id || !p.in->talk_now(id)) {
        check(false, "Händler angesprochen");
        return;
    }
    rules::ShopStock& stock = p.in->trade().stock;
    rules::GridItem g;
    if (first_ware(stock.page(0), g)) stock.remove(0, g.object_id);
    const std::vector<uint32_t> types = stock_types(stock);
    const uint32_t state = p.in->trade().random.state();
    const std::vector<uint8_t> data = interact::save_game(*p.s, *p.in);

    Play q(game_dir);
    std::string err;
    check(interact::load_game(*q.s, *q.in, ByteView(data.data(), data.size()), &err), "geladen " + err);
    const rules::ShopStock& loaded = q.in->trade().stock;
    check(stock_types(loaded) == types && loaded.merchant() == stock.merchant() &&
              loaded.merchant_level() == stock.merchant_level() && q.in->trade().random.state() == state,
          "Sortiment, Händler und Würfel wie gespeichert (" + num(stock_size(loaded)) + " Waren)");
    const game::Creature* c = q.creature(id);
    check(c && c->services == game::kServiceTrader && !q.in->trading(), "der Händler ist nach dem Laden einer");

    // Stand ohne den Abschnitt: lädt, mit leerem Sortiment.
    const std::vector<uint8_t> old = game::save_session(*p.s, {interact::save_interaction(*p.in)});
    check(interact::load_game(*q.s, *q.in, ByteView(old.data(), old.size()), &err) &&
              stock_size(q.in->trade().stock) == 0,
          "Stand ohne Abschnitt TRAD lädt " + err);
}

// Bild des Fensters, in den Speicher gezeichnet (nur mit SACRED_TRADE_SHOTS).
SACRED_TEST_DATA(trade_window_picture) {
    const char* dir = std::getenv("SACRED_TRADE_SHOTS");
    if (!dir) return;
    Play p(game_dir);
    const uint32_t id = p.visit_trader();
    if (!id || !p.in->talk_now(id)) {
        check(false, "Händler angesprochen");
        return;
    }
    game::HeroCharacter& hero = p.s->character();
    hero.inventory().set_gold(900);
    ModelPak models(p.vfs.require("PAK/models.pak"));
    TextureArchive tex(p.vfs.require("PAK/texture.pak"));
    TextureArchive extra(p.vfs.require("PAK/texture03.pak"));
    TextureLookup lookup;
    lookup.add_archive(&tex);
    lookup.add_archive(&extra);
    static const int res[][2] = {{1024, 768}, {1920, 1080}};
    for (const auto& r : res) {
        SoftRenderer soft(r[0], r[1]);
        FrontendAssets assets(p.vfs, soft, tex);
        FontCache fonts;
        Ui ui(fonts);
        ui.set_images(&assets.images());
        hud::HudImages images;
        images.load(tex, soft);
        hud::ItemPictures pictures(models, lookup, p.s->data());
        const UiScale us = make_ui_scale(r[0], r[1]);
        for (int page = 0; page < rules::kShopPages; ++page) {
            hud::Hud h;
            h.set_images(&images);
            h.set_pictures(&pictures);
            hud::TradeScreen trade;
            trade.window().set_images(&images);
            trade.window().set_pictures(&pictures);
            p.in->end_trade();
            p.in->talk_now(id);
            auto step = [&](hud::HudInput in) {
                ui.begin(nullptr, us, UiInput());
                trade.before_hud(ui, in, h, *p.in, hero);
                h.frame(ui, in, hero, 720);
            };
            step(hud::HudInput{});
            hud::HudInput tab;
            hud::MerchantWindow::target("shoptab:" + num(page), us, tab.mouse_x, tab.mouse_y);
            tab.left_pressed = true;
            step(tab);
            // Maus über der ersten Ware: Tooltip mit Kaufpreis.
            hud::HudInput hover;
            rules::GridItem g;
            if (first_ware(p.in->trade().stock.page(page), g))
                hud::MerchantWindow::target("shop:" + num(g.x) + ":" + num(g.y), us, hover.mouse_x, hover.mouse_y);
            if (page == 1) {  // die zweite Seite mit der Rückfrage
                hero.inventory().set_gold(1000000);
                hover.left_pressed = true;
            }
            step(hover);
            Image got;
            for (int frame = 0; frame < 8; ++frame) {  // Gegenstandsbilder entstehen je Bild nur wenige
                soft.begin_frame(0xff202830u);
                ui.begin(&soft, us, UiInput());
                soft.set_filter(TextureFilter::Linear);
                trade.window().draw(ui, hero, p.in->trade().stock);
                h.draw(ui, hero, 720);
                trade.window().draw_overlay(ui, hero, p.in->trade().stock);
                soft.end_frame(&got);
            }
            const std::string name =
                std::string(dir) + "/haendler_" + num(r[0]) + "x" + num(r[1]) + "_seite" + num(page + 1) + ".png";
            write_file(name, encode_png(got));
            hero.inventory().set_gold(900);
        }
    }
    check(true, "Bilder geschrieben");
}
