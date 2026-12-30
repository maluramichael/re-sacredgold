// Wetter: Regeln, Wettereinträge der Sektoren und Darstellung (engine/game/weather.h, engine/scene/weather_view.h,
// #3713).
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/vfs.h"
#include "check.h"
#include "core/file.h"
#include "core/image.h"
#include "flow/script.h"
#include "game/clock.h"
#include "game/session.h"
#include "game/weather.h"
#include "gamedata/sound_pak.h"
#include "gfx/soft_renderer.h"
#include "scene/lighting.h"
#include "scene/weather_view.h"
#include "scene/world_scene.h"
#include "world/sectors.h"
#include "world/world.h"

using namespace sacred;
using sacred::test::check;

namespace {

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

WeatherEntry entry(int type, uint32_t off, uint32_t on, int lowest, int highest) {
    WeatherEntry e;
    e.type = uint16_t(type);
    e.off_min = e.off_max = off;
    e.on_min = e.on_max = on;
    e.lowest = uint8_t(lowest);
    e.highest = uint8_t(highest);
    return e;
}

void advance(game::Weather& w, int seconds) {
    for (int i = 0; i < seconds; ++i) w.update(1.0);
}

double mean_brightness(const Image& img) {
    double n = 0;
    for (uint32_t p : img.pixels) n += (p >> 16 & 255) + (p >> 8 & 255) + (p & 255);
    return n / (3.0 * double(img.pixels.size()));
}

size_t lit(const Image& img, int threshold) {
    size_t n = 0;
    for (uint32_t p : img.pixels) n += ((p >> 16 & 255) > uint32_t(threshold)) ? 1 : 0;
    return n;
}

}  // namespace

SACRED_TEST(game_weather_wind) {
    const game::Wind midnight = game::wind_at(0), six = game::wind_at(360), noon = game::wind_at(720);
    check(std::fabs(midnight.k - 1.2) < 1e-9 && std::fabs(midnight.cos_theta - 1.0) < 1e-9 && midnight.sin_theta == 0.0,
          "Wind um Mitternacht (1,2, 0) wie 0x41A4F0");
    check(std::fabs(noon.k - 0.2) < 0.002 && noon.cos_theta < -0.999 && noon.x() < -0.19 && noon.x() > -0.21,
          "Wind mittags (-0,2, 0)");
    check(std::fabs(six.k - 0.7) < 0.002 && std::fabs(six.cos_theta) < 0.01 && six.sin_theta > 0.99,
          "Wind um 6:00 (0, 0,7)");
    check(game::wind_at(-5).k == midnight.k && game::wind_at(5000).k == game::wind_at(1439).k, "Minute geklemmt");
}

SACRED_TEST(game_weather_script) {
    // Die Befehle weather und fx des Testskripts (tools/try.txt benutzt sie).
    const std::vector<flow::ScriptStep> steps =
        flow::parse_script("weather rain 80; +10:weather none; fx 4 FF0000; fx 2");
    check(steps.size() == 4 && steps[0].kind == flow::ScriptStep::Kind::Weather && steps[0].text == "rain" &&
              steps[0].v[0] == 80 && steps[1].text == "none" && steps[1].v[0] == 60,
          "weather ART [N]: Stärke 80, sonst 60");
    check(steps[2].kind == flow::ScriptStep::Kind::Effect && steps[2].v[0] == 4 && steps[2].v[1] == double(0xFF0000) &&
              steps[3].v[0] == 2 && steps[3].v[1] == double(0xFF2020),
          "fx V [RRGGBB]: Farbe in hex, sonst rot");
    bool refused = false;
    try {
        flow::parse_script("weather hail");
    } catch (const std::runtime_error&) {
        refused = true;
    }
    check(refused, "weather hail: unbekannte Art wird abgelehnt");
}

SACRED_TEST(game_weather_rules) {
    using game::Weather;
    using game::WeatherKind;
    // Regen: 480 s aus, 480 s an, Stärke 40: ein Zeitgeber je Art, Anlauf mit dem ersten Sektor.
    Weather w;
    w.enter_sector(1, {entry(0, 480, 480, 40, 40)}, false);
    advance(w, 480);
    check(w.drops() == 0 && !w.on(WeatherKind::Rain), "Regen beginnt erst nach der Zeit aus");
    advance(w, 2);
    check(w.on(WeatherKind::Rain) && w.wanted_drops() == 1200, "Regen an, Stärke 40 gibt 1.200 Tropfen (30 je Stärke)");
    advance(w, 10);
    check(w.drops() >= 330 && w.drops() <= 390,
          fmt("Stufen: um die 3 je Sekunde zu 10 Tropfen (%d nach 10 s)", w.drops()));
    advance(w, 40);
    check(w.drops() == 1200 && std::fabs(w.rain_volume() - 0.4f) < 1e-6f, "voller Regen, Ton bei Tropfen / 3.000");
    // Ein anderer Sektor lässt das Wetter ausblenden (Ereignis 1), die Zeitgeber bleiben.
    w.enter_sector(2, {}, false);
    check(w.wanted_drops() == 0 && w.drops() > 0, "Sektorwechsel: Wunschwert 0, die Tropfen blenden aus");
    advance(w, 45);
    check(w.drops() == 0, "nach 40 s keine Tropfen mehr");
    // Zurück in den Regensektor: der Zeitgeber läuft weiter (an, bis 961 s), es regnet erst nach seinem nächsten Ablauf
    // wieder, und der schaltet erst aus und nach 480 s wieder an.
    w.enter_sector(1, {entry(0, 480, 480, 40, 40)}, false);
    advance(w, 1);
    check(w.on(WeatherKind::Rain) && w.wanted_drops() == 0, "Zeitgeber geteilt: der Regen bleibt aus, bis er abläuft");
    advance(w, 390);
    check(!w.on(WeatherKind::Rain) && w.wanted_drops() == 0, "er läuft ab und schaltet aus");
    advance(w, 480);
    check(w.on(WeatherKind::Rain) && w.wanted_drops() == 1200, "480 s später wieder an");

    // Nebel Alpha 2 je Stärke, Stufe 1 je Schritt; Schnee 30 Flocken je Stärke, höchstens 3.000, endet nach der Zeit
    // an.
    Weather f;
    f.enter_sector(5, {entry(1, 10, 100, 30, 30), entry(2, 20, 200, 100, 100)}, false);
    advance(f, 12);
    check(f.on(WeatherKind::Fog) && f.wanted_fog_alpha() == 60 && !f.on(WeatherKind::Snow), "Nebel Alpha 60");
    advance(f, 20);
    check(f.fog_alpha() == 60 && f.on(WeatherKind::Snow) && f.wanted_flakes() == 3000, "Nebel voll, Schnee 3.000");
    advance(f, 60);
    check(f.flakes() == 3000, "Schnee voll");
    advance(f, 135);
    check(!f.on(WeatherKind::Snow) && f.wanted_flakes() == 0, "der Schnee endet nach der Zeit an (eigener Schalter)");

    // Festes Wetter: Sektorwechsel und Zeitgeber ändern nichts, bis es freigegeben wird.
    Weather g;
    g.force(WeatherKind::Rain, 50);
    advance(g, 60);
    check(g.drops() == 1500, "Regen 50 fest: 1.500 Tropfen");
    g.enter_sector(9, {}, false);
    advance(g, 5);
    check(g.drops() == 1500 && g.forced(), "fester Regen hält über den Sektorwechsel");
    g.force_none();
    advance(g, 60);
    check(g.drops() == 0 && g.fog_alpha() == 0 && g.flakes() == 0, "kein Wetter");
    g.enter_sector(1, {entry(0, 1, 1, 40, 40)}, false);
    advance(g, 10);
    check(g.drops() == 0, "und die Sektoren schalten nichts an");
    g.release();
    g.enter_sector(2, {entry(0, 1, 100, 40, 40)}, false);
    advance(g, 5);
    check(g.drops() > 0, "freigegeben wieder nach den Sektoren");
    // Verlies.
    g.enter_sector(3, {}, true);
    check(g.dungeon(), "Verlies gemerkt");

    // Zeiten: kürzeste + (längste - kürzeste) / b mit b 1 bis 255, nie unendlich.
    Weather h;
    WeatherEntry spread = entry(0, 480, 480, 20, 40);
    spread.off_max = 600;
    h.enter_sector(1, {spread}, false);
    h.update(0.5);
    check(h.timer_at(WeatherKind::Rain) >= 480.5 && h.timer_at(WeatherKind::Rain) <= 600.5,
          fmt("Zeit aus zwischen kürzester und längster (%.1f)", h.timer_at(WeatherKind::Rain)));
}

SACRED_TEST_DATA(game_weather_sectors) {
    const std::string world = path_join(game_dir, "World");
    SectorArchive sectors(path_join(world, "sectors.keyx"), path_join(world, "sectors.wldx"));
    uint32_t by_type[3] = {0, 0, 0};
    uint32_t bad_range = 0, dungeons = 0;
    for (uint32_t i = 0; i < sectors.count(); ++i) {
        const Sector s = sectors.load(sectors.key(i));
        dungeons += s.dungeon ? 1 : 0;
        for (const WeatherEntry& e : s.weather) {
            ++by_type[e.type];
            if (e.lowest > e.highest || e.on_min > e.on_max || e.off_min > e.off_max) ++bad_range;
        }
    }
    check(by_type[0] == 307 && by_type[1] == 1031 && by_type[2] == 46,
          fmt("Wettereinträge: %u Regen, %u Nebel, %u Schnee (307, 1.031, 46 wie die Zählung der Anhänge)", by_type[0],
              by_type[1], by_type[2]));
    check(bad_range == 0 && dungeons > 2000, fmt("Zeiten und Stärken geordnet, %u Verliese", dungeons));
    const auto weather_of = [&](int x, int y) {
        const SectorKey* k = sectors.find(x, y);
        return k ? sectors.load(*k).weather : std::vector<WeatherEntry>();
    };
    const std::vector<WeatherEntry> start = weather_of(50, 39), rain = weather_of(51, 43), snow = weather_of(51, 19);
    check(start.size() == 1 && start[0].type == 1 && start[0].off_min == 480 && start[0].on_max == 600 &&
              start[0].lowest == 20 && start[0].highest == 40,
          "Startsektor 50,39: Nebel, 480 bis 600 s, Stärke 20 bis 40");
    check(rain.size() == 1 && rain[0].type == 0 && snow.size() == 2 && snow[1].type == 2 && snow[1].off_min == 5 &&
              snow[1].on_max == 30 && snow[1].lowest == 15 && snow[1].highest == 25,
          "51,43 Regen; 51,19 Nebel und der eine rasche Schnee (5 bis 15 s, 10 bis 30 s, Stärke 15 bis 25)");

    SoundPak pak(path_join(game_dir, "PAK/sound.pak"));
    check(pak.kind(205) != SoundKind::Empty, "Probe 205 (Regenschleife) in sound.pak");
}

SACRED_TEST_DATA(game_weather_draw) {
    const Vfs vfs(game_dir, "");
    WorldData world(vfs);
    game::SessionConfig cfg;
    game::GameSession s(vfs, cfg);
    s.load_all();
    const int w = 960, h = 540;
    SoftRenderer soft(w, h);
    scene::TexturePages pages(soft, world.textures, 512);
    TextureLookup lookup;
    lookup.add_archive(&world.textures);
    scene::WorldScene ws(soft, world, s.store(), pages, nullptr);
    ws.building_state = [&](uint32_t b) { return s.game().building_state(b); };
    scene::WeatherView view(pages, lookup);
    const char* out = std::getenv("SACRED_TEST_SHOTS");

    const auto frame = [&](game::Weather& weather, int minute, bool light, bool with_world, const char* name,
                           int frames = 1) {
        s.game().place_hero(game::CellPos{3237, 2527, 0});
        game::View v;
        v.width = w;
        v.height = h;
        v.center_on_units(s.game().hero().x, s.game().hero().y);
        Image img;
        ws.pump(v);
        for (int n = 0; n < frames; ++n) {
            pages.begin_frame();
            soft.begin_frame(0xff000000u);
            if (with_world) ws.render(v, 0, {});
            view.draw_precipitation(soft, v, weather, minute, 1.0 / 30.0);
            if (light) scene::draw_world_light(soft, v, s, ws.lights(), minute);
            view.draw_fog(soft, v, weather, minute, 5.0 + n);
            soft.end_frame(&img);
        }
        if (out && name) save_bmp(path_join(out, name), img);
        return img;
    };

    game::Weather none;
    game::Weather rain;
    rain.force(game::WeatherKind::Rain, 60);
    advance(rain, 70);
    game::Weather snow;
    snow.force(game::WeatherKind::Snow, 60);
    advance(snow, 70);
    game::Weather fog;
    fog.force(game::WeatherKind::Fog, 60);
    advance(fog, 70);

    // Auf Schwarz zählen die Pixel, die das Wetter selbst setzt.
    const Image clear = frame(none, 12 * 60, false, false, nullptr);
    check(lit(clear, 0) == 0 && view.last_drops() == 0 && view.last_flakes() == 0,
          "ohne Wetter bleibt das Bild schwarz");
    const Image drops = frame(rain, 12 * 60, false, false, "wetter-regen-schwarz.bmp");
    check(view.last_drops() == 1800 && lit(drops, 60) > 800 && lit(drops, 60) < 20000,
          fmt("Regen 60: %d Tropfen, %zu helle Pixel", view.last_drops(), lit(drops, 60)));
    const Image flakes = frame(snow, 12 * 60, false, false, "wetter-schnee-schwarz.bmp");
    check(view.last_flakes() == 1800 && lit(flakes, 40) > 1500,
          fmt("Schnee 60: %d Flocken, %zu helle Pixel", view.last_flakes(), lit(flakes, 40)));
    const Image mist = frame(fog, 12 * 60, false, false, "wetter-nebel-schwarz.bmp");
    check(mean_brightness(mist) > 15 && mean_brightness(mist) < 200,
          fmt("Nebel hellt auf (%.0f)", mean_brightness(mist)));
    const Image mist_night = frame(fog, 23 * 60, false, false, nullptr);
    check(mean_brightness(mist_night) < mean_brightness(mist) * 0.7,
          fmt("der Nebel folgt der Uhr: nachts dunkler (%.1f gegen %.1f)", mean_brightness(mist_night),
              mean_brightness(mist)));

    // Neigung der Tropfen folgt dem Wind der Uhrzeit: mittags links, um Mitternacht (1,2) deutlich schräger rechts.
    const auto lean = [&](int minute) {
        const Image img = frame(rain, minute, false, false, nullptr);
        // Gewichtete Korrelation: heller Pixel (x, y) mit hellem (x + 1, y - 1) minus (x - 1, y - 1).
        double right = 0, left = 0;
        for (int y = 1; y < h; ++y)
            for (int x = 1; x < w - 1; ++x) {
                const uint32_t p = img.pixels[size_t(y) * size_t(w) + size_t(x)] >> 16 & 255;
                if (p < 120) continue;
                right += img.pixels[size_t(y - 1) * size_t(w) + size_t(x + 1)] >> 16 & 255;
                left += img.pixels[size_t(y - 1) * size_t(w) + size_t(x - 1)] >> 16 & 255;
            }
        return right - left;
    };
    const double noon_lean = lean(12 * 60), midnight_lean = lean(0);
    check(noon_lean < midnight_lean,
          fmt("Tropfen neigen sich mit der Uhrzeit (Mittag %.0f, Mitternacht %.0f)", noon_lean, midnight_lean));

    // Flocken fallen.
    const std::vector<scene::Flake> before = view.flakes();
    frame(snow, 12 * 60, false, false, nullptr, 30);
    size_t lower = 0;
    for (size_t i = 0; i < before.size(); ++i) lower += view.flakes()[i].y > before[i].y ? 1 : 0;
    check(lower > before.size() * 8 / 10, fmt("Flocken fallen (%zu von %zu tiefer)", lower, before.size()));

    // Im Verlies wird nichts gezeichnet, der Ton des Regens läuft weiter.
    game::Weather cave = rain;
    cave.enter_sector(7, {}, true);
    const Image dark = frame(cave, 12 * 60, false, false, nullptr);
    check(lit(dark, 0) == 0 && cave.rain_volume() > 0.5f, "im Verlies nichts gezeichnet, Tropfen zählen für den Ton");

    // Bilder mit der Welt: Regen mittags, Regen mit Nachtlicht, Nebel, Schnee.
    const Image base = frame(none, 12 * 60, false, true, "wetter-welt-klar.bmp");
    const Image wet = frame(rain, 12 * 60, false, true, "wetter-welt-regen.bmp");
    check(mean_brightness(wet) > mean_brightness(base), "Regen über der Welt: heller");
    const Image night_dry = frame(none, 23 * 60 + 30, true, true, "wetter-welt-nacht.bmp");
    const Image night_wet = frame(rain, 23 * 60 + 30, true, true, "wetter-welt-nacht-regen.bmp");
    const Image haze = frame(fog, 12 * 60, true, true, "wetter-welt-nebel.bmp");
    const Image white = frame(snow, 12 * 60, true, true, "wetter-welt-schnee.bmp");
    check(mean_brightness(night_wet) > mean_brightness(night_dry) && mean_brightness(night_wet) < mean_brightness(wet),
          "Regen nachts dunkler als mittags (das Licht liegt darüber)");
    check(mean_brightness(haze) > mean_brightness(base) && mean_brightness(white) > mean_brightness(base),
          "Nebel und Schnee über der Welt");
}
