#include "scene/gun_fx.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>

#include "game/actors.h"
#include "game/arts.h"
#include "game/combat.h"
#include "game/coords.h"
#include "game/session.h"
#include "game/terrain.h"
#include "scene/actor_models.h"

namespace sacred::scene {

namespace {

constexpr float kTurn = 6.2831853f;
constexpr double kEmitFor = 0.15;     // seconds: 0x7B5130, and 0.18 over the art's rate of 1.2 (0x7B4480)
constexpr double kEmitEvery = 0.001;  // the first layer's interval paces all four (0x764760)
constexpr double kCraterStays = 10.0, kCraterFade = 0.25;
constexpr int kFlames = 75, kHitSparks = 200;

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
constexpr RampKey kBloodRamp[] = {{1, 0.047f, 0, 1, 0},
                                  {0.645f, 0.012f, 0, 0.645f, 124},
                                  {0.539f, 0.012f, 0, 0.547f, 61},
                                  {0.539f, 0.012f, 0, 0, 71}};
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

// The red spray of a hit, drawn back to where it began (0x7B9180).
constexpr SparkLayer hit_layer() {
    SparkLayer l{};
    l.ramp = {kBloodRamp, std::size(kBloodRamp), BlendMode::Alpha};
    l.share = 1;
    l.speed = 120;
    l.speed_spread = 40;
    l.place_spread = 5;
    l.g = 30;
    l.g_spread = 5;
    l.size = 5;
    l.size_spread = 1;
    l.life_rate = -350;
    l.size_rate = 4;
    l.pull = 80;
    l.lie = kTurn / 2;
    return l;
}
constexpr SparkLayer kHitLayer = hit_layer();
constexpr SparkLayers kHit{&kHitLayer, 1};

// The sparks of the impact: the first layer glows, the two of debris fall and bounce (0x7B70A0).
struct ImpactLayer {
    Ramp ramp;
    int count = 0;
    float up = 0, across_spread = 0, up_spread = 0, g = 0, g_spread = 0, size = 0, spin = 0, life_rate = 0;
};
constexpr ImpactLayer kImpactLayers[] = {
    {{kSparkRamp, std::size(kSparkRamp), BlendMode::Additive}, 150, 150, 100, 50, 0, 0, 3, 0, -400},
    {{kDebrisRamp, std::size(kDebrisRamp), BlendMode::Alpha}, 30, 130, 40, 40, 300, 50, 2, kTurn / 2, -250},
    {{kDebrisRamp, std::size(kDebrisRamp), BlendMode::Alpha}, 30, 130, 40, 40, 300, 50, 2, kTurn / 2, -250},
};

uint32_t light_at(const WorldLight& light, const GunSpot& spot) {
    return light.at(game::units_to_px_x(spot.ux, spot.uy), game::units_to_px_y(spot.ux, spot.uy)) & 0xFFFFFFu;
}

// A body in its motion: how it is turned and which clip it plays.
struct Body {
    const std::string& model;
    double a, b;  // the way it faces in the particles' frame
    int slot;
    double seconds;

    Vec3 turned(float ahead, float left, float up) const {
        return {float(a * ahead + b * left), float(b * ahead - a * left), up};
    }
};

Body hero_body(game::GameSession& s, ActorModels& models) {
    const game::Hero& h = s.game().hero();
    const game::FightPose pose = s.combat().hero_pose();
    const std::string& model = s.types().get(s.combat().hero_type()).model;
    double a = 1, b = 0;
    game::grid_dir_to_model(h.dir_x, h.dir_y, a, b);
    const bool fights = pose.action != game::FightPose::Action::None;
    return {model, a, b, models.body_slot(model, pose, h.anim), fights ? pose.time : h.clip_time};
}

Body creature_body(game::GameSession& s, ActorModels& models, const game::Creature& c) {
    const game::FightPose pose = s.combat().pose(c.id);
    const std::string& model = s.types().get(c.type).model;
    double a = 1, b = 0;
    game::grid_dir_to_model(c.dir_x, c.dir_y, a, b);
    const bool fights = pose.action != game::FightPose::Action::None;
    return {model, a, b, models.body_slot(model, pose, game::Gait(c.stride)), fights ? pose.time : c.clip_time};
}

// The way out is the x axis of the body's bone canon_fx01 (0x7B41B0). Without the bone: at his shoulder.
GunMouth hero_gun(game::GameSession& s, ActorModels& models) {
    const game::Hero& h = s.game().hero();
    const Body body = hero_body(s, models);
    GunMouth out{{h.x, h.y, float(s.terrain().stand_height(h.x, h.y, h.floor))},
                 {body.turned(30, 0, 50), body.turned(1, 0, 0)}};
    out.in_motion = s.combat().hero_pose().action == game::FightPose::Action::Art;
    if (const std::optional<Mat34> m = models.bone_matrix(body.model, body.slot, "canon_fx01", body.seconds)) {
        out.muzzle.at = body.turned(m->m[3], m->m[7], m->m[11]);
        const Vec3 way = normalize(Vec3{m->m[0], m->m[4], m->m[8]});
        if (length(way) > 0) out.muzzle.along = body.turned(way.x, way.y, way.z);
    }
    return out;
}

// Where 1151 begins: the struck creature's bone 3 (0x44CB80), else about its chest (our own choice).
Muzzle struck_neck(game::GameSession& s, ActorModels& models, const game::GunShot& shot) {
    Muzzle neck{{0, 0, 40}, {}};
    double a = 1, b = 0;
    game::grid_dir_to_model(shot.toward_x, shot.toward_y, a, b);
    neck.along = {float(a), float(b), 0};
    for (const game::Creature& c : s.population().creatures()) {
        if (c.id != shot.creature) continue;
        const Body body = creature_body(s, models, c);
        if (const std::optional<Vec3> at = models.bone_at(body.model, body.slot, "Bip01 Neck", body.seconds))
            neck.at = body.turned(at->x, at->y, at->z);
        break;
    }
    return neck;
}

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
            const uint32_t tint = light_at(light, i.spot);
            draw_flames(brush, i.flames, {look.flames_scale, (argb(look.flames_alpha, 0, 0, 0) & 0xFF000000u) | tint});
        }
        for (int l = 0; l < int(std::size(kImpactLayers)); ++l)
            brush.sparks({"FX_DWARF_EXPLOSION3"}, i.sparks, l, kImpactLayers[l].ramp);
    }
    for (const Shot& s : shots_)
        for (int l = 0; l < kLayers; ++l)
            SparkBrush(art, s.foot).sparks({"PARTICLE_SHOOT"}, s.sparks, l, kShotLayers[l].ramp);
    for (const GunFlame& f : flames_) f.draw(art);
    for (const Hit& i : hits_)
        SparkBrush(art, i.foot).sparks({"PARTICLE_DOTS03", 1, light_at(light, i.foot)}, i.sparks, 0, kHitLayer.ramp);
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

void GunFx::flame(const GunMouth& from) {
    flames_.emplace_back(from.foot, from.muzzle);
}

void GunFx::hit(const GunSpot& foot, const Muzzle& neck) {
    Hit i{foot, neck, {}};
    for (int n = 0; n < kHitSparks; ++n) i.sparks.push_back(make_spark(kHit, neck, dice_));
    hits_.push_back(std::move(i));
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
        switch (shot.kind) {
            case game::GunShot::Kind::Impact:
                impact(spot);
                break;
            case game::GunShot::Kind::Hit:
                hit(spot, struck_neck(s, models, shot));
                break;
            case game::GunShot::Kind::Flame:
                flame(hero_gun(s, models));
                break;
            case game::GunShot::Kind::Muzzle:
                fire(spot, hero_gun(s, models).muzzle);
                break;
        }
    }
}

void GunFx::update(double dt, game::GameSession& s, ActorModels& models) {
    update(dt, flames_.empty() || !s.has_combat() ? GunMouth() : hero_gun(s, models));
    take(s, models);
}

void GunFx::update_flames(double dt, const GunMouth& now) {
    for (GunFlame& f : flames_) {
        if (!now.in_motion) f.stop();
        f.update(dt, {now.muzzle.at + between(f.foot(), now.foot), now.muzzle.along}, dice_);
    }
    flames_.erase(std::remove_if(flames_.begin(), flames_.end(), [](const GunFlame& f) { return f.over(); }),
                  flames_.end());
}

void GunFx::update(double dt, const GunMouth& now) {
    const float d = float(dt);
    update_flames(dt, now);
    for (Hit& i : hits_) {
        for (Spark& p : i.sparks) step_spark(p.p, kHitLayer, i.neck, d);
        drop_dead(i.sparks);
    }
    hits_.erase(std::remove_if(hits_.begin(), hits_.end(), [](const Hit& i) { return i.sparks.empty(); }), hits_.end());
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
    flames_.clear();
    hits_.clear();
}

}  // namespace sacred::scene
