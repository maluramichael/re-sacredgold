#include "world_effects.h"

#include <algorithm>

#include "coop/remote_forms.h"
#include "flow/soundtrack.h"
#include "game/session.h"
#include "scene/actor_models.h"
#include "scene/texture_pages.h"

namespace sacred {

namespace {
// The two passes of Particles::draw: the smoke before the light of the world, the sparks after it.
constexpr bool kSmokePass = true;
constexpr bool kSparkPass = false;
}  // namespace

void WorldEffects::reset(scene::TexturePages& pages, TextureLookup& lookup) {
    weather_view_ = std::make_unique<scene::WeatherView>(pages, lookup);
    weather_ = game::Weather();
    particles_.clear();
    forge_fx_ = {};
    gun_fx_.clear();
    rain_voice_ = 0;
}

void WorldEffects::set_weather(const std::string& kind, int value) {
    if (kind == "rain") weather_.force(game::WeatherKind::Rain, value);
    if (kind == "fog") weather_.force(game::WeatherKind::Fog, value);
    if (kind == "snow") weather_.force(game::WeatherKind::Snow, value);
    if (kind == "none" || kind == "off") weather_.force_none();
    if (kind == "release") weather_.release();
}

void WorldEffects::emit(game::GameSession& session, const std::vector<game::ParticleRequest>& requests,
                        flow::Soundtrack& soundtrack, bool audible) {
    for (const uint32_t id : scene::emit_script_particles(particles_, session, requests))
        if (audible) soundtrack.sound(id, 1.0f);
}

void WorldEffects::update(double dt, const WorldEffectsSources& src) {
    game::GameSession& s = src.session;
    emit(s, s.host().take_particles(), src.soundtrack, src.audible);
    for (const game::ArtFx& e : src.forms.take_fx())
        if (e.floor == s.game().hero().floor) art_fx_.apply(particles_, e);
    art_fx_.update(particles_, s, dt, src.forms.visuals());
    particles_.update(dt);
    gun_fx_.update(dt);
    gun_fx_.take(s, src.actor_models);
    for (const uint32_t id : forge_fx_.update(s))
        if (src.audible) src.soundtrack.sound(id, 1.0f);
    if (s.shake().take_rumble() && src.audible) src.soundtrack.sound(game::ScreenShake::kRumble, 1.0f);
    if (!src.map_pause) update_weather(dt, src);
}

void WorldEffects::update_weather(double dt, const WorldEffectsSources& src) {
    game::GameSession& s = src.session;
    // The sector the camera shows (0x625290 takes the one of the view): the hero's while the camera follows him, else
    // the point of the free camera at height 0 (our own choice).
    double cux = s.game().hero().x, cuy = s.game().hero().y;
    if (!src.follow || s.host().focus_creature()) game::px_to_units(src.view.cam_x, src.view.cam_y, cux, cuy);
    const int hx = (std::max)(0, game::unit_to_cell(cux)) / kSectorCells;
    const int hy = (std::max)(0, game::unit_to_cell(cuy)) / kSectorCells;
    if (const game::SectorData* sd = s.store().peek(hx, hy)) {
        if (weather_.sector() != hy * 100 + hx) {
            weather_.enter_sector(hy * 100 + hx, sd->ls.sector.weather, sd->ls.sector.dungeon);
            s.shake().end_quake();
        }
    }
    weather_.update(dt);
    weather_dt_ += dt;
    if (src.audible) rain_voice_ = src.soundtrack.loop_sound(rain_voice_, 205, weather_.rain_volume() * 0.8f);
}

void WorldEffects::add_craters(const scene::GunFx::Art& art, std::vector<scene::SceneObject>& out) const {
    gun_fx_.add_craters(art, out);
}

// Rain, snow and the smoke of the scripts are drawn before the light and get dark with the world; the sparks of the
// scripts and the fog come after it (docs/module-game.md "Wetter" and "Partikel").
void WorldEffects::draw_before_light(const scene::GunFx::Art& art, int minute_of_day) {
    if (weather_view_) {
        weather_view_->draw_precipitation(art.renderer, art.view, weather_, minute_of_day, weather_dt_);
        weather_dt_ = 0;
    }
    particles_.draw(art.renderer, art.view, art.pages, art.lookup, kSmokePass);
}

void WorldEffects::draw_after_light(const scene::ForgeFx::Assets& assets, const scene::WorldLight& light,
                                    int minute_of_day, double game_time) {
    particles_.draw(assets.renderer, assets.view, assets.pages, assets.lookup, kSparkPass);
    forge_fx_.draw(assets);
    gun_fx_.draw({assets.renderer, assets.view, assets.pages, assets.lookup}, light);
    if (weather_view_) weather_view_->draw_fog(assets.renderer, assets.view, weather_, minute_of_day, game_time);
}

}  // namespace sacred
