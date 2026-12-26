#pragma once

/*
 * double-precision math with three.js semantics for the ProcThreeTree port.
 *
 * Conventions (verified against three.js r187):
 *  - Vector3, Quaternion [x, y, z, w] and Euler 'XYZ' (Rx*Ry*Rz) match
 *    three.js exactly; applyAxisAngle goes through Quaternion.setFromAxisAngle.
 *  - Color hex parsing applies the sRGB transfer function (the working space is
 *    linear-sRGB, ColorManagement enabled by default), and convertLinearToSRGB
 *    applies the inverse transfer directly - both are the r187 piecewise
 *    approximations, not exact gamma 2.2.
 */

#include <algorithm>
#include <cmath>
#include <limits>

namespace engine::proctree::math {

constexpr double kPi = 3.14159265358979323846;

inline double clamp01(double x) { return std::min(1.0, std::max(0.0, x)); }
inline double jsMin(double a, double b) {
    if (std::isnan(a) || std::isnan(b)) return std::numeric_limits<double>::quiet_NaN();
    return b < a ? b : a;
}
inline double jsMax(double a, double b) {
    if (std::isnan(a) || std::isnan(b)) return std::numeric_limits<double>::quiet_NaN();
    return b > a ? b : a;
}
/* JS Math.max(0, Math.min(1, x)) — propagates NaN like JS. */
inline double jsClamp01(double x) { return jsMax(0.0, jsMin(1.0, x)); }
inline double mix(double a, double b, double t) { return a + (b - a) * t; }
inline double smooth(double x) { return x * x * (3.0 - 2.0 * x); }
/* JS Math.hypot(a, b, c) — three.js / JS spec scale to avoid overflow. */
inline double hypot3(double a, double b, double c) { return std::hypot(a, b, c); }
/* JS Math.round: ties toward +Infinity (std::round does the same for this range). */
inline double jsRound(double x) { return std::floor(x + 0.5); }

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    /* Identity token for the grow.js WeakMap emulation (origins/attachments). */
    uint32_t tag = 0;

    Vec3() = default;
    Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    Vec3 clone() const {
        Vec3 v = *this;
        v.tag = 0;
        return v;
    }
    Vec3& set(double x_, double y_, double z_) {
        x = x_;
        y = y_;
        z = z_;
        return *this;
    }
    Vec3& setScalar(double s) { return set(s, s, s); }
    Vec3& copy(const Vec3& v) { return set(v.x, v.y, v.z); }
    Vec3& setX(double x_) { x = x_; return *this; }
    Vec3& setY(double y_) { y = y_; return *this; }
    Vec3& setZ(double z_) { z = z_; return *this; }
    Vec3& fromArray(const float* a, size_t i) {
        return set(static_cast<double>(a[i]), static_cast<double>(a[i + 1]),
                   static_cast<double>(a[i + 2]));
    }
    void toArray(float* a, size_t i) const {
        a[i] = static_cast<float>(x);
        a[i + 1] = static_cast<float>(y);
        a[i + 2] = static_cast<float>(z);
    }
    Vec3& subVectors(const Vec3& a, const Vec3& b) {
        return set(a.x - b.x, a.y - b.y, a.z - b.z);
    }
    Vec3& setLength(double l) {
        const double len = length();
        return multiplyScalar(len != 0.0 ? l / len : 0.0);
    }
    Vec3& clampLength(double lo, double hi) {
        const double len = length();
        return multiplyScalar(len != 0.0 ? std::min(hi, std::max(lo, len)) / len : 0.0);
    }

    Vec3& add(const Vec3& v) {
        x += v.x;
        y += v.y;
        z += v.z;
        return *this;
    }
    Vec3& sub(const Vec3& v) {
        x -= v.x;
        y -= v.y;
        z -= v.z;
        return *this;
    }
    Vec3& addScaledVector(const Vec3& v, double s) {
        x += v.x * s;
        y += v.y * s;
        z += v.z * s;
        return *this;
    }
    Vec3& multiplyScalar(double s) {
        x *= s;
        y *= s;
        z *= s;
        return *this;
    }
    Vec3& divideScalar(double s) { return multiplyScalar(1.0 / s); }
    Vec3& negate() { return multiplyScalar(-1.0); }

    double dot(const Vec3& v) const { return x * v.x + y * v.y + z * v.z; }
    Vec3& cross(const Vec3& v) {
        const double ax = x, ay = y, az = z;
        const double bx = v.x, by = v.y, bz = v.z;
        x = ay * bz - az * by;
        y = az * bx - ax * bz;
        z = ax * by - ay * bx;
        return *this;
    }
    Vec3& crossVectors(const Vec3& a, const Vec3& b) {
        const double ax = a.x, ay = a.y, az = a.z;
        const double bx = b.x, by = b.y, bz = b.z;
        x = ay * bz - az * by;
        y = az * bx - ax * bz;
        z = ax * by - ay * bx;
        return *this;
    }
    double length() const { return std::sqrt(x * x + y * y + z * z); }
    double lengthSq() const { return x * x + y * y + z * z; }
    Vec3& normalize() {
        const double l = length();
        return divideScalar(l != 0.0 ? l : 1.0);
    }
    double distanceTo(const Vec3& v) const {
        return std::sqrt((x - v.x) * (x - v.x) + (y - v.y) * (y - v.y) + (z - v.z) * (z - v.z));
    }
    Vec3& lerp(const Vec3& v, double alpha) {
        x += (v.x - x) * alpha;
        y += (v.y - y) * alpha;
        z += (v.z - z) * alpha;
        return *this;
    }
    Vec3& applyQuaternion(const struct Quat& q);
    Vec3& applyAxisAngle(const Vec3& axis, double angle);
    Vec3& applyEuler(const struct Euler& euler);
    double getComponent(int i) const { return i == 0 ? x : (i == 1 ? y : z); }
};

struct Quat {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double w = 1.0;

    Quat& set(double x_, double y_, double z_, double w_) {
        x = x_;
        y = y_;
        z = z_;
        w = w_;
        return *this;
    }
    Quat& copy(const Quat& q) { return set(q.x, q.y, q.z, q.w); }

    /* three.js Quaternion.setFromEuler, order 'XYZ'. */
    Quat& setFromEulerXYZ(double ex, double ey, double ez) {
        const double c1 = std::cos(ex * 0.5), c2 = std::cos(ey * 0.5), c3 = std::cos(ez * 0.5);
        const double s1 = std::sin(ex * 0.5), s2 = std::sin(ey * 0.5), s3 = std::sin(ez * 0.5);
        x = s1 * c2 * c3 + c1 * s2 * s3;
        y = c1 * s2 * c3 - s1 * c2 * s3;
        z = c1 * c2 * s3 + s1 * s2 * c3;
        w = c1 * c2 * c3 - s1 * s2 * s3;
        return *this;
    }
    /* three.js Quaternion.setFromAxisAngle; axis is expected normalised. */
    Quat& setFromAxisAngle(const Vec3& axis, double angle) {
        const double half = angle / 2.0;
        const double s = std::sin(half);
        x = axis.x * s;
        y = axis.y * s;
        z = axis.z * s;
        w = std::cos(half);
        return *this;
    }
    /* three.js Quaternion.setFromUnitVectors. */
    Quat& setFromUnitVectors(const Vec3& vFrom, const Vec3& vTo) {
        double r = vFrom.dot(vTo) + 1.0;
        if (r < 1e-8) {
            r = 0.0;
            if (std::fabs(vFrom.x) > std::fabs(vFrom.z)) {
                x = -vFrom.y;
                y = vFrom.x;
                z = 0.0;
                w = r;
            } else {
                x = 0.0;
                y = -vFrom.z;
                z = vFrom.y;
                w = r;
            }
        } else {
            Vec3 c;
            c.crossVectors(vFrom, vTo);
            x = c.x;
            y = c.y;
            z = c.z;
            w = r;
        }
        return normalize();
    }
    Quat& normalize() {
        const double l = std::sqrt(x * x + y * y + z * z + w * w);
        if (l == 0.0) {
            x = y = z = 0.0;
            w = 1.0;
        } else {
            x /= l;
            y /= l;
            z /= l;
            w /= l;
        }
        return *this;
    }
    /* this = a * b (three.js multiplyQuaternions). */
    Quat& multiplyQuaternions(const Quat& a, const Quat& b) {
        const double qax = a.x, qay = a.y, qaz = a.z, qaw = a.w;
        const double qbx = b.x, qby = b.y, qbz = b.z, qbw = b.w;
        x = qax * qbw + qaw * qbx + qay * qbz - qaz * qby;
        y = qay * qbw + qaw * qby + qaz * qbx - qax * qbz;
        z = qaz * qbw + qaw * qbz + qax * qby - qay * qbx;
        w = qaw * qbw - qax * qbx - qay * qby - qaz * qbz;
        return *this;
    }
    /* three.js Euler.setFromQuaternion(makeRotationFromQuaternion(q), 'XYZ'). */
    Vec3 toEulerXYZ() const {
        const double x2 = x + x, y2 = y + y, z2 = z + z;
        const double xx = x * x2, xy = x * y2, xz = x * z2;
        const double yy = y * y2, yz = y * z2, zz = z * z2;
        const double wx = w * x2, wy = w * y2, wz = w * z2;
        const double m11 = 1.0 - (yy + zz);
        const double m12 = xy - wz;
        const double m13 = xz + wy;
        const double m22 = 1.0 - (xx + zz);
        const double m23 = yz - wx;
        const double m32 = yz + wx;
        const double m33 = 1.0 - (xx + yy);
        Vec3 e;
        e.y = std::asin(std::max(-1.0, std::min(1.0, m13)));
        if (std::fabs(m13) < 0.9999999) {
            e.x = std::atan2(-m23, m33);
            e.z = std::atan2(-m12, m11);
        } else {
            e.x = std::atan2(m32, m22);
            e.z = 0.0;
        }
        return e;
    }
};

struct Euler {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline Vec3& Vec3::applyQuaternion(const Quat& q) {
    /* three.js Vector3.applyQuaternion */
    const double qx = q.x, qy = q.y, qz = q.z, qw = q.w;
    const double vx = x, vy = y, vz = z;
    const double tx = 2.0 * (qy * vz - qz * vy);
    const double ty = 2.0 * (qz * vx - qx * vz);
    const double tz = 2.0 * (qx * vy - qy * vx);
    x = vx + qw * tx + qy * tz - qz * ty;
    y = vy + qw * ty + qz * tx - qx * tz;
    z = vz + qw * tz + qx * ty - qy * tx;
    return *this;
}

inline Vec3& Vec3::applyAxisAngle(const Vec3& axis, double angle) {
    Quat q;
    q.setFromAxisAngle(axis, angle);
    return applyQuaternion(q);
}

inline Vec3& Vec3::applyEuler(const Euler& euler) {
    Quat q;
    q.setFromEulerXYZ(euler.x, euler.y, euler.z);
    return applyQuaternion(q);
}

// ── Color (three.js Color, sRGB hex ↔ linear working space) ─────────────────

inline double srgbToLinear(double c) {
    return c < 0.04045 ? c * 0.0773993808
                       : std::pow(c * 0.9478672986 + 0.0521327014, 2.4);
}

inline double linearToSrgb(double c) {
    return c < 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 0.41666) - 0.055;
}

struct Color {
    double r = 1.0;
    double g = 1.0;
    double b = 1.0;

    /* new THREE.Color(hexString): channels /255, converted sRGB→linear. */
    static Color fromHex(const char* style) {
        Color c;
        if (!style) return c;
        const char* s = style;
        unsigned hex = 0;
        int digits = 0;
        if (*s == '#') s++;
        for (; *s; s++) {
            const char ch = *s;
            unsigned v = 0;
            if (ch >= '0' && ch <= '9') v = static_cast<unsigned>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') v = static_cast<unsigned>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') v = static_cast<unsigned>(ch - 'A' + 10);
            else break;
            hex = (hex << 4) | v;
            digits++;
        }
        if (digits == 3) {
            // Short hex: each digit expands as digit * 17, matching three.js /15.
            const unsigned hi = hex >> 8 & 0xF, mid = hex >> 4 & 0xF, lo = hex & 0xF;
            c.r = srgbToLinear(static_cast<double>(hi) / 15.0);
            c.g = srgbToLinear(static_cast<double>(mid) / 15.0);
            c.b = srgbToLinear(static_cast<double>(lo) / 15.0);
            return c;
        }
        c.r = srgbToLinear(static_cast<double>(hex >> 16 & 255) / 255.0);
        c.g = srgbToLinear(static_cast<double>(hex >> 8 & 255) / 255.0);
        c.b = srgbToLinear(static_cast<double>(hex & 255) / 255.0);
        return c;
    }

    Color toSrgb() const { return {linearToSrgb(r), linearToSrgb(g), linearToSrgb(b)}; }
    void toArray(double out[3]) const {
        out[0] = r;
        out[1] = g;
        out[2] = b;
    }
    Color& setRGB(double r_, double g_, double b_) {
        r = r_;
        g = g_;
        b = b_;
        return *this;
    }
    Color& setScalar(double s) { return setRGB(s, s, s); }
    Color& copy(const Color& c) { return setRGB(c.r, c.g, c.b); }
    Color& fromArray(const double* a) { return setRGB(a[0], a[1], a[2]); }
    Color& multiply(const Color& c) {
        r *= c.r;
        g *= c.g;
        b *= c.b;
        return *this;
    }

    /* three.js Color.lerp / multiplyScalar / convertLinearToSRGB. */
    Color& lerp(const Color& color, double alpha) {
        r += (color.r - r) * alpha;
        g += (color.g - g) * alpha;
        b += (color.b - b) * alpha;
        return *this;
    }
    Color& multiplyScalar(double s) {
        r *= s;
        g *= s;
        b *= s;
        return *this;
    }
    Color& convertLinearToSRGB() {
        r = linearToSrgb(r);
        g = linearToSrgb(g);
        b = linearToSrgb(b);
        return *this;
    }
};

/* rgb(hex) helper used in the paints: Color(hex).convertLinearToSRGB().toArray(). */
inline void rgbFromHex(const char* hex, double out[3]) {
    Color c = Color::fromHex(hex).toSrgb();
    c.toArray(out);
}

}  // namespace engine::proctree::math
