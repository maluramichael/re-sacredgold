#include "ground_tip.h"

#include "game/hero_character.h"
#include "hud/hud.h"

namespace sacred {

std::vector<hud::TipLine> ground_compare_lines(const interact::Interaction& in, const InteractHover& hover,
                                               game::GameSession& s, const hud::TipCompare& mode) {
    if (!mode.on || !hover.valid() || hover.kind != scene::ActorHit::Object || !s.has_character()) return {};
    const interact::GroundItem* g = in.ground_item(hover.id);
    // Gold und Questgegenstände (gehen nicht in den Rucksack) vergleicht niemand.
    if (!g || g->item.gold > 0 || g->quest) return {};
    const game::InventoryItem it = game::make_inventory_item(s.data(), g->item.type, &g->item.values);
    return hud::compare_lines(s.data(), it, s.character(), mode);
}

void draw_ground_tip(Ui& ui, const hud::HudImages& images, const std::vector<hud::TipLine>& lines, const UiInput& in) {
    if (lines.empty() || !ui.renderer()) return;
    const float sc = ui.scale().scale;
    // Unter dem Zeiger, links bündig (Anker oben links: virtuelle Pixel vom Schirmrand), mit Rand.
    const bool centered = false;
    hud::draw_tip_box(ui, images, lines, pointer_pixel(in.mouse_x) / sc + 18.0f, pointer_pixel(in.mouse_y) / sc + 26.0f,
                      Anchor::TopLeft, centered);
}

}  // namespace sacred
