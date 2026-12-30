#pragma once
// Particles of the effects read from the original (gun_fx.h): layers with a colour over their life, their start at a
// muzzle and their run, and the brush that draws them. The original's system: colours 0x763F50, run 0x7640C0, emission
// 0x764760, choice of a layer 0x7687F0, drawing 0x761B00.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "game/game.h"
#include "gfx/renderer.h"
#include "model/math3d.h"
#include "model/render.h"
#include "scene/particles.h"
#include "scene/texture_pages.h"

namespace sacred::scene {

// A point on the ground in world units and the height of the ground there (model units).
struct GunSpot {
    double ux = 0, uy = 0;
    float base = 0;
};

// The mouth of the cannon in the particles' frame (x to the right, y towards the viewer, z up) and its way out.
struct Muzzle {
    Vec3 at, along;  // along has the length 1
};

struct FxArt {
    Renderer& renderer;
    const game::View& view;
    TexturePages& pages;
    TextureLookup& lookup;
};

// Colours over a particle's life (0x763F50): from the first key to the last, `steps` of the life's 255 each.
struct RampKey {
    float r, g, b, a;
    int steps;  // up to this key from the one before
};
struct Ramp {
    const RampKey* keys;
    size_t count;
    BlendMode mode;  // how the picture in this colour goes over the world
};
uint32_t argb(float a, float r, float g, float b);
uint32_t ramp_colour(const Ramp& ramp, float life);

// One layer of a stream of particles, speeds along the muzzle.
struct SparkLayer {
    Ramp ramp;
    float share;  // of the particles: one over the layer's own interval (0x7687F0)
    float speed, speed_spread, place_spread;
    float g, g_spread, size, size_spread, spin;
    float life_rate, size_rate;
    float pull;  // back to the muzzle, a second
    float wind;  // along the muzzle, times the fall by g
};

struct SparkLayers {
    const SparkLayer* all;
    int count;
};

struct Spark {
    Particle p;
    uint8_t layer = 0;  // also its picture in the grid
};

class SparkDice {
public:
    float roll();  // 0 to 1
    float spread(float s) { return (roll() * 2.0f - 1.0f) * s; }

private:
    uint32_t seed_ = 0x1018u;
};

// A new particle at the muzzle, of a layer drawn with the weight of its share.
Spark make_spark(const SparkLayers& layers, const Muzzle& muzzle, SparkDice& dice);
// The common run of a particle (0x7640C0), and with the pull and the wind of its layer.
void move_spark(Particle& p, float dt, float size_rate);
void step_spark(Particle& p, const SparkLayer& layer, const Muzzle& muzzle, float dt);

template <typename Sparks>
void drop_dead(Sparks& sparks) {
    sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](const auto& s) { return !s.p.alive(); }),
                 sparks.end());
}

// Draws in the frame of one spot of the world.
class SparkBrush {
public:
    SparkBrush(const FxArt& art, const GunSpot& spot);

    Vertex at(const Vec3& p, float u, float v, uint32_t colour) const;
    static void quad(std::vector<Vertex>& tri, const Vertex (&q)[4]);
    void paint(const char* name, std::vector<Vertex>& tri, BlendMode mode) const;
    // A square lying on the ground (0x7631E0), the picture's top on the far side.
    void flat(const char* name, float half, uint32_t colour, BlendMode mode) const;
    // The sparks of one layer, facing the viewer; the picture is a grid of two by two with one cell a layer.
    void sparks(const char* name, const std::vector<Spark>& all, int layer, const Ramp& ramp) const;

private:
    const FxArt& art_;
    float unit_, ox_, oy_, base_;
};

}  // namespace sacred::scene
