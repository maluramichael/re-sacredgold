#pragma once
// Grundtypen des Betriebssystems für Fenster, Eingabe, Ton und Dateien. Unter Windows sind es die Win32-Typen
// (windows.h), auf macOS (SDL2 über anvil::sdl, engine/platform/window_sdl.cpp) kleine Gegenstücke mit denselben Namen
// und Werten: RECT und die VK_*-Codes stammen aus re/vk.h (anvil). So bleibt der Code der Ansichten und des Spiels für
// beide Plattformen derselbe; Plattformcode steht nur in window.cpp / window_sdl.cpp, audio_device_dsound.cpp /
// audio_device_sdl.cpp, den *_posix-Teilen von core/file sowie mp3, font und movie_player (docs/macos.md).
#ifdef _WIN32
#include <windows.h>
#else
#include <strings.h>
#include <time.h>

#include <cstdint>

#include "re/vk.h"

using DWORD = uint32_t;
#ifndef __OBJC__  // Objective-C++ (gfx/metal_renderer.mm) brings its own
using BOOL = int;
#endif
using WORD = uint16_t;

using RECT = re::Rect;  // left, top, right, bottom

// Fensterkennung für Ton und Prüfungen. Unter SDL ein SDL_Window*.
using HWND = void*;

// Zeichenvergleich ohne Groß- und Kleinschreibung wie die CRT unter Windows.
inline int _stricmp(const char* a, const char* b) {
    return strcasecmp(a, b);
}
inline int _strnicmp(const char* a, const char* b, size_t n) {
    return strncasecmp(a, b, n);
}

// Wie localtime_s der CRT unter Windows (Zeiger auf das Ergebnis zuerst).
inline int localtime_s(tm* out, const time_t* t) {
    return localtime_r(t, out) ? 0 : 1;
}

// Wie MulDiv der Windows-API: a * b / c, auf ganze Zahlen gerundet (c != 0).
inline int MulDiv(int a, int b, int c) {
    const long long p = static_cast<long long>(a) * b;
    const long long half = c / 2;
    return static_cast<int>((p >= 0 ? p + half : p - half) / c);
}

// Virtual-Key-Codes wie unter Windows: das Spiel indiziert gehaltene Tasten damit (Buchstaben und Ziffern sind ihre
// ASCII-Großbuchstaben). Die Werte kommen aus re/vk.h, anvil bildet die SDL-Tasten darauf ab (re::sdl::vk_from_key).
enum : int {
    VK_BACK = re::kVkBack,
    VK_TAB = re::kVkTab,
    VK_RETURN = re::kVkReturn,
    VK_SHIFT = re::kVkShift,
    VK_CONTROL = re::kVkControl,
    VK_MENU = re::kVkMenu,
    VK_ESCAPE = re::kVkEscape,
    VK_SPACE = re::kVkSpace,
    VK_PRIOR = re::kVkPrior,
    VK_NEXT = re::kVkNext,
    VK_END = re::kVkEnd,
    VK_HOME = re::kVkHome,
    VK_LEFT = re::kVkLeft,
    VK_UP = re::kVkUp,
    VK_RIGHT = re::kVkRight,
    VK_DOWN = re::kVkDown,
    VK_INSERT = re::kVkInsert,
    VK_DELETE = re::kVkDelete,
    VK_F1 = re::kVkF1,
    VK_F2 = re::kVkF2,
    VK_F3 = re::kVkF3,
    VK_F4 = re::kVkF4,
    VK_F5 = re::kVkF5,
    VK_F6 = re::kVkF6,
    VK_F7 = re::kVkF7,
    VK_F8 = re::kVkF8,
    VK_F9 = re::kVkF9,
    VK_F10 = re::kVkF10,
    VK_F11 = re::kVkF11,
    VK_F12 = re::kVkF12,
    VK_ADD = 0x6B,       // Ziffernblock +
    VK_SUBTRACT = 0x6D,  // Ziffernblock -
    VK_OEM_1 = re::kVkOem1,
    VK_OEM_PLUS = re::kVkOemPlus,
    VK_OEM_COMMA = re::kVkOemComma,
    VK_OEM_MINUS = re::kVkOemMinus,
    VK_OEM_PERIOD = re::kVkOemPeriod,
    VK_OEM_2 = re::kVkOem2,
    VK_OEM_3 = re::kVkOem3,
    VK_OEM_4 = re::kVkOem4,
    VK_OEM_5 = re::kVkOem5,
    VK_OEM_6 = re::kVkOem6,
    VK_OEM_7 = re::kVkOem7,
};
#endif
