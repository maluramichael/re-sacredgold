// Injected into the original Sacred.exe 2.28 (GOG) for oracle runs, never part of the engine (docs/abweichungen.md
// section 5). The runner starts the game on a hidden desktop; this DLL blocks everything that would reach the visible
// screen, the real mouse or the speakers, saves pictures from the game's own back buffer, and calls the game's own
// functions on the game thread. It reads commands, one per line, from the file in ORIG_CMD (appended while running):
//   move <x> <y> | click [<x> <y> [<hold ms>]] | rclick [<x> <y> [<hold ms>]] | key <vk> [<hold ms>] | type <text>
//   down [<x> <y>] | up (hold the left button across other commands) | keydown <vk> | keyup <vk>
//   sleep <ms> | wait <ms> (time of the game while "clock" runs, else as sleep) | shot <name>
//   burst <name> <count> <pause ms> | copy <file in the game> <name in the output> | quit
//   windows | stacks | hero | near <cells> | find <type> | obj <id> | funcs [<filter>] | hp <id> <current> [<max>]
//   run <script function> | tp <cx> <cy> | attack <death function> | walk <x> <y> (world units, ground) | trace <ms>
//   stats <name> (hero and his foe into <name>.txt, now and after every blow; without a name: off)
//   aim <type> (the pointer onto the nearest creature of a type; it and the hero get their health back)
//   ground <name> (items near the hero into <name>.txt) | fight <type> <name> [<kills>] (docs/slice.md)
//   clock <frames per s> | trace <name> <count> <pause ms> (hero into <name>.txt while the next commands run)
// x, y are client pixels. All answers go to ORIG_LOG. Addresses are those of Sacred.exe 2.28 (md5 b35c68aa...).
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <mmsystem.h>
#include <ddraw.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <tlhelp32.h>
#include <intrin.h>
#include <vector>
#include "blend.h"
#include "fight.h"

namespace {

char g_log[MAX_PATH], g_cmd[MAX_PATH], g_out[MAX_PATH];
HWND g_wnd;
POINT g_cursor = {0, 0};
volatile bool g_keys[256];
char g_shot[MAX_PATH];
volatile LONG g_shot_pending, g_request;
char g_line[512];
HANDLE g_handled;

void logf(const char* fmt, ...) {
    char line[1400];
    int s = wsprintfA(line, "%8lu ", GetTickCount());
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnprintf(line + s, sizeof(line) - s - 2, fmt, ap);
    va_end(ap);
    n = n < 0 ? int(sizeof(line)) - 2 : n + s;
    line[n++] = '\n';
    HANDLE f = CreateFileA(g_log, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD done = 0;
    WriteFile(f, line, n, &done, nullptr);
    CloseHandle(f);
}

// ---- blocked and replaced system functions ----

// 5 byte relative jump at the start of the function; the original is never called again.
void block(const char* module, const char* name, void* replacement) {
    HMODULE m = LoadLibraryA(module);
    BYTE* p = m ? reinterpret_cast<BYTE*>(GetProcAddress(m, name)) : nullptr;
    DWORD old = 0;
    if (!p || !VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) {
        logf("hook missing %s!%s", module, name);
        return;
    }
    p[0] = 0xE9;
    *reinterpret_cast<INT32*>(p + 1) = INT32(static_cast<BYTE*>(replacement) - (p + 5));
    VirtualProtect(p, 5, old, &old);
}

POINT client_to_screen(int x, int y) {
    POINT p = {x, y};
    if (g_wnd) ClientToScreen(g_wnd, &p);
    return p;
}
BOOL WINAPI my_GetCursorPos(POINT* p) {
    *p = client_to_screen(g_cursor.x, g_cursor.y);
    return TRUE;
}
BOOL WINAPI my_SetCursorPos(int, int) { return TRUE; }
BOOL WINAPI my_ClipCursor(const RECT*) { return TRUE; }
SHORT WINAPI my_GetAsyncKeyState(int vk) { return SHORT(g_keys[vk & 255] ? 0x8001 : 0); }
SHORT WINAPI my_GetKeyState(int vk) { return SHORT(g_keys[vk & 255] ? 0x8000 : 0); }
HWND g_front;  // the window the game last brought to the front; it waits until Windows names it as the foreground one
HWND WINAPI my_GetForeground() { return g_front ? g_front : g_wnd; }
BOOL WINAPI my_SetForeground(HWND h) {
    g_front = h;
    return TRUE;
}
LONG WINAPI my_Display1(void*, DWORD) { return DISP_CHANGE_SUCCESSFUL; }
LONG WINAPI my_Display2(void*, void*, HWND, DWORD, void*) { return DISP_CHANGE_SUCCESSFUL; }
int WINAPI my_MessageBoxA(HWND, const char* text, const char* caption, UINT) {
    logf("MessageBox: %s: %s", caption ? caption : "", text ? text : "");
    return IDOK;
}
int WINAPI my_MessageBoxW(HWND, const wchar_t* text, const wchar_t*, UINT) {
    logf("MessageBoxW: %ls", text ? text : L"");
    return IDOK;
}
BOOL WINAPI my_MessageBeep(UINT) { return TRUE; }
BOOL WINAPI my_PlaySound(const void*, HMODULE, DWORD) { return TRUE; }
MMRESULT WINAPI my_waveOutOpen(void*, UINT, void*, DWORD_PTR, DWORD_PTR, DWORD) { return MMSYSERR_NODRIVER; }
HRESULT WINAPI my_DirectSoundCreate(void*, void*, void*) { return HRESULT(0x88780078); }  // DSERR_NODRIVER

// The films need an audio renderer or the game drops them: DirectShow gets the null renderer instead of the
// DirectSound one, which takes the sound and throws it away. combase starts with a hot patchable prologue
// (mov edi,edi; push ebp; mov ebp,esp), so the original stays callable through a trampoline.
typedef HRESULT(WINAPI* CoCreateFn)(REFCLSID, IUnknown*, DWORD, REFIID, void**);
CoCreateFn g_coCreate;
HRESULT WINAPI my_CoCreate(REFCLSID clsid, IUnknown* outer, DWORD context, REFIID iid, void** out) {
    static const GUID sound = {0x79376820, 0x07D0, 0x11CF, {0xA2, 0x4D, 0x00, 0x20, 0xAF, 0xD7, 0x97, 0x67}};
    static const GUID null = {0xC1F400A4, 0x3F08, 0x11D3, {0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37}};
    if (IsEqualGUID(clsid, sound)) logf("film sound goes to the null renderer");
    return g_coCreate(IsEqualGUID(clsid, sound) ? null : clsid, outer, context, iid, out);
}
void redirect_film_sound() {
    BYTE* p = reinterpret_cast<BYTE*>(GetProcAddress(LoadLibraryA("combase.dll"), "CoCreateInstance"));
    static const BYTE prologue[5] = {0x8B, 0xFF, 0x55, 0x8B, 0xEC};
    BYTE* t = static_cast<BYTE*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!p || !t || memcmp(p, prologue, 5)) {
        logf("hook missing combase.dll!CoCreateInstance, films will be skipped");
        return;
    }
    memcpy(t, prologue, 5);
    t[5] = 0xE9;
    *reinterpret_cast<INT32*>(t + 6) = INT32((p + 5) - (t + 10));
    g_coCreate = reinterpret_cast<CoCreateFn>(t);
    block("combase.dll", "CoCreateInstance", reinterpret_cast<void*>(my_CoCreate));
}

// ---- pictures from the back buffer the game copies to its primary surface ----

typedef HRESULT(WINAPI* CreateExFn)(GUID*, void**, REFIID, IUnknown*);
typedef HRESULT(STDMETHODCALLTYPE* CreateSurfaceFn)(void*, DDSURFACEDESC2*, IDirectDrawSurface7**, IUnknown*);
typedef HRESULT(STDMETHODCALLTYPE* BltFn)(IDirectDrawSurface7*, RECT*, IDirectDrawSurface7*, RECT*, DWORD, void*);
typedef HRESULT(STDMETHODCALLTYPE* FlipFn)(IDirectDrawSurface7*, IDirectDrawSurface7*, DWORD);
CreateExFn g_createEx;
CreateSurfaceFn g_createSurface;
BltFn g_blt;
FlipFn g_flip;
IDirectDrawSurface7* g_primary;

volatile LONG g_clock;       // "clock": frames per second, 0: the real clock
volatile bool g_draw_frame;  // decided at the start of a frame, so that a picture never shows half a one
bool drawn() { return !g_clock || g_draw_frame; }
void walk_mark(const char* text);

void* swap_slot(void* object, int slot, void* fn) {
    void** table = *reinterpret_cast<void***>(object);
    void* before = table[slot];
    DWORD old = 0;
    if (before != fn && VirtualProtect(&table[slot], sizeof(void*), PAGE_READWRITE, &old)) {
        table[slot] = fn;
        VirtualProtect(&table[slot], sizeof(void*), old, &old);
    }
    return before;
}

void save_picture(IDirectDrawSurface7* s) {
    DDSURFACEDESC2 d = {sizeof(d)};
    HDC dc = nullptr;
    if (!s || FAILED(s->GetSurfaceDesc(&d)) || FAILED(s->GetDC(&dc))) return;
    const int w = int(d.dwWidth), h = int(d.dwHeight);
    BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(nullptr);
    HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(mem, 0, 0, w, h, dc, 0, 0, SRCCOPY);
    GdiFlush();
    s->ReleaseDC(dc);
    FILE* f = fopen(g_shot, "wb");
    if (f) {
        BITMAPFILEHEADER fh = {0x4D42, DWORD(54 + w * h * 4), 0, 0, 54};
        fwrite(&fh, sizeof(fh), 1, f);
        fwrite(&bi.bmiHeader, sizeof(BITMAPINFOHEADER), 1, f);
        fwrite(bits, 4, size_t(w) * h, f);
        fclose(f);
        logf("shot %s %dx%d", g_shot, w, h);
        char mark[MAX_PATH + 8] = "shot ";
        lstrcatA(mark, strrchr(g_shot, '\\') + 1);
        *strrchr(mark, '.') = 0;
        walk_mark(mark);
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

HRESULT STDMETHODCALLTYPE my_Blt(IDirectDrawSurface7* self, RECT* to, IDirectDrawSurface7* src, RECT* from, DWORD fl,
                                 void* fx) {
    // The flag stays set until the file is written: "shot" followed by "quit" must not cut the picture off.
    if (self == g_primary && src && g_shot_pending && drawn()) {
        save_picture(src);
        InterlockedExchange(&g_shot_pending, 0);
    }
    return g_blt(self, to, src, from, fl, fx);
}
HRESULT STDMETHODCALLTYPE my_Flip(IDirectDrawSurface7* self, IDirectDrawSurface7* to, DWORD fl) {
    IDirectDrawSurface7* back = nullptr;
    DDSCAPS2 caps = {DDSCAPS_BACKBUFFER};
    if (g_shot_pending && drawn() && SUCCEEDED(self->GetAttachedSurface(&caps, &back))) {
        save_picture(back);
        InterlockedExchange(&g_shot_pending, 0);
        back->Release();
    }
    return g_flip(self, to, fl);
}
// ---- the software device's two-stage draw (blend.h) ----

typedef HRESULT(STDMETHODCALLTYPE* QueryFn)(void*, REFIID, void**);
typedef HRESULT(STDMETHODCALLTYPE* CreateDeviceFn)(void*, REFCLSID, IDirectDrawSurface7*, void**);
typedef HRESULT(STDMETHODCALLTYPE* DrawIndexedFn)(IDirect3DDevice7*, DWORD, DWORD, void*, DWORD, WORD*, DWORD, DWORD);
QueryFn g_query;
CreateDeviceFn g_createDevice;
DrawIndexedFn g_drawIndexed;
typedef HRESULT(STDMETHODCALLTYPE* DrawFn)(IDirect3DDevice7*, DWORD, DWORD, void*, DWORD, DWORD);
DrawFn g_draw;

// World sprites (point sampled, alpha tested) and the menu frames (point sampled, z = 0) have their texels exactly on
// pixels. There the software RGB device picks other texels than the pictures taken under Wine show: half a pixel up and
// left puts them in place (the chapel stood one pixel off, the menu boxes had seams). The ground (z above 0, no alpha
// test) and the linear filtered text and HUD stay.
std::vector<char> g_moved;
void* nudged(IDirect3DDevice7* dev, DWORD fvf, void* v, DWORD count) {
    DWORD filter = 0, test = 0;
    dev->GetRenderState(D3DRENDERSTATE_ALPHATESTENABLE, &test);
    dev->GetTextureStageState(0, D3DTSS_MAGFILTER, &filter);
    const bool ground = !test && static_cast<float*>(v)[2] != 0;
    if ((fvf & D3DFVF_POSITION_MASK) != D3DFVF_XYZRHW || filter != D3DTFG_POINT || ground) return v;
    const size_t stride = 16 + (fvf & D3DFVF_DIFFUSE ? 4 : 0) + (fvf & D3DFVF_SPECULAR ? 4 : 0) +
                          8 * ((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT);
    g_moved.assign(static_cast<char*>(v), static_cast<char*>(v) + stride * count);
    for (DWORD i = 0; i < count; ++i) {
        float* at = reinterpret_cast<float*>(g_moved.data() + stride * i);
        at[0] -= 0.5f, at[1] -= 0.5f;
    }
    return g_moved.data();
}
// One line of "trace": the hero as the game leaves him at the end of a frame.
struct Sample {
    unsigned frame, searched;
    int x, y, next, points, to_x, to_y;
    float tick;
};
std::vector<Sample> g_samples;
volatile LONG g_tracing;
void sample_hero();
void walk_line();
void hook_device();
void run_request();
// "wait" counts frames. When the last one has begun the game stands until the command thread needs frames again
// (g_go), so that inputs fall into the same frames in every run, however busy the machine is.
volatile LONG g_frames_left;
HANDLE g_waited, g_go;

// "clock": the game's frame timer (0x641520) advances by the same time in every frame, as at its own limit of 60 frames
// a second (0x60EA54), however slow the software device is. Frames without a picture are not drawn.
BOOL WINAPI my_QueryPerformanceCounter(LARGE_INTEGER* out) {
    static LARGE_INTEGER now, frequency;
    const uintptr_t from = reinterpret_cast<uintptr_t>(_ReturnAddress());
    const bool frame = from >= 0x641520 && from < 0x64167B;
    if (frame) {
        hook_device();
        walk_line();
    }
    if (frame && !g_clock) run_request();
    if (!g_clock || !frame) {
        const BOOL ok = QueryPerformanceCounter(out);
        if (!g_clock) now = *out;
        return ok;
    }
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    // The limit waits until at least 1/60 s has passed: a microsecond more, never less.
    sample_hero();
    if (g_frames_left > 0 && InterlockedDecrement(&g_frames_left) == 0) {
        ResetEvent(g_go);
        SetEvent(g_waited);
        WaitForSingleObject(g_go, 5000);
    }
    run_request();
    g_draw_frame = g_shot_pending != 0;
    now.QuadPart += frequency.QuadPart / g_clock + frequency.QuadPart / 1000000;
    *out = now;
    return TRUE;
}
HRESULT STDMETHODCALLTYPE my_Draw(IDirect3DDevice7* self, DWORD prim, DWORD fvf, void* v, DWORD nv, DWORD fl) {
    if (!drawn()) return D3D_OK;
    return g_draw(self, prim, fvf, nudged(self, fvf, v, nv), nv, fl);
}
HRESULT STDMETHODCALLTYPE my_DrawIndexed(IDirect3DDevice7* self, DWORD prim, DWORD fvf, void* v, DWORD nv, WORD* ix,
                                         DWORD ni, DWORD fl) {
    if (!drawn()) return D3D_OK;
    if (blend::draw(self, prim, fvf, v, ix, ni)) return D3D_OK;
    return g_drawIndexed(self, prim, fvf, nudged(self, fvf, v, nv), nv, ix, ni, fl);
}
typedef HRESULT(STDMETHODCALLTYPE* DrawVBFn)(IDirect3DDevice7*, DWORD, IDirect3DVertexBuffer7*, DWORD, DWORD, DWORD);
typedef HRESULT(STDMETHODCALLTYPE* DrawIndexedVBFn)(IDirect3DDevice7*, DWORD, IDirect3DVertexBuffer7*, DWORD, DWORD,
                                                    WORD*, DWORD, DWORD);
DrawVBFn g_drawVB;
DrawIndexedVBFn g_drawIndexedVB;
HRESULT STDMETHODCALLTYPE my_DrawVB(IDirect3DDevice7* self, DWORD prim, IDirect3DVertexBuffer7* vb, DWORD at, DWORD nv,
                                    DWORD fl) {
    return drawn() ? g_drawVB(self, prim, vb, at, nv, fl) : D3D_OK;
}
HRESULT STDMETHODCALLTYPE my_DrawIndexedVB(IDirect3DDevice7* self, DWORD prim, IDirect3DVertexBuffer7* vb, DWORD at,
                                           DWORD nv, WORD* ix, DWORD ni, DWORD fl) {
    return drawn() ? g_drawIndexedVB(self, prim, vb, at, nv, ix, ni, fl) : D3D_OK;
}
// Direct3D writes the draw functions of its device anew while the game runs. Without a new look before every frame the
// hook would be out from then on: white ground transitions, and with "clock" 3 instead of 60 frames per second.
void* g_device;  // the software device
void hook_device() {
    if (!g_device) return;
    void* p = swap_slot(g_device, 25, reinterpret_cast<void*>(my_Draw));
    if (p != reinterpret_cast<void*>(my_Draw)) g_draw = reinterpret_cast<DrawFn>(p);
    void* d = swap_slot(g_device, 26, reinterpret_cast<void*>(my_DrawIndexed));
    if (d != reinterpret_cast<void*>(my_DrawIndexed)) {
        logf("draw functions hooked");
        g_drawIndexed = reinterpret_cast<DrawIndexedFn>(d);
    }
    void* b = swap_slot(g_device, 31, reinterpret_cast<void*>(my_DrawVB));
    if (b != reinterpret_cast<void*>(my_DrawVB)) g_drawVB = reinterpret_cast<DrawVBFn>(b);
    void* i = swap_slot(g_device, 32, reinterpret_cast<void*>(my_DrawIndexedVB));
    if (i != reinterpret_cast<void*>(my_DrawIndexedVB)) g_drawIndexedVB = reinterpret_cast<DrawIndexedVBFn>(i);
}
HRESULT STDMETHODCALLTYPE my_CreateDevice(void* self, REFCLSID id, IDirectDrawSurface7* s, void** out) {
    const HRESULT hr = g_createDevice(self, id, s, out);
    logf("CreateDevice %08lx -> %08lx", id.Data1, hr);
    // Only the software device: a real one draws the two stages itself.
    if (SUCCEEDED(hr)) g_device = IsEqualGUID(id, IID_IDirect3DRGBDevice) ? *out : nullptr;
    hook_device();
    return hr;
}
HRESULT STDMETHODCALLTYPE my_QueryDraw(void* self, REFIID iid, void** out) {
    const HRESULT hr = g_query(self, iid, out);
    if (SUCCEEDED(hr) && IsEqualGUID(iid, IID_IDirect3D7)) {
        void* c = swap_slot(*out, 4, reinterpret_cast<void*>(my_CreateDevice));
        if (c != reinterpret_cast<void*>(my_CreateDevice)) g_createDevice = reinterpret_cast<CreateDeviceFn>(c);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE my_CreateSurface(void* self, DDSURFACEDESC2* d, IDirectDrawSurface7** out, IUnknown* outer) {
    HRESULT hr = g_createSurface(self, d, out, outer);
    if (hr == DDERR_NODIRECTDRAWHW && d && (d->ddsCaps.dwCaps & DDSCAPS_VIDEOMEMORY)) {
        // A desktop nobody sees has no video memory for the primary: the same surface in system memory.
        DDSURFACEDESC2 system = *d;
        system.ddsCaps.dwCaps = (system.ddsCaps.dwCaps & ~DDSCAPS_VIDEOMEMORY) | DDSCAPS_SYSTEMMEMORY;
        hr = g_createSurface(self, &system, out, outer);
        if (FAILED(hr)) logf("CreateSurface in system memory -> %08lx", hr);
    }
    if (d && (FAILED(hr) || (d->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE)))
        logf("CreateSurface caps=%08lx flags=%08lx %lux%lu -> %08lx", d->ddsCaps.dwCaps, d->dwFlags, d->dwWidth, d->dwHeight, hr);
    if (SUCCEEDED(hr) && d && (d->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE)) {
        g_primary = *out;
        void* b = swap_slot(*out, 5, reinterpret_cast<void*>(my_Blt));
        if (b != reinterpret_cast<void*>(my_Blt)) g_blt = reinterpret_cast<BltFn>(b);
        void* p = swap_slot(*out, 11, reinterpret_cast<void*>(my_Flip));
        if (p != reinterpret_cast<void*>(my_Flip)) g_flip = reinterpret_cast<FlipFn>(p);

    }
    return hr;
}
HRESULT WINAPI my_CreateEx(GUID* guid, void** out, REFIID iid, IUnknown* outer) {
    const HRESULT hr = g_createEx(guid, out, iid, outer);
    logf("DirectDrawCreateEx %08lx", hr);
    if (SUCCEEDED(hr)) {
        void* c = swap_slot(*out, 6, reinterpret_cast<void*>(my_CreateSurface));
        if (c != reinterpret_cast<void*>(my_CreateSurface)) g_createSurface = reinterpret_cast<CreateSurfaceFn>(c);
        void* q = swap_slot(*out, 0, reinterpret_cast<void*>(my_QueryDraw));
        if (q != reinterpret_cast<void*>(my_QueryDraw)) g_query = reinterpret_cast<QueryFn>(q);
    }
    return hr;
}

// The exe's import table entry of module!name, replaced by fn; returns the old value.
void* patch_import(const char* module, const char* name, void* fn) {
    BYTE* base = reinterpret_cast<BYTE*>(GetModuleHandleA(nullptr));
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(
        base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; imp->Name; ++imp) {
        if (_stricmp(reinterpret_cast<char*>(base + imp->Name), module)) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            if (strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name, name)) continue;
            void* old = reinterpret_cast<void*>(slots->u1.Function);
            DWORD prot = 0;
            VirtualProtect(&slots->u1.Function, sizeof(void*), PAGE_READWRITE, &prot);
            slots->u1.Function = reinterpret_cast<DWORD_PTR>(fn);
            VirtualProtect(&slots->u1.Function, sizeof(void*), prot, &prot);
            return old;
        }
    }
    logf("import missing %s!%s", module, name);
    return nullptr;
}

// ---- the game's own data and functions (game thread only) ----

typedef bool(__cdecl* RunByNameFn)(const char*, void*, int);
typedef int(__fastcall* TeleportFn)(void*, int, int, int, int, int);  // thiscall, cells

const char* dialog_name(int index) {
    const char* begin = *reinterpret_cast<char**>(kScriptManager + 0x755C);
    const char* end = *reinterpret_cast<char**>(kScriptManager + 0x7560);
    if (index < 0 || index >= (end - begin) / 80) return "";
    return begin + 80 * index + 4;
}

void show(unsigned id) {
    char* o = object(id);
    if (!o) {
        logf("  obj %u: none", id);
        return;
    }
    const int x = rd<int>(o, 0x1C), y = rd<int>(o, 0x20);
    char tail[160] = "";
    if (is_creature(o)) {
        const int dlg = rd<int>(o, 0x245);
        sprintf(tail, " dialog=%d \"%.64s\" hp=%d/%d", dlg, dialog_name(dlg), rd<int>(o, 0x4D8), rd<int>(o, 0x4D4));
    }
    logf("  obj %u type=%u cell=%d,%d floor=%d flags=%08x%s", id, rd<unsigned>(o, 0x10), int(x / 53.6656), int(y / 53.6656),
         int(rd<unsigned char>(o, 0x24)), rd<unsigned>(o, 0x14), tail);
}

void game_command(const char* line) {
    char verb[32] = "", arg[256] = "";
    sscanf(line, "%31s %255[^\r\n]", verb, arg);
    if (!strcmp(verb, "run")) {
        logf("run %s -> %d", arg, int(reinterpret_cast<RunByNameFn>(0x46BF40)(arg, nullptr, 0)));
    } else if (!strcmp(verb, "tp")) {
        int cx = 0, cy = 0;
        sscanf(arg, "%d %d", &cx, &cy);
        char* hero = object(1);
        if (hero) reinterpret_cast<TeleportFn>(0x54D9D0)(hero, 0, cx, cy, 0, 1);
        logf("tp %d %d", cx, cy);
        show(1);
    } else if (!strcmp(verb, "hero")) {
        show(1);
    } else if (!strcmp(verb, "walk")) {
        // The hero's own order to run to a point, as a click leaves it for the walk state (0x4F4770).
        int x = 0, y = 0;
        char* hero = object(1);
        if (hero && sscanf(arg, "%d %d", &x, &y) == 2) {
            memset(hero + 0x154, 0, 0x24);
            *reinterpret_cast<int*>(hero + 0x158) = x;
            *reinterpret_cast<int*>(hero + 0x15C) = y;
            *reinterpret_cast<int*>(hero + 0x1F8) = 2;                 // gait: run
            *reinterpret_cast<unsigned short*>(hero + 0x152) = 0;      // walk state: search a way
            *reinterpret_cast<unsigned short*>(hero + 0x150) = 1;      // action: walk
        }
        show(1);
    } else if (!strcmp(verb, "obj")) {
        show(unsigned(atoi(arg)));
    } else if (!strcmp(verb, "near")) {
        // Creatures within <n> cells of the hero, with the offset in world units (for finding them on screen).
        char* hero = object(1);
        const int cells = atoi(arg);
        for (unsigned id = 2; hero && id < object_count(); ++id) {
            char* o = object(id);
            if (!o || !is_creature(o)) continue;
            const int dx = rd<int>(o, 0x1C) - rd<int>(hero, 0x1C), dy = rd<int>(o, 0x20) - rd<int>(hero, 0x20);
            if (abs(dx) > cells * 54 || abs(dy) > cells * 54 || rd<int>(o, 0x4D4) <= 0) continue;
            logf("  offset %d,%d", dx, dy);
            show(id);
        }
    } else if (!strcmp(verb, "find")) {
        const unsigned type = unsigned(atoi(arg));
        logf("find type %u among %u objects", type, object_count());
        for (unsigned id = 1; id < object_count(); ++id) {
            char* o = object(id);
            if (o && rd<unsigned>(o, 0x10) == type) show(id);
        }
    } else if (!strcmp(verb, "funcs")) {
        // Death, sight, take and use functions bound to objects: {object id, name[64]}.
        const char* p = *reinterpret_cast<char**>(kScriptManager + 0x358);
        const char* end = *reinterpret_cast<char**>(kScriptManager + 0x35C);
        logf("funcs %d entries, filter \"%s\"", int((end - p) / 68), arg);
        for (; p < end; p += 68)
            if (!*arg || strstr(p + 4, arg)) {
                logf("  entry \"%.64s\"", p + 4);
                show(rd<unsigned>(p, 0));
            }
    } else if (!strcmp(verb, "stats")) {
        fight::stats(g_out, arg);
    } else if (!strcmp(verb, "ground")) {
        fight::ground(g_out, arg);
    } else if (!strcmp(verb, "hp")) {
        unsigned id = 0;
        int cur = 0, max = 0;
        const int n = sscanf(arg, "%u %d %d", &id, &cur, &max);
        char* o = object(id);
        if (o && n >= 2) {
            if (n == 3) *reinterpret_cast<int*>(o + 0x4D4) = max;
            *reinterpret_cast<int*>(o + 0x4D8) = cur;
        }
        show(id);
    } else {
        logf("unknown command %s", line);
    }
}

// Between two frames on the thread that moves the world. On the thread of the window a command met Granny's work on the
// next picture now and then, and both waited for each other for ever.
void run_request() {
    if (!InterlockedExchange(&g_request, 0)) return;
    game_command(g_line);
    SetEvent(g_handled);
}

// Where an access violation happened: the module, the address and the stack's return addresses into the exe.
LONG CALLBACK on_crash(EXCEPTION_POINTERS* e) {
    static int logged = 0;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || logged > 3) return EXCEPTION_CONTINUE_SEARCH;
    ++logged;
    const CONTEXT& c = *e->ContextRecord;
    char mod[MAX_PATH] = "?", text[900] = "";
    HMODULE m = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<const char*>(c.Eip), &m))
        GetModuleFileNameA(m, mod, sizeof(mod));
    uint32_t copy[512] = {};
    SIZE_T got = 0;
    ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(c.Esp), copy, sizeof(copy), &got);
    int n = 0;
    for (uint32_t v : copy)
        if (v >= 0x401000 && v < 0x87F000 && n < 800) n += sprintf(text + n, " %x", v);
    logf("access violation at %lx (%s+%lx) address %p, stack:%s", c.Eip, mod, c.Eip - DWORD(m),
         reinterpret_cast<void*>(e->ExceptionRecord->ExceptionInformation[1]), text);
    return EXCEPTION_CONTINUE_SEARCH;
}

// ---- command thread ----

BOOL CALLBACK largest(HWND h, LPARAM out) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    RECT r = {}, best = {};
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    GetClientRect(h, &r);
    HWND* found = reinterpret_cast<HWND*>(out);
    if (*found) GetClientRect(*found, &best);
    if (r.right * r.bottom > best.right * best.bottom) *found = h;
    return TRUE;
}

void press(int button_vk, UINT down, UINT up, DWORD hold = 200);
void game_wait(DWORD ms);

// The creature bound to a script function (its death function), 0 if there is none.
unsigned bound_object(const char* name) {
    const char* p = *reinterpret_cast<char**>(kScriptManager + 0x358);
    const char* end = *reinterpret_cast<char**>(kScriptManager + 0x35C);
    for (; p < end; p += 68)
        if (!strcmp(p + 4, name)) return rd<unsigned>(p, 0);
    return 0;
}

// Kills the creature bound to <name> the way a player does: health 1, then left clicks on it until the game has taken
// the function off the list (its death). The screen position holds for the 1024x768 window: the hero's feet are at
// 525,380, a world unit is 0.9 pixels along (x - y) and 0.45 along (x + y), the body is 35 pixels above the feet.
void attack(const char* name) {
    const unsigned id = bound_object(name);
    char* o = object(id);
    char* hero = object(1);
    if (!o || !hero) {
        logf("attack %s: no such creature", name);
        return;
    }
    logf("attack %s: object %u", name, id);
    for (int i = 0; i < 10 && bound_object(name); ++i) {
        *reinterpret_cast<int*>(o + 0x4D8) = 1;
        const int dx = rd<int>(o, 0x1C) - rd<int>(hero, 0x1C), dy = rd<int>(o, 0x20) - rd<int>(hero, 0x20);
        g_cursor.x = 525 + (dx - dy) * 9 / 10;
        g_cursor.y = 380 + (dx + dy) * 9 / 20 - 35;
        press(VK_LBUTTON, WM_LBUTTONDOWN, WM_LBUTTONUP);
        game_wait(1500);
        logf("  click %ld %ld: health %d, function %s", g_cursor.x, g_cursor.y, rd<int>(o, 0x4D8),
             bound_object(name) ? "still bound" : "ran");
    }
}

void point();
void button(int vk, UINT message, bool down);
void on_game_thread(const char* line);

// Points at the nearest creature of a type, for an order of one single click. Neither of the two dies meanwhile.
void aim(unsigned type) {
    char* hero = object(1);
    const unsigned id = hero ? fight::nearest(type) : 0;
    char* foe = id ? object(id) : nullptr;
    if (!foe) {
        logf("aim: no creature of type %u", type);
        return;
    }
    *reinterpret_cast<int*>(foe + 0x4D8) = rd<int>(foe, 0x4D4);
    *reinterpret_cast<int*>(hero + 0x4D8) = rd<int>(hero, 0x4D4);
    const int dx = rd<int>(foe, 0x1C) - rd<int>(hero, 0x1C), dy = rd<int>(foe, 0x20) - rd<int>(hero, 0x20);
    g_cursor.x = 525 + (dx - dy) * 9 / 10;
    g_cursor.y = 380 + (dx + dy) * 9 / 20 - 35;
    logf("aim: object %u offset %d,%d point %ld %ld", id, dx, dy, g_cursor.x, g_cursor.y);
    point();
}

// Kills <kills> creatures of a type as a player does: the button held on the nearest one until it is dead, on the way
// to one outside the picture held on the ground. Two seconds without a blow (a drop lies under the pointer, he runs
// away): aim and press anew. "stats" and "ground" run along.
void fight_type(unsigned type, const char* name, int kills) {
    char stats[160], ground[160];
    wsprintfA(stats, "stats %s", name);
    wsprintfA(ground, "ground %s", name);
    on_game_thread(stats);
    on_game_thread(ground);
    for (; kills > 0; --kills) {
        char* hero = object(1);
        unsigned id = hero ? fight::nearest(type) : 0;
        if (!id) {
            logf("fight: no creature of type %u", type);
            break;
        }
        char* foe = object(id);
        bool on_foe = false;
        const double start = game_ms();
        double aimed = start;
        while (rd<int>(foe, 0x4D8) > 0 && rd<int>(hero, 0x4D8) > 0 && game_ms() - start < 40000) {
            fight::fresh_hero(hero);
            if (game_ms() - max(aimed, fight::g_last_blow) > 2000) {
                aimed = game_ms();
                if (g_keys[VK_LBUTTON]) button(VK_LBUTTON, WM_LBUTTONUP, false);
                if (const unsigned other = fight::nearest(type)) id = other, foe = object(other);
            }
            const int dx = rd<int>(foe, 0x1C) - rd<int>(hero, 0x1C), dy = rd<int>(foe, 0x20) - rd<int>(hero, 0x20);
            const int x = 525 + (dx - dy) * 9 / 10, y = 380 + (dx + dy) * 9 / 20 - 35;
            const bool visible = x > 80 && x < 940 && y > 60 && y < 600;
            g_cursor.x = max(80, min(x, 940));
            g_cursor.y = max(60, min(y, 600));
            // An order to walk does not become an attack while the button stays down.
            if (visible != on_foe && g_keys[VK_LBUTTON]) button(VK_LBUTTON, WM_LBUTTONUP, false);
            on_foe = visible;
            point();
            game_wait(50);
            if (!g_keys[VK_LBUTTON]) button(VK_LBUTTON, WM_LBUTTONDOWN, true);
        }
        button(VK_LBUTTON, WM_LBUTTONUP, false);
        logf("fight: object %u %s", id, rd<int>(foe, 0x4D8) > 0 ? "given up" : "dead");
        game_wait(1000);
        on_game_thread(ground);
    }
    on_game_thread("stats");
}

BOOL CALLBACK describe(HWND h, LPARAM child) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    char cls[80] = "", text[400] = "";
    GetClassNameA(h, cls, sizeof(cls));
    SendMessageTimeoutA(h, WM_GETTEXT, sizeof(text), LPARAM(text), SMTO_ABORTIFHUNG, 200, nullptr);
    RECT r = {};
    GetClientRect(h, &r);
    logf("  %swindow %p %s \"%s\" visible=%d %ldx%ld", child ? "child " : "", h, cls, text, IsWindowVisible(h), r.right,
         r.bottom);
    if (!child) EnumChildWindows(h, describe, 1);
    return TRUE;
}

// Where every other thread stands: its instruction pointer and the values on its stack that point into the exe's code.
void stacks() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 t = {sizeof(t)};
    for (BOOL ok = Thread32First(snap, &t); ok; ok = Thread32Next(snap, &t)) {
        if (t.th32OwnerProcessID != GetCurrentProcessId() || t.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE h = OpenThread(THREAD_ALL_ACCESS, FALSE, t.th32ThreadID);
        CONTEXT c = {};
        c.ContextFlags = CONTEXT_CONTROL;
        SuspendThread(h);
        uint32_t copy[1024] = {};
        if (GetThreadContext(h, &c)) {
            SIZE_T got = 0;
            ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(c.Esp), copy, sizeof(copy), &got);
        }
        ResumeThread(h);
        CloseHandle(h);
        char text[900] = "";
        int n = 0;
        for (uint32_t v : copy)
            if (v >= 0x401000 && v < 0x87F000 && n < 800) n += sprintf(text + n, " %x", v);
        char mod[MAX_PATH] = "?";
        HMODULE m = nullptr;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<const char*>(c.Eip), &m))
            GetModuleFileNameA(m, mod, sizeof(mod));
        logf("  thread %lu eip=%lx %s:%s", t.th32ThreadID, c.Eip, strrchr(mod, '\\') ? strrchr(mod, '\\') + 1 : mod, text);
    }
    CloseHandle(snap);
}

bool wait_frames(LONG frames) {
    ResetEvent(g_waited);
    InterlockedExchange(&g_frames_left, frames);
    SetEvent(g_go);
    const bool ok = WaitForSingleObject(g_waited, 600000) == WAIT_OBJECT_0;
    if (!ok) logf("the game shows no frames");
    return ok;
}

// Time of the game: with "clock" it runs faster or slower than the real one.
void game_wait(DWORD ms) {
    const LONG frames = LONG(ms * g_clock / 1000);
    if (!g_clock)
        Sleep(ms);
    else if (frames > 0)
        wait_frames(frames);
}

// "clock": from here on every frame counts 1/<frames> s. It returns in the frame after a tick of the world (every
// 0.1 s, 0xAD6EFC counts the time since the last one), so that the inputs meet the ticks alike in every run.
void clock(int frames) {
    SetEvent(g_go);
    InterlockedExchange(&g_clock, frames);
    for (int i = 0; i < 30 && frames && wait_frames(1); ++i)
        if (i && *reinterpret_cast<float*>(0xAD6EFC) == 0) break;
}

void point() {
    const WPARAM held = (g_keys[VK_LBUTTON] ? MK_LBUTTON : 0) | (g_keys[VK_RBUTTON] ? MK_RBUTTON : 0);
    PostMessageA(g_wnd, WM_MOUSEMOVE, held, MAKELPARAM(g_cursor.x, g_cursor.y));
}

void button(int vk, UINT message, bool down) {
    g_keys[vk] = down;
    PostMessageA(g_wnd, message, !down ? 0 : vk == VK_LBUTTON ? MK_LBUTTON : MK_RBUTTON,
                 MAKELPARAM(g_cursor.x, g_cursor.y));
}

void press(int button_vk, UINT down, UINT up, DWORD hold) {
    point();
    game_wait(200);
    button(button_vk, down, true);
    game_wait(hold);
    button(button_vk, up, false);
}

void key(int vk, bool down) {
    const LPARAM scan = LPARAM(MapVirtualKeyA(vk, 0)) << 16;
    g_keys[vk] = down;
    PostMessageA(g_wnd, down ? WM_KEYDOWN : WM_KEYUP, vk, scan | (down ? 1 : 0xC0000001));
}

// Shot and copy names may reach into a sibling folder of the output (..\saves\GAME01.PAK): create it.
void make_folder_of(const char* file) {
    char folder[MAX_PATH];
    lstrcpynA(folder, file, sizeof(folder));
    char* cut = strrchr(folder, '\\');
    if (!cut) return;
    *cut = 0;
    CreateDirectoryA(folder, nullptr);
}

// The picture of the next frame the game shows, as <out>/<name>.bmp.
void shot(const char* name) {
    wsprintfA(g_shot, "%s\\%s.png", g_out, name);
    DeleteFileA(g_shot);  // a picture of an earlier run must not stand in for a missing one
    wsprintfA(g_shot, "%s\\%s.bmp", g_out, name);
    make_folder_of(g_shot);
    InterlockedExchange(&g_shot_pending, 1);
    for (int i = 0; i < 300 && g_shot_pending; ++i)
        if (g_clock)
            wait_frames(1);
        else
            Sleep(10);
    if (InterlockedExchange(&g_shot_pending, 0)) logf("no frame for shot %s", name);
}

// Game thread, between two frames (only while "clock" runs).
void sample_hero() {
    const char* hero = g_tracing ? object(1) : nullptr;
    if (!hero) return;
    Sample a;
    a.frame = *reinterpret_cast<unsigned*>(0xCD7A50);
    a.searched = rd<unsigned>(hero, 0x385);  // frame of the last search
    a.x = rd<int>(hero, 0x1C), a.y = rd<int>(hero, 0x20);
    a.next = rd<int>(hero, 0x36D), a.points = rd<int>(hero, 0x371);
    a.to_x = rd<int>(hero, 0x2F5), a.to_y = rd<int>(hero, 0x2F9);
    a.tick = *reinterpret_cast<float*>(0xAD6EFC);  // time since the last tick of the world
    g_samples.push_back(a);
    if (rd<unsigned short>(hero, 0x150) != 1 && g_samples.size() > 60) InterlockedExchange(&g_tracing, 0);
}

// Logs the hero in every frame for <ms>, or until he has arrived. Needs "clock".
void trace(DWORD ms) {
    g_samples.clear();
    InterlockedExchange(&g_tracing, 1);
    SetEvent(g_go);
    for (const DWORD start = GetTickCount(); g_tracing && GetTickCount() - start < ms;) Sleep(10);
    InterlockedExchange(&g_tracing, 0);
    Sleep(500);  // the frame under way
    int turns = 0, cx = 0, cy = 0;
    for (const Sample& a : g_samples) {
        const int nx = int(a.x / 53.6656), ny = int(a.y / 53.6656);
        turns += nx != cx || ny != cy;
        cx = nx, cy = ny;
        logf("  trace %u cell=%d,%d at %d,%d point %d/%d first %d,%d searched %u tick %.5f", a.frame - g_samples[0].frame,
             nx, ny, a.x, a.y, a.next, a.points, int(a.to_x / 53.6656), int(a.to_y / 53.6656),
             a.searched - g_samples[0].frame, a.tick);
    }
    logf("trace end: %u frames, %d cells, %s", unsigned(g_samples.size()), turns, g_samples.empty() ? "no clock" : "");
    show(1);
}

// "trace <name> <count> <pause ms>": the hero in the line format of the engine's trace (app/walk_trace.cpp), one line
// per <pause ms> of the game's time and at most one per frame, written on the game thread between two frames. Lines
// with a # name the inputs and pictures in between.
struct Walk {
    FILE* file = nullptr;
    int left = 0;
    double pause = 0, due = 0;
} g_walk;
SRWLOCK g_walk_lock = SRWLOCK_INIT;

// The point the camera looks at (docs/module-world.md), of the first view of the scene (0x6100D0).
POINT camera() {
    const char* scene = *reinterpret_cast<char**>(0xAD6EF8);
    const char* view = scene ? rd<const char*>(scene, 8) : nullptr;
    if (!view || rd<uintptr_t>(view, 0) != 0x8920F8) return {0, 0};
    return {rd<int>(view, 0x14), rd<int>(view, 0x18)};
}

void walk_line() {
    AcquireSRWLockExclusive(&g_walk_lock);
    const char* h = g_walk.file && game_ms() >= g_walk.due ? object(1) : nullptr;
    if (h) {
        g_walk.due = (g_walk.due ? g_walk.due : game_ms()) + g_walk.pause;
        const POINT cam = camera();
        fprintf(g_walk.file,
                "%.0f 1 p=%d,%d f=%d l=%u a=%d/%d g=%d s=%d t=%d,%d w=%u/%u v=%d m=%d/%d cam=%ld,%ld fr=%u\n",
                game_ms(), rd<int>(h, 0x1C), rd<int>(h, 0x20), rd<uint8_t>(h, 0x24), rd<unsigned>(h, 0x2C),
                rd<uint16_t>(h, 0x150), rd<uint16_t>(h, 0x152), rd<int>(h, 0x1F8), rd<int>(h, 0x64),
                rd<int>(h, 0x158), rd<int>(h, 0x15C), rd<unsigned>(h, 0x36D), rd<unsigned>(h, 0x371),
                rd<int>(h, 0x375), rd<uint8_t>(h, 0x164), rd<uint8_t>(h, 0x175), cam.x, cam.y,
                *reinterpret_cast<unsigned*>(0xCD7A50));
        if (--g_walk.left == 0) {
            fclose(g_walk.file);
            g_walk.file = nullptr;
        }
    }
    ReleaseSRWLockExclusive(&g_walk_lock);
}

void walk_mark(const char* text) {
    AcquireSRWLockExclusive(&g_walk_lock);
    if (g_walk.file) fprintf(g_walk.file, "%.0f # %s\n", game_ms(), text);
    ReleaseSRWLockExclusive(&g_walk_lock);
}

void walk_start(const char* name, int count, int pause) {
    char path[MAX_PATH];
    wsprintfA(path, "%s\\%s.txt", g_out, name);
    make_folder_of(path);
    AcquireSRWLockExclusive(&g_walk_lock);
    if (g_walk.file) fclose(g_walk.file);
    g_walk = Walk();
    g_walk.file = count > 0 ? fopen(path, "w") : nullptr;
    g_walk.left = count;
    g_walk.pause = pause;
    if (!g_walk.file) logf("trace %s: no file", path);
    ReleaseSRWLockExclusive(&g_walk_lock);
}

// Before the game ends: a trace gets all the lines it was asked for.
void walk_finish() {
    for (int i = 0; i < 1200 && g_walk.file; ++i) Sleep(100);
    AcquireSRWLockExclusive(&g_walk_lock);
    if (g_walk.file) {
        logf("trace cut off, %d lines missing", g_walk.left);
        fclose(g_walk.file);
        g_walk.file = nullptr;
    }
    ReleaseSRWLockExclusive(&g_walk_lock);
}

// Runs one of game_command's commands on the game thread, which must not stand after a "wait".
void on_game_thread(const char* line) {
    lstrcpynA(g_line, line, sizeof(g_line));
    ResetEvent(g_handled);
    InterlockedExchange(&g_request, 1);
    SetEvent(g_go);
    if (WaitForSingleObject(g_handled, 20000) != WAIT_OBJECT_0) logf("command not handled");
}

void execute(const char* line) {
    char verb[32] = "", a[128] = "", b[32] = "", c[32] = "";
    const int n = sscanf(line, "%31s %127s %31s %31s", verb, a, b, c);
    if (n < 1 || verb[0] == '#') return;
    logf("> %s", line);
    // A picture is named when it is taken (save_picture).
    if (strcmp(verb, "shot") && strcmp(verb, "burst") && strcmp(verb, "wait") && strcmp(verb, "sleep")) walk_mark(line);
    // These wait for frames themselves or leave only an input behind. Every other command needs a running game.
    static const char* const kInputs[] = {"move",    "click", "rclick", "down", "up",    "key",
                                          "keydown", "keyup", "wait",   "shot", "burst", "trace"};
    bool input = false;
    for (const char* v : kInputs) input |= !strcmp(verb, v);
    if (!input) SetEvent(g_go);
    if (!strcmp(verb, "sleep")) {
        Sleep(DWORD(atoi(a)));
        return;
    }
    if (!strcmp(verb, "wait")) {
        game_wait(DWORD(atoi(a)));
        return;
    }
    if (!strcmp(verb, "quit")) {
        walk_finish();
        ExitProcess(0);
    }
    if (!strcmp(verb, "copy")) {  // e.g. a save game before the next one overwrites it
        char to[MAX_PATH];
        wsprintfA(to, "%s\\%s", g_out, b);
        make_folder_of(to);
        if (!CopyFileA(a, to, FALSE)) logf("copy %s failed, error %lu", a, GetLastError());
        return;
    }
    if (!strcmp(verb, "attack")) {
        attack(a);
        return;
    }
    if (!strcmp(verb, "clock")) {
        clock(atoi(a));
        return;
    }
    if (!strcmp(verb, "trace")) {
        if (n >= 4)
            walk_start(a, atoi(b), atoi(c));
        else
            trace(DWORD(atoi(a)));
        return;
    }
    if (!strcmp(verb, "stacks")) {
        stacks();
        return;
    }
    if (!strcmp(verb, "windows")) {
        EnumWindows(describe, 0);
        return;
    }
    if (!strcmp(verb, "burst")) {  // also before the game has a window: the program start
        for (int i = 0; i < atoi(b); ++i) {
            char name[160];
            wsprintfA(name, "%s-%03d", a, i);
            shot(name);
            game_wait(DWORD(atoi(c)));
        }
        return;
    }
    g_wnd = nullptr;
    EnumWindows(largest, reinterpret_cast<LPARAM>(&g_wnd));  // the game thread's desktop, SetThreadDesktop below
    if (!g_wnd) {
        logf("no window");
        return;
    }
    if (n >= 3 && (!strcmp(verb, "move") || !strcmp(verb, "click") || !strcmp(verb, "rclick") ||
                   !strcmp(verb, "down"))) {
        g_cursor.x = atoi(a);
        g_cursor.y = atoi(b);
    }
    const DWORD hold = c[0] ? DWORD(atoi(c)) : 200;
    if (!strcmp(verb, "move")) {
        point();
    } else if (!strcmp(verb, "down")) {
        // The game takes the point under the mouse from the frame before the press.
        point();
        game_wait(100);
        button(VK_LBUTTON, WM_LBUTTONDOWN, true);
    } else if (!strcmp(verb, "up")) {
        button(VK_LBUTTON, WM_LBUTTONUP, false);
    } else if (!strcmp(verb, "click")) {
        press(VK_LBUTTON, WM_LBUTTONDOWN, WM_LBUTTONUP, hold);
    } else if (!strcmp(verb, "rclick")) {
        press(VK_RBUTTON, WM_RBUTTONDOWN, WM_RBUTTONUP, hold);
    } else if (!strcmp(verb, "key")) {
        key(atoi(a) & 255, true);
        game_wait(n >= 3 ? DWORD(atoi(b)) : 200);
        key(atoi(a) & 255, false);
    } else if (!strcmp(verb, "keydown") || !strcmp(verb, "keyup")) {
        key(atoi(a) & 255, !strcmp(verb, "keydown"));
    } else if (!strcmp(verb, "type")) {
        // Everything after "type ", one character message each.
        for (const char* p = strchr(line, ' '); p && *++p;) {
            PostMessageA(g_wnd, WM_CHAR, static_cast<unsigned char>(*p), 1);
            Sleep(80);
        }
    } else if (!strcmp(verb, "shot")) {
        shot(a);
    } else if (!strcmp(verb, "aim")) {
        aim(unsigned(atoi(a)));
    } else if (!strcmp(verb, "fight")) {
        fight_type(unsigned(atoi(a)), b, c[0] ? atoi(c) : 1);
    } else {
        on_game_thread(line);
    }
}

DWORD WINAPI commands(LPVOID desktop) {
    SetThreadDesktop(static_cast<HDESK>(desktop));
    long done = 0;
    for (;;) {
        SetEvent(g_go);  // no command left
        Sleep(200);
        FILE* f = fopen(g_cmd, "rb");
        if (!f) continue;
        fseek(f, done, SEEK_SET);
        char line[512];
        // Only complete lines: the file grows while the game runs.
        while (fgets(line, sizeof(line), f) && strchr(line, '\n')) {
            done = ftell(f);
            line[strcspn(line, "\r\n")] = 0;
            execute(line);
        }
        fclose(f);
    }
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    GetEnvironmentVariableA("ORIG_LOG", g_log, MAX_PATH);
    GetEnvironmentVariableA("ORIG_CMD", g_cmd, MAX_PATH);
    GetEnvironmentVariableA("ORIG_OUT", g_out, MAX_PATH);
    block("user32.dll", "GetCursorPos", reinterpret_cast<void*>(my_GetCursorPos));
    block("user32.dll", "SetCursorPos", reinterpret_cast<void*>(my_SetCursorPos));
    block("user32.dll", "ClipCursor", reinterpret_cast<void*>(my_ClipCursor));
    block("user32.dll", "GetAsyncKeyState", reinterpret_cast<void*>(my_GetAsyncKeyState));
    block("user32.dll", "GetKeyState", reinterpret_cast<void*>(my_GetKeyState));
    block("user32.dll", "GetForegroundWindow", reinterpret_cast<void*>(my_GetForeground));
    block("user32.dll", "SetForegroundWindow", reinterpret_cast<void*>(my_SetForeground));
    block("user32.dll", "ChangeDisplaySettingsA", reinterpret_cast<void*>(my_Display1));
    block("user32.dll", "ChangeDisplaySettingsW", reinterpret_cast<void*>(my_Display1));
    block("user32.dll", "ChangeDisplaySettingsExA", reinterpret_cast<void*>(my_Display2));
    block("user32.dll", "ChangeDisplaySettingsExW", reinterpret_cast<void*>(my_Display2));
    block("user32.dll", "MessageBoxA", reinterpret_cast<void*>(my_MessageBoxA));
    block("user32.dll", "MessageBoxW", reinterpret_cast<void*>(my_MessageBoxW));
    block("user32.dll", "MessageBeep", reinterpret_cast<void*>(my_MessageBeep));
    block("winmm.dll", "PlaySoundA", reinterpret_cast<void*>(my_PlaySound));
    block("winmm.dll", "PlaySoundW", reinterpret_cast<void*>(my_PlaySound));
    block("winmm.dll", "waveOutOpen", reinterpret_cast<void*>(my_waveOutOpen));
    block("dsound.dll", "DirectSoundCreate", reinterpret_cast<void*>(my_DirectSoundCreate));
    block("dsound.dll", "DirectSoundCreate8", reinterpret_cast<void*>(my_DirectSoundCreate));
    redirect_film_sound();
    g_createEx = reinterpret_cast<CreateExFn>(patch_import("DDRAW.dll", "DirectDrawCreateEx", reinterpret_cast<void*>(my_CreateEx)));
    patch_import("KERNEL32.dll", "QueryPerformanceCounter", reinterpret_cast<void*>(my_QueryPerformanceCounter));
    g_handled = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    g_waited = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    g_go = CreateEventA(nullptr, TRUE, TRUE, nullptr);
    AddVectoredExceptionHandler(1, on_crash);
    CreateThread(nullptr, 0, commands, GetThreadDesktop(GetCurrentThreadId()), 0, nullptr);
    logf("hook loaded");
    return TRUE;
}
