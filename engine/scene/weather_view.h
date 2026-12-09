#pragma once
// Regen, Schnee und Nebel auf dem Bild (#3713, docs/module-game.md "Wetter"). Der Zustand liegt in game/weather.h.
//
// Reihenfolge im Bild: Regen und Schnee kommen vor dem Lichtdurchgang (scene/lighting.h), den das Wetter dann wie
// alles andere der Welt mitnimmt: in der Nacht sind Tropfen und Flocken dunkel, an Lichtquellen hell, wie das Original
// sie nach dem Licht an ihrer Stelle färbt (0x41B510). Der Nebel kommt danach mit eigener Nachtfarbe, über dem Schnee.
// Beide Renderer, nur Dreiecke und Texturen: Regen ohne Textur mit Alpha 0 oben und 255 unten, Schnee additiv mit
// PARTICLE_SPARK03, Nebel zwei Schichten WEATHER_FOG01 nach Alpha.
// Eigene Festlegungen: alle Größen gelten für ein Bild von 768 Zeilen und wachsen mit der Bildhöhe; der Nebel kachelt
// das Bild mit Vierecken und verschiebt sie mit der Kamera und seiner Drift (kein Texturwiederholen, das Seitentexturen
// nicht können); Kachelgröße und Mitführung der Kamera sind geschätzt.
#include <cstdint>
#include <vector>

#include "game/game.h"
#include "game/weather.h"
#include "gfx/renderer.h"
#include "model/render.h"
#include "scene/texture_pages.h"

namespace sacred::scene {

// Eine Schneeflocke in Bildpixeln eines Bilds von 768 Zeilen (0x41A4F0).
struct Flake {
    float x = 0, y = 0;
    float size = 2;  // 2 bis 10
};

class WeatherView {
public:
    WeatherView(TexturePages& pages, TextureLookup& lookup);

    // Regen und Schnee zeichnen und die Flocken um dt Sekunden bewegen. minute: Minute des Tages (Wind).
    // Im Verlies wird nichts gezeichnet.
    void draw_precipitation(Renderer& r, const game::View& v, const game::Weather& w, int minute_of_day, double dt);
    // Nebel (nach dem Licht). time_s: Zeit der Szene für die Drift.
    void draw_fog(Renderer& r, const game::View& v, const game::Weather& w, int minute_of_day, double time_s);

    // Für Tests: die Zahl der zuletzt gezeichneten Tropfen und Flocken.
    int last_drops() const { return last_drops_; }
    int last_flakes() const { return last_flakes_; }
    const std::vector<Flake>& flakes() const { return flakes_; }

private:
    void spawn(Flake& f, uint32_t salt, bool top);

    TexturePages& pages_;
    TextureLookup& lookup_;
    std::vector<Flake> flakes_;
    uint32_t frame_ = 0;
    uint32_t reroll_ = 0;
    int last_drops_ = 0, last_flakes_ = 0;
};

}  // namespace sacred::scene
