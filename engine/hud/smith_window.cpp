#include "hud/smith_window.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "hud/merchant_window.h"
#include "interact/interaction.h"
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred::hud {
namespace {

const Anchor kA = Anchor::TopLeft;
constexpr uint32_t kPrice = 0xffffff80u, kPriceDear = 0xffff0020u;

TextStyle font1(uint32_t color = 0xffffffffu) {
    TextStyle s = style_font1();
    s.color = color;
    return s;
}

bool over(const UiScale& us, Panel p, const RectF& r, float x, float y) {
    return x >= 0 && y >= 0 && panel_contains(us, p, r, x, y);
}

// Knopf des Zwergs: nur mit der Fertigkeit 33 und offenem Inventar (0x6B7700).
bool own_button_shown(const Hud& hud, const game::HeroCharacter& hero) {
    return hud.inventory_open() && hero.hero_class() == rules::kDwarf && game::smithing_skill(hero) > 0;
}

// Tooltip ohne die Preiszeile, für die Upgrades (Flags 0x5F der Ansicht 0x5C95C0).
std::vector<TipLine> upgrade_lines(const game::HeroCharacter& hero, const game::InventoryItem& it) {
    std::vector<TipLine> lines = item_tooltip(hero.data(), it, hero);
    const std::string price = res_text(hero.data(), 1055) + ":";
    lines.erase(
        std::remove_if(lines.begin(), lines.end(), [&](const TipLine& l) { return l.text.rfind(price, 0) == 0; }),
        lines.end());
    return lines;
}

std::vector<TipLine> own_tooltip(const game::HeroCharacter& hero) {
    const GameData& gd = hero.data();
    const int s = game::smithing_skill(hero);
    const int next = 40 * int(std::min(0.025 * s + 1.5, 5.0)) - 20;
    char cost[32];
    std::snprintf(cost, sizeof(cost), "%5.2f%%", 100.0 / (s + 79.0));
    return {{gd.texts.text_by_name("UI_TOOLTIP_SCHMIEDEN")},
            {gd.texts.text_by_name("UI_TOOLTIP_SCHMIEDEN_ITEM") + ": " + std::to_string(s / 4 + hero.level())},
            {gd.texts.text_by_name("UI_TOOLTIP_SCHMIEDEN_NEXT") + ": " + std::to_string(next)},
            {gd.texts.text_by_name("UI_TOOLTIP_SCHMIEDEN_COST") + ": " + cost}};
}

}  // namespace

RectF smith_socket(int i) {
    return RectF{16 + 88.0f * float(i), 232, 61, 60};
}
RectF smith_button(int i) {
    static const RectF r[3] = {{512, 192, 61, 60}, {576, 192, 61, 60}, {544, 256, 61, 60}};
    return r[std::clamp(i, 0, 2)];
}
RectF smith_work_button() {
    return RectF{432, 232, 61, 60};
}
RectF smith_own_button() {
    return RectF{kEquipmentWindow.x + 190, kEquipmentWindow.y + 105, 32, 31};
}

int smith_portrait(int creature_type) {
    switch (creature_type) {
        case 37:
            return 896;
        case 85:
            return 1058;
        case 129:
            return 1120;
        case 226:
            return 1672;
        case 241:
            return 1683;
        case 243:
            return 1656;
        case 367:
            return 1739;
        case 688:
            return 839;
        default:
            return 900;
    }
}

bool SmithWindow::holding_upgrade(const interact::Interaction& interaction) const {
    return open_ && interaction.smithing() && interaction.smith().bench.upgrade != 0;
}

SmithFrame SmithWindow::before_hud(Ui& ui, HudInput& in, Hud& hud, interact::Interaction& interaction,
                                   game::HeroCharacter& hero) {
    SmithFrame out;
    hero.refresh();
    mouse_x_ = in.mouse_x;
    mouse_y_ = in.mouse_y;
    const UiScale& us = ui.scale();
    const bool press = in.left_pressed || in.right_pressed;

    // Der Knopf des Zwergs: öffnet sein Fenster oder schließt es wieder (0x6B6890, 0x6B6E71).
    if (own_button_shown(hud, hero) && over(us, Panel::Equipment, smith_own_button(), in.mouse_x, in.mouse_y)) {
        out.over_ui = true;
        out.click_used = press;
        if (in.left_pressed) {
            if (interaction.smithing() && interaction.smith().bench.dwarf)
                interaction.end_smith();
            else if (!interaction.smithing())
                interaction.open_own_smithy();
        }
        in.left_pressed = in.right_pressed = false;
    }

    if (!interaction.smithing()) {
        open_ = false;
        return out;
    }
    interact::SmithState& s = interaction.smith();
    if (!open_ || s.serial != seen_) {
        open_ = true;
        seen_ = s.serial;
        hud.set_inventory_open(true, &hero);
        out.sounds.push_back(kSoundSmith);
    } else if (!hud.inventory_open()) {
        interaction.end_smith();
        open_ = false;
        return out;
    }
    game::SmithBench& b = s.bench;

    if (!over(us, Panel::Merchant, kSmithWindow, in.mouse_x, in.mouse_y)) {
        // Ein Upgrade am Zeiger nimmt weder der Rucksack noch der Boden: der Klick bleibt ohne Wirkung.
        if (b.upgrade && press) {
            out.over_ui = out.click_used = true;
            in.left_pressed = in.right_pressed = false;
        }
        return out;
    }
    out.over_ui = true;
    out.click_used = press;
    game::SmithPress pr;
    const bool work = over(us, Panel::Merchant, smith_work_button(), in.mouse_x, in.mouse_y);
    if (work && press) {  // auch die rechte Taste arbeitet (0x6A4D76)
        if (game::smith_work(hero, b)) {
            out.sounds.push_back(kSoundGold);
            out.sounds.push_back(kSoundSmith);
            out.message = "geschmiedet";
        }
    } else if (in.left_pressed) {
        int socket = -1, button = -1;
        for (int i = 0; i < b.sockets(); ++i)
            if (over(us, Panel::Merchant, smith_socket(i), in.mouse_x, in.mouse_y)) socket = i;
        for (int i = 0; i < rules::kUpgradeButtons; ++i)
            if (over(us, Panel::Merchant, smith_button(i), in.mouse_x, in.mouse_y)) button = i;
        if (over(us, Panel::Merchant, kSmithGrid, in.mouse_x, in.mouse_y)) {
            float vx = 0, vy = 0;
            to_panel(us, Panel::Merchant, in.mouse_x, in.mouse_y, vx, vy);
            pr = game::smith_press_grid(hero, b, int((vx - kSmithGrid.x) / kCell), int((vy - kSmithGrid.y) / kCell));
        } else if (socket >= 0) {
            pr = game::smith_press_socket(hero, b, socket);
        } else if (button >= 0) {
            game::smith_press_button(hero, b, button);
        } else {
            b.upgrade = 0;  // daneben: das Upgrade fällt weg
        }
    }
    interaction.drop_smith_items(pr.leftover);
    hero.refresh();
    in.left_pressed = in.right_pressed = false;
    return out;
}

// ---- Zeichnen -------------------------------------------------------------------------------------------------

void SmithWindow::draw_frame(Ui& ui) {
    const HudImages& img = *images_;
    // Stücke wie 0x6A4F30; die Ankerpunkte der Bilder sind angenähert wie beim Händlerfenster.
    for (int i = 0; i < 10; ++i) draw_piece(ui, img, 34, RectF{502, 22 + 32.0f * float(i), 0, 0}, kA);
    for (int i = 0; i < 20; ++i)
        draw_piece(ui, img, i == 0 ? 54 : (i == 19 ? 55 : 21),
                   RectF{32.0f * float(i) - (i == 19 ? 6.0f : 0.0f), i == 0 || i == 19 ? 11.0f : 17.0f, 0, 0}, kA);
    for (int i = 0; i < 20; ++i) draw_piece(ui, img, 14, RectF{32.0f * float(i), 340, 0, 0}, kA);
    for (int i = 0; i < 10; ++i) {
        const float y = 20 + 32.0f * float(i);
        draw_piece(ui, img, i == 9 ? 56 : 34, RectF{0, y, 0, 0}, kA);
        draw_piece(ui, img, i == 9 ? 57 : 34, RectF{i == 9 ? 602.0f : 634.0f, y, 0, 0}, kA);
    }
}

void SmithWindow::draw(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero) {
    if (!open_ || !interaction.smithing() || !ui.renderer() || !images_) return;
    const HudImages& img = *images_;
    const GameData& gd = hero.data();
    const interact::SmithState& s = interaction.smith();
    const game::SmithBench& b = s.bench;
    ui.renderer()->set_filter(TextureFilter::Linear);
    int budget = 8;

    fill_rect(ui, RectF{0, 16, kSmithWindow.w, kSmithWindow.h - 28 - 16}, kA, 0x9f000000u);
    draw_piece(ui, img, 169, kSmithGrid, kA);
    if (b.work) {
        const game::InventoryItem& it = *b.work;
        const RectF r{kSmithGrid.x + kCell * float(b.work_x), kSmithGrid.y + kCell * float(b.work_y),
                      kCell * float(it.size.width), kCell * float(it.size.height)};
        draw_item_picture(ui, pictures_, it.type, it.size.width, it.size.height, r, kA, &budget);
    }
    draw_frame(ui);
    ui.text(gd.texts.text_by_name("UI_BLACKSMITH_MAKE"), font1(), 16, 49, TextAlign::Left, 1.0f, kA);
    const int portrait = s.bench.dwarf ? portrait_image(hero.hero_class()) : smith_portrait(s.creature_type);
    draw_piece(ui, img, portrait, RectF{524, 42, 0, 0}, kA);
    for (int i = 0; i < rules::kUpgradeButtons; ++i)
        draw_piece(ui, img, i == 2 && b.dwarf ? 1606 : 259 + i, smith_button(i), kA);

    const int sockets = b.sockets();
    for (int i = 0; i < sockets; ++i) {
        const bool filled = i < b.filled();
        const RectF cell = smith_socket(i);
        draw_piece(ui, img, filled ? 250 : 249, cell, kA);
        if (i + 1 < sockets) draw_piece(ui, img, 251, RectF{88 + 88.0f * float(i), 250, 0, 0}, kA);
        const RectF in{cell.x + 8, cell.y + 8, cell.w - 16, cell.h - 16};
        if (filled) {
            // NOLINTNEXTLINE(bugprone-unchecked-optional-access): work ist hier gesetzt, oben geprüft
            const game::InventoryItem part = game::make_inventory_item(gd, b.work->socketed[size_t(i)].type);
            draw_item_picture(ui, pictures_, part.type, part.size.width, part.size.height, in, kA, &budget);
        } else if (const auto& w = b.waiting[size_t(i)]) {
            draw_item_picture(ui, pictures_, w->type, w->size.width, w->size.height, in, kA, &budget);
        }
    }
    if (!b.work) return;
    const bool can = game::smith_can_work(hero, b);
    draw_piece(ui, img, can ? 256 : 258, smith_work_button(), kA);
    if (b.anything_waits() && game::smith_allows(hero, b)) {
        const uint32_t price = game::smith_price(hero, b);
        ui.text(std::to_string(price), font1(price <= hero.inventory().gold() ? kPrice : kPriceDear), 461, 313,
                TextAlign::Center, 1.0f, kA);
    }
    // Neben dem Raster die Werte dessen, was wartet (ohne Namen und Preis).
    int line = 0;
    for (const auto& w : b.waiting) {
        if (!w) continue;
        const std::vector<TipLine> lines = upgrade_lines(hero, *w);
        for (size_t i = 1; i < lines.size(); ++i, ++line)
            // NOLINTNEXTLINE(bugprone-integer-division): Spalte zu je sieben Zeilen
            ui.text(lines[i].text, font1(lines[i].color), 124 + 180.0f * float(line / 7), 78 + 20.0f * float(line % 7),
                    TextAlign::Left, 1.0f, kA);
    }
}

void SmithWindow::draw_overlay(Ui& ui, const Hud& hud, const interact::Interaction& interaction,
                               game::HeroCharacter& hero) {
    if (!ui.renderer() || !images_) return;
    const HudImages& img = *images_;
    const GameData& gd = hero.data();
    const UiScale& us = ui.scale();
    if (own_button_shown(hud, hero)) {
        // Dunkler, solange das eigene Fenster offen ist; grau, wenn ein anderes offen ist (0x6B7F8A).
        const bool own = interaction.smithing() && interaction.smith().bench.dwarf;
        const bool busy = interaction.trading() || (interaction.smithing() && !own);
        draw_piece(ui, img, busy ? 1609 : (own ? 1608 : 1607), smith_own_button(), panel_anchor(Panel::Equipment));
        if (over(us, Panel::Equipment, smith_own_button(), mouse_x_, mouse_y_))
            draw_tip_box(ui, img, own_tooltip(hero), smith_own_button().x + 48, smith_own_button().y - 16,
                         panel_anchor(Panel::Equipment), true);
    }
    if (!open_ || !interaction.smithing()) return;
    const game::SmithBench& b = interaction.smith().bench;
    if (b.upgrade) {
        for (int i = 0; i < rules::kUpgradeButtons; ++i)
            if (rules::upgrade_type(i, b.tier, b.dwarf) == b.upgrade && mouse_x_ >= 0)
                draw_piece(
                    ui, img, i == 2 && b.dwarf ? 1606 : 259 + i,
                    RectF{pointer_pixel(mouse_x_) / us.scale - 30, pointer_pixel(mouse_y_) / us.scale - 30, 61, 60},
                    kA);
        return;
    }
    if (hero.inventory().held()) return;
    auto at = [&](const RectF& r) { return over(us, Panel::Merchant, r, mouse_x_, mouse_y_); };
    auto tip = [&](const std::vector<TipLine>& lines, float x, float y) {
        draw_tip_box(ui, img, lines, x, y, kA, false);
    };
    auto hint = [&](uint32_t text, float x, float y) { tip({{res_text(gd, text)}}, x, y); };
    for (int i = 0; i < rules::kUpgradeButtons; ++i)
        if (at(smith_button(i))) {
            game::InventoryItem up = game::make_inventory_item(gd, rules::upgrade_type(i, b.tier, b.dwarf));
            tip(upgrade_lines(hero, up), smith_button(i).x + 48, smith_button(i).y + 16);
        }
    for (int i = 0; i < b.sockets(); ++i) {
        if (!at(smith_socket(i))) continue;
        const float x = smith_socket(i).x + 48, y = smith_socket(i).y + 16;
        if (i < b.filled()) {
            // NOLINTNEXTLINE(bugprone-unchecked-optional-access): work ist hier gesetzt, oben geprüft
            const ItemValues& v = b.work->socketed[size_t(i)];
            tip(upgrade_lines(hero, game::make_inventory_item(gd, v.type, &v)), x, y);
        } else if (const auto& w = b.waiting[size_t(i)]) {
            tip(upgrade_lines(hero, *w), x, y);
        } else {
            hint(0x26DD, smith_socket(i).x + 48, smith_socket(i).y + 80);
        }
    }
    if (at(kSmithGrid)) {
        if (b.work)
            tip(item_tooltip(gd, *b.work, hero), kSmithGrid.x + 112, kSmithGrid.y + 16);
        else
            hint(0x26DC, kSmithGrid.x + 256, kSmithGrid.y + 92);
    }
    if (b.work && at(smith_work_button())) hint(0x26D8, smith_work_button().x + 32, smith_work_button().y + 80);
}

bool SmithWindow::target(const std::string& name, const UiScale& us, float& sx, float& sy) {
    int a = 0, c = 0;
    if (name == "smith:own") {
        panel_center(us, Panel::Equipment, smith_own_button(), sx, sy);
        return true;
    }
    RectF r{};
    if (name == "smith:work")
        r = smith_work_button();
    else if (std::sscanf(name.c_str(), "smith:socket:%d", &a) == 1 && a >= 0 && a < rules::kSmithSockets)
        r = smith_socket(a);
    else if (std::sscanf(name.c_str(), "smith:button:%d", &a) == 1 && a >= 0 && a < rules::kUpgradeButtons)
        r = smith_button(a);
    else if (std::sscanf(name.c_str(), "smith:grid:%d:%d", &a, &c) == 2 && a >= 0 && a < game::kBenchWidth && c >= 0 &&
             c < game::kBenchHeight)
        r = RectF{kSmithGrid.x + kCell * float(a), kSmithGrid.y + kCell * float(c), kCell, kCell};
    else
        return false;
    panel_center(us, Panel::Merchant, r, sx, sy);
    return true;
}

}  // namespace sacred::hud
