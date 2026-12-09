#pragma once
// Gegenstandsvergleich für liegende Gegenstände (Karte 3346, hud/hud_text.h): zeigt der Zeiger auf das Schild eines
// Gegenstands am Boden, stehen unter dem Zeiger die Zeilen des Vergleichs mit dem Getragenen (besser grün, schlechter
// rot). Der Tooltip des Originals kennt liegende Gegenstände nicht, hier kommen nur die Vergleichszeilen.
#include "game/game.h"
#include "hud/hud_images.h"
#include "hud/hud_text.h"
#include "interact/interaction.h"
#include "interact_view.h"
#include "ui/ui.h"

namespace sacred {

// Zeilen des Vergleichs für das Ziel unter dem Zeiger; leer, wenn es kein liegender Gegenstand ist (Gold, Quest) oder
// es nichts zu vergleichen gibt.
std::vector<hud::TipLine> ground_compare_lines(const interact::Interaction& in, const InteractHover& hover,
                                               game::GameSession& s, const hud::TipCompare& mode);

// Zeichnet die Zeilen an den Zeiger (Bildschirmpixel mouse_x, mouse_y).
void draw_ground_tip(Ui& ui, const hud::HudImages& images, const std::vector<hud::TipLine>& lines, float mouse_x,
                     float mouse_y);

}  // namespace sacred
