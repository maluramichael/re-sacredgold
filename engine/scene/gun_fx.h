#pragma once
// The fires of the Dwarf's gun arts (docs/combat/kampfkuenste.md "The fires of the gun arts"). Original:
// cParticleSystem_dwarf_shoot (type 1017, the cannon: 0x7B40D0, run 0x7B41B0, draw 0x7B4410, start 0x7B4480),
// cParticleSystem_dwarf_grenade (type 1018, the mortar: 0x7B4CB0, 0x7B4DC0, 0x7B5080, 0x7B50F0),
// cParticleSystem_grenadeimpact (type 1020: 0x7B67E0, 0x7B6BE0, 0x7B6DD0, 0x7B70A0) and cParticleSystem_shoot_impact
// (type 1151, a creature the cannon strikes: 0x7B9020, 0x7B90B0, 0x7B9110, 0x7B9180). The flamethrower: gun_flame.h.
#include <cstdint>
#include <vector>

#include "scene/gun_flame.h"
#include "scene/lighting.h"
#include "scene/spark_layers.h"
#include "scene/world_scene.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::scene {

class ActorModels;

// Flash, cloud, ring of flames and crater `t` seconds after the impact (0x7B6BE0). Sizes in model units.
struct ImpactLook {
    float flash_half = 0, flash_alpha = 0;
    float cloud_half = 0, cloud_alpha = 0;
    float flames_scale = 0, flames_alpha = 0;
    float crater_alpha = 0;
};
ImpactLook impact_look(double t);

// The cannon on his back: where he stands, and its muzzle in the frame of that spot.
struct GunMouth {
    GunSpot foot;
    Muzzle muzzle;
    bool in_motion = true;  // an art plays: the flames need it
};

class GunFx {
public:
    using Art = FxArt;

    // Moves on by `dt` with the flames at the cannon's muzzle, then takes the new shots on the hero's floor.
    void update(double dt, game::GameSession& s, ActorModels& models);
    // The shots of his arts on the hero's floor; the muzzle is where the cannon's bone is now.
    void take(game::GameSession& s, ActorModels& models);
    void fire(const GunSpot& foot, const Muzzle& muzzle);
    void impact(const GunSpot& at);
    void flame(const GunMouth& from);
    // At the neck of a struck creature, `along` the shot's way.
    void hit(const GunSpot& foot, const Muzzle& neck);
    void update(double dt, const GunMouth& now = {});  // `now`: where the flames come from

    // The craters lie on the ground under the figures and are darkened with the world.
    void add_craters(const Art& art, std::vector<SceneObject>& out) const;
    // All the rest, after the light of the world; only the ring of flames and the hits take its colour.
    void draw(const Art& art, const WorldLight& light) const;

    bool any() const { return !shots_.empty() || !impacts_.empty() || !flames_.empty() || !hits_.empty(); }
    size_t sparks(int layer) const;  // of the shots and impacts
    const std::vector<GunFlame>& flames() const { return flames_; }
    size_t hits() const { return hits_.size(); }
    void clear();

private:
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
    struct Hit {
        GunSpot foot;
        Muzzle neck;
        std::vector<Spark> sparks;
    };
    struct FlameTint {
        float scale;
        uint32_t colour;
    };

    static void draw_flames(const SparkBrush& brush, const std::vector<Flame>& all, const FlameTint& look);
    void emit(Shot& shot, double until);
    void update_flames(double dt, const GunMouth& now);

    std::vector<Shot> shots_;
    std::vector<Impact> impacts_;
    std::vector<GunFlame> flames_;
    std::vector<Hit> hits_;
    SparkDice dice_;
};

}  // namespace sacred::scene
