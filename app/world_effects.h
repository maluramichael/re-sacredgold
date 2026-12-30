#pragma once
// Weather, script particles and the effects of combat arts in the running game (docs/module-game.md "Wetter",
// "Partikel" and "Wirkungen der Künste"): their state, the update after the simulation step, the places of a frame
// where they are drawn and the reset on load.
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "audio/mixer.h"
#include "game/weather.h"
#include "scene/art_fx.h"
#include "scene/forge_fx.h"
#include "scene/gun_fx.h"
#include "scene/particles.h"
#include "scene/weather_view.h"

namespace sacred {

namespace coop {
class RemoteForms;
}
namespace flow {
class Soundtrack;
}

// What the update reads from the running game.
struct WorldEffectsSources {
    game::GameSession& session;
    const game::View& view;
    flow::Soundtrack& soundtrack;
    coop::RemoteForms& forms;  // the effects the other players of a network game see
    scene::ActorModels& actor_models;
    bool audible;    // the sound bank is there
    bool follow;     // the camera follows the hero
    bool map_pause;  // the world map stops the weather
};

class WorldEffects {
public:
    // A new or loaded game. The art effects and the time of the snowflakes run on.
    void reset(scene::TexturePages& pages, TextureLookup& lookup);
    // "rain", "fog" or "snow" with a strength of 0 to 100, "none" or "off", "release" (back to the sectors).
    void set_weather(const std::string& kind, int value);
    // The systems of the script's particle command, with the sounds they bring.
    void emit(game::GameSession& session, const std::vector<game::ParticleRequest>& requests,
              flow::Soundtrack& soundtrack, bool audible);
    size_t particle_systems() const { return particles_.systems(); }
    void update(double dt, const WorldEffectsSources& src);

    // The places of a frame, in this order: before the figures, after them, before and after the light of the world.
    void add_craters(const scene::GunFx::Art& art, std::vector<scene::SceneObject>& out) const;
    void draw_before_light(const scene::GunFx::Art& art, int minute_of_day);
    void add_lights(std::vector<scene::LightSource>& lights) const { forge_fx_.add_lights(lights); }
    void draw_after_light(const scene::GunFx::Art& art, const scene::ForgeFx::Assets& forge,
                          const scene::WorldLight& light, int minute_of_day, double game_time);

private:
    void update_weather(double dt, const WorldEffectsSources& src);

    game::Weather weather_;
    std::unique_ptr<scene::WeatherView> weather_view_;  // from the first reset on
    scene::Particles particles_;
    scene::ArtEffects art_fx_;
    scene::ForgeFx forge_fx_;  // the forge ritual of quest 72 and 73
    scene::GunFx gun_fx_;      // the fires of the Dwarf's gun arts
    SoundHandle rain_voice_ = 0;
    double weather_dt_ = 0;  // logic time since the last drawn frame (snowflakes)
};

}  // namespace sacred
