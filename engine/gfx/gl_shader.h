#pragma once
// Shader of the OpenGL renderer (gfx/gl_renderer.cpp), GLSL 3.30, compiled when the renderer starts. It repeats the
// integer arithmetic of the software renderer (gfx/soft_renderer.cpp: sample_linear, modulate) as gfx/metal_shader.h
// does. Blending is the card's: OpenGL 3.3 cannot read the target pixel, so the shader hands over whole numbers and the
// card mixes. Row 0 of the target is on top (re/gl/frame.h), so y points down.
namespace sacred {

// The numbers of a triangle come from a buffer (CardTriangle in gfx/gl_renderer.cpp) and reach every pixel unchanged:
// the pixel interpolates them itself with the formula of the software renderer. The card's own interpolation rounds
// differently, which shows where a sample falls exactly between two texels.
constexpr const char* kGlVertex = R"glsl(
uniform isamplerBuffer triangles;
uniform vec2 size;     // target in pixels
uniform ivec4 mixing;  // BlendMode, 1 with depth test, alpha that is still dropped (-1: none)
flat out ivec4 corner_ab;   // in 1/16 pixel
flat out ivec2 corner_c;
flat out vec4 uv_a, uv_ab, uv_ac;  // of the picture and of the mask: at corner a, from a to b, from a to c
flat out vec4 color_a, color_ab, color_ac;  // 0..255
flat out float inverse_area;

vec4 color_of(int argb) {
    return vec4(argb >> 16 & 255, argb >> 8 & 255, argb & 255, argb >> 24 & 255);
}

void main() {
    int first = gl_VertexID / 3 * 7;
    ivec4 ab = texelFetch(triangles, first), c = texelFetch(triangles, first + 1);
    vec4 z = intBitsToFloat(texelFetch(triangles, first + 2));  // of the corners, then the inverse area
    ivec4 argb = texelFetch(triangles, first + 6);
    int corner = gl_VertexID % 3;
    vec2 at = vec2(corner == 0 ? ab.xy : corner == 1 ? ab.zw : c.xy) / 16.0;
    gl_Position = vec4(at / size * 2.0 - 1.0, mixing.y != 0 ? z[corner] * 2.0 - 1.0 : 0.0, 1.0);
    corner_ab = ab;
    corner_c = c.xy;
    inverse_area = z.w;
    uv_a = intBitsToFloat(texelFetch(triangles, first + 3));
    uv_ab = intBitsToFloat(texelFetch(triangles, first + 4)) - uv_a;
    uv_ac = intBitsToFloat(texelFetch(triangles, first + 5)) - uv_a;
    color_a = color_of(argb.x);
    color_ab = color_of(argb.y) - color_a;
    color_ac = color_of(argb.z) - color_a;
}
)glsl";

constexpr const char* kGlFragment = R"glsl(
flat in ivec4 corner_ab;
flat in ivec2 corner_c;
flat in vec4 uv_a, uv_ab, uv_ac;
flat in vec4 color_a, color_ab, color_ac;
flat in float inverse_area;
uniform sampler2D picture;
uniform sampler2D mask;
uniform ivec4 texturing;  // textured, masked, linear, wrap
uniform ivec4 mixing;
layout(location = 0) out vec4 pixel;

// Twice the area between an edge and the middle of the pixel, in 1/256 pixel. Whole numbers are exact: products that run
// over come back in the difference, which is at most twice the area of the triangle. Beyond 32 bits (a triangle over
// more than 5000x3300 pixels) it is rounded.
float edge(ivec2 from, ivec2 to, ivec2 at) {
    ivec2 along = to - from, across = at - from;
    if (inverse_area < 1.0 / 4294967296.0) return float(along.x) * float(across.y) - float(along.y) * float(across.x);
    return float(uint(along.x * across.y - along.y * across.x));
}

const bool MASK_WRAPS = false;

// x / 255 for whole numbers up to 65535, without the division, which a driver on the processor does one by one.
uvec4 by_255(uvec4 x) {
    return x * 32897u >> 23u;
}
int texel_index(int i, int count, bool wrap) {
    return wrap ? i - count * int(floor(float(i) / float(count))) : clamp(i, 0, count - 1);
}
uvec4 texel(sampler2D image, int x, int y, bool wrap) {
    ivec2 count = textureSize(image, 0), at = ivec2(texel_index(x, count.x, wrap), texel_index(y, count.y, wrap));
    return uvec4(texelFetch(image, at, 0) * 255.0 + 0.5);
}
uvec4 sample_at(sampler2D image, vec2 at, bool wrap) {
    vec2 count = vec2(textureSize(image, 0));
    if (texturing.z == 0) {
        ivec2 nearest = ivec2(floor(at * count));
        return texel(image, nearest.x, nearest.y, wrap);
    }
    vec2 f = at * count - 0.5, base = floor(f);
    uvec2 w = uvec2((f - base) * 256.0 + 0.5);
    int x = int(base.x), y = int(base.y);
    uvec4 top = texel(image, x, y, wrap) * (256u - w.x) + texel(image, x + 1, y, wrap) * w.x;
    uvec4 bottom = texel(image, x, y + 1, wrap) * (256u - w.x) + texel(image, x + 1, y + 1, wrap) * w.x;
    return min((top * (256u - w.y) + bottom * w.y + 32768u) >> 16u, 255u);
}

void main() {
    ivec2 at = ivec2(gl_FragCoord.xy) * 16 + 8;
    float b = edge(corner_c, corner_ab.xy, at) * inverse_area, c = edge(corner_ab.xy, corner_ab.zw, at) * inverse_area;
    vec4 uv = uv_a + b * uv_ab + c * uv_ac;
    uvec4 corner = uvec4(clamp(color_a + b * color_ab + c * color_ac + 0.5, 0.0, 255.0));
    uvec4 src = corner;
    if (texturing.x != 0) src = by_255(sample_at(picture, uv.xy, texturing.w != 0) * corner + 127u);
    if (texturing.y != 0) src.a = by_255(sample_at(mask, uv.zw, MASK_WRAPS) * corner + 127u).a;
    if (int(src.a) <= mixing.z) discard;
    if (mixing.x == 2) src.rgb = by_255(src * src.a + 127u).rgb;  // Additive: only the sum is left to the card
    pixel = vec4(src) / 255.0;
}
)glsl";

}  // namespace sacred
