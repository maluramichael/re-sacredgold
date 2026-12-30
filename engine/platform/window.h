#pragma once
#include <memory>
#include <string>
#include <utility>

#include "platform/os.h"

#ifndef _WIN32
namespace re::sdl {
class Window;
}
#endif

namespace sacred {

struct Image;

// Hauptfenster mit Nachrichtenschleife, Tasten- und Mauszustand. Zeigt ein Image per GDI
// (StretchDIBits, auf jedem XP vorhanden), skaliert auf die Fenstergröße. Auf macOS ist es dieselbe Schnittstelle über
// SDL2 (window_sdl.cpp, ein Adapter auf re::sdl::Window aus anvil), Bild über eine Textur. Der Renderer (engine/gfx)
// stellt über set_windowed/set_borderless/set_popup den Fenstermodus um. Fenster dürfen größer als der
// Bildschirm sein (4K-Aufnahmen auf einem kleineren Monitor).
// Entscheidung des Mausfangs als reine Funktion (re-playbook Handbuch Abschnitte 8 und 22): eingefangen wird nur,
// wenn das Spiel es erlaubt, ein Klick ihn scharf geschaltet hat, das Fenster vorne und nicht minimiert ist und kein
// Hintergrundmodus läuft.
bool mouse_capture_wanted(bool allowed, bool armed, bool foreground, bool minimized, bool background);

// Meldungsfenster mit Fehlertext, nur für Läufe mit Zuschauer (Windows: MessageBox, macOS: SDL und stderr).
void show_error_box(const char* title, const char* text);

class Window {
public:
    // visible = false: unsichtbares Fenster (Tests, die ein D3D9-Gerät brauchen).
    // tile: Kachel des Schaufensters (Außenmaß in echten Pixeln, re-playbook Handbuch Abschnitt 31): das Fenster
    // liegt genau dort, nimmt keinen Fokus (WS_EX_NOACTIVATE), steht trotzdem in der Taskleiste (WS_EX_APPWINDOW), ist
    // nicht dauerhaft oben, bleibt dort (kein Moduswechsel verschiebt es) und fängt die Maus nie. Erst ein Klick in die
    // Zeichenfläche holt den Fokus, für Esc, + und -. client_width und client_height gelten dann nicht.
    Window(const std::string& title, int client_width, int client_height, bool visible = true,
           const RECT* tile = nullptr);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Arbeitet alle anstehenden Nachrichten ab. false, sobald das Fenster geschlossen wurde.
    bool pump_messages();
    void present(const Image& img);

    // Fensterkennung (Windows: HWND, sonst das SDL_Window*), für den Ton und die Prüfungen.
    HWND handle() const;
    // Titel des Fensters ändern (Prüfansichten zeigen Bildrate und Stand darin).
    void set_title(const char* title);
    // Blendet den Zeiger des Systems über der Zeichenfläche aus (das Spiel zeichnet seinen eigenen) oder zeigt ihn
    // wieder.
    void set_system_cursor_hidden(bool hidden);
    int width() const { return width_; }
    int height() const { return height_; }
    bool key_down(int virtual_key) const { return keys_[virtual_key & 0xff]; }
    // Mausposition in Fensterpixeln.
    int mouse_x() const { return mouse_x_; }
    int mouse_y() const { return mouse_y_; }
    bool mouse_left() const { return mouse_left_; }
    bool mouse_right() const { return mouse_right_; }
    bool mouse_middle() const { return mouse_middle_; }  // Übersichtskarte wie Tab
    // true, sobald die Maus einmal über dem Fenster bewegt wurde (vorher ist die Position unbekannt).
    bool mouse_seen() const { return mouse_seen_; }
    // Esc schließt das Fenster (Vorgabe). Das Menü (Frontend) braucht Esc als Taste "zurück".
    void set_escape_closes(bool on) { escape_closes_ = on; }

    // Fenstermodus (vom Renderer benutzt). Windowed: mit Rahmen, Zeichenfläche w x h, mittig auf dem
    // Monitor des Fensters. Borderless: ohne Rahmen über den ganzen Monitor. Popup: ohne Rahmen bei
    // (0, 0) in w x h (vor dem exklusiven Vollbild von Direct3D 9).
    void set_windowed(int client_width, int client_height);
    void set_borderless();
    void set_popup(int w, int h);
    // Größe des Monitors, auf dem das Fenster liegt (ganzer Monitor, nicht nur die Arbeitsfläche).
    void monitor_size(int& w, int& h) const;
    bool minimized() const;
    // Background mode: the window is never shown.
    bool offscreen() const { return offscreen_; }
#ifndef _WIN32
    // Gives the window an OpenGL 3.3 context (Linux). A window has it from the start when the system can; after a
    // picture of the software renderer (present) it is opened again. false with the reason in error: it stays as it is.
    bool open_gl(std::string* error);
    re::sdl::Window* gl_window();  // for re/gl, nullptr without a context
#endif
    // Maus einfangen (ClipCursor auf die Zeichenfläche): erlaubt nur im laufenden Spiel, nicht in Menüs. Scharf
    // erst mit einem Klick ins Fenster, wieder frei bei Fokusverlust (Alt+Tab), Ziehen oder Größe ändern, Verbot oder
    // Zerstören. Entschieden von mouse_capture_wanted (unten); ClipCursor nur, wenn das Fenster vorne ist.
    void set_mouse_capture(bool allowed);
    bool capture_armed() const { return capture_armed_; }
    bool mouse_clipped() const { return mouse_clipped_; }
    // Zeichenfläche in Bildschirmkoordinaten (das Rechteck für ClipCursor).
    RECT client_screen_rect() const;
    // Mausrad seit dem letzten Abholen, in WHEEL_DELTA-Einheiten (120 je Raste; kleine Schritte gehen nicht verloren).
    int take_wheel() { return std::exchange(wheel_, 0); }
    // Drücke von + und - (auch Ziffernblock) seit dem letzten Abholen, + zählt hinauf, - hinunter, ohne
    // Tastenwiederholung. Auch ein Antippen zwischen zwei Bildern zählt (Tempo des Schaufensters).
    int take_plus_minus() { return std::exchange(plus_minus_, 0); }
    // Einmalige Meldungen seit dem letzten Abholen: Alt+Enter gedrückt, Zeichenfläche hat neue Größe.
    bool take_fullscreen_toggle() { return std::exchange(toggle_requested_, kCleared); }
    bool take_resized() { return std::exchange(resized_, kCleared); }
    // Getippte Zeichen seit dem letzten Abholen als UTF-8 (WM_CHAR, ohne Steuerzeichen), für Eingabefelder und
    // den Chat (Paket net, docs/module-net.md).
    std::string take_typed();

private:
    static constexpr bool kCleared = false;  // Wert der Meldungen nach dem Abholen
#ifdef _WIN32
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);
    void reveal(bool show);
    void place(DWORD style, int x, int y, int w, int h);
    void update_clip();
    void disarm_capture();

    HWND hwnd_ = nullptr;
#else
    struct Sdl;  // re::sdl::Window samt Ereignisbeobachter (window_sdl.cpp)
    std::unique_ptr<Sdl> sdl_;
#endif
    int width_ = 0;
    int height_ = 0;
    bool closed_ = false;
    bool keys_[256] = {};
    int mouse_x_ = 0;
    int mouse_y_ = 0;
    bool mouse_left_ = false;
    bool mouse_right_ = false;
    bool mouse_middle_ = false;
    bool mouse_seen_ = false;
    bool escape_closes_ = true;
    bool offscreen_ = false;  // Hintergrundmodus: außerhalb aller Bildschirme
    bool revealed_ = false;   // vom Benutzer über die Taskleiste geholt
    bool tiled_ = false;
    bool toggle_requested_ = false;
    bool resized_ = false;
    std::string typed_;
    bool capture_allowed_ = false;
    bool capture_armed_ = false;
    bool mouse_clipped_ = false;
    int wheel_ = 0;
    int plus_minus_ = 0;
};

}  // namespace sacred
