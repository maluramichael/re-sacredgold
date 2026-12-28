#pragma once
// The fires of the Dwarf's gun arts (docs/combat/kampfkuenste.md "The fires of the gun arts"). Original:
// cParticleSystem_dwarf_shoot (type 1017, the cannon: 0x7B40D0, run 0x7B41B0, draw 0x7B4410, start 0x7B4480),
// cParticleSystem_dwarf_grenade (type 1018, the mortar: 0x7B4CB0, 0x7B4DC0, 0x7B5080, 0x7B50F0) and
// cParticleSystem_grenadeimpact (type 1020: 0x7B67E0, 0x7B6BE0, 0x7B6DD0, 0x7B70A0).
#include <cstdint>
#include <vector>

#include "game/game.h"
#include "gfx/renderer.h"
#include "model/math3d.h"
#include "model/render.h"
#include "scene/lighting.h"
#include "scene/particles.h"
#include "scene/texture_pages.h"
#include "scene/world_scene.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::scene {

class ActorModels;

// A point on the ground in world units and the height of the ground there (model units).
struct GunSpot {
    double ux = 0, uy = 0;
    float base = 0;
};

// The mouth of the cannon in the particles' frame (x to the right, y towards the viewer, z up) and its way out.
struct Muzzle {
    Vec3 at, along;  // along has the length 1
};

// Flash, cloud, ring of flames and crater `t` seconds after the impact (0x7B6BE0). Sizes in model units.
struct ImpactLook {
    float flash_half = 0, flash_alpha = 0;
    float cloud_half = 0, cloud_alpha = 0;
    float flames_scale = 0, flames_alpha = 0;
    float crater_alpha = 0;
    float quake = 0;  // amplitude of the screen's shake in pixels
};
ImpactLook impact_look(double t);

class GunFx {
public:
    struct Art {
        Renderer& renderer;
        const game::View& view;
        TexturePages& pages;
        TextureLookup& lookup;
    };

    // The shots of his arts on the hero's floor; the muzzle is where the cannon's bone is now.
    void take(game::GameSession& s, ActorModels& models);
    void fire(const GunSpot& foot, const Muzzle& muzzle);
    void impact(const GunSpot& at);
    void update(double dt);

    // The craters lie on the ground under the figures and are darkened with the world.
    void add_craters(const Art& art, std::vector<SceneObject>& out) const;
    // All the rest, after the light of the world; only the ring of flames takes its colour.
    void draw(const Art& art, const WorldLight& light) const;

    // A new offset of the screen in pixels, 0 without a quake.
    Vec3 shake();
    bool any() const { return !shots_.empty() || !impacts_.empty(); }
    size_t sparks(int layer) const;
    void clear();

private:
    struct Spark {
        Particle p;
        uint8_t layer = 0;  // also its picture in the grid
    };
    struct Shot {
        GunSpot foot;
        Muzzle muzzle;
        double clock = 0;
        int emitted = 0;
        std::vector<Spark> sparks;
    };
    struct Flame {
        float cs = 1, sn = 0;  // its turn about the upright
        float width = 1, top = 0;
        uint8_t picture = 0;
    };
    struct Impact {
        GunSpot spot;
        double clock = 0;
        bool second_crater = false;
        std::vector<Flame> flames;
        std::vector<Spark> sparks;
    };
    struct Brush;

    float roll();  // 0 to 1
    float spread(float s) { return (roll() * 2.0f - 1.0f) * s; }
    Spark shot_spark(const Shot& shot);
    void emit(Shot& shot, double until);

    std::vector<Shot> shots_;
    std::vector<Impact> impacts_;
    uint32_t seed_ = 0x1018u;
};

}  // namespace sacred::scene
