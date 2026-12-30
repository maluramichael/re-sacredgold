#include "scene/gun_flame.h"

#include <algorithm>
#include <iterator>

namespace sacred::scene {

namespace {

constexpr double kCastRate = 1.2;                 // of the art (+0x3E6, 120)
constexpr double kFlamesFor = 3.25 / kCastRate;   // seconds (0x898C60)
constexpr double kSmokeUntil = 6.25 / kCastRate;  // since the start (0x898C5C)
constexpr double kFlameEvery = 0.003;             // the first layer's interval paces all three (0x764760)
constexpr double kPuffEvery = 0.05;

constexpr RampKey kSootRamp[] = {
    {0.199f, 0.195f, 0.188f, 0, 0},        {0.223f, 0.129f, 0, 0, 10}, {0.18f, 0.059f, 0.063f, 0.887f, 10},
    {0.094f, 0.023f, 0.023f, 0.199f, 201}, {0, 0, 0, 0.051f, 30},      {0, 0, 0, 0, 5}};
constexpr RampKey kYellowRamp[] = {{0.203f, 0.203f, 0.203f, 0, 0},
                                   {0.531f, 0.461f, 0.008f, 0, 13},
                                   {0.977f, 0.926f, 0.785f, 1, 13},
                                   {1, 0.957f, 0.832f, 1, 179},
                                   {0, 0, 0, 0, 37},
                                   {0, 0, 0, 0, 14}};
constexpr RampKey kOrangeRamp[] = {{0.531f, 0.285f, 0.039f, 0, 0},
                                   {0.531f, 0.285f, 0.039f, 0, 10},
                                   {0.531f, 0.285f, 0.039f, 0.531f, 10},
                                   {0.531f, 0.285f, 0.039f, 0.531f, 185},
                                   {0, 0, 0, 0, 39},
                                   {0, 0, 0, 0, 12}};
constexpr RampKey kPuffRamp[] = {
    {0.117f, 0.117f, 0.117f, 0, 0}, {0.117f, 0.117f, 0.117f, 1, 10}, {0, 0, 0, 0.938f, 160}, {0, 0, 0, 0, 86}};

// The layers of 0x7B3870 and what they do not share.
struct FlameLook {
    float speed_spread, size_spread, size_rate, turn;
};
constexpr SparkLayer flame_layer(const Ramp& ramp, float interval, const FlameLook& look) {
    SparkLayer l{};
    l.ramp = ramp;
    l.share = 1.0f / interval;
    l.speed = 200;
    l.speed_spread = look.speed_spread;
    l.size = 2;
    l.size_spread = look.size_spread;
    l.size_rate = look.size_rate;
    l.turn = look.turn;
    l.spin = 3;
    l.life_rate = -250;
    return l;
}
constexpr SparkLayer kFlameLayers[] = {
    flame_layer({kSootRamp, std::size(kSootRamp), BlendMode::Alpha}, 0.003f, {5, 1, 13, 4}),
    flame_layer({kYellowRamp, std::size(kYellowRamp), BlendMode::Additive}, 0.001f, {8, 1, 4, 3}),
    flame_layer({kOrangeRamp, std::size(kOrangeRamp), BlendMode::Additive}, 0.001f, {10, 0.7f, 20, 3})};
constexpr SparkLayers kFlame{kFlameLayers, int(std::size(kFlameLayers))};

constexpr SparkLayer puff_layer() {
    SparkLayer l{};
    l.ramp = {kPuffRamp, std::size(kPuffRamp), BlendMode::Alpha};
    l.share = 1;
    l.speed_spread = 1;
    l.g = -55;
    l.g_spread = 10;
    l.size = 1;
    l.size_rate = 4;
    l.spin = 10;
    l.life_rate = -200;
    return l;
}
constexpr SparkLayer kPuffLayer = puff_layer();
constexpr SparkLayers kPuff{&kPuffLayer, 1};

}  // namespace

GunFlame::GunFlame(const GunSpot& foot, const Muzzle& muzzle)
    : foot_(foot), muzzle_(muzzle), flames_until_(kFlamesFor) {}

void GunFlame::stop() {
    flames_until_ = (std::min)(flames_until_, clock_);
}

void GunFlame::update(double dt, const Muzzle& muzzle, SparkDice& dice) {
    if (dt <= 0) return;
    for (Spark& s : flames_) step_spark(s.p, kFlameLayers[s.layer], muzzle, float(dt));
    for (Spark& s : smoke_) step_spark(s.p, kPuffLayer, muzzle, float(dt));
    clock_ += dt;
    if (next_puff_ <= 0)
        emit_flames(dt, muzzle, dice);
    else
        emit_smoke(muzzle, dice);
    drop_dead(flames_);
    drop_dead(smoke_);
    if (next_puff_ <= 0 && clock_ >= flames_until_ && flames_.empty()) next_puff_ = clock_ + kPuffEvery;
    muzzle_ = muzzle;
}

// The flames due by now, each from where the muzzle was at its moment (0x764760).
void GunFlame::emit_flames(double dt, const Muzzle& muzzle, SparkDice& dice) {
    const double until = (std::min)(clock_, flames_until_);
    for (; double(emitted_ + 1) * kFlameEvery <= until; ++emitted_) {
        const double age = clock_ - double(emitted_ + 1) * kFlameEvery;
        const Muzzle then{muzzle.at + (muzzle_.at - muzzle.at) * float(age / dt), muzzle.along};
        Spark s = make_spark(kFlame, then, dice);
        step_spark(s.p, kFlameLayers[s.layer], then, float(age));
        flames_.push_back(s);
    }
}

void GunFlame::emit_smoke(const Muzzle& muzzle, SparkDice& dice) {
    for (; next_puff_ <= (std::min)(clock_, kSmokeUntil); next_puff_ += kPuffEvery) {
        Spark s = make_spark(kPuff, muzzle, dice);
        step_spark(s.p, kPuffLayer, muzzle, float(clock_ - next_puff_));
        smoke_.push_back(s);
    }
}

bool GunFlame::over() const {
    return next_puff_ > 0 && clock_ >= kSmokeUntil && smoke_.empty();
}

void GunFlame::draw(const FxArt& art) const {
    const SparkBrush brush(art, foot_);
    for (int l = 0; l < kFlame.count; ++l) brush.sparks({"PARTICLE_FLAMETHROWER"}, flames_, l, kFlameLayers[l].ramp);
    brush.sparks({"PARTICLE_SMOKE04", 1}, smoke_, 0, kPuffLayer.ramp);
}

}  // namespace sacred::scene
