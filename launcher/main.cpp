// re-sacredgold-launcher.exe: Launcher mit Mod-Manager und Anzeige-Einstellungen für die Engine (docs/launcher.md).
//   re-sacredgold-launcher.exe [-data <spielordner>] [-mods <ordner>] [-background]
//                              [-install <mod.zip>] [-select <n>] [-shot <bild.png> [-quit]] [-play]
// Liegt neben re-sacredgold.exe (Setup) bzw. sacred.exe (Entwicklung, .local/bin). Liest und schreibt sacred.ini (Format
// der Engine, engine/ui/settings.h), mods/load_order.txt (launcher_logic.h) und launcher.ini, startet die Engine mit
// -data und -mods. Mit SACRED_BACKGROUND=1 oder -background öffnet sich das Fenster ohne Fokus ganz hinten
// (core/background.h), Rückfragen entfallen, die Engine erbt die Variable.
// Testoptionen: -install installiert eine .zip beim Start und speichert die Ladereihenfolge, -select wählt eine Zeile
// der Mod-Liste, -shot nimmt den Fensterinhalt per PrintWindow als PNG auf (mit -quit danach Ende), -play drückt
// "Play" nach dem Start.
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <vector>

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

// ---------- Zeichenketten ----------

std::wstring widen(const std::string& s, UINT cp) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(cp, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(cp, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}
std::wstring from_utf8(const std::string& s) { return widen(s, CP_UTF8); }  // Texte aus mod.ini
std::wstring from_ansi(const std::string& s) { return widen(s, CP_ACP); }   // Pfade (die Engine nutzt A-Funktionen)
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
    const int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), int(w.size()), nullptr, 0, nullptr, &lossy);
    out->assign(size_t(n), '\0');
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), int(w.size()), &(*out)[0], n, nullptr, &lossy);
    return !lossy;
}

std::wstring trimmed(std::wstring s) {
    while (!s.empty() && (s.back() == L' ' || s.back() == L'"')) s.pop_back();
    while (!s.empty() && (s.front() == L' ' || s.front() == L'"')) s.erase(0, 1);
    return s;
}

std::wstring item_text(HWND dlg, int id) {
    const int n = GetWindowTextLengthW(GetDlgItem(dlg, id));
    std::wstring s(size_t(n) + 1, L'\0');
    GetDlgItemTextW(dlg, id, &s[0], n + 1);
    s.resize(size_t(n));
    return s;
}

// ---------- Zustand ----------

struct Args {
    std::string data, mods, install, shot;
    int select = 0;
    bool quit = false, play = false;
};

struct State {
    Args args;
    std::string exe_dir, mods_dir, config_path, settings_path;
    LauncherConfig config;
    UiSettings settings;
    std::vector<LauncherMod> mods;
    std::string game_dir;        // zuletzt geprüfter Spielordner
    bool game_ok = false;
    bool filling = false;        // ListView wird gefüllt, Änderungsmeldungen nicht auswerten
    bool dirty = false;          // Mods oder Einstellungen geändert, nicht gespeichert
    Image header;                // Emblem aus PAK/loading0.bmp, leer ohne Spielordner
    HFONT title_font = nullptr, sub_font = nullptr;
    HICON icon_big = nullptr, icon_small = nullptr;
    std::vector<std::pair<int, int>> modes;
};
State g;

bool quiet() { return background_mode(); }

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
        StretchDIBits(dc, x, (line.top - h) / 2, w, h, 0, 0, g.header.width, g.header.height, g.header.pixels.data(), &bi,
                      DIB_RGB_COLORS, SRCCOPY);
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
                             from_ansi(RESACRED_VERSION) + L"  \x00b7  mods and display settings";
    TextOutW(dc, x, band.bottom * 3 / 5, sub.c_str(), int(sub.size()));
    EndPaint(dlg, &ps);
}

// Eigenes Icon (app/sacred.ico als Ressource 1, gezeichnet von tools/make-icon.ps1) statt des Icons aus dem
// Sacred.exe des Spielers: man sieht sofort, dass die eigene Engine startet.
void use_own_icon(HWND dlg) {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    HICON big = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                              GetSystemMetrics(SM_CYICON), 0));
    HICON small_icon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    if (big) SendMessageW(dlg, WM_SETICON, ICON_BIG, LPARAM(big));
    if (small_icon) SendMessageW(dlg, WM_SETICON, ICON_SMALL, LPARAM(small_icon));
    g.icon_big = big;
    g.icon_small = small_icon;
}

// ---------- Spielordner ----------

void check_game(HWND dlg) {
    const std::wstring dir = trimmed(item_text(dlg, IDC_GAME));
    std::string ansi;
    const bool ansi_ok = to_ansi(dir, &ansi);
    const setup::GameCheck c = setup::check_game_dir(dir);
    std::wstring status;
    if (dir.empty()) status = L"Choose the folder where Sacred Gold is installed.";
    else if (!ansi_ok) status = L"This folder name contains characters the engine cannot open. Please use another folder.";
    else if (c.state == setup::GameState::Missing) status = L"No Sacred Gold installation in this folder (" + c.missing + L" is missing).";
    else if (c.state == setup::GameState::Known) status = L"Sacred Gold found (" + c.version + L").";
    else status = L"Sacred Gold found, but this version is unknown (tested with GOG 2.28). It may not work.";
    SetDlgItemTextW(dlg, IDC_GAME_STATUS, status.c_str());
    g.game_ok = ansi_ok && c.state != setup::GameState::Missing;
    EnableWindow(GetDlgItem(dlg, IDOK), g.game_ok && !engine_exe().empty());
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

void browse_game(HWND dlg) {
    BROWSEINFOW bi = {};
    bi.hwndOwner = dlg;
    bi.lpszTitle = L"Choose the folder where Sacred Gold is installed";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t path[MAX_PATH];
    if (SHGetPathFromIDListW(pidl, path)) SetDlgItemTextW(dlg, IDC_GAME, path);
    CoTaskMemFree(pidl);
}

// ---------- Mod-Liste ----------

std::wstring status_of(const LauncherMod& m) {
    if (!m.exists) return L"Folder missing";
    if (m.too_new()) return L"Needs engine " + from_utf8(m.min_engine) + L" (this is " + from_ansi(kEngineVersion) + L")";
    if (!m.has_ini) return L"OK (no mod.ini)";
    return L"OK";
}

int selected_index(HWND dlg) {
    return int(SendDlgItemMessageW(dlg, IDC_MODS, LVM_GETNEXTITEM, WPARAM(-1), LVNI_SELECTED));
}

void update_buttons(HWND dlg) {
    const int sel = selected_index(dlg);
    EnableWindow(GetDlgItem(dlg, IDC_UP), sel > 0);
    EnableWindow(GetDlgItem(dlg, IDC_DOWN), sel >= 0 && sel + 1 < int(g.mods.size()));
}

void update_description(HWND dlg) {
    const int sel = selected_index(dlg);
    std::wstring text;
    if (sel >= 0 && sel < int(g.mods.size())) {
        const LauncherMod& m = g.mods[size_t(sel)];
        text = from_utf8(m.name);
        if (!m.version.empty()) text += L" " + from_utf8(m.version);
        if (!m.author.empty()) text += L" by " + from_utf8(m.author);
        text += L"  \x00b7  folder " + from_ansi(m.folder);
        if (!m.min_engine.empty()) text += L"  \x00b7  needs engine " + from_utf8(m.min_engine);
        text += L"\r\n" + (m.description.empty() ? std::wstring(L"(no description)") : from_utf8(m.description));
    } else if (g.mods.empty()) {
        text = L"No mods yet. Install a mod from a .zip file or put mod folders into " + from_ansi(g.mods_dir) + L".";
    }
    SetDlgItemTextW(dlg, IDC_DESC, text.c_str());
}

void update_conflicts(HWND dlg) {
    std::wstring text;
    size_t count = 0;
    for (const LauncherMod& m : g.mods) {
        if (m.active && m.too_new()) {
            text += L"\"" + from_utf8(m.name) + L"\" needs engine " + from_utf8(m.min_engine) +
                    L" and will be skipped by this engine.\r\n";
        }
    }
    std::vector<LauncherConflict> list;
    try {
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
    SetDlgItemTextW(dlg, IDC_CONFLICTS, text.c_str());
    const std::wstring label = count ? L"Conflicts (" + std::to_wstring(count) + L", the mod higher up wins):" : L"Conflicts:";
    SetDlgItemTextW(dlg, IDC_CONFLICT_LABEL, label.c_str());
}

void fill_mods(HWND dlg, int select) {
    HWND lv = GetDlgItem(dlg, IDC_MODS);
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
    update_buttons(dlg);
    update_description(dlg);
    update_conflicts(dlg);
}

void reload_mods(HWND dlg) {
    const int sel = selected_index(dlg);
    g.mods = scan_mods(g.mods_dir);
    fill_mods(dlg, sel < 0 ? 0 : sel);
}

void move_selected(HWND dlg, int delta) {
    const int sel = selected_index(dlg);
    if (sel < 0) return;
    const size_t to = move_mod(g.mods, size_t(sel), delta);
    if (to == size_t(sel)) return;
    g.dirty = true;
    fill_mods(dlg, int(to));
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
        const int answer = ask(dlg, L"The mod folder \"" + from_ansi(r.folder) +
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
    fill_mods(dlg, int(row));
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
        show_error(dlg, L"The path of this file contains characters that cannot be read here. Please move it to another folder.");
        return;
    }
    install_zip(dlg, zip, false);
}

// ---------- Anzeige ----------

struct Choice {
    const wchar_t* label;
    const char* key;
};
const Choice kModes[] = {{L"Window", "windowed"}, {L"Borderless full screen", "borderless"}, {L"Exclusive full screen", "exclusive"}};
const Choice kRenderers[] = {{L"Automatic", "auto"}, {L"Direct3D 9", "d3d9"}, {L"GDI (software)", "gdi"}};
const float kScales[] = {0, 1, 1.5f, 2, 2.5f, 3, 4};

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

std::wstring res_text(int w, int h) { return std::to_wstring(w) + L" x " + std::to_wstring(h); }

std::wstring scale_text(float s) {
    if (s <= 0) return L"Auto (fit)";
    wchar_t buf[32];
    swprintf(buf, 32, L"%gx", double(s));
    return buf;
}

void show_settings(HWND dlg) {
    const UiSettings& s = g.settings;
    HWND res = GetDlgItem(dlg, IDC_RES);
    SendMessageW(res, CB_RESETCONTENT, 0, 0);
    for (const auto& m : g.modes) SendMessageW(res, CB_ADDSTRING, 0, LPARAM(res_text(m.first, m.second).c_str()));
    SetWindowTextW(res, res_text(s.width, s.height).c_str());
    HWND mode = GetDlgItem(dlg, IDC_MODE);
    SendMessageW(mode, CB_RESETCONTENT, 0, 0);
    for (const Choice& c : kModes) SendMessageW(mode, CB_ADDSTRING, 0, LPARAM(c.label));
    SendMessageW(mode, CB_SETCURSEL, WPARAM(s.mode == WindowMode::Borderless ? 1 : s.mode == WindowMode::Exclusive ? 2 : 0), 0);
    HWND rend = GetDlgItem(dlg, IDC_RENDERER);
    SendMessageW(rend, CB_RESETCONTENT, 0, 0);
    int rsel = 0;
    for (int i = 0; i < 3; ++i) {
        SendMessageW(rend, CB_ADDSTRING, 0, LPARAM(kRenderers[i].label));
        if (s.renderer == kRenderers[i].key) rsel = i;
    }
    SendMessageW(rend, CB_SETCURSEL, WPARAM(rsel), 0);
    HWND scale = GetDlgItem(dlg, IDC_SCALE);
    SendMessageW(scale, CB_RESETCONTENT, 0, 0);
    int ssel = -1, n = 0;
    for (float f : kScales) {
        const LRESULT i = SendMessageW(scale, CB_ADDSTRING, 0, LPARAM(scale_text(f).c_str()));
        SendMessageW(scale, CB_SETITEMDATA, WPARAM(i), LPARAM(int(f * 100)));
        if (f == s.ui_scale) ssel = n;
        ++n;
    }
    if (ssel < 0) {  // anderer Wert aus sacred.ini (z. B. 1.25): als eigener Eintrag
        const LRESULT i = SendMessageW(scale, CB_ADDSTRING, 0, LPARAM(scale_text(s.ui_scale).c_str()));
        SendMessageW(scale, CB_SETITEMDATA, WPARAM(i), LPARAM(int(s.ui_scale * 100)));
        ssel = int(i);
    }
    SendMessageW(scale, CB_SETCURSEL, WPARAM(ssel), 0);
    CheckDlgButton(dlg, IDC_INTEGER, s.ui_integer ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_VSYNC, s.vsync ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_SKIP_INTRO, s.skip_intro ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_ORIGINAL, s.original_mode ? BST_CHECKED : BST_UNCHECKED);
    SetDlgItemTextW(dlg, IDC_MASTER, from_ansi(s.master_server).c_str());
    SetDlgItemTextW(dlg, IDC_PLAYER, from_utf8(s.player_name).c_str());
    SetDlgItemInt(dlg, IDC_NETPORT, UINT(s.net_port), FALSE);
}

// Liest die Anzeige aus dem Fenster. false mit Meldung bei ungültiger Auflösung.
bool read_settings(HWND dlg, UiSettings* out) {
    UiSettings s = g.settings;
    std::string res;
    to_ansi(item_text(dlg, IDC_RES), &res);
    if (!parse_resolution(res, &s.width, &s.height)) {
        show_error(dlg, L"The resolution \"" + item_text(dlg, IDC_RES) +
                            L"\" is not valid. Use width x height, for example 1920 x 1080 (320 x 240 up to 16384 x 16384).");
        return false;
    }
    const LRESULT mode = SendDlgItemMessageW(dlg, IDC_MODE, CB_GETCURSEL, 0, 0);
    s.mode = mode == 1 ? WindowMode::Borderless : mode == 2 ? WindowMode::Exclusive : WindowMode::Windowed;
    const LRESULT rend = SendDlgItemMessageW(dlg, IDC_RENDERER, CB_GETCURSEL, 0, 0);
    s.renderer = kRenderers[rend >= 0 && rend < 3 ? rend : 0].key;
    const LRESULT sc = SendDlgItemMessageW(dlg, IDC_SCALE, CB_GETCURSEL, 0, 0);
    if (sc >= 0) s.ui_scale = float(SendDlgItemMessageW(dlg, IDC_SCALE, CB_GETITEMDATA, WPARAM(sc), 0)) / 100.0f;
    s.ui_integer = IsDlgButtonChecked(dlg, IDC_INTEGER) == BST_CHECKED;
    s.vsync = IsDlgButtonChecked(dlg, IDC_VSYNC) == BST_CHECKED;
    s.skip_intro = IsDlgButtonChecked(dlg, IDC_SKIP_INTRO) == BST_CHECKED;
    s.original_mode = IsDlgButtonChecked(dlg, IDC_ORIGINAL) == BST_CHECKED;
    // Mehrspieler: dieselben Regeln wie beim Lesen von sacred.ini (parse_settings übergeht ungültige Werte).
    const std::wstring wm = trimmed(item_text(dlg, IDC_MASTER)), wp = trimmed(item_text(dlg, IDC_PLAYER));
    std::string master, port;
    to_ansi(wm, &master);
    to_ansi(item_text(dlg, IDC_NETPORT), &port);
    const std::string player = narrow_utf8(wp);
    const UiSettings net = parse_settings("master_server = " + master + "\nplayer_name = " + player + "\nnet_port = " + port + "\n",
                                          UiSettings{});
    if (net.master_server != master) {
        show_error(dlg, L"The master server \"" + wm + L"\" is not valid. Use host:port, for example malura.de:26181, or leave it empty.");
        return false;
    }
    if (net.player_name != player) {
        show_error(dlg, L"The player name is too long (at most 24 bytes).");
        return false;
    }
    if (std::to_string(net.net_port) != port) {
        show_error(dlg, L"The port must be a number from 1 to 65535.");
        return false;
    }
    s.master_server = net.master_server;
    s.player_name = net.player_name;
    s.net_port = net.net_port;
    *out = s;
    return true;
}

// ---------- Speichern, Spielen ----------

bool save_all(HWND dlg) {
    UiSettings s;
    if (!read_settings(dlg, &s)) return false;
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
    std::string game;
    to_ansi(trimmed(item_text(dlg, IDC_GAME)), &game);
    // Den Ordner nur merken, wenn er von der Vorgabe abweicht (sonst folgt der Launcher einem neuen Setup).
    if (from_ansi(game) != default_game_dir()) g.config.game_dir = game;
    g.config.close_on_play = IsDlgButtonChecked(dlg, IDC_CLOSE_ON_PLAY) == BST_CHECKED;
    save_launcher_config(g.config_path, g.config);
    g.dirty = false;
    return true;
}

void play(HWND dlg) {
    if (!g.game_ok) return;
    const std::string exe = engine_exe();
    if (exe.empty()) {
        show_error(dlg, L"re-sacredgold.exe was not found next to the launcher. Please reinstall re-sacredgold.");
        return;
    }
    if (!save_all(dlg)) return;
    const std::string cmd = "\"" + exe + "\" " + engine_arguments(g.game_dir, g.mods_dir, g.config.args);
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

void init_list(HWND dlg) {
    HWND lv = GetDlgItem(dlg, IDC_MODS);
    ListView_SetExtendedListViewStyle(lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    struct Col {
        const wchar_t* title;
        int dlu;
    };
    const Col cols[] = {{L"Name", 120}, {L"Version", 34}, {L"Author", 70}, {L"Status", 112}};
    for (int i = 0; i < 4; ++i) {
        RECT c = {0, 0, cols[i].dlu, 0};
        MapDialogRect(dlg, &c);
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
            if (!m.exists || m.too_new()) cd->clrText = RGB(190, 30, 30);
            else if (!m.active) cd->clrText = RGB(120, 120, 120);
        }
        return CDRF_DODEFAULT;
    }
    }
    return CDRF_DODEFAULT;
}

INT_PTR CALLBACK dialog_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_INITDIALOG: {
        SetWindowTextW(dlg, (std::wstring(kTitle) + L" " + from_ansi(RESACRED_VERSION)).c_str());
        use_own_icon(dlg);
        init_list(dlg);
        collect_modes();
        show_settings(dlg);
        CheckDlgButton(dlg, IDC_CLOSE_ON_PLAY, g.config.close_on_play ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemTextW(dlg, IDC_GAME, default_game_dir().c_str());
        KillTimer(dlg, kTimerGameCheck);
        check_game(dlg);
        g.mods = scan_mods(g.mods_dir);
        if (!g.args.install.empty() && install_zip(dlg, g.args.install, true)) {
            std::string err;
            if (save_load_order(g.mods_dir, g.mods, &err)) g.dirty = false;
        }
        fill_mods(dlg, g.args.select);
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
            update_conflicts(dlg);
        } else if (wp == kTimerShot) {
            KillTimer(dlg, kTimerShot);
            const bool ok = save_window_png(dlg, g.args.shot);
            OutputDebugStringA(ok ? "re-sacredgold-launcher: Bild gespeichert\n" : "re-sacredgold-launcher: Bild fehlgeschlagen\n");
            if (g.args.quit) DestroyWindow(dlg);
        } else if (wp == kTimerPlay) {
            KillTimer(dlg, kTimerPlay);
            play(dlg);
        }
        return TRUE;
    case WM_NOTIFY: {
        const NMHDR* nm = reinterpret_cast<const NMHDR*>(lp);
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
                    update_conflicts(dlg);
                }
            }
            if ((lv->uChanged & LVIF_STATE) && ((lv->uNewState ^ lv->uOldState) & LVIS_SELECTED)) {
                update_buttons(dlg);
                update_description(dlg);
            }
        }
        break;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_GAME:
            if (HIWORD(wp) == EN_CHANGE) {
                g.dirty = true;
                SetTimer(dlg, kTimerGameCheck, 400, nullptr);
            }
            return TRUE;
        case IDC_BROWSE: browse_game(dlg); return TRUE;
        case IDC_UP: move_selected(dlg, -1); return TRUE;
        case IDC_DOWN: move_selected(dlg, +1); return TRUE;
        case IDC_INSTALL: pick_zip(dlg); return TRUE;
        case IDC_OPEN: open_mods_folder(dlg); return TRUE;
        case IDC_REFRESH: reload_mods(dlg); return TRUE;
        case IDC_RES:
        case IDC_MODE:
        case IDC_RENDERER:
        case IDC_SCALE:
            if (HIWORD(wp) == CBN_SELCHANGE || HIWORD(wp) == CBN_EDITCHANGE) g.dirty = true;
            return TRUE;
        case IDC_MASTER:
        case IDC_PLAYER:
        case IDC_NETPORT:
            if (HIWORD(wp) == EN_CHANGE) g.dirty = true;
            return TRUE;
        case IDC_INTEGER:
        case IDC_VSYNC:
        case IDC_SKIP_INTRO:
        case IDC_ORIGINAL:
        case IDC_CLOSE_ON_PLAY: g.dirty = true; return TRUE;
        case IDC_SAVE: save_all(dlg); return TRUE;
        case IDOK: play(dlg); return TRUE;
        case IDCANCEL: on_exit(dlg); return TRUE;
        }
        break;
    case WM_CLOSE:
        on_exit(dlg);
        return TRUE;
    case WM_DESTROY:
        PostQuitMessage(0);
        return TRUE;
    }
    return FALSE;
}

Args parse_args() {
    Args a;
    for (int i = 1; i < __argc; ++i) {
        const std::string s = __argv[i];
        const bool more = i + 1 < __argc;
        if (s == "-data" && more) a.data = __argv[++i];
        else if (s == "-mods" && more) a.mods = __argv[++i];
        else if (s == "-install" && more) a.install = __argv[++i];
        else if (s == "-shot" && more) a.shot = __argv[++i];
        else if (s == "-select" && more) a.select = std::atoi(__argv[++i]);
        else if (s == "-quit") a.quit = true;
        else if (s == "-play") a.play = true;
        else if (s == "-background") _putenv("SACRED_BACKGROUND=1");  // core/background.h, auch für die Engine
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
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    g.args = parse_args();
    g.exe_dir = exe_directory();
    g.mods_dir = g.args.mods.empty() ? path_join(g.exe_dir, "mods") : g.args.mods;
    while (g.mods_dir.size() > 3 && (g.mods_dir.back() == '\\' || g.mods_dir.back() == '/')) g.mods_dir.pop_back();
    g.config_path = path_join(g.exe_dir, "launcher.ini");
    g.settings_path = default_settings_path();  // <Ordner der Exe>\sacred.ini, derselbe Ort wie bei der Engine
    load_launcher_config(g.config_path, &g.config);
    load_settings(g.settings_path, &g.settings);

    HWND dlg = CreateDialogParamW(inst, MAKEINTRESOURCEW(IDD_LAUNCHER), nullptr, dialog_proc, 0);
    if (!dlg) return 1;
    if (background_mode()) {
        // Wie platform/window.cpp: ohne Fokus anzeigen und ganz nach hinten, ein Spiel im Vordergrund bleibt ungestört.
        ShowWindow(dlg, SW_SHOWNOACTIVATE);
        SetWindowPos(dlg, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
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
