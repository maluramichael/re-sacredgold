// Metal renderer (macOS on Apple Silicon), the counterpart of the Direct3D 9 renderer. It draws into its own target
// texture and copies that into the layer of the window, so the picture survives between frames and can be read back.
//
// Same picture as the software renderer: corners snap to 1/16 pixel, texels and blending are computed with its integer
// formulas in the shader (gfx/metal_shader.h). That needs a GPU that can read the target pixel, which all Apple GPUs
// can; on others (Intel Macs) create_metal_renderer refuses and the software renderer takes over.
//
// Order of uploads: the GPU works later than the code runs, so texture contents always travel through a copy in a
// command buffer. A texture not yet drawn in this frame is filled before the frame, otherwise the drawing is
// interrupted.
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <SDL.h>
#include <SDL_metal.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <vector>

#include "core/image.h"
#include "core/log.h"
#include "gfx/metal_shader.h"
#include "gfx/renderer.h"
#include "gfx/viewport.h"
#include "platform/window.h"

namespace sacred {
namespace {

constexpr int kMaxTexture = 16384;
constexpr size_t kMaxBatch = size_t(3) * 20000;
constexpr size_t kChunkBytes = size_t(4) << 20;
constexpr size_t kMaxPendingUpload = size_t(64) << 20;
constexpr size_t kFramesInFlight = 2;

// Same layout as Params in the shader.
struct Params {
    float width = 0, height = 0;
    uint32_t blend = 0, depth = 0, textured = 0, masked = 0, linear = 0, wrap = 0, alpha_ref = 0;
    uint32_t pad = 0;
};
static_assert(sizeof(Vertex2) == 32, "the shader reads Vertex2 as it lies in memory");

uint16_t pack_4444(uint32_t p) {
    const auto nibble = [p](int shift) { return (((p >> shift) & 255u) * 15u + 127u) / 255u; };
    return uint16_t(nibble(16) << 12 | nibble(8) << 8 | nibble(0) << 4 | nibble(24));
}

class MetalRenderer final : public Renderer {
public:
    explicit MetalRenderer(Window& w) : window_(w) {}
    ~MetalRenderer() override;

    bool init(const DisplaySettings& s, std::string* error);

    const char* name() const override { return "Metal"; }
    int width() const override { return width_; }
    int height() const override { return height_; }
    const DisplaySettings& display() const override { return display_; }
    bool apply_display(const DisplaySettings& s) override;

    TextureId create_texture(const Image& img, TexelFormat fmt = TexelFormat::Argb8888) override;
    bool update_texture(TextureId id, const Image& img) override;
    bool update_texture_region(TextureId id, int x, int y, const Image& img) override;
    void destroy_texture(TextureId id) override;
    bool texture_size(TextureId id, int& w, int& h) const override;
    int max_texture_size() const override { return kMaxTexture; }

    bool begin_frame(uint32_t clear_color) override;
    void end_frame(Image* capture = nullptr) override;
    void set_clip(const RectI* r) override;
    void set_filter(TextureFilter f) override;
    void set_alpha_test(bool on, uint8_t ref = 0x40) override;
    void set_wrap(bool on) override;
    void set_raster(bool on) override;
    void draw_sprite(TextureId tex, const RectI& src, const RectF& dst, uint32_t color = 0xffffffffu,
                     BlendMode blend = BlendMode::Alpha) override;
    void draw_triangles(TextureId tex, const Vertex* v, int count, BlendMode blend = BlendMode::Opaque,
                        DepthMode depth = DepthMode::TestWrite) override;
    void draw_triangles_masked(TextureId tex, TextureId mask, const Vertex2* v, int count,
                               BlendMode blend = BlendMode::Alpha, DepthMode depth = DepthMode::Off) override;
    void present_image(const Image& img) override;

private:
    struct Tex {
        id<MTLTexture> tex = nil;
        int w = 0, h = 0;
        TexelFormat fmt = TexelFormat::Argb8888;
        uint64_t drawn = 0;  // frame that last drew it
    };
    // Everything that decides whether two draws fit into one call. Filter, wrap, alpha test and clip flush on change.
    struct Batch {
        TextureId tex = 0, mask = 0;
        BlendMode blend = BlendMode::Alpha;
        DepthMode depth = DepthMode::Off;
        bool operator==(const Batch& o) const {
            return tex == o.tex && mask == o.mask && blend == o.blend && depth == o.depth;
        }
    };
    struct Chunk {
        id<MTLBuffer> buffer = nil;
        size_t offset = 0;
    };

    bool build_pipelines(std::string* error);
    void resize_target();
    Tex* tex(TextureId id);
    const Tex* tex(TextureId id) const;
    Chunk store(const void* data, size_t bytes);
    bool upload(TextureId id, int x, int y, const Image& img);
    void submit_uploads();
    id<MTLRenderCommandEncoder> render_encoder();
    void end_encoders();
    bool start_batch(const Batch& b);
    void flush();
    void show(id<MTLCommandBuffer> commands);

    Window& window_;
    DisplaySettings display_;
    CAMetalLayer* layer_ = nil;  // nil: background mode, nothing is shown
    id<MTLDevice> device_ = nil;
    id<MTLCommandQueue> queue_ = nil;
    id<MTLRenderPipelineState> pipelines_[2] = {};  // [1]: with alpha test
    id<MTLDepthStencilState> depth_states_[4] = {};
    id<MTLTexture> target_ = nil;
    id<MTLTexture> depth_ = nil;
    id<MTLTexture> white_ = nil;  // bound where a draw has no texture
    int width_ = 0, height_ = 0;

    std::vector<Tex> textures_;  // id = index + 1, free entries have no texture
    std::vector<Vertex2> batch_;
    Batch state_;
    Chunk chunk_;  // written once from front to back; the command buffers keep it alive

    id<MTLCommandBuffer> commands_ = nil;
    id<MTLRenderCommandEncoder> render_ = nil;
    id<MTLBlitCommandEncoder> copy_ = nil;  // inside the frame
    id<MTLCommandBuffer> upload_commands_ = nil;
    id<MTLBlitCommandEncoder> upload_copy_ = nil;  // before the frame
    size_t upload_bytes_ = 0;
    std::deque<id<MTLCommandBuffer>> in_flight_;

    uint64_t frame_ = 0;
    bool in_frame_ = false;
    bool clear_ = false;  // the next render pass clears colour and depth
    uint32_t clear_color_ = 0;
    bool raster_ = true;
    bool alpha_on_ = false;
    bool wrap_ = false;
    uint8_t alpha_ref_ = 0x40;
    TextureFilter filter_ = TextureFilter::Linear;
    RectI clip_;
};

MetalRenderer::~MetalRenderer() {
    @autoreleasepool {
        end_encoders();
        submit_uploads();
        for (id<MTLCommandBuffer> c : in_flight_) [c waitUntilCompleted];
    }
}

bool MetalRenderer::init(const DisplaySettings& s, std::string* error) {
    @autoreleasepool {
        const auto fail = [error](const char* why) {
            if (error) *error = why;
            return false;
        };
        if (window_.offscreen()) {
            device_ = MTLCreateSystemDefaultDevice();
        } else {
            // The window already has a Metal layer: SDL's own renderer shows the picture of the software renderer
            // there.
            SDL_Renderer* sdl = SDL_GetRenderer(static_cast<SDL_Window*>(window_.handle()));
            layer_ = sdl ? (__bridge CAMetalLayer*)SDL_RenderGetMetalLayer(sdl) : nil;
            if (!layer_) return fail("the window has no Metal layer");
            device_ = layer_.device ? layer_.device : MTLCreateSystemDefaultDevice();
        }
        if (!device_) return fail("no Metal device");
        if (![device_ supportsFamily:MTLGPUFamilyApple1]) return fail("not an Apple GPU");
        queue_ = [device_ newCommandQueue];
        if (!queue_) return fail("no command queue");
        if (!build_pipelines(error)) return false;
        if (layer_) {
            layer_.device = device_;
            layer_.pixelFormat = MTLPixelFormatBGRA8Unorm;
            layer_.framebufferOnly = NO;  // the picture is copied into it
        }
        MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                     width:1
                                                                                    height:1
                                                                                 mipmapped:NO];
        white_ = [device_ newTextureWithDescriptor:d];
        const uint32_t white = 0xffffffffu;
        [white_ replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:&white bytesPerRow:4];
        return apply_display(s) && target_ && depth_;
    }
}

bool MetalRenderer::build_pipelines(std::string* error) {
    NSError* why = nil;
    id<MTLLibrary> lib = [device_ newLibraryWithSource:@(kMetalShader) options:nil error:&why];
    for (int i = 0; lib && i < 2; ++i) {
        const bool alpha_test = i == 1;
        MTLFunctionConstantValues* constants = [MTLFunctionConstantValues new];
        [constants setConstantValue:&alpha_test type:MTLDataTypeBool atIndex:0];
        MTLRenderPipelineDescriptor* d = [MTLRenderPipelineDescriptor new];
        d.vertexFunction = [lib newFunctionWithName:@"sacred_vertex"];
        d.fragmentFunction = [lib newFunctionWithName:@"sacred_fragment" constantValues:constants error:&why];
        d.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
        d.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
        if (d.fragmentFunction) pipelines_[i] = [device_ newRenderPipelineStateWithDescriptor:d error:&why];
    }
    if (!pipelines_[0] || !pipelines_[1]) {
        if (error) *error = std::string("shader: ") + (why ? why.localizedDescription.UTF8String : "unknown error");
        return false;
    }
    const DepthMode modes[] = {DepthMode::Off, DepthMode::TestWrite, DepthMode::Test, DepthMode::Once};
    for (DepthMode m : modes) {
        MTLDepthStencilDescriptor* d = [MTLDepthStencilDescriptor new];
        d.depthCompareFunction = m == DepthMode::Off    ? MTLCompareFunctionAlways
                                 : m == DepthMode::Once ? MTLCompareFunctionLess
                                                        : MTLCompareFunctionLessEqual;
        d.depthWriteEnabled = m == DepthMode::TestWrite || m == DepthMode::Once;
        depth_states_[size_t(m)] = [device_ newDepthStencilStateWithDescriptor:d];
    }
    return true;
}

void MetalRenderer::resize_target() {
    const int w = std::clamp(window_.width(), 1, kMaxTexture), h = std::clamp(window_.height(), 1, kMaxTexture);
    if (layer_) layer_.drawableSize = CGSizeMake(w, h);
    if (target_ && w == width_ && h == height_) return;
    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                 width:NSUInteger(w)
                                                                                height:NSUInteger(h)
                                                                             mipmapped:NO];
    d.storageMode = MTLStorageModePrivate;
    d.usage = MTLTextureUsageRenderTarget;
    target_ = [device_ newTextureWithDescriptor:d];
    d.pixelFormat = MTLPixelFormatDepth32Float;
    depth_ = [device_ newTextureWithDescriptor:d];
    width_ = w;
    height_ = h;
    clip_ = RectI{0, 0, w, h};
    clear_ = true;
    clear_color_ = 0xff000000u;
}

bool MetalRenderer::apply_display(const DisplaySettings& s) {
    if (in_frame_) return false;
    @autoreleasepool {
        DisplaySettings d = s;
        if (d.mode == WindowMode::Exclusive) {
            log_line("Metal: no exclusive full screen on this system, borderless instead");
            d.mode = WindowMode::Borderless;
        }
        if (d.mode == WindowMode::Windowed)
            window_.set_windowed(d.width, d.height);
        else
            window_.set_borderless();
        if (layer_) layer_.displaySyncEnabled = d.vsync;
        resize_target();
        d.width = width_;
        d.height = height_;
        display_ = d;
        log_line("Metal: %s, %s %dx%d, VSync %s", device_.name.UTF8String, window_mode_name(d.mode), width_, height_,
                 d.vsync ? "on" : "off");
        return true;
    }
}

MetalRenderer::Tex* MetalRenderer::tex(TextureId id) {
    if (id == 0 || id > textures_.size() || !textures_[id - 1].tex) return nullptr;
    return &textures_[id - 1];
}

const MetalRenderer::Tex* MetalRenderer::tex(TextureId id) const {
    if (id == 0 || id > textures_.size() || !textures_[id - 1].tex) return nullptr;
    return &textures_[id - 1];
}

TextureId MetalRenderer::create_texture(const Image& img, TexelFormat fmt) {
    if (img.empty()) return 0;
    if (img.width > kMaxTexture || img.height > kMaxTexture) {
        log_line("Metal: texture %dx%d is too large (at most %d)", img.width, img.height, kMaxTexture);
        return 0;
    }
    @autoreleasepool {
        MTLTextureDescriptor* d = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:fmt == TexelFormat::Argb4444 ? MTLPixelFormatABGR4Unorm
                                                                            : MTLPixelFormatBGRA8Unorm
                                         width:NSUInteger(img.width)
                                        height:NSUInteger(img.height)
                                     mipmapped:NO];
        d.storageMode = MTLStorageModePrivate;
        Tex t;
        t.tex = [device_ newTextureWithDescriptor:d];
        if (!t.tex) {
            log_line("Metal: no memory for a texture of %dx%d", img.width, img.height);
            return 0;
        }
        t.w = img.width;
        t.h = img.height;
        t.fmt = fmt;
        const auto free = std::find_if(textures_.begin(), textures_.end(), [](const Tex& e) { return !e.tex; });
        const TextureId id = TextureId(free - textures_.begin() + 1);
        if (free == textures_.end())
            textures_.push_back(t);
        else
            *free = t;
        if (upload(id, 0, 0, img)) return id;
        destroy_texture(id);
        return 0;
    }
}

bool MetalRenderer::update_texture(TextureId id, const Image& img) {
    const Tex* t = tex(id);
    return t && t->w == img.width && t->h == img.height && upload(id, 0, 0, img);
}

bool MetalRenderer::update_texture_region(TextureId id, int x, int y, const Image& img) {
    const Tex* t = tex(id);
    if (!t || img.empty() || x < 0 || y < 0 || x + img.width > t->w || y + img.height > t->h) return false;
    return upload(id, x, y, img);
}

void MetalRenderer::destroy_texture(TextureId id) {
    Tex* t = tex(id);
    if (!t) return;
    if (state_.tex == id || state_.mask == id) flush();
    *t = Tex{};  // command buffers that still use it keep it alive
}

bool MetalRenderer::texture_size(TextureId id, int& w, int& h) const {
    const Tex* t = tex(id);
    if (!t) return false;
    w = t->w;
    h = t->h;
    return true;
}

// Puts bytes where the GPU can read them. Chunks are never written twice, so nothing has to wait for the GPU.
MetalRenderer::Chunk MetalRenderer::store(const void* data, size_t bytes) {
    constexpr size_t kAlign = 256;
    if (!chunk_.buffer || chunk_.offset + bytes > chunk_.buffer.length) {
        chunk_.buffer =
            [device_ newBufferWithLength:(std::max)(bytes, kChunkBytes)
                                 options:MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined];
        chunk_.offset = 0;
        if (!chunk_.buffer) return {};
    }
    const Chunk at = chunk_;
    std::memcpy(static_cast<uint8_t*>(at.buffer.contents) + at.offset, data, bytes);
    chunk_.offset += (bytes + kAlign - 1) / kAlign * kAlign;
    return at;
}

bool MetalRenderer::upload(TextureId tex_id, int x, int y, const Image& img) {
    @autoreleasepool {
        if (state_.tex == tex_id || state_.mask == tex_id) flush();
        const Tex& t = textures_[tex_id - 1];
        const size_t count = size_t(img.width) * size_t(img.height);
        size_t texel_bytes = 4;
        Chunk from;
        if (t.fmt == TexelFormat::Argb4444) {
            std::vector<uint16_t> packed(count);
            std::transform(img.pixels.begin(), img.pixels.begin() + ptrdiff_t(count), packed.begin(), pack_4444);
            texel_bytes = 2;
            from = store(packed.data(), count * texel_bytes);
        } else {
            from = store(img.pixels.data(), count * texel_bytes);
        }
        if (!from.buffer) return false;
        id<MTLBlitCommandEncoder> copy = nil;
        if (in_frame_ && t.drawn == frame_) {
            // Already drawn in this frame with the old contents: keep the order.
            if (render_) {
                [render_ endEncoding];
                render_ = nil;
            }
            if (!copy_) copy_ = [commands_ blitCommandEncoder];
            copy = copy_;
        } else {
            if (!upload_commands_) {
                upload_commands_ = [queue_ commandBuffer];
                upload_copy_ = [upload_commands_ blitCommandEncoder];
            }
            copy = upload_copy_;
            upload_bytes_ += count * texel_bytes;
        }
        [copy copyFromBuffer:from.buffer
                   sourceOffset:from.offset
              sourceBytesPerRow:size_t(img.width) * texel_bytes
            sourceBytesPerImage:count * texel_bytes
                     sourceSize:MTLSizeMake(NSUInteger(img.width), NSUInteger(img.height), 1)
                      toTexture:t.tex
               destinationSlice:0
               destinationLevel:0
              destinationOrigin:MTLOriginMake(NSUInteger(x), NSUInteger(y), 0)];
        // Loading without drawing: hand the copies over now and then, so their buffers become free.
        if (upload_bytes_ > kMaxPendingUpload) submit_uploads();
        return true;
    }
}

void MetalRenderer::submit_uploads() {
    if (!upload_commands_) return;
    [upload_copy_ endEncoding];
    [upload_commands_ commit];
    upload_copy_ = nil;
    upload_commands_ = nil;
    upload_bytes_ = 0;
}

id<MTLRenderCommandEncoder> MetalRenderer::render_encoder() {
    if (render_) return render_;
    if (copy_) {
        [copy_ endEncoding];
        copy_ = nil;
    }
    MTLRenderPassDescriptor* d = [MTLRenderPassDescriptor renderPassDescriptor];
    const MTLLoadAction load = clear_ ? MTLLoadActionClear : MTLLoadActionLoad;
    const auto part = [this](int shift) { return double((clear_color_ >> shift) & 255u) / 255.0; };
    d.colorAttachments[0].texture = target_;
    d.colorAttachments[0].loadAction = load;
    d.colorAttachments[0].storeAction = MTLStoreActionStore;
    d.colorAttachments[0].clearColor = MTLClearColorMake(part(16), part(8), part(0), 1.0);
    d.depthAttachment.texture = depth_;
    d.depthAttachment.loadAction = load;
    d.depthAttachment.storeAction = MTLStoreActionStore;
    d.depthAttachment.clearDepth = 1.0;
    clear_ = false;
    render_ = [commands_ renderCommandEncoderWithDescriptor:d];
    [render_ setDepthClipMode:MTLDepthClipModeClamp];
    return render_;
}

void MetalRenderer::end_encoders() {
    if (render_) [render_ endEncoding];
    if (copy_) [copy_ endEncoding];
    render_ = nil;
    copy_ = nil;
}

bool MetalRenderer::begin_frame(uint32_t clear_color) {
    if (window_.minimized()) return false;
    @autoreleasepool {
        resize_target();
        if (!target_ || !depth_) return false;
        display_.width = width_;
        display_.height = height_;
        if (raster_) {
            clear_ = true;
            clear_color_ = clear_color;
        }
        commands_ = [queue_ commandBuffer];
        ++frame_;
        in_frame_ = true;
        batch_.clear();
        clip_ = RectI{0, 0, width_, height_};
        filter_ = TextureFilter::Linear;
        alpha_on_ = false;
        wrap_ = false;
        return true;
    }
}

void MetalRenderer::end_frame(Image* capture) {
    if (!in_frame_) return;
    @autoreleasepool {
        flush();
        if (clear_) render_encoder();  // nothing drawn: still clear
        end_encoders();
        const bool overlay = layer_ && raster_ && overlay_shown();
        const size_t row = size_t(width_) * 4, bytes = row * size_t(height_);
        id<MTLBuffer> read = nil;
        if (capture) {
            read = [device_ newBufferWithLength:bytes options:MTLResourceStorageModeShared];
            id<MTLBlitCommandEncoder> copy = [commands_ blitCommandEncoder];
            [copy copyFromTexture:target_
                             sourceSlice:0
                             sourceLevel:0
                            sourceOrigin:MTLOriginMake(0, 0, 0)
                              sourceSize:MTLSizeMake(NSUInteger(width_), NSUInteger(height_), 1)
                                toBuffer:read
                       destinationOffset:0
                  destinationBytesPerRow:row
                destinationBytesPerImage:bytes];
            [copy endEncoding];
        }
        if (overlay) {  // after the capture was copied
            draw_overlay();
            flush();
            end_encoders();
        }
        if (layer_ && raster_) show(commands_);
        submit_uploads();
        [commands_ commit];
        in_flight_.push_back(commands_);
        while (in_flight_.size() > (capture ? 0 : kFramesInFlight)) {
            [in_flight_.front() waitUntilCompleted];
            if (in_flight_.front().error)
                log_line("Metal: frame failed: %s", in_flight_.front().error.localizedDescription.UTF8String);
            in_flight_.pop_front();
        }
        commands_ = nil;
        in_frame_ = false;
        if (!capture) return;
        *capture = Image(width_, height_);
        std::memcpy(capture->pixels.data(), read.contents, bytes);
    }
}

void MetalRenderer::show(id<MTLCommandBuffer> commands) {
    // A hidden window gives no drawable, asking for one would only wait for the timeout.
    if (SDL_GetWindowFlags(static_cast<SDL_Window*>(window_.handle())) & SDL_WINDOW_HIDDEN) return;
    id<CAMetalDrawable> drawable = [layer_ nextDrawable];
    if (!drawable || drawable.texture.width != target_.width || drawable.texture.height != target_.height) return;
    id<MTLBlitCommandEncoder> copy = [commands blitCommandEncoder];
    [copy copyFromTexture:target_ toTexture:drawable.texture];
    [copy endEncoding];
    [commands presentDrawable:drawable];
}

void MetalRenderer::set_clip(const RectI* r) {
    flush();
    const RectI full{0, 0, width_, height_};
    clip_ = r ? intersect(*r, full) : full;
}

void MetalRenderer::set_filter(TextureFilter f) {
    if (f == filter_) return;
    flush();
    filter_ = f;
}

void MetalRenderer::set_alpha_test(bool on, uint8_t ref) {
    if (on == alpha_on_ && ref == alpha_ref_) return;
    flush();
    alpha_on_ = on;
    alpha_ref_ = ref;
}

void MetalRenderer::set_wrap(bool on) {
    if (on == wrap_) return;
    flush();
    wrap_ = on;
}

void MetalRenderer::set_raster(bool on) {
    if (on == raster_) return;
    flush();
    raster_ = on;
}

bool MetalRenderer::start_batch(const Batch& b) {
    if (!in_frame_ || !raster_ || clip_.empty()) return false;
    if (!(b == state_) || batch_.size() >= kMaxBatch) flush();
    state_ = b;
    return true;
}

void MetalRenderer::flush() {
    if (batch_.empty()) return;
    @autoreleasepool {
        const Chunk at = store(batch_.data(), batch_.size() * sizeof(Vertex2));
        const NSUInteger count = batch_.size();
        batch_.clear();
        if (!at.buffer) return;
        Tex* t = tex(state_.tex);
        Tex* m = tex(state_.mask);
        for (Tex* used : {t, m})
            if (used) used->drawn = frame_;
        Params p;
        p.width = float(width_);
        p.height = float(height_);
        p.blend = uint32_t(state_.blend);
        p.depth = uint32_t(state_.depth);
        p.textured = t != nullptr;
        p.masked = m != nullptr;
        p.linear = filter_ == TextureFilter::Linear;
        p.wrap = wrap_;
        p.alpha_ref = alpha_ref_;
        id<MTLRenderCommandEncoder> e = render_encoder();
        [e setRenderPipelineState:pipelines_[alpha_on_ ? 1 : 0]];
        [e setDepthStencilState:depth_states_[size_t(state_.depth)]];
        [e setScissorRect:MTLScissorRect{NSUInteger(clip_.x), NSUInteger(clip_.y), NSUInteger(clip_.w),
                                         NSUInteger(clip_.h)}];
        [e setVertexBuffer:at.buffer offset:at.offset atIndex:0];
        [e setVertexBytes:&p length:sizeof(p) atIndex:1];
        [e setFragmentBytes:&p length:sizeof(p) atIndex:1];
        [e setFragmentTexture:t ? t->tex : white_ atIndex:0];
        [e setFragmentTexture:m ? m->tex : white_ atIndex:1];
        [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:count];
    }
}

void MetalRenderer::draw_sprite(TextureId id, const RectI& src, const RectF& dst, uint32_t color, BlendMode blend) {
    const Tex* t = tex(id);
    if (!start_batch(Batch{t ? id : 0, 0, blend, DepthMode::Off})) return;
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (t) {
        u0 = float(src.x) / float(t->w);
        v0 = float(src.y) / float(t->h);
        u1 = float(src.x + src.w) / float(t->w);
        v1 = float(src.y + src.h) / float(t->h);
    }
    const Vertex2 a{dst.x, dst.y, 0, u0, v0, 0, 0, color};
    const Vertex2 b{dst.x + dst.w, dst.y, 0, u1, v0, 0, 0, color};
    const Vertex2 c{dst.x + dst.w, dst.y + dst.h, 0, u1, v1, 0, 0, color};
    const Vertex2 d{dst.x, dst.y + dst.h, 0, u0, v1, 0, 0, color};
    batch_.insert(batch_.end(), {a, b, c, a, c, d});
}

void MetalRenderer::draw_triangles(TextureId id, const Vertex* v, int count, BlendMode blend, DepthMode depth) {
    if (count < 3 || !start_batch(Batch{tex(id) ? id : 0, 0, blend, depth})) return;
    std::transform(v, v + count / 3 * 3, std::back_inserter(batch_),
                   [](const Vertex& s) { return Vertex2{s.x, s.y, s.z, s.u, s.v, 0, 0, s.color}; });
}

void MetalRenderer::draw_triangles_masked(TextureId id, TextureId mask, const Vertex2* v, int count, BlendMode blend,
                                          DepthMode depth) {
    if (count < 3 || !start_batch(Batch{tex(id) ? id : 0, tex(mask) ? mask : 0, blend, depth})) return;
    batch_.insert(batch_.end(), v, v + count / 3 * 3);
}

void MetalRenderer::present_image(const Image& img) {
    if (!in_frame_ || !raster_ || img.empty()) return;
    const RectI r = fit_letterbox(img.width, img.height, width_, height_);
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

std::unique_ptr<Renderer> create_metal_renderer(Window& window, const DisplaySettings& s, std::string* error) {
    auto r = std::make_unique<MetalRenderer>(window);
    if (!r->init(s, error)) return nullptr;
    return r;
}

bool metal_available() {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        return device && [device supportsFamily:MTLGPUFamilyApple1];
    }
}

}  // namespace sacred
