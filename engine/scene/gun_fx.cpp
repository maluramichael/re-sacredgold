#include "scene/gun_fx.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>

#include "game/arts.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/session.h"
#include "scene/actor_models.h"

namespace sacred::scene {

namespace {

constexpr float kTurn = 6.2831853f;
constexpr double kEmitFor = 0.15;     // seconds: 0x7B5130, and 0.18 over the art's rate of 1.2 (0x7B4480)
constexpr double kEmitEvery = 0.001;  // the first layer's interval paces all four (0x764760)
constexpr double kCraterStays = 10.0, kCraterFade = 0.25;
constexpr int kFlames = 75;

constexpr RampKey kSmokeRamp[] = {{0, 0, 0, 0.5f, 0}, {0.2f, 0.2f, 0.2f, 0.5f, 128}, {0.2f, 0.2f, 0.2f, 0, 128}};
constexpr RampKey kSparkRamp[] = {{1, 1, 1, 1, 0},
                                  {0.99f, 0.39f, 0.07f, 1, 56},
                                  {0.49f, 0.27f, 0.15f, 1, 47},
                                  {0.2f, 0.2f, 0.2f, 1, 73},
                                  {0.23f, 0.2f, 0.2f, 0.81f, 14},
                                  {0.87f, 0.26f, 0.21f, 0.69f, 11},
                                  {0.13f, 0.15f, 0.11f, 0.58f, 10},
                                  {0.14f, 0.15f, 0.11f, 0, 45}};
constexpr RampKey kFireRamp[] = {
    {1, 0.94f, 0.78f, 1, 0}, {1, 0.32f, 0.09f, 1, 104}, {1, 0, 0, 0.45f, 84}, {1, 0, 0, 0, 68}};
constexpr RampKey kStreakRamp[] = {
    {0.95f, 0.84f, 0.55f, 0.95f, 0}, {0.91f, 0.5f, 0.06f, 0.91f, 40}, {0.22f, 0.22f, 0.22f, 0, 109}, {0, 0, 0, 0, 107}};
constexpr RampKey kDebrisRamp[] = {{1, 1, 1, 1, 0}, {1, 1, 1, 1, 220}, {1, 1, 1, 0, 36}};

// The four layers of a muzzle fire (0x7B4480, 0x7B50F0).
constexpr int kLayers = 4;
constexpr SparkLayer kShotLayers[kLayers] = {
    // smoke, sparks, fire, streaks
    {{kSmokeRamp, std::size(kSmokeRamp), BlendMode::Alpha}, 1.0f / 0.001f, 25, 5, 0, -60, 20, 10, 4, 3, -100, 20, 0, 0},
    {{kSparkRamp, std::size(kSparkRamp), BlendMode::Additive},
     1.0f / 0.00007f,
     100,
     40,
     0,
     0,
     0,
     4,
     1,
     0,
     -300,
     0,
     80,
     0},
    {{kFireRamp, std::size(kFireRamp), BlendMode::Additive}, 1.0f / 0.0006f, 15, 7, 5, 0, 0, 4, 2, 3, -350, 17, 0, 0},
    {{kStreakRamp, std::size(kStreakRamp), BlendMode::Additive},
     1.0f / 0.0001f,
     1500,
     2,
     0,
     11,
     10,
     5,
     1,
     3,
     -1200,
     0,
     0,
     -100},
};
constexpr SparkLayers kShot{kShotLayers, kLayers};

// The sparks of the impact: the first layer glows, the two of debris fall and bounce (0x7B70A0).
struct ImpactLayer {
    Ramp ramp;
    int count;
    float up, across_spread, up_spread, g, g_spread, size, spin, life_rate;
};
constexpr ImpactLayer kImpactLayers[] = {
    {{kSparkRamp, std::size(kSparkRamp), BlendMode::Additive}, 150, 150, 100, 50, 0, 0, 3, 0, -400},
    {{kDebrisRamp, std::size(kDebrisRamp), BlendMode::Alpha}, 30, 130, 40, 40, 300, 50, 2, kTurn / 2, -250},
    {{kDebrisRamp, std::size(kDebrisRamp), BlendMode::Alpha}, 30, 130, 40, 40, 300, 50, 2, kTurn / 2, -250},
};

}  // namespace

ImpactLook impact_look(double t) {
    ImpactLook look;
    if (t < 0) return look;
    // Each grows at its rate and fades at its own once past a size.
    const auto grow = [t](double rate, double past, double fade, float& size, float& alpha) {
        size = float(rate * t);
        alpha = float(std::clamp(1.0 - fade * (t - past / rate), 0.0, 1.0));
    };
    grow(200.0, 70.0, 4.0, look.flash_half, look.flash_alpha);
    grow(170.0, 25.0, 10.0, look.cloud_half, look.cloud_alpha);
    grow(4.0, 1.3, 4.0, look.flames_scale, look.flames_alpha);
    look.crater_alpha = float(std::clamp(1.0 - kCraterFade * (t - kCraterStays), 0.0, 1.0));
    return look;
}

// ---- Drawing --------------------------------------------------------------------------------------------------

void GunFx::draw_flames(const SparkBrush& brush, const std::vector<Flame>& all, const FlameTint& look) {
    std::vector<Vertex> tri;
    for (const Flame& f : all) {
        const auto corner = [&](float x, float y, float z, int right, int low) {
            const float w = f.width * look.scale;
            return brush.at({(x * f.cs - y * f.sn) * w, (x * f.sn + y * f.cs) * w, z * look.scale},
                            0.5f * float((f.picture & 1) + right), 0.5f * float((f.picture >> 1) + low), look.colour);
        };
        const Vertex q[4] = {corner(-15, 25, f.top, 0, 0), corner(15, 25, f.top, 1, 0), corner(-10, 10, 0, 0, 1),
                             corner(10, 10, 0, 1, 1)};
        SparkBrush::quad(tri, q);
    }
    brush.paint("FX_DWARF_EXPLOSION4", tri, BlendMode::Alpha);
}

void GunFx::add_craters(const Art& art, std::vector<SceneObject>& out) const {
    for (const Impact& i : impacts_) {
        SceneObject o;
        // Its far edge reaches two rows back: in the chain of that cell it is drawn before the figures on it.
        o.cx = game::unit_to_cell(i.spot.ux) - 1;
        o.cy = game::unit_to_cell(i.spot.uy) - 1;
        const uint32_t colour = argb(impact_look(i.clock).crater_alpha, 1, 1, 1);
        const char* name = i.second_crater ? "FX_KRATER04" : "FX_KRATER03";
        o.draw = [art, spot = i.spot, colour, name](Renderer& r) {
            constexpr float kCraterHalf = 50.0f;
            SparkBrush(art, spot).flat(name, kCraterHalf, colour, BlendMode::Alpha);
            r.set_alpha_test(true);  // as the scene has it
        };
        out.push_back(std::move(o));
    }
}

void GunFx::draw(const Art& art, const WorldLight& light) const {
    for (const Impact& i : impacts_) {
        const SparkBrush brush(art, i.spot);
        const ImpactLook look = impact_look(i.clock);
        if (look.flash_alpha > 0)
            brush.flat("FX_DWARF_EXPLOSION2", look.flash_half, argb(look.flash_alpha, 1, 1, 1), BlendMode::Additive);
        if (look.cloud_alpha > 0)
            brush.flat("FX_DWARF_EXPLOSION1", look.cloud_half, argb(look.cloud_alpha, 1, 1, 1), BlendMode::Alpha);
        if (look.flames_alpha > 0) {
            const uint32_t tint =
                light.at(game::units_to_px_x(i.spot.ux, i.spot.uy), game::units_to_px_y(i.spot.ux, i.spot.uy)) &
                0xFFFFFFu;
            draw_flames(brush, i.flames, {look.flames_scale, (argb(look.flames_alpha, 0, 0, 0) & 0xFF000000u) | tint});
        }
        for (int l = 0; l < int(std::size(kImpactLayers)); ++l)
            brush.sparks("FX_DWARF_EXPLOSION3", i.sparks, l, kImpactLayers[l].ramp);
    }
    for (const Shot& s : shots_)
        for (int l = 0; l < kLayers; ++l)
            SparkBrush(art, s.foot).sparks("PARTICLE_SHOOT", s.sparks, l, kShotLayers[l].ramp);
}

// ---- The run ---------------------------------------------------------------------------------------------------

// The particles due up to `until`, each as old as its moment says (0x764760).
void GunFx::emit(Shot& shot, double until) {
    for (; double(shot.emitted + 1) * kEmitEvery <= (std::min)(until, kEmitFor); ++shot.emitted) {
        Spark s = make_spark(kShot, shot.muzzle, dice_);
        const double age = until - double(shot.emitted + 1) * kEmitEvery;
        step_spark(s.p, kShotLayers[s.layer], shot.muzzle, float(age));
        shot.sparks.push_back(s);
    }
}

void GunFx::fire(const GunSpot& foot, const Muzzle& muzzle) {
    Shot s;
    s.foot = foot;
    s.muzzle = muzzle;
    shots_.push_back(std::move(s));
}

void GunFx::impact(const GunSpot& at) {
    Impact i;
    i.spot = at;
    i.second_crater = dice_.roll() < 0.5f;
    for (int n = 0; n < kFlames; ++n) {
        Flame f;
        const float turn = dice_.roll() * kTurn;
        f.cs = std::cos(turn);
        f.sn = std::sin(turn);
        f.picture = uint8_t((std::min)(3, int(dice_.roll() * 4.0f)));
        f.width = 0.3f + 0.7f * dice_.roll();
        f.top = 30.0f * (0.7f + 0.4f * dice_.roll());
        i.flames.push_back(f);
    }
    for (int l = 0; l < int(std::size(kImpactLayers)); ++l) {
        const ImpactLayer& layer = kImpactLayers[l];
        for (int n = 0; n < layer.count; ++n) {
            Spark s;
            s.layer = uint8_t(l);
            s.p.vx = dice_.spread(layer.across_spread);
            s.p.vy = dice_.spread(layer.across_spread);
            s.p.vz = layer.up + dice_.spread(layer.up_spread);
            s.p.buoyancy = layer.g + dice_.spread(layer.g_spread);
            s.p.size = layer.size + dice_.spread(1.0f);
            s.p.angle_rate = dice_.spread(layer.spin);
            s.p.life_rate = layer.life_rate;
            i.sparks.push_back(s);
        }
    }
    impacts_.push_back(std::move(i));
}

void GunFx::take(game::GameSession& s, ActorModels& models) {
    if (!s.has_combat()) return;
    const game::Hero& h = s.game().hero();
    for (const game::GunShot& shot : s.combat().arts().take_gun_shots()) {
        if (shot.floor != h.floor) continue;
        const GunSpot spot{shot.x, shot.y, float(shot.height)};
        if (shot.kind == game::GunShot::Kind::Impact) {
            impact(spot);
            continue;
        }
        double a = 1, b = 0;
        game::grid_dir_to_model(h.dir_x, h.dir_y, a, b);
        const auto turned = [&](float ahead, float left, float up) {
            return Vec3{float(a * ahead + b * left), float(b * ahead - a * left), up};
        };
        // The way out is the x axis of the body's bone canon_fx01 (0x7B41B0). Without the bone: at his shoulder.
        Muzzle muzzle{turned(30, 0, 50), turned(1, 0, 0)};
        const game::FightPose pose = s.combat().hero_pose();
        const std::string& body = s.types().get(s.combat().hero_type()).model;
        if (const std::optional<Mat34> m = models.bone_matrix(body, pose.variant, "canon_fx01", pose.time)) {
            muzzle.at = turned(m->m[3], m->m[7], m->m[11]);
            const float len = std::sqrt(m->m[0] * m->m[0] + m->m[4] * m->m[4] + m->m[8] * m->m[8]);
            if (len > 0) muzzle.along = turned(m->m[0] / len, m->m[4] / len, m->m[8] / len);
        }
        fire(spot, muzzle);
    }
}

void GunFx::update(double dt) {
    const float d = float(dt);
    for (Shot& s : shots_) {
        for (Spark& p : s.sparks) step_spark(p.p, kShotLayers[p.layer], s.muzzle, d);
        s.clock += dt;
        emit(s, s.clock);
        drop_dead(s.sparks);
    }
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(),
                                [](const Shot& s) { return s.clock >= kEmitFor && s.sparks.empty(); }),
                 shots_.end());
    for (Impact& i : impacts_) {
        i.clock += dt;
        for (Spark& s : i.sparks) {
            move_spark(s.p, d, 0);
            if (s.p.z < 0) s.p.vz = std::fabs(s.p.vz);  // bounces on the ground without loss (0x7645C0)
        }
        drop_dead(i.sparks);
    }
    impacts_.erase(std::remove_if(impacts_.begin(), impacts_.end(),
                                  [](const Impact& i) { return impact_look(i.clock).crater_alpha <= 0; }),
                   impacts_.end());
}

size_t GunFx::sparks(int layer) const {
    size_t n = 0;
    const auto count = [&](const std::vector<Spark>& all) {
        n += size_t(std::count_if(all.begin(), all.end(), [&](const Spark& s) { return s.layer == layer; }));
    };
    for (const Shot& s : shots_) count(s.sparks);
    for (const Impact& i : impacts_) count(i.sparks);
    return n;
}

void GunFx::clear() {
    shots_.clear();
    impacts_.clear();
}

}  // namespace sacred::scene
