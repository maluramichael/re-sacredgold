#pragma once
// Händlerfenster mit den Bildern des Originals (docs/module-hud.md "Händlerfenster"): Reiter für Waffen, Rüstungen
// und Verschiedenes, Raster 16 x 9, Bildnis des Händlers, Kaufen, Verkaufen und das Rückfragefenster.
// Sofortmodus wie hud::Hud, neben dem es läuft: erst frame() hier, dann Hud::frame mit dem, was übrig bleibt.
// Lage in virtuellen Pixeln der 1024x768-Fläche, an der oberen linken Ecke verankert (Rucksack unten links,
// Statistik oben rechts bleiben frei).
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
class LootTables;
class ShopStock;
}  // namespace rules
}  // namespace sacred

namespace sacred::hud {

class HudImages;
class ItemPictures;
struct HudInput;

// Fenster (cUI_Merchant 0x6DB9B0: 640 x 336), Seiten 16 x 9 Zellen ab (0, 52).
const RectF kShopWindow{0, 0, 640, 340};
constexpr float kShopGridY = 52;
RectF shop_cell(int x, int y);
// Reiter 0..2, fest 170 breit (drei neben der Leiste rechts).
RectF shop_tab(int i);
// Knöpfe des Rückfragefensters: Ja links, Nein rechts, der einzelne Knopf in der Mitte.
RectF shop_yes();
RectF shop_no();
RectF shop_ok();

// Rückfrage (cUI_Purchase), Zahlen wie die Arten des Originals.
enum class ShopAsk : uint8_t { None = 0, Buy = 1, NoGold = 2, Sell = 3, NoRoom = 4 };

// Töne (sound.pak): das Fenster des Händlers und die Goldkasse.
constexpr uint32_t kSoundShopOpen = 7109, kSoundGold = 7100;

struct MerchantFrame {
    bool over_ui = false;     // Maus über dem Fenster: kein Laufen
    bool click_used = false;  // der Klick gehört dem Händlerfenster
    bool modal = false;       // Rückfrage offen: die übrige Oberfläche und die Welt bekommen nichts
    bool escape_used = false;
    std::vector<uint32_t> sounds;
    std::string message;
};

class MerchantWindow {
public:
    void set_images(const HudImages* img) { images_ = img; }
    void set_pictures(ItemPictures* p) { pictures_ = p; }
    // Gegenstandsvergleich im Tooltip der Waren (hud_text.h, Karte 3346), vom Spiel in jedem Bild gesetzt.
    void set_compare(const TipCompare& c) { compare_ = c; }

    // Ein Händler wurde angesprochen (portrait: Typ der Kreatur).
    void open(int merchant_type);
    void close();
    bool is_open() const { return open_; }
    ShopAsk ask() const { return ask_; }
    uint32_t ask_price() const { return price_; }
    int page() const { return page_; }
    // Der Gegenstand am Zeiger wartet auf die Antwort: der Zeiger zeigt solange den Pfeil.
    bool offering() const { return ask_ == ShopAsk::Sell; }

    MerchantFrame frame(Ui& ui, const HudInput& in, game::HeroCharacter& hero, rules::ShopStock& stock,
                        const rules::LootTables& tables);
    // Fenster und Waren, vor Hud::draw; Tooltip und Rückfrage danach, damit sie obenauf liegen.
    void draw(Ui& ui, game::HeroCharacter& hero, const rules::ShopStock& stock);
    void draw_overlay(Ui& ui, game::HeroCharacter& hero, const rules::ShopStock& stock);

    // Benannte Ziele für das Testskript ("click hud:NAME"): shop:X:Y, shoptab:N, yes, no, ok.
    static bool target(const std::string& name, const UiScale& us, float& sx, float& sy);

private:
    void answer(bool yes, game::HeroCharacter& hero, rules::ShopStock& stock, const rules::LootTables& tables,
                MerchantFrame& out);
    void draw_frame(Ui& ui);
    void draw_ask(Ui& ui, const game::HeroCharacter& hero);

    const HudImages* images_ = nullptr;
    ItemPictures* pictures_ = nullptr;
    TipCompare compare_;
    bool open_ = false, announce_ = false;
    int page_ = 0;
    int merchant_type_ = 0;
    ShopAsk ask_ = ShopAsk::None;
    uint32_t item_ = 0, price_ = 0;  // Ware (Kauf) bzw. Gegenstand des Helden (Verkauf)
    uint32_t hover_ = 0;             // Ware unter der Maus
    float mouse_x_ = -1, mouse_y_ = -1;
};

}  // namespace sacred::hud
