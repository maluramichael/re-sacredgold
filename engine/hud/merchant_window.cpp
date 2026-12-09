#include "hud/merchant_window.h"

#include <algorithm>
#include <cmath>

#include "game/trade.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred::hud {
namespace {

const Anchor kShopA = Anchor::TopLeft;
const RectF kPanel{512, 16, 128, 324};
const RectF kGrid{0, kShopGridY, kCell* rules::kShopWidth, kCell* rules::kShopHeight};
constexpr float kAskTop = 114, kAskHeight = 92, kAskCentre = 320, kAskMinWidth = 147;
// Zellen wie im Rucksack (blau, rot für Unbenutzbares), gelb für zu teuer.
constexpr uint32_t kTintItem = 0x403d59abu, kTintBad = 0x40ff0000u, kTintDear = 0x40ffff00u;
constexpr uint32_t kYellowish = 0xffffff80u, kHover = 0xffffff00u, kTitle = 0xff0050ffu;

TextStyle font1(uint32_t color = 0xffffffffu) {
    TextStyle s = style_font1();
    s.color = color;
    return s;
}

bool over(const UiScale& us, const RectF& r, float x, float y) {
    return x >= 0 && y >= 0 && panel_contains(us, Panel::Merchant, r, x, y);
}

}  // namespace

RectF shop_cell(int x, int y) {
    return RectF{kCell * float(x), kShopGridY + kCell * float(y), kCell, kCell};
}
RectF shop_tab(int i) {
    return RectF{170.0f * float(i), 16, 170, 36};
}
RectF shop_yes() {
    return RectF{kAskCentre - 60, kAskTop + 60, 48, 24};
}
RectF shop_no() {
    return RectF{kAskCentre + 12, kAskTop + 60, 48, 24};
}
RectF shop_ok() {
    return RectF{kAskCentre - 40, kAskTop + 60, 80, 24};
}

void MerchantWindow::open(int merchant_type) {
    open_ = true;
    announce_ = true;
    merchant_type_ = merchant_type;
    page_ = 0;
    ask_ = ShopAsk::None;
    item_ = price_ = hover_ = 0;
}

void MerchantWindow::close() {
    open_ = false;
    announce_ = false;
    ask_ = ShopAsk::None;
    hover_ = 0;
}

void MerchantWindow::answer(bool yes, game::HeroCharacter& hero, rules::ShopStock& stock,
                            const rules::LootTables& tables, MerchantFrame& out) {
    const ShopAsk ask = ask_;
    ask_ = ShopAsk::None;
    if (!yes) return;  // beim Verkauf bleibt der Gegenstand am Zeiger
    game::TradeResult r = game::TradeResult::NotFound;
    if (ask == ShopAsk::Buy)
        r = game::buy(hero, stock, page_, item_);
    else if (ask == ShopAsk::Sell)
        r = game::sell(hero, stock, tables, item_);
    else
        return;
    out.message = std::string(ask == ShopAsk::Buy ? "kaufen: " : "verkaufen: ") + game::trade_result_name(r);
    if (r == game::TradeResult::Ok) out.sounds.push_back(kSoundGold);
}

MerchantFrame MerchantWindow::frame(Ui& ui, const HudInput& in, game::HeroCharacter& hero, rules::ShopStock& stock,
                                    const rules::LootTables& tables) {
    MerchantFrame out;
    if (!open_) return out;
    if (announce_) {
        announce_ = false;
        out.sounds.push_back(kSoundShopOpen);
    }
    hero.refresh();
    mouse_x_ = in.mouse_x;
    mouse_y_ = in.mouse_y;
    hover_ = 0;
    const UiScale& us = ui.scale();
    const bool press = in.left_pressed || in.right_pressed;
    game::HeroInventory& inv = hero.inventory();

    if (ask_ != ShopAsk::None) {
        out.modal = out.over_ui = true;
        out.click_used = press;
        const bool question = ask_ == ShopAsk::Buy || ask_ == ShopAsk::Sell;
        if (in.key_escape) {
            out.escape_used = true;
            answer(false, hero, stock, tables, out);
        } else if (in.left_pressed) {
            if (question && over(us, shop_yes(), in.mouse_x, in.mouse_y))
                answer(true, hero, stock, tables, out);
            else if (over(us, question ? shop_no() : shop_ok(), in.mouse_x, in.mouse_y))
                answer(false, hero, stock, tables, out);
        }
        hero.refresh();
        return out;
    }

    if (over(us, kShopWindow, in.mouse_x, in.mouse_y)) {
        out.over_ui = true;
        out.click_used = press;
        for (int t = 0; t < rules::kShopPages; ++t)
            if (in.left_pressed && over(us, shop_tab(t), in.mouse_x, in.mouse_y)) page_ = t;
        if (over(us, kGrid, in.mouse_x, in.mouse_y)) {
            float vx = 0, vy = 0;
            to_panel(us, Panel::Merchant, in.mouse_x, in.mouse_y, vx, vy);
            if (const game::InventoryItem* held = inv.held_item()) {
                if (in.left_pressed) {
                    ask_ = ShopAsk::Sell;
                    item_ = held->id;
                    price_ = game::trade_sell_price(hero, *held);
                }
            } else if (const rules::ShopItem* s = stock.page(page_).at(int(std::floor(vx / kCell)),
                                                                       int(std::floor((vy - kShopGridY) / kCell)))) {
                hover_ = s->id;
                if (press) {
                    const uint32_t id = s->id;
                    const uint32_t price = game::trade_buy_price(hero, game::shop_inventory_item(hero.data(), *s));
                    const game::TradeResult can = game::can_buy(hero, stock, page_, id);
                    item_ = id;
                    price_ = price;
                    if (can == game::TradeResult::NoRoom)
                        ask_ = ShopAsk::NoRoom;
                    else if (can == game::TradeResult::NoGold)
                        ask_ = ShopAsk::NoGold;
                    else if (can == game::TradeResult::Ok && in.left_pressed)
                        ask_ = ShopAsk::Buy;
                    else if (can == game::TradeResult::Ok) {  // Rechtsklick kauft sofort
                        ask_ = ShopAsk::Buy;
                        answer(true, hero, stock, tables, out);
                        hover_ = 0;
                    }
                }
            }
        }
    } else if (in.shift && in.left_pressed && !inv.held()) {
        // Umschalt und Linksklick auf einen Gegenstand im Rucksack verkauft ihn sofort (vermutet).
        float vx = 0, vy = 0;
        to_panel(us, Panel::Backpack, in.mouse_x, in.mouse_y, vx, vy);
        int cx = 0, cy = 0;
        if (grid_cell_at(vx, vy, cx, cy) && inv.at_cell(cx, cy)) {
            item_ = inv.at_cell(cx, cy);
            ask_ = ShopAsk::Sell;
            answer(true, hero, stock, tables, out);
            out.click_used = out.over_ui = true;
        }
    }
    hero.refresh();
    return out;
}

// ---- Zeichnen -------------------------------------------------------------------------------------------------

void MerchantWindow::draw_frame(Ui& ui) {
    const HudImages& img = *images_;
    fill_rect(ui, kPanel, kShopA, 0x9f000000u);
    // Stücke wie 0x6DC010 (Reihenfolge und Bilder); die Ankerpunkte der Bilder sind hier angenähert.
    float y = 22;
    for (int i = 0; i < 10; ++i, y += 32) draw_piece(ui, img, 34, RectF{508, y, 0, 0}, kShopA);
    y = 20;
    for (int i = 0; i < 9; ++i, y += 32) draw_piece(ui, img, 34, RectF{636, y, 0, 0}, kShopA);
    draw_piece(ui, img, 57, RectF{607, 308, 0, 0}, kShopA);
    draw_piece(ui, img, 54, RectF{511, 11, 0, 0}, kShopA);
    draw_piece(ui, img, 21, RectF{543, 17, 32, 0}, kShopA);
    draw_piece(ui, img, 21, RectF{575, 17, 32, 0}, kShopA);
    draw_piece(ui, img, 55, RectF{607, 10, 0, 0}, kShopA);
    static const int foot[10] = {18, 15, 17, 19, 16, 15, 18, 16, 19, 17};  // das Original würfelt 15 bis 19
    for (int i = 0; i < 10; ++i) draw_piece(ui, img, foot[i], RectF{64.0f * float(i), 335, 64, 0}, kShopA);
    for (int i = 0; i < 16; ++i) draw_piece(ui, img, 21, RectF{32.0f * float(i), 47, 32, 0}, kShopA);
}

void MerchantWindow::draw(Ui& ui, game::HeroCharacter& hero, const rules::ShopStock& stock) {
    if (!open_ || !ui.renderer() || !images_) return;
    const HudImages& img = *images_;
    const GameData& gd = hero.data();
    const rules::RequirementInput who = hero.requirements();
    const uint32_t gold = hero.inventory().gold();
    ui.renderer()->set_filter(TextureFilter::Linear);

    for (int t = 0; t < rules::kShopPages; ++t) {
        const RectF r = shop_tab(t);
        draw_piece(ui, img, 108, RectF{r.x, r.y, r.w, 43}, kShopA, t == page_ ? 0xffffffffu : 0xb0909090u);
        ui.text(res_text(gd, uint32_t(1057 + t)), font1(t == page_ ? kYellowish : 0xffb0b0b0u), r.x + r.w * 0.5f,
                r.y + 27, TextAlign::Center, 1.0f, kShopA);
    }

    const rules::ShopPage& page = stock.page(page_);
    std::vector<game::InventoryItem> items;
    items.reserve(page.items.size());
    std::vector<uint32_t> tints;
    for (const rules::ShopItem& s : page.items) {
        items.push_back(game::shop_inventory_item(gd, s));
        const game::InventoryItem& it = items.back();
        uint32_t tint = kTintItem;
        if (game::HeroInventory::may_use(it, who) != game::InventoryResult::Ok)
            tint = kTintBad;
        else if (game::trade_buy_price(hero, it) > gold)
            tint = kTintDear;
        tints.push_back(tint);
    }
    for (int y = 0; y < rules::kShopHeight; ++y)
        for (int x = 0; x < rules::kShopWidth; ++x) {
            const RectF c = shop_cell(x, y);
            draw_piece(ui, img, 165, c, kShopA);
            const uint32_t id = page.grid.at(x, y);
            if (!id) continue;
            for (size_t i = 0; i < page.items.size(); ++i)
                if (page.items[i].id == id) fill_rect(ui, c, kShopA, tints[i]);
        }
    int budget = 8;
    for (size_t i = 0; i < page.items.size(); ++i) {
        const rules::GridItem* g = page.grid.find(page.items[i].id);
        if (!g) continue;
        const RectF r{kCell * float(g->x), kShopGridY + kCell * float(g->y), kCell * float(g->size.width),
                      kCell * float(g->size.height)};
        draw_item_picture(ui, pictures_, items[i].type, g->size.width, g->size.height, r, kShopA, &budget);
    }

    draw_frame(ui);
    // Bildnis und darunter der Titel (Text 1197).
    draw_piece(ui, img, merchant_portrait(merchant_type_), RectF{528, 42, 0, 0}, kShopA);
    ui.text(res_text(gd, 1197), font1(kTitle), 576, 224, TextAlign::Center, 1.0f, kShopA);
}

void MerchantWindow::draw_overlay(Ui& ui, game::HeroCharacter& hero, const rules::ShopStock& stock) {
    if (!open_ || !ui.renderer() || !images_) return;
    if (ask_ != ShopAsk::None) {
        draw_ask(ui, hero);
        return;
    }
    const rules::ShopPage& page = stock.page(page_);
    const rules::ShopItem* s = hover_ ? page.find(hover_) : nullptr;
    const rules::GridItem* g = s ? page.grid.find(hover_) : nullptr;
    if (!g) return;
    const game::InventoryItem it = game::shop_inventory_item(hero.data(), *s);
    const uint32_t price = game::trade_buy_price(hero, it);
    draw_tip_box(ui, *images_, item_tooltip_compared(hero.data(), it, hero, compare_, &price),
                 kCell * float(g->x + g->size.width) + 16, kShopGridY + kCell * float(g->y) + 16, kShopA, false);
}

void MerchantWindow::draw_ask(Ui& ui, const game::HeroCharacter& hero) {
    const GameData& gd = hero.data();
    const bool question = ask_ == ShopAsk::Buy || ask_ == ShopAsk::Sell;
    std::vector<std::string> lines;
    if (ask_ == ShopAsk::Buy || ask_ == ShopAsk::Sell) {
        lines.push_back(res_text(gd, ask_ == ShopAsk::Buy ? 1000 : 1001));
        lines.push_back(res_text(gd, 1055) + ": " + std::to_string(price_) + " " + res_text(gd, 1004));
    } else {
        lines.push_back(res_text(gd, ask_ == ShopAsk::NoGold ? 1002 : 1190));
    }
    float w = kAskMinWidth - 32;
    for (const std::string& l : lines) w = std::max(w, ui.text_width(l, font1()));
    w += 32;
    const RectF box{kAskCentre - w * 0.5f, kAskTop, w, kAskHeight};
    const HudImages& img = *images_;
    fill_rect(ui, box, kShopA, 0xe0000000u);
    draw_piece(ui, img, 21, RectF{box.x + 4, box.y - 4, box.w - 4, 0}, kShopA);
    draw_piece(ui, img, 21, RectF{box.x + 4, box.y + box.h - 3, box.w - 4, 0}, kShopA);
    draw_piece(ui, img, 34, RectF{box.x - 4, box.y, 0, box.h}, kShopA);
    draw_piece(ui, img, 34, RectF{box.x + box.w, box.y, 0, box.h}, kShopA);
    draw_piece(ui, img, 55, RectF{box.x + box.w - 24, box.y - 11, 0, 0}, kShopA);
    draw_piece(ui, img, 55, RectF{box.x - 13, box.y - 11, 0, 0}, kShopA, 0xffffffffu, BlendMode::Alpha, kFlipX);
    for (size_t i = 0; i < lines.size(); ++i)
        ui.text(lines[i], font1(), kAskCentre, box.y + 24 + 20.0f * float(i), TextAlign::Center, 1.0f, kShopA);
    auto button = [&](uint32_t text, const RectF& r) {
        const bool hot = over(ui.scale(), r, mouse_x_, mouse_y_);
        ui.text(res_text(gd, text), font1(hot ? kHover : 0xffffffffu), r.x + r.w * 0.5f, r.y + 17, TextAlign::Center,
                1.0f, kShopA);
    };
    if (question) {
        button(1034, shop_yes());
        button(1035, shop_no());
    } else {
        button(1028, shop_ok());
    }
}

bool MerchantWindow::target(const std::string& name, const UiScale& us, float& sx, float& sy) {
    RectF r{};
    int a = 0, b = 0;
    if (name == "yes")
        r = shop_yes();
    else if (name == "no")
        r = shop_no();
    else if (name == "ok")
        r = shop_ok();
    else if (std::sscanf(name.c_str(), "shoptab:%d", &a) == 1 && a >= 0 && a < rules::kShopPages)
        r = shop_tab(a);
    else if (std::sscanf(name.c_str(), "shop:%d:%d", &a, &b) == 2 && a >= 0 && a < rules::kShopWidth && b >= 0 &&
             b < rules::kShopHeight)
        r = shop_cell(a, b);
    else
        return false;
    panel_center(us, Panel::Merchant, r, sx, sy);
    return true;
}

}  // namespace sacred::hud
