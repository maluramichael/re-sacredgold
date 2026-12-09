#include "scene/weather_view.h"

#include <algorithm>
#include <cmath>

#include "game/clock.h"

namespace sacred::scene {
namespace {

constexpr float kBaseHeight = 768.0f;       // das Original rechnet für 1024 x 768
constexpr uint32_t kSnowKey = 0xFFFF0003u;  // eigener Platz in TexturePages für die deckende Flockentextur

// Verteilung des Zufalls ohne Zustand: gleiche Zahlen, gleiches Bild (Tests, Bildvergleich).
uint32_t mix(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

float unit(uint32_t h) {
    return float(h & 0xFFFFFFu) / float(0x1000000);
}

Vertex corner(float x, float y, float u, float v, uint32_t color) {
    Vertex p;
    p.x = x;
    p.y = y;
    p.u = u;
    p.v = v;
    p.color = color;
    return p;
}

void quad(std::vector<Vertex>& out, const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) {
    // a oben links, b oben rechts, c unten links, d unten rechts
    for (const Vertex& p : {a, b, c, b, d, c}) out.push_back(p);
}

}  // namespace

WeatherView::WeatherView(TexturePages& pages, TextureLookup& lookup) : pages_(pages), lookup_(lookup) {
    flakes_.resize(size_t(game::kMaxFlakes));
    for (size_t i = 0; i < flakes_.size(); ++i) spawn(flakes_[i], uint32_t(i), false);
}

// Eine Flocke entsteht an einer zufälligen Stelle des Bilds, Größe 2 bis 10 (0x41A4F0).
void WeatherView::spawn(Flake& f, uint32_t salt, bool top) {
    const uint32_t h = mix(salt, ++reroll_);
    f.x = unit(h) * 1400.0f;  // reicht für Seitenverhältnisse bis 21:9, das Zeichnen wickelt auf die Breite
    f.y = top ? 0.0f : unit(mix(h, 1)) * kBaseHeight;
    f.size = 2.0f + float(mix(h, 2) % 9u);
}

void WeatherView::draw_precipitation(Renderer& r, const game::View& v, const game::Weather& w, int minute_of_day,
                                     double dt) {
    last_drops_ = last_flakes_ = 0;
    ++frame_;
    const game::Wind wind = game::wind_at(minute_of_day);
    const float f = float(v.height) / kBaseHeight;
    const float vw = float(v.width) / f;  // Breite in Pixeln des Bilds von 768 Zeilen
    // Flocken bewegen, auch ohne Zeichnen im Verlies (die Zahl bestimmt, welche zählen).
    const float step = float(dt);
    for (Flake& fl : flakes_) {
        fl.y += 10.0f * fl.size * step;
        fl.x += float(std::cos(0.1 * double(fl.y))) * step * fl.size * 5.0f;
        fl.x += float(wind.x()) * step * 60.0f;  // je Bild des Originals, nicht je Sekunde (0x41A4F0)
        if (fl.y > 2.0f * kBaseHeight) spawn(fl, uint32_t(&fl - flakes_.data()), false);
    }
    if (w.dungeon()) return;

    r.set_alpha_test(false);
    const int drops = std::min(w.drops(), game::kMaxDrops);
    if (drops > 0) {
        std::vector<Vertex> tri;
        tri.reserve(size_t(drops) * 6);
        const float lean = float(wind.x());
        for (int i = 0; i < drops; ++i) {
            const uint32_t h = mix(frame_, uint32_t(i));
            const float x = unit(h) * float(v.width), y = unit(mix(h, 7)) * float(v.height);
            const float len = (5.0f + 15.0f * unit(mix(h, 9))) * f;
            const float dx = len * lean;  // der Kopf des Tropfens liegt um len mal Wind neben dem Fuß (Annahme)
            const float half = 0.5f * std::max(1.0f, f);
            const uint32_t top = 0x00FFFFFFu, bottom = 0xFFFFFFFFu;
            quad(tri, corner(x + dx - half, y - len, 0, 0, top), corner(x + dx + half, y - len, 0, 0, top),
                 corner(x - half, y, 0, 0, bottom), corner(x + half, y, 0, 0, bottom));
        }
        r.draw_triangles(0, tri.data(), int(tri.size()), BlendMode::Alpha, DepthMode::Off);
        last_drops_ = drops;
    }
    const int flakes = std::min(w.flakes(), game::kMaxFlakes);
    if (flakes > 0) {
        // Das Original addiert die Flocken mit ONE, ONE (0x643430): das Alpha der Textur (hier gleich dem Rot, im
        // Mittel 4,7 von 255) zählt nicht. Additive rechnet mit Alpha, darum liegt die Textur hier mit Alpha 255 vor.
        const TexRef* tex = pages_.find(kSnowKey);
        if (!tex) {
            if (const Image* src = lookup_.get("PARTICLE_SPARK03")) {
                Image opaque = *src;
                for (uint32_t& p : opaque.pixels) p |= 0xFF000000u;
                tex = pages_.upload(kSnowKey, opaque, false);
            }
        }
        if (tex) {
            std::vector<Vertex> tri;
            tri.reserve(size_t(flakes) * 6);
            for (int i = 0; i < flakes; ++i) {
                const Flake& fl = flakes_[size_t(i)];
                float x = std::fmod(fl.x, vw);
                if (x < 0) x += vw;
                const float y = std::fmod(fl.y, kBaseHeight);
                const float cx = x * f, cy = y * f, s = fl.size * f;
                const uint32_t white = 0xFFFFFFFFu;
                quad(tri, corner(cx - s, cy - s, tex->map_u(0), tex->map_v(0), white),
                     corner(cx + s, cy - s, tex->map_u(1), tex->map_v(0), white),
                     corner(cx - s, cy + s, tex->map_u(0), tex->map_v(1), white),
                     corner(cx + s, cy + s, tex->map_u(1), tex->map_v(1), white));
            }
            r.set_filter(TextureFilter::Linear);
            r.draw_triangles(tex->id, tri.data(), int(tri.size()), BlendMode::Additive, DepthMode::Off);
            r.set_filter(TextureFilter::Point);
            last_flakes_ = flakes;
        }
    }
}

void WeatherView::draw_fog(Renderer& r, const game::View& v, const game::Weather& w, int minute_of_day, double time_s) {
    const int alpha = std::clamp(w.fog_alpha(), 0, 255);
    if (alpha <= 0 || w.dungeon()) return;
    uint32_t index = 0;
    if (!lookup_.locate_index("WEATHER_FOG01", &index)) return;
    const TexRef* tex = pages_.get(index, false);
    if (!tex) return;
    // Weiß am Tag, nachts 255 - 0,5078125 N in Rot und Grün und 255 - 0,2734375 N in Blau (0x890944, 0x890940).
    const int night = game::night_level(minute_of_day);
    const uint32_t rg = uint32_t(std::clamp(255.0 - 0.5078125 * night, 0.0, 255.0));
    const uint32_t b = uint32_t(std::clamp(255.0 - 0.2734375 * night, 0.0, 255.0));
    const uint32_t colour = uint32_t(alpha) << 24 | rg << 16 | rg << 8 | b;
    const float f = float(v.height) / kBaseHeight;
    // Zwei Schichten: Kachelgröße, Mitführung der Kamera und Drift in Kacheln je Sekunde (0x890..., OpenSacred).
    struct Layer {
        float tile, follow, drift_x, drift_y;
    };
    const Layer layers[2] = {{1024.0f * f, 0.5f, 0.045f, 0.028f}, {768.0f * f, 0.75f, 0.079f, 0.061f}};
    r.set_filter(TextureFilter::Linear);
    std::vector<Vertex> tri;
    for (const Layer& l : layers) {
        tri.clear();
        const float ox = std::fmod(float(-v.cam_x * v.zoom) * l.follow + float(time_s) * l.drift_x * l.tile, l.tile);
        const float oy = std::fmod(float(-v.cam_y * v.zoom) * l.follow + float(time_s) * l.drift_y * l.tile, l.tile);
        const float x0 = ox - (ox > 0 ? l.tile : 0.0f), y0 = oy - (oy > 0 ? l.tile : 0.0f);
        const int nx = int(std::ceil((float(v.width) - x0) / l.tile)),
                  ny = int(std::ceil((float(v.height) - y0) / l.tile));
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                const float x = x0 + float(i) * l.tile, y = y0 + float(j) * l.tile;
                quad(tri, corner(x, y, tex->map_u(0), tex->map_v(0), colour),
                     corner(x + l.tile, y, tex->map_u(1), tex->map_v(0), colour),
                     corner(x, y + l.tile, tex->map_u(0), tex->map_v(1), colour),
                     corner(x + l.tile, y + l.tile, tex->map_u(1), tex->map_v(1), colour));
            }
        r.draw_triangles(tex->id, tri.data(), int(tri.size()), BlendMode::Alpha, DepthMode::Off);
    }
    r.set_filter(TextureFilter::Point);
}

}  // namespace sacred::scene
