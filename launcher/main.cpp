// re-sacredgold-launcher.exe: Launcher mit Mod-Manager, allen Einstellungen und Startschaltern der Engine auf Reitern
// (Game, Graphics, Controls, Mods, Developer; docs/launcher.md).
//   re-sacredgold-launcher.exe [-data <spielordner>] [-mods <ordner>] [-background]
//                              [-tab <0..5>] [-install <mod.zip>] [-select <n>] [-shot <bild.png> [-quit]] [-play]
//                              [-dump <datei>]
// Liegt neben re-sacredgold.exe (Setup) bzw. sacred.exe (Entwicklung, .local/bin). Liest und schreibt sacred.ini
// (Format der Engine, engine/ui/settings.h), mods/load_order.txt (launcher_logic.h) und launcher.ini, startet die
// Engine mit -data, -mods und den Entwickler-Schaltern (controls.h). Mit SACRED_BACKGROUND=1 oder -background öffnet
// sich das Fenster ohne Fokus ganz hinten (core/background.h), Rückfragen entfallen, die Engine erbt die Variable.
// Testoptionen: -install installiert eine .zip beim Start und speichert die Ladereihenfolge, -select wählt eine Zeile
// der Mod-Liste, -shot nimmt den Fensterinhalt per PrintWindow als PNG auf (mit -quit danach Ende), -play drückt
// "Play" nach dem Start, -dump speichert wie "Save" und schreibt die Kommandozeile von "Play" in die Datei, ohne das
// Fenster zu zeigen oder die Engine zu starten.
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>
#include <string>
#include <vector>

#include "controls.h"
#include "core/background.h"
#include "core/file.h"
#include "core/image.h"
#include "core/image_file.h"
#include "game_check.h"
#include "launcher_logic.h"
#include "mods/mod_set.h"
#include "resource.h"
#include "ui/bmp.h"
#include "ui/settings.h"

#ifndef RESACRED_VERSION
#define RESACRED_VERSION "dev"
#endif

namespace sacred::launcher {
namespace {

const wchar_t kTitle[] = L"re-sacredgold Launcher";
const wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\re-sacredgold";
constexpr UINT_PTR kTimerGameCheck = 1;
constexpr UINT_PTR kTimerShot = 2;
constexpr UINT_PTR kTimerPlay = 3;
constexpr UINT_PTR kTimerModsDir = 4;

// ---------- Zeichenketten ----------

std::wstring widen(const std::string& s, UINT cp) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(cp, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(cp, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}
std::wstring from_utf8(const std::string& s) {
    return widen(s, CP_UTF8);
}  // Texte aus mod.ini
std::wstring from_ansi(const std::string& s) {
    return widen(s, CP_ACP);
}  // Pfade (die Engine nutzt A-Funktionen)
std::string narrow_utf8(const std::wstring& w) {  // Spielername (die Engine rechnet in UTF-8)
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

// Pfad für die Engine. false, wenn ein Zeichen in der Codepage des Systems fehlt.
bool to_ansi(const std::wstring& w, std::string* out) {
    out->clear();
    if (w.empty()) return true;
    BOOL lossy = FALSE;
    const int n =
        WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), int(w.size()), nullptr, 0, nullptr, &lossy);
    out->assign(size_t(n), '\0');
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), int(w.size()), &(*out)[0], n, nullptr, &lossy);
    return !lossy;
}

std::wstring trimmed(std::wstring s) {
    while (!s.empty() && (s.back() == L' ' || s.back() == L'"')) s.pop_back();
    while (!s.empty() && (s.front() == L' ' || s.front() == L'"')) s.erase(0, 1);
    return s;
}

// ---------- Zustand ----------

constexpr int kTabCount = 7;
constexpr int kTabMods = 3, kTabDeveloper = 4;
const wchar_t* const kTabTitles[kTabCount] = {L"Game",      L"Graphics",  L"Controls", L"Mods",
                                              L"Developer", L"Autopilot", L"Try"};
const int kPageIds[kTabCount] = {IDD_PAGE_GAME,      IDD_PAGE_GRAPHICS,  IDD_PAGE_CONTROLS, IDD_PAGE_MODS,
                                 IDD_PAGE_DEVELOPER, IDD_PAGE_AUTOPILOT, IDD_PAGE_TRY};

struct Args {
    std::string data, mods, install, shot, dump;
    int select = 0, tab = -1;
    bool quit = false, play = false;
};

struct State {
    Args args;
    std::string exe_dir, mods_dir, config_path, settings_path;
    LauncherConfig config;
    UiSettings settings;
    std::vector<LauncherMod> mods;
    std::string game_dir;  // zuletzt geprüfter Spielordner
    bool game_ok = false;
    bool filling = false;  // ListView wird gefüllt, Änderungsmeldungen nicht auswerten
    bool dirty = false;    // Mods oder Einstellungen geändert, nicht gespeichert
    Image header;          // Emblem aus PAK/loading0.bmp, leer ohne Spielordner
    HFONT title_font = nullptr, sub_font = nullptr;
    HICON icon_big = nullptr, icon_small = nullptr;
    std::vector<std::pair<int, int>> modes;
    HWND dlg = nullptr;
    HWND pages[kTabCount] = {};
    std::map<int, std::vector<std::string>> combo_values;  // Werte der Auswahllisten in ihrer Reihenfolge
    std::vector<TryPreset> presets;                        // Reiter Try
};
State g;

bool quiet() {
    return background_mode() || !g.args.dump.empty();
}

// ---------- Bedienelemente ----------

// Element im Rahmen oder auf einem Reiter.
HWND ctl(int id) {
    if (HWND h = GetDlgItem(g.dlg, id)) return h;
    for (HWND page : g.pages)
        if (HWND h = GetDlgItem(page, id)) return h;
    return nullptr;
}
std::wstring text_of(int id) {
    HWND h = ctl(id);
    const int n = GetWindowTextLengthW(h);
    std::wstring s(size_t(n) + 1, L'\0');
    GetWindowTextW(h, &s[0], n + 1);
    s.resize(size_t(n));
    return s;
}
void set_text(int id, const std::wstring& s) {
    SetWindowTextW(ctl(id), s.c_str());
}
bool checked(int id) {
    return SendMessageW(ctl(id), BM_GETCHECK, 0, 0) == BST_CHECKED;
}
void set_checked(int id, bool on) {
    SendMessageW(ctl(id), BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
}

void show_page(int index) {
    if (index < 0 || index >= kTabCount) return;
    SendMessageW(ctl(IDC_TABS), TCM_SETCURSEL, WPARAM(index), 0);
    for (int k = 0; k < kTabCount; ++k) ShowWindow(g.pages[k], k == index ? SW_SHOWNA : SW_HIDE);
}

// Reiter, auf dem ein Element liegt, nach vorn (für Fehlermeldungen).
void show_page_of(int id) {
    for (int k = 0; k < kTabCount; ++k)
        if (GetDlgItem(g.pages[k], id)) show_page(k);
}

// Rückfrage; im Hintergrundmodus gilt def ohne Fenster (eine MessageBox nähme den Fokus).
int ask(HWND owner, const std::wstring& text, UINT flags, int def) {
    if (quiet()) return def;
    return MessageBoxW(owner, text.c_str(), kTitle, flags);
}

void show_error(HWND owner, const std::wstring& text) {
    OutputDebugStringW((text + L"\n").c_str());
    if (!quiet()) MessageBoxW(owner, text.c_str(), kTitle, MB_OK | MB_ICONERROR);
}

std::wstring reg_sacred_dir() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return L"";
    wchar_t buf[MAX_PATH] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t), type = 0;
    const LONG r = RegQueryValueExW(key, L"SacredDir", nullptr, &type, reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(key);
    return r == ERROR_SUCCESS && type == REG_SZ ? buf : L"";
}

// Vorgabe für den Spielordner: -data, launcher.ini, Apps-Eintrag des Setups, GOG-Registry, Ordner der Exe,
// ..\game (Entwicklung: .local/bin neben .local/game).
std::wstring default_game_dir() {
    if (!g.args.data.empty()) return from_ansi(g.args.data);
    if (!g.config.game_dir.empty()) return from_ansi(g.config.game_dir);
    std::wstring d = reg_sacred_dir();
    if (!d.empty()) return d;
    d = setup::find_gog_dir();
    if (!d.empty()) return d;
    if (setup::check_game_dir(from_ansi(g.exe_dir)).state != setup::GameState::Missing) return from_ansi(g.exe_dir);
    const std::string dev = path_join(g.exe_dir, "..\\game");
    char full[MAX_PATH] = {};
    if (GetFullPathNameA(dev.c_str(), MAX_PATH, full, nullptr) &&
        setup::check_game_dir(from_ansi(full)).state != setup::GameState::Missing)
        return from_ansi(full);
    return L"";
}

std::string engine_exe() {
    for (const char* name : {"re-sacredgold.exe", "sacred.exe"}) {
        const std::string p = path_join(g.exe_dir, name);
        if (file_exists(p)) return p;
    }
    return std::string();
}

// ---------- Kopf ----------

HFONT make_font(HDC dc, int pt, int weight) {
    LOGFONTW lf = {};
    lf.lfHeight = -MulDiv(pt, GetDeviceCaps(dc, LOGPIXELSY), 72);
    lf.lfWeight = weight;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lstrcpyW(lf.lfFaceName, L"Segoe UI");
    return CreateFontIndirectW(&lf);
}

// Emblem oben rechts im Ladebild loading0.bmp (1024x768, schwarzer Grund): das Rechteck um alle Pixel, die
// heller als ein Schwellwert sind, im Bereich x 740..960, y 20..250. Nichts davon kommt ins Repository.
void load_header_image(const std::string& game_dir) {
    g.header = Image();
    const std::string path = path_join(game_dir, "PAK\\loading0.bmp");
    if (game_dir.empty() || !file_exists(path)) return;
    try {
        const Image full = load_bmp(path);
        if (full.width < 960 || full.height < 250) return;
        int x0 = 960, y0 = 250, x1 = 740, y1 = 20;
        for (int y = 20; y < 250; ++y)
            for (int x = 740; x < 960; ++x) {
                const uint32_t p = full.at(x, y);
                const int lum = int((p >> 16) & 255) + int((p >> 8) & 255) + int(p & 255);
                if (lum > 60) {
                    x0 = (std::min)(x0, x);
                    x1 = (std::max)(x1, x);
                    y0 = (std::min)(y0, y);
                    y1 = (std::max)(y1, y);
                }
            }
        if (x1 <= x0 || y1 <= y0) return;
        x0 = (std::max)(0, x0 - 4), y0 = (std::max)(0, y0 - 4);
        x1 = (std::min)(full.width - 1, x1 + 4), y1 = (std::min)(full.height - 1, y1 + 4);
        Image crop(x1 - x0 + 1, y1 - y0 + 1);
        for (int y = 0; y < crop.height; ++y)
            for (int x = 0; x < crop.width; ++x) crop.at(x, y) = full.at(x0 + x, y0 + y);
        g.header = std::move(crop);
    } catch (const std::exception&) {
        g.header = Image();
    }
}

void paint_header(HWND dlg) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(dlg, &ps);
    RECT band = {0, 0, 440, 44}, client;
    MapDialogRect(dlg, &band);
    GetClientRect(dlg, &client);
    band.right = client.right;
    if (!g.title_font) {
        g.title_font = make_font(dc, 18, FW_BOLD);
        g.sub_font = make_font(dc, 9, FW_NORMAL);
    }
    HBRUSH b = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(dc, &band, b);
    DeleteObject(b);
    RECT line = band;
    line.top = band.bottom - (band.bottom / 22 + 1);
    b = CreateSolidBrush(RGB(176, 136, 56));
    FillRect(dc, &line, b);
    DeleteObject(b);
    int x = band.bottom / 4;
    if (!g.header.empty()) {
        const int h = line.top - band.bottom / 8;
        const int w = g.header.width * h / g.header.height;
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = g.header.width;
        bi.bmiHeader.biHeight = -g.header.height;  // Zeilen von oben
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchDIBits(dc, x, (line.top - h) / 2, w, h, 0, 0, g.header.width, g.header.height, g.header.pixels.data(),
                      &bi, DIB_RGB_COLORS, SRCCOPY);
        x += w + band.bottom / 4;
    }
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g.title_font);
    SetTextColor(dc, RGB(232, 192, 96));
    const wchar_t title[] = L"Sacred Gold";
    TextOutW(dc, x, band.bottom / 8, title, lstrlenW(title));
    SelectObject(dc, g.sub_font);
    SetTextColor(dc, RGB(170, 170, 170));
    const std::wstring sub = L"re-sacredgold engine " + from_ansi(kEngineVersion) + L"  \x00b7  launcher " +
                             from_ansi(RESACRED_VERSION) + L"  \x00b7  settings and mods";
    TextOutW(dc, x, band.bottom * 3 / 5, sub.c_str(), int(sub.size()));
    EndPaint(dlg, &ps);
}

// Eigenes Icon (app/sacred.ico als Ressource 1, gezeichnet von tools/make-icon.ps1) statt des Icons aus dem
// Sacred.exe des Spielers: man sieht sofort, dass die eigene Engine startet.
void use_own_icon(HWND dlg) {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    HICON big = static_cast<HICON>(
        LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    HICON small_icon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    if (big) SendMessageW(dlg, WM_SETICON, ICON_BIG, LPARAM(big));
    if (small_icon) SendMessageW(dlg, WM_SETICON, ICON_SMALL, LPARAM(small_icon));
    g.icon_big = big;
    g.icon_small = small_icon;
}

// ---------- Spielordner ----------

void check_game(HWND dlg) {
    const std::wstring dir = trimmed(text_of(IDC_GAME));
    std::string ansi;
    const bool ansi_ok = to_ansi(dir, &ansi);
    const setup::GameCheck c = setup::check_game_dir(dir);
    std::wstring status;
    if (dir.empty())
        status = L"Choose the folder where Sacred Gold is installed.";
    else if (!ansi_ok)
        status = L"This folder name contains characters the engine cannot open. Please use another folder.";
    else if (c.state == setup::GameState::Missing)
        status = L"No Sacred Gold installation in this folder (" + c.missing + L" is missing).";
    else if (c.state == setup::GameState::Known)
        status = L"Sacred Gold found (" + c.version + L").";
    else
        status = L"Sacred Gold found, but this version is unknown (tested with GOG 2.28). It may not work.";
    set_text(IDC_GAME_STATUS, status);
    g.game_ok = ansi_ok && c.state != setup::GameState::Missing;
    EnableWindow(ctl(IDOK), g.game_ok && !engine_exe().empty());
    if (ansi != g.game_dir) {
        g.game_dir = ansi;
        load_header_image(g.game_ok ? ansi : std::string());
        RECT band = {0, 0, 440, 44};
        MapDialogRect(dlg, &band);
        RECT client;
        GetClientRect(dlg, &client);
        band.right = client.right;
        InvalidateRect(dlg, &band, FALSE);
    }
}

void browse_folder(HWND dlg, int id, const wchar_t* title) {
    BROWSEINFOW bi = {};
    bi.hwndOwner = dlg;
    bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t path[MAX_PATH];
    if (SHGetPathFromIDListW(pidl, path)) set_text(id, path);
    CoTaskMemFree(pidl);
}

// ---------- Mod-Liste ----------

std::wstring status_of(const LauncherMod& m) {
    if (!m.exists) return L"Folder missing";
    if (m.api_too_new()) return from_utf8(m.script_problem());
    if (m.too_new())
        return L"Needs engine " + from_utf8(m.min_engine) + L" (this is " + from_ansi(kEngineVersion) + L")";
    if (!m.has_ini) return L"OK (no mod.ini)";
    // Skript, das nicht laden würde (api fehlt, Pfad ungültig): der Mod nimmt mit seinen Daten teil.
    if (!m.script_problem().empty()) return L"OK, script will not run: " + from_utf8(m.script_problem());
    return m.script.empty() ? L"OK" : L"OK (Lua script)";
}

int selected_index() {
    return int(SendMessageW(ctl(IDC_MODS), LVM_GETNEXTITEM, WPARAM(-1), LVNI_SELECTED));
}

void update_buttons() {
    const int sel = selected_index();
    EnableWindow(ctl(IDC_UP), sel > 0);
    EnableWindow(ctl(IDC_DOWN), sel >= 0 && sel + 1 < int(g.mods.size()));
}

void update_description() {
    const int sel = selected_index();
    std::wstring text;
    if (sel >= 0 && sel < int(g.mods.size())) {
        const LauncherMod& m = g.mods[size_t(sel)];
        text = from_utf8(m.name);
        if (!m.version.empty()) text += L" " + from_utf8(m.version);
        if (!m.author.empty()) text += L" by " + from_utf8(m.author);
        text += L"  \x00b7  folder " + from_ansi(m.folder);
        if (!m.min_engine.empty()) text += L"  \x00b7  needs engine " + from_utf8(m.min_engine);
        if (!m.script.empty())
            text += L"  \x00b7  Lua script " + from_utf8(m.script) + L" (api " + from_utf8(m.api) + L")";
        text += L"\r\n" + (m.description.empty() ? std::wstring(L"(no description)") : from_utf8(m.description));
    } else if (g.mods.empty()) {
        text = L"No mods yet. Install a mod from a .zip file or put mod folders into " + from_ansi(g.mods_dir) + L".";
    }
    set_text(IDC_DESC, text);
}

void update_conflicts() {
    std::wstring text;
    size_t count = 0;
    for (const LauncherMod& m : g.mods) {
        if (m.active && m.too_new()) {
            text += L"\"" + from_utf8(m.name) + L"\" " +
                    (m.api_too_new() ? from_utf8(m.script_problem()) : L"needs engine " + from_utf8(m.min_engine)) +
                    L" and will be skipped by this engine.\r\n";
        } else if (m.active && !m.script_problem().empty()) {
            text += L"\"" + from_utf8(m.name) + L"\": " + from_utf8(m.script_problem()) +
                    L" (the mod's data still loads, its script does not run).\r\n";
        }
    }
    std::vector<LauncherConflict> list;
    try {
        for (const std::string& p : dependency_problems(g.game_dir, g.mods_dir, g.mods)) text += from_utf8(p) + L"\r\n";
        list = find_conflicts(g.game_dir, g.mods_dir, g.mods);
    } catch (const std::exception& e) {
        text += L"Could not check for conflicts: " + from_utf8(e.what()) + L"\r\n";
    }
    for (const LauncherConflict& c : list) {
        text += from_utf8(c.what) + L": \"" + from_utf8(c.winner) + L"\" wins over \"" + from_utf8(c.loser) + L"\"\r\n";
        ++count;
    }
    if (text.empty()) text = L"No conflicts between the active mods.";
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r')) text.pop_back();
    set_text(IDC_CONFLICTS, text);
    const std::wstring label =
        count ? L"Conflicts (" + std::to_wstring(count) + L", the mod higher up wins):" : L"Conflicts:";
    set_text(IDC_CONFLICT_LABEL, label);
}

void fill_mods(int select) {
    HWND lv = ctl(IDC_MODS);
    g.filling = true;
    SendMessageW(lv, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(lv);
    for (size_t i = 0; i < g.mods.size(); ++i) {
        const LauncherMod& m = g.mods[i];
        std::wstring cols[4] = {from_utf8(m.name), from_utf8(m.version), from_utf8(m.author), status_of(m)};
        LVITEMW it = {};
        it.mask = LVIF_TEXT;
        it.iItem = int(i);
        it.pszText = &cols[0][0];
        const int row = int(SendMessageW(lv, LVM_INSERTITEMW, 0, LPARAM(&it)));
        for (int c = 1; c < 4; ++c) {
            LVITEMW sub = {};
            sub.iSubItem = c;
            sub.pszText = cols[c].empty() ? const_cast<wchar_t*>(L"") : &cols[c][0];
            SendMessageW(lv, LVM_SETITEMTEXTW, WPARAM(row), LPARAM(&sub));
        }
        ListView_SetCheckState(lv, row, m.active ? TRUE : FALSE);
    }
    if (select >= int(g.mods.size())) select = int(g.mods.size()) - 1;
    if (select >= 0) {
        ListView_SetItemState(lv, select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(lv, select, FALSE);
    }
    SendMessageW(lv, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lv, nullptr, TRUE);
    g.filling = false;
    update_buttons();
    update_description();
    update_conflicts();
}

void reload_mods() {
    const int sel = selected_index();
    g.mods = scan_mods(g.mods_dir);
    fill_mods(sel < 0 ? 0 : sel);
}

void move_selected(int delta) {
    const int sel = selected_index();
    if (sel < 0) return;
    const size_t to = move_mod(g.mods, size_t(sel), delta);
    if (to == size_t(sel)) return;
    g.dirty = true;
    fill_mods(int(to));
}

void open_mods_folder(HWND dlg) {
    if (!directory_exists(g.mods_dir)) CreateDirectoryA(g.mods_dir.c_str(), nullptr);
    ShellExecuteW(dlg, L"open", from_ansi(g.mods_dir).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// Installiert eine .zip; fragt bei vorhandenem Ordner nach. true, wenn installiert.
bool install_zip(HWND dlg, const std::string& zip, bool overwrite_default) {
    if (!directory_exists(g.mods_dir)) CreateDirectoryA(g.mods_dir.c_str(), nullptr);
    InstallResult r = install_mod_zip(zip, g.mods_dir, false);
    if (!r.ok && r.exists) {
        const int answer = ask(dlg,
                               L"The mod folder \"" + from_ansi(r.folder) +
                                   L"\" already exists.\n\nReplace its files with the ones from the archive?",
                               MB_YESNO | MB_ICONQUESTION, overwrite_default ? IDYES : IDNO);
        if (answer != IDYES) return false;
        r = install_mod_zip(zip, g.mods_dir, true);
    }
    if (!r.ok) {
        show_error(dlg, L"Could not install the mod.\n\n" + from_utf8(r.error));
        return false;
    }
    const size_t row = add_installed(g.mods, g.mods_dir, r.folder);
    g.dirty = true;
    fill_mods(int(row));
    return true;
}

void pick_zip(HWND dlg) {
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = dlg;
    ofn.lpstrFilter = L"ZIP archives (*.zip)\0*.zip\0All files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Install a mod from a .zip file";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&ofn)) return;
    std::string zip;
    if (!to_ansi(file, &zip)) {
        show_error(
            dlg,
            L"The path of this file contains characters that cannot be read here. Please move it to another folder.");
        return;
    }
    install_zip(dlg, zip, false);
}

// ---------- Einstellungen (sacred.ini) ----------

void collect_modes() {
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); ++i) {
        if (dm.dmPelsWidth < 640 || dm.dmPelsHeight < 480 || dm.dmBitsPerPel < 16) continue;
        const std::pair<int, int> m(int(dm.dmPelsWidth), int(dm.dmPelsHeight));
        if (std::find(g.modes.begin(), g.modes.end(), m) == g.modes.end()) g.modes.push_back(m);
    }
    std::sort(g.modes.begin(), g.modes.end());
}

std::wstring res_text(int w, int h) {
    return std::to_wstring(w) + L" x " + std::to_wstring(h);
}

// Füllt eine Auswahlliste; ein Wert, den sie nicht kennt (z. B. ui_scale = 1.25), wird ein eigener Eintrag.
void fill_combo(int id, const std::vector<FieldChoice>& choices, const std::string& value) {
    HWND combo = ctl(id);
    std::vector<std::string>& values = g.combo_values[id];
    values.clear();
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    int sel = -1;
    for (const FieldChoice& c : choices) {
        SendMessageW(combo, CB_ADDSTRING, 0, LPARAM(c.label));
        if (value == c.value) sel = int(values.size());
        values.push_back(c.value);
    }
    if (sel < 0) {
        SendMessageW(combo, CB_ADDSTRING, 0, LPARAM(from_utf8(value).c_str()));
        sel = int(values.size());
        values.push_back(value);
    }
    SendMessageW(combo, CB_SETCURSEL, WPARAM(sel), 0);
}

std::string combo_value(int id) {
    const LRESULT sel = SendMessageW(ctl(id), CB_GETCURSEL, 0, 0);
    const std::vector<std::string>& values = g.combo_values[id];
    return sel >= 0 && size_t(sel) < values.size() ? values[size_t(sel)] : std::string();
}

void show_settings() {
    for (const IniControl& c : ini_controls()) {
        const std::string value = ini_value(g.settings, c.key);
        switch (c.field) {
            case Field::Check:
                set_checked(c.id, value == "1");
                break;
            case Field::Choice:
                fill_combo(c.id, c.choices, value);
                break;
            case Field::Resolution:
                SendMessageW(ctl(c.id), CB_RESETCONTENT, 0, 0);
                for (const auto& mode : g.modes)
                    SendMessageW(ctl(c.id), CB_ADDSTRING, 0, LPARAM(res_text(mode.first, mode.second).c_str()));
                set_text(c.id, res_text(g.settings.width, g.settings.height));
                break;
            default:
                set_text(c.id, from_utf8(value));
                break;
        }
    }
}

// Liest die Einstellungen aus dem Fenster. false mit Meldung, wenn die Engine einen Wert nicht annähme.
bool read_settings(HWND dlg, UiSettings* out) {
    UiSettings s = g.settings;
    for (const IniControl& c : ini_controls()) {
        std::string value;
        switch (c.field) {
            case Field::Check:
                value = checked(c.id) ? "1" : "0";
                break;
            case Field::Choice:
                value = combo_value(c.id);
                break;
            case Field::Resolution: {
                int w = 0, h = 0;
                if (!parse_resolution(narrow_utf8(text_of(c.id)), &w, &h)) {
                    show_page_of(c.id);
                    show_error(dlg, L"The resolution \"" + text_of(c.id) +
                                        L"\" is not valid. Use width x height, for example 1920 x 1080 (320 x 240 up "
                                        L"to 16384 x 16384).");
                    return false;
                }
                value = std::to_string(w) + "x" + std::to_string(h);
                break;
            }
            default:
                value = narrow_utf8(trimmed(text_of(c.id)));
                break;
        }
        // "007" steht in der Datei als "7".
        if (c.field == Field::Number && !value.empty() && value.size() < 9 &&
            value.find_first_not_of("0123456789") == std::string::npos)
            value = std::to_string(std::atoi(value.c_str()));
        if (!set_ini_value(&s, c.key, value)) {
            show_page_of(c.id);
            std::wstring why;
            if (c.field == Field::Number)
                why = L"Use a number from " + std::to_wstring(c.lo) + L" to " + std::to_wstring(c.hi) + L".";
            else if (std::string(c.key) == "master_server")
                why = L"Use host:port, for example games.devnetik.de:26181, or leave it empty.";
            else if (std::string(c.key) == "player_name")
                why = L"At most 24 bytes, without # and ;.";
            show_error(dlg,
                       L"\"" + from_utf8(value) + L"\" is not a valid value for " + from_utf8(c.key) + L". " + why);
            return false;
        }
    }
    *out = s;
    return true;
}

// ---------- Entwickler-Schalter (launcher.ini, Kommandozeile) ----------

// Felder, die den Original-Modus verändern würden, sind in ihm ausgegraut.
void apply_original_state() {
    const bool original = checked(IDC_ORIGINAL);
    for (const SwitchControl& c : switch_controls())
        if (c.changes_original) EnableWindow(ctl(c.id), !original);
    // Im Original-Modus lädt die Engine keine Mods; die Liste bleibt bearbeitbar.
    set_text(IDC_MODS_LABEL, original ? L"Original mode: no mods are loaded (the list can still be edited):"
                                      : L"Checked mods are active, the top one wins:");
}

void show_switches() {
    for (const SwitchControl& c : switch_controls()) {
        const auto it = g.config.switches.find(c.name);
        const std::string value = it == g.config.switches.end() ? std::string() : it->second;
        if (c.field == Field::Check) {
            set_checked(c.id, value == "1");
        } else if (c.field == Field::Choice) {
            std::string known;
            for (const FieldChoice& f : c.choices)
                if (value == f.value) known = value;
            fill_combo(c.id, c.choices, known);
        } else {
            set_text(c.id, from_ansi(value));
        }
    }
    set_text(IDC_DEV_EXTRA, from_ansi(g.config.args));
}

bool read_switches(HWND dlg, LauncherConfig* config) {
    config->switches.clear();
    for (const SwitchControl& c : switch_controls()) {
        std::string raw, value, why;
        bool readable = true;
        if (c.field == Field::Check)
            raw = checked(c.id) ? "1" : "";
        else if (c.field == Field::Choice)
            raw = combo_value(c.id);
        else
            readable = to_ansi(text_of(c.id), &raw);
        if (!readable) why = std::string(c.name) + " contains characters that cannot be passed to the engine.";
        if (!readable || !check_switch_value(c, raw, &value, &why)) {
            show_page_of(c.id);
            show_error(dlg, from_utf8(why));
            return false;
        }
        if (!value.empty()) config->switches[c.name] = value;
    }
    if (!to_ansi(text_of(IDC_DEV_EXTRA), &config->args)) {
        show_page_of(IDC_DEV_EXTRA);
        show_error(dlg, L"\"More switches\" contains characters that cannot be passed to the engine.");
        return false;
    }
    return true;
}

void pick_file(HWND dlg, int id, bool save) {
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = dlg;
    ofn.lpstrFilter =
        save ? L"Bitmap (*.bmp)\0*.bmp\0All files\0*.*\0" : L"Text files (*.txt)\0*.txt\0All files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = save ? L"bmp" : L"txt";
    ofn.Flags =
        OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn)) set_text(id, file);
}

// ---------- Mods-Ordner ----------

std::string mods_dir_from(std::string field) {
    while (field.size() > 3 && (field.back() == '\\' || field.back() == '/')) field.pop_back();
    return field.empty() ? path_join(g.exe_dir, "mods") : field;
}

void check_mods_dir() {
    std::string field;
    if (!to_ansi(trimmed(text_of(IDC_MODS_DIR)), &field)) return;
    const std::string dir = mods_dir_from(field);
    if (dir == g.mods_dir) return;
    g.mods_dir = dir;
    g.mods = scan_mods(g.mods_dir);
    fill_mods(0);
}

// ---------- Speichern, Spielen ----------

bool save_all(HWND dlg) {
    check_mods_dir();
    UiSettings s;
    LauncherConfig config = g.config;
    if (!read_settings(dlg, &s) || !read_switches(dlg, &config)) return false;
    if (!save_settings(g.settings_path, s)) {
        show_error(dlg, L"Could not write " + from_ansi(g.settings_path) + L".");
        return false;
    }
    g.settings = s;
    std::string err;
    if (!save_load_order(g.mods_dir, g.mods, &err)) {
        show_error(dlg, from_utf8(err));
        return false;
    }
    std::string game, mods;
    to_ansi(trimmed(text_of(IDC_GAME)), &game);
    to_ansi(trimmed(text_of(IDC_MODS_DIR)), &mods);
    // Die Ordner nur merken, wenn sie von der Vorgabe bzw. der Kommandozeile abweichen (sonst folgt der Launcher
    // einem neuen Setup).
    if (from_ansi(game) != default_game_dir()) config.game_dir = game;
    if (g.args.mods.empty() || mods != g.args.mods) config.mods_dir = mods;
    config.close_on_play = checked(IDC_CLOSE_ON_PLAY);
    g.config = config;
    if (!save_launcher_config(g.config_path, g.config)) {
        show_error(dlg, L"Could not write " + from_ansi(g.config_path) + L".");
        return false;
    }
    g.dirty = false;
    return true;
}

// Argumente für die Engine nach dem Speichern.
std::string play_arguments() {
    std::string extra = developer_arguments(g.config.switches, g.settings.original_mode);
    if (!g.config.args.empty()) extra += (extra.empty() ? "" : " ") + g.config.args;
    return engine_arguments(g.game_dir, g.mods_dir, extra);
}

// Mit preset: statt der Entwickler-Felder die Schalter der Stelle, dazu die angehakten Cheats.
void play(HWND dlg, const TryPreset* preset = nullptr) {
    if (!g.game_ok) return;
    const std::string exe = engine_exe();
    if (exe.empty()) {
        show_error(dlg, L"re-sacredgold.exe was not found next to the launcher. Please reinstall re-sacredgold.");
        return;
    }
    if (!save_all(dlg)) return;
    std::string args = play_arguments();
    if (preset) {
        std::map<std::string, std::string> cheats;
        for (const auto& kv : g.config.switches)
            if (kv.first.compare(0, 7, "-cheat-") == 0) cheats.insert(kv);
        args = engine_arguments(g.game_dir, g.mods_dir,
                                try_arguments(*preset) + " " + developer_arguments(cheats, g.settings.original_mode));
    }
    const std::string cmd = "\"" + exe + "\" " + args;
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    if (quiet()) {
        // Hintergrundmodus: die Engine erbt SACRED_BACKGROUND und öffnet ihr Fenster selbst hinten.
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_SHOWNOACTIVATE;
    }
    PROCESS_INFORMATION pi = {};
    std::vector<char> line(cmd.begin(), cmd.end());
    line.push_back(0);
    OutputDebugStringA(("re-sacredgold-launcher: " + cmd + "\n").c_str());
    if (!CreateProcessA(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, g.exe_dir.c_str(), &si, &pi)) {
        show_error(dlg, L"Could not start " + from_ansi(exe) + L" (error " + std::to_wstring(GetLastError()) + L").");
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (g.config.close_on_play) DestroyWindow(dlg);
}

void play_preset(HWND dlg) {
    const LRESULT i = SendMessageW(ctl(IDC_TRY_LIST), LB_GETCURSEL, 0, 0);
    if (i >= 0 && size_t(i) < g.presets.size()) play(dlg, &g.presets[size_t(i)]);
}

void fill_presets() {
    const std::string file = path_join(g.exe_dir, "try.txt");
    if (!file_exists(file)) return;  // Installation ohne Entwicklerstellen
    const std::vector<uint8_t> bytes = read_file(file);
    g.presets = parse_try_list(std::string(bytes.begin(), bytes.end()));
    for (const TryPreset& p : g.presets) {
        const std::wstring line = from_utf8(p.name + "   " + p.label);
        SendMessageW(ctl(IDC_TRY_LIST), LB_ADDSTRING, 0, LPARAM(line.c_str()));
    }
    SendMessageW(ctl(IDC_TRY_LIST), LB_SETCURSEL, 0, 0);
}

void on_exit(HWND dlg) {
    if (g.dirty) {
        const int a = ask(dlg, L"Save the changed mods and settings?", MB_YESNOCANCEL | MB_ICONQUESTION, IDNO);
        if (a == IDCANCEL) return;
        if (a == IDYES && !save_all(dlg)) return;
    }
    DestroyWindow(dlg);
}

// ---------- Bild des Fensters ----------

// Fensterinhalt (Client-Bereich) per PrintWindow als PNG, unabhängig davon, ob das Fenster verdeckt ist.
bool save_window_png(HWND hwnd, const std::string& path) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return false;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!bmp || !bits) {
        DeleteDC(mem);
        return false;
    }
    HGDIOBJ old = SelectObject(mem, bmp);
    const BOOL ok = PrintWindow(hwnd, mem, PW_CLIENTONLY);
    GdiFlush();
    Image img(w, h);
    const uint32_t* src = static_cast<const uint32_t*>(bits);
    for (size_t i = 0; i < img.pixels.size(); ++i) img.pixels[i] = src[i] | 0xff000000u;
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    if (!ok) return false;
    try {
        write_file(path, encode_png(img));
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

// ---------- Dialog ----------

void init_list() {
    HWND lv = ctl(IDC_MODS);
    ListView_SetExtendedListViewStyle(lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    struct Col {
        const wchar_t* title;
        int dlu;
    };
    const Col cols[] = {{L"Name", 118}, {L"Version", 34}, {L"Author", 66}, {L"Status", 108}};
    for (int i = 0; i < 4; ++i) {
        RECT c = {0, 0, cols[i].dlu, 0};
        MapDialogRect(g.pages[kTabMods], &c);
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        col.pszText = const_cast<wchar_t*>(cols[i].title);
        col.cx = c.right;
        col.iSubItem = i;
        SendMessageW(lv, LVM_INSERTCOLUMNW, WPARAM(i), LPARAM(&col));
    }
}

LRESULT on_custom_draw(NMLVCUSTOMDRAW* cd) {
    switch (cd->nmcd.dwDrawStage) {
        case CDDS_PREPAINT:
            return CDRF_NOTIFYITEMDRAW;
        case CDDS_ITEMPREPAINT: {
            const size_t i = size_t(cd->nmcd.dwItemSpec);
            if (i < g.mods.size()) {
                const LauncherMod& m = g.mods[i];
                if (!m.exists || m.too_new())
                    cd->clrText = RGB(190, 30, 30);
                else if (!m.active)
                    cd->clrText = RGB(120, 120, 120);
            }
            return CDRF_DODEFAULT;
        }
        default:
            break;
    }
    return CDRF_DODEFAULT;
}

// Reiter reichen alles an den Rahmen weiter, dort steht die ganze Behandlung.
INT_PTR CALLBACK page_proc(HWND page, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND || msg == WM_NOTIFY) {
        SetWindowLongPtrW(page, DWLP_MSGRESULT, SendMessageW(g.dlg, msg, wp, lp));
        return TRUE;
    }
    return FALSE;  // auch WM_INITDIALOG: kein Fokus
}

void create_pages(HWND dlg) {
    HWND tabs = GetDlgItem(dlg, IDC_TABS);
    for (int k = 0; k < kTabCount; ++k) {
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<wchar_t*>(kTabTitles[k]);
        SendMessageW(tabs, TCM_INSERTITEMW, WPARAM(k), LPARAM(&item));
    }
    RECT area;
    GetWindowRect(tabs, &area);
    MapWindowPoints(nullptr, dlg, reinterpret_cast<POINT*>(&area), 2);
    SendMessageW(tabs, TCM_ADJUSTRECT, FALSE, LPARAM(&area));
    // Hintergrund der Reiterseiten (uxtheme.dll ab XP, ohne Themen bleibt das Grau des Dialogs).
    using EnableTexture = HRESULT(WINAPI*)(HWND, DWORD);
    HMODULE theme = LoadLibraryW(L"uxtheme.dll");
    const EnableTexture texture =
        theme ? reinterpret_cast<EnableTexture>(GetProcAddress(theme, "EnableThemeDialogTexture")) : nullptr;
    for (int k = 0; k < kTabCount; ++k) {
        g.pages[k] = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(kPageIds[k]), dlg, page_proc, 0);
        if (texture) texture(g.pages[k], 6 /* ETDT_ENABLETAB */);
        // Über dem Reiterelement, sonst übermalt es die Seite.
        SetWindowPos(g.pages[k], GetWindow(tabs, GW_HWNDPREV), area.left, area.top, area.right - area.left,
                     area.bottom - area.top, SWP_NOACTIVATE);
    }
}

// Änderung an einem Feld, das gespeichert wird?
bool is_stored_field(int id) {
    if (id == IDC_CLOSE_ON_PLAY || id == IDC_DEV_EXTRA) return true;
    for (const IniControl& c : ini_controls())
        if (c.id == id) return true;
    for (const SwitchControl& c : switch_controls())
        if (c.id == id) return true;
    return false;
}

INT_PTR CALLBACK dialog_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_INITDIALOG: {
            g.dlg = dlg;
            SetWindowTextW(dlg, (std::wstring(kTitle) + L" " + from_ansi(RESACRED_VERSION)).c_str());
            use_own_icon(dlg);
            create_pages(dlg);
            init_list();
            collect_modes();
            g.filling = true;
            show_settings();
            show_switches();
            fill_presets();
            set_checked(IDC_CLOSE_ON_PLAY, g.config.close_on_play);
            set_text(IDC_GAME, default_game_dir());
            set_text(IDC_MODS_DIR, from_ansi(g.args.mods.empty() ? g.config.mods_dir : g.args.mods));
            g.filling = false;
            apply_original_state();
            KillTimer(dlg, kTimerGameCheck);
            KillTimer(dlg, kTimerModsDir);
            check_game(dlg);
            g.mods = scan_mods(g.mods_dir);
            if (!g.args.install.empty() && install_zip(dlg, g.args.install, true)) {
                std::string err;
                if (save_load_order(g.mods_dir, g.mods, &err)) g.dirty = false;
            }
            fill_mods(g.args.select);
            const bool mods_wanted = !g.args.install.empty() || g.args.select > 0;
            show_page(g.args.tab >= 0 ? g.args.tab : mods_wanted ? kTabMods : 0);
            g.dirty = false;
            if (!g.args.shot.empty()) SetTimer(dlg, kTimerShot, 800, nullptr);
            if (g.args.play) SetTimer(dlg, kTimerPlay, 500, nullptr);
            // Im Hintergrundmodus kein Fokus: TRUE ließe den Dialog-Manager ein Steuerelement fokussieren.
            return quiet() ? FALSE : TRUE;
        }
        case WM_PAINT:
            paint_header(dlg);
            return TRUE;
        case WM_TIMER:
            if (wp == kTimerGameCheck) {
                KillTimer(dlg, kTimerGameCheck);
                check_game(dlg);
                update_conflicts();
            } else if (wp == kTimerModsDir) {
                KillTimer(dlg, kTimerModsDir);
                check_mods_dir();
            } else if (wp == kTimerShot) {
                KillTimer(dlg, kTimerShot);
                const bool ok = save_window_png(dlg, g.args.shot);
                OutputDebugStringA(ok ? "re-sacredgold-launcher: Bild gespeichert\n"
                                      : "re-sacredgold-launcher: Bild fehlgeschlagen\n");
                if (g.args.quit) DestroyWindow(dlg);
            } else if (wp == kTimerPlay) {
                KillTimer(dlg, kTimerPlay);
                play(dlg);
            }
            return TRUE;
        case WM_NOTIFY: {
            const NMHDR* nm = reinterpret_cast<const NMHDR*>(lp);
            if (nm->idFrom == IDC_TABS && nm->code == TCN_SELCHANGE)
                show_page(int(SendMessageW(nm->hwndFrom, TCM_GETCURSEL, 0, 0)));
            if (nm->idFrom != IDC_MODS) break;
            if (nm->code == NM_CUSTOMDRAW) {
                SetWindowLongPtrW(dlg, DWLP_MSGRESULT, on_custom_draw(reinterpret_cast<NMLVCUSTOMDRAW*>(lp)));
                return TRUE;
            }
            if (nm->code == LVN_ITEMCHANGED && !g.filling) {
                const NMLISTVIEW* lv = reinterpret_cast<const NMLISTVIEW*>(lp);
                if (lv->iItem < 0 || size_t(lv->iItem) >= g.mods.size()) break;
                if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_STATEIMAGEMASK)) {
                    const bool on = ListView_GetCheckState(nm->hwndFrom, lv->iItem) != FALSE;
                    LauncherMod& m = g.mods[size_t(lv->iItem)];
                    if (m.active != on) {
                        m.active = on;
                        g.dirty = true;
                        ListView_RedrawItems(nm->hwndFrom, lv->iItem, lv->iItem);
                        update_conflicts();
                    }
                }
                if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_SELECTED)) {
                    update_buttons();
                    update_description();
                }
            }
            break;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wp), code = HIWORD(wp);
            const bool changed =
                code == BN_CLICKED || code == EN_CHANGE || code == CBN_SELCHANGE || code == CBN_EDITCHANGE;
            if (changed && !g.filling && is_stored_field(id)) {
                g.dirty = true;
                if (id == IDC_ORIGINAL) apply_original_state();
                return TRUE;
            }
            switch (id) {
                case IDC_GAME:
                case IDC_MODS_DIR:
                    if (code == EN_CHANGE && !g.filling) {
                        g.dirty = true;
                        SetTimer(dlg, id == IDC_GAME ? kTimerGameCheck : kTimerModsDir, 400, nullptr);
                    }
                    return TRUE;
                case IDC_BROWSE:
                    browse_folder(dlg, IDC_GAME, L"Choose the folder where Sacred Gold is installed");
                    return TRUE;
                case IDC_MODS_DIR_BROWSE:
                    browse_folder(dlg, IDC_MODS_DIR, L"Choose the mods folder");
                    return TRUE;
                case IDC_DEV_SCRIPT_BROWSE:
                    pick_file(dlg, IDC_DEV_SCRIPT, false);
                    return TRUE;
                case IDC_DEV_SHOT_BROWSE:
                    pick_file(dlg, IDC_DEV_SHOT, true);
                    return TRUE;
                case IDC_TRY_PLAY:
                    play_preset(dlg);
                    return TRUE;
                case IDC_TRY_LIST:
                    if (code == LBN_DBLCLK) play_preset(dlg);
                    return TRUE;
                case IDC_UP:
                    move_selected(-1);
                    return TRUE;
                case IDC_DOWN:
                    move_selected(+1);
                    return TRUE;
                case IDC_INSTALL:
                    pick_zip(dlg);
                    return TRUE;
                case IDC_OPEN:
                    open_mods_folder(dlg);
                    return TRUE;
                case IDC_REFRESH:
                    reload_mods();
                    return TRUE;
                case IDC_SAVE:
                    save_all(dlg);
                    return TRUE;
                case IDOK:
                    play(dlg);
                    return TRUE;
                case IDCANCEL:
                    on_exit(dlg);
                    return TRUE;
                default:
                    break;
            }
            break;
        }
        case WM_CLOSE:
            on_exit(dlg);
            return TRUE;
        case WM_DESTROY:
            PostQuitMessage(0);
            return TRUE;
        default:
            break;
    }
    return FALSE;
}

Args parse_args() {
    Args a;
    for (int i = 1; i < __argc; ++i) {
        const std::string s = __argv[i];
        const bool more = i + 1 < __argc;
        if (s == "-data" && more)
            a.data = __argv[++i];
        else if (s == "-mods" && more)
            a.mods = __argv[++i];
        else if (s == "-install" && more)
            a.install = __argv[++i];
        else if (s == "-shot" && more)
            a.shot = __argv[++i];
        else if (s == "-select" && more)
            a.select = std::atoi(__argv[++i]);
        else if (s == "-tab" && more)
            a.tab = std::atoi(__argv[++i]);
        else if (s == "-dump" && more)
            a.dump = __argv[++i];
        else if (s == "-quit")
            a.quit = true;
        else if (s == "-play")
            a.play = true;
        else if (s == "-background")
            _putenv("SACRED_BACKGROUND=1");  // core/background.h, auch für die Engine
    }
    while (!a.data.empty() && (a.data.back() == '"' || a.data.back() == ' ')) a.data.pop_back();
    return a;
}

}  // namespace
}  // namespace sacred::launcher

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    using namespace sacred;
    using namespace sacred::launcher;
    CoInitialize(nullptr);
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    g.args = parse_args();
    g.exe_dir = exe_directory();
    g.config_path = path_join(g.exe_dir, "launcher.ini");
    g.settings_path = default_settings_path();  // <Ordner der Exe>\sacred.ini, derselbe Ort wie bei der Engine
    load_launcher_config(g.config_path, &g.config);
    load_settings(g.settings_path, &g.settings);
    g.mods_dir = mods_dir_from(g.args.mods.empty() ? g.config.mods_dir : g.args.mods);

    HWND dlg = CreateDialogParamW(inst, MAKEINTRESOURCEW(IDD_LAUNCHER), nullptr, dialog_proc, 0);
    if (!dlg) return 1;
    if (!g.args.dump.empty()) {
        // Prüflauf: wie "Save" und die Argumente von "Play", ohne Fenster auf dem Schirm.
        bool ok = save_all(dlg);
        if (ok) {
            const std::string args = play_arguments();
            try {
                write_file(g.args.dump, std::vector<uint8_t>(args.begin(), args.end()));
            } catch (const std::exception&) {
                ok = false;
            }
        }
        DestroyWindow(dlg);
        CoUninitialize();
        return ok ? 0 : 1;
    }
    if (background_mode()) {
        // Wie platform/window.cpp: ohne Fokus außerhalb aller Bildschirme.
        SetWindowPos(dlg, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        ShowWindow(dlg, SW_SHOW);
    }
    UpdateWindow(dlg);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(dlg, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    if (g.title_font) DeleteObject(g.title_font);
    if (g.sub_font) DeleteObject(g.sub_font);
    CoUninitialize();
    return 0;
}
