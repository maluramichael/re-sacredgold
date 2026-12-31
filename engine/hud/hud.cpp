#include "hud/hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game/arts.h"
#include "game/hero_character.h"
#include "gamedata/gamedata.h"
#include "gfx/renderer.h"
#include "hud/arts_page.h"
#include "hud/hud_images.h"
#include "hud/hud_layout.h"
#include "hud/hud_text.h"
#include "hud/item_pictures.h"
#include "rules/balance.h"
#include "rules/item_rules.h"
#include "ui/ui.h"
#include "ui/widgets.h"

namespace sacred::hud {
namespace {

const Anchor kBarA = Anchor::Bottom;
const Anchor kColA = Anchor::TopRight;
const Anchor kBagA = Anchor::BottomLeft;
const Anchor kEqA = Anchor::TopRight;  // wie panel_anchor(Panel::Equipment): Spalte unter der Statistik
const Anchor kStA = Anchor::TopRight;

// Rechteck des Rasters (20 x 8 Zellen ab 0, 392).
const RectF kGridRect{kGridX, kGridY, kCell * 20, kCell * 8};
// Kopfleiste des Statistikfensters (9, 49) 203 x 21 im Fenster (character.md).
const RectF kStatsHeader{kStatsWindow.x + 9, 49, 203, 21};

// Tönungen der Zellen (inventory.md "Drawing it"), Alpha 0x40.
constexpr uint32_t kTintItem = 0x403d59abu, kTintFree = 0x403d9140u, kTintSwap = 0x4091219eu, kTintBad = 0x40ff0000u;
// Rahmen der Ausrüstung (inventory.md §4): weiß, grün (passt), rot (passt nicht), Alpha 0xAF.
constexpr uint32_t kSlotWhite = 0xafffffffu, kSlotGreen = 0xaf00ff00u, kSlotRed = 0xafff0000u;
constexpr uint32_t kYellowish = 0xffffff80u, kStatsGreen = 0xff00ef00u, kBlue = 0xff41a4ffu, kSepColor = 0xffac8a67u,
                   kTomato = 0xffff6347u;

// Dunkler Grund der Fenster (Alpha 0xB4) und der Rahmen um ein Fenster: vier Leisten, deren Mitte auf den Kanten
// des Fensters liegt, die waagerechten reichen über die senkrechten hinaus und decken so die Ecken.
constexpr uint32_t kGroundColor = 0xb4140f0au;
void draw_window_frame(Ui& ui, const HudImages& img, const RectF& w, Anchor a) {
    const float half = kBarThick * 0.5f;
    draw_bar_v(ui, img, RectF{w.x, w.y, 0, w.h}, a);
    draw_bar_v(ui, img, RectF{w.x + w.w, w.y, 0, w.h}, a);
    draw_bar_h(ui, img, RectF{w.x - half, w.y, w.w + kBarThick, 0}, a);
    draw_bar_h(ui, img, RectF{w.x - half, w.y + w.h, w.w + kBarThick, 0}, a);
}

// Rahmen des Rucksacks im Original (inventory.md §2, Lage der Stücke vereinfacht): Kanten oben und unten, rechte Seite.
void draw_original_backpack_frame(Ui& ui, const HudImages& img) {
    static const int top[10] = {22, 23, 24, 25, 26, 22, 24, 23, 25, 27};
    static const int bottom[10] = {3, 15, 16, 17, 18, 19, 16, 18, 15, 13};
    for (int i = 0; i < 10; ++i) {
        const HudPiece* t = hud_piece(top[i]);
        const HudPiece* b = hud_piece(bottom[i]);
        if (t) draw_piece(ui, img, top[i], RectF{64.0f * float(i), kBackpackWindow.y + 6 - t->height(), 64, 0}, kBagA);
        if (b)
            draw_piece(ui, img, bottom[i], RectF{64.0f * float(i), kBackpackWindow.y + kBackpackWindow.h - 6, 64, 0},
                       kBagA);
    }
    float ry = kBackpackWindow.y + 4;
    static const int side[9] = {32, 28, 29, 30, 31, 28, 30, 29, 33};
    for (int i = 0; i < 9 && ry < kBackpackWindow.y + kBackpackWindow.h; ++i) {
        const HudPiece* p = hud_piece(side[i]);
        if (!p) continue;
        draw_piece(ui, img, side[i], RectF{641 - p->width() * 0.5f, ry, 0, 0}, kBagA);
        ry += p->height();
    }
}

TextStyle font1(uint32_t color = 0xffffffffu) {
    TextStyle s = style_font1();
    s.color = color;
    return s;
}

// Erster Trank der Gürtelart (1..5) im Raster, Zeile für Zeile (0x5DA8C0), 0 wenn keiner.
uint32_t potion_of_kind(const game::HeroInventory& inv, int kind) {
    const rules::InventoryGrid& g = inv.backpack();
    for (int y = 0; y < g.height(); ++y)
        for (int x = 0; x < g.width(); ++x) {
            const uint32_t id = g.at(x, y);
            if (!id) continue;
            const game::InventoryItem* it = inv.item(id);
            if (it && it->category == rules::cat::Potion && rules::belt_kind(it->type) == kind) return id;
        }
    return 0;
}

}  // namespace

uint32_t put_sound(uint8_t category) {
    switch (category) {
        case 6:
        case 18:
        case 19:
        case 21:
        case 23:
        case 24:
            return 7116;  // Stoff
        case 8:
            return 7007;  // Ring
        case 9:
            return 7019;  // Trank
        case 13:
            return 7115;  // Schild
        case 14:
            return 7114;  // Schlüssel
        case 16:
            return 7107;  // Buch
        case 17:
            return 7113;  // Helm
        case 20:
        case 28:
            return 7020;  // Amulett
        default:
            return 7005;  // Metall
    }
}

void Hud::set_inventory_open(bool on, game::HeroCharacter* hero) {
    inventory_ = on;
    stats_ = on;
    learning_ = false;  // das Fenster beginnt ohne Lernmodus (0x6A5FA0)
    page_ = 0;          // und beim Rucksack, eine Kunst am Zeiger wird losgelassen (arts.md "The spells page")
    held_art_ = 0;
    held_combo_ = -1;
    // Beim Schließen bleibt ein Gegenstand am Zeiger im Original (inventory.md §1); hier zurück in den Rucksack
    // (eigene Festlegung); ist der voll, bleibt er am Zeiger.
    if (!on && hero) hero->inventory().stow_held();
}

void Hud::drink(game::HeroCharacter& hero, int kind, HudFrame& out) {
    game::HeroInventory& inv = hero.inventory();
    const uint32_t id = potion_of_kind(inv, kind + 1);
    if (!id) {
        out.message = "kein Trank dieser Art";
        return;
    }
    const game::InventoryItem* it = inv.item(id);
    if (rules::is_combo_potion(it->type)) {
        // ponytail: every cocktail fills every combo (balance time / PotionDiv is at least 24 times the wait), so no
        // size is looked at.
        hero.refill_combos();
        inv.remove(id);
        out.sounds.push_back(kSoundDrink[id % 3]);
        out.sounds.push_back(kSoundUseItem);
        out.message = "Combos aufgefüllt";
        return;
    }
    const int size = rules::healing_potion_size(it->type);
    if (size < 0) {
        out.message = "Wirkung dieses Tranks fehlt noch";
        return;
    }
    const rules::Balance b(hero.data().balance);
    bool used = false;
    const int h = rules::drink_healing(b, static_cast<rules::PotionSize>(size), rules::Difficulty::Bronze,
                                       hero.health(), hero.max_health(), &used);
    if (!used) {
        out.message = "Leben schon voll";
        return;
    }
    hero.set_health(h);
    inv.remove(id);
    out.sounds.push_back(kSoundDrink[id % 3]);  // das Original würfelt rand() % 3
    out.sounds.push_back(kSoundUseItem);
    out.message = "Heiltrank getrunken: Leben " + std::to_string(h);
}

// Welche "+" zu sehen und anklickbar sind (0x6AA554..0x6AA594, Listen 0x6A8DF0, 0x6A9790): bei den Attributen die
// sechs, solange Attributpunkte warten; bei den Fertigkeiten jeder belegte Platz, solange Fertigkeitspunkte warten,
// und der erste freie, solange eine Wahl offen ist; im Lernmodus jede Fertigkeit zur Wahl. Abweichung: der freie
// Platz behält sein "+" auch ohne freie Punkte (docs/abweichungen.md).
bool Hud::plus_shown(const game::HeroCharacter& hero, int i) const {
    if (show_attributes_) return i < rules::kAttributes && hero.attribute_points() > 0;
    if (learning_) return i < int(hero.learnable_skills().size());
    const int held = int(hero.sheet().skills.size());
    if (i < held) return hero.skill_points() > 0;
    return i == held && !hero.learnable_skills().empty();
}

// Klick auf ein sichtbares "+" (0x6A6110).
void Hud::press_plus(game::HeroCharacter& hero, int i, HudFrame& out) {
    if (show_attributes_) {
        if (hero.spend_attribute(i)) out.message = "Attributpunkt auf Attribut " + std::to_string(i);
        return;
    }
    if (learning_) {
        const std::vector<int> open = hero.learnable_skills();
        if (i < int(open.size()) && hero.learn_skill(open[size_t(i)]))
            out.message = "Fertigkeit " + std::to_string(open[size_t(i)]) + " gelernt";
        learning_ = false;
        return;
    }
    if (i < int(hero.sheet().skills.size())) {
        const int id = hero.sheet().skills[size_t(i)].id;
        out.message = hero.raise_skill(i) ? "Fertigkeitspunkt auf Fertigkeit " + std::to_string(id)
                                          : "Fertigkeit schon auf der Heldenstufe";
        return;
    }
    learning_ = true;
}

namespace {

bool over_panel(const UiScale& us, const HudInput& in, Panel p, const RectF& r) {
    return in.mouse_x >= 0 && in.mouse_y >= 0 && panel_contains(us, p, r, in.mouse_x, in.mouse_y);
}

void report(HudFrame& out, const char* what, game::InventoryResult r) {
    out.message = std::string(what) + ": " + game::inventory_result_name(r);
}

// Ein Gegenstand kommt an seinen Platz: der Ton seiner Art (vor dem Zug gelesen).
void report_put(HudFrame& out, const char* what, uint8_t category, game::InventoryResult r) {
    report(out, what, r);
    if (r == game::InventoryResult::Ok) out.sounds.push_back(put_sound(category));
}

uint8_t item_category(const game::HeroInventory& inv, uint32_t item) {
    const game::InventoryItem* i = inv.item(item);
    return i ? uint8_t(i->category) : uint8_t(0);
}

uint8_t held_category(const game::HeroInventory& inv) {
    return inv.held_item() ? uint8_t(inv.held_item()->category) : uint8_t(0);
}

}  // namespace

HudFrame Hud::frame(Ui& ui, const HudInput& in, game::HeroCharacter& hero, double day_minutes) {
    HudFrame out;
    hero.refresh();
    mouse_x_ = in.mouse_x;
    mouse_y_ = in.mouse_y;
    const UiScale& us = ui.scale();
    const rules::RequirementInput who = hero.requirements();
    const int n = bar_slots(hero.level());
    frame_keys(in, hero, out);

    // Wo die Maus die Welt nicht erreicht.
    bar_slots_ = n;
    bool over_ui = over_bar_or_windows(ui, in, hero);
    // Der Schließknopf ragt über den rechten Rand des Fensters hinaus (898 + 34 gegen 656 + 256).
    const bool over_stats =
        stats_ && (over_panel(us, in, Panel::Stats, kStatsWindow) || over_panel(us, in, Panel::Stats, kStatsClose));
    over_ui = over_ui || over_stats;
    const bool over_points = !stats_ && hero.has_points() && over_panel(us, in, Panel::Column, kPointsPlus);
    over_ui = over_ui || over_points;
    out.over_ui = over_ui;

    tip_item_ = 0;
    tip_text_.clear();
    tip_lines_.clear();
    const bool press = in.left_pressed || in.right_pressed;
    bool used = frame_art_slots(ui, in, hero);

    // "+" neben der Bildnisspalte öffnet das Inventar (0x6E1BC0). Sonst Statistikfenster.
    if (over_points) {
        if (in.left_pressed) {
            set_inventory_open(true, &hero);
            opened_ = true;
        }
        used = press;
    } else if (over_stats) {
        if (in.left_pressed) click_stats(ui, in, hero, out);
        used = press;
    }
    if (!used && inventory_ && over_panel(us, in, Panel::Equipment, kEquipmentWindow)) {
        frame_equipment(ui, in, hero, who, out);
        used = press;
    }
    if (!used) used = frame_pages(ui, in, hero, out);
    if (!used && inventory_ && over_panel(us, in, Panel::Backpack, kBackpackWindow)) {
        if (page_ == 0 && over_panel(us, in, Panel::Backpack, kGridRect)) frame_backpack(ui, in, hero, who, out);
        used = press;
    }
    if (!used) used = frame_bar(ui, in, hero, who, out);
    if (!used) tip_column(ui, in, hero);
    // A click into the world with an item on the pointer throws it down (0x6176CE): the caller does it, throw_held.
    if (!over_ui && in.left_pressed && hero.inventory().held()) {
        out.drop_held = true;
        used = true;
    }
    out.click_used = used || (over_ui && press);
    hero.refresh();
    if (ui.renderer()) draw(ui, hero, day_minutes);
    return out;
}

void Hud::frame_keys(const HudInput& in, game::HeroCharacter& hero, HudFrame& out) {
    // Von Hand geöffnet (Taste, Knopf, "+"): der Ton des Fensters, im nächsten Bild; Händler und Truhe bringen ihren
    // mit.
    if (opened_) out.sounds.push_back(kSoundInventory);
    opened_ = false;
    if (in.key_inventory) {
        opened_ = !inventory_;
        set_inventory_open(!inventory_, &hero);
    }
    if (in.key_character) {
        stats_ = !stats_;
        learning_ = false;
    }
    if (in.key_escape && any_window_open()) {
        set_inventory_open(false, &hero);
        stats_ = false;
        out.escape_used = true;
    }
    if (in.key_potion) drink(hero, 0, out);
}

bool Hud::over_bar_or_windows(Ui& ui, const HudInput& in, game::HeroCharacter& hero) {
    const UiScale& us = ui.scale();
    bool over_ui = in.mouse_x >= 0 && in.mouse_y >= 0 && over_bar(us, in.mouse_x, in.mouse_y);
    game::fill_art_bar(hero);
    for (int i = 0; i < game::art_slot_count(hero); ++i)
        over_ui = over_ui || over_panel(us, in, Panel::Bar, art_slot(i));
    if (inventory_) {
        over_ui = over_ui || over_panel(us, in, Panel::Backpack, kBackpackWindow) ||
                  over_panel(us, in, Panel::Equipment, kEquipmentWindow) ||
                  over_panel(us, in, Panel::Backpack, kSortButton);
        for (int t = 0; t < 3; ++t) over_ui = over_ui || over_panel(us, in, Panel::Backpack, tab_rect(ui, hero, t));
    }
    return over_ui;
}

// Kunstplätze: links wählt, rechts legt die nächste bekannte Kunst darauf (eigene Festlegung). Tooltip: Name
// und Restzeit.
bool Hud::frame_art_slots(Ui& ui, const HudInput& in, game::HeroCharacter& hero) {
    const bool press = in.left_pressed || in.right_pressed;
    bool used = false;
    for (int i = 0; !used && i < game::art_slot_count(hero); ++i) {
        if (!over_panel(ui.scale(), in, Panel::Bar, art_slot(i))) continue;
        if (in.left_pressed && held_art_ && inventory_) {
            game::put_art_in_slot(hero, i, held_art_);
            held_art_ = 0;
        } else if (in.left_pressed && held_combo_ >= 0 && inventory_) {
            game::put_art_in_slot(hero, i, uint16_t(kComboId + held_combo_));
            held_combo_ = -1;
        } else if (in.left_pressed)
            hero.art_bar().selected = i;
        else if (in.right_pressed)
            game::cycle_art_slot(hero, i);
        if (const uint16_t id = hero.art_bar().ids[i]; game::is_combo_slot(id)) {
            tip_combo(hero, id - kComboId, art_slot(i));
        } else if (const HeroArt* a = game::find_art(hero, id)) {
            tip_text_ = hero.data().texts.text_by_name(std::to_string(game::art_name_text(a->id)));
            if (a->remaining > 0.01f) tip_text_ += " (" + std::to_string(int(std::ceil(a->remaining))) + " s)";
            tip_x_ = art_slot(i).x + 32;
            tip_y_ = art_slot(i).y - 20;
            tip_anchor_ = kBarA;
        }
        used = press;
    }
    return used;
}

void Hud::click_stats(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out) {
    const UiScale& us = ui.scale();
    if (over_panel(us, in, Panel::Stats, kStatsClose)) {
        set_inventory_open(false, &hero);
        stats_ = false;
    } else if (over_panel(us, in, Panel::Stats, kStatsHeader)) {
        show_attributes_ = !show_attributes_;
        learning_ = false;
    } else {
        for (int i = 0; i < kStatsPlusCount; ++i)
            if (over_panel(us, in, Panel::Stats, stats_plus(i)) && plus_shown(hero, i)) {
                press_plus(hero, i, out);
                break;
            }
    }
}

void Hud::frame_equipment(Ui& ui, const HudInput& in, game::HeroCharacter& hero, const rules::RequirementInput& who,
                          HudFrame& out) {
    game::HeroInventory& inv = hero.inventory();
    const int cls = hero.hero_class();
    for (int s = 0; s < 18; ++s) {
        const RectF r = equip_slot(cls, s);
        if (r.w <= 0 || !over_panel(ui.scale(), in, Panel::Equipment, r)) continue;
        const uint32_t id = inv.equipped(s);
        if (id && !inv.held()) {
            tip_item_ = id;
            tip_x_ = r.x + r.w + 8;
            tip_y_ = r.y;
            tip_anchor_ = kEqA;
        } else if (!id && !inv.held()) {
            tip_text_ = hero.data().texts.text_by_name(equip_slot_text(s));
            tip_x_ = r.x;
            tip_y_ = r.y;
            tip_anchor_ = kEqA;
        }
        if (in.left_pressed) {
            if (inv.held()) {
                const uint8_t cat = held_category(inv);
                report_put(out, "anlegen", cat, inv.equip_held(s, who));
            } else if (id)
                report(out, "abnehmen", inv.pick_up(id));
        } else if (in.right_pressed && id && !inv.held()) {
            const uint8_t cat = item_category(inv, id);
            report_put(out, "in den Rucksack", cat, inv.unequip_to_backpack(s));
        }
        return;
    }
}

void Hud::frame_backpack(Ui& ui, const HudInput& in, game::HeroCharacter& hero, const rules::RequirementInput& who,
                         HudFrame& out) {
    game::HeroInventory& inv = hero.inventory();
    float vx = 0, vy = 0;
    to_panel(ui.scale(), Panel::Backpack, in.mouse_x, in.mouse_y, vx, vy);
    int cx = -1, cy = -1;
    if (const game::InventoryItem* h = inv.held_item()) {
        // Zelle unter dem Zeiger weniger dem Versatz des gehaltenen Gegenstands (0x655810).
        const float ox = vx - held_offset(h->size.width), oy = vy - held_offset(h->size.height);
        cx = int(std::floor((ox - kGridX) / kCell));
        cy = int(std::floor((oy - kGridY) / kCell));
        if (in.left_pressed) {
            const uint8_t cat = held_category(inv);
            report_put(out, "ablegen", cat, inv.drop_at(cx, cy));
        }
        return;
    }
    if (!grid_cell_at(vx, vy, cx, cy)) return;
    const uint32_t id = inv.at_cell(cx, cy);
    if (!id) return;
    const rules::GridItem* g = inv.backpack().find(id);
    tip_item_ = id;
    tip_x_ = kGridX + kCell * float(g->x + g->size.width) + 16;
    tip_y_ = kGridY + kCell * float(g->y) + 16;
    tip_anchor_ = kBagA;
    if (in.left_pressed)
        report(out, "aufnehmen", inv.pick_up(id));
    else if (in.right_pressed && inv.item(id)->category == rules::cat::Rune) {
        if (hero.read_rune(id)) tip_item_ = 0;
    } else if (in.right_pressed) {
        const uint8_t cat = item_category(inv, id);
        report_put(out, "anlegen", cat, inv.equip_from_backpack(id, who));
    }
}

bool Hud::frame_bar(Ui& ui, const HudInput& in, game::HeroCharacter& hero, const rules::RequirementInput& who,
                    HudFrame& out) {
    bool used = frame_bar_buttons(ui, in, hero, out);
    if (frame_weapon_set(ui, in, hero, who, out)) used = true;
    if (frame_belt(ui, in, hero, out)) used = true;
    return used;
}

bool Hud::frame_bar_buttons(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out) {
    bool used = false;
    for (int b = 0; b < int(BarButton::Count); ++b) {
        const RectF r = bar_button(BarButton(b));
        if (!over_panel(ui.scale(), in, Panel::Bar, r)) continue;
        tip_text_ = res_text(hero.data(), bar_button_text(BarButton(b)));
        tip_x_ = r.x + r.w * 0.5f;
        tip_y_ = r.y - 20;
        tip_anchor_ = kBarA;
        if (!in.left_pressed) continue;
        used = true;
        out.sounds.push_back(kSoundClick);
        switch (BarButton(b)) {
            case BarButton::Inventory:
                opened_ = !inventory_;
                set_inventory_open(!inventory_, &hero);
                break;
            case BarButton::Options:
                out.open_options = true;
                break;
            case BarButton::Book:
                break;  // QuestBookWindow::before_hud nimmt den Klick vorher
            case BarButton::Map:
                break;  // WorldMapWindow::before_hud ebenso
            default:
                out.message = "Fenster fehlt noch (Einsammeln)";
                break;
        }
    }
    return used;
}

// Waffensatz 1 (gewählt): hält die Hände 13 und 12.
bool Hud::frame_weapon_set(Ui& ui, const HudInput& in, game::HeroCharacter& hero, const rules::RequirementInput& who,
                           HudFrame& out) {
    const RectF ws = weapon_slot(0, bar_slots_);
    if (!over_panel(ui.scale(), in, Panel::Bar, ws)) return false;
    game::HeroInventory& inv = hero.inventory();
    const uint32_t right = inv.equipped(rules::kRightHand), left = inv.equipped(rules::kLeftHand);
    if (!inv.held() && (right || left)) {
        tip_item_ = right ? right : left;
        tip_x_ = ws.x + ws.w * 0.5f - 64;
        tip_y_ = ws.y - 128;
        tip_anchor_ = kBarA;
    }
    if (!in.left_pressed) return false;
    if (const game::InventoryItem* h = inv.held_item()) {
        const int slot = inv.slot_takes(rules::kRightHand, *h) ? rules::kRightHand : rules::kLeftHand;
        report(out, "in den Waffensatz", inv.equip_held(slot, who));
        out.sounds.push_back(kSoundWeaponSet);
    } else if (inventory_ && (right || left)) {
        report(out, "aus dem Waffensatz", inv.pick_up(right ? right : left));
        out.sounds.push_back(kSoundWeaponSet);
    }
    return true;
}

bool Hud::frame_belt(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out) {
    game::HeroInventory& inv = hero.inventory();
    bool used = false;
    for (int k = 0; k < 5; ++k) {
        const RectF r = potion_slot(k);
        if (!over_panel(ui.scale(), in, Panel::Bar, r)) continue;
        const uint32_t id = potion_of_kind(inv, k + 1);
        if (id && !inv.held()) {
            tip_item_ = id;
            tip_x_ = r.x + r.w + 4;
            tip_y_ = r.y - 120;
            tip_anchor_ = kBarA;
        }
        if (in.left_pressed) {
            used = true;
            drink(hero, k, out);
        }
    }
    return used;
}

// Bildnisspalte: Leben und Erfahrung (Texte 9960, 9961 mit den Zahlen, interface.md).
void Hud::tip_column(Ui& ui, const HudInput& in, game::HeroCharacter& hero) {
    if (over_panel(ui.scale(), in, Panel::Column, kExpFrame)) {
        tip_text_ = res_text(hero.data(), 9961) + ": " + std::to_string(hero.experience()) + "/" +
                    std::to_string(rules::experience_for_level(hero.level()));
        tip_x_ = kExpFrame.x - 24;
        tip_y_ = kExpFrame.y;
        tip_anchor_ = kColA;
    } else if (over_panel(ui.scale(), in, Panel::Column, kRing)) {
        tip_text_ = res_text(hero.data(), 9960) + ": " + std::to_string(hero.health()) + "/" +
                    std::to_string(hero.max_health());
        tip_x_ = kRing.x - 64;
        tip_y_ = kRing.y + 40;
        tip_anchor_ = kColA;
    }
}

void Hud::draw(Ui& ui, game::HeroCharacter& hero, double day_minutes) {
    if (!ui.renderer() || !images_) return;
    picture_budget_ = 8;
    draw_bar(ui, hero, day_minutes);
    draw_column(ui, hero);
    if (inventory_) {
        draw_backpack(ui, hero);
        draw_equipment(ui, hero);
    }
    if (stats_) draw_stats(ui, hero);
    draw_tooltip(ui, hero);
}

void Hud::draw_item(Ui& ui, uint32_t type, int cw, int ch, const RectF& dst, Anchor a, uint32_t tint) {
    draw_item_picture(ui, pictures_, type, cw, ch, dst, a, &picture_budget_, tint);
}

void draw_item_picture(Ui& ui, ItemPictures* pictures, uint32_t type, int cw, int ch, const RectF& dst, Anchor a,
                       int* budget, uint32_t tint) {
    if (!pictures || !ui.renderer()) return;
    const float s = ui.scale().scale;
    const TextureId tex = pictures->get(*ui.renderer(), type, cw, ch, kCell * s, budget);
    if (!tex) return;
    // In dst einpassen, Seitenverhältnis der Zellen gehalten, mittig.
    const float k = std::min(dst.w / (kCell * float(cw)), dst.h / (kCell * float(ch)));
    const float w = kCell * float(cw) * k, h = kCell * float(ch) * k;
    const RectF r{dst.x + (dst.w - w) * 0.5f, dst.y + (dst.h - h) * 0.5f, w, h};
    int tw = 0, th = 0;
    ui.renderer()->texture_size(tex, tw, th);
    ui.renderer()->draw_sprite(tex, RectI{0, 0, tw, th}, ui.scale().place(r, a), tint, BlendMode::Alpha);
}

void Hud::draw_slot_item(Ui& ui, const game::HeroCharacter& hero, uint32_t type, const RectF& slot, float shift) {
    if (!pictures_ || !ui.renderer()) return;
    const float s = ui.scale().scale;
    const TextureId tex = pictures_->slot(*ui.renderer(), type, s, &picture_budget_);
    if (!tex) return;
    // Ursprung des Modells (0x434480): Ecke des Platzes plus Zellen mal 16 minus die Bytes +0x14, +0x15 des
    // Weapon.pak-Satzes, dazu (2, 5).
    float x = slot.x + slot.w * 0.5f, y = slot.y + slot.h * 0.5f;
    if (const WeaponRecord* w = hero.data().weapons.find(type)) {
        x = slot.x + float(w->width) * 16.0f - float(int8_t(w->raw[0x14])) + 2.0f;
        y = slot.y + float(w->height) * 16.0f - float(int8_t(w->raw[0x15])) + 5.0f;
    }
    const RectF r{x + shift - float(ItemPictures::kSlotWidth) * 0.5f, y - float(ItemPictures::kSlotHeight) * 0.5f,
                  float(ItemPictures::kSlotWidth), float(ItemPictures::kSlotHeight)};
    int tw = 0, th = 0;
    ui.renderer()->texture_size(tex, tw, th);
    ui.renderer()->draw_sprite(tex, RectI{0, 0, tw, th}, ui.scale().place(r, kBarA), 0xffffffffu, BlendMode::Alpha);
}

void Hud::draw_bar(Ui& ui, game::HeroCharacter& hero, double day_minutes) {
    const HudImages& img = *images_;
    const int n = bar_slots(hero.level());
    const game::HeroInventory& inv = hero.inventory();
    ui.renderer()->set_filter(TextureFilter::Linear);
    // 1. Tag-und-Nacht-Scheibe (0x6E3E00): Viereck (±27,5) gedreht um theta = Minuten 0,004363323, als Ellipse
    // 110 x 55 um (513, 710,5); darüber der Runenring ungedreht.
    {
        const float th = float(day_minutes) * 0.004363323f;
        const float c = std::cos(th), s = std::sin(th);
        const float lx[4] = {-27.5f, 27.5f, 27.5f, -27.5f}, ly[4] = {-27.5f, -27.5f, 27.5f, 27.5f};
        float x[4], y[4], x0[4], y0[4];
        for (int i = 0; i < 4; ++i) {
            x[i] = kDiscX + 2.0f * (lx[i] * c - ly[i] * s);
            y[i] = kDiscY + (ly[i] * c + lx[i] * s);
            x0[i] = kDiscX + 2.0f * lx[i];
            y0[i] = kDiscY + ly[i];
        }
        draw_texture_quad(ui, img.atlas(HudImages::kDayNightDisc), x, y, kBarA);
        draw_texture_quad(ui, img.atlas(HudImages::kDayNightAlpha), x0, y0, kBarA);
    }
    // 2. Schiene
    RailPiece rail[16];
    const int count = std::min(16, rail_pieces(n, rail_seed_, rail, 16));
    for (int i = 0; i < count; ++i) draw_piece(ui, img, rail[i].image, RectF{rail[i].x, rail[i].y, 0, 0}, kBarA);
    // 3. Kunstplätze rechts: gewählt und bereit das kräftige Bild, sonst bereit das blasse; während der
    // Regeneration das graue, das sich von unten mit dem kräftigen füllt (vermutet, welches Bild wann).
    game::fill_art_bar(hero);
    for (int i = 0; i < game::art_slot_count(hero); ++i) {
        const RectF r = art_slot(i);
        const bool chosen = hero.art_bar().selected == i;
        const HeroArt* art = game::find_art(hero, hero.art_bar().ids[i]);
        ArtImages ai = art ? art_images(art->kind, art->id) : ArtImages{};
        bool ready = art && art->remaining <= 0.01f;
        float done = art && art->regeneration > 0 ? 1.0f - art->remaining / art->regeneration : 0.0f;
        if (const uint16_t id = hero.art_bar().ids[i]; game::is_combo_slot(id)) {
            const HeroCombo& c = hero.combos()[size_t(id - kComboId)];
            ai = combo_images(id - kComboId);
            ready = c.done >= c.wait;
            done = c.done / c.wait;
        }
        if (!ai.vivid) {
            draw_piece(ui, img, chosen ? 479 : 635, r, kBarA);
        } else if (ready) {
            draw_piece(ui, img, chosen ? ai.vivid : ai.pale, r, kBarA);
        } else {
            draw_piece(ui, img, ai.grey, r, kBarA);
            const float rows = std::floor(64.0f * std::clamp(done, 0.0f, 1.0f));
            if (rows > 0)
                draw_piece_part(ui, img, ai.vivid, 0, 64 - rows, 64, rows, RectF{r.x, r.y + 64 - rows, 64, rows}, kBarA,
                                0x90ffffffu);
        }
        draw_piece(ui, img, chosen ? 103 : 102, r, kBarA);
    }
    // 4. Waffenplätze links: Satz 1 gewählt (Hände 12 und 13), darin die Modelle der beiden Gegenstände (0x6E29E0).
    for (int i = 0; i < n; ++i) {
        const RectF r = weapon_slot(i, n);
        draw_piece(ui, img, i == 0 ? 515 : 635, r, kBarA);
        draw_piece(ui, img, i == 0 ? 103 : 102, r, kBarA);
        if (i != 0) continue;
        // Zwei Waffen (Kategorie 5, 0x427A40) rücken 8 Pixel auseinander, die linke zuerst.
        const game::InventoryItem* hands[2] = {inv.item(inv.equipped(rules::kLeftHand)),
                                               inv.item(inv.equipped(rules::kRightHand))};
        const auto weapon = [&](const game::InventoryItem* it) {
            return it && it->type < hero.data().items.size() && hero.data().items[it->type].category() == 5;
        };
        const bool pair = weapon(hands[0]) && weapon(hands[1]);
        for (int hand = 0; hand < 2; ++hand)
            if (hands[hand]) draw_slot_item(ui, hero, hands[hand]->type, r, pair ? (hand == 0 ? 8.0f : -8.0f) : 0.0f);
        // Schadensarten des Satzes (Bilder 205 bis 208) ab (x + 4, y + 57), je um Breite - 4 weiter.
        if (const game::InventoryItem* it = inv.item(inv.equipped(rules::kRightHand))) {
            float x = r.x + 4;
            for (int k = 0; k < 4; ++k) {
                if (!it->values.damage_max[k]) continue;
                draw_piece(ui, img, 205 + k, RectF{x, r.y + 57, 0, 0}, kBarA);
                x += 16 - 4;
            }
        }
    }
    // 6. Gehäuse und Knöpfe
    draw_piece(ui, img, 11, kHousing, kBarA);
    for (int b = 0; b < int(BarButton::Count); ++b) {
        const bool down =
            (BarButton(b) == BarButton::Inventory && inventory_) || (BarButton(b) == BarButton::Map && map_open_);
        draw_piece(ui, img, bar_button_image(BarButton(b), down), bar_button(BarButton(b)), kBarA);
    }
    // 7. Kompassnadel zur neuesten Hauptquest (0x6E3F70): Richtung zum Ziel um 45 Grad auf die Achsen der Ansicht
    // gedreht. Die blinkende Nadel von GroupIsDead fehlt noch.
    const bool target = compass_dx_ != 0 || compass_dy_ != 0;
    const float phi = target ? float(std::atan2(compass_dx_ - compass_dy_, -(compass_dx_ + compass_dy_))) : 0.0f;
    draw_piece_rotated(ui, img, 101, kCompassX, kCompassY, phi, kBarA);
    // Nebenquest auf der inneren Ellipse (30 x 15), Nadel der Weltkarte auf der äußeren (58 x 29).
    const auto pin = [&](double dx, double dy, int image, float rx, float ry) {
        if (dx == 0 && dy == 0) return;
        const float a = float(std::atan2(dx - dy, -(dx + dy)));
        draw_piece_rotated(ui, img, image, kCompassX + rx * std::sin(a), kCompassY - ry * std::cos(a), a, kBarA);
    };
    pin(pin_inner_x_, pin_inner_y_, 136, 30, 15);
    pin(pin_outer_x_, pin_outer_y_, 137, 58, 29);
    // 8. Gürtel: Flasche k zeigt ihre Farbe, solange ein Trank der Art im Rucksack liegt.
    for (int k = 0; k < 5; ++k)
        draw_piece(ui, img, potion_image(k, potion_of_kind(inv, k + 1) != 0), potion_slot(k), kBarA);
}

void Hud::draw_column(Ui& ui, game::HeroCharacter& hero) {
    const HudImages& img = *images_;
    // Ring: grau über die oberen g Zeilen, darunter rot (0x6D73D0).
    const float f = hero.max_health() > 0 ? float(hero.health()) / float(hero.max_health()) : 0.0f;
    const int g = ring_grey_rows(f);
    draw_piece_part(ui, img, 42, 0, 0, 96, float(g), RectF{kRing.x, kRing.y, 96, float(g)}, kColA);
    draw_piece_part(ui, img, 41, 0, float(g), 96, float(108 - g),
                    RectF{kRing.x, kRing.y + float(g), 96, float(108 - g)}, kColA);
    // Unter einem Viertel pulsiert der rote Teil (Schein 0x732220, hier vereinfacht als hellere Kopie).
    if (f < 0.25f && f > 0) {
        draw_piece_part(ui, img, 41, 0, float(g), 96, float(108 - g),
                        RectF{kRing.x, kRing.y + float(g), 96, float(108 - g)}, kColA, 0x60ffffffu);
    }
    draw_piece(ui, img, portrait_image(hero.hero_class()), kPortrait, kColA);
    // "+" der Boni des Helden (interface.md, im Orakel am Start zu sehen); seine Liste fehlt noch.
    draw_piece(ui, img, 110, kBonusPlus, kColA);
    // Erfahrung: Rahmen 66, Füllung 67 auf floor(73 e) beschnitten.
    const StatsView sv = stats_view(hero);
    draw_piece(ui, img, 66, kExpFrame, kColA);
    const int w = exp_fill_width(sv.level_share);
    if (w > 0) draw_piece_part(ui, img, 67, 0, 0, float(w), 6, RectF{kExpFill.x, kExpFill.y, float(w), 6}, kColA);
    if (hero.has_points()) draw_piece(ui, img, 81, kPointsPlus, kColA);
}

void Hud::draw_backpack(Ui& ui, game::HeroCharacter& hero) {
    const HudImages& img = *images_;
    const game::HeroInventory& inv = hero.inventory();
    const rules::RequirementInput who = hero.requirements();
    // Reiter über dem Fenster (Bild 108, Texte 1155 bis 1157).
    draw_tabs(ui, hero);
    // Dunkler Grund hinter dem Raster (eigene Festlegung, Original ohne: das Raster stand auf der Welt).
    if (!original_frame_) fill_rect(ui, kBackpackWindow, kBagA, kGroundColor);
    if (page_ == 1) draw_arts_page(ui, hero);
    if (page_ == 2) draw_combos_page(ui, hero);
    if (page_ != 0) {
        if (original_frame_)
            draw_original_backpack_frame(ui, img);
        else
            draw_window_frame(ui, img, kBackpackWindow, kBagA);
        return;
    }
    // Zellen: Grund 165 je Zelle, dann die Tönung.
    const game::InventoryItem* held = inv.held_item();
    int hx = -100, hy = -100;
    uint32_t swap = 0;
    game::InventoryResult fit = game::InventoryResult::Blocked;
    if (held && mouse_x_ >= 0 && panel_contains(ui.scale(), Panel::Backpack, kGridRect, mouse_x_, mouse_y_)) {
        float vx = 0, vy = 0;
        to_panel(ui.scale(), Panel::Backpack, mouse_x_, mouse_y_, vx, vy);
        hx = int(std::floor((vx - held_offset(held->size.width) - kGridX) / kCell));
        hy = int(std::floor((vy - held_offset(held->size.height) - kGridY) / kCell));
        fit = inv.test_drop(hx, hy, &swap);
    }
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 20; ++x) {
            const RectF c = grid_cell(x, y);
            draw_piece(ui, img, 165, c, kBagA);
            const uint32_t id = inv.at_cell(x, y);
            uint32_t tint = 0;
            if (id) {
                const game::InventoryItem* it = inv.item(id);
                tint = it && game::HeroInventory::may_use(*it, who) != game::InventoryResult::Ok ? kTintBad : kTintItem;
            }
            const bool under = held && x >= hx && x < hx + held->size.width && y >= hy && y < hy + held->size.height;
            if (under) tint = fit != game::InventoryResult::Ok ? kTintBad : (id && id == swap ? kTintSwap : kTintFree);
            if (tint) fill_rect(ui, c, kBagA, tint);
        }
    // Gegenstände über ihren Zellen.
    for (const rules::GridItem& g : inv.backpack().items()) {
        const game::InventoryItem* it = inv.item(g.object_id);
        if (!it) continue;
        const RectF r{kGridX + kCell * float(g.x), kGridY + kCell * float(g.y), kCell * float(g.size.width),
                      kCell * float(g.size.height)};
        draw_item(ui, it->type, g.size.width, g.size.height, r, kBagA);
    }
    // Rahmen rundum aus glatten Leisten (eigene Festlegung statt der versetzten Stücke des Originals).
    if (original_frame_)
        draw_original_backpack_frame(ui, img);
    else
        draw_window_frame(ui, img, kBackpackWindow, kBagA);
    draw_sort_button(ui);
}

void Hud::draw_equipment(Ui& ui, game::HeroCharacter& hero) {
    const HudImages& img = *images_;
    const game::HeroInventory& inv = hero.inventory();
    const rules::RequirementInput who = hero.requirements();
    if (!original_frame_) fill_rect(ui, kEquipmentWindow, kEqA, kGroundColor);
    draw_piece(ui, img, 376, kEquipmentWindow, kEqA, 0x9fffffffu);
    if (!original_frame_) draw_window_frame(ui, img, kEquipmentWindow, kEqA);
    const game::InventoryItem* held = inv.held_item();
    const bool usable = held && game::HeroInventory::may_use(*held, who) == game::InventoryResult::Ok;
    for (int s = 0; s < 18; ++s) {
        const RectF r = equip_slot(hero.hero_class(), s);
        if (r.w <= 0) continue;
        uint32_t tint = kSlotWhite;
        if (held) tint = usable && inv.slot_takes(s, *held) ? kSlotGreen : kSlotRed;
        draw_piece(ui, img, equip_slot_image(hero.hero_class(), s), r, kEqA, tint);
        if (const game::InventoryItem* it = inv.item(inv.equipped(s)))
            draw_item(ui, it->type, it->size.width, it->size.height, RectF{r.x + 2, r.y + 2, r.w - 4, r.h - 4}, kEqA);
    }
}

void Hud::draw_stats(Ui& ui, game::HeroCharacter& hero) {
    const HudImages& img = *images_;
    const GameData& gd = hero.data();
    const StatsView v = stats_view(hero);
    const float x0 = kStatsWindow.x;
    // Grund: 376 auf 256 x 286 ab y 20, 380 ab y 306 (auf das Fenster beschnitten), getönt 0x9FFFFFFF.
    if (!original_frame_) fill_rect(ui, RectF{x0, 20, 256, 368}, kStA, kGroundColor);
    draw_piece(ui, img, 376, RectF{x0, 20, 256, 286}, kStA, 0x9fffffffu);
    draw_piece_part(ui, img, 380, 0, 0, 256, 82, RectF{x0, 306, 256, 82}, kStA, 0x9fffffffu);
    // Rahmen oben (54, 21, 55) und an den Seiten (34).
    draw_piece(ui, img, 54, RectF{x0 - 4, 11, 0, 0}, kStA);
    for (int i = 1; i < 7; ++i) draw_piece(ui, img, 21, RectF{x0 - 4 + 32.0f * float(i), 17, 32, 0}, kStA);
    draw_piece(ui, img, 55, RectF{x0 - 4 + 32.0f * 7, 10, 0, 0}, kStA);
    if (original_frame_) {
        for (int i = 0; i < 10; ++i) {
            draw_piece(ui, img, 34, RectF{x0 - 4, 28 + 32.0f * float(i), 0, 0}, kStA);
            draw_piece(ui, img, 34, RectF{x0 + 255, 28 + 32.0f * float(i), 0, 0}, kStA);
        }
    } else {
        draw_bar_v(ui, img, RectF{x0, 28, 0, 360}, kStA);
        draw_bar_v(ui, img, RectF{x0 + 256, 28, 0, 360}, kStA);
        draw_bar_h(ui, img, RectF{x0 - kBarThick * 0.5f, 388, 256 + kBarThick, 0}, kStA);
    }
    draw_piece(ui, img, 132, kStatsClose, kStA);
    auto row = [&](float y) { return y + 15; };  // Grundlinie einer Zeile, deren Oberkante y ist (geschätzt)
    auto sep = [&](float y) { fill_rect(ui, RectF{x0 + 4, y, 248, 1}, kStA, kSepColor); };
    auto text = [&](const std::string& s, float x, float y, TextAlign al, uint32_t c) {
        ui.text(s, font1(c), x0 + x, row(y), al, 1.0f, kStA);
    };
    // Name und Stufe
    text(v.name.empty() ? gd.creature_name(uint32_t(hero.hero_class())) : v.name, 8, kStatsRowName, TextAlign::Left,
         kStatsGreen);
    text(res_text(gd, 1070), 196, kStatsRowName, TextAlign::Right, 0xffffffffu);
    text(std::to_string(v.level), 228, kStatsRowName, TextAlign::Right, 0xffffffffu);
    for (float y : {48.0f, 222.0f, 263.0f, 305.0f, 365.0f}) sep(y);
    // Kopfleiste: Fertigkeiten (1605, Text 1096) oder Attribute (1604, Text 1145); im Lernmodus Text 1099.
    if (learning_) {
        text(res_text(gd, 1099), 8, 48, TextAlign::Left, 0xffffff00u);
    } else {
        draw_piece(ui, img, show_attributes_ ? 1604 : 1605, kStatsHeader, kStA);
        ui.text(res_text(gd, show_attributes_ ? 1145 : 1096), font1(kYellowish), x0 + 26 + 90, 64, TextAlign::Center,
                1.0f, kStA);
        const int points = show_attributes_ ? v.attribute_points : v.skill_points;
        text(std::to_string(points), 244, 48, TextAlign::Right, kYellowish);
    }
    if (show_attributes_) {
        for (int k = 0; k < 6; ++k) {
            const float y = kStatsRowList + kStatsStep * float(k);
            text(res_text(gd, uint32_t(1090 + k)), 8, y, TextAlign::Left, 0xffffffffu);
            text(std::to_string(v.attributes[size_t(k)]), 228, y, TextAlign::Right,
                 v.raised[size_t(k)] ? kBlue : 0xffffffffu);
        }
        text(res_text(gd, 1071), 8, kStatsRowXp, TextAlign::Left, 0xffffffffu);
        text(std::to_string(v.experience), 228, kStatsRowXp, TextAlign::Right, 0xffffffffu);
        text(res_text(gd, 1072), 8, kStatsRowNext, TextAlign::Left, 0xffffffffu);
        text(std::to_string(v.next_level), 228, kStatsRowNext, TextAlign::Right, 0xffffffffu);
    } else if (learning_) {
        const std::vector<int> open = hero.learnable_skills();
        for (size_t i = 0; i < open.size(); ++i)
            text(res_text(gd, uint32_t(9399 + open[i])), 8, kStatsRowList + kStatsStep * float(i), TextAlign::Left,
                 0xffffffffu);
    } else {
        for (size_t i = 0; i < v.skills.size() && i < 8; ++i) {
            const float y = 69 + kStatsStep * float(i);
            text(res_text(gd, uint32_t(9399 + v.skills[i].id)), 8, y, TextAlign::Left, 0xffffffffu);
            text(std::to_string(v.skills[i].level), 228, y, TextAlign::Right,
                 v.skills[i].capped ? kTomato : (v.skills[i].raised ? kBlue : 0xffffffffu));
        }
        // Der erste freie Platz, solange eine Wahl offen ist (0x6A9790).
        if (v.skills_to_learn > 0 && v.skills.size() < 8) {
            const float y = 69 + kStatsStep * float(v.skills.size());
            text(res_text(gd, 1099), 8, y, TextAlign::Left, 0xffffff00u);
            text(std::to_string(v.skills_to_learn), 228, y, TextAlign::Right, 0xffffff00u);
        }
    }
    for (int i = 0; i < kStatsPlusCount; ++i)
        if (plus_shown(hero, i)) draw_piece(ui, img, 110, stats_plus(i), kStA);
    for (const StatsText& t : stats_lower_part(gd, v))
        text(t.text, t.x, t.y, t.right ? TextAlign::Right : TextAlign::Left, 0xffffffffu);
    // The kinds' icons (0x6A7140): the physical one at the right, each further kind that has a share left of it.
    auto kinds = [&](const std::array<int, 4>& alpha, int first_image, float y) {
        float x = 154;
        for (int k = 0; k < 4; ++k) {
            const int a = alpha[size_t(k)];
            if (a <= 0) continue;
            draw_piece(ui, img, first_image + k, RectF{x0 + x, y, 0, 0}, kStA, uint32_t(a) << 24 | 0xffffffu);
            x -= 12;
        }
    };
    kinds(v.damage_share, 205, 308);
    kinds(v.art_share, 205, 327);
    const int most = std::max(1, *std::max_element(v.resist.begin(), v.resist.end()));
    std::array<int, 4> resist{};
    for (size_t k = 0; k < resist.size(); ++k) resist[k] = 255 * v.resist[k] / most;
    kinds(resist, 209, 347);
    // Centred by the width of "%s %8d" (0x9E0470), but the original draws a run of spaces as one.
    char gold[64];
    std::snprintf(gold, sizeof(gold), "%s %8u", res_text(gd, 1082).c_str(), v.gold);
    const float gold_x = 128 - ui.text_width(gold, font1(0xffffffffu)) * 0.5f;
    text(res_text(gd, 1082) + " " + std::to_string(v.gold), gold_x, kStatsRowGold, TextAlign::Left, 0xffffffffu);
}

void Hud::draw_tooltip(Ui& ui, game::HeroCharacter& hero) {
    std::vector<TipLine> lines;
    bool centered = false;
    if (!tip_lines_.empty()) {
        lines = tip_lines_;
    } else if (tip_item_) {
        if (const game::InventoryItem* it = hero.inventory().item(tip_item_))
            lines = item_tooltip_compared(*it, hero, compare_);
    } else if (!tip_text_.empty()) {
        lines.push_back({tip_text_, 0xffffffffu});
        centered = true;  // Stil 0x209: Punkt ist die Mitte
    }
    draw_tip_box(ui, *images_, lines, tip_x_, tip_y_, tip_anchor_, centered);
}

void draw_tip_box(Ui& ui, const HudImages& img, const std::vector<TipLine>& lines, float x, float y, Anchor a,
                  bool centered) {
    if (lines.empty()) return;
    const UiScale& us = ui.scale();
    const TextStyle st = font1();
    float w = 0;
    for (const TipLine& l : lines) w = std::max(w, ui.text_width(l.text, st));
    w += 8;
    const float h = 20.0f * float(lines.size()) + 4;
    // Lage auf dem Schirm, 16 virtuelle Pixel innerhalb des Schirms (Stilbit 8).
    const RectF anchor = us.place(RectF{x, y, 0, 0}, a);
    float sx = anchor.x / us.scale, sy = anchor.y / us.scale;
    if (centered) {
        sx -= w * 0.5f;
        sy -= h * 0.5f;
    }
    const float sw = float(us.screen_w) / us.scale, sh = float(us.screen_h) / us.scale;
    sx = std::clamp(sx, 16.0f, std::max(16.0f, sw - 16 - w));
    sy = std::clamp(sy, 16.0f, std::max(16.0f, sh - 16 - h));
    const Anchor tl = Anchor::TopLeft;
    fill_rect(ui, RectF{sx, sy, w, h}, tl, 0x80000000u);
    // Rand: 21 oben und unten, 34 an den Seiten, 55 an den Ecken (interface.md "The tooltip"). Der Stil 0x209 der
    // Leistenknöpfe (Punkt ist die Mitte) hat Bit 0x200 und damit keinen Rand: im Orakel (slice1a p06, "Log book [L]")
    // steht dort nur die dunkle Fläche.
    if (!centered) {
        draw_piece(ui, img, 21, RectF{sx + 4, sy - 4, w - 4, 0}, tl);
        draw_piece(ui, img, 21, RectF{sx + 4, sy + h - 3, w - 4, 0}, tl);
        draw_piece(ui, img, 34, RectF{sx - 4, sy, 0, h}, tl);
        draw_piece(ui, img, 34, RectF{sx + w, sy, 0, h}, tl);
        draw_piece(ui, img, 55, RectF{sx + w - 24, sy - 11, 0, 0}, tl);
        draw_piece(ui, img, 55, RectF{sx - 13, sy - 11, 0, 0}, tl, 0xffffffffu, BlendMode::Alpha, kFlipX);
        draw_piece(ui, img, 55, RectF{sx + w - 24, sy + h - 8, 0, 0}, tl, 0xffffffffu, BlendMode::Alpha, kFlipY);
        draw_piece(ui, img, 55, RectF{sx - 13, sy + h - 8, 0, 0}, tl, 0xffffffffu, BlendMode::Alpha, kFlipX | kFlipY);
    }
    for (size_t i = 0; i < lines.size(); ++i)
        ui.text(lines[i].text, font1(lines[i].color), sx + 4, sy + 17 + 20.0f * float(i), TextAlign::Left, 1.0f, tl);
}

void Hud::draw_cursor(Ui& ui, const game::HeroCharacter* hero, float mx, float my) {
    if (!ui.renderer() || !images_ || mx < 0 || my < 0) return;
    const float s = ui.scale().scale;
    const float vx = pointer_pixel(mx) / s, vy = pointer_pixel(my) / s;
    const game::InventoryItem* held = hero ? hero->inventory().held_item() : nullptr;
    if (held_combo_ >= 0) {
        const float x[4] = {vx - 32, vx + 32, vx + 32, vx - 32}, y[4] = {vy - 32, vy - 32, vy + 32, vy + 32};
        draw_texture_quad(ui, images_->atlas(combo_symbol(held_combo_)), x, y, Anchor::TopLeft);
        return;
    }
    if (held_art_) {
        // Kunst am Zeiger: das kräftige Bild mittig, ohne Pfeil (arts.md "The spells page").
        const ArtImages ai = art_page_images(held_art_);
        if (ai.vivid) draw_piece(ui, *images_, ai.vivid, RectF{vx - 32, vy - 32, 64, 64}, Anchor::TopLeft);
        return;
    }
    if (held) {
        // Gehaltener Gegenstand mittig am Zeiger, der Pfeil wird nicht gezeichnet (inventory.md §6).
        const float w = kCell * float(held->size.width), h = kCell * float(held->size.height);
        draw_item(ui, held->type, held->size.width, held->size.height, RectF{vx - w * 0.5f, vy - h * 0.5f, w, h},
                  Anchor::TopLeft);
        return;
    }
    const float x[4] = {vx, vx + 64, vx + 64, vx}, y[4] = {vy, vy, vy + 64, vy + 64};
    draw_texture_quad(ui, images_->atlas(HudImages::kMouseMain), x, y, Anchor::TopLeft);
}

bool Hud::target(const std::string& name, const UiScale& us, int hero_class, int level, float& sx, float& sy) {
    const int n = bar_slots(level);
    auto bar = [&](const RectF& r) {
        panel_center(us, Panel::Bar, r, sx, sy);
        return true;
    };
    if (name == "inventory") return bar(bar_button(BarButton::Inventory));
    if (name == "options") return bar(bar_button(BarButton::Options));
    if (name == "map") return bar(bar_button(BarButton::Map));
    if (name == "book") return bar(bar_button(BarButton::Book));
    if (name == "collect") return bar(bar_button(BarButton::Collect));
    if (name == "weapon") return bar(weapon_slot(0, n));
    if (name == "art") return bar(art_slot(0));
    if (name == "close") {
        panel_center(us, Panel::Stats, kStatsClose, sx, sy);
        return true;
    }
    if (name == "header") {
        panel_center(us, Panel::Stats, kStatsHeader, sx, sy);
        return true;
    }
    if (name == "points") {
        panel_center(us, Panel::Column, kPointsPlus, sx, sy);
        return true;
    }
    int plus = 0;
    if (std::sscanf(name.c_str(), "plus:%d", &plus) == 1) {
        if (plus < 0 || plus >= kStatsPlusCount) return false;
        panel_center(us, Panel::Stats, stats_plus(plus), sx, sy);
        return true;
    }
    if (name == "portrait") {
        panel_center(us, Panel::Column, kPortrait, sx, sy);
        return true;
    }
    int a = 0, b = 0;
    if (std::sscanf(name.c_str(), "potion:%d", &a) == 1) return a >= 0 && a < 5 && bar(potion_slot(a));
    if (std::sscanf(name.c_str(), "art:%d", &a) == 1) return a >= 0 && a < 5 && bar(art_slot(a));
    if (std::sscanf(name.c_str(), "cell:%d:%d", &a, &b) == 2) {
        if (a < 0 || a >= 20 || b < 0 || b >= 8) return false;
        panel_center(us, Panel::Backpack, grid_cell(a, b), sx, sy);
        return true;
    }
    if (std::sscanf(name.c_str(), "slot:%d", &a) == 1) {
        const RectF r = equip_slot(hero_class, a);
        if (r.w <= 0) return false;
        panel_center(us, Panel::Equipment, r, sx, sy);
        return true;
    }
    const RectF page = page_target(name, hero_class);
    if (page.w <= 0) return false;
    panel_center(us, Panel::Backpack, page, sx, sy);
    return true;
}

}  // namespace sacred::hud
