#pragma once
#include <windows.h>

#include <string>

namespace sacred {

struct Image;

// Hauptfenster mit Nachrichtenschleife, Tasten- und Mauszustand. Zeigt ein Image per GDI
// (StretchDIBits, auf jedem XP vorhanden), skaliert auf die Fenstergröße. Der Renderer (engine/gfx)
// stellt über set_windowed/set_borderless/set_popup den Fenstermodus um. Fenster dürfen größer als der
// Bildschirm sein (4K-Aufnahmen auf einem kleineren Monitor).
class Window {
public:
    // visible = false: unsichtbares Fenster (Tests, die ein D3D9-Gerät brauchen).
    Window(const std::string& title, int client_width, int client_height, bool visible = true);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Arbeitet alle anstehenden Nachrichten ab. false, sobald das Fenster geschlossen wurde.
    bool pump_messages();
    void present(const Image& img);

    HWND handle() const { return hwnd_; }
    int width() const { return width_; }
    int height() const { return height_; }
    bool key_down(int virtual_key) const { return keys_[virtual_key & 0xff]; }
    // Mausposition in Fensterpixeln.
    int mouse_x() const { return mouse_x_; }
    int mouse_y() const { return mouse_y_; }
    bool mouse_left() const { return mouse_left_; }
    bool mouse_right() const { return mouse_right_; }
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
    // Maus einfangen (ClipCursor auf die Zeichenfläche): erlaubt nur im laufenden Spiel, nicht in Menüs. Eingefangen
    // wird erst mit einem Klick ins Fenster, freigegeben bei Fokusverlust (Alt+Tab), Verbot oder Zerstören. Im
    // Hintergrundmodus nie.
    void set_mouse_capture(bool allowed);
    // Einmalige Meldungen seit dem letzten Abholen: Alt+Enter gedrückt, Zeichenfläche hat neue Größe.
    bool take_fullscreen_toggle();
    bool take_resized();
    // Getippte Zeichen seit dem letzten Abholen als UTF-8 (WM_CHAR, ohne Steuerzeichen), für Eingabefelder und
    // den Chat (Paket net, docs/module-net.md).
    std::string take_typed();

private:
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);
    void place(DWORD style, int x, int y, int w, int h);
    void clip_mouse(bool on);

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool closed_ = false;
    bool keys_[256] = {};
    int mouse_x_ = 0;
    int mouse_y_ = 0;
    bool mouse_left_ = false;
    bool mouse_right_ = false;
    bool mouse_seen_ = false;
    bool escape_closes_ = true;
    bool toggle_requested_ = false;
    bool resized_ = false;
    std::string typed_;
    bool capture_allowed_ = false;
    bool mouse_clipped_ = false;
};

}  // namespace sacred
