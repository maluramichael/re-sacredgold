#pragma once
// Kleine Vektor- und Matrixhilfen für Modelle, Animation und den Software-Rasterizer.
// Spaltenvektoren: p' = M * p. Mat34 ist eine affine 3x4-Matrix, Zeilen nacheinander (m[0..3] erste Zeile).
#include <cmath>

namespace sacred {

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
};

inline Vec3 operator+(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 operator-(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 operator*(Vec3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) {
    return std::sqrt(dot(a, a));
}
inline Vec3 normalize(Vec3 a) {
    const float l = length(a);
    return l > 1e-12f ? a * (1.0f / l) : Vec3{0, 0, 0};
}

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};

// Falschmeldung: Quat hat Vorgaben, und Rotationskurven haben immer vier Werte je Schlüssel (grn.cpp).
inline float dot(const Quat& a, const Quat& b) {
    // NOLINTNEXTLINE(clang-analyzer-core.UndefinedBinaryOperatorResult): alle Werte sind belegt (siehe oben).
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}
inline Quat normalize(Quat q) {
    const float l = std::sqrt(dot(q, q));
    if (l < 1e-12f) return Quat{};
    const float s = 1.0f / l;
    return {q.x * s, q.y * s, q.z * s, q.w * s};
}

// 3x3, Zeilen nacheinander. Granny speichert Skalierung/Scherung als 9 Floats; alle Matrizen im Spiel sind
// symmetrisch (OpenSacred docs/02 §4.2), Zeilen oder Spalten ist damit gleich.
struct Mat3 {
    float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
};

struct Mat34 {
    float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

    Vec3 transform_point(Vec3 p) const {
        return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7],
                m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]};
    }
    Vec3 transform_vector(Vec3 v) const {
        return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[4] * v.x + m[5] * v.y + m[6] * v.z,
                m[8] * v.x + m[9] * v.y + m[10] * v.z};
    }
};

inline Mat34 operator*(const Mat34& a, const Mat34& b) {
    Mat34 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j) {
            float s =
                a.m[i * 4 + 0] * b.m[0 * 4 + j] + a.m[i * 4 + 1] * b.m[1 * 4 + j] + a.m[i * 4 + 2] * b.m[2 * 4 + j];
            if (j == 3) s += a.m[i * 4 + 3];
            r.m[i * 4 + j] = s;
        }
    }
    return r;
}

// Rotationsmatrix eines (nicht zwingend normierten) Quaternions x, y, z, w.
inline Mat3 quat_to_mat3(Quat q) {
    q = normalize(q);
    const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    Mat3 r;
    r.m[0] = 1 - 2 * (yy + zz);
    r.m[1] = 2 * (xy - wz);
    r.m[2] = 2 * (xz + wy);
    r.m[3] = 2 * (xy + wz);
    r.m[4] = 1 - 2 * (xx + zz);
    r.m[5] = 2 * (yz - wx);
    r.m[6] = 2 * (xz - wy);
    r.m[7] = 2 * (yz + wx);
    r.m[8] = 1 - 2 * (xx + yy);
    return r;
}

inline Mat3 operator*(const Mat3& a, const Mat3& b) {
    Mat3 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            r.m[i * 3 + j] =
                a.m[i * 3 + 0] * b.m[0 * 3 + j] + a.m[i * 3 + 1] * b.m[1 * 3 + j] + a.m[i * 3 + 2] * b.m[2 * 3 + j];
    return r;
}

// T * R * SS als affine Matrix (Reihenfolge der Ruhelage, OpenSacred docs/02 §4.2 "parent · (T · R · SS)").
inline Mat34 compose_trs(Vec3 t, Quat r, const Mat3& ss) {
    const Mat3 rs = quat_to_mat3(r) * ss;
    Mat34 m;
    for (int i = 0; i < 3; ++i) {
        m.m[i * 4 + 0] = rs.m[i * 3 + 0];
        m.m[i * 4 + 1] = rs.m[i * 3 + 1];
        m.m[i * 4 + 2] = rs.m[i * 3 + 2];
    }
    m.m[3] = t.x;
    m.m[7] = t.y;
    m.m[11] = t.z;
    return m;
}

// Drehung um die Achsen, Winkel im Bogenmaß: erst um x, dann um y, dann um z.
inline Mat34 rotation_xyz(Vec3 a) {
    const float cx = std::cos(a.x), sx = std::sin(a.x), cy = std::cos(a.y), sy = std::sin(a.y), cz = std::cos(a.z),
                sz = std::sin(a.z);
    Mat34 rx, ry, rz;
    rx.m[5] = cx, rx.m[6] = -sx, rx.m[9] = sx, rx.m[10] = cx;
    ry.m[0] = cy, ry.m[2] = sy, ry.m[8] = -sy, ry.m[10] = cy;
    rz.m[0] = cz, rz.m[1] = -sz, rz.m[4] = sz, rz.m[5] = cz;
    return rz * (ry * rx);
}

// Inverse einer affinen Matrix (allgemeiner 3x3-Teil). Bei singulärer Matrix die Einheitsmatrix.
inline Mat34 inverse(const Mat34& a) {
    const float* m = a.m;
    const float c00 = m[5] * m[10] - m[6] * m[9];
    const float c01 = m[6] * m[8] - m[4] * m[10];
    const float c02 = m[4] * m[9] - m[5] * m[8];
    const float det = m[0] * c00 + m[1] * c01 + m[2] * c02;
    if (std::fabs(det) < 1e-20f) return Mat34{};
    const float id = 1.0f / det;
    Mat34 r;
    r.m[0] = c00 * id;
    r.m[1] = (m[2] * m[9] - m[1] * m[10]) * id;
    r.m[2] = (m[1] * m[6] - m[2] * m[5]) * id;
    r.m[4] = c01 * id;
    r.m[5] = (m[0] * m[10] - m[2] * m[8]) * id;
    r.m[6] = (m[2] * m[4] - m[0] * m[6]) * id;
    r.m[8] = c02 * id;
    r.m[9] = (m[1] * m[8] - m[0] * m[9]) * id;
    r.m[10] = (m[0] * m[5] - m[1] * m[4]) * id;
    const Vec3 t{m[3], m[7], m[11]};
    r.m[3] = -(r.m[0] * t.x + r.m[1] * t.y + r.m[2] * t.z);
    r.m[7] = -(r.m[4] * t.x + r.m[5] * t.y + r.m[6] * t.z);
    r.m[11] = -(r.m[8] * t.x + r.m[9] * t.y + r.m[10] * t.z);
    return r;
}

}  // namespace sacred
