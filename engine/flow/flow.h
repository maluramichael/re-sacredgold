#pragma once
// Ablauf der Sitzung als Zustandsautomat ohne Fenster (Paket flow): Logo-Filme, Hauptmenü mit Heldenwahl,
// Ladebildschirm, Intro beim neuen Spiel, Spiel, Esc-Menü im Spiel. Die Anwendung (app/game_shell.cpp) meldet
// Ereignisse (Film zu Ende, Spiel starten, Laden fertig, Esc ...) und führt die Aufträge aus (Filme spielen,
// Laden beginnen, Spiel verlassen, beenden). So prüft tests/test_flow.cpp alle Übergänge ohne Fenster.
// Bauweise nach re-silver engine/game/shell_flow (eigenes Projekt).
//
// Abfolge im Original (docs/module-video.md, an der Exe belegt): beim Programmstart nur die Logos (MovieCue 13:
// ASCARON, Verleger, OEM), danach das Ladebild mit den Schritten TypeManager bis Ready (docs/module-ui.md), das Intro
// (MovieCue 1) erst beim neuen Spiel, laut OpenSacred aus dem Startskript (InfoPlayer Modus 23); der Unterwelt-Feldzug
// hat sein eigenes Intro (MovieCue 12, Modus 24).
#include <string>
#include <vector>

#include "game/session.h"

namespace sacred::flow {

enum class State {
    Logos,     // Firmenlogos laufen
    Startup,   // Ladebild des Programmstarts nach den Logos (initApp: TypeManager bis Ready, 0x816E4F bis 0x8170E2)
    Menu,      // Hauptmenü, Untermenüs, Heldenwahl, Optionen (engine/ui Frontend)
    Loading,   // Ladebildschirm, GameSession lädt in Schritten
    Movie,     // Film im Spiel (Intro beim neuen Spiel, Kapitelfilme aus Skripten)
    Playing,   // Spiel läuft
    GameMenu,  // Esc im Spiel: Spiel angehalten, Menü darüber
    Quit,
};
const char* state_name(State s);
// "logos", "startup", "menu", "loading", "movie", "game", "gamemenu", "quit"; false, wenn unbekannt.
bool parse_state(const std::string& s, State* out);

struct FlowRequest {
    enum class Kind {
        PlayMovies,    // cues: Nummern wie MovieCue, nacheinander
        StartLoading,  // hero: neue Sitzung anlegen und laden
        EnterGame,     // Spiel zeigen (nach dem Laden bzw. Film)
        LeaveGame,     // Sitzung verwerfen, Hauptmenü
        Quit,
    };
    Kind kind = Kind::Quit;
    std::vector<int> cues;
    game::HeroChoice hero;
};

class SessionFlow {
public:
    State state() const { return state_; }
    bool in_game() const {
        return state_ == State::Playing || state_ == State::GameMenu || (state_ == State::Movie && have_game_);
    }
    // Spielzeit läuft nur in Playing.
    bool game_running() const { return state_ == State::Playing; }
    std::vector<FlowRequest> take_requests();

    // Ereignisse
    void start(bool logos);                      // Programmstart: Logos oder gleich das Menü
    void movies_finished();                      // Film(e) zu Ende oder übersprungen; nach den Logos: Startup
    void startup_done();                         // Ladebild des Programmstarts fertig: Hauptmenü
    void start_game(const game::HeroChoice& h);  // Heldenwahl: Spiel starten
    // Laden fertig. cues: Filme, die das Startskript verlangt hat (InfoPlayer); leer: das Intro des Feldzugs.
    void loading_done(const std::vector<int>& cues, bool play_intro = true);
    void loading_failed();                           // zurück ins Hauptmenü
    void escape();                                   // Esc: Spiel <-> Esc-Menü
    void resume();                                   // Esc-Menü: weiter
    void main_menu();                                // Esc-Menü: zurück zum Hauptmenü
    void quit();                                     // beenden
    void game_movies(const std::vector<int>& cues);  // Playing: Filme aus Skripten; Menu: Filme der Extras

    const game::HeroChoice& hero() const { return hero_; }

private:
    void request(FlowRequest r) { requests_.push_back(std::move(r)); }
    State state_ = State::Menu;
    bool have_game_ = false;
    game::HeroChoice hero_;
    std::vector<FlowRequest> requests_;
};

// Intro des Feldzugs beim neuen Spiel: 1 (Ancaria), 12 (Unterwelt).
int intro_cue(bool underworld);

// Die Zeit eines Bildes, aus der Logik und Bild leben: gemessen (höchstens 0,1 s) oder fest 1/60 s (Testskript,
// Zeitraffer). now und last in Sekunden.
inline double frame_dt(double now, double last, bool fixed) {
    if (fixed) return 1.0 / 60.0;
    return now - last < 0.1 ? now - last : 0.1;
}

// How much the loading screen does before it shows its next frame: 12 ms of work by the clock, or one step. The
// autopilot needs the step: its frame counter runs on while the game loads, and a loading screen one frame longer on a
// busy machine shifts everything it decides afterwards.
enum class LoadPace { ByClock, StepPerFrame };
inline bool load_another_step(int done, double seconds, LoadPace pace) {
    return pace == LoadPace::StepPerFrame ? done < 1 : seconds < 0.012;
}

}  // namespace sacred::flow
