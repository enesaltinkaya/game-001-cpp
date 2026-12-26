#include "procedural/tree/ProcThreeTreeInternal.h"

#include "procedural/tree/ProcThreeTreeRandom.h"

#include <cmath>
#include <cstring>

namespace engine::proctree::detail {
    namespace {
        /* cardLayouts in plants/catalog.js */
        uint32_t planeLayoutCount(PlaneLayout layout) {
            switch (layout) {
                case PlaneLayout::Flat: return 1u;
                case PlaneLayout::Cross: return 2u;
                case PlaneLayout::Star: return 3u;
                case PlaneLayout::Hash: return 4u;
                default: return 0u;
            }
        }

        struct CardSource {
            std::vector<float> position;
            std::vector<float> normal;
            std::vector<float> uv;
            std::vector<uint32_t> index;
            uint32_t vertexCount = 0;
            uint32_t leaves = 0;
        };

        /* plants/cards.js growCards(): star/cross/flat/hash cards at the origin. */
        void growCards(const Recipe& p, uint32_t seed, bool mesh, CardSource& src) {
            const uint32_t count = p.density > 0.0 ? planeLayoutCount(p.planes) : 0u;
            const double height = p.height * (std::strcmp(p.variant, "short") == 0 ? 0.58 : 1.0);
            /* cutoutReach(species) is 1 for every shipped card species (no
               wild-plans girdle override). */
            const double width = height * p.spread;
            JsRandom rng(seed);
            const uint32_t phase = static_cast<uint32_t>(std::floor(rng() * 4.0));
            const bool meshInset = mesh; /* isPatchMesh: true only for closeup patches */
            const double inset = meshInset ? 0.035 : 0.0;
            for (uint32_t i = 0; i < count; i++) {
                const double angle =
                    p.planes == PlaneLayout::Hash
                        ? (static_cast<double>(i % 2u) * math::kPi) / 2.0
                        : (static_cast<double>(i) * math::kPi) / static_cast<double>(count);
                const math::Vec3 side{std::cos(angle), 0.0, std::sin(angle)};
                const math::Vec3 normal{-side.z, 0.0, side.x};
                const double offset = count == 4u ? (i < 2u ? -0.24 : 0.24) : 0.0;
                const uint32_t tile = (phase + i) % (meshInset ? 3u : 4u);
                const double top =
                    height * (i ? 1.0 + (rng() - 0.5) * p.variation * 0.28 : 1.0);
                const double tilt =
                    count == 1u ? 0.0 : (i % 2u ? 1.0 : -1.0) * 0.13;
                for (int y = 0; y <= 1; y++) {
                    for (const double x : {-1.0, 1.0}) {
                        math::Vec3 pos = side;
                        pos.multiplyScalar(width * x);
                        pos.addScaledVector(normal, width * (offset + y * tilt));
                        pos.y = top * (y ? 1.0 : -0.025);
                        pos.x += p.lean * top * y;
                        math::Vec3 n{0.0, 1.0, 0.0};
                        n.addScaledVector(side, x * 0.46);
                        n.addScaledVector(normal, 0.13);
                        n.normalize();
                        /* Vertex tint consumes RNG in upstream; keep the stream. */
                        const double tintScale =
                            (y ? 1.14 : 0.56) * (1.0 + (rng() - 0.5) * p.variation * 0.33);
                        (void)tintScale;
                        const uint32_t id = src.vertexCount++;
                        src.position.push_back(f32(pos.x));
                        src.position.push_back(f32(pos.y));
                        src.position.push_back(f32(pos.z));
                        src.normal.push_back(f32(n.x));
                        src.normal.push_back(f32(n.y));
                        src.normal.push_back(f32(n.z));
                        src.uv.push_back(
                            f32(((static_cast<double>(tile % 2u) + 0.5 + x * (0.5 - inset)) * 0.5)));
                        src.uv.push_back(f32(
                            ((std::floor(static_cast<double>(tile) / 2.0) + inset +
                              y * (1.0 - 2.0 * inset)) *
                             0.5)));
                        (void)id;
                    }
                }
                const uint32_t base = i * 4u;
                /* Batch.quad(base, base+1, base+3, base+2) */
                src.index.push_back(base);
                src.index.push_back(base + 1u);
                src.index.push_back(base + 3u);
                src.index.push_back(base);
                src.index.push_back(base + 3u);
                src.index.push_back(base + 2u);
            }
            src.leaves = count;
        }
    }  // namespace

    void generateCard(const Recipe& p,
                      const Profile& profile,
                      uint32_t seed,
                      std::span<const double> lodFactors,
                      Variant& out) {
        CardSource src;
        growCards(p, seed, profile.isPatchMesh, src);
        LodModel model;
        model.crown = GridSource{src.position.data(),
                                 src.normal.data(),
                                 src.uv.data(),
                                 src.index.data(),
                                 src.vertexCount,
                                 static_cast<uint32_t>(src.index.size()),
                                 false};
        model.planes = true;
        model.planeCards = src.leaves;
        model.patchMesh = profile.isPatchMesh;
        model.leaves = src.leaves;
        out.lods.clear();
        for (double factor : lodFactors) {
            const LodCounts counts = planGrids(model, factor);
            Lod lod;
            lod.bark = Mesh{};  /* emptyBark: zero vertices and index */
            GridWriter bark(model.wood, counts.barkVertices, counts.barkTriangles, lod.bark, false);
            GridWriter leaf(model.crown, counts.leafVertices, counts.leafTriangles, lod.leaf, false);
            emitGrids(model, factor, bark, leaf);
            out.lods.push_back(std::move(lod));
        }
        out.stats = MeshStats{};
        /* Leaf albedo comes from paintCover (fern surfaces or flower sprites);
           bark is the 1×1 white map of the card early-return path. */
        generateCardMaps(p, profile, seed, out);
    }

}  // namespace engine::proctree::detail
