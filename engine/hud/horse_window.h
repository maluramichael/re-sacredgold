#pragma once
// Pferdefenster (cUI_Horse 0x6BD2B0, docs/module-horses.md): ein dunkles Feld bei (256, 204), 512 x 360, mit dem
// Bildnis des Besitzers, den Werten des Pferdes in Zeilen von 24 Pixeln ab y 238 und drei Knöpfen am Fuß (Heilen,
// Handeln, Verlassen). Sofortmodus wie das Händlerfenster: erst before_hud() hier, dann Hud::frame mit dem Rest.
// Lage in virtuellen Pixeln der 1024x768-Fläche, oben links verankert.
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "gfx/viewport.h"

namespace sacred {
class Ui;
namespace game {
class GameSession;
}
namespace interact {
class Interaction;
}
}  // namespace sacred

namespace sacred::hud {

class HudImages;
struct HudInput;

const RectF kHorseWindow{256, 204, 512, 360};
RectF horse_heal_button();   // (266, 544) 120 x 22
RectF horse_deal_button();   // (442, 544) 140 x 22
RectF horse_leave_button();  // (648, 544) 100 x 22
// Bildnis eines Pferdehändlers nach dem Typ seiner Kreatur (0x4345C0), 900 als Rückfall.
int horse_trader_portrait(int creature_type);

struct HorseFrame {
    bool over_ui = false;
    bool click_used = false;
    bool escape_used = false;
    std::vector<uint32_t> sounds;
    std::string message;
};

class HorseWindow {
public:
    void set_images(const HudImages* img) { images_ = img; }
    // Vor Hud::frame: Eingabe der Knöpfe auswerten und aus `in` nehmen, was dem Fenster gehört.
    HorseFrame before_hud(Ui& ui, HudInput& in, interact::Interaction& interaction, game::GameSession& session);
    void draw(Ui& ui, const interact::Interaction& interaction, game::GameSession& session);
    bool is_open() const { return open_; }

    // Ziele fürs Testskript ("click hud:NAME"): horse:heal, horse:deal, horse:leave.
    static bool target(const std::string& name, const UiScale& us, float& sx, float& sy);

private:
    const HudImages* images_ = nullptr;
    bool open_ = false;
    uint32_t seen_ = 0;
    float mouse_x_ = -1, mouse_y_ = -1;
};

}  // namespace sacred::hud
