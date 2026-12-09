#pragma once
// Fenster der Weltkarte (UI_WND_MEGAMAP, cUI_Megamap; docs/module-hud.md "Karten"): Bilder UI_WORLDMAP*, Ortsnamen,
// Teleporter, Grenze des betretenen Lands, Held, Nadel, Quests, Lupe beim Halten der linken Taste, Rahmen und die
// zwei Knöpfe. Taste M und der Knopf Karte der Leiste öffnen und schließen, Esc schließt. Sofortmodus wie
// QuestBookWindow: before_hud() wertet die Eingabe aus (ohne Renderer), draw() zeichnet.
//
// Das Original zeigt die Karte über den ganzen Schirm von 1024 x 768. Hier füllt sie die freie Auflösung: Ausschnitt
// und Rahmen wachsen mit, Ornament und Knöpfe bleiben unten mittig.
#include <string>
#include <vector>

#include "gfx/types.h"
#include "gfx/viewport.h"

namespace sacred {
class Ui;
struct GameData;
namespace game {
class ExploredMap;
}
}  // namespace sacred

namespace sacred::hud {

class Hud;
class HudImages;
class MapTextures;
struct HudInput;
struct MapScene;

struct MapInput {
    bool left_down = false, right_down = false;
    bool key_m = false;
    bool overview_held = false;  // Tab oder mittlere Taste
};

// Teleporterstein zur Wahl auf der Weltkarte (Einstellung waypoint_map, #3748).
struct MapStone {
    int id = 0;
    int cx = 0, cy = 0;     // Zelle des Steins
    bool unlocked = false;  // nur freigeschaltete lassen sich wählen
    std::string label;      // Name des Ziels (UI_PORTAL_*)
};

struct MapFrame {
    int stone = -1;  // Kennung des Steins, auf den in der Reise-Karte geklickt wurde, sonst -1
    bool over_ui = false;
    bool click_used = false;
    bool escape_used = false;
    bool opened = false;  // gerade geöffnet: das Questbuch schließen
};

class WorldMapWindow {
public:
    bool is_open() const { return open_; }
    void reset();  // neues Spiel oder Laden
    // Öffnet mit dem Helden (Welteinheiten) in der Mitte.
    void open(const UiScale& us, double hero_x, double hero_y);
    void close();
    // Reise-Karte (#3748): die Weltkarte als Auswahl eines Teleportersteins. Die freigeschalteten Steine stehen mit
    // Namen auf der Karte, ein Klick darauf meldet MapFrame::stone; die Karte schließt der Aufrufer. Schließen und
    // Esc wie sonst. Die Zeichen der betretenen Sektoren fehlen dann (die Steine ersetzen sie).
    void open_travel(const UiScale& us, double hero_x, double hero_y, std::vector<MapStone> stones, std::string title);
    bool travel() const { return travel_; }

    // Vor Hud::frame. blocked: ein Dialog oder Händler ist offen, M öffnet dann nicht. Was die Karte nimmt, fehlt
    // danach in in (die anderen Buchstaben tun bei offener Karte nichts).
    MapFrame before_hud(const UiScale& us, HudInput& in, const MapInput& map, game::ExploredMap& explored,
                        double hero_x, double hero_y, bool blocked);
    void draw(Ui& ui, const HudImages& img, MapTextures& tex, const MapScene& scene, const GameData& gd) const;
    // Im Nadelmodus ist die Nadel der Zeiger. false: den gewöhnlichen Zeiger zeichnen.
    bool draw_cursor(Ui& ui, MapTextures& tex, float mouse_x, float mouse_y) const;

    double scroll_x() const { return scroll_x_; }
    double scroll_y() const { return scroll_y_; }
    bool pin_mode() const { return pin_mode_; }
    float lens() const { return lens_; }  // 0 zu bis 1 ganz eingeblendet

    // Bildschirmpunkt eines Punkts in Welteinheiten bei offener Karte.
    void screen_of(const UiScale& us, double ux, double uy, float& sx, float& sy) const;
    // Benannte Ziele für Tests und Testskript: map:close, map:pin (die Knöpfe).
    static bool target(const std::string& name, const UiScale& us, float& sx, float& sy);

private:
    void clamp(const UiScale& us);
    int stone_at(const UiScale& us, float mx, float my) const;  // freigeschalteter Stein unter dem Zeiger, sonst -1

    bool open_ = false;
    bool travel_ = false;
    std::vector<MapStone> stones_;
    std::string travel_title_;
    bool pin_mode_ = false;
    bool lens_press_ = false;  // der laufende Druck der linken Taste zeigt die Lupe
    bool was_left_ = false;
    float lens_ = 0;
    double scroll_x_ = 0, scroll_y_ = 0;  // Kartenpixel der linken oberen Ecke des Schirms
    float mouse_x_ = -1, mouse_y_ = -1;
    float drag_x_ = -1, drag_y_ = -1;
};

}  // namespace sacred::hud
