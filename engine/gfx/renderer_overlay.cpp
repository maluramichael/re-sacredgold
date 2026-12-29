// The performance display of all re-* games (anvil re/perf.h, handbook 52) over the presented picture, the same for
// every backend: a small texture drawn after the frame was captured.
#include <algorithm>

#include "core/image.h"
#include "gfx/renderer.h"
#include "re/perf.h"

namespace sacred {

bool Renderer::overlay_shown() const {
    return overlay_ && overlay_->level() != re::perf::Level::Off;
}

void Renderer::draw_overlay() {
    if (!overlay_shown()) return;
    overlay_->frame();
    const re::perf::Image* i = overlay_->image(width(), height());
    if (!i) return;
    if (i->width != overlay_width_ || i->height != overlay_height_ || i->revision != overlay_revision_) {
        Image pixels(i->width, i->height);
        std::copy_n(i->pixels, pixels.pixels.size(), pixels.pixels.begin());
        if (i->width != overlay_width_ || i->height != overlay_height_) {
            destroy_texture(overlay_texture_);
            overlay_texture_ = create_texture(pixels);
        } else {
            update_texture(overlay_texture_, pixels);
        }
        overlay_width_ = i->width;
        overlay_height_ = i->height;
        overlay_revision_ = i->revision;
    }
    if (!overlay_texture_) return;
    set_clip(nullptr);
    set_alpha_test(false);
    set_wrap(false);
    set_filter(TextureFilter::Point);
    draw_sprite(overlay_texture_, RectI{0, 0, i->width, i->height},
                RectF{float(i->x), float(i->y), float(i->width * i->scale), float(i->height * i->scale)});
}

}  // namespace sacred
