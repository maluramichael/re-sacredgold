// Eine Zeitquelle, eine Stelle für Sprünge (re-playbook HANDBUCH.md Abschnitt 28, Karte 3475): der Ablauf
// (flow::SessionFlow), die Bildzeit (flow::frame_dt) und der Ton (flow::Soundtrack) wie in app/game_shell.cpp, ohne
// Gerät (Spieldaten braucht nur der letzte Fall, die Sektormusik). Das Ton-Doppel läuft nach seiner eigenen Uhr wie die
// Tonkarte und meldet, was an welcher Stelle steht. Fünf Pflichtfälle: Ton und Bild an derselben Stelle nach dem
// Überspringen, nach dem Laden, nach einem Szenenwechsel, bei 50 und 60 Hz und im Zeitraffer.
#include <cmath>
#include <map>
#include <string>

#include "assets/vfs.h"
#include "check.h"
#include "core/log.h"
#include "flow/area_music.h"
#include "flow/flow.h"
#include "flow/soundtrack.h"
#include "game/combat.h"
#include "gamedata/music_table.h"
#include "gamedata/sound_profile_pick.h"
#include "world/sectors.h"

using namespace sacred;
using sacred::test::check;

namespace {

class FakeSound final : public flow::SoundOutput {
public:
    struct Voice {
        std::string what;
        double at = 0;  // Stelle in Sekunden
        float volume = 0;
    };
    std::map<SoundHandle, Voice> voices;

    SoundHandle music(const std::string& track, float volume, bool) override { return add(track, volume); }
    SoundHandle sound(uint32_t id, float volume, float) override { return add("#" + std::to_string(id), volume); }
    void stop(SoundHandle h) override { voices.erase(h); }
    void set_volume(SoundHandle h, float volume) override {
        if (voices.count(h)) voices[h].volume = volume;
    }
    bool playing(SoundHandle h) override { return voices.count(h) != 0; }

    void run(double seconds) {
        for (auto& v : voices) v.second.at += seconds;
    }
    // Was gerade klingt, in der Reihenfolge des Starts.
    std::string heard() const {
        std::string s;
        for (const auto& v : voices) s += (s.empty() ? "" : " ") + v.second.what;
        return s;
    }
    double position(const std::string& what) const {
        for (const auto& v : voices)
            if (v.second.what == what) return v.second.at;
        return -1;
    }
    double volume(const std::string& what) const {
        for (const auto& v : voices)
            if (v.second.what == what) return v.second.volume;
        return -1;
    }

private:
    SoundHandle add(const std::string& what, float volume) {
        voices[++next_] = Voice{what, 0, volume};
        return next_;
    }
    SoundHandle next_ = 0;
};

game::MusicRequest track(const char* name, bool jingle = false) {
    game::MusicRequest m;
    m.name = name;
    m.jingle = jingle;
    return m;
}

// Der Sektor des Helden, wie ihn die Hauptschleife meldet: Musik und Natur.
SectorKey place(int x, uint32_t music, uint8_t nature) {
    SectorKey k;
    k.x = x;
    k.music = music;
    k.nature = nature;
    return k;
}
const SectorKey kChapel = place(1, 6560, 0x40);   // Startsektor 50,39: MUSIC_WOOD01 auf Wald
const SectorKey kVillage = place(2, 6550, 0x40);  // MUSIC_VILLAGE01, ebenfalls Wald
const SectorKey kDesert = place(3, 6510, 0x10);   // MUSIC_DESERT01 auf Sand
const SectorKey kSilent = place(4, 0, 0x40);      // Sektor ohne Musik

// Die Sitzung ohne Fenster: Aufträge ausführen wie handle_requests, Bilder laufen lassen wie die Hauptschleife.
struct Stage {
    flow::SessionFlow flow;
    FakeSound out;
    flow::Soundtrack sound;
    SectorKey at = kChapel;
    double now = 0;
    double scene = 0;  // Spielzeit seit dem Betreten der Szene
    flow::MusicScene world;

    Stage() { sound.set_output(&out); }
    void jumps() {
        for (const flow::FlowRequest& r : flow.take_requests()) {
            sound.follow(r);
            if (r.kind == flow::FlowRequest::Kind::EnterGame) scene = 0;
        }
    }
    void run(double seconds, double hz = 60) {
        for (long i = 0, n = std::lround(seconds * hz); i < n; ++i) {
            const double next = now + 1.0 / hz;
            const double dt = flow::frame_dt(next, now, false);
            now = next;
            if (flow.game_running()) {
                scene += dt;
                sound.update(dt, &at, world);
            }
            out.run(1.0 / hz);
        }
    }
    // Hauptmenü mit Menümusik und Stimme der Heldenwahl, dann "Spiel starten".
    void start_from_menu() {
        flow.start(false);
        sound.play_music("MENU_ADDON");
        sound.sound(100, 0.8f);
        flow.start_game(game::HeroChoice());
        jumps();
    }
    // Neues Spiel ohne Film bis in die Welt.
    void into_game() {
        start_from_menu();
        flow.loading_done({}, false);
        jumps();
    }
};

bool close_to(double a, double b, double tolerance = 1e-6) {
    return std::fabs(a - b) <= tolerance;
}

}  // namespace

SACRED_TEST(timeline_sound_levels) {
    Stage s;
    s.sound.set_levels({0.8f, 0});
    s.sound.sound(7, 0.8f);
    check(s.out.volume("#7") == 0, "effects at zero silence new samples");
    s.sound.play_music("MENU_ADDON");
    s.sound.voice(8, 0.6f);
    const SoundHandle rain = s.sound.loop_sound(0, 205, 0.8f);
    check(close_to(s.out.volume("#8"), 0.3) && s.out.volume("#205") == 0, "voice independent of effects");
    s.sound.set_levels({0.6f, 0.25f, 0});
    check(close_to(s.out.volume("#7"), 0.2) && s.out.volume("#8") == 0 && close_to(s.out.volume("#205"), 0.2),
          "active samples follow their own slider");
    check(s.sound.loop_sound(rain, 205, 0.4f) == rain && close_to(s.out.volume("#205"), 0.1),
          "loop changes keep the effects gain");
    game::MusicRequest jingle = track("MeetValor");
    jingle.jingle = true;
    s.sound.request(jingle);
    s.sound.set_levels({0.4f, 0.5f, 1});
    check(close_to(s.out.volume("#205"), 0.2) && close_to(s.out.volume("#8"), 0.6) &&
              close_to(s.out.volume("MeetValor"), 0.4) && close_to(s.out.volume("MENU_ADDON"), 0.4),
          "restore the latest loop level, speech, jingle and music");
    s.sound.set_levels({0.4f, 0.5f, 1, false});
    check(!s.sound.playing(rain) && !s.sound.voice(9, 1) && !s.sound.sound(10, 1) && s.out.volume("MeetValor") == 0 &&
              s.out.volume("MENU_ADDON") == 0,
          "sound off silences all channels");
    s.sound.set_levels({0.4f, 0.5f, 1});
    check(close_to(s.out.volume("MENU_ADDON"), 0.4), "sound on restores music");
}

SACRED_TEST(timeline_music_off_keeps_ambience) {
    Stage s;
    s.sound.set_levels({0});
    s.into_game();
    s.run(188);
    check(!s.sound.ambient_phase() && s.out.heard() == "ATMO_WOOD" && close_to(s.out.volume("ATMO_WOOD"), 0.5),
          "the music turn keeps the forest audible");
    s.run(180);
    check(s.sound.ambient_phase() && s.out.position("ATMO_WOOD") > 367, "the timer advances without a restart");
}

SACRED_TEST(timeline_fade_out_with_slider_zero) {
    Stage s;
    s.into_game();
    s.run(182);
    s.sound.set_levels({0.8f, 0});
    s.run(8);
    check(s.out.heard() == "MUSIC_WOOD01", "the outgoing forest closes even at zero gain");
    s.sound.set_levels({0, 0});
    s.run(180);
    check(s.out.heard() == "ATMO_WOOD", "two silent tracks do not stall the fade");
}

// Neues Spiel in der Kapelle: Atmosphäre, nach 180 s Gebietsmusik, nach weiteren 180 s wieder Atmosphäre.
SACRED_TEST(timeline_area_music) {
    Stage s;
    s.into_game();
    check(s.out.heard().empty(), "ins Spiel: die Menümusik verstummt");
    s.run(0.05);
    check(s.out.heard() == "ATMO_WOOD" && s.sound.ambient_phase(), "zuerst die Atmosphäre (" + s.out.heard() + ")");
    s.run(3.45);
    check(close_to(s.out.volume("ATMO_WOOD"), 0.25, 0.005), "nach 3,5 s halb eingeblendet");
    s.run(3.6);
    check(close_to(s.out.volume("ATMO_WOOD"), 0.5), "nach 7 s am Regler der Geräusche");
    s.run(172.8);  // 179,9 s
    check(s.out.heard() == "ATMO_WOOD", "vor 180 s kein Wechsel");
    s.run(0.2);
    check(s.out.heard() == "ATMO_WOOD MUSIC_WOOD01" && !s.sound.ambient_phase(), "nach 180 s Blende auf die Musik");
    s.run(3.4);                     // 3,5 s nach dem Wechsel
    const double top = 0.8 * 0.85;  // Regler der Musik mal Faktor von MUSIC_WOOD01
    check(close_to(s.out.volume("ATMO_WOOD"), 0.25, 0.005) && close_to(s.out.volume("MUSIC_WOOD01"), top / 2, 0.005),
          "Blende linear, beide halb");
    s.run(3.6);
    check(s.out.heard() == "MUSIC_WOOD01" && close_to(s.out.volume("MUSIC_WOOD01"), top), "nach 7 s nur die Musik");
    s.run(173.1);
    check(s.out.heard() == "MUSIC_WOOD01 ATMO_WOOD" && s.sound.ambient_phase(), "nach weiteren 180 s zurück");
}

SACRED_TEST(timeline_sector_change) {
    Stage s;
    s.into_game();
    s.run(8);
    s.at = kDesert;
    s.run(0.05);
    check(s.sound.music() == "ATMO_DESERT", "in der Atmosphäre wechselt mit dem Sektor die Schleife");
    s.at = kChapel;
    s.run(0.05);
    check(s.out.heard() == "ATMO_WOOD ATMO_DESERT" && s.out.position("ATMO_WOOD") > 8,
          "zurück in der Blende: das alte Stück kommt wieder, ohne neu zu beginnen");
    s.at = kDesert;
    s.run(0.05);
    s.at = kSilent;
    s.run(8);
    check(s.out.heard() == "ATMO_DESERT", "ein Sektor ohne Musik lässt den letzten Stand (" + s.out.heard() + ")");
    s.at = kChapel;
    s.run(0.05);
    s.run(180);
    check(s.sound.music() == "MUSIC_WOOD01", "Musikphase");
    s.at = kVillage;
    s.run(0.05);
    check(s.out.heard() == "MUSIC_WOOD01 MUSIC_VILLAGE01", "in der Musikphase Blende auf die Musik des neuen Sektors");
    s.at = kChapel;
    s.run(8);
    check(s.sound.music() == "MUSIC_VILLAGE01", "ein Sektorwechsel in der Blende verfällt in der Musikphase");
    s.at = kSilent;
    s.run(0.05);
    s.at = kChapel;
    s.run(0.05);
    check(s.sound.music() == "MUSIC_WOOD01", "beim nächsten Wechsel nach der Blende gilt wieder der Sektor");
}

SACRED_TEST(timeline_script_music) {
    Stage s;
    s.into_game();
    s.run(8);
    game::MusicRequest hold, release;
    hold.control = 1;
    release.control = 0;
    s.sound.request(hold);
    s.sound.request(track("MUSIC_FIGHT01"));
    s.run(8);
    s.at = kDesert;
    s.run(0.05);
    check(s.out.heard() == "MUSIC_FIGHT01",
          "unter Skriptsteuerung bleibt das Stück des Skripts, auch beim Sektorwechsel");
    s.at = kChapel;
    s.run(0.05);
    s.sound.request(release);
    check(s.sound.music() == "ATMO_WOOD", "zurückgegeben: die Atmosphäre des Orts");
    s.sound.request(hold);
    s.sound.request(track("MUSIC_FIGHT01"));
    s.run(299);
    check(s.sound.music() == "MUSIC_FIGHT01", "die Steuerung hält 300 s");
    s.run(1.1);
    check(s.sound.music() != "MUSIC_FIGHT01", "dann verfällt sie");
    // Ein Jingle in der Musikphase schickt die Musik sofort in die Atmosphäre.
    Stage j;
    j.into_game();
    j.run(188);
    j.sound.request(track("JINGLE_DANGER01", true));
    j.run(0.05);
    check(j.sound.ambient_phase() && j.out.heard().find("JINGLE_DANGER01") != std::string::npos,
          "Jingle: einmal, die Musik weicht der Atmosphäre");
}

SACRED_TEST(timeline_skip) {
    Stage s;
    s.start_from_menu();
    check(s.out.heard() == "MENU_ADDON", "Ladebildschirm: Menümusik klingt weiter, Stimme der Heldenwahl verstummt");
    s.flow.loading_done({}, true);
    s.jumps();
    check(s.flow.state() == flow::State::Movie && s.out.heard().empty(), "Intro: nichts klingt neben dem Film");
    s.run(1.5);
    s.flow.movies_finished();  // übersprungen
    s.jumps();
    check(s.out.heard().empty(), "nach dem Überspringen: keine Menümusik im Spiel (" + s.out.heard() + ")");
    s.run(2);
    check(s.out.heard() == "ATMO_WOOD" && close_to(s.out.position("ATMO_WOOD"), s.scene),
          "danach stehen Ton und Bild an derselben Stelle");
}

// Der Film beim Betreten der Kapelle kommt nach dem ersten Spielbild: danach blendet das Stück weiter ein.
SACRED_TEST(timeline_movie_in_fade) {
    Stage s;
    s.into_game();
    s.run(0.05);
    s.flow.game_movies({3});
    s.jumps();
    s.flow.movies_finished();
    s.jumps();
    check(s.out.heard() == "ATMO_WOOD" && s.out.volume("ATMO_WOOD") < 0.02, "die angefangene Blende geht weiter");
    s.run(8);
    check(close_to(s.out.volume("ATMO_WOOD"), 0.5), "bis zum Regler");
}

SACRED_TEST(timeline_load) {
    Stage s;
    s.into_game();
    s.run(188);  // Musikphase
    s.sound.request(track("JINGLE_DANGER01", true));
    s.sound.sound(7, 0.5f);
    check(s.out.heard() == "MUSIC_WOOD01 JINGLE_DANGER01 #7", "vor dem Laden: Musik, Jingle, Geräusch");
    // F8 im Spiel: der Ablauf verlässt das Spiel und lädt.
    s.flow.main_menu();
    s.flow.start_game(game::HeroChoice());
    s.jumps();
    check(s.out.heard().empty(), "beim Laden klingt nichts aus dem alten Spiel (" + s.out.heard() + ")");
    s.at = kDesert;  // der geladene Stand steht anderswo
    s.flow.loading_done({}, false);
    s.jumps();
    s.run(3);
    check(s.out.heard() == "ATMO_DESERT" && s.sound.ambient_phase(),
          "nach dem Laden wieder die Atmosphäre des Orts (" + s.out.heard() + ")");
    check(close_to(s.out.position("ATMO_DESERT"), s.scene), "Ton und Bild an derselben Stelle");
    s.run(176);
    check(s.sound.ambient_phase(), "die Uhr beginnt mit dem Laden neu");
}

SACRED_TEST(timeline_scene_change) {
    Stage s;
    s.into_game();
    s.run(8);
    s.flow.escape();
    s.jumps();
    check(s.out.heard() == "ATMO_WOOD", "Esc-Menü ist kein Sprung: der Ton läuft weiter");
    s.flow.resume();
    s.sound.sound(7, 0.5f);
    s.flow.game_movies({3});  // Kapitelfilm aus einem Skript
    s.jumps();
    check(s.out.heard().empty(), "Kapitelfilm: Musik und Geräusche verstummen");
    s.flow.movies_finished();
    s.jumps();
    check(s.out.heard() == "ATMO_WOOD" && close_to(s.out.volume("ATMO_WOOD"), 0.5),
          "nach dem Kapitelfilm spielt dasselbe Stück wieder (" + s.out.heard() + ")");
    s.sound.sound(8, 0.5f);
    s.flow.main_menu();
    s.jumps();
    check(s.out.heard().empty(), "Hauptmenü: nichts aus dem Spiel klingt nach");
    s.sound.play_music("MENU_ADDON");  // das Menü fordert seine Musik an
    check(s.out.heard() == "MENU_ADDON", "Menümusik");
}

SACRED_TEST(timeline_50_and_60_hz) {
    check(close_to(flow::frame_dt(10.0, 9.0, false), 0.1), "ein Hänger wird nicht nachgeholt (höchstens 0,1 s)");
    check(close_to(flow::frame_dt(10.0, 9.0, true), 1.0 / 60.0), "Testskript und Zeitraffer: feste Schritte");
    check(flow::load_another_step(5, 0.011, flow::LoadPace::ByClock) &&
              !flow::load_another_step(1, 0.012, flow::LoadPace::ByClock),
          "loading screen: as many steps as fit into 12 ms");
    check(flow::load_another_step(0, 9.0, flow::LoadPace::StepPerFrame) &&
              !flow::load_another_step(1, 0.0, flow::LoadPace::StepPerFrame),
          "loading screen of the autopilot: one step a frame, however busy the machine is");
    for (const double hz : {50.0, 60.0}) {
        Stage s;
        s.into_game();
        s.run(3, hz);
        s.sound.request(track("MUSIC_FIGHT01"));  // Skript nach 3 s Spielzeit, ohne Steuerung
        s.sound.request(track("JINGLE_DANGER01", true));
        s.run(2, hz);
        const std::string at = " bei " + std::to_string(int(hz)) + " Hz";
        check(close_to(s.scene, 5.0, 1e-6), "5 s Spielzeit" + at);
        check(close_to(s.out.position("JINGLE_DANGER01"), s.scene - 3.0), "Ton und Bild an derselben Stelle" + at);
        check(s.sound.music() == "MUSIC_FIGHT01", "ohne Steuerung bleibt das Stück bis zum Sektorwechsel" + at);
        s.at = kDesert;
        s.run(0.05, hz);
        check(s.sound.music() == "ATMO_DESERT", "dann gilt wieder der Ort" + at);
    }
}

SACRED_TEST(timeline_fast_forward) {
    Stage s;
    s.into_game();
    s.run(1);
    s.sound.sound(7, 0.5f);
    s.sound.set_fast(true);
    check(s.out.heard().empty(), "Zeitraffer: stumm");
    // 11.000 feste Schritte in 11 s Wanduhr: die Spielzeit rennt der Tonkarte davon.
    for (int i = 0; i < 11000; ++i) {
        const double dt = flow::frame_dt(0, 0, true);
        s.scene += dt;
        s.sound.update(dt, &s.at);
        s.out.run(0.001);
    }
    s.sound.request(track("JINGLE_DANGER01", true));
    check(s.sound.sound(9, 0.5f) == 0 && s.out.heard().empty(), "auch neue Wünsche bleiben stumm");
    s.sound.set_fast(false);
    check(s.out.heard() == "ATMO_WOOD" || s.out.heard() == "MUSIC_WOOD01",
          "danach spielt das Stück der Szene, sonst nichts (" + s.out.heard() + ")");
    check(s.sound.ambient_phase() == (s.out.heard() == "ATMO_WOOD"), "und zwar das der Phase, die inzwischen gilt");
}

namespace {

// Kampflage um die Heldin, wie flow::survey_foes sie meldet.
flow::FoeSurvey foes(int engaged, double lead = 0, int difficulty = 0) {
    flow::FoeSurvey f;
    f.engaged = engaged;
    f.threat = engaged > 0;
    f.hero_level = 10;
    f.highest = 10 + int(lead);
    f.lead = lead;
    f.difficulty = difficulty;
    return f;
}

bool has(const FakeSound& out, const std::string& part) {
    return out.heard().find(part) != std::string::npos;
}

}  // namespace

// Tageszeit: nachts die Nachtschleife und keine Gebietsmusik, der Abend holt die Atmosphäre sofort, ab dem Morgen läuft
// die Uhr wieder.
SACRED_TEST(timeline_night) {
    check(game::day_phase(320) == game::DayPhase::Dawn && game::day_phase(321) == game::DayPhase::Day &&
              game::day_phase(1220) == game::DayPhase::Dusk && game::day_phase(1341) == game::DayPhase::Night &&
              game::day_phase(199) == game::DayPhase::Night,
          "Grenzen der Tageszeiten");
    Stage n;
    n.world.day_minute = 23 * 60 + 30;
    n.into_game();
    n.run(8);
    check(n.out.heard() == "ATMO_WOOD_NIGHT", "neues Spiel in der Nacht (" + n.out.heard() + ")");
    n.run(400);
    check(n.sound.ambient_phase() && n.out.heard() == "ATMO_WOOD_NIGHT", "die Uhr steht, keine Gebietsmusik");
    Stage s;
    s.into_game();
    s.run(188);
    check(s.sound.music() == "MUSIC_WOOD01", "Musikphase am Tag");
    s.world.day_minute = 1220;
    s.run(0.05);
    check(s.sound.ambient_phase() && s.out.heard() == "MUSIC_WOOD01 ATMO_WOOD_NIGHT", "Abend: Blende in die Nacht");
    s.run(400);
    check(s.sound.ambient_phase(), "am Abend kein Wechsel zurück");
    s.world.day_minute = 250;
    s.run(181);
    check(s.sound.music() == "MUSIC_WOOD01", "ab dem Morgen nach 180 s wieder Musik");
}

// Friedhof: seine Schleife auf eigenem Strom über der Atmosphäre, ein- und ausgeblendet, kein Wechsel.
SACRED_TEST(timeline_cemetery) {
    Stage s;
    s.at = place(5, 6504, 0x40);
    s.into_game();
    s.run(3.5);
    check(s.out.heard() == "ATMOSPOT_CEMETERY ATMO_WOOD", "Atmosphäre und Friedhof (" + s.out.heard() + ")");
    check(close_to(s.out.volume("ATMOSPOT_CEMETERY"), 0.15, 0.005), "halb eingeblendet");
    s.run(400);
    check(s.sound.ambient_phase() && close_to(s.out.volume("ATMOSPOT_CEMETERY"), 0.5 * 0.6),
          "bleibt, am Regler der Geräusche mal 0,6");
    s.at = kDesert;
    s.run(3.5);
    check(close_to(s.out.volume("ATMOSPOT_CEMETERY"), 0.15, 0.005) && s.sound.music() == "ATMO_DESERT",
          "beim Verlassen ausgeblendet");
    s.run(4);
    check(!has(s.out, "CEMETERY"), "und dann fort");
}

SACRED_TEST(timeline_hero_death) {
    Stage s;
    s.into_game();
    s.run(188);
    game::CombatEvent death;
    death.kind = game::CombatEvent::Kind::HeroDeath;
    s.sound.combat({death});
    s.run(0.05);
    check(s.out.heard() == "MUSIC_WOOD01 MUSIC_DEATH ATMO_WOOD" && s.sound.ambient_phase(),
          "Tod: MUSIC_DEATH, die Gebietsmusik weicht (" + s.out.heard() + ")");
    check(close_to(s.out.volume("MUSIC_DEATH"), 0.8), "am Regler der Musik");
}

// -showcase-nomusic: menu, area, script and death music are silent, the atmosphere keeps the effects slider.
SACRED_TEST(timeline_music_muted) {
    Stage s;
    s.sound.mute_music();
    s.sound.play_music("MENU_ADDON");
    check(close_to(s.out.volume("MENU_ADDON"), 0.0), "menu music silent");
    s.into_game();
    s.run(188);
    check(close_to(s.out.volume("MUSIC_WOOD01"), 0.0), "area music silent (" + s.out.heard() + ")");
    game::MusicRequest jingle = track("MeetValor");
    jingle.jingle = true;
    s.sound.request(jingle);
    check(close_to(s.out.volume("MeetValor"), 0.0), "script jingle silent");
    game::CombatEvent death;
    death.kind = game::CombatEvent::Kind::HeroDeath;
    s.sound.combat({death});
    s.run(8);
    check(close_to(s.out.volume("MUSIC_DEATH"), 0.0), "death music silent");
    check(close_to(s.out.volume("ATMO_WOOD"), 0.5), "the atmosphere stays (" + s.out.heard() + ")");
}

// Viele Gegner: Kampfmusik setzt hart ein, der Wechsel ruht; ist der Kampf vorbei, blendet die Gebietsmusik zurück.
SACRED_TEST(timeline_fight_music) {
    Stage s;
    s.into_game();
    s.run(188);
    s.world.foes = foes(8);
    s.run(1.2);
    const std::string track = s.sound.music();
    check(s.sound.fighting() && (track == "MUSIC_FIGHT02" || track == "MUSIC_FIGHT03"), "Kampfmusik (" + track + ")");
    check(s.out.heard() == track && s.out.volume(track) > 0.5, "hart eingesetzt, volle Lautstärke");
    s.at = kDesert;
    s.run(200);
    check(s.sound.music() == track, "weder Sektor noch Uhr wechseln im Kampf");
    s.world.foes = foes(0);
    s.run(0.05);
    check(!s.sound.fighting() && s.out.heard() == track + " MUSIC_DESERT01",
          "Kampfende: Blende zur Gebietsmusik (" + s.out.heard() + ")");
    s.world.foes = foes(8);
    s.run(9);
    check(!s.sound.fighting(), "10 s nach dem Kampf keine neue Kampfmusik");
    s.run(3);
    check(s.sound.fighting(), "danach wieder");
    // Nach langem Kampf wechselt die Musik schon 60 s nach seinem Ende.
    s.run(200);
    s.world.foes = foes(0);
    s.run(59);
    check(!s.sound.ambient_phase(), "nach langem Kampf noch Musik");
    s.run(2);
    check(s.sound.ambient_phase(), "nach 60 s statt 180 s weicht sie");
    // Nachts endet der Kampf in der Atmosphäre.
    Stage n;
    n.world.day_minute = 0;
    n.into_game();
    n.run(8);
    n.world.foes = foes(8);
    n.run(1.2);
    check(n.sound.fighting(), "Kampfmusik auch nachts");
    n.world.foes = foes(0);
    n.run(0.05);
    check(!n.sound.fighting() && n.sound.music() == "ATMO_WOOD_NIGHT", "nachts zurück zur Atmosphäre");
    // Weit überlegene Gegner: auf Bronze ab mehr als 10 Stufen das eigene Stück, auf Silber noch Kampfmusik.
    Stage w;
    w.into_game();
    w.run(8);
    w.world.foes = foes(1, 12);
    w.run(1.2);
    check(w.sound.fighting() && w.sound.music() == "MUSIC_WRONGLEVEL", "MUSIC_WRONGLEVEL (" + w.sound.music() + ")");
    Stage v;
    v.into_game();
    v.run(8);
    v.world.foes = foes(1, 12, 1);
    v.run(1.2);
    check(v.sound.fighting() && v.sound.music() != "MUSIC_WRONGLEVEL", "auf Silber Kampfmusik");
    // Unter Skriptsteuerung weder Kampfmusik noch Jingles.
    Stage c;
    c.into_game();
    c.run(62);
    game::MusicRequest hold;
    hold.control = 1;
    c.sound.request(hold);
    c.world.foes = foes(8);
    c.run(5);
    check(!c.sound.fighting() && c.out.heard() == "ATMO_WOOD", "Skriptsteuerung (" + c.out.heard() + ")");
}

// Wenige Gegner: Jingles über der Atmosphäre; in der Musikphase weicht erst die Musik und kommt nach dem Kampf wieder.
SACRED_TEST(timeline_fight_jingles) {
    Stage s;
    s.into_game();
    s.run(62);
    s.world.foes = foes(1);
    s.run(0.05);
    check(has(s.out, "ATMO_WOOD JINGLE_FIGHT_EASY") && !s.sound.fighting(),
          "erster Gegner nach einer Minute Ruhe (" + s.out.heard() + ")");
    Stage m;
    m.into_game();
    m.run(188);
    m.world.foes = foes(3);
    m.run(1.2);
    check(m.sound.ambient_phase() && !has(m.out, "JINGLE"),
          "Musikphase: erst weicht die Musik (" + m.out.heard() + ")");
    m.run(8);
    check(has(m.out, "JINGLE_FIGHT_NORMAL"), "dann der Jingle über der Atmosphäre (" + m.out.heard() + ")");
    m.world.foes = foes(0);
    m.run(25);
    check(!m.sound.ambient_phase() && m.sound.music() == "MUSIC_WOOD01", "Kampf vorbei: die Musik kommt zurück");
}

// Tabellen gegen die Daten: die Musikfelder sind bekannte Kennungen (bis auf einen Sektor mit 0xFFFFFFFF), der
// Startsektor ist Wald mit MUSIC_WOOD01.
SACRED_TEST_DATA(timeline_sector_music_data) {
    Vfs vfs(game_dir, std::string());
    SectorArchive sectors(vfs.require("World/sectors.keyx"), vfs.require("World/sectors.wldx"));
    size_t with = 0, unknown = 0, no_loop = 0, no_file = 0;
    std::map<uint32_t, size_t> kinds;
    for (uint32_t i = 0; i < sectors.count(); ++i) {
        const SectorKey& k = sectors.key(i);
        if (!k.music) continue;
        ++with;
        ++kinds[k.music];
        if (!music_name(k.music)) ++unknown;
        const uint32_t loop = flow::ambient_loop(k.music, k.nature);
        if (!loop)
            ++no_loop;
        else if (!music_name(loop))
            ++no_file;
    }
    check(unknown == 1 && kinds[0xFFFFFFFFu] == 1, "unbekannt ist nur der eine Sektor mit 0xFFFFFFFF");
    check(no_file == 0, "jede Atmosphäre steht in der Musiktabelle");
    check(with == 6050 - 1892 && kinds.size() == 25,
          "Sektoren mit Musik: " + std::to_string(with) + ", Stücke: " + std::to_string(kinds.size()));
    log_line("Sektormusik: %u mit Musik, %u Stücke, %u ohne Atmosphäre", unsigned(with), unsigned(kinds.size()),
             unsigned(no_loop));
    const SectorKey* start = sectors.find(50, 39);
    check(start && start->music == 6560 && start->nature == 0x40, "Startsektor 50,39: MUSIC_WOOD01 auf Natur 0x40");
    check(start && flow::ambient_loop(start->music, start->nature) == 6503, "dort ATMO_WOOD");
    check(start && flow::ambient_loop(start->music, start->nature, true) == 6515, "nachts ATMO_WOOD_NIGHT");
    const SectorKey* cemetery = sectors.find(50, 40);
    check(cemetery && cemetery->music == 6504 && flow::spot_loop(cemetery->music) == 6504, "Sektor 50,40: Friedhof");
    // Die Kampfjingles: Profil 1 trägt die Varianten 01 bis 08, Profil 2 die von 09 bis 16.
    const SoundProfiles profiles(vfs.require("PAK/sndProfiles.pak"));
    const std::pair<int, uint32_t> groups[] = {
        {3, flow::kJingleDanger}, {4, flow::kJingleNormal}, {5, flow::kJingleHard}, {7, flow::kJingleEasy}};
    for (uint32_t profile = 1; profile <= 2; ++profile) {
        const SoundProfile* p = profiles.at(profile);
        for (const auto& g : groups) {
            const std::vector<uint16_t> ids = p ? p->variants(g.first) : std::vector<uint16_t>();
            check(ids.size() == 8 && ids.front() == g.second + 8 * (profile - 1) && ids.back() == ids.front() + 7,
                  "Profil " + std::to_string(profile) + " Gruppe " + std::to_string(g.first));
        }
    }
}
