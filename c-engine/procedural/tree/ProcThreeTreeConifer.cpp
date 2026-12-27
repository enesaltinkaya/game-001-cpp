#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        inline bool same(const char* a, const char* b) {
            return a != nullptr && b != nullptr && std::strcmp(a, b) == 0;
        }

        /* plants/countries/new-zealand/giants-models.js cordShoot(). */
        ConiferShoot cordShoot(const Recipe& p, const Profile& profile, uint32_t seed, int tile) {
            const BranchletProfile& kind = profile.branchlet;
            const double length = kind.length;
            const double size = kind.size;
            const double width = kind.width;
            const double forks = kind.forks;
            const double aspect = kind.aspect;
            JsRandom rand(seed + 9901u + 7297u * static_cast<uint32_t>(tile));
            auto jitter = [&]() { return 2.0 * rand() - 1.0; };
            const double span = profile.width.value_or(0.0) * aspect * length;

            ConiferShoot out;
            out.length = length;
            out.span = span;

            auto inside = [&](math::Vec3 v) {
                v.x = math::jsMax(-0.95 * span, math::jsMin(0.95 * span, v.x));
                v.y = math::jsMax(0.0, math::jsMin(0.98 * length, v.y));
                return v;
            };
            std::function<void(uint32_t, double, double, int)> cord;
            cord = [&](uint32_t aIdx, double angle, double reach, int order) {
                const double parts =
                    order == 0 ? forks + 1.0 : order == 1 ? 3.0 : 1.0;
                double heading = angle;
                uint32_t fromIdx = aIdx;
                for (int k = 0; k < static_cast<int>(parts); k++) {
                    const double run = (reach / parts) * (0.9 + 0.2 * rand());
                    const math::Vec3 a = out.at(fromIdx);
                    const math::Vec3 b = inside(math::Vec3{
                        a.x + run * std::sin(heading),
                        a.y + run * std::cos(heading),
                        a.z + run * (0.22 * jitter() - 0.06)});
                    math::Vec3 axis = b;
                    axis.sub(a);
                    const double longLen = axis.length();
                    if (longLen < 0.004) return;
                    axis.divideScalar(longLen);
                    const double radius =
                        0.0019 - 0.0003 * static_cast<double>(order);
                    const uint32_t bIdx = out.add(b);
                    out.stems.push_back(
                        {fromIdx, bIdx, radius, order > 0 || k > 0});
                    math::Vec3 flank{axis.y, -axis.x, 0.0};
                    flank.normalize();
                    math::Vec3 face;
                    face.crossVectors(flank, axis);
                    const double pairs = math::jsMax(
                        1.0, math::jsRound(longLen / (size * 1.25)));
                    if (order > 0 || k > 0) {
                        for (int i = 0;
                             i < static_cast<int>(pairs); i++) {
                            const double t =
                                (static_cast<double>(i) + 0.3) / pairs;
                            const math::Vec3 root = math::Vec3{a}.lerp(b, t);
                            const uint32_t rootIdx = out.add(root);
                            for (double s : {-1.0, 1.0}) {
                                const math::Vec3& sidev =
                                    (i % 2) != 0 ? face : flank;
                                math::Vec3 tip = root;
                                tip.addScaledVector(axis, size * 0.95);
                                tip.addScaledVector(sidev, s * size * 0.42);
                                math::Vec3 mid = root;
                                mid.lerp(tip, 0.5);
                                mid.addScaledVector(sidev, s * size * 0.14);
                                const uint32_t tipIdx = out.add(tip);
                                const uint32_t midIdx = out.add(mid);
                                const double light =
                                    0.32 +
                                    0.16 * static_cast<double>(order) +
                                    0.22 * rand();
                                out.needles.push_back(
                                    {rootIdx, tipIdx, midIdx, true, light,
                                     width, true});
                            }
                        }
                    }
                    fromIdx = bIdx;
                    if (order < 2 &&
                        static_cast<double>(k) < parts - 1.0) {
                        const double s =
                            ((k + tile) % 2) != 0 ? -1.0 : 1.0;
                        cord(bIdx,
                             heading + s * (0.52 + 0.14 * jitter()),
                             (reach - (reach / parts) *
                                           static_cast<double>(k + 1)) *
                                 (order != 0 ? 0.8 : 0.88),
                             order + 1);
                        heading -= s * 0.1;
                    }
                    heading += 0.07 * jitter() - 0.12 * heading;
                }
            };
            const uint32_t originIdx = out.add(math::Vec3{});
            cord(originIdx, 0.05 * jitter(), 0.97 * length, 0);
            out.triangles = 8.0 * static_cast<double>(out.stems.size()) +
                            12.0 * static_cast<double>(out.needles.size());
            out.needleScale = shootLength(p, kind.scale) / length;
            return out;
        }

        /* plants/countries/new-zealand/giants-models.js fernShoot(). */
        ConiferShoot fernShoot(const Recipe& p, const Profile& profile, uint32_t seed, int tile) {
            const BranchletProfile& kind = profile.branchlet;
            const double length = kind.length;
            const double size = kind.size;
            const double width = kind.width;
            const double angle = kind.angle;
            const double fingers = kind.fingers;
            const double tilt = kind.tilt;
            const double gap = kind.gap;
            const bool square = kind.square;
            const double forks = kind.forks;
            const double aspect = kind.aspect;
            JsRandom rand(seed + 9901u + 7297u * static_cast<uint32_t>(tile));
            auto jitter = [&]() { return 2.0 * rand() - 1.0; };
            const double span = profile.width.value_or(0.0) * aspect * length;

            ConiferShoot out;
            out.length = length;
            out.span = span;

            const double bow = 0.06 * jitter();
            auto leader = [&](double t) {
                return math::Vec3{span * bow * std::sin(math::kPi * t),
                                  length * 0.975 * t, -0.2 * span * t * t};
            };
            const double step = gap / 1000.0;
            auto cord = [&](uint32_t aIdx, uint32_t bIdx, double radius,
                            double age) {
                const math::Vec3 a = out.at(aIdx);
                const math::Vec3 b = out.at(bIdx);
                math::Vec3 axis = b;
                axis.sub(a);
                const double run = axis.length();
                axis.divideScalar(run);
                math::Vec3 flank{axis.y, -axis.x, 0.0};
                flank.normalize();
                math::Vec3 face;
                face.crossVectors(flank, axis);
                out.stems.push_back({aIdx, bIdx, radius, true});
                const double n =
                    math::jsMax(1.0, math::jsRound(run / step));
                for (int i = 0; i < static_cast<int>(n); i++) {
                    const double t =
                        (static_cast<double>(i) + 0.4) / n;
                    const math::Vec3 root =
                        math::Vec3{a}.lerp(b, t);
                    const double reach = size *
                                         (1.0 - 0.3 * std::pow(t, 4.0)) *
                                         (0.95 + 0.1 * rand());
                    const uint32_t rootIdx = out.add(root);
                    for (double s : {-1.0, 1.0}) {
                        const bool useFace = square && (i % 2 != 0);
                        const math::Vec3& outv = useFace ? face : flank;
                        math::Vec3 dir = outv;
                        dir.multiplyScalar(s * std::cos(tilt));
                        dir.addScaledVector(axis, std::sin(tilt));
                        math::Vec3 tip = root;
                        tip.addScaledVector(dir, reach);
                        math::Vec3 mid = root;
                        mid.lerp(tip, 0.5);
                        mid.addScaledVector(axis, -0.06 * reach);
                        const uint32_t tipIdx = out.add(tip);
                        const uint32_t midIdx = out.add(mid);
                        const double light =
                            0.3 + 0.4 * age * t + 0.2 * rand() +
                            (useFace ? 0.12 * s : 0.0);
                        out.needles.push_back(
                            {rootIdx, tipIdx, midIdx, true, light,
                             width, true});
                    }
                }
            };

            uint32_t lastIdx = out.add(leader(0.0));
            const double count = 2.0 * forks;
            for (int i = 0; i < static_cast<int>(count); i++) {
                const double ii = static_cast<double>(i);
                const double t = 0.05 + (0.87 * (ii + 0.5)) / count;
                const math::Vec3 node = leader(t);
                const uint32_t nodeIdx = out.add(node);
                out.stems.push_back(
                    {lastIdx, nodeIdx, 0.0021 * (1.15 - t), t > 0.45});
                lastIdx = nodeIdx;
                const double side =
                    ((i + tile) % 2) != 0 ? -1.0 : 1.0;
                const double reach =
                    span * 0.98 * std::pow(1.0 - t, 0.72) *
                    math::jsMin(1.0, 0.62 + 2.6 * t) *
                    (0.9 + 0.16 * rand());
                const double lean =
                    angle * (1.06 - 0.32 * t) + 0.08 * jitter();
                const double tx =
                    side * reach * std::sin(lean) * 1.02;
                const double ty = reach * std::cos(lean) * 1.15;
                const double tz = (0.1 * jitter() - 0.12) * reach;
                math::Vec3 tipVec{node.x + tx, node.y + ty, node.z + tz};
                tipVec.y = math::jsMin(tipVec.y, length * 0.965);
                const uint32_t tipIdx = out.add(tipVec);
                math::Vec3 axis = tipVec;
                axis.sub(node);
                const double run = axis.length();
                axis.divideScalar(run);
                math::Vec3 flank{axis.y, -axis.x, 0.0};
                flank.normalize();
                const double pairs = math::jsMax(
                    1.0,
                    math::jsRound(fingers * (run / (span * 1.1))));
                uint32_t fromIdx = nodeIdx;
                for (int k = 0; k < static_cast<int>(pairs); k++) {
                    const double u =
                        0.12 +
                        (0.78 * (static_cast<double>(k) + 0.5)) / pairs;
                    const math::Vec3 joint =
                        math::Vec3{node}.lerp(tipVec, u);
                    const uint32_t jointIdx = out.add(joint);
                    cord(fromIdx, jointIdx, 0.0011, 0.5);
                    fromIdx = jointIdx;
                    const double longLen =
                        run * (square ? 0.36 : 0.27) *
                        std::pow(1.0 - u, 0.55) *
                        math::jsMin(1.0, 0.7 + u);
                    for (double s : {-1.0, 1.0}) {
                        math::Vec3 end = joint;
                        end.addScaledVector(
                            flank,
                            s * longLen * std::sin(angle * 0.92));
                        end.addScaledVector(
                            axis, longLen * std::cos(angle * 0.92));
                        end.z += 0.05 * longLen * jitter();
                        const uint32_t endIdx = out.add(end);
                        cord(jointIdx, endIdx, 0.00075, 0.9);
                    }
                }
                cord(fromIdx, tipIdx, 0.0008, 1.0);
            }
            const uint32_t endIdx = out.add(leader(1.0));
            cord(lastIdx, endIdx, 0.001, 1.0);

            std::vector<uint32_t> refs;
            refs.reserve(out.stems.size() * 2u + out.needles.size() * 3u);
            for (const ConiferStem& stem : out.stems) {
                refs.push_back(stem.a);
                refs.push_back(stem.b);
            }
            for (const ConiferNeedle& needle : out.needles) {
                refs.push_back(needle.a);
                refs.push_back(needle.b);
                if (needle.hasMid) refs.push_back(needle.mid);
            }
            std::sort(refs.begin(), refs.end());
            refs.erase(std::unique(refs.begin(), refs.end()), refs.end());
            for (uint32_t idx : refs) {
                math::Vec3& v = out.at(idx);
                v.x = math::jsMax(-0.985 * span,
                                  math::jsMin(0.985 * span, v.x));
                v.y = math::jsMax(0.0, math::jsMin(0.99 * length, v.y));
            }
            const size_t limit = 4000;
            if (out.needles.size() > limit) {
                const double pairs =
                    static_cast<double>(out.needles.size()) / 2.0;
                const double keep = static_cast<double>(limit) / 2.0;
                for (size_t i = 0; i < limit / 2u; i++) {
                    const double j =
                        2.0 * std::floor(
                                  (static_cast<double>(i) * pairs) / keep);
                    out.needles[2u * i] =
                        out.needles[static_cast<size_t>(j)];
                    out.needles[2u * i + 1u] =
                        out.needles[static_cast<size_t>(j) + 1u];
                }
                out.needles.resize(limit);
            }
            out.triangles = 8.0 * static_cast<double>(out.stems.size()) +
                            12.0 * static_cast<double>(out.needles.size());
            out.needleScale = shootLength(p, kind.scale) / length;
            return out;
        }

        /* branchlet.js branchletShoot(). */
        ConiferShoot branchletShoot(const Recipe& p, const Profile& profile, uint32_t seed, int tile) {
            const BranchletProfile& kind = profile.branchlet;
            if (kind.plan != nullptr) {
                ConiferShoot out =
                    same(kind.plan, "cord")
                        ? cordShoot(p, profile, seed, tile)
                        : fernShoot(p, profile, seed, tile);
                out.length = kind.length;
                out.needleScale =
                    shootLength(p, kind.scale) / kind.length;
                return out;
            }
            const double length = kind.length;
            const double size = kind.size;
            const double width = kind.width;
            const double aspect = kind.aspect;
            const double forks = kind.forks;
            const char* layout = kind.layout;
            JsRandom rand(seed + 9901u + 7297u * static_cast<uint32_t>(tile));
            auto jitter = [&]() { return rand() * 2.0 - 1.0; };
            const double span = profile.width.value_or(0.0) * aspect * length;

            ConiferShoot out;
            out.length = length;
            out.span = span;

            const bool larch = same(layout, "larch");
            const bool fir = same(layout, "fir");
            const bool trimerous = same(layout, "trimerous");
            const bool cypress = same(layout, "cypress") || trimerous;
            const bool fan = same(layout, "fan") || cypress;
            const bool spur = same(layout, "spur") || larch;
            const bool whorl = same(layout, "whorl");
            const bool ranks = same(layout, "ranks");
            const bool sequoia = same(layout, "sequoia");
            const bool awl = same(layout, "awl") || sequoia;
            const bool shortScales = awl && size < 7e-3;
            const bool opposite = same(layout, "opposite");
            const bool feather = opposite || same(layout, "alternate") ||
                                 same(layout, "coastal") || same(layout, "yew");
            const double pairs = profile.pairs.value_or(10.0);
            const double density = pairs / (whorl || spur ? 6.0 : 14.0);
            const double rise = profile.rise.value_or(0.34);
            const double bend = profile.bend.value_or(0.0) +
                                jitter() * (ranks ? 0.085 : 0.16);
            const double peak =
                0.96 * length - size * (whorl ? 1.05 : ranks ? 0.4 : 1.0);
            const bool ropes = same(layout, "lance") && forks == 0.0;
            auto leader = [&](double t) {
                return math::Vec3{
                    span * (bend * t + (ranks ? 0.24 : 0.085) * std::sin(math::kPi * t)),
                    peak * t,
                    span * (fan ? -0.34 * t * t : t * t * 0.21 - 0.07 * t)};
            };
            const double phase = rand() * math::kPi * 2.0;
            const double girth = math::jsMin(1.0, length / 0.3);
            const math::Vec3 forward{0.0, 0.0, 1.0};

            auto twig = [&](uint32_t ia, uint32_t ib, bool main, double start,
                            double end) {
                const math::Vec3 a = out.at(ia);
                const math::Vec3 b = out.at(ib);
                math::Vec3 axis = b;
                axis.sub(a);
                const double run = axis.length();
                axis.normalize();
                math::Vec3 side = axis;
                side.cross(forward);
                side.normalize();
                math::Vec3 face = side;
                face.cross(axis);
                const double radius = (main ? 37e-4 : 24e-4) * (1.0 - 0.46 * end) *
                                      (fan ? 0.48 : 1.0) * girth;
                out.stems.push_back({ia, ib, radius,
                                     (fan || sequoia ||
                                      (awl && profile.scales.value_or(false)) ||
                                      girth < 1.0) &&
                                         (!main || end > 0.46)});
                if (end == 1.0 &&
                    (whorl || spur || fir || same(layout, "yew"))) {
                    out.buds.push_back({ib, axis, radius * 1.6});
                }
                const double angle = phase + start * 19.0;

                auto blade = [&](uint32_t rootIdx, double azimuth, double tilt,
                                 double reach, double age) {
                    const math::Vec3 root = out.at(rootIdx);
                    math::Vec3 radial = side;
                    radial.multiplyScalar(std::cos(azimuth));
                    radial.addScaledVector(face, std::sin(azimuth));
                    math::Vec3 dir = radial;
                    dir.multiplyScalar(std::cos(tilt));
                    dir.addScaledVector(axis, std::sin(tilt));
                    math::Vec3 tipPos = root;
                    tipPos.addScaledVector(dir, reach);
                    const uint32_t tipIdx = out.add(tipPos);
                    uint32_t midIdx = 0;
                    bool hasMid = false;
                    if (!spur) {
                        math::Vec3 midPos = root;
                        midPos.lerp(tipPos, 0.51);
                        midPos.addScaledVector(
                            axis, reach * (awl ? -0.13 : whorl ? 0.08 : 0.035));
                        midIdx = out.add(midPos);
                        hasMid = true;
                    }
                    const double light = 0.23 + 0.49 * age + 0.18 * dir.z +
                                         jitter() * 0.18;
                    out.needles.push_back(
                        {rootIdx, tipIdx, midIdx, hasMid, light,
                         width * (0.92 + 0.13 * rand()), !spur});
                };

                if (feather) {
                    const double spacing =
                        width * (opposite ? 3.62 : same(layout, "coastal") ? 1.68 : 2.5);
                    const int n2 = static_cast<int>(
                        math::jsMax(1.0, math::jsRound(run * math::jsMin(1.4, density) /
                                                       spacing)));
                    for (int i = 0; i < n2; i++) {
                        const double t = (static_cast<double>(i) + 0.46 +
                                          jitter() * 0.1) /
                                         static_cast<double>(n2);
                        const double age = start + (end - start) * t;
                        if (age < 0.054) continue;
                        math::Vec3 root = a;
                        root.lerp(b, t);
                        const uint32_t rootIdx = out.add(root);
                        const double reach =
                            size * (0.59 + 0.42 * std::pow(std::sin(math::kPi * age), 0.72)) *
                            (1.0 + 0.09 * jitter());
                        const double pitch = rise + 0.51 * std::pow(age, 6.0) +
                                             (opposite ? 0.15 : 0.07) * jitter();
                        const double roll =
                            (same(layout, "coastal") ? 0.29
                             : same(layout, "yew") ? 0.185
                                                   : 0.13) *
                            jitter();
                        const double sign = i % 2 ? math::kPi : 0.0;
                        blade(rootIdx, sign + roll, pitch, reach, age);
                        if (opposite) {
                            blade(rootIdx, math::kPi - sign - roll, pitch,
                                  reach * (0.95 + 0.13 * jitter()), age);
                        }
                    }
                    return;
                }
                if (trimerous) {
                    const int sites = static_cast<int>(
                        math::jsMax(1.0, math::jsRound(run * math::jsMin(density, 1.6) /
                                                       size)));
                    for (int i = 0; i < sites; i++) {
                        math::Vec3 socket = a;
                        socket.lerp(b, (static_cast<double>(i) + 0.35) /
                                          static_cast<double>(sites));
                        const uint32_t socketIdx = out.add(socket);
                        for (int k = 0; k < 3; k++) {
                            blade(socketIdx,
                                  (static_cast<double>(i) + k * 2.0) * math::kPi / 3.0,
                                  0.64 + rise * 0.59,
                                  size * (1.0 + jitter() * 0.09), end);
                        }
                    }
                    return;
                }
                if (fan) {
                    const int sites = static_cast<int>(
                        math::jsMax(1.0, math::jsRound(run * math::jsMin(density, 1.6) /
                                                       35e-4)));
                    for (int i = 0; i < sites; i++) {
                        math::Vec3 socket = a;
                        socket.lerp(b, (static_cast<double>(i) + 0.35) /
                                          static_cast<double>(sites));
                        const uint32_t socketIdx = out.add(socket);
                        const bool facePair = i % 2 == 1;
                        for (double az : {0.0, math::kPi}) {
                            blade(socketIdx,
                                  az + (facePair ? math::kPi / 2.0 : 0.0),
                                  (cypress ? 0.98 : facePair ? 1.07 : 0.8) +
                                      rise * 0.65,
                                  size * (facePair && !cypress ? 0.81 : 1.0) *
                                      (1.0 + jitter() * 0.09),
                                  end);
                        }
                    }
                    return;
                }
                if (whorl || spur) {
                    const double n2 =
                        whorl ? (main ? (end == 1.0 ? 1.0 : 0.0) : 2.0)
                              : math::jsMax(1.0, math::jsRound(run * 56.0 *
                                                               math::jsMin(1.65, density)));
                    for (int i = 0; i < static_cast<int>(n2); i++) {
                        const double t =
                            whorl ? 1.0 - (n2 - static_cast<double>(i) - 1.0) * 0.56
                                  : (static_cast<double>(i) + 0.48 + 0.2 * jitter()) /
                                        n2;
                        math::Vec3 socket = a;
                        socket.lerp(b, t);
                        const double count =
                            whorl ? math::jsMax(
                                        10.0,
                                        math::jsMin(
                                            30.0,
                                            math::jsRound(pairs * 3.75 + 3.0 * jitter())))
                                  : 3.0 * profile.tuft.value_or(6.0);
                        const double roll = angle + static_cast<double>(i) * 2.399963;
                        math::Vec3 centre = whorl ? axis
                                                  : (math::Vec3{
                                                         side.x * std::cos(roll) +
                                                             face.x * std::sin(roll),
                                                         side.y * std::cos(roll) +
                                                             face.y * std::sin(roll),
                                                         side.z * std::cos(roll) +
                                                             face.z * std::sin(roll)});
                        if (!whorl) {
                            centre.addScaledVector(axis, 0.62);
                            centre.normalize();
                        }
                        if (larch) {
                            math::Vec3 peg = socket;
                            peg.addScaledVector(centre, 45e-4 + 2e-3 * rand());
                            const uint32_t socketIdx = out.add(socket);
                            const uint32_t pegIdx = out.add(peg);
                            out.stems.push_back({socketIdx, pegIdx, 16e-4, false});
                            socket = peg;
                        }
                        const uint32_t socketIdx = out.add(socket);
                        math::Vec3 u = centre;
                        u.cross(forward);
                        u.normalize();
                        math::Vec3 v = u;
                        v.cross(centre);
                        for (int k = 0; k < static_cast<int>(count); k++) {
                            const double theta =
                                roll + (static_cast<double>(k) + 0.19 * jitter()) *
                                           2.0 * math::kPi / count;
                            const double lean =
                                (whorl ? 0.23 : 0.46) + rise + 0.14 * jitter() +
                                0.25 * static_cast<double>(k % 2);
                            math::Vec3 dir = u;
                            dir.multiplyScalar(std::cos(theta));
                            dir.addScaledVector(v, std::sin(theta));
                            dir.multiplyScalar(std::cos(lean));
                            dir.addScaledVector(centre, std::sin(lean));
                            math::Vec3 tipPos = socket;
                            tipPos.addScaledVector(dir, size * (0.73 + 0.35 * rand()));
                            const uint32_t tipIdx = out.add(tipPos);
                            uint32_t midIdx = 0;
                            bool hasMid = false;
                            if (whorl) {
                                math::Vec3 midPos = socket;
                                midPos.lerp(tipPos, 0.46);
                                midPos.addScaledVector(axis, size * 0.09);
                                midIdx = out.add(midPos);
                                hasMid = true;
                            }
                            out.needles.push_back(
                                {socketIdx, tipIdx, midIdx, hasMid,
                                 0.42 + 0.22 * dir.z + 0.24 * jitter(), width,
                                 whorl});
                        }
                    }
                    if (whorl) return;
                }
                const double step =
                    ranks ? 6e-3
                    : ropes ? 75e-4
                    : awl ? 33e-4
                    : spur ? 8e-3
                    : fir ? 265e-5
                          : width * 1.07;
                const int sites = static_cast<int>(
                    math::jsMax(1.0, math::jsRound(run * math::jsMin(density, 1.6) /
                                                   step)));
                const double maturity =
                    p.habit == Habit::Sapling ? 0.15 : 1.0;
                const bool juvenile = maturity < 0.4;
                for (int i = 0; i < sites; i++) {
                    const double t = (static_cast<double>(i) + 0.55 +
                                      0.23 * jitter()) /
                                     static_cast<double>(sites);
                    const double age = start + (end - start) * t;
                    if (age < (ranks ? 0.03 : 0.065) || (spur && age < 0.68))
                        continue;
                    math::Vec3 socket = a;
                    socket.lerp(b, t);
                    const uint32_t socketIdx = out.add(socket);
                    const double reach = size * (0.75 + 0.32 * rand()) *
                                         (1.0 - 0.18 * std::pow(age, 8.0));
                    if (fir) {
                        const double bank = 0.15 + 0.52 * jitter() + 0.3 * age;
                        blade(socketIdx, i % 2 ? math::kPi - bank : bank,
                              rise + 0.28 * age + 0.13 * jitter(), reach, age);
                        if (profile.blunt.value_or(false) && rand() < 0.47) {
                            math::Vec3 upper = a;
                            upper.lerp(b, t - 0.28 / static_cast<double>(sites));
                            const uint32_t upperIdx = out.add(upper);
                            blade(upperIdx, math::kPi / 2.0 + 0.66 * jitter(),
                                  rise + 0.47 + 0.19 * jitter(), reach * 0.7, age);
                        }
                    } else if (ranks) {
                        const double bank =
                            (!juvenile && i % 2 ? 0.83 : 0.09) + 0.13 * jitter();
                        for (double az : {bank, math::kPi - bank}) {
                            blade(socketIdx, az,
                                  0.045 + rise + 0.25 * age + 0.057 * jitter(),
                                  reach * (0.81 + 0.15 * std::sin(3.14 * age) +
                                           0.055 * jitter()),
                                  age);
                        }
                    } else {
                        const double sweep =
                            sequoia ? 0.17 : awl ? 0.48 : spur ? 0.04 : 0.075;
                        blade(socketIdx,
                              angle + static_cast<double>(i) * 2.399963 +
                                  0.12 * jitter(),
                              sweep + rise + 0.22 * age + 0.13 * jitter(), reach,
                              age);
                    }
                }
            };

            uint32_t aIdx = out.add(math::Vec3{});
            double start = 0.0;
            if (ranks || ropes) {
                const int rowCount = ropes ? 5 : 3;
                for (int rowIndex = 0; rowIndex < rowCount; rowIndex++) {
                    const double row = rowIndex == 0 ? -1.0
                                       : rowIndex == 1 ? 0.0
                                       : rowIndex == 2 ? 1.0
                                       : rowIndex == 3 ? -0.45
                                                       : 0.5;
                    uint32_t lastIdx = aIdx;
                    const double extent =
                        row == 0.0 ? 1.0 : 0.67 + 0.19 * rand();
                    const double spread = 0.64 + 0.08 * jitter();
                    const double pitch = 0.19 * jitter();
                    for (int i = 1; i <= 4; i++) {
                        const double t = static_cast<double>(i) / 4.0;
                        math::Vec3 node = leader(t);
                        node.y *= extent;
                        node.x += row * span * spread * t * (1.5 - 0.5 * t);
                        node.z += span * t * (pitch - 0.37 * t);
                        const uint32_t nodeIdx = out.add(node);
                        twig(lastIdx, nodeIdx, row == 0.0, t - 0.25, t);
                        lastIdx = nodeIdx;
                    }
                }
            }
            const bool hasScaleRows = p.scaleRows.has_value();
            const double laterals = (cypress && hasScaleRows) ? *p.scaleRows : forks;
            const int count =
                ranks || ropes
                    ? -1
                    : opposite
                          ? static_cast<int>(forks / 2.0)
                          : laterals != 0.0
                                ? static_cast<int>(laterals +
                                                   std::floor(rand() * 2.0))
                                : 0;
            for (int i = 0; i <= count; i++) {
                const double t =
                    i == count ? 1.0
                               : 0.1 + 0.72 *
                                           (static_cast<double>(i) + 0.42 +
                                            0.17 * jitter()) /
                                           static_cast<double>(count);
                math::Vec3 node = leader(t);
                const uint32_t nodeIdx = out.add(node);
                twig(aIdx, nodeIdx, true, start, t);
                aIdx = nodeIdx;
                start = t;
                if (i < count) {
                    const double sign = ((i + tile) % 2) ? -1.0 : 1.0;
                    const double sideways = math::jsMax(
                        span * 0.12,
                        span * 0.93 - size * (whorl ? 0.88 : 0.75));
                    math::Vec3 tip{
                        node.x * 0.62 + sign * sideways * (0.74 + 0.24 * rand()) *
                                            (1.0 - 0.31 * t * t),
                        node.y + (peak - node.y) * ((cypress ? 0.42 : 0.25) +
                                                    0.32 * rand()),
                        node.z + span * (fan ? 0.09 * jitter() - 0.14
                                             : 0.36 * jitter() + 0.08)};
                    if (cypress) tip.z += (static_cast<double>(i % 3) - 1.0) * 0.56 * span;
                    const uint32_t tipIdx = out.add(tip);
                    if (opposite) {
                        for (double sideSign : {-1.0, 1.0}) {
                            math::Vec3 end = tip;
                            end.sub(node);
                            end.x *= sideSign * (0.91 + 0.15 * jitter());
                            end.y *= 0.78 + 0.37 * jitter();
                            end.z *= sideSign;
                            const double arch = span * (0.06 + 0.106 * rand());
                            uint32_t last2 = nodeIdx;
                            for (int k = 1; k <= 4; k++) {
                                const double at = static_cast<double>(k) / 4.0;
                                math::Vec3 point = node;
                                point.addScaledVector(end, at);
                                point.y += arch * std::sin(math::kPi * at);
                                const uint32_t pointIdx = out.add(point);
                                twig(last2, pointIdx, false,
                                     static_cast<double>(k - 1) / 4.0, at);
                                last2 = pointIdx;
                            }
                        }
                        continue;
                    }
                    const int twigs =
                        whorl ? 0
                        : feather ? (same(layout, "coastal") ? 2 : 1)
                        : fan ? 6
                        : awl ? 4
                        : fir ? 2
                        : spur ? (size < 0.03 ? 3 : 2)
                               : 3;
                    uint32_t last = nodeIdx;
                    double from = 0.0;
                    for (int k = 0; k <= twigs; k++) {
                        const double at =
                            k == twigs ? 1.0
                                       : 0.22 + 0.59 *
                                                    (static_cast<double>(k) + 0.35 +
                                                     0.14 * jitter()) /
                                                    static_cast<double>(twigs);
                        math::Vec3 fork = at == 1.0 ? tip : node;
                        if (at != 1.0) fork.lerp(tip, at);
                        const uint32_t forkIdx = at == 1.0 ? tipIdx : out.add(fork);
                        twig(last, forkIdx, false, from, at);
                        if (at < 1.0) {
                            const double flank =
                                sign * (k % 2 ? 1.0 : -1.0);
                            const double reach = fan ? 0.32 + 0.32 * rand()
                                                     : 0.48 + 0.22 * rand();
                            math::Vec3 end = fork;
                            end.lerp(tip, reach);
                            end.x += flank * (tip.y - node.y) *
                                     (0.135 + 0.08 * rand());
                            end.y -= flank * (tip.x - node.x) * 0.16;
                            end.z += (cypress ? 0.24 : fan ? 0.048 : 0.31) *
                                     span * jitter();
                            const uint32_t endIdx = out.add(end);
                            if (sequoia || shortScales) {
                                uint32_t baseIdx = forkIdx;
                                for (int m = 0; m < 3; m++) {
                                    math::Vec3 socket = fork;
                                    socket.lerp(end, 0.21 + 0.24 * m);
                                    const uint32_t socketIdx = out.add(socket);
                                    math::Vec3 tuft = socket;
                                    tuft.lerp(end, 0.62);
                                    tuft.x += (m % 2 ? 1.0 : -1.0) *
                                              (0.024 + rand() * 0.035);
                                    tuft.y += 0.016 + rand() * 0.037;
                                    tuft.z += 0.031 * jitter();
                                    const uint32_t tuftIdx = out.add(tuft);
                                    twig(baseIdx, socketIdx, false, 0.0, 0.5);
                                    twig(socketIdx, tuftIdx, false, 0.0, 1.0);
                                    baseIdx = socketIdx;
                                }
                                twig(baseIdx, endIdx, false, 0.5, 1.0);
                            } else if (fan) {
                                uint32_t baseIdx = forkIdx;
                                const int fingers = k < 4 ? 3 : 2;
                                for (int m = 0; m < fingers; m++) {
                                    math::Vec3 socket = fork;
                                    socket.lerp(end, 0.2 + 0.21 * m +
                                                     0.04 * jitter());
                                    const uint32_t socketIdx = out.add(socket);
                                    math::Vec3 finger = socket;
                                    finger.lerp(end, 0.49 + 0.31 * rand());
                                    const double spread =
                                        (m % 2 ? -1.0 : 1.0) *
                                        (0.15 + 0.075 * rand());
                                    finger.x += (end.y - fork.y) * spread;
                                    finger.y -= (end.x - fork.x) * spread;
                                    finger.z += span * 0.036 * jitter();
                                    const uint32_t fingerIdx = out.add(finger);
                                    twig(baseIdx, socketIdx, false, 0.0, 0.5);
                                    twig(socketIdx, fingerIdx, false, 0.0, 1.0);
                                    baseIdx = socketIdx;
                                }
                                twig(baseIdx, endIdx, false, 0.5, 1.0);
                            } else {
                                twig(forkIdx, endIdx, false, 0.0, 1.0);
                            }
                        }
                        last = forkIdx;
                        from = at;
                    }
                }
            }

            std::vector<uint32_t> refs;
            refs.reserve(out.stems.size() * 2u + out.needles.size() * 3u);
            for (const ConiferStem& stem : out.stems) {
                refs.push_back(stem.a);
                refs.push_back(stem.b);
            }
            for (const ConiferNeedle& needle : out.needles) {
                refs.push_back(needle.a);
                refs.push_back(needle.b);
                if (needle.hasMid) refs.push_back(needle.mid);
            }
            std::sort(refs.begin(), refs.end());
            refs.erase(std::unique(refs.begin(), refs.end()), refs.end());
            double x = 0.0, y = 0.0;
            for (uint32_t idx : refs) {
                const math::Vec3& v = out.at(idx);
                x = math::jsMax(x, std::fabs(v.x));
                y = math::jsMax(y, v.y);
            }
            const double sx = math::jsMin(1.0, span * 0.953 / x);
            const double sy = math::jsMin(1.0, length * 0.98 / y);
            const uint32_t origin = out.stems.empty() ? UINT32_MAX : out.stems[0].a;
            for (uint32_t idx : refs) {
                math::Vec3& v = out.at(idx);
                v.x *= sx;
                v.y = idx == origin ? 0.0
                                    : math::jsMax(2e-3 * length, v.y * sy);
            }
            const double limit = spur ? 12e3 : trimerous ? 4299.0 : 4300.0;
            if (static_cast<double>(out.needles.size()) > limit) {
                const size_t n = out.needles.size();
                const size_t step = trimerous ? 3u : (fan || opposite) ? 2u : 1u;
                const size_t lim = static_cast<size_t>(limit);
                for (size_t i = 0; i < lim; i += step) {
                    const size_t j =
                        step * static_cast<size_t>(std::floor(
                                   static_cast<double>(i) * static_cast<double>(n) /
                                   (static_cast<double>(lim) * static_cast<double>(step))));
                    for (size_t k = 0; k < step; k++) out.needles[i + k] = out.needles[j + k];
                }
                out.needles.resize(lim);
            }
            out.triangles = 8.0 * static_cast<double>(out.stems.size()) +
                            24.0 * static_cast<double>(out.buds.size()) +
                            static_cast<double>(out.needles.size()) * (spur ? 4.0 : 12.0);
            out.needleScale = shootLength(p, kind.scale) / length;
            return out;
        }

        struct PineFrame {
            math::Vec3 dir, side, front;
        };

        /* pine.js pineShoot(). */
        ConiferShoot pineShoot(const Recipe& p, const Profile& profile, uint32_t seed, int tile) {
            const PineProfile& pine = profile.pine;
            const double length = pine.length;
            const double needle = pine.needle;
            const double aspect = pine.aspect;
            const double weep = pine.weep;
            const bool foxtail = pine.foxtail;
            const double span = length * profile.width.value_or(0.0) * aspect;
            JsRandom rand(seed + 5197u + 31583u * static_cast<uint32_t>(tile));
            auto jitter = [&]() { return 2.0 * rand() - 1.0; };

            ConiferShoot out;
            out.length = length;
            out.span = span;

            const double tuft = profile.tuft.value_or(1.0);
            const double pairs = profile.pairs.value_or(10.0);
            const double fullness = 0.52 + 0.059 * pairs;
            const double tip = length * 0.965 - needle * (foxtail ? 1.07 : 1.0);
            const double lean = span * (profile.bend.value_or(0.0) + 0.19 * jitter());
            const double phase = rand() * math::kPi * 2.0;
            auto axisAt = [&](double t) {
                return math::Vec3{
                    lean * t + 0.085 * span * std::sin(math::kPi * t), tip * t,
                    span * 0.16 * t * t};
            };
            const math::Vec3 forward{0.0, 0.0, 1.0};

            auto stem = [&](uint32_t ia, uint32_t ib, double radius, bool last) {
                out.stems.push_back({ia, ib, radius, false});
                const math::Vec3 a = out.at(ia);
                const math::Vec3 b = out.at(ib);
                math::Vec3 dir = b;
                dir.sub(a);
                dir.normalize();
                if (last) out.buds.push_back({ib, dir, radius * 1.38});
                math::Vec3 side = dir;
                side.cross(forward);
                side.normalize();
                math::Vec3 front = side;
                front.cross(dir);
                return PineFrame{dir, side, front};
            };

            auto fascicle = [&](uint32_t baseIdx, const PineFrame& frame,
                                double az, double slope, double splay, double size,
                                double light) {
                const double sag = foxtail ? 0.0 : weep;
                const math::Vec3 base = out.at(baseIdx);
                for (int k = 0; k < static_cast<int>(tuft); k++) {
                    const double angle =
                        (static_cast<double>(k) + 0.25 * jitter()) * 2.0 *
                        math::kPi / tuft;
                    const double theta = az + std::cos(angle) * splay;
                    const double up = slope + std::sin(angle) * splay * 0.69;
                    math::Vec3 d = frame.side;
                    d.multiplyScalar(std::cos(theta));
                    d.addScaledVector(frame.front, std::sin(theta));
                    d.multiplyScalar(std::cos(up));
                    d.addScaledVector(frame.dir, std::sin(up));
                    math::Vec3 b = base;
                    b.addScaledVector(d, size * (0.92 + 0.13 * rand()));
                    math::Vec3 mid;
                    bool hasMid = false;
                    if (sag != 0.0) {
                        mid = base;
                        mid.lerp(b, 0.5);
                        mid.addScaledVector(frame.dir, size * 0.1 * sag);
                        mid.z += size * 0.12 * sag;
                        b.z -= size * 0.4 * sag;
                        hasMid = true;
                    }
                    b.y = math::jsMax(0.018 * length, b.y);
                    const uint32_t bIdx = out.add(b);
                    uint32_t midIdx = 0;
                    if (hasMid) midIdx = out.add(mid);
                    out.needles.push_back(
                        {baseIdx, bIdx, midIdx, hasMid,
                         light + 0.24 * d.z + 0.29 * jitter(), 0.0, false});
                }
            };

            if (foxtail) {
                auto brush = [&](uint32_t ia, uint32_t ib, double start, bool last) {
                    const double radius =
                        math::jsMin(5e-3, length * 0.011) * (start != 0.0 ? 0.8 : 1.0);
                    const PineFrame frame = stem(ia, ib, radius, last);
                    const double run = out.at(ia).distanceTo(out.at(ib));
                    const int sites = static_cast<int>(math::jsMax(
                        1.0, math::jsRound(run * fullness * 3400.0 / tuft)));
                    const double turn = rand() * 2.0 * math::kPi;
                    const double rise = profile.rise.value_or(0.37);
                    for (int i = 0; i < sites; i++) {
                        const double t = (static_cast<double>(i) + 0.5 +
                                          0.35 * jitter()) /
                                         static_cast<double>(sites);
                        const double age = start + (1.0 - start) * t;
                        if (age < 0.05) continue;
                        const double slope =
                            rise * 0.92 + 0.31 * age +
                            0.44 * (last ? std::pow(t, 4.0) : 0.0) + 0.2 * jitter();
                        math::Vec3 base = out.at(ia);
                        base.lerp(out.at(ib), t);
                        const uint32_t baseIdx = out.add(base);
                        fascicle(baseIdx, frame,
                                 turn + static_cast<double>(i) * 2.39996 +
                                     0.21 * jitter(),
                                 math::jsMin(1.44, math::jsMax(0.1, slope)),
                                 0.31 + 0.19 * rand(),
                                 needle * (0.72 + 0.36 * rand()) *
                                     (last ? 1.0 - 0.13 * std::pow(t, 7.0) : 1.0),
                                 0.08 + 0.52 * age);
                    }
                };
                const int count = 4;
                uint32_t originIdx = out.add(math::Vec3{});
                for (int i = 0; i <= count; i++) {
                    const double t =
                        i == count ? 1.0
                                   : 0.14 + 0.62 *
                                                (static_cast<double>(i) + 0.3 * rand()) /
                                                static_cast<double>(count);
                    const math::Vec3 node = axisAt(t);
                    const uint32_t nodeIdx = out.add(node);
                    brush(originIdx, nodeIdx, t * 0.7, i == count);
                    if (i < count) {
                        const double sign = ((i + tile) % 2) ? -1.0 : 1.0;
                        const double run =
                            tip * (0.34 + 0.16 * rand()) * (1.1 - 0.45 * t);
                        const double sideways =
                            sign * math::jsMin(run * 0.72,
                                               span * 0.96 - needle - sign * node.x);
                        const math::Vec3 joint{
                            node.x + sideways * 0.6, node.y + run * 0.34,
                            node.z + span * 0.2 * jitter()};
                        const math::Vec3 end{
                            node.x + sideways,
                            node.y + math::jsMin(run * 0.92, tip - node.y),
                            node.z + joint.z * 0.6};
                        const uint32_t jointIdx = out.add(joint);
                        const uint32_t endIdx = out.add(end);
                        brush(nodeIdx, jointIdx, 0.25, false);
                        brush(jointIdx, endIdx, 0.6, true);
                    }
                    originIdx = nodeIdx;
                }
            } else {
                const double ratio = needle / length;
                const bool tipSpray = profile.tipSpray.value_or(false);
                const int laterals =
                    tipSpray && ratio > 0.3 ? 0
                    : ratio > 0.3 ? 2
                    : ratio > 0.2 ? 3
                                  : 4;
                const int each = static_cast<int>(math::jsRound(
                    68.0 * fullness / (1.0 + 0.22 * static_cast<double>(laterals))));
                const double radius = math::jsMin(5e-3, length * 0.011);
                const double rise = profile.rise.value_or(0.37);
                auto brush = [&](uint32_t ia, uint32_t ib, const PineFrame& frame,
                                 double size) {
                    const double run =
                        math::jsMin(out.at(ia).distanceTo(out.at(ib)) * 0.8, size * 0.5);
                    const double turn = rand() * 2.0 * math::kPi;
                    const math::Vec3 b = out.at(ib);
                    for (int i = 0; i < each; i++) {
                        const double t = (static_cast<double>(i) + 0.5 +
                                          0.35 * jitter()) /
                                         static_cast<double>(each);
                        const double slope =
                            -0.2 + (0.75 + 0.55 * rise) * std::pow(t, 0.85) +
                            0.42 * std::pow(t, 5.0) + 0.7 * weep + 0.13 * jitter();
                        math::Vec3 base = b;
                        base.addScaledVector(frame.dir, -run * (1.0 - t));
                        const uint32_t baseIdx = out.add(base);
                        fascicle(baseIdx, frame,
                                 turn + static_cast<double>(i) * 2.39996 +
                                     0.3 * jitter(),
                                 math::jsMin(1.5, slope), 0.035 + 0.05 * rand(),
                                 size * (0.8 + 0.2 * rand()), 0.16 + 0.42 * t);
                    }
                };
                uint32_t originIdx = out.add(math::Vec3{});
                for (int i = 0; i <= laterals; i++) {
                    const bool last = i == laterals;
                    const double t =
                        last ? 1.0
                             : 0.16 + 0.5 *
                                          (static_cast<double>(i) + 0.4 +
                                           0.15 * jitter()) /
                                          static_cast<double>(laterals);
                    const math::Vec3 node = axisAt(t);
                    const uint32_t nodeIdx = out.add(node);
                    const PineFrame frame =
                        stem(originIdx, nodeIdx, radius * (1.0 - 0.4 * t), last);
                    if (last) {
                        brush(originIdx, nodeIdx, frame, needle);
                    } else {
                        const double size = needle * (0.82 + 0.12 * rand());
                        const double sign = ((i + tile) % 2) ? -1.0 : 1.0;
                        const double across =
                            math::jsMax(span * 0.3, span * 0.97 - size);
                        const math::Vec3 b{
                            node.x * 0.5 + sign * across * (0.86 + 0.14 * rand()),
                            math::jsMin(tip, node.y + across * (0.45 + 0.4 * rand())),
                            node.z + span * 0.34 *
                                         std::sin(phase + 2.4 * static_cast<double>(i))};
                        const uint32_t bIdx = out.add(b);
                        const PineFrame branch =
                            stem(nodeIdx, bIdx, radius * 0.57, true);
                        brush(nodeIdx, bIdx, branch, size);
                    }
                    originIdx = nodeIdx;
                }
            }

            double x = span * 0.96, y = length * 0.99;
            for (const ConiferNeedle& needle2 : out.needles) {
                const math::Vec3& b = out.at(needle2.b);
                x = math::jsMax(x, std::fabs(b.x));
                y = math::jsMax(y, b.y);
                if (needle2.hasMid) {
                    const math::Vec3& mid = out.at(needle2.mid);
                    x = math::jsMax(x, std::fabs(mid.x));
                    y = math::jsMax(y, mid.y);
                }
            }
            const double sx = span * 0.96 / x;
            const double sy = length * 0.99 / y;
            if (sx < 1.0 || sy < 1.0) {
                std::vector<uint32_t> refs;
                refs.reserve(out.stems.size() * 2u + out.needles.size() * 3u);
                for (const ConiferStem& s : out.stems) {
                    refs.push_back(s.a);
                    refs.push_back(s.b);
                }
                for (const ConiferNeedle& nd : out.needles) {
                    refs.push_back(nd.a);
                    refs.push_back(nd.b);
                    if (nd.hasMid) refs.push_back(nd.mid);
                }
                std::sort(refs.begin(), refs.end());
                refs.erase(std::unique(refs.begin(), refs.end()), refs.end());
                for (uint32_t idx : refs) {
                    math::Vec3& v = out.at(idx);
                    v.x *= sx;
                    v.y *= sy;
                }
            }
            const bool bent = !foxtail && weep > 0.0;
            const double limit =
                std::floor((bent ? 4200.0 : 12e3) / tuft);
            if (static_cast<double>(out.needles.size()) >
                limit * tuft) {
                const size_t count = out.needles.size() /
                                     static_cast<size_t>(tuft);
                const size_t lim = static_cast<size_t>(limit);
                const size_t group = static_cast<size_t>(tuft);
                for (size_t i = 0; i < lim; i++) {
                    const size_t index =
                        static_cast<size_t>(std::floor(
                            static_cast<double>(i) * static_cast<double>(count) /
                            static_cast<double>(lim))) *
                        group;
                    for (size_t k = 0; k < group; k++)
                        out.needles[i * group + k] = out.needles[index + k];
                }
                out.needles.resize(lim * group);
            }
            out.triangles = 8.0 * static_cast<double>(out.stems.size()) +
                            24.0 * static_cast<double>(out.buds.size()) +
                            (bent ? 12.0 : 4.0) *
                                static_cast<double>(out.needles.size());
            out.needleScale = shootLength(p, pine.scale) / length;
            return out;
        }

        /* spruce.js spruceShoot(). */
        ConiferShoot spruceShoot(const Recipe& p, const Profile& profile, uint32_t seed, int tile) {
            const SpruceProfile& kind = profile.spruce;
            const double length = kind.length;
            const double span = length * profile.width.value_or(0.0) * kind.aspect;
            JsRandom rand(seed + 7381u + 7607u * static_cast<uint32_t>(tile));
            auto jitter = [&]() { return rand() * 2.0 - 1.0; };

            ConiferShoot out;
            out.length = length;
            out.span = span;

            const bool shortNeedle = kind.max <= 8.0;
            const bool thick = kind.max >= 24.0;
            const double frequency =
                shortNeedle ? 0.95
                            : math::jsMin(
                                  0.64,
                                  math::jsMax(
                                      0.21,
                                      0.54 * length / (kind.max / 1e3) / 32.0));
            const double pairs = profile.pairs.value_or(10.0);
            const double count = math::jsMax(
                5.0, math::jsMin(19.0, math::jsRound(pairs * (frequency + 0.15 * rand()))));
            const double reach =
                math::jsMin(0.23 * length, kind.max / 1e3);
            const double leader = length * 0.955 - reach;
            const double lean =
                span * (jitter() * 0.19 + profile.bend.value_or(0.0));
            const double curve =
                span * (0.065 + rand() * 0.14) * (tile % 2 ? 1.0 : -1.0);
            auto head = [&](double t) {
                return math::Vec3{
                    lean * t + curve * std::sin(3.14 * t), leader * t,
                    span * 0.14 * t * t};
            };
            const math::Vec3 forward{0.0, 0.0, 1.0};
            const double rise = profile.rise.value_or(0.37);
            const double tuft = profile.tuft.value_or(1.0);

            auto twig = [&](uint32_t ia, uint32_t ib, int order, double fresh,
                            bool terminal) {
                const math::Vec3 a = out.at(ia);
                const math::Vec3 b = out.at(ib);
                math::Vec3 dir = b;
                dir.sub(a);
                const double size = dir.length();
                dir.normalize();
                math::Vec3 side = dir;
                side.cross(forward);
                side.normalize();
                math::Vec3 face = side;
                face.cross(dir);
                const double radius = order == 0
                                          ? 32e-4 - 19e-4 * fresh
                                          : order == 1 ? 17e-4 : 1e-3;
                out.stems.push_back({ia, ib, radius,
                                     order > 0 && kind.max <= 15.0});
                if (terminal) {
                    out.buds.push_back(
                        {ib, dir, order == 2 ? 14e-4 : 21e-4});
                }
                const double density =
                    (1.0 + pairs * 0.02) * (order == 0 ? 0.54 : 1.0);
                const int sites = static_cast<int>(math::jsMax(
                    2.0, math::jsRound(size * density /
                                       ((shortNeedle ? 1e-3 : 145e-5) * tuft))));
                const double phase = rand() * 6.28;
                for (int i = 0; i < sites; i++) {
                    const double t = (static_cast<double>(i) + 0.5 +
                                      0.29 * jitter()) /
                                     static_cast<double>(sites);
                    math::Vec3 base = a;
                    base.addScaledVector(dir, size * t);
                    const uint32_t baseIdx = out.add(base);
                    for (int k = 0; k < static_cast<int>(tuft); k++) {
                        const double turn =
                            phase + static_cast<double>(i) * 2.39996 +
                            0.27 * jitter() +
                            static_cast<double>(k) * 6.283 / tuft;
                        const double slope = math::jsMax(
                            0.04,
                            math::jsMin(
                                1.28, rise * 1.46 + 0.26 * jitter() +
                                          0.52 * std::pow(t, 5.0)));
                        math::Vec3 axis = side;
                        axis.multiplyScalar(std::cos(turn));
                        axis.addScaledVector(face, std::sin(turn) * kind.depth);
                        axis.normalize();
                        axis.multiplyScalar(std::cos(slope));
                        axis.addScaledVector(dir, std::sin(slope));
                        const double mm =
                            kind.min + (kind.max - kind.min) *
                                           (0.15 + 0.7 * rand() +
                                            0.15 * std::sin(3.14 * t));
                        math::Vec3 tipPos = base;
                        tipPos.addScaledVector(axis, mm * 1e-3);
                        const uint32_t tipIdx = out.add(tipPos);
                        const double light =
                            0.05 + 0.37 * fresh + 0.18 * t +
                            0.34 * jitter() + axis.z * 0.24;
                        out.needles.push_back(
                            {baseIdx, tipIdx, 0, false, light, 0.0, false});
                    }
                }
            };

            uint32_t prevIdx = out.add(math::Vec3{});
            for (int i = 0; i <= static_cast<int>(count); i++) {
                const double f =
                    i == static_cast<int>(count)
                        ? 1.0
                        : 0.065 + 0.81 *
                                      (static_cast<double>(i) + 0.39 +
                                       jitter() * 0.32) /
                                      count;
                const math::Vec3 origin = head(f);
                const uint32_t originIdx = out.add(origin);
                twig(prevIdx, originIdx, 0, f, i == static_cast<int>(count));
                prevIdx = originIdx;
                if (i == static_cast<int>(count)) break;
                const double sign = ((i + tile) % 2) ? 1.0 : -1.0;
                const double wide =
                    (span * 0.91 - sign * origin.x) * (1.0 - 0.68 * f * f);
                const double dx =
                    sign * math::jsMax(span * 0.1, wide - reach * 0.74) *
                    (0.62 + 0.38 * rand());
                const double dy = math::jsMin(
                    leader * (1.0 - f) * 0.85,
                    span * (kind.sweep + 0.31 + 0.62 * rand()));
                const double dz = span * (0.44 * jitter() + 0.13);
                const math::Vec3 end{origin.x + dx, origin.y + dy,
                                     origin.z + dz};
                const int forks =
                    (kind.max < 18.0 ? 2 : 1) +
                    static_cast<int>(std::floor(rand() * (thick ? 2.0 : 3.0)));
                uint32_t lastIdx = originIdx;
                for (int j = 0; j <= forks; j++) {
                    const double u =
                        j == forks
                            ? 1.0
                            : (static_cast<double>(j) + 0.6 + 0.22 * jitter()) /
                                  (static_cast<double>(forks) + 0.5);
                    math::Vec3 knot = origin;
                    knot.lerp(end, u);
                    knot.x += std::sin(u * math::kPi) * dx * 0.12;
                    knot.y -= std::sin(u * math::kPi) * dy * 0.13;
                    const uint32_t knotIdx = out.add(knot);
                    twig(lastIdx, knotIdx, 1, u * 0.7 + f * 0.3, j == forks);
                    lastIdx = knotIdx;
                    if (j == forks) break;
                    const double sideSign = j % 2 ? 1.0 : -1.0;
                    math::Vec3 branch{
                        dx * 0.24 - sideSign * sign * dy * 0.32,
                        dy * 0.28 + sideSign * sign * dx * 0.38,
                        span * 0.32 * jitter()};
                    branch.multiplyScalar(0.36 + 0.61 * rand());
                    branch.add(knot);
                    const double limit = math::jsMax(
                        span * 0.4,
                        math::jsMin(span * 0.84, span * 0.96 - reach));
                    branch.x = math::jsMax(-limit, math::jsMin(limit, branch.x));
                    branch.y = math::jsMin(leader, branch.y);
                    const uint32_t branchIdx = out.add(branch);
                    twig(knotIdx, branchIdx, 2, 0.65 + 0.35 * f, true);
                }
            }
            const double densityLimit = 12e3;
            if (static_cast<double>(out.needles.size()) > densityLimit) {
                std::vector<ConiferNeedle> retained(static_cast<size_t>(densityLimit));
                for (size_t i = 0; i < retained.size(); i++) {
                    retained[i] = out.needles[static_cast<size_t>(std::floor(
                        static_cast<double>(i) *
                        static_cast<double>(out.needles.size()) / densityLimit))];
                }
                out.needles = std::move(retained);
            }
            out.triangles = static_cast<double>(out.stems.size()) * 8.0 +
                            static_cast<double>(out.buds.size()) * 24.0 +
                            static_cast<double>(out.needles.size()) * 4.0;
            out.needleScale = shootLength(p, kind.scale) / length;
            return out;
        }
    }  // namespace

    ConiferShoot coniferShoot(const Recipe& p, const Profile& profile, uint32_t seed,
                              int tile) {
        if (profile.branchlet.present) return branchletShoot(p, profile, seed, tile);
        if (profile.pine.present) return pineShoot(p, profile, seed, tile);
        return spruceShoot(p, profile, seed, tile);
    }

    void paintConifer(const Recipe& p,
                      const Profile& profile,
                      uint32_t seed,
                      const double tint19[3],
                      const double tip[3],
                      MapBuffers& out,
                      uint32_t tiles) {
        const uint32_t n2 = out.n;
        const double roughness = std::sqrt(p.leafRoughness);
        const char* layout =
            profile.branchlet.present ? profile.branchlet.layout : nullptr;
        const double strokeWidth =
            same(layout, "awl") && profile.branchlet.size < 7e-3
                ? 68e-4
            : same(layout, "trimerous") ? 7e-3
            : same(layout, "awl") ? 52e-4
            : same(layout, "fan") || same(layout, "cypress") ||
                      same(layout, "sequoia")
                ? 48e-4
            : same(layout, "alternate") || same(layout, "opposite") ? 148e-5
                                                                    : 25e-4;
        const double depthShade =
            (profile.pine.present || profile.spruce.present) ? 0.3 : 0.16;
        const uint32_t side = n2 / 2u;
        const double minWidth =
            profile.usesBranchCards ? math::jsMax(1.5, side * 7e-3) : 0.78;
        std::vector<float> z(static_cast<size_t>(side) * side);
        const double wood[3] = {0.46, 0.3, 0.18};
        const float negInf = -std::numeric_limits<float>::infinity();

        for (uint32_t tile = 0; tile < tiles; tile++) {
            const uint32_t ox = tile % 2u * side;
            const uint32_t oy = (tile >> 1) * side;
            const ConiferShoot shoot = coniferShoot(p, profile, seed, static_cast<int>(tile));
            const double sx = side * 0.495 / shoot.span;
            const double sy = side * 0.99 / shoot.length;
            std::fill(z.begin(), z.end(), negInf);

            auto stroke2 = [&](const math::Vec3& a, const math::Vec3& b,
                               double radius, double light, bool stem,
                               bool taper) {
                const double x0 = side * 0.5 + a.x * sx - 0.5;
                const double y0 = side * 5e-3 + a.y * sy - 0.5;
                const double dx = (b.x - a.x) * sx;
                const double dy = (b.y - a.y) * sy;
                const double inv =
                    1.0 / math::jsMax(1e-5, dx * dx + dy * dy);
                const double size2 = math::jsMax(
                    math::jsMax(stem ? 1.26 : minWidth, radius * sy),
                    side * (stem ? 37e-4 : strokeWidth));
                const double loX = math::jsMax(
                    1.0, std::ceil(x0 + math::jsMin(0.0, dx) - size2));
                const double hiX = math::jsMin(
                    side - 2, std::floor(x0 + math::jsMax(0.0, dx) + size2));
                const double loY = math::jsMax(
                    1.0, std::ceil(y0 + math::jsMin(0.0, dy) - size2));
                const double hiY = math::jsMin(
                    side - 2, std::floor(y0 + math::jsMax(0.0, dy) + size2));
                const double fade =
                    stem ? 0.0 : math::jsMax(0.0, math::jsMin(0.78, light * 0.59));
                for (int y = static_cast<int>(loY);
                     y <= static_cast<int>(hiY); y++) {
                    for (int x = static_cast<int>(loX);
                         x <= static_cast<int>(hiX); x++) {
                        const double u = static_cast<double>(x) - x0;
                        const double v = static_cast<double>(y) - y0;
                        const double t = math::jsMax(
                            0.0, math::jsMin(1.0, (u * dx + v * dy) * inv));
                        const double d = std::pow(u - dx * t, 2.0) +
                                         std::pow(v - dy * t, 2.0);
                        const double w =
                            size2 * ((stem || !taper)
                                         ? 1.0 - 0.16 * t
                                         : 1.0 - 0.62 * std::pow(t, 4.0));
                        if (d > w * w) continue;
                        const double depth = a.z + (b.z - a.z) * t;
                        const uint32_t id =
                            static_cast<uint32_t>(y) * side +
                            static_cast<uint32_t>(x);
                        if (static_cast<double>(z[id]) > depth) continue;
                        z[id] = static_cast<float>(depth);
                        const uint32_t i =
                            (static_cast<uint32_t>(y) + oy) * n2 +
                            static_cast<uint32_t>(x) + ox;
                        const double ridge = 1.0 - d / (w * w);
                        const double exposure = math::jsMax(
                            0.0,
                            math::jsMin(
                                1.0,
                                static_cast<double>(y) / side +
                                    0.8 * std::fabs(static_cast<double>(x) / side - 0.5)));
                        const double value =
                            (stem ? 0.57 : 0.62 - depthShade) +
                            (stem ? 0.32 : 0.32 + depthShade) * light +
                            0.13 * ridge * p.veins +
                            (stem ? 0.18 : 0.18 + 0.9 * depthShade) * t +
                            0.22 * exposure -
                            0.12 * p.spots * (1.0 - light);
                        const size_t l = static_cast<size_t>(i) * 4u;
                        for (int k = 0; k < 3; k++) {
                            const double c =
                                stem ? wood[k]
                                     : tint19[k] + (tip[k] - tint19[k]) * fade;
                            out.albedo[l + static_cast<size_t>(k)] =
                                clamp8(255.0 * c * value);
                        }
                        out.albedo[l + 3u] = 255;
                        out.height[i] = f32(0.05 + 0.086 * ridge + 0.058 * light);
                        out.orm[l] = clamp8(
                            255.0 * math::jsMin(1.0, 0.67 + 0.21 * light +
                                                        0.18 * exposure));
                        out.orm[l + 1u] = clamp8(
                            255.0 * (stem ? 0.84
                                          : roughness + 0.06 - 0.08 * ridge));
                    }
                }
            };

            for (uint32_t y = 0; y < side; y++) {
                for (uint32_t x = 0; x < side; x++) {
                    const uint32_t i = (y + oy) * n2 + x + ox;
                    const size_t l = static_cast<size_t>(i) * 4u;
                    out.albedo[l] = clamp8(255.0 * tint19[0]);
                    out.albedo[l + 1u] = clamp8(255.0 * tint19[1]);
                    out.albedo[l + 2u] = clamp8(255.0 * tint19[2]);
                    out.albedo[l + 3u] = 0;
                    out.height[i] = f32(0.05);
                    out.orm[l] = 239;
                    out.orm[l + 1u] = clamp8(255.0 * roughness);
                    out.orm[l + 3u] = 255;
                }
            }
            for (const ConiferStem& stem : shoot.stems) {
                stroke2(shoot.at(stem.a), shoot.at(stem.b), stem.radius, 0.38,
                        !stem.green, false);
            }
            const double tuft =
                profile.pine.present ? profile.tuft.value_or(1.0) : 1.0;
            const double sparse =
                profile.pine.present
                    ? (profile.pine.foxtail
                           ? 0.62
                           : math::jsMax(
                                 0.5,
                                 0.95 - 1.4 * profile.pine.needle / shoot.length))
                : profile.spruce.present
                    ? math::jsMax(
                          0.5,
                          math::jsMin(1.0,
                                      1.75 - 50.0 * profile.spruce.max / 1e3))
                : same(layout, "fir") ? 0.72
                : same(layout, "spur") || same(layout, "alternate") ? 0.6
                : same(layout, "larch") ? 0.4
                                        : 1.0;
            for (size_t i2 = 0; i2 < shoot.needles.size(); i2++) {
                const ConiferNeedle& nd = shoot.needles[i2];
                if (sparse < 1.0 &&
                    std::fmod(std::floor(static_cast<double>(i2) / tuft) *
                                  0.754877666,
                              1.0) > sparse) {
                    continue;
                }
                const double radius =
                    nd.radius != 0.0 ? nd.radius : 83e-5;
                if (nd.hasMid) {
                    stroke2(shoot.at(nd.a), shoot.at(nd.mid), radius,
                            nd.light - 0.09, false, false);
                }
                stroke2(nd.hasMid ? shoot.at(nd.mid) : shoot.at(nd.a),
                        shoot.at(nd.b), radius, nd.light, false,
                        !profile.blunt.value_or(false));
            }
            for (const ConiferBud& bud : shoot.buds) {
                math::Vec3 b = shoot.at(bud.b);
                math::Vec3 tipPos = b;
                tipPos.addScaledVector(bud.dir, 2.2 * bud.radius);
                stroke2(b, tipPos, bud.radius, 0.74, true, true);
            }
        }
    }

}  // namespace engine::proctree::detail
