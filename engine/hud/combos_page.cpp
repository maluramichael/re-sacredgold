// The combos page of the inventory (cUI_ComboTab: layout 0x6BFCF0, input 0x6BF420, draw 0x6BF6F0), checked against
// the running original: docs/module-hud.md "Combos page".
#include <algorithm>

#include "game/arts.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "hud/hud.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred::hud {
namespace {

constexpr Anchor kA = Anchor::BottomLeft;

void draw_whole(Ui& ui, TextureId tex, const RectF& r, uint32_t color = 0xffffffffu) {
    const float x[4] = {r.x, r.x + r.w, r.x + r.w, r.x}, y[4] = {r.y, r.y, r.y + r.h, r.y + r.h};
    draw_texture_quad(ui, tex, x, y, kA, color);
}

}  // namespace

// A left press takes the combo under it onto the pointer, a right press puts it into the selected slot of the bar; a
// press with a combo on the pointer lets it go.
bool Hud::frame_combos_page(Ui& ui, const HudInput& in, game::HeroCharacter& hero) {
    const UiScale& us = ui.scale();
    const bool press = in.left_pressed || in.right_pressed;
    const bool free = held_combo_ < 0 && !held_art_ && !hero.inventory().held();
    if (press && held_combo_ >= 0) {
        held_combo_ = -1;
        return true;
    }
    for (int i = 0; i < int(hero.combos().size()); ++i) {
        const RectF r = combo_control(i);
        if (!panel_contains(us, Panel::Backpack, r, in.mouse_x, in.mouse_y)) continue;
        if (free) {
            // The master's window open, the control asks to put the symbol in at the combat master.
            tip_text_ =
                master_open_ ? res_text(hero.data(), 9937) : hero.data().texts.text_by_name("UI_TOOLTIP_COMBOSYMBOL");
            tip_x_ = r.x + 48;
            tip_y_ = r.y + 80;
            tip_anchor_ = kA;
        }
        if (in.left_pressed && free)
            held_combo_ = i;
        else if (in.right_pressed && free)
            game::put_art_in_slot(hero, hero.art_bar().selected, uint16_t(kComboId + i));
    }
    return press;
}

void Hud::draw_combos_page(Ui& ui, game::HeroCharacter& hero) {
    for (int i = 0; i < 3; ++i)
        draw_whole(ui, images_->atlas("GUI_HERO_COMBO" + std::to_string(i + 1) + ".TGA"),
                   RectF{kBackpackWindow.x + 256.0f * float(i), kBackpackWindow.y, 256, 256}, 0xafffffffu);
    const TextStyle text = style_font1();
    for (int i = 0; i < int(hero.combos().size()); ++i) {
        const RectF r = combo_control(i);
        // The control's own frame: a grey line, a darker bevel, black within.
        fill_rect(ui, r, kA, 0xffbbbbbbu);
        fill_rect(ui, RectF{r.x + 1, r.y + 1, r.w - 2, r.h - 2}, kA, 0xff555555u);
        fill_rect(ui, RectF{r.x + 3, r.y + 3, r.w - 6, r.h - 6}, kA, 0xff000000u);
        draw_whole(ui, images_->atlas(combo_symbol(i)), r);
        const std::vector<TipLine> lines = combo_lines(hero.data(), hero.combos()[size_t(i)], false);
        for (size_t k = 0; k < lines.size(); ++k)
            ui.text(lines[k].text, text, r.x + 72, r.y + 7 + 20.0f * float(k), TextAlign::Left, 1.0f, kA);
    }
}

void Hud::tip_combo(game::HeroCharacter& hero, int combo, const RectF& slot) {
    tip_lines_ = combo_lines(hero.data(), hero.combos()[size_t(combo)], true);
    tip_x_ = slot.x - 0x5C;
    tip_y_ = slot.y - 0x5C;
    tip_anchor_ = Anchor::Bottom;
}

}  // namespace sacred::hud
