#include "scene/health_ring.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace sacred::scene {

namespace {

// Ecken im Quadrat (-1..1), +y zum Betrachter; u = (x + 1) / 2, v = (1 - y) / 2.
struct Point {
    float first, second;
};

std::vector<Point> ring_fill(float share) {
    // Füllung: Fächer von der Mitte ab (0, 1) über die Ecken bis zum Strahl 2 pi h von +y nach +x.
    const Point rim[] = {{0, 1}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};
    const float a = share * 6.283185307f;
    const float scale = (std::max)(std::fabs(std::sin(a)), std::fabs(std::cos(a)));
    const Point end{std::sin(a) / scale, std::cos(a) / scale};
    const int full = (std::min)(8, int(8 * share));
    std::vector<Point> fill;
    for (int i = 0; i <= full && i < 8; ++i) {
        fill.push_back({0, 0});
        fill.push_back(rim[i]);
        fill.push_back(i == full ? end : rim[i + 1]);
    }
    return fill;
}

}  // namespace

void draw_health_ring(Renderer& r, const RingSpot& at, const game::Combat::HealthRing& ring, const RingArt& art) {
    const game::View& v = at.view;
    const float unit = float(game::kModelPixels * v.zoom);
    const float ox = float(v.screen_x(at.fx));
    const float oy = float(v.screen_y(at.fy) - at.height * game::kModelPixels * game::kViewCos * v.zoom);
    auto draw = [&](const char* name, uint32_t color, const std::vector<Point>& tri) {
        uint32_t index = 0;
        if (tri.empty() || !art.lookup.locate_index(name, &index)) return;
        constexpr bool kAllowPage = false;
        const TexRef* tex = art.pages.get(index, kAllowPage);
        if (!tex) return;
        std::vector<Vertex> out(tri.size());
        for (size_t i = 0; i < tri.size(); ++i) {
            out[i].x = ox + unit * at.half * tri[i].first;
            out[i].y = oy + unit * at.half * float(game::kViewSin) * tri[i].second;
            out[i].u = tex->map_u((tri[i].first + 1) / 2);
            out[i].v = tex->map_v((1 - tri[i].second) / 2);
            out[i].color = color;
        }
        r.draw_triangles(tex->id, out.data(), int(out.size()), BlendMode::Alpha, DepthMode::Off);
    };
    const std::vector<Point> fill = ring_fill(ring.share);
    const std::vector<Point> square = {{-1, 1}, {1, 1}, {-1, -1}, {1, 1}, {1, -1}, {-1, -1}};
    r.set_alpha_test(false);
    r.set_filter(TextureFilter::Linear);
    draw("UI_DISPLAY_GROUNDSYMBOL01", ring.alpha << 24 | ring.fill, fill);
    draw("UI_DISPLAY_GROUNDSYMBOL02", ring.alpha << 24 | ring.frame, square);
    r.set_filter(TextureFilter::Point);
    r.set_alpha_test(true);
}

}  // namespace sacred::scene
