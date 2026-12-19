#pragma once
// Minimal double-precision vector math for the CPU reference.
// Kept dependency-free so the physics core is easy to mirror in GLSL.
#include <cmath>

namespace ophan {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;
inline constexpr double deg2rad(double d) { return d * (kPi / 180.0); }
inline constexpr double rad2deg(double r) { return r * (180.0 / kPi); }

struct Vec3 {
    double x = 0, y = 0, z = 0;
    constexpr Vec3() = default;
    constexpr Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}
    constexpr Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator-() const { return {-x, -y, -z}; }
    constexpr Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator/(double s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator*=(double s) { x *= s; y *= s; z *= s; return *this; }
};
inline constexpr Vec3 operator*(double s, const Vec3& v) { return v * s; }
inline constexpr double dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline constexpr Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(const Vec3& v) { return v / length(v); }

// Any unit vector perpendicular to n (n must be unit length).
inline Vec3 anyPerpendicular(const Vec3& n) {
    Vec3 a = std::fabs(n.x) < 0.9 ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    return normalize(cross(n, a));
}

// 3x3 matrix stored by columns. M * v maps crystal frame -> world frame.
struct Mat3 {
    Vec3 c0{1, 0, 0}, c1{0, 1, 0}, c2{0, 0, 1};
    constexpr Vec3 operator*(const Vec3& v) const { return c0 * v.x + c1 * v.y + c2 * v.z; }
    // Transpose times v (inverse for rotations): world -> crystal.
    constexpr Vec3 mulT(const Vec3& v) const { return {dot(c0, v), dot(c1, v), dot(c2, v)}; }
    constexpr Mat3 operator*(const Mat3& o) const { return {(*this) * o.c0, (*this) * o.c1, (*this) * o.c2}; }
};

inline Mat3 rotX(double a) {
    double c = std::cos(a), s = std::sin(a);
    return {{1, 0, 0}, {0, c, s}, {0, -s, c}};
}
inline Mat3 rotY(double a) {
    double c = std::cos(a), s = std::sin(a);
    return {{c, 0, -s}, {0, 1, 0}, {s, 0, c}};
}
inline Mat3 rotZ(double a) {
    double c = std::cos(a), s = std::sin(a);
    return {{c, s, 0}, {-s, c, 0}, {0, 0, 1}};
}

// Unit quaternion (x, y, z, w) -> rotation matrix.
inline Mat3 quatToMat(double x, double y, double z, double w) {
    return {{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)},
            {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)},
            {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}};
}

// World convention: +x east, +y north, +z up (zenith).
// Azimuth measured from north, clockwise toward east.
inline Vec3 dirFromAltAz(double elevRad, double azRad) {
    double ce = std::cos(elevRad);
    return {ce * std::sin(azRad), ce * std::cos(azRad), std::sin(elevRad)};
}
inline double elevationOf(const Vec3& d) { return std::asin(d.z < -1 ? -1 : (d.z > 1 ? 1 : d.z)); }
inline double azimuthOf(const Vec3& d) {
    double a = std::atan2(d.x, d.y);
    return a < 0 ? a + kTwoPi : a;
}
inline double angleBetween(const Vec3& a, const Vec3& b) {
    // Robust for small angles (atan2 of |a x b| and a.b).
    return std::atan2(length(cross(a, b)), dot(a, b));
}

}  // namespace ophan
