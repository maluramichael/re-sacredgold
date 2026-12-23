#pragma once
// The combat master's window (cUI_Master 0x6D1460, docs/module-hud.md "The combat master"): the pages COMBO and
// EXCHANGE, the master's portrait, and the inventory beside it. Immediate mode like the smith's window: before_hud()
// first, then Hud::frame with what is left. Places in virtual pixels of the 1024x768 screen, anchored top left.
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/types.h"
#include "gfx/viewport.h"

namespace sacred {
class Ui;
}
namespace sacred::game {
class HeroCharacter;
}
namespace sacred::interact {
class Interaction;
}

namespace sacred::hud {

class Hud;
class HudImages;
class ItemPictures;
struct HudInput;

constexpr RectF kMasterWindow{0, 0, 640, 336};
constexpr RectF kMasterSymbol{16, 92, 89, 88};
constexpr RectF kMasterButton{432, 212, 61, 60};
constexpr RectF kMasterResult{168, 200, 89, 88};
constexpr RectF kMasterArrowLeft{118, 214, 51, 59};
constexpr RectF kMasterArrowRight{256, 214, 51, 59};
RectF master_step(int i);
RectF master_slot(int i);

constexpr uint32_t kSoundMaster = 7110;  // the window and its pages show (14, 2, 32..34)
int master_portrait(int creature_type);

struct MasterFrame {
    bool over_ui = false;
    bool click_used = false;
    std::vector<uint32_t> sounds;
    std::string message;
};

// What the window works on.
struct MasterScene {
    Hud& hud;
    interact::Interaction& interaction;
    game::HeroCharacter& hero;
};

class MasterWindow {
public:
    void set_images(const HudImages* img) { images_ = img; }
    void set_pictures(ItemPictures* p) { pictures_ = p; }

    MasterFrame before_hud(Ui& ui, HudInput& in, const MasterScene& scene);
    bool is_open() const { return open_; }
    // 0: COMBO, 1: EXCHANGE.
    int page() const { return page_; }
    // Window and contents before Hud::draw, the tooltips after it.
    void draw(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero);
    void draw_overlay(Ui& ui, const Hud& hud, const interact::Interaction& interaction, game::HeroCharacter& hero);

    // Test script targets ("click hud:NAME"): master:tab:N, master:symbol, master:step:N, master:button (make and
    // exchange), master:slot:N, master:result, master:left, master:right.
    static bool target(const std::string& name, const UiScale& us, float& sx, float& sy);

private:
    bool over(const UiScale& us, const RectF& r) const;
    void press_combo(const UiScale& us, const HudInput& in, const MasterScene& scene, MasterFrame& out);
    void press_exchange(const UiScale& us, const HudInput& in, const MasterScene& scene, MasterFrame& out);
    // false: the press was not on one of the four rune slots.
    bool press_rune_slot(const UiScale& us, const MasterScene& scene);
    void combo_hints(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero);
    void exchange_hints(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero);
    void draw_combo(Ui& ui, const Hud& hud, const interact::Interaction& interaction, game::HeroCharacter& hero);
    void draw_exchange(Ui& ui, const interact::Interaction& interaction, game::HeroCharacter& hero);

    const HudImages* images_ = nullptr;
    ItemPictures* pictures_ = nullptr;
    const Hud* hud_ = nullptr;  // the pointer's combo, for drawing
    bool open_ = false;
    int page_ = 0;
    uint32_t seen_ = 0;  // MasterState::serial of the open window
    float mouse_x_ = -1, mouse_y_ = -1;
};

}  // namespace sacred::hud
