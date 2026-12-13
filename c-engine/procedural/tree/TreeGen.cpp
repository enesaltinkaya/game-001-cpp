#include "procedural/tree/TreeGen.h"

#include <algorithm>
#include <cmath>
#include <deque>

/*
 * Port of ez-tree's src/lib/tree.js (+ rng.js, branch.js, options.js).
 *
 * Parity rules — the tree's SHAPE is part of the tuned presets, so the
 * following upstream behaviours are mirrored deliberately, not "fixed":
 *
 *  P1  The breadth-first queue order (JS `queue.shift()`) is part of the RNG
 *      stream.  A stack would grow a different tree from the same seed.
 *  P2  RNG call order is mirrored exactly: 2 draws per section, then
 *      radialOffset, then the Fisher-Yates shuffle, then 2 draws per child,
 *      and (deciduous) the tip leaf BEFORE the canopy leaf loop.
 *  P3  Upstream `tree.js:325` divides the section length by
 *      `type === 'Deciduous' ? levels - 1 : 1`.  Options store the lowercase
 *      'deciduous', so that comparison is never true and the divisor is always
 *      1 (it would also be -1 for levels == 0).  We mirror the EFFECTIVE
 *      behaviour: sectionLength = length / sectionCount.
 *  P4  Upstream `tree.js:511`/`:601` slerp `qB.slerp(qA, alpha)` — from B
 *      toward A while alpha measures A->B, i.e. reversed.  Mirrored.
 *  P5  Evergreen branches (level < levels) reach radius 0 at their last
 *      section, so upstream computes 1/sqrt(0) = inf and the orientation
 *      perturbation of that final (already recorded) section becomes NaN.
 *      It is dead there, and so is ours.  IEEE gives us the same result; do
 *      not "optimise" the guard away, the two RNG draws must still happen.
 *
 * Math conventions (verified against three.js r167 and cglm):
 *  - Euler order 'XYZ' means the matrix Rx(x)*Ry(y)*Rz(z), which is exactly
 *    cglm's glm_euler_xyz / glm_euler_xyz_quat.  Implemented here in double.
 *  - Quaternion layout is [x, y, z, w], like both three.js and cglm.
 */

namespace engine {
namespace tree {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg2Rad = kPi / 180.0;

/* ── double math with three.js semantics ─────────────────────────────────── */

struct V3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline V3 operator+(const V3& a, const V3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline V3 operator-(const V3& a, const V3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline V3 operator*(const V3& a, double s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline V3 operator/(const V3& a, double s) {
    return {a.x / s, a.y / s, a.z / s};
}
inline double dot(const V3& a, const V3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline V3 cross(const V3& a, const V3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double length(const V3& a) {
    return std::sqrt(dot(a, a));
}
inline V3 lerp(const V3& a, const V3& b, double t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

/* The public Section / SkeletonLeaf types store plain arrays (they cross the
   API boundary); the growth code works on V3. */
inline V3 toV3(const double a[3]) {
    return {a[0], a[1], a[2]};
}
inline void fromV3(const V3& v, double out[3]) {
    out[0] = v.x;
    out[1] = v.y;
    out[2] = v.z;
}

struct Q {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double w = 1.0;
};

/* three.js Quaternion.setFromEuler, order 'XYZ'. */
inline Q qFromEuler(const double e[3]) {
    const double c1 = std::cos(e[0] * 0.5), c2 = std::cos(e[1] * 0.5), c3 = std::cos(e[2] * 0.5);
    const double s1 = std::sin(e[0] * 0.5), s2 = std::sin(e[1] * 0.5), s3 = std::sin(e[2] * 0.5);
    return {
        s1 * c2 * c3 + c1 * s2 * s3,
        c1 * s2 * c3 - s1 * c2 * s3,
        c1 * c2 * s3 + s1 * s2 * c3,
        c1 * c2 * c3 - s1 * s2 * s3,
    };
}

inline Q qMul(const Q& a, const Q& b) {
    return {
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
    };
}

inline V3 qRotate(const Q& q, const V3& v) {
    /* t = 2 * (q.xyz × v);  v' = v + q.w*t + q.xyz × t   (three.js applyQuaternion) */
    const V3 t = {
        2.0 * (q.y * v.z - q.z * v.y),
        2.0 * (q.z * v.x - q.x * v.z),
        2.0 * (q.x * v.y - q.y * v.x),
    };
    return {
        v.x + q.w * t.x + (q.y * t.z - q.z * t.y),
        v.y + q.w * t.y + (q.z * t.x - q.x * t.z),
        v.z + q.w * t.z + (q.x * t.y - q.y * t.x),
    };
}

/* three.js Quaternion.setFromAxisAngle (axis is expected normalised, as upstream
   always passes a unit axis or a normalised cross product). */
inline Q qAxis(const V3& axis, double angle) {
    const double s = std::sin(angle * 0.5);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5)};
}

/* three.js Euler.setFromQuaternion(makeRotationFromQuaternion(q), 'XYZ'):
   y = asin(m13); |m13| < 0.9999999 ? (x = atan2(-m23, m33), z = atan2(-m12, m11))
                                    : (x = atan2(m32, m22), z = 0). */
inline void qToEuler(const Q& q, double out[3]) {
    const double x2 = q.x + q.x, y2 = q.y + q.y, z2 = q.z + q.z;
    const double xx = q.x * x2, xy = q.x * y2, xz = q.x * z2;
    const double yy = q.y * y2, yz = q.y * z2, zz = q.z * z2;
    const double wx = q.w * x2, wy = q.w * y2, wz = q.w * z2;

    const double m11 = 1.0 - (yy + zz);
    const double m12 = xy - wz;
    const double m13 = xz + wy;
    const double m22 = 1.0 - (xx + zz);
    const double m23 = yz - wx;
    const double m32 = yz + wx;
    const double m33 = 1.0 - (xx + yy);

    const double clamped = std::max(-1.0, std::min(1.0, m13));
    if (std::fabs(m13) < 0.9999999) {
        out[1] = std::asin(clamped);
        out[0] = std::atan2(-m23, m33);
        out[2] = std::atan2(-m12, m11);
    } else {
        out[1] = std::asin(clamped);
        out[0] = std::atan2(m32, m22);
        out[2] = 0.0;
    }
}

/* three.js Quaternion.slerp(qb, t) applied to `from`, including its
   negate-for-shortest-path, its lerp fallback near t=0/1 and its
   sqrSinHalfTheta <= EPSILON degenerate branch.  (cglm's glm_quat_slerp is
   documented as buggy in TransformComponent.h, and it is float-only anyway.) */
inline Q qSlerp(const Q& from, const Q& to, double t) {
    if (t == 0.0) return from;
    if (t == 1.0) return to;

    double cosHalf = from.w * to.w + from.x * to.x + from.y * to.y + from.z * to.z;
    Q other;
    if (cosHalf < 0.0) {
        cosHalf = -cosHalf;
        other = {-to.x, -to.y, -to.z, -to.w};
    } else {
        other = to;
    }

    if (cosHalf >= 1.0) return from;

    const double sqrSin = 1.0 - cosHalf * cosHalf;
    if (sqrSin <= 2.220446049250313e-16) {  /* Number.EPSILON */
        const double s = 1.0 - t;
        Q r = {
            s * from.x + t * other.x,
            s * from.y + t * other.y,
            s * from.z + t * other.z,
            s * from.w + t * other.w,
        };
        const double len = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
        if (len > 0.0) {
            r.x /= len;
            r.y /= len;
            r.z /= len;
            r.w /= len;
        }
        return r;
    }

    const double sinHalf = std::sqrt(sqrSin);
    const double halfTheta = std::atan2(sinHalf, cosHalf);
    const double ratioA = std::sin((1.0 - t) * halfTheta) / sinHalf;
    const double ratioB = std::sin(t * halfTheta) / sinHalf;
    return {
        from.x * ratioA + other.x * ratioB,
        from.y * ratioA + other.y * ratioB,
        from.z * ratioA + other.z * ratioB,
        from.w * ratioA + other.w * ratioB,
    };
}

/* JS Math.round: halves round toward +infinity. */
inline int jsRound(double v) {
    return static_cast<int>(std::floor(v + 0.5));
}

/* ── RNG (ez-tree rng.js) ────────────────────────────────────────────────── */

/* Marsaglia multiply-with-carry pair, kept bit-exact because the presets are
   tuned against this stream.  JS bitwise ops are int32, so `>>` is arithmetic
   (sign-extending) while the final `>>> 0` / 2^32 is unsigned; the multiplies
   are widened since 36969 * 0xFFFF overflows int32. */
class Rng {
public:
    explicit Rng(uint32_t seed)
        : m_w(static_cast<int32_t>(static_cast<uint32_t>(123456789LL + static_cast<int64_t>(seed)))),
          m_z(static_cast<int32_t>(static_cast<uint32_t>(987654321LL - static_cast<int64_t>(seed)))) {}

    double next() {
        m_z = static_cast<int32_t>(static_cast<uint32_t>(36969LL * (m_z & 0xFFFF) + (m_z >> 16)));
        m_w = static_cast<int32_t>(static_cast<uint32_t>(18000LL * (m_w & 0xFFFF) + (m_w >> 16)));
        const uint32_t u =
            static_cast<uint32_t>((static_cast<uint32_t>(m_z) << 16) + static_cast<uint32_t>(m_w & 0xFFFF));
        return static_cast<double>(u) / 4294967296.0;
    }

    /* NOTE upstream argument order: (max, min). */
    double random(double max, double min) { return (max - min) * next() + min; }
    double random() { return random(1.0, 0.0); }

private:
    int32_t m_w;
    int32_t m_z;
};

/* ── growth ──────────────────────────────────────────────────────────────── */

struct GrowBranch {
    V3 origin;
    double orientation[3];
    double length;
    double radius;
    int level;
    int sectionCount;
    int segmentCount;
};

using BranchQueue = std::deque<GrowBranch>;

/* Fisher-Yates over [0..count-1] with the tree's RNG (upstream shuffledIndices). */
void shuffledIndices(Rng& rng, int count, std::vector<int>& out) {
    out.resize(static_cast<size_t>(count));
    for (int k = 0; k < count; k++) out[static_cast<size_t>(k)] = k;
    for (int k = count - 1; k > 0; k--) {
        const int r = static_cast<int>(std::floor(rng.random() * (k + 1)));
        std::swap(out[static_cast<size_t>(k)], out[static_cast<size_t>(r)]);
    }
}

void recordLeaf(const Options& options,
                Rng& rng,
                const V3& origin,
                const double orientation[3],
                Skeleton& out) {
    SkeletonLeaf leaf;
    leaf.size = options.leafSize *
                (1.0 + rng.random(options.leafSizeVariance, -options.leafSizeVariance));
    fromV3(origin, leaf.origin);
    leaf.orientation[0] = orientation[0];
    leaf.orientation[1] = orientation[1];
    leaf.orientation[2] = orientation[2];
    out.leaves.push_back(leaf);
}

/* Stratified placement of `count` items (child branches or leaves) along a
   parent's rings and around its axis.  Each item owns a 1/count height slot and
   a 2*pi/count angle slot, jittered inside the slot, so the set reads even
   without looking periodic.  The slot PERMUTATION decorrelates height from
   angle: without it, evergreens (whose child length depends on height) spiral
   their longest branches to one side. */
struct SlotPlacer {
    double radialOffset;
    double startMin;
    double heightStep;
    std::vector<int> angleSlots;
};

void slotPlacerBegin(Rng& rng, int count, double startMin, SlotPlacer& out) {
    /* count == 0 still consumes the radialOffset draw upstream. */
    out.radialOffset = rng.random();
    out.startMin = startMin;
    out.heightStep = (1.0 - startMin) / static_cast<double>(count);
    shuffledIndices(rng, count, out.angleSlots);
}

struct SlotPlacement {
    V3 origin;
    double orientation[3];
    double radius;  /* interpolated parent radius at the attachment point */
    double t;       /* normalised position along the parent */
    double angle;   /* radial angle around the parent, radians */
};

void slotPlace(const SlotPlacer& placer,
               const std::vector<Section>& sections,
               int i,
               Rng& rng,
               double itemAngleDeg,
               double radiusScale,
               SlotPlacement& out) {
    const double t = placer.startMin +
                     (static_cast<double>(i) + rng.random()) * placer.heightStep;

    const int n = static_cast<int>(sections.size());
    int sectionIndex = static_cast<int>(std::floor(t * (n - 1)));
    if (sectionIndex < 0) sectionIndex = 0;
    if (sectionIndex > n - 1) sectionIndex = n - 1;  /* float edge; JS would read undefined */
    const Section& a = sections[static_cast<size_t>(sectionIndex)];
    const Section& b = (sectionIndex == n - 1) ? a : sections[static_cast<size_t>(sectionIndex + 1)];

    const double step = 1.0 / static_cast<double>(n - 1);
    const double alpha = (t - static_cast<double>(sectionIndex) * step) / step;

    out.t = t;
    out.origin = lerp(toV3(a.origin), toV3(b.origin), alpha);
    out.radius = radiusScale * ((1.0 - alpha) * a.radius + alpha * b.radius);

    const Q qa = qFromEuler(a.orientation);
    const Q qb = qFromEuler(b.orientation);
    qToEuler(qSlerp(qb, qa, alpha), out.orientation);  /* P4: reversed, as upstream */

    const double jitter = rng.random(0.5, -0.5);
    out.angle = 2.0 * kPi *
                (placer.radialOffset +
                 (static_cast<double>(placer.angleSlots[static_cast<size_t>(i)]) + jitter) /
                     static_cast<double>(placer.angleSlots.size()));

    /* qChild = qParent * qYaw(angle) * qPitch(itemAngle) */
    const Q qParent = qFromEuler(out.orientation);
    const Q qPitch = qAxis({1.0, 0.0, 0.0}, itemAngleDeg * kDeg2Rad);
    const Q qYaw = qAxis({0.0, 1.0, 0.0}, out.angle);
    qToEuler(qMul(qMul(qParent, qYaw), qPitch), out.orientation);
}

void generateChildBranches(const Options& options,
                           Rng& rng,
                           BranchQueue& queue,
                           int count,
                           int level,
                           const std::vector<Section>& sections);

void generateLeaves(const Options& options,
                    Rng& rng,
                    const std::vector<Section>& sections,
                    Skeleton& out);

void growBranch(const Options& options,
                Rng& rng,
                const GrowBranch& branch,
                Skeleton& out,
                BranchQueue& queue) {
    /* Upstream divides by branch.sectionCount directly (P3); the guard only
       keeps a 0-section option from producing inf. */
    const int sectionCount = branch.sectionCount > 0 ? branch.sectionCount : 1;
    const double sectionLength = branch.length / static_cast<double>(sectionCount);

    V3 target = {options.forceDirection[0], options.forceDirection[1], options.forceDirection[2]};
    const double targetLen = length(target);
    if (targetLen > 0.0) target = target / targetLen;

    std::vector<Section> sections;
    sections.reserve(static_cast<size_t>(sectionCount) + 1);

    V3 origin = branch.origin;
    double orientation[3] = {branch.orientation[0], branch.orientation[1], branch.orientation[2]};

    for (int i = 0; i <= sectionCount; i++) {
        const double f = static_cast<double>(i) / static_cast<double>(sectionCount);
        double radius = branch.radius;
        if (i == sectionCount && branch.level == options.levels) {
            radius = 0.001;  /* pinched tip of the last level */
        } else if (options.type == Type::Deciduous) {
            radius *= 1.0 - options.branch.taper[branch.level] * f;
        } else {
            radius *= 1.0 - f;  /* evergreens have no terminal branch: full taper */
        }

        Section section;
        fromV3(origin, section.origin);
        section.orientation[0] = orientation[0];
        section.orientation[1] = orientation[1];
        section.orientation[2] = orientation[2];
        section.radius = radius;
        sections.push_back(section);

        origin = origin + qRotate(qFromEuler(orientation), {0.0, sectionLength, 0.0});

        /* Thin branches wiggle more (1/sqrt(radius)); see P5 for radius 0. */
        const double gnarliness =
            std::max(1.0, 1.0 / std::sqrt(radius)) * options.branch.gnarliness[branch.level];
        orientation[0] += rng.random(gnarliness, -gnarliness);
        orientation[2] += rng.random(gnarliness, -gnarliness);

        Q q = qFromEuler(orientation);
        q = qMul(q, qAxis({0.0, 1.0, 0.0}, options.branch.twist[branch.level]));

        /* Growth force.  Rotating about up x target makes forceDirection behave
           like a world axis: a section already aligned with it gets zero
           correction, so gnarliness drift is not amplified. */
        const V3 up = qRotate(q, {0.0, 1.0, 0.0});
        const V3 axis = cross(up, target);
        const double sinFull = length(axis);
        if (sinFull > 1e-6) {
            const V3 norm = axis / sinFull;
            const double fullAngle = std::atan2(sinFull, dot(up, target));
            const double step = options.forceStrength / radius;
            const double clamped = std::max(-fullAngle, std::min(fullAngle, step));
            q = qMul(qAxis(norm, clamped), q);
        }

        qToEuler(q, orientation);
    }

    SkeletonBranch skeletonBranch;
    skeletonBranch.sections = std::move(sections);
    skeletonBranch.segmentCount = branch.segmentCount;
    skeletonBranch.baseRadius = branch.radius;
    out.branches.push_back(std::move(skeletonBranch));

    const std::vector<Section>& grown = out.branches.back().sections;
    const Section& last = grown.back();

    /* Deciduous trees have a terminal branch growing out of the parent's tip,
       inheriting its orientation, radius and ring counts so the junction stays
       sealed at every detail level. */
    if (options.type == Type::Deciduous) {
        if (branch.level < options.levels) {
            GrowBranch tip;
            tip.origin = toV3(last.origin);
            tip.orientation[0] = last.orientation[0];
            tip.orientation[1] = last.orientation[1];
            tip.orientation[2] = last.orientation[2];
            tip.length = options.branch.length[branch.level + 1];
            tip.radius = last.radius;
            tip.level = branch.level + 1;
            /* Section and segment counts match the parent: the child grows out of
               the parent's last ring, so both must mesh at the same density. */
            tip.sectionCount = branch.sectionCount;
            tip.segmentCount = branch.segmentCount;
            queue.push_back(tip);
        } else {
            recordLeaf(options, rng, toV3(last.origin), last.orientation, out);
        }
    }

    if (branch.level == options.levels) {
        generateLeaves(options, rng, grown, out);
    } else if (branch.level < options.levels) {
        generateChildBranches(options, rng, queue, options.branch.children[branch.level],
                              branch.level + 1, grown);
    }
}

void generateChildBranches(const Options& options,
                           Rng& rng,
                           BranchQueue& queue,
                           int count,
                           int level,
                           const std::vector<Section>& sections) {
    SlotPlacer placer;
    slotPlacerBegin(rng, count, options.branch.start[level], placer);

    for (int i = 0; i < count; i++) {
        SlotPlacement p;
        slotPlace(placer, sections, i, rng, options.branch.angle[level],
                  options.branch.radius[level], p);

        /* Evergreen branches shorten with height up the parent (conical crown). */
        const double lengthScale =
            (options.type == Type::Evergreen) ? (1.0 - p.t) : 1.0;

        GrowBranch child;
        child.origin = p.origin;
        child.orientation[0] = p.orientation[0];
        child.orientation[1] = p.orientation[1];
        child.orientation[2] = p.orientation[2];
        child.length = options.branch.length[level] * lengthScale;
        child.radius = p.radius;
        child.level = level;
        child.sectionCount = options.branch.sections[level];
        child.segmentCount = options.branch.segments[level];
        queue.push_back(child);
    }
}

void generateLeaves(const Options& options,
                    Rng& rng,
                    const std::vector<Section>& sections,
                    Skeleton& out) {
    SlotPlacer placer;
    slotPlacerBegin(rng, options.leafCount, options.leafStart, placer);

    for (int i = 0; i < options.leafCount; i++) {
        SlotPlacement p;
        slotPlace(placer, sections, i, rng, options.leafAngle, 1.0, p);
        recordLeaf(options, rng, p.origin, p.orientation, out);
    }
}

/* ── meshing ─────────────────────────────────────────────────────────────── */

void pushVertex(Mesh& mesh, double x, double y, double z, double nx, double ny, double nz, double u,
                double v) {
    mesh.positions.push_back(static_cast<float>(x));
    mesh.positions.push_back(static_cast<float>(y));
    mesh.positions.push_back(static_cast<float>(z));
    mesh.normals.push_back(static_cast<float>(nx));
    mesh.normals.push_back(static_cast<float>(ny));
    mesh.normals.push_back(static_cast<float>(nz));
    mesh.uvs.push_back(static_cast<float>(u));
    mesh.uvs.push_back(static_cast<float>(v));
}

/* Sweeps one branch into an open tube (no end caps: junctions are sealed by
   the child's first ring sitting on the parent's surface). */
void meshBranch(Mesh& mesh,
                const SkeletonBranch& branch,
                int sectionStride,
                double segmentFactor,
                double barkTextureScaleX) {
    const int segmentCount = branch.segmentCount > 0 ? branch.segmentCount : 1;
    /* Terminal branches inherit the parent's segment count, so parent and child
       resolve to the same reduced count and the junction stays sealed. */
    const int segments = std::max(3, jsRound(static_cast<double>(segmentCount) * segmentFactor));

    /* Bark wraps: scaling with the base radius keeps the feature size similar
       across thick trunks and thin twigs.  Constant along the branch so the
       taper does not shear the texture longitudinally. */
    const int wrapsX = std::max(1, jsRound(branch.baseRadius * barkTextureScaleX));

    /* Sample every Nth ring, always keeping the first and last so endpoints
       (and parent/child junctions) do not move across detail levels. */
    const std::vector<Section>& src = branch.sections;
    std::vector<const Section*> sampled;
    sampled.reserve(src.size());
    for (size_t i = 0; i < src.size(); i += static_cast<size_t>(sectionStride)) {
        sampled.push_back(&src[i]);
    }
    const size_t lastRing = src.size() - 1;
    if (lastRing % static_cast<size_t>(sectionStride) != 0) {
        sampled.push_back(&src[lastRing]);
    }

    const size_t indexOffset = mesh.vertexCount();
    const size_t stride = static_cast<size_t>(segments) + 1;  /* + the UV seam duplicate */

    for (size_t k = 0; k < sampled.size(); k++) {
        const Section& section = *sampled[k];
        const Q rot = qFromEuler(section.orientation);
        const V3 origin = {section.origin[0], section.origin[1], section.origin[2]};
        double firstX = 0.0, firstY = 0.0, firstZ = 0.0, firstNX = 0.0, firstNY = 0.0, firstNZ = 0.0;
        const double vCoord = (k % 2 == 0) ? 0.0 : 1.0;

        for (int j = 0; j < segments; j++) {
            const double angle = 2.0 * kPi * static_cast<double>(j) / static_cast<double>(segments);
            const V3 dir = {std::cos(angle), 0.0, std::sin(angle)};
            const V3 local = dir * section.radius;
            V3 vertex = qRotate(rot, local);
            vertex = vertex + origin;
            V3 normal = qRotate(rot, dir);
            const double nLen = length(normal);
            if (nLen > 0.0) normal = normal / nLen;

            const double u = (static_cast<double>(j) / static_cast<double>(segments)) *
                             static_cast<double>(wrapsX);
            pushVertex(mesh, vertex.x, vertex.y, vertex.z, normal.x, normal.y, normal.z, u, vCoord);

            if (j == 0) {
                firstX = vertex.x;
                firstY = vertex.y;
                firstZ = vertex.z;
                firstNX = normal.x;
                firstNY = normal.y;
                firstNZ = normal.z;
            }
        }

        /* Duplicate the ring's first vertex as a UV seam: u = wrapsX lands on the
           same texel as u = 0 because wrapsX is an integer. */
        pushVertex(mesh, firstX, firstY, firstZ, firstNX, firstNY, firstNZ,
                   static_cast<double>(wrapsX), vCoord);
    }

    for (size_t i = 0; i + 1 < sampled.size(); i++) {
        for (int j = 0; j < segments; j++) {
            const uint32_t v1 = static_cast<uint32_t>(indexOffset + i * stride) +
                                static_cast<uint32_t>(j);
            const uint32_t v2 = v1 + 1;
            const uint32_t v3 = v1 + static_cast<uint32_t>(stride);
            const uint32_t v4 = v3 + 1;
            mesh.indices.push_back(v1);
            mesh.indices.push_back(v3);
            mesh.indices.push_back(v2);
            mesh.indices.push_back(v2);
            mesh.indices.push_back(v3);
            mesh.indices.push_back(v4);
        }
    }
}

void meshLeafQuad(Mesh& mesh, const SkeletonLeaf& leaf, double size, double yaw, bool roundedNormals) {
    const Q rot = qFromEuler(leaf.orientation);
    const V3 origin = {leaf.origin[0], leaf.origin[1], leaf.origin[2]};
    const double w = size * 0.5;
    const double l = size;
    const double cy = std::cos(yaw);
    const double sy = std::sin(yaw);

    /* Upstream order: rotate the corner about Y (the crossed-card angle), then
       by the leaf orientation, then offset by the leaf origin. */
    auto xform = [&](double x, double y) {
        const V3 rotated = {x * cy, y, -x * sy};
        return qRotate(rot, rotated) + origin;
    };

    const size_t first = mesh.vertexCount();
    const V3 corners[4] = {xform(-w, l), xform(-w, 0.0), xform(w, 0.0), xform(w, l)};
    V3 faceNormal = qRotate(rot, {0.0, 0.0, 1.0});
    const double nLen = length(faceNormal);
    if (nLen > 0.0) faceNormal = faceNormal / nLen;

    /* UVs, NOT upstream's numbers.  Upstream emits (0,1)(0,0)(1,0)(1,1) and
       relies on three.js `Texture.flipY = true` (the default), which uploads the
       image upside down so v = 0 lands on the image's BOTTOM row.  This engine
       uploads stb/KTX data unflipped, so v = 0 is the image's TOP row (see the
       grass card builder in AzgaarProps.cpp, which documents the same rule).
       Copying upstream's literals therefore mirrored every leaf card about its
       horizontal axis: the sprig's stem base — the image's bottom — sat at the
       card's tip instead of at the branch, so the leaflets bunched against the
       branch and the bare rachis stuck out past them. */
    const double uvs[4][2] = {{0.0, 0.0}, {0.0, 1.0}, {1.0, 1.0}, {1.0, 0.0}};
    for (int i = 0; i < 4; i++) {
        V3 n = faceNormal;
        if (roundedNormals) {
            /* Average the card's facing with the direction to its own corner: a
               canopy of flat cards then shades as a rounded volume while keeping
               the silhouette. */
            n = faceNormal + (corners[i] - origin);
            const double len = length(n);
            if (len > 0.0) n = n / len;
        }
        pushVertex(mesh, corners[i].x, corners[i].y, corners[i].z, n.x, n.y, n.z, uvs[i][0], uvs[i][1]);
    }

    for (int k = 0; k < 6; k++) {
        static const int tri[6] = {0, 1, 2, 0, 2, 3};
        mesh.indices.push_back(static_cast<uint32_t>(first) + static_cast<uint32_t>(tri[k]));
    }
}

/* ── presets ─────────────────────────────────────────────────────────────── */

Options makeOptions(uint32_t seed,
                    Type type,
                    int levels,
                    std::array<double, 4> angle,
                    std::array<int, 4> children,
                    std::array<double, 4> gnarliness,
                    std::array<double, 4> length,
                    std::array<double, 4> radius,
                    std::array<int, 4> sections,
                    std::array<int, 4> segments,
                    std::array<double, 4> start,
                    std::array<double, 4> taper,
                    std::array<double, 4> twist,
                    double forceStrength,
                    int leafCount,
                    double leafStart,
                    double leafSize,
                    double leafSizeVariance,
                    double leafAngle) {
    Options o;
    o.seed = seed;
    o.type = type;
    o.levels = levels;
    o.branch.angle = angle;
    o.branch.children = children;
    o.branch.gnarliness = gnarliness;
    o.branch.length = length;
    o.branch.radius = radius;
    o.branch.sections = sections;
    o.branch.segments = segments;
    o.branch.start = start;
    o.branch.taper = taper;
    o.branch.twist = twist;
    o.forceStrength = forceStrength;
    o.leafCount = leafCount;
    o.leafStart = leafStart;
    o.leafSize = leafSize;
    o.leafSizeVariance = leafSizeVariance;
    o.leafAngle = leafAngle;
    return o;
}

}  // namespace

/* ── public API ──────────────────────────────────────────────────────────── */

void Mesh::clear() {
    positions.clear();
    normals.clear();
    uvs.clear();
    indices.clear();
}

void Skeleton::clear() {
    branches.clear();
    leaves.clear();
}

void generateSkeleton(const Options& options, Skeleton& out) {
    out.clear();

    Rng rng(options.seed);
    BranchQueue queue;
    GrowBranch trunk;
    trunk.orientation[0] = 0.0;
    trunk.orientation[1] = 0.0;
    trunk.orientation[2] = 0.0;
    trunk.length = options.branch.length[0];
    trunk.radius = options.branch.radius[0];
    trunk.level = 0;
    trunk.sectionCount = options.branch.sections[0];
    trunk.segmentCount = options.branch.segments[0];
    queue.push_back(trunk);

    while (!queue.empty()) {  /* P1: FIFO, like queue.shift() */
        growBranch(options, rng, queue.front(), out, queue);
        queue.pop_front();
    }
}

void meshSkeleton(const Options& options,
                  const Skeleton& skeleton,
                  const Detail& detail,
                  Mesh& branches,
                  Mesh& leaves) {
    branches.clear();
    leaves.clear();

    const int sectionStride = std::max(1, detail.sectionStride);
    const int leafStride = std::max(1, detail.leafStride);
    const bool doubleBillboard = (detail.billboard == Billboard::FromOptions)
                                     ? options.doubleBillboard
                                     : (detail.billboard == Billboard::Double);

    size_t branchVerts = 0, branchIdx = 0;
    for (const SkeletonBranch& b : skeleton.branches) {
        const int segments =
            std::max(3, jsRound(static_cast<double>(std::max(1, b.segmentCount)) * detail.segmentFactor));
        const size_t rings = 1 + (b.sections.size() - 1) / static_cast<size_t>(sectionStride) +
                             (((b.sections.size() - 1) % static_cast<size_t>(sectionStride)) ? 1 : 0);
        branchVerts += rings * static_cast<size_t>(segments + 1);
        branchIdx += (rings - 1) * static_cast<size_t>(segments) * 6;
    }
    branches.positions.reserve(branchVerts * 3);
    branches.normals.reserve(branchVerts * 3);
    branches.uvs.reserve(branchVerts * 2);
    branches.indices.reserve(branchIdx);

    const size_t leafQuads = (skeleton.leaves.size() + static_cast<size_t>(leafStride) - 1) /
                             static_cast<size_t>(leafStride);
    const size_t leafVerts = leafQuads * 4 * (doubleBillboard ? 2 : 1);
    leaves.positions.reserve(leafVerts * 3);
    leaves.normals.reserve(leafVerts * 3);
    leaves.uvs.reserve(leafVerts * 2);
    leaves.indices.reserve(leafQuads * 6 * (doubleBillboard ? 2 : 1));

    for (const SkeletonBranch& b : skeleton.branches) {
        meshBranch(branches, b, sectionStride, detail.segmentFactor, options.barkTextureScaleX);
    }

    for (size_t i = 0; i < skeleton.leaves.size(); i += static_cast<size_t>(leafStride)) {
        const double size = skeleton.leaves[i].size * detail.leafScale;
        meshLeafQuad(leaves, skeleton.leaves[i], size, 0.0, options.roundedNormals);
        if (doubleBillboard) {
            meshLeafQuad(leaves, skeleton.leaves[i], size, kPi * 0.5, options.roundedNormals);
        }
    }
}

void generate(const Options& options, const Detail& detail, Mesh& branches, Mesh& leaves) {
    Skeleton skeleton;
    generateSkeleton(options, skeleton);
    meshSkeleton(options, skeleton, detail, branches, leaves);
}

SizeEstimate estimateSize(const Options& options, const Detail& detail) {
    SizeEstimate e{0, 0, 0, 0, 0, 0};

    /* Branches at a level are NOT homogeneous for deciduous trees: the children
       spawned along a parent use sections[level]/segments[level], while the
       terminal branch growing out of the parent's TIP inherits the parent's
       counts.  Track one group per (rings, segments) combination per level. */
    struct Group {
        int count;
        int sections;
        int segments;
    };

    auto addGroup = [](std::vector<Group>& groups, int count, int sections, int segments) {
        for (Group& g : groups) {
            if (g.sections == sections && g.segments == segments) {
                g.count += count;
                return;
            }
        }
        groups.push_back(Group{count, sections, segments});
    };

    const int sectionStride = std::max(1, detail.sectionStride);
    auto ringCount = [sectionStride](int sections) {
        const int rings = sections + 1;
        return 1 + (rings - 1) / sectionStride + (((rings - 1) % sectionStride) ? 1 : 0);
    };

    std::vector<Group> level;
    level.push_back(Group{1, options.branch.sections[0], options.branch.segments[0]});

    for (int lvl = 0; lvl <= options.levels && lvl <= 3; lvl++) {
        int branchesAtLevel = 0;
        for (const Group& g : level) {
            branchesAtLevel += g.count;
            const int segments = std::max(3, jsRound(static_cast<double>(std::max(1, g.segments)) *
                                                        detail.segmentFactor));
            const int sampledRings = ringCount(std::max(1, g.sections));
            e.branchVertices += static_cast<uint32_t>(g.count) *
                                static_cast<uint32_t>(sampledRings * (segments + 1));
            e.branchIndices += static_cast<uint32_t>(g.count) *
                               static_cast<uint32_t>((sampledRings - 1) * segments * 6);
        }
        e.branchCount += static_cast<uint32_t>(branchesAtLevel);
        if (lvl == options.levels) {
            /* Every branch at the last level grows leaf cards; deciduous ones
               also put a single leaf on the tip. */
            const int perBranch = options.leafCount + (options.type == Type::Deciduous ? 1 : 0);
            const int total = branchesAtLevel * perBranch;
            const int kept = (total + detail.leafStride - 1) / std::max(1, detail.leafStride);
            const bool twoCards = (detail.billboard == Billboard::FromOptions)
                                      ? options.doubleBillboard
                                      : (detail.billboard == Billboard::Double);
            const int cards = twoCards ? 2 : 1;
            e.leafCount = static_cast<uint32_t>(total);
            e.leafVertices = static_cast<uint32_t>(kept * 4 * cards);
            e.leafIndices = static_cast<uint32_t>(kept * 6 * cards);
            break;
        }

        std::vector<Group> next;
        for (const Group& g : level) {
            const int kids = options.branch.children[lvl];
            if (kids > 0) {
                addGroup(next, g.count * kids, options.branch.sections[lvl + 1],
                         options.branch.segments[lvl + 1]);
            }
            if (options.type == Type::Deciduous) {
                addGroup(next, g.count, g.sections, g.segments);
            }
        }
        level = std::move(next);
    }
    return e;
}

Options presetOptions(Preset preset) {
    switch (preset) {
        case Preset::OakSmall:
            return makeOptions(30895, Type::Deciduous, 3,
                               {0, 54, 58, 32}, {4, 2, 3, 0}, {0.07, -0.08, 0.11, 0.09},
                               {28.08, 4.55, 9.78, 7.16}, {1, 1.02, 0.69, 1.19},
                               {16, 9, 8, 1}, {7, 5, 3, 3}, {0, 0.49, 0.06, 0.12},
                               {0.73, 0.42, 0.69, 0.75}, {-0.23, 0.42, 0, 0}, 0.01,
                               14, 0.16, 1.38, 0.7, 42);
        case Preset::OakMedium:
            return makeOptions(35729, Type::Deciduous, 3,
                               {0, 54, 58, 32}, {6, 4, 3, 0}, {0, -0.1, -0.15, 0.09},
                               {37.24, 11.08, 12.39, 7.16}, {1.41, 0.9, 0.69, 1.19},
                               {8, 6, 3, 1}, {7, 5, 3, 3}, {0, 0.49, 0.06, 0.12},
                               {0.73, 0.42, 0.69, 0.75}, {-0.23, 0.42, 0, 0}, 0.02,
                               18, 0.16, 2.5, 0.7, 42);
        case Preset::OakLarge:
            return makeOptions(23399, Type::Deciduous, 3,
                               {0, 54, 43, 32}, {9, 5, 3, 0}, {-0.04, 0.16, -0.06, 0.09},
                               {47.7, 29.39, 17.62, 7.16}, {3, 0.69, 0.69, 1.19},
                               {16, 9, 8, 3}, {12, 5, 3, 3}, {0, 0.35, 0.1, 0.0},
                               {0.73, 0.42, 0.69, 0.75}, {-0.23, 0.42, 0, 0}, 0.02,
                               10, 0.16, 4.5, 0.7, 36);
        case Preset::AshSmall:
            return makeOptions(26867, Type::Deciduous, 2,
                               {0, 48, 75, 60}, {10, 3, 3, 0}, {0.11, 0.09, 0.05, 0.09},
                               {23.87, 18, 5.59, 4.6}, {0.81, 0.56, 0.76, 0.7},
                               {12, 10, 10, 10}, {8, 6, 4, 3}, {0, 0.53, 0.33, 0},
                               {0.7, 0.7, 0.7, 0.7}, {0.3, -0.07, 0, 0}, 0.01,
                               30, 0.0, 2.05, 0.717, 55);
        case Preset::AshMedium:
            return makeOptions(36330, Type::Deciduous, 3,
                               {0, 48, 75, 60}, {7, 4, 3, 0}, {0.03, 0.25, 0.2, 0.09},
                               {43.47, 27.14, 9.51, 4.6}, {2, 0.63, 0.76, 0.7},
                               {12, 8, 6, 4}, {12, 6, 4, 3}, {0, 0.23, 0.33, 0},
                               {0.7, 0.7, 0.7, 0.7}, {0.09, -0.07, 0, 0}, 0.01,
                               16, 0.0, 2.67, 0.72, 55);
        case Preset::AshLarge:
            return makeOptions(29919, Type::Deciduous, 3,
                               {0, 39, 39, 51}, {10, 4, 3, 0}, {-0.05, 0.2, 0.16, 0.05},
                               {45, 29.42, 15.3, 4.6}, {3.03, 0.53, 0.79, 1.11},
                               {12, 8, 6, 4}, {8, 6, 4, 3}, {0, 0.32, 0.34, 0},
                               {0.7, 0.62, 0.76, 0}, {0.09, -0.07, 0, 0}, 0.01,
                               10, 0.01, 4.62, 0.72, 30);
        case Preset::AspenMedium:
            return makeOptions(18020, Type::Deciduous, 2,
                               {0, 75, 32, 7}, {10, 3, 3, 0}, {0.05, 0.12, 0.12, 0.02},
                               {50, 6.07, 11.19, 1}, {0.72, 0.41, 0.7, 0.7},
                               {12, 10, 8, 6}, {8, 6, 4, 3}, {0, 0.59, 0.35, 0},
                               {0.37, 0.13, 0.7, 0.7}, {0, 0, 0, 0}, 0.0148,
                               11, 0.124, 2.5, 0.7, 30);
        case Preset::PineSmall:
            return makeOptions(11744, Type::Evergreen, 1,
                               {0, 117, 60, 60}, {91, 7, 5, 0}, {0.05, 0.08, 0, 0},
                               {39.55, 12.12, 10, 1}, {0.55, 0.41, 0.7, 0.7},
                               {12, 10, 8, 6}, {8, 6, 4, 3}, {0, 0.16, 0.3, 0.3},
                               {0.7, 0.7, 0.7, 0.7}, {0, 0, 0, 0}, 0.0,
                               21, 0.0, 0.965, 0.7, 10);
        case Preset::PineMedium:
            return makeOptions(13977, Type::Evergreen, 1,
                               {0, 110, 16, 60}, {82, 3, 5, 0}, {0.05, 0.08, 0, 0},
                               {50, 23.87, 14.08, 1}, {1.05, 0.36, 0.7, 0.7},
                               {12, 10, 8, 6}, {8, 6, 4, 3}, {0, 0.27, 0.14, 0.3},
                               {0.7, 0.7, 0.7, 0.7}, {0, 0, 0, 0}, -0.003,
                               30, 0.09, 1.435, 0.201, 39);
        case Preset::PineLarge:
            return makeOptions(44166, Type::Evergreen, 1,
                               {0, 129.130435, 16, 60}, {100, 3, 0, 0}, {0.05, 0.08, 0, 0},
                               {65.252174, 34.847826, 27.246739, 1}, {1.271739, 0.366304, 0.7, 0.7},
                               {12, 10, 8, 6}, {8, 6, 4, 3}, {0, 0.293478, 0.14, 0.3},
                               {0.7, 0.7, 0.7, 0.7}, {0, 0, 0, 0}, 0.009,
                               18, 0.07608695652173914, 2.608696, 0.201, 17);
        case Preset::Bush2:
            return makeOptions(45590, Type::Deciduous, 2,
                               {0, 19.565217, 27.391304, 60}, {10, 3, 2, 0},
                               {0.021739, 0.108696, 0.05, 0.09},
                               {0.1, 19.645652, 7.701087, 4.6}, {0.579348, 0.952174, 0.76, 0.7},
                               {3, 4, 10, 10}, {4, 4, 4, 3}, {0, 0.641304, 0.706522, 0},
                               {0.7, 0.7, 0.7, 0.7}, {0.358696, -0.043478, 0, 0}, 0.0,
                               7, 0.0, 2.445652, 0.717, 55);
        case Preset::Bush1:
            break;
    }
    /* bush_1 */
    return makeOptions(45590, Type::Deciduous, 3,
                       {0, 21.521739, 62.608696, 60}, {7, 3, 2, 0},
                       {0.11, 0.09, 0.05, 0.09}, {0.1, 15.302174, 5.59, 4.6},
                       {0.579348, 0.952174, 0.76, 0.7}, {6, 6, 10, 10}, {4, 4, 4, 3},
                       {0, 0.53, 0.33, 0}, {0.7, 0.7, 0.7, 0.7}, {0.3, -0.07, 0, 0}, 0.0,
                       12, 0.0, 2.445652, 0.717, 55);
}

}  // namespace tree
}  // namespace engine
