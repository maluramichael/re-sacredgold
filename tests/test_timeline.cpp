// Eine Zeitquelle, eine Stelle für Sprünge (re-playbook HANDBUCH.md Abschnitt 28, Karte 3475): der Ablauf
// (flow::SessionFlow), die Bildzeit (flow::frame_dt) und der Ton (flow::Soundtrack) wie in app/game_shell.cpp, ohne
// Spieldaten und ohne Gerät. Das Ton-Doppel läuft nach seiner eigenen Uhr wie die Tonkarte und meldet, was an welcher
// Stelle steht. Fünf Pflichtfälle: Ton und Bild an derselben Stelle nach dem Überspringen, nach dem Laden, nach einem
// Szenenwechsel, bei 50 und 60 Hz und im Zeitraffer.
#include <cmath>
#include <map>
#include <string>

#include "check.h"
#include "flow/flow.h"
#include "flow/soundtrack.h"

using namespace sacred;
using sacred::test::check;

namespace {

class FakeSound final : public flow::SoundOutput {
public:
    struct Voice {
        std::string what;
        double at = 0;  // Stelle in Sekunden
    };
    std::map<SoundHandle, Voice> voices;

    SoundHandle music(const std::string& track, float, bool) override { return add(track); }
    SoundHandle sound(uint32_t id, float, float) override { return add("#" + std::to_string(id)); }
    void stop(SoundHandle h) override { voices.erase(h); }
    void set_volume(SoundHandle, float) override {}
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

private:
    SoundHandle add(const std::string& what) {
        voices[++next_] = Voice{what, 0};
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

// Die Sitzung ohne Fenster: Aufträge ausführen wie handle_requests, Bilder laufen lassen wie die Hauptschleife.
struct Stage {
    flow::SessionFlow flow;
    FakeSound out;
    flow::Soundtrack sound;
    std::string state_music;  // Musik des Stands (GameScriptHost::music)
    double now = 0;
    double scene = 0;         // Spielzeit seit dem Betreten der Szene

    Stage() { sound.set_output(&out); }
    void jumps() {
        for (const flow::FlowRequest& r : flow.take_requests()) {
            const bool enter = r.kind == flow::FlowRequest::Kind::EnterGame;
            sound.follow(r, enter ? state_music : std::string());
            if (enter) scene = 0;
        }
    }
    void run(double seconds, double hz = 60) {
        for (int i = 0, n = int(seconds * hz + 0.5); i < n; ++i) {
            const double next = now + 1.0 / hz;
            const double dt = flow::frame_dt(next, now, false);
            now = next;
            if (flow.game_running()) scene += dt;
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
    void into_game(const char* music) {
        start_from_menu();
        state_music = music;
        flow.loading_done({}, false);
        jumps();
    }
};

bool close_to(double a, double b, double tolerance = 1e-6) { return std::fabs(a - b) <= tolerance; }

}  // namespace

SACRED_TEST(timeline_skip) {
    Stage s;
    s.start_from_menu();
    check(s.out.heard() == "MENU_ADDON", "Ladebildschirm: Menümusik klingt weiter, Stimme der Heldenwahl verstummt");
    s.state_music = "MUSIC_WOOD01";
    s.flow.loading_done({}, true);
    s.jumps();
    check(s.flow.state() == flow::State::Movie && s.out.heard().empty(), "Intro: nichts klingt neben dem Film");
    s.run(1.5);
    s.flow.movies_finished();  // übersprungen
    s.jumps();
    check(s.out.heard() == "MUSIC_WOOD01" && close_to(s.out.position("MUSIC_WOOD01"), 0),
          "nach dem Überspringen: die Musik des Stands von vorn (" + s.out.heard() + ")");
    s.run(2);
    check(close_to(s.out.position("MUSIC_WOOD01"), s.scene), "danach stehen Ton und Bild an derselben Stelle");
}

SACRED_TEST(timeline_load) {
    Stage s;
    s.into_game("MUSIC_WOOD01");
    s.run(5);
    s.sound.request(track("JINGLE_DANGER01", true));
    s.sound.sound(7, 0.5f);
    check(s.out.heard() == "MUSIC_WOOD01 JINGLE_DANGER01 #7", "vor dem Laden: Musik, Jingle, Geräusch");
    // F8 im Spiel: der Ablauf verlässt das Spiel und lädt.
    s.flow.main_menu();
    s.flow.start_game(game::HeroChoice());
    s.jumps();
    check(s.out.heard().empty(), "beim Laden klingt nichts aus dem alten Spiel (" + s.out.heard() + ")");
    s.state_music = "MUSIC_FIGHT01";  // die Musik des geladenen Stands
    s.flow.loading_done({}, false);
    s.jumps();
    check(s.out.heard() == "MUSIC_FIGHT01", "nach dem Laden spielt die Musik des Stands (" + s.out.heard() + ")");
    s.run(3);
    check(close_to(s.out.position("MUSIC_FIGHT01"), s.scene), "Ton und Bild an derselben Stelle");
    // Laden aus dem Hauptmenü in dasselbe Stück, das schon klingt: kein Neustart.
    s.sound.jump("MUSIC_FIGHT01");
    check(close_to(s.out.position("MUSIC_FIGHT01"), 3, 1e-6), "ein Sprung in dieselbe Musik setzt sie nicht zurück");
}

SACRED_TEST(timeline_scene_change) {
    Stage s;
    s.into_game("MUSIC_WOOD01");
    s.run(1);
    s.flow.escape();
    s.jumps();
    check(s.out.heard() == "MUSIC_WOOD01", "Esc-Menü ist kein Sprung: die Musik läuft weiter");
    s.flow.resume();
    s.sound.sound(7, 0.5f);
    s.flow.game_movies({3});  // Kapitelfilm aus einem Skript
    s.jumps();
    check(s.out.heard().empty(), "Kapitelfilm: Musik und Geräusche verstummen");
    s.flow.movies_finished();
    s.jumps();
    check(s.out.heard() == "MUSIC_WOOD01", "nach dem Kapitelfilm spielt die Musik wieder (" + s.out.heard() + ")");
    s.run(2);
    check(close_to(s.out.position("MUSIC_WOOD01"), s.scene), "Ton und Bild an derselben Stelle");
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
    for (const double hz : {50.0, 60.0}) {
        Stage s;
        s.into_game("MUSIC_WOOD01");
        s.run(3, hz);
        s.sound.request(track("MUSIC_FIGHT01"));  // Skript nach 3 s Spielzeit
        s.run(2, hz);
        const std::string at = " bei " + std::to_string(int(hz)) + " Hz";
        check(close_to(s.scene, 5.0, 1e-6), "5 s Spielzeit" + at);
        check(close_to(s.out.position("MUSIC_FIGHT01"), s.scene - 3.0), "Ton und Bild an derselben Stelle" + at);
    }
}

SACRED_TEST(timeline_fast_forward) {
    Stage s;
    s.into_game("MUSIC_WOOD01");
    s.run(1);
    s.sound.sound(7, 0.5f);
    s.sound.set_fast(true);
    check(s.out.heard().empty(), "Zeitraffer: stumm");
    // 600 feste Schritte in 0,6 s Wanduhr: die Spielzeit rennt der Tonkarte davon.
    for (int i = 0; i < 600; ++i) {
        s.scene += flow::frame_dt(0, 0, true);
        s.out.run(0.001);
    }
    s.sound.request(track("MUSIC_FIGHT01"));
    s.sound.request(track("JINGLE_DANGER01", true));
    check(s.sound.sound(9, 0.5f) == 0 && s.out.heard().empty(), "auch neue Wünsche bleiben stumm");
    s.sound.set_fast(false);
    check(s.out.heard() == "MUSIC_FIGHT01" && close_to(s.out.position("MUSIC_FIGHT01"), 0),
          "danach spielt die Musik des Stands, sonst nichts (" + s.out.heard() + ")");
    const double from = s.scene;
    s.run(2);
    check(close_to(s.out.position("MUSIC_FIGHT01"), s.scene - from), "Ton und Bild an derselben Stelle");
}
