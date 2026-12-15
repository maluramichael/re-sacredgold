#include "platform/window.h"

#include "core/background.h"

#include <windowsx.h>

#include <algorithm>
#include <stdexcept>

#include "core/image.h"

namespace sacred {
namespace {
const char kClassName[] = "SacredEngineWindow";

// Ab Vista skaliert Windows Fenster von Programmen ohne DPI-Angabe als Bitmap hoch: ein 3840x2160-Fenster
// wäre dann in Wahrheit kleiner und unscharf. SetProcessDPIAware gibt es erst ab Vista, deshalb nur
// über GetProcAddress (kein statischer Import, auf XP fehlt die Funktion einfach).
void enable_dpi_awareness_once() {
    static bool done = false;
    if (done) return;
    done = true;
    HMODULE user = GetModuleHandleA("user32.dll");
    if (!user) return;
    using Fn = BOOL(WINAPI*)();
    // NOLINTNEXTLINE(bugprone-casting-through-void): GetProcAddress liefert FARPROC, der Umweg meidet C4191.
    auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(user, "SetProcessDPIAware")));
    if (fn) fn();
}

RECT monitor_rect(HWND hwnd, bool work_area) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (mon && GetMonitorInfoA(mon, &mi)) return work_area ? mi.rcWork : mi.rcMonitor;
    RECT r = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    return r;
}
}  // namespace

Window::Window(const std::string& title, int client_width, int client_height, bool visible, const RECT* tile) {
    enable_dpi_awareness_once();
    HINSTANCE inst = GetModuleHandleA(nullptr);
    WNDCLASSA wc = {};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Window::window_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconA(inst, MAKEINTRESOURCEA(1));  // app/sacred.rc; fehlt in sacred_test (dann NULL)
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kClassName;
    RegisterClassA(&wc);  // schlägt beim zweiten Fenster fehl, das ist in Ordnung

    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc = {0, 0, client_width, client_height};
    AdjustWindowRect(&rc, style, FALSE);
    tiled_ = tile != nullptr;
    const RECT outer = tile ? *tile : RECT{0, 0, rc.right - rc.left, rc.bottom - rc.top};
    // Hintergrundmodus: schon beim Anlegen außerhalb aller Bildschirme (re-playbook Abschnitt 18).
    offscreen_ = visible && background_mode();
    const int cx = offscreen_ ? re::kBackgroundPos : (tile ? int(outer.left) : CW_USEDEFAULT);
    const int cy = offscreen_ ? re::kBackgroundPos : (tile ? int(outer.top) : CW_USEDEFAULT);
    // Ohne WS_EX_APPWINDOW fehlt ein Fenster mit WS_EX_NOACTIVATE in der Taskleiste; im Hintergrundmodus soll es dort
    // nicht stehen.
    DWORD ex_style = 0;
    if (tile) ex_style = offscreen_ ? WS_EX_NOACTIVATE : (WS_EX_NOACTIVATE | WS_EX_APPWINDOW);
    hwnd_ = CreateWindowExA(ex_style, kClassName, title.c_str(), style, cx, cy, outer.right - outer.left,
                            outer.bottom - outer.top, nullptr, nullptr, inst, this);
    if (!hwnd_) throw std::runtime_error("Fenster ließ sich nicht anlegen");
    width_ = client_width;
    height_ = client_height;
    if (tiled_) {
        // Zeichenfläche der Kachel ohne Rahmen; gilt auch, solange das Fenster nicht gezeigt oder minimiert ist.
        RECT frame = {0, 0, 0, 0};
        AdjustWindowRect(&frame, style, FALSE);
        width_ = (std::max)(1L, (outer.right - outer.left) - (frame.right - frame.left));
        height_ = (std::max)(1L, (outer.bottom - outer.top) - (frame.bottom - frame.top));
        // SetWindowPos statt ShowWindow: das erste ShowWindow eines Prozesses ersetzt Windows durch die Startangabe
        // des Aufrufers, und die nähme den Fokus (re-playbook Abschnitt 18).
        if (visible && !offscreen_)
            SetWindowPos(hwnd_, HWND_TOP, outer.left, outer.top, outer.right - outer.left, outer.bottom - outer.top,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else if (visible && !offscreen_) {
        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
    }
    if (offscreen_) {
        // Hintergrundmodus (core/background.h): außerhalb aller Bildschirme und ohne Fokus gezeigt, nicht erst an
        // der Standardlage (das blitzt). Die Renderer zeichnen weiter, -shot liest das Bild aus dem Renderer.
        SetWindowPos(hwnd_, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, outer.right - outer.left,
                     outer.bottom - outer.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    RECT cr;
    if (GetClientRect(hwnd_, &cr) && cr.right > 0 && cr.bottom > 0) {
        width_ = cr.right;
        height_ = cr.bottom;
    }
    resized_ = false;
}

Window::~Window() {
    if (mouse_clipped_) ClipCursor(nullptr);
    if (hwnd_) DestroyWindow(hwnd_);
}

bool Window::pump_messages() {
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) closed_ = true;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return !closed_;
}

void Window::present(const Image& s) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = s.width;
    bi.bmiHeader.biHeight = -s.height;  // oben nach unten
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(hwnd_);
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, 0, 0, width_, height_, 0, 0, s.width, s.height, s.pixels.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(hwnd_, dc);
}

void Window::place(DWORD style, int x, int y, int w, int h) {
    if (tiled_) return;  // die Kachel bleibt
    if (IsWindowVisible(hwnd_)) style |= WS_VISIBLE;
    SetWindowLongA(hwnd_, GWL_STYLE, LONG(style));
    if (offscreen_) {
        // Hintergrundmodus: Größe des Modus, aber weiter außerhalb aller Bildschirme. Die Zeichenfläche folgt der
        // gewünschten Größe, auch wenn Windows ein übergroßes Fenster begrenzt.
        SetWindowPos(hwnd_, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, w, h,
                     SWP_FRAMECHANGED | SWP_NOACTIVATE);
        RECT fr = {0, 0, 0, 0};
        AdjustWindowRect(&fr, style & ~DWORD(WS_VISIBLE), FALSE);
        const int cw = w - (fr.right - fr.left), ch = h - (fr.bottom - fr.top);
        if (cw > 0 && ch > 0 && (cw != width_ || ch != height_)) {
            width_ = cw;
            height_ = ch;
            resized_ = true;
        }
        return;
    }
    // HWND_NOTOPMOST: Direct3D 9 setzt im exklusiven Modus "immer oben", das muss beim Zurückschalten weg.
    SetWindowPos(hwnd_, HWND_NOTOPMOST, x, y, w, h, SWP_FRAMECHANGED | SWP_NOACTIVATE);
    RECT cr;
    if (GetClientRect(hwnd_, &cr) && cr.right > 0 && cr.bottom > 0 && (cr.right != width_ || cr.bottom != height_)) {
        width_ = cr.right;
        height_ = cr.bottom;
        resized_ = true;
    }
}

void Window::set_windowed(int client_width, int client_height) {
    if (IsIconic(hwnd_) && !background_mode()) ShowWindow(hwnd_, SW_RESTORE);
    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc = {0, 0, client_width, client_height};
    AdjustWindowRect(&rc, style, FALSE);
    const int w = rc.right - rc.left, h = rc.bottom - rc.top;
    const RECT work = monitor_rect(hwnd_, true);
    // Mittig auf der Arbeitsfläche; größer als der Monitor: Titelleiste bleibt oben links erreichbar.
    const int mw = work.right - work.left, mh = work.bottom - work.top;
    const int x = work.left + (w < mw ? (mw - w) / 2 : 0);
    const int y = work.top + (h < mh ? (mh - h) / 2 : 0);
    place(style, x, y, w, h);
}

void Window::set_borderless() {
    if (IsIconic(hwnd_) && !background_mode()) ShowWindow(hwnd_, SW_RESTORE);
    const RECT m = monitor_rect(hwnd_, false);
    place(WS_POPUP, m.left, m.top, m.right - m.left, m.bottom - m.top);
}

void Window::set_popup(int w, int h) {
    if (IsIconic(hwnd_) && !background_mode()) ShowWindow(hwnd_, SW_RESTORE);
    place(WS_POPUP, 0, 0, w, h);
}

void Window::monitor_size(int& w, int& h) const {
    const RECT m = monitor_rect(hwnd_, false);
    w = m.right - m.left;
    h = m.bottom - m.top;
}

// Im Hintergrundmodus ist das Fenster absichtlich minimiert und wird trotzdem gezeichnet.
bool Window::minimized() const {
    return IsIconic(hwnd_) != FALSE && !background_mode();
}

bool mouse_capture_wanted(bool allowed, bool armed, bool foreground, bool minimized, bool background) {
    return allowed && armed && foreground && !minimized && !background;
}

void Window::set_mouse_capture(bool allowed) {
    if (allowed == capture_allowed_) return;
    capture_allowed_ = allowed;
    if (!allowed) capture_armed_ = false;
    update_clip();
}

RECT Window::client_screen_rect() const {
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    POINT tl = {rc.left, rc.top}, br = {rc.right, rc.bottom};
    ClientToScreen(hwnd_, &tl);
    ClientToScreen(hwnd_, &br);
    return RECT{tl.x, tl.y, br.x, br.y};
}

void Window::update_clip() {
    const bool want = !tiled_ && mouse_capture_wanted(capture_allowed_, capture_armed_, GetForegroundWindow() == hwnd_,
                                                      IsIconic(hwnd_) != FALSE, background_mode());
    if (want) {
        const RECT r = client_screen_rect();
        mouse_clipped_ = ClipCursor(&r) != FALSE;
    } else if (mouse_clipped_) {
        ClipCursor(nullptr);
        mouse_clipped_ = false;
    }
}

void Window::disarm_capture() {
    capture_armed_ = false;
    update_clip();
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

LRESULT CALLBACK Window::window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_GETMINMAXINFO) {
        // Kommt schon vor WM_NCCREATE. Ohne Anheben begrenzt Windows Fenster auf die Bildschirmgröße,
        // dann ließe sich 3840x2160 auf einem kleineren Monitor nicht als Fenster aufnehmen.
        auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
        mm->ptMaxTrackSize.x = 16384;
        mm->ptMaxTrackSize.y = 16384;
        return 0;
    }
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (self && self->hwnd_ == hwnd) return self->handle_message(msg, wp, lp);
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// Hintergrundfenster auf den Hauptbildschirm holen (show) oder wieder hinaus. Ohne den Fokus selbst zu nehmen.
void Window::reveal(bool show) {
    revealed_ = show;
    offscreen_ = !show;
    int x = re::kBackgroundPos, y = re::kBackgroundPos;
    RECT area{}, outer{};
    if (show && SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0) && GetWindowRect(hwnd_, &outer)) {
        x = (std::max)(area.left, area.left + (area.right - area.left - (outer.right - outer.left)) / 2);
        y = (std::max)(area.top, area.top + (area.bottom - area.top - (outer.bottom - outer.top)) / 2);
    }
    SetWindowPos(hwnd_, show ? HWND_TOP : HWND_BOTTOM, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

LRESULT Window::handle_message(UINT msg, WPARAM wp, LPARAM lp) {
    // Wer das Hintergrundfenster in der Taskleiste anklickt, will zusehen. Schließen schickt es wieder weg, statt den
    // Lauf abzubrechen.
    const bool clicked = (msg == WM_ACTIVATE && LOWORD(wp) != WA_INACTIVE) ||
                         (msg == WM_SYSCOMMAND && ((wp & 0xFFF0) == SC_MINIMIZE || (wp & 0xFFF0) == SC_RESTORE));
    if (offscreen_ && hwnd_ && clicked) {
        reveal(true);
        return 0;
    }
    if (revealed_ && msg == WM_CLOSE) {
        reveal(false);
        return 0;
    }
    switch (msg) {
        case WM_CLOSE:
            closed_ = true;
            return 0;
        case WM_SIZE:
            if (LOWORD(lp) > 0 && HIWORD(lp) > 0) {
                if (LOWORD(lp) != width_ || HIWORD(lp) != height_) resized_ = true;
                width_ = LOWORD(lp);
                height_ = HIWORD(lp);
            }
            if (mouse_clipped_) update_clip();  // neue Größe oder Lage: Rahmen nachziehen
            return 0;
        case WM_MOVE:
            if (mouse_clipped_) update_clip();
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) disarm_capture();
            break;
        case WM_ENTERSIZEMOVE:  // Fenster ziehen oder Größe ändern: Maus frei, sonst ließe sich der Rahmen nicht
                                // greifen
            disarm_capture();
            break;
        case WM_MOUSEWHEEL:
            wheel_ += GET_WHEEL_DELTA_WPARAM(wp);
            return 0;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            // Alt+Enter (Bit 29: Alt gedrückt, Bit 30: Wiederholung). Nicht an DefWindowProc, sonst Menümodus. Enter
            // gilt dann nicht als gedrückt, sonst löste es im Menü zugleich die gewählte Schaltfläche aus.
            if (msg == WM_SYSKEYDOWN && wp == VK_RETURN && (lp & (1 << 29))) {
                if (!(lp & (1 << 30))) toggle_requested_ = true;
                return 0;
            }
            keys_[wp & 0xff] = true;
            if (!(lp & (1 << 30))) {  // Bit 30: Wiederholung
                if (wp == VK_OEM_PLUS || wp == VK_ADD) ++plus_minus_;
                if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) --plus_minus_;
            }
            if (wp == VK_ESCAPE && escape_closes_) closed_ = true;
            break;
        case WM_SYSCOMMAND:
            // Alt allein hält im Spiel die Gegenstände vorn und darf nicht in den Menümodus führen.
            // Alt+Leertaste (lp = ' ') öffnet weiter das Fenstermenü.
            if ((wp & 0xFFF0) == SC_KEYMENU && lp != ' ') return 0;
            break;
        case WM_SYSCHAR:
            if (wp == VK_RETURN) return 0;  // kein Warnton bei Alt+Enter
            break;
        case WM_CHAR: {
            // Das Fenster ist ein ANSI-Fenster: das Zeichen kommt in der Codepage des Systems und wird nach UTF-8
            // umgesetzt (MultiByteToWideChar und WideCharToMultiByte gibt es auf XP). Steuerzeichen (Eingabe,
            // Rücktaste, Esc) bleiben Tasten.
            const unsigned char c = static_cast<unsigned char>(wp & 0xff);
            if (c < 0x20 || c == 0x7f) return 0;
            const char in = static_cast<char>(c);
            wchar_t w[2] = {};
            char out[8] = {};
            if (MultiByteToWideChar(CP_ACP, 0, &in, 1, w, 1) == 1) {
                const int n = WideCharToMultiByte(CP_UTF8, 0, w, 1, out, int(sizeof(out)), nullptr, nullptr);
                if (n > 0 && typed_.size() < 256) typed_.append(out, size_t(n));
            }
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP:
            keys_[wp & 0xff] = false;
            break;
        case WM_KILLFOCUS:
            disarm_capture();
            for (bool& k : keys_) k = false;
            mouse_left_ = mouse_right_ = mouse_middle_ = false;
            break;
        case WM_MOUSEMOVE:
            mouse_x_ = GET_X_LPARAM(lp);
            mouse_y_ = GET_Y_LPARAM(lp);
            mouse_seen_ = true;
            return 0;
        case WM_LBUTTONDOWN:
            mouse_left_ = true;
            if (tiled_) {
                // Ein Klick in die Kachel ist gewollt: erst dann nimmt sie den Fokus, für Esc, + und -.
                if (!background_mode()) SetForegroundWindow(hwnd_);
                return 0;
            }
            SetCapture(hwnd_);
            if (capture_allowed_) capture_armed_ = true;
            update_clip();
            return 0;
        case WM_LBUTTONUP:
            mouse_left_ = false;
            ReleaseCapture();
            return 0;
        case WM_RBUTTONDOWN:
            mouse_right_ = true;
            if (capture_allowed_) capture_armed_ = true;
            update_clip();
            return 0;
        case WM_RBUTTONUP:
            mouse_right_ = false;
            return 0;
        case WM_MBUTTONDOWN:
            mouse_middle_ = true;
            return 0;
        case WM_MBUTTONUP:
            mouse_middle_ = false;
            return 0;
        case WM_ERASEBKGND:
            return 1;
        default:
            break;
    }
    return DefWindowProcA(hwnd_, msg, wp, lp);
}

HWND Window::handle() const {
    return hwnd_;
}

void Window::set_title(const char* title) {
    SetWindowTextA(hwnd_, title);
}

void Window::set_system_cursor_hidden(bool hidden) {
    // Klassenzeiger leer: WM_SETCURSOR setzt dann keinen.
    SetClassLongPtrA(hwnd_, GCLP_HCURSOR, hidden ? 0 : LONG_PTR(LoadCursor(nullptr, IDC_ARROW)));
    SetCursor(hidden ? nullptr : LoadCursor(nullptr, IDC_ARROW));
}

void show_error_box(const char* title, const char* text) {
    MessageBoxA(nullptr, text, title, MB_ICONERROR | MB_OK);
}

std::string Window::take_typed() {
    std::string out;
    out.swap(typed_);
    return out;
}

}  // namespace sacred
