#include "gfx/renderer.h"

#include <cstring>

#include "core/log.h"

namespace sacred {

void Renderer::fill_rect(const RectF& dst, uint32_t color, BlendMode blend) {
    draw_sprite(0, RectI{}, dst, color, blend);
}

void Renderer::draw_texture(TextureId tex, float x, float y, uint32_t color, BlendMode blend) {
    int w = 0, h = 0;
    if (!texture_size(tex, w, h)) return;
    draw_sprite(tex, RectI{0, 0, w, h}, RectF{x, y, float(w), float(h)}, color, blend);
}

RendererKind parse_renderer_kind(const char* s) {
    if (!s) return RendererKind::Auto;
    if (_stricmp(s, "d3d9") == 0 || _stricmp(s, "d3d") == 0) return RendererKind::D3D9;
    if (_stricmp(s, "gdi") == 0 || _stricmp(s, "soft") == 0) return RendererKind::Gdi;
    return RendererKind::Auto;
}

std::unique_ptr<Renderer> create_renderer(RendererKind kind, Window& window, const DisplaySettings& s) {
    if (kind != RendererKind::Gdi) {
        std::string why;
        std::unique_ptr<Renderer> r = create_d3d9_renderer(window, s, &why);
        if (r) return r;
        log_line("Direct3D 9 nicht verfügbar (%s), Rückfall auf GDI", why.c_str());
    }
    return create_gdi_renderer(window, s);
}

}  // namespace sacred
