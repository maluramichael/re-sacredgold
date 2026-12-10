#pragma once
// Beide Karten für die Spielsitzung (wie TradeScreen für den Händler): hält Texturen und Weltkartenfenster und holt,
// was sie zeigen, aus der Sitzung. So bleibt der Anschluss in app/game_shell.cpp klein.
#include <string>

#include "hud/map_view.h"
#include "hud/world_map.h"

namespace sacred {
class Renderer;
class TextureArchive;
class Ui;
namespace game {
class GameSession;
}
namespace interact {
class Interaction;
}
}  // namespace sacred

namespace sacred::hud {

class Hud;
class HudImages;
struct HudInput;

// Was die Minikarte außer der Sitzung braucht.
struct MinimapView {
    double day_minutes = 0;
    bool fog_opaque = true;
};

class MapScreens {
public:
    void set_assets(const HudImages* images, const TextureArchive* textures) {
        images_ = images;
        textures_.set_archive(textures);
    }
    WorldMapWindow& world() { return world_; }
    const WorldMapWindow& world() const { return world_; }
    bool world_open() const { return world_.is_open(); }
    // Vor dem Abbau des Renderers, wenn die Karten weiterleben: die geladenen Bilder freigeben.
    void release(Renderer& r) { textures_.release(r); }
    void reset() {  // neues Spiel, Laden, Hauptmenü
        world_.reset();
        overview_ = false;
    }

    // Vor den anderen Fenstern und vor Hud::frame: M, Knopf Karte, Esc, Klicks der Weltkarte, Tab. blocked: Dialog
    // oder Händler offen.
    MapFrame before_hud(Ui& ui, HudInput& in, const MapInput& map, Hud& hud, game::GameSession& s, bool blocked);
    bool overview_shown() const { return overview_; }
    // Übersichtskarte, über der Oberfläche und unter dem Questbuch.
    void draw_overview(Ui& ui, game::GameSession& s, const interact::Interaction* in, double day_minutes, int map_alpha,
                       bool fog_opaque);
    // Minikarte (Einstellung minimap), nicht neben der Übersichtskarte und der Weltkarte.
    void draw_minimap(Ui& ui, game::GameSession& s, const interact::Interaction* in, MinimapView view);
    // Weltkarte über allem Übrigen.
    void draw_world(Ui& ui, game::GameSession& s, const interact::Interaction* in, double day_minutes);
    // Reise-Karte der Teleportersteine (#3748, Einstellung waypoint_map): öffnet die Weltkarte mit den Steinen der
    // Hauptwelt zur Wahl (Liste portal_list(false), freigeschaltet nach in.teleporters()). Schließt Inventar und
    // Übersichtskarte wie das Öffnen mit M. Die Wahl kommt als MapFrame::stone aus before_hud.
    void open_stones(Ui& ui, Hud& hud, game::GameSession& s, interact::Interaction& in);
    bool draw_cursor(Ui& ui, float mouse_x, float mouse_y) {
        return world_.draw_cursor(ui, textures_, mouse_x, mouse_y);
    }
    // Kompassnadeln der Leiste: Nebenquest innen, Nadel der Weltkarte außen.
    void set_compass(Hud& hud, const game::GameSession& s, const interact::Interaction* in) const;

private:
    const HudImages* images_ = nullptr;
    MapTextures textures_;
    WorldMapWindow world_;
    bool overview_ = false;
};

}  // namespace sacred::hud
