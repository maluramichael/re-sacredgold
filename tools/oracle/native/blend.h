// The one draw the software device of a hidden desktop gets wrong: ground transitions with two texture stages
// (colour = texture 0 x diffuse, alpha = texture 1, stage 1 colour SELECTARG2 CURRENT) come out plain white there.
// The hook draws these triangles itself into the render target. Vertices are pre-transformed (XYZRHW, diffuse, two
// UV sets, 36 bytes), drawn before the objects, so depth is left alone.
#pragma once
#include <d3d.h>
#include <cmath>

namespace blend {

struct Vertex {
    float x, y, z, rhw;
    DWORD diffuse;
    float u0, v0, u1, v1;
};
const DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2;

struct Texture {
    DDSURFACEDESC2 d;
    IDirectDrawSurface7* s = nullptr;
    bool linear = false, clamp_u = false, clamp_v = false;

    bool open(IDirect3DDevice7* dev, DWORD stage) {
        if (FAILED(dev->GetTexture(stage, &s)) || !s) return false;
        DWORD mag = 0, u = 0, v = 0;
        dev->GetTextureStageState(stage, D3DTSS_MAGFILTER, &mag);
        dev->GetTextureStageState(stage, D3DTSS_ADDRESSU, &u);
        dev->GetTextureStageState(stage, D3DTSS_ADDRESSV, &v);
        linear = mag == D3DTFG_LINEAR, clamp_u = u == D3DTADDRESS_CLAMP, clamp_v = v == D3DTADDRESS_CLAMP;
        d = {};
        d.dwSize = sizeof(d);
        return SUCCEEDED(s->Lock(nullptr, &d, DDLOCK_WAIT | DDLOCK_READONLY, nullptr));
    }
    ~Texture() {
        if (!s) return;
        s->Unlock(nullptr);
        s->Release();
    }
    static float channel(DWORD v, DWORD mask) {
        if (!mask) return 1.0f;
        unsigned long shift = 0;
        _BitScanForward(&shift, mask);
        return float((v & mask) >> shift) / float(mask >> shift);
    }
    static int wrap(int i, int n, bool clamp) {
        if (clamp) return i < 0 ? 0 : i >= n ? n - 1 : i;
        i %= n;
        return i < 0 ? i + n : i;
    }
    void texel(int x, int y, float out[4]) const {
        x = wrap(x, int(d.dwWidth), clamp_u), y = wrap(y, int(d.dwHeight), clamp_v);
        const int bytes = int(d.ddpfPixelFormat.dwRGBBitCount / 8);
        const char* p = static_cast<const char*>(d.lpSurface) + d.lPitch * y + bytes * x;
        const DWORD v = bytes == 2 ? *reinterpret_cast<const WORD*>(p) : *reinterpret_cast<const DWORD*>(p);
        out[0] = channel(v, d.ddpfPixelFormat.dwRBitMask);
        out[1] = channel(v, d.ddpfPixelFormat.dwGBitMask);
        out[2] = channel(v, d.ddpfPixelFormat.dwBBitMask);
        out[3] = channel(v, d.ddpfPixelFormat.dwRGBAlphaBitMask);
    }
    void sample(float u, float v, float out[4]) const {
        const float fx = u * d.dwWidth, fy = v * d.dwHeight;
        if (!linear) {
            texel(int(std::floor(fx)), int(std::floor(fy)), out);
            return;
        }
        const int x = int(std::floor(fx - 0.5f)), y = int(std::floor(fy - 0.5f));
        const float ax = fx - 0.5f - x, ay = fy - 0.5f - y;
        float c[4][4];
        texel(x, y, c[0]), texel(x + 1, y, c[1]), texel(x, y + 1, c[2]), texel(x + 1, y + 1, c[3]);
        for (int i = 0; i < 4; ++i)
            out[i] = (c[0][i] * (1 - ax) + c[1][i] * ax) * (1 - ay) + (c[2][i] * (1 - ax) + c[3][i] * ax) * ay;
    }
};

// Twice the signed area of (a, b, p); positive on the inner side for clockwise triangles on a y-down screen.
inline float edge(const Vertex& a, const Vertex& b, float x, float y) {
    return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
}
// Direct3D's fill rule: a pixel on an edge belongs to the triangle only for top and left edges, so that neighbours
// do not blend it twice.
inline bool top_left(const Vertex& a, const Vertex& b) { return (a.y == b.y && b.x > a.x) || b.y < a.y; }

inline void triangle(const DDSURFACEDESC2& to, const Texture& colour, const Texture& mask, Vertex a, Vertex b, Vertex c) {
    float area = edge(a, b, c.x, c.y);
    if (area == 0) return;
    if (area < 0) {
        const Vertex t = b;
        b = c, c = t, area = -area;
    }
    const float xs[3] = {a.x, b.x, c.x}, ys[3] = {a.y, b.y, c.y};
    float x0 = xs[0], x1 = xs[0], y0 = ys[0], y1 = ys[0];
    for (int i = 1; i < 3; ++i) {
        x0 = xs[i] < x0 ? xs[i] : x0, x1 = xs[i] > x1 ? xs[i] : x1;
        y0 = ys[i] < y0 ? ys[i] : y0, y1 = ys[i] > y1 ? ys[i] : y1;
    }
    const int left = x0 > 0 ? int(std::ceil(x0)) : 0, top = y0 > 0 ? int(std::ceil(y0)) : 0;
    const int right = x1 < float(to.dwWidth - 1) ? int(std::floor(x1)) : int(to.dwWidth) - 1;
    const int bottom = y1 < float(to.dwHeight - 1) ? int(std::floor(y1)) : int(to.dwHeight) - 1;
    const bool ta = top_left(b, c), tb = top_left(c, a), tc = top_left(a, b);
    for (int y = top; y <= bottom; ++y) {
        DWORD* row = reinterpret_cast<DWORD*>(static_cast<char*>(to.lpSurface) + to.lPitch * y);
        for (int x = left; x <= right; ++x) {
            const float wa = edge(b, c, float(x), float(y)), wb = edge(c, a, float(x), float(y)),
                        wc = edge(a, b, float(x), float(y));
            if (wa < 0 || wb < 0 || wc < 0 || (wa == 0 && !ta) || (wb == 0 && !tb) || (wc == 0 && !tc)) continue;
            const float la = wa / area, lb = wb / area, lc = wc / area;
            float m[4], t[4];
            mask.sample(la * a.u1 + lb * b.u1 + lc * c.u1, la * a.v1 + lb * b.v1 + lc * c.v1, m);
            if (m[3] <= 0) continue;
            colour.sample(la * a.u0 + lb * b.u0 + lc * c.u0, la * a.v0 + lb * b.v0 + lc * c.v0, t);
            DWORD out = 0;
            for (int i = 0; i < 3; ++i) {
                const int shift = 16 - 8 * i;  // red, green, blue
                const float diffuse = la * ((a.diffuse >> shift) & 255) + lb * ((b.diffuse >> shift) & 255) +
                                      lc * ((c.diffuse >> shift) & 255);
                const float under = float((row[x] >> shift) & 255);
                out |= DWORD(t[i] * diffuse * m[3] + under * (1 - m[3]) + 0.5f) << shift;
            }
            row[x] = out;
        }
    }
}

// True if the current state is the two-stage blend and the triangle list was drawn here.
inline bool draw(IDirect3DDevice7* dev, DWORD prim, DWORD fvf, const void* vertices, const WORD* indices, DWORD count) {
    if (prim != D3DPT_TRIANGLELIST || fvf != kFvf) return false;
    DWORD op = 0, arg = 0, alpha = 0;
    dev->GetTextureStageState(1, D3DTSS_COLOROP, &op);
    dev->GetTextureStageState(1, D3DTSS_COLORARG2, &arg);
    dev->GetTextureStageState(1, D3DTSS_ALPHAOP, &alpha);
    if (op != D3DTOP_SELECTARG2 || arg != D3DTA_CURRENT || alpha != D3DTOP_SELECTARG1) return false;
    Texture colour, mask;
    IDirectDrawSurface7* target = nullptr;
    if (!colour.open(dev, 0) || !mask.open(dev, 1) || FAILED(dev->GetRenderTarget(&target))) return false;
    DDSURFACEDESC2 to = {};
    to.dwSize = sizeof(to);
    const bool ok = SUCCEEDED(target->Lock(nullptr, &to, DDLOCK_WAIT, nullptr));
    if (ok) {
        const Vertex* v = static_cast<const Vertex*>(vertices);
        if (to.ddpfPixelFormat.dwRGBBitCount == 32)
            for (DWORD i = 0; i + 2 < count; i += 3)
                triangle(to, colour, mask, v[indices[i]], v[indices[i + 1]], v[indices[i + 2]]);
        target->Unlock(nullptr);
    }
    target->Release();
    return ok;
}

}  // namespace blend
