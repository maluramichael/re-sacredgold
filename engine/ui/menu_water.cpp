#include "ui/menu_water.h"

#include <cmath>

#include "gfx/renderer.h"
#include "ui/ui.h"

namespace sacred {
namespace {

constexpr int N = MenuWater::kSize;
constexpr float kDegToRad = 3.14159265f / 180.0f;

struct V3 {
    float x, y, z;
};
V3 sub(V3 a, V3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
float dot3(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
V3 norm3(V3 a) {
    const float l = std::sqrt(dot3(a, a));
    return l > 0 ? V3{a.x / l, a.y / l, a.z / l} : V3{0, 1, 0};
}

}  // namespace

WaterCamera water_camera_main() {
    return WaterCamera{45.0f, 1.43f, 77.5f, 14.4f};
}
WaterCamera water_camera_choice() {
    return WaterCamera{69.7f, 1.63f, 47.9f, 12.4f};
}

MenuWater::MenuWater(uint32_t seed) : h_(size_t(N) * N, 0.0f), v_(size_t(N) * N, 0.0f), rng_(seed ? seed : 1) {}

float MenuWater::random01() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return float(rng_ >> 8) / float(1u << 24);
}

bool MenuWater::moving(int row, int col) const {
    const int dx = col - 32, dy = row - 32;
    return dx * dx + dy * dy < 825;
}

void MenuWater::drop(int row, int col) {
    auto add = [&](int r, int c, float dv) {
        if (r < 0 || c < 0 || r >= N || c >= N || !moving(r, c)) return;
        v_[size_t(r) * N + size_t(c)] += dv;
    };
    add(row, col, -0.15f);
    add(row - 1, col, -0.075f);
    add(row + 1, col, -0.075f);
    add(row, col - 1, -0.075f);
    add(row, col + 1, -0.075f);
    add(row - 1, col - 1, -0.0325f);
    add(row - 1, col + 1, -0.0325f);
    add(row + 1, col - 1, -0.0325f);
    add(row + 1, col + 1, -0.0325f);
}

void MenuWater::step() {
    auto H = [&](int r, int c) { return h_[size_t(r) * N + size_t(c)]; };
    for (int r = 1; r < N - 1; ++r)
        for (int c = 1; c < N - 1; ++c) {
            if (!moving(r, c)) continue;
            float& v = v_[size_t(r) * N + size_t(c)];
            if (std::fabs(v) > 0.003f) v -= v * 0.01f;
            const float mean = (H(r - 1, c) + H(r + 1, c) + H(r, c - 1) + H(r, c + 1)) / 6.0f +
                               (H(r - 1, c - 1) + H(r - 1, c + 1) + H(r + 1, c - 1) + H(r + 1, c + 1)) / 12.0f;
            v += 0.25f * (mean - H(r, c));
        }
    double sum = 0;
    for (size_t i = 0; i < h_.size(); ++i) sum += double(h_[i]) + double(v_[i]);
    const float avg = float(sum / double(h_.size()));
    for (int r = 0; r < N; ++r)
        for (int c = 0; c < N; ++c) {
            if (!moving(r, c)) continue;
            const size_t i = size_t(r) * N + size_t(c);
            h_[i] += v_[i] - avg;
        }
}

int MenuWater::update(double dt) {
    if (dt < 0) dt = 0;
    if (dt > 0.5) dt = 0.5;
    int drops = 0;
    if (!started_) {
        started_ = true;
        next_drop_ = 0;
    }
    clock_ += dt;
    while (clock_ >= next_drop_) {
        const float r = random01();
        last_drop_col_ = int(std::floor(64.0f * (0.3f + 0.4f * r)));
        drop(57, last_drop_col_);
        ++drops;
        next_drop_ += 1.5 + 2.5 * double(random01());
    }
    pending_ += dt;
    while (pending_ >= 1.0 / 30.0) {
        step();
        pending_ -= 1.0 / 30.0;
    }
    return drops;
}

void MenuWater::project(float x, float y, float z, float* sx, float* sy) const {
    const float cb = std::cos(cam_.tilt), sb = std::sin(cam_.tilt);
    const float wy = y * cb - z * sb;
    const float wz = y * sb + z * cb + cam_.shift;
    const float depth = wy + cam_.distance;
    const float th = std::tan(cam_.angle_deg * 0.5f * kDegToRad);
    const float tv = std::tan(cam_.angle_deg * 0.75f * 0.5f * kDegToRad);
    *sx = 512.0f + x / depth / th * 512.0f;
    *sy = 384.0f + wz / depth / tv * 384.0f;
}

float MenuWater::row_screen_y(int row, int col) const {
    float sx = 0, sy = 0;
    project(grid_x(col), 0, grid_z(row), &sx, &sy);
    return sy;
}

void MenuWater::draw(Ui& ui, TextureId bed, TextureId ref) const {
    Renderer* r = ui.renderer();
    if (!r) return;
    const UiScale& us = ui.scale();
    const RectF area = us.place(RectF{0, 0, 1024, 768});
    RectI clip{int(std::ceil(area.x)), int(std::ceil(area.y)), int(area.w), int(area.h)};
    r->set_clip(&clip);
    auto H = [&](int rr, int c) {
        rr = rr < 0 ? 0 : (rr >= N ? N - 1 : rr);
        c = c < 0 ? 0 : (c >= N ? N - 1 : c);
        return h_[size_t(rr) * N + size_t(c)];
    };
    std::vector<float> px(size_t(N) * N), py(size_t(N) * N), bu(size_t(N) * N), bv(size_t(N) * N);
    std::vector<float> mx(size_t(N) * N), mz(size_t(N) * N), qx(size_t(N) * N), qy(size_t(N) * N);
    for (int rr = 0; rr < N; ++rr)
        for (int c = 0; c < N; ++c) {
            const size_t i = size_t(rr) * N + size_t(c);
            const float x = grid_x(c), z = grid_z(rr), h = h_[i];
            float sx = 0, sy = 0;
            project(x, h, z, &sx, &sy);
            px[i] = us.off_x + sx * us.scale;
            py[i] = us.off_y + sy * us.scale;
            // Normale aus drei Höhendifferenzen je Richtung (Zeile/Spalte und die zwei Diagonalen).
            const float gx = (H(rr, c + 1) - H(rr, c - 1)) + (H(rr + 1, c + 1) - H(rr - 1, c - 1)) +
                             (H(rr - 1, c + 1) - H(rr + 1, c - 1));
            const float gz = (H(rr + 1, c) - H(rr - 1, c)) + (H(rr + 1, c + 1) - H(rr - 1, c - 1)) +
                             (H(rr + 1, c - 1) - H(rr - 1, c + 1));
            const V3 n = norm3(V3{gx, 1, gz});
            const V3 view = norm3(sub(V3{0, -60, 0}, V3{x, h, z}));
            const V3 t{-0.7502f * (view.x + 0.8817f * n.x), -0.7502f * (view.y + 0.8817f * n.y),
                       -0.7502f * (view.z + 0.8817f * n.z)};
            // Die Brechung schiebt die Koordinaten am Rand über 0..1 hinaus. Der Renderer kennt nur Clamp, das
            // gäbe Streifen; gespiegelt bleibt der Grund stetig (eigene Festlegung; wie das Original adressiert,
            // ist nicht gelesen).
            auto mirror = [](float u) { return u > 1 ? 2 - u : (u < 0 ? -u : u); };
            bu[i] = mirror((x + 20 * t.x) / 64.0f + 0.5f);
            bv[i] = mirror((z + 20 * t.z) / 64.0f + 0.5f);
            // Spiegelbild: flacher Punkt, verschoben um (Rx, Rz) t bis zur Kugel (Radius 35 um (0, 20, 0)).
            const V3 R{-0.7502f * 0.8817f * n.x, -0.7502f * (0.8817f * n.y + 1.0f), -0.7502f * 0.8817f * n.z};
            const V3 pc = sub(V3{x, 0, z}, V3{0, 20, 0});
            const float a = dot3(R, R), b = 2 * dot3(R, pc), cc = dot3(pc, pc) - 35.0f * 35.0f;
            const float disc = b * b - 4 * a * cc;
            float tt = 0;
            if (a > 0 && disc >= 0) {
                tt = (-b + std::sqrt(disc)) / (2 * a);
                if (tt < 0) tt = 0;
            }
            mx[i] = x + R.x * tt;
            mz[i] = z + R.z * tt;
            project(mx[i], 0, mz[i], &sx, &sy);
            qx[i] = us.off_x + sx * us.scale;
            qy[i] = us.off_y + sy * us.scale;
        }
    std::vector<Vertex> tris;
    tris.reserve(size_t(N - 1) * (N - 1) * 6);
    auto quad = [&](const float* xs, const float* ys, const float* us_, const float* vs_, const uint32_t* cols, int rr,
                    int c) {
        const size_t i00 = size_t(rr) * N + size_t(c), i01 = i00 + 1, i10 = i00 + N, i11 = i10 + 1;
        const size_t idx[6] = {i00, i01, i11, i00, i11, i10};
        for (size_t k : idx) {
            Vertex v;
            v.x = xs[k];
            v.y = ys[k];
            v.z = 0;
            v.u = us_ ? us_[k] : 0;
            v.v = vs_ ? vs_[k] : 0;
            v.color = cols ? cols[k] : 0xffffffffu;
            tris.push_back(v);
        }
    };
    // 1. Grund.
    if (bed) {
        for (int rr = 0; rr < N - 1; ++rr)
            for (int c = 0; c < N - 1; ++c) quad(px.data(), py.data(), bu.data(), bv.data(), nullptr, rr, c);
        r->draw_triangles(bed, tris.data(), int(tris.size()), BlendMode::Alpha, DepthMode::Off);
    }
    // 2. Spiegelbild: flaches Gitter, Textur ganz darüber, Punkte verschoben.
    std::vector<float> ru(size_t(N) * N), rv(size_t(N) * N);
    for (int rr = 0; rr < N; ++rr)
        for (int c = 0; c < N; ++c) {
            ru[size_t(rr) * N + size_t(c)] = float(c) / 63.0f;
            rv[size_t(rr) * N + size_t(c)] = float(rr) / 63.0f;
        }
    if (ref) {
        tris.clear();
        for (int rr = 0; rr < N - 1; ++rr)
            for (int c = 0; c < N - 1; ++c) quad(qx.data(), qy.data(), ru.data(), rv.data(), nullptr, rr, c);
        r->draw_triangles(ref, tris.data(), int(tris.size()), BlendMode::Alpha, DepthMode::Off);
    }
    // 3. Glanz: Grau nach der Fläche der verschobenen Zelle, additiv.
    std::vector<uint32_t> grey(size_t(N) * N, 0xff000000u);
    for (int rr = 0; rr < N - 1; ++rr)
        for (int c = 0; c < N - 1; ++c) {
            const size_t i = size_t(rr) * N + size_t(c);
            const float ax = mx[i + N + 1] - mx[i], az = mz[i + N + 1] - mz[i];
            const float bx = mx[i + 1] - mx[i + N], bz = mz[i + 1] - mz[i + N];
            const float cell = std::fabs(ax * bz - az * bx) * 0.5f;
            const int k = int(std::floor(4.0f * cell * cell));
            const uint32_t g = k >= 16 ? 0u : uint32_t(196 / (k + 1));
            grey[i] = 0xff000000u | g << 16 | g << 8 | g;
        }
    tris.clear();
    for (int rr = 0; rr < N - 1; ++rr)
        for (int c = 0; c < N - 1; ++c) quad(qx.data(), qy.data(), nullptr, nullptr, grey.data(), rr, c);
    r->draw_triangles(0, tris.data(), int(tris.size()), BlendMode::Additive, DepthMode::Off);
    r->set_clip(nullptr);
}

}  // namespace sacred
