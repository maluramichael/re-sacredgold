#pragma once
// Darstellung der Wegpunkte (engine/interact/portals.h, docs/module-interact.md "Wegpunkte"): die Tore, die die
// Skripte gesetzt haben, und das Auswahlfenster. Die Liste folgt dem Original (Titel, eine Zeile je Ziel, weiß, unter
// dem Zeiger 0xFFFFFF80, nicht freigeschaltet 0xFF3F3F3F). Eigene Festlegungen: Lage und Rahmen des Fensters, die
// Zeile zum Schließen und das Tor als flaches Oval statt des Effekts des Originals.
#include <cstdint>
#include <vector>

#include "game/game.h"
#include "interact/interaction.h"
#include "ui/ui.h"

namespace sacred {

class PortalView {
public:
    // Zeichnet Tore und Fenster und bedient die Zeilen. Nach der Welt rufen.
    void frame(Ui& ui, interact::Interaction& in, game::GameSession& s, const game::View& view, const UiInput& input);
    // Bildschirmpunkt über dem offenen Fenster (Stand des letzten Bilds): der Klick gehört nicht der Welt.
    bool over(const interact::Interaction& in, float mx, float my) const;
    // Tor unter dem Bildschirmpunkt, 0 ohne.
    uint32_t pick_gate(float mx, float my) const;
    // Die Auswahl läuft auf der Weltkarte (Einstellung waypoint_map, hud/world_map.h Reise-Karte): die Liste bleibt
    // weg.
    void set_map_mode(bool on) { map_mode_ = on; }

private:
    struct Gate {
        uint32_t id = 0;
        RectF box{};  // Bildschirm
    };
    std::vector<Gate> gates_;
    RectF window_{};  // Bildschirm, w = 0 ohne
    bool map_mode_ = false;
    void draw_gates(Ui& ui, game::GameSession& s, const game::View& view);
    void draw_list(Ui& ui, interact::Interaction& in, const UiInput& input);
};

}  // namespace sacred
