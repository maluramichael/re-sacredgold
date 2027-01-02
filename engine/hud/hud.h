#pragma once
// Spieloberfläche über der Welt (Paket hud, Meilenstein 10 zweiter Teil, docs/module-hud.md): Leiste unten mit
// Tag-und-Nacht-Scheibe, Kompass, Waffen- und Kunstplätzen, Knöpfen und Trankgürtel; Bildnisspalte mit Lebensring
// und Erfahrungsbalken; Inventar (Rucksack 20 x 8), Ausrüstung und Statistikfenster; Tooltips; Mauszeiger des
// Spiels mit dem gehaltenen Gegenstand.
//
// Sofortmodus wie engine/ui: frame() wertet je Bild die Eingabe aus und zeichnet (ohne Renderer nur die Logik,
// so prüft tests/test_hud.cpp den Ablauf ohne Fenster). Den Zustand des Helden (Inventar, Werte) hält
// game::HeroCharacter; die Oberfläche merkt sich nur, welche Fenster offen sind.
//
// Tasten (OpenSacred docs/re/interface.md, inventory.md): I öffnet und schließt Inventar, Ausrüstung und
// Statistik zusammen (wie das Original); C nur das Statistikfenster (eigene Ergänzung, das Original hat keine
// eigene Taste dafür); Esc schließt zuerst offene Fenster, erst dann das Esc-Menü; Leertaste trinkt einen Heiltrank
// (Gürtelart 1). L und der Knopf Buch gehören dem Questbuch (quest_book.h).
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "gfx/viewport.h"
#include "hud/hud_text.h"

namespace sacred {
class Ui;
namespace game {
class HeroCharacter;
}
namespace rules {
struct RequirementInput;
}
}  // namespace sacred

namespace sacred::hud {

class HudImages;
class ItemPictures;
struct TipLine;

// Auch für die anderen Fenster der Oberfläche (merchant_window.h):
// Gegenstandsbild in das Rechteck dst eingepasst; budget begrenzt neu gerechnete Bilder je Bild.
void draw_item_picture(Ui& ui, ItemPictures* pictures, uint32_t type, int cw, int ch, const RectF& dst, Anchor a,
                       int* budget, uint32_t tint = 0xffffffffu);
// Tooltip-Kasten mit Rand (ohne bei centered) am Punkt (x, y) der Gruppe, in den Schirm geschoben.
void draw_tip_box(Ui& ui, const HudImages& img, const std::vector<TipLine>& lines, float x, float y, Anchor a,
                  bool centered);

struct HudInput {
    float mouse_x = -1, mouse_y = -1;  // Bildschirmpixel, < 0 unbekannt
    bool left_pressed = false;         // Flanken
    bool right_pressed = false;
    bool key_inventory = false;  // I
    bool key_character = false;  // C
    bool key_escape = false;
    bool key_potion = false;  // Leertaste
    int potion_kind = 0;      // the belt slot (1 to 4) whose potion a key drinks, 0 none
    bool key_arts = false;    // the pages of the inventory
    bool key_combos = false;
    int art_key = 0;  // 1 to 6: the key of a bound art (F1 to F6)
    bool key_collect = false;
    bool key_book = false;  // L (Questbuch, quest_book.h)
    bool shift = false;     // Umschalt gehalten (sofort verkaufen)
    double dt = 0;
};

struct HudFrame {
    bool over_ui = false;       // Maus über Leiste, Bildnis oder offenem Fenster: kein Laufen
    bool click_used = false;    // ein Klick wurde von der Oberfläche genommen
    bool escape_used = false;   // Esc hat ein Fenster geschlossen (kein Esc-Menü)
    bool open_options = false;  // Knopf Optionen: Esc-Menü öffnen
    bool collect = false;
    bool drop_held = false;        // Klick in die Welt mit gehaltenem Gegenstand: throw_held (hero_item_sink.h)
    std::string message;           // was geschah (Log)
    std::vector<uint32_t> sounds;  // Töne der Oberfläche in diesem Bild
};

// Oberflächentöne (OpenSacred sound.md "Items, gold and levels" und "(14, 2)", dort am Original mitgeschnitten):
// Knopf, Inventar zeigen, Waffensatz; Aufnehmen an den Zeiger ist im Original stumm.
constexpr uint32_t kSoundClick = 7000, kSoundInventory = 7112, kSoundWeaponSet = 7005;
constexpr uint32_t kSoundDrink[3] = {7003, 7001, 7008};
constexpr uint32_t kSoundUseItem = 7006;
// Ablegen ins Raster oder in einen Platz klingt nach der Art des Gegenstands (Items.pak +0x2E).
uint32_t put_sound(uint8_t category);

// The pages of the inventory.
constexpr int kPageBackpack = 0, kPageArts = 1, kPageCombos = 2;

class Hud {
public:
    Hud() = default;
    void set_images(const HudImages* img) { images_ = img; }
    void set_pictures(ItemPictures* p) { pictures_ = p; }
    // Gegenstandsvergleich im Tooltip der Gegenstände im Rucksack (hud_text.h, Karte 3346); das Spiel setzt es in
    // jedem Bild aus Einstellung und Original-Modus.
    void set_compare(const TipCompare& c) { compare_ = c; }
    // Original-Modus: Rahmen und Grund der Fenster wie im Original (versetzte Randstücke, kein dunkler Grund) statt der
    // glatten Leisten (Karte #4012).
    void set_original_frame(bool on) { original_frame_ = on; }
    // Richtung zum Questziel in Welteinheiten (Ziel minus Held); ohne Ziel (0, 0): die Nadel zeigt nach oben.
    void set_compass(double dx, double dy) { compass_dx_ = dx, compass_dy_ = dy; }
    // Kompassnadeln der anderen Marken wie set_compass: innen die Nebenquest, außen die Nadel der Weltkarte.
    void set_compass_pins(double ix, double iy, double ox, double oy) {
        pin_inner_x_ = ix, pin_inner_y_ = iy, pin_outer_x_ = ox, pin_outer_y_ = oy;
    }
    // Weltkarte offen (map_screens.h): ihr Knopf steht gedrückt.
    void set_map_open(bool on) { map_open_ = on; }

    bool inventory_open() const { return inventory_; }
    // Liegt der Punkt auf den Reitern oder dem Sortierknopf des offenen Inventars (Maße wie zuletzt gezeichnet)?
    bool over_pages(const UiScale& us, float sx, float sy) const;
    // Is the point on the bar, a potion or the portrait ring? A click there never reaches the world.
    bool over_bar(const UiScale& us, float sx, float sy) const;
    bool character_open() const { return stats_; }
    bool any_window_open() const { return inventory_ || stats_; }
    // Öffnen zeigt wie das Original Inventar, Ausrüstung und Statistik zusammen.
    void set_inventory_open(bool on, game::HeroCharacter* hero = nullptr);
    void set_character_open(bool on) { stats_ = on; }
    // Reiter des Inventars: 0 Rucksack, 1 Kampfkünste, 2 Kombos. Das Öffnen beginnt immer beim Rucksack.
    int page() const { return page_; }
    void set_page(int page) { page_ = page; }
    // Kunst am Zeiger (Kunstseite), 0 ohne.
    uint16_t held_art() const { return held_art_; }
    void set_held_art(uint16_t id) { held_art_ = id; }
    // The combo on the pointer (combos page), -1 without one.
    int held_combo() const { return held_combo_; }
    void set_held_combo(int combo) { held_combo_ = combo; }
    // The combat master's window shows (master_window.h): the combos keep their own tooltip and the Vampiress's night
    // arts can be taken by day.
    void set_master_open(bool on) { master_open_ = on; }
    // Die Vampirin ist in der Nachtform (die Kunstseite zeigt dann ihre Nachtkünste).
    void set_night_form(bool on) { night_ = on; }
    // Sortierknopf: Zeilen (true) oder Spalten, wechselt mit jedem Druck.
    bool sort_by_rows() const { return sort_rows_; }
    // Fertigkeiten (Vorgabe) oder Attribute im oberen Teil des Statistikfensters.
    bool showing_attributes() const { return show_attributes_; }
    // Lernmodus: die Liste zeigt die Fertigkeiten zur Wahl (docs/module-hud.md "Punkte verteilen").
    bool learning_skill() const { return learning_; }

    // Ein Bild: Eingabe auswerten und zeichnen. day_minutes: Uhrzeit für die Scheibe (0..1440).
    // Ohne Renderer in ui nur die Logik; dann später draw() mit Renderer (gleicher Zustand, gleiche Tooltips).
    HudFrame frame(Ui& ui, const HudInput& in, game::HeroCharacter& hero, double day_minutes);
    void draw(Ui& ui, game::HeroCharacter& hero, double day_minutes);
    // Mauszeiger des Spiels (MOUSE_MAIN, 64 x 64 bei Maßstab 1, Spitze am Punkt; cursor.md) oder der gehaltene
    // Gegenstand mittig am Zeiger. Zuletzt aufrufen (auch über dem Esc-Menü).
    void draw_cursor(Ui& ui, const game::HeroCharacter* hero, float mouse_x, float mouse_y);

    // Bildpunkt eines benannten Ziels (Testskript "click hud:NAME"): inventory, options, map, book, collect,
    // weapon, art, close, header, points ("+" neben der Bildnisspalte), plus:N (Statistikfenster), potion:K,
    // cell:X:Y, slot:N (rules::EquipSlot). false, wenn es das Ziel nicht gibt.
    static bool target(const std::string& name, const UiScale& us, int hero_class, int level, float& sx, float& sy);

private:
    int bar_slots_ = 1;  // slots per side of the bar in the last frame
    void draw_bar(Ui& ui, game::HeroCharacter& hero, double day_minutes);
    void draw_column(Ui& ui, game::HeroCharacter& hero);
    void draw_backpack(Ui& ui, game::HeroCharacter& hero);
    void draw_equipment(Ui& ui, game::HeroCharacter& hero);
    void draw_stats(Ui& ui, game::HeroCharacter& hero);
    void draw_tooltip(Ui& ui, game::HeroCharacter& hero);
    void draw_item(Ui& ui, uint32_t type, int cw, int ch, const RectF& dst, Anchor a, uint32_t tint = 0xffffffffu);
    // Gegenstand im Waffenplatz der Leiste, im Maßstab des Originals über den Rand hinaus; shift in x.
    void draw_slot_item(Ui& ui, const game::HeroCharacter& hero, uint32_t type, const RectF& slot, float shift);
    static void drink(game::HeroCharacter& hero, int kind, HudFrame& out);  // kind 0 to 4 on the belt
    static void drink_item(game::HeroCharacter& hero, uint32_t id, HudFrame& out);
    // The parts of frame(). A bool result: the press is used up.
    void toggle_page(int page, game::HeroCharacter& hero);
    void frame_art_key(Ui& ui, const HudInput& in, game::HeroCharacter& hero) const;
    void frame_keys(const HudInput& in, game::HeroCharacter& hero, HudFrame& out);
    bool over_bar_or_windows(Ui& ui, const HudInput& in, game::HeroCharacter& hero) const;
    bool frame_art_slots(Ui& ui, const HudInput& in, game::HeroCharacter& hero);
    void click_stats(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out);
    // What the parts of frame() that move items work on: the input, the hero, what he may wear and the result.
    struct FramePass {
        const HudInput& in;
        game::HeroCharacter& hero;
        const rules::RequirementInput& who;
        HudFrame& out;
    };
    void frame_equipment(Ui& ui, const FramePass& p);
    void frame_backpack(Ui& ui, const FramePass& p);
    bool frame_bar(Ui& ui, const HudInput& in, const FramePass& items);
    bool frame_bar_buttons(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out);
    bool frame_weapon_set(Ui& ui, const FramePass& p);
    bool frame_belt(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out);
    void tip_column(Ui& ui, const HudInput& in, game::HeroCharacter& hero);
    // Reiter, Sortierknopf und Kunstseite (hud_pages.cpp). true: der Druck ist verbraucht.
    bool frame_pages(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out);
    bool frame_sort(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out);
    bool frame_arts_page(Ui& ui, const HudInput& in, game::HeroCharacter& hero, HudFrame& out);
    static RectF tab_rect(Ui& ui, const game::HeroCharacter& hero, int t);
    void draw_tabs(Ui& ui, game::HeroCharacter& hero);
    void draw_arts_page(Ui& ui, game::HeroCharacter& hero);
    // Combos page (combos_page.cpp).
    bool frame_combos_page(Ui& ui, const HudInput& in, game::HeroCharacter& hero);
    void draw_combos_page(Ui& ui, game::HeroCharacter& hero);
    // Tooltip of a combo on a slot of the bar (mode 3 of 0x581550).
    void tip_combo(game::HeroCharacter& hero, int combo, const RectF& slot);
    void draw_sort_button(Ui& ui);
    bool plus_shown(const game::HeroCharacter& hero, int i) const;
    void press_plus(game::HeroCharacter& hero, int i, HudFrame& out);

    const HudImages* images_ = nullptr;
    double compass_dx_ = 0, compass_dy_ = 0;
    double pin_inner_x_ = 0, pin_inner_y_ = 0, pin_outer_x_ = 0, pin_outer_y_ = 0;
    bool map_open_ = false;
    ItemPictures* pictures_ = nullptr;
    bool inventory_ = false;
    bool opened_ = false;  // gerade von Hand geöffnet: Ton
    bool stats_ = false;
    bool show_attributes_ = false;
    bool learning_ = false;
    int page_ = 0;
    bool sort_rows_ = true;
    bool night_ = false;
    uint16_t held_art_ = 0;
    int held_combo_ = -1;
    bool master_open_ = false;
    int picture_budget_ = 0;
    uint32_t rail_seed_ = 0x5ac7ed;
    // Tooltip dieses Bilds: Gegenstand (Kennung) oder Text, Lage in virtuellen Pixeln der Gruppe.
    TipCompare compare_;
    bool original_frame_ = false;
    uint32_t tip_item_ = 0;
    std::string tip_text_;
    std::vector<TipLine> tip_lines_;  // a tooltip of several lines at its top left corner
    float tip_x_ = 0, tip_y_ = 0;
    Anchor tip_anchor_ = Anchor::Center;
    float mouse_x_ = -1, mouse_y_ = -1;
};

}  // namespace sacred::hud
