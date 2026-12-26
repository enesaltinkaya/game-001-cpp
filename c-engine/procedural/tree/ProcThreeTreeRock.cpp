#include "procedural/tree/ProcThreeTreeInternal.h"

#include "procedural/tree/ProcThreeTreeRandom.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>

namespace engine::proctree::detail {
    namespace {
        constexpr double kPi = math::kPi;
        constexpr double kInset = 0.044;

        inline bool strIs(const char* s, const char* name) {
            return s && std::strcmp(s, name) == 0;
        }

        /* rocks/field.js project(): six right-handed charts onto one solid. */
        void stoneProjectImpl(int face, double u, double v, math::Vec3& out) {
            const double k = 1.0 / math::hypot3(u, v, 1.0);
            switch (face) {
                case 0: out.set(1.0, v, -u).multiplyScalar(k); break;
                case 1: out.set(-1.0, v, u).multiplyScalar(k); break;
                case 2: out.set(u, 1.0, -v).multiplyScalar(k); break;
                case 3: out.set(u, -1.0, v).multiplyScalar(k); break;
                case 4: out.set(u, v, 1.0).multiplyScalar(k); break;
                default: out.set(-u, v, -1.0).multiplyScalar(k); break;
            }
        }

        struct RockSource {
            std::vector<float> position;
            std::vector<float> normal;
            std::vector<float> uv;
            std::vector<uint32_t> index;
            std::vector<LodGrid> lodGrids;
            uint32_t rows = 0;
            uint32_t cols = 0;
            uint32_t grids = 6;
            uint32_t vertexCount = 0;
        };

        /* three.js BufferGeometry.computeVertexNormals (indexed path) +
           normalizeNormals, with Float32Array storage rounding. */
        void computeVertexNormals(RockSource& src) {
            const uint32_t count = src.vertexCount;
            src.normal.assign(static_cast<size_t>(count) * 3u, 0.0f);
            const auto get = [&src](uint32_t i, math::Vec3& v) {
                v.x = src.position[static_cast<size_t>(i) * 3u];
                v.y = src.position[static_cast<size_t>(i) * 3u + 1u];
                v.z = src.position[static_cast<size_t>(i) * 3u + 2u];
            };
            const auto normalAt = [&src](uint32_t i) {
                return math::Vec3{src.normal[static_cast<size_t>(i) * 3u],
                                  src.normal[static_cast<size_t>(i) * 3u + 1u],
                                  src.normal[static_cast<size_t>(i) * 3u + 2u]};
            };
            const auto storeNormal = [&src](uint32_t i, const math::Vec3& v) {
                src.normal[static_cast<size_t>(i) * 3u] = f32(v.x);
                src.normal[static_cast<size_t>(i) * 3u + 1u] = f32(v.y);
                src.normal[static_cast<size_t>(i) * 3u + 2u] = f32(v.z);
            };
            math::Vec3 pA, pB, pC, cb, ab;
            for (size_t i = 0; i < src.index.size(); i += 3) {
                const uint32_t vA = src.index[i];
                const uint32_t vB = src.index[i + 1];
                const uint32_t vC = src.index[i + 2];
                get(vA, pA);
                get(vB, pB);
                get(vC, pC);
                cb = pC;
                cb.sub(pB);
                ab = pA;
                ab.sub(pB);
                cb.cross(ab);
                const math::Vec3 nA = normalAt(vA);
                const math::Vec3 nB = normalAt(vB);
                const math::Vec3 nC = normalAt(vC);
                storeNormal(vA, {nA.x + cb.x, nA.y + cb.y, nA.z + cb.z});
                storeNormal(vB, {nB.x + cb.x, nB.y + cb.y, nB.z + cb.z});
                storeNormal(vC, {nC.x + cb.x, nC.y + cb.y, nC.z + cb.z});
            }
            /* normalizeNormals */
            for (uint32_t i = 0; i < count; i++) {
                math::Vec3 v = normalAt(i);
                v.normalize();
                storeNormal(i, v);
            }
        }

        /* rocks/geometry.js fragment(): the six-chart stone solid, no place/crop
           (formations are not among the shipped rock recipes). */
        void rockFragment(const Recipe& p, uint32_t seed, RockSource& src) {
            const uint32_t n = p.detail == Detail::Closeup ? 96u : 44u;
            src.rows = n;
            src.cols = n;
            src.grids = 6;
            src.lodGrids.assign(6u, LodGrid{n, n, 2u});
            const uint32_t count = 6u * (n + 1u) * (n + 1u);
            src.vertexCount = count;
            src.position.assign(static_cast<size_t>(count) * 3u, 0.0f);
            src.uv.assign(static_cast<size_t>(count) * 2u, 0.0f);
            src.index.reserve(36u * n * n);

            StoneField field(p, seed);
            StoneSample s;
            math::Vec3 direction;
            std::map<std::string, std::vector<uint32_t>> edges;
            uint32_t vertex = 0;
            uint32_t offset = 0;

            for (uint32_t face = 0; face < 6u; face++) {
                for (uint32_t row = 0; row <= n; row++) {
                    for (uint32_t col = 0; col <= n; col++) {
                        const double u =
                            static_cast<double>(2u * col) - static_cast<double>(n);
                        const double uu = u / static_cast<double>(n);
                        const double v =
                            static_cast<double>(2u * row) - static_cast<double>(n);
                        const double vv = v / static_cast<double>(n);
                        stoneProjectImpl(static_cast<int>(face), uu, vv, direction);
                        field.sample(direction, s);
                        const uint32_t id = vertex++;
                        if (!col || !row || col == n || row == n) {
                            char key[96];
                            std::snprintf(key,
                                          sizeof(key),
                                          "%lld,%lld,%lld",
                                          static_cast<long long>(math::jsRound(direction.x * 1e6)),
                                          static_cast<long long>(math::jsRound(direction.y * 1e6)),
                                          static_cast<long long>(math::jsRound(direction.z * 1e6)));
                            edges[key].push_back(id);
                        }
                        direction.multiplyScalar(s.radius);
                        src.position[static_cast<size_t>(id) * 3u] = f32(direction.x);
                        src.position[static_cast<size_t>(id) * 3u + 1u] = f32(direction.y);
                        src.position[static_cast<size_t>(id) * 3u + 2u] = f32(direction.z);
                        const double tile = static_cast<double>(face);
                        const double x = uu, y = vv;
                        src.uv[static_cast<size_t>(id) * 2u] = f32(
                            ((std::fmod(tile, 3.0)) + 0.5 + x * (0.5 - kInset)) / 3.0);
                        src.uv[static_cast<size_t>(id) * 2u + 1u] = f32(
                            (std::floor(tile / 3.0) + 0.5 + y * (0.5 - kInset)) / 2.0);
                        if (row && col) {
                            const uint32_t a = id - n - 2u;
                            src.index.push_back(a);
                            src.index.push_back(a + 1u);
                            src.index.push_back(id);
                            src.index.push_back(a);
                            src.index.push_back(id);
                            src.index.push_back(id - 1u);
                            offset += 6u;
                        }
                    }
                }
            }
            (void)offset;

            /* computeBoundingBox + translate(-center.x, -min.y, -center.z) + scale */
            double bmin[3] = {src.position[0], src.position[1], src.position[2]};
            double bmax[3] = {src.position[0], src.position[1], src.position[2]};
            for (uint32_t i = 0; i < count; i++) {
                for (int c = 0; c < 3; c++) {
                    const double v = src.position[static_cast<size_t>(i) * 3u + c];
                    bmin[c] = std::min(bmin[c], v);
                    bmax[c] = std::max(bmax[c], v);
                }
            }
            const double center[3] = {(bmin[0] + bmax[0]) * 0.5, (bmin[1] + bmax[1]) * 0.5,
                                      (bmin[2] + bmax[2]) * 0.5};
            const double size[3] = {bmax[0] - bmin[0], bmax[1] - bmin[1], bmax[2] - bmin[2]};
            const double tx = -center[0], ty = -bmin[1], tz = -center[2];
            for (uint32_t i = 0; i < count; i++) {
                src.position[static_cast<size_t>(i) * 3u] = f32(src.position[static_cast<size_t>(i) * 3u] + tx);
                src.position[static_cast<size_t>(i) * 3u + 1u] = f32(src.position[static_cast<size_t>(i) * 3u + 1u] + ty);
                src.position[static_cast<size_t>(i) * 3u + 2u] = f32(src.position[static_cast<size_t>(i) * 3u + 2u] + tz);
            }
            const double sx = (p.height * p.width.value_or(1.0)) / size[0];
            const double sy = p.height / size[1];
            const double sz = (p.height * p.depth.value_or(1.0)) / size[2];
            for (uint32_t i = 0; i < count; i++) {
                src.position[static_cast<size_t>(i) * 3u] = f32(src.position[static_cast<size_t>(i) * 3u] * sx);
                src.position[static_cast<size_t>(i) * 3u + 1u] = f32(src.position[static_cast<size_t>(i) * 3u + 1u] * sy);
                src.position[static_cast<size_t>(i) * 3u + 2u] = f32(src.position[static_cast<size_t>(i) * 3u + 2u] * sz);
            }

            computeVertexNormals(src);

            /* Split UVs only: average the normals of incident faces sharing a
               rounded chart direction. */
            for (const auto& entry : edges) {
                const std::vector<uint32_t>& ids = entry.second;
                math::Vec3 total{0.0, 0.0, 0.0};
                for (uint32_t id : ids) {
                    const math::Vec3 n{src.normal[static_cast<size_t>(id) * 3u],
                                       src.normal[static_cast<size_t>(id) * 3u + 1u],
                                       src.normal[static_cast<size_t>(id) * 3u + 2u]};
                    total.add(n);
                }
                total.normalize();
                for (uint32_t id : ids) {
                    src.normal[static_cast<size_t>(id) * 3u] = f32(total.x);
                    src.normal[static_cast<size_t>(id) * 3u + 1u] = f32(total.y);
                    src.normal[static_cast<size_t>(id) * 3u + 2u] = f32(total.z);
                }
            }
        }
    }  // namespace

    void stoneProject(int face, double u, double v, math::Vec3& out) {
        stoneProjectImpl(face, u, v, out);
    }

    // ── rocks/geometry.js rockGeometry() ─────────────────────────────────────

    void generateRock(const Recipe& p, uint32_t seed, std::span<const double> lodFactors, Variant& out) {
        RockSource src;
        rockFragment(p, seed, src);
        LodModel model;
        model.rock = true;
        model.wood = GridSource{src.position.data(),
                                src.normal.data(),
                                src.uv.data(),
                                nullptr,
                                src.vertexCount,
                                0u,
                                false};
        model.woodGrids = &src.lodGrids;
        model.leaves = 0;
        out.lods.clear();
        for (double factor : lodFactors) {
            const LodCounts counts = planGrids(model, factor);
            Lod lod;
            GridWriter bark(model.wood, counts.barkVertices, counts.barkTriangles, lod.bark, true);
            GridWriter leaf(model.crown, counts.leafVertices, counts.leafTriangles, lod.leaf, false);
            emitGrids(model, factor, bark, leaf);
            lod.leaf = Mesh{};  // rock foliage geometry is empty
            out.lods.push_back(std::move(lod));
        }
        out.stats = MeshStats{};
        generateRockMaps(p, seed, out);
    }

    // ── rocks/field.js stoneField() ──────────────────────────────────────────

    StoneField::StoneField(const Recipe& p, uint32_t seed) : data_(65536) {
        JsRandom rng(seed);
        for (int i = 0; i < 65536; i++) data_[i] = f32(rng() * 2.0 - 1.0);

        column_ = strIs(p.pattern, "column");
        glass_ = strIs(p.pattern, "glass");
        slab_ = strIs(p.pattern, "slate") || strIs(p.pattern, "strata") ||
                strIs(p.pattern, "schist") || strIs(p.pattern, "iron");
        const char* variant = p.variant ? p.variant : "natural";
        double roundAdd = 0.0;
        double fracMul = 1.0;
        if (strIs(variant, "fractured")) {
            roundAdd = -0.42;
            fracMul = 1.6;
        } else if (strIs(variant, "worn")) {
            roundAdd = 0.34;
            fracMul = 0.53;
        } else if (strIs(variant, "polished")) {
            roundAdd = 0.56;
            fracMul = 0.12;
        }
        round_ = math::jsClamp01(p.roundness.value_or(0.0) + roundAdd);
        fracture_ = math::jsClamp01(p.fractures.value_or(0.0) * fracMul +
                                    (strIs(variant, "fractured") ? 0.18 : 0.0));

        const double phase = rng() * kPi * 2.0;
        planeCount_ = column_ ? 6 : glass_ ? 7 : 12;
        for (int i = 0; i < planeCount_; i++) {
            const double a = phase + static_cast<double>(i) * (column_ ? kPi / 3.0 : 2.4);
            const double y = column_ ? 0.0 : (rng() - 0.5) * (slab_ ? 1.26 : 1.76);
            const double r = std::sqrt(1.0 - y * y) *
                             (column_ ? 1.1 : 0.86 + rng() * 0.44);
            planes_[i] = {std::cos(a) * r, y * (slab_ ? 1.0 : 1.19), std::sin(a) * r};
        }
        lean_ = (rng() - 0.5) * 0.47;
        tilt_ = (rng() - 0.5) * 0.33;
        const double strike = phase + 0.63;
        nx_ = std::cos(strike);
        nz_ = std::sin(strike);
        split_ = rng() * 0.84 - 0.42;
        secondary_ = rng() * 0.76 - 0.38;
        weather_ = std::pow(1.0 - round_, 1.2);
        if (glass_) {
            scarCount_ = 17;
            for (int i = 0; i < 17; i++) {
                const double y = 1.0 - (2.0 * i + 1.0) / 17.0;
                const double a = phase + i * 2.4 + 0.5 * rng();
                const double r = std::sqrt(1.0 - y * y);
                const double size = 0.44 + 0.3 * rng();
                const double b = a + 1.1 * size;
                scars_[i] = {std::cos(a) * r, y, std::sin(a) * r, size,
                             std::cos(b) * r * 1.05, y + 0.6 * size,
                             std::sin(b) * r * 1.05};
            }
        }
        patternSchist_ = strIs(p.pattern, "schist") ? 1.0 : 0.0;
        patternFolds_ = strIs(p.pattern, "folds") ? 1.0 : 0.0;
        patternSlate_ = strIs(p.pattern, "slate") ? 1.0 : 0.0;
        layers_ = p.layers.value_or(0.0);
        pores_ = p.pores.value_or(0.0);
    }

    double StoneField::noise(double x, double y, double z, double f) const {
        x *= f;
        y *= f;
        z *= f;
        const double i = std::floor(x), j = std::floor(y), k = std::floor(z);
        const int64_t id = static_cast<int64_t>(i) + 157 * static_cast<int64_t>(j) +
                           4751 * static_cast<int64_t>(k);
        const double a = math::smooth(x - i);
        const double b = math::smooth(y - j);
        const double c = math::smooth(z - k);
        const auto at = [this](int64_t idx) -> double {
            return data_[static_cast<uint64_t>(idx) & 65535u];
        };
        const double l = math::mix(math::mix(at(id), at(id + 1), a),
                                   math::mix(at(id + 157), at(id + 158), a), b);
        const double h = math::mix(math::mix(at(id + 4751), at(id + 4752), a),
                                   math::mix(at(id + 4908), at(id + 4909), a), b);
        return math::mix(l, h, c);
    }

    double StoneField::lattice(double x, double y, double z) const {
        const int64_t idx = static_cast<int64_t>(x) + 157 * static_cast<int64_t>(y) +
                            4751 * static_cast<int64_t>(z);
        return data_[static_cast<uint64_t>(idx) & 65535u];
    }

    void StoneField::sample(const math::Vec3& d, StoneSample& s) const {
        const double x = d.x, y = d.y, z = d.z;
        const double top = y + lean_ * x + tilt_ * z;
        double support;
        if (column_) {
            support = std::fabs(top);
        } else {
            support = math::jsMax(top, -y * 1.06);
            support = math::jsMax(support, std::fabs(x + 0.16 * y + 0.12 * z));
            support = math::jsMax(support, std::fabs(z - 0.16 * x));
        }
        for (int i = 0; i < planeCount_; i++) {
            const Plane& a = planes_[i];
            support = math::jsMax(support, x * a.x + y * a.y + z * a.z);
        }
        if (glass_) {
            support = math::jsMax(support, 1.22 * std::fabs(x) + 0.72 * y);
            support = math::jsMax(support, 1.1 * std::fabs(z) + 0.68 * y);
        }
        const double shape =
            (1.0 + round_ * (0.109 * x * z + 0.094 * x * y + lean_ * z * 0.41)) /
            math::mix(support, 1.0, round_ * 0.86);
        const double a = x * shape, b = y * shape, c = z * shape;
        const double macro = noise(a, b, c, 1.54);
        const double chip = noise(a, b, c, 4.4);
        const double grit = noise(a, b, c, 12.2);
        const double warp = macro * 0.126 + chip * 0.044 + grit * 0.015;
        const double strikeDistance = a * nx_ + c * nz_ + b * 0.26 + warp * 1.03 - split_;
        const double cross = c * nx_ - a * nz_ - b * 0.65 + warp * 0.59 - secondary_;
        double joint = std::fabs(strikeDistance);
        joint = math::jsMin(joint,
                            std::fabs(cross) * 1.55 +
                                math::jsClamp01(0.11 - strikeDistance) * 0.36);
        joint = math::jsMin(joint, std::fabs(strikeDistance + 0.72 + 0.09 * b) * 1.74);
        const double damage = fracture_ *
                              math::jsClamp01(0.56 + 0.93 * chip + 0.64 * macro + 0.47 * grit);
        const double cutBase = math::jsClamp01(1.0 - joint * 7.4);
        const double cut = damage * cutBase * cutBase;
        const double crack = damage * math::jsClamp01(1.0 - joint * 46.0);
        const double step = math::jsClamp01(0.5 - strikeDistance * 16.0) - 0.5;
        const double bed = b + a * (patternSchist_ ? 0.47 : 0.126) + c * 0.054 +
                           warp * (patternFolds_ ? 2.85 : slab_ ? 0.26 : 0.54) +
                           step * fracture_ * 0.075;
        const double band = noise(0.47, bed, 1.93, patternSlate_ ? 19.0 : 7.65);
        const double lip = math::jsClamp01((-band - 0.18) * 2.85 + grit * 0.24) * layers_;
        const double pit = math::jsClamp01((-grit - 0.31) * 2.6) * pores_;
        const double flake = std::fabs(chip + grit * 0.29) - 0.34;
        const double relief =
            (macro * (0.055 + weather_ * 0.056) + chip * 0.017 + grit * 0.008 -
             flake * weather_ * 0.07) *
            (glass_ ? 0.13 : column_ ? 0.25 : 1.0) * (1.0 - round_ * 0.68);
        double dish = 0.0;
        s.ripple = 0.0;
        if (glass_) {
            for (int i = 0; i < scarCount_; i++) {
                const Scar& sc = scars_[i];
                const double q = math::hypot3(x - sc.px, y - sc.py, z - sc.pz) / sc.size;
                const double depth = sc.size * 0.3 * (1.0 - q * q);
                if (depth > dish) {
                    dish = depth;
                    s.ripple =
                        std::sin((math::hypot3(x - sc.ax, y - sc.ay, z - sc.az) / sc.size) * 23.0) *
                        q * q;
                }
            }
        }
        s.dish = dish;
        const double radius =
            shape * (1.0 + relief - dish * (1.0 - round_) +
                     weather_ * (step * fracture_ * 0.084 - 0.136 * cut - 0.043 * lip -
                                 0.046 * pit));
        s.x = a;
        s.y = b;
        s.z = c;
        s.warp = warp;
        s.band = band;
        s.bed = bed;
        s.cut = cut;
        s.crack = crack;
        s.lip = lip;
        s.pit = pit;
        s.macro = macro;
        s.radius = radius;
    }

}  // namespace engine::proctree::detail
