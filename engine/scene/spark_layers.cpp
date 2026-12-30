#include "scene/spark_layers.h"

#include <cmath>

#include "game/coords.h"

namespace sacred::scene {

uint32_t argb(float a, float r, float g, float b) {
    const auto byte = [](float v) { return uint32_t(std::clamp(v, 0.0f, 1.0f) * 255.0f); };
    return byte(a) << 24 | byte(r) << 16 | byte(g) << 8 | byte(b);
}

uint32_t ramp_colour(const Ramp& ramp, float life) {
    float age = 255.0f - std::clamp(life, 0.0f, 255.0f);
    for (size_t i = 1; i < ramp.count; ++i) {
        const RampKey &from = ramp.keys[i - 1], &to = ramp.keys[i];
        if (age < float(to.steps)) {
            const float k = age / float(to.steps);
            const auto mix = [k](float x, float y) { return x + (y - x) * k; };
            return argb(mix(from.a, to.a), mix(from.r, to.r), mix(from.g, to.g), mix(from.b, to.b));
        }
        age -= float(to.steps);
    }
    return 0;
}

// The colour in the light `tint`, its alpha stays (0x761B00, flag 0x40).
static uint32_t tinted(uint32_t colour, uint32_t tint) {
    uint32_t out = colour & 0xFF000000u;
    for (const int shift : {0, 8, 16}) out |= (colour >> shift & 0xFFu) * (tint >> shift & 0xFFu) / 255u << shift;
    return out;
}

float SparkDice::roll() {
    seed_ = seed_ * 0x343FDu + 0x269EC3u;
    return float((seed_ >> 16) & 0x7FFF) / 32767.0f;
}

Spark make_spark(const SparkLayers& layers, const Muzzle& muzzle, SparkDice& dice) {
    float total = 0;
    for (int i = 0; i < layers.count; ++i) total += layers.all[i].share;
    float pick = dice.roll() * total;
    int index = 0;
    while (index + 1 < layers.count && pick >= layers.all[index].share) pick -= layers.all[index++].share;
    const SparkLayer& l = layers.all[index];
    Spark s;
    s.layer = uint8_t(index);
    s.p.x = muzzle.at.x + dice.spread(l.place_spread);
    s.p.y = muzzle.at.y + dice.spread(l.place_spread);
    s.p.z = muzzle.at.z + dice.spread(l.place_spread);
    s.p.vx = muzzle.along.x * l.speed + dice.spread(l.speed_spread);
    s.p.vy = muzzle.along.y * l.speed + dice.spread(l.speed_spread);
    s.p.vz = muzzle.along.z * l.speed + dice.spread(l.speed_spread);
    s.p.buoyancy = l.g + dice.spread(l.g_spread);
    s.p.size = l.size + dice.spread(l.size_spread);
    if (l.lie > 0) s.p.angle = dice.spread(l.lie);
    s.p.angle_rate = l.turn + dice.spread(l.spin);
    s.p.life_rate = l.life_rate;
    return s;
}

void move_spark(Particle& p, float dt, float size_rate) {
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.z += p.vz * dt;
    p.vz -= p.buoyancy * dt;
    p.angle += p.angle_rate * dt;
    p.life += p.life_rate * dt;
    p.size += size_rate * dt;
}

void step_spark(Particle& p, const SparkLayer& layer, const Muzzle& muzzle, float dt) {
    move_spark(p, dt, layer.size_rate);
    const float gust = p.buoyancy * layer.wind * dt;
    p.vx += muzzle.along.x * gust;
    p.vy += muzzle.along.y * gust;
    p.vz += muzzle.along.z * gust;
    const float dx = p.x - muzzle.at.x, dy = p.y - muzzle.at.y, dz = p.z - muzzle.at.z;
    const float away = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (layer.pull <= 0 || away < 0.01f) return;
    const float back = layer.pull * dt / away;
    p.vx -= dx * back;
    p.vy -= dy * back;
    p.vz -= dz * back;
}

Vec3 between(const GunSpot& origin, const GunSpot& at) {
    const double dx = at.ux - origin.ux, dy = at.uy - origin.uy;
    return {float(game::units_to_px_x(dx, dy) / game::kModelPixels),
            float(game::units_to_px_y(dx, dy) / (game::kModelPixels * game::kViewSin)), at.base - origin.base};
}

SparkBrush::SparkBrush(const FxArt& art, const GunSpot& spot)
    : art_(art),
      unit_(float(game::kModelPixels * art.view.zoom)),
      ox_(float(art.view.screen_x(game::units_to_px_x(spot.ux, spot.uy)))),
      oy_(float(art.view.screen_y(game::units_to_px_y(spot.ux, spot.uy)))),
      base_(spot.base) {}

Vertex SparkBrush::at(const Vec3& p, float u, float v, uint32_t colour) const {
    Vertex q;
    q.x = ox_ + unit_ * p.x;
    q.y = oy_ + unit_ * (float(game::kViewSin) * p.y - float(game::kViewCos) * (base_ + p.z));
    q.u = u;
    q.v = v;
    q.color = colour;
    return q;
}

void SparkBrush::quad(std::vector<Vertex>& tri, const Vertex (&q)[4]) {
    for (const int k : {0, 1, 2, 1, 3, 2}) tri.push_back(q[k]);
}

void SparkBrush::paint(const char* name, std::vector<Vertex>& tri, BlendMode mode) const {
    constexpr bool kNoPage = false;  // whole images of their own
    uint32_t index = 0;
    if (tri.empty() || !art_.lookup.locate_index(name, &index)) return;
    const TexRef* tex = art_.pages.get(index, kNoPage);
    if (!tex) return;
    for (Vertex& p : tri) {
        p.u = tex->map_u(p.u);
        p.v = tex->map_v(p.v);
    }
    art_.renderer.set_alpha_test(false);
    art_.renderer.set_filter(TextureFilter::Linear);
    art_.renderer.draw_triangles(tex->id, tri.data(), int(tri.size()), mode, DepthMode::Off);
    art_.renderer.set_filter(TextureFilter::Point);
}

void SparkBrush::flat(const char* name, float half, uint32_t colour, BlendMode mode) const {
    const Vertex q[4] = {at({-half, -half, 0}, 0, 0, colour), at({half, -half, 0}, 1, 0, colour),
                         at({-half, half, 0}, 0, 1, colour), at({half, half, 0}, 1, 1, colour)};
    std::vector<Vertex> tri;
    quad(tri, q);
    paint(name, tri, mode);
}

void SparkBrush::sparks(const SparkSheet& sheet, const std::vector<Spark>& all, int layer, const Ramp& ramp) const {
    const float cell = 1.0f / float(sheet.across);
    const int column = layer % sheet.across, row = layer / sheet.across;
    std::vector<Vertex> tri;
    for (const Spark& s : all) {
        if (s.layer != layer || !s.p.alive()) continue;
        const Vertex mid = at({s.p.x, s.p.y, s.p.z}, 0, 0, tinted(ramp_colour(ramp, s.p.life), sheet.tint));
        const float h = s.p.size * unit_, cs = std::cos(s.p.angle) * h, sn = std::sin(s.p.angle) * h;
        Vertex q[4] = {mid, mid, mid, mid};
        for (int c = 0; c < 4; ++c) {
            const float ex = (c & 1) ? 1.0f : -1.0f, ey = (c & 2) ? 1.0f : -1.0f;
            q[c].x += ex * cs - ey * sn;
            q[c].y += ex * sn + ey * cs;
            q[c].u = cell * float(column + (c & 1));
            q[c].v = cell * float(row + (c >> 1));
        }
        quad(tri, q);
    }
    paint(sheet.name, tri, ramp.mode);
}

}  // namespace sacred::scene
