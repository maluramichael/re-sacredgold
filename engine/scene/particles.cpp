#include "scene/particles.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "game/coords.h"
#include "game/session.h"
#include "game/terrain.h"

namespace sacred::scene {
namespace {

constexpr float kPi = 3.14159265f;
constexpr size_t kMaxSystems = 192;
constexpr uint32_t kSoundStatue = 7002;  // 0x4A9637: 0x6770E0(0x1B5A), die Kennung 7002

bool iequal_hero(const std::string& s) {
    static const char kHero[] = "hero";
    if (s.size() != 4) return false;
    for (size_t i = 0; i < 4; ++i)
        if (std::tolower(static_cast<unsigned char>(s[i])) != kHero[i]) return false;
    return true;
}

// Ramp des Rauchs (0x796E10 Fall 10, OpenSacred effects.md): Alpha 0,996 beim Entstehen, 0,39 nach 60 Einträgen, 0 nach
// weiteren 196; Leben 255 ist der erste Eintrag.
float smoke_alpha(float life) {
    const float entry = 255.0f - std::clamp(life, 0.0f, 255.0f);  // Einträge seit der Geburt
    if (entry < 60.0f) return 0.996f + (0.39f - 0.996f) * entry / 60.0f;
    return std::max(0.0f, 0.39f * (1.0f - (entry - 60.0f) / 196.0f));
}

}  // namespace

bool particle_variant_supported(int variant) {
    return variant == 1 || variant == 2 || variant == 4 || variant == 10;
}

const char* particle_texture(ParticleLook look) {
    static const char* const kNames[size_t(ParticleLook::Count)] = {
        "PARTICLE_SPARK02", "PARTICLE_SPARK06", "PARTICLE_SMOKE04", "PARTICLE_SPARK07",
        "PARTICLE_GLOW01",  "PARTICLE_GLOW03",  "PARTICLE_CLOUD01"};
    return kNames[size_t(look)];
}

// Weiß mit Alphamaske (Rauch, Wolke) mischt nach Alpha, Farbe auf Schwarz (Funken, Glühen) addiert.
bool particle_additive(ParticleLook look) {
    return look != ParticleLook::Smoke04 && look != ParticleLook::Cloud01;
}

bool Particles::emit_preset(const FxPreset& p, uint32_t event_rgb, double ux, double uy, double base, double radius) {
    if (p.count <= 0) return false;
    ParticleSystem sys;
    sys.variant = 0;
    sys.look = p.look;
    sys.rgb = (p.rgb ? p.rgb : event_rgb) & 0xFFFFFFu;
    sys.ux = ux;
    sys.uy = uy;
    sys.base = float(base);
    // Ein Halbmesser in Welteinheiten auf dem Bildschirm: waagerecht 1,265 Pixel je Einheit, senkrecht 0,632
    // (game/coords.h), im Modellrahmen durch 1,92 und 0,859 Pixel je Einheit.
    const float rx = p.scale_radius ? float(radius * game::kWorldToModelX) * p.radius : p.radius;
    const float ry = p.scale_radius ? float(radius * game::kWorldToModelY) * p.radius : p.radius;
    sys.particles.resize(size_t(p.count));
    for (Particle& q : sys.particles) {
        const float a = roll() * 2.0f * kPi;
        const float ca = std::cos(a), sa = std::sin(a);
        switch (p.shape) {
            case FxShape::Ring:
                q.x = rx * ca;
                q.y = ry * sa;
                break;
            case FxShape::Disc:
            case FxShape::Column: {
                const float r = std::sqrt(roll());
                q.x = rx * r * ca;
                q.y = ry * r * sa;
                break;
            }
            case FxShape::Burst:
            default:
                q.x = spread(rx);
                q.y = spread(ry);
                break;
        }
        q.z = p.z0 + roll() * p.z_spread;
        q.vx = spread(p.vxy) + p.push * ca;
        q.vy = spread(p.vxy) + p.push * sa;
        q.vz = p.vz + spread(p.vz_spread);
        q.buoyancy = p.g + spread(p.g_spread);
        q.size = (std::max)(0.5f, p.size + spread(p.size_spread));
        q.size_rate = p.size_rate;
        q.life_rate = p.life_rate;
        q.angle = roll() * 2.0f * kPi;
        q.angle_rate = spread(p.spin);
    }
    if (systems_.size() >= kMaxSystems) systems_.erase(systems_.begin());
    systems_.push_back(std::move(sys));
    return true;
}

float Particles::roll() {
    seed_ = seed_ * 1664525u + 1013904223u;
    return float((seed_ >> 8) & 0xFFFFu) / 65536.0f;
}

size_t Particles::alive() const {
    size_t n = 0;
    for (const ParticleSystem& s : systems_)
        for (const Particle& p : s.particles) n += p.alive() ? 1 : 0;
    return n;
}

bool Particles::emit(int variant, uint32_t rgb, double ux, double uy, double base, double body) {
    if (!particle_variant_supported(variant)) return false;
    ParticleSystem sys;
    sys.variant = variant;
    sys.rgb = rgb & 0xFFFFFFu;
    sys.ux = ux;
    sys.uy = uy;
    sys.base = float(base);
    switch (variant) {
        case 1:    // 150 Funken auf einem Ring vom Halbmesser 25 (0x796E10 Fall 1)
        case 4: {  // 500 auf einem Ring von 10, mit Ton
            const bool big = variant == 1;
            const int count = big ? 150 : 500;
            const float radius = big ? 25.0f : 10.0f, rise = big ? 2.0f : 1.0f, size = big ? 20.0f : 7.0f;
            sys.look = ParticleLook::Sparks02;
            sys.particles.resize(size_t(count));
            for (Particle& p : sys.particles) {
                const float a = roll() * 2.0f * kPi;
                p.x = radius * std::cos(a);
                p.y = radius * std::sin(a);
                p.vz = rise;
                p.buoyancy = -(10.0f + 80.0f * roll());  // wird immer schneller
                p.size = size;
                p.size_rate = -8.0f;                    // 20 / 8 = 2,5 s, 7 / 8 = 0,875 s
                p.life_rate = big ? -104.0f : -292.0f;  // Leben 255: 2,45 s und 0,873 s
                p.angle = roll() * 2.0f * kPi;
                p.angle_rate = big ? 3.0f : 0.0f;
            }
            break;
        }
        case 2: {  // 500 Funken im Körper, Größe 7 +- 3, die um 5 je Sekunde schrumpft, still, Leben bleibt
            sys.look = ParticleLook::Sparks06;
            sys.fades = false;
            sys.particles.resize(500);
            for (Particle& p : sys.particles) {
                const float a = roll() * 2.0f * kPi, r = 16.0f * std::sqrt(roll());
                p.x = r * std::cos(a);
                p.y = r * std::sin(a);
                p.z = float(body) * roll();
                p.size = 7.0f + spread(3.0f);
                p.size_rate = -5.0f;
            }
            break;
        }
        case 10: {  // Rauch: 25 Wolken, 1,275 s
            sys.look = ParticleLook::Smoke04;
            sys.tinted = true;
            sys.particles.resize(25);
            for (Particle& p : sys.particles) {
                p.x = spread(15.0f);
                p.y = spread(15.0f);
                p.z = spread(4.0f);
                p.vx = spread(15.0f);
                p.vy = spread(15.0f);
                p.vz = 5.0f;
                p.buoyancy = -60.0f + spread(10.0f);
                p.size = 8.0f + spread(1.0f);
                p.size_rate = 10.0f;  // wächst
                p.life_rate = -200.0f;
                p.angle = kPi + spread(kPi);
            }
            break;
        }
        default:
            return false;
    }
    if (systems_.size() >= kMaxSystems) systems_.erase(systems_.begin());
    systems_.push_back(std::move(sys));
    return true;
}

void Particles::update(double dt) {
    const float d = float(dt);
    for (ParticleSystem& s : systems_) {
        for (Particle& p : s.particles) {
            if (!p.alive()) continue;
            p.x += p.vx * d;
            p.y += p.vy * d;
            p.z += p.vz * d;
            p.vz -= p.buoyancy * d;  // 0x7640C0: je Sekunde fällt die senkrechte Geschwindigkeit um g
            p.angle += p.angle_rate * d;
            p.life += p.life_rate * d;
            p.size += p.size_rate * d;
        }
    }
    systems_.erase(std::remove_if(systems_.begin(), systems_.end(),
                                  [](const ParticleSystem& s) {
                                      for (const Particle& p : s.particles)
                                          if (p.alive()) return false;
                                      return true;
                                  }),
                   systems_.end());
}

void Particles::draw(Renderer& r, const game::View& v, TexturePages& pages, TextureLookup& lookup, bool tinted_pass) {
    const float unit = float(game::kModelPixels * v.zoom);
    const float vs = float(game::kViewSin), vc = float(game::kViewCos);
    r.set_alpha_test(false);
    r.set_filter(TextureFilter::Linear);
    for (int pass = 0; pass < int(ParticleLook::Count); ++pass) {
        const ParticleLook look = ParticleLook(pass);
        uint32_t index = 0;
        std::vector<Vertex> tri;
        for (const ParticleSystem& s : systems_) {
            if (s.look != look || s.tinted != tinted_pass) continue;
            const float ox = float(v.screen_x(game::units_to_px_x(s.ux, s.uy)));
            const float oy = float(v.screen_y(game::units_to_px_y(s.ux, s.uy)));
            for (const Particle& p : s.particles) {
                if (!p.alive()) continue;
                const float cx = ox + unit * p.x, cy = oy + unit * (vs * p.y - vc * (s.base + p.z));
                const float h = p.size * unit;
                if (cx + h < 0 || cx - h > float(v.width) || cy + h < 0 || cy - h > float(v.height)) continue;
                const float life = std::clamp(p.life, 0.0f, 255.0f) / 255.0f;
                const float a = look == ParticleLook::Smoke04 ? smoke_alpha(p.life) : (s.fades ? life : 1.0f);
                const uint32_t alpha = uint32_t(std::clamp(a, 0.0f, 1.0f) * 255.0f);
                const uint32_t colour = alpha << 24 | s.rgb;
                const float cs = std::cos(p.angle), sn = std::sin(p.angle);
                const float ex[4] = {-1, 1, -1, 1}, ey[4] = {-1, -1, 1, 1};
                Vertex q[4];
                for (int c = 0; c < 4; ++c) {
                    const float lx = ex[c] * h, ly = ey[c] * h;
                    q[c].x = cx + lx * cs - ly * sn;
                    q[c].y = cy + lx * sn + ly * cs;
                    q[c].u = ex[c] > 0 ? 1.0f : 0.0f;
                    q[c].v = ey[c] > 0 ? 1.0f : 0.0f;
                    q[c].color = colour;
                }
                for (int k : {0, 1, 2, 1, 3, 2}) tri.push_back(q[k]);
            }
        }
        if (tri.empty() || !lookup.locate_index(particle_texture(look), &index)) continue;
        const TexRef* tex = pages.get(index, false);
        if (!tex) continue;
        for (Vertex& p : tri) {
            p.u = tex->map_u(p.u);
            p.v = tex->map_v(p.v);
        }
        r.draw_triangles(tex->id, tri.data(), int(tri.size()),
                         particle_additive(look) ? BlendMode::Additive : BlendMode::Alpha, DepthMode::Off);
    }
    r.set_filter(TextureFilter::Point);
}

std::vector<uint32_t> emit_script_particles(Particles& p, game::GameSession& s,
                                            const std::vector<game::ParticleRequest>& requests) {
    std::vector<uint32_t> sounds;
    for (const game::ParticleRequest& q : requests) {
        const int variant = q.statue ? 2 : (q.count >= 3 ? q.n[3] : 0);
        if (!particle_variant_supported(variant) || !q.second.empty()) continue;
        // Ort: der Held, die Kreatur des ersten Namens, sonst die Mitte der Zelle (nur wenn beide Zahlen über 0
        // liegen).
        double ux = 0, uy = 0, base = 0, body = 0;
        bool placed = false;
        if (q.statue || iequal_hero(q.name)) {
            const game::Hero& h = s.game().hero();
            ux = h.x;
            uy = h.y;
            base = s.terrain().stand_height(h.x, h.y, h.floor);
            body = 60.0;  // Annahme: ein Körper von etwa 60 Einheiten Höhe, das Original nimmt die Ecken des Modells
            placed = true;
        } else if (!q.name.empty()) {
            if (const game::Creature* c = s.population().find_creature(q.name)) {
                ux = c->x;
                uy = c->y;
                base = s.terrain().stand_height(c->x, c->y, c->floor);
                body = 50.0;
                placed = true;
            }
        }
        if (!placed && q.count >= 2 && q.n[0] > 0 && q.n[1] > 0) {
            ux = (double(q.n[0]) + 0.5) * game::kCellUnits;
            uy = (double(q.n[1]) + 0.5) * game::kCellUnits;
            base = s.terrain().stand_height(ux, uy, std::max(0, q.n[4]));
            placed = true;
        }
        if (!placed) continue;
        const uint32_t rgb = q.statue ? kStatueGold : uint32_t(q.n[2]) & 0xFFFFFFu;
        if (!p.emit(variant, rgb, ux, uy, base, body)) continue;
        if (variant == 4) sounds.push_back(kSoundSpawn);
        if (q.statue) sounds.push_back(kSoundStatue);
    }
    return sounds;
}

}  // namespace sacred::scene
