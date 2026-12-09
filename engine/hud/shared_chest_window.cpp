#include "hud/shared_chest_window.h"

#include <cmath>
#include <cstdio>

#include "game/hero_character.h"
#include "gfx/renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred::hud {
namespace {

constexpr Anchor kChestA = Anchor::TopLeft;
constexpr RectF kGrid{0, kChestGridY, kCell* game::kChestWidth, kCell* game::kChestHeight};
// Zellen wie im Händlerfenster: blau, rot für Unbenutzbares.
constexpr uint32_t kTintItem = 0x403d59abu, kTintBad = 0x40ff0000u;
constexpr uint32_t kYellowish = 0xffffff80u, kNoteColor = 0xffff8080u;
constexpr double kNoteSeconds = 4.0;

TextStyle font1(uint32_t color = 0xffffffffu) {
    TextStyle s = style_font1();
    s.color = color;
    return s;
}

bool over(const UiScale& us, const RectF& r, float x, float y) {
    return x >= 0 && y >= 0 && panel_contains(us, Panel::Merchant, r, x, y);
}

bool german(const TipCompare& c) {
    return c.language == TipLanguage::German;
}

}  // namespace

RectF chest_cell(int x, int y) {
    return RectF{kCell * float(x), kChestGridY + kCell * float(y), kCell, kCell};
}

void SharedChestWindow::report(game::ChestMove r, Act act, ChestFrame& out) {
    const bool de = german(compare_);
    const bool deposit = act == Act::Deposit;
    const char* text = nullptr;
    switch (r) {
        case game::ChestMove::Ok:
            break;
        case game::ChestMove::NoRoom:
            text = deposit ? (de ? "Kein Platz in der Truhe" : "No room in the chest")
                           : (de ? "Kein Platz im Rucksack" : "No room in the backpack");
            break;
        case game::ChestMove::ChestNotWritten:
            text = de ? "Truhendatei nicht geschrieben" : "Chest file not written";
            break;
        case game::ChestMove::HeroNotSaved:
            text = de ? "Spielstand nicht geschrieben, bitte speichern" : "Game not saved, please save";
            break;
        case game::ChestMove::NotFound:
            break;
    }
    out.message = std::string(deposit ? "einlegen: " : "entnehmen: ") + game::chest_move_name(r);
    if (!text) return;
    note_ = text;
    note_left_ = kNoteSeconds;
}

void SharedChestWindow::click_chest(float vx, float vy, Env& e) {
    game::HeroInventory& inv = e.hero.inventory();
    if (inv.held()) {  // Gegenstand am Zeiger: einlegen
        report(game::chest_deposit(inv, e.chest, inv.held(), e.io), Act::Deposit, e.out);
        return;
    }
    const uint32_t serial = e.chest.at_cell(int(std::floor(vx / kCell)), int(std::floor((vy - kChestGridY) / kCell)));
    if (serial) report(game::chest_withdraw(inv, e.chest, serial, e.io), Act::Withdraw, e.out);
}

void SharedChestWindow::click_backpack(float vx, float vy, Env& e) {
    game::HeroInventory& inv = e.hero.inventory();
    int cx = 0, cy = 0;
    if (inv.held() || !grid_cell_at(vx, vy, cx, cy)) return;
    if (const uint32_t id = inv.at_cell(cx, cy))
        report(game::chest_deposit(inv, e.chest, id, e.io), Act::Deposit, e.out);
}

ChestFrame SharedChestWindow::before_hud(Ui& ui, HudInput& in, Hud& hud, const ChestSession& session) {
    ChestFrame out;
    if (!open_) return out;
    game::HeroCharacter& hero = session.hero;
    if (announce_) {
        announce_ = false;
        constexpr bool kShow = true;
        hud.set_inventory_open(kShow, &hero);
    } else if (!hud.inventory_open()) {
        close();  // das Inventar ist zu (I, Esc): die Truhe auch
        return out;
    }
    note_left_ = note_left_ > in.dt ? note_left_ - in.dt : 0;
    mouse_x_ = in.mouse_x;
    mouse_y_ = in.mouse_y;
    hover_ = 0;
    const UiScale& us = ui.scale();
    Env env{hero, session.chest, session.io, out};
    const bool inside = over(us, kChestWindow, in.mouse_x, in.mouse_y);
    float vx = 0, vy = 0;
    to_panel(us, Panel::Merchant, in.mouse_x, in.mouse_y, vx, vy);
    if (inside) {
        out.over_ui = true;
        out.click_used = in.left_pressed || in.right_pressed;
        if (over(us, kGrid, in.mouse_x, in.mouse_y)) {
            hover_ = session.chest.at_cell(int(std::floor(vx / kCell)), int(std::floor((vy - kChestGridY) / kCell)));
            if (in.left_pressed) click_chest(vx, vy, env);
        }
    } else if (in.left_pressed && in.mouse_x >= 0) {
        float bx = 0, by = 0;
        to_panel(us, Panel::Backpack, in.mouse_x, in.mouse_y, bx, by);
        const uint32_t before = hero.inventory().revision();
        click_backpack(bx, by, env);
        out.click_used = hero.inventory().revision() != before || !out.message.empty();
    }
    if (out.click_used) in.left_pressed = in.right_pressed = false;
    hero.refresh();
    return out;
}

// ---- Zeichnen -------------------------------------------------------------------------------------------------

void SharedChestWindow::draw_frame(Ui& ui) {
    const HudImages& img = *images_;
    fill_rect(ui, RectF{0, 0, 640, kChestGridY}, kChestA, 0xc8000000u);
    fill_rect(ui, kGrid, kChestA, 0xc8000000u);
    for (int i = 0; i < 20; ++i) draw_piece(ui, img, 21, RectF{32.0f * float(i), 47, 32, 0}, kChestA);
    for (int i = 0; i < 20; ++i)
        draw_piece(ui, img, 21, RectF{32.0f * float(i), kChestGridY + kCell * game::kChestHeight - 1, 32, 0}, kChestA);
    const float bottom = kChestGridY + kCell * game::kChestHeight;
    for (int i = 0; 20.0f + 32.0f * float(i) < bottom - 24; ++i)
        draw_piece(ui, img, 34, RectF{636, 20.0f + 32.0f * float(i), 0, 0}, kChestA);
}

void SharedChestWindow::draw(Ui& ui, game::HeroCharacter& hero, const game::SharedChest& chest) {
    if (!open_ || !ui.renderer() || !images_) return;
    const HudImages& img = *images_;
    const rules::RequirementInput who = hero.requirements();
    ui.renderer()->set_filter(TextureFilter::Linear);
    for (int y = 0; y < game::kChestHeight; ++y)
        for (int x = 0; x < game::kChestWidth; ++x) draw_piece(ui, img, 165, chest_cell(x, y), kChestA);
    int budget = 8;
    for (const game::ChestItem& c : chest.items()) {
        const RectF r{kCell * float(c.x), kChestGridY + kCell * float(c.y), kCell * float(c.item.size.width),
                      kCell * float(c.item.size.height)};
        fill_rect(ui, r, kChestA,
                  game::HeroInventory::may_use(c.item, who) == game::InventoryResult::Ok ? kTintItem : kTintBad);
        draw_item_picture(ui, pictures_, c.item.type, c.item.size.width, c.item.size.height, r, kChestA, &budget);
    }
    draw_frame(ui);
    ui.text(german(compare_) ? "Gemeinsame Truhe" : "Shared chest", font1(kYellowish), 320, 30, TextAlign::Center, 1.0f,
            kChestA);
    ui.text(std::to_string(chest.items().size()) + " / " + std::to_string(game::kChestWidth * game::kChestHeight),
            font1(0xffb0b0b0u), 624, 30, TextAlign::Right, 1.0f, kChestA);
}

void SharedChestWindow::draw_overlay(Ui& ui, game::HeroCharacter& hero, const game::SharedChest& chest) {
    if (!open_ || !ui.renderer() || !images_) return;
    if (note_left_ > 0) ui.text(note_, font1(kNoteColor), 16, 30, TextAlign::Left, 1.0f, kChestA);
    const game::ChestItem* c = hover_ ? chest.find(hover_) : nullptr;
    if (!c) return;
    draw_tip_box(ui, *images_, item_tooltip_compared(c->item, hero, compare_),
                 kCell * float(c->x + c->item.size.width) + 16, kChestGridY + kCell * float(c->y) + 16, kChestA, false);
}

bool SharedChestWindow::target(const std::string& name, const UiScale& us, float& sx, float& sy) {
    int a = 0, b = 0;
    if (std::sscanf(name.c_str(), "chest:%d:%d", &a, &b) != 2 || a < 0 || a >= game::kChestWidth || b < 0 ||
        b >= game::kChestHeight)
        return false;
    panel_center(us, Panel::Merchant, chest_cell(a, b), sx, sy);
    return true;
}

}  // namespace sacred::hud
