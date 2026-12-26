#pragma once
// The sight of the forge's ritual (quest 72 and 73), docs/module-game.md "The forge's ritual". Original:
// cParticleSystem_forgeelem (types 911 to 915: start 0x7A72E0 and 0x7A7C30, run 0x7A7500, draw 0x7A7720) and
// cParticleSystem_forgebeam (type 916: 0x7A7C80, 0x7A8430, run 0x7A7F50, draw 0x7A8030).
//
// Everything is a function of the time since an element was laid or signalled, so nothing but the elements themselves
// is saved (game/forge.h). Columns, squares and the beam are drawn after the light of the world, untinted by the night,
// without a depth test (the engine's other effects do the same); the models stand in the world's lists.
#include <cstdint>
#include <memory>
#include <vector>

#include "game/game.h"
#include "gfx/renderer.h"
#include "model/render.h"
#include "scene/lighting.h"
#include "scene/texture_pages.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::scene {

class ActorModels;
struct SceneObject;

struct ForgeLook {
    float scale = 1;   // of the column, the yellow ring and the model's width
    float fade = 0;    // of the column's height, the glow and the model's width
    double after = -1;  // seconds since it was gone, below 0 while it is there
    bool shown() const { return after < 0; }
};

// age: seconds since it was laid; signalled: seconds since its signal, below 0 before it.
ForgeLook forge_element(double age, double signalled);
// Amplitude of the screen's quake in pixels, `after` seconds after the air's element has gone.
float forge_quake(double after);
// Fade of the beam t seconds after its start, 0 outside its life.
float forge_beam_fade(double t);
constexpr double kForgeBeamStart = 10.0;  // seconds after the air's element has gone (0x7A7689)

class ForgeFx {
public:
    // What a frame of the logic brings: sounds to play once and the shake of the camera in world pixels.
    struct Frame {
        std::vector<uint32_t> sounds;
        float shake_x = 0, shake_y = 0;
    };
    // Reads the elements on the hero's floor.
    Frame update(game::GameSession& s);
    // The elements' models, for the world's lists.
    void collect(ActorModels& models, const game::View& v, double now, TexturePages& pages, TextureLookup& lookup,
                 std::vector<SceneObject>& out) const;
    // The beam's light while it stands (500, 0x7A7DDA).
    void add_lights(std::vector<LightSource>& lights) const;
    void draw(Renderer& r, const game::View& v, TexturePages& pages, TextureLookup& lookup) const;

    bool any() const { return !elements_.empty() || beam_fade_ > 0; }

private:
    struct Element {
        double ux = 0, uy = 0, base = 0;
        int cx = 0, cy = 0, variant = 0;
        ForgeLook look;
    };
    float roll();  // -1 to 1

    std::vector<Element> elements_;  // shown ones only
    double time_ = 0;                // of the session: the models' turn, the sweep of the columns
    double beam_time_ = 0, beam_base_ = 0;
    float beam_fade_ = 0;
    bool beam_heard_ = false;
    double next_rumble_ = 0;
    uint32_t seed_ = 0x916u;
};

}  // namespace sacred::scene
