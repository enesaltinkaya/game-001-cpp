#include "procedural/tree/ProcThreeTreeInternal.h"

#include <cmath>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        inline double jsMin(double a, double b) { return math::jsMin(a, b); }
    }  // namespace

    /* shoot-layout.js branchTiers(): stagger annual tiers from a separate stream. */
    void branchTiers(const Recipe& p, uint32_t seed, std::vector<ShootTier>& tiers) {
        tiers.clear();
        JsRandom rand(seed + 2639u);
        const double branches = p.branches;
        while (static_cast<double>(tiers.size()) < branches) {
            const double start = static_cast<double>(tiers.size());
            const double count =
                jsMin(branches - start, 4.0 + std::floor(3.0 * rand()));
            const double phase = 2.0 * math::kPi * rand();
            const int n = static_cast<int>(count);
            const int half = static_cast<int>(std::ceil(count / 2.0));
            for (int i = 0; i < n; i++) {
                const double f = (static_cast<double>(i) + 0.5) / count;
                ShootTier tier;
                tier.t = (start + count * (0.38 + 0.19 * f + 0.09 * rand())) / branches;
                tier.angle =
                    phase +
                    (static_cast<double>((i % 2) * half + (i >> 1)) * 2.0 * math::kPi) /
                        count;
                tiers.push_back(tier);
            }
        }
    }

    double shootLength(const Recipe& p, double scale) {
        return jsMin(0.14 * p.height, p.leafSize * scale);
    }

    void shootLayoutInit(ShootLayout& out,
                         const Recipe& p,
                         const Profile& profile,
                         math::Vec3& dir,
                         math::Vec3& side,
                         JsRandom& j) {
        out.p = &p;
        out.profile = &profile;
        out.dir = &dir;
        out.side = &side;
        out.j = &j;
        out.pine = profile.pine.present;
        double scale = 0.0;
        out.weep = 0.0;
        out.burst = false;
        if (profile.spruce.present) {
            scale = profile.spruce.scale;
        } else if (profile.pine.present) {
            scale = profile.pine.scale;
            out.weep = profile.pine.weep;
            out.burst = profile.pine.burst;
        } else if (profile.branchlet.present) {
            scale = profile.branchlet.scale;
            out.weep = profile.branchlet.weep;
            out.burst = profile.branchlet.burst;
        }
        out.length = shootLength(p, scale);
    }

    void ShootLayout::start(const std::vector<math::Vec3>& path,
                            const math::Vec3& direction,
                            double roll) {
        line = &path;
        chord = direction;
        phase = roll;
        const math::Vec3 forward{0.0, 0.0, 1.0};
        const math::Vec3 up{0.0, 1.0, 0.0};
        flank.crossVectors(chord, std::fabs(chord.y) > 0.95 ? forward : up).normalize();
        flank.applyAxisAngle(chord, 0.37 * std::sin(phase));
        normal.crossVectors(flank, chord);
        const double span = path.front().distanceTo(path.back());
        size = jsMin(length * (pine ? 1.12 : 1.24), length * 0.86 + span * 0.72) *
               (0.96 + 0.12 * std::cos(phase));
    }

    double ShootLayout::burstAt(int k, int i, double t) {
        tangent.subVectors((*line)[k + 1], (*line)[k]).normalize().lerp(chord, 0.36).normalize();
        const double turn = phase + static_cast<double>(i) * 2.39996 + 0.3 * jv();
        const double open = t == 1.0 ? 0.08 * jv() : 1.42 - 0.72 * t + 0.42 * jv();
        dir->copy(tangent)
            .multiplyScalar(std::cos(open))
            .addScaledVector(flank, std::sin(open) * std::cos(turn))
            .addScaledVector(normal, std::sin(open) * std::sin(turn));
        dir->y += 0.3 - 0.75 * p->droop - 1.25 * weep;
        dir->normalize();
        side->crossVectors(*dir, std::fabs(dir->dot(normal)) < 0.9 ? normal : flank).normalize();
        side->applyAxisAngle(*dir, 1.1 * static_cast<double>(i) + 0.4 * jv());
        if (side->z * dir->x < side->x * dir->z) side->negate();
        return size * (0.8 + 0.12 * t) * (1.0 + 0.21 * jv());
    }

    double ShootLayout::place(int k, int i, double t) {
        if (burst) return burstAt(k, i, t);
        const bool leader = t == 1.0;
        const double jitter = jv();
        const double sign =
            (i % 2 ? -1.0 : 1.0) * (std::cos(phase) < 0.0 ? -1.0 : 1.0);
        tangent.subVectors((*line)[k + 1], (*line)[k]).normalize().lerp(chord, 0.36).normalize();
        const double sweep =
            leader ? jitter * 0.07 : sign * (1.12 - 0.54 * t + 0.32 * jitter);
        const double lift =
            (pine ? 0.39 - 0.55 * p->droop : 0.31 * t - 0.53 * p->droop) +
            jv() * (pine ? 0.36 : 0.37);
        dir->copy(tangent).addScaledVector(flank, sweep).addScaledVector(normal, lift).normalize();
        side->crossVectors(*dir, normal)
            .normalize()
            .applyAxisAngle(*dir,
                            (pine ? 0.84 : 0.64) * std::sin(phase + static_cast<double>(i) * 2.4) +
                                (pine ? 0.19 : 0.24) * jv());
        return size * (leader ? 1.06 : 0.83 + 0.11 * t) * (1.0 + 0.21 * jv());
    }

}  // namespace engine::proctree::detail
