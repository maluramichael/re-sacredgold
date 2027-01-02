// Reiter des Inventars (Rucksack, Kampfkünste, Kombos), Sortierknopf und Kunstseite: docs/module-hud.md "Reiter des
// Inventars". Der Rucksack selbst steht in hud.cpp.
#include <algorithm>
#include <cmath>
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
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred::hud {
namespace {

constexpr Anchor kBagAnchor = Anchor::BottomLeft;
constexpr uint32_t kYellowish = 0xffffff80u;
constexpr int kImageFrame = 174, kImageSort = 71, kImageSortAlt = 73;
constexpr float kBackgroundX[3] = {0, 256, 512};
// Linke Kanten und Breiten der Reiter, wie zuletzt gerechnet (tab_rect): das Testskript braucht sie ohne Ui
// (page_target, Hud::over_pages).
struct TabGeometry {
    float left[3] = {0, 128, 256};
    float width[3] = {128, 128, 128};
};
TabGeometry& tab_geometry() {
    static TabGeometry g;
    return g;
}

TextStyle font1(uint32_t color = 0xffffffffu) {
    TextStyle s = style_font1();
    s.color = color;
    return s;
}

}  // namespace

RectF Hud::tab_rect(Ui& ui, const game::HeroCharacter& hero, int t) {
    // Breite je Reiter wie das Original: Text plus 44, mindestens 128 (inventory.md §2).
    float tx = 0, tw = 128;
    for (int i = 0; i <= t; ++i) {
        tab_geometry().left[i] = tx;
        tw = std::max(128.0f, ui.text_width(res_text(hero.data(), uint32_t(1155 + i)), font1()) + 44);
        tab_geometry().width[i] = tw;
        if (i < t) tx += tw;
    }
    return RectF{tx, kBackpackWindow.y - 36, tw, 43};
}

bool Hud::over_pages(const UiScale& us, float sx, float sy) const {
    if (!inventory_) return false;
    for (int t = 0; t < 3; ++t)
        if (panel_contains(us, Panel::Backpack,
                           RectF{tab_geometry().left[t], kBackpackWindow.y - 36, tab_geometry().width[t], 43}, sx, sy))
            return true;
    return panel_contains(us, Panel::Backpack, kSortButton, sx, sy);
}

bool Hud::over_bar(const UiScale& us, float sx, float sy) const {
    bool over = panel_contains(us, Panel::Bar, bar_mouse_area(bar_slots_), sx, sy) ||
                panel_contains(us, Panel::Column, kRing, sx, sy);
    for (int k = 0; k < 5; ++k) over = over || panel_contains(us, Panel::Bar, potion_slot(k), sx, sy);
    return over;
}

// F1 to F6 (0x6C1F30): over a learned art of the open arts page the key is bound to it, else the bound art goes into
// the chosen slot. With the page closed the original only reads F1 to F4.
void Hud::frame_art_key(Ui& ui, const HudInput& in, game::HeroCharacter& hero) const {
    if (in.art_key < 1 || in.art_key > 6) return;
    const int key = in.art_key - 1;
    const bool page_open = inventory_ && page_ == kPageArts;
    if (page_open) {
        float vx = 0, vy = 0;
        to_panel(ui.scale(), Panel::Backpack, in.mouse_x, in.mouse_y, vx, vy);
        const std::vector<ArtSpot> spots = art_page_spots(hero.hero_class(), night_);
        const ArtSpot* spot = art_spot_at(spots, vx - kBackpackWindow.x, vy - kBackpackWindow.y);
        if (spot && game::find_art(hero, spot->id)) {
            game::bind_art_key(hero, key, spot->id);
            return;
        }
    }
    constexpr int kKeysWithoutPage = 4;
    const uint16_t id = hero.art_bar().keys[key];
    if (id && (page_open || key < kKeysWithoutPage) && !game::art_refused(hero.hero_class(), id, night_))
        game::put_art_in_slot(hero, hero.art_bar().selected, id);
}

bool Hud::frame_pages(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out) {
    if (!inventory_ || in.mouse_x < 0 || in.mouse_y < 0) return false;
    const UiScale& us = ui.scale();
    const bool press = in.left_pressed || in.right_pressed;
    auto over = [&](const RectF& r) { return panel_contains(us, Panel::Backpack, r, in.mouse_x, in.mouse_y); };

    for (int t = 0; t < 3; ++t) {
        if (!over(tab_rect(ui, hero, t))) continue;
        if (in.left_pressed && page_ != t) {
            page_ = t;
            held_art_ = 0;
            held_combo_ = -1;
            out.sounds.push_back(kSoundClick);
        }
        return press;
    }
    if (page_ == 0) return frame_sort(ui, in, hero, out);
    if (!over(kBackpackWindow)) return false;
    if (page_ == kPageCombos) return frame_combos_page(ui, in, hero);
    return frame_arts_page(ui, in, hero, out);
}

bool Hud::frame_sort(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out) {
    if (!panel_contains(ui.scale(), Panel::Backpack, kSortButton, in.mouse_x, in.mouse_y)) return false;
    tip_text_ = hero.data().texts.text_by_name("UI_TOOLTIP_AUTOSORT");
    tip_x_ = kSortButton.x + 90;
    tip_y_ = kSortButton.y - 20;
    tip_anchor_ = kBagAnchor;
    if (in.left_pressed && !hero.inventory().held()) {
        out.message =
            hero.inventory().sort_backpack(sort_rows_) ? "Rucksack sortiert" : "Rucksack sortieren: kein Platz";
        sort_rows_ = !sort_rows_;
        out.sounds.push_back(kSoundClick);
    }
    return in.left_pressed || in.right_pressed;
}

// Kunstseite: Linksklick nimmt eine Kunst an den Zeiger oder lässt sie los, Rechtsklick legt sie in den gewählten
// Platz.
bool Hud::frame_arts_page(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out) {
    float vx = 0, vy = 0;
    to_panel(ui.scale(), Panel::Backpack, in.mouse_x, in.mouse_y, vx, vy);
    const std::vector<ArtSpot> spots = art_page_spots(hero.hero_class(), night_);
    const ArtSpot* spot = art_spot_at(spots, vx - kBackpackWindow.x, vy - kBackpackWindow.y);
    const HeroArt* art = spot ? game::find_art(hero, spot->id) : nullptr;
    if (spot) {
        tip_text_ = hero.data().texts.text_by_name(std::to_string(game::art_name_text(spot->id)));
        tip_x_ = kBackpackWindow.x + spot->x + 70;
        tip_y_ = kBackpackWindow.y + spot->y + 32;
        tip_anchor_ = kBagAnchor;
    }
    if (in.left_pressed) {
        if (held_art_)
            held_art_ = 0;
        else if (art && !hero.inventory().held() &&
                 (master_open_ || !game::art_refused(hero.hero_class(), spot->id, night_)))
            held_art_ = spot->id;
        else if (art && !hero.inventory().held())
            out.message = "Kunst nur zur anderen Tageszeit";
    } else if (in.right_pressed && art && !held_art_) {
        if (game::art_refused(hero.hero_class(), spot->id, night_))
            out.message = "Kunst nur zur anderen Tageszeit";
        else
            game::put_art_in_slot(hero, hero.art_bar().selected, spot->id);
    }
    return in.left_pressed || in.right_pressed;
}

void Hud::draw_tabs(Ui& ui, game::HeroCharacter& hero) {
    for (int t = 0; t < 3; ++t) {
        const std::string label = res_text(hero.data(), uint32_t(1155 + t));
        draw_tab(ui, *images_, tab_rect(ui, hero, t),
                 Tab{label, font1(t == page_ ? kYellowish : 0xffb0b0b0u), t == page_, kBagAnchor});
    }
}

void Hud::draw_arts_page(Ui& ui, game::HeroCharacter& hero) {
    const HudImages& img = *images_;
    const int cls = hero.hero_class();
    const int bg = art_page_background(cls);
    if (bg)
        for (int i = 0; i < 3; ++i)
            draw_piece(ui, img, bg + i, RectF{kBackpackWindow.x + kBackgroundX[i], kBackpackWindow.y, 0, 0}, kBagAnchor,
                       art_page_tint(cls));
    for (const ArtSpot& s : art_page_spots(cls, night_)) {
        const RectF r{kBackpackWindow.x + s.x, kBackpackWindow.y + s.y, kArtIcon, kArtIcon};
        const ArtImages ai = art_page_images(s.id);
        const bool known = game::find_art(hero, s.id) != nullptr;
        const bool usable = known && (master_open_ || !game::art_refused(cls, s.id, night_));
        const int piece = usable ? ai.vivid : ai.grey;
        if (piece) draw_piece(ui, img, piece, r, kBagAnchor);
        draw_piece(ui, img, kImageFrame, r, kBagAnchor);
        const auto& keys = hero.art_bar().keys;
        const auto* const bound = std::find(std::begin(keys), std::end(keys), s.id);
        if (bound != std::end(keys))
            ui.text("F" + std::to_string(bound - std::begin(keys) + 1), font1(kYellowish), r.x + 6, r.y + 20,
                    TextAlign::Left, 1.0f, kBagAnchor);
    }
}

RectF page_target(const std::string& name, int hero_class) {
    int a = 0;
    if (std::sscanf(name.c_str(), "tab:%d", &a) == 1 && a >= 0 && a <= 2)
        return RectF{tab_geometry().left[a] + 16, kBackpackWindow.y - 36, 96, 43};
    if (name == "sort") return kSortButton;
    if (std::sscanf(name.c_str(), "combo:%d", &a) == 1) return a >= 0 && a < 4 ? combo_control(a) : RectF{};
    if (std::sscanf(name.c_str(), "spot:%d", &a) != 1) return RectF{};
    for (const bool night : {false, true})
        for (const ArtSpot& s : art_page_spots(hero_class, night))
            if (s.id == a) return RectF{kBackpackWindow.x + s.x, kBackpackWindow.y + s.y, kArtIcon, kArtIcon};
    return RectF{};
}

void Hud::draw_sort_button(Ui& ui) {
    draw_piece(ui, *images_, sort_rows_ ? kImageSort : kImageSortAlt, kSortButton, kBagAnchor);
}

}  // namespace sacred::hud
