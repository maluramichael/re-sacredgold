#include "hud/horse_window.h"

#include <algorithm>
#include <cstdio>

#include "game/hero_character.h"
#include "game/horses.h"
#include "game/session.h"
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
constexpr uint32_t kWhite = 0xffffffffu, kYellow = 0xffffff00u, kRed = 0xffff2020u, kLine = 0xffac8a67u;
constexpr float kLabelX = 381, kValueX = 684, kRowY = 238, kRowStep = 24;

TextStyle font3(uint32_t color = kWhite) {
    TextStyle s = style_font3();
    s.color = color;
    return s;
}

bool over(const UiScale& us, const RectF& r, float x, float y) {
    return x >= 0 && y >= 0 && panel_contains(us, Panel::Merchant, r, x, y);
}

// Der Text eines Knopfs: ein einfaches Wort, gelb unter dem Zeiger, mittig im Rechteck (0x6BED90).
void draw_word(Ui& ui, const UiScale& us, const std::string& text, const RectF& r, float mx, float my) {
    ui.text_fit(text, font3(over(us, r, mx, my) ? kYellow : kWhite),
                TextSlot{r.x + r.w * 0.5f, r.y + 17, r.w, TextAlign::Center, 1.0f, kA});
}

const game::Creature* find(const game::GameSession& s, uint32_t id) {
    if (!id) return nullptr;
    for (const game::Creature& c : s.population().creatures())
        if (c.id == id && !c.gone) return &c;
    return nullptr;
}

// Was die Knöpfe zeigen: heilen nur auf dem Händler mit etwas zu heilen, handeln auf dem Pferd mit genug Gold und auf
// dem Händler immer (0x6BE6E0).
struct Shown {
    bool sheet = false, heal = false, deal = false;
    std::string deal_text;
};

Shown shown_of(const game::GameSession& s, const interact::HorseWindowState& w, const game::HorseQuote& q) {
    Shown r;
    const uint32_t gold = s.character().inventory().gold();
    if (w.state == game::HorseDeal::TraderSell) {
        r.sheet = true;
        r.heal = q.heal > 0 && gold >= q.heal;
        r.deal = true;
    } else if (w.state == game::HorseDeal::HorseBuy) {
        r.sheet = true;
        r.deal = q.asking <= gold;
    } else if (w.state == game::HorseDeal::CannotRide) {
        r.sheet = true;
    }
    return r;
}

}  // namespace

RectF horse_heal_button() {
    return RectF{266, 544, 120, 22};
}
RectF horse_deal_button() {
    return RectF{442, 544, 140, 22};
}
RectF horse_leave_button() {
    return RectF{648, 544, 100, 22};
}

int horse_trader_portrait(int creature_type) {
    // Fälle von 0x4345C0, an der Sprungtabelle der Exe gelesen: 279, 288 und 652 bis 656.
    switch (creature_type) {
        case 279:
            return 921;
        case 288:
            return 917;
        case 652:
            return 843;
        case 653:
            return 848;
        case 654:
            return 850;
        case 655:
        case 656:
            return 849;
        default:
            return 900;
    }
}

HorseFrame HorseWindow::before_hud(Ui& ui, HudInput& in, interact::Interaction& interaction,
                                   game::GameSession& session) {
    HorseFrame out;
    mouse_x_ = in.mouse_x;
    mouse_y_ = in.mouse_y;
    if (!interaction.horse_window_open()) {
        open_ = false;
        return out;
    }
    const interact::HorseWindowState& w = interaction.horse_window();
    if (!open_ || w.serial != seen_) {
        open_ = true;
        seen_ = w.serial;
    }
    out.over_ui = true;  // das Fenster hält die Welt an (blocks_world)
    if (in.key_escape) {
        interaction.end_horse();
        in.key_escape = false;
        out.escape_used = true;
        open_ = false;
        return out;
    }
    if (!in.left_pressed) {
        if (in.right_pressed) {
            out.click_used = true;
            in.right_pressed = false;
        }
        return out;
    }
    out.click_used = true;
    in.left_pressed = false;
    const UiScale& us = ui.scale();
    const game::Creature* horse = find(session, w.horse);
    const game::HorseQuote q = horse ? session.horses().quote(*horse) : game::HorseQuote();
    const Shown sh = shown_of(session, w, q);
    if (over(us, horse_leave_button(), in.mouse_x, in.mouse_y)) {
        interaction.end_horse();
        open_ = false;
    } else if (sh.deal && over(us, horse_deal_button(), in.mouse_x, in.mouse_y)) {
        if (interaction.horse_deal()) {
            out.sounds.push_back(kSoundGold);
            out.message = "Pferd gehandelt";
        }
        open_ = interaction.horse_window_open();
    } else if (sh.heal && over(us, horse_heal_button(), in.mouse_x, in.mouse_y)) {
        if (interaction.horse_heal()) {
            out.sounds.push_back(kSoundGold);
            out.message = "Pferd geheilt";
        }
    }
    return out;
}

void HorseWindow::draw(Ui& ui, const interact::Interaction& interaction, game::GameSession& session) {
    if (!open_ || !interaction.horse_window_open() || !ui.renderer() || !images_) return;
    const interact::HorseWindowState& w = interaction.horse_window();
    const GameData& gd = session.data();
    const UiScale& us = ui.scale();
    ui.renderer()->set_filter(TextureFilter::Linear);
    fill_rect(ui, kHorseWindow, kA, 0x9f000000u);
    fill_rect(ui, RectF{256, 236, 512, 1}, kA, kLine);
    fill_rect(ui, RectF{256, 544, 512, 1}, kA, kLine);

    const game::Creature* horse = find(session, w.horse);
    const game::Creature* trader = find(session, w.trader);
    const game::HorseQuote q = horse ? session.horses().quote(*horse) : game::HorseQuote();
    const Shown sh = shown_of(session, w, q);
    const uint32_t gold = session.character().inventory().gold();

    // Bildnis: das des Händlers, auf dem das Fenster steht, sonst das des Besitzers (hier der Held oder der Händler).
    int portrait = 900;
    if (trader)
        portrait = horse_trader_portrait(trader->type);
    else if (horse) {
        const game::HorseInfo* hi = session.horses().info(horse->id);
        const game::Creature* owner = hi ? find(session, hi->trader) : nullptr;
        portrait = owner ? horse_trader_portrait(owner->type) : portrait_image(session.character().hero_class());
    }
    draw_piece(ui, *images_, portrait, RectF{272, 268, 0, 0}, kA);

    if (sh.sheet && horse) {
        const std::string name = res_text(gd, uint32_t(rules::horse_class_text(q.cls)));
        ui.text(name, font3(), 512, 226, TextAlign::Center, 1.0f, kA);
        float y = kRowY;
        auto row = [&](const std::string& label, const std::string& value, uint32_t color = kWhite) {
            ui.text(label, font3(), kLabelX, y + 17, TextAlign::Left, 1.0f, kA);
            ui.text(value, font3(color), kValueX, y + 17, TextAlign::Center, 1.0f, kA);
            y += kRowStep;
        };
        row(res_text(gd, 9069), name);
        row(res_text(gd, 1070), std::to_string(q.level));
        row(res_text(gd, 1098), std::to_string(q.pace));
        const bool may = q.riding_skill >= q.riding_needed;
        row(res_text(gd, 9421), std::to_string(q.riding_needed) + "/" + std::to_string(q.riding_skill),
            may ? kWhite : kRed);
        const bool trader_sheet = w.state == game::HorseDeal::TraderSell;
        if (trader_sheet && q.heal > 0)
            ui.text(res_text(gd, 9068) + " " + std::to_string(q.heal), font3(kRed), kLabelX, 486 + 17, TextAlign::Left,
                    1.0f, kA);
        const uint32_t price = trader_sheet ? q.sale : q.asking;
        ui.text(res_text(gd, 9067) + " " + std::to_string(price), font3(price > gold && !trader_sheet ? kRed : kYellow),
                kLabelX, 510 + 17, TextAlign::Left, 1.0f, kA);
    } else {
        // Zustände ohne Blatt: ein Text (0x6BE6E0).
        std::string text;
        if (w.state == game::HorseDeal::NoHorse)
            text = res_text(gd, 9063);
        else if (w.state == game::HorseDeal::TooFar)
            text = res_text(gd, 9061);
        else if (w.state == game::HorseDeal::Dwarf)
            text = gd.texts.text_by_name("UI_DWARF_CANTRIDE");
        ui.text(text, font3(), 381, kRowY + 17, TextAlign::Left, 1.0f, kA);
    }
    if (sh.heal) draw_word(ui, us, res_text(gd, 9066), horse_heal_button(), mouse_x_, mouse_y_);
    if (sh.deal)
        draw_word(ui, us, res_text(gd, w.state == game::HorseDeal::TraderSell ? 9051 : 9050), horse_deal_button(),
                  mouse_x_, mouse_y_);
    draw_word(ui, us, res_text(gd, 9053), horse_leave_button(), mouse_x_, mouse_y_);
}

bool HorseWindow::target(const std::string& name, const UiScale& us, float& sx, float& sy) {
    RectF r{};
    if (name == "horse:heal")
        r = horse_heal_button();
    else if (name == "horse:deal")
        r = horse_deal_button();
    else if (name == "horse:leave")
        r = horse_leave_button();
    else
        return false;
    panel_center(us, Panel::Merchant, r, sx, sy);
    return true;
}

}  // namespace sacred::hud
