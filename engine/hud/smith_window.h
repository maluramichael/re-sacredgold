#pragma once
// Schmiedefenster (cUI_Blacksmith 0x6A1FD0, docs/module-smith.md): Raster 3 x 5 für den Gegenstand, vier Sockel,
// die drei Knöpfe der Upgrades, der Arbeitsknopf mit Preis und das Bildnis des Schmieds; dazu der Knopf des Zwergs
// im Ausrüstungsfenster. Sofortmodus wie das Händlerfenster: erst frame() hier, dann Hud::frame mit dem Rest.
// Lage in virtuellen Pixeln der 1024x768-Fläche, oben links verankert.
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "gfx/viewport.h"

namespace sacred {
class Ui;
namespace game {
class HeroCharacter;
}
namespace interact {
class Interaction;
}
}  // namespace sacred

namespace sacred::hud {

class Hud;
class HudImages;
class ItemPictures;
struct HudInput;

// Fenster 640 x 352; Raster 3 x 5 bei (16, 64), Sockel ab x 16 alle 88 bei y 232, Knöpfe 61 x 60.
const RectF kSmithWindow{0, 0, 640, 352};
const RectF kSmithGrid{16, 64, 96, 160};
RectF smith_socket(int i);
RectF smith_button(int i);  // 0 Schleifen, 1 Härten, 2 Veredeln
RectF smith_work_button();
// Knopf "Schmieden" des Zwergs im Ausrüstungsfenster (0x6BAC80: (190, 105) im Fenster).
RectF smith_own_button();

constexpr uint32_t kSoundSmith = 7108;  // beim Öffnen und bei der Arbeit (14, 2, 0x1E)
// Bildnis eines Schmieds nach dem Typ seiner Kreatur (0x4345C0), 900 als Rückfall.
int smith_portrait(int creature_type);

struct SmithFrame {
    bool over_ui = false;
    bool click_used = false;
    std::vector<uint32_t> sounds;
    std::string message;
};

class SmithWindow {
public:
    void set_images(const HudImages* img) { images_ = img; }
    void set_pictures(ItemPictures* p) { pictures_ = p; }

    // Vor Hud::frame: Fenster öffnen und schließen, Eingabe auswerten und aus `in` nehmen, was ihm gehört.
    SmithFrame before_hud(Ui& ui, HudInput& in, Hud& hud, interact::Interaction& interaction,
                          game::HeroCharacter& hero);
    bool is_open() const { return open_; }
    // Fenster und Inhalt vor Hud::draw; Tooltip, Knopf des Zwergs und das Upgrade am Zeiger danach.
    void draw(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero);
    void draw_overlay(Ui& ui, const Hud& hud, const interact::Interaction& interaction, game::HeroCharacter& hero);
    // Das Upgrade hängt am Zeiger (statt des Pfeils).
    bool holding_upgrade(const interact::Interaction& interaction) const;

    // Benannte Ziele für das Testskript ("click hud:NAME"): smith:grid:X:Y, smith:socket:N, smith:button:N,
    // smith:work, smith:own.
    static bool target(const std::string& name, const UiScale& us, float& sx, float& sy);

private:
    void draw_frame(Ui& ui);

    const HudImages* images_ = nullptr;
    ItemPictures* pictures_ = nullptr;
    bool open_ = false;
    uint32_t seen_ = 0;  // SmithState::serial des offenen Fensters
    float mouse_x_ = -1, mouse_y_ = -1;
};

}  // namespace sacred::hud
