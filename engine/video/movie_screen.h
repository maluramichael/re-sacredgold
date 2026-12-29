#pragma once
// Film im Fenster: Bilder des MoviePlayer als Textur über den Renderer, mit Seitenverhältnis eingepasst
// (schwarze Ränder), Überspringen per Taste oder Klick.
//
// Verhalten nach dem Original (Abspielschleife 0x6A0EA0, docs/module-video.md): Esc, Leertaste, linke
// und rechte Maustaste brechen ab (GetAsyncKeyState mit 0x1B, 0x20, 0x01, 0x02 bei 0x6A11DD bis 0x6A1206).
// Zusätzlich hier: Eingabetaste (Vorgabe des Meilensteins), außer mit Alt (Alt+Enter schaltet Vollbild).
// Eine Taste, die beim Start des Films schon gedrückt ist, zählt erst nach dem Loslassen: so überspringt
// ein gehaltenes Esc nicht gleich den nächsten Film der Folge (das Original wartet nach dem Abbruch, bis
// Esc und Leertaste losgelassen sind).
#include <functional>
#include <string>
#include <vector>

#include "core/image.h"
#include "gfx/types.h"
#include "video/movie_player.h"

namespace sacred {

class Renderer;
class Window;

// The two places the original gives a film (Movie_PlayLoop 0x6A0EA0).
enum class FilmPlacement : unsigned char {
    Stretched,  // COMPAT_VIDEO has a value in Settings.cfg (the GOG release ships 1): the whole picture on the screen
    Shifted,    // without one: the picture lies at (0,0) of a black 1024x512 surface and the texels (1,33)-(639,511)
                // cover the screen, so it sits higher and loses its top 33 rows
};

// Draws one picture of a film, letterboxed into the screen (between begin_frame and end_frame, clear colour black).
void draw_film(Renderer& r, TextureId tex, FilmPlacement placement);

class MovieScreen {
public:
    MovieScreen(Renderer& r, Window& w);
    ~MovieScreen();
    MovieScreen(const MovieScreen&) = delete;
    MovieScreen& operator=(const MovieScreen&) = delete;

    // Öffnet und startet einen Film (ab start_at Sekunden). false: nicht abspielbar (Grund in error und im
    // Log), überspringen.
    bool start(const std::string& path, std::string* error = nullptr, MovieAudio audio = MovieAudio::Device,
               double start_at = 0);
    // Eingaben prüfen, neues Bild hochladen. false, sobald der Film zu Ende ist oder übersprungen wurde.
    bool update();
    // Zeichnet das aktuelle Bild eingepasst (zwischen begin_frame und end_frame, Löschfarbe schwarz).
    void draw();
    void set_placement(FilmPlacement p) { placement_ = p; }
    void stop();

    // Außerhalb des Original-Modus überspringt auch Enter (das Original: nur Esc, Leertaste, Maustasten).
    void set_enter_skips(bool on) { enter_skips_ = on; }
    // Aus: Tasten und Maus des Fensters überspringen nicht (Autopilot und Schaufenster).
    void set_input(bool on) { input_ = on; }
    bool skipped() const { return skipped_; }
    bool playing() const { return playing_; }
    const MoviePlayer& player() const { return player_; }
    double position() const { return player_.position(); }

private:
    bool skip_pressed();

    Renderer& r_;
    Window& w_;
    MoviePlayer player_;
    Image frame_;
    TextureId tex_ = 0;
    int tex_w_ = 0, tex_h_ = 0;
    bool playing_ = false;
    bool skipped_ = false;
    bool enter_skips_ = false;
    bool input_ = true;
    FilmPlacement placement_ = FilmPlacement::Stretched;
    bool armed_ = false;  // alle Tasten zum Überspringen einmal losgelassen
};

struct MovieSequenceOptions {
    MovieAudio audio = MovieAudio::Device;
    double start_at = 0;  // erster Film ab dieser Stelle (Sekunden)
    // 0,5 s schwarz vor der Folge: das Original wartet vor jedem Aufruf (Sleep(500) bei 0x6A170E).
    bool lead_in = true;
    // Nach jedem gezeichneten Bild (Bildaufnahme, Zeitgrenze, Alt+Enter); false beendet die ganze Folge.
    std::function<bool(MovieScreen&)> after_frame;
};

// Spielt die Filme nacheinander blockierend im Fenster (wie das Original: 0x6A16E0 kehrt erst nach dem
// letzten Film zurück), jeder einzeln überspringbar; nicht abspielbare werden mit Meldung im Log
// übersprungen. Danach wartet sie, bis Esc, Leertaste, Eingabe und die Maustasten losgelassen sind
// (höchstens 1 s), damit der Abbruch nicht im Menü weiterwirkt. false, wenn das Fenster geschlossen wurde.
// Setzt Window::set_escape_closes(false) und lässt es so (das Menü braucht Esc ohnehin als Taste).
bool play_movies(Renderer& r, Window& w, const std::vector<std::string>& paths,
                 const MovieSequenceOptions& opt = MovieSequenceOptions());

}  // namespace sacred
