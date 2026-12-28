#include "procedural/tree/ProcThreeTree.h"

#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace engine::proctree {
    namespace {
        /* runtime-entry.js lodPlans: mesh-detail factors per generation kind. */
        constexpr KindPlan kKindPlans[] = {
            {"tree", {0.06, 0.0025, 0.001}, 3},
            {"shrub", {0.004, 0.0015, 0.0}, 2},
            {"dead", {0.006, 0.0, 0.0}, 1},
            {"single", {0.006, 0.0, 0.0}, 1},
            {"cactus", {0.25, 0.0, 0.0}, 1},
            {"flower", {0.028, 0.0, 0.0}, 1},
            {"rock", {0.028, 0.0, 0.0}, 1},
        };
    }  // namespace

    const KindPlan* kindPlanFind(std::string_view kind) {
        for (const KindPlan& plan : kKindPlans) {
            if (kind == plan.kind) return &plan;
        }
        return nullptr;
    }

    bool generate(const Recipe& recipe,
                  uint32_t seed,
                  std::span<const double> lodFactors,
                  Variant& out) {
        out = Variant{};
        if (lodFactors.empty()) return false;

        /* rules() clamps the seed to [0, 999999] before the generator sees it. */
        const double clamped = std::min(999999.0, std::max(0.0, std::round(static_cast<double>(seed))));
        const uint32_t seedClamped = static_cast<uint32_t>(clamped);

        if (recipe.asset == Asset::Mineral) {
            const MineralLook* look = mineralFind(recipe.species);
            if (!look) return false;
            detail::generateMineral(recipe, *look, seedClamped, lodFactors, out);
        } else if (recipe.asset == Asset::Rock) {
            detail::generateRock(recipe, seedClamped, lodFactors, out);
        } else if (recipe.asset == Asset::Nature) {
            const Profile* profile = profileFind(recipe.species);
            if (!profile || !profile->nature.present) return false;
            if (!detail::generateNature(recipe, *profile, seedClamped, lodFactors, out)) return false;
        } else {
            const Profile* profile = profileFind(recipe.species);
            if (!profile) return false;
            if (profile->isCard && !profile->isPatchMesh) {
                detail::generateCard(recipe, *profile, seedClamped, lodFactors, out);
            } else {
                detail::generateTree(recipe, *profile, seedClamped, lodFactors, out);
            }
        }

        MeshStats stats{};
        for (const Lod& lod : out.lods) {
            stats.barkVertices += static_cast<uint32_t>(lod.bark.positions.size() / 3u);
            stats.barkIndices += static_cast<uint32_t>(lod.bark.indices.size());
            stats.leafVertices += static_cast<uint32_t>(lod.leaf.positions.size() / 3u);
            stats.leafIndices += static_cast<uint32_t>(lod.leaf.indices.size());
        }
        out.stats = stats;
        return true;
    }

}  // namespace engine::proctree
