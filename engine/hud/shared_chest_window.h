#pragma once
// Fenster der gemeinsamen Truhe (modernes Extra, Karte 3349, game/shared_chest.h): ein Raster 20 x 8 wie der Rucksack,
// darunter das Inventar des Helden. Sofortmodus wie hud::MerchantWindow und
// hud::SmithWindow: erst before_hud() hier, dann Hud::frame mit dem, was übrig bleibt. Eigene Gestaltung aus Stücken
// des Händlerfensters (Zellen 165, Randstücke 21 und 34), das Original hat kein solches Fenster.
//
// Bedienung: ein Klick auf einen Gegenstand im Rucksack legt ihn in die Truhe, ein Klick auf einen Gegenstand der
// Truhe nimmt ihn in den Rucksack, ein Klick in die Truhe mit einem Gegenstand am Zeiger legt diesen ein. Das
// Inventar bleibt offen; schließt es der Spieler (I, Esc), geht auch dieses Fenster zu. Jeder Klick ist ein Vorgang
// aus game/shared_chest_move.h mit seinen zwei Schreibvorgängen (erst Truhe, dann Spielstand beim Einlegen, umgekehrt
// beim Entnehmen). Lage in virtuellen Pixeln der 1024x768-Fläche, oben links verankert (Panel::Merchant).
#include <cstdint>
#include <string>

#include "game/shared_chest.h"
#include "game/shared_chest_move.h"
#include "gfx/types.h"
#include "gfx/viewport.h"
#include "hud/hud_text.h"

namespace sacred {
class Ui;
namespace game {
class HeroCharacter;
}
}  // namespace sacred

namespace sacred::hud {

class Hud;
class HudImages;
class ItemPictures;
struct HudInput;

// Fenster 640 x 312: Kopf mit dem Titel, Raster 20 x 8 Zellen ab (0, 52). Die Reiter des Rucksacks beginnen bei 352.
constexpr RectF kChestWindow{0, 0, 640, 312};
constexpr float kChestGridY = 52;
RectF chest_cell(int x, int y);

// Was das Fenster je Bild braucht: Held, Truhe und die zwei Schreibvorgänge (game/shared_chest_move.h).
struct ChestSession {
    game::HeroCharacter& hero;
    game::SharedChest& chest;
    const game::ChestIo& io;
};

struct ChestFrame {
    bool over_ui = false;     // Maus über dem Fenster: kein Laufen
    bool click_used = false;  // der Klick gehört dem Fenster
    std::string message;      // was geschah (Log); leer ohne Vorgang
};

class SharedChestWindow {
public:
    void set_images(const HudImages* img) { images_ = img; }
    void set_pictures(ItemPictures* p) { pictures_ = p; }
    // Gegenstandsvergleich im Tooltip (hud_text.h, Karte 3346) und die Sprache der Wörter dieses Fensters.
    void set_compare(const TipCompare& c) { compare_ = c; }
    void open() { open_ = announce_ = true; }
    void close() { open_ = announce_ = false; }
    bool is_open() const { return open_; }

    // Vor Hud::frame: Fenster öffnen, Eingabe auswerten und aus `in` nehmen, was ihm gehört.
    ChestFrame before_hud(Ui& ui, HudInput& in, Hud& hud, const ChestSession& session);
    // Fenster und Inhalt vor Hud::draw, Tooltip und Meldung danach.
    void draw(Ui& ui, game::HeroCharacter& hero, const game::SharedChest& chest);
    void draw_overlay(Ui& ui, game::HeroCharacter& hero, const game::SharedChest& chest);

    // Benannte Ziele für das Testskript ("click hud:NAME"): chest:X:Y.
    static bool target(const std::string& name, const UiScale& us, float& sx, float& sy);

private:
    // Was ein Klick braucht: Held, Truhe, die zwei Schreibvorgänge und die Antwort des Bildes.
    struct Env {
        game::HeroCharacter& hero;
        game::SharedChest& chest;
        const game::ChestIo& io;
        ChestFrame& out;
    };
    void click_chest(float vx, float vy, Env& e);
    void click_backpack(float vx, float vy, Env& e);
    enum class Act : uint8_t { Deposit, Withdraw };
    void report(game::ChestMove r, Act act, ChestFrame& out);
    void draw_frame(Ui& ui);

    const HudImages* images_ = nullptr;
    ItemPictures* pictures_ = nullptr;
    TipCompare compare_;
    bool open_ = false, announce_ = false;
    uint32_t hover_ = 0;  // Seriennummer unter der Maus
    float mouse_x_ = -1, mouse_y_ = -1;
    std::string note_;
    double note_left_ = 0;
};

}  // namespace sacred::hud
