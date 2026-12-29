// Direct3D-9-Renderer. d3d9.dll wird erst zur Laufzeit geladen (LoadLibrary/GetProcAddress), die Exe
// importiert sie nicht: fehlt DirectX 9, startet sie trotzdem und fällt auf GDI zurück (renderer.cpp).
// Nur die feste Funktionspipeline (keine Shader, kein D3DX): vortransformierte Ecken (D3DFVF_XYZRHW),
// eine Texturstufe Texel * Eckfarbe. Das kann jede Karte mit DirectX-9-Treiber, auch unter XP.
//
// Geräteverlust: alle Texturen liegen in D3DPOOL_MANAGED, das Auslesebild in D3DPOOL_SYSTEMMEM, nichts in
// D3DPOOL_DEFAULT. Reset braucht deshalb nichts freizugeben, danach werden nur die Zustände neu gesetzt.
#include <d3d9.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "core/image.h"
#include "core/log.h"
#include "gfx/renderer.h"
#include "gfx/viewport.h"
#include "platform/window.h"

namespace sacred {
namespace {

using Direct3DCreate9Fn = IDirect3D9*(WINAPI*)(UINT);

struct D3DVertex {
    float x, y, z, rhw;
    DWORD color;
    float u, v;
};
constexpr DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
// Zwei Texturkoordinatenpaare für draw_triangles_masked (zweite Stufe liest die Maske).
struct D3DVertex2 {
    float x, y, z, rhw;
    DWORD color;
    float u, v, u2, v2;
};
constexpr DWORD kFvf2 = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2;
// Dreiecke je DrawPrimitiveUP; MaxPrimitiveCount ist auf DirectX-9-Karten mindestens 65535.
constexpr size_t kBatchVertices = 3 * 20000;

template <class T>
void release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

const char* hr_name(HRESULT hr) {
    switch (hr) {
        case D3D_OK:
            return "D3D_OK";
        case D3DERR_DEVICELOST:
            return "D3DERR_DEVICELOST";
        case D3DERR_DEVICENOTRESET:
            return "D3DERR_DEVICENOTRESET";
        case D3DERR_INVALIDCALL:
            return "D3DERR_INVALIDCALL";
        case D3DERR_NOTAVAILABLE:
            return "D3DERR_NOTAVAILABLE";
        case D3DERR_OUTOFVIDEOMEMORY:
            return "D3DERR_OUTOFVIDEOMEMORY";
        case D3DERR_DRIVERINTERNALERROR:
            return "D3DERR_DRIVERINTERNALERROR";
        case E_OUTOFMEMORY:
            return "E_OUTOFMEMORY";
        default:
            return "unbekannt";
    }
}

int next_pow2(int v) {
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

// Pixel des Bildspeichers nach 0xFFRRGGBB. 32 Bit (X8R8G8B8/A8R8G8B8) und die 16-Bit-Formate, die ein
// XP-Desktop in 16 Bit Farbtiefe liefert.
uint32_t to_argb(const uint8_t* p, D3DFORMAT f) {
    if (f == D3DFMT_R5G6B5 || f == D3DFMT_X1R5G5B5 || f == D3DFMT_A1R5G5B5) {
        const uint32_t v = uint32_t(p[0]) | (uint32_t(p[1]) << 8);
        uint32_t r, g, b;
        if (f == D3DFMT_R5G6B5) {
            r = (v >> 11) & 31;
            g = (v >> 5) & 63;
            b = v & 31;
            g = (g << 2) | (g >> 4);
        } else {
            r = (v >> 10) & 31;
            g = (v >> 5) & 31;
            b = v & 31;
            g = (g << 3) | (g >> 2);
        }
        r = (r << 3) | (r >> 2);
        b = (b << 3) | (b >> 2);
        return 0xff000000u | (r << 16) | (g << 8) | b;
    }
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v | 0xff000000u;
}

int bytes_per_pixel(D3DFORMAT f) {
    return (f == D3DFMT_R5G6B5 || f == D3DFMT_X1R5G5B5 || f == D3DFMT_A1R5G5B5) ? 2 : 4;
}

class D3D9Renderer final : public Renderer {
public:
    explicit D3D9Renderer(Window& w) : window_(w) {}
    ~D3D9Renderer() override;

    bool init(const DisplaySettings& s, std::string* error);

    const char* name() const override { return "Direct3D 9"; }
    int width() const override { return int(pp_.BackBufferWidth); }
    int height() const override { return int(pp_.BackBufferHeight); }
    const DisplaySettings& display() const override { return display_; }
    bool apply_display(const DisplaySettings& s) override;

    TextureId create_texture(const Image& img, TexelFormat fmt = TexelFormat::Argb8888) override;
    bool update_texture(TextureId id, const Image& img) override;
    void destroy_texture(TextureId id) override;
    bool texture_size(TextureId id, int& w, int& h) const override;

    bool begin_frame(uint32_t clear_color) override;
    void end_frame(Image* capture = nullptr) override;
    bool ready() override;
    void set_clip(const RectI* r) override;
    void set_filter(TextureFilter f) override;
    void draw_sprite(TextureId tex, const RectI& src, const RectF& dst, uint32_t color = 0xffffffffu,
                     BlendMode blend = BlendMode::Alpha) override;
    void draw_triangles(TextureId tex, const Vertex* v, int count, BlendMode blend = BlendMode::Opaque,
                        DepthMode depth = DepthMode::TestWrite) override;
    void present_image(const Image& img) override;
    void set_alpha_test(bool on, uint8_t ref = 0x40) override;
    void set_wrap(bool on) override;
    bool update_texture_region(TextureId id, int x, int y, const Image& img) override;
    void draw_triangles_masked(TextureId tex, TextureId mask, const Vertex2* v, int count,
                               BlendMode blend = BlendMode::Alpha, DepthMode depth = DepthMode::Off) override;
    int max_texture_size() const override { return max_tex_; }
    void set_raster(bool on) override { raster_ = on; }
    bool rasterizes() const override { return raster_; }

private:
    struct Tex {
        IDirect3DTexture9* tex = nullptr;
        int w = 0, h = 0;    // Bildgröße
        int aw = 0, ah = 0;  // angelegte Größe (Zweierpotenz, wenn die Karte es verlangt)
        D3DFORMAT format = D3DFMT_A8R8G8B8;
    };

    Tex* tex(TextureId id);
    const Tex* tex(TextureId id) const;
    TextureId create_blank(int w, int h, TexelFormat fmt);
    bool upload(Tex& t, const Image& src, int sx, int sy);
    void apply_alpha_test();
    void fill_params(const DisplaySettings& s, D3DPRESENT_PARAMETERS& pp, D3DDISPLAYMODE* mode);
    bool choose_mode(int w, int h, D3DDISPLAYMODE& out) const;
    bool reset(D3DPRESENT_PARAMETERS pp);
    void apply_states();
    void apply_clip();
    void batch_state(TextureId tex, BlendMode blend, DepthMode depth);
    void flush();
    bool read_back(Image& out);

    Window& window_;
    HMODULE dll_ = nullptr;
    IDirect3D9* d3d_ = nullptr;
    IDirect3DDevice9* dev_ = nullptr;
    D3DPRESENT_PARAMETERS pp_ = {};
    D3DCAPS9 caps_ = {};
    D3DFORMAT desktop_format_ = D3DFMT_X8R8G8B8;
    DisplaySettings display_;
    std::vector<Tex> textures_;  // Kennung = Index + 1, freie Einträge haben tex == nullptr
    IDirect3DSurface9* readback_ = nullptr;
    bool lost_ = false;
    bool in_frame_ = false;
    bool raster_ = true;
    bool pow2_only_ = false;
    bool square_only_ = false;
    bool has_4444_ = false;
    bool has_scissor_ = false;
    bool has_two_stages_ = false;
    int max_tex_ = 2048;

    std::vector<D3DVertex> batch_;
    std::vector<D3DVertex2> batch2_;  // draw_triangles_masked, belegt statt batch_, wenn batch_masked_
    bool batch_masked_ = false;
    TextureId batch_mask_ = 0;
    bool alpha_on_ = false;
    bool wrap_ = false;
    uint8_t alpha_ref_ = 0x40;
    TextureId batch_tex_ = 0;
    BlendMode batch_blend_ = BlendMode::Alpha;
    DepthMode batch_depth_ = DepthMode::Off;
    TextureFilter filter_ = TextureFilter::Linear;
    RectI clip_;
    bool clip_on_ = false;

    // present_image: Kacheln, falls das Bild größer als die größte Textur ist.
    std::vector<TextureId> tiles_;
    int tiles_w_ = 0, tiles_h_ = 0, tile_size_ = 0;
};

D3D9Renderer::~D3D9Renderer() {
    for (Tex& t : textures_) release(t.tex);
    release(readback_);
    release(dev_);
    release(d3d_);
    if (dll_) FreeLibrary(dll_);
}

bool D3D9Renderer::init(const DisplaySettings& s, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    dll_ = LoadLibraryA("d3d9.dll");
    if (!dll_) return fail("d3d9.dll fehlt");
    // NOLINTNEXTLINE(bugprone-casting-through-void): GetProcAddress liefert FARPROC, der Umweg meidet C4191.
    auto create = reinterpret_cast<Direct3DCreate9Fn>(reinterpret_cast<void*>(GetProcAddress(dll_, "Direct3DCreate9")));
    if (!create) return fail("Direct3DCreate9 fehlt in d3d9.dll");
    d3d_ = create(D3D_SDK_VERSION);
    if (!d3d_) return fail("Direct3DCreate9 gab kein Objekt (DirectX zu alt)");
    if (FAILED(d3d_->GetDeviceCaps(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, &caps_))) return fail("kein HAL-Gerät");

    D3DADAPTER_IDENTIFIER9 id = {};
    d3d_->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id);
    D3DDISPLAYMODE desk = {};
    if (SUCCEEDED(d3d_->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &desk))) desktop_format_ = desk.Format;

    // Texturen mit beliebiger Größe: ohne POW2-Bit frei, mit POW2 und NONPOW2CONDITIONAL unter unseren
    // Bedingungen (Clamp, keine Mipmaps) auch. Sonst auf Zweierpotenzen auffüllen.
    pow2_only_ =
        (caps_.TextureCaps & D3DPTEXTURECAPS_POW2) && !(caps_.TextureCaps & D3DPTEXTURECAPS_NONPOW2CONDITIONAL);
    square_only_ = (caps_.TextureCaps & D3DPTEXTURECAPS_SQUAREONLY) != 0;
    max_tex_ = int((std::min)(caps_.MaxTextureWidth, caps_.MaxTextureHeight));
    if (max_tex_ <= 0) max_tex_ = 256;
    has_4444_ = SUCCEEDED(d3d_->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, desktop_format_, 0,
                                                  D3DRTYPE_TEXTURE, D3DFMT_A4R4G4B4));
    has_scissor_ = (caps_.RasterCaps & D3DPRASTERCAPS_SCISSORTEST) != 0;
    // Zwei Texturen in einem Durchgang (Bodenauflage mit Maske): DirectX-9-Karten können das praktisch alle.
    has_two_stages_ = caps_.MaxSimultaneousTextures >= 2 && caps_.MaxTextureBlendStages >= 2;
    if (!has_two_stages_) log_line("Direct3D 9: nur eine Texturstufe, Masken werden ohne Maske gezeichnet");

    DisplaySettings d = s;
    if (d.mode == WindowMode::Windowed)
        window_.set_windowed(d.width, d.height);
    else if (d.mode == WindowMode::Borderless)
        window_.set_borderless();
    D3DDISPLAYMODE mode = {};
    if (d.mode == WindowMode::Exclusive) {
        if (!choose_mode(d.width, d.height, mode)) return fail("kein Vollbildmodus in X8R8G8B8");
        window_.set_popup(int(mode.Width), int(mode.Height));
    }
    D3DPRESENT_PARAMETERS pp;
    fill_params(d, pp, &mode);

    // FPU_PRESERVE: sonst schaltet D3D9 die FPU auf einfache Genauigkeit, das träfe alle double-Rechnungen.
    DWORD flags = D3DCREATE_FPU_PRESERVE;
    flags |= (caps_.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT) ? D3DCREATE_HARDWARE_VERTEXPROCESSING
                                                              : D3DCREATE_SOFTWARE_VERTEXPROCESSING;
    D3DPRESENT_PARAMETERS tried = pp;
    HRESULT hr = d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window_.handle(), flags, &tried, &dev_);
    if (FAILED(hr) && (flags & D3DCREATE_HARDWARE_VERTEXPROCESSING)) {
        flags = D3DCREATE_FPU_PRESERVE | D3DCREATE_SOFTWARE_VERTEXPROCESSING;
        tried = pp;
        hr = d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window_.handle(), flags, &tried, &dev_);
    }
    if (FAILED(hr)) {
        static char buf[96];
        std::snprintf(buf, sizeof(buf), "CreateDevice: %s (0x%08lx)", hr_name(hr), static_cast<unsigned long>(hr));
        return fail(buf);
    }
    pp_ = tried;
    if (d.mode == WindowMode::Exclusive) {
        d.width = int(pp_.BackBufferWidth);
        d.height = int(pp_.BackBufferHeight);
    } else if (d.mode == WindowMode::Borderless) {
        d.width = window_.width();
        d.height = window_.height();
    }
    display_ = d;
    apply_states();
    log_line("Direct3D 9: %s, Treiber %s, %s %ux%u, Format %d, VSync %s, Texturen bis %d, %s%s", id.Description,
             id.Driver, window_mode_name(d.mode), pp_.BackBufferWidth, pp_.BackBufferHeight, int(pp_.BackBufferFormat),
             d.vsync ? "an" : "aus", max_tex_, pow2_only_ ? "nur Zweierpotenzen" : "beliebige Größen",
             has_4444_ ? ", A4R4G4B4" : "");
    return true;
}

bool D3D9Renderer::choose_mode(int w, int h, D3DDISPLAYMODE& out) const {
    const UINT n = d3d_->GetAdapterModeCount(D3DADAPTER_DEFAULT, D3DFMT_X8R8G8B8);
    bool found = false;
    long best = 0;
    for (UINT i = 0; i < n; ++i) {
        D3DDISPLAYMODE m;
        if (FAILED(d3d_->EnumAdapterModes(D3DADAPTER_DEFAULT, D3DFMT_X8R8G8B8, i, &m))) continue;
        // Nächster Modus nach Größe, bei Gleichstand die höchste Bildwiederholrate.
        const long cost = labs(long(m.Width) - w) + labs(long(m.Height) - h);
        if (!found || cost < best || (cost == best && m.RefreshRate > out.RefreshRate)) {
            out = m;
            best = cost;
            found = true;
        }
    }
    if (found && (int(out.Width) != w || int(out.Height) != h))
        log_line("Direct3D 9: Vollbildmodus %dx%d fehlt, nehme %ux%u", w, h, out.Width, out.Height);
    return found;
}

void D3D9Renderer::fill_params(const DisplaySettings& s, D3DPRESENT_PARAMETERS& pp, D3DDISPLAYMODE* mode) {
    std::memset(&pp, 0, sizeof(pp));
    pp.hDeviceWindow = window_.handle();
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferCount = 1;
    pp.PresentationInterval = s.vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
    if (s.mode == WindowMode::Exclusive && mode && mode->Width) {
        pp.Windowed = FALSE;
        pp.BackBufferFormat = D3DFMT_X8R8G8B8;
        pp.BackBufferWidth = mode->Width;
        pp.BackBufferHeight = mode->Height;
        pp.FullScreen_RefreshRateInHz = mode->RefreshRate;
    } else {
        // Fenster: Bildspeicher so groß wie die Zeichenfläche, im Format des Desktops.
        pp.Windowed = TRUE;
        D3DDISPLAYMODE desk = {};
        if (SUCCEEDED(d3d_->GetAdapterDisplayMode(D3DADAPTER_DEFAULT, &desk))) desktop_format_ = desk.Format;
        pp.BackBufferFormat = desktop_format_;
        pp.BackBufferWidth = UINT((std::max)(1, window_.width()));
        pp.BackBufferHeight = UINT((std::max)(1, window_.height()));
    }
    // Z-Puffer: D24X8, sonst D16 (jede DirectX-9-Karte).
    const D3DFORMAT adapter_fmt = pp.Windowed ? desktop_format_ : D3DFMT_X8R8G8B8;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D16;
    const D3DFORMAT depth_try[] = {D3DFMT_D24X8, D3DFMT_D24S8, D3DFMT_D16};
    for (D3DFORMAT f : depth_try) {
        if (SUCCEEDED(d3d_->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, adapter_fmt, D3DUSAGE_DEPTHSTENCIL,
                                              D3DRTYPE_SURFACE, f)) &&
            SUCCEEDED(d3d_->CheckDepthStencilMatch(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, adapter_fmt, pp.BackBufferFormat,
                                                   f))) {
            pp.AutoDepthStencilFormat = f;
            break;
        }
    }
}

bool D3D9Renderer::reset(D3DPRESENT_PARAMETERS pp) {
    release(readback_);
    const HRESULT hr = dev_->Reset(&pp);
    if (FAILED(hr)) {
        log_line("Direct3D 9: Reset %ux%u %s: %s", pp.BackBufferWidth, pp.BackBufferHeight,
                 pp.Windowed ? "Fenster" : "Vollbild", hr_name(hr));
        if (hr == D3DERR_DEVICELOST) lost_ = true;
        return false;
    }
    pp_ = pp;
    lost_ = false;
    apply_states();
    return true;
}

void D3D9Renderer::apply_states() {
    dev_->SetFVF(kFvf);
    dev_->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev_->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev_->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    dev_->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev_->SetRenderState(D3DRS_DITHERENABLE, FALSE);
    dev_->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
    dev_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev_->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev_->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    dev_->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    dev_->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    dev_->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev_->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    dev_->SetSamplerState(0, D3DSAMP_ADDRESSU, wrap_ ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
    dev_->SetSamplerState(0, D3DSAMP_ADDRESSV, wrap_ ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
    dev_->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    const DWORD f = filter_ == TextureFilter::Point ? D3DTEXF_POINT : D3DTEXF_LINEAR;
    dev_->SetSamplerState(0, D3DSAMP_MINFILTER, f);
    dev_->SetSamplerState(0, D3DSAMP_MAGFILTER, f);
    if (has_two_stages_) {
        dev_->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev_->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        dev_->SetSamplerState(1, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        dev_->SetSamplerState(1, D3DSAMP_MINFILTER, f);
        dev_->SetSamplerState(1, D3DSAMP_MAGFILTER, f);
        dev_->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
    }
    dev_->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
    apply_alpha_test();
    apply_clip();
}

void D3D9Renderer::apply_alpha_test() {
    dev_->SetRenderState(D3DRS_ALPHATESTENABLE, alpha_on_ ? TRUE : FALSE);
    dev_->SetRenderState(D3DRS_ALPHAREF, DWORD(alpha_ref_));
}

void D3D9Renderer::set_alpha_test(bool on, uint8_t ref) {
    if (on == alpha_on_ && ref == alpha_ref_) return;
    flush();
    alpha_on_ = on;
    alpha_ref_ = ref;
    if (dev_) apply_alpha_test();
}

void D3D9Renderer::set_wrap(bool on) {
    if (on == wrap_) return;
    flush();
    wrap_ = on;
    if (!dev_) return;
    dev_->SetSamplerState(0, D3DSAMP_ADDRESSU, on ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
    dev_->SetSamplerState(0, D3DSAMP_ADDRESSV, on ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
}

void D3D9Renderer::apply_clip() {
    if (!has_scissor_) return;
    if (clip_on_) {
        RECT r = {clip_.x, clip_.y, clip_.x + clip_.w, clip_.y + clip_.h};
        dev_->SetScissorRect(&r);
    }
    dev_->SetRenderState(D3DRS_SCISSORTESTENABLE, clip_on_ ? TRUE : FALSE);
}

bool D3D9Renderer::apply_display(const DisplaySettings& s) {
    if (in_frame_) return false;
    const DisplaySettings old = display_;
    DisplaySettings d = s;
    // Vom exklusiven Vollbild zurück: erst das Gerät in den Fenstermodus, dann das Fenster umbauen.
    if (old.mode == WindowMode::Exclusive && d.mode != WindowMode::Exclusive && !lost_) {
        D3DPRESENT_PARAMETERS pp;
        DisplaySettings tmp = d;
        tmp.mode = WindowMode::Windowed;
        fill_params(tmp, pp, nullptr);
        reset(pp);
    }
    D3DDISPLAYMODE mode = {};
    if (d.mode == WindowMode::Exclusive) {
        if (!choose_mode(d.width, d.height, mode)) return false;
        window_.set_popup(int(mode.Width), int(mode.Height));
    } else if (d.mode == WindowMode::Borderless) {
        window_.set_borderless();
    } else {
        window_.set_windowed(d.width, d.height);
    }
    D3DPRESENT_PARAMETERS pp;
    fill_params(d, pp, &mode);
    if (!reset(pp) && !lost_) {
        // Zurück zum alten Zustand (z. B. Vollbildmodus vom Treiber abgelehnt).
        log_line("Direct3D 9: %s %dx%d abgelehnt, bleibe bei %s", window_mode_name(d.mode), d.width, d.height,
                 window_mode_name(old.mode));
        if (old.mode == WindowMode::Windowed)
            window_.set_windowed(old.width, old.height);
        else
            window_.set_borderless();
        DisplaySettings back = old;
        if (back.mode == WindowMode::Exclusive) back.mode = WindowMode::Borderless;
        fill_params(back, pp, nullptr);
        reset(pp);
        display_ = back;
        return false;
    }
    if (d.mode == WindowMode::Exclusive) {
        d.width = int(mode.Width);
        d.height = int(mode.Height);
    } else if (d.mode == WindowMode::Borderless) {
        d.width = window_.width();
        d.height = window_.height();
    }
    display_ = d;
    window_.take_resized();
    log_line("Direct3D 9: %s %ux%u, VSync %s", window_mode_name(d.mode), pp_.BackBufferWidth, pp_.BackBufferHeight,
             d.vsync ? "an" : "aus");
    return true;
}

D3D9Renderer::Tex* D3D9Renderer::tex(TextureId id) {
    if (id == 0 || id > textures_.size() || !textures_[id - 1].tex) return nullptr;
    return &textures_[id - 1];
}

const D3D9Renderer::Tex* D3D9Renderer::tex(TextureId id) const {
    if (id == 0 || id > textures_.size() || !textures_[id - 1].tex) return nullptr;
    return &textures_[id - 1];
}

TextureId D3D9Renderer::create_blank(int w, int h, TexelFormat fmt) {
    if (w <= 0 || h <= 0 || w > max_tex_ || h > max_tex_) {
        log_line("Direct3D 9: Textur %dx%d zu groß (höchstens %d)", w, h, max_tex_);
        return 0;
    }
    Tex t;
    t.w = w;
    t.h = h;
    t.aw = pow2_only_ ? next_pow2(w) : w;
    t.ah = pow2_only_ ? next_pow2(h) : h;
    if (square_only_) t.aw = t.ah = (std::max)(t.aw, t.ah);
    t.format = (fmt == TexelFormat::Argb4444 && has_4444_) ? D3DFMT_A4R4G4B4 : D3DFMT_A8R8G8B8;
    const HRESULT hr = dev_->CreateTexture(UINT(t.aw), UINT(t.ah), 1, 0, t.format, D3DPOOL_MANAGED, &t.tex, nullptr);
    if (FAILED(hr)) {
        log_line("Direct3D 9: CreateTexture %dx%d: %s", t.aw, t.ah, hr_name(hr));
        return 0;
    }
    for (size_t i = 0; i < textures_.size(); ++i) {
        if (!textures_[i].tex) {
            textures_[i] = t;
            return TextureId(i + 1);
        }
    }
    textures_.push_back(t);
    return TextureId(textures_.size());
}

bool D3D9Renderer::upload(Tex& t, const Image& src, int sx, int sy) {
    D3DLOCKED_RECT lr;
    if (FAILED(t.tex->LockRect(0, &lr, nullptr, 0))) return false;
    auto* base = static_cast<uint8_t*>(lr.pBits);
    for (int y = 0; y < t.ah; ++y) {
        // Auffüllung wiederholt die letzte Zeile/Spalte, damit der lineare Filter am Rand nichts Fremdes mischt.
        const int iy = (std::min)(y, t.h - 1);
        const uint32_t* s = &src.pixels[size_t(sy + iy) * size_t(src.width) + size_t(sx)];
        uint8_t* row = base + size_t(y) * size_t(lr.Pitch);
        if (t.format == D3DFMT_A8R8G8B8) {
            auto* d = reinterpret_cast<uint32_t*>(row);
            std::memcpy(d, s, size_t(t.w) * 4);
            for (int x = t.w; x < t.aw; ++x) d[x] = s[t.w - 1];
        } else {
            auto* d = reinterpret_cast<uint16_t*>(row);
            for (int x = 0; x < t.aw; ++x) {
                const uint32_t p = s[(std::min)(x, t.w - 1)];
                uint32_t q = 0;
                for (int k = 0; k < 4; ++k) q |= ((((p >> (8 * k)) & 255u) * 15u + 127u) / 255u) << (4 * k);
                d[x] = uint16_t(q);
            }
        }
    }
    t.tex->UnlockRect(0);
    return true;
}

TextureId D3D9Renderer::create_texture(const Image& img, TexelFormat fmt) {
    if (img.empty()) return 0;
    const TextureId id = create_blank(img.width, img.height, fmt);
    if (id && !upload(textures_[id - 1], img, 0, 0)) {
        destroy_texture(id);
        return 0;
    }
    return id;
}

bool D3D9Renderer::update_texture(TextureId id, const Image& img) {
    Tex* t = tex(id);
    if (!t || t->w != img.width || t->h != img.height) return false;
    if (batch_tex_ == id || batch_mask_ == id) flush();
    return upload(*t, img, 0, 0);
}

void D3D9Renderer::destroy_texture(TextureId id) {
    Tex* t = tex(id);
    if (!t) return;
    if (batch_tex_ == id || batch_mask_ == id) flush();
    release(t->tex);
    *t = Tex{};
}

bool D3D9Renderer::texture_size(TextureId id, int& w, int& h) const {
    const Tex* t = tex(id);
    if (!t) return false;
    w = t->w;
    h = t->h;
    return true;
}

bool D3D9Renderer::ready() {
    if (!lost_) return true;
    const HRESULT hr = dev_->TestCooperativeLevel();
    if (hr == D3DERR_DEVICELOST) return false;  // noch nicht zurückholbar (Alt+Tab, Sperrbildschirm)
    if (hr == D3DERR_DEVICENOTRESET) {
        D3DDISPLAYMODE mode = {};
        if (display_.mode == WindowMode::Exclusive) choose_mode(display_.width, display_.height, mode);
        D3DPRESENT_PARAMETERS pp;
        fill_params(display_, pp, &mode);
        if (!reset(pp)) return false;
        log_line("Direct3D 9: Gerät nach Verlust zurückgesetzt");
        return true;
    }
    if (SUCCEEDED(hr)) lost_ = false;
    return !lost_;
}

bool D3D9Renderer::begin_frame(uint32_t clear_color) {
    if (window_.minimized()) return false;
    if (!ready()) return false;
    // Fenster und randlos: der Bildspeicher folgt der Zeichenfläche (Rahmen gezogen, Monitor gewechselt).
    if (display_.mode != WindowMode::Exclusive &&
        (UINT(window_.width()) != pp_.BackBufferWidth || UINT(window_.height()) != pp_.BackBufferHeight)) {
        D3DPRESENT_PARAMETERS pp;
        fill_params(display_, pp, nullptr);
        if (!reset(pp)) return false;
        if (display_.mode == WindowMode::Windowed) {
            display_.width = window_.width();
            display_.height = window_.height();
        }
    }
    if (FAILED(dev_->BeginScene())) return false;
    in_frame_ = true;
    clip_on_ = false;
    filter_ = TextureFilter::Linear;
    alpha_on_ = false;
    wrap_ = false;
    batch_.clear();
    batch2_.clear();
    batch_masked_ = false;
    apply_states();
    if (raster_) dev_->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, clear_color | 0xff000000u, 1.0f, 0);
    return true;
}

bool D3D9Renderer::read_back(Image& out) {
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(dev_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return false;
    D3DSURFACE_DESC desc;
    bb->GetDesc(&desc);
    if (readback_) {
        D3DSURFACE_DESC rd;
        readback_->GetDesc(&rd);
        if (rd.Width != desc.Width || rd.Height != desc.Height || rd.Format != desc.Format) release(readback_);
    }
    if (!readback_ && FAILED(dev_->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM,
                                                               &readback_, nullptr))) {
        release(bb);
        return false;
    }
    const HRESULT hr = dev_->GetRenderTargetData(bb, readback_);
    release(bb);
    if (FAILED(hr)) {
        log_line("Direct3D 9: GetRenderTargetData: %s", hr_name(hr));
        return false;
    }
    D3DLOCKED_RECT lr;
    if (FAILED(readback_->LockRect(&lr, nullptr, D3DLOCK_READONLY))) return false;
    out = Image(int(desc.Width), int(desc.Height));
    const int bpp = bytes_per_pixel(desc.Format);
    for (int y = 0; y < out.height; ++y) {
        const uint8_t* row = static_cast<const uint8_t*>(lr.pBits) + size_t(y) * size_t(lr.Pitch);
        for (int x = 0; x < out.width; ++x) out.at(x, y) = to_argb(row + size_t(x) * size_t(bpp), desc.Format);
    }
    readback_->UnlockRect();
    return true;
}

void D3D9Renderer::end_frame(Image* capture) {
    if (!in_frame_) return;
    flush();
    dev_->EndScene();
    in_frame_ = false;
    if (capture && !read_back(*capture)) *capture = Image();
    if (!raster_ && !capture) return;
    if (raster_ && overlay_shown() && SUCCEEDED(dev_->BeginScene())) {  // a second scene, after the capture
        in_frame_ = true;
        draw_overlay();
        flush();
        dev_->EndScene();
        in_frame_ = false;
    }
    const HRESULT hr = dev_->Present(nullptr, nullptr, nullptr, nullptr);
    if (hr == D3DERR_DEVICELOST) {
        lost_ = true;
        log_line("Direct3D 9: Gerät verloren");
    }
}

void D3D9Renderer::set_clip(const RectI* r) {
    flush();
    if (r) {
        clip_ = intersect(*r, RectI{0, 0, width(), height()});
        clip_on_ = true;
    } else {
        clip_on_ = false;
    }
    if (in_frame_) apply_clip();
}

void D3D9Renderer::set_filter(TextureFilter f) {
    if (f == filter_) return;
    flush();
    filter_ = f;
    const DWORD v = f == TextureFilter::Point ? D3DTEXF_POINT : D3DTEXF_LINEAR;
    dev_->SetSamplerState(0, D3DSAMP_MINFILTER, v);
    dev_->SetSamplerState(0, D3DSAMP_MAGFILTER, v);
    if (has_two_stages_) {
        dev_->SetSamplerState(1, D3DSAMP_MINFILTER, v);
        dev_->SetSamplerState(1, D3DSAMP_MAGFILTER, v);
    }
}

void D3D9Renderer::batch_state(TextureId t, BlendMode blend, DepthMode depth) {
    if ((batch_masked_ && !batch2_.empty()) ||
        (!batch_.empty() &&
         (t != batch_tex_ || blend != batch_blend_ || depth != batch_depth_ || batch_.size() >= kBatchVertices)))
        flush();
    batch_masked_ = false;
    batch_tex_ = t;
    batch_blend_ = blend;
    batch_depth_ = depth;
}

void D3D9Renderer::flush() {
    if (!in_frame_) {
        batch_.clear();
        batch2_.clear();
        return;
    }
    if (batch_masked_) {
        if (batch2_.empty()) return;
        const Tex* t = tex(batch_tex_);
        const Tex* m = tex(batch_mask_);
        dev_->SetFVF(kFvf2);
        dev_->SetTexture(0, t ? t->tex : nullptr);
        dev_->SetTexture(1, m ? m->tex : nullptr);
        // Stufe 0: Farbe Texel * Ecke, Alpha der Ecke. Stufe 1: Farbe weiter, Alpha Maske * Ecke.
        dev_->SetTextureStageState(0, D3DTSS_COLOROP, t ? D3DTOP_MODULATE : D3DTOP_SELECTARG2);
        dev_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
        dev_->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        dev_->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
        dev_->SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        dev_->SetTextureStageState(1, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
        dev_->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
        dev_->SetTextureStageState(1, D3DTSS_ALPHAOP, m ? D3DTOP_MODULATE : D3DTOP_SELECTARG2);
        switch (batch_blend_) {
            case BlendMode::Opaque:
                dev_->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
                break;
            case BlendMode::Alpha:
                dev_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                dev_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                dev_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
                break;
            case BlendMode::Additive:
                dev_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                dev_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                dev_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
                break;
            case BlendMode::Multiply:
                dev_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                dev_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
                dev_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
                break;
        }
        dev_->SetRenderState(D3DRS_ZENABLE, batch_depth_ == DepthMode::Off ? D3DZB_FALSE : D3DZB_TRUE);
        dev_->SetRenderState(D3DRS_ZWRITEENABLE,
                             batch_depth_ == DepthMode::TestWrite || batch_depth_ == DepthMode::Once);
        dev_->SetRenderState(D3DRS_ZFUNC, batch_depth_ == DepthMode::Once ? D3DCMP_LESS : D3DCMP_LESSEQUAL);
        dev_->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(batch2_.size() / 3), batch2_.data(), sizeof(D3DVertex2));
        batch2_.clear();
        dev_->SetTexture(1, nullptr);
        dev_->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        dev_->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        dev_->SetFVF(kFvf);
        batch_masked_ = false;
        return;
    }
    if (batch_.empty()) return;
    const Tex* t = tex(batch_tex_);
    dev_->SetTexture(0, t ? t->tex : nullptr);
    if (t) {
        dev_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        dev_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    } else {
        dev_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
        dev_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
    }
    switch (batch_blend_) {
        case BlendMode::Opaque:
            dev_->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
            break;
        case BlendMode::Alpha:
            dev_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            dev_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            dev_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
            break;
        case BlendMode::Additive:
            dev_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            dev_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            dev_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
            break;
        case BlendMode::Multiply:
            dev_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            dev_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
            dev_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
            break;
    }
    dev_->SetRenderState(D3DRS_ZENABLE, batch_depth_ == DepthMode::Off ? D3DZB_FALSE : D3DZB_TRUE);
    dev_->SetRenderState(D3DRS_ZWRITEENABLE, batch_depth_ == DepthMode::TestWrite || batch_depth_ == DepthMode::Once);
    dev_->SetRenderState(D3DRS_ZFUNC, batch_depth_ == DepthMode::Once ? D3DCMP_LESS : D3DCMP_LESSEQUAL);
    dev_->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(batch_.size() / 3), batch_.data(), sizeof(D3DVertex));
    batch_.clear();
}

void D3D9Renderer::draw_sprite(TextureId id, const RectI& src, const RectF& dst, uint32_t color, BlendMode blend) {
    if (!in_frame_ || !raster_) return;
    const Tex* t = tex(id);
    if (id && !t) return;
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    if (t) {
        u0 = float(src.x) / float(t->aw);
        v0 = float(src.y) / float(t->ah);
        u1 = float(src.x + src.w) / float(t->aw);
        v1 = float(src.y + src.h) / float(t->ah);
    }
    batch_state(id, blend, DepthMode::Off);
    // Direct3D 9 legt Pixelmitten auf ganze Zahlen, wir auf +0,5: Ecken um einen halben Pixel verschieben.
    const float x0 = dst.x - 0.5f, y0 = dst.y - 0.5f, x1 = dst.x + dst.w - 0.5f, y1 = dst.y + dst.h - 0.5f;
    const DWORD c = color;
    const D3DVertex q[6] = {{x0, y0, 0, 1, c, u0, v0}, {x1, y0, 0, 1, c, u1, v0}, {x1, y1, 0, 1, c, u1, v1},
                            {x0, y0, 0, 1, c, u0, v0}, {x1, y1, 0, 1, c, u1, v1}, {x0, y1, 0, 1, c, u0, v1}};
    batch_.insert(batch_.end(), q, q + 6);
}

void D3D9Renderer::draw_triangles(TextureId id, const Vertex* v, int count, BlendMode blend, DepthMode depth) {
    if (!in_frame_ || !raster_ || count < 3) return;
    const Tex* t = tex(id);
    if (id && !t) return;
    const float su = t ? float(t->w) / float(t->aw) : 1.0f, sv = t ? float(t->h) / float(t->ah) : 1.0f;
    batch_state(id, blend, depth);
    for (int i = 0; i + 2 < count; i += 3) {
        if (batch_.size() + 3 > kBatchVertices) {
            flush();
            batch_state(id, blend, depth);
        }
        for (int k = 0; k < 3; ++k) {
            const Vertex& p = v[i + k];
            batch_.push_back(D3DVertex{p.x - 0.5f, p.y - 0.5f, p.z, 1.0f, p.color, p.u * su, p.v * sv});
        }
    }
}

void D3D9Renderer::draw_triangles_masked(TextureId id, TextureId mask_id, const Vertex2* v, int count, BlendMode blend,
                                         DepthMode depth) {
    if (!in_frame_ || !raster_ || count < 3) return;
    if (!has_two_stages_) {
        Renderer::draw_triangles_masked(id, mask_id, v, count, blend, depth);
        return;
    }
    const Tex* t = tex(id);
    const Tex* m = tex(mask_id);
    if ((id && !t) || (mask_id && !m)) return;
    if (!batch_.empty() || (batch_masked_ && !batch2_.empty() &&
                            (id != batch_tex_ || mask_id != batch_mask_ || blend != batch_blend_ ||
                             depth != batch_depth_ || batch2_.size() >= kBatchVertices)))
        flush();
    batch_masked_ = true;
    batch_tex_ = id;
    batch_mask_ = mask_id;
    batch_blend_ = blend;
    batch_depth_ = depth;
    const float su = t ? float(t->w) / float(t->aw) : 1.0f, sv = t ? float(t->h) / float(t->ah) : 1.0f;
    const float su2 = m ? float(m->w) / float(m->aw) : 1.0f, sv2 = m ? float(m->h) / float(m->ah) : 1.0f;
    for (int i = 0; i + 2 < count; i += 3) {
        if (batch2_.size() + 3 > kBatchVertices) {
            flush();
            batch_masked_ = true;
        }
        for (int k = 0; k < 3; ++k) {
            const Vertex2& p = v[i + k];
            batch2_.push_back(
                D3DVertex2{p.x - 0.5f, p.y - 0.5f, p.z, 1.0f, p.color, p.u * su, p.v * sv, p.u2 * su2, p.v2 * sv2});
        }
    }
}

bool D3D9Renderer::update_texture_region(TextureId id, int x, int y, const Image& img) {
    Tex* t = tex(id);
    if (!t || img.empty() || x < 0 || y < 0 || x + img.width > t->w || y + img.height > t->h) return false;
    if (batch_tex_ == id || batch_mask_ == id) flush();
    RECT r = {x, y, x + img.width, y + img.height};
    D3DLOCKED_RECT lr;
    if (FAILED(t->tex->LockRect(0, &lr, &r, 0))) return false;
    auto* base = static_cast<uint8_t*>(lr.pBits);
    for (int row = 0; row < img.height; ++row) {
        const uint32_t* s = &img.pixels[size_t(row) * size_t(img.width)];
        uint8_t* d8 = base + size_t(row) * size_t(lr.Pitch);
        if (t->format == D3DFMT_A8R8G8B8) {
            std::memcpy(d8, s, size_t(img.width) * 4);
        } else {
            auto* d = reinterpret_cast<uint16_t*>(d8);
            for (int c = 0; c < img.width; ++c) {
                const uint32_t p = s[c];
                uint32_t q = 0;
                for (int k = 0; k < 4; ++k) q |= ((((p >> (8 * k)) & 255u) * 15u + 127u) / 255u) << (4 * k);
                d[c] = uint16_t(q);
            }
        }
    }
    t->tex->UnlockRect(0);
    return true;
}

void D3D9Renderer::present_image(const Image& img) {
    if (!in_frame_ || img.empty()) return;
    // Kacheln nur, wenn das Bild größer als die größte Textur ist (alte Karten: 2048, heutige: 8192+).
    const int ts = (std::min)(max_tex_, 4096);
    if (img.width != tiles_w_ || img.height != tiles_h_ || ts != tile_size_) {
        for (TextureId id : tiles_) destroy_texture(id);
        tiles_.clear();
        tiles_w_ = img.width;
        tiles_h_ = img.height;
        tile_size_ = ts;
        for (int y = 0; y < img.height; y += ts)
            for (int x = 0; x < img.width; x += ts)
                tiles_.push_back(
                    create_blank((std::min)(ts, img.width - x), (std::min)(ts, img.height - y), TexelFormat::Argb8888));
    }
    const RectI r = fit_letterbox(img.width, img.height, width(), height());
    const float sx = float(r.w) / float(img.width), sy = float(r.h) / float(img.height);
    const TextureFilter keep = filter_;
    set_filter(r.w == img.width && r.h == img.height ? TextureFilter::Point : TextureFilter::Linear);
    size_t i = 0;
    for (int y = 0; y < img.height; y += ts) {
        for (int x = 0; x < img.width; x += ts, ++i) {
            Tex* t = tex(tiles_[i]);
            if (!t) continue;
            flush();
            upload(*t, img, x, y);
            draw_sprite(
                tiles_[i], RectI{0, 0, t->w, t->h},
                RectF{float(r.x) + float(x) * sx, float(r.y) + float(y) * sy, float(t->w) * sx, float(t->h) * sy},
                0xffffffffu, BlendMode::Opaque);
        }
    }
    flush();
    set_filter(keep);
}

}  // namespace

std::unique_ptr<Renderer> create_d3d9_renderer(Window& window, const DisplaySettings& s, std::string* error) {
    std::unique_ptr<D3D9Renderer> r(new D3D9Renderer(window));
    if (!r->init(s, error)) return nullptr;
    return std::unique_ptr<Renderer>(r.release());
}

bool d3d9_available() {
    HMODULE dll = LoadLibraryA("d3d9.dll");
    if (!dll) return false;
    bool ok = false;
    // NOLINTNEXTLINE(bugprone-casting-through-void): GetProcAddress liefert FARPROC, der Umweg meidet C4191.
    auto create = reinterpret_cast<Direct3DCreate9Fn>(reinterpret_cast<void*>(GetProcAddress(dll, "Direct3DCreate9")));
    if (create) {
        IDirect3D9* d3d = create(D3D_SDK_VERSION);
        if (d3d) {
            ok = d3d->GetAdapterCount() > 0;
            d3d->Release();
        }
    }
    FreeLibrary(dll);
    return ok;
}

}  // namespace sacred
