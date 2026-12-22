#pragma once
// Shader of the Metal renderer (gfx/metal_renderer.mm), compiled when the renderer starts. It repeats the integer
// arithmetic of the software renderer (gfx/soft_renderer.cpp: sample_linear, modulate, blend_pixel) step by step, so
// both show the same colours. The blending reads the target pixel in the shader, which every Apple GPU can do;
// fixed-function blending rounds differently.
namespace sacred {

constexpr const char* kMetalShader = R"metal(
#include <metal_stdlib>
using namespace metal;

constant bool kAlphaTest [[function_constant(0)]];
constant bool kMaskWraps = false;

struct VertexIn {
    packed_float3 pos;
    packed_float2 uv;
    packed_float2 uv2;
    uint color;  // 0xAARRGGBB
};
struct Params {
    float2 size;     // target in pixels
    uint blend;      // BlendMode
    uint depth;      // DepthMode
    uint textured;
    uint masked;
    uint linear;
    uint wrap;
    uint alpha_ref;
};
struct Varying {
    float4 pos [[position]];
    float2 uv [[center_no_perspective]];
    float2 uv2 [[center_no_perspective]];
    float4 color [[center_no_perspective]];  // 0..255
};

vertex Varying sacred_vertex(uint id [[vertex_id]], const device VertexIn* in [[buffer(0)]],
                             constant Params& p [[buffer(1)]]) {
    const VertexIn v = in[id];
    // Corners snap to 1/16 pixel like in the software renderer.
    const float2 at = round(float2(v.pos.x, v.pos.y) * 16.0f) / 16.0f;
    Varying out;
    out.pos = float4(at.x / p.size.x * 2.0f - 1.0f, 1.0f - at.y / p.size.y * 2.0f, p.depth == 0 ? 0.0f : v.pos.z, 1.0f);
    out.uv = v.uv;
    out.uv2 = v.uv2;
    out.color = float4((v.color >> 16) & 255, (v.color >> 8) & 255, v.color & 255, v.color >> 24);
    return out;
}

static int texel_index(int i, int size, bool wrap) {
    if (!wrap) return clamp(i, 0, size - 1);
    i %= size;
    return i < 0 ? i + size : i;
}
static uint4 texel(texture2d<float> t, int x, int y, bool wrap) {
    const int2 at(texel_index(x, int(t.get_width()), wrap), texel_index(y, int(t.get_height()), wrap));
    return uint4(t.read(uint2(at)) * 255.0f + 0.5f);
}
static uint4 sample_at(texture2d<float> t, float2 uv, bool linear, bool wrap) {
    const float2 size(t.get_width(), t.get_height());
    if (!linear) {
        const float2 at = floor(uv * size);
        return texel(t, int(at.x), int(at.y), wrap);
    }
    const float2 f = uv * size - 0.5f, base = floor(f);
    const uint2 w = uint2((f - base) * 256.0f + 0.5f);
    const int x = int(base.x), y = int(base.y);
    const uint4 top = texel(t, x, y, wrap) * (256 - w.x) + texel(t, x + 1, y, wrap) * w.x;
    const uint4 bottom = texel(t, x, y + 1, wrap) * (256 - w.x) + texel(t, x + 1, y + 1, wrap) * w.x;
    return min((top * (256 - w.y) + bottom * w.y + 32768) >> 16, 255u);
}

fragment float4 sacred_fragment(Varying in [[stage_in]], float4 target [[color(0)]], constant Params& p [[buffer(1)]],
                                texture2d<float> tex [[texture(0)]], texture2d<float> mask [[texture(1)]]) {
    const uint4 corner = uint4(clamp(in.color + 0.5f, 0.0f, 255.0f));
    uint4 src = corner;
    if (p.textured) src = (sample_at(tex, in.uv, p.linear, p.wrap) * corner + 127) / 255;
    if (p.masked) src.a = (sample_at(mask, in.uv2, p.linear, kMaskWraps).a * corner.a + 127) / 255;
    if (kAlphaTest && src.a <= p.alpha_ref) discard_fragment();
    const uint3 old = uint3(target.rgb * 255.0f + 0.5f);
    uint3 out = src.rgb;
    if (p.blend == 1) out = (src.rgb * src.a + old * (255 - src.a) + 127) / 255;
    if (p.blend == 2) out = min(old + (src.rgb * src.a + 127) / 255, 255u);
    if (p.blend == 3) out = (old * src.rgb + 127) / 255;
    return float4(float3(out) / 255.0f, 1.0f);
}
)metal";

}  // namespace sacred
