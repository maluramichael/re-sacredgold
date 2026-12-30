// Fenster und Bildausgabe auf macOS (Gegenstück zu window.cpp, Win32 und GDI): ein Adapter auf re::sdl::Window aus
// anvil (anvil::sdl). Fenster, Tasten, Maus, Vollbild, Mausfang und Bildausgabe (Textur, unscharfe Ränder) leben dort.
// Mausrad, getippte Zeichen, + und - und die neue Größe liefert re::sdl::Window ebenfalls. Gleiche öffentliche
// Schnittstelle wie unter Windows (window.h); alle Größen sind echte Pixel, auch auf Retina (das Fenster ist dann in
// Punkten halb so groß).
//
// On Linux the window comes with an OpenGL context for gfx/gl_renderer.cpp. Such a window cannot show a finished
// picture, so the first one of the software renderer opens the window again without the context.
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <optional>
#include <utility>

#include "core/background.h"
#include "core/image.h"
#include "platform/window.h"
#include "re/sdl/window.h"

namespace sacred {

namespace {
constexpr const char* kBackgroundEnv = "SACRED_BACKGROUND";
#ifdef __APPLE__
constexpr bool kOpenGl = false;  // Metal
#else
constexpr bool kOpenGl = true;
#endif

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

struct Window::Sdl {
    enum class Shows : uint8_t { Pictures, OpenGl };

    std::string title;
    std::optional<RECT> tile;
    bool visible = true;
    Shows shows = Shows::Pictures;
    std::unique_ptr<re::sdl::Window> win;

    // Opens the window, or again in its place. Throws and keeps the old one when the system refuses.
    void open(int width, int height, Shows what);
};

void Window::Sdl::open(int width, int height, Shows what) {
    const RECT* at = tile ? &*tile : nullptr;
    auto next = what == Shows::OpenGl
                    ? std::make_unique<re::sdl::Window>(title, width, height, re::sdl::GlConfig{}, at, kBackgroundEnv)
                    : std::make_unique<re::sdl::Window>(title, width, height, at, kBackgroundEnv);
    SDL_Window* w = sdl_window(next->native_handle());
    // width x height sind echte Pixel: auf Retina ist das Fenster in Punkten entsprechend kleiner.
    if (const double k = pixels_per_point(w); !tile && k > 1.01)
        SDL_SetWindowSize(w, static_cast<int>(std::lround(width / k)), static_cast<int>(std::lround(height / k)));
    if (!visible) SDL_HideWindow(w);
    next->set_text_input(true);
    constexpr bool kIntegerScale = false, kBlurBorders = false;
    next->set_presentation(kIntegerScale, kBlurBorders);  // 1:1, die Engine rendert in der Größe der Zeichenfläche
    if (win) next->set_mode(win->planned_mode());
    win = std::move(next);
    shows = what;
}

Window::Window(const std::string& title, int client_width, int client_height, bool visible, const RECT* tile)
    : sdl_(new Sdl) {
    sdl_->title = title;
    sdl_->visible = visible;
    if (tile) sdl_->tile = *tile;
    tiled_ = tile != nullptr;
    width_ = client_width;
    height_ = client_height;
    if (!kOpenGl || !open_gl(nullptr)) sdl_->open(client_width, client_height, Sdl::Shows::Pictures);
    offscreen_ = sdl_->win->background();
    int pw = 0, ph = 0;
    drawable_size(sdl_window(sdl_->win->native_handle()), pw, ph);
    width_ = pw > 0 ? pw : client_width;
    height_ = ph > 0 ? ph : client_height;
    sdl_->win->set_content_size(width_, height_);
    sdl_->win->take_resized();  // die Anfangsgröße ist keine Änderung
    resized_ = false;
}

Window::~Window() = default;

bool Window::open_gl(std::string* error) {
    if (sdl_->shows == Sdl::Shows::OpenGl) return true;
    try {
        sdl_->open(width_, height_, Sdl::Shows::OpenGl);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

re::sdl::Window* Window::gl_window() {
    return sdl_->shows == Sdl::Shows::OpenGl ? sdl_->win.get() : nullptr;
}

HWND Window::handle() const {
    return sdl_->win->native_handle();
}

void Window::set_title(const char* title) {
    sdl_->title = title;
    sdl_->win->set_title(sdl_->title);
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
        resized_ = true;
    }
    for (int i = 0; i < 256; ++i) keys_[i] = sdl_->win->key_down(i);
    mouse_x_ = sdl_->win->mouse_x();
    mouse_y_ = sdl_->win->mouse_y();
    mouse_left_ = sdl_->win->mouse_left();
    mouse_right_ = sdl_->win->mouse_right();
    mouse_seen_ = sdl_->win->mouse_seen();
    wheel_ += sdl_->win->take_wheel();
    plus_minus_ += sdl_->win->take_plus_minus();
    typed_ += sdl_->win->take_text();
    if (sdl_->win->take_mode_changed()) toggle_requested_ = true;
    if (sdl_->win->take_resized()) resized_ = true;
    re::Rect clip;
    mouse_clipped_ = sdl_->win->clip_rect(clip);
    capture_armed_ = mouse_clipped_;
    sdl_->win->set_mouse_confined(capture_allowed_);
    return open;
}

void Window::present(const Image& s) {
    if (sdl_->shows == Sdl::Shows::OpenGl) sdl_->open(width_, height_, Sdl::Shows::Pictures);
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
    SDL_SetWindowSize(w, std::max(1, static_cast<int>(std::lround(client_width / k))),
                      std::max(1, static_cast<int>(std::lround(client_height / k))));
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
        w = static_cast<int>(std::lround(m.w * k));
        h = static_cast<int>(std::lround(m.h * k));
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

std::string Window::take_typed() {
    std::string out;
    out.swap(typed_);
    return out;
}

}  // namespace sacred
