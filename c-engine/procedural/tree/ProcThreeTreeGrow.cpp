#include "procedural/tree/ProcThreeTreeInternal.h"

#include "procedural/tree/ProcThreeTreeNoise.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        inline double jsMin(double a, double b) { return math::jsMin(a, b); }
        inline double jsMax(double a, double b) { return math::jsMax(a, b); }
        inline double smoothstep(double x, double lo, double hi) {
            if (x <= lo) return 0.0;
            if (x >= hi) return 1.0;
            const double t = (x - lo) / (hi - lo);
            return t * t * (3.0 - 2.0 * t);
        }
        [[maybe_unused]] inline double smooth(double x) {
            x = math::jsClamp01(x);
            return x * x * (3.0 - 2.0 * x);
        }
        inline double hypot3(double a, double b, double c) { return std::hypot(a, b, c); }
        bool tightBark(BarkType type) {
            switch (type) {
                case BarkType::Smooth:
                case BarkType::Satin:
                case BarkType::Lenticel:
                case BarkType::Fine:
                case BarkType::Mottled:
                case BarkType::Lace:
                case BarkType::Spotted:
                case BarkType::Scribbly:
                case BarkType::Paper:
                    return true;
                default:
                    return false;
            }
        }
        bool peelingBark(BarkType type) {
            switch (type) {
                case BarkType::Paper:
                case BarkType::Scroll:
                case BarkType::Shaggy:
                case BarkType::Ribbon:
                case BarkType::Stringybark:
                case BarkType::Fibrous:
                    return true;
                default:
                    return false;
            }
        }

        inline bool strIs(const char* a, const char* b) {
            return a && b && std::strcmp(a, b) == 0;
        }
        inline math::Vec3 radial(double a) {
            return math::Vec3(std::cos(a), 0.0, std::sin(a));
        }
        inline double jsRound(double x) { return math::jsRound(x); }
    }  // namespace

    void Batch::vertex(const math::Vec3& p,
                       const math::Vec3& n,
                       double u,
                       double v,
                       const math::Color& c) {
        pos.push_back(static_cast<float>(p.x));
        pos.push_back(static_cast<float>(p.y));
        pos.push_back(static_cast<float>(p.z));
        nor.push_back(static_cast<float>(n.x));
        nor.push_back(static_cast<float>(n.y));
        nor.push_back(static_cast<float>(n.z));
        tint.push_back(static_cast<float>(c.r));
        tint.push_back(static_cast<float>(c.g));
        tint.push_back(static_cast<float>(c.b));
        uv.push_back(static_cast<float>(u));
        uv.push_back(static_cast<float>(v));
        count++;
    }

    void Batch::quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        idx.push_back(a);
        idx.push_back(b);
        idx.push_back(c);
        idx.push_back(a);
        idx.push_back(c);
        idx.push_back(d);
        triangles += 2;
    }

    void Batch::tri(uint32_t a, uint32_t b, uint32_t c) {
        idx.push_back(a);
        idx.push_back(b);
        idx.push_back(c);
        triangles += 1;
    }

    namespace {
        struct OriginLink {
            int32_t id = 0;
            double t = 0.0;
        };

        struct Path {
            std::vector<math::Vec3> pts;
            int32_t id = 0;
            uint32_t tag = 0;
            bool hasCarrier = false;
            OriginLink carrier;

            size_t size() const { return pts.size(); }
            bool empty() const { return pts.empty(); }
            math::Vec3& operator[](size_t i) { return pts[i]; }
            const math::Vec3& operator[](size_t i) const { return pts[i]; }
            math::Vec3& back() { return pts.back(); }
            const math::Vec3& back() const { return pts.back(); }
            math::Vec3& front() { return pts.front(); }
            const math::Vec3& front() const { return pts.front(); }
            void push_back(const math::Vec3& v) { pts.push_back(v); }
            math::Vec3 at(int i) const {
                const int n = static_cast<int>(pts.size());
                return pts[static_cast<size_t>(i < 0 ? n + i : i)];
            }
        };

        struct LeafRecorder {
            std::vector<float> rows;  // stride 11
            uint32_t cursor = 0;

            static void quatFromBasis(const math::Vec3& x,
                                      const math::Vec3& y,
                                      const math::Vec3& z,
                                      double out[4]) {
                const double m11 = x.x, m12 = y.x, m13 = z.x;
                const double m21 = x.y, m22 = y.y, m23 = z.y;
                const double m31 = x.z, m32 = y.z, m33 = z.z;
                const double trace = m11 + m22 + m33;
                double qx = 0.0, qy = 0.0, qz = 0.0, qw = 1.0;
                if (trace > 0.0) {
                    const double s = 0.5 / std::sqrt(trace + 1.0);
                    qw = 0.25 / s;
                    qx = (m32 - m23) * s;
                    qy = (m13 - m31) * s;
                    qz = (m21 - m12) * s;
                } else if (m11 > m22 && m11 > m33) {
                    const double s = 2.0 * std::sqrt(1.0 + m11 - m22 - m33);
                    qw = (m32 - m23) * s;
                    qx = 0.25 * s;
                    qy = (m12 + m21) * s;
                    qz = (m13 + m31) * s;
                } else if (m22 > m33) {
                    const double s = 2.0 * std::sqrt(1.0 + m22 - m11 - m33);
                    qw = (m13 - m31) * s;
                    qx = (m12 + m21) * s;
                    qy = 0.25 * s;
                    qz = (m23 + m32) * s;
                } else {
                    const double s = 2.0 * std::sqrt(1.0 + m33 - m11 - m22);
                    qw = (m21 - m12) * s;
                    qx = (m13 + m31) * s;
                    qy = (m23 + m32) * s;
                    qz = 0.25 * s;
                }
                const double len = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
                if (len == 0.0) {
                    out[0] = 0.0;
                    out[1] = 0.0;
                    out[2] = 0.0;
                    out[3] = 1.0;
                } else {
                    out[0] = qx / len;
                    out[1] = qy / len;
                    out[2] = qz / len;
                    out[3] = qw / len;
                }
            }

            void add(const math::Vec3& base,
                     const math::Vec3& direction,
                     const math::Vec3& side,
                     double width,
                     double length,
                     int kind) {
                math::Vec3 y = direction.clone().normalize();
                if (y.lengthSq() == 0.0) y.set(0.0, 1.0, 0.0);
                math::Vec3 z = math::Vec3().crossVectors(side, y);
                if (z.lengthSq() < 1e-12) {
                    math::Vec3 x;
                    if (std::fabs(y.x) < 0.9) x.set(1.0, 0.0, 0.0);
                    else x.set(0.0, 0.0, 1.0);
                    z.crossVectors(x, y);
                }
                z.normalize();
                math::Vec3 x = math::Vec3().crossVectors(y, z);
                double q[4];
                quatFromBasis(x, y, z, q);
                const size_t o = static_cast<size_t>(cursor) * 11u;
                rows.resize(o + 11u);
                rows[o] = static_cast<float>(cursor);
                rows[o + 1u] = static_cast<float>(base.x);
                rows[o + 2u] = static_cast<float>(base.y);
                rows[o + 3u] = static_cast<float>(base.z);
                rows[o + 4u] = static_cast<float>(q[0]);
                rows[o + 5u] = static_cast<float>(q[1]);
                rows[o + 6u] = static_cast<float>(q[2]);
                rows[o + 7u] = static_cast<float>(q[3]);
                rows[o + 8u] = static_cast<float>(width);
                rows[o + 9u] = static_cast<float>(length);
                rows[o + 10u] = static_cast<float>(kind);
                cursor++;
            }

            math::Vec3 at(uint32_t i) const {
                const size_t o = static_cast<size_t>(i) * 11u;
                return math::Vec3(rows[o + 1u], rows[o + 2u], rows[o + 3u]);
            }
            int kind(uint32_t i) const {
                return static_cast<int>(rows[static_cast<size_t>(i) * 11u + 10u]);
            }
            std::vector<float> finish() const {
                return std::vector<float>(rows.begin(),
                                          rows.begin() + static_cast<size_t>(cursor) * 11u);
            }
        };

        struct TwigArgs {
            math::Vec3 origin;
            math::Vec3 delta;
            double radius = 0.0;
            int segments = 0;
            int sides = 0;
            int level = 0;
            double arch = 0.0;
            double endRatio = 0.0;
            bool ivory = false;
        };

        struct TipPending {
            int32_t id = 0;
            uint32_t rim = 0;
            uint32_t sides = 0;
            math::Vec3 tipDir, tipU, tipV, center;
            double phase = 0.0;
            double tileHeight = 0.0;
            const char* cut = nullptr;
            int64_t indexStart = -1;
        };

        struct JoinInfo {
            int32_t id = 0;
            double focus[7] = {};
        };

        struct Fruiting {
            struct Tip { math::Vec3 base; int32_t branch = 0; };
            struct Limb {
                int32_t branch = 0;
                uint32_t start = 0, sides = 0, segments = 0;
                std::vector<math::Vec3> path;
            };
            std::vector<Tip> tips;
            std::vector<Limb> limbs;
            Batch* wood = nullptr;
        };

        double cubicCalc(double c0, double c1, double c2, double c3, double t) {
            const double t2 = t * t;
            const double t3 = t2 * t;
            return c0 + c1 * t + c2 * t2 + c3 * t3;
        }
        void cubicInit(double& c0, double& c1, double& c2, double& c3,
                       double x0, double x1, double t0, double t1) {
            c0 = x0;
            c1 = t0;
            c2 = -3.0 * x0 + 3.0 * x1 - 2.0 * t0 - t1;
            c3 = 2.0 * x0 - 2.0 * x1 + t0 + t1;
        }
        void cubicInitNonuniform(double& c0, double& c1, double& c2, double& c3,
                                 double x0, double x1, double x2, double x3,
                                 double dt0, double dt1, double dt2) {
            double t1 = (x1 - x0) / dt0 - (x2 - x0) / (dt0 + dt1) + (x2 - x1) / dt1;
            double t2 = (x2 - x1) / dt1 - (x3 - x1) / (dt1 + dt2) + (x3 - x2) / dt2;
            t1 *= dt1;
            t2 *= dt1;
            cubicInit(c0, c1, c2, c3, x1, x2, t1, t2);
        }
        math::Vec3 catmullRomPoint(const std::vector<math::Vec3>& points, double t) {
            const size_t l = points.size();
            const double p = static_cast<double>(l - 1u) * t;
            int intPoint = static_cast<int>(std::floor(p));
            double weight = p - static_cast<double>(intPoint);
            if (weight == 0.0 && intPoint == static_cast<int>(l) - 1) {
                intPoint = static_cast<int>(l) - 2;
                weight = 1.0;
            }
            math::Vec3 p0, p3;
            if (intPoint > 0) {
                p0 = points[static_cast<size_t>((intPoint - 1) % static_cast<int>(l))];
            } else {
                p0 = points[0].clone().sub(points[1]).add(points[0]);
            }
            const math::Vec3& p1 = points[static_cast<size_t>(intPoint % static_cast<int>(l))];
            const math::Vec3& p2 = points[static_cast<size_t>((intPoint + 1) % static_cast<int>(l))];
            if (intPoint + 2 < static_cast<int>(l)) {
                p3 = points[static_cast<size_t>((intPoint + 2) % static_cast<int>(l))];
            } else {
                p3 = points[l - 1u].clone().sub(points[l - 2u]).add(points[l - 1u]);
            }
            double dt0 = std::pow(p0.distanceTo(p1) * p0.distanceTo(p1), 0.25);
            double dt1 = std::pow(p1.distanceTo(p2) * p1.distanceTo(p2), 0.25);
            double dt2 = std::pow(p2.distanceTo(p3) * p2.distanceTo(p3), 0.25);
            if (dt1 < 1e-4) dt1 = 1.0;
            if (dt0 < 1e-4) dt0 = dt1;
            if (dt2 < 1e-4) dt2 = dt1;
            double cx0, cx1, cx2, cx3, cy0, cy1, cy2, cy3, cz0, cz1, cz2, cz3;
            cubicInitNonuniform(cx0, cx1, cx2, cx3, p0.x, p1.x, p2.x, p3.x, dt0, dt1, dt2);
            cubicInitNonuniform(cy0, cy1, cy2, cy3, p0.y, p1.y, p2.y, p3.y, dt0, dt1, dt2);
            cubicInitNonuniform(cz0, cz1, cz2, cz3, p0.z, p1.z, p2.z, p3.z, dt0, dt1, dt2);
            return math::Vec3(cubicCalc(cx0, cx1, cx2, cx3, weight),
                              cubicCalc(cy0, cy1, cy2, cy3, weight),
                              cubicCalc(cz0, cz1, cz2, cz3, weight));
        }
        std::vector<math::Vec3> catmullRomPoints(const std::vector<math::Vec3>& points,
                                                 int divisions) {
            std::vector<math::Vec3> out;
            out.reserve(static_cast<size_t>(divisions) + 1u);
            for (int d = 0; d <= divisions; d++) {
                out.push_back(catmullRomPoint(points, static_cast<double>(d) /
                                                           static_cast<double>(divisions)));
            }
            return out;
        }

        inline math::Vec3 samplePath(const std::vector<math::Vec3>& points, double t) {
            const double x = t * static_cast<double>(points.size() - 1u);
            const int i = static_cast<int>(
                jsMin(static_cast<double>(points.size() - 2u), std::floor(x)));
            return points[static_cast<size_t>(i)].clone().lerp(
                points[static_cast<size_t>(i) + 1u], x - static_cast<double>(i));
        }

        inline double taperRadius(double base, double t, int level, double tip = 0.027) {
            const double collar = level && level < 3 ? 1.0 + 0.28 * std::exp(-t * 15.0) : 1.0;
            const double tipFloor = jsMax(0.0, jsMin(1.0, tip));
            return base * collar *
                   (tipFloor + (1.0 - tipFloor) * std::pow(1.0 - t, level ? 0.86 : 0.76));
        }
        inline double childOriginCap(double parentAt, double fraction = 0.9) {
            return (parentAt * fraction) / 1.28;
        }
        inline double boleRadius(double formHeight, double start, double t) {
            const double split = jsMin(0.9, start / formHeight);
            const double crown = jsMax(0.0, (t - split) / (1.0 - split));
            return (0.99 - 0.26 * t) * (1.0 - 0.965 * std::pow(crown, 0.87));
        }

        constexpr int kVoxels = 48;
        constexpr int kLayer = kVoxels * kVoxels;
        inline int voxel(double v, double h, double shift) {
            return static_cast<int>(
                jsMin(static_cast<double>(kVoxels - 1),
                      jsMax(0.0, std::floor(((v / h + shift) * kVoxels) / 1.7))));
        }
        inline int voxelAt(const std::vector<float>& a, size_t i, double h) {
            return voxel(a[i], h, 0.85) + kVoxels * voxel(a[i + 2u], h, 0.85) +
                   kLayer * voxel(a[i + 1u], h, 0.08);
        }
        std::vector<float> canopyDensity(const std::vector<float>& pos,
                                         size_t end,
                                         size_t stride,
                                         double h,
                                         double weight) {
            std::vector<float> vox(static_cast<size_t>(kVoxels) * kVoxels * kVoxels, 0.0f);
            for (size_t i = 0; i < end; i += stride) {
                vox[static_cast<size_t>(voxelAt(pos, i, h))] += static_cast<float>(weight);
            }
            for (int y = kVoxels - 2; y >= 0; y--) {
                for (int z = 1; z < kVoxels - 1; z++) {
                    for (int x = 1; x < kVoxels - 1; x++) {
                        const int i = x + z * kVoxels + y * kLayer;
                        const int j = i + kLayer;
                        vox[static_cast<size_t>(i)] +=
                            0.86f * (vox[static_cast<size_t>(j)] * 0.4f +
                                     0.15f * (vox[static_cast<size_t>(j - 1)] +
                                              vox[static_cast<size_t>(j + 1)] +
                                              vox[static_cast<size_t>(j - kVoxels)] +
                                              vox[static_cast<size_t>(j + kVoxels)]));
                    }
                }
            }
            return vox;
        }
        void shadeCanopy(std::vector<float>& pos,
                         std::vector<float>& tint,
                         size_t end,
                         const std::vector<float>& vox,
                         double h,
                         bool native) {
            for (size_t i = 0; i < end; i += 3u) {
                const double ao =
                    0.18 + 0.82 * std::exp(-static_cast<double>(
                                               vox[static_cast<size_t>(voxelAt(pos, i, h))]) *
                                           1.28);
                const double shade = native ? 0.48 + 0.52 * ao : ao;
                tint[i] *= static_cast<float>(shade);
                tint[i + 1u] *= static_cast<float>(shade);
                tint[i + 2u] *= static_cast<float>(shade);
            }
        }
    }  // namespace

    namespace {
        /* A generated table record read with an optional key prefix, so one
           style record serves both its flower (prefix "") and fruit (prefix
           "fruit.") halves, the way JS destructures `const { fruit, ...flower }`. */
        struct RecView {
            const PlantRecord* rec = nullptr;
            const char* prefix = "";
            std::string full(const char* key) const {
                std::string s(prefix ? prefix : "");
                s += key;
                return s;
            }
            double num(const char* key, double fallback = 0.0) const {
                if (!rec) return fallback;
                return rec->num(full(key).c_str(), fallback);
            }
            Opt opt(const char* key) const {
                if (!rec) return std::nullopt;
                return rec->opt(full(key).c_str());
            }
            const char* str(const char* key) const {
                if (!rec) return nullptr;
                return rec->str(full(key).c_str());
            }
            bool has(const char* key) const {
                if (!rec) return false;
                return rec->has(full(key).c_str());
            }
            bool flag(const char* key) const {
                if (!rec || !rec->has(full(key).c_str())) return false;
                const std::string k = full(key);
                const Opt v = rec->opt(k.c_str());
                if (v) return *v != 0.0;
                const char* s = rec->str(k.c_str());
                return s != nullptr && *s != '\0';
            }
        };

        /* plants/shrub-blooms.js shrubOrgans(): what a shrub shows, if its
           species has a bloom style. */
        struct ShrubOrgans {
            bool valid = false;
            bool none = false;
            bool fruit = false;
            bool flower = false;
            bool both = false;
            const PlantRecord* style = nullptr;
        };

        inline void acrossAxis(const math::Vec3& axis, math::Vec3& u, math::Vec3& v) {
            const math::Vec3 up(0.0, 1.0, 0.0);
            u.crossVectors(up, axis);
            if (u.lengthSq() < 1e-4) u.set(1.0, 0.0, 0.0);
            u.normalize();
            v.crossVectors(axis, u);
        }
    }  // namespace

    struct TreeGrow {
        TreeGrow(const Recipe& recipe, const Profile& prof, uint32_t s)
            : stored(recipe), p(stored), profile(prof), seed(s) {}

        Recipe stored;
        const Recipe& p;
        const Profile& profile;
        uint32_t seed;
        const PlantRecord* shrubStyleRec = nullptr;
        const PlantRecord* shrubHabitRec = nullptr;
        const PlantRecord* shrubProfileRec = nullptr;
        const PlantRecord* shrubLeafRec = nullptr;
        NoiseSource surfaceNoise{0u};
        BarkField barkRelief{};
        double h = 0.0;
        Batch wood, foliage;
        std::vector<LodGrid> grids;
        std::vector<uint8_t> tipCaps;
        std::vector<uint32_t> tipSources;
        std::vector<float> branches;
        std::vector<float> joints;
        std::vector<float> skin;
        std::vector<float> blades;
        LeafRecorder placements;
        std::vector<TipPending> tipPending;
        std::vector<JoinInfo> joins;
        std::unordered_map<uint32_t, OriginLink> origins;
        std::unordered_map<uint32_t, TwigArgs> unbuilt;
        std::unordered_map<uint32_t, double> attachments;
        uint32_t nextTag = 1;
        JsRandom rng;
        JsRandom leafRand;
        Trunk trunk;
        Trunk* parent = nullptr;
        int rows = 2;

        bool cards = false;
        bool bush = false;
        bool palm = false;
        bool conifer = false;
        bool nativeBoughs = false;
        bool spired = false;
        bool domed = false;
        bool swept = false;
        bool coast = false;
        bool zigzag = false;
        bool narrow = false;
        bool oak = false;
        bool beech = false;
        bool tulip = false;
        bool aspen = false;
        bool umbrella = false;
        bool willow = false;
        bool bristle = false;
        bool spruce = false;
        bool pine = false;
        bool fanPalm = false;
        bool washingtonia = false;
        bool windmill = false;
        bool doum = false;
        bool desertDate = false;
        bool traveller = false;
        bool waxPalm = false;
        bool feather = false;
        bool featherBole = false;
        bool quiver = false;
        bool joshua = false;
        bool puzzle = false;
        bool dragon = false;
        bool norfolk = false;
        bool parana = false;
        bool tuft = false;
        bool coconut = false;
        bool date = false;
        bool fern = false;
        bool royal = false;
        bool acai = false;
        bool wine = false;
        bool seaGrape = false;
        bool ghaf = false;
        bool argan = false;
        bool apple = false;
        bool orange = false;
        bool patula = false;
        bool rhodo = false;
        bool mountainBirch = false;
        bool quadrijuga = false;
        bool andean = false;
        bool silverFern = false;
        bool snow = false;
        bool alder = false;
        bool tualang = false;
        bool guanacaste = false;
        bool brazil = false;
        bool kauri = false;
        bool jack = false;
        bool loopRoot = false;
        bool lenga = false;
        bool stilts = false;
        bool grandidier = false;
        bool pohutukawa = false;
        bool silverBirch = false;
        bool paperBirch = false;
        bool riverBirch = false;
        bool himalayan = false;
        bool birch = false;
        bool palo = false;
        bool silk = false;
        bool fever = false;
        bool cabbage = false;
        bool fig = false;
        bool cork = false;
        bool whitePine = false;
        bool blackPine = false;
        bool deodar = false;
        bool floss = false;
        bool marula = false;
        bool stone = false;
        bool mangrove = false;
        bool kapok = false;
        bool larch = false;
        bool dawn = false;
        bool giant = false;
        bool rainbow = false;
        bool redbud = false;
        bool chain = false;
        bool cedar = false;
        bool gum = false;
        bool baobab = false;
        bool redwood = false;
        bool ginkgo = false;
        bool olive = false;
        bool banyan = false;
        bool poinciana = false;
        bool bald = false;
        bool babul = false;
        bool jujube = false;
        bool hingot = false;
        bool greyMangrove = false;
        bool pillared = false;
        bool yew = false;
        bool yellowwood = false;
        bool cypress = false;
        bool layered = false;
        bool swiss = false;
        bool corkOak = false;
        bool kauriHabit = false;
        bool grounded = false;
        bool native = false;
        bool canes = false;
        bool sprig = false;
        bool bloom = false;
        bool axillary = false;
        bool ulmo = false;
        bool flowerShape = false;
        bool organAtlas = false;
        bool reproductive = true;
        bool extra = false;
        bool fruit = false;
        bool plumes = false;
        bool mixedFlowers = false;
        bool detail = false;
        bool curvedFans = false;
        bool paddle = false;
        bool gumLeaves = false;
        bool gumFlowers = false;
        bool gumCrown = false;
        bool shedding = false;
        bool limited = false;
        bool blunt = false;
        bool drawnTrunk = false;
        bool sketchAxes = false;
        bool clipped = false;
        bool nativeSkin = false;
        bool relief = false;
        bool form = false;
        bool crownForm = false;
        bool site = false;
        bool ends = false;
        bool fruiting = false;
        FruitSpec fruitSpec;
        bool hasFruitSpec = false;
        std::vector<FruitTip> fruitTips;
        std::vector<FruitLimb> fruitLimbs;
        FruitClusters fruitClusters;
        bool cropTips = false;
        bool petals = false;
        bool cymes = false;
        bool uprooted = false;
        bool pollarded = false;
        bool pruned = false;
        bool sapling = false;
        bool oldHabit = false;
        bool windswept = false;
        bool deadHabit = false;
        bool charred = false;
        bool lightning = false;
        bool storm = false;
        bool snowHabit = false;
        bool moss = false;
        bool winter = false;
        bool dead = false;
        bool natural = true;
        bool cut = false;
        bool regrow = false;
        bool stubStart = false;
        bool stubs = false;
        bool sketch = false;
        bool rootSite = false;
        bool epiphytes = false;
        bool season = false;
        bool growth = false;
        bool development = false;
        bool dieback = false;
        bool deadStubs = false;
        bool branchSketch = false;
        bool farmFruit = false;
        bool legacyBranchCards = false;
        bool shader = false;
        bool phenology = false;
        bool prairieMesh = false;
        bool barkDevelopment = false;
        bool exposure = false;
        double formBend = 0.0;
        bool formFill = false;
        math::Vec3 coastVec;
        math::Color young;
        bool bands = false;
        bool girdled = false;

        math::Color leafColor, tipColor, color;
        math::Vec3 pt, fold, smoothNormal, end, axis, across;
        math::Vec3 shootNormal, shootU, shootV, sprayBase, tangent;
        int bladeRows = 2, bladeCols = 2;
        double width = 0.0;
        double bladeScale = 1.0;
        uint32_t leaves = 0;
        ShootLayout sprigLayout;
        bool hasSprig = false;
        double shootHeight = 0.0, shootLeafSize = 0.0, shootDroop = 0.0;
        double responseLateral = 1.0, responseBlade = 1.0, responseSpacing = 1.0, responseBuds = 0.0;
        double scale = 1.0;
        double lateralHeight = 0.0;
        double shootFraction = 0.0;
        double sprayFraction = 0.0;
        bool hasSprayRand = false;
        JsRandom sprayRng;
        double sprayScale = 0.0;
        double sprayWidth = 0.42;
        double organRandSeed = 0.0;
        bool hasOrganRand = false;
        JsRandom organRng;
        double flowerRandSeed = 0.0;
        bool hasFlowerRand = false;
        JsRandom flowerRng;
        double bareRandSeed = 0.0;
        bool hasBareRand = false;
        JsRandom bareRng;
        double bloomRate = 0.0, bloomSize = 0.0;
        double adultGumLength = 0.0;
        bool hasAdultGumLength = false;
        double profileWidth = 0.0;
        double profileDense = 1.0;
        double profileLengthScale = 1.0;
        double profileSplit = 0.3;
        double profileFingers = 21.0;
        double profileBloom = 0.7;
        double profileBloomScale = 1.0;
        bool profileBloomScalePresent = false;
        bool profileTurned = false;
        double profileTurnedValue = 0.0;
        double profileSunTile = 0.0;
        bool profileSunTilePresent = false;
        double profileUpright = 0.0;
        bool profileJuvenile = false;
        double profileYouth = 0.0;
        bool profileTipSpray = false;
        double profileTipSprayValue = 0.0;
        bool profileAxillary = false;
        const char* profileAxillaryKind = nullptr;
        double profileGumJuvenile = 0.0;
        bool profileGumJuvenilePresent = false;
        bool profileGumWax = false;
        double profileGumWaxValue = 0.0;
        bool profileBrush = false;
        bool profileSprig = false;
        double profileTwigs = 0.0;
        bool profileTwigsPresent = false;
        bool profileBlunt = false;
        const char* profileMarks = nullptr;
        const char* profileShape = nullptr;
        double profileOak = 0.0;
        bool profileOakPresent = false;
        const char* profileOakKind = nullptr;
        const char* profilePalmKind = nullptr;
        const char* profileFormKind = nullptr;
        const char* profileBladeKind = nullptr;
        double profilePetiole = 0.0;
        bool profilePetiolePresent = false;
        double profileBend = 0.0;
        bool profileBendPresent = false;
        double profileRibs = 0.0;
        bool profileRibsPresent = false;
        double profileTeeth = 0.0;
        bool profileTeethPresent = false;
        double profileTooth = 0.0;
        bool profileToothPresent = false;
        double profileLobes = 0.0;
        bool profileLobesPresent = false;
        double profileDepth = 0.0;
        bool profileDepthPresent = false;
        double profilePairs = 0.0;
        bool profilePairsPresent = false;
        double profilePinnae = 0.0;
        bool profilePinnaePresent = false;
        double profileRise = 0.0;
        bool profileRisePresent = false;
        double profileTuft = 0.0;
        bool profileTuftPresent = false;
        double profileRows = 0.0;
        bool profileRowsPresent = false;
        bool profileRounded = false;
        bool profileNeedled = false;
        bool profileScales = false;
        bool profileTerminal = true;
        bool profileTerminalPresent = false;
        double profileThin = 1.0;
        bool profileThinPresent = false;
        double profileBurst = 0.0;
        bool profileBurstPresent = false;
        double profileWeep = 0.0;
        bool profileWeepPresent = false;
        double profileSpruceScale = 0.0;
        bool profileSprucePresent = false;
        double profilePineScale = 0.0;
        bool profilePinePresent = false;
        double profileBranchletScale = 0.0;
        bool profileBranchletPresent = false;
        const char* profileBranchletLayout = nullptr;
        double profileBranchletSize = 0.0;
        double profileBranchletLength = 0.0;
        double profileBranchletWidth = 0.0;
        double profileBranchletAspect = 1.0;
        double profileBranchletForks = 0.0;
        bool hasBlossoms = false;
        double coniferScale = 0.0;
        double coniferAspect = 1.0;

        bool blossoms = false;
        Shape organShape = Shape::None;
        bool tipSpray = false;
        bool broadleaf = false;
        double broadLower = 1.0, broadUpper = 1.0, broadFork = 0.0, broadTip = 0.0;
        bool pineShoots = false;
        double stemHeight = 0.0;
        math::Vec3 leader;
        Path trunkPath;
        bool rootFocus = false;
        double shoots = 6.0;
        std::vector<ShootTier> tiers;
        bool hasTiers = false;
        double crownTop = 0.0;
        double taperDenom = 0.2;
        double dome = 0.0;
        bool hasShell = false;
        double offset = 0.0;
        bool drawn = false;
        bool hasBough = false;
        double formArms = 0.0, formHeight = 0.0, formReach = 0.0, formDrop = 0.0;
        bool formBasal = false;
        double bladeStride = 0.0;
        double canopyLeafScale = 0.0;

        struct CrownShell {
            math::Vec3 axis;
            double top = 0.0, foot = 0.0, middle = 0.0, wide = 0.0, depth = 0.0;
            bool flat = false;
            math::Vec3 limb(double a, double u, double jitter) const;
            math::Vec3 trim(math::Vec3 point, double limit = 1.0) const;
        } shell;

        struct BoughResult {
            math::Vec3 base;
            double direction = 0.0, reach = 0.0, rise = 0.0, edge = 0.0, radius = 0.0;
        };
        std::vector<Path> scaffoldLeaders;
        std::vector<double> scaffoldAngles;
        std::vector<double> scaffoldRadii;
        double scaffoldSpan = 0.0, scaffoldSplit = 0.0;
        BoughResult boughAt(int i, double azimuth);

        void buildScaffold();
        void shrubStem(int i, double a);
        void cane(int i, double a);
        void featherFrond(const math::Vec3& origin, double azimuth, double u);
        void fanBlade(const math::Vec3& base,
                      math::Vec3 dir,
                      math::Vec3 side,
                      double size,
                      double shade,
                      bool dry = false);
        void montereyBranch(double angle, double u);
        void scales(const Path& line, double tint);
        void araucaria(int i, double offset);
        void peelBark();

        ShrubOrgans shrubOrgans() const;
        void bloomCard(const math::Vec3& base,
                       const math::Vec3& dir,
                       const math::Vec3& side,
                       double size,
                       double w,
                       int tile,
                       double tint,
                       const math::Vec3& normal,
                       double cup,
                       double round);
        void arrangeShrub(const RecView& s,
                          math::Vec3 node,
                          math::Vec3 out,
                          double unit,
                          int tile,
                          double clear,
                          bool both);
        void shrubBloom(const Path& shoot,
                        int m,
                        const ShrubOrgans& organs,
                        std::vector<math::Vec3>& placed);
        void floweringSpray(const char* kind,
                            const math::Vec3& tip,
                            double a,
                            double scale,
                            double light,
                            double spike);
        void inflorescences(const Path& line,
                            double count,
                            double from,
                            double to,
                            const math::Vec3& cluster,
                            const std::function<double(double)>* radiusAt,
                            double share = 1.0);
        double domeStrength() const;
        double branchReach(double u) const;
        void makeShell(const Path& trunkPath);
        void run();
        double j() { return leafRand() * 2.0 - 1.0; }
        double r() { return rng() * 2.0 - 1.0; }

        void blade(const math::Vec3& base,
                   math::Vec3 dir,
                   math::Vec3 side,
                   double size,
                   const math::Vec3& cluster,
                   double tint,
                   double w,
                   bool blossom = false,
                   int flowerTile = -1);
        void bladeGrid(const math::Vec3& base,
                       const math::Vec3& dir,
                       const math::Vec3& side,
                       double size,
                       double w,
                       int variant,
                       bool twig,
                       bool blossom,
                       double curl);
        void spray(const Path& line,
                   const math::Vec3& cluster,
                   double tint,
                   double multiplier = 1.0,
                   double start = 0.0,
                   bool lateralBud = false,
                   double extent = 1.0);
        void attachBlade(const math::Vec3& base);
        OriginLink lastLink() const;
        void setupFoliage();
        math::Vec3 at(const Path& path, double t);
        std::function<void(const Path&)> makeRoots();

        // crownForm (woodlandCrowns) fields used by the shipped species.
        double crownStem = 0.0;
        double crownArch = 0.0;
        double crownForkLift = 1.0;
        double crownWidths[5] = {1.0, 1.0, 1.0, 1.0, 1.0};
        int crownTiers = 0;
        bool crownDomed = false;
        bool crownSpire = false;
        bool crownPointed = false;
        bool crownFlat = false;
        double crownRosette = 0.0;
        double crownTuft = 0.0;
        bool crownBole = false;
        double crownBoleWidths[5] = {1.0, 1.0, 1.0, 1.0, 1.0};
        double crownLowerDrop = 0.0;
        double crownPlates = 0.0;
        double crownParasol = 0.0;
        bool crownCurtain = false;
        double crownCurtainValue = 0.0;
        double crownFlatValue = 0.0;
        double crownDomeValue = 0.0;
        bool crownHasDome = false;
        double crownForkStart = 0.0;
        bool crownHasForkStart = false;
        int crownStems = 0;
        bool crownRopes = false;
        const char* crownDraw = nullptr;
        bool crownHasBladeRows = false;
        double crownBladeRows[2] = {0.0, 0.0};
        double crownButtress = 0.0;
        bool crownHasButtress = false;
        double crownSag = 0.0;

        void setup();
        Path limb(const math::Vec3& origin,
                  const math::Vec3& delta,
                  double radius,
                  int segments,
                  int sides,
                  int level,
                  double arch = 0.0,
                  double endRatio = 0.0,
                  bool ivory = false,
                  const std::function<void(const Path&)>* root = nullptr,
                  const Path* guide = nullptr,
                  const char* landing = nullptr,
                  bool terminal = false);
    };

    namespace {
        inline bool endsWith(const char* s, const char* suffix) {
            if (!s || !suffix) return false;
            const size_t ls = std::strlen(s), lf = std::strlen(suffix);
            return ls >= lf && std::strcmp(s + ls - lf, suffix) == 0;
        }

        bool supportsSurfaceRoots(const Recipe& p, const Profile& profile) {
            if (p.habit == Habit::Uprooted) return false;
            if (p.asset != Asset::None) return false;
            if (profile.plantKind != PlantKind::None) return false;
            if (profile.shrubs.present) return false;
            static const char* const specialised[] = {
                "Traveller\u2019s Tree", "Cabbage Tree", "Mountain Cabbage Tree",
                "Joshua Tree", "Dragon's Blood Tree", "Quiver Tree",
                "Rhizophora racemosa", "Bald Cypress",
            };
            for (const char* name : specialised) {
                if (strIs(p.species, name)) return false;
            }
            if (endsWith(p.species, " Palm") || endsWith(p.species, " Tree Fern") ||
                endsWith(p.species, " Mangrove"))
                return false;
            return true;
        }

        struct RootSection {
            math::Vec3 center;
            double halfWidth = 0.0;
            double height = 0.0;
        };

        struct RootState {
            TreeGrow* g = nullptr;
            JsRandom rng;
            JsRandom relief;
            JsRandom forks;
            double r = 0.0;
            double amount = 0.0;
            bool paper = false;
            bool sleek = false;
            double stout = 0.0;
            int index = 0;
            int shallow = 0;
            std::vector<math::Vec3> rim;

            double collar(math::Vec3& direction) {
                double best = -1e300;
                math::Vec3 foot;
                bool hasFoot = false;
                for (const math::Vec3& v : rim) {
                    const double radius = v.length();
                    const double alignment = direction.dot(v) / radius;
                    if (alignment < 0.97) continue;
                    const double score = radius + r * 5.0 * (alignment - 1.0);
                    if (score > best) {
                        best = score;
                        foot = v;
                        hasFoot = true;
                    }
                }
                if (!hasFoot) return r;
                direction.copy(foot).normalize();
                return foot.length();
            }

            std::function<double(double)> wall(const math::Vec3& direction) const {
                const TreeGrow& gg = *g;
                const Batch& wood = gg.wood;
                const uint32_t stride = gg.trunk.sides + 1u;
                const double pathLen = static_cast<double>(gg.trunk.path.size());
                const double rows = math::jsMin(
                    pathLen - 1.0,
                    std::ceil((0.35 / gg.trunk.reach) * (pathLen - 1.0)));
                std::vector<std::pair<double, double>> profile;
                math::Vec3 v;
                for (uint32_t row = 0; row <= static_cast<uint32_t>(rows); row++) {
                    double out = 0.0, y = 0.0;
                    for (uint32_t s = 0; s < gg.trunk.sides; s++) {
                        v.fromArray(wood.pos.data(),
                                    3u * (static_cast<size_t>(row) * stride + s));
                        const double d = direction.dot(v);
                        if (d > out && d > 0.96 * std::hypot(v.x, v.z)) {
                            out = d;
                            y = v.y;
                        }
                    }
                    profile.push_back({out, y});
                }
                const uint32_t rowCount = static_cast<uint32_t>(rows);
                return [profile, rowCount](double d) -> double {
                    uint32_t i = 0;
                    while (i < rowCount && profile[i + 1u].first > d) i++;
                    if (i == rowCount) return profile[i].second;
                    const double a = profile[i].first, low = profile[i].second;
                    const double b = profile[i + 1u].first, high = profile[i + 1u].second;
                    return a <= d ? 0.0 : low + ((high - low) * (a - d)) / (a - b);
                };
            }

            void blend(const math::Vec3& pos,
                       math::Vec3& normal,
                       math::Color& colour,
                       double startAngle) {
                TreeGrow& gg = *g;
                const std::vector<math::Vec3>& path = gg.trunk.path;
                size_t i = 0;
                while (i < path.size() - 2u && path[i + 1u].y < pos.y) i++;
                const double denom = math::jsMax(0.0001, path[i + 1u].y - path[i].y);
                const double t = math::jsMax(0.0, math::jsMin(0.999, (pos.y - path[i].y) / denom));
                const double row = static_cast<double>(i) + t;
                const math::Vec3 centre = path[i].clone().lerp(path[i + 1u], t);
                const double offset = std::atan2(centre.z - pos.z, pos.x - centre.x) - startAngle;
                double angle = startAngle + std::atan2(std::sin(offset), std::cos(offset));
                if (gg.trunk.plank != 0.0)
                    angle = finAngle(
                        angle,
                        (gg.trunk.reach * row) / (static_cast<double>(path.size()) - 1.0));
                const double col =
                    (angle * static_cast<double>(gg.trunk.sides)) / (2.0 * math::kPi);
                SurfaceSample base;
                surface(gg.trunk, row, col, false, base);
                const double dist = pos.distanceTo(base.pos);
                const double mix = 1.0 - smoothstep(dist / r, 0.08, 0.94);
                if (mix == 0.0) return;
                SurfaceSample uv;
                surface(gg.trunk, row, col, true, uv);
                gg.joints.push_back(static_cast<float>(gg.wood.count));
                gg.joints.push_back(static_cast<float>(uv.u));
                gg.joints.push_back(
                    static_cast<float>(uv.v - (0.4 * dist) / gg.trunk.tileHeight));
                gg.joints.push_back(static_cast<float>(mix));
                math::Color bark;
                bark.setRGB(base.tint.x, base.tint.y, base.tint.z);
                colour.lerp(bark, mix);
                normal.lerp(base.normal, mix).normalize();
            }

            std::vector<RootSection> trace(const math::Vec3& base,
                                           const math::Vec3& direction,
                                           double length,
                                           double width,
                                           bool low,
                                           double foot,
                                           bool fork,
                                           bool fin,
                                           const std::function<double(double)>* over) {
                TreeGrow& gg = *g;
                JsRandom& random = fork ? forks : rng;
                const math::Vec3 up(0.0, 1.0, 0.0);
                math::Vec3 side = math::Vec3().crossVectors(direction, up);
                const double phase = random() * 2.0 * math::kPi;
                const double startAngle = std::atan2(-direction.z, direction.x);
                const double curve = (random() - 0.5) * 0.24;
                const bool compact = amount == 0.0;
                const double long_ = fork ? 1.0 : smoothstep(amount, 0.0, 0.35);
                const double curl =
                    fork ? 1.0 : long_ * smoothstep((length - foot) / r, 0.3, 2.2);
                const double drift = (random() - 0.5) * (0.06 + 0.37 * curl);
                const bool close = gg.p.detail == Detail::Closeup;
                const int segments =
                    fork ? 8 : compact ? (close ? 12 : 8) : close ? 24 : 16;
                const int sides = fork ? 8 : compact ? 10 : close ? 16 : 12;
                gg.grids.push_back(LodGrid{static_cast<uint32_t>(segments),
                                           static_cast<uint32_t>(sides),
                                           static_cast<uint32_t>(fork ? 2 : 1)});
                gg.branches.push_back(-1.0f);
                gg.branches.push_back(0.0f);
                gg.branches.push_back(0.0f);
                math::Color colour;
                std::vector<RootSection> sections;
                sections.reserve(static_cast<size_t>(segments) + 1u);
                for (int i = 0; i <= segments; i++) {
                    const double t = static_cast<double>(i) / static_cast<double>(segments);
                    const double d =
                        length * (compact ? std::sin((t * math::kPi) / 2.0) : t);
                    const double bend =
                        t * (curl * curve * std::sin(7.0 * t + phase) + drift * t +
                             0.018 * std::sin(14.0 * t - phase));
                    math::Vec3 center = base.clone()
                                            .addScaledVector(direction, d)
                                            .addScaledVector(side, length * bend);
                    const double out = d / length;
                    const double sink = 1.0 - out * out;
                    const double taper = math::mix(
                        0.004 + 0.996 * std::sqrt(sink),
                        0.008 + 0.992 * (1.0 - 0.49 * t) *
                            std::sqrt(1.0 - std::pow(t, 5.0)),
                        long_);
                    const double rough = 0.25 + 0.75 * long_;
                    const double swell =
                        1.0 + rough * (0.136 * std::sin(11.0 * t + phase) +
                                       0.064 * std::sin(19.0 * t - phase));
                    const double shoulder =
                        fork ? 0.0 : 1.0 - smoothstep(d, 0.0, foot + r * 1.2);
                    const double lean =
                        fork ? 0.0
                             : r * (low ? 0.2 : 1.0) *
                                   std::pow(math::jsMax(0.0, 1.0 - d / (foot + r * 0.9)), 2.0);
                    const double rise = over ? math::jsMin(lean, 0.8 * (*over)(d)) : lean;
                    const double inlet = i == 0 ? (fork ? 0.38 : fin ? 0.3 : 0.51) : 1.0;
                    const double spread = fin ? 0.25 + 0.75 * smoothstep(d, 0.0, foot) : 1.0;
                    const double halfWidth =
                        width * taper * swell * (1.0 + (fin ? 0.0 : 0.59) * shoulder) *
                        inlet * spread;
                    const double crest = low ? 0.25 + 0.065 * std::sin(13.0 * t + phase)
                                             : 0.94 + 0.16 * std::sin(8.0 * t + phase);
                    const double blunt = math::mix(
                        (sleek || fin ? 0.44 : 0.62) * std::sqrt(sink),
                        1.0 - 0.99 * smoothstep(t, 0.54, 1.0),
                        long_);
                    const double height =
                        halfWidth * crest * blunt +
                        rise * (fin ? 0.38 : 1.0) *
                            (1.0 - 0.99 * smoothstep(t, 0.54, 1.0)) +
                        0.0004 * r;
                    sections.push_back(RootSection{center, halfWidth, height});
                    gg.trunk.extent = math::jsMax(gg.trunk.extent, center.length() + halfWidth);
                }
                double distance = 0.0;
                for (int i = 0; i <= segments; i++) {
                    const double t = static_cast<double>(i) / static_cast<double>(segments);
                    const RootSection& sec = sections[static_cast<size_t>(i)];
                    const RootSection& prev =
                        sections[static_cast<size_t>(math::jsMax(0, i - 1))];
                    const RootSection& next =
                        sections[static_cast<size_t>(math::jsMin(segments, i + 1))];
                    if (i) distance += sec.center.distanceTo(prev.center);
                    math::Vec3 tangent = next.center.clone().sub(prev.center);
                    const double tangentLen = tangent.length();
                    const double slope = (prev.height - next.height) / tangentLen;
                    const double narrowing = (prev.halfWidth - next.halfWidth) / tangentLen;
                    tangent.normalize();
                    math::Vec3 across = tangent.clone().cross(up);
                    const double earth =
                        (fork ? 1.0 : smoothstep((distance - foot) / r, -0.3, 1.9)) *
                        (paper ? 0.82 : 0.23);
                    for (int j = 0; j <= sides; j++) {
                        const double a =
                            (2.0 * math::kPi * static_cast<double>(j)) /
                            static_cast<double>(sides);
                        const double rise = math::jsMax(0.0, -std::cos(a));
                        const double ridge =
                            1.0 + 0.046 * std::sin(5.0 * a + t * 5.0 + phase) +
                            0.034 * std::cos(3.0 * a - t * 8.0);
                        math::Vec3 pos = sec.center.clone().addScaledVector(
                            across, -std::sin(a) * sec.halfWidth * ridge);
                        pos.y = sec.height * rise * ridge;
                        math::Vec3 normal =
                            across.clone().multiplyScalar(-std::sin(a) * sec.height);
                        normal.y = -std::cos(a) * sec.halfWidth;
                        normal.addScaledVector(
                                  tangent,
                                  slope * rise * normal.y +
                                      narrowing * sec.height * std::sin(a) * std::sin(a))
                            .normalize();
                        const double shade = (0.24 + 0.65 * rise) * (1.0 - 0.36 * t);
                        colour.setRGB(1.0 - 0.88 * earth, 1.0 - earth, 1.0 - 1.065 * earth)
                            .multiplyScalar(shade);
                        if (!fork && distance < foot + r)
                            blend(pos, normal, colour, startAngle);
                        const uint32_t b = gg.wood.count;
                        gg.wood.vertex(
                            pos,
                            normal,
                            static_cast<double>(j) / static_cast<double>(sides) + phase,
                            distance / gg.p.barkScale + phase,
                            colour);
                        if (i && j) {
                            gg.wood.quad(b - static_cast<uint32_t>(sides) - 2u,
                                         b - static_cast<uint32_t>(sides) - 1u,
                                         b,
                                         b - 1u);
                        }
                    }
                }
                return sections;
            }

            void operator()(const Path& points) {
                TreeGrow& gg = *g;
                math::Vec3 delta = points.pts.back().clone().sub(points.pts.front()).setY(0);
                const double load = math::jsMax(1.0, math::jsMin(4.8, delta.length() / r));
                math::Vec3 direction = delta.normalize();
                if (gg.trunk.plank != 0.0 && index < kFins) {
                    direction.set(
                        std::cos((2.0 * math::kPi * static_cast<double>(index)) /
                                 static_cast<double>(kFins)),
                        0.0,
                        std::sin((2.0 * math::kPi * static_cast<double>(index)) /
                                 static_cast<double>(kFins)));
                }
                const double radius = collar(direction);
                const bool fin = gg.trunk.plank > 0.0 && radius > 2.4 * r;
                const double start =
                    fin ? radius - 1.7 * r : math::jsMin(r * 0.38, radius * 0.35);
                const math::Vec3 base = direction.clone().multiplyScalar(start);
                const double foot = radius - start;
                if (index % 3 == 0)
                    shallow = index + static_cast<int>(std::floor(relief() * 3.0));
                const bool low = index == shallow;
                const bool spare = gg.trunk.plank > 0.0 && index >= kFins;
                const bool major = index++ % 2 == 0;
                const double reach =
                    major ? 0.86 + rng() * 1.09 : 0.07 + rng() * 0.71;
                const double toe = (0.15 + rng() * 0.27) * math::jsMin(1.0, gg.p.flare) *
                                   (fin ? 0.7 : stout);
                const double length =
                    foot + r * (load * (toe + amount * reach) -
                                (spare ? 0.5 : sleek && !fin ? 0.09 : 0.0));
                const double width =
                    r * (major ? 0.51 : 0.37) * (fin ? 0.62 : 1.0) *
                    (0.86 + rng() * 0.28) * (0.89 + 0.17 * gg.p.flare);
                const std::function<double(double)> wallFn = wall(direction);
                const std::vector<RootSection> sections =
                    trace(base, direction, length, width, low, foot, false, fin, &wallFn);
                if (major && amount > 0.0) {
                    const size_t mid = sections.size() >> 1;
                    const RootSection& sec = sections[mid];
                    const double angle =
                        (forks() < 0.5 ? 1.0 : -1.0) * (0.43 + forks() * 0.58);
                    math::Vec3 branch = sections[mid + 1u].center.clone()
                                            .sub(sections[mid - 1u].center)
                                            .normalize()
                                            .applyAxisAngle(math::Vec3(0.0, 1.0, 0.0), angle);
                    const double span =
                        length * (0.23 + 0.245 * forks()) * (0.15 + 0.85 * amount);
                    trace(sec.center,
                          branch,
                          span,
                          sec.halfWidth * 0.73 * std::sqrt(amount),
                          low,
                          0.0,
                          true,
                          false,
                          nullptr);
                }
            }
        };
    }  // namespace

    math::Vec3 TreeGrow::at(const Path& path, double t) {
        math::Vec3 point = samplePath(path.pts, t);
        point.tag = nextTag++;
        OriginLink link;
        link.id = path.id;
        link.t = t;
        origins[point.tag] = link;
        if (parent && path.tag == trunk.axisPointsTag) attachments[point.tag] = t;
        return point;
    }

    std::function<void(const Path&)> TreeGrow::makeRoots() {
        const Recipe& p = this->p;
        if (!supportsSurfaceRoots(p, profile)) return {};
        auto state = std::make_shared<RootState>();
        state->g = this;
        state->rng = JsRandom(seed ^ 0x4f1bbcddu);
        state->relief = JsRandom(seed ^ 0x221b1097u);
        state->forks = JsRandom(seed ^ 0x2c359b1u);
        state->r = p.radius;
        state->amount = p.surfaceRoots;
        state->paper = p.barkType == BarkType::Paper || p.barkType == BarkType::Scroll;
        state->sleek = state->paper || p.barkType == BarkType::Smooth ||
                       p.barkType == BarkType::Fine || p.barkType == BarkType::Lenticel ||
                       p.barkType == BarkType::Ringed || p.barkType == BarkType::Lace ||
                       strIs(p.species, "Queensland Kauri");
        state->stout =
            (state->paper ? 0.05 : state->sleek ? 0.13 : 0.4) *
            (0.6 + 0.4 * smoothstep(p.radius, 0.12, 0.45));
        state->rim.clear();
        for (uint32_t i = 0; i < trunk.sides; i++) {
            math::Vec3 v;
            v.fromArray(wood.pos.data(), 3u * i);
            v.setY(0.0);
            state->rim.push_back(v);
        }
        return [state](const Path& points) { (*state)(points); };
    }

    namespace {
        struct FlowerSpanResult {
            double unit = 0.0;
            double high = 0.0;
            double width = 0.0;
        };

        const std::vector<std::pair<double, double>>& latheRows(const char* name) {
            static const std::vector<std::pair<double, double>> ball = {
                {-1.0, 0.0}, {-0.6, 0.8}, {0.35, 0.94}, {1.0, 0.0}};
            static const std::vector<std::pair<double, double>> sphere = {
                {-1.0, 0.0}, {-0.78, 0.62}, {-0.25, 0.97}, {0.35, 0.94},
                {0.82, 0.57}, {1.0, 0.0}};
            static const std::vector<std::pair<double, double>> nut = {
                {-1.0, 0.0}, {-0.72, 0.72}, {0.0, 1.0}, {0.6, 0.72}, {1.0, 0.0}};
            static const std::vector<std::pair<double, double>> bead = {
                {-1.0, 0.0}, {0.05, 1.0}, {1.0, 0.0}};
            if (strIs(name, "sphere")) return sphere;
            if (strIs(name, "nut")) return nut;
            if (strIs(name, "bead")) return bead;
            return ball;
        }

        /* tree-flower-geometry.js flowerSpan(): measure a blossom sketch in
           the unit frame (local(p) -> dir (0,0,1), len 1). */
        FlowerSpanResult flowerSpan(const FlowerSpec& spec) {
            const double turn = math::kPi * (3.0 - std::sqrt(5.0));
            double high = 0.01, wide = 0.01;
            auto vertex = [&](const math::Vec3& at) {
                high = math::jsMax(high, at.z);
                wide = math::jsMax(wide, std::hypot(at.x, at.y));
            };
            auto across = [](const math::Vec3& axis) {
                const math::Vec3 ref = std::fabs(axis.z) < 0.9 ? math::Vec3(0.0, 0.0, 1.0)
                                                               : math::Vec3(1.0, 0.0, 0.0);
                math::Vec3 a = math::Vec3().crossVectors(axis, ref).normalize();
                math::Vec3 b = math::Vec3().crossVectors(axis, a);
                return [a, b](double angle) {
                    math::Vec3 v;
                    v.addScaledVector(a, std::cos(angle)).addScaledVector(b, std::sin(angle));
                    return v;
                };
            };
            auto lathe = [&](const math::Vec3& at, const math::Vec3& axis,
                             const std::vector<std::pair<double, double>>& rows,
                             int sides, double radius, double half, double ribs,
                             double rib, double spin) {
                auto ray = across(axis);
                for (const auto& row : rows) {
                    const double z = row.first;
                    const double rr = row.second;
                    const bool point = rr == 0.0;
                    const int maxI = point ? 0 : sides;
                    for (int i = 0; i <= maxI; i++) {
                        const double a =
                            spin + (2.0 * math::kPi * static_cast<double>(i)) /
                                       static_cast<double>(sides);
                        const double reach =
                            rr * radius *
                            (1.0 + rib * std::cos(ribs * (a - spin)) *
                                       ((ribs != 0.0 && rr > 0.3) ? 1.0 : 0.0));
                        math::Vec3 pt = at.clone()
                                            .addScaledVector(axis, z * half)
                                            .addScaledVector(ray(a), reach);
                        vertex(pt);
                    }
                }
            };
            auto stem = [&](const math::Vec3& from, const math::Vec3& to, double r,
                            int sides) {
                math::Vec3 axis = to.clone().sub(from);
                const double half = axis.length();
                axis.normalize();
                lathe(from, axis, {{0.0, 1.0}, {1.0, 0.72}}, sides + 1, r, half, 0.0,
                      0.0, 0.0);
            };
            auto filament = [&](const math::Vec3& from, const math::Vec3& to, double r,
                                double i) {
                math::Vec3 axis = to.clone().sub(from).normalize();
                auto ray = across(axis);
                math::Vec3 side = ray(i * 1.7);
                vertex(from);
                vertex(to.clone().addScaledVector(side, r));
                vertex(to.clone().addScaledVector(side, -r));
            };
            auto fruit = [&](const math::Vec3& at, const math::Vec3& axis, double r,
                             double spin) {
                const char* profile = spec.profile ? spec.profile : "ball";
                const int sides = spec.hasSides ? static_cast<int>(spec.sides[1]) : 12;
                const double radius = r * (spec.girth != 0.0 ? spec.girth : 1.0);
                lathe(at, axis, latheRows(profile), sides, radius, r, 0.0, 0.0, spin);
            };
            auto puff = [&](const math::Vec3& at, const math::Vec3& axis, double r,
                            double spin) {
                auto ray = across(axis);
                const int count = spec.hasHairs ? static_cast<int>(spec.hairs[1]) : 24;
                for (int i = 0; i < count; i++) {
                    const double z = 1.0 - ((2.0 * i + 1.0) / count) * 1.0;
                    const double a = spin + i * turn;
                    math::Vec3 way = ray(a)
                                         .multiplyScalar(std::sqrt(math::jsMax(0.0, 1.0 - z * z)))
                                         .addScaledVector(axis, z);
                    const double core = spec.core != 0.0 ? spec.core : 0.1;
                    const double hair = spec.hair != 0.0 ? spec.hair : 0.05;
                    const math::Vec3 foot = at.clone().addScaledVector(way, r * core * 0.8);
                    const math::Vec3 tip = at.clone().addScaledVector(
                        way, r * (0.93 + 0.09 * std::sin(i * 13.0)));
                    filament(foot, tip, r * hair * 0.62, i);
                }
                if (spec.core != 0.0)
                    lathe(at, axis, latheRows("sphere"), 10, r * spec.core,
                          r * spec.core, 0.0, 0.0, spin);
            };
            const char* head = spec.head ? spec.head : "one";
            const int n = spec.hasN ? static_cast<int>(spec.n[1]) : 1;
            const double r = spec.f != 0.0 ? spec.f : 0.4;
            auto lamina = [&](const math::Vec3& at, const math::Vec3& axis,
                              const math::Vec3& rayVec, double reach,
                              double styleWide, double cupVal, double foldVal) {
                static const std::pair<double, double> rows[5] = {
                    {0.2, 0.44}, {0.45, 0.88}, {0.7, 1.0}, {0.9, 0.78}, {1.0, 0.36}};
                math::Vec3 side;
                side.crossVectors(axis, rayVec);
                math::Vec3 pos = at.clone();
                const int cols = 2;
                double from = 0.0;
                vertex(pos);
                for (const auto& row : rows) {
                    const double t = row.first, width = row.second;
                    const double angle = cupVal + 0.0 * (t + from) * 0.5;
                    pos.addScaledVector(rayVec, std::cos(angle) * (t - from) * reach);
                    pos.addScaledVector(axis, std::sin(angle) * (t - from) * reach);
                    const double half = width * styleWide * reach;
                    for (int i = 0; i <= cols; i++) {
                        const double x = (2.0 * i) / cols - 1.0;
                        math::Vec3 edge = pos.clone();
                        edge.addScaledVector(side, x * half);
                        const double lift = std::fabs(x) * foldVal * half;
                        edge.addScaledVector(axis, lift * std::cos(angle));
                        edge.addScaledVector(rayVec, -lift * std::sin(angle));
                        vertex(edge);
                    }
                    from = t;
                }
            };
            auto openFlower = [&](const math::Vec3& at, const math::Vec3& axis,
                                  double reach, double spin) {
                const int petals = static_cast<int>(spec.petals);
                auto ray = across(axis);
                const int whorls = spec.hasWhorls ? static_cast<int>(spec.whorls) : 1;
                for (int k = 0; k < whorls; k++) {
                    const double s = 1.0 - 0.17 * k;
                    for (int i = 0; i < petals; i++) {
                        const double a = spin +
                            ((static_cast<double>(i) + 0.5 * static_cast<double>(k)) *
                             2.0 * math::kPi) /
                                static_cast<double>(petals);
                        const math::Vec3 dirVec = ray(a);
                        lamina(at, axis, dirVec,
                               reach * s * (1.0 + 0.05 * std::sin(i * 7.0 + spin)),
                               spec.wide,
                               spec.cup + 0.42 * k + 0.07 * std::sin(i * 5.0 + spin),
                               spec.fold);
                    }
                }
                if (spec.boss != nullptr) {
                    math::Vec3 bAt = at.clone();
                    bAt.addScaledVector(axis, reach * spec.bossAt);
                    const double bSize = spec.bossSize;
                    const double bHalf =
                        spec.hasBossHeight ? spec.bossHeight : bSize;
                    lathe(bAt, axis, {{-1.0, 0.0}, {-0.6, 0.8}, {0.35, 0.94}, {1.0, 0.0}},
                          7, reach * bSize, reach * bHalf, 0.0, 0.0, 0.0);
                }
                if (spec.hasStamens) {
                    const int count = static_cast<int>(spec.stamens[1]);
                    auto ray2 = across(axis);
                    for (int i = 0; i < count; i++) {
                        const double t =
                            std::sqrt((static_cast<double>(i) + 0.5) /
                                      static_cast<double>(count));
                        const double a = static_cast<double>(i) * turn;
                        math::Vec3 to = at.clone();
                        to.addScaledVector(axis,
                                           reach * spec.stamen * (1.0 - 0.32 * t * t));
                        to.addScaledVector(ray2(a), reach * spec.stamenSpread * t);
                        filament(at, to, reach * spec.stamenWidth * 0.6, i);
                    }
                }
            };
            if (strIs(head, "flat")) {
                const double hubZ = spec.stem != 0.0 ? spec.stem : 0.3;
                const math::Vec3 hub{0.0, 0.0, hubZ};
                const double reach = spec.r != 0.0 ? spec.r : 0.3;
                stem(math::Vec3{0.0, 0.0, 0.0}, hub,
                     spec.stemWidth != 0.0 ? spec.stemWidth : 0.014, 3);
                const double rise = spec.hasRise ? spec.rise : 0.3;
                for (int i = 0; i < n; i++) {
                    const double t = (i + 0.5) / static_cast<double>(n);
                    const double a = static_cast<double>(i) * turn;
                    const double q = std::sqrt(t);
                    const math::Vec3 at{reach * q * std::cos(a),
                                        reach * q * std::sin(a),
                                        hubZ + rise * (1.0 - 0.42 * q * q) +
                                            0.02 * std::sin(i * 11.0)};
                    math::Vec3 axis{0.5 * q * std::cos(a), 0.5 * q * std::sin(a), 1.0};
                    axis.normalize();
                    stem(hub, at, 0.007, 3);
                    openFlower(at, axis, r * (0.94 + 0.1 * std::cos(i * 5.0)),
                               static_cast<double>(i) * 1.9);
                }
                const double unit = 1.0 / math::jsMax(high, 2.0 * wide);
                return FlowerSpanResult{unit, high * unit,
                                        math::jsMin(0.5, math::jsMax(0.09, wide * unit))};
            }
            if (strIs(head, "ball")) {
                math::Vec3 hub(0.0, 0.0, spec.stem != 0.0 ? spec.stem : 0.3);
                const double reach = spec.r != 0.0 ? spec.r : 0.3;
                stem(math::Vec3(0.0, 0.0, 0.0), hub,
                     spec.stemWidth != 0.0 ? spec.stemWidth : 0.014, 3);
                for (int i = 0; i < n; i++) {
                    const double t = (i + 0.5) / n;
                    const double a = i * turn;
                    const double z =
                        1.0 - 2.0 * t * (spec.cover != 0.0 ? spec.cover : 0.8);
                    const double q = std::sqrt(math::jsMax(0.0, 1.0 - z * z));
                    math::Vec3 axis(q * std::cos(a), q * std::sin(a), z);
                    const math::Vec3 at = hub.clone().addScaledVector(
                        axis, reach * (1.0 + 0.1 * std::sin(i * 17.0)));
                    stem(hub, at, 0.007, 3);
                    fruit(at, axis, r * (0.94 + 0.1 * std::cos(i * 5.0)), i * 1.9);
                }
            } else if (strIs(head, "spike")) {
                const double z0 = spec.from != 0.0 ? spec.from : 0.2;
                const double reach = spec.r != 0.0 ? spec.r : 0.1;
                stem(math::Vec3(0.0, 0.0, 0.0), math::Vec3(0.0, 0.0, 0.96),
                     spec.stemWidth != 0.0 ? spec.stemWidth : 0.014, 3);
                for (int i = 0; i < n; i++) {
                    const double t = (i + 0.5) / n;
                    const double a = i * turn;
                    const double z = math::mix(z0, 1.0, t);
                    const double near =
                        1.0 - (spec.taper != 0.0 ? spec.taper : 0.35) * t;
                    const double q = reach * near;
                    const double lean = 0.4;
                    math::Vec3 at(q * std::cos(a), q * std::sin(a), z);
                    math::Vec3 axis(std::cos(lean) * std::cos(a),
                                    std::cos(lean) * std::sin(a), std::sin(lean));
                    if (q > 0.03)
                        stem(math::Vec3(0.0, 0.0, math::jsMax(0.0, z - q * 0.5)), at,
                             0.007, 3);
                    const double rr =
                        r * (1.0 - (spec.shrink != 0.0 ? spec.shrink : 0.35) * t);
                    puff(at, axis, rr, i * 1.9);
                }
            }
            const double unit = 1.0 / math::jsMax(high, 2.0 * wide);
            return FlowerSpanResult{unit, high * unit,
                                    math::jsMin(0.5, math::jsMax(0.09, wide * unit))};
        }

        [[maybe_unused]] bool fracture(Habit habit, double u, double angle, double rank) {
            switch (habit) {
                case Habit::Dead: return rank < 0.51;
                case Habit::Charred: return rank < 0.75;
                case Habit::Lightning:
                    return u > 0.74 || std::sin(angle) > 0.51;
                case Habit::Storm: return std::cos(angle) > 0.22 || u > 0.91;
                default: return false;
            }
        }
    }  // namespace

    math::Vec3 TreeGrow::CrownShell::limb(double a, double u, double jitter) const {
        jitter = math::jsMin(1.08, math::jsMax(0.84, jitter));
        const double s = math::jsMin(0.97, 1.4 * u - 0.42);
        const double peak = math::jsMax(0.0, (u - 0.75) / 0.25);
        const double k =
            0.77 * jitter * (1.0 - 0.24 * std::pow(1.0 - u, 7.0)) * (1.0 - peak) +
            0.9 * peak;
        if (flat) {
            const double out = wide * 0.86 * jitter * std::pow(1.0 - u, 0.6);
            const double lift = top * (0.85 + 0.1 * u);
            return math::Vec3(axis.x + std::cos(a) * out, lift,
                              axis.z + std::sin(a) * out);
        }
        const double r = wide * std::sqrt(1.0 - s * s) * k * (1.0 - 0.55 * peak);
        return math::Vec3(axis.x + std::cos(a) * r,
                          middle + s * k * (s > 0.0 ? top - middle : depth),
                          axis.z + std::sin(a) * r);
    }

    math::Vec3 TreeGrow::CrownShell::trim(math::Vec3 point, double limit) const {
        const double x = point.x - axis.x;
        const double y = point.y - middle;
        const double z = point.z - axis.z;
        const double far =
            hypot3(x / wide, z / wide, y / (y > 0.0 ? top - middle : depth));
        if (far > limit) {
            const double k = limit / far;
            point.set(axis.x + x * k, middle + y * k, axis.z + z * k);
        }
        return point;
    }

    double TreeGrow::domeStrength() const {
        if (!crownForm) return 0.0;
        if (crownFlat) return crownFlatValue;
        if (crownHasDome) return crownDomeValue;
        if (crownSpire || crownRosette || crownTuft || crownBole || crownTiers != 0 ||
            crownLowerDrop)
            return 0.0;
        if ((crownHasForkStart && crownForkStart != 0.0) || crownArch > 0.195 ||
            p.shape == Shape::Needle ||
            p.shape == Shape::Pine || p.shape == Shape::Scale)
            return 0.0;
        return 0.7;
    }

    double TreeGrow::branchReach(double u) const {
        const double t = u * 4.0;
        const int i = static_cast<int>(math::jsMin(std::floor(t), 3.0));
        return crownWidths[i] + (t - static_cast<double>(i)) *
                                    (crownWidths[i + 1] - crownWidths[i]);
    }

    void TreeGrow::makeShell(const Path& trunkPath) {
        const size_t idx = static_cast<size_t>(math::jsRound(
            (static_cast<double>(trunkPath.pts.size()) - 1.0) * 0.7));
        shell.axis = trunkPath.pts[idx];
        shell.top = p.height * 0.965;
        shell.foot = p.height * p.start;
        shell.flat = crownFlat;
        shell.middle = shell.foot + (shell.top - shell.foot) * (shell.flat ? 0.68 : 0.4);
        shell.wide = p.height * p.spread;
        shell.depth = 1.5 * (shell.middle - shell.foot);
        hasShell = true;
    }

    void TreeGrow::buildScaffold() {
        scaffoldLeaders.clear();
        scaffoldAngles.clear();
        scaffoldRadii.clear();
        scaffoldSpan = p.spread * h;
        scaffoldSplit = math::jsMin(0.85, p.start / formHeight);
        const double phase = r() * math::kPi;
        scaffoldLeaders.push_back(trunkPath);
        scaffoldAngles.push_back(phase);
        scaffoldRadii.push_back(0.39);
        const int count = static_cast<int>(math::jsMin(formArms, p.branches - 1.0));
        for (int k = 0; k < count; k++) {
            const double rank = static_cast<double>(k) / static_cast<double>(count);
            const double angle = phase +
                                 (static_cast<double>(k) * 2.0 * math::kPi) / count +
                                 r() * (0.22 + 0.24 * p.irregularity);
            const double fork = formBasal
                                    ? 0.012 + 0.041 * rank
                                    : scaffoldSplit + (1.0 - scaffoldSplit) * rank * 0.64;
            const math::Vec3 base = at(trunkPath, fork);
            const double reach =
                scaffoldSpan * formReach * (1.09 - 0.29 * rank + r() * 0.19);
            math::Vec3 delta = radial(angle).multiplyScalar(reach);
            const double top =
                formHeight - formDrop * (1.14 - 0.87 * rank + 0.38 * r());
            delta.y = math::jsMax(0.052 * h, h * top - base.y);
            delta.x += p.lean * delta.y;
            const double radius = formBasal
                                      ? 0.67 + 0.14 * r()
                                      : 0.58 - 0.29 * rank + 0.053 * r();
            const double arch = formBasal ? -0.118 : -0.056;
            Path path = limb(base, delta, p.radius * radius, 18, 16, 1,
                             arch * formBend, 0.095);
            scaffoldLeaders.push_back(path);
            scaffoldAngles.push_back(angle);
            scaffoldRadii.push_back(radius * 0.55);
        }
    }

    TreeGrow::BoughResult TreeGrow::boughAt(int i, double azimuth) {
        const int n = static_cast<int>(scaffoldLeaders.size());
        const int slot = i % n;
        const Path& path = scaffoldLeaders[static_cast<size_t>(slot)];
        const double angle = scaffoldAngles[static_cast<size_t>(slot)];
        const double radius = scaffoldRadii[static_cast<size_t>(slot)];
        const double count =
            std::ceil((p.branches - static_cast<double>(slot)) / static_cast<double>(n));
        const double order = std::floor(static_cast<double>(i) / static_cast<double>(n));
        const double u = (order + 0.53 + 0.18 * r()) / count;
        const double start = slot ? (formFill ? 0.22 : 0.38)
                                  : scaffoldSplit + 0.34 * (1.0 - scaffoldSplit);
        const double t =
            order == count - 1.0 ? 0.987 : start + (1.0 - start) * u;
        const math::Vec3 base = at(path, t);
        const double sign = (static_cast<int>(order) + slot) % 2 ? 1.0 : -1.0;
        const double direction =
            slot ? angle + sign * (1.42 - u + 0.42 * r()) : azimuth;
        const double reach =
            scaffoldSpan * (slot ? 0.46 : 0.36) *
            (1.25 - 0.45 * u + r() * (0.16 + 0.21 * p.irregularity));
        const double x = base.x - p.lean * base.y + 0.77 * reach * std::cos(direction);
        const double z = base.z + 0.77 * reach * std::sin(direction);
        const double edge = math::jsMin(1.0, std::hypot(x, z) / scaffoldSpan);
        const double fall = formFill ? 0.45 : formBasal ? 0.32 : 0.29;
        const double target =
            0.93 - (1.0 - p.start) * (fall * edge * edge + 0.215 * (1.0 - u));
        const double top = target + r() * (formFill ? 0.068 : 0.108);
        const double rise = (h * top - base.y) * (0.46 + 0.84 * p.lift) *
                            (slot ? 0.66 + 0.27 * u : 1.0);
        return BoughResult{base, direction, reach, rise, edge,
                           radius * (1.26 - 0.74 * t)};
    }

    void TreeGrow::featherFrond(const math::Vec3& origin, double azimuth, double u) {
        struct Frond {
            double low, high, arch, start, pitch, scatter, stalk;
        };
        Frond form;
        if (strIs(p.species, "Coconut Palm"))
            form = {-0.91, 1.29, 0.25, 0.116, -0.54, 0.19, 0.243};
        else if (strIs(p.species, "Canary Island Date Palm"))
            form = {-1.075, 1.36, 0.255, 0.087, 0.27, 0.32, 0.157};
        else if (strIs(p.species, "Date Palm"))
            form = {-0.79, 1.19, 0.17, 0.126, 0.35, 0.36, 0.179};
        else if (strIs(p.species, "Cuban Royal Palm"))
            form = {-0.79, 1.16, 0.186, 0.064, -0.14, 0.86, 0.19};
        else if (strIs(p.species, "Chilean Wine Palm"))
            form = {-0.99, 1.39, 0.205, 0.109, 0.12, 0.14, 0.133};
        else if (strIs(p.species, "Tasmanian Tree Fern"))
            form = {-0.375, 1.22, 0.21, 0.153, -0.09, 0.11, 0.119};
        else if (strIs(p.species, "Silver Tree Fern"))
            form = {-0.53, 0.87, 0.201, 0.203, 0.03, 0.082, 0.103};
        else
            return;
        const math::Vec3 up(0.0, 1.0, 0.0);
        const math::Vec3 horizontal(std::cos(azimuth), 0.0, std::sin(azimuth));
        const math::Vec3 lateral(-horizontal.z, 0.0, horizontal.x);
        const double pitch = form.low + (form.high - form.low) * u +
                             0.72 * (p.lift - 0.54) - 0.42 * (p.droop - 0.41) +
                             0.124 * r();
        const double span =
            p.height * p.spread * (1.02 - 0.29 * std::pow(u, 3.0)) * (1.0 + 0.086 * r());
        math::Vec3 step = horizontal.clone()
                              .multiplyScalar(span * std::cos(pitch))
                              .addScaledVector(up, span * std::sin(pitch));
        const double arch = form.arch * (0.69 + 0.76 * p.droop) * (1.0 - 0.82 * u * u);
        const Path line = limb(origin, step, p.radius * form.stalk, 22, 7, 1, arch, 0.055);
        const int count = static_cast<int>(math::jsRound(
            p.density * (fern ? 12.0 + p.forks : 41.0 + 2.0 * p.forks)));
        for (int m = 0; m < count; m++) {
            const double hq = (m + 0.5) / count;
            for (double sideSign : {-1.0, 1.0}) {
                const double t =
                    form.start + (0.992 - form.start) *
                                     (hq + (0.14 * (sideSign + j())) / count);
                const math::Vec3 base = at(line, t);
                const int k = static_cast<int>(math::jsMin(
                    static_cast<double>(static_cast<int>(line.pts.size()) - 2),
                    std::floor(t * (static_cast<double>(line.pts.size()) - 1.0))));
                const math::Vec3 along = line.pts[static_cast<size_t>(k + 1)]
                                             .clone()
                                             .sub(line.pts[static_cast<size_t>(k)])
                                             .normalize();
                const math::Vec3 normal = lateral.clone().cross(along).normalize();
                const double bank = form.pitch + form.scatter * j() - 0.43 * p.droop * t;
                const double sweep = fern ? 0.18 + 0.59 * hq : 0.26 + 0.89 * hq * hq;
                const math::Vec3 dir = lateral.clone()
                                           .multiplyScalar(sideSign * std::cos(bank))
                                           .addScaledVector(normal, std::sin(bank))
                                           .addScaledVector(along, sweep)
                                           .normalize();
                const math::Vec3 across =
                    along.clone().addScaledVector(dir, -along.dot(dir)).normalize();
                const double envelope =
                    std::pow(std::sin(math::kPi * hq), fern ? 0.75 : 0.62);
                const double length =
                    p.height * 0.1 * p.leafSize *
                    (fern ? 0.48 + 4.68 * envelope : 0.62 + 2.47 * envelope) *
                    (1.0 + j() * 0.088);
                blade(base, dir, across, length, origin, 0.81 + u * 0.33, width);
            }
        }
    }

    ShrubOrgans TreeGrow::shrubOrgans() const {
        ShrubOrgans o;
        const PlantRecord* style = shrubStyleRec;
        if (style == nullptr || p.shape != Shape::Bloom || p.organ != Organ::Native) return o;
        o.valid = true;
        o.style = style;
        const RecView flowerRec{style, ""};
        const RecView fruitRec{style, "fruit."};
        const bool hasFruit = fruitRec.has("form");
        // p.farmFruit is undefined for catalog recipes (no phenology calendar).
        const bool profileBerries = RecView{shrubProfileRec, ""}.num("berries", 0.0) != 0.0;
        const bool ripe = hasFruit && (fruitRec.flag("show") || profileBerries);
        const bool open = flowerRec.has("form") && (!ripe || fruitRec.flag("both"));
        if (!ripe && !open) {
            o.none = true;
            return o;
        }
        o.fruit = ripe;
        o.flower = open;
        o.both = ripe && open;
        return o;
    }

    void TreeGrow::shrubStem(int i, double a) {
        const Recipe& p = this->p;
        const Profile& profile = this->profile;
        const double h = this->h;
        const math::Vec3 up(0.0, 1.0, 0.0);
        const char* kind = profile.shrubs.bloom;
        const ShrubOrgans organs = shrubOrgans();
        const RecView prof{shrubProfileRec, ""};
        const RecView build{shrubHabitRec, ""};
        const RecView orgStyle{organs.style, ""};

        const double profileLeafSize = profile.shrubs.leafSize;
        const bool fruitProfile = prof.num("berries", 0.0) != 0.0;
        const double fruitNodes = prof.num("nodes", 0.0);
        const double fruitBerries = prof.num("berries", 0.0);
        const double fruitScaleVal = prof.num("fruitScale", 1.0);
        const Opt flowerScaleOpt = prof.opt("flowerScale");
        const double flowerScaleVal = flowerScaleOpt ? *flowerScaleOpt : 1.0;
        const double flowerFrequency = prof.num("flowerFrequency", 1.0);
        const double flowerDropVal = prof.num("flowerDrop", 0.0);
        const Opt tubeLengthOpt = prof.opt("tubeLength");
        const double tubeLengthVal = tubeLengthOpt ? *tubeLengthOpt : 1.08;
        const bool hasTubeLength = tubeLengthOpt && *tubeLengthOpt != 0.0;
        const Opt funnelOpt = prof.opt("funnel");
        const bool hasFunnel = funnelOpt && *funnelOpt != 0.0;
        const double funnelVal = funnelOpt ? *funnelOpt : 0.0;
        const Opt bellScaleOpt = prof.opt("bellScale");
        const double bellScaleVal = bellScaleOpt ? *bellScaleOpt : 1.0;
        const bool hasBellScale = bellScaleOpt && *bellScaleOpt != 0.0;
        const bool bellSpike = prof.flag("bellSpike");
        const bool caudex = prof.flag("caudex");
        const char* architecture = prof.str("architecture");
        const double trailingVal = build.num("trailing", 1.0);
        const double twigsVal = build.num("twigs", 1.0);
        const double jointsVal = build.num("joints", 0.0);
        const double lightBuild = build.num("light", 1.0);
        const double stoutVal = build.num("stout", 1.0);

        const bool bare = strIs(kind, "forsythia") && organs.valid && !organs.none;
        const bool leafless = organs.valid && organs.flower && orgStyle.flag("leafless");
        std::vector<math::Vec3> placed;

        const double u = (i + 0.45) / p.branches;
        const bool variantDefault = strIs(p.variant, "natural") || strIs(p.variant, "sparse") ||
                                    strIs(p.variant, "compact") || strIs(p.variant, "spreading");
        const char* habit = variantDefault ? architecture : p.variant;
        const bool stool = p.cutHeight > 0.0 && p.habit != Habit::Uprooted;
        const bool low = strIs(habit, "prostrate");
        const bool arch = strIs(habit, "fountain");
        const bool upright = strIs(habit, "columnar");
        const bool vase = strIs(habit, "vase");
        const bool hedge = strIs(p.variant, "hedge");
        const bool ber = strIs(p.species, "Ber");
        const bool pilu = strIs(p.species, "Pilu");
        const bool gugal = strIs(p.species, "Gugal");
        const bool kerda = strIs(kind, "capparis");
        const bool aak = strIs(kind, "calotropis");
        const bool box = strIs(p.species, "Common Box") && !hedge;
        const bool mound = box || strIs(kind, "rays") || strIs(kind, "single") ||
                           strIs(kind, "flat") || strIs(kind, "panicle");
        const bool pendant = strIs(kind, "pendant");
        const bool sparse = strIs(p.variant, "sparse");
        const bool overlap = false;  // p.farmFruit is undefined for catalog recipes
        const double spread = p.spread * (strIs(p.variant, "compact")
                                               ? 0.7
                                               : strIs(p.variant, "spreading") ? 1.26
                                                                                : 1.0);
        const double radialDistance = std::sqrt(u) * h * spread;
        const double originScale =
            low ? 0.68 : vase ? 0.09 : arch ? 0.16 : hedge ? 0.53 : 0.28;
        math::Vec3 origin = radial(a).multiplyScalar(radialDistance * originScale);
        origin.y = -0.008 * h;
        if (kerda || gugal || aak) origin.multiplyScalar(0.44);
        origin.x += p.lean * h * 0.12;
        if (hedge) origin.z *= 0.46;
        math::Vec3 step = radial(a).multiplyScalar(
            radialDistance * (0.58 + p.irregularity * r() * 0.17));
        step.y = h * (0.72 - (1.0 - p.lift) * u * 0.94 + 0.064 * r()) - origin.y;
        if (mound) step.y = h * (0.74 - 0.41 * u + 0.035 * r());
        if (hedge) {
            step.x = 1.56 * radialDistance * std::cos(a);
            step.z = 0.41 * radialDistance * std::sin(a);
            step.y = h * (0.68 + 0.04 * r()) - origin.y;
        }
        if (low) {
            step.multiplyScalar(1.94);
            step.y = h * (0.35 - 0.29 * u + 0.046 * r()) * trailingVal;
        } else if (arch) {
            step.multiplyScalar(1.34);
            step.y = h * (0.77 - 0.48 * u + 0.06 * r());
            if (pilu) step.y -= h * 0.071;
        } else if (vase) {
            step.multiplyScalar(1.21);
            step.y = h * (0.71 - 0.11 * u + 0.09 * r());
        } else if (upright) {
            step.multiplyScalar(0.47);
            step.y = h * (0.78 - 0.21 * u + 0.08 * r());
        } else if (strIs(habit, "cushion")) {
            step.y = h * (0.63 * std::sqrt(1.0 - 0.93 * u) + 0.024 * r());
        } else if (strIs(habit, "layered")) {
            step.multiplyScalar(1.12);
            step.y = h * (0.71 - 0.17 * std::floor(3.0 * u) + 0.04 * r());
        }
        // Retain the user's trained hedge and explicit habit overrides.
        const bool habitMatchesArch =
            habit == architecture || (habit != nullptr && architecture != nullptr &&
                                      std::strcmp(habit, architecture) == 0);
        if (habitMatchesArch && !hedge) {
            if (strIs(p.species, "Common Box")) {
                step.y = h * (0.73 - 0.21 * u * u + 0.055 * r()) - origin.y;
            } else if (strIs(p.species, "Rosemary")) {
                step.x *= 1.22;
                step.z *= 1.22;
                step.y = h * (0.86 - 0.36 * u + 0.128 * r()) - origin.y;
            } else if (strIs(p.species, "Big Sagebrush")) {
                step.x *= 1.18;
                step.z *= 1.18;
                step.y = h * (0.74 - 0.32 * u + 0.19 * r()) - origin.y;
            } else if (strIs(p.species, "Dwarf Birch")) {
                step.x *= 1.19;
                step.z *= 1.19;
                step.y = h * (0.39 - 0.28 * u + 0.083 * r()) - origin.y;
            }
        }
        if (ber && strIs(habit, "cushion")) {
            step.x *= 1.58;
            step.z *= 1.58;
        }
        if (kerda || gugal) {
            step.x *= 1.24;
            step.z *= 1.24;
            if (kerda) step.y *= 0.94;
        }
        const double radiusFactor =
            (gugal ? 0.72 : kerda ? 0.55 : 0.3) + 0.18 * r();
        const double radiusMul =
            (gugal || kerda || pilu || ber || aak || caudex) ? 1.0 : 0.74 * stoutVal;
        const double radius = p.radius * radiusFactor * radiusMul;
        if (caudex) {
            origin.copy(at(trunkPath, 0.98 - 0.38 * u));
            step.y = math::jsMax(0.13 * h, step.y - origin.y);
        } else if (u > 0.24) {
            const math::Vec3 o1 = at(trunkPath, 0.16);
            limb(o1, origin.clone().sub(at(trunkPath, 0.16)), radius * (stool ? 1.5 : 1.3),
                 4, stool ? 7 : 5, 1, 0.03, stool ? 0.86 : 0.6);
        }
        const double archHeight =
            arch ? (pilu ? 0.36 : 0.48) : vase ? -0.22 : low ? 0.04 : -0.046;
        const Path cane = limb(origin, step, radius, 10, 7, 1, archHeight);
        if (jointsVal != 0.0) {
            const double jointRadius = radius * jointsVal;
            for (int k = 1; k < 10; k++) {
                const math::Vec3 joint = at(cane, static_cast<double>(k) / 10.0);
                const math::Vec3 next = at(cane, math::jsMin(1.0, (k + 0.16) / 10.0));
                const math::Vec3 back = joint.clone().sub(next).multiplyScalar(0.7);
                limb(joint, back, jointRadius * (1.1 - 0.45 * k / 10.0), 2, 7, 3, 0.0, 0.7);
                limb(joint, next.clone().sub(joint).multiplyScalar(0.7),
                     jointRadius * (1.1 - 0.45 * k / 10.0), 2, 7, 3, 0.0, 0.7);
            }
        }
        const unsigned long hex = p.leaf ? std::strtoul(p.leaf + 1, nullptr, 16) : 0ul;
        const double lr = static_cast<double>((hex >> 16) & 255ul);
        const double lg = static_cast<double>((hex >> 8) & 255ul);
        const double lb = static_cast<double>(hex & 255ul);
        const double luma = (0.3 * lr + 0.59 * lg + 0.11 * lb) / 255.0;
        const double lively =
            math::jsMin(1.45, math::jsMax(1.0, std::pow(0.37 / math::jsMax(luma, 0.05), 0.85))) *
            lightBuild;
        // Low side shoots clothe the foot of the canes, which otherwise stand bare.
        const bool skirtNone = low || caudex || build.flag("leggy") || ber || pilu ||
                               kerda || gugal || aak || strIs(kind, "catkin");
        double skirt[4] = {0.07, 0.16, 0.0, 0.0};
        int skirtCount = skirtNone ? 0 : 2;
        if (!skirtNone && arch) {
            skirt[0] = 0.04;
            skirt[1] = 0.09;
            skirt[2] = 0.15;
            skirt[3] = 0.22;
            skirtCount = 4;
        }
        for (int k = 0; k < skirtCount; k++) {
            const double t = skirt[k];
            const math::Vec3 base = at(cane, t);
            const double reachAngle = a + (k % 2 ? 1.0 : -1.0) * (0.5 + 0.5 * r());
            math::Vec3 reach = radial(reachAngle).multiplyScalar(
                h * spread * (0.27 + 0.13 * r()));
            if (hedge) reach.z *= 0.46;
            reach.y = math::jsMax(h * (0.03 + 0.05 * r()), 0.05 * h - base.y);
            const Path skirtPath = limb(base, reach, radius * 0.24, 5, 3, 2, 0.16);
            if (bare) {
                shrubBloom(skirtPath, k, organs, placed);
            } else if (!leafless) {
                const double amount =
                    (sparse ? 0.4 : 1.0) *
                    (strIs(kind, "bracts") ? 0.6 : arch ? 1.6 : 1.3);
                spray(skirtPath, base, 0.84 * lively, amount, 0.2);
            }
        }
        for (int k = 0; static_cast<double>(k) < p.forks; k++) {
            const double v = (k + 0.72 + 0.2 * r()) / p.forks;
            const math::Vec3 start = at(cane, p.start + (1.0 - p.start) * v);
            const double angle =
                a + (k % 2 ? 1.0 : -1.0) * (1.38 - 0.83 * v + 0.43 * r());
            math::Vec3 branch = radial(angle).multiplyScalar(
                h * spread * (0.67 - 0.5 * v + 0.15 * r()));
            if (hedge) branch.z *= 0.46;
            branch.y = h * (0.012 + 0.23 * p.lift + 0.074 * r() - 0.115 * u + 0.08 * v);
            if (box) {
                const double y = 0.5 + 0.39 * std::cos(math::kPi * u) + 0.105 * (v - 0.5);
                const double ratio = (y - 0.5) / 0.5;
                const double reach =
                    spread * 0.86 * std::sqrt(math::jsMax(0.0, 1.0 - ratio * ratio));
                const math::Vec3 end =
                    radial(a + (k % 2 ? 1.0 : -1.0) * (0.21 + 0.32 * u))
                        .multiplyScalar(h * reach);
                branch.copy(end);
                branch.y = y * h;
                branch.sub(start);
            }
            if (low) {
                branch.multiplyScalar(1.3);
                branch.y = h * (0.043 + 0.062 * v) * trailingVal;
            } else if (arch) {
                branch.y += h * (0.16 - 0.35 * v) * u;
            } else if (upright) {
                branch.multiplyScalar(0.57);
                branch.y += 0.126 * h;
            } else if (vase) {
                branch.y += h * 0.055;
            } else if (strIs(habit, "layered")) {
                branch.y *= 0.47;
            }
            if (gugal) branch.y *= 0.73;
            if (ber && strIs(habit, "cushion")) {
                branch.y = h * (0.36 - 0.38 * u + 0.058 * r());
                branch.x *= 1.23;
                branch.z *= 1.23;
                // A lone fork must not carry one tuft far outside the mound.
                const double reach =
                    std::hypot(start.x + branch.x, start.z + branch.z) / (0.96 * h);
                if (reach > 1.0) {
                    branch.x = (start.x + branch.x) / reach - start.x;
                    branch.z = (start.z + branch.z) / reach - start.z;
                }
            }
            if (pilu && arch) {
                branch.y -= h * (0.02 + 0.24 * u);
                branch.multiplyScalar(1.28);
            }
            if (kerda) branch.y += h * (0.023 + 0.067 * r());
            if (pilu || ber) branch.y = math::jsMax(branch.y, 0.085 * h - start.y);
            const double forkArch =
                arch ? (pilu ? 0.22 : 0.36) : pendant ? 0.29 : low ? 0.015 : 0.11;
            const Path fork = limb(start, branch,
                                   radius * (0.56 - 0.35 * v) * (kerda ? 0.65 : 1.0),
                                   6, 5, 2, forkArch);
            if (ber || gugal || kerda) {
                // Woody spurs belong to the branch, even with all foliage removed.
                for (double t : {0.36, 0.72}) {
                    math::Vec3 spur =
                        radial(angle + (t < 0.5 ? 1.4 : -1.4))
                            .multiplyScalar(h * (gugal ? 0.036 : 0.014));
                    spur.y = h * 0.009 * r();
                    limb(at(fork, t), spur, h * 0.0011, 2, 3, 3, ber ? -0.14 : 0.0);
                }
            }
            if (aak) {
                // Opposite, broad leaves sit in pairs below the terminal flower cluster.
                const double light = 0.76 + 0.27 * v;
                spray(fork, start, light, sparse ? 0.21 : 0.42);
                if (organs.valid) shrubBloom(fork, 2, organs, placed);
                if (organs.valid || p.shape != Shape::Bloom ||
                    leafRand() > p.density * 0.48)
                    continue;
                for (int n = 0; n < 8; n++) {
                    const double bearing = n * 2.4 + angle;
                    const math::Vec3 dir = radial(bearing)
                                               .addScaledVector(up, 0.39 + n * 0.26)
                                               .normalize();
                    blade(at(fork, 1.0 - n * 0.012), dir,
                          radial(bearing + math::kPi / 2.0), h * p.leafSize * 0.064,
                          start, light * 1.45, 0.51, true);
                }
                continue;
            }
            const int shoots = kerda ? 9 : gugal ? 3 : 5;
            for (int m = 0; m < shoots; m++) {
                const math::Vec3 base =
                    at(fork, shoots == 5 ? 0.18 + 0.18 * m
                                         : (0.9 * (m + 1)) / shoots);
                math::Vec3 twig = radial(angle + m * 2.4).multiplyScalar(
                    h * (0.092 + 0.048 * r()));
                twig.y = h * (0.066 + 0.082 * p.lift + 0.076 * r() - 0.063 * u);
                if (pendant) twig.y *= 1.0 - (1.75 * m) / 4.0;
                if (fruitProfile && m >= 3) twig.multiplyScalar(1.33);
                if (strIs(kind, "bracts") && m == 4) twig.multiplyScalar(1.62);
                if (hasBellScale && m >= 3) twig.multiplyScalar(1.28);
                if (box) twig.multiplyScalar(0.58);
                if (low) twig.y += 0.052 * h * (build.flag("trailing") ? -0.7 : 1.0);
                if (arch) twig.y -= 0.055 * h * v;
                if (hedge) twig.z *= 0.55;
                if (ber && strIs(habit, "cushion")) twig.y *= 0.68;
                if (pilu) {
                    twig.multiplyScalar(0.68);
                    twig.y = math::jsMax(0.059 * h - base.y,
                                         -h * (0.19 + 0.29 * u + 0.11 * r()));
                }
                if (kerda) {
                    twig.multiplyScalar(1.28);
                    twig.y = h * (0.097 + 0.11 * r() - 0.094 * u);
                }
                // A card brings its own stem. Shoots keep theirs when it shows, below a
                // tuft at the tip or without any leaves.
                const bool leafy =
                    !tipSpray &&
                    (strIs(kind, "forsythia") ? (m == 0) : (!leafless || m > 2));
                const int shootSegments = (pilu || kerda) ? 6 : 3;
                const bool shootSpecial = kerda || gugal || pilu;
                const bool shootTerminal = !shootSpecial && cards && leafy;
                const int shootLevel = shootSpecial ? 2 : 3;
                const double shootArch = pilu ? 0.21 : 0.04;
                const double shootEndRatio = kerda ? 0.42 : 0.0;
                const Path shoot =
                    limb(base, twig,
                         math::jsMax(0.0004, radius * (gugal ? 0.19 : 0.14)) * twigsVal,
                         shootSegments, 3, shootLevel, shootArch, shootEndRatio, false,
                         nullptr, nullptr, nullptr, shootTerminal);
                const double light = (0.84 + 0.33 * v + 0.15 * r()) * lively;
                if (strIs(kind, "catkin")) {
                    if (p.density == 0.0) continue;
                    if (organs.valid) {
                        shrubBloom(shoot, m, organs, placed);
                        continue;
                    }
                    // Bare spring shoots: alternate silver buds seated directly on wood.
                    for (int n = 0; n < 5; n++) {
                        const math::Vec3 joint = at(shoot, 0.23 + n * 0.18);
                        const double bearing = angle + n * 2.4;
                        const math::Vec3 dir =
                            radial(bearing).addScaledVector(up, 1.8).normalize();
                        blade(joint, dir, radial(bearing + math::kPi / 2.0),
                              h * 0.014, base, 1.22, 0.36, true, 1);
                    }
                    continue;
                }
                if (kerda) {
                    // Mature caper shoots photosynthesise without a leaf canopy.
                    for (int n = 0; n < 3; n++) {
                        const double bearing = angle + n * 2.4 + m;
                        const math::Vec3 joint = at(shoot, 0.26 + n * 0.28);
                        math::Vec3 ray =
                            radial(bearing).multiplyScalar(h * (0.064 + r() * 0.026));
                        ray.y = h * (0.037 + 0.065 * r());
                        const Path tipLine =
                            limb(joint, ray, h * 0.00123, 3, 3, 3, 0.045, 0.35);
                        if (p.density == 0.0 ||
                            leafRand() > p.density * (sparse ? 0.035 : 0.137))
                            continue;
                        const math::Vec3 dir = radial(bearing)
                                                   .addScaledVector(up, 0.58 + j())
                                                   .normalize();
                        const math::Vec3 side = radial(bearing + math::kPi / 2.0);
                        for (int plane = 0; plane < 2; plane++) {
                            const math::Vec3 pside =
                                side.clone().applyAxisAngle(dir, (plane * math::kPi) / 2.0);
                            blade(at(tipLine, 0.76), dir, pside,
                                  h * p.leafSize * 0.111, joint, light * 1.49, 0.49,
                                  true, plane);
                        }
                    }
                    continue;
                }
                if (gugal) {
                    if (leafRand() < (sparse ? 0.26 : 0.64))
                        spray(shoot, base, light, 0.28);
                    continue;
                }
                if (strIs(kind, "forsythia") && organs.valid) {
                    if (m == 0) {
                        if (bare) shrubBloom(fork, m, organs, placed);
                        else spray(shoot, base, light, 0.5);
                    }
                    shrubBloom(shoot, m, organs, placed);
                    continue;
                }
                if (strIs(kind, "forsythia") && p.shape == Shape::Bloom) {
                    if (m == 0) spray(shoot, base, light, 0.24);
                    for (int node = 1; node <= 5; node++) {
                        if (leafRand() > p.density * (sparse ? 0.32 : 0.82)) continue;
                        const math::Vec3 joint = at(shoot, node / 5.0);
                        const double bearing = angle + node * 2.4;
                        const math::Vec3 axis = radial(bearing)
                                                    .addScaledVector(up, 0.34 * j())
                                                    .normalize();
                        const math::Vec3 side = radial(bearing + math::kPi / 2.0);
                        const double size = h * p.leafSize * 0.095;
                        for (int n = 0; n < 4; n++) {
                            math::Vec3 ray =
                                side.clone().applyAxisAngle(axis, (n * math::kPi) / 2.0);
                            ray.addScaledVector(axis, 0.62).normalize();
                            const math::Vec3 across =
                                axis.clone().cross(ray).normalize();
                            blade(joint, ray, across, size, joint, light, 0.31, true,
                                  n % 2);
                        }
                    }
                    continue;
                }
                if (!leafless || m > 2)
                    spray(shoot, base, light,
                          (sparse ? 0.43 : 1.0) *
                              (strIs(kind, "globe")
                                   ? 0.6
                                   : strIs(kind, "bracts") ? (m == 4 ? 0.19 : 0.64)
                                                           : 1.26));
                if (m == 0 && leafless)
                    shrubBloom(fork, m, organs, placed);
                else if (m == 0)
                    spray(fork, start, light, 0.97);
                if (organs.valid) {
                    shrubBloom(shoot, m, organs, placed);
                    continue;
                }
                const math::Vec3 tip = shoot.back();
                const double unit = h * p.leafSize * 0.1 * flowerScaleVal;
                if (strIs(kind, "rings") || strIs(kind, "cylinder")) {
                    // Always grow the flower stalk on the same shoots. Foliage edits
                    // must not advance the wood RNG or move subsequent branches.
                    if (m < 3 || (i + 2 * k + m) % 4 == 0) continue;
                    const bool ring = strIs(kind, "rings");
                    const math::Vec3 axis =
                        radial(angle)
                            .multiplyScalar(ring ? 0.22 : 0.79)
                            .addScaledVector(up, 1.0)
                            .normalize();
                    const math::Vec3 side = radial(angle + math::kPi / 2.0);
                    const double length =
                        h * profileLeafSize * 0.1 * (ring ? 5.3 : 3.8);
                    const Path spikeLine =
                        limb(tip, axis.clone().multiplyScalar(length), radius * 0.094, 4,
                             3, 3, 0.0);
                    if (p.shape != Shape::Bloom || p.density == 0.0 ||
                        leafRand() > 0.83 * p.density * (sparse ? 0.46 : 1.0))
                        continue;
                    const int count = ring ? 36 : 64;
                    for (int kk = 0; kk < count; kk++) {
                        const double tt = ring ? 0.2 + 0.34 * std::floor(kk / 12.0)
                                               : 0.09 + (0.9 * kk) / 64.0;
                        const math::Vec3 joint = at(spikeLine, tt);
                        math::Vec3 ray =
                            side.clone().applyAxisAngle(axis, 2.4 * kk);
                        ray.addScaledVector(axis, ring ? 0.43 : 0.13).normalize();
                        const math::Vec3 acrossR =
                            ray.clone().cross(axis).normalize();
                        const double w = ring ? 0.16 : 0.096;
                        const double size =
                            unit * (ring ? 1.36 : 0.89) * (1.0 + 0.14 * j());
                        blade(joint, ray, acrossR, size, tip, 1.38 * light, w, true,
                              0);
                    }
                    continue;
                }
                if (kind == nullptr || *kind == '\0' || p.shape != Shape::Bloom ||
                    p.density == 0.0)
                    continue;
                if (strIs(kind, "berries") && !fruitProfile) {
                    // Sea buckthorn's petalless flowers sit tight against the shoot.
                    if (m >= 3)
                        blade(tip, up, radial(angle), unit * 0.18, tip, light, 0.32,
                              true, 0);
                    continue;
                }
                if (strIs(kind, "lacecap")) {
                    if (m < 3 ||
                        leafRand() > 0.41 * p.density * (sparse ? 0.5 : 1.0))
                        continue;
                    // Guelder rose has a flat head with much larger marginal florets.
                    for (int n = 0; n < 24; n++) {
                        const bool rim = n >= 16;
                        const double aa = angle + (rim ? (n * math::kPi) / 4.0 : n * 2.4);
                        const double spreadR = rim ? 1.29 : 0.98 * std::sqrt(n / 16.0);
                        math::Vec3 point = tip.clone().addScaledVector(
                            radial(aa), unit * spreadR);
                        point.y += (rim ? 0.48 : 0.82 - n * 0.016) * unit;
                        const math::Vec3 reach = point.clone().sub(tip);
                        const math::Vec3 side = radial(aa + math::kPi / 2.0);
                        const double length = reach.length();
                        math::Vec3 dir = reach.clone().normalize();
                        blade(tip, dir, side, length * 1.04, tip, light, 0.037, true,
                              1);
                        blade(point, up, side, unit * (rim ? 1.45 : 0.71), tip,
                              light * 1.31, 0.52, true, 0);
                    }
                    continue;
                }
                if (strIs(kind, "pincushion")) {
                    if (m < 4 ||
                        leafRand() > 0.64 * p.density * (sparse ? 0.46 : 1.0))
                        continue;
                    // Long curved styles carry a small contrasting tip. Two segments
                    // give each one a bend, with the outer row curving most strongly.
                    for (int n = 0; n < 37; n++) {
                        const double tt = std::sqrt((n + 0.5) / 37.0);
                        const double bearing = n * 2.4 + angle;
                        const math::Vec3 side = radial(bearing + math::kPi / 2.0);
                        math::Vec3 ray = radial(bearing);
                        const math::Vec3 first =
                            ray.clone().multiplyScalar(1.63 * tt).addScaledVector(up, 1.0)
                                .normalize();
                        const math::Vec3 joint =
                            tip.clone().addScaledVector(first, unit * 0.89);
                        blade(tip, first, side, unit * 0.934, tip, light, 0.134, true,
                              0);
                        const math::Vec3 second =
                            ray.multiplyScalar(0.39 * tt).addScaledVector(up, 1.0)
                                .normalize();
                        const double length = unit * (0.964 + 0.18 * j());
                        blade(joint, second, side, length, tip, light * 1.23, 0.094,
                              true, 0);
                        const math::Vec3 end =
                            joint.clone().addScaledVector(second, length * 0.89);
                        blade(end, second, side, unit * 0.284, tip, light * 1.47,
                              0.424, true, 1);
                    }
                    continue;
                }
                if (strIs(kind, "bracts")) {
                    // Poinsettia colour comes from large leaves around a terminal bud.
                    if (m < 4 || leafRand() > 0.89 * p.density) continue;
                    for (int n = 0; n < 10; n++) {
                        const double bearing = angle + 2.4 * n;
                        math::Vec3 dir = radial(bearing);
                        dir.y = 0.04 + 0.083 * n;
                        dir.normalize();
                        blade(tip, dir, radial(bearing + math::kPi / 2.0),
                              unit * (2.24 - 0.138 * n), tip, light, 0.314, true,
                              n % 2);
                    }
                    continue;
                }
                // Divide the two organ tiles between berries and late flowers on separate shoots.
                if (fruitProfile && !(overlap && (i + k + m) % 3 == 0)) {
                    // Axillary whorls for beautyberries, or a single terminal corymb.
                    if (m < 3 ||
                        leafRand() > 0.81 * p.density * (sparse ? 0.45 : 1.0))
                        continue;
                    const bool raceme = strIs(p.species, "Chokecherry");
                    for (int n = 0; static_cast<double>(n) < fruitNodes; n++) {
                        const math::Vec3 joint = at(shoot, 1.0 - n * 0.205);
                        Path racemePath;
                        math::Vec3 racemeEnd;
                        if (raceme) {
                            // Fruits alternate along a hanging rachis rather than a terminal ball.
                            racemeEnd = joint.clone()
                                            .addScaledVector(radial(angle + n), 0.027)
                                            .addScaledVector(up, -0.125);
                            math::Vec3 axis = racemeEnd.clone().sub(joint);
                            blade(joint, axis.normalize(),
                                  radial(angle + n + math::kPi / 2.0), 0.128, tip,
                                  light, 0.016, true, 0);
                            racemePath.pts = {joint, racemeEnd};
                        }
                        for (int kk = 0; static_cast<double>(kk) < fruitBerries; kk++) {
                            const double bearing = angle + 2.4 * kk + n;
                            math::Vec3 dir = radial(bearing);
                            dir.y = fruitNodes == 1.0 ? 0.78 - 0.087 * kk
                                                      : -0.36 + 0.22 * (kk % 3);
                            dir.normalize();
                            const double size =
                                unit * fruitScaleVal *
                                (fruitBerries < 4.0 ? 1.04 : 0.676) *
                                (1.0 + 0.12 * j());
                            const math::Vec3 side = radial(bearing + math::kPi / 2.0);
                            for (int plane = 0; plane < 2; plane++) {
                                const math::Vec3 p =
                                    raceme ? at(racemePath, (kk + 1) / fruitBerries)
                                           : joint;
                                const math::Vec3 pside =
                                    side.clone().applyAxisAngle(dir,
                                                                (plane * math::kPi) / 2.0);
                                blade(p, dir, pside, size, tip, light * 1.29, 0.415,
                                      true, overlap ? 0 : kk % 2);
                            }
                        }
                    }
                    continue;
                }
                if (strIs(kind, "bells") || strIs(kind, "trumpets")) {
                    if (m >= 3 &&
                        leafRand() < 0.48 * p.density * (sparse ? 0.48 : 1.0))
                        floweringSpray(kind, tip, angle, unit * bellScaleVal, light,
                                       bellSpike ? 1.0 : 0.0);
                    continue;
                }
                if (strIs(kind, "lantern")) {
                    if (m < 3 ||
                        leafRand() > 0.32 * p.density * (sparse ? 0.48 : 1.0))
                        continue;
                    // Pendant pink filaments above a shorter, yellow fertile half.
                    const math::Vec3 down =
                        radial(angle).multiplyScalar(0.23).sub(up).normalize();
                    for (int n = 0; n < 24; n++) {
                        const double tt = n / 24.0;
                        const math::Vec3 point = tip.clone().addScaledVector(
                            down, unit * (0.44 + 2.5 * tt));
                        const math::Vec3 dir =
                            radial(n * 2.4 + angle)
                                .addScaledVector(down, 0.46)
                                .normalize();
                        const math::Vec3 side = dir.clone().cross(down).normalize();
                        blade(point, dir, side, unit * (tt < 0.62 ? 0.96 : 0.64), tip,
                              light * 1.4, 0.29, true, tt < 0.62 ? 0 : 1);
                    }
                    continue;
                }
                if (strIs(kind, "rays")) {
                    if (m >= 2 &&
                        leafRand() < 0.55 * p.density * (sparse ? 0.48 : 1.0)) {
                        // Hold a single composite head above the silvery mound.
                        math::Vec3 dir = radial(angle + j());
                        const double riseJ = 0.33 + j() * 0.6;
                        dir.addScaledVector(up, riseJ).normalize();
                        const math::Vec3 side = dir.clone().cross(up).normalize();
                        blade(tip, up, side, unit * 2.75, tip, light, 0.05, true, 1);
                        const math::Vec3 end =
                            tip.clone().addScaledVector(up, unit * 2.39);
                        blade(end, dir, side, unit * 1.57, tip, light * 1.44, 0.53,
                              true, 0);
                    }
                    continue;
                }
                const double odds =
                    pendant ? 0.78
                    : strIs(kind, "sphere") ? 0.18
                    : strIs(kind, "protea") ? 0.1
                    : strIs(kind, "candle") ? 0.085
                    : strIs(kind, "single") ? 0.87
                    : strIs(kind, "spire") ? 0.88
                                            : 0.26;
                if (leafRand() >
                    odds * (0.34 + v) * p.density * (sparse ? 0.48 : 1.0) *
                        flowerFrequency)
                    continue;
                const double scale =
                    unit * (strIs(kind, "single")
                                ? 1.56
                                : strIs(kind, "spire") ? 1.84
                                                       : strIs(kind, "panicle") ? 1.32
                                                                                : 1.0);
                // Flower heads use the second atlas row. Spiral florets make domes,
                // upright spikes, flat cymes and rings of bracts on the same stems.
                if (pendant) {
                    math::Vec3 down;
                    down.x = 0.09 * j();
                    down.y = -1.0;
                    down.z = 0.09 * j();
                    down.normalize();
                    const math::Vec3 side = radial(a + j());
                    const double length = tubeLengthVal * scale;
                    if (hasFunnel) {
                        for (int q = 0; q < 3; q++)
                            blade(tip, down, radial(a + (q * math::kPi) / 3.0), length,
                                  tip, light * 1.37, funnelVal, true, 0);
                        continue;
                    }
                    const math::Vec3 base = tip.clone().addScaledVector(down, length);
                    blade(tip, down, side, length + scale * 0.07, tip, light, 0.07,
                          true, 0);
                    if (hasTubeLength) {
                        blade(tip, down, side.clone().cross(down).normalize(),
                              length + scale * 0.07, tip, light, 0.07, true, 0);
                    }
                    for (int q = 0; q < 4; q++) {
                        math::Vec3 outR = radial(a + (q * math::kPi) / 2.0);
                        const math::Vec3 tangent = radial(a + ((q + 1) * math::kPi) / 2.0);
                        math::Vec3 dir1 = outR.clone();
                        dir1.addScaledVector(down, 0.68).normalize();
                        blade(base, dir1, tangent, scale * 1.17, tip, light * 1.42,
                              0.22, true, 0);
                        math::Vec3 dir2 = down.clone();
                        dir2.addScaledVector(dir1, 0.29).normalize();
                        blade(base, dir2, tangent, scale * 1.25, tip, light * 1.58,
                              0.32, true, 1);
                    }
                    continue;
                }
                const bool spikeKind = strIs(kind, "spire") || strIs(kind, "panicle") ||
                                       strIs(kind, "candle");
                const int count = strIs(kind, "sphere") ? 58
                                  : strIs(kind, "spire") ? 13
                                  : strIs(kind, "panicle") ? 14
                                  : strIs(kind, "candle") ? 34
                                  : strIs(kind, "globe") ? 23
                                  : strIs(kind, "flat") ? 21
                                  : strIs(kind, "protea") ? 56
                                  : strIs(kind, "single") ? 3
                                  : strIs(kind, "cluster") ? 5 : 0;
                if (flowerDropVal != 0.0)
                    blade(tip, up.clone().negate(), radial(a), scale * flowerDropVal,
                          tip, light, 0.036, true, 0);
                for (int f = 0; f < count; f++) {
                    const double t = (f + 0.5) / count;
                    const double bearing = f * 2.4 + a + j() * 0.18;
                    math::Vec3 direction = radial(bearing);
                    math::Vec3 point = tip.clone();
                    double size = 1.24;
                    double width = 0.55;
                    int tile = -1;
                    if (strIs(p.species, "American Elderberry")) {
                        // Place florets in a shallow disc before tilting their individual cards.
                        point.addScaledVector(direction,
                                               scale * 1.55 * std::sqrt(t));
                        point.y += scale * (0.44 - 0.24 * t);
                        direction.y = 1.3;
                        size = 0.76;
                    } else if (strIs(kind, "sphere")) {
                        const double y = 2.0 * t - 1.0;
                        direction.multiplyScalar(std::sqrt(1.0 - y * y));
                        direction.y = y;
                        point.addScaledVector(
                            up, (flowerDropVal != 0.0 ? -flowerDropVal : 0.88) * scale);
                        size = 1.12;
                        width = flowerDropVal != 0.0 ? 0.499 : 0.226;
                    } else if (spikeKind) {
                        point.y += scale * t * (strIs(kind, "candle") ? 3.3 : 2.1);
                        size = strIs(kind, "candle") ? 1.04
                               : strIs(kind, "spire") ? 0.62
                                                      : 1.45 - 0.68 * t;
                        direction.y = 0.34;
                    } else if (strIs(kind, "protea")) {
                        // A pale domed brush inside a ring of overlapping pink bracts.
                        const bool core = f < 30;
                        const double rad =
                            core ? std::sqrt(static_cast<double>(f) / 30.0) * 0.88
                                 : 0.86 + (0.38 * (f - 30)) / 26.0;
                        point.addScaledVector(direction, scale * rad);
                        direction.multiplyScalar(
                            core ? 0.09 : 0.15 + (0.5 * (f - 30)) / 26.0);
                        direction.y = 1.0;
                        size = core ? 2.1 - 0.52 * rad * rad : 1.83;
                        width = core ? 0.112 : 0.234;
                        tile = core ? 1 : 0;
                    } else {
                        direction.y = strIs(kind, "flat") ? 2.0 : 1.5 - t * 1.4;
                        if (!strIs(kind, "single")) {
                            point.addScaledVector(
                                direction,
                                scale * std::sqrt(t) *
                                    ((strIs(kind, "globe") || strIs(kind, "flat"))
                                         ? 1.37
                                         : 0.96));
                            point.y += scale * (strIs(kind, "flat") ? 0.69 - 0.34 * t
                                                                    : 1.16 * (1.0 - t));
                        }
                        size = strIs(kind, "globe") ? 0.98
                               : strIs(kind, "flat") ? 1.01
                               : strIs(kind, "single") ? 1.42
                                                       : 1.24;
                    }
                    const math::Vec3 dir = direction.normalize();
                    const double spinJ = 0.46 * j();
                    math::Vec3 side = radial(bearing + math::kPi / 2.0);
                    side.applyAxisAngle(dir, spinJ);
                    const double length = scale * size * (1.0 + 0.19 * j());
                    point.addScaledVector(up, 0.08 * scale);
                    blade(point, dir, side, length, tip, light * 1.24, width, true,
                          overlap ? 1 : tile);
                }
            }
        }
    }

    void TreeGrow::floweringSpray(const char* kind,
                                  const math::Vec3& tip,
                                  double a,
                                  double scale,
                                  double light,
                                  double spike) {
        const math::Vec3 up(0.0, 1.0, 0.0);
        const bool bells = strIs(kind, "bells");
        const int count = bells ? 10 : 6;
        const math::Vec3 outward = radial(a);
        math::Vec3 last = tip;
        for (int i = 0; i < count; i++) {
            const double t = (i + 1.0) / count;
            const double bearing = a + 2.4 * i;
            math::Vec3 point = tip.clone();
            math::Vec3 dir = radial(bearing);
            if (bells) {
                if (spike != 0.0) {
                    point.addScaledVector(outward, scale * 0.48 * t);
                    point.y += scale * 2.6 * t;
                } else {
                    point.addScaledVector(outward, scale * 1.8 * t);
                    point.y += scale * (0.48 * std::sin(math::kPi * t) - 0.98 * t * t);
                }
                math::Vec3 stalk = point.clone().sub(last);
                const double length = stalk.length();
                stalk.normalize();
                blade(last, stalk, radial(a + math::kPi / 2.0), length * 1.1, tip,
                      light, 0.086, true, 1);
                last = point;
                dir.y = spike != 0.0 ? -0.52 : -1.8;
            } else {
                dir.y = 0.2 + 0.93 * t;
                dir.addScaledVector(outward, 0.65);
            }
            dir.normalize();
            const math::Vec3 cross = dir.clone().cross(up).normalize();
            const double length =
                scale * (bells ? 0.84 - 0.28 * t : 1.6 + 0.32 * j());
            for (int plane = 0; plane < 2; plane++) {
                const math::Vec3 side =
                    cross.clone().applyAxisAngle(dir, (plane * math::kPi) / 2.0);
                blade(point, dir, side, length, tip, light * 1.26,
                      bells ? 0.34 : 0.24, true, bells ? 0 : plane);
            }
        }
    }

    void TreeGrow::cane(int i, double a) {
        // plants/woody-shoots.js cane(): one basal cane per branch for the
        // native woody-leaf species (Common Ninebark, American Elderberry,
        // Black Chokeberry, Winterberry, Serviceberry, Staghorn Sumac).
        const Recipe& p = this->p;
        const double h = this->h;
        const char* name = p.species;
        const bool elder = strIs(name, "American Elderberry");
        const bool service = strIs(name, "Serviceberry");
        const bool sumac = strIs(name, "Staghorn Sumac");
        const bool bare = strIs(name, "Winterberry");
        const bool choke = strIs(name, "Black Chokeberry");
        const double turn = 2.39996;
        auto ray = [](double ang, double rr, double yy) {
            return math::Vec3(std::cos(ang) * rr, yy, std::sin(ang) * rr);
        };
        const double lengthScale =
            strIs(name, "Common Ninebark") ? 0.49 / 0.4
            : strIs(name, "American Elderberry") ? 1.37 / 0.4
            : strIs(name, "Black Chokeberry") ? 0.47 / 0.4
            : strIs(name, "Staghorn Sumac") ? 1.39 / 0.4
            : strIs(name, "Winterberry") ? 1.0
                                           : 1.0;
        const double spread = std::sqrt((i + 0.5) / p.branches);
        // Ninebark opens into a fountain. Fruiting thickets stay more upright.
        const bool fountain = strIs(name, "Common Ninebark");
        const double reach = p.spread * spread * (0.79 + 0.12 * r()) *
                             (fountain ? 1.42 : choke ? 1.25 : 1.0);
        const double rise =
            0.77 - (fountain ? 0.42 : 0.24) * spread * spread + 0.09 * r();
        const double radius =
            p.radius * ((sumac ? 0.46 : elder ? 0.33 : 0.22) + 0.12 * r()) *
            (choke ? 0.8 : 1.0);
        // Suckers emerge independently from a shallow horizontal root.
        const double run = (sumac ? 0.17 : choke ? 0.104 : 0.04) * spread * h;
        const Path root =
            limb(at(trunkPath, 0.12), ray(a, run, -0.009 * h), radius, 4, 5, 1,
                 -0.06, 0.94);
        const Path stem =
            limb(at(root, 1.0), ray(a, h * reach - run, h * rise), radius, 10, 8,
                 1, fountain ? 0.3 : elder ? 0.19 : 0.055, 0.23);

        auto head = [&](const Path& path, double t, double angle) {
            math::Vec3 axis = ray(angle, 0.13, 1.0);
            if (service || choke) axis.setY(-0.86).add(ray(angle, 0.45, 0.0));
            if (p.detail == Detail::Closeup && choke)
                axis.copy(ray(angle, 1.0, -0.42));
            if (bare) axis.copy(ray(angle, 1.0, 0.4));
            const double size =
                service ? 0.029
                : strIs(name, "Common Ninebark") ? 0.057
                : elder ? 0.083
                : choke ? 0.047
                : bare ? 0.011
                : sumac ? 0.05 : 0.0;
            const math::Vec3 anchor = at(path, t);
            const math::Vec3 side = ray(angle + math::kPi / 2.0, 1.0, 0.0);
            const double length = h * size * (1.0 + 0.13 * j());
            // Balanced cutouts need depth even when the viewer looks down the row.
            if (p.detail != Detail::Closeup) {
                const math::Vec3 dir1 = axis.clone().normalize();
                const math::Vec3 side1 = side.clone().cross(axis).normalize();
                blade(anchor, dir1, side1, length, path.front(), 1.22,
                      sumac ? 0.19 : 0.5, true, 0);
            }
            blade(anchor, axis.clone().normalize(), side, length, path.front(),
                  1.32, sumac ? 0.19 : 0.5, true, 0);
        };

        const bool display =
            p.detail == Detail::Closeup &&
            (choke || strIs(name, "Common Ninebark"));
        const double odds =
            display ? 0.97 : sumac ? 0.77 : choke ? 0.62 : elder ? -0.08 : 0.71;
        // Leaves stand along this part of every shoot. An elder leaves the end
        // bare below its flat heads.
        const double first = sumac ? 0.64 : 0.12;
        const double span = sumac ? 0.2 : elder ? 0.49 : choke ? 0.64 : 0.84;

        auto dress = [&](const Path& path, double angle) {
            if (p.density == 0.0) return;
            if (bare) {
                // Winterberry fruits bare; p.season.woodyId is undefined here.
                for (int k = 0; k < 8; k++)
                    head(path, 0.09 + k * 0.12 + 0.035 * j(), angle + k * turn);
                return;
            }
            const double raw =
                p.density * (service ? 5.0 : elder ? 5.0 : sumac ? 12.0 : 13.0);
            const double count =
                math::jsMax(2.0, math::jsRound(raw));
            for (int k = 0; static_cast<double>(k) < count; k++) {
                // Leave the end of the shoot bare below the upright fruit spike.
                const double t = first + (span * k) / count;
                const double theta =
                    angle + (elder ? (k * math::kPi) / 2.0 : k * turn) +
                    0.26 * j();
                const int sides = elder ? 2 : 1;
                for (int sideIdx = 0; sideIdx < sides; sideIdx++) {
                    const double az = theta + sideIdx * math::kPi;
                    const double yTerm =
                        (sumac ? -0.52 + (0.55 * k) / count
                               : fountain ? 0.12
                                          : 0.32) +
                        (fountain ? 1.1 : 0.38) * j();
                    const math::Vec3 axis =
                        ray(az, 1.0, yTerm).normalize();
                    const double length =
                        h * (p.leafSize * lengthScale) * 0.1 *
                        (1.0 + 0.19 * j());
                    const double tint = 1.19 + 0.16 * j();
                    blade(at(path, t), axis, ray(az + math::kPi / 2.0, 1.0, 0.0),
                          length, path.front(), tint, width);
                }
            }
            if (j() < odds) head(path, 1.0, angle);
        };

        if (!sumac && !bare) dress(stem, a);
        for (int k = 0; static_cast<double>(k) < p.forks; k++) {
            const double t =
                (sumac ? 0.58 : 0.22) +
                ((sumac ? 0.4 : 0.76) * (k + 0.5)) / p.forks;
            const double angle =
                a + (k % 2 ? 1.0 : -1.0) * (1.02 + 0.75 * r());
            const math::Vec3 start = at(stem, t);
            const double height =
                sumac ? h * (0.84 + 0.09 * r()) - start.y
                      : h * (0.17 + 0.1 * r());
            const double lateral =
                h * (sumac ? 0.22 : 0.123) * (0.94 + 0.36 * r());
            const Path fork =
                limb(start, ray(angle, lateral, height),
                     radius * (sumac ? 0.6 - 0.13 * t : 0.45 - 0.21 * t), 6, 6,
                     2, elder ? 0.23 : sumac ? 0.32 : 0.08, 0.21);
            dress(fork, angle);
            const int shoots = sumac ? 3 : service ? 7 : elder ? 3 : bare ? 2 : 4;
            for (int m = 0; m < shoots; m++) {
                const double az = angle + turn * m + r();
                const math::Vec3 base =
                    at(fork, 0.31 + (0.68 * (m + 0.5)) / shoots);
                const double twigLen = h * (sumac ? 0.11 : 0.078);
                const double twigY = h * (0.071 + 0.049 * r());
                const Path twig =
                    limb(base, ray(az, twigLen, twigY),
                         radius * (sumac ? 0.27 : 0.105), 4, 4, 3,
                         sumac ? 0.32 : 0.045, 0.0, false, nullptr, nullptr,
                         nullptr, true);
                dress(twig, az);
            }
        }
    }

    void TreeGrow::bloomCard(const math::Vec3& base,
                             const math::Vec3& dir,
                             const math::Vec3& side,
                             double size,
                             double w,
                             int tile,
                             double tint,
                             const math::Vec3& normal,
                             double cup,
                             double round) {
        const Recipe& p = this->p;
        if (!reproductive || p.organ != Organ::Native) return;
        attachBlade(base);
        placements.add(base, dir, side, size * w * 2.0, size, 2);
        const double shade = tint * 0.76;
        color.setRGB(shade, shade * 1.02, shade * 1.07);
        const math::Vec3 cross = side.clone().cross(dir);
        const bool front = cross.dot(normal) > 0.0;
        const uint32_t b = foliage.count;
        for (int row = 0; row < bladeRows; row++) {
            for (int col = 0; col <= bladeCols; col++) {
                const double y =
                    static_cast<double>(row) / static_cast<double>(bladeRows - 1);
                const double x =
                    2.0 * static_cast<double>(col) / static_cast<double>(bladeCols) - 1.0;
                const double edge =
                    x * x + (bladeRows > 2 ? std::pow(2.0 * y - 1.0, 2.0) : 0.0);
                pt.copy(base)
                    .addScaledVector(dir, size * y)
                    .addScaledVector(side, size * w * x)
                    .addScaledVector(normal, size * cup * edge);
                smoothNormal.copy(normal).addScaledVector(side, x * round);
                if (cup < -0.4)
                    smoothNormal.addScaledVector(dir, (2.0 * y - 1.0) * round);
                smoothNormal.normalize();
                foliage.vertex(
                    pt, smoothNormal,
                    (static_cast<double>(tile % 2) + 0.5 + x * 0.495) * 0.5,
                    (std::floor(tile / 2.0) + 0.005 + y * 0.99) * 0.5, color);
            }
        }
        for (int r = 0; r < bladeRows - 1; r++) {
            for (int col = 0; col < bladeCols; col++) {
                const uint32_t i = b + static_cast<uint32_t>(r) *
                                           static_cast<uint32_t>(bladeCols + 1) +
                                           static_cast<uint32_t>(col);
                if (front)
                    foliage.quad(i, i + 1u, i + static_cast<uint32_t>(bladeCols) + 2u,
                                 i + static_cast<uint32_t>(bladeCols) + 1u);
                else
                    foliage.quad(i + 1u, i, i + static_cast<uint32_t>(bladeCols) + 1u,
                                 i + static_cast<uint32_t>(bladeCols) + 2u);
            }
        }
        leaves++;
    }

    void TreeGrow::arrangeShrub(const RecView& s,
                                math::Vec3 node,
                                math::Vec3 out,
                                double unit,
                                int tile,
                                double clear,
                                bool both) {
        const math::Vec3 up(0.0, 1.0, 0.0);
        const double turn = math::kPi * (3.0 - std::sqrt(5.0));
        const double size = s.num("cm", 0.0) * 0.0122 * unit * (0.88 + 0.24 * leafRand());
        const Opt wOpt = s.opt("w");
        double w = 0.5;
        if (wOpt)
            w = *wOpt;
        else {
            const char* form = s.str("form");
            if (strIs(form, "spike")) w = 0.17;
            else if (strIs(form, "tube")) w = 0.24;
            else if (strIs(form, "bracts")) w = 0.4;
            else if (strIs(form, "brush")) w = 1.0;
            else if (strIs(form, "panicle")) w = 0.36;
            else w = 0.5;
        }
        const Opt toneOpt = s.opt("tone");
        const double tone = toneOpt ? *toneOpt : 1.5;
        const char* form = s.str("form");
        // Nested `second` style object (keys "second.*" on the record).
        std::string secondPrefix = std::string(s.prefix) + "second.";
        const RecView sec{s.rec, secondPrefix.c_str()};
        const bool hasSecond = sec.has("form");
        const Opt roundOpt = s.opt("round");
        const double roundVal = roundOpt ? *roundOpt : 0.45;

        auto stalk = [&](const math::Vec3& from, const math::Vec3& to, double width) {
            math::Vec3 axis = to.clone().sub(from);
            const double length = axis.length();
            if (length < 1e-5 || tile == 3 || both || hasSecond) return;
            axis.divideScalar(length);
            math::Vec3 u, v;
            acrossAxis(axis, u, v);
            bloomCard(from, axis, u, length * 1.04, (width * size) / length, 3, 0.95,
                      out, 0.0, 0.5);
        };
        auto facing = [&](const math::Vec3& axis,
                          const math::Vec3& centre,
                          double width,
                          double tint,
                          int id,
                          double cup,
                          double spin) {
            math::Vec3 u, v;
            acrossAxis(axis, u, v);
            math::Vec3 dir = v.clone()
                                 .multiplyScalar(std::cos(spin))
                                 .addScaledVector(u, std::sin(spin));
            const math::Vec3 side = math::Vec3().crossVectors(axis, dir);
            const math::Vec3 normal =
                axis.clone().addScaledVector(up, 0.5).normalize();
            bloomCard(centre.clone().addScaledVector(dir, -width / 2.0), dir, side,
                      width, 0.5, id, tint, normal, cup, -cup * 1.5);
        };
        auto crossed = [&](const math::Vec3& base,
                           const math::Vec3& dir,
                           double length,
                           double half,
                           int id,
                           double tint,
                           double planes,
                           double spin) {
            math::Vec3 u, v;
            acrossAxis(dir, u, v);
            const math::Vec3 normal = out.clone().addScaledVector(up, 0.7).normalize();
            for (int k = 0; static_cast<double>(k) < planes; k++) {
                const double aa = spin + (k * math::kPi) / planes;
                const math::Vec3 side =
                    u.clone().multiplyScalar(std::cos(aa)).addScaledVector(v, std::sin(aa));
                bloomCard(base, dir, side, length, half, id, tint, normal, 0.0,
                          roundVal);
            }
        };
        const Opt liftOpt = s.opt("lift");
        const double liftBase = liftOpt ? *liftOpt : 0.0;
        const double lift =
            liftBase * size + ((s.flag("along") || s.flag("hang")) ? 0.0 : clear);
        // A raceme hangs in front of the leaves, not among them.
        if (s.flag("hang") && !s.flag("along"))
            node.addScaledVector(out, clear * s.num("stand", 1.3));
        else if (s.flag("along") && !s.flag("hug"))
            node.addScaledVector(out, clear * 0.8);

        const char* place = s.str("place");
        const char* placeKind = place;
        if (placeKind == nullptr) {
            if (strIs(form, "spike") || strIs(form, "tube") || strIs(form, "brush") ||
                strIs(form, "panicle"))
                placeKind = "axis";
            else if (strIs(form, "bead"))
                placeKind = "beads";
            else if (strIs(form, "puff"))
                placeKind = "ball";
            else if (strIs(form, "patch"))
                placeKind = "head";
            else if (strIs(form, "berry") || strIs(form, "capsule"))
                placeKind = "fruit";
            else
                placeKind = "open";
        }
        const Opt n1Opt = s.opt("n1");
        const double n1 = n1Opt ? *n1Opt : 1.0;
        if (strIs(placeKind, "open")) {
            for (int i = 0; static_cast<double>(i) < n1; i++) {
                math::Vec3 axis = out.clone().addScaledVector(up, s.num("rise", 0.35));
                if (n1 > 1.0)
                    axis.addScaledVector(radial(i * turn + leafRand()), 0.75)
                        .addScaledVector(up, i ? 0.0 : 0.4);
                axis.normalize();
                const double gather =
                    n1 > 1.0 ? s.num("gather", 0.55) : 0.12;
                const math::Vec3 centre =
                    node.clone().addScaledVector(axis, lift + size * gather);
                if (lift != 0.0 || n1 > 1.0) stalk(node, centre, 0.03);
                const double tint = tone * (0.95 + 0.1 * leafRand());
                const double cup = s.num("cup", 0.16) * 0.55;
                const double spin = leafRand() * 6.0;
                facing(axis, centre, size, tint, tile, cup, spin);
                if (s.flag("column"))
                    crossed(centre.clone().addScaledVector(axis, -size * 0.08), axis,
                            size * s.num("column", 0.0), 0.16, 3, tone, 2.0, 0.0);
            }
            return;
        }
        if (strIs(placeKind, "ball")) {
            for (int i = 0; static_cast<double>(i) < n1; i++) {
                math::Vec3 axis =
                    out.clone().addScaledVector(up, s.num("rise", 0.6)).normalize();
                if (n1 > 1.0)
                    axis.addScaledVector(radial(i * turn), 0.8).normalize();
                const double gather =
                    n1 > 1.0 ? 0.3 + 0.5 * i / n1 : 0.4;
                const math::Vec3 centre =
                    node.clone().addScaledVector(axis, lift + size * gather);
                if (lift != 0.0) stalk(node, centre, 0.03);
                // Three upright discs about one line keep a full round outline from every side.
                if (s.flag("flat"))
                    facing(axis, centre, size, tone, tile, 0.12, i);
                else
                    crossed(centre.clone().addScaledVector(up, -size / 2.0), up, size,
                            0.5, tile, tone, 3.0, i);
            }
            return;
        }
        if (strIs(placeKind, "axis")) {
            for (int i = 0; static_cast<double>(i) < n1; i++) {
                math::Vec3 spread;
                if (n1 > 1.0 && !(s.flag("leader") && i == 0))
                    spread = radial(i * turn + leafRand());
                math::Vec3 dir =
                    s.flag("hang")
                        ? up.clone().multiplyScalar(-s.num("hang", 0.0))
                        : up.clone().multiplyScalar(s.num("rise", 1.0));
                dir.addScaledVector(out, s.num("lean", 0.35));
                dir.addScaledVector(spread, n1 > 1.0 ? s.num("fan", 0.6) : 0.0);
                dir.normalize();
                math::Vec3 base = strIs(form, "tube")
                                      ? node.clone().addScaledVector(dir, lift)
                                      : node.clone();
                // `stand` lifts an upright cluster on its own stalk, clear of the leaves.
                if (s.flag("stand") && !s.flag("hang")) {
                    base.addScaledVector(dir, clear * s.num("stand", 1.0));
                    stalk(node, base, 0.03);
                }
                const double length =
                    size * (n1 > 1.0 ? 1.0 - s.num("vary", 0.3) * (i / n1) : 1.0);
                // Nodding bells hang side by side, each from its own arched pedicel.
                if (s.flag("pedicel")) {
                    base.addScaledVector(spread, size * s.num("pedicel", 0.0));
                    base.addScaledVector(up, size * (0.45 + 0.3 * leafRand()));
                    stalk(node, base, 0.05);
                }
                const double tint = tone * (0.94 + 0.1 * leafRand());
                const double planes = s.num("planes", 2.0);
                const double spin = leafRand() * 3.0;
                crossed(base, dir, length, w, tile, tint, planes, spin);
                // A tube aimed at the viewer still shows its open mouth.
                if (hasSecond) {
                    const math::Vec3 mouth =
                        base.clone().addScaledVector(dir, length * 0.9);
                    facing(dir, mouth, length * 2.3 * w, tone, 3, 0.05, i);
                }
            }
            return;
        }
        if (strIs(placeKind, "column")) {
            // A round spike: curved panels close a cylinder under a domed tip.
            const double panels = s.num("panels", 6.0);
            const math::Vec3 axis =
                up.clone().addScaledVector(out, s.num("lean", 0.12)).normalize();
            math::Vec3 u, v;
            acrossAxis(axis, u, v);
            const double R = size * w * 0.95, body = size - R * 0.85;
            const double half = R * std::sin(math::kPi / panels) * 1.75;
            const double bulge = R * (1.0 - std::cos(math::kPi / panels)) * 2.8;
            for (int i = 0; static_cast<double>(i) < panels; i++) {
                const double aa = (i * 2.0 * math::kPi) / panels;
                const math::Vec3 ring =
                    u.clone().multiplyScalar(std::cos(aa)).addScaledVector(v, std::sin(aa));
                const math::Vec3 side = math::Vec3().crossVectors(axis, ring);
                const math::Vec3 normal =
                    ring.clone().addScaledVector(up, 0.35).normalize();
                bloomCard(node.clone().addScaledVector(ring, R), axis, side, body,
                          half / body, tile, tone, normal, -bulge / body, 0.6);
                // Rounded scales lean together over the top and meet at the tip.
                const math::Vec3 arc =
                    axis.clone().multiplyScalar(0.5).sub(ring).normalize();
                const math::Vec3 crown =
                    ring.clone().addScaledVector(axis, 1.2).normalize();
                const math::Vec3 mid = node.clone()
                                           .addScaledVector(axis, body + R * 0.2)
                                           .addScaledVector(ring, R * 0.46);
                bloomCard(mid.clone().addScaledVector(arc, -R * 0.68), arc, side,
                          R * 1.36, 0.5, 3, tone * 0.95, crown, -0.07, 0.6);
            }
            // Full-length cross sections carry the loose outer styles.
            for (int k = 0; k < 4; k++) {
                const math::Vec3 side =
                    u.clone()
                        .multiplyScalar(std::cos((k * math::kPi) / 4.0))
                        .addScaledVector(v, std::sin((k * math::kPi) / 4.0));
                math::Vec3 front = math::Vec3().crossVectors(side, axis);
                if (front.dot(out) < 0.0) front.negate();
                const math::Vec3 normal = front.clone()
                                              .addScaledVector(out, 0.5)
                                              .addScaledVector(up, 0.4)
                                              .normalize();
                bloomCard(node, axis, side, body, (size / body) * w * 1.19, tile,
                          tone, normal, 0.0, 0.3);
            }
            return;
        }
        if (strIs(placeKind, "beads")) {
            // Separate round berries, each a front and a back shell, about a stalk.
            const double nVal = math::jsMax(
                1.0, math::jsRound(s.num("n", 3.0) * (0.75 + 0.5 * leafRand())));
            const int n = static_cast<int>(nVal);
            const double spin = 6.0 * leafRand();
            const math::Vec3 axis =
                up.clone()
                    .multiplyScalar(s.flag("hang") ? -s.num("hang", 0.0)
                                                   : s.num("rise", 1.0))
                    .addScaledVector(out, 0.7)
                    .normalize();
            math::Vec3 u, v;
            acrossAxis(axis, u, v);
            const double R =
                n < 2 ? 0.0 : size * s.num("gather", 0.56) * std::sqrt(nVal);
            const math::Vec3 centre =
                node.clone().addScaledVector(axis, lift + size * 0.45);
            if (lift != 0.0) stalk(node, centre, 0.12);
            for (int i = 0; i < n; i++) {
                const double aa = spin + i * turn;
                const double q = n < 2 ? 0.0 : std::sqrt((i + 0.3) / nVal);
                const math::Vec3 ring =
                    u.clone().multiplyScalar(std::cos(aa)).addScaledVector(v, std::sin(aa));
                const math::Vec3 point =
                    centre.clone()
                        .addScaledVector(ring, R * q)
                        .addScaledVector(axis,
                                         R * s.num("depth", 0.7) *
                                             std::sqrt(1.0 - q * q));
                const math::Vec3 front =
                    ring.clone().multiplyScalar(q).addScaledVector(out, 0.8).normalize();
                const double k = size * (0.88 + 0.2 * leafRand());
                const double tint = tone * (0.92 + 0.14 * leafRand());
                for (int faceIdx = 0; faceIdx < 2; faceIdx++) {
                    const math::Vec3 face = faceIdx ? front.clone().negate() : front;
                    math::Vec3 pu, pw;
                    acrossAxis(face, pu, pw);
                    const math::Vec3 base =
                        point.clone()
                            .addScaledVector(face, 0.44 * k)
                            .addScaledVector(pw, -k / 2.0);
                    const math::Vec3 side = math::Vec3().crossVectors(face, pw);
                    bloomCard(base, pw, side, k, 0.5, tile, tint, face, -0.44, 1.0);
                }
            }
            return;
        }
        if (strIs(placeKind, "whorls")) {
            // Ball-like whorls threaded on an extension of the shoot.
            const double n = n1Opt ? *n1Opt : 3.0;
            const math::Vec3 axis =
                out.clone().multiplyScalar(0.18).addScaledVector(up, 1.0).normalize();
            const double length = size * s.num("pitch", 1.15) * n;
            crossed(node, axis, length, 0.02, 3, 1.0, 2.0, 0.0);
            for (int i = 0; static_cast<double>(i) < n; i++) {
                const double k = 1.0 - 0.2 * i;
                const math::Vec3 centre =
                    node.clone().addScaledVector(axis, (length * (i + 0.55)) / n);
                facing(axis, centre, size * k, tone, tile, 0.2, i);
                crossed(centre.clone().addScaledVector(axis, -size * k / 2.0), axis,
                        size * k, 0.5, tile, tone, 2.0, i);
            }
            return;
        }
        if (strIs(placeKind, "head")) {
            const char* shape = s.str("head");
            if (shape == nullptr) shape = "dome";
            const double n = s.num("cards", 9.0);
            const Opt depthOpt = s.opt("depth");
            const double depth =
                depthOpt
                    ? *depthOpt
                    : (strIs(shape, "globe") ? 1.0
                       : strIs(shape, "cone") ? 1.7
                       : strIs(shape, "flat") ? 0.3 : 0.62);
            const double R = size / 2.0;
            const math::Vec3 axis =
                s.flag("hang")
                    ? up.clone().negate()
                    : up.clone()
                          .multiplyScalar(s.num("rise", 1.1))
                          .addScaledVector(out, 0.55)
                          .normalize();
            math::Vec3 u, v;
            acrossAxis(axis, u, v);
            const math::Vec3 centre = node.clone().addScaledVector(
                axis, lift + (strIs(shape, "globe") ? R * 0.8 : R * 0.25));
            stalk(node, centre, 0.04);
            const double spin = leafRand() * 6.0;
            for (int i = 0; static_cast<double>(i) < n; i++) {
                const double t = (i + 0.5) / n;
                const double aa = spin + i * turn;
                const math::Vec3 ring =
                    u.clone().multiplyScalar(std::cos(aa)).addScaledVector(v, std::sin(aa));
                math::Vec3 point = centre.clone();
                math::Vec3 normal = ring.clone();
                double patch;
                if (strIs(shape, "cone")) {
                    // Rows get shorter towards the tip, so share the cards by area.
                    const double y = 1.0 - std::pow(1.0 - t, 0.68);
                    const double r = R * (1.0 - 0.8 * y);
                    point.addScaledVector(ring, r * 0.6)
                        .addScaledVector(axis, 2.0 * R * depth * y * 0.88);
                    normal.addScaledVector(axis, 0.16 + 1.8 * std::pow(y, 6.0));
                    patch = R * (1.62 - 0.78 * y) * std::sqrt(10.0 / n);
                } else if (strIs(shape, "flat")) {
                    const double r = std::sqrt(t);
                    point.addScaledVector(ring, R * 0.76 * r)
                        .addScaledVector(axis, R * depth * (1.0 - r * r));
                    normal.multiplyScalar(0.8 * r * r).add(axis);
                    patch = R * 1.05 * std::sqrt(9.0 / n);
                } else {
                    const double y = 1.0 - t * (strIs(shape, "globe") ? 1.72 : 1.02);
                    const double r = std::sqrt(math::jsMax(0.0, 1.0 - y * y));
                    normal.multiplyScalar(r).addScaledVector(axis, y);
                    point.addScaledVector(ring, R * 0.78 * r)
                        .addScaledVector(axis, R * 0.78 * y * depth);
                    patch = R * (strIs(shape, "globe") ? 1.24 : 1.12) *
                            std::sqrt(11.0 / n);
                }
                normal.normalize();
                const double tint = tone * (0.93 + 0.12 * leafRand());
                facing(normal, point, patch, tint, tile, -0.2, aa);
            }
            const Opt raysOpt = s.opt("rays");
            if (raysOpt && *raysOpt != 0.0) {
                const double rays = *raysOpt;
                // Separate sterile florets in one plane around a lacecap.
                for (int i = 0; static_cast<double>(i) < rays; i++) {
                    const double aa = spin + (i * 2.0 * math::kPi) / rays;
                    const math::Vec3 ring =
                        u.clone().multiplyScalar(std::cos(aa)).addScaledVector(v, std::sin(aa));
                    const math::Vec3 normal =
                        axis.clone().addScaledVector(ring, 0.35).normalize();
                    const math::Vec3 centre2 = centre.clone()
                                                   .addScaledVector(ring, R * 1.18)
                                                   .addScaledVector(axis, R * 0.16);
                    facing(normal, centre2, R * 0.66, tone * 1.04, 3, 0.05, aa);
                }
            }
            return;
        }
        if (strIs(placeKind, "goblet")) {
            const math::Vec3 axis =
                up.clone().multiplyScalar(1.1).addScaledVector(out, 0.5).normalize();
            math::Vec3 u, v;
            acrossAxis(axis, u, v);
            const double rows = s.num("rows", 2.0);
            const double n = s.num("cards", 7.0);
            const math::Vec3 base = node.clone().addScaledVector(axis, lift);
            const double openVal = s.num("open", 0.9);
            for (int row = 0; static_cast<double>(row) < rows; row++) {
                for (int i = 0; static_cast<double>(i) < n; i++) {
                    const double aa = ((i + row * 0.5) * 2.0 * math::kPi) / n;
                    const math::Vec3 ring =
                        u.clone().multiplyScalar(std::cos(aa)).addScaledVector(v, std::sin(aa));
                    const double open = openVal * (1.0 - 0.42 * row / rows);
                    const math::Vec3 dir =
                        axis.clone().addScaledVector(ring, open).normalize();
                    const math::Vec3 side =
                        math::Vec3().crossVectors(axis, ring).normalize();
                    const math::Vec3 normal =
                        ring.clone().multiplyScalar(0.5).addScaledVector(up, 0.8).normalize();
                    bloomCard(base.clone().addScaledVector(ring, size * 0.06), dir,
                              side, size * (0.62 - 0.05 * row), w, tile,
                              tone * (1.0 - 0.08 * row), normal, 0.13, -0.2);
                }
            }
            if (hasSecond && !s.flag("dome")) {
                const double k = sec.num("scale", 0.6);
                crossed(base, axis, size * k, 0.5 * sec.num("stretch", 1.0), 3, tone,
                        2.0, 0.0);
                facing(axis, base.clone().addScaledVector(axis, size * k * 0.62),
                       size * k * 0.92, tone, 3, -0.3, 0.0);
            }
            if (s.flag("dome")) {
                // A raised cone of silky florets fills the bowl of a large protea.
                const double k = size * s.num("dome", 0.0);
                for (int i = 0; i < 6; i++) {
                    const math::Vec3 ring =
                        u.clone()
                            .multiplyScalar(std::cos(i * math::kPi / 3.0))
                            .addScaledVector(v, std::sin(i * math::kPi / 3.0));
                    const math::Vec3 normal =
                        ring.clone().addScaledVector(axis, 1.35).normalize();
                    const math::Vec3 dir =
                        axis.clone().addScaledVector(normal, -axis.dot(normal)).normalize();
                    const math::Vec3 side = math::Vec3().crossVectors(normal, dir);
                    const math::Vec3 normal2 = normal.clone()
                                                   .addScaledVector(up, 0.4)
                                                   .normalize();
                    bloomCard(base.clone()
                                  .addScaledVector(ring, k * 0.6)
                                  .addScaledVector(axis, k * 0.52),
                              dir, side, k * 0.8, 0.52, 3, tone, normal2, -0.24, 0.5);
                }
            }
            return;
        }
        if (strIs(placeKind, "fruit")) {
            for (int i = 0; static_cast<double>(i) < n1; i++) {
                const double hangVal = s.has("hang") ? s.num("hang", 0.0) : 0.7;
                math::Vec3 dir = up.clone()
                                     .multiplyScalar(-hangVal)
                                     .addScaledVector(out, 0.5);
                if (n1 > 1.0) dir.addScaledVector(radial(i * turn + leafRand()), 0.75);
                dir.normalize();
                const double tint = tone * (0.92 + 0.14 * leafRand());
                const double planes = s.num("planes", 2.0);
                const double spin = leafRand() * 3.0;
                crossed(node, dir, size, w, tile, tint, planes, spin);
            }
            return;
        }
    }

    void TreeGrow::shrubBloom(const Path& shoot,
                              int m,
                              const ShrubOrgans& organs,
                              std::vector<math::Vec3>& placed) {
        if (p.density == 0.0 || organs.none || !organs.valid) return;
        const math::Vec3 tip = shoot.back();
        const double h = p.height;
        const double unit =
            (h / profile.shrubs.height) * (p.leafSize / profile.shrubs.leafSize) /
            (strIs(p.species, "Bigleaf Hydrangea")
                 ? 1.85
                 : strIs(p.species, "King Protea") ? 1.42 : 1.0);
        const double exposed =
            std::hypot(tip.x / (p.spread * 1.15), tip.y,
                       tip.z / (p.spread * 1.15)) /
            h;
        const double reach = math::jsClamp01((exposed - 0.4) * 3.0);
        // Hold terminal heads clear of the last leaves.
        const double clear = h * p.leafSize * 0.156 * 0.42;
        const double shoots = profile.shrubs.branches * p.forks;
        const double turn = math::kPi * (3.0 - std::sqrt(5.0));
        const RecView flower{organs.style, ""};
        const RecView fruit{organs.style, "fruit."};
        for (int idx = 0; idx < 2; idx++) {
            if (idx == 0 && !organs.fruit) continue;
            if (idx == 1 && !organs.flower) continue;
            const RecView& s = idx == 0 ? fruit : flower;
            const int tile = idx == 0 ? 2 : (organs.both ? 3 : 2);
            const bool hasAlong = s.flag("along");
            const int from = hasAlong ? 0 : 2;
            if (m < from) continue;
            const double sitesVal = hasAlong ? s.num("along", 1.0) : 1.0;
            const bool even = s.flag("even");
            const double show = even ? 1.0 : reach;
            // Counts describe the whole native plant, before thinning inner shoots.
            const double chance =
                (s.num("count", 60.0) /
                 (shoots * (5.0 - from) * sitesVal * 0.42)) *
                show * (p.density / 1.15) *
                (strIs(p.variant, "sparse") ? 0.46 : 1.0) *
                (organs.both ? 0.6 : 1.0);
            for (int k = 0; static_cast<double>(k) < sitesVal; k++) {
                if (leafRand() >= chance) continue;
                const math::Vec3 node =
                    hasAlong ? at(shoot, 0.12 + (0.86 * (k + 0.7 * leafRand())) / sitesVal)
                             : at(shoot, s.num("seat", 1.0));
                // Fruit on a drooping shoot would otherwise lie on the ground.
                if (s.flag("clear") && node.y < s.num("clear", 0.0) * h) continue;
                // Large heads on one cane keep their distance instead of stacking up.
                if (s.flag("apart")) {
                    const double limit =
                        s.num("apart", 0.0) * s.num("cm", 0.0) * 0.0122 * unit;
                    bool blocked = false;
                    for (const math::Vec3& other : placed) {
                        if (node.distanceTo(other) < limit) {
                            blocked = true;
                            break;
                        }
                    }
                    if (blocked) continue;
                    placed.push_back(node);
                }
                math::Vec3 out(tip.x, 0.55 * math::jsMax(0.0, tip.y - 0.35 * h), tip.z);
                if (out.lengthSq() < 1e-8) out.set(0.3, 0.0, 1.0);
                out.normalize();
                if (s.flag("around")) {
                    // Sessile flowers face away from their own twig, on every side of it.
                    const math::Vec3 axis =
                        shoot.back().clone().sub(shoot.front()).normalize();
                    math::Vec3 u, v;
                    acrossAxis(axis, u, v);
                    const double aa = k * turn + 6.0 * leafRand();
                    out.copy(u).multiplyScalar(std::cos(aa)).addScaledVector(v, std::sin(aa));
                } else if (hasAlong) {
                    out.addScaledVector(radial(k * turn + 6.0 * leafRand()), 0.6).normalize();
                }
                arrangeShrub(s, node, out, unit, tile, clear, organs.both);
            }
        }
    }

    void TreeGrow::inflorescences(const Path& line,
                                  double count,
                                  double from,
                                  double to,
                                  const math::Vec3& cluster,
                                  const std::function<double(double)>* radiusAt,
                                  double share) {
        const Recipe& p = this->p;
        const Profile& profile = this->profile;
        if (!blossoms || !reproductive || cards || p.density == 0.0) return;
        count *= bloomRate * math::jsMin(1.4, p.density) * share;
        FlowerSpec flowerSpec = profile.flower;
        fillFlowerExtra(p.species, flowerSpec);
        const FlowerSpanResult span = flowerSpan(flowerSpec);
        const double half = span.width;
        const int heads = static_cast<int>(std::floor(count + flowerRng()));
        const math::Vec3 up(0.0, 1.0, 0.0);
        for (int i = 0; i < heads; i++) {
            const double t = math::jsMin(
                1.0, from + (to - from) * (1.0 - (i + 0.7 * flowerRng()) / heads));
            math::Vec3 start = at(line, t);
            const double a = flowerRng() * 2.0 * math::kPi;
            const math::Vec3 around = radial(a);
            if (radiusAt) start.addScaledVector(around, (*radiusAt)(t));
            math::Vec3 outward = start.clone().sub(cluster).setY(0.0);
            if (outward.lengthSq() < 1e-8) outward.copy(around);
            outward.normalize();
            math::Vec3 dir;
            const char* pose = profile.flower.pose ? profile.flower.pose : "";
            if (strIs(pose, "sun")) {
                dir.set(start.x - trunkPath.pts.back().x * 0.6, 0.0,
                        start.z - trunkPath.pts.back().z * 0.6)
                    .normalize()
                    .addScaledVector(up, 0.75)
                    .addScaledVector(around, 0.4);
            } else if (strIs(pose, "up")) {
                dir.copy(up).addScaledVector(around, 0.26).addScaledVector(outward, 0.12);
            } else if (strIs(pose, "down")) {
                dir.copy(up).negate().addScaledVector(around, 0.3);
            } else if (strIs(pose, "plumb")) {
                dir.copy(up).negate().addScaledVector(around, 0.05);
            } else if (strIs(pose, "hang")) {
                dir.copy(around)
                    .multiplyScalar(0.75)
                    .addScaledVector(outward, 0.4)
                    .addScaledVector(up, -0.75);
            } else if (strIs(pose, "droop")) {
                dir.copy(around)
                    .multiplyScalar(0.8)
                    .addScaledVector(outward, 0.35)
                    .addScaledVector(up, -0.35 + 0.5 * flowerRng());
            } else {
                dir.copy(outward)
                    .multiplyScalar(radiusAt ? 0.0 : 0.62)
                    .addScaledVector(around, radiusAt ? 1.0 : 0.62)
                    .addScaledVector(up, radiusAt ? 0.1 : 0.62);
            }
            dir.normalize();
            math::Vec3 side = radial(a + math::kPi / 2.0);
            side.addScaledVector(dir, -side.dot(dir)).normalize();
            const double size = scale * p.leafSize * profile.flower.size * bloomSize *
                                (0.86 + 0.28 * flowerRng());
            const int tiles = detail ? 1 : 2;
            for (int k = 0; k < tiles; k++) {
                const math::Vec3 tileSide =
                    k ? side.clone().applyAxisAngle(dir, math::kPi / 2.0) : side;
                blade(start, dir, tileSide, size, cluster,
                      detail ? 1.5 * (profile.flower.light != 0.0 ? profile.flower.light : 1.0)
                             : 1.5,
                      half, true, k);
            }
        }
    }

    void TreeGrow::setup() {
        Recipe& eff = stored;
        const Profile& profile = this->profile;
        /* specimen2(): habit and shrub-profile mutations applied before grow. */
        if (eff.habit == Habit::Sapling) {
            eff.height *= 0.63;
            eff.radius *= 0.38;
            eff.bend *= 0.48;
            eff.spread *= 0.68;
            eff.flare *= 0.4;
            eff.lift = jsMin(1.0, eff.lift + 0.16);
            eff.branches = jsMax(5.0, jsRound(eff.branches * 0.58));
            eff.forks = jsMax(3.0, eff.forks - 2.0);
            eff.leafSize *= 1.15;
        } else if (eff.habit == Habit::Old) {
            eff.radius *= 1.43;
            eff.spread *= 1.14;
            eff.bend *= 1.36;
            eff.twist *= 1.22;
            eff.flare *= 1.35;
            eff.density *= 0.78;
            eff.irregularity = jsMax(0.82, eff.irregularity);
        } else if (eff.habit == Habit::Windswept) {
            if (strIs(eff.species, "Monterey Cypress"))
                eff.coastalExposure = jsMin(1.0, eff.coastalExposure.value_or(0.0) * 1.18);
            else
                eff.lean += 0.23;
            eff.lift *= 0.68;
            eff.irregularity *= 1.3;
        }
        if (profile.shrubs.present) {
            if (strIs(eff.variant, "compact")) eff.height *= 0.79;
            if (strIs(eff.variant, "spreading")) eff.height *= 0.84;
            if (strIs(eff.species, "Bigleaf Hydrangea")) eff.leafSize *= 1.85;
            if (strIs(eff.species, "King Protea")) eff.leafSize *= 1.42;
        }
        if (eff.vigour != 0.0 && eff.vigour != 1.0) {
            eff.height *= eff.vigour;
            eff.radius *= eff.vigour;
            eff.leafSize /= std::sqrt(eff.vigour);
        }
        const Recipe& p = this->p;
        h = p.height;
        rows = p.detail == Detail::Closeup ? 3 : 2;
        rng = JsRandom(seed);
        leafRand = JsRandom(seed + 893u);
        surfaceNoise = NoiseSource(seed + 13u);
        barkRelief = makeBarkField(p, surfaceNoise);
        cards = profile.usesBranchCards && p.density > 0.0;
        bush = profile.shrubs.present;
        conifer = profile.spruce.present || profile.pine.present || profile.branchlet.present;
        nativeBoughs = conifer && (strIs(p.leafSource, "native") || strIs(p.leafSource, p.species));
        spruce = strIs(p.species, "Norway Spruce") || strIs(p.species, "Blue Spruce") ||
                 strIs(p.species, "Douglas Fir") || strIs(p.species, "Black Spruce") ||
                 strIs(p.species, "Siberian Fir") || strIs(p.species, "Mexican Weeping Pine");
        pine = p.shape == Shape::Pine;
        oak = strIs(p.species, "English Oak") || strIs(p.species, "Northern Red Oak");
        beech = strIs(p.species, "European Hornbeam") || strIs(p.species, "European Beech");
        tulip = strIs(p.species, "American Tulip Tree");
        aspen = strIs(p.species, "Quaking Aspen");
        umbrella = strIs(p.species, "Flat-top Acacia");
        bristle = strIs(p.species, "Great Basin Bristlecone Pine");
        swept = p.habit == Habit::Windswept;
        narrow = p.spread < 0.2;
        coast = strIs(p.species, "Monterey Cypress");
        if (coast) coastVec = radial((p.windAngle.value_or(0.0) * math::kPi) / 180.0);
        form = false;
        formArms = formHeight = formReach = formDrop = formBend = 0.0;
        formFill = formBasal = false;
        if (const PlantRecord* formRec = plantRecordFind("aussieForm", p.species)) {
            form = true;
            formArms = formRec->num("arms");
            formHeight = formRec->num("height");
            formReach = formRec->num("reach");
            formDrop = formRec->num("drop");
            formBend = formRec->num("bend");
            formFill = formRec->num("fill") != 0.0;
            formBasal = formRec->num("basal") != 0.0;
        }
        pineShoots = profile.pine.present;
        broadleaf = false;
        broadLower = 1.0;
        broadUpper = 1.0;
        broadFork = 0.0;
        broadTip = 0.0;
        crownForm = false;
        crownStem = 0.0;
        crownArch = 0.0;
        crownForkLift = 1.0;
        crownWidths[0] = crownWidths[1] = crownWidths[2] = crownWidths[3] =
            crownWidths[4] = 1.0;
        crownTiers = 0;
        crownDomed = crownSpire = crownPointed = crownFlat = false;
        crownRosette = crownTuft = crownLowerDrop = crownPlates = crownParasol = 0.0;
        crownBole = false;
        crownBoleWidths[0] = crownBoleWidths[1] = crownBoleWidths[2] =
            crownBoleWidths[3] = crownBoleWidths[4] = 1.0;
        crownCurtain = false;
        crownCurtainValue = crownFlatValue = crownDomeValue = 0.0;
        crownHasDome = false;
        crownForkStart = 0.0;
        crownHasForkStart = false;
        crownStems = 0;
        crownRopes = false;
        crownDraw = nullptr;
        crownHasBladeRows = false;
        crownBladeRows[0] = crownBladeRows[1] = 0.0;
        crownButtress = 0.0;
        crownHasButtress = false;
        crownSag = 0.0;
        const PlantRecord* crownRec = plantRecordFind("crown", p.species);
        if (crownRec != nullptr) {
            crownForm = true;
            crownStem = crownRec->num("stem");
            crownArch = crownRec->num("arch");
            crownForkLift = crownRec->num("forkLift", 1.0);
            crownWidths[0] = crownRec->num("widths0", 1.0);
            crownWidths[1] = crownRec->num("widths1", 1.0);
            crownWidths[2] = crownRec->num("widths2", 1.0);
            crownWidths[3] = crownRec->num("widths3", 1.0);
            crownWidths[4] = crownRec->num("widths4", 1.0);
            crownTiers =
                crownRec->has("tiers") ? static_cast<int>(crownRec->num("tiers")) : 0;
            crownDomed = crownRec->num("domed") != 0.0;
            crownSpire = crownRec->num("spire") != 0.0;
            crownPointed = crownRec->num("pointed") != 0.0;
            crownFlat = crownRec->num("flat") != 0.0;
            crownFlatValue = crownRec->num("flat");
            crownRosette = crownRec->num("rosette");
            crownTuft = crownRec->num("tuft");
            crownBole = crownRec->has("bole");
            crownBoleWidths[0] = crownRec->num("bole0", 1.0);
            crownBoleWidths[1] = crownRec->num("bole1", 1.0);
            crownBoleWidths[2] = crownRec->num("bole2", 1.0);
            crownBoleWidths[3] = crownRec->num("bole3", 1.0);
            crownBoleWidths[4] = crownRec->num("bole4", 1.0);
            crownLowerDrop = crownRec->num("lowerDrop");
            crownPlates = crownRec->num("plates");
            crownParasol = crownRec->num("parasol");
            crownCurtainValue = crownRec->num("curtain");
            crownCurtain = crownRec->has("curtain") && crownCurtainValue != 0.0;
            crownSag = crownRec->num("sag");
            crownStems =
                crownRec->has("stems") ? static_cast<int>(crownRec->num("stems")) : 0;
            crownRopes = crownRec->has("ropes");
            crownDraw = crownRec->str("draw");
            crownHasBladeRows = crownRec->has("bladeRows0");
            crownBladeRows[0] = crownRec->num("bladeRows0");
            crownBladeRows[1] = crownRec->num("bladeRows1");
            crownButtress = crownRec->num("buttress");
            crownHasButtress = crownRec->has("buttress");
            crownHasDome = crownRec->has("dome");
            crownDomeValue = crownRec->num("dome");
            crownHasForkStart = crownRec->has("forkStart");
            crownForkStart = crownRec->num("forkStart");
        }
        const PlantRecord* broadRec = plantRecordFind("broadleaf", p.species);
        if (broadRec != nullptr) {
            broadleaf = true;
            broadLower = broadRec->num("lower", 1.0);
            broadUpper = broadRec->num("upper", 1.0);
            broadFork = broadRec->num("fork");
            broadTip = broadRec->num("tip");
        }
        if (crownSpire) spruce = true;
        palm = strIs(p.species, "Coconut Palm") || strIs(p.species, "Date Palm") ||
               strIs(p.species, "California Fan Palm") || strIs(p.species, "Bismarck Palm");
        fanPalm = strIs(p.species, "California Fan Palm") || strIs(p.species, "Bismarck Palm");
        washingtonia = strIs(p.species, "California Fan Palm");
        windmill = strIs(p.species, "Windmill Palm");
        doum = strIs(p.species, "Doum Palm");
        desertDate = strIs(p.species, "Date Palm");
        traveller = strIs(p.species, "Traveller’s Tree");
        waxPalm = strIs(p.species, "Quindío Wax Palm");
        feather = strIs(p.species, "Coconut Palm") || strIs(p.species, "Date Palm");
        featherBole = false;
        quiver = strIs(p.species, "Quiver Tree");
        cabbage = strIs(p.species, "Cabbage Tree");
        joshua = cabbage || strIs(p.species, "Joshua Tree");
        puzzle = strIs(p.species, "Monkey Puzzle");
        dragon = strIs(p.species, "Dragon's Blood Tree") || crownRosette != 0.0;
        norfolk = strIs(p.species, "Norfolk Island Pine");
        parana = strIs(p.species, "Paraná Pine");
        tuft = crownTuft != 0.0;
        coconut = strIs(p.species, "Coconut Palm");
        date = strIs(p.species, "Canary Island Date Palm");
        silverFern = strIs(p.species, "Silver Tree Fern");
        fern = silverFern || strIs(p.species, "Tasmanian Tree Fern");
        royal = strIs(p.species, "Cuban Royal Palm");
        acai = strIs(p.species, "Açaí Palm");
        wine = strIs(p.species, "Chilean Wine Palm");
        seaGrape = strIs(p.species, "Sea Grape");
        ghaf = strIs(p.species, "Ghaf Tree");
        willow = ghaf || crownCurtain || strIs(p.species, "Weeping Willow");
        argan = strIs(p.species, "Argan Tree");
        apple = strIs(p.species, "Apple Tree");
        orange = strIs(p.species, "Sweet Orange");
        patula = strIs(p.species, "Mexican Weeping Pine");
        rhodo = strIs(p.species, "Himalayan Rhododendron");
        mountainBirch = strIs(p.species, "Mountain Birch");
        quadrijuga = strIs(p.species, "Polylepis") ||
                     (p.species && std::strncmp(p.species, "Polylepis ", 10) == 0);
        andean = strIs(p.species, "Andean Polylepis") || quadrijuga;
        snow = strIs(p.species, "Snow Gum");
        alder = strIs(p.species, "Black Alder");
        tualang = strIs(p.species, "Tualang");
        guanacaste = strIs(p.species, "Guanacaste");
        brazil = strIs(p.species, "Brazil Nut Tree");
        kauri = strIs(p.species, "Kauri");
        jack = strIs(p.species, "Jack Pine");
        loopRoot = strIs(p.species, "Loop-root Mangrove");
        lenga = strIs(p.species, "Lenga Beech");
        stilts = strIs(p.species, "Walking Palm") || strIs(p.species, "Iriartea deltoidea");
        grandidier = strIs(p.species, "Grandidier’s Baobab");
        pohutukawa = strIs(p.species, "Pōhutukawa");
        silverBirch = strIs(p.species, "Silver Birch");
        paperBirch = strIs(p.species, "Paper Birch");
        riverBirch = strIs(p.species, "River Birch");
        himalayan = strIs(p.species, "Himalayan Birch");
        birch = himalayan || paperBirch || riverBirch;
        palo = strIs(p.species, "Blue Palo Verde");
        silk = strIs(p.species, "Persian Silk Tree");
        fever = strIs(p.species, "Fever Tree");
        fig = strIs(p.species, "Moreton Bay Fig");
        cork = strIs(p.species, "Cork Oak");
        whitePine = strIs(p.species, "Eastern White Pine");
        blackPine = strIs(p.species, "Japanese Black Pine");
        deodar = strIs(p.species, "Deodar Cedar");
        floss = strIs(p.species, "Silk Floss Tree");
        marula = strIs(p.species, "Marula");
        stone = strIs(p.species, "Italian Stone Pine");
        mangrove = loopRoot || strIs(p.species, "Red Mangrove") ||
                   strIs(p.species, "Rhizophora racemosa");
        kapok = strIs(p.species, "Kapok");
        larch = strIs(p.species, "Tamarack") || strIs(p.species, "European Larch") ||
                strIs(p.species, "Japanese Larch");
        dawn = strIs(p.species, "Dawn Redwood");
        giant = strIs(p.species, "Giant Sequoia");
        rainbow = strIs(p.species, "Rainbow Eucalyptus");
        redbud = strIs(p.species, "Eastern Redbud");
        chain = strIs(p.species, "Golden Chain Tree");
        cedar = strIs(p.species, "Atlas Cedar");
        gum = snow || strIs(p.species, "American Sycamore") || strIs(p.species, "River Red Gum");
        baobab = strIs(p.species, "African Baobab");
        redwood = strIs(p.species, "Coast Redwood");
        ginkgo = strIs(p.species, "Ginkgo");
        olive = strIs(p.species, "Mediterranean Olive");
        banyan = strIs(p.species, "Indian Banyan");
        poinciana = strIs(p.species, "Royal Poinciana") || strIs(p.species, "Golden Trumpet Tree");
        bald = strIs(p.species, "Bald Cypress");
        babul = strIs(p.species, "Babul");
        jujube = strIs(p.species, "Ber Tree");
        hingot = strIs(p.species, "Hingot");
        greyMangrove = strIs(p.species, "Grey Mangrove") || strIs(p.species, "Black Mangrove");
        pillared = strIs(p.species, "Hippo Fig") && p.habit != Habit::Uprooted;
        yew = strIs(p.species, "English Yew");
        yellowwood = strIs(p.species, "Outeniqua Yellowwood");
        cypress = strIs(p.species, "Italian Cypress");
        layered = whitePine || blackPine || deodar || cedar || strIs(p.species, "Japanese Maple");
        swiss = strIs(p.species, "Swiss Stone Pine");
        corkOak = strIs(p.species, "Cork Oak");
        kauriHabit = strIs(p.species, "Kauri");
        grounded = !bush && !palm && !strIs(p.species, "Traveller’s Tree") &&
                   !strIs(p.species, "Cabbage Tree") && !strIs(p.species, "Joshua Tree") &&
                   !strIs(p.species, "Dragon's Blood Tree") && !strIs(p.species, "Quiver Tree") &&
                   !strIs(p.species, "Rhizophora racemosa") && !strIs(p.species, "Bald Cypress");
        native = strIs(p.species, "Serviceberry") || strIs(p.species, "Common Ninebark") ||
                 strIs(p.species, "American Elderberry") ||
                 strIs(p.species, "Black Chokeberry") || strIs(p.species, "Winterberry") ||
                 strIs(p.species, "Staghorn Sumac") || strIs(p.species, "Black Cherry");
        canes = native && p.shape == Shape::Bloom &&
                (bush || strIs(p.species, "Serviceberry") ||
                 strIs(p.species, "Staghorn Sumac"));
        sprig = conifer && p.arrangement == Arrangement::Native;
        blossoms = profile.hasFlower;
        organShape = blossoms ? Shape::None : profile.organShape;
        bloom = !blossoms && p.organ == Organ::Native && p.shape == Shape::Bloom;
        axillary = false;
        ulmo = false;
        flowerShape = !blossoms && (p.shape == Shape::Flame || p.shape == Shape::Magnolia ||
                                    p.shape == Shape::Floss);
        axillary = bloom && profileAxillary;
        organAtlas = mixedFlowers || plumes || bloom || flowerShape ||
                     (blossoms && profile.floweringShape);
        reproductive = true;
        extra = !blossoms && profile.customOrgan;
        fruit = !extra && (organShape == Shape::Apple || organShape == Shape::Citrus);
        plumes = !blossoms && p.organ == Organ::Native &&
                 (p.shape == Shape::Rhododendron || p.shape == Shape::Wattle ||
                  p.shape == Shape::Firebush || p.shape == Shape::Silk ||
                  p.shape == Shape::Brush);
        mixedFlowers = extra ||
                       (!blossoms && p.organ == Organ::Native &&
                        ((bush && p.shape == Shape::Bloom) || fruit ||
                         p.shape == Shape::Redbud || p.shape == Shape::Raceme));
        detail = profile.isTreeMesh;
        curvedFans = fanPalm && p.shape == Shape::Pleated;
        paddle = traveller && p.shape == Shape::Paddle && !cards;
        gumLeaves = false;
        gumFlowers = false;
        gumCrown = false;
        shedding = p.barkType == BarkType::Ribbon || p.barkType == BarkType::Spotted ||
                   p.barkType == BarkType::Smooth || p.barkType == BarkType::Satin ||
                   p.barkType == BarkType::Mottled || p.barkType == BarkType::Lace ||
                   p.barkType == BarkType::Scribbly;
        limited = p.leafLow > 0.0 || p.leafHigh < 1.0;
        blunt = false;
        drawnTrunk = false;
        sketchAxes = false;
        clipped = p.heightCap != 0.0 || p.widthCap != 0.0 || p.depthCap != 0.0;
        nativeSkin = false;
        relief = false;
        site = false;
        ends = false;
        fruiting = false;
        hasFruitSpec = treeFruitSpec(p, fruitSpec);
        fruiting = hasFruitSpec;
        cropTips = false;
        petals = false;
        cymes = false;
        uprooted = p.habit == Habit::Uprooted;
        pollarded = p.habit == Habit::Pollarded;
        pruned = p.habit == Habit::Pruned;
        sapling = p.habit == Habit::Sapling;
        oldHabit = p.habit == Habit::Old;
        windswept = p.habit == Habit::Windswept;
        deadHabit = p.habit == Habit::Dead;
        charred = p.habit == Habit::Charred;
        lightning = p.habit == Habit::Lightning;
        storm = p.habit == Habit::Storm;
        snowHabit = p.habit == Habit::Snow;
        moss = p.habit == Habit::Moss;
        winter = p.habit == Habit::Winter;
        dead = p.habit == Habit::Dead;
        natural = p.habit == Habit::Natural;
        cut = false;
        regrow = p.regrowthYears != 0.0;
        stubStart = false;
        stubs = false;
        sketch = false;
        rootSite = false;
        epiphytes = false;
        season = false;
        growth = false;
        development = false;
        dieback = false;
        deadStubs = false;
        branchSketch = false;
        farmFruit = false;
        legacyBranchCards = false;
        shader = false;
        phenology = false;
        prairieMesh = false;
        barkDevelopment = false;
        exposure = false;
        domed = crownDomed || blackPine || stone || bristle || yew || cedar || coast ||
                strIs(p.species, "Scots Pine") || strIs(p.species, "Jack Pine");
        spired = (nativeBoughs || crownPointed) && !bush && !drawnTrunk && !clipped &&
                 !domed && p.habit != Habit::Pollarded;
        const math::Color oldCol = math::Color::fromHex(p.bark);
        young = math::Color::fromHex(p.youngBark);
        young.r = jsMin(5.0, young.r / jsMax(0.025, oldCol.r));
        young.g = jsMin(5.0, young.g / jsMax(0.025, oldCol.g));
        young.b = jsMin(5.0, young.b / jsMax(0.025, oldCol.b));
        bands = p.barkType == BarkType::Paper || p.barkType == BarkType::Ringed;
        girdled = bands || p.barkType == BarkType::Satin || p.barkType == BarkType::Lenticel ||
                  p.barkType == BarkType::Scroll ||
                  strIs(p.species, "Cavanillesia platanifolia");
    }

    Path TreeGrow::limb(const math::Vec3& origin,
                        const math::Vec3& delta,
                        double radius,
                        int segments,
                        int sides,
                        int level,
                        double arch,
                        double endRatio,
                        bool ivory,
                        const std::function<void(const Path&)>* root,
                        const Path* guide,
                        const char* landing,
                        bool terminal) {
        if (terminal) level = 3;
        const double curve = p.curveRes != 0.0 ? p.curveRes : 1.0;
        const double ring = p.ringRes != 0.0 ? p.ringRes : 1.0;
        if (level == 1 && radius > 0.006 * h)
            sides = static_cast<int>(jsMax(static_cast<double>(sides), rows == 3 ? 32.0 : 16.0));
        if (level == 2 && rows == 3 && radius > 0.002 * h)
            sides = static_cast<int>(jsMax(static_cast<double>(sides), 16.0));
        sides = static_cast<int>(jsMax(3.0, jsRound(static_cast<double>(sides) * ring)));
        std::vector<math::Vec3> points;
        if (guide) points = guide->pts;
        else points.push_back(origin);
        const double rough = p.twist * (level == 0 ? 0.017 : 0.075);
        const double length = delta.length();
        const double phase = r() * math::kPi;
        const math::Vec3 up(0.0, 1.0, 0.0);
        const math::Vec3 forward(0.0, 0.0, 1.0);
        const math::Vec3 lateral = delta.clone().cross(up).normalize();
        const double pathSmooth = p.trunkSmooth != 0.0 ? p.trunkSmooth : 1.0;
        const double noiseAmt = (p.trunkNoise != 0.0 ? p.trunkNoise : 0.0) *
                                (level == 0 ? 1.0 : level == 1 ? 0.35 : 0.0);
        const double noiseScale = p.trunkNoiseScale != 0.0 ? p.trunkNoiseScale : 1.0;
        for (int i = 1; !guide && i <= segments; i++) {
            const double t = static_cast<double>(i) / static_cast<double>(segments);
            math::Vec3 pt = origin.clone().addScaledVector(delta, t);
            pt.y += length * arch * std::sin(t * math::kPi);
            pt.addScaledVector(lateral,
                               length * rough * (std::sin(5.0 * t + phase) - std::sin(phase)) * 0.65);
            if (level && i < segments && zigzag)
                pt.addScaledVector(lateral,
                                   length * rough * (i % 2 ? 1.0 : -1.0) *
                                       (level == 3 ? 0.68 : 1.2));
            if (!level) pt.addScaledVector(radial(phase + 6.0 * t), length * p.bend * 0.098 * t);
            const double f = (level ? 1.0 : p.bend) * length * rough * 0.32;
            const double rvx = r();
            const double rvy = r() * 0.6;
            const double rvz = r();
            pt.addScaledVector(math::Vec3(rvx, rvy, rvz), f);
            if (!level)
                pt.x += length * (std::sin(8.0 * t + phase) - std::sin(phase)) * 0.022 * p.bend;
            if (noiseAmt) {
                const double crook = length * noiseAmt * 0.085;
                const double u = t * noiseScale;
                pt.addScaledVector(radial(phase + 11.0 * u), crook * std::sin(7.0 * u + phase));
                pt.addScaledVector(lateral,
                                   crook * 0.72 *
                                       (std::sin(13.0 * u + phase * 1.7) - std::sin(phase * 1.7)));
                pt.y += crook * 0.28 * std::sin(9.0 * u + phase * 0.6);
            }
            if (form && !root && level < 3) {
                const double sway =
                    length * formBend * (level ? p.twist : p.bend) * std::sin(math::kPi * t);
                if (!level) pt.addScaledVector(radial(phase + 3.4 * t), sway * 0.057);
                else {
                    pt.addScaledVector(lateral,
                                       sway * (0.067 * std::sin(8.0 * t + phase) + 0.055));
                    pt.y += sway * 0.059 * std::cos(phase + 9.0 * t);
                }
            }
            if (coast && level <= 2) {
                const double curveC = length * p.coastalExposure.value_or(0.0) * std::sin(math::kPi * t);
                pt.addScaledVector(coastVec, -curveC * (level ? 0.072 : 0.113));
                if (level) {
                    pt.y += curveC * (0.074 * std::sin(t * 7.0 + phase) + 0.047 * std::cos(phase));
                    pt.addScaledVector(lateral, curveC * 0.066 * std::sin(t * 8.0 + phase));
                }
            }
            if (level == 3 && willow) pt.x += std::sin(t * 10.0 + phase) * length * 0.015;
            points.push_back(pt);
        }
        if (root) {
            Path path;
            path.pts = points;
            (*root)(path);
            return path;
        }
        if (!guide && level < 3 && pathSmooth > 0.0) {
            const std::vector<math::Vec3> previous = points;
            for (int i = 1; i < segments; i++) {
                math::Vec3 smoothed = previous[static_cast<size_t>(i)].clone()
                                          .multiplyScalar(0.48)
                                          .addScaledVector(previous[static_cast<size_t>(i) - 1u], 0.26)
                                          .addScaledVector(previous[static_cast<size_t>(i) + 1u], 0.26);
                if (pathSmooth >= 1.0) points[static_cast<size_t>(i)].copy(smoothed);
                else points[static_cast<size_t>(i)].copy(previous[static_cast<size_t>(i)]).lerp(smoothed, pathSmooth);
            }
        }
        if (!level) {
            if (bush) {
                segments = rows == 3 ? 16 : 8;
                sides = static_cast<int>(jsMax(3.0, jsRound((rows == 3 ? 28.0 : 16.0) * ring)));
            } else {
                segments *= rows == 3 ? 4 : 2;
                sides = static_cast<int>(jsMax(3.0, jsRound((rows == 3 ? 104.0 : 64.0) * ring)));
            }
            std::vector<math::Vec3> rings;
            if (pathSmooth >= 1.0) {
                rings = catmullRomPoints(points, segments);
            } else {
                const std::vector<math::Vec3> catmull = catmullRomPoints(points, segments);
                std::vector<math::Vec3> linear;
                double total = 0.0;
                std::vector<double> spans;
                for (size_t i = 1; i < points.size(); i++) {
                    const double d = points[i].distanceTo(points[i - 1u]);
                    spans.push_back(d);
                    total += d;
                }
                for (int i = 0; i <= segments; i++) {
                    const double target =
                        total * (static_cast<double>(i) / static_cast<double>(segments));
                    double walked = 0.0;
                    size_t s = 0;
                    while (s < spans.size() - 1u && walked + spans[s] < target) walked += spans[s++];
                    const double span = spans[s] != 0.0 ? spans[s] : 1e-6;
                    const double u = jsMin(1.0, jsMax(0.0, (target - walked) / span));
                    linear.push_back(points[s].clone().lerp(points[s + 1u], u));
                }
                if (pathSmooth <= 0.0) {
                    rings = linear;
                } else {
                    rings.resize(linear.size());
                    for (size_t i = 0; i < linear.size(); i++)
                        rings[i] = linear[i].clone().lerp(catmull[i], pathSmooth);
                }
            }
            points = rings;
        }
        const std::vector<math::Vec3> axisPoints = points;
        const double reach = cut && !level && !bush ? 1.0 : 1.0;
        const double finer = curve * (reach < 1.0 ? jsMin(1.0, jsMax(1.5 * reach, 1.0 / 3.0)) : 1.0);
        const int samples = finer == 1.0
                                ? segments
                                : static_cast<int>(jsMax(2.0, jsRound(static_cast<double>(segments) * finer)));
        if (samples != segments || reach < 1.0) {
            segments = samples;
            points.resize(static_cast<size_t>(samples) + 1u);
            for (int i = 0; i <= samples; i++)
                points[static_cast<size_t>(i)] = samplePath(axisPoints, (reach * i) / samples);
        }
        math::Vec3 axis(1.0, 0.0, 0.0);
        double distance = 0.0;
        const double circumference = 2.0 * math::kPi * radius;
        const double swell = 1.0;
        const double loops = jsMax(1.0, jsRound((circumference * swell) / (0.91 * p.barkScale)));
        const double tileHeight =
            p.barkType == BarkType::Ringed
                ? 2.8 * p.barkScale
                : jsMin(1.14 * p.barkScale, jsMax(0.15, circumference * 1.6));
        if (!level) {
            trunk.path = points;
            trunk.axisPoints = axisPoints;
            trunk.sides = static_cast<uint32_t>(sides);
            trunk.wood = &wood;
            trunk.loops = loops;
            trunk.tileHeight = tileHeight;
            trunk.plank = 0.0;
            trunk.reach = reach;
            parent = &trunk;
        }
        double attachment = 0.0;
        bool hasAttachment = false;
        if (level == 1 && !palm && !site) {
            const math::Vec3& o = origin;
            auto it = attachments.find(o.tag);
            if (it != attachments.end()) {
                attachment = it->second;
                hasAttachment = true;
            }
        }
        Junction join;
        const bool hasJoin = hasAttachment && junction(*parent, attachment, points, radius, join);
        const int extra = hasJoin ? join.extra : 0;
        const uint32_t start = wood.count;
        const int32_t id = static_cast<int32_t>(grids.size());
        if (hasJoin) {
            JoinInfo ji;
            ji.id = id;
            for (int k = 0; k < 7; k++) ji.focus[k] = join.focus[k];
            joins.push_back(ji);
        }
        const OriginLink* link = nullptr;
        auto oit = origins.find(origin.tag);
        if (oit != origins.end()) link = &oit->second;
        branches.push_back(static_cast<float>(link ? link->id : 0));
        branches.push_back(static_cast<float>(link ? link->t : 0.0));
        branches.push_back(static_cast<float>(extra));
        Path axisPath;
        axisPath.pts = axisPoints;
        axisPath.id = id;
        axisPath.tag = nextTag++;
        if (!axisPath.pts.empty()) {
            axisPath.pts.back().tag = nextTag++;
            origins[axisPath.pts.back().tag] = OriginLink{id, 1.0};
        }
        if (!level) trunk.axisPointsTag = axisPath.tag;
        grids.push_back(LodGrid{static_cast<uint32_t>(segments + extra),
                                static_cast<uint32_t>(sides),
                                static_cast<uint32_t>(level)});
        for (int j = 0; j < extra; j++) {
            for (int s = 0; s <= sides; s++) {
                const uint32_t a = wood.count;
                wood.vertex(origin, up, 0.0, 0.0, math::Color{0.0, 1.0, 0.0});
                if (s) wood.quad(a - 1u, a, a + static_cast<uint32_t>(sides) + 1u,
                                 a + static_cast<uint32_t>(sides));
            }
        }
        const double tipFloor =
            level ? jsMax(0.01, jsMin(0.5, p.tipRadius != 0.0 ? p.tipRadius : 0.027)) : 0.027;
        const bool knee = false;
        const bool swelling = !level && strIs(p.species, "Water Tupelo");
        const double plank =
            !level ? (kapok || fig || tualang ? 1.0
                     : crownHasButtress ? crownButtress
                                       : (swelling ? 0.0 : 0.0))
                   : 0.0;
        if (plank != 0.0) parent->plank = plank;
        const double lobes =
            palm ? 0.07
                 : (p.barkType == BarkType::Lace ? 0.17 : grounded ? 0.35 : 0.56) *
                       jsMax(0.0, 1.0 - 3.0 * plank);
        const double wander = 0.78 * jsMin(1.0, (1.35 * radius) / tileHeight);
        for (int i = 0; i <= segments; i++) {
            const double t = (reach * i) / segments;
            math::Vec3 dir = points[static_cast<size_t>(jsMin(i + 1, segments))].clone().sub(
                points[static_cast<size_t>(jsMax(0, i - 1))]);
            if (dir.lengthSq() < 1e-12) dir.set(0.0, 1.0, 0.0);
            else dir.normalize();
            if (i) distance += points[static_cast<size_t>(i)].distanceTo(points[static_cast<size_t>(i) - 1u]);
            if (std::fabs(axis.dot(dir)) > 0.98)
                axis.copy(guide && std::fabs(dir.y) > 0.9 ? forward : up);
            axis.addScaledVector(dir, -axis.dot(dir));
            if (axis.lengthSq() < 1e-12) axis.set(1.0, 0.0, 0.0);
            else axis.normalize();
            math::Vec3 other = dir.clone().cross(axis);
            if (other.lengthSq() < 1e-12) other.set(0.0, 0.0, 1.0);
            else other.normalize();
            const double collar = level && level < 3 ? 1.0 + 0.28 * std::exp(-t * 15.0) : 1.0;
            double rad = radius * collar *
                         (palm && !level
                              ? 0.93 - 0.29 * t + 0.13 * std::cos(t * 8.0) + 0.038 * std::sin(t * 80.0)
                              : tipFloor + (1.0 - tipFloor) *
                                                std::pow(1.0 - t, level ? 0.86 : oak ? 0.89 : 0.76));
            if (form && !level) rad = radius * boleRadius(formHeight, p.start, t);
            if (endRatio != 0.0) rad = radius * endRatio + rad * (1.0 - endRatio);
            if (knee) {
                const double shoulder = 0.48 + 0.17 * std::sin(phase);
                const double crown = jsMax(0.0, (t - 0.77) / 0.23);
                rad = radius *
                      (shoulder + (1.5 - shoulder) * std::pow(1.0 - t, 2.0) +
                       0.083 * std::sin(11.0 * t + phase)) *
                      std::sqrt(jsMax(0.035, 1.0 - crown * crown));
            }
            if (!level && strIs(p.species, "Coconut Palm"))
                rad = radius * (0.87 - 0.22 * t + 0.36 * std::pow(1.0 - t, 8.0) +
                                0.178 * std::pow(t, 9.0));
            if (!level && desertDate)
                rad = radius * (0.924 - 0.13 * t + 0.147 * std::pow(t, 8.0) +
                                0.18 * std::pow(1.0 - t, 8.0));
            if (!level && fanPalm && !windmill)
                rad = radius * (1.04 - 0.28 * t + 0.149 * std::pow(t, 7.0) +
                                0.18 * std::pow(1.0 - t, 8.0));
            if (!level && bristle) rad = radius * (1.0 - 0.79 * t - 0.18 * std::pow(t, 5.0));
            if (!level && crownBole) {
                const double tt = t * 4.0;
                const int bi = static_cast<int>(jsMin(std::floor(tt), 3.0));
                const double reachW =
                    crownBoleWidths[bi] +
                    (tt - static_cast<double>(bi)) *
                        (crownBoleWidths[bi + 1] - crownBoleWidths[bi]);
                rad = radius * reachW * (1.0 - 0.98 * std::pow(t, 16.0));
            }
            if (!level && yew) rad = radius * (1.11 - 0.95 * std::pow(t, 0.81));
            if (!level && baobab)
                rad = radius * (1.75 - 0.76 * t + 0.13 * std::sin(math::kPi * t * 1.9)) *
                      (1.0 - 0.98 * std::pow(t, 10.0));
            if (swelling) rad *= 1.0 + 0.85 * std::exp(-std::pow(t / 0.15, 1.6));
            if (landing && strIs(landing, "base")) rad *= 1.0 + 0.3 * std::exp(-t * 15.0);
            const double flare = level ? 0.0 : p.flare * (palm ? 0.6 : 1.0) * std::exp(-t * 20.0);
            const math::Color c;
            math::Vec3 n;
            math::Vec3 ring;
            (void)c;
            for (int s = 0; s <= sides; s++) {
                double a = (s * 2.0 * math::kPi) / sides;
                if (plank != 0.0 && t < 0.29) a = finColumn(a, t);
                const double ca = std::cos(a), sa = std::sin(a), swell5 = std::sin(5.0 * a + 3.0 * t);
                n.copy(axis).multiplyScalar(ca).addScaledVector(other, sa);
                const double fluting =
                    0.029 * std::sin(13.0 * a + 5.0 * t + phase) +
                    0.019 * std::sin(9.0 * a - 6.0 * t + phase);
                const double ripple =
                    level ? 0.0
                          : 0.012 * std::sin(23.0 * a + std::sin(9.0 * t + phase) * 2.0 +
                                             std::sin(41.0 * t)) +
                                0.007 * std::sin(29.0 * a + t * 25.0 + phase) +
                                0.003 * std::cos(a * 44.0 + 12.0 * t);
                double k = (!level && (olive || cork || bristle || andean || argan)
                               ? 0.16 * std::sin(6.0 * a + 12.0 * t) +
                                     0.083 * std::cos(4.0 * a - 7.0 * t)
                               : 0.0) +
                           (bands && !level ? 0.31 : 1.0) * (ripple + fluting) + 1.0 +
                           0.056 * swell5 + 0.035 * std::cos(3.0 * a - 2.0 * t) +
                           (flare != 0.0 ? flare * (1.0 + lobes * std::cos(9.0 * a + 2.0 * t)) : 0.0);
                if (plank != 0.0 && t < 0.29) {
                    double wave = 0.0, freach = 0.0;
                    finAt(a, t, phase, wave, freach);
                    const double ridge = plank * freach * std::pow(wave, 3.0 + 8.0 * plank);
                    k += ridge * (fig ? 2.6 : 1.6 + 2.25 * p.flare) *
                         std::pow(1.0 - t / 0.29, 2.6);
                }
                if (!level && (strIs(p.species, "Red Tingle") || strIs(p.species, "Yellow Tingle"))) {
                    const double ridge = std::pow(0.5 + 0.5 * std::cos(6.0 * a + 0.48 * std::sin(10.0 * t)), 3.0);
                    k += p.flare * (0.53 + ridge) * jsMax(0.0, 1.0 - t * 3.5) * jsMax(0.0, 1.0 - t * 3.5);
                }
                if (!level && (yew || coast || cypress))
                    k += (yew ? 0.149 : 0.064) *
                         std::sin(8.0 * a + 1.57 * t + 0.31 * std::sin(13.0 * t)) * (1.0 - 0.6 * t);
                if (landing && strIs(landing, "base"))
                    k += (0.24 * std::cos(3.0 * a + phase) + 0.15 * std::cos(5.0 * a - 2.0 * phase)) *
                         std::exp(-t * 9.0);
                const uint32_t b = wood.count;
                double u = (static_cast<double>(s) / sides) * loops + phase;
                double v = distance / tileHeight + phase;
                if (landing && strIs(landing, "down") && p.barkType == BarkType::Ringed)
                    v = 0.03 + distance / (tileHeight * 15.0);
                double reliefOffset = 0.0;
                double stain = 0.0;
                if (!level) {
                    const double drift =
                        surfaceNoise.noise(static_cast<double>(s) / sides, t, 5.0, 11.0) - 0.5;
                    u += 0.12 * drift + 0.14 * std::sin(9.0 * t + phase);
                    v += (girdled ? 0.055 : wander) * (0.16 * drift + 0.073 * std::cos(3.0 * a + 4.0 * t));
                    if (barkRelief) {
                        const BarkSample sample = barkRelief(u, v);
                        reliefOffset =
                            jsMin(0.019 * p.barkScale, rad * 0.065) * sample.relief *
                            (p.barkDevelopment != 0.0 ? p.barkDevelopment : 1.0);
                    }
                    stain = surfaceNoise.noise(static_cast<double>(s) / sides, t, 8.0, 6.0) - 0.5;
                }
                const double upper =
                    p.barkTransition < 1.0
                        ? smoothstep(points[static_cast<size_t>(i)].y / h + 0.062 * stain,
                                     p.barkTransition - 0.052, p.barkTransition + 0.074)
                        : 0.0;
                const double age = jsMax(upper, jsMin(1.0, (level + t) * 0.44) * p.twigSmooth);
                skin.resize(wood.count + 1u);
                skin[b] = static_cast<float>(age);
                reliefOffset *= 1.0 - age;
                const double split =
                    !level && p.habit == Habit::Lightning
                        ? jsMax(0.0,
                                1.0 - std::fabs(std::atan2(
                                                   std::sin(a + 1.27 + 0.28 * std::sin(t * 13.0) +
                                                             0.13 * std::sin(t * 59.0)),
                                                   std::cos(a + 1.27 + 0.28 * std::sin(t * 13.0) +
                                                             0.13 * std::sin(t * 59.0)))) /
                                          0.24)
                        : 0.0;
                ring.copy(points[static_cast<size_t>(i)])
                    .addScaledVector(n, (k - 0.42 * split) * rad + reliefOffset);
                if (!level && t < 0.29)
                    ring.y -= n.y * rad * (jsMax(0.0, k - 1.0) +
                                           jsMin(k, 1.0) * (1.0 - smoothstep(t, 0.0, 0.12)));
                if (grounded && !level && !i) ring.y = 0.0;
                else if (!(site && landing) && p.habit != Habit::Uprooted)
                    ring.y = jsMax(0.0, ring.y);
                const double clearance = ring.y;
                const double damp =
                    (crownBole ? 0.25 : 1.0) * p.weathering * jsMax(0.0, 1.0 - clearance / (h * 0.21));
                const double moss = damp ? damp * (0.6 + 0.4 * std::sin(a * 4.0 + phase + t * 15.0)) : 0.0;
                const double ao = (0.6 + 0.4 * jsMin(1.0, t * 7.0)) *
                                  (0.68 + 0.32 * jsMin(1.0, clearance / (0.06 * h)));
                const double tint = ao * (1.0 + stain * 0.49);
                math::Color cc;
                cc.setRGB(tint * (1.0 - 0.52 * moss), tint * (1.0 + 0.09 * moss),
                          tint * (1.0 - 0.45 * moss));
                if (landing && strIs(landing, "down") && p.barkType == BarkType::Ringed)
                    cc.multiply(math::Color{0.72, 0.56, 0.45});
                if (age > 0.0) {
                    const double share = upper > 0.001 ? 1.0 : 0.38;
                    cc.r *= 1.0 + (young.r - 1.0) * age * share;
                    cc.g *= 1.0 + (young.g - 1.0) * age * share;
                    cc.b *= 1.0 + (young.b - 1.0) * age * share;
                }
                if (split > 0.04) cc.setRGB(1.64, 1.24, 0.56).multiplyScalar(split > 0.76 ? 0.096 : 1.0);
                if (ivory) cc.setRGB(8.6, 9.1, 9.0).multiplyScalar(0.56 + 0.44 * t);
                if (p.habit == Habit::Charred)
                    cc.multiplyScalar(0.59 + 0.31 * std::cos(a * 8.0 + t * 7.0) +
                                      0.18 * std::sin(t * 93.0));
                if (royal && !level && t > 0.86) cc.multiply(math::Color{0.37, 0.73, 0.23});
                const double slope = 0.12 * swell5 + 0.1 * std::cos(13.0 * a + 5.0 * t + phase) +
                                     (flare != 0.0 ? flare * 0.39 * std::sin(9.0 * a + 2.0 * t) : 0.0);
                n.addScaledVector(axis, -slope * sa)
                    .addScaledVector(other, slope * ca)
                    .addScaledVector(dir, knee ? 0.12 + 2.5 * std::pow(t, 10.0)
                                               : level ? 0.05 : 0.065 + flare * 0.38)
                    .normalize();
                wood.vertex(ring, n, u, v, cc);
                if (i && s) {
                    const uint32_t a2 = b - static_cast<uint32_t>(sides) - 2u;
                    wood.quad(a2, a2 + 1u, b, b - 1u);
                }
            }
        }
        const bool open = !landing && !knee &&
                          (level ? tipFloor > 0.1 || (blunt && level < 3 && endRatio > 0.45)
                                 : p.habit == Habit::Pollarded && !palm && !bush);
        if (open || (level && (knee || tipFloor > 0.027))) {
            if (tipCaps.size() <= static_cast<size_t>(id))
                tipCaps.resize(static_cast<size_t>(id) + 1u, 0u);
            tipCaps[static_cast<size_t>(id)] = open ? 2u : 1u;
            const uint32_t rim = start + static_cast<uint32_t>(extra + segments) *
                                         static_cast<uint32_t>(sides + 1);
            math::Vec3 tipDir = points[static_cast<size_t>(segments)].clone().sub(
                points[static_cast<size_t>(jsMax(0, segments - 1))]);
            if (tipDir.lengthSq() < 1e-12) tipDir.set(0.0, 1.0, 0.0);
            else tipDir.normalize();
            math::Vec3 tipU = axis.clone().addScaledVector(tipDir, -axis.dot(tipDir));
            if (tipU.lengthSq() < 1e-12) {
                tipU.set(1.0, 0.0, 0.0).addScaledVector(tipDir, -tipDir.x);
                if (tipU.lengthSq() < 1e-12) tipU.set(0.0, 0.0, 1.0);
            }
            tipU.normalize();
            math::Vec3 tipV = tipDir.clone().cross(tipU);
            if (tipV.lengthSq() < 1e-12) tipV.set(0.0, 1.0, 0.0);
            else tipV.normalize();
            TipPending tp;
            tp.id = id;
            tp.rim = rim;
            tp.sides = static_cast<uint32_t>(sides);
            tp.tipDir = tipDir;
            tp.tipU = tipU;
            tp.tipV = tipV;
            tp.center = points[static_cast<size_t>(segments)];
            tp.phase = phase;
            tp.tileHeight = tileHeight;
            tp.cut = open ? (level ? "limb" : "trunk") : nullptr;
            tipPending.push_back(tp);
        }
        if (!level)
            skirtTrunk(*parent, radius, 0.91 * p.barkScale, tileHeight, joints,
                       tightBark(p.barkType));
        if (hasJoin) fitJunction(join, start, static_cast<uint32_t>(sides), points, tileHeight, joints);
        if (hasFruitSpec && !landing && !stubStart) {
            if (level >= 2) {
                FruitTip tip;
                tip.base = axisPoints.back();
                tip.branch = id;
                fruitTips.push_back(tip);
            } else {
                FruitLimb fl;
                fl.branch = id;
                fl.start = start + static_cast<uint32_t>(extra) *
                                      static_cast<uint32_t>(sides + 1);
                fl.sides = static_cast<uint32_t>(sides);
                fl.segments = static_cast<uint32_t>(segments);
                fl.path = points;
                fruitLimbs.push_back(std::move(fl));
            }
        }
        return axisPath;
    }

    void TreeGrow::setupFoliage() {
        const Recipe& p = this->p;
        const Profile& profile = this->profile;
        scale = h / 10.0;
        shootHeight = h;
        shootLeafSize = p.leafSize;
        shootDroop = p.droop;
        lateralHeight = h * responseLateral;
        profileWidth = profile.width.value_or(0.0);
        profileDense = profile.dense.value_or(1.0);
        profileLengthScale = profile.lengthScale.value_or(1.0);
        profileSplit = profile.split.value_or(0.3);
        profileFingers = profile.fingers.value_or(21.0);
        const PlantRecord* extraRec = plantRecordFind("profileExtra", p.species);
        const RecView extra{extraRec, ""};
        profileBloom = extra.num("bloom", 0.7);
        profileBloomScale = extra.num("bloomScale", 1.0);
        profileBloomScalePresent = extra.has("bloomScale");
        profileTurned = extra.has("turned") && extra.num("turned", 0.0) != 0.0;
        profileTurnedValue = extra.num("turned", 0.0);
        profileSunTile = extra.num("sunTile", 0.0);
        profileSunTilePresent = extra.has("sunTile");
        profileJuvenile = extra.flag("juvenile");
        profileYouth = extra.num("youth", 0.0);
        shrubStyleRec = plantRecordFind("shrubStyle", p.species);
        shrubHabitRec = plantRecordFind("shrubHabit", p.species);
        shrubProfileRec = plantRecordFind("shrubProfile", p.species);
        shrubLeafRec = plantRecordFind("shrubLeaf", p.species);
        profileTipSpray = extra.flag("tipSpray");
        profileTipSprayValue = 0.0;
        profileUpright = extra.num("upright", 0.0);
        zigzag = strIs(p.species, "Ber") || strIs(p.species, "Gugal") ||
                 RecView{shrubHabitRec, ""}.flag("zigzag");
        profileAxillaryKind = extra.str("axillary");
        profileAxillary = profileAxillaryKind != nullptr;
        axillary = bloom && profileAxillary;
        profileGumJuvenile = 0.0;
        profileGumJuvenilePresent = false;
        profileGumWax = false;
        profileGumWaxValue = 0.0;
        profileBrush = extra.flag("brush");
        profileSprig = extra.flag("sprig");
        profileTwigs = extra.num("twigs", 0.0);
        profileTwigsPresent = extra.has("twigs");
        profileBlunt = false;
        profileMarks = extra.str("marks");
        profileShape = nullptr;
        profileOakPresent = false;
        profileOakKind = nullptr;
        profilePalmKind = nullptr;
        profileFormKind = nullptr;
        profileBladeKind = nullptr;
        profilePetiole = profile.petiole.value_or(0.0);
        profilePetiolePresent = profile.petiole.has_value();
        profileBend = profile.bend.value_or(0.0);
        profileBendPresent = profile.bend.has_value();
        profileRibs = profile.ribs.value_or(8.0);
        profileRibsPresent = profile.ribs.has_value();
        profileTeeth = profile.teeth.value_or(0.0);
        profileTeethPresent = profile.teeth.has_value();
        profileTooth = profile.tooth.value_or(0.0);
        profileToothPresent = profile.tooth.has_value();
        profileLobes = profile.lobes.value_or(0.0);
        profileLobesPresent = profile.lobes.has_value();
        profileDepth = profile.depth.value_or(0.0);
        profileDepthPresent = profile.depth.has_value();
        profilePairs = profile.pairs.value_or(0.0);
        profilePairsPresent = profile.pairs.has_value();
        profilePinnae = profile.pinnae.value_or(0.0);
        profilePinnaePresent = profile.pinnae.has_value();
        profileRise = profile.rise.value_or(0.0);
        profileRisePresent = profile.rise.has_value();
        profileTuft = profile.tuft.value_or(0.0);
        profileTuftPresent = profile.tuft.has_value();
        profileRows = profile.rows.value_or(0.0);
        profileRowsPresent = profile.rows.has_value();
        profileRounded = profile.rounded.value_or(false);
        profileNeedled = profile.needled.value_or(false);
        profileScales = profile.scales.value_or(false);
        profileTerminal = profile.terminal.value_or(true);
        profileTerminalPresent = profile.terminal.has_value();
        profileThin = profile.thin.value_or(1.0);
        profileThinPresent = profile.thin.has_value();
        profileBurst = profile.spruce.present ? 0.0
                         : profile.pine.present ? (profile.pine.burst ? 1.0 : 0.0)
                         : profile.branchlet.burst ? 1.0 : 0.0;
        profileBurstPresent = profile.pine.present || profile.branchlet.present;
        profileWeep = profile.pine.present ? profile.pine.weep : profile.branchlet.weep;
        profileWeepPresent = profile.pine.present || profile.branchlet.present;
        profileSpruceScale = profile.spruce.scale;
        profileSprucePresent = profile.spruce.present;
        profilePineScale = profile.pine.scale;
        profilePinePresent = profile.pine.present;
        profileBranchletScale = profile.branchlet.scale;
        profileBranchletPresent = profile.branchlet.present;
        profileBranchletLayout = profile.branchlet.layout;
        profileBranchletSize = profile.branchlet.size;
        profileBranchletLength = profile.branchlet.length;
        profileBranchletWidth = profile.branchlet.width;
        profileBranchletAspect = profile.branchlet.aspect;
        profileBranchletForks = profile.branchlet.forks;
        width = profile.width.value_or(0.0);
        bladeScale = bush
                         ? (strIs(p.species, "Mānuka")
                                ? 2.6
                                : (strIs(p.species, "Common Heather") ||
                                   strIs(p.species, "Rosemary") || strIs(p.species, "Aak")
                                       ? 2.25
                                       : 1.56))
                         : 1.0;
        bladeRows = rows;
        if (crownHasBladeRows && rows >= 2 && rows - 2 < 2) {
            const double br = crownBladeRows[rows - 2];
            if (br > 0.0) bladeRows = static_cast<int>(br);
        }
        bladeCols = 2;
        sprayFraction = profileBrush ? 1.0
                                       : profileSprig ? 0.86
                                                      : profileTwigsPresent
                                                            ? 0.62
                                                            : jsMin(0.65, h / 45.0);
        sprayScale = 0.0;
        if (!cards && profileTwigs > 0.0 && p.leafForm == LeafForm::Native)
            sprayScale = profileTwigs;
        hasSprayRand = sprayScale != 0.0;
        hasOrganRand = false;
        hasFlowerRand = false;
        hasBareRand = false;
        organRng = JsRandom(seed + 4127u);
        flowerRng = JsRandom(seed + 7717u);
        bareRng = JsRandom(seed + 9973u);
        sprayRng = JsRandom(seed + 93133u);
        leafColor = math::Color::fromHex(p.leaf);
        tipColor = math::Color::fromHex(p.tips);
        leaves = 0;
        hasBlossoms = profile.hasFlower;
        coniferScale = profileSprucePresent ? profileSpruceScale
                                              : profilePinePresent ? profilePineScale
                                                                   : profileBranchletScale;
        coniferAspect = profileSprucePresent ? profile.spruce.aspect
                                               : profilePinePresent ? profile.pine.aspect
                                                                    : profileBranchletAspect;
        hasSprig = conifer && p.arrangement == Arrangement::Native;
        if (hasSprig) {
            shootLayoutInit(sprigLayout, p, profile, axis, across, leafRand);
        }
    }

    OriginLink TreeGrow::lastLink() const {
        OriginLink l;
        l.id = static_cast<int32_t>(grids.size()) - 1;
        l.t = 1.0;
        return l;
    }

    void TreeGrow::attachBlade(const math::Vec3& base) {
        OriginLink link;
        auto it = origins.find(base.tag);
        if (it != origins.end()) link = it->second;
        else link = lastLink();
        blades.push_back(static_cast<float>(link.id));
        blades.push_back(static_cast<float>(link.t));
    }

    void TreeGrow::blade(const math::Vec3& base,
                         math::Vec3 dir,
                         math::Vec3 side,
                         double size,
                         const math::Vec3& cluster,
                         double tint,
                         double w,
                         bool blossom,
                         int flowerTile) {
        const Recipe& p = this->p;
        if (flowerTile < 0) flowerTile = static_cast<int>(leaves % 2u);
        if (blossom && (!reproductive || (!hasBlossoms && p.organ != Organ::Native))) return;
        if (hasBareRand && !blossom && bareRng() < profile.flower.bare) {
            for (int i = 0; i < 3; i++) leafRand();
            return;
        }
        if (!blossom && profileJuvenile && profileYouth != 0.0) {
            dir.addScaledVector(math::Vec3(0.0, 1.0, 0.0), -profileYouth * 1.38).normalize();
            size *= 1.0 + 1.18 * profileYouth;
        }
        attachBlade(base);
        end.copy(base).addScaledVector(dir, size * 0.58);
        const bool twig = conifer && !blossom;
        if (twig) {
            shootNormal.crossVectors(side, dir).normalize();
            smoothNormal.copy(shootNormal)
                .multiplyScalar(0.43)
                .addScaledVector(math::Vec3(0.0, 1.0, 0.0), 0.77)
                .addScaledVector(dir, 0.29)
                .normalize();
            if (profileBurstPresent && profileBurst != 0.0) {
                fold.copy(end).sub(cluster).normalize();
                smoothNormal.multiplyScalar(0.45)
                    .addScaledVector(fold, 0.5)
                    .addScaledVector(math::Vec3(0.0, 1.0, 0.0), 0.3)
                    .normalize();
            }
        } else {
            smoothNormal.copy(end)
                .sub(cluster)
                .normalize()
                .addScaledVector(math::Vec3(0.0, 1.0, 0.0), 0.65)
                .addScaledVector(dir, 0.32)
                .normalize();
        }
        if (profileTurned && !blossom) {
            const double facing = (side.y * dir.z - side.z * dir.y) * base.x +
                                  (side.x * dir.y - side.y * dir.x) * base.z +
                                  (side.z * dir.x - side.x * dir.z) * 0.08 * h;
            const bool odd =
                std::fmod(static_cast<double>(leaves), profileTurnedValue) == 2.0;
            if ((facing < 0.0) != odd) side.negate();
        }
        const bool flowerRandOn = hasBlossoms && blossom;
        const bool organRandOn = axillary && blossom;
        auto bladeRand = [&]() -> double {
            if (flowerRandOn) return flowerRng();
            if (organRandOn) return organRng();
            return leafRand();
        };
        const double r1 = bladeRand();
        const double shade =
            (0.945 + (r1 * 2.0 - 1.0) * (twig ? 0.074 : 0.22)) * tint;
        const double r2 = bladeRand();
        const double ratio =
            (twig ? 0.25 + r2 * 0.23 : r2 * 0.63 + 0.06) * p.variation;
        color.copy(leafColor).lerp(tipColor, ratio);
        if (organAtlas) {
            color.setScalar(shade * (1.0 + (ratio - 0.3) * 0.45));
        } else {
            color.r = jsMin(4.2, color.r / jsMax(0.012, leafColor.r * 0.7 + tipColor.r * 0.3)) * shade;
            color.g = jsMin(4.2, color.g / jsMax(0.012, leafColor.g * 0.7 + tipColor.g * 0.3)) * shade;
            color.b = jsMin(4.2, color.b / jsMax(0.012, leafColor.b * 0.7 + tipColor.b * 0.3)) * shade;
        }
        if (bush && blossom && bloom) {
            color.g *= 1.04;
            color.b *= 1.14;
        }
        if (twig && !organAtlas) {
            const double mean = 0.2126 * color.r + 0.7152 * color.g + 0.0722 * color.b;
            color.r = mean + (color.r - mean) * 0.22;
            color.g = mean + (color.g - mean) * 0.22;
            color.b = mean + (color.b - mean) * 0.22;
        }
        const double roll = bladeRand();
        const double curl = (roll * 2.0 - 1.0) * 0.12 + 0.085;
        int variant = (mixedFlowers || plumes || axillary || hasBlossoms)
                          ? (blossom ? 2 + flowerTile : static_cast<int>(leaves % 2u))
                          : static_cast<int>(leaves % 4u);
        if (canes) variant = blossom ? 2 : static_cast<int>(leaves % 2u);
        if (bloom && !bush && !axillary && !canes) {
            const double chance = profileBloom;
            const double roll2 = profileBloomScalePresent ? organRng() : leafRand();
            const bool flower = reproductive && roll2 < chance;
            variant = (flower ? 2 : 0) + static_cast<int>(leaves % 2u);
            if (flower) {
                w = 0.52;
                size *= profileBloomScale;
            }
        }
        if (hasBlossoms && blossom) color.setScalar(tint * (0.94 + 0.12 * roll));
        if (p.organ == Organ::Native && flowerShape) {
            const bool flower = leafRand() <
                                (p.shape == Shape::Magnolia ? (tint > 1.03 ? 0.23 : 0.035)
                                                            : tint > 1.02 ? 0.67 : 0.16);
            variant = (flower ? 2 : 0) + static_cast<int>(leaves % 2u);
            if (flower) size *= p.shape == Shape::Magnolia ? 1.23 : 0.83;
        }
        if (!reproductive && (bloom || flowerShape)) variant %= 2;
        if (p.organ == Organ::None) variant %= 2;
        if (twig)
            variant = static_cast<int>(std::floor(
                roll * (extra || hasBlossoms || p.organ == Organ::None ? 2.0
                        : detail ? 3.0 : 4.0)));
        if (detail && variant == 3) variant = 2;
        const bool sprayCard =
            hasSprayRand && !blossom && leaves > 0 && sprayRng() < sprayFraction;
        if (hasSprayRand && !blossom) {
            variant = sprayCard ? 1 : 0;
            if (sprayCard) {
                size *= sprayScale;
                w = sprayWidth;
            }
        }
        if (profileSunTilePresent && !blossom && variant < 2) {
            const double sun = base.y / h +
                               0.7 * std::hypot(base.x, base.z) / (h * p.spread) +
                               0.3 * (roll - 0.5);
            variant = sun > profileSunTile ? 1 : 0;
        }
        const bool organTile =
            variant >= 2 && (hasBlossoms || (organAtlas && p.organ == Organ::Native));
        placements.add(base, dir, side, size * w * 2.0, size,
                       (blossom || organTile) ? 2 : twig ? 1 : 0);
        bladeGrid(base, dir, side, size, w, variant, twig, blossom, curl);
    }

    void TreeGrow::bladeGrid(const math::Vec3& base,
                             const math::Vec3& dir,
                             const math::Vec3& side,
                             double size,
                             double w,
                             int variant,
                             bool twig,
                             bool blossom,
                             double curl) {
        const Recipe& p = this->p;
        const uint32_t b = foliage.count;
        const math::Vec3& n = smoothNormal;
        for (int row = 0; row < bladeRows; row++) {
            for (int col = 0; col <= bladeCols; col++) {
                const double y = static_cast<double>(row) / static_cast<double>(bladeRows - 1);
                const double x = 2.0 * static_cast<double>(col) / static_cast<double>(bladeCols) - 1.0;
                pt.copy(base).addScaledVector(dir, size * y).addScaledVector(side, size * w * x);
                if (twig) {
                    const double lift =
                        w * y * (std::fabs(x) * (0.32 + p.leafFold + p.leafCup * y) +
                                 p.leafTwist * x);
                    pt.addScaledVector(shootNormal, size * (lift - p.leafCurl * y * y));
                } else if (!blossom) {
                    const double lift =
                        w * (p.leafFold * std::fabs(x) + p.leafCup * x * x * (0.5 + y) +
                             p.leafTwist * x * y) -
                        p.leafCurl * y * y;
                    pt.addScaledVector(n, lift * size);
                }
                if (!twig)
                    pt.y += size * (std::fabs(x) * w * (0.21 + 0.1 * y) - y * curl +
                                    std::sin(math::kPi * y) * (0.087 + curl * 0.22));
                fold.copy(n)
                    .addScaledVector(side,
                                     x * ((twig ? 0.29 : 0.41) + p.leafFold + p.leafCup * y) +
                                         p.leafTwist * y)
                    .addScaledVector(dir, (y - 0.5) * 0.38)
                    .normalize();
                foliage.vertex(pt, fold,
                               ((variant % 2) + 0.5 + x * 0.495) * 0.5,
                               (std::floor(variant / 2.0) + 0.005 + y * 0.99) * 0.5,
                               color);
            }
        }
        for (int r = 0; r < bladeRows - 1; r++) {
            for (int col = 0; col < bladeCols; col++) {
                const uint32_t i = b + static_cast<uint32_t>(r) *
                                           static_cast<uint32_t>(bladeCols + 1) +
                                           static_cast<uint32_t>(col);
                foliage.quad(i, i + 1u, i + static_cast<uint32_t>(bladeCols) + 2u,
                             i + static_cast<uint32_t>(bladeCols) + 1u);
            }
        }
        leaves++;
    }

    void TreeGrow::fanBlade(const math::Vec3& base,
                            math::Vec3 dir,
                            math::Vec3 side,
                            double size,
                            double shade,
                            bool dry) {
        const Recipe& p = this->p;
        attachBlade(base);
        placements.add(base, dir, side, (dry ? 0.98 : 1.52) * size, 0.87 * size, 0);
        const math::Vec3 normal = side.clone().cross(dir).normalize();
        const int variant = static_cast<int>(leaves % (detail ? 3u : 4u));
        const double tint = 1.0 + 0.22 * j() * p.variation;
        const int fanRows = rows == 3 ? 9 : 6;
        const int ribs = rows == 3 ? 96 : 48;
        for (int k = 0; k < fanRows; k++) {
            const double t = 2e-3 + 0.998 * k / (fanRows - 1);
            for (int i = 0; i <= ribs; i++) {
                const double a = 3.04 * (static_cast<double>(i) / ribs - 0.5);
                const double x = std::sin(a), y = std::cos(a);
                const double ridge = std::sin(a * (profileFingers + variant));
                const double fold = (detail ? 0.043 : 0.024) * ridge * ridge + 0.18 * x * x;
                const double split = profileSplit;
                const double flex =
                    std::pow(math::jsMax(0.0, (t - 1.0 + split) / split), 2.0);
                pt.copy(base)
                    .addScaledVector(dir, size * t * (0.11 + y * 0.76))
                    .addScaledVector(side, size * t * x * (dry ? 0.49 : 0.76))
                    .addScaledVector(normal, size * t * fold);
                pt.y -= size *
                        (t * t * (0.16 + p.droop * 0.28) +
                         flex * (washingtonia ? 0.167 : windmill ? 0.045 : 0.073) *
                             (1.0 + std::sin(19.0 * a + variant)));
                smoothNormal.copy(normal)
                    .addScaledVector(math::Vec3(0.0, 1.0, 0.0), 0.46 * t)
                    .addScaledVector(side,
                                     0.33 * x +
                                         0.36 * std::sin(a * 2.0 * (profileFingers + variant)))
                    .normalize();
                color.setScalar(shade * tint * (0.67 + t * 0.46));
                if (dry)
                    color.setRGB(1.32, 0.57, 0.42)
                        .multiplyScalar(tint * (0.55 + 0.32 * t));
                foliage.vertex(pt, smoothNormal,
                               (static_cast<double>(variant % 2) + 0.5 + 0.495 * t * x) * 0.5,
                               (std::floor(variant / 2.0) + 0.18 + 0.758 * t * y) * 0.5,
                               color);
                if (k && i) {
                    const uint32_t q = foliage.count - 1u;
                    foliage.quad(q - static_cast<uint32_t>(ribs) - 2u,
                                 q - static_cast<uint32_t>(ribs) - 1u, q, q - 1u);
                }
            }
        }
        leaves++;
    }

    void TreeGrow::spray(const Path& line,
                         const math::Vec3& cluster,
                         double tint,
                         double multiplier,
                         double start,
                         bool lateralBud,
                         double extent) {
        const Recipe& p = this->p;
        (void)lateralBud;
        if (cards) return;
        const int count = static_cast<int>(jsRound(
            (p.density / p.leafSpacing) * responseSpacing *
            (nativeBoughs && (giant || dawn)
                 ? 13.0
                 : (nativeBoughs && (larch || redwood || bald)) || spruce ? 9.0
                 : oak ? 19.0 : 17.0) *
            multiplier * profileDense * (1.0 + j() * 0.25)));
        const double phase = leafRand() * 6.28;
        const int group = p.arrangement == Arrangement::Opposite
                              ? 2
                              : p.arrangement == Arrangement::Whorled
                                    ? static_cast<int>(p.whorlSize)
                                    : 1;
        OriginLink link;
        link.id = line.id;
        link.t = 0.0;
        sprayBase.tag = nextTag++;
        origins[sprayBase.tag] = link;
        tangent.copy(line.back()).sub(line.front()).normalize();
        if (hasSprig) sprigLayout.start(line.pts, tangent, phase);
        else if (conifer) {
            shootU.crossVectors(tangent, std::fabs(tangent.y) > 0.95
                                            ? math::Vec3(0.0, 0.0, 1.0)
                                            : math::Vec3(0.0, 1.0, 0.0))
                .normalize();
            shootV.crossVectors(tangent, shootU);
        }
        const double localTint = tint * (1.0 + j() * (conifer ? 0.09 : 0.21));
        const double first = jsMax(
            start,
            profileTipSpray ? 0.86
                            : (hasSprig && profileBurst != 0.0) ? 0.5 - 0.35 * profileWeep
                                                                : gumLeaves ? 0.18 : 0.045);
        for (int i = 0; i < count; i++) {
            const double along =
                group == 1
                    ? i + leafRand()
                    : ((std::floor(static_cast<double>(i) / group) + 0.5) * count) /
                          std::ceil(static_cast<double>(count) / group);
            const double t = hasSprig && i == count - 1
                                 ? 1.0
                                 : first + ((1.0 - first) * along) / count;
            const double s = t * static_cast<double>(line.size() - 1u);
            const int k = static_cast<int>(
                jsMin(static_cast<double>(line.size() - 2u), std::floor(s)));
            link.t = t;
            origins[sprayBase.tag] = link;
            sprayBase.copy(line[static_cast<size_t>(k)])
                .lerp(line[static_cast<size_t>(k) + 1u], s - static_cast<double>(k));
            if (hasSprig) {
                const double size = sprigLayout.place(k, i, t) * extent;
                blade(sprayBase, axis, across, size, cluster,
                      localTint * (0.91 + 0.16 * t), width * coniferAspect);
                continue;
            }
            const double a =
                group > 1
                    ? phase + std::floor(static_cast<double>(i) / group) * math::kPi * 0.5 +
                          ((i % group) * 2.0 * math::kPi) / group
                    : (p.arrangement == Arrangement::Alternate ||
                       (p.arrangement == Arrangement::Native && (willow || gumLeaves))
                           ? i * math::kPi
                           : i * 2.39996) +
                          phase +
                          j() * (p.arrangement == Arrangement::Native ? 0.45 : 0.072);
            if (conifer) {
                axis.copy(tangent)
                    .multiplyScalar(0.6 + 0.23 * j() + 0.45 * t)
                    .addScaledVector(shootU, std::cos(a) * 0.8)
                    .addScaledVector(shootV, std::sin(a) * 0.8);
                axis.y -= p.droop * (1.0 - t * 0.54);
                axis.normalize();
                across.copy(shootU)
                    .multiplyScalar(-std::sin(a))
                    .addScaledVector(shootV, std::cos(a));
                across.addScaledVector(axis, -across.dot(axis))
                    .normalize()
                    .applyAxisAngle(axis, j() * 0.79);
                const double size = shootLength(p, coniferScale) * (1.0 + j() * 0.14);
                blade(sprayBase, axis, across, size, cluster, localTint,
                      width * coniferAspect);
                continue;
            }
            axis.set(std::cos(a), j() * 0.74 + 0.39 - p.droop, std::sin(a))
                .addScaledVector(tangent, willow ? 1.15 : 0.47)
                .addScaledVector(math::Vec3(0.0, 1.0, 0.0), profileUpright)
                .normalize();
            across.set(-std::sin(a), 0.0, std::cos(a)).applyAxisAngle(axis, j() * 0.97);
            const double size =
                (hasAdultGumLength ? adultGumLength : p.leafSize * scale) *
                profileLengthScale * bladeScale * (1.0 + j() * 0.31) *
                (spruce || pine ? 1.36 : 1.0);
            blade(sprayBase, axis, across, size, cluster, localTint, width);
            if (axillary && reproductive && i % group == 0 && t > 0.46) {
                const bool ulmo = strIs(profileAxillaryKind, "ulmo");
                const double chance = ulmo
                    ? math::jsMin(1.0,
                                  1.7 * std::hypot(sprayBase.x, sprayBase.z) /
                                          (h * p.spread) +
                                      math::jsMax(0.0, sprayBase.y / h - 0.75))
                    : 1.0;
                if (organRng() < p.organDensity * chance) {
                    math::Vec3 facing;
                    if (strIs(profileAxillaryKind, "longstalk")) {
                        facing.copy(axis).multiplyScalar(0.27)
                            .sub(math::Vec3(0.0, 1.0, 0.0))
                            .normalize();
                    } else if (ulmo) {
                        facing.copy(axis).multiplyScalar(0.5);
                        facing.add(math::Vec3(sprayBase.x, 0.0, sprayBase.z).normalize());
                        facing.addScaledVector(math::Vec3(0.0, 1.0, 0.0), 0.6);
                        facing.normalize();
                    } else {
                        facing.copy(axis)
                            .addScaledVector(tangent, 0.68)
                            .addScaledVector(math::Vec3(0.0, 1.0, 0.0), 0.34)
                            .normalize();
                    }
                    math::Vec3 side = across.clone();
                    side.addScaledVector(facing, -across.dot(facing)).normalize();
                    blade(sprayBase, facing, side,
                          size * p.organSize * (ulmo ? 1.3 : 1.0), cluster,
                          localTint * (ulmo ? 1.9 : 1.0), 0.5, true);
                }
            }
        }
    }

    void TreeGrow::scales(const Path& line, double tint) {
        const Recipe& p = this->p;
        if (cards) return;
        const int count = static_cast<int>(jsRound(
            p.density * responseSpacing * static_cast<double>(line.size() - 1u) *
            (puzzle ? 8.0 : 6.0)));
        const math::Vec3 up{0.0, 1.0, 0.0};
        for (int m = 0; m < count; m++) {
            const double t = (static_cast<double>(m) + leafRand()) / static_cast<double>(count);
            const math::Vec3 base = at(line, t);
            math::Vec3 dir = at(line, jsMin(1.0, t + 0.02));
            dir.sub(base);
            dir.normalize();
            math::Vec3 normal = dir.clone();
            if (std::fabs(dir.y) > 0.95) axis.set(1.0, 0.0, 0.0);
            normal.cross(std::fabs(dir.y) > 0.95 ? axis : up);
            normal.normalize();
            normal.applyAxisAngle(dir, static_cast<double>(m) * 2.4 +
                (puzzle ? 0.042 : 0.15) * j());
            math::Vec3 side = dir.clone();
            side.cross(normal);
            const double size = p.leafSize * scale * (1.06 + 0.2 * j());
            dir.addScaledVector(normal, 0.84);
            dir.normalize();
            blade(base, dir, side, size, line[0], tint, width);
        }
    }

    void TreeGrow::araucaria(int i, double offset) {
        const Recipe& p = this->p;
        const int tier = i / 5;
        const double tiers = std::ceil(p.branches / 5.0);
        const double t = (static_cast<double>(tier) + 0.48 +
                          r() * (parana ? 0.35 : 0.1)) / tiers;
        const double a = offset + static_cast<double>(i) * 2.0 * math::kPi / 5.0 +
                         static_cast<double>(tier) * 0.69 + r() * p.irregularity * 0.58;
        const math::Vec3 start = at(trunkPath, p.start + (0.995 - p.start) * t);
        const double span = h * p.spread *
            (parana ? 1.13 - 0.85 * t : std::pow(1.0 - t, 0.74)) * (1.0 + 0.09 * r());
        math::Vec3 step = radial(a);
        step.multiplyScalar(span);
        if (parana) {
            step.y = (h * (0.831 + t * 0.1) - start.y) * (0.52 + p.lift);
        } else {
            step.y = span * (p.lift - 0.34 + 0.11 * r());
        }
        if (swept) step.x += span * 0.45;
        const Path arm = limb(start, step,
            p.radius * (parana ? 0.32 : 0.19) * (1.0 - 0.64 * t),
            15, 8, 1, parana ? -0.132 : -0.067);
        const int forks = static_cast<int>(p.forks);
        for (int k = 0; k < forks; k++) {
            const double f = (static_cast<double>(k) + 0.72) / p.forks;
            const math::Vec3 origin = at(arm, parana ? 0.54 + 0.46 * f : f);
            for (double sign : {-1.0, 1.0}) {
                const double reach = parana
                    ? h * (0.04 + 0.092 * (1.0 - f))
                    : span * (0.31 - 0.21 * f) + h * 0.012;
                math::Vec3 delta = radial(a + sign *
                    (0.51 + 0.69 * (1.0 - f) + 0.12 * r()));
                delta.multiplyScalar(reach);
                if (parana) {
                    delta.y = h * (0.052 + t * 0.01 + 0.029 * r()) +
                              (arm.at(-1).y - origin.y) * 0.59;
                } else {
                    delta.y = reach * (0.13 - p.droop * 0.61 + 0.33 * r());
                }
                const bool terminalLine = cards && !sketchAxes && !parana;
                const Path line = limb(origin, delta,
                    p.radius * (parana ? 0.057 : 0.036), 5, 4,
                    terminalLine ? 3 : 2, parana ? -0.12 : 0.085,
                    0.0, false, nullptr, nullptr, nullptr, terminalLine);
                if (parana) {
                    for (double turn : {-1.0, 0.0, 1.0}) {
                        math::Vec3 twig = radial(a + sign * 0.86 + turn * 1.17 + r() * 0.32);
                        twig.multiplyScalar(h * (0.041 + 0.016 * r()));
                        twig.y = h * (0.025 + 0.015 * r());
                        const Path tip = limb(at(line, turn == 0.0 ? 1.0 : 0.7), twig,
                            p.radius * 0.022, 3, 3, 3, -0.095,
                            0.0, false, nullptr, nullptr, nullptr, true);
                        if (conifer) spray(tip, tip[0], 0.82 + 0.36 * f);
                        else scales(tip, 0.82 + 0.36 * f);
                    }
                } else {
                    spray(line, origin, 0.78 + 0.32 * f, 1.15 - 0.4 * t);
                }
            }
        }
    }

    void TreeGrow::montereyBranch(double angle, double u) {
        const Recipe& p = this->p;
        const double exposure = p.coastalExposure.value_or(0.0);
        const math::Vec3 baseVec = at(trunkPath, p.start + u * (0.97 - p.start));
        math::Vec3 heading = radial(angle);
        const double windward = math::jsMax(0.0, -heading.dot(coastVec));
        const double damage = exposure * windward * (1.15 - 0.4 * u);
        const double width = h * p.spread * (0.67 + 0.37 * exposure) * (1.0 - 0.68 * u);
        const double reach =
            width * (0.82 + p.irregularity * 0.28 * r()) * (1.0 - 0.58 * damage);
        math::Vec3 arm = heading.clone()
                             .multiplyScalar(reach)
                             .addScaledVector(coastVec,
                                              width * exposure * (0.44 - 0.32 * windward));
        const double crown =
            h * (0.54 + 0.41 * u - exposure * (0.045 + 0.16 * u) + 0.065 * r());
        arm.y = math::jsMax(0.04 * h,
                            (crown - baseVec.y) * (0.31 + 0.72 * p.lift) *
                                (1.0 - 0.54 * damage));
        const double radius = p.radius * (0.58 - 0.42 * u);
        const Path scaffold = limb(baseVec, arm, radius, 16, rows == 3 ? 26 : 16, 1,
                                   0.08 * r() - 0.085, 0.09);
        const int forks = static_cast<int>(p.forks);
        for (int f = 0; f < forks; f++) {
            const double t = (f + 0.52 + 0.32 * r()) / p.forks;
            const math::Vec3 start = at(scaffold, 0.36 + 0.63 * t);
            const double a = angle + (f % 2 ? 1.0 : -1.0) * (1.28 - 0.74 * t + 0.4 * r());
            math::Vec3 branch = radial(a);
            const double burn =
                damage + exposure * math::jsMax(0.0, -coastVec.dot(branch)) * 0.23;
            const double vigour =
                math::jsMax(0.0, math::jsMin(1.0, 1.3 - 1.58 * burn + 0.22 * r()));
            const double length =
                h * p.spread * (0.21 + 0.13 * r()) * (0.52 + 0.48 * vigour);
            branch.multiplyScalar(length).addScaledVector(coastVec, exposure * length * 0.74);
            branch.y = (crown - start.y + 0.05 * h * r()) * (0.38 + 0.57 * vigour);
            const Path forkPath =
                limb(start, branch, radius * (0.49 - t * 0.32), 8, 8, 2, 0.13 * r());
            const math::Vec3 cluster = at(forkPath, 0.75);
            const double tint = 0.72 + 0.36 * u + 0.18 * r();
            for (int k = 0; k < 9; k++) {
                const math::Vec3 anchor =
                    at(forkPath, 0.41 + (k + 0.55 + 0.3 * r()) * 0.065);
                math::Vec3 shoot = radial(a + 2.4 * k + r() * 0.49);
                const double span = h * (0.067 + 0.032 * r()) * (0.22 + 0.78 * vigour);
                shoot.multiplyScalar(span).addScaledVector(coastVec, span * exposure * 0.52);
                shoot.y = span * (0.55 + r() * 0.63 - 0.32 * exposure);
                const Path twig = limb(anchor, shoot, radius * 0.053, 4, 3, 3, 0.08,
                                       0.0, false, nullptr, nullptr, nullptr, true);
                spray(twig, cluster, tint, vigour * 1.14);
            }
        }
    }

    void TreeGrow::peelBark() {
        const Recipe& p = this->p;
        if (!peelingBark(p.barkType) || p.peelAmount == 0.0 || p.peelLift == 0.0 ||
            grids.empty() || grids[0].rows < 10u)
            return;
        if (strIs(p.species, "Red Snakebark Maple") || strIs(p.species, "Ant Tree"))
            return;
        const uint32_t segments = grids[0].rows;
        const uint32_t sides = grids[0].cols;
        const bool paper = p.barkType == BarkType::Scroll || p.barkType == BarkType::Paper;
        const bool shag = p.barkType == BarkType::Shaggy;
        const bool fibre = p.barkType == BarkType::Stringybark || p.barkType == BarkType::Fibrous;
        const bool hickory =
            shag && (strIs(p.species, "Shagbark Hickory") || strIs(p.species, "Shellbark Hickory"));
        const bool gum = false;
        const bool tatters = strIs(p.species, "K\xC5\x8Dtukutuku");
        const double barkDev = p.barkDevelopment != 0.0 ? p.barkDevelopment : 1.0;
        const int amount = static_cast<int>(math::jsRound(
            (hickory ? 1.0 : p.peelAmount) *
            (fibre ? 90.0 : tatters ? 150.0 : paper ? 46.0 : hickory ? 120.0 : 34.0) *
            (p.detail == Detail::Closeup ? 1.0 : 0.57) * barkDev));
        JsRandom prng(seed + 80731u);
        auto at = [&](int row, int side) -> uint32_t {
            return static_cast<uint32_t>(row) * (sides + 1u) + static_cast<uint32_t>(side);
        };
        const double reach = trunk.reach;
        for (int i = 0; i < amount; i++) {
            const double t = p.barkTransition < 1.0
                                 ? p.barkTransition * (gum ? 0.66 + 0.56 * prng()
                                                           : 0.5 + 0.54 * prng())
                                 : (hickory ? 0.03 : 0.12) + 0.6 * prng();
            const double place = math::jsMax(
                2.0, math::jsRound(t / reach * static_cast<double>(segments)));
            const int row = static_cast<int>(math::jsMin(
                static_cast<double>(segments - 1u), place));
            const int cols = paper ? 4 : fibre ? 1 : 3;
            const int side = static_cast<int>(
                std::floor(prng() * static_cast<double>(sides - static_cast<uint32_t>(cols))));
            const int rows = paper ? 9 : hickory ? 5 : 7;
            const double roll = tatters ? 0.35 + 2.4 * std::pow(prng(), 2.0)
                                : paper ? 0.9 + prng() * 1.9
                                : hickory ? 0.8
                                : shag ? 1.35
                                       : 0.47;
            const double len = math::jsMin(
                h * 0.21,
                math::jsMin(p.radius * (0.6 + prng()) *
                                (tatters ? 1.5 : paper ? 0.62 : hickory ? 0.95
                                     : shag ? 1.9 : fibre ? (gum ? 0.8 : 1.5) : 3.75),
                            h * t * 0.86));
            math::Vec3 axis;
            axis.fromArray(wood.pos.data(), 3u * at(row + 1, side))
                .sub(math::Vec3().fromArray(wood.pos.data(),
                                            3u * at(row - 1, side)))
                .normalize();
            const double fraction =
                tatters ? 0.2 + 0.45 * prng()
                        : (fibre ? (gum ? 0.6 : 0.19) : paper ? 0.89 : 0.66) *
                              (0.69 + 0.3 * prng());
            math::Color shade;
            shade.setRGB(1.16, 0.95, 0.73)
                .multiplyScalar((hickory ? 0.8 : 0.72) + prng() * 0.55);
            if (reach < 1.0 && place > static_cast<double>(row)) continue;
            grids.push_back(LodGrid{static_cast<uint32_t>(rows), static_cast<uint32_t>(cols), 4u});
            branches.push_back(0.0f);
            branches.push_back(static_cast<float>(row) / static_cast<float>(segments));
            branches.push_back(0.0f);
            for (int j = 0; j <= rows; j++) {
                const double q = static_cast<double>(j) / static_cast<double>(rows);
                for (int k = 0; k <= cols; k++) {
                    const uint32_t a = at(row, side);
                    const uint32_t b = a + static_cast<uint32_t>(k);
                    const double z =
                        q * (0.93 + 0.07 * std::sin(k * 5.3 + i));
                    const double angle = z * roll;
                    const double width =
                        fraction * (1.0 - z * (0.23 + 0.1 * std::sin(j * 4.0 + i)));
                    math::Vec3 normal;
                    normal.fromArray(wood.nor.data(), 3u * a)
                        .lerp(math::Vec3().fromArray(wood.nor.data(), 3u * b), width)
                        .normalize();
                    math::Vec3 point;
                    point.fromArray(wood.pos.data(), 3u * a)
                        .lerp(math::Vec3().fromArray(wood.pos.data(), 3u * b), width);
                    point.addScaledVector(axis, -len * std::sin(angle) / roll);
                    point.addScaledVector(
                        normal,
                        p.peelLift * len * (fibre ? 0.16 : 1.0) *
                            ((1.0 - std::cos(angle)) / roll * (shag && !hickory ? 0.45 : 1.0) +
                             0.09 * z + 0.042 * z * std::sin(math::kPi * k / cols)));
                    if (tatters) {
                        const math::Vec3 across = axis.clone().cross(normal);
                        point.addScaledVector(
                            across,
                            len * z * (0.1 * std::sin(5.0 * z + i) +
                                       0.16 * std::sin(i * 2.3) * z));
                        point.addScaledVector(
                            normal,
                            len * z * (0.09 * std::sin(7.0 * z + 1.7 * i) +
                                       0.1 * std::sin(i * 1.9 + 4.0 * z) *
                                           (static_cast<double>(k) / cols - 0.5)));
                        if (j == rows)
                            point.addScaledVector(
                                axis, len * 0.03 * std::sin(k * 2.6 + i));
                    }
                    if (p.habit != Habit::Uprooted)
                        point.y = math::jsMax(1e-3, point.y);
                    const double u =
                        static_cast<double>(wood.uv[2u * a]) +
                        width * (static_cast<double>(wood.uv[2u * b]) -
                                 static_cast<double>(wood.uv[2u * a]));
                    const double v =
                        static_cast<double>(wood.uv[2u * a + 1u]) -
                        len * z / p.barkScale;
                    const math::Vec3 n2 = normal.clone()
                                              .multiplyScalar(std::cos(angle))
                                              .addScaledVector(axis, std::sin(angle))
                                              .normalize();
                    wood.vertex(point, n2, u, v, shade);
                    const uint32_t cur = wood.count - 1u;
                    if (j && k)
                        wood.quad(cur - static_cast<uint32_t>(cols) - 2u, cur - 1u, cur,
                                  cur - static_cast<uint32_t>(cols) - 1u);
                }
            }
        }
    }

    void TreeGrow::run() {
        const Recipe& p = this->p;
        const Profile& profile = this->profile;
        const double h = this->h;
        auto r = [&]() { return rng() * 2.0 - 1.0; };
        const Opt caudexOpt = RecView{shrubProfileRec, ""}.opt("caudex");

        // ── stem height ───────────────────────────────────────────────────
        stemHeight = crownForm ? crownStem : 0.97;
        if (grandidier) stemHeight = 0.804;
        if (pohutukawa || silk || palo || fever) stemHeight = 0.68;
        if (palm) stemHeight = 0.55 + p.start * 0.31;
        if (waxPalm) stemHeight = 0.79 + 0.13 * p.start;
        if (traveller) stemHeight = 0.348;
        if (royal) stemHeight = 0.698 + 0.133 * p.start;
        if (date) stemHeight = 0.514 + 0.26 * p.start;
        if (washingtonia) stemHeight = 0.727 + 0.11 * p.start;
        if (yew) stemHeight = 0.689;
        if (silverFern) stemHeight = 0.72;
        if (mountainBirch || argan || seaGrape || andean) stemHeight = 0.61;
        if (rhodo || apple || orange || ghaf) stemHeight = 0.68;
        if (doum) stemHeight = 0.29 + 0.22 * p.start;
        if (quiver) stemHeight = 0.406;
        if (guanacaste || strIs(p.species, "Desert Ironwood")) stemHeight = 0.66;
        if (kauri || brazil || tualang) stemHeight = 0.84;
        if (cork || fig || marula) stemHeight = 0.67;
        if (floss || blackPine) stemHeight = 0.79;
        if (stone || kapok) stemHeight = 0.83;
        if (mangrove || redbud || chain) stemHeight = 0.74;
        if (joshua) stemHeight = 0.64;
        if (umbrella) stemHeight = 0.78;
        if (oak) stemHeight = 0.82;
        if (baobab || olive || banyan) stemHeight = 0.68;
        if (dragon) stemHeight = 0.53;
        if (poinciana) stemHeight = 0.76;
        if (coast) stemHeight = 0.9 - 0.29 * p.coastalExposure.value_or(0.0);
        if (bush) stemHeight = caudexOpt ? *caudexOpt : 0.028;
        if (form) stemHeight = formHeight;
        if (!palm && p.habit == Habit::Pollarded) stemHeight = 0.51;
        if (p.habit == Habit::Charred) stemHeight *= 0.85;
        leader.set(h * p.lean * (bush ? 0.14 : 1.0), h * stemHeight, h * p.leanZ);
        if (coast)
            leader.addScaledVector(coastVec, h * 0.24 * p.coastalExposure.value_or(0.0));
        const math::Vec3 baseVec(0.0, 0.0, 0.0);
        trunkPath = limb(baseVec, leader, p.radius, 36, 32, 0, 0.0,
                         pollarded ? 0.62
                                   : (bush && caudexOpt && *caudexOpt != 0.0 ? 0.42 : 0.0),
                         false, nullptr, nullptr, nullptr, false);

        // ── roots ─────────────────────────────────────────────────────────
        std::function<void(const Path&)> rootsFn = makeRoots();
        if (!rootsFn && (palm || mangrove || bald) && p.habit != Habit::Uprooted)
            rootsFn = [](const Path&) {};
        rootFocus = static_cast<bool>(rootsFn);
        const int rootCount = canes ? 0 : palm ? 5 : 9;
        for (int a = 0; a < rootCount; a++) {
            const double d = ((a + 0.16 * r()) * math::kPi * 2.0) / rootCount;
            const double anchor = 1.0;
            const math::Vec3 origin = at(trunkPath, 0.015 + 0.026 * rng());
            const math::Vec3 delta =
                radial(d)
                    .multiplyScalar(p.radius * anchor * (1.72 + p.flare + r() * 0.48))
                    .addScaledVector(math::Vec3(0.0, 1.0, 0.0),
                                     -p.radius * scale * 0.63);
            const double rad = p.radius * (0.24 + p.flare * 0.21);
            limb(origin, delta, rad, 8, 10, 1, -0.06, 0.0, false,
                 rootsFn ? &rootsFn : nullptr, nullptr, nullptr, false);
        }
        for (size_t i = 3; i < branches.size(); i += 3) branches[i] = -1.0f;

        std::vector<Path> leaders;
        leaders.push_back(trunkPath);
        std::vector<double> stemAngles;
        if (!drawnTrunk && crownStems > 1 && p.habit != Habit::Pollarded) {
            stemAngles.resize(static_cast<size_t>(crownStems));
            const double turn = r() * math::kPi;
            for (int k = 1; k < crownStems; k++) {
                const double heading =
                    turn + (static_cast<double>(k) * 2.0 * math::kPi) /
                               static_cast<double>(crownStems - 1) +
                    0.3 * r();
                math::Vec3 step = radial(heading);
                stemAngles[static_cast<size_t>(k)] = heading;
                step.multiplyScalar(h * p.spread * (0.4 + 0.24 * rng()));
                step.y = h * stemHeight * (0.68 + 0.27 * rng());
                step.x += h * p.lean;
                const math::Vec3 foot = at(trunkPath, 0.004);
                const OriginLink link = origins[foot.tag];
                math::Vec3 dirXZ = step.clone();
                dirXZ.setY(0.0);
                dirXZ.normalize();
                math::Vec3 root =
                    foot.clone().addScaledVector(dirXZ, p.radius * (1.6 + 2.6 * rng()));
                root.y = -0.01 * h;
                root.tag = nextTag++;
                origins[root.tag] = link;
                const Path stemPath =
                    limb(root, step, p.radius * (0.7 + 0.22 * rng()), 16, 12, 1, 0.1);
                leaders.push_back(stemPath);
            }
        }

        // ── tiers ────────────────────────────────────────────────────────
        hasTiers = nativeBoughs &&
                   (profile.spruce.present || spruce || larch || redwood || bald) &&
                   crownTiers == 0;
        if (hasTiers) branchTiers(p, seed, tiers);

        crownTop = spired ? trunkPath.pts.back().y : 0.0;
        taperDenom = crownPointed ? 0.5
                    : (profile.pine.present || narrow || deodar) ? 0.27 : 0.2;
        auto taperY = [&](double y) {
            return spired ? math::jsMin(1.0, 0.16 + (crownTop - y) / (taperDenom * h))
                          : 1.0;
        };

        tipSpray = profileTipSpray;
        shoots = giant || dawn ? 6.0
                 : spruce || larch ? 4.0
                 : willow ? 5.0
                 : oak ? 9.0
                 : 6.0;

        bloomRate = blossoms ? profile.flower.scale[0] : 0.0;
        bloomSize = blossoms ? profile.flower.scale[1] : 0.0;
        hasFlowerRand = blossoms;
        hasBareRand = blossoms && profile.flower.bare != 0.0 && reproductive;

        // ── dome / scaffold / offset ─────────────────────────────────────
        dome = (!palm && !bush && !swept && !coast)
                   ? ((seaGrape || ghaf) ? (ghaf ? 0.85 : 0.5) : domeStrength())
                   : 0.0;
        if (dome != 0.0) makeShell(trunkPath);
        hasBough = !drawnTrunk && form;
        if (hasBough) buildScaffold();
        offset = r() * math::kPi;

        // ── branch loop ──────────────────────────────────────────────────
        for (int i = 0; i < static_cast<int>(p.branches); i++) {
            const double u = (i + 0.5 + r() * 0.32) / p.branches;
            double a = hasTiers
                           ? tiers[static_cast<size_t>(i)].angle + offset + r() * 0.22
                           : static_cast<double>(i) * 2.39996 + offset + r() * 0.44;
            if (canes) {
                cane(i, a);
                continue;
            }
            BoughResult forkResult;
            bool hasFork = false;
            if (hasBough) {
                forkResult = boughAt(i, a);
                hasFork = true;
                a = forkResult.direction;
            }
            if (bush) {
                shrubStem(i, a);
                continue;
            }
            if (coast) {
                montereyBranch(a, u);
                continue;
            }
            if (parana) {
                araucaria(i, offset);
                continue;
            }
            if (traveller || tuft || quiver || norfolk || joshua ||
                puzzle || dragon || waxPalm || featherBole || canes)
                continue;
            if (fanPalm) {
                const Path& leader = leaders[static_cast<size_t>(i) % leaders.size()];
                const double rankSample = std::fmod(i * 0.754877666, 1.0);
                const double skirt = washingtonia ? 0.302 : windmill ? 0.129 : doum ? 0.217 : 0.0;
                const bool dry = u < skirt && p.habit != Habit::Pruned;
                const double rank = math::jsMax(0.0, (u - skirt) / (1.0 - skirt));
                const math::Vec3 start =
                    at(leader, (doum ? 0.91 : 0.951) + (doum ? 0.089 : 0.048) * u);
                const double tilt =
                    dry ? -1.35 + 0.65 * u / skirt + 0.087 * r()
                        : (doum ? -1.12 : -0.81) + (doum ? 2.61 : 2.19) * rank +
                              0.53 * (p.lift - 0.52) - 0.44 * (p.droop - 0.26) + 0.154 * r();
                math::Vec3 direction = radial(a)
                                           .multiplyScalar(std::cos(tilt))
                                           .addScaledVector(math::Vec3(0.0, 1.0, 0.0),
                                                            std::sin(tilt));
                const math::Vec3 stalk = direction.clone().multiplyScalar(
                    h * p.spread * (0.326 + 0.132 * rng()) * (doum ? 0.46 : 1.0));
                const Path frond = limb(start, stalk,
                                        p.radius * (doum ? 0.094 : 0.126), 9, 6, 1,
                                        dry ? -0.028 : 0.086, 0.44);
                const math::Vec3 tip = frond.pts.back();
                if (rankSample < p.density / 1.8) {
                    math::Vec3 side =
                        radial(a + math::kPi / 2.0).applyAxisAngle(direction, 0.65 * j());
                    math::Vec3 dir = direction.clone()
                                         .addScaledVector(math::Vec3(0.0, 1.0, 0.0),
                                                          dry ? -0.212
                                                              : 0.36 + 0.17 * rank -
                                                                    p.droop * 0.35)
                                         .normalize();
                    side.addScaledVector(dir, -side.dot(dir)).normalize();
                    const double size =
                        scale * p.leafSize * (doum ? 7.56 : 7.73) * (1.0 + 0.11 * j());
                    if (curvedFans)
                        fanBlade(tip, dir, side, size, 0.86 + rank * 0.32, dry);
                    else
                        blade(tip, dir, side, size, start, 0.84 + 0.31 * rank, width);
                }
                continue;
            }
            if (feather) {
                const math::Vec3 origin = at(trunkPath, 0.96 + 0.039 * u);
                featherFrond(origin, a, u);
                continue;
            }
            if (palm) {
                const double length =
                    h * p.spread * (1.04 - 0.49 * u) * (0.89 + 0.17 * r());
                const math::Vec3 origin =
                    at(leaders[static_cast<size_t>(i) % leaders.size()], 0.914 + 0.086 * u);
                math::Vec3 step = radial(a).multiplyScalar(length).addScaledVector(
                    math::Vec3(0.0, 1.0, 0.0),
                    lateralHeight * ((u - 0.54) * 0.44 + p.lift * 0.22 - p.droop * 0.16));
                const Path rachis =
                    limb(origin, step, p.radius * 0.24, 18, 7, 1, 0.18 + 0.18 * p.droop);
                const int pairs =
                    static_cast<int>(math::jsRound(p.density * (26.0 + 2.0 * p.forks)));
                for (int m = 0; m < pairs; m++) {
                    for (double sideSign : {-1.0, 1.0}) {
                        const double t = 0.105 + (0.891 * (m + leafRand())) / pairs;
                        const math::Vec3 base = at(rachis, t);
                        const math::Vec3 dir =
                            radial(a + sideSign * (1.22 - 0.88 * t))
                                .addScaledVector(math::Vec3(0.0, 1.0, 0.0),
                                                 0.26 - p.droop * (1.3 - t) + j() * 0.17)
                                .normalize();
                        const double len =
                            scale * p.leafSize *
                            (0.98 + 2.8 * std::pow(std::sin(t * math::kPi), 0.68)) *
                            (1.0 + j() * 0.16);
                        blade(base, dir,
                              radial(a).addScaledVector(math::Vec3(0.0, 1.0, 0.0), 0.16),
                              len, origin, 0.78 + 0.35 * u, width);
                    }
                }
                continue;
            }

            const double tier =
                hasTiers ? tiers[static_cast<size_t>(i)].t
                : crownTiers > 0
                      ? (std::floor(u * crownTiers) + 0.45 + 0.17 * r()) / crownTiers
                : kapok ? (std::floor(u * 4.0) + 0.4 + 0.15 * r()) / 4.0
                : layered ? (std::floor(u * 6.0) + 0.46 + r() * 0.14) / 6.0
                          : u;
            const double level =
                nativeBoughs ? u + (tier - u) * (hasTiers ? 0.2 : 0.26) : tier;
            const int leaderCount = static_cast<int>(leaders.size());
            const int stem = stemAngles.empty() ? -1 : i % leaderCount;
            const int order = static_cast<int>(std::floor(
                static_cast<double>(i) / static_cast<double>(leaderCount)));
            const bool highest = i + leaderCount >= p.branches;
            const bool last = stem >= 0 && highest;
            if (stem > 0) {
                a = stemAngles[static_cast<size_t>(stem)] +
                    (order % 2 ? -1.0 : 1.0) * (last ? 0.25 : 0.7) + 0.35 * r();
            }
            const double spread =
                std::fmod(static_cast<double>(stem) * 0.618034 +
                              static_cast<double>(order) * 0.38,
                          1.0);
            const double rung =
                stem < 0
                    ? 0.0
                    : (static_cast<double>(order) + spread) /
                          std::max(1.0, std::floor((p.branches - 1.0) /
                                                   static_cast<double>(leaderCount)));
            const double t =
                (last || (highest && andean))
                    ? 0.985
                : stem >= 0
                      ? std::max(p.start, 0.1) +
                            (0.88 - std::max(p.start, 0.1)) * rung
                : grandidier
                      ? 0.74 + 0.21 * p.start + u * (0.25 - 0.21 * p.start)
                : crownBole ? p.start + (0.986 - p.start) * (0.33 + 0.67 * level)
                            : p.start + (0.986 - p.start) * level;
            const math::Vec3 base =
                hasFork ? forkResult.base
                        : at(leaders[static_cast<size_t>(i) % leaders.size()], t);

            double prof;
            if (spruce)
                prof = std::pow(1.0 - u, 0.82);
            else
                prof = std::pow(1.0 - u, oak ? 0.3 : 0.47) *
                       (0.84 + 0.27 * std::sin(u * math::kPi));
            if (grandidier) prof = 1.0 - 0.57 * u;
            if (pohutukawa || palo || silk || fever) prof = 1.06 - 0.74 * u;
            if (brazil || tualang) prof = 1.07 - 0.76 * u;
            if (guanacaste) prof = 1.18 - 0.77 * u;
            if (bristle) prof = (0.69 + 0.33 * std::sin(math::kPi * u)) * (1.0 - 0.4 * u);
            if (swiss) prof = (0.87 + 0.26 * std::sin(math::kPi * u)) * std::pow(1.0 - u, 0.52);
            if (patula)
                prof = (0.88 + 0.22 * std::sin(math::kPi * u)) * std::pow(1.0 - u, 0.64) *
                       (0.88 + 0.17 * std::sin(37.0 * u));
            if (mountainBirch || andean || argan) prof = 1.1 - 0.71 * u;
            if (apple || rhodo)
                prof = (0.76 + 0.47 * std::sin(math::kPi * u)) * (1.0 - 0.44 * u);
            if (orange)
                prof = 0.43 + 0.69 * std::pow(std::sin(math::kPi * (0.062 + 0.934 * u)), 0.73);
            if (seaGrape || ghaf) prof = 1.16 - 0.76 * u;
            if (alder) prof = 0.68 * std::pow(1.0 - u, 0.48);
            if (jack) prof = std::pow(1.0 - u, 0.42);
            if (birch) prof = std::pow(1.0 - u, 0.52) * (0.57 + 0.28 * std::sin(math::kPi * u));
            if (silverBirch)
                prof = std::pow(1.0 - u, 0.47) * (0.68 + 0.45 * std::sin(math::kPi * u));
            if (tulip) prof = std::pow(1.0 - u, 0.43) * (0.64 + 0.43 * std::sin(math::kPi * u));
            if (oak) prof = std::pow(1.0 - u, 0.43) * (0.99 + 0.195 * std::sin(math::kPi * u));
            if (cypress)
                prof = (0.966 + 0.079 * std::sin(math::kPi * u)) * std::pow(1.0 - u, 0.31);
            if (yew)
                prof = (1.039 + 0.29 * std::sin(math::kPi * u)) *
                       std::pow(1.0 - u * u, 0.39);
            if (yellowwood) prof = 0.85 + 0.28 * std::sin(math::kPi * u) - 0.43 * u;
            if (kauri) prof = 0.91 + 0.23 * std::sin(math::kPi * u) - 0.56 * u;
            if (umbrella) prof = 1.0 - 0.47 * u;
            if (willow && !ghaf) prof = 1.0 - 0.58 * u;
            if (cedar) prof = std::pow(1.0 - u, 0.65);
            if (gum) prof = std::pow(1.0 - u, 0.31);
            if (baobab) prof = 0.86 - 0.54 * u;
            if (olive) prof = 0.9 - 0.55 * u;
            if (poinciana || banyan) prof = 1.0 - 0.74 * u;
            if (redwood)
                prof = std::pow(1.0 - u, 0.59) * (0.81 + 0.29 * std::sin(math::kPi * u));
            if (bald)
                prof = std::pow(1.0 - u, 0.58) * (0.79 + 0.33 * std::sin(math::kPi * u));
            if (ginkgo)
                prof = (0.65 + 0.41 * std::sin(math::kPi * u)) * std::pow(1.0 - u, 0.52);
            if (bald) prof = std::pow(1.0 - u, 0.7);
            if (strIs(p.species, "Sweetgum")) prof = std::pow(1.0 - u, 0.75);
            if (strIs(p.species, "Southern Magnolia"))
                prof = std::pow(1.0 - u, 0.5) * (0.99 + 0.15 * std::sin(math::kPi * u));
            if (fig || cork || marula || floss) prof = 1.06 - 0.68 * u;
            if (blackPine) prof = std::pow(1.0 - u, 0.29);
            if (whitePine) prof = std::pow(1.0 - u, 0.52);
            if (deodar) prof = std::pow(1.0 - u, 0.74);
            if (stone) prof = 1.04 - 0.71 * u;
            if (rainbow)
                prof = std::pow(1.0 - u, 0.39) * (0.89 + 0.28 * std::sin(math::kPi * u));
            if (aspen)
                prof = (0.88 + 0.55 * std::sin(math::kPi * u)) * std::pow(1.0 - u, 0.43);
            if (kapok) prof = 1.17 - 0.91 * tier;
            if (mangrove || redbud || chain) prof = 0.98 - 0.64 * u;
            if (larch)
                prof = std::pow(1.0 - u, strIs(p.species, "Tamarack") ? 0.79 : 0.67);
            if (beech)
                prof = 0.58 + 0.49 * std::sin(math::kPi * (u + 0.05)) - 0.39 * u;
            if (strIs(p.species, "Mango"))
                prof = (0.98 + 0.22 * std::sin(math::kPi * u)) * (1.0 - 0.57 * u);
            if (strIs(p.species, "Black Tupelo"))
                prof = std::pow(1.0 - u, 0.61) * (0.79 + 0.41 * std::sin(math::kPi * u));
            if (strIs(p.species, "Tawa"))
                prof = 0.37 + 0.67 * std::pow(std::sin(math::kPi * (0.1 + 0.89 * u)), 0.68);
            if (crownForm) prof = branchReach(u);
            if (strIs(p.species, "Black Cherry"))
                prof *= 0.94 + 0.32 * std::sin(3.0 * a + 7.0 * u);
            if (riverBirch) prof *= 0.76;
            if (broadleaf) prof *= broadLower + (broadUpper - broadLower) * u;

            double reach =
                hasFork ? forkResult.reach
                        : h * p.spread * prof *
                              (0.87 + (0.11 + 0.28 * p.irregularity) * r());
            const double tipScale = taperY(base.y);
            if (spired)
                reach = math::jsMin(reach, 0.006 * h + 0.5 * (crownTop - base.y));

            double rise;
            if (spruce || cedar)
                rise = h * (0.025 + (p.lift - 0.14) * 0.16 + 0.022 * r());
            else
                rise = (h - base.y) *
                       (p.lift * (0.71 + 0.27 * u) + 0.15 * u + 0.115 * r());
            if (grandidier)
                rise = (h * (0.88 + 0.053 * u) - base.y) * (0.7 + p.lift + 0.21 * r());
            if (pohutukawa || palo || fever)
                rise = (h - base.y) * (p.lift * (0.52 + 0.76 * u) + 0.15 * r());
            if (silk)
                rise = (h * (0.63 + u * 0.19) - base.y) * (0.51 + p.lift + 0.12 * r());
            if (kauri || brazil || tualang)
                rise = (h * (0.73 + 0.14 * u) - base.y) * (0.47 + p.lift) + h * r() * 0.05;
            if (guanacaste)
                rise = (h * (0.58 + 0.21 * u) - base.y) * (0.46 + p.lift + 0.1 * r());
            if (swiss || patula)
                rise = h * (0.042 + p.lift * 0.22 + 0.02 * r());
            if (bristle) rise *= 0.67 + 0.52 * r();
            if (orange || apple || argan || rhodo || seaGrape)
                rise = (h * (0.73 + 0.26 * u) - base.y) *
                       (0.26 + 0.5 * p.lift + 0.095 * r());
            if (orange) rise = h * (0.04 + 0.12 * u + 0.04 * r());
            if (ghaf)
                rise = (h * 0.9 - base.y) * (0.63 + p.lift * 0.53 + 0.09 * r());
            if (jack) rise *= 0.74 + 0.42 * r();
            if (oak) rise = (h - base.y) * (p.lift * (0.26 + 0.92 * u) + 0.1 * r());
            if (cypress) rise = h * (1.0 - u) * p.lift * 0.119;
            if (yew)
                rise = h * (0.19 + p.lift * 0.29 + 0.39 * u) * (1.0 - 0.92 * u);
            if (yellowwood)
                rise = (h * (0.671 + 0.26 * u) - base.y) * (p.lift + 0.31) + 0.037 * h * r();
            if (umbrella)
                rise = (h * 0.886 - base.y) * (0.96 + 0.1 * r()) * p.lift * 1.85;
            if (baobab || olive)
                rise = (h - base.y) * (p.lift * (0.51 + u * 0.78) + 0.2 * r());
            if (poinciana || banyan)
                rise = (h * ((banyan ? 0.44 : 0.62) + u * 0.29) - base.y) *
                       (0.47 + p.lift + 0.09 * r());
            if (redwood || bald)
                rise = h * (0.021 + (p.lift - 0.23) * 0.19 + 0.02 * r() +
                            0.038 * std::pow(u, 18.0));
            if (fig || marula || cork || floss)
                rise = (h - base.y) * (p.lift * (0.52 + 0.72 * u) + 0.17 * r());
            if (cork || olive || palo || argan)
                rise += (h - base.y) * (0.125 * (1.0 - u) + 0.068 * std::sin(a * 3.0));
            if (layered && (whitePine || blackPine || deodar))
                rise = h * (0.026 + 0.18 * (p.lift - 0.31) + 0.043 * r());
            if (stone) rise = (h * (0.77 + u * 0.15) - base.y) * (p.lift + 0.46);
            if (kapok)
                rise = h * (0.05 + 0.08 * tier + 0.21 * (p.lift - 0.53) + 0.04 * r());
            if (larch)
                rise = h * (0.021 + 0.17 * (p.lift - 0.25) + 0.024 * r() + 0.026 * u);
            if (dawn)
                rise = h * (0.034 + 0.16 * (p.lift - 0.4) + 0.041 * u + 0.012 * r());
            if (giant)
                rise = h * (0.007 + 0.17 * (p.lift - 0.34) + 0.097 * u + 0.014 * r());
            if (mangrove || redbud || chain)
                rise = (h - base.y) * (p.lift * (0.66 + 0.51 * u) + 0.13 * r());
            if (babul)
                rise = (h * (0.405 + 0.56 * u + r() * 0.043) - base.y) * (0.68 + p.lift);
            if (jujube || hingot)
                rise = (h * (0.34 + 0.6 * u + r() * 0.087) - base.y) * (0.57 + p.lift);
            if (strIs(p.species, "Andean Oak"))
                rise = (h * (0.186 + 0.72 * u + 0.058 * r()) - base.y) * (0.43 + p.lift);
            if (silverBirch)
                rise = (h - base.y) * (p.lift * (0.54 + 0.36 * u) + 0.145 * r());
            if (birch)
                rise = (h - base.y) * (p.lift * (0.39 + 0.35 * u) + 0.077 * r());
            if (aspen)
                rise = (h - base.y) * (0.38 * p.lift + 0.22 * u + 0.086 * r());
            if (ginkgo)
                rise = (h - base.y) * (0.41 * p.lift + 0.047 * r() + 0.29 * u);
            if (quadrijuga)
                rise = (h * (0.64 + 0.29 * u + 0.105 * r()) - base.y) * (0.47 + p.lift);
            if (crownLowerDrop)
                rise -= reach * crownLowerDrop * std::pow(1.0 - u, 2.0);
            if (dome != 0.0) rise *= 1.0 - 0.52 * dome * std::pow(1.0 - u, 1.4);
            if (hasFork) rise = forkResult.rise;
            if (spired) {
                const double room = crownTop - base.y;
                rise = math::jsMin(
                    math::jsMin(rise, 1.3 * room) +
                        (1.0 - tipScale) * reach * (deodar ? 0.2 : 0.7),
                    math::jsMax(rise * tipScale, 0.8 * room));
            }

            const double length = std::hypot(reach, rise * responseLateral);
            const double minFork =
                lateralHeight * (redwood || bald || larch ? 0.009 + 0.047 * (1.0 - u)
                                                         : 0.046);
            math::Vec3 d = radial(a)
                               .multiplyScalar(reach * (umbrella ? 0.96 : 0.77))
                               .addScaledVector(math::Vec3(0.0, 1.0, 0.0),
                                                rise * (umbrella ? 0.97 : 0.83));
            if (mountainBirch || (andean && !quadrijuga) || bristle || seaGrape)
                d.x += reach * (mountainBirch ? 0.48 : 0.3);
            if (snow || lenga) d.x += reach * (snow ? 0.43 : 0.58);
            if (swept || blackPine) d.x += reach * (blackPine ? 0.36 : 0.56);
            if (hasShell && !hasFork) {
                const double jitter =
                    last ? (stem != 0 ? 0.5 + 0.34 * spread : 0.9)
                         : stem > 0 ? 0.1 + 0.62 * rung
                         : stem != 0 ? u : 0.5 + 0.38 * rung;
                math::Vec3 lim =
                    shell.limb(a, jitter, reach / (h * p.spread * prof));
                lim.sub(base);
                d.lerp(lim, dome);
            }
            if (hasShell && !hasFork) {
                math::Vec3 world = d.clone().add(base);
                world = shell.trim(world, 1.0);
                d.copy(world.sub(base));
            }

            double radius;
            if (hasFork) {
                radius = p.radius * forkResult.radius;
            } else {
                radius = p.radius *
                         (grandidier || crownBole ? 0.46 - 0.2 * u : 0.48 - 0.405 * u) *
                         (spruce || redwood ? 0.44 : gum || oak ? 1.04 : 1.0);
            }

            double arch;
            if (hasFork)
                arch = formBend * (0.112 * r() + (formFill ? 0.073 : -0.026));
            else if (silverBirch)
                arch = 0.13 + 0.16 * (1.0 - u) * p.droop;
            else if (ginkgo)
                arch = -0.093 * (1.0 - u);
            else if (crownForm)
                arch = crownArch * (1.0 - 0.55 * u) + 0.027 * r();
            else if (stone || kapok || larch || patula)
                arch = -0.12;
            else if (chain)
                arch = 0.18;
            else if (spruce || redwood)
                arch = -0.09;
            else if (willow)
                arch = ghaf ? 0.145 : 0.24;
            else if (umbrella)
                arch = 0.11;
            else
                arch = (oak ? 0.094 - 0.123 * u : 0.0) - 0.012 + 0.087 * r();
            const Path main = limb(base, d, radius, 12, rows == 3 ? 24 : 16, 1, arch);

            if (bristle && (i % 4 == 0 || (i % 3 == 0 && u > 0.64))) {
                math::Vec3 prong = radial(a - 0.6).multiplyScalar(h * 0.089);
                prong.y = h * (0.12 + 0.08 * r());
                const double prongRad = math::jsMin(
                    radius * 0.38,
                    childOriginCap(taperRadius(radius, 0.68, 1, p.tipRadius)));
                const math::Vec3 origin = at(main, 0.68);
                limb(origin, prong, prongRad, 7, 6, 2, -0.07);
                continue;
            }

            if (highest && (andean || !stem)) {
                for (int k = andean ? 0 : 4; k < 9; k++) {
                    math::Vec3 step = radial(k * 2.4 + 0.5 * r()).multiplyScalar(
                        h * (0.045 + 0.02 * rng()));
                    step.y = h * (0.02 + 0.022 * rng());
                    const math::Vec3 origin = at(
                        leaders[static_cast<size_t>(i) % leaders.size()], 0.8 + 0.022 * k);
                    const Path twig = limb(origin, step, radius * 0.11, 3, 4, 3, 0.0,
                                           0.0, false, nullptr, nullptr, nullptr, true);
                    spray(twig, base, 1.0, 1.3);
                }
            }

            const int forks = static_cast<int>(p.forks);
            for (int f = 0; f < forks; f++) {
                const double v = (f + 0.6 + r() * 0.31) / forks;
                const double begin =
                    (andean || kauri || brazil || tualang || guanacaste || jack ||
                     stone || kapok || grandidier || silk || fever)
                        ? 0.61
                    : (umbrella || willow || baobab || poinciana || blackPine) ? 0.5
                    : (oak || gum || olive || banyan) ? 0.35
                                                     : 0.17;
                const double forkStart =
                    hasFork ? (formFill ? 0.19 : 0.43)
                    : strIs(p.species, "Black Cherry") ? 0.66
                    : strIs(p.species, "Sassafras") ? 0.57
                    : crownHasForkStart ? crownForkStart
                                        : begin;
                const double tAttach =
                    (andean && highest) ? 0.08 + 0.92 * v
                                        : forkStart + (1.0 - forkStart) * v;
                const math::Vec3 anchor = at(main, tAttach);
                const double phi =
                    a + (f % 2 == 0 ? -1.0 : 1.0) *
                            (nativeBoughs
                                 ? (f == static_cast<int>(p.forks) - 1
                                        ? r() * 0.12
                                        : 0.48 + (1.0 - v) * 0.82 + r() * 0.21)
                                 : 0.32 + (1.0 - v) * 1.19 + r() * 0.35);
                double extension;
                if (spruce)
                    extension = lateralHeight * (0.012 + 0.096 * (1.0 - u));
                else if (hasFork)
                    extension = math::jsMax(lateralHeight * 0.057,
                                            length * (0.26 + 0.15 * (1.0 - v)));
                else if (cypress)
                    extension = lateralHeight * (0.015 + 0.049 * (1.0 - u));
                else
                    extension = math::jsMax(minFork,
                                            length * (0.21 + 0.17 * (1.0 - v)));
                extension *= tipScale * (0.98 + 0.28 * r());
                if (spired && spruce && f == forks - 1)
                    extension = math::jsMin(extension, 0.5 * length);
                math::Vec3 forkDir = radial(phi).multiplyScalar(
                    extension * (spruce ? 1.0 : narrow ? 0.42 : yew ? 0.66 : 0.87));
                forkDir.y = extension * (spruce ? 0.1 + r() * 0.18
                                                : 0.47 + p.lift * 0.55 + r() * 0.52);
                if (crownForm) forkDir.y *= crownForkLift;
                if (broadleaf) forkDir.y *= broadFork + (1.0 - broadFork) * u * v;
                if (crownPlates != 0.0)
                    forkDir.y =
                        extension * (crownPlates * (0.5 + r()) + 0.9 * std::pow(u, 5.0));
                if (last && !stem) forkDir.y *= 0.5;
                if (dome != 0.0)
                    forkDir.y *= crownFlat ? 0.4 : 1.0 - 0.55 * dome * (1.0 - u);
                if (silverBirch) forkDir.y *= 0.89 - 0.81 * v * p.droop;
                if (aspen || birch) forkDir.y *= 0.69;
                if (mountainBirch) {
                    forkDir.x += extension * 0.32;
                    forkDir.y *= 0.57 + 0.36 * v;
                }
                if (ginkgo) forkDir.y *= 0.37 + 0.71 * v;
                if (yellowwood) forkDir.y *= 0.68 + 0.26 * v;
                if (yew)
                    forkDir.y = h * (0.714 - 0.344 * v + 0.242 * u + 0.045 * r()) -
                                anchor.y;
                if (nativeBoughs && spruce)
                    forkDir.y += extension *
                                 (0.26 * v - 0.26 + 0.24 * std::sin(8.0 * f + a * 1.43));
                if (oak)
                    forkDir.y = extension * (0.15 + 0.68 * u + 0.54 * r() * 0.95 +
                                             0.17 * std::sin(v * math::kPi));
                if (layered || redwood || bald || larch || swiss || patula)
                    forkDir.y *= 0.29;
                if (larch)
                    forkDir.y += extension * (0.15 * u - 0.24 * p.droop * (1.0 - v));
                if (giant)
                    forkDir.y += extension * (0.32 * v - 0.19 * (1.0 - u));
                if (silk)
                    forkDir.y = h * (0.72 + u * 0.18 + 0.031 * r()) - anchor.y;
                if (grandidier)
                    forkDir.y = h * (0.916 + 0.046 * u + 0.031 * r()) - anchor.y;
                if (kauri || brazil || tualang || guanacaste)
                    forkDir.y =
                        h * ((guanacaste ? 0.7 : 0.81) +
                             u * (guanacaste ? 0.19 : 0.115) + 0.05 * r()) -
                        anchor.y;
                if (kauri) forkDir.y += h * (0.136 * u - 0.119 * v - 0.024);
                if (stone)
                    forkDir.y = h * (0.83 + 0.13 * u + 0.032 * r()) - anchor.y;
                if (kapok) forkDir.y = h * (0.072 + 0.041 * r());
                if (poinciana || banyan)
                    forkDir.y =
                        h * ((banyan ? 0.57 : 0.69) + u * 0.23 + 0.037 * r()) - anchor.y;
                if (baobab) forkDir.y *= 1.37;
                if (umbrella) forkDir.y = h * (0.93 + 0.026 * r()) - anchor.y;
                if (willow) forkDir.y = extension * (0.33 + r() * 0.54);
                if (hasFork)
                    forkDir.y = extension *
                                (0.68 + 0.63 * p.lift + 0.65 * r() -
                                 forkResult.edge * (0.47 + 0.41 * v));
                if (swept) forkDir.x += extension * 0.64;
                if (spired && forkDir.y > 0)
                    forkDir.y *= 0.25 + 0.75 * tipScale;
                if (hasShell && !hasFork)
                    forkDir.clampLength(0.0, 1.25 * extension);
                if (hasShell && !hasFork) {
                    math::Vec3 world = anchor.clone().add(forkDir);
                    world = shell.trim(world, (seaGrape || stem >= 0) ? 0.84 : 0.95);
                    forkDir.copy(world.sub(anchor));
                }
                if (hasShell && crownParasol != 0.0)
                    forkDir.y = math::jsMax(forkDir.y, 0.15 * extension);
                const double forkWant = radius * (0.46 - 0.26 * v);
                const double forkRad = math::jsMin(
                    forkWant, childOriginCap(taperRadius(radius, tAttach, 1, p.tipRadius)));
                const double branchArch =
                    willow ? 0.23 : -0.047 + r() * 0.13;
                const Path branch = limb(anchor, forkDir, forkRad, 6, 7, 2, branchArch);
                const math::Vec3 cluster = at(branch, 0.59);
                const double light = 0.68 + 0.39 * rng() + 0.27 * u;
                if (spired && spruce && f >= forks - 2 &&
                    extension > 1.1 * shoots * shootLength(p, coniferScale)) {
                    const JsRandom savedRng = rng;
                    const JsRandom savedLeaf = leafRand;
                    rng = JsRandom(seed + 71993u * static_cast<uint32_t>(i + 1) +
                                   577u * static_cast<uint32_t>(f));
                    leafRand = JsRandom(seed + 72911u * static_cast<uint32_t>(i + 1) +
                                        577u * static_cast<uint32_t>(f));
                    spray(branch, cluster, light, 0.9, 0.04, false, 0.9 * tipScale);
                    rng = savedRng;
                    leafRand = savedLeaf;
                }
                for (int m = 0; m < static_cast<int>(shoots); m++) {
                    const double slot = m;
                    const double along = (slot + 0.88 + r() * 0.115) / shoots;
                    const double location =
                        (nativeBoughs && pineShoots)
                            ? (m == static_cast<int>(shoots) - 1
                                   ? 1.0
                                   : 0.38 * along +
                                         (0.62 * (std::floor(slot / 2.0) + 0.76)) /
                                             std::ceil(shoots / 2.0))
                            : along;
                    const double q = location;
                    const math::Vec3 origin = at(branch, q);
                    const double heading =
                        phi + (m % 2 ? -1.0 : 1.0) *
                                  (nativeBoughs
                                       ? (m == static_cast<int>(shoots) - 1
                                              ? r() * 0.12
                                              : 0.62 + 0.46 * (1.0 - q) + r() * 0.25)
                                       : 1.2 + r() * 0.95);
                    const double len =
                        (0.029 * lateralHeight + 0.28 * extension) *
                        (1.0 + 0.42 * r()) *
                        (spruce ? 0.18 + 0.69 * (1.0 - u)
                         : cypress ? 0.44
                         : redwood || bald || larch ? 0.21 + 0.71 * (1.0 - u)
                                                    : tipScale);
                    math::Vec3 step =
                        radial(heading).multiplyScalar(len * (narrow ? 0.56 : 1.0));
                    step.y = len * (0.48 + 0.8 * r() - p.droop * 1.8) *
                             (layered || umbrella ? 0.38 : 1.0);
                    if (nativeBoughs) {
                        step.y *= 0.73;
                        step.y += len * (0.21 * q - (pineShoots ? 0.0 : 0.19));
                    }
                    if (patula)
                        step.y = -h * p.droop * (0.026 + 0.134 * rng()) * (1.0 - 0.77 * u);
                    if (strIs(p.species, "Norway Spruce"))
                        step.y -= len * (0.77 - 0.61 * v);
                    if (deodar) step.y -= len * (0.36 + v * 0.47);
                    if (blackPine) step.x += len * 0.51;
                    if (tualang || guanacaste || grandidier || silk || stone || kapok)
                        step.y *= 0.47;
                    if (yew || kauri || yellowwood) step.y *= 0.44 + 0.37 * u;
                    if (cypress) {
                        step.multiplyScalar(0.52);
                        step.y += len * 0.435;
                    }
                    if (larch)
                        step.y = len * (0.31 - p.droop * (1.85 - 1.73 * v) + r() * 0.41);
                    if (silverBirch) {
                        step.multiplyScalar(0.68);
                        step.y = len * (0.39 * u + 0.47 * r() -
                                        p.droop * (0.46 + 2.48 * v * q));
                    }
                    if (paperBirch || himalayan)
                        step.y -= len * p.droop * 0.31 * v;
                    if (aspen) step.y -= len * 0.16;
                    if (mountainBirch) {
                        step.x += len * 0.38;
                        step.y += len * 0.47 * q;
                    }
                    if (broadleaf)
                        step.y += len * broadTip * (0.38 + 0.62 * v) * (1.0 - 0.63 * u);
                    if (crownPlates != 0.0)
                        step.y =
                            len * (crownPlates * (0.4 + 1.6 * r()) + 0.6 * std::pow(u, 5.0));
                    if (chain) step.y -= 0.3 * len;
                    if (bald || redwood) step.y -= len * (0.31 - 0.21 * q);
                    if (dawn)
                        step.y = len * (0.56 * q - 0.9 * p.droop + 0.17 * u + 0.68 * r());
                    if (giant) step.y += len * (0.48 * q - 0.55 * (1.0 - u));
                    if (oak) step.y += len * (u * 0.39 - 0.175);
                    if (swept) step.x += len * 0.64;
                    if (willow) {
                        step.y = -math::jsMin(
                            origin.y * 0.91,
                            h * p.droop * (0.17 + 0.4 * rng()) * (0.5 + 0.52 * q));
                        if (ghaf)
                            step.y *= 0.28;
                        else if (crownCurtain)
                            step.y *= crownCurtainValue;
                        step.x *= 0.48;
                        step.z *= 0.48;
                    }
                    if (hasShell && !hasFork && !willow) {
                        math::Vec3 world = step.clone().add(origin);
                        world = shell.trim(world, (seaGrape || stem >= 0) ? 0.88 : 1.0);
                        step.copy(world.sub(origin));
                    }
                    if (hasShell && crownParasol != 0.0)
                        step.y = math::jsMax(step.y, 0.0);
                    const double shootWant = math::jsMax(
                        conifer ? 0.009 * math::jsMin(1.0, h / 13.0)
                                : 0.0011 * scale,
                        radius * 0.061);
                    const double shootRad = math::jsMin(
                        shootWant, childOriginCap(taperRadius(forkRad, q, 2, p.tipRadius)));
                    const Path shoot = limb(
                        origin, step, shootRad, willow || silverBirch ? 8 : 3, 3, 3,
                        willow ? 0.024
                        : silverBirch ? 0.21
                        : nativeBoughs ? -0.055
                                       : 0.16,
                        conifer ? 0.49 : 0.0, false, nullptr, nullptr, nullptr, true);
                    const double parasol = crownParasol;
                    if (parasol != 0.0 && m < static_cast<int>(shoots) - 2) continue;
                    const bool trumpetParasol =
                        strIs(p.species, "Trumpet Tree") && p.shape == Shape::Maple &&
                        p.organ == Organ::Native;
                    if (parasol != 0.0 || trumpetParasol) {
                        const math::Vec3 point = shoot.pts.back();
                        const double phase = leafRand() * 2.0 * math::kPi;
                        const double count = math::jsRound(
                            (parasol != 0.0 ? parasol : 6.0) * p.density *
                            responseSpacing);
                        for (int n = 0; n < static_cast<int>(count); n++) {
                            const double aa = phase + 2.4 * n;
                            math::Vec3 axis = radial(aa).addScaledVector(
                                math::Vec3(0.0, 1.0, 0.0),
                                0.73 - 0.24 * n + j() * 0.18 - crownSag);
                            axis.normalize();
                            const math::Vec3 side = radial(aa + math::kPi / 2.0);
                            const double bs = scale * p.leafSize * (1.69 + 0.28 * j());
                            blade(point, axis, side, bs, cluster, light, width);
                        }
                    } else {
                        spray(shoot, cluster, light,
                              (tipSpray ? 0.59
                               : willow ? 1.86
                               : p.shape == Shape::Redbud ? 0.32
                                                          : 1.0) *
                                  (0.4 + 0.6 * tipScale),
                              0.0, false, tipScale);
                    }
                    if (blossoms)
                        inflorescences(shoot, profile.flower.per,
                                       profile.flower.hasAlong ? profile.flower.along[0] : 0.88,
                                       profile.flower.hasAlong ? profile.flower.along[1] : 1.0,
                                       cluster, nullptr);
                }
            }
        }

        // ── spired leader ────────────────────────────────────────────────
        if (spired) {
            const JsRandom savedRng = rng;
            const JsRandom savedLeaf = leafRand;
            rng = JsRandom(seed + 60493u);
            leafRand = JsRandom(seed + 61381u);
            const bool lax = deodar ||
                             (p.species &&
                              (std::strstr(p.species, "Hemlock") != nullptr ||
                               std::strstr(p.species, "Western Redcedar") != nullptr ||
                               std::strstr(p.species, "Alaska Yellow") != nullptr));
            const double nod = strIs(p.species, "Alaska Yellow Cedar") ? 0.95
                               : lax ? 0.42
                                     : 0.06;
            const char* layout = profile.branchlet.present
                                     ? profile.branchlet.layout
                                     : nullptr;
            const bool scaly =
                layout && (strIs(layout, "fan") || strIs(layout, "cypress") ||
                           strIs(layout, "trimerous") || strIs(layout, "awl") ||
                           strIs(layout, "sequoia") || strIs(layout, "lance"));
            const double size = h * (0.056 + 0.01 * rng()) * (scaly ? 0.7 : 1.0);
            math::Vec3 step = radial(rng() * 2.0 * math::kPi).multiplyScalar(size * nod);
            step.y = size;
            const Path line = limb(at(trunkPath, 0.97), step,
                                   math::jsMax(p.radius * 0.025, 0.004), lax ? 7 : 4, 4,
                                   3, nod * 0.4, 0.3, false, nullptr, nullptr, nullptr,
                                   true);
            spray(line, trunkPath.pts.back(), scaly ? 0.92 : 1.05,
                  scaly ? 1.3 : 1.1, 0.0, false, scaly ? 0.72 : 0.36);
            const double turn = rng() * 2.0 * math::kPi;
            for (int i = 0; i < 9; i++) {
                const double t = static_cast<double>(i) / 9.0;
                math::Vec3 twig = radial(turn + i * 2.39996)
                                      .multiplyScalar(size * (0.46 - 0.36 * t) *
                                                      (0.9 + 0.2 * rng()));
                twig.y = size * (lax ? -0.08 : 0.12);
                const math::Vec3 origin =
                    i < 3 ? at(trunkPath, 0.955 + 0.014 * i) : at(line, t - 0.3);
                const Path lateral =
                    limb(origin, twig, math::jsMax(p.radius * 0.012, 0.002), 3, 3, 3,
                         lax ? 0.12 : 0.0, 0.3, false, nullptr, nullptr, nullptr, true);
                spray(lateral, trunkPath.pts.back(), scaly ? 0.9 : 1.02, 0.55, 0.0,
                      false, scaly ? 0.85 - 0.3 * t : 0.42 - 0.18 * t);
            }
            rng = savedRng;
            leafRand = savedLeaf;
        }

        // ── blossoms at the apex ────────────────────────────────────────
        if (blossoms && profile.flower.apex != 0.0) {
            const double from = profile.flower.hasApexAt ? profile.flower.apexAt[0]
                                                         : 0.93;
            const double to = profile.flower.hasApexAt ? profile.flower.apexAt[1]
                                                       : 0.965;
            std::function<double(double)> radiusAt = [&](double tt) {
                return 0.8 * taperRadius(p.radius, tt, 0, p.tipRadius);
            };
            for (const Path& line : leaders)
                inflorescences(line, profile.flower.apex, from, to, line.pts.front(),
                               &radiusAt);
        }

        // ── canopy shading ──────────────────────────────────────────────
        canopyLeafScale = hasAdultGumLength ? adultGumLength / scale : p.leafSize;
        bladeStride = 3.0 * (bladeCols + 1) * bladeRows;
        const std::vector<float> vox = canopyDensity(
            foliage.pos, static_cast<size_t>(foliage.count) * 3u,
            static_cast<size_t>(bladeStride), h, canopyLeafScale * canopyLeafScale * 0.48);
        peelBark();
        /* Tip faces after every grid: planar UV / tip normals, side ring untouched. */
        for (const TipPending& tip : tipPending) {
            const uint32_t tipStart = wood.count;
            for (uint32_t s = 0; s <= tip.sides; s++) {
                const uint32_t src = tip.rim + s;
                const double px = static_cast<double>(wood.pos[3u * src]);
                const double py = static_cast<double>(wood.pos[3u * src + 1u]);
                const double pz = static_cast<double>(wood.pos[3u * src + 2u]);
                const double ox = px - tip.center.x;
                const double oy = py - tip.center.y;
                const double oz = pz - tip.center.z;
                const double uLocal =
                    ox * tip.tipU.x + oy * tip.tipU.y + oz * tip.tipU.z;
                const double vLocal =
                    ox * tip.tipV.x + oy * tip.tipV.y + oz * tip.tipV.z;
                math::Color tipFaceColor;
                tipFaceColor.setRGB(
                    static_cast<double>(wood.tint[3u * src]),
                    static_cast<double>(wood.tint[3u * src + 1u]),
                    static_cast<double>(wood.tint[3u * src + 2u]));
                wood.vertex(math::Vec3(px, py, pz), tip.tipDir,
                            tip.phase + uLocal / tip.tileHeight,
                            tip.phase + vLocal / tip.tileHeight, tipFaceColor);
                tipSources.push_back(src);
                skin.resize(wood.count + 1u);
                skin[wood.count - 1u] = src < skin.size() ? skin[src] : 0.0f;
            }
            for (uint32_t s = 1; s + 1u < tip.sides; s++)
                wood.tri(tipStart, tipStart + s, tipStart + s + 1u);
        }
        shadeCanopy(wood.pos, wood.tint, static_cast<size_t>(wood.count) * 3u, vox, h,
                    false);
        shadeCanopy(foliage.pos, foliage.tint,
                    static_cast<size_t>(foliage.count) * 3u, vox, h, false);
        if (hasFruitSpec)
            growFruit(foliage, p, profile, seed, fruitSpec, fruitTips, fruitLimbs, wood,
                      fruitClusters);
    }

    void generateTree(const Recipe& p,
                      const Profile& profile,
                      uint32_t seed,
                      std::span<const double> lodFactors,
                      Variant& out) {
        TreeGrow g{p, profile, seed};
        g.setup();
        g.setupFoliage();
        g.run();
        std::vector<float> leafFrames = g.placements.finish();
        LodModel model;
        model.wood = GridSource{g.wood.pos.data(), g.wood.nor.data(), g.wood.uv.data(),
                                g.wood.idx.data(), g.wood.count,
                                static_cast<uint32_t>(g.wood.idx.size()), false};
        model.woodGrids = &g.grids;
        model.woodRigLinks = &g.branches;
        model.tipCaps = &g.tipCaps;
        model.tipSources = &g.tipSources;
        model.rootSite = false;
        model.rootFocus = g.rootFocus;
        model.surfaceRoots = p.surfaceRoots != 0.0;
        model.branchSketch = false;
        model.branchSketchTrunk = false;
        model.strokes = nullptr;
        model.rock = false;
        model.polylepis = p.species && std::strncmp(p.species, "Polylepis", 9) == 0;
        model.crown = GridSource{g.foliage.pos.data(), g.foliage.nor.data(),
                                 g.foliage.uv.data(), g.foliage.idx.data(),
                                 g.foliage.count,
                                 static_cast<uint32_t>(g.foliage.idx.size()), g.conifer};
        model.crownGrids = nullptr;
        model.crownRigLinks = &g.blades;
        model.leafFrames = leafFrames.data();
        model.coniferShoots = g.conifer;
        model.anchorShoots =
            g.cards || g.waxPalm || g.feather || g.traveller || g.joshua ||
            g.dragon || g.quiver || g.puzzle || g.kauri || g.yellowwood ||
            g.quadrijuga || strIs(p.species, "Andean Oak") ||
            (g.shrubProfileRec != nullptr &&
             RecView{g.shrubProfileRec, ""}.flag("anchorShoots"));
        model.bladeStride = 0;
        model.bladeCols = 0;
        if (g.fruitClusters.present) {
            model.clusterGrids = &g.fruitClusters.grids;
            model.clusterMounts = &g.fruitClusters.mounts;
            model.bladeStride = static_cast<uint32_t>(g.bladeStride / 3.0);
        }
        model.pairedLeaflets = g.waxPalm || g.feather;
        model.branchCards = nullptr;
        model.shrub = profile.shrubs.present;
        model.rosettes = g.joshua || g.dragon || g.quiver;
        model.keepBlades = g.traveller || g.drawn;
        model.fruitClusters = 0;
        model.planes = false;
        model.planeCards = 0;
        model.patchMesh = false;
        model.nature = false;
        model.leaves = g.leaves;

        out.lods.clear();
        for (double factor : lodFactors) {
            const LodCounts counts = planGrids(model, factor);
            Lod lod;
            GridWriter bark(model.wood, counts.barkVertices, counts.barkTriangles, lod.bark,
                            false);
            GridWriter leaf(model.crown, counts.leafVertices, counts.leafTriangles, lod.leaf,
                            false);
            emitGrids(model, factor, bark, leaf);
            out.lods.push_back(std::move(lod));
        }
        generateTreeMaps(p, profile, seed, out);
        out.stats = MeshStats{};
    }

}  // namespace engine::proctree::detail
