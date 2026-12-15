// Fenster und Bildausgabe auf macOS (Gegenstück zu window.cpp, Win32 und GDI): ein Adapter auf re::sdl::Window aus
// anvil (anvil::sdl). Fenster, Tasten, Maus, Vollbild, Mausfang und Bildausgabe (Textur, unscharfe Ränder) leben dort.
// Was anvil nicht liefert und Sacred braucht, kommt über einen SDL-Ereignisbeobachter: Mausrad, getippte Zeichen
// (UTF-8), die Tasten + und - (auch Ziffernblock) und die neue Größe der Zeichenfläche. Gleiche öffentliche
// Schnittstelle wie unter Windows (window.h); alle Größen sind echte Pixel, auch auf Retina (das Fenster ist dann in
// Punkten halb so groß).
#include <SDL.h>

#include <algorithm>

#include "core/background.h"
#include "core/image.h"
#include "platform/window.h"
#include "re/sdl/window.h"

namespace sacred {

namespace {
constexpr const char* kBackgroundEnv = "SACRED_BACKGROUND";
}  // namespace

// Wird aus dem Ereignisbeobachter beschrieben (Hauptfaden: SDL ruft ihn beim Einreihen der Ereignisse auf, auf macOS
// aus der Ereignisschleife des Hauptfadens) und von pump_messages ins Window übernommen.
struct Window::Sdl {
    std::unique_ptr<re::sdl::Window> win;
    int wheel = 0;
    int plus_minus = 0;
    std::string typed;
    bool resized = false;
    bool mode_changed_seen = false;

    static int watch(void* self, SDL_Event* e) {
        Sdl& s = *static_cast<Sdl*>(self);
        switch (e->type) {
            case SDL_MOUSEWHEEL: {
                // Eine Raste = 120 wie unter Windows (WHEEL_DELTA); SDL meldet bei hochauflösenden Mäusen Bruchteile.
                const float y = e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.preciseY : e->wheel.preciseY;
                s.wheel += int(y * 120.0f);
                break;
            }
            case SDL_TEXTINPUT:
                if (s.typed.size() < 256) s.typed += e->text.text;
                break;
            case SDL_KEYDOWN:
                if (!e->key.repeat) {
                    const SDL_Keycode k = e->key.keysym.sym;
                    if (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS) ++s.plus_minus;
                    if (k == SDLK_MINUS || k == SDLK_KP_MINUS) --s.plus_minus;
                }
                break;
            case SDL_WINDOWEVENT:
                if (e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e->window.event == SDL_WINDOWEVENT_RESIZED)
                    s.resized = true;
                break;
            default:
                break;
        }
        return 0;
    }
};

namespace {
SDL_Window* sdl_window(void* h) {
    return static_cast<SDL_Window*>(h);
}

// Größe der Zeichenfläche in echten Pixeln.
void drawable_size(SDL_Window* w, int& pw, int& ph) {
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
}

// Faktor Pixel je Punkt (Retina: 2).
double pixels_per_point(SDL_Window* w) {
    int pw = 0, ph = 0, lw = 0, lh = 0;
    drawable_size(w, pw, ph);
    SDL_GetWindowSize(w, &lw, &lh);
    return lw > 0 && pw > 0 ? double(pw) / double(lw) : 1.0;
}
}  // namespace

Window::Window(const std::string& title, int client_width, int client_height, bool visible, const RECT* tile)
    : sdl_(new Sdl) {
    sdl_->win = std::make_unique<re::sdl::Window>(title, client_width, client_height, tile, kBackgroundEnv);
    SDL_Window* w = sdl_window(sdl_->win->native_handle());
    tiled_ = tile != nullptr;
    offscreen_ = sdl_->win->background();
    if (!tiled_) {
        // client_width x client_height sind echte Pixel: auf Retina ist das Fenster in Punkten entsprechend kleiner.
        const double k = pixels_per_point(w);
        if (k > 1.01) SDL_SetWindowSize(w, int(client_width / k + 0.5), int(client_height / k + 0.5));
    }
    if (!visible) SDL_HideWindow(w);
    SDL_AddEventWatch(&Sdl::watch, sdl_.get());
    SDL_StartTextInput();
    int pw = 0, ph = 0;
    drawable_size(w, pw, ph);
    width_ = pw > 0 ? pw : client_width;
    height_ = ph > 0 ? ph : client_height;
    sdl_->win->set_content_size(width_, height_);
    sdl_->win->set_presentation(false, false);  // 1:1, die Engine rendert in der Größe der Zeichenfläche
    resized_ = false;
    sdl_->resized = false;
}

Window::~Window() {
    SDL_StopTextInput();
    SDL_DelEventWatch(&Sdl::watch, sdl_.get());
}

HWND Window::handle() const {
    return sdl_->win->native_handle();
}

void Window::set_title(const char* title) {
    SDL_SetWindowTitle(sdl_window(sdl_->win->native_handle()), title);
}

void Window::set_system_cursor_hidden(bool hidden) {
    sdl_->win->set_cursor_hidden(hidden);
}

void show_error_box(const char* title, const char* text) {
    re::sdl::show_error_box(title, text);
}

bool Window::pump_messages() {
    sdl_->win->set_escape_closes(escape_closes_);
    const bool open = sdl_->win->pump_messages();
    SDL_Window* w = sdl_window(sdl_->win->native_handle());
    int pw = 0, ph = 0;
    drawable_size(w, pw, ph);
    if (pw > 0 && ph > 0 && (pw != width_ || ph != height_)) {
        width_ = pw;
        height_ = ph;
        sdl_->resized = true;
    }
    for (int i = 0; i < 256; ++i) keys_[i] = sdl_->win->key_down(i);
    mouse_x_ = sdl_->win->mouse_x();
    mouse_y_ = sdl_->win->mouse_y();
    mouse_left_ = sdl_->win->mouse_left();
    mouse_right_ = sdl_->win->mouse_right();
    mouse_seen_ = sdl_->win->mouse_seen();
    wheel_ += sdl_->wheel;
    sdl_->wheel = 0;
    plus_minus_ += sdl_->plus_minus;
    sdl_->plus_minus = 0;
    typed_ += sdl_->typed;
    sdl_->typed.clear();
    if (sdl_->win->take_mode_changed()) toggle_requested_ = true;
    if (sdl_->resized) resized_ = true;
    sdl_->resized = false;
    re::Rect clip;
    mouse_clipped_ = sdl_->win->clip_rect(clip);
    capture_armed_ = mouse_clipped_;
    sdl_->win->set_mouse_confined(capture_allowed_);
    return open;
}

void Window::present(const Image& s) {
    sdl_->win->present(s.pixels.data(), s.width, s.height);
}

void Window::set_windowed(int client_width, int client_height) {
    if (tiled_) return;
    SDL_Window* w = sdl_window(sdl_->win->native_handle());
    sdl_->win->set_mode(re::WindowMode::Windowed);
    if (offscreen_) {
        // Hintergrundmodus: nur merken, das Fenster bleibt versteckt; die Zeichenfläche folgt der gewünschten Größe.
        if (client_width != width_ || client_height != height_) resized_ = true;
        width_ = client_width;
        height_ = client_height;
        return;
    }
    const double k = pixels_per_point(w);
    SDL_SetWindowSize(w, std::max(1, int(client_width / k + 0.5)), std::max(1, int(client_height / k + 0.5)));
    SDL_SetWindowPosition(w, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    int pw = 0, ph = 0;
    drawable_size(w, pw, ph);
    if (pw > 0 && ph > 0 && (pw != width_ || ph != height_)) {
        width_ = pw;
        height_ = ph;
        resized_ = true;
    }
}

void Window::set_borderless() {
    if (tiled_) return;
    sdl_->win->set_mode(re::WindowMode::Borderless);
    SDL_Window* w = sdl_window(sdl_->win->native_handle());
    int pw = 0, ph = 0;
    if (offscreen_) {
        monitor_size(pw, ph);
    } else {
        drawable_size(w, pw, ph);
    }
    if (pw > 0 && ph > 0 && (pw != width_ || ph != height_)) {
        width_ = pw;
        height_ = ph;
        resized_ = true;
    }
}

void Window::set_popup(int w, int h) {
    // "Popup" ist unter Direct3D 9 der Zwischenschritt vor dem exklusiven Vollbild, SDL hat keinen Moduswechsel.
    set_windowed(w, h);
}

void Window::monitor_size(int& w, int& h) const {
    SDL_Window* win = sdl_window(sdl_->win->native_handle());
    SDL_DisplayMode m = {};
    if (SDL_GetDesktopDisplayMode(std::max(0, SDL_GetWindowDisplayIndex(win)), &m) == 0) {
        const double k = pixels_per_point(win);
        w = int(m.w * k + 0.5);
        h = int(m.h * k + 0.5);
        return;
    }
    w = width_;
    h = height_;
}

bool Window::minimized() const {
    if (offscreen_) return false;  // Hintergrundmodus: wird trotzdem gezeichnet
    return (SDL_GetWindowFlags(sdl_window(sdl_->win->native_handle())) & SDL_WINDOW_MINIMIZED) != 0;
}

bool mouse_capture_wanted(bool allowed, bool armed, bool foreground, bool minimized, bool background) {
    return allowed && armed && foreground && !minimized && !background;
}

void Window::set_mouse_capture(bool allowed) {
    if (allowed == capture_allowed_) return;
    capture_allowed_ = allowed;
    sdl_->win->set_mouse_confined(allowed);
}

RECT Window::client_screen_rect() const {
    SDL_Window* w = sdl_window(sdl_->win->native_handle());
    int x = 0, y = 0;
    SDL_GetWindowPosition(w, &x, &y);
    return RECT{x, y, x + width_, y + height_};
}

int Window::take_wheel() {
    const int w = wheel_;
    wheel_ = 0;
    return w;
}

int Window::take_plus_minus() {
    const int n = plus_minus_;
    plus_minus_ = 0;
    return n;
}

bool Window::take_fullscreen_toggle() {
    const bool r = toggle_requested_;
    toggle_requested_ = false;
    return r;
}

bool Window::take_resized() {
    const bool r = resized_;
    resized_ = false;
    return r;
}

std::string Window::take_typed() {
    std::string out;
    out.swap(typed_);
    return out;
}

}  // namespace sacred
