#include "hud/master_window.h"

#include <algorithm>
#include <cstdio>

#include "game/arts.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "hud/arts_page.h"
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

constexpr Anchor kA = Anchor::TopLeft;
constexpr uint32_t kYellowish = 0xffffff80u, kDear = 0xffff0020u, kTitle = 0xff0050ffu;
constexpr uint32_t kSoundPage = 7000;

// Tab widths as last drawn or clicked (text plus 44, at least 128, as the inventory's).
struct Tabs {
    float left[2] = {0, 144};
    float width[2] = {144, 144};
};
Tabs& tabs() {
    static Tabs t;
    return t;
}
RectF tab_rect(int i) {
    return RectF{tabs().left[i], 8, tabs().width[i], 43};
}
std::string tab_label(const GameData& gd, int i) {
    return gd.texts.text_by_name(i ? "UI_MASTER_LOTTO" : "UI_MASTER_COMBO");
}

TextStyle font1(uint32_t color = 0xffffffffu) {
    TextStyle s = style_font1();
    s.color = color;
    return s;
}

void measure_tabs(Ui& ui, const GameData& gd) {
    float x = 0;
    for (int i = 0; i < 2; ++i) {
        tabs().left[i] = x;
        tabs().width[i] = std::max(128.0f, ui.text_width(tab_label(gd, i), font1()) + 44);
        x += tabs().width[i];
    }
}

// Nothing on the pointer: no item, no art, no combo.
bool pointer_free(const Hud& hud, const game::HeroCharacter& hero) {
    return !hero.inventory().held() && !hud.held_art() && hud.held_combo() < 0;
}

void draw_whole(Ui& ui, TextureId tex, const RectF& r) {
    const float x[4] = {r.x, r.x + r.w, r.x + r.w, r.x}, y[4] = {r.y, r.y, r.y + r.h, r.y + r.h};
    draw_texture_quad(ui, tex, x, y, kA);
}

// Text centred on x with its baseline on y.
struct At {
    float x, y;
};
void centred(Ui& ui, const std::string& s, const At& at, uint32_t color = 0xffffffffu) {
    ui.text(s, font1(color), at.x, at.y, TextAlign::Center, 1.0f, kA);
}

// The left button swaps the step's art with the one on the pointer, the right button empties it (0x6D26D0).
void press_step(game::ComboStep& step, const HudInput& in, Hud& hud, const game::HeroCharacter& hero) {
    const uint16_t taken = step.art;
    if (!in.left_pressed) {
        step = {};
    } else if (hud.held_combo() < 0 && !hero.inventory().held()) {
        const HeroArt* a = game::find_art(hero, hud.held_art());
        step = {};
        if (a) step = {a->id, uint16_t(std::max(1, int(a->level) + int(a->temp_level)))};
        hud.set_held_art(taken);
    }
}

// A tooltip of one text at dx, dy from a control's corner.
struct Hint {
    uint32_t text;
    float dx, dy;
};
struct Tips {
    Ui& ui;
    const HudImages& img;
    game::HeroCharacter& hero;
    void text(const Hint& h, const RectF& r) const {
        draw_tip_box(ui, img, {{res_text(hero.data(), h.text)}}, r.x + h.dx, r.y + h.dy, kA, true);
    }
    void item(const game::InventoryItem& it, const RectF& r) const {
        draw_tip_box(ui, img, item_tooltip(hero.data(), it, hero), r.x + 92, r.y + 16, kA, false);
    }
};

}  // namespace

RectF master_step(int i) {
    return RectF{16 + 88.0f * float(i), 212, 64, 64};
}
RectF master_slot(int i) {
    return RectF{16 + 105.0f * float(i), 92, 89, 88};
}

// 0x6D1180: the wizard (317) and the orc champion (84) have their own pictures, others their dialogue's portrait.
int master_portrait(int creature_type) {
    if (creature_type == 317) return 833;
    if (creature_type == 84) return 896;
    return merchant_portrait(creature_type);
}

bool MasterWindow::over(const UiScale& us, const RectF& r) const {
    return mouse_x_ >= 0 && mouse_y_ >= 0 && panel_contains(us, Panel::Merchant, r, mouse_x_, mouse_y_);
}

MasterFrame MasterWindow::before_hud(Ui& ui, HudInput& in, const MasterScene& scene) {
    Hud& hud = scene.hud;
    interact::Interaction& interaction = scene.interaction;
    game::HeroCharacter& hero = scene.hero;
    MasterFrame out;
    hud_ = &hud;
    mouse_x_ = in.mouse_x;
    mouse_y_ = in.mouse_y;
    if (!interaction.mastering()) {
        open_ = false;
        hud.set_master_open(false);
        return out;
    }
    hero.refresh();
    measure_tabs(ui, hero.data());
    const interact::MasterState& s = interaction.master();
    if (!open_ || s.serial != seen_) {
        open_ = true;
        seen_ = s.serial;
        page_ = 0;
        hud.set_inventory_open(interaction.mastering(), &hero);
        hud.set_page(2);
        out.sounds = {kSoundMaster, kSoundPage};
    } else if (!hud.inventory_open()) {
        interaction.end_master();
        open_ = false;
        hud.set_master_open(false);
        return out;
    }
    hud.set_master_open(true);

    const UiScale& us = ui.scale();
    if (!over(us, kMasterWindow)) return out;
    out.over_ui = true;
    out.click_used = in.left_pressed || in.right_pressed;
    if (!out.click_used) return out;

    int tab = -1;
    for (int i = 0; i < 2; ++i)
        if (over(us, tab_rect(i))) tab = i;
    if (tab >= 0) {
        if (in.left_pressed && tab != page_) {
            page_ = tab;
            hud.set_page(tab ? 0 : 2);  // the exchange shows the backpack, the combos their page
            out.sounds = {kSoundMaster, tab ? kSoundInventory : kSoundPage};
        }
    } else if (page_ == 0) {
        press_combo(us, in, scene, out);
    } else {
        press_exchange(us, in, scene, out);
    }
    in.left_pressed = in.right_pressed = false;
    return out;
}

// 0x6D26D0: a combo from the pointer into the frame (and back), arts into the steps, the button.
void MasterWindow::press_combo(const UiScale& us, const HudInput& in, const MasterScene& scene, MasterFrame& out) {
    Hud& hud = scene.hud;
    game::HeroCharacter& hero = scene.hero;
    game::ComboBench& b = scene.interaction.master().combo;
    if (over(us, kMasterSymbol)) {
        if (hud.held_combo() >= 0) {
            game::combo_load(hero, b, hud.held_combo());
            hud.set_held_combo(-1);
            hud.set_page(1);  // the arts to put into the steps
            out.sounds.push_back(kSoundPage);
        } else if (b.combo >= 0 && pointer_free(hud, hero)) {
            hud.set_held_combo(b.combo);
            b = game::ComboBench();
        }
        return;
    }
    if (b.combo < 0) return;
    for (size_t k = 0; k < b.steps.size(); ++k) {
        if (!over(us, master_step(int(k)))) continue;
        press_step(b.steps[k], in, hud, hero);
        return;
    }
    if (over(us, kMasterButton) && pointer_free(hud, hero) && game::combo_make(hero, b)) {
        hud.set_page(2);
        out.sounds = {kSoundGold, kSoundPage};
        out.message = "Combo made";
    }
}

bool MasterWindow::press_rune_slot(const UiScale& us, const MasterScene& scene) {
    game::RuneExchange& x = scene.interaction.master().exchange;
    game::HeroInventory& inv = scene.hero.inventory();
    const bool arts_free = !scene.hud.held_art() && scene.hud.held_combo() < 0;
    for (int i = 0; i < game::kExchangeSlots; ++i) {
        if (!over(us, master_slot(i))) continue;
        std::optional<game::InventoryItem>& slot = x.slots[size_t(i)];
        const game::InventoryItem* held = inv.held_item();
        if (!arts_free || (held && held->category != rules::cat::Rune)) return true;  // the original loses such an item
        game::InventoryItem rune;
        const bool put = held && inv.remove(inv.held(), &rune);
        if (slot) {
            inv.hold_item(*slot);
            slot.reset();
        }
        if (put) slot = rune;
        return true;
    }
    return false;
}

// 0x6D5760: runes into the slots, the arrows, the result, the button.
void MasterWindow::press_exchange(const UiScale& us, const HudInput& in, const MasterScene& scene, MasterFrame& out) {
    if (press_rune_slot(us, scene)) return;
    game::HeroCharacter& hero = scene.hero;
    game::RuneExchange& x = scene.interaction.master().exchange;
    game::HeroInventory& inv = hero.inventory();
    const int step = over(us, kMasterArrowLeft) ? -1 : (over(us, kMasterArrowRight) ? 1 : 0);
    if (step && x.count() == game::kExchangeSlots && !x.made) {
        game::exchange_turn(hero.data(), hero.hero_class(), x, step);
    } else if (over(us, kMasterResult)) {
        if (!x.made || !pointer_free(scene.hud, hero)) return;
        const bool taken = in.left_pressed ? inv.hold_item(*x.made) != 0 : inv.add_item(*x.made) != 0;
        if (taken) x.made.reset();
    } else if (over(us, kMasterButton) && game::exchange_make(hero, x, scene.interaction.master().random)) {
        out.sounds.push_back(kSoundGold);
        out.message = "Runes exchanged";
    }
}

// ---- Drawing -------------------------------------------------------------------------------------------------------

void MasterWindow::draw(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero) {
    if (!open_ || !interaction.mastering() || !ui.renderer() || !images_ || !hud_) return;
    const HudImages& img = *images_;
    const GameData& gd = hero.data();
    ui.renderer()->set_filter(TextureFilter::Linear);
    for (const RectF& r : {RectF{0, 50, 512, 292}, RectF{512, 16, 128, 324}}) {
        fill_rect(ui, r, kA, 0x9f000000u);
        draw_bar_v(ui, img, RectF{r.x, r.y, 0, r.h}, kA);
        draw_bar_v(ui, img, RectF{r.x + r.w, r.y, 0, r.h}, kA);
        draw_bar_h(ui, img, RectF{r.x - kBarThick * 0.5f, r.y, r.w + kBarThick, 0}, kA);
        draw_bar_h(ui, img, RectF{r.x - kBarThick * 0.5f, r.y + r.h, r.w + kBarThick, 0}, kA);
    }
    draw_piece(ui, img, master_portrait(interaction.master().creature_type), RectF{524, 26, 96, 128}, kA);
    centred(ui, res_text(gd, 1198), {576, 208}, kTitle);
    for (int i = 0; i < 2; ++i)
        draw_tab(ui, img, tab_rect(i),
                 Tab{tab_label(gd, i), font1(i == page_ ? kYellowish : 0xffb0b0b0u), i == page_, kA});
    if (page_ == 0)
        draw_combo(ui, *hud_, interaction, hero);
    else
        draw_exchange(ui, interaction, hero);
}

void MasterWindow::draw_combo(Ui& ui, const Hud& hud, const interact::Interaction& interaction,
                              game::HeroCharacter& hero) {
    const HudImages& img = *images_;
    const GameData& gd = hero.data();
    const game::ComboBench& b = interaction.master().combo;
    ui.text(gd.texts.text_by_name("UI_COMBO_MAKE"), font1(kYellowish), 16, 80, TextAlign::Left, 1.0f, kA);
    draw_piece(ui, img, hud.held_combo() >= 0 ? 247 : 246, kMasterSymbol, kA);
    if (b.combo >= 0) {
        draw_whole(ui, img.atlas(combo_symbol(b.combo)), RectF{27, 103, 64, 64});
        const std::string gold = res_text(gd, 1082);
        int line = 0, arts = 0;
        for (size_t k = 0; k < b.steps.size(); ++k) {
            const RectF r = master_step(int(k));
            draw_piece(ui, img, 202, r, kA);
            if (k + 1 < b.steps.size()) draw_piece(ui, img, 251, RectF{88 + 88.0f * float(k), 236, 0, 0}, kA);
            const game::ComboStep& step = b.steps[k];
            if (!step.art) continue;
            ++arts;
            draw_piece(ui, img, art_page_images(step.art).vivid, r, kA);
            ui.text(res_text(gd, uint32_t(game::art_name_text(step.art))) + " - " + res_text(gd, 1070) + " " +
                        std::to_string(step.level),
                    font1(), 146, 111 + 24.0f * float(line++), TextAlign::Left, 1.0f, kA);
            if (step.art == b.loaded[k].art && step.level == b.loaded[k].level) continue;
            centred(ui, std::to_string(100 * step.level), {r.x + 30, 294});
            centred(ui, gold, {r.x + 30, 310});
        }
        if (const uint32_t price = game::combo_price(b)) {
            const uint32_t color = price <= hero.inventory().gold() ? kYellowish : kDear;
            centred(ui, std::to_string(price), {461, 294}, color);
            centred(ui, gold, {461, 310}, color);
        }
        if (arts > 1) centred(ui, "x" + std::to_string(arts), {386, 298});
    }
    draw_piece(ui, img, game::combo_can_press(hero, b) ? 253 : 255, kMasterButton, kA);
}

void MasterWindow::draw_exchange(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero) {
    const HudImages& img = *images_;
    const GameData& gd = hero.data();
    const game::RuneExchange& x = interaction.master().exchange;
    ui.text(res_text(gd, 9970), font1(), 16, 80, TextAlign::Left, 1.0f, kA);
    int budget = 8;
    auto rune = [&](const game::InventoryItem& it, const RectF& r) {
        draw_item_picture(ui, pictures_, it.type, it.size.width, it.size.height,
                          RectF{r.x + 12, r.y + 12, r.w - 24, r.h - 24}, kA, &budget);
    };
    for (int i = 0; i < game::kExchangeSlots; ++i) {
        const auto& slot = x.slots[size_t(i)];
        draw_piece(ui, img, slot ? 246 : 247, master_slot(i), kA);
        if (slot) rune(*slot, master_slot(i));
    }
    draw_piece(ui, img, 246, kMasterResult, kA);
    if (x.made) {
        rune(*x.made, kMasterResult);
    } else if (x.count() == game::kExchangeSlots) {
        draw_piece(ui, img, 357, kMasterArrowLeft, kA);
        draw_piece(ui, img, 358, kMasterArrowRight, kA);
        if (const uint32_t t = game::exchange_choice(gd, hero.hero_class(), x))
            rune(game::make_inventory_item(gd, t), kMasterResult);
    }
    draw_piece(ui, img, game::exchange_can(hero, x) ? 253 : 255, kMasterButton, kA);
    if (const uint32_t price = game::exchange_price(gd, x)) {
        const uint32_t color = price <= hero.inventory().gold() ? kYellowish : kDear;
        centred(ui, res_text(gd, 1082), {360, 245}, color);
        centred(ui, std::to_string(price), {360, 264}, color);
    }
}

void MasterWindow::draw_overlay(Ui& ui, const Hud& hud, const interact::Interaction& interaction,
                                game::HeroCharacter& hero) {
    if (!open_ || !interaction.mastering() || !ui.renderer() || !images_ || !pointer_free(hud, hero)) return;
    if (page_ == 0)
        combo_hints(ui, interaction, hero);
    else
        exchange_hints(ui, interaction, hero);
}

void MasterWindow::combo_hints(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero) {
    const Tips tips{ui, *images_, hero};
    const UiScale& us = ui.scale();
    const game::ComboBench& b = interaction.master().combo;
    if (b.combo < 0 && over(us, kMasterSymbol)) tips.text({9936, 32, 80}, kMasterSymbol);
    for (size_t k = 0; b.combo >= 0 && k < b.steps.size(); ++k)
        if (!b.steps[k].art && over(us, master_step(int(k)))) tips.text({9938, 32, 80}, master_step(int(k)));
    if (over(us, kMasterButton)) tips.text({9939, 32, 80}, kMasterButton);
}

void MasterWindow::exchange_hints(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero) {
    const Tips tips{ui, *images_, hero};
    const UiScale& us = ui.scale();
    const game::RuneExchange& x = interaction.master().exchange;
    for (int i = 0; i < game::kExchangeSlots; ++i) {
        if (!over(us, master_slot(i))) continue;
        if (x.slots[size_t(i)])
            tips.item(*x.slots[size_t(i)], master_slot(i));
        else
            tips.text({9974, 256, 108}, master_slot(i));
    }
    if (over(us, kMasterButton)) tips.text({9975, 256, 108}, kMasterButton);
    if (over(us, kMasterResult)) {
        if (x.made)
            tips.item(*x.made, kMasterResult);
        else
            tips.text({9976, 256, 108}, kMasterResult);
    }
}

bool MasterWindow::target(const std::string& name, const UiScale& us, float& sx, float& sy) {
    int a = 0;
    RectF r{};
    if (name == "master:symbol")
        r = kMasterSymbol;
    else if (name == "master:button")
        r = kMasterButton;
    else if (name == "master:result")
        r = kMasterResult;
    else if (name == "master:left")
        r = kMasterArrowLeft;
    else if (name == "master:right")
        r = kMasterArrowRight;
    else if (std::sscanf(name.c_str(), "master:tab:%d", &a) == 1 && a >= 0 && a < 2)
        r = RectF{tabs().left[a] + 16, 8, 96, 43};
    else if (std::sscanf(name.c_str(), "master:step:%d", &a) == 1 && a >= 0 && a < 4)
        r = master_step(a);
    else if (std::sscanf(name.c_str(), "master:slot:%d", &a) == 1 && a >= 0 && a < game::kExchangeSlots)
        r = master_slot(a);
    else
        return false;
    panel_center(us, Panel::Merchant, r, sx, sy);
    return true;
}

}  // namespace sacred::hud
