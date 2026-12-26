#include "scene/forge_fx.h"

#include <algorithm>
#include <cmath>

#include "game/actors.h"
#include "game/forge.h"
#include "game/session.h"
#include "scene/actor_models.h"

namespace sacred::scene {

namespace {

constexpr double kPi = 3.14159265358979323846;
// The elements' run (0x7A7500): shrink by 0.4 a second to 0.05, then fade by 0.8 a second.
constexpr double kShrink = 0.4, kSmallest = 0.05, kFadeOut = 0.8;
// The beam stands at a constant point of the world, the middle of the five (0x5B38A0).
constexpr double kBeamX = 335920.0, kBeamY = 207822.0;
constexpr uint32_t kSoundSummon = 2089;  // SPELL_BIGSUMMON (0x7A84EA), at its own rate
constexpr uint32_t kSoundQuake = 209;    // SOUND_FX_EARTHQUAKE_LOOP

struct ElementArt {
    const char* model;
    const char* texture;
};
constexpr ElementArt kArt[5] = {{"HQ_AirElement.grn", "HQ_AIRELEMENT"},
                                {"HQ_EarthElement_01.grn", "HQ_EARTHELEMENT"},
                                {"HQ_WaterElement.grn", "HQ_WATERELEMENT"},
                                {"HQ_FireElement.grn", "HQ_FIREELEMENT"},
                                {"HQ_LostElement.grn", "HQ_LOSTELEMENT"}};
// The effects' textures are whole images of their own, not parts of a page.
constexpr bool kNoPage = false;

// A point in the models' frame about a place (x to the right, y towards the viewer, z up, as the particles) and its
// texel.
struct Corner {
    double x, y, z;
    float u, v;
};

struct Painter {
    Renderer& r;
    TexturePages& pages;
    TextureLookup& lookup;
    float ox, oy, unit;
    double base;

    Vertex at(const Corner& c, uint32_t color) const {
        Vertex p;
        p.x = ox + unit * float(c.x);
        p.y = oy + unit * float(game::kViewSin * c.y - game::kViewCos * (base + c.z));
        p.u = c.u;
        p.v = c.v;
        p.color = color;
        return p;
    }
    // Triangles with u and v in 0..1, added to the picture.
    void add(const char* name, std::vector<Vertex>& tri) const {
        uint32_t index = 0;
        if (tri.empty() || !lookup.locate_index(name, &index)) return;
        const TexRef* tex = pages.get(index, kNoPage);
        if (!tex) return;
        for (Vertex& p : tri) {
            p.u = tex->map_u(p.u);
            p.v = tex->map_v(p.v);
        }
        r.draw_triangles(tex->id, tri.data(), int(tri.size()), BlendMode::Additive, DepthMode::Off);
    }
    // Corners in the order low-left, low-right, high-left, high-right.
    static void quad(std::vector<Vertex>& tri, const Vertex (&q)[4]) {
        for (const int k : {0, 1, 2, 1, 3, 2}) tri.push_back(q[k]);
    }
    // A square lying flat, turned about the upright.
    void flat(const char* name, double half, double z, double angle) const {
        const double cs = std::cos(angle), sn = std::sin(angle);
        Vertex q[4];
        for (int c = 0; c < 4; ++c) {
            const double x = (c & 1) ? half : -half, y = (c & 2) ? half : -half;
            q[c] = at({x * cs - y * sn, x * sn + y * cs, z, (c & 1) ? 1.0f : 0.0f, (c & 2) ? 1.0f : 0.0f}, 0xFFFFFFFFu);
        }
        std::vector<Vertex> tri;
        quad(tri, q);
        add(name, tri);
    }
    // A square facing the viewer.
    void glow(const char* name, double half, double z, uint32_t color) const {
        const Vertex mid = at({0, 0, z, 0, 0}, color);
        const float h = unit * float(half);
        Vertex q[4] = {mid, mid, mid, mid};
        for (int c = 0; c < 4; ++c) {
            q[c].x += (c & 1) ? h : -h;
            q[c].y += (c & 2) ? h : -h;
            q[c].u = (c & 1) ? 1.0f : 0.0f;
            q[c].v = (c & 2) ? 1.0f : 0.0f;
        }
        std::vector<Vertex> tri;
        quad(tri, q);
        add(name, tri);
    }
    // An upright quad facing the viewer whose texture runs with u along its height.
    struct Upright {
        double half, z0, z1;
    };
    void upright(const char* name, const Upright& s, uint32_t color) const {
        const Vertex q[4] = {at({-s.half, 0, s.z0, 0, 0}, color), at({s.half, 0, s.z0, 0, 1}, color),
                             at({-s.half, 0, s.z1, 1, 0}, color), at({s.half, 0, s.z1, 1, 1}, color)};
        std::vector<Vertex> tri;
        quad(tri, q);
        add(name, tri);
    }
};

// The column: 31 pairs of points about a circle, FX_FORGE01 three times around it, and a bright edge with a fading
// tail that goes about it once in 2 s (0x7A7720). Its far half goes under the element's model, its near half over it
// (the original tests the depth).
enum class Half { Far, Near };

void column(const Painter& p, const ForgeLook& look, double time, Half half) {
    const double radius = 20.0 * look.scale, top = 35.0 + 60.0 * look.fade;
    double share = -0.5 * time;
    share -= std::floor(share);
    const int first = int(share * 31.0);
    uint32_t grey[31];
    for (int j = 0, g = 255; j < 31; ++j, g = (std::max)(0, g - 6))
        grey[(first + j) % 31] = 0xFF000000u | uint32_t(g) << 16 | uint32_t(g) << 8 | uint32_t(g);
    std::vector<Vertex> tri;
    for (int i = 0; i < 30; ++i) {
        if ((std::cos((i + 0.5) * kPi / 15.0) > 0) != (half == Half::Near)) continue;  // y towards the viewer
        const float u = float(i % 10) * 0.1f;  // cut at the texture's edge: its page does not wrap
        Vertex q[4];
        for (int c = 0; c < 4; ++c) {
            const int k = i + (c & 1);
            const double a = k * kPi / 15.0;
            q[c] = p.at({radius * std::sin(a), radius * std::cos(a), (c & 2) ? top : 35.0, (c & 1) ? u + 0.1f : u,
                         (c & 2) ? 0.1f : 1.0f},
                        grey[k]);
        }
        Painter::quad(tri, q);
    }
    p.add("FX_FORGE01", tri);
}

// 0.95 to 1.05 over 0.3 s of each second and back (0x768790 of 0.95 and 0.1).
double pulse(double t) {
    const double f = t - std::floor(t);
    return f < 0.3 ? 0.95 + f * 0.1 / 0.3 : 0.95 - (f - 1.0) * 0.1 / 0.7;
}

}  // namespace

ForgeLook forge_element(double age, double signalled) {
    ForgeLook look;
    if (signalled < 0) {
        look.fade = float(std::clamp(age * game::kForgeFadeIn, 0.0, 1.0));
        return look;
    }
    const double faded = std::clamp((age - signalled) * game::kForgeFadeIn, 0.0, 1.0);  // at the signal
    const double shrink = (1.0 - kSmallest) / kShrink, fade = faded / kFadeOut;
    look.scale = float((std::max)(kSmallest, 1.0 - kShrink * signalled));
    look.fade = float((std::max)(0.0, faded - kFadeOut * (std::max)(0.0, signalled - shrink)));
    if (signalled >= shrink + fade) look.after = signalled - shrink - fade;
    return look;
}

float forge_quake(double after) {
    if (after <= 2.0) return 0;
    // A quake of the value floor(6 (t - 2)) at every run (the weather's kind 7): a third of it in pixels, falling by 10
    // a second.
    const float held = std::floor(float((std::min)(after, kForgeBeamStart) - 2.0) * 6.0f) / 3.0f;
    return (std::max)(0.0f, held - 10.0f * float((std::max)(0.0, after - kForgeBeamStart)));
}

float forge_beam_fade(double t) {
    // In by 5 a second, held while the clock is within 6 s, out by 5 a second (0x7A7F50).
    if (t <= 0) return 0;
    if (t <= 6.0) return float((std::min)(1.0, t * 5.0));
    return float((std::max)(0.0, 1.0 - (t - 6.0) * 5.0));
}

float ForgeFx::roll() {
    seed_ = seed_ * 0x343FDu + 0x269EC3u;
    return float((seed_ >> 16) & 0x7FFF) / 16383.5f - 1.0f;
}

ForgeFx::Frame ForgeFx::update(game::GameSession& s) {
    Frame out;
    elements_.clear();
    time_ = s.time();
    beam_fade_ = 0;
    float quake = 0;
    const int floor = s.game().hero().floor;
    for (const game::WorldObject& o : s.population().objects()) {
        if (o.gone || o.floor != floor || !game::is_forge_element(o.type)) continue;
        Element e;
        e.variant = o.type - game::kForgeAirElement;
        e.ux = o.has_point ? o.px : o.x;
        e.uy = o.has_point ? o.py : o.y;
        e.phase = time_ + 0.9 * e.variant;  // the original's clocks start when each is laid
        const double since = time_ - o.pose_time;
        e.look = o.pose >= game::kForgeSignalled
                     ? forge_element(since + (o.pose - game::kForgeSignalled) / 100.0 / game::kForgeFadeIn, since)
                     : forge_element(since, -1);
        if (e.look.shown()) {
            e.base = s.terrain().stand_height(e.ux, e.uy, floor);
            elements_.push_back(e);
        } else if (e.variant == 0) {  // the air's counts on: the quake, then the beam
            quake = forge_quake(e.look.after);
            beam_time_ = e.look.after - kForgeBeamStart;
            beam_fade_ = forge_beam_fade(beam_time_);
            if (beam_fade_ > 0) beam_base_ = s.terrain().stand_height(kBeamX, kBeamY, floor);
        }
    }
    if (beam_fade_ > 0 && !beam_heard_) out.sounds.push_back(kSoundSummon);
    beam_heard_ = beam_fade_ > 0;
    if (quake > 0) {
        out.shake_x = roll() * quake;
        out.shake_y = roll() * quake;
        // At most once every 0.1 to 0.35 s (0x697220).
        if (time_ >= next_rumble_ || next_rumble_ > time_ + 0.35) {
            out.sounds.push_back(kSoundQuake);
            next_rumble_ = time_ + 0.225 + 0.125 * roll();
        }
    }
    return out;
}

void ForgeFx::draw_model(const Element& e, const Assets& a) const {
    ActorModel* am = a.models.get(kArt[e.variant].model, a.now);
    const float width = e.look.scale * e.look.fade;
    if (!am || !am->model || width <= 0) return;
    SceneModel& m = *am->model;
    Mat34 scale;
    scale.m[0] = scale.m[5] = width;  // across, not up
    std::vector<Mat34> world = m.bind_world();
    for (Mat34& w : world) w = scale * w;
    m.pose_from_world(world);
    am->static_posed = false;
    uint32_t index = 0;
    m.texture_override = a.lookup.locate_index(kArt[e.variant].texture, &index) ? int(index) : -1;
    m.ambient_share = 2.0f;  // unlit: every corner at full light
    m.set_glow(0, 0);
    const double t = e.phase;
    m.draw(a.renderer, a.view, game::units_to_px_x(e.ux, e.uy), game::units_to_px_y(e.ux, e.uy),
           e.base + 55.0 + 5.0 * std::sin(1.4 * t), std::cos(2.0 * t), std::sin(2.0 * t), a.lookup, a.pages);
}

void ForgeFx::add_lights(std::vector<LightSource>& lights) const {
    if (beam_fade_ <= 0) return;
    LightSource l;
    l.x = game::units_to_px_x(kBeamX, kBeamY);
    l.y = game::units_to_px_y(kBeamX, kBeamY);
    l.radius = 500;
    lights.push_back(l);
}

void ForgeFx::draw(const Assets& a) const {
    if (!any()) return;
    Renderer& r = a.renderer;
    const game::View& v = a.view;
    TexturePages& pages = a.pages;
    TextureLookup& lookup = a.lookup;
    r.set_filter(TextureFilter::Linear);
    const auto painter = [&](double ux, double uy, double base) {
        return Painter{r,
                       pages,
                       lookup,
                       float(v.screen_x(game::units_to_px_x(ux, uy))),
                       float(v.screen_y(game::units_to_px_y(ux, uy))),
                       float(game::kModelPixels * v.zoom),
                       base};
    };
    for (const Element& e : elements_) {
        const Painter p = painter(e.ux, e.uy, e.base);
        double share = -0.5 * e.phase;
        share -= std::floor(share);
        r.set_alpha_test(false);
        r.set_filter(TextureFilter::Linear);
        column(p, e.look, e.phase, Half::Far);
        p.flat("FX_FORGE02", 23.0 * e.look.scale, 35.0, 2.0 * kPi * share + kPi - 0.1);
        p.flat("FX_FORGE03", 23.0 * e.look.fade, 35.0, 0);
        draw_model(e, a);
        r.set_alpha_test(false);
        r.set_filter(TextureFilter::Linear);
        column(p, e.look, e.phase, Half::Near);
    }
    if (beam_fade_ > 0) {
        const Painter p = painter(kBeamX, kBeamY, beam_base_);
        const double wide = pulse(beam_time_) * beam_fade_;
        p.upright("LASERBEAMPART2", {25.0 * wide, 70.0, 70.0 + 1000.0 * beam_fade_}, 0xFFFFFFFFu);
        p.upright("FX_HORIZON", {500.0 * wide, 70.0 - 50.0 * beam_fade_, 70.0 + 50.0 * beam_fade_}, 0xFFF0F0FFu);
        p.glow("PARTICLE_GLOW05", 60.0 * wide, 70.0, 0xFFFFFFFFu);
        // Rings: one every 0.5 s, 0.85 s long, rising ever faster (buoyancy -1000).
        for (int k = int((std::max)(0.0, beam_time_ - 0.85) * 2.0); k * 0.5 <= beam_time_; ++k) {
            const double age = beam_time_ - k * 0.5;
            if (age >= 0.85) continue;
            const uint32_t alpha = uint32_t(255.0 - 300.0 * age);
            p.glow("PARTICLE_RING01", 20.0, 70.0 + 500.0 * age * age, alpha << 24 | 0xFFFFFFu);
        }
    }
    r.set_filter(TextureFilter::Point);
}

}  // namespace sacred::scene
