// Minimal rigid-transform maths. Right-handed, +Y up, -Z forward (same as OpenVR).
#pragma once

#include <cmath>

namespace anycockpit {

constexpr float kPi = 3.14159265358979f, kDegreesPerRadian = 180.0f / kPi;

struct Vec3 { float x = 0, y = 0, z = 0; bool operator==(const Vec3&) const = default; };

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 unit(Vec3 a) {  // the same direction, of length 1; only nothing stays nothing: the normals of tiny faces are made of very short ones
    const float l = length(a);
    return l > 0 ? a * (1 / l) : a;
}

// m[row][col]; the columns are the local axes expressed in the parent space. Of length 1, except in scaled().
struct Pose {
    float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Vec3 p;

    Vec3 rotate(Vec3 v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    Vec3 apply(Vec3 v) const { return rotate(v) + p; }
    bool operator==(const Pose&) const = default;
};

inline Pose operator*(const Pose& a, const Pose& b) {
    Pose r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            r.m[i][j] = 0;
            for (int k = 0; k < 3; ++k) r.m[i][j] += a.m[i][k] * b.m[k][j];
        }
    r.p = a.apply(b.p);
    return r;
}

inline Pose inverse(const Pose& a) {
    Pose r;
    float size = dot({a.m[0][0], a.m[1][0], a.m[2][0]}, {a.m[0][0], a.m[1][0], a.m[2][0]});  // squared
    if (std::fabs(size - 1) < 1e-3f) size = 1;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[j][i] / size;
    r.p = r.rotate(a.p) * -1.0f;
    return r;
}

inline Pose translation(Vec3 p) {
    Pose r;
    r.p = p;
    return r;
}

// Makes everything so many times as large. inverse() of a product with it is right too.
inline Pose scaled(float s) {
    Pose r;
    r.m[0][0] = r.m[1][1] = r.m[2][2] = s;
    return r;
}
inline Pose stretched(Vec3 by) {  // not alike in every direction: only to draw with, inverse() is wrong
    Pose r;
    r.m[0][0] = by.x, r.m[1][1] = by.y, r.m[2][2] = by.z;
    return r;
}

// The same place and direction without the size.
inline Pose rigid(Pose a) {
    const float s = length({a.m[0][0], a.m[1][0], a.m[2][0]});
    if (std::fabs(s - 1) < 1e-4f) return a;
    for (auto& row : a.m)
        for (float& v : row) v /= s;
    return a;
}

// Rotation about a unit axis, degrees.
inline Pose rotation(Vec3 a, float deg) {
    const float rad = deg / kDegreesPerRadian;
    const float c = std::cos(rad), s = std::sin(rad), t = 1 - c;
    Pose r;
    r.m[0][0] = t * a.x * a.x + c;       r.m[0][1] = t * a.x * a.y - s * a.z; r.m[0][2] = t * a.x * a.z + s * a.y;
    r.m[1][0] = t * a.x * a.y + s * a.z; r.m[1][1] = t * a.y * a.y + c;       r.m[1][2] = t * a.y * a.z - s * a.x;
    r.m[2][0] = t * a.x * a.z - s * a.y; r.m[2][1] = t * a.y * a.z + s * a.x; r.m[2][2] = t * a.z * a.z + c;
    return r;
}

// The same turn, but only this share of it: 0 none .. 1 all.
inline Pose part_of_turn(const Pose& a, float share) {
    const float c = (a.m[0][0] + a.m[1][1] + a.m[2][2] - 1) / 2;
    Vec3 axis{a.m[2][1] - a.m[1][2], a.m[0][2] - a.m[2][0], a.m[1][0] - a.m[0][1]};
    if (c < -0.999f) {  // half a turn: the axis is what the turn leaves as it is
        int k = 0;
        for (int i = 1; i < 3; ++i)
            if (a.m[i][i] > a.m[k][k]) k = i;
        axis = {a.m[0][k] + (k == 0), a.m[1][k] + (k == 1), a.m[2][k] + (k == 2)};
    }
    if (length(axis) < 1e-5f) return {};
    return rotation(unit(axis), std::acos(std::fmax(-1.0f, std::fmin(1.0f, c))) * kDegreesPerRadian * share);
}

// The same turn about an axis through this point.
inline Pose about(Vec3 pivot, const Pose& turn) { return translation(pivot) * turn * translation(pivot * -1.0f); }

// Frustum given by the tangents of its sides; left and down are negative.
struct Fov { float left = -1, right = 1, down = -1, up = 1; };

}  // namespace anycockpit
