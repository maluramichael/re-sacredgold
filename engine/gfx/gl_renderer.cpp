// OpenGL renderer (Linux), the counterpart of the Direct3D 9 and the Metal renderer, on the OpenGL parts of anvil
// (re/gl). It draws into a framebuffer object of its own and copies that into the window, so the picture survives
// between frames and can be read back without a visible window.
//
// Same picture as the software renderer: corners snap to 1/16 pixel, the shader (gfx/gl_shader.h) interpolates and
// samples with its formulas. OpenGL keeps the order of draws and uploads itself: a texture that changes within a frame
// only needs what was collected before to be drawn first.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <utility>
#include <vector>

#include "core/image.h"
#include "core/log.h"
#include "gfx/gl_shader.h"
#include "gfx/renderer.h"
#include "gfx/viewport.h"
#include "platform/window.h"
#include "re/gl/api.h"
#include "re/gl/frame.h"
#include "re/gl/program.h"
#include "re/gl/stream_buffer.h"
#include "re/sdl/window.h"

namespace sacred {
namespace {

using namespace re::gl;

constexpr int kMaxTexture = 16384;
constexpr size_t kMaxBatch = 20000;                // triangles
constexpr size_t kBufferBytes = size_t(16) << 20;  // a few frames
constexpr int kSub = 16;                           // steps of a corner in a pixel
constexpr GLint kPictureUnit = 0, kMaskUnit = 1, kTriangleUnit = 2;
// GL_RGBA4, GL_RGBA32I and GL_DEPTH_CLAMP, which re/gl/api.h of anvil v0.13.0 lacks.
constexpr GLenum kFormat4444 = 0x8056;
constexpr GLenum kFormatFourInts = 0x8D82;
constexpr GLenum kDepthClamp = 0x864F;

// A triangle as the shader reads it, seven times four numbers. Corners in 1/16 pixel, clockwise, as
// SoftRenderer::triangle turns them.
struct CardTriangle {
    std::array<int32_t, 8> corners{};  // x, y of a, b, c, then unused
    std::array<float, 3> z{};
    float inverse_area = 0;
    std::array<std::array<float, 4>, 3> uv{};  // u, v, u2, v2
    std::array<uint32_t, 4> colors{};          // the last one is unused
};
static_assert(sizeof(CardTriangle) == size_t(7) * 16, "the shader counts in steps of 16 bytes");

class Texture {
public:
    Texture(const Api& gl, const Image& img, TexelFormat fmt) : gl_(gl), w_(img.width), h_(img.height), fmt_(fmt) {
        gl_.glGenTextures(1, &id_);
        bind(kPictureUnit);
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GLint(GL_NEAREST));
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GLint(GL_NEAREST));
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        const bool small = fmt == TexelFormat::Argb4444;
        gl_.glTexImage2D(GL_TEXTURE_2D, 0, GLint(small ? kFormat4444 : GL_RGBA8), w_, h_, 0, GL_BGRA,
                         small ? GL_UNSIGNED_SHORT_4_4_4_4_REV : GL_UNSIGNED_INT_8_8_8_8_REV, nullptr);
        fill(0, 0, img);
    }
    ~Texture() { gl_.glDeleteTextures(1, &id_); }
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&&) = delete;
    Texture& operator=(Texture&&) = delete;

    void bind(GLint unit) const {
        gl_.glActiveTexture(GL_TEXTURE0 + GLenum(unit));
        gl_.glBindTexture(GL_TEXTURE_2D, id_);
    }
    void fill(int x, int y, const Image& img) const {
        bind(kPictureUnit);
        if (fmt_ == TexelFormat::Argb8888) {
            gl_.glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, img.width, img.height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                                img.pixels.data());
            return;
        }
        // Rounded here like quantize_4444, a driver may round differently.
        std::vector<uint16_t> packed(size_t(img.width) * size_t(img.height));
        std::transform(img.pixels.begin(), img.pixels.begin() + ptrdiff_t(packed.size()), packed.begin(),
                       [](uint32_t p) {
                           const auto nibble = [p](int shift) { return (((p >> shift) & 255u) * 15u + 127u) / 255u; };
                           return uint16_t(nibble(24) << 12 | nibble(16) << 8 | nibble(8) << 4 | nibble(0));
                       });
        gl_.glPixelStorei(GL_UNPACK_ALIGNMENT, sizeof(uint16_t));
        gl_.glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, img.width, img.height, GL_BGRA, GL_UNSIGNED_SHORT_4_4_4_4_REV,
                            packed.data());
        gl_.glPixelStorei(GL_UNPACK_ALIGNMENT, sizeof(uint32_t));
    }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    const Api& gl_;
    GLuint id_ = 0;
    int w_, h_;
    TexelFormat fmt_;
};

// The triangles of the frame in a buffer that the vertex shader reads through a texture.
class TriangleBuffer {
public:
    explicit TriangleBuffer(const Api& gl) : gl_(gl) {
        gl_.glGenVertexArrays(1, &array_);
        gl_.glBindVertexArray(array_);  // without attributes, but nothing is drawn without one
        gl_.glGenTextures(1, &texture_);
        gl_.glActiveTexture(GL_TEXTURE0 + GLenum(kTriangleUnit));
        gl_.glBindTexture(GL_TEXTURE_BUFFER, texture_);
        gl_.glBindBuffer(GL_TEXTURE_BUFFER, buffer_.id());
        gl_.glTexBuffer(GL_TEXTURE_BUFFER, kFormatFourInts, buffer_.id());
    }
    ~TriangleBuffer() {
        gl_.glDeleteTextures(1, &texture_);
        gl_.glDeleteVertexArrays(1, &array_);
    }
    TriangleBuffer(const TriangleBuffer&) = delete;
    TriangleBuffer& operator=(const TriangleBuffer&) = delete;
    TriangleBuffer(TriangleBuffer&&) = delete;
    TriangleBuffer& operator=(TriangleBuffer&&) = delete;

    void draw(const std::vector<CardTriangle>& triangles) {
        const size_t at =
            buffer_.append(triangles.data(), triangles.size() * sizeof(CardTriangle), sizeof(CardTriangle));
        gl_.glDrawArrays(GL_TRIANGLES, GLint(at / sizeof(CardTriangle) * 3), GLsizei(triangles.size() * 3));
    }

private:
    const Api& gl_;
    StreamBuffer buffer_{gl_, kBufferBytes};
    GLuint array_ = 0;
    GLuint texture_ = 0;
};

class GlRenderer final : public Renderer {
public:
    // The window has an OpenGL context. Throws std::runtime_error when the driver lacks something.
    GlRenderer(Window& w, const DisplaySettings& s);

    const char* name() const override { return "OpenGL"; }
    int width() const override { return frame_.width(); }
    int height() const override { return frame_.height(); }
    const DisplaySettings& display() const override { return display_; }
    bool apply_display(const DisplaySettings& s) override;

    TextureId create_texture(const Image& img, TexelFormat fmt = TexelFormat::Argb8888) override;
    bool update_texture(TextureId id, const Image& img) override;
    bool update_texture_region(TextureId id, int x, int y, const Image& img) override;
    void destroy_texture(TextureId id) override;
    bool texture_size(TextureId id, int& w, int& h) const override;
    int max_texture_size() const override { return max_texture_; }

    bool begin_frame(uint32_t clear_color) override;
    void end_frame(Image* capture = nullptr) override;
    void set_clip(const RectI* r) override;
    void set_filter(TextureFilter f) override { change(filter_, f); }
    void set_alpha_test(bool on, uint8_t ref = 0x40) override { change(dropped_alpha_, on ? int(ref) : -1); }
    void set_wrap(bool on) override { change(wrap_, on); }
    void set_raster(bool on) override { change(raster_, on); }
    bool rasterizes() const override { return raster_; }
    void draw_sprite(TextureId id, const RectI& src, const RectF& dst, uint32_t color = 0xffffffffu,
                     BlendMode blend = BlendMode::Alpha) override;
    void draw_triangles(TextureId id, const Vertex* v, int count, BlendMode blend = BlendMode::Opaque,
                        DepthMode depth = DepthMode::TestWrite) override;
    void draw_triangles_masked(TextureId id, TextureId mask, const Vertex2* v, int count,
                               BlendMode blend = BlendMode::Alpha, DepthMode depth = DepthMode::Off) override;
    void present_image(const Image& img) override;

private:
    // What decides whether two draws fit into one call. Everything else flushes on change.
    struct Batch {
        const Texture* tex = nullptr;
        const Texture* mask = nullptr;
        BlendMode blend = BlendMode::Alpha;
        DepthMode depth = DepthMode::Off;
        bool operator==(const Batch& o) const {
            return tex == o.tex && mask == o.mask && blend == o.blend && depth == o.depth;
        }
    };

    template <typename T>
    void change(T& state, T value) {
        if (state == value) return;
        flush();
        state = value;
    }
    const Texture* tex(TextureId id) const { return id && id <= textures_.size() ? textures_[id - 1].get() : nullptr; }
    void resize_target();
    void clear(uint32_t color) const;
    bool start_batch(const Batch& b);
    void add(const Vertex2& a, const Vertex2& b, const Vertex2& c);
    void set_state() const;
    void flush();

    Window& window_;
    DisplaySettings display_;
    const Api gl_;
    const Program program_{gl_, "sacred", kGlVertex, kGlFragment};
    const GLint size_ = program_.uniform("size"), texturing_ = program_.uniform("texturing"),
                mixing_ = program_.uniform("mixing");
    Frame frame_{gl_, 1, 1};
    TriangleBuffer triangles_{gl_};
    const Texture white_{gl_, Image(1, 1, 0xffffffffu), TexelFormat::Argb8888};  // bound where a draw has no texture
    int max_texture_ = 0;

    std::vector<std::unique_ptr<Texture>> textures_;  // id = index + 1
    std::vector<CardTriangle> batch_;
    Batch state_;

    bool in_frame_ = false;
    bool raster_ = true;
    int dropped_alpha_ = -1;  // up to this alpha a pixel is left out
    bool wrap_ = false;
    TextureFilter filter_ = TextureFilter::Linear;
    RectI clip_;
};

GlRenderer::GlRenderer(Window& w, const DisplaySettings& s) : window_(w) {
    gl_.glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_);
    max_texture_ = (std::min)(max_texture_, kMaxTexture);
    program_.use();
    gl_.glUniform1i(program_.uniform("picture"), kPictureUnit);
    gl_.glUniform1i(program_.uniform("mask"), kMaskUnit);
    gl_.glUniform1i(program_.uniform("triangles"), kTriangleUnit);
    gl_.glEnable(kDepthClamp);
    GlRenderer::apply_display(s);
    gl_.check("start of the renderer");
}

void GlRenderer::clear(uint32_t color) const {
    const auto part = [color](int shift) { return GLfloat((color >> shift) & 255u) / 255.0f; };
    frame_.bind();
    gl_.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl_.glDepthMask(GL_TRUE);
    gl_.glClearColor(part(16), part(8), part(0), 1);
    gl_.glClearDepth(1);
    gl_.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void GlRenderer::resize_target() {
    const int w = std::clamp(window_.width(), 1, max_texture_), h = std::clamp(window_.height(), 1, max_texture_);
    if (w == width() && h == height()) return;
    frame_.resize(w, h);
    clear(0xff000000u);
}

bool GlRenderer::apply_display(const DisplaySettings& s) {
    if (in_frame_) return false;
    DisplaySettings d = s;
    if (d.mode == WindowMode::Exclusive) {
        log_line("OpenGL: no exclusive full screen on this system, borderless instead");
        d.mode = WindowMode::Borderless;
    }
    if (d.mode == WindowMode::Windowed)
        window_.set_windowed(d.width, d.height);
    else
        window_.set_borderless();
    if (!window_.gl_window()->set_vsync(d.vsync)) d.vsync = false;
    resize_target();
    d.width = width();
    d.height = height();
    display_ = d;
    log_line("OpenGL: %s, %s %dx%d, VSync %s", reinterpret_cast<const char*>(gl_.glGetString(GL_RENDERER)),
             window_mode_name(d.mode), d.width, d.height, d.vsync ? "on" : "off");
    return true;
}

TextureId GlRenderer::create_texture(const Image& img, TexelFormat fmt) {
    if (img.empty()) return 0;
    if (img.width > max_texture_ || img.height > max_texture_) {
        log_line("OpenGL: texture %dx%d is too large (at most %d)", img.width, img.height, max_texture_);
        return 0;
    }
    auto t = std::make_unique<Texture>(gl_, img, fmt);
    const auto free = std::find(textures_.begin(), textures_.end(), nullptr);
    const TextureId id = TextureId(free - textures_.begin() + 1);
    if (free == textures_.end())
        textures_.push_back(std::move(t));
    else
        *free = std::move(t);
    return id;
}

bool GlRenderer::update_texture(TextureId id, const Image& img) {
    const Texture* t = tex(id);
    return t && t->width() == img.width && t->height() == img.height && update_texture_region(id, 0, 0, img);
}

bool GlRenderer::update_texture_region(TextureId id, int x, int y, const Image& img) {
    const Texture* t = tex(id);
    if (!t || img.empty() || x < 0 || y < 0 || x + img.width > t->width() || y + img.height > t->height()) return false;
    if (state_.tex == t || state_.mask == t) flush();
    t->fill(x, y, img);
    return true;
}

void GlRenderer::destroy_texture(TextureId id) {
    const Texture* t = tex(id);
    if (!t) return;
    if (state_.tex == t || state_.mask == t) {
        flush();
        state_ = Batch{};  // the next texture can get the same address
    }
    textures_[id - 1].reset();
}

bool GlRenderer::texture_size(TextureId id, int& w, int& h) const {
    const Texture* t = tex(id);
    if (!t) return false;
    w = t->width();
    h = t->height();
    return true;
}

bool GlRenderer::begin_frame(uint32_t clear_color) {
    if (window_.minimized()) return false;
    resize_target();
    display_.width = width();
    display_.height = height();
    if (raster_) clear(clear_color);
    in_frame_ = true;
    batch_.clear();
    clip_ = RectI{0, 0, width(), height()};
    filter_ = TextureFilter::Linear;
    dropped_alpha_ = -1;
    wrap_ = false;
    return true;
}

void GlRenderer::end_frame(Image* capture) {
    if (!in_frame_) return;
    flush();
    if (capture) {
        gl_.check("frame");  // reading waits for the card anyway
        *capture = Image(width(), height());
        capture->pixels = frame_.read();
    }
    if (raster_) {
        draw_overlay();
        flush();
        frame_.show(*window_.gl_window());
    }
    in_frame_ = false;
}

void GlRenderer::set_clip(const RectI* r) {
    flush();
    const RectI full{0, 0, width(), height()};
    clip_ = r ? intersect(*r, full) : full;
}

bool GlRenderer::start_batch(const Batch& b) {
    if (!in_frame_ || !raster_ || clip_.empty()) return false;
    if (!(b == state_) || batch_.size() >= kMaxBatch) flush();
    state_ = b;
    return true;
}

void GlRenderer::add(const Vertex2& a, const Vertex2& b, const Vertex2& c) {
    const auto snapped = [](float v) { return int32_t(std::llround(double(v) * kSub)); };
    const Vertex2* corner[3] = {&a, &b, &c};
    std::array<int32_t, 8> at{snapped(a.x), snapped(a.y), snapped(b.x), snapped(b.y), snapped(c.x), snapped(c.y)};
    int64_t area =
        (int64_t(at[2]) - at[0]) * (int64_t(at[5]) - at[1]) - (int64_t(at[3]) - at[1]) * (int64_t(at[4]) - at[0]);
    if (area == 0) return;
    if (area < 0) {
        std::swap(corner[1], corner[2]);
        std::swap(at[2], at[4]);
        std::swap(at[3], at[5]);
        area = -area;
    }
    CardTriangle t;
    t.corners = at;
    t.inverse_area = 1.0f / float(area);
    for (size_t i = 0; i < 3; ++i) {
        const Vertex2& v = *corner[i];
        t.z[i] = v.z;
        t.uv[i] = {v.u, v.v, v.u2, v.v2};
        t.colors[i] = v.color;
    }
    batch_.push_back(t);
}

void GlRenderer::set_state() const {
    frame_.bind();
    gl_.glEnable(GL_SCISSOR_TEST);
    gl_.glScissor(clip_.x, clip_.y, clip_.w, clip_.h);
    gl_.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);  // the alpha of the picture stays 255

    const DepthMode depth = state_.depth;
    if (depth == DepthMode::Off) {
        gl_.glDisable(GL_DEPTH_TEST);
    } else {
        gl_.glEnable(GL_DEPTH_TEST);
        gl_.glDepthFunc(depth == DepthMode::Once ? GL_LESS : GL_LEQUAL);
        gl_.glDepthMask(depth == DepthMode::Test ? GL_FALSE : GL_TRUE);
    }
    if (state_.blend == BlendMode::Opaque) {
        gl_.glDisable(GL_BLEND);
    } else {
        gl_.glEnable(GL_BLEND);
        if (state_.blend == BlendMode::Alpha) gl_.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        if (state_.blend == BlendMode::Additive) gl_.glBlendFunc(GL_ONE, GL_ONE);
        if (state_.blend == BlendMode::Multiply) gl_.glBlendFunc(GL_DST_COLOR, GL_ZERO);
    }
    gl_.glUniform2f(size_, GLfloat(width()), GLfloat(height()));
    gl_.glUniform4i(texturing_, state_.tex != nullptr, state_.mask != nullptr, filter_ == TextureFilter::Linear, wrap_);
    gl_.glUniform4i(mixing_, GLint(state_.blend), depth != DepthMode::Off, dropped_alpha_, 0);
    (state_.tex ? *state_.tex : white_).bind(kPictureUnit);
    (state_.mask ? *state_.mask : white_).bind(kMaskUnit);
}

void GlRenderer::flush() {
    if (batch_.empty()) return;
    set_state();
    triangles_.draw(batch_);
    batch_.clear();
}

// NOLINTBEGIN(readability-function-size): the parameters are those of Renderer.
void GlRenderer::draw_sprite(TextureId id, const RectI& src, const RectF& dst, uint32_t color, BlendMode blend) {
    const Texture* t = tex(id);
    if (!start_batch(Batch{t, nullptr, blend, DepthMode::Off})) return;
    const float w = t ? float(t->width()) : 1, h = t ? float(t->height()) : 1;
    const RectI part = t ? src : RectI{0, 0, 1, 1};
    const float u0 = float(part.x) / w, v0 = float(part.y) / h;
    const float u1 = float(part.x + part.w) / w, v1 = float(part.y + part.h) / h;
    const Vertex2 a{dst.x, dst.y, 0, u0, v0, 0, 0, color};
    const Vertex2 b{dst.x + dst.w, dst.y, 0, u1, v0, 0, 0, color};
    const Vertex2 c{dst.x + dst.w, dst.y + dst.h, 0, u1, v1, 0, 0, color};
    const Vertex2 d{dst.x, dst.y + dst.h, 0, u0, v1, 0, 0, color};
    add(a, b, c);
    add(a, c, d);
}

void GlRenderer::draw_triangles(TextureId id, const Vertex* v, int count, BlendMode blend, DepthMode depth) {
    if (count < 3 || !start_batch(Batch{tex(id), nullptr, blend, depth})) return;
    const auto wide = [](const Vertex& s) { return Vertex2{s.x, s.y, s.z, s.u, s.v, 0, 0, s.color}; };
    for (int i = 0; i + 2 < count; i += 3) add(wide(v[i]), wide(v[i + 1]), wide(v[i + 2]));
}

void GlRenderer::draw_triangles_masked(TextureId id, TextureId mask, const Vertex2* v, int count, BlendMode blend,
                                       DepthMode depth) {
    if (count < 3 || !start_batch(Batch{tex(id), tex(mask), blend, depth})) return;
    for (int i = 0; i + 2 < count; i += 3) add(v[i], v[i + 1], v[i + 2]);
}

// NOLINTEND(readability-function-size)

void GlRenderer::present_image(const Image& img) {
    if (!in_frame_ || !raster_ || img.empty()) return;
    const RectI r = fit_letterbox(img.width, img.height, width(), height());
    const TextureId id = create_texture(img);
    if (!id) return;
    const TextureFilter keep = filter_;
    set_filter(TextureFilter::Point);  // like the software renderer
    draw_sprite(id, RectI{0, 0, img.width, img.height}, RectF{float(r.x), float(r.y), float(r.w), float(r.h)},
                0xffffffffu, BlendMode::Opaque);
    destroy_texture(id);
    set_filter(keep);
}

}  // namespace

std::unique_ptr<Renderer> create_gl_renderer(Window& window, const DisplaySettings& s, std::string* error) {
    if (!window.open_gl(error)) return nullptr;
    try {
        return std::make_unique<GlRenderer>(window, s);
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return nullptr;
    }
}

bool gl_available() {
    static const bool available = [] {
        try {
            re::sdl::GlConfig config;
            config.background = true;
            const re::sdl::Window probe("sacred OpenGL probe", 16, 16, config);
            const Api gl;
            return true;
        } catch (const std::exception& e) {
            log_line("OpenGL: %s", e.what());
            return false;
        }
    }();
    return available;
}

}  // namespace sacred
