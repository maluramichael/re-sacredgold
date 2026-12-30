#pragma once
// The flames of the Dwarf's flamethrower 1085 (docs/combat/kampfkuenste.md "The fires of the gun arts"). Original:
// cParticleSystem_dwarf_flamethrower (type 1016: 0x7B34D0, run 0x7B35F0, draw 0x7B37A0, start 0x7B3870).
#include <vector>

#include "scene/spark_layers.h"

namespace sacred::scene {

// One use of the art: the flames stream from the muzzle and keep the way out it had when each left it; once the last
// is gone, the muzzle smokes.
class GunFlame {
public:
    // `muzzle` in the frame of `foot`, which stays where the art began.
    GunFlame(const GunSpot& foot, const Muzzle& muzzle);

    const GunSpot& foot() const { return foot_; }
    // The muzzle moved there in these `dt` seconds.
    void update(double dt, const Muzzle& muzzle, SparkDice& dice);
    // No more flames: his motion was broken off.
    void stop();
    void draw(const FxArt& art) const;

    // Both in the frame of the foot, the youngest last.
    const std::vector<Spark>& flames() const { return flames_; }
    const std::vector<Spark>& smoke() const { return smoke_; }
    bool over() const;

private:
    void emit_flames(double dt, const Muzzle& muzzle, SparkDice& dice);
    void emit_smoke(const Muzzle& muzzle, SparkDice& dice);

    GunSpot foot_;
    Muzzle muzzle_;  // after the last update
    double clock_ = 0;
    double flames_until_;
    int emitted_ = 0;
    double next_puff_ = 0;  // 0 while there are flames
    std::vector<Spark> flames_, smoke_;
};

}  // namespace sacred::scene
