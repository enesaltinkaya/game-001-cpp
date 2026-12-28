#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace engine::proctree::detail {
    namespace {
        /* lod.js gridIndex(): mirror samples about the centre so reverse-oriented
           edges choose the same vertex at half-step ties. */
        uint32_t gridIndex(uint32_t i, uint32_t total, uint32_t steps) {
            if (static_cast<uint64_t>(i) * 2u > steps) {
                return total - static_cast<uint32_t>(
                                   math::jsRound(static_cast<double>(steps - i) *
                                                 static_cast<double>(total) /
                                                 static_cast<double>(steps)));
            }
            return static_cast<uint32_t>(math::jsRound(static_cast<double>(i) *
                                                       static_cast<double>(total) /
                                                       static_cast<double>(steps)));
        }

        size_t uniqueCount(const std::vector<uint32_t>& values) {
            std::vector<uint32_t> tmp = values;
            std::sort(tmp.begin(), tmp.end());
            return static_cast<size_t>(std::unique(tmp.begin(), tmp.end()) - tmp.begin());
        }

        /* lod.js rootRows(): lock the ends and every pinned row, then fill the
           largest silhouette gaps with four opposite samples per ring. */
        std::vector<uint32_t> rootRows(const float* p,
                                       uint32_t start,
                                       uint32_t cols,
                                       const std::vector<uint32_t>& pins,
                                       uint32_t h) {
            std::vector<uint32_t> rows = pins;
            std::sort(rows.begin(), rows.end());
            rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
            const uint32_t stride = 3u * (cols + 1u);
            const uint32_t first = 3u * start;
            while (rows.size() <= h) {
                double best = -1.0;
                uint32_t pick = 0, slot = 0;
                for (size_t j = 1; j < rows.size(); j++) {
                    const uint32_t a = rows[j - 1u], b = rows[j];
                    for (uint32_t i = a + 1u; i < b; i++) {
                        const double t = static_cast<double>(i - a) / static_cast<double>(b - a);
                        for (double q = 0.0; q < static_cast<double>(cols);
                             q += static_cast<double>(cols) / 4.0) {
                            /* JS typed-array fractional reads are undefined and
                               never win the comparison; skip them. */
                            if (q != std::floor(q)) continue;
                            const uint32_t qi = static_cast<uint32_t>(q);
                            double error = 0.0;
                            for (uint32_t k = first + 3u * qi; k < first + 3u * qi + 3u; k++) {
                                const double v = p[k + stride * a];
                                const double vi = p[k + stride * i];
                                const double vb = p[k + stride * b];
                                const double d = vi - v - t * (vb - v);
                                error += d * d;
                            }
                            if (error > best) {
                                best = error;
                                pick = i;
                                slot = static_cast<uint32_t>(j);
                            }
                        }
                    }
                }
                rows.insert(rows.begin() + slot, pick);
            }
            return rows;
        }

        /* lod.js shootAnchors(): interpolate the surviving branch rings so a
           reduced twig keeps its sprays attached. */
        struct ShootAnchors {
            struct Path {
                uint32_t start = 0, rows = 0, cols = 0, h = 0;
                bool valid = false;
            };
            std::vector<Path> paths;
            const GridSource* wood = nullptr;
            const std::vector<float>* woodRigLinks = nullptr;
            const std::vector<float>* crownRigLinks = nullptr;

            bool host(uint32_t i, Path& path, double& t) const {
                if (!crownRigLinks || i * 2u + 1u >= crownRigLinks->size()) return false;
                int32_t id = static_cast<int32_t>((*crownRigLinks)[i * 2u]);
                double tv = static_cast<double>((*crownRigLinks)[i * 2u + 1u]);
                while (id >= 0 &&
                       (static_cast<uint32_t>(id) >= paths.size() ||
                        !paths[static_cast<uint32_t>(id)].valid)) {
                    if (!woodRigLinks ||
                        static_cast<uint32_t>(id) * 3u + 1u >= woodRigLinks->size())
                        return false;
                    tv = static_cast<double>((*woodRigLinks)[static_cast<uint32_t>(id) * 3u + 1u]);
                    id = static_cast<int32_t>((*woodRigLinks)[static_cast<uint32_t>(id) * 3u]);
                }
                if (id < 0 || static_cast<uint32_t>(id) >= paths.size() ||
                    !paths[static_cast<uint32_t>(id)].valid)
                    return false;
                path = paths[static_cast<uint32_t>(id)];
                t = tv;
                return true;
            }

            math::Vec3 ring(const Path& path, double row) const {
                const uint32_t base =
                    path.start +
                    static_cast<uint32_t>(math::jsRound((row * path.rows) / path.h)) *
                        (path.cols + 1u);
                math::Vec3 out{0.0, 0.0, 0.0};
                for (uint32_t k = 0; k < path.cols; k++) {
                    const uint32_t idx = base + k;
                    out.x += wood->position[idx * 3u];
                    out.y += wood->position[idx * 3u + 1u];
                    out.z += wood->position[idx * 3u + 2u];
                }
                return out.divideScalar(static_cast<double>(path.cols));
            }

            math::Vec3 on(const Path& path, double t) const {
                const double row = t * path.h;
                const double lo = std::floor(row);
                const double hi = std::ceil(row);
                math::Vec3 a = ring(path, lo);
                math::Vec3 b = ring(path, hi);
                return a.lerp(b, row - lo);
            }

            bool at(uint32_t i, math::Vec3& out) const {
                Path path;
                double t = 0.0;
                if (!host(i, path, t)) return false;
                out = on(path, t);
                return true;
            }

            bool shift(uint32_t i, math::Vec3& out) const {
                Path path;
                double t = 0.0;
                if (!host(i, path, t)) return false;
                Path before = path;
                before.h = path.rows;
                const math::Vec3 prev = on(before, t);
                out = on(path, t);
                out.sub(prev);
                return true;
            }
        };

        bool isOrgan(const float* leafFrames, uint32_t i) {
            return leafFrames && leafFrames[i * 11u + 10u] == 2.0f;
        }

        /* lod.js grids(): walk the growth grids twice.  The planning pass counts
           exact triangles without allocating geometry; the emit pass copies the
           retained vertices through GridWriter. */
        LodCounts walkGrids(const LodModel& model,
                            double factor,
                            bool emit,
                            GridWriter* bark,
                            GridWriter* leaf) {
            LodCounts counts;
            const double step = std::sqrt(factor);
            const bool distant = factor < 0.03;

            auto addGrid = [&](const GridSpec& spec, bool isLeaf) {
                if (emit) {
                    GridWriter* w = isLeaf ? leaf : bark;
                    if (w) w->write(spec);
                }
                const uint32_t verts =
                    (spec.h + 1u) * (spec.w + 1u) +
                    ((spec.cap && spec.tipFace >= 0) ? spec.w + spec.cap : 0u);
                const int64_t tris =
                    static_cast<int64_t>(2u) * spec.h * spec.w +
                    (spec.cap ? static_cast<int64_t>(spec.cap == 2u ? spec.w : spec.w - 2u) : 0);
                if (isLeaf) {
                    counts.leafVertices += verts;
                    counts.leafTriangles += static_cast<uint32_t>(tris);
                } else {
                    counts.barkVertices += verts;
                    counts.barkTriangles += static_cast<uint32_t>(tris);
                }
            };

            /* ── wood grids ─────────────────────────────────────────────────── */
            ShootAnchors anchors;
            bool hasAnchors = false;
            if (emit && (model.coniferShoots || model.anchorShoots) && model.crownRigLinks &&
                model.woodRigLinks && model.woodGrids) {
                anchors.paths.resize(model.woodGrids->size());
                anchors.wood = &model.wood;
                anchors.woodRigLinks = model.woodRigLinks;
                anchors.crownRigLinks = model.crownRigLinks;
                hasAnchors = true;
            }

            const std::vector<LodGrid>* woodGrids = model.woodGrids;
            std::vector<uint8_t> hosts(woodGrids ? woodGrids->size() : 0u, 0);
            const double crystals =
                std::min(1.0, 1.25 * std::pow(factor, 0.3)) * 100.0;
            auto keepBranch = [&](uint32_t index) -> bool {
                if (!woodGrids || index >= woodGrids->size()) return true;
                const uint32_t level = (*woodGrids)[index].flags;
                if (level > 15u) return static_cast<double>(level - 16u) <= crystals;
                return !distant || level < 3u || hosts[index] != 0;
            };

            if (model.woodGrids && !model.woodGrids->empty()) {
                const std::vector<LodGrid>& wood = *model.woodGrids;
                const std::vector<float>* rigLinks = model.woodRigLinks;
                const std::vector<uint8_t>* tipCaps = model.tipCaps;
                const std::vector<uint32_t>* tipSources = model.tipSources;
                const std::vector<uint8_t>* strokes = model.strokes;
                const bool stone = model.rock;

                /* Retain the exact path that carries each drawn joint, even when
                   the artist grafted to a fine twig normally omitted at range. */
                if (model.branchSketch && strokes && rigLinks) {
                    for (uint32_t g = 0; g < strokes->size(); g++) {
                        if (!(*strokes)[g]) continue;
                        int32_t parent = static_cast<int32_t>((*rigLinks)[g * 3u]);
                        while (parent >= 0 && !hosts[static_cast<uint32_t>(parent)]) {
                            hosts[static_cast<uint32_t>(parent)] = 1;
                            parent = static_cast<int32_t>(
                                (*rigLinks)[static_cast<uint32_t>(parent) * 3u]);
                        }
                    }
                }

                /* Two segments turn the crooked Polylepis forks into straight poles. */
                const double forkRows = model.polylepis ? 6.0 : distant ? 2.0 : 3.0;
                const double minRows[2] = {distant ? 5.0 : 9.0, forkRows};
                const double minSides[2] = {distant ? 5.0 : 8.0, distant ? 3.0 : 5.0};

                uint32_t tipCursor = 0;
                uint32_t start = 0;
                for (uint32_t gi = 0; gi < wood.size(); gi++) {
                    const LodGrid& g = wood[gi];
                    const uint32_t rows = g.rows, cols = g.cols, level = g.flags;
                    const bool host = hosts[gi] != 0;

                    /* Site roots reuse the side rim.  Only advance for duplicated
                       tips, even when their source grid is skipped at range. */
                    int64_t tipFace = -1;
                    if (tipSources && tipCursor < tipSources->size() &&
                        (*tipSources)[tipCursor] == start + rows * (cols + 1u)) {
                        tipFace = static_cast<int64_t>(model.wood.vertexCount) -
                                  static_cast<int64_t>(tipSources->size()) +
                                  static_cast<int64_t>(tipCursor);
                        tipCursor += cols + ((tipCaps && gi < tipCaps->size()) ? (*tipCaps)[gi] : 0u);
                    }

                    if (keepBranch(gi)) {
                        /* The six rock charts share edges even where a row meets
                           a column. */
                        double h = std::min<double>(
                            rows,
                            std::max<double>(stone ? 2.0 : (level < 2u ? minRows[level] : 1.0),
                                             math::jsRound(static_cast<double>(rows) * step)));
                        if (host) {
                            h = rows;
                        } else if ((strokes && gi < strokes->size() && (*strokes)[gi]) ||
                                   (!gi && model.branchSketchTrunk)) {
                            h = std::min<double>(
                                rows,
                                std::max<double>(std::max<double>(h, std::ceil(rows * 0.36)),
                                                 7.0));
                        }
                        double w =
                            stone ? h
                                  : std::min<double>(
                                        cols,
                                        std::max<double>(level < 2u ? minSides[level] : 3.0,
                                                         math::jsRound(static_cast<double>(cols) *
                                                                       step)));

                        std::vector<uint32_t> stations;
                        const bool isRoot = rigLinks && (*rigLinks)[gi * 3u] < 0;
                        if (model.rootSite && isRoot) {
                            /* Keep every ring on props, especially the two sides
                               of sharp ledges.  In open soil the ends and every
                               fork still need a ring. */
                            const std::vector<uint32_t>* buds =
                                (model.rootBuds && gi < model.rootBuds->size())
                                    ? &(*model.rootBuds)[gi]
                                    : nullptr;
                            if (buds && !host && factor <= 0.12) {
                                const double minimum = level == 1u ? (distant ? 6.0 : 7.0) : 3.0;
                                const double unique = static_cast<double>(uniqueCount(*buds));
                                h = std::min<double>(
                                    rows,
                                    std::max<double>(std::max<double>(h, minimum), unique - 1.0));
                                /* The planning pass only needs the locked count. */
                                if (emit && h < rows) {
                                    stations = rootRows(model.wood.position,
                                                        start,
                                                        cols,
                                                        *buds,
                                                        static_cast<uint32_t>(h));
                                }
                            } else {
                                h = rows;
                            }
                            w = std::min<double>(cols, std::max<double>(6.0, w - std::fmod(w, 2.0)));
                        } else if (model.surfaceRoots && model.rootFocus && isRoot) {
                            /* Preserve the ground seam, opposite crest and centre
                               fork anchor.  Odd ring counts skip the fork on curved
                               roots at low detail. */
                            h = level == 1u ? std::max<double>(6.0, h + std::fmod(h, 2.0))
                                            : std::max<double>(3.0, h);
                            w = std::max<double>(4.0, w - std::fmod(w, 2.0));
                        }

                        if (hasAnchors) {
                            anchors.paths[gi] = {start, rows, cols,
                                                 static_cast<uint32_t>(h), true};
                        }

                        GridSpec spec;
                        spec.start = start;
                        spec.rows = rows;
                        spec.cols = cols;
                        spec.h = static_cast<uint32_t>(h);
                        spec.w = static_cast<uint32_t>(w);
                        spec.cap = (tipCaps && gi < tipCaps->size()) ? (*tipCaps)[gi] : 0u;
                        spec.stations = stations.empty() ? nullptr : stations.data();
                        spec.tipFace = tipFace;
                        addGrid(spec, false);
                    }
                    start += (rows + 1u) * (cols + 1u);
                }
            }

            /* ── leaf grids ─────────────────────────────────────────────────── */
            const uint32_t total =
                model.patchMesh && model.leaves ? model.planeCards : model.leaves;

            auto patchesAt = [&](uint32_t offset,
                                 uint32_t firstGrid,
                                 uint32_t endGrid,
                                 const math::Vec3* translation,
                                 bool host,
                                 const std::vector<LodGrid>* patches) {
                if (!patches) return;
                /* Thin small details at mobile distances.  Closed stems still
                   need three sides, and an arched blade or sphere needs a middle
                   row to retain its silhouette. */
                const double sampling = factor < 0.009 ? 0.48 : factor < 0.065 ? 0.7 : 1.0;
                for (uint32_t gi = firstGrid; gi < endGrid; gi++) {
                    const LodGrid& g = (*patches)[gi];
                    const uint32_t rows = g.rows, cols = g.cols, flags = g.flags;
                    if (flags & kWispGrid) {
                        /* Too small to simplify, so hairs drop out evenly and the
                           rest widen. */
                        double keep = 1.0, scale = 1.0;
                        if (factor < 0.009) {
                            keep = 0.14;
                            scale = 1.5;
                        } else if (factor < 0.065) {
                            keep = 0.3;
                            scale = 1.38;
                        } else if (factor < 0.3) {
                            keep = 0.58;
                            scale = 1.16;
                        }
                        if (std::fmod(static_cast<double>(gi) * 0.61803398875, 1.0) < keep) {
                            GridSpec spec;
                            spec.start = offset;
                            spec.rows = rows;
                            spec.cols = cols;
                            spec.h = factor < 0.065 ? 1u : std::min<uint32_t>(rows, 2u);
                            spec.w = cols;
                            spec.scale = scale;
                            spec.translation = translation;
                            addGrid(spec, true);
                            if (host) counts.leaves++;
                        }
                    } else if (!(flags & 4096u) || factor >= 0.065) {
                        const double minRows = std::max(
                            2.0,
                            math::jsRound(static_cast<double>((flags >> 6) & 63u) * sampling));
                        const double minCols = std::max(
                            (flags & 8192u) ? 3.0 : 1.0,
                            std::floor(static_cast<double>(flags & 63u) * sampling));
                        const double h = std::min<double>(
                            rows,
                            std::max<double>(minRows,
                                             math::jsRound(static_cast<double>(rows) * step)));
                        const double w = std::min<double>(
                            cols,
                            std::max<double>(minCols,
                                             math::jsRound(static_cast<double>(cols) * step)));
                        GridSpec spec;
                        spec.start = offset;
                        spec.rows = rows;
                        spec.cols = cols;
                        spec.h = static_cast<uint32_t>(h);
                        spec.w = static_cast<uint32_t>(w);
                        spec.translation = translation;
                        addGrid(spec, true);
                        if (host) counts.leaves++;
                    }
                    offset += (rows + 1u) * (cols + 1u);
                }
            };

            if (model.nature) {
                patchesAt(0,
                          0,
                          model.crownGrids ? static_cast<uint32_t>(model.crownGrids->size()) : 0u,
                          nullptr,
                          true,
                          model.crownGrids);
            } else if (model.planes) {
                /* A single card is already two triangles.  Retain the cross at
                   range before dropping to a single plane in the lowest mobile
                   level. */
                const uint32_t keep =
                    std::min<uint32_t>(total, factor < 0.009 ? 1u : factor < 0.09 ? 2u : total);
                for (uint32_t i = 0; i < keep; i++) {
                    GridSpec spec;
                    spec.start = i * 4u;
                    spec.rows = 1u;
                    spec.cols = 1u;
                    spec.h = 1u;
                    spec.w = 1u;
                    addGrid(spec, true);
                }
                counts.leaves = keep;
            } else if (total) {
                uint32_t stride = model.bladeStride;
                if (!stride) stride = model.crown.vertexCount / total;
                uint32_t cols = model.bladeCols;
                if (!cols) cols = stride == 294u ? 48u : stride == 873u ? 96u : 2u;
                const uint32_t rows = stride / (cols + 1u) - 1u;
                const bool fan = cols > 2u;
                /* A thin palm leaflet occupies a single rank along the frond.
                   Keeping more pairs avoids compensating with oversized blades. */
                const bool paired = model.pairedLeaflets;
                const bool cards = model.branchCards != nullptr;
                const bool crossed =
                    model.branchCards && std::strcmp(model.branchCards, "crossed") == 0;
                const bool loose = cards && model.shrub;
                /* The Traveller's Tree has one broad paddle at the end of each
                   stalk.  Dropping blades here leaves a fan of bare petioles. */
                const bool rosette = model.rosettes;
                double keep = 1.0;
                if (!(fan || model.keepBlades)) {
                    const double base =
                        paired || cards ? std::pow(factor, 0.27) * 1.65
                                        : rosette ? std::pow(factor, 0.34) * 1.12
                                                  : std::pow(factor, 0.65) * 1.3;
                    keep = std::min(1.0, base);
                }
                const uint32_t h =
                    std::max<uint32_t>(fan ? 2u : 1u,
                                       static_cast<uint32_t>(math::jsRound(
                                           static_cast<double>(rows) * step)));
                const uint32_t w =
                    fan ? std::max<uint32_t>(6u,
                                             static_cast<uint32_t>(math::jsRound(
                                                 static_cast<double>(cols) * step)))
                        : (factor > 0.35 ? 2u : 1u);
                /* Compensate projected area as sprays are thinned.  Limit
                   enlargement at the last two levels to keep individual cards
                   inside the crown. */
                const double scale = std::min(rosette ? 1.24 : 2.52, std::pow(keep, -0.43));
                const double level = std::min(0.75, 1.1 * (1.0 - keep));
                for (uint32_t i = 0; i < total; i++) {
                    /* Nested subsets preserve both seed layout and atlas quadrant
                       choices. */
                    const uint32_t sample = (paired || crossed) ? i / 2u : i;
                    /* Sampling at the same angle as the rosette spiral keeps just
                       one wedge of each tuft.  Use an independent sequence. */
                    const double spiral = rosette ? 0.754877666 : 0.61803398875;
                    if (std::fmod(static_cast<double>(sample) * spiral, 1.0) >= keep) continue;

                    math::Vec3 support, shift;
                    const math::Vec3* supportPtr = nullptr;
                    const math::Vec3* shiftPtr = nullptr;
                    if (hasAnchors) {
                        if (!loose && anchors.at(i, support)) supportPtr = &support;
                        if (loose && anchors.shift(i, shift)) shiftPtr = &shift;
                    }
                    /* Most flowers are wound the other way round, to face the way
                       their light points.  In a thinned head the backs show too;
                       level their light, or they would go dark. */
                    BloomInfo bloom;
                    const BloomInfo* bloomPtr = nullptr;
                    if (emit && isOrgan(model.leafFrames, i)) {
                        bloom.flip = model.crown.index &&
                                     model.crown.index[i * 6u * rows * cols] == i * stride + 1u;
                        bloom.level = level;
                        bloomPtr = &bloom;
                    }
                    GridSpec spec;
                    spec.start = i * stride;
                    spec.rows = rows;
                    spec.cols = cols;
                    spec.h = h;
                    spec.w = w;
                    spec.scale = scale;
                    spec.support = supportPtr;
                    spec.translation = shiftPtr;
                    spec.bloom = bloomPtr;
                    addGrid(spec, true);
                    counts.leaves++;
                }
                /* Dogwood cymes follow the blade grids: stalk, then five
                   pedicel/drupes. */
                uint32_t offset = total * stride;
                for (uint32_t i = 0; i < model.fruitClusters; i++) {
                    GridSpec stalk;
                    stalk.start = offset;
                    stalk.rows = 1u;
                    stalk.cols = 4u;
                    stalk.h = 1u;
                    stalk.w = 3u;
                    addGrid(stalk, true);
                    offset += 10u;
                    for (uint32_t j = 0; j < 5u; j++) {
                        GridSpec pedicel;
                        pedicel.start = offset;
                        pedicel.rows = 1u;
                        pedicel.cols = 4u;
                        pedicel.h = 1u;
                        pedicel.w = 3u;
                        addGrid(pedicel, true);
                        GridSpec drupe;
                        drupe.start = offset + 10u;
                        drupe.rows = 4u;
                        drupe.cols = 6u;
                        drupe.h = 3u;
                        drupe.w = 4u;
                        addGrid(drupe, true);
                        offset += 45u;
                    }
                }
            }
            /* tree-fruit.js growFruit(): the seasonal cluster grids follow the
               blade grids; each mount owns the grids appended while it grew. */
            if (model.clusterGrids && model.clusterMounts) {
                const std::vector<FruitMount>& mounts = *model.clusterMounts;
                const std::vector<LodGrid>& grids = *model.clusterGrids;
                for (size_t i = 0; i < mounts.size(); i++) {
                    const FruitMount& site = mounts[i];
                    /* Large fruit outlives the thin shoot that carried it. */
                    if (site.keep || keepBranch(static_cast<uint32_t>(site.branch))) {
                        const uint32_t endGrid =
                            (i + 1u < mounts.size()) ? mounts[i + 1u].gridStart
                                                     : static_cast<uint32_t>(grids.size());
                        patchesAt(site.start, site.gridStart, endGrid, nullptr, false,
                                  model.clusterGrids);
                    }
                }
            }
            return counts;
        }
    }  // namespace

    // ── lod.js writer() ──────────────────────────────────────────────────────

    GridWriter::GridWriter(const GridSource& source,
                           uint32_t vertices,
                           uint32_t triangles,
                           Mesh& out,
                           bool stone)
        : source_(source),
          stone_(stone),
          vertices_(vertices),
          out_(&out) {
        out_->positions.resize(static_cast<size_t>(vertices) * 3u);
        out_->normals.resize(static_cast<size_t>(vertices) * 3u);
        out_->uvs.resize(static_cast<size_t>(vertices) * 2u);
        out_->indices.resize(static_cast<size_t>(triangles) * 3u);
        if (source_.color) out_->colors.resize(static_cast<size_t>(vertices) * 3u);
    }

    void GridWriter::write(const GridSpec& spec) {
        const uint32_t start = spec.start, rows = spec.rows, cols = spec.cols;
        const uint32_t h = spec.h, w = spec.w;
        const double scale = spec.scale;
        /* The petiole meets the midrib, including on multi-column paddle grids. */
        const uint32_t anchor = (start + (cols >> 1)) * 3u;
        const bool folded = cols == 2u && w == 1u && !source_.coniferShoots;
        Mesh& out = *out_;
        const float* srcPos = source_.position;
        const float* srcNor = source_.normal;
        const float* srcUv = source_.uv;
        const float* srcCol = source_.color;

        for (uint32_t y = 0; y <= h; y++) {
            const uint32_t sample =
                spec.stations
                    ? spec.stations[y]
                    : stone_ ? gridIndex(y, rows, h)
                             : static_cast<uint32_t>(math::jsRound(
                                   static_cast<double>(y) * rows / h));
            const uint32_t row = start + sample * (cols + 1u);
            for (uint32_t x = 0; x <= w; x++) {
                const uint32_t pick =
                    row + (stone_ ? gridIndex(x, cols, w)
                                  : static_cast<uint32_t>(math::jsRound(
                                        static_cast<double>(x) * cols / w)));
                const uint32_t id = vertex_++;
                const size_t o3 = static_cast<size_t>(id) * 3u;
                const size_t p3 = static_cast<size_t>(pick) * 3u;
                const size_t o2 = static_cast<size_t>(id) * 2u;
                const size_t p2 = static_cast<size_t>(pick) * 2u;
                if (srcPos) {
                    out.positions[o3] = srcPos[p3];
                    out.positions[o3 + 1u] = srcPos[p3 + 1u];
                    out.positions[o3 + 2u] = srcPos[p3 + 2u];
                }
                if (srcNor) {
                    out.normals[o3] = srcNor[p3];
                    out.normals[o3 + 1u] = srcNor[p3 + 1u];
                    out.normals[o3 + 2u] = srcNor[p3 + 2u];
                }
                if (srcUv) {
                    out.uvs[o2] = srcUv[p2];
                    out.uvs[o2 + 1u] = srcUv[p2 + 1u];
                }
                if (srcCol) {
                    out.colors[o3] = srcCol[p3];
                    out.colors[o3 + 1u] = srcCol[p3 + 1u];
                    out.colors[o3 + 2u] = srcCol[p3 + 2u];
                }
                if (scale != 1.0 || spec.support) {
                    for (int k = 0; k < 3; k++) {
                        const double base = srcPos[anchor + k];
                        /* A single quad loses the crease vertex.  Center the two
                           raised corners on that attachment while keeping their
                           scaled span. */
                        const double pivot =
                            folded && !y
                                ? (srcPos[anchor + k - 3] + srcPos[anchor + k + 3]) / 2.0
                                : base;
                        const double scaled =
                            base + (static_cast<double>(out.positions[o3 + k]) - pivot) * scale;
                        out.positions[o3 + k] = f32(scaled);
                        if (spec.support) {
                            const double v =
                                static_cast<double>(out.positions[o3 + k]) +
                                (spec.support->getComponent(k) - base) *
                                    (1.0 - (0.35 * y) / h);
                            out.positions[o3 + k] = f32(v);
                        }
                    }
                }
                if (spec.translation) {
                    for (int k = 0; k < 3; k++) {
                        out.positions[o3 + k] = f32(static_cast<double>(out.positions[o3 + k]) +
                                                    spec.translation->getComponent(k));
                    }
                }
                if (spec.bloom && spec.bloom->level) {
                    const double yv = static_cast<double>(out.normals[o3 + 1u]) *
                                      (1.0 - spec.bloom->level);
                    const double size = math::hypot3(out.normals[o3], yv, out.normals[o3 + 2u]);
                    const double inv = size != 0.0 ? 1.0 / size : 1.0;
                    out.normals[o3] = f32(static_cast<double>(out.normals[o3]) * inv);
                    out.normals[o3 + 1u] = f32(yv * inv);
                    out.normals[o3 + 2u] = f32(static_cast<double>(out.normals[o3 + 2u]) * inv);
                }
                if (x && y) {
                    const uint32_t a = id - w - 2u;
                    const uint32_t corners[4] = {a, a + 1u, id, id - 1u};
                    const uint32_t flipped[4] = {a + 1u, a, id - 1u, id};
                    const uint32_t* c = (spec.bloom && spec.bloom->flip) ? flipped : corners;
                    for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u})
                        out.indices[cursor_++] = c[k];
                }
            }
        }
        if (spec.cap) {
            /* Prefer duplicated planar tip faces when present; otherwise fan the
               side rim. */
            if (spec.tipFace >= 0) {
                for (uint32_t x = 0; x < w + spec.cap; x++) {
                    const uint32_t pick =
                        static_cast<uint32_t>(spec.tipFace) +
                        (x > w ? cols + 1u
                               : static_cast<uint32_t>(math::jsRound(
                                     static_cast<double>(x) * cols / w)));
                    const uint32_t id = vertex_++;
                    const size_t o3 = static_cast<size_t>(id) * 3u;
                    const size_t p3 = static_cast<size_t>(pick) * 3u;
                    const size_t o2 = static_cast<size_t>(id) * 2u;
                    const size_t p2 = static_cast<size_t>(pick) * 2u;
                    if (srcPos) {
                        out.positions[o3] = srcPos[p3];
                        out.positions[o3 + 1u] = srcPos[p3 + 1u];
                        out.positions[o3 + 2u] = srcPos[p3 + 2u];
                    }
                    if (srcNor) {
                        out.normals[o3] = srcNor[p3];
                        out.normals[o3 + 1u] = srcNor[p3 + 1u];
                        out.normals[o3 + 2u] = srcNor[p3 + 2u];
                    }
                    if (srcUv) {
                        out.uvs[o2] = srcUv[p2];
                        out.uvs[o2 + 1u] = srcUv[p2 + 1u];
                    }
                    if (srcCol) {
                        out.colors[o3] = srcCol[p3];
                        out.colors[o3 + 1u] = srcCol[p3 + 1u];
                        out.colors[o3 + 2u] = srcCol[p3 + 2u];
                    }
                }
            }
            const uint32_t rim = vertex_ - (w + spec.cap);
            const uint32_t hub = spec.cap == 2u ? vertex_ - 1u : rim;
            const uint32_t from = spec.cap == 2u ? 0u : 1u;
            const uint32_t to = spec.cap == 2u ? w : w - 1u;
            for (uint32_t x = from; x < to; x++) {
                out.indices[cursor_++] = hub;
                out.indices[cursor_++] = rim + x;
                out.indices[cursor_++] = rim + x + 1u;
            }
        }
    }

    LodCounts planGrids(const LodModel& model, double factor) {
        return walkGrids(model, factor, false, nullptr, nullptr);
    }

    void emitGrids(const LodModel& model, double factor, GridWriter& bark, GridWriter& leaf) {
        walkGrids(model, factor, true, &bark, &leaf);
    }

}  // namespace engine::proctree::detail
