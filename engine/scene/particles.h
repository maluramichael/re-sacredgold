#pragma once
// Partikel der Skripte (#3713, docs/module-game.md "Partikel"): der Befehl Partikel (99, 0x4A8BB0) macht ein System des
// Typs 856, cParticleSystem_generic, mit einer Variante: 1 und 4 Ringe aus Funken (rote Ringe der Feuer- und
// Geisterstätten, Funken bei neuen Gegenständen), 2 die Funken der Kraftquelle der Statuen auf dem Helden, 10 der Rauch
// der Gräber. Die Teilchen leben im Rahmen der Modelle (x rechts, y zum Betrachter, z nach oben, Einheiten wie die
// Modelle, 1,92 Pixel je Einheit bei Zoom 1, game/coords.h) und werden als Vierecke zur Kamera gezeichnet.
//
// Zahlen der Varianten aus OpenSacred docs/re/effects.md und docs/re/netscript.md (am Code von 0x796E10 gelesen); hier
// selbst gelesen: das Gold 0xD0A527, die Variante 2, der Ton 7002 und die Anzahl der Zahlen im Zweig der Statuen
// (0x4A9502 bis 0x4A9645). Eigene Festlegungen stehen in docs/module-game.md "Partikel".
#include <cstdint>
#include <string>
#include <vector>

#include "game/game.h"
#include "game/script_scene.h"
#include "gfx/renderer.h"
#include "model/render.h"
#include "scene/texture_pages.h"

namespace sacred::game {
class GameSession;
}

namespace sacred::scene {

constexpr uint32_t kStatueGold = 0xD0A527u;  // 0x4A95B6: die Farbe der Funken der Kraftquelle
constexpr uint32_t kSoundSpawn = 2050;       // SOUND_FX_SPAWN, Variante 4

// Ob die Variante gebaut ist (1, 2, 4 und 10).
bool particle_variant_supported(int variant);

struct Particle {
    float x = 0, y = 0, z = 0;      // Modelleinheiten um den Ursprung des Systems
    float vx = 0, vy = 0, vz = 0;   // Einheiten je Sekunde
    float buoyancy = 0;             // g: je Sekunde fällt vz um g, ein negatives steigt
    float size = 0, size_rate = 0;  // halbe Seite des Vierecks, Änderung je Sekunde
    float life = 255, life_rate = 0;
    float angle = 0, angle_rate = 0;
    bool alive() const { return life > 0.0f && size > 0.0f; }
};

// Die Bilder (texture.pak, PARTICLE_*): Funken und Glühen malen additiv, Rauch und Wolke nach Alpha.
enum class ParticleLook : uint8_t { Sparks02, Sparks06, Smoke04, Sparks07, Glow01, Glow03, Cloud01, Count };
const char* particle_texture(ParticleLook look);
bool particle_additive(ParticleLook look);

// Wo die Teilchen eines Satzes entstehen (Einheiten des Modellrahmens um den Ort, bei radius_scale mal dem Halbmesser
// des Ereignisses in Welteinheiten, umgerechnet).
enum class FxShape : uint8_t {
    Burst,  // ein Würfel von +-radius um den Punkt
    Ring,   // auf dem Kreis radius
    Disc,   // in der Scheibe radius
    Column  // über der Scheibe radius, Höhe z0 bis z0 + z_spread
};

// Beschreibung einer Wirkung aus Teilchen (scene/art_fx.h hat die Sätze und die Tabelle der Künste). Felder wie die
// Blöcke und Schichten des Originals (OpenSacred effects.md "The emission"): Größe, Spreizung, Geschwindigkeit,
// Schwerkraft g (positiv fällt, negativ steigt), Lebenssprünge je Sekunde (Leben 255 bis 0).
struct FxPreset {
    ParticleLook look;
    FxShape shape;
    bool scale_radius;  // radius gilt mal dem Halbmesser des Ereignisses (Welteinheiten, umgerechnet)
    int count;
    float radius;        // Modelleinheiten
    float z0, z_spread;  // Höhe über dem Boden, Spreizung (bei Column die Höhe der Säule)
    float push;          // Geschwindigkeit aus der Mitte (Ring, Disc), negativ nach innen
    float vxy, vz, vz_spread;
    float g, g_spread;
    float size, size_spread, size_rate;
    float life_rate;  // je Sekunde, negativ
    float spin;       // Drehung des Bildes je Sekunde
    uint32_t rgb;     // 0: die Farbe des Ereignisses
};

struct ParticleSystem {
    int variant = 0;
    ParticleLook look = ParticleLook::Sparks02;
    uint32_t rgb = 0xFFFFFF;  // 0x00RRGGBB
    double ux = 0, uy = 0;    // Ort in Welteinheiten
    float base = 0;           // Höhe des Bodens dort, Modelleinheiten
    bool tinted = false;      // vom Licht des Ortes gefärbt (der Rauch), sonst unberührt von der Nacht
    bool fades = true;        // Alpha folgt dem Leben (Funken der Ringe); die Funken der Statue bleiben hell
    std::vector<Particle> particles;
};

class Particles {
public:
    explicit Particles(uint32_t seed = 0x9A27C1E5u) : seed_(seed) {}

    // Macht ein System der Variante am Ort (ux, uy) auf Höhe base. body: Höhe des Körpers für die Variante 2 (die
    // Funken liegen im Körper des Helden). false, wenn die Variante fehlt.
    bool emit(int variant, uint32_t rgb, double ux, double uy, double base, double body = 0.0);
    // Macht ein System nach einem Satz (Wirkungen der Künste); event_rgb gilt bei rgb 0, radius in Welteinheiten.
    // false bei count 0.
    bool emit_preset(const FxPreset& p, uint32_t event_rgb, double ux, double uy, double base, double radius = 0.0);

    void update(double dt);

    // Zeichnet die Systeme: tinted_pass false die ungetönten (nach dem Licht der Welt, ohne Tiefenprüfung), true den
    // Rauch (vor dem Licht, damit die Nacht ihn dunkelt).
    void draw(Renderer& r, const game::View& v, TexturePages& pages, TextureLookup& lookup, bool tinted_pass);

    size_t systems() const { return systems_.size(); }
    size_t alive() const;
    const std::vector<ParticleSystem>& list() const { return systems_; }
    void clear() { systems_.clear(); }

private:
    float roll();  // 0 bis 1
    float spread(float s) { return (roll() * 2.0f - 1.0f) * s; }
    uint32_t seed_;
    std::vector<ParticleSystem> systems_;
};

// Die Aufträge der Skripte (take_particles) werden Systeme am Helden, an einer Kreatur oder in einer Zelle. Rückgabe:
// die Töne, die dazu klingen (Kennungen aus sound.pak).
std::vector<uint32_t> emit_script_particles(Particles& p, game::GameSession& s,
                                            const std::vector<game::ParticleRequest>& requests);

}  // namespace sacred::scene
