#pragma once

// Small dependency-free 3D math helpers. Matrices are column-major (Vulkan/GLSL).
// Projection is right-handed with Vulkan clip-space depth [0, 1] and a flipped Y
// axis so world +Y appears up on a top-left Vulkan viewport.

#include <cmath>
#include <cstring>
#include <algorithm>

namespace ld {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator/(Vec3 a, float s) { return {a.x / s, a.y / s, a.z / s}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(Vec3 v) {
    const float len = length(v);
    return len > 1e-8f ? v / len : Vec3{0.0f, 1.0f, 0.0f};
}

inline void mat4Identity(float* m) {
    std::memset(m, 0, sizeof(float) * 16);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

inline void mat4Multiply(const float* a, const float* b, float* out) {
    float r[16];
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            r[col * 4 + row] = a[0 * 4 + row] * b[col * 4 + 0] +
                               a[1 * 4 + row] * b[col * 4 + 1] +
                               a[2 * 4 + row] * b[col * 4 + 2] +
                               a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
    std::memcpy(out, r, sizeof(r));
}

inline void mat4Perspective(float fovyRadians, float aspect, float nearZ, float farZ, float* out) {
    std::memset(out, 0, sizeof(float) * 16);
    const float f = 1.0f / std::tan(fovyRadians * 0.5f);
    out[0] = f / aspect;
    out[5] = -f; // Vulkan Y flip so +Y is up on screen.
    out[10] = farZ / (nearZ - farZ);
    out[11] = (farZ * nearZ) / (nearZ - farZ);
    out[14] = -1.0f;
}

inline void mat4LookAt(Vec3 eye, Vec3 target, Vec3 up, float* out) {
    const Vec3 f = normalize(target - eye);
    const Vec3 s = normalize(cross(f, up));
    const Vec3 u = cross(s, f);
    std::memset(out, 0, sizeof(float) * 16);
    out[0] = s.x; out[4] = s.y; out[8] = s.z;  out[12] = -dot(s, eye);
    out[1] = u.x; out[5] = u.y; out[9] = u.z;  out[13] = -dot(u, eye);
    out[2] = -f.x; out[6] = -f.y; out[10] = -f.z; out[14] = dot(f, eye);
    out[15] = 1.0f;
}

inline bool mat4Inverse(const float* m, float* inv) {
    float aug[4][8];
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            aug[r][c] = m[c * 4 + r];
            aug[r][c + 4] = (r == c) ? 1.0f : 0.0f;
        }
    }
    for (int c = 0; c < 4; ++c) {
        int pivot = c;
        float best = std::fabs(aug[c][c]);
        for (int r = c + 1; r < 4; ++r) {
            const float v = std::fabs(aug[r][c]);
            if (v > best) { best = v; pivot = r; }
        }
        if (best < 1e-12f) return false;
        if (pivot != c) {
            for (int k = 0; k < 8; ++k) std::swap(aug[pivot][k], aug[c][k]);
        }
        const float div = aug[c][c];
        for (int k = 0; k < 8; ++k) aug[c][k] /= div;
        for (int r = 0; r < 4; ++r) {
            if (r == c) continue;
            const float factor = aug[r][c];
            if (factor == 0.0f) continue;
            for (int k = 0; k < 8; ++k) aug[r][k] -= factor * aug[c][k];
        }
    }
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) inv[c * 4 + r] = aug[r][c + 4];
    }
    return true;
}

inline float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

} // namespace ld
