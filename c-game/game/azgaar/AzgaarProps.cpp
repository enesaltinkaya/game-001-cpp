#include "azgaar/AzgaarProps.h"
#include "azgaar/AzgaarWorld.h"
#include "azgaar/AzgaarLandmarks.h"
#include "azgaar/AzgaarSettlements.h"
#include "azgaar/AzgaarRivers.h"
#include "azgaar/AzgaarWeather.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include "ecs/system/heightmap/HeightmapSource.h"
#include "ecs/system/physics/PhysicsSystem.h"
#include "ecs/system/camera/CameraComponent.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/transform/TransformComponent.h"
#include "ecs/Ecs.h"
#include "renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.h"
#include "renderer/vulkan/pass/azgaar_impostor/VulkanAzgaarImpostorPass.h"
#include "renderer/vulkan/pass/grass/VulkanGrassPass.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "procedural/tree/ProcThreeTree.h"
#include "player/Player.h"
#include "renderer/texture/TextureManager.h"
#include "thread/Thread.h"
#include "logger/Logger.h"
#include "timer/Timer.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <math.h>
#include <memory>
#include <span>
#include <thread>
#include <unordered_map>
#include <stdlib.h>
#include <string.h>

namespace game {
    static u32 g_variantCount[AZGAAR_PROP_COUNT];  // per-species variant slot count
    static std::vector<engine::PropVariantRange> g_variantTable;  // live variant rows
    static u32 g_variantBase[AZGAAR_PROP_COUNT];  // row offset of each species in g_variantTable
    static std::vector<float> g_variantColliderRadius;  // per-row capsule radius fraction (0 = none)
    static float propsCullDist(u32 sp);

    // Species that get a solid physics proxy (near-LOD only; FAR/FAR2 twins are
    // render-only duplicates at the same transform).  Trees and cacti use a
    // vertical capsule; rocks use a box from the variant AABB.
    static bool propsSpeciesIsSolidCollider(u32 sp) {
        switch (sp) {
            case AZGAAR_PROP_CONIFER:
            case AZGAAR_PROP_CONIFER_SNOW:
            case AZGAAR_PROP_DECIDUOUS:
            case AZGAAR_PROP_ACACIA:
            case AZGAAR_PROP_PALM:
            case AZGAAR_PROP_CACTUS:
            case AZGAAR_PROP_DEAD_TREE:
            case AZGAAR_PROP_ROCK:
                return true;
            default:
                return false;
        }
    }
    static bool propsSpeciesIsCapsuleCollider(u32 sp) {
        return sp != AZGAAR_PROP_ROCK;
    }
    static u32 g_mapSeed;                          // map hash only: scatter is stable across loads
    static u32 g_ruralSeed;                        // authored FMG seed + map ID
    static bool g_economicEnabled = true;
    static bool g_snowEnabled = true;
    static u32 g_treeSeedBase;                     // map hash only: tree variant seeds are cached
    static u32 g_treeVariantLimit = 8;             // variant pool size, capped by kTreeVariants
    static bool g_runtimeTextured[AZGAAR_PROP_COUNT];
    static bool g_propsDebug;
    static bool g_impostorsEnabled;
    static u32  g_impostorGrid = 5;
    static u32  g_impostorTile = 128;
    static bool g_impostorDebugUncompressed;
    static bool g_impostorBlend = true;
    static u32  g_impostorParallaxSteps = 3;
    static u32  g_impostorCutoffMilli = 350;
    static u32  g_impostorDitherMilli = 250;
    static u32  g_impostorBudgetMb = 64;
    static char g_impostorDumpPrefix[128];
    // Near-mesh + card experiment (ENGINE_AZGAAR_IMPOSTOR_NEAR_ONLY_M, metres):
    // > 0 moves the card switch inside the mesh tiers, so only the near mesh
    // draws below the switch and the card tier fills switch..kImpostorTreeCullDist.
    // 0 keeps the additive tier (mesh tiers below PROPS_IMPOSTOR_SWITCH, cards
    // past it).
    static float g_impostorNearOnlyM = 0.0f;

    // ── Grass card textures ─────────────────────────────────────────────────────
    // Grass is rendered as crossed alpha-tested cards ("planes with a transparent
    // grass image") instead of the old procedural blade tufts.  Each texture below
    // is one variant of the grass species: a crossed card carrying that texture
    // (unit UVs), alpha-tested in the fragment shader.  The scatter picks a
    // variant deterministically per instance, so a field mixes several tuft
    // silhouettes.  Add more PNGs to c-game/data/pak_1/images/grass-textures and
    // list them here to get more variants.
    static const char* kGrassTexPaths[] = {
        "images/grass-textures/green-grass-1.png",
        "images/grass-textures/green-grass-2.png",
        "images/grass-textures/green-grass-3.png",
        "images/grass-textures/green-grass-4.png",
        "images/grass-textures/green-grass-with-plant.png",
        "images/grass-textures/dry-grass-1.png",
        "images/grass-textures/dry-grass-2.png",
    };
    static const u32 kGrassTexCount = sizeof(kGrassTexPaths) / sizeof(kGrassTexPaths[0]);
    static u32 g_grassTexIds[kGrassTexCount];     // texture-array index per variant
    static float g_grassAspects[kGrassTexCount];  // texture width/height per variant
    static float g_grassBottomVs[kGrassTexCount];  // V of the tuft base (1.0 = no trim)
    static bool g_grassTexLoaded = false;

    // The grass card is tintable: the per-instance colour multiplies the texture
    // (unlike the old blade tufts, where it WAS the albedo).  The biome colour is
    // therefore kept near unit magnitude so it modulates the texture's hue without
    // crushing its brightness.  Tune to taste.
    static const float kGrassTintScale = 1.0f;

    // Loads the grass card textures (on demand, from the game pak) and records each
    // one's global texture-array index + aspect ratio.  Idempotent: the textures
    // are cached by the texture manager, so the ids are stable across rebuilds.
    //
    // It also measures each texture's EMPTY BOTTOM BAND: the tuft images do not
    // reach the image's bottom edge (the blades end 2-4% above it, the padding
    // is in the source PNGs), so a card placed exactly on the ground shows its
    // tuft floating.  g_grassBottomVs stores the V coordinate of the lowest row
    // the fragment shader's 0.5 alpha test keeps; the card's bottom edge samples
    // that V instead of 1.0, trimming the empty band so the visible blades end
    // at the card's base (the ground).
    // Lowest row the fragment shader's 0.5 alpha test keeps (alpha > 128); its
    // V coordinate trims the empty band below the tuft out of the card's UVs.
    // 1.0 = no trim.  Missing alpha / single-row images keep the full UVs.
    static float grassMeasureBottomV(const utils::Image& img) {
        float bottomV = 1.0f;
        if (img.data && img.channels >= 4 && img.depth == 1 && img.width > 0 &&
            img.height > 1) {
            const u8* px = static_cast<const u8*>(img.data);
            u32 w        = static_cast<u32>(img.width);
            u32 h        = static_cast<u32>(img.height);
            u32 ch       = static_cast<u32>(img.channels);
            u32 lastRow  = 0;
            bool foundRow = false;
            for (u32 y = h - 1; y > 0; y--) {
                bool any = false;
                for (u32 x = 0; x < w; x++) {
                    if (px[((y * w + x) * ch) + 3] > 128) {
                        any = true;
                        break;
                    }
                }
                if (any) {
                    lastRow  = y;
                    foundRow = true;
                    break;
                }
            }
            if (foundRow) {
                // Row 0 -> V 0, row h-1 -> V 1 (texel-centre addressing).
                bottomV = (lastRow == 0) ? 0.0f : static_cast<float>(lastRow) /
                                                static_cast<float>(h - 1);
            }
        }
        return bottomV;
    }

    // The grass PNGs are straight-alpha with RGB = 0 in transparent texels.
    // Bilinear filtering and mip generation blend those black texels into the
    // leaf edges, leaving a dark fringe that crawls as the card minifies.
    // Fill every transparent texel with the nearest opaque texel's RGB (alpha
    // stays 0) so filtering only blends leaf colours.  The procedural tree
    // leaf atlases get the same treatment in ProcThreeTreeCardPaint's
    // padCutouts().
    static void grassPadCutoutRgb(utils::Image* img) {
        if (!img || !img->data || img->channels != 4 || img->depth != 1 ||
            img->width <= 1 || img->height <= 1) return;
        const u32 w = static_cast<u32>(img->width);
        const u32 h = static_cast<u32>(img->height);
        u8* px      = static_cast<u8*>(img->data);
        const size_t n = static_cast<size_t>(w) * h;
        std::vector<u8> seen(n, 0);
        std::vector<u32> queue;
        queue.reserve(n);
        for (size_t p = 0; p < n; p++) {
            if (px[p * 4u + 3u] != 0) {
                seen[p] = 1;
                queue.push_back(static_cast<u32>(p));
            }
        }
        static const int kDx[4] = {-1, 1, 0, 0};
        static const int kDy[4] = {0, 0, -1, 1};
        for (size_t head = 0; head < queue.size(); head++) {
            const u32 p   = queue[head];
            const u32 x   = p % w;
            const u32 y   = p / w;
            const u8* src = px + static_cast<size_t>(p) * 4u;
            for (int k = 0; k < 4; k++) {
                const int nx = static_cast<int>(x) + kDx[k];
                const int ny = static_cast<int>(y) + kDy[k];
                if (nx < 0 || ny < 0 || nx >= static_cast<int>(w) ||
                    ny >= static_cast<int>(h)) continue;
                const u32 np = static_cast<u32>(ny) * w + static_cast<u32>(nx);
                if (seen[np]) continue;
                seen[np] = 1;
                u8* dst = px + static_cast<size_t>(np) * 4u;
                dst[0] = src[0];
                dst[1] = src[1];
                dst[2] = src[2];
                queue.push_back(np);
            }
        }
    }

    struct GrassImageJob {
        const char* path = nullptr;
        utils::Image image = {};
        float bottomV = 1.0f;
    };

    static bool grassImageUsable(const utils::Image& img) {
        return img.data && img.channels == 4 && img.depth == 1 && img.width > 0 && img.height > 0;
    }

    static void grassLoadImageJob(void* userData) {
        GrassImageJob* job = static_cast<GrassImageJob*>(userData);
        job->image         = utils::imageLoad(job->path);
        if (grassImageUsable(job->image)) {
            job->bottomV = grassMeasureBottomV(job->image);
            grassPadCutoutRgb(&job->image);
        }
    }

    static void grassLoadTextures(void) {
        if (g_grassTexLoaded) return;
        std::array<GrassImageJob, kGrassTexCount> jobs = {};
        u32 jobCount = 0;

        // Pak reads are serialized by DataManager, but decoding and cutout
        // padding are independent per image. Keep Vulkan uploads on this thread.
        for (u32 i = 0; i < kGrassTexCount; i++) {
            jobs[i].path = kGrassTexPaths[i];
            if (utils::dataManagerFileExists(jobs[i].path)) {
                utils::threadPoolAddWork(nullptr, grassLoadImageJob, &jobs[i]);
                jobCount++;
            }
        }
        if (jobCount > 0) utils::threadPoolWait(nullptr);

        for (u32 i = 0; i < kGrassTexCount; i++) {
            const char* path = jobs[i].path;
            utils::Image& img = jobs[i].image;
            float bottomV = jobs[i].bottomV;
            engine::Texture* t = nullptr;
            if (grassImageUsable(img)) {
                // createTextureFromRgba generates the mip chain on upload; the
                // texture is keyed by its path like getTextureByName would.
                t = engine::createTextureFromRgba(path,
                                                  static_cast<const u8*>(img.data),
                                                  static_cast<u32>(img.width),
                                                  static_cast<u32>(img.height),
                                                  false);
            } else {
                t = engine::getTextureByName(path);
            }
            if (img.data) utils::imageDestory(&img);
            if (t && t->id >= 0) {
                g_grassTexIds[i] = static_cast<u32>(t->id);
                g_grassAspects[i] =
                    (t->image.width > 0 && t->image.height > 0)
                        ? static_cast<float>(t->image.width) / static_cast<float>(t->image.height)
                        : 1.0f;
                g_grassBottomVs[i] = bottomV;
                if (bottomV < 1.0f) {
                    utils::info("azgaarProps: grass texture %s trims %.1f%% empty bottom band",
                                path,
                                (1.0f - bottomV) * 100.0f);
                }
            } else {
                utils::warn("azgaarProps: grass texture not found: %s", path);
                g_grassTexIds[i]     = NO_PROPS_TEX;
                g_grassAspects[i]    = 1.0f;
                g_grassBottomVs[i]   = 1.0f;
            }
        }
        g_grassTexLoaded = true;
    }

    // ── Grass cards vs the procedural blade pass ─────────────────────────
    // The engine's grass pass (VulkanGrassPass) grows real blades out of the same
    // ground these crossed cards occupy, so by default the cards step aside while
    // blades are on: keeping both doubles the ground cover and puts two sets of
    // alpha-tested geometry in the same pixels.  ENGINE_GRASS_CARDS=1 forces the
    // cards back on (A/B comparison), =0 keeps them off even with blades off.
    // Evaluated at scatter time, so a runtime toggle only takes effect on tiles
    // that scatter after it.
    static bool grassCardsForceAll(void) {
        static int v = -1;
        if (v < 0) {
            const char* env = getenv("ENGINE_GRASS_CARDS");
            v = (env && *env && atof(env) > 0.0f) ? 1 : 0;
        }
        return v != 0;
    }

    static bool grassCardsActive(void) {
        const char* env = getenv("ENGINE_GRASS_CARDS");
        if (env && *env) return atof(env) > 0.0f;
        return true;
    }

    // Per-(species, variant) cull spheres in unit-height space, parallel to the
    // variant table rows (same order: row = base[species] + variant).  Built in
    // buildAllMeshes from each variant's local AABB (circumsphere); the cull
    // stage scales them by the instance's `scale`.
    static std::vector<float> g_variantSphereC;  // [3] per row
    static std::vector<float> g_variantSphereR;  // [1] per row
    static u32 g_variantSphereRows = 0;

    // Forward declaration (defined further down, in the mesh-builder section).
    static void buildAllMeshes(std::vector<engine::PropVariantRange>& outVariants,
                               u32& outVariantCount,
                               u32& outVertCount,
                               u32& outVertCap,
                               u32& outIdxCount,
                               u32& outIdxCap,
                               std::vector<engine::PropsVertex>& outVerts,
                               std::vector<u32>& outIdx);

    // ── Species metadata (const table; Phase 1 = vegetation 0..12) ───────────
    // Placeholders are authored at UNIT height (base y=0, top y=1) with
    // proportional widths, so the scatter's uniform `scale` == target height in
    // metres (unitHeight = 1.0).  `slopeMax` rejects a species on steeper ground;
    // `swayFactor` drives the wind animation (0 = rock / static).
    struct PropSpeciesDef {
        const char* key;
        float baseMin;   // target height metres (min)
        float baseMax;   // target height metres (max)
        float slopeMax;  // reject above this slope (dy/dx)
        float sway;      // 0..1 wind sway
        // 0..1 reaction to the player brushing past.  Trees and rigid props
        // sway in the wind, but a person running against them does not move
        // them, so only soft vegetation gets 1.
        float playerPush;
        u32 farVariant;  // species id used at far range (self if none)
        u32 flags;       // bit 0 = alpha test
    };

    static const PropSpeciesDef kSpecies[AZGAAR_PROP_COUNT] = {
        [AZGAAR_PROP_GRASS_TUFT] =
            {"grass_tuft", 0.2f, 0.6f, 0.40f, 0.45f, 1.0f, AZGAAR_PROP_GRASS_TUFT, 0},
        [AZGAAR_PROP_CONIFER] =
            {"conifer", 4.0f, 9.0f, 0.55f, 0.5f, 0.0f, AZGAAR_PROP_CONIFER_FAR, 0},
        [AZGAAR_PROP_CONIFER_FAR] =
            {"conifer_far", 4.0f, 9.0f, 0.55f, 0.5f, 0.0f, AZGAAR_PROP_CONIFER_FAR2, 0},
        [AZGAAR_PROP_CONIFER_FAR2] =
            {"conifer_far2", 4.0f, 9.0f, 0.55f, 0.5f, 0.0f, AZGAAR_PROP_CONIFER_FAR2, 0},
        [AZGAAR_PROP_CONIFER_SNOW] =
            {"conifer_snow", 4.0f, 9.0f, 0.55f, 0.5f, 0.0f, AZGAAR_PROP_CONIFER_SNOW_FAR, 0},
        [AZGAAR_PROP_CONIFER_SNOW_FAR] =
            {"conifer_snow_far", 4.0f, 9.0f, 0.55f, 0.5f, 0.0f, AZGAAR_PROP_CONIFER_SNOW_FAR2, 0},
        [AZGAAR_PROP_CONIFER_SNOW_FAR2] =
            {"conifer_snow_far2", 4.0f, 9.0f, 0.55f, 0.5f, 0.0f, AZGAAR_PROP_CONIFER_SNOW_FAR2, 0},
        [AZGAAR_PROP_DECIDUOUS] =
            {"deciduous", 5.0f, 12.0f, 0.45f, 0.4f, 0.0f, AZGAAR_PROP_DECIDUOUS_FAR, 0},
        [AZGAAR_PROP_DECIDUOUS_FAR] =
            {"deciduous_far", 5.0f, 12.0f, 0.45f, 0.4f, 0.0f, AZGAAR_PROP_DECIDUOUS_FAR2, 0},
        [AZGAAR_PROP_DECIDUOUS_FAR2] =
            {"deciduous_far2", 5.0f, 12.0f, 0.45f, 0.4f, 0.0f, AZGAAR_PROP_DECIDUOUS_FAR2, 0},
        [AZGAAR_PROP_ACACIA] =
            {"acacia", 6.0f, 10.0f, 0.35f, 0.35f, 0.0f, AZGAAR_PROP_ACACIA, 0},
        [AZGAAR_PROP_PALM] =
            {"palm", 5.0f, 8.0f, 0.20f, 0.4f, 0.0f, AZGAAR_PROP_PALM, 0},
        [AZGAAR_PROP_CACTUS] =
            {"cactus", 0.6f, 1.4f, 0.35f, 0.15f, 0.0f, AZGAAR_PROP_CACTUS, 0},
        [AZGAAR_PROP_DEAD_TREE] =
            {"dead_tree", 3.0f, 7.0f, 0.5f, 0.5f, 0.0f, AZGAAR_PROP_DEAD_TREE, 0},
        [AZGAAR_PROP_REED] =
            {"reed", 0.8f, 1.5f, 0.15f, 1.0f, 1.0f, AZGAAR_PROP_REED, 0},
    // Shrubs are the forest undergrowth: knee-to-head height so they read
    // as bushy understory rather than ground cover.
    [AZGAAR_PROP_SHRUB] =
        {"shrub", 0.7f, 1.8f, 0.6f, 0.2f, 1.0f, AZGAAR_PROP_SHRUB_FAR, 0},
    [AZGAAR_PROP_SHRUB_FAR] =
        {"shrub_far", 0.7f, 1.8f, 0.6f, 0.2f, 1.0f, AZGAAR_PROP_SHRUB_FAR, 0},
        [AZGAAR_PROP_ROCK] =
            {"rock", 0.5f, 3.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_ROCK, 0},
        [AZGAAR_PROP_FLOWER] =
            {"flower", 0.2f, 0.5f, 0.4f, 0.8f, 1.0f, AZGAAR_PROP_FLOWER, 1},
        // Buildings (Phase 3, workstream D): placed by AzgaarSettlements on the
        // D8 plateau, never by the biome scatter.  High slopeMax (they sit on the
        // flattened centre), zero sway (static structures).
        [AZGAAR_PROP_HUT]    = {"hut", 4.0f, 6.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_HUT, 0},
        [AZGAAR_PROP_HOUSE]  = {"house", 5.0f, 8.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_HOUSE, 0},
        [AZGAAR_PROP_TOWER]  = {"tower", 8.0f, 15.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_TOWER, 0},
        [AZGAAR_PROP_WALL]   = {"wall", 4.0f, 6.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_WALL, 0},
        [AZGAAR_PROP_TEMPLE] = {"temple", 6.0f, 10.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_TEMPLE, 0},
        [AZGAAR_PROP_DOCK]   = {"dock", 2.0f, 4.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_DOCK, 0},
        [AZGAAR_PROP_GATE]   = {"gate", 8.0f, 12.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_GATE, 0},
        // Landmarks (Phase 4, workstream E): placed by AzgaarLandmarks from
        // section-35 markers, never by the biome scatter.  Static (zero sway);
        // slopeMax 1.0 since they sit on authored marker positions.  The bridge's
        // "height" scale is its deck length in metres (deck authored unit-length along Z).
        [AZGAAR_PROP_VOLCANO] =
            {"volcano", 420.0f, 850.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_VOLCANO, 0},
        [AZGAAR_PROP_LIGHTHOUSE] =
            {"lighthouse", 22.0f, 30.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_LIGHTHOUSE, 0},
        [AZGAAR_PROP_LIGHTHOUSE_CAP] =
            {"lighthouse_cap", 5.0f, 7.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_LIGHTHOUSE_CAP, 0},
        [AZGAAR_PROP_RUIN_COLUMN] =
            {"ruin_column", 2.5f, 4.5f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_RUIN_COLUMN, 0},
        [AZGAAR_PROP_RUIN_ARCH] =
            {"ruin_arch", 3.0f, 5.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_RUIN_ARCH, 0},
        [AZGAAR_PROP_MINE_FRAME] =
            {"mine_frame", 4.0f, 6.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_MINE_FRAME, 0},
        [AZGAAR_PROP_BRIDGE] =
            {"bridge", 8.0f, 40.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_BRIDGE, 0},
        // Mineral specimens share the geology scatter with rocks; a specimen
        // is hand-sized (natural catalog heights run 0.05..1.1 m), so the
        // scale range is the small-specimen band.
        [AZGAAR_PROP_MINERAL] =
            {"mineral", 0.12f, 0.45f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_MINERAL, 0},
        [AZGAAR_PROP_DUNE] =
            {"dune", 0.6f, 2.0f, 0.55f, 0.25f, 1.0f, AZGAAR_PROP_DUNE, 0},
        [AZGAAR_PROP_FARM] =
            {"farm", 4.0f, 6.0f, 0.35f, 0.0f, 0.0f, AZGAAR_PROP_FARM, 0},
        [AZGAAR_PROP_CAMP] =
            {"camp", 2.0f, 3.0f, 0.45f, 0.0f, 0.0f, AZGAAR_PROP_CAMP, 0},
        [AZGAAR_PROP_WORKSHOP] =
            {"workshop", 4.0f, 6.0f, 0.35f, 0.0f, 0.0f, AZGAAR_PROP_WORKSHOP, 0},
        [AZGAAR_PROP_MARKET] =
            {"market", 3.0f, 4.0f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_MARKET, 0},
        [AZGAAR_PROP_NPC] =
            {"npc", 1.8f, 1.8f, 1.0f, 0.0f, 0.0f, AZGAAR_PROP_NPC, 0},
    };

    // GPU LOD role for a species: 0 = near, 1 = far, 2 = no LOD (always visible),
    // 3 = far2 (second far tier), 4 = far-only (single far tier).  A tree is
    // instanced three times and azgaar_props.vert collapses the hidden sides to
    // a point by live camera distance. Shrubs use roles 0/4 so their near and
    // far meshes never overlap; trees use 0/1/3.
    static u32 propsLodRole(u32 species) {
        if (species == AZGAAR_PROP_CONIFER || species == AZGAAR_PROP_CONIFER_SNOW ||
            species == AZGAAR_PROP_DECIDUOUS || species == AZGAAR_PROP_SHRUB)
            return 0;
        if (species == AZGAAR_PROP_CONIFER_FAR || species == AZGAAR_PROP_CONIFER_SNOW_FAR ||
            species == AZGAAR_PROP_DECIDUOUS_FAR)
            return 1;
        if (species == AZGAAR_PROP_SHRUB_FAR) return 4;
        if (species == AZGAAR_PROP_CONIFER_FAR2 || species == AZGAAR_PROP_CONIFER_SNOW_FAR2 ||
            species == AZGAAR_PROP_DECIDUOUS_FAR2)
            return 3;
        return 2;
    }

    // ── Impostor atlas mapping (plans/proctree-impostors.md Phase 2) ──────────
    // Mesh rows whose per-tile instances feed a baked impostor atlas: the far2
    // row of the two-LOD trees, and the single-tier trees (acacia, palm, dead
    // tree) that have no far mesh of their own.  The atlas is baked from the
    // near-LOD species of the group (the same seed/variant), so the row maps to
    // its near species.  Keep in sync with impostorAtlasSpecies() in
    // VulkanAzgaarPropsPass.cpp.
    static const u32 NO_IMPOSTOR_SPECIES = 0xFFFFFFFFu;
    static u32 propsImpostorAtlasSpecies(u32 species) {
        switch (species) {
            case AZGAAR_PROP_CONIFER_FAR2:   return AZGAAR_PROP_CONIFER;
            case AZGAAR_PROP_CONIFER_SNOW_FAR2:
                return g_snowEnabled ? AZGAAR_PROP_CONIFER_SNOW : NO_IMPOSTOR_SPECIES;
            case AZGAAR_PROP_DECIDUOUS_FAR2: return AZGAAR_PROP_DECIDUOUS;
            case AZGAAR_PROP_ACACIA:         return AZGAAR_PROP_ACACIA;
            case AZGAAR_PROP_PALM:           return AZGAAR_PROP_PALM;
            case AZGAAR_PROP_DEAD_TREE:      return AZGAAR_PROP_DEAD_TREE;
            default:                         return NO_IMPOSTOR_SPECIES;
        }
    }


    // ── Mesh builder (procedural placeholders, all in PropsVertex layout) ──────

    struct MeshBuilder {
        std::vector<engine::PropsVertex> verts;
        u32 vertCap, vertCount;
        std::vector<u32> idx;
        u32 idxCap, idxCount;
        bool hasVertexColors = false;
    };

    static void mbEnsureCapacity(MeshBuilder* mb, u32 extraVerts, u32 extraIndices);
    static void mbSetBridgeColorSince(MeshBuilder* mb,
                                      u32 start,
                                      const float color[3],
                                      u32 texId);

    static void mbInit(MeshBuilder* mb, u32 vertCap, u32 idxCap) {
        mb->verts.resize(vertCap);
        mb->vertCap   = vertCap;
        mb->vertCount = 0;
        mb->idx.resize(idxCap);
        mb->idxCap   = idxCap;
        mb->idxCount = 0;
    }

    static void mbFree(MeshBuilder* mb) {
        mb->verts.clear();
        mb->idx.clear();
        mb->verts.shrink_to_fit();
        mb->idx.shrink_to_fit();
    }

    // [TEMP DEBUG] Dump a species builder to an OBJ file for inspection.
    static void propsDumpBuilder(const char* path, const MeshBuilder* mb) {
        FILE* f = fopen(path, "w");
        if (!f) return;
        for (u32 i = 0; i < mb->vertCount; i++) {
            const engine::PropsVertex* p = &mb->verts[i];
            fprintf(f, "v %f %f %f\n", p->position[0], p->position[1], p->position[2]);
        }
        for (u32 i = 0; i < mb->idxCount; i += 3) {
            fprintf(f, "f %u %u %u\n", mb->idx[i] + 1, mb->idx[i + 1] + 1, mb->idx[i + 2] + 1);
        }
        fclose(f);
        utils::info("azgaarProps: dumped %s (%u verts, %u idx)", path, mb->vertCount, mb->idxCount);
    }

    static u32 mbAddVert(MeshBuilder* mb,
                         float x,
                         float y,
                         float z,
                         float nx,
                         float ny,
                         float nz,
                         float u,
                         float v) {
        u32 i = mb->vertCount;
        if (i >= mb->vertCap) return (u32)-1;
        engine::PropsVertex* p = &mb->verts[i];
        p->position[0]         = x;
        p->position[1]         = y;
        p->position[2]         = z;
        p->normal[0]           = nx;
        p->normal[1]           = ny;
        p->normal[2]           = nz;
        p->uv[0]               = u;
        p->uv[1]               = v;
        p->texId               = NO_PROPS_TEX;  // procedural species: no texture
        p->color[0]            = 1.0f;          // white = tintable (receives the per-instance tint)
        p->color[1]            = 1.0f;
        p->color[2]            = 1.0f;
        mb->vertCount++;
        return i;
    }

    static void mbTri(MeshBuilder* mb, u32 a, u32 b, u32 c) {
        if (a == (u32)-1 || b == (u32)-1 || c == (u32)-1) return;
        if (mb->idxCount + 3 > mb->idxCap) return;
        mb->idx[mb->idxCount++] = a;
        mb->idx[mb->idxCount++] = b;
        mb->idx[mb->idxCount++] = c;
    }

    static void mbQuad(MeshBuilder* mb, u32 a, u32 b, u32 c, u32 d) {
        mbTri(mb, a, b, c);
        mbTri(mb, a, c, d);
    }

    // An N-sided frustum/cone ring from baseY to topY (open, side quads only).
    // Returns the first base-vertex index.
    static u32 mbCone(MeshBuilder* mb,
                      float cx,
                      float cz,
                      float baseY,
                      float topY,
                      float baseR,
                      float topR,
                      u32 sides) {
        if (sides < 3) sides = 3;
        float span = topY - baseY;
        if (span <= 0.0f) span = 0.001f;
        // Outward side normal per segment: radial part weighted by the height
        // span, vertical part by the taper (baseR > topR tilts it upward, equal
        // radii -> purely radial).  The old code baked ONE vertical normal for
        // the whole cone, which degenerated to (0,0,0) for straight cylinders
        // (tower shafts, gate posts, lighthouse lantern, ...) and handed
        // normalize() an undefined input, so those parts shaded flat/dead.
        float taper = baseR - topR;
        float inv   = 1.0f / sqrtf(span * span + taper * taper);
        float nr    = span * inv;
        float ny    = taper * inv;
        u32 ring0   = mb->vertCount;
        for (u32 s = 0; s < sides; s++) {
            float a0 = static_cast<float>(s) / static_cast<float>(sides) * 2.0f * M_PI;
            float a1 = static_cast<float>(s + 1) / static_cast<float>(sides) * 2.0f * M_PI;
            float am = 0.5f * (a0 + a1);  // segment centre: shared flat normal
            float nx = cosf(am) * nr;
            float nz = sinf(am) * nr;
            u32 b0   = mbAddVert(mb,
                                 cx + cosf(a0) * baseR,
                                 baseY,
                                 cz + sinf(a0) * baseR,
                                 nx,
                                 ny,
                                 nz,
                                 0,
                                 0);
            u32 b1   = mbAddVert(mb,
                                 cx + cosf(a1) * baseR,
                                 baseY,
                                 cz + sinf(a1) * baseR,
                                 nx,
                                 ny,
                                 nz,
                                 0,
                                 0);
            u32 t0 =
                mbAddVert(mb, cx + cosf(a0) * topR, topY, cz + sinf(a0) * topR, nx, ny, nz, 0, 1);
            u32 t1 =
                mbAddVert(mb, cx + cosf(a1) * topR, topY, cz + sinf(a1) * topR, nx, ny, nz, 0, 1);
            // Band must wind CCW from OUTSIDE (front face).  The old winding was
            // clockwise, so these sides rasterized as back faces and the
            // fragment shader' gl_FrontFacing flip inverted their normals.
            //
            // The quad splits along ONE diagonal (b0->t1).  The second tri used
            // to be (b0, t0, b1) — the OTHER diagonal — so the two tris only met
            // at the base edge and left the top corner (t0, t1, centre) of every
            // segment uncovered: a row of sky wedges under the roofline, the
            // "jagged crown" visible on the citadel tower / lighthouse.
            mbTri(mb, b0, t1, b1);
            mbTri(mb, b0, t0, t1);
        }
        // Flat top cap (so cones read solid from below).  The band interleaves
        // four verts per segment (b0, b1, t0, t1), so the top ring is NOT a
        // contiguous block: segment s' top verts sit at ring0 + 4*s + 2/3.
        // Fan the centre to the CONSECUTIVE top verts of each segment (t0->t1,
        // one segment apart) so the triangles tile the whole disc.  Fanning to
        // the next segment' t1 (4*(s+1)+3) instead makes each chord skip a
        // vertex and leaves the circular segment uncovered — a jagged crown
        // instead of a solid cap (visible on the lighthouse).
        if (topR > 0.001f) {
            u32 c = mbAddVert(mb, cx, topY, cz, 0.0f, 1.0f, 0.0f, 0.5f, 1.0f);
            for (u32 s = 0; s < sides; s++) {
                u32 t0 = ring0 + 4u * s + 2u;
                u32 t1 = ring0 + 4u * s + 3u;
                mbTri(mb, c, t1, t0);  // CCW from above (front face, normal +Y)
            }
        }
        return ring0;
    }

    // A solid cylinder (side + base + top).  Convenience wrapper over mbCone.
    static void
    mbCylinder(MeshBuilder* mb, float cx, float cz, float baseY, float topY, float r, u32 sides) {
        mbCone(mb, cx, cz, baseY, topY, r, r, sides);
        u32 c0 = mbAddVert(mb, cx, baseY, cz, 0.0f, -1.0f, 0.0f, 0.5f, 0.0f);
        for (u32 s = 0; s < sides; s++) {
            float a0 = static_cast<float>(s) / static_cast<float>(sides) * 2.0f * M_PI;
            float a1 = static_cast<float>(s + 1) / static_cast<float>(sides) * 2.0f * M_PI;
            u32 b0   = mbAddVert(mb, cx + cosf(a0) * r, baseY, cz + sinf(a0) * r, 0, -1, 0, 0, 0);
            u32 b1   = mbAddVert(mb, cx + cosf(a1) * r, baseY, cz + sinf(a1) * r, 0, -1, 0, 0, 0);
            mbTri(mb, c0, b0, b1);  // CCW from below (front face, normal -Y)
        }
    }

    // A small displaced octahedron blob (6 verts, 8 tris) — rocks / shrubs.
    // `flat` squashes it in Y. `jit` displaces each vertex radially (deterministic
    // via a salt hash) so rocks read as boulders, not crystals.
    static void
    mbBlob(MeshBuilder* mb, float cx, float cy, float cz, float r, float flat, u32 salt) {
        float ry = r * flat;
        u32 v[6];
        v[0] = mbAddVert(mb, cx, cy + ry, cz, 0, 1, 0, 0.5f, 1.0f);
        v[1] = mbAddVert(mb, cx, cy - ry, cz, 0, -1, 0, 0.5f, 0.0f);
        for (u32 k = 0; k < 4; k++) {
            float a  = static_cast<float>(k) / 4.0f * 2.0f * M_PI;
            float j  = 1.0f + 0.25f * (static_cast<float>((salt + k * 7) & 3) -
                                       1.5f);  // deterministic 0.75..1.25
            v[2 + k] = mbAddVert(mb,
                                 cx + cosf(a) * r * j,
                                 cy,
                                 cz + sinf(a) * r * j,
                                 cosf(a),
                                 0.0f,
                                 sinf(a),
                                 static_cast<float>(k),
                                 0.5f);
        }
        mbTri(mb, v[0], v[2], v[3]);
        mbTri(mb, v[0], v[3], v[4]);
        mbTri(mb, v[0], v[4], v[5]);
        mbTri(mb, v[0], v[5], v[2]);
        mbTri(mb, v[1], v[3], v[2]);
        mbTri(mb, v[1], v[4], v[3]);
        mbTri(mb, v[1], v[5], v[4]);
        mbTri(mb, v[1], v[2], v[5]);
    }

    // `count` crossed blades from the base (grass / reed).  Each blade is a short
    // strip of quads that curves outward as it rises and tapers to a point, so a
    // tuft reads as grass instead of flat cards.  Per-blade height and curl vary
    // deterministically (golden-ratio hash on the blade index, stable across
    // tiles / rebuilds) so the silhouette is uneven like real turf.
    // Verts per blade = 2*SEGS + 1 (pointed tip); tris = 2*SEGS - 1.
    static void mbBlades(MeshBuilder* mb, u32 count, float height, float halfW, float spread) {
        const u32 SEGS = 3;
        for (u32 b = 0; b < count; b++) {
            float f    = static_cast<float>(b);
            float a    = f / static_cast<float>(count) * 2.0f * M_PI + 0.3f;
            float dirX = cosf(a), dirZ = sinf(a);
            float h1 = f * 0.6180339887f + 0.13f;
            h1 -= floorf(h1);
            float h2 = f * 0.379f + 0.71f;
            h2 -= floorf(h2);
            float H    = height * (0.80f + 0.35f * h1);  // uneven blade heights
            float bend = 0.30f + 0.40f * h2;             // outward curl (rad)
            float R    = H / bend;                       // arc radius
            float bx = dirX * spread, bz = dirZ * spread;
            u32 prev0 = (u32)-1, prev1 = (u32)-1;
            for (u32 i = 0; i <= SEGS; i++) {
                float t  = static_cast<float>(i) / static_cast<float>(SEGS);
                float th = bend * t;
                float ct = cosf(th), st = sinf(th);
                float r  = R * (1.0f - ct);
                float y  = R * st;
                float cx = bx + dirX * r, cz = bz + dirZ * r;
                // Top-face normal: convex side of the outward curl (straight up at
                // the base, tilted up-inward at the tip).
                float nx = -dirX * ct, ny = st, nz = -dirZ * ct;
                if (i == SEGS) {
                    u32 tip = mbAddVert(mb, cx, y, cz, nx, ny, nz, 0.5f, 1.0f);
                    mbTri(mb, prev0, prev1, tip);
                    break;
                }
                float w = halfW * powf(1.0f - t, 1.5f);  // taper to a point
                // Pinch the very base (where the blade meets the ground) so the
                // tuft skirt reads thin; full width is reached by t = 0.25.
                w *= 0.3f + 0.7f * fminf(t / 0.25f, 1.0f);
                float px = -dirZ * w, pz = dirX * w;  // width axis
                u32 v0 = mbAddVert(mb, cx - px, y, cz - pz, nx, ny, nz, 0.0f, t);
                u32 v1 = mbAddVert(mb, cx + px, y, cz + pz, nx, ny, nz, 1.0f, t);
                if (prev0 != (u32)-1) mbQuad(mb, prev0, prev1, v1, v0);
                prev0 = v0;
                prev1 = v1;
            }
        }
    }

    // A box from baseY..topY centred at (cx, cz) with half-widths hx/hz:
    // 24 verts (4 per face, flat per-face outward normals), 12 tris.
    //
    // The old 8-vert variant reused the bottom/top corner verts for the side
    // faces, so every wall interpolated its normal between (0,-1,0) and
    // (0,1,0): one half of each wall lit like the ground (dark bounce ambient,
    // NdotL == 0 -> no sun term and no shadow fade) while the other half lit
    // like a roof (bright, shadowed) -- the "light area / dark area" split on
    // buildings.  Per-face verts with the true face normal fix the shading;
    // the corner order winds CCW from OUTSIDE so visible walls stay front
    // faces and the gl_FrontFacing flip only ever hits interior faces.
    static void
    mbBox(MeshBuilder* mb, float cx, float cz, float baseY, float topY, float hx, float hz) {
        float x0 = cx - hx, x1 = cx + hx;
        float z0 = cz - hz, z1 = cz + hz;

        struct FaceDef {
            float p[4][3];
            float n[3];
        };

        const FaceDef faces[6] = {
            {{{x1, baseY, z1}, {x1, baseY, z0}, {x1, topY, z0}, {x1, topY, z1}},
             {1.0f, 0.0f, 0.0f}},  // +x
            {{{x0, baseY, z1}, {x0, topY, z1}, {x0, topY, z0}, {x0, baseY, z0}},
             {-1.0f, 0.0f, 0.0f}},  // -x
            {{{x0, topY, z1}, {x1, topY, z1}, {x1, topY, z0}, {x0, topY, z0}},
             {0.0f, 1.0f, 0.0f}},  // +y
            {{{x0, baseY, z1}, {x1, baseY, z1}, {x1, baseY, z0}, {x0, baseY, z0}},
             {0.0f, -1.0f, 0.0f}},  // -y
            {{{x0, baseY, z0}, {x0, topY, z0}, {x1, topY, z0}, {x1, baseY, z0}},
             {0.0f, 0.0f, -1.0f}},  // -z
            {{{x0, baseY, z1}, {x1, baseY, z1}, {x1, topY, z1}, {x0, topY, z1}},
             {0.0f, 0.0f, 1.0f}},  // +z
        };
        for (u32 f = 0; f < 6; f++) {
            u32 v[4];
            for (u32 i = 0; i < 4; i++)
                v[i] = mbAddVert(mb,
                                 faces[f].p[i][0],
                                 faces[f].p[i][1],
                                 faces[f].p[i][2],
                                 faces[f].n[0],
                                 faces[f].n[1],
                                 faces[f].n[2],
                                 static_cast<float>(i & 1u),
                                 static_cast<float>(i / 2u));
            mbTri(mb, v[0], v[1], v[2]);
            mbTri(mb, v[0], v[2], v[3]);
        }
    }

    // Gable roof from a base ring (eaves at baseY) to a single ridge point at
    // (cx, topY, cz): 2 slope tris + 2 gable-end tris (4 tris total).
    static void
    mbGableRoof(MeshBuilder* mb, float cx, float cz, float baseY, float topY, float hx, float hz) {
        u32 rl = mbAddVert(mb, cx - hx, baseY, cz + hz, 0.0f, 0.6f, 0.4f, 0, 0);
        u32 rr = mbAddVert(mb, cx + hx, baseY, cz + hz, 0.0f, 0.6f, 0.4f, 1, 0);
        u32 fl = mbAddVert(mb, cx - hx, baseY, cz - hz, 0.0f, 0.6f, -0.4f, 0, 1);
        u32 fr = mbAddVert(mb, cx + hx, baseY, cz - hz, 0.0f, 0.6f, -0.4f, 1, 1);
        u32 rg = mbAddVert(mb, cx, topY, cz, 0.0f, 1.0f, 0.0f, 0.5, 1);
        mbTri(mb, rl, rr, rg);  // back slope
        mbTri(mb, fl, rg, fr);  // front slope (CCW from outside; the old (fl,fr,rg)
                                // winding rasterized as a BACK face, so the shader'
                                // gl_FrontFacing flip shaded it as the roof's dark
                                // underside -- lit only by a sun "below" the
                                // horizon, i.e. opposite of the real sun direction) (CCW from
                                // outside; the old (fl,fr,rg) winding rasterized as a BACK face, so
                                // the shader' gl_FrontFacing flip shaded it as the roof's dark
                                // underside -- lit only by a sun "below" the
                                // horizon, i.e. opposite of the real sun direction)
        mbTri(mb, fl, rl, rg);  // left gable
        mbTri(mb, fr, rg, rr);  // right gable
    }

    // Set the per-vertex texture-array index on the contiguous vertex block added
    // since `start` (e.g. a grass card that samples a grass texture).  Vertices
    // default to NO_PROPS_TEX (procedural, plain tint).
    static void mbSetTexIdSince(MeshBuilder* mb, u32 start, u32 texId) {
        for (u32 i = start; i < mb->vertCount; i++) mb->verts[i].texId = texId;
    }

    // A crossed grass card: two perpendicular quads (a "+" viewed from above), each
    // carrying the grass texture.  The texture's alpha channel is tested in the
    // fragment shader (stochasticAlphaDiscard), so only the tuft pixels survive
    // and the card reads as grass instead of a flat quad.  `aspect` is the
    // texture's width/height (the mesh is unit-height, so the card width ==
    // aspect).  `texId` selects the grass texture in the global set 0 `textures`
    // array.  `vBottom` is the V of the card's bottom edge: the card's V spans
    // [0, vBottom] instead of [0, 1] so the texture's empty bottom band is
    // trimmed and the visible tuft ends exactly at the card's base (the ground)
    // instead of floating above it (vBottom = 1.0 keeps the full texture).
    // Verts are white (tintable) so the per-instance biome tint modulates the
    // texture.  8 verts / 4 tris.
    static void buildGrassCard(MeshBuilder* mb, u32 texId, float aspect, float vBottom) {
        if (aspect <= 0.0f) aspect = 1.0f;
        if (vBottom < 0.0f) vBottom = 0.0f;
        else if (vBottom > 1.0f) vBottom = 1.0f;
        float hw  = aspect * 0.5f;  // half-width (unit height = 1)
        u32 start = mb->vertCount;
        // Quad A (along X, in the XY plane).  V=0 is the image top (blades),
        // V=1 the image bottom (empty padding) — see grassLoadTextures.
        u32 a0 = mbAddVert(mb, -hw, 0.0f, 0.0f, 0, 1, 0, 0.0f, vBottom);
        u32 a1 = mbAddVert(mb, hw, 0.0f, 0.0f, 0, 1, 0, 1.0f, vBottom);
        u32 a2 = mbAddVert(mb, hw, 1.0f, 0.0f, 0, 1, 0, 1.0f, 0.0f);
        u32 a3 = mbAddVert(mb, -hw, 1.0f, 0.0f, 0, 1, 0, 0.0f, 0.0f);
        mbQuad(mb, a0, a1, a2, a3);
        // Quad B (along Z, in the ZY plane).
        u32 b0 = mbAddVert(mb, 0.0f, 0.0f, -hw, 0, 1, 0, 0.0f, vBottom);
        u32 b1 = mbAddVert(mb, 0.0f, 0.0f, hw, 0, 1, 0, 1.0f, vBottom);
        u32 b2 = mbAddVert(mb, 0.0f, 1.0f, hw, 0, 1, 0, 1.0f, 0.0f);
        u32 b3 = mbAddVert(mb, 0.0f, 1.0f, -hw, 0, 1, 0, 0.0f, 0.0f);
        mbQuad(mb, b0, b1, b2, b3);
        mbSetTexIdSince(mb, start, texId);
    }

    static void buildReed(MeshBuilder* mb) {
        // A fuller clump reads as riparian vegetation rather than a handful
        // of isolated blades, while remaining a very cheap procedural mesh.
        mbBlades(mb, 7, 1.0f, 0.045f, 0.30f);
    }

    // ── Building placeholders (Phase 3, workstream D) ─────────────────────────
    // All at unit height (base y=0, top y=1) so the per-instance `scale` is the
    // building's real height in metres.  ~40-120 tris each (plan D11 placeholders).

    static void buildHut(MeshBuilder* mb) {
        mbBox(mb, 0, 0, 0.0f, 0.55f, 0.34f, 0.34f);        // walls
        mbGableRoof(mb, 0, 0, 0.55f, 1.0f, 0.42f, 0.42f);  // eaves overhang
    }

    static void buildHouse(MeshBuilder* mb) {
        mbBox(mb, 0, 0, 0.0f, 0.65f, 0.45f, 0.38f);
        mbGableRoof(mb, 0, 0, 0.65f, 1.0f, 0.55f, 0.48f);
    }

    // Phase 3 marker variants. These are purpose-built POI meshes, not
    // default-visible placeholders for unsupported authored records.
    static void buildInn(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        const float signColor[3] = {0.72f, 0.48f, 0.16f};
        mbBox(mb, -0.08f, 0.0f, 0.0f, 0.48f, 0.52f, 0.36f);
        mbGableRoof(mb, -0.08f, 0.0f, 0.48f, 0.95f, 0.60f, 0.42f);
        u32 start = mb->vertCount;
        mbBox(mb, 0.48f, 0.30f, 0.0f, 0.68f, 0.025f, 0.025f);
        mbBox(mb, 0.48f, 0.30f, 0.52f, 0.68f, 0.12f, 0.025f);
        mbSetBridgeColorSince(mb, start, signColor, NO_PROPS_TEX);
    }

    static void buildMerchantHouse(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        const float cloth[3] = {0.62f, 0.24f, 0.16f};
        buildHouse(mb);
        u32 start = mb->vertCount;
        mbBox(mb, 0.42f, 0.40f, 0.34f, 0.42f, 0.30f, 0.18f);
        mbSetBridgeColorSince(mb, start, cloth, NO_PROPS_TEX);
        start = mb->vertCount;
        mbBox(mb, 0.16f, 0.40f, 0.0f, 0.36f, 0.025f, 0.025f);
        mbBox(mb, 0.68f, 0.40f, 0.0f, 0.36f, 0.025f, 0.025f);
        mbSetBridgeColorSince(mb, start, cloth, NO_PROPS_TEX);
    }

    static void buildGuildHall(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        mbBox(mb, -0.12f, 0.0f, 0.0f, 0.52f, 0.52f, 0.32f);
        mbGableRoof(mb, -0.12f, 0.0f, 0.52f, 0.78f, 0.60f, 0.38f);
        mbCylinder(mb, 0.42f, 0.0f, 0.0f, 0.88f, 0.16f, 8);
        mbCone(mb, 0.42f, 0.0f, 0.88f, 1.0f, 0.20f, 0.02f, 8);
    }

    static void buildLibrary(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        mbBox(mb, 0.0f, 0.0f, 0.0f, 0.18f, 0.62f, 0.38f);
        for (u32 side = 0; side < 2u; ++side) {
            for (u32 row = 0; row < 2u; ++row) {
                const float x = side == 0u ? -0.42f : 0.42f;
                const float z = row == 0u ? -0.25f : 0.25f;
                mbCylinder(mb, x, z, 0.18f, 0.72f, 0.055f, 6);
            }
        }
        mbBox(mb, 0.0f, 0.0f, 0.72f, 1.0f, 0.68f, 0.42f);
    }

    static void buildFarm(MeshBuilder* mb) {
        const float soil[3] = {0.34f, 0.22f, 0.12f};
        const float crop[3] = {0.30f, 0.48f, 0.16f};
        const float wall[3] = {0.62f, 0.48f, 0.30f};
        const float roof[3] = {0.38f, 0.20f, 0.12f};
        u32 start = mb->vertCount;
        mbBox(mb, 0, 0, 0.0f, 0.035f, 0.85f, 0.65f);
        mbSetBridgeColorSince(mb, start, soil, NO_PROPS_TEX);
        for (u32 i = 0u; i < 5u; ++i) {
            start = mb->vertCount;
            mbBox(mb, -0.60f + static_cast<float>(i) * 0.30f, 0, 0.035f, 0.065f, 0.10f, 0.55f);
            mbSetBridgeColorSince(mb, start, crop, NO_PROPS_TEX);
        }
        start = mb->vertCount;
        mbBox(mb, 0.45f, 0, 0.035f, 0.55f, 0.22f, 0.25f);
        mbSetBridgeColorSince(mb, start, wall, NO_PROPS_TEX);
        start = mb->vertCount;
        mbGableRoof(mb, 0.45f, 0, 0.55f, 1.0f, 0.28f, 0.30f);
        mbSetBridgeColorSince(mb, start, roof, NO_PROPS_TEX);
    }

    static void buildCamp(MeshBuilder* mb) {
        const float cloth[3] = {0.48f, 0.30f, 0.16f};
        const float stone[3] = {0.30f, 0.30f, 0.28f};
        const float ember[3] = {0.85f, 0.25f, 0.06f};
        u32 start = mb->vertCount;
        mbCone(mb, -0.25f, 0, 0.0f, 0.75f, 0.42f, 0.03f, 4);
        mbSetBridgeColorSince(mb, start, cloth, NO_PROPS_TEX);
        start = mb->vertCount;
        mbCylinder(mb, 0.35f, 0.15f, 0.0f, 0.08f, 0.20f, 8);
        mbSetBridgeColorSince(mb, start, stone, NO_PROPS_TEX);
        start = mb->vertCount;
        mbCylinder(mb, 0.35f, 0.15f, 0.08f, 0.16f, 0.12f, 6);
        mbSetBridgeColorSince(mb, start, ember, NO_PROPS_TEX);
    }

    static void buildCircus(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        const float colors[3][3] = {
            {0.62f, 0.20f, 0.16f}, {0.20f, 0.42f, 0.62f}, {0.72f, 0.52f, 0.16f},
        };
        const float x[3] = {-0.32f, 0.30f, 0.0f};
        const float z[3] = {-0.12f, -0.15f, 0.32f};
        for (u32 i = 0; i < 3u; ++i) {
            u32 start = mb->vertCount;
            mbCone(mb, x[i], z[i], 0.0f, 0.72f, 0.28f, 0.02f, 6);
            mbSetBridgeColorSince(mb, start, colors[i], NO_PROPS_TEX);
        }
        const float ring[3] = {0.36f, 0.30f, 0.22f};
        u32 start = mb->vertCount;
        mbCylinder(mb, 0.0f, 0.0f, 0.0f, 0.04f, 0.12f, 12);
        mbSetBridgeColorSince(mb, start, ring, NO_PROPS_TEX);
    }

    static void buildFair(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        const float cloth[3] = {0.68f, 0.36f, 0.14f};
        const float wood[3] = {0.38f, 0.25f, 0.14f};
        u32 start = mb->vertCount;
        mbCone(mb, -0.25f, 0.0f, 0.0f, 0.70f, 0.30f, 0.02f, 6);
        mbSetBridgeColorSince(mb, start, cloth, NO_PROPS_TEX);
        start = mb->vertCount;
        mbBox(mb, 0.30f, 0.15f, 0.0f, 0.36f, 0.30f, 0.20f);
        mbSetBridgeColorSince(mb, start, wood, NO_PROPS_TEX);
        start = mb->vertCount;
        mbBox(mb, 0.30f, 0.15f, 0.36f, 0.44f, 0.34f, 0.24f);
        mbSetBridgeColorSince(mb, start, cloth, NO_PROPS_TEX);
    }

    static void buildBattlefieldCamp(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        const float cloth[3] = {0.28f, 0.25f, 0.20f};
        const float ember[3] = {0.85f, 0.25f, 0.06f};
        u32 start = mb->vertCount;
        mbCone(mb, -0.28f, 0.0f, 0.0f, 0.62f, 0.25f, 0.02f, 5);
        mbCone(mb, 0.28f, 0.12f, 0.0f, 0.55f, 0.22f, 0.02f, 5);
        mbSetBridgeColorSince(mb, start, cloth, NO_PROPS_TEX);
        start = mb->vertCount;
        mbCylinder(mb, 0.0f, -0.25f, 0.0f, 0.12f, 0.10f, 8);
        mbCylinder(mb, 0.0f, -0.25f, 0.12f, 0.20f, 0.08f, 6);
        mbSetBridgeColorSince(mb, start, ember, NO_PROPS_TEX);
    }

    static void buildWorkshop(MeshBuilder* mb) {
        const float wall[3] = {0.52f, 0.45f, 0.34f};
        const float roof[3] = {0.25f, 0.25f, 0.23f};
        const float iron[3] = {0.16f, 0.17f, 0.18f};
        u32 start = mb->vertCount;
        mbBox(mb, 0, 0, 0.0f, 0.55f, 0.60f, 0.40f);
        mbSetBridgeColorSince(mb, start, wall, NO_PROPS_TEX);
        start = mb->vertCount;
        mbGableRoof(mb, 0, 0, 0.55f, 0.85f, 0.68f, 0.48f);
        mbSetBridgeColorSince(mb, start, roof, NO_PROPS_TEX);
        start = mb->vertCount;
        mbBox(mb, 0.32f, 0.20f, 0.55f, 1.0f, 0.08f, 0.08f);
        mbSetBridgeColorSince(mb, start, iron, NO_PROPS_TEX);
        start = mb->vertCount;
        mbBox(mb, -0.72f, 0, 0.0f, 0.16f, 0.16f, 0.12f);
        mbSetBridgeColorSince(mb, start, iron, NO_PROPS_TEX);
    }

    static void buildMarket(MeshBuilder* mb) {
        // Open timber stall: four posts, a counter, and a gabled canopy. The
        // default white vertices let the authored market colour tint the stall.
        mbBox(mb, -0.48f, -0.30f, 0.0f, 0.68f, 0.045f, 0.045f);
        mbBox(mb,  0.48f, -0.30f, 0.0f, 0.68f, 0.045f, 0.045f);
        mbBox(mb, -0.48f,  0.30f, 0.0f, 0.68f, 0.045f, 0.045f);
        mbBox(mb,  0.48f,  0.30f, 0.0f, 0.68f, 0.045f, 0.045f);
        mbBox(mb, 0.0f, 0.0f, 0.22f, 0.52f, 0.16f, 0.30f);
        mbGableRoof(mb, 0.0f, 0.0f, 0.68f, 1.0f, 0.62f, 0.42f);
    }

    static void buildNpc(MeshBuilder* mb) {
        // A small, readable traveller silhouette at unit height. The instance
        // colour distinguishes journeys, patrols, and debug marker placeholders.
        mbCylinder(mb, -0.10f, 0.0f, 0.0f, 0.42f, 0.055f, 6);
        mbCylinder(mb,  0.10f, 0.0f, 0.0f, 0.42f, 0.055f, 6);
        mbBox(mb, 0.0f, 0.0f, 0.38f, 0.72f, 0.18f, 0.11f);
        mbCylinder(mb, -0.23f, 0.0f, 0.42f, 0.68f, 0.045f, 6);
        mbCylinder(mb,  0.23f, 0.0f, 0.42f, 0.68f, 0.045f, 6);
        mbBlob(mb, 0.0f, 0.84f, 0.0f, 0.14f, 1.0f, 17u);
    }

    static void buildTower(MeshBuilder* mb) {
        mbCylinder(mb, 0, 0, 0.0f, 0.8f, 0.2f, 8);
        mbCone(mb, 0, 0, 0.8f, 1.0f, 0.26f, 0.02f, 8);
    }

    static void buildWall(MeshBuilder* mb) {
        mbBox(mb, 0, 0, 0.0f, 0.85f, 0.5f, 0.12f);
        // Crenellations (merlon nubs on the top edge).
        mbBox(mb, -0.35f, 0, 0.85f, 1.0f, 0.07f, 0.12f);
        mbBox(mb, -0.12f, 0, 0.85f, 1.0f, 0.07f, 0.12f);
        mbBox(mb, 0.12f, 0, 0.85f, 1.0f, 0.07f, 0.12f);
        mbBox(mb, 0.35f, 0, 0.85f, 1.0f, 0.07f, 0.12f);
    }

    static void buildTemple(MeshBuilder* mb) {
        mbBox(mb, 0, 0, 0.0f, 0.7f, 0.30f, 0.42f);  // nave
        for (u32 c = 0; c < 4; c++) {
            float cx = (c & 1 ? 1.0f : -1.0f) * 0.20f;
            float cz = (c < 2 ? -1.0f : 1.0f) * 0.35f;
            mbCylinder(mb, cx, cz, 0.0f, 0.7f, 0.06f, 4);
        }
        mbGableRoof(mb, 0, 0, 0.7f, 1.0f, 0.38f, 0.50f);
    }

    static void buildDock(MeshBuilder* mb) {
        mbCylinder(mb, -0.45f, 0, 0.0f, 0.8f, 0.07f, 4);
        mbCylinder(mb, 0.45f, 0, 0.0f, 0.8f, 0.07f, 4);
        mbBox(mb, 0, 0, 0.8f, 1.0f, 0.55f, 0.2f);  // deck
    }

    static void buildGate(MeshBuilder* mb) {
        mbCylinder(mb, -0.45f, 0, 0.0f, 0.85f, 0.14f, 6);
        mbCylinder(mb, 0.45f, 0, 0.0f, 0.85f, 0.14f, 6);
        mbCone(mb, -0.45f, 0, 0.85f, 1.0f, 0.18f, 0.02f, 6);
        mbCone(mb, 0.45f, 0, 0.85f, 1.0f, 0.18f, 0.02f, 6);
        mbBox(mb, 0, 0, 0.85f, 1.0f, 0.55f, 0.12f);  // lintel
    }

    // ── Landmark geometry (Phase 4, workstream E) ──────────────────────────────
    // Unit-height placeholders like the buildings, EXCEPT the bridge whose unit
    // extent is length along local +Z (instance scale is deck length in metres; the
    // landmark module yaws +Z perpendicular to the river flow so it spans it).

    // A horizontal vertex ring at height y, radius r; normals tilt by (nr, ny)
    // rotated around Y.  Returns the first vertex index of the ring.
    static u32 lmRing(MeshBuilder* mb, float y, float r, float nr, float ny, u32 sides) {
        u32 first = mb->vertCount;
        for (u32 s = 0; s < sides; s++) {
            float a  = static_cast<float>(s) / static_cast<float>(sides) * 2.0f * M_PI;
            float nx = cosf(a) * nr;
            float nz = sinf(a) * nr;
            mbAddVert(mb, cosf(a) * r, y, sinf(a) * r, nx, ny, nz, 0, y);
        }
        return first;
    }

    // Quad band between two rings (equal side counts).  Winds CCW from OUTSIDE
    // so the exterior faces stay front-facing (the old winding made them back
    // faces whose normals the fragment shader' gl_FrontFacing flip inverted).
    static void lmBand(MeshBuilder* mb, u32 a, u32 b, u32 sides) {
        for (u32 s = 0; s < sides; s++) {
            u32 s1 = (s + 1u) % sides;
            mbTri(mb, a + s, b + s1, a + s1);
            mbTri(mb, a + s, b + s, a + s1);
        }
    }

    // Volcano: manual rings (mbCone's auto top cap would seal the crater).
    // Outer slope ~45 deg, rim, inner crater wall, central vent cone.
    static void buildVolcano(MeshBuilder* mb) {
        const u32 SIDES = 14;
        u32 base        = lmRing(mb, 0.0f, 1.0f, 0.76f, 0.65f, SIDES);
        u32 rim         = lmRing(mb, 1.0f, 0.24f, 0.76f, 0.65f, SIDES);
        u32 floorRing   = lmRing(mb, 0.93f, 0.17f, -0.7f, 0.7f, SIDES);    // crater wall
        u32 vent        = lmRing(mb, 0.975f, 0.05f, 0.35f, 0.94f, SIDES);  // vent cone
        u32 apex        = mbAddVert(mb, 0.0f, 0.995f, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 1.0f);
        lmBand(mb, base, rim, SIDES);
        lmBand(mb, rim, floorRing, SIDES);
        lmBand(mb, floorRing, vent, SIDES);
        for (u32 s = 0; s < SIDES; s++) {
            mbTri(mb, apex, vent + (s + 1u) % SIDES, vent + s);  // CCW from above
        }
    }

    // Lighthouse tower: tapered shaft + plinth only.  The gallery / lantern /
    // dome live in the separate cap species (azgaarLandmarks places a near-white
    // cap instance on top — per-instance tint cannot two-tone one mesh).
    static void buildLighthouse(MeshBuilder* mb) {
        mbBox(mb, 0, 0, 0.0f, 0.03f, 0.19f, 0.19f);  // base plinth
        mbCone(mb, 0, 0, 0.0f, 0.80f, 0.15f, 0.10f, 10);
    }

    // The lighthouse cap stands on the tower top: its unit height maps to the
    // top 22% of the full lighthouse (gallery deck + lantern room + dome).
    static void buildLighthouseCap(MeshBuilder* mb) {
        mbCylinder(mb, 0, 0, 0.0f, 0.364f, 0.59f, 10);      // gallery deck
        mbCylinder(mb, 0, 0, 0.364f, 0.727f, 0.386f, 8);    // lantern room
        mbCone(mb, 0, 0, 0.727f, 1.0f, 0.409f, 0.055f, 8);  // dome
    }

    // Broken column: plinth + fluted-less shaft + crumbled capital.
    static void buildRuinColumn(MeshBuilder* mb) {
        mbBox(mb, 0, 0, 0.0f, 0.06f, 0.16f, 0.16f);     // plinth
        mbCylinder(mb, 0, 0, 0.05f, 0.82f, 0.085f, 8);  // shaft
        mbBlob(mb, 0.0f, 0.84f, 0.0f, 0.10f, 0.7f, 7);  // crumbled capital
    }

    static void buildStatue(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        mbBox(mb, 0.0f, 0.0f, 0.0f, 0.12f, 0.20f, 0.20f);
        mbBox(mb, 0.0f, 0.0f, 0.12f, 0.32f, 0.12f, 0.12f);
        mbCylinder(mb, 0.0f, 0.0f, 0.32f, 0.72f, 0.07f, 8);
        mbBlob(mb, 0.0f, 0.80f, 0.0f, 0.10f, 0.8f, 19);
        mbBox(mb, -0.11f, 0.0f, 0.48f, 0.62f, 0.04f, 0.04f);
        mbBox(mb, 0.11f, 0.0f, 0.48f, 0.62f, 0.04f, 0.04f);
    }

    // Ruin arch: two uprights + lintel, plus a fallen drum and rubble at the
    // base so it reads as collapsed up close.
    static void buildRuinArch(MeshBuilder* mb) {
        mbCylinder(mb, -0.26f, 0.0f, 0.0f, 0.74f, 0.062f, 7);  // left upright
        mbCylinder(mb, 0.26f, 0.0f, 0.0f, 0.74f, 0.062f, 7);   // right upright
        mbBox(mb, 0, 0, 0.74f, 0.84f, 0.36f, 0.10f);           // lintel
        mbBox(mb, 0.05f, 0.30f, 0.0f, 0.13f, 0.26f, 0.055f);   // fallen drum
        mbBlob(mb, 0.42f, 0.10f, 0.05f, 0.09f, 0.7f, 31);      // rubble
    }

    static void buildCave(MeshBuilder* mb) {
        mbEnsureCapacity(mb, 512, 1024);
        const float dark[3] = {0.025f, 0.025f, 0.030f};
        const float rock[3] = {0.34f, 0.33f, 0.31f};
        u32 start = mb->vertCount;
        mbBox(mb, 0.0f, 0.10f, 0.0f, 0.58f, 0.22f, 0.035f);
        mbSetBridgeColorSince(mb, start, dark, NO_PROPS_TEX);
        start = mb->vertCount;
        mbBlob(mb, -0.34f, 0.32f, 0.0f, 0.38f, 1.0f, 23);
        mbBlob(mb, 0.34f, 0.32f, 0.0f, 0.38f, 1.0f, 29);
        mbBlob(mb, 0.0f, 0.68f, 0.08f, 0.36f, 0.8f, 37);
        mbSetBridgeColorSince(mb, start, rock, NO_PROPS_TEX);
    }

    // Mine adit headframe: two timber posts, crossbeam, low brace, and the rock
    // mass around the entrance.  Rock piles around it are ROCK species instances.
    static void buildMineFrame(MeshBuilder* mb) {
        mbBox(mb, -0.20f, 0.0f, 0.0f, 0.74f, 0.05f, 0.05f);  // left post
        mbBox(mb, 0.20f, 0.0f, 0.0f, 0.74f, 0.05f, 0.05f);   // right post
        mbBox(mb, 0, 0, 0.72f, 0.80f, 0.26f, 0.05f);         // crossbeam
        mbBox(mb, 0, 0, 0.30f, 0.38f, 0.24f, 0.04f);         // low brace
        mbBlob(mb, 0.0f, 0.45f, 0.10f, 0.48f, 1.0f, 17);     // adit rock mass
    }

// Timber bridge: arched deck along local +Z, unit length (scale is deck length in metres).
// Separate planks and open railings keep the silhouette readable up close;
// authored vertex colours prevent the biome/instance tint flattening the wood.
#define BRIDGE_SEG     12
    static constexpr u32 kBridgePlanks = 24;
    static constexpr float kBridgeWoodUvScaleAlong  = 6.0f;
    static constexpr float kBridgeWoodUvScaleAcross = 10.0f;

    static constexpr u32 kBridgeColliderSegments = BRIDGE_SEG;
    static constexpr u32 kBridgeRailStations     = 7;
    static constexpr u32 kBridgeRailStationStep  = BRIDGE_SEG / (kBridgeRailStations - 1);
    static constexpr float kBridgeHalfWidth      = AZGAAR_BRIDGE_HALF_WIDTH;
    static constexpr float kBridgeThickness      = 0.009f;
    static constexpr float kBridgeRailHeight     = 0.060f;
    static constexpr float kBridgeRailHalfThickness = 0.0035f;
    static constexpr float kBridgePostHalfWidth  = 0.005f;
    static constexpr float kBridgePostHalfDepth  = 0.005f;
    static constexpr float kBridgePostInset      = kBridgePostHalfWidth * 2.0f;
    static constexpr u32 kBridgeBodiesPerSegment = 1 + 2 * 2;  // deck + two rails per side
    static constexpr u32 kBridgeColliderBodyCount =
        kBridgeColliderSegments * kBridgeBodiesPerSegment;

    static float propsBridgeWidthScale(const engine::PropInstance& inst) {
        return inst.widthScale > 0.0f ? inst.widthScale : 1.0f;
    }

    static constexpr float kBridgeApproachFraction =
        1.0f / static_cast<float>(kBridgeColliderSegments);

    static float bridgeArchY(float z) {
        float q = 2.0f * z;
        float q2 = q * q;
        return kBridgeThickness + 0.10f * (1.0f - q2) * (1.0f - q2);
    }

    // Keep the central arch, but taper the end planks down to the approach.
    // The outer top is y=0, so the bank fit and road decals meet it without
    // a vertical lip; the underside extends into the bank.
    static float bridgeDeckY(float z) {
        const float halfLength = 0.5f;
        const float rampStart = halfLength - kBridgeApproachFraction;
        const float az = fabsf(z);
        if (az <= rampStart) return bridgeArchY(z);

        float t = (halfLength - az) / kBridgeApproachFraction;
        t = fmaxf(0.0f, fminf(1.0f, t));
        t = t * t * (3.0f - 2.0f * t);
        const float innerZ = z < 0.0f ? -rampStart : rampStart;
        return bridgeArchY(innerZ) * t;
    }

    static void mbSetBridgeColorSince(MeshBuilder* mb,
                                      u32 start,
                                      const float color[3],
                                      u32 texId) {
        for (u32 i = start; i < mb->vertCount; i++) {
            mb->verts[i].color[0] = color[0];
            mb->verts[i].color[1] = color[1];
            mb->verts[i].color[2] = color[2];
            mb->verts[i].texId    = texId;
        }
        mb->hasVertexColors = true;
    }

    static float bridgeUVOffset(float x, float y, float z, u32 salt) {
        u32 h = salt * 0x9e3779b9u;
        h ^= static_cast<u32>(static_cast<i32>(floorf(x * 1000.0f))) * 0x85ebca6bu;
        h ^= static_cast<u32>(static_cast<i32>(floorf(y * 1000.0f))) * 0xc2b2ae35u;
        h ^= static_cast<u32>(static_cast<i32>(floorf(z * 1000.0f))) * 0x27d4eb2fu;
        h = (h ^ (h >> 16)) * 0x7feb352du;
        h = (h ^ (h >> 15)) * 0x846ca68bu;
        h ^= h >> 16;
        return static_cast<float>(h & 0xFFFFFFu) / 16777215.0f;
    }

    static void mbBridgeSilver(engine::PropsVertex* p, float amount) {
        const float luma = 0.299f * p->color[0] + 0.587f * p->color[1] +
                           0.114f * p->color[2];
        p->color[0] += (luma * 0.98f - p->color[0]) * amount;
        p->color[1] += (luma * 1.02f - p->color[1]) * amount;
        p->color[2] += (luma * 1.10f - p->color[2]) * amount;
    }

    static float bridgeRand(u32 salt) {
        return bridgeUVOffset(0.0f, 0.0f, 0.0f, salt);
    }

    // Map each box face in local space, with U following the longest member
    // axis.  Longitudinal members keep their U coordinate continuous across
    // segments; independent planks and posts get a deterministic offset so
    // they do not all display the same grain.
    static void mbBridgeBoxUV(MeshBuilder* mb,
                              u32 start,
                              float cx,
                              float cy,
                              float cz,
                              float hx,
                              float hy,
                              float hz) {
        int grainAxis = 0;
        if (hy > hx && hy >= hz) grainAxis = 1;
        else if (hz >= hx && hz >= hy) grainAxis = 2;

        float offsetU = 0.0f;
        float offsetV = 0.0f;
        if (grainAxis == 2) {
            // Do not offset U: adjacent rail/beam segments must join seamlessly.
            offsetV = bridgeUVOffset(cx, 0.0f, 0.0f, 17u);
        } else {
            offsetU = bridgeUVOffset(cx, cy, cz, 11u);
            offsetV = bridgeUVOffset(cx, cy, cz, 29u);
        }

        for (u32 i = start; i < mb->vertCount; i++) {
            engine::PropsVertex* p = &mb->verts[i];
            float x = p->position[0];
            float y = p->position[1];
            float z = p->position[2];
            float u = 0.0f;
            float v = 0.0f;
            if (grainAxis == 0) {
                if (fabsf(p->normal[0]) > 0.5f) {
                    u = z;
                    v = y;
                } else if (fabsf(p->normal[2]) > 0.5f) {
                    u = x;
                    v = y;
                } else {
                    u = x;
                    v = z;
                }
            } else if (grainAxis == 1) {
                if (fabsf(p->normal[1]) > 0.5f) {
                    u = x;
                    v = z;
                } else if (fabsf(p->normal[2]) > 0.5f) {
                    u = y;
                    v = x;
                } else {
                    u = y;
                    v = z;
                }
            } else {
                if (fabsf(p->normal[2]) > 0.5f) {
                    u = x;
                    v = y;
                } else if (fabsf(p->normal[0]) > 0.5f) {
                    u = z;
                    v = y;
                } else {
                    u = z;
                    v = x;
                }
            }
            p->uv[0] = u * kBridgeWoodUvScaleAlong + offsetU;
            p->uv[1] = v * kBridgeWoodUvScaleAcross + offsetV;
        }
    }

    // Axis-aligned box helper with an optional slope along local Z.  The box
    // is rotated around X after mbBox emits its flat, outward-facing verts.
    static void mbBridgeBox(MeshBuilder* mb,
                            float cx,
                            float cy,
                            float cz,
                            float hx,
                            float hy,
                            float hz,
                            float slope,
                            const float color[3],
                            u32 texId) {
        mbEnsureCapacity(mb, 24, 36);
        u32 start = mb->vertCount;
        mbBox(mb, cx, cz, cy - hy, cy + hy, hx, hz);
        mbBridgeBoxUV(mb, start, cx, cy, cz, hx, hy, hz);
        float angle = -atanf(slope);
        float c     = cosf(angle);
        float s     = sinf(angle);
        for (u32 i = start; i < mb->vertCount; i++) {
            engine::PropsVertex* p = &mb->verts[i];
            float dy               = p->position[1] - cy;
            float dz               = p->position[2] - cz;
            p->position[1]         = cy + dy * c - dz * s;
            p->position[2]         = cz + dy * s + dz * c;
            float ny               = p->normal[1];
            float nz               = p->normal[2];
            p->normal[1]           = ny * c - nz * s;
            p->normal[2]           = ny * s + nz * c;
        }
        mbSetBridgeColorSince(mb, start, color, texId);
        // Baked cavity shading: exposed top faces keep their full tone, sides
        // pick up joint shadow and undersides sit in deeper occlusion.
        for (u32 i = start; i < mb->vertCount; i++) {
            engine::PropsVertex* p = &mb->verts[i];
            float ao = p->normal[1] > 0.5f ? 1.0f
                       : (p->normal[1] < -0.5f ? 0.62f : 0.80f);
            p->color[0] *= ao;
            p->color[1] *= ao;
            p->color[2] *= ao;
        }
    }

    // Shear the post ends to follow the arch while keeping its sides vertical.
    // `leanX` and `leanZ` let individual posts settle crookedly over time.
    static void mbBridgePost(MeshBuilder* mb,
                             float x,
                             float z,
                             float baseY,
                             float topY,
                             float hx,
                             float hz,
                             float slope,
                             float leanX,
                             float leanZ,
                             const float color[3],
                             u32 texId) {
        u32 start = mb->vertCount;
        float cy = (baseY + topY) * 0.5f;
        mbBridgeBox(mb,
                    x,
                    cy,
                    z,
                    hx,
                    (topY - baseY) * 0.5f,
                    hz,
                    0.0f,
                    color,
                    texId);
        float span = fmaxf(topY - baseY, 1e-4f);
        for (u32 i = start; i < mb->vertCount; i++) {
            engine::PropsVertex* p = &mb->verts[i];
            float t = fmaxf(0.0f, fminf(1.0f, (p->position[1] - baseY) / span));
            p->position[0] += leanX * t;
            p->position[1] += slope * (p->position[2] - z) + leanZ * t;
            float ny = p->normal[1];
            if (ny != 0.0f) {
                float invLength = 1.0f / sqrtf(1.0f + slope * slope);
                p->normal[1] = ny * invLength;
                p->normal[2] = -ny * slope * invLength;
            }
            // Dark, weather-checked end grain on the cut top of the post.
            if (p->normal[1] > 0.5f) {
                p->color[0] *= 0.70f;
                p->color[1] *= 0.68f;
                p->color[2] *= 0.66f;
                mbBridgeSilver(p, 0.18f);
            }
        }
    }

    // A rectangular member following the arched centreline from z0/y0 to
    // z1/y1.  hz is measured along the member before the slope rotation.
    static void mbBridgeSegment(MeshBuilder* mb,
                                float x,
                                float z0,
                                float y0,
                                float z1,
                                float y1,
                                float hx,
                                float hy,
                                const float color[3],
                                u32 texId) {
        float dz     = z1 - z0;
        float dy     = y1 - y0;
        float length = sqrtf(dz * dz + dy * dy);
        mbBridgeBox(mb,
                    x,
                    (y0 + y1) * 0.5f,
                    (z0 + z1) * 0.5f,
                    hx,
                    hy,
                    length * 0.5f,
                    dy / dz,
                    color,
                    texId);
    }

    static void mbBridgePileUV(MeshBuilder* mb,
                               u32 start,
                               float cx,
                               float cz,
                               float baseY,
                               float radius) {
        float offsetU = bridgeUVOffset(cx, baseY, cz, 43u);
        float offsetV = bridgeUVOffset(cx, baseY, cz, 59u);
        float aroundTiles = fmaxf(
            1.0f,
            floorf(2.0f * static_cast<float>(M_PI) * radius * kBridgeWoodUvScaleAcross + 0.5f));
        for (u32 i = start; i < mb->vertCount; i++) {
            engine::PropsVertex* p = &mb->verts[i];
            if (fabsf(p->normal[1]) < 0.5f) {
                float angle = atan2f(p->position[2] - cz, p->position[0] - cx);
                float around = (angle + static_cast<float>(M_PI)) /
                               (2.0f * static_cast<float>(M_PI));
                p->uv[0] = (p->position[1] - baseY) * kBridgeWoodUvScaleAlong + offsetU;
                p->uv[1] = around * aroundTiles + offsetV;
            } else {
                p->uv[0] = (p->position[0] - cx) * kBridgeWoodUvScaleAcross + offsetU;
                p->uv[1] = (p->position[2] - cz) * kBridgeWoodUvScaleAcross + offsetV;
            }
        }
    }

    static void mbBridgePile(MeshBuilder* mb,
                             float x,
                             float z,
                             float baseY,
                             float topY,
                             float radius,
                             const float color[3],
                             u32 texId) {
        const u32 sides = 8;
        mbEnsureCapacity(mb, 6 * sides + 2, 12 * sides);
        u32 start = mb->vertCount;
        mbCylinder(mb, x, z, baseY, topY, radius, sides);
        mbBridgePileUV(mb, start, x, z, baseY, radius);
        mbSetBridgeColorSince(mb, start, color, texId);
        // Waterline rot and algae creep up the lower half of each support;
        // the exposed upper timber silvers from sun and rain.
        float span = fmaxf(topY - baseY, 1e-4f);
        for (u32 i = start; i < mb->vertCount; i++) {
            engine::PropsVertex* p = &mb->verts[i];
            float h = fmaxf(0.0f, fminf(1.0f, (p->position[1] - baseY) / span));
            float wet = 1.0f - fminf(1.0f, h / 0.55f);
            wet = wet * wet;
            p->color[0] *= 1.0f - 0.62f * wet;
            p->color[1] *= 1.0f - 0.46f * wet;
            p->color[2] *= 1.0f - 0.60f * wet;
            mbBridgeSilver(p, 0.30f * (1.0f - wet));
        }
    }

    // Swept rectangular rail following the arched centreline.  Adjacent station
    // quads share their edge instead of overlapping like chained tilted boxes,
    // and `hx` is narrower than the posts so rail and post side faces are not
    // coplanar where the rail passes through a post.
    static void mbBridgeRail(MeshBuilder* mb,
                             float x,
                             float h,
                             float hx,
                             float hy,
                             float zStart,
                             float zEnd,
                             float (*deckY)(float),
                             const float color[3],
                             u32 texId) {
        mbEnsureCapacity(mb, BRIDGE_SEG * 16 + 8, BRIDGE_SEG * 24 + 4);
        const float offsetV = bridgeUVOffset(x, 0.0f, 0.0f, 17u);

        float zs[BRIDGE_SEG + 1];
        float ys[BRIDGE_SEG + 1];
        for (u32 k = 0; k <= BRIDGE_SEG; k++) {
            zs[k] = zStart + (zEnd - zStart) *
                    (static_cast<float>(k) / static_cast<float>(BRIDGE_SEG));
            ys[k] = deckY(zs[k]) + h;
        }

        auto emitFace = [&](const float p[4][3], const float n[3], float ao, float shade) {
            u32 vStart = mb->vertCount;
            u32 v[4];
            for (u32 i = 0; i < 4; i++) {
                const float uvU = fabsf(n[2]) > 0.5f
                                      ? p[i][0] * kBridgeWoodUvScaleAlong
                                      : p[i][2] * kBridgeWoodUvScaleAlong;
                const float uvV = (fabsf(n[1]) > 0.5f ? p[i][0] : p[i][1]) *
                                      kBridgeWoodUvScaleAcross +
                                  offsetV;
                v[i] = mbAddVert(mb, p[i][0], p[i][1], p[i][2], n[0], n[1], n[2], uvU, uvV);
            }
            const float shaded[3] = {color[0] * ao * shade,
                                     color[1] * ao * shade,
                                     color[2] * ao * shade};
            mbSetBridgeColorSince(mb, vStart, shaded, texId);
            mbTri(mb, v[0], v[1], v[2]);
            mbTri(mb, v[0], v[2], v[3]);
        };

        const float x0 = x - hx, x1 = x + hx;
        const float nPosX[3] = {1.0f, 0.0f, 0.0f};
        const float nNegX[3] = {-1.0f, 0.0f, 0.0f};
        for (u32 k = 0; k < BRIDGE_SEG; k++) {
            const float za = zs[k], zb = zs[k + 1];
            const float yta = ys[k] + hy, ytb = ys[k + 1] + hy;
            const float yba = ys[k] - hy, ybb = ys[k + 1] - hy;
            const float slope = (ys[k + 1] - ys[k]) / (zb - za);
            const float inv = 1.0f / sqrtf(1.0f + slope * slope);
            const float nTop[3] = {0.0f, inv, -slope * inv};
            const float nBot[3] = {0.0f, -inv, slope * inv};
            const float posX[4][3] = {
                {x1, yba, za}, {x1, yta, za}, {x1, ytb, zb}, {x1, ybb, zb}};
            const float negX[4][3] = {
                {x0, yba, za}, {x0, ybb, zb}, {x0, ytb, zb}, {x0, yta, za}};
            const float top[4][3] = {
                {x0, ytb, zb}, {x1, ytb, zb}, {x1, yta, za}, {x0, yta, za}};
            const float bot[4][3] = {
                {x0, yba, za}, {x1, yba, za}, {x1, ybb, zb}, {x0, ybb, zb}};
            const float segShade = 0.82f + 0.34f * bridgeRand(900u + k * 13u +
                                                               (h > 0.04f ? 1u : 0u) +
                                                               (x > 0.0f ? 2u : 0u));
            emitFace(posX, nPosX, 0.80f, segShade);
            emitFace(negX, nNegX, 0.80f, segShade);
            emitFace(top, nTop, 1.0f, segShade);
            emitFace(bot, nBot, 0.62f, segShade);
        }
        const float nNegZ[3] = {0.0f, 0.0f, -1.0f};
        const float nPosZ[3] = {0.0f, 0.0f, 1.0f};
        const float capStart[4][3] = {
            {x0, ys[0] - hy, zs[0]},
            {x0, ys[0] + hy, zs[0]},
            {x1, ys[0] + hy, zs[0]},
            {x1, ys[0] - hy, zs[0]}};
        const float capEnd[4][3] = {
            {x0, ys[BRIDGE_SEG] - hy, zs[BRIDGE_SEG]},
            {x1, ys[BRIDGE_SEG] - hy, zs[BRIDGE_SEG]},
            {x1, ys[BRIDGE_SEG] + hy, zs[BRIDGE_SEG]},
            {x0, ys[BRIDGE_SEG] + hy, zs[BRIDGE_SEG]}};
        emitFace(capStart, nNegZ, 0.80f, 0.90f);
        emitFace(capEnd, nPosZ, 0.80f, 0.90f);
    }

    static void buildBridge(MeshBuilder* mb, u32 woodTex, u32 plankCount, bool includeBraces) {
        const float HW = kBridgeHalfWidth;
        const float TH = kBridgeThickness;
        const float RL = kBridgeRailHeight;  // railing height (about 0.8 m on a 13 m span)
        const float railHalfThickness = kBridgeRailHalfThickness;
        const float postHalfWidth = kBridgePostHalfWidth;
        const float postHalfDepth = kBridgePostHalfDepth;
        const float plankEndGap = 0.05f / static_cast<float>(plankCount);
        const float endPostZOffset = postHalfDepth * 2.0f + plankEndGap;
        const float postInset = kBridgePostInset;
        float yv[BRIDGE_SEG + 1];
        float zv[BRIDGE_SEG + 1];
        auto deckY = [](float z) { return bridgeDeckY(z); };
        for (u32 k = 0; k <= BRIDGE_SEG; k++) {
            zv[k] = static_cast<float>(k) / static_cast<float>(BRIDGE_SEG) - 0.5f;
            yv[k] = deckY(zv[k]);
        }

        const float deckTimber[3]  = {0.24f, 0.145f, 0.082f};
        const float darkTimber[3]  = {0.115f, 0.068f, 0.034f};
        const float railTimber[3]  = {0.19f, 0.112f, 0.062f};
        const float pileTimber[3]  = {0.14f, 0.084f, 0.045f};
        const float ironColor[3]   = {0.055f, 0.040f, 0.028f};
        const u32 pileStations[3]  = {3, 6, 9};

        // Irregular seam spacing so the planks are not cookie-cutter copies.
        std::vector<float> edges(plankCount + 1);
        for (u32 p = 0; p <= plankCount; p++) {
            float base = static_cast<float>(p) / static_cast<float>(plankCount) - 0.5f;
            float jitter = (p == 0 || p == plankCount)
                               ? 0.0f
                               : (bridgeRand(400u + p * 7u) - 0.5f) * plankEndGap * 1.6f;
            edges[p] = base + jitter;
        }

        // Individual planks with uneven gaps, chipped ends, slight warp,
        // bleached walking lane and damp grime along the edge beams.
        for (u32 p = 0; p < plankCount; p++) {
            float z0 = edges[p] + plankEndGap;
            float z1 = edges[p + 1] - plankEndGap;
            float randA = bridgeRand(71u + p * 17u);
            float randB = bridgeRand(211u + p * 31u);
            float randC = bridgeRand(503u + p * 23u);
            float shade = 0.62f + 0.60f * randA;
            // Roughly half the boards are sun-silvered; a few are water-stained.
            float silver = randB > 0.45f ? 0.18f + 0.48f * (randB - 0.45f) / 0.55f : 0.0f;
            float wet = randC > 0.86f ? 0.40f : 0.0f;
            float grey = (deckTimber[0] + deckTimber[1] + deckTimber[2]) / 3.0f;
            float base[3] = {
                deckTimber[0] * (1.0f - silver) + grey * 1.05f * silver,
                deckTimber[1] * (1.0f - silver) + grey * 1.02f * silver,
                deckTimber[2] * (1.0f - silver) + grey * 0.98f * silver,
            };
            const float color[3] = {
                shade * (1.0f - 0.42f * wet) * base[0],
                shade * (1.0f - 0.42f * wet) * base[1],
                shade * (1.0f - 0.42f * wet) * base[2],
            };
            // Slightly different board heights and twist along the span.
            float lift = (randC - 0.5f) * 0.0016f;
            float tilt = (bridgeRand(701u + p * 11u) - 0.5f) * 0.0040f;
            float y0 = deckY(z0) - TH * 0.5f + lift - tilt;
            float y1 = deckY(z1) - TH * 0.5f + lift + tilt;
            // Ragged plank ends instead of a ruler-straight deck edge.
            float trimL = 0.002f + 0.014f * bridgeRand(811u + p * 13u);
            float trimR = 0.002f + 0.014f * bridgeRand(907u + p * 19u);
            if ((p * 7u) % 5u == 0u) trimL += 0.015f;
            float hx = HW - 0.5f * (trimL + trimR);
            float cx = 0.5f * (trimL - trimR);

            const u32 vStart = mb->vertCount;
            mbBridgeSegment(mb,
                            cx,
                            z0,
                            y0,
                            z1,
                            y1,
                            hx,
                            TH * 0.5f,
                            color,
                            woodTex);
            for (u32 i = vStart; i < mb->vertCount; i++) {
                engine::PropsVertex* pv = &mb->verts[i];
                float edge = fminf(1.0f, fabsf(pv->position[0]) / HW);
                float up = pv->normal[1] > 0.5f ? 1.0f : 0.0f;
                float foot = (1.0f - edge * edge) * up;
                float damp = edge * edge * edge;
                float mul = 1.0f + 0.14f * foot - 0.32f * damp;
                pv->color[0] *= mul - 0.09f * damp;
                pv->color[1] *= mul - 0.02f * damp;
                pv->color[2] *= mul - 0.06f * damp;
                mbBridgeSilver(pv, 0.28f * foot);
            }
            // Dark iron nail heads pinning each board near the edge beams.
            if (includeBraces) {
                float nailX[2] = {cx - hx + 0.013f, cx + hx - 0.013f};
                float nailZ = 0.5f * (z0 + z1);
                float nailY = 0.5f * (y0 + y1) + TH * 0.5f + 0.0004f;
                for (u32 s = 0; s < 2u; s++) {
                    if (bridgeRand(1201u + p * 5u + s * 3u) < 0.12f) continue;
                    mbBridgeBox(mb,
                                nailX[s],
                                nailY,
                                nailZ,
                                0.0011f,
                                0.0005f,
                                0.0011f,
                                0.0f,
                                ironColor,
                                NO_PROPS_TEX);
                }
            }
        }

        // Longitudinal edge beams and crossbeams give the deck a real
        // structural underside instead of a paper-thin strip.
        for (u32 side = 0; side < 2; side++) {
            float x = side ? HW - postHalfWidth - 0.0005f
                           : -HW + postHalfWidth + 0.0005f;
            for (u32 k = 0; k < BRIDGE_SEG; k++) {
                float z0 = zv[k] + (k == 0 ? plankEndGap : 0.0f);
                float z1 = zv[k + 1] - (k + 1u == BRIDGE_SEG ? plankEndGap : 0.0f);
                mbBridgeSegment(mb,
                                x,
                                z0,
                                deckY(z0) - TH - 0.004f,
                                z1,
                                deckY(z1) - TH - 0.004f,
                                0.005f,
                                0.005f,
                                darkTimber,
                                woodTex);
            }
        }
        for (u32 g = 0; g < 3; g++) {
            u32 k = pileStations[g];
            mbBridgeBox(mb,
                        0.0f,
                        yv[k] - TH - 0.006f,
                        zv[k],
                        HW + 0.006f,
                        0.006f,
                        0.006f,
                        0.0f,
                        darkTimber,
                        woodTex);
        }

        // Open timber railings: posts plus two rails, never a solid sheet.
        const u32 railStations = kBridgeRailStations;
        const float endPostBaseY = -0.24f; // continue into the bank like the piles
        const float endPostTopExtension = 0.015f; // slightly taller end caps
        for (u32 s = 0; s < railStations; s++) {
            u32 k = (s * BRIDGE_SEG) / (railStations - 1);
            const bool endPost = s == 0 || s + 1u == railStations;
            float slopeBefore = k > 0
                                    ? (yv[k] - yv[k - 1]) / (zv[k] - zv[k - 1])
                                    : (yv[1] - yv[0]) / (zv[1] - zv[0]);
            float slopeAfter = k < BRIDGE_SEG
                                   ? (yv[k + 1] - yv[k]) / (zv[k + 1] - zv[k])
                                   : slopeBefore;
            float jointSlope = (slopeBefore + slopeAfter) * 0.5f;
            const float postBase = endPost ? endPostBaseY : yv[k];
            const float postTop = yv[k] + RL +
                                  (endPost ? endPostTopExtension : 0.0f);
            float postZ = zv[k];
            if (endPost) postZ += k == 0 ? endPostZOffset : -endPostZOffset;
            for (u32 side = 0; side < 2; side++) {
                float x = side ? HW - postInset : -HW + postInset;
                float postShade = 0.78f + 0.36f * bridgeRand(1500u + s * 11u + side * 7u);
                float silver = 0.20f + 0.35f * bridgeRand(1700u + s * 13u + side * 5u);
                float grey = (railTimber[0] + railTimber[1] + railTimber[2]) / 3.0f;
                const float postColor[3] = {
                    postShade * (railTimber[0] * (1.0f - silver) + grey * 1.05f * silver),
                    postShade * (railTimber[1] * (1.0f - silver) + grey * 1.02f * silver),
                    postShade * (railTimber[2] * (1.0f - silver) + grey * 0.98f * silver),
                };
                float leanX = (bridgeRand(1900u + s * 17u + side * 3u) - 0.5f) * 0.0024f;
                float leanZ = (bridgeRand(2100u + s * 19u + side * 5u) - 0.5f) * 0.0018f;
                mbBridgePost(mb,
                             x,
                             postZ,
                             postBase,
                             postTop,
                             postHalfWidth,
                             postHalfDepth,
                             jointSlope,
                             leanX,
                             leanZ,
                             postColor,
                             woodTex);
            }
        }
        const float railHalfWidth = postHalfWidth - 0.0015f;
        for (u32 side = 0; side < 2; side++) {
            float x = side ? HW - postInset : -HW + postInset;
            for (u32 rail = 0; rail < 2; rail++) {
                float h = rail == 0 ? RL : RL * 0.52f;
                mbBridgeRail(mb,
                             x,
                             h,
                             railHalfWidth,
                             railHalfThickness,
                             zv[0] + endPostZOffset,
                             zv[BRIDGE_SEG] - endPostZOffset,
                             bridgeDeckY,
                             railTimber,
                             woodTex);
            }
        }

        // Rounded timber piles and X-bracing make the supports read as a
        // bridge structure rather than four unrelated rectangular columns.
        for (u32 g = 0; g < 3; g++) {
            u32 k = pileStations[g];
            for (u32 side = 0; side < 2; side++) {
                float x = side ? HW - 0.012f : -HW + 0.012f;
                mbBridgePile(mb, x, zv[k], -0.24f, yv[k] - TH, 0.008f, pileTimber, woodTex);
            }
        }
        if (includeBraces) {
            for (u32 side = 0; side < 2; side++) {
                float x = side ? HW - 0.012f : -HW + 0.012f;
                for (u32 bay = 0; bay < 2; bay++) {
                    u32 k0 = pileStations[bay];
                    u32 k1 = pileStations[bay + 1];
                    float top0 = yv[k0] - TH - 0.015f;
                    float top1 = yv[k1] - TH - 0.015f;
                    // Lap the braces past each other in X so their side faces
                    // are not coplanar at the crossing.
                    mbBridgeSegment(mb, x + 0.002f, zv[k0], -0.20f, zv[k1], top1, 0.0035f, 0.0035f, darkTimber, woodTex);
                    mbBridgeSegment(mb, x - 0.002f, zv[k0], top0, zv[k1], -0.20f, 0.0035f, 0.0035f, darkTimber, woodTex);
                }
            }
        }

    }

#undef BRIDGE_SEG

    // ── In-engine ProcThreeTree generation ───────────────────────────────────
    // Every vegetation/rock variant is generated by the engine's C++ port of
    // ProcThreeTree (c-engine/procedural/tree), using catalog recipes from
    // upstream v2.27.0.
    // The species table below is the variant table: `lodCount` drives the prop
    // species triple (near / far / far2), `nameCount` gives the species name per
    // variant index and `seeds` holds the manifest seeds of the authored
    // variants (0 = derive an in-range seed for extra variants).
    struct PropSpeciesGroup {
        u32 species[3];
        u32 lodCount;
        u32 nameCount;
        const char* kind;
        const char* names[8];
        u32 seeds[8];
    };

    // Variants per generated species.  Each variant is a different seed, so a
    // forest shows several silhouettes instead of one cloned tree.  This is the
    // maximum pool; ENGINE_PROCTREE_VARIANTS sets the active size.
    static const u32 kTreeVariants = 32;

    static const PropSpeciesGroup kSpeciesGroups[] = {
        {{AZGAAR_PROP_CONIFER, AZGAAR_PROP_CONIFER_FAR, AZGAAR_PROP_CONIFER_FAR2},
         3, 8, "tree",
         {"Norway Spruce", "Douglas Fir", "Scots Pine", "Blue Spruce",
          "Black Spruce", "White Spruce", "Balsam Fir", "Subalpine Fir"},
         {101, 202, 303, 404}},
        {{AZGAAR_PROP_DECIDUOUS, AZGAAR_PROP_DECIDUOUS_FAR, AZGAAR_PROP_DECIDUOUS_FAR2},
         3, 8, "tree",
         {"English Oak", "Sugar Maple", "European Beech", "American Tulip Tree",
          "Bur Oak", "Cork Oak", "Holm Oak", "Desert Ironwood"},
         {413, 731, 1907, 2903}},
        {{AZGAAR_PROP_SHRUB, AZGAAR_PROP_SHRUB_FAR, AZGAAR_PROP_SHRUB},
         2, 8, "shrub",
         {"Common Box", "Bigleaf Hydrangea", "Common Hazel", "Mountain Laurel",
          "Common Heather", "Rosemary", "Big Sagebrush", "Autumn Fern"},
         {511, 622, 733, 844, 855, 866, 877, 888}},
        {{AZGAAR_PROP_ACACIA, AZGAAR_PROP_ACACIA, AZGAAR_PROP_ACACIA},
         1, 8, "single",
         {"Flat-top Acacia", "Golden Wattle", "Fever Tree", "Marula",
          "African Baobab", "Australian Boab", "Fony Baobab", "Madagascar Baobab"},
         {915, 926, 937, 948}},
        {{AZGAAR_PROP_PALM, AZGAAR_PROP_PALM, AZGAAR_PROP_PALM},
         1, 8, "single",
         {"Coconut Palm", "Date Palm", "California Fan Palm", "Bismarck Palm",
          "Canary Island Date Palm", "Queen Palm", "Majesty Palm", "Doum Palm"},
         {1016, 1027, 1038, 1049}},
        {{AZGAAR_PROP_CACTUS, AZGAAR_PROP_CACTUS, AZGAAR_PROP_CACTUS},
         1, 8, "cactus",
         {"Golden Barrel Cactus", "Prickly Pear", "Bunny Ears Cactus", "Blue Column Cactus",
          "Beavertail Cactus", "Organ Pipe Cactus", "Old Man Cactus", "Peruvian Apple Cactus"},
         {1117, 1128, 1139, 1150}},
        {{AZGAAR_PROP_DEAD_TREE, AZGAAR_PROP_DEAD_TREE, AZGAAR_PROP_DEAD_TREE},
         1, 8, "dead",
         {"Great Basin Bristlecone Pine", "Rocky Mountain Bristlecone Pine",
          "Monterey Cypress", "Quaking Aspen", "Desert Ironwood", "Desert Oak",
          "Joshua Tree", "Dragon's Blood Tree"},
         {1218, 1229, 1240, 1251}},
        {{AZGAAR_PROP_FLOWER, AZGAAR_PROP_FLOWER, AZGAAR_PROP_FLOWER},
         1, 8, "flower",
         {"English Bluebell", "Wild Daffodil", "Crown Anemone", "Desert Five-spot",
          "Alpine Aster", "Meadow Buttercup", "Prairie Coneflower", "Purple Prairie Clover"},
         {1319, 1330, 1341, 1352}},
        {{AZGAAR_PROP_ROCK, AZGAAR_PROP_ROCK, AZGAAR_PROP_ROCK},
         1, 8, "rock",
         {"Granite Boulder", "Red Sandstone", "Volcanic Scoria", "River Basalt",
          "Desert Ironstone", "Desert Rock Arch", "Sandstone Cliff Face", "Columnar Basalt"},
         {1420, 1431, 1442, 1453}},
        // Mineral specimens: one variant per selected catalog mineral, covering
        // the crystal (pages/facets), metal and massive layouts.  They share the
        // rock LOD plan and geometry path; the variant rows carry the mineral
        // material look (see propsMineralMaterial).
        {{AZGAAR_PROP_MINERAL, AZGAAR_PROP_MINERAL, AZGAAR_PROP_MINERAL},
         1, 8, "rock",
         {"Clear Quartz Cluster", "Amethyst Cluster", "Pyrite Cubes", "Malachite",
          "Boulder Opal", "Desert Rose", "Red Spinel", "Almandine Garnet"},
         {1601, 1612, 1623, 1634}},
        {{AZGAAR_PROP_DUNE, AZGAAR_PROP_DUNE, AZGAAR_PROP_DUNE},
         1, 8, "single",
         {"Dune Thorn", "Dune Poison Bush", "Old Man Saltbush", "Sturt’s Desert Pea",
          "Saguaro", "Fishhook Barrel", "Mammillaria Cushion", "Desert Marigold"},
         {0}},
    };

    static const u32 kSpeciesGroupCount = sizeof(kSpeciesGroups) / sizeof(kSpeciesGroups[0]);

    // One generated variant: the library output normalised to unit height, plus
    // the texture-array ids of its generated bark/leaf albedo maps.
    struct PropGeneratedVariant {
        engine::proctree::Variant data;
        u32 barkTex = NO_PROPS_TEX;
        u32 leafTex = NO_PROPS_TEX;
        bool valid  = false;
    };

    static void mbEnsureCapacity(MeshBuilder* mb, u32 extraVerts, u32 extraIndices) {
        const u32 requiredVerts = mb->vertCount + extraVerts;
        if (requiredVerts > mb->vertCap) {
            const u32 newCap = requiredVerts > mb->vertCap * 2 ? requiredVerts : mb->vertCap * 2;
            mb->verts.resize(newCap);
            mb->vertCap = newCap;
        }
        const u32 requiredIndices = mb->idxCount + extraIndices;
        if (requiredIndices > mb->idxCap) {
            const u32 newCap = requiredIndices > mb->idxCap * 2 ? requiredIndices : mb->idxCap * 2;
            mb->idx.resize(newCap);
            mb->idxCap = newCap;
        }
    }

    static void appendGeneratedMesh(MeshBuilder* mb,
                                    const engine::proctree::Mesh& mesh,
                                    u32 texId,
                                    bool leaf) {
        if (mesh.positions.empty() || mesh.indices.empty()) return;
        const u32 vertexCount = static_cast<u32>(mesh.positions.size() / 3);
        const u32 indexCount  = static_cast<u32>(mesh.indices.size());
        mbEnsureCapacity(mb, vertexCount, indexCount);
        const bool hasColors = mesh.colors.size() == static_cast<size_t>(vertexCount) * 3u;
        if (hasColors) mb->hasVertexColors = true;
        const u32 base = mb->vertCount;
        for (u32 i = 0; i < vertexCount; i++) {
            const u32 vertex = mbAddVert(mb,
                      mesh.positions[i * 3],
                      mesh.positions[i * 3 + 1],
                      mesh.positions[i * 3 + 2],
                      mesh.normals[i * 3],
                      mesh.normals[i * 3 + 1],
                      mesh.normals[i * 3 + 2],
                      mesh.uvs[i * 2],
                      mesh.uvs[i * 2 + 1]);
            if (vertex == (u32)-1) return;
            mb->verts[vertex].texId = texId;
            const float part = leaf ? 1.0f : 0.5f;
            if (hasColors) {
                mb->verts[vertex].color[0] = mesh.colors[i * 3];
                mb->verts[vertex].color[1] = mesh.colors[i * 3 + 1];
                mb->verts[vertex].color[2] = mesh.colors[i * 3 + 2];
            } else {
                mb->verts[vertex].color[0] = part;
                mb->verts[vertex].color[1] = part;
                mb->verts[vertex].color[2] = part;
            }
        }
        for (u32 i = 0; i < indexCount; i++) mb->idx[mb->idxCount++] = base + mesh.indices[i];
    }

    static u32 createGeneratedTexture(const char* species,
                                      u32 seed,
                                      const char* part,
                                      u32 width,
                                      u32 height,
                                      const std::vector<u8>& rgba,
                                      bool nonColor = false) {
        if (rgba.empty() || width == 0 || height == 0) return NO_PROPS_TEX;
        if (rgba.size() != static_cast<size_t>(width) * static_cast<size_t>(height) * 4u)
            return NO_PROPS_TEX;
        utils::String name = {};
        utils::stringPrintf(&name, "proctree/%s/%u/%s", species, seed, part);
        engine::Texture* texture = engine::createTextureFromRgba(name.data,
                                                                 rgba.data(),
                                                                 width,
                                                                 height,
                                                                 nonColor);
        utils::stringDestroy(&name);
        return texture && texture->id >= 0 ? static_cast<u32>(texture->id) : NO_PROPS_TEX;
    }

    // Tileable weathered-timber PBR set for the bridge.  U follows the grain,
    // V crosses it.  Asymmetric latewood growth rings are warped by fBm and
    // deflected around knots, with anisotropic fibres, vessel pores, sun
    // bleaching and longitudinal checks.  The height field of the same
    // features drives a tangent-space normal map; roughness rides in alpha.
    // The bridge's authored part colours still multiply the albedo through
    // PROPS_VARIANT_FLAG_VERTEX_COLOR.
    static void createBridgeTexture(u32* outWood, u32* outNormalRough) {
        const u32 size = 512;
        const float invSize = 1.0f / static_cast<float>(size);
        const float tau = 2.0f * static_cast<float>(M_PI);
        std::vector<u8> wood(static_cast<size_t>(size) * size * 4u);
        std::vector<u8> normalRough(static_cast<size_t>(size) * size * 4u);
        std::vector<float> height(static_cast<size_t>(size) * size);
        std::vector<float> roughness(static_cast<size_t>(size) * size);

        auto clamp01 = [](float x) { return fmaxf(0.0f, fminf(1.0f, x)); };
        auto smoothStep = [&clamp01](float e0, float e1, float x) {
            float t = clamp01((x - e0) / (e1 - e0));
            return t * t * (3.0f - 2.0f * t);
        };
        auto hash = [](i32 x, i32 y, u32 seed) {
            u32 h = static_cast<u32>(x) * 374761393u +
                    static_cast<u32>(y) * 668265263u + seed * 1442695041u;
            h = (h ^ (h >> 13)) * 1274126177u;
            h ^= h >> 16;
            return static_cast<float>(h & 0xFFFFFFu) / 16777215.0f;
        };
        auto wrap = [](i32 value, i32 period) {
            i32 wrapped = value % period;
            return wrapped < 0 ? wrapped + period : wrapped;
        };
        auto wrapDelta = [](float d) {
            d = fmodf(d + 0.5f, 1.0f);
            if (d < 0.0f) d += 1.0f;
            return d - 0.5f;
        };
        auto noise = [&hash, &wrap](float x, float y, i32 periodX, i32 periodY, u32 seed) {
            i32 x0 = static_cast<i32>(floorf(x));
            i32 y0 = static_cast<i32>(floorf(y));
            float tx = x - static_cast<float>(x0);
            float ty = y - static_cast<float>(y0);
            tx = tx * tx * (3.0f - 2.0f * tx);
            ty = ty * ty * (3.0f - 2.0f * ty);
            float a = hash(wrap(x0, periodX), wrap(y0, periodY), seed);
            float b = hash(wrap(x0 + 1, periodX), wrap(y0, periodY), seed);
            float c = hash(wrap(x0, periodX), wrap(y0 + 1, periodY), seed);
            float d = hash(wrap(x0 + 1, periodX), wrap(y0 + 1, periodY), seed);
            float ab = a + (b - a) * tx;
            float cd = c + (d - c) * tx;
            return ab + (cd - ab) * ty;
        };
        auto fbm = [&noise](float u, float v, i32 px, i32 py, u32 seed, i32 octaves) {
            float sum = 0.0f, amp = 0.5f, norm = 0.0f;
            for (i32 o = 0; o < octaves; o++) {
                i32 periodX = px << o;
                i32 periodY = py << o;
                sum += amp * noise(u * periodX, v * periodY, periodX, periodY,
                                   seed + static_cast<u32>(o) * 101u);
                norm += amp;
                amp *= 0.5f;
            }
            return sum / norm;
        };

        struct Knot {
            float u, v, ru, rv, depth;
        };
        static const Knot kKnots[] = {
            {0.21f, 0.29f, 0.030f, 0.028f, 1.0f},
            {0.68f, 0.78f, 0.026f, 0.024f, 0.95f},
            {0.44f, 0.61f, 0.021f, 0.019f, 0.85f},
            {0.88f, 0.42f, 0.034f, 0.031f, 1.0f},
            {0.08f, 0.87f, 0.019f, 0.018f, 0.8f},
        };
        struct Check {
            float u, v, len, width;
        };
        static const Check kChecks[] = {
            {0.12f, 0.47f, 0.24f, 0.0060f},
            {0.53f, 0.11f, 0.30f, 0.0052f},
            {0.78f, 0.62f, 0.22f, 0.0064f},
            {0.35f, 0.91f, 0.26f, 0.0054f},
            {0.92f, 0.30f, 0.20f, 0.0048f},
            {0.30f, 0.15f, 0.18f, 0.0044f},
            {0.61f, 0.51f, 0.28f, 0.0056f},
            {0.05f, 0.74f, 0.32f, 0.0068f},
            {0.44f, 0.36f, 0.34f, 0.0062f},
            {0.70f, 0.04f, 0.28f, 0.0050f},
        };

        for (u32 y = 0; y < size; y++) {
            float v = static_cast<float>(y) * invSize;
            for (u32 x = 0; x < size; x++) {
                float u = static_cast<float>(x) * invSize;
                float broad = fbm(u, v, 2, 2, 0x41u, 3);
                float mottle = fbm(u, v, 2, 3, 0x91u, 3);
                float warpLow = fbm(u, v, 2, 2, 0x42u, 3) - 0.5f;
                // Gentle cathedral arcs from the flat-sawn cut across the log.
                float cathedral = sinf(u * tau + broad * 2.0f) * 0.004f;

                float knotBend = 0.0f;
                float knotCore = 0.0f;
                float knotRing = 0.0f;
                float knotCheck = 0.0f;
                float knotRim = 0.0f;
                for (const Knot& k : kKnots) {
                    float du = wrapDelta(u - k.u);
                    float dv = wrapDelta(v - k.v);
                    float nu = du / k.ru;
                    float nv = dv / k.rv;
                    float halo = expf(-(nu * nu + nv * nv) * 0.32f);
                    // Grain streamlines bow outward around the knot eye.
                    knotBend += (dv / (fabsf(dv) + k.rv * 0.25f)) * halo * k.rv * 1.3f;
                    float dist = sqrtf(nu * nu + nv * nv);
                    float core = smoothStep(1.02f, 0.62f, dist) * k.depth;
                    knotCore = fmaxf(knotCore, core);
                    knotRim = fmaxf(knotRim,
                                    smoothStep(1.18f, 1.02f, dist) *
                                    smoothStep(0.82f, 1.00f, dist) * k.depth);
                    float haloRing = smoothStep(1.95f, 0.95f, dist) * k.depth;
                    knotRing = fmaxf(knotRing,
                                     haloRing * (0.5f + 0.5f * cosf(dist * 19.0f + warpLow * 3.0f)));
                    // Thin radial check running out of the knot along the grain.
                    knotCheck = fmaxf(knotCheck,
                                      smoothStep(2.0f, 1.0f, dist) *
                                      smoothStep(k.rv * 0.10f, 0.0f, fabsf(dv)));
                }
                float vGrain = v + cathedral + knotBend + warpLow * 0.014f;

                // Asymmetric earlywood / latewood bands with per-ring width jitter.
                float ringPhase = vGrain * 24.0f + (broad - 0.5f) * 0.55f;
                float ringIdx = floorf(ringPhase);
                float phase = ringPhase - ringIdx;
                float jitter = hash(0, static_cast<i32>(ringIdx), 0x77u);
                float late = smoothStep(0.62f - 0.16f * jitter, 0.90f - 0.08f * jitter, phase) *
                             (1.0f - smoothStep(0.95f, 1.0f, phase));
                late += smoothStep(0.30f, 0.42f, phase) * 0.12f;
                float latewood = clamp01(late);

                // Continuous warped fibre lines (phase-driven rather than a
                // high-frequency lattice, which would hatch against the warp).
                float flowWarp = (fbm(u, v, 3, 6, 0x404u, 2) - 0.5f) * 1.6f;
                float fibreAmp = smoothStep(0.28f, 0.78f, fbm(u, v, 2, 8, 0x505u, 2));
                float fibre = (0.5f + 0.5f * sinf((vGrain * 72.0f + flowWarp) * tau) - 0.5f) *
                              fibreAmp + 0.5f;
                float midGrain = (0.5f + 0.5f * sinf((vGrain * 40.0f + flowWarp * 0.6f) * tau) - 0.5f) *
                                 fibreAmp + 0.5f;
                float fine = 0.5f + 0.5f * sinf((vGrain * 156.0f + flowWarp * 1.7f +
                                                 broad * 3.0f) * tau);
                float poreWave = 0.5f + 0.5f * sinf((vGrain * 110.0f + flowWarp * 1.3f) * tau);
                float poreMask = smoothStep(0.58f, 0.82f, fbm(u, v, 3, 6, 0x606u, 2));
                float pore = smoothStep(0.84f, 0.98f, poreWave) * poreMask;
                float streak = smoothStep(0.82f, 0.98f,
                                          0.5f + 0.5f * sinf((vGrain * 48.0f + flowWarp * 0.8f) * tau)) *
                               smoothStep(0.40f, 0.75f, mottle);

                float crack = knotCheck * 0.85f;
                for (const Check& c : kChecks) {
                    float taper = smoothStep(c.len, c.len * 0.20f,
                                             fabsf(wrapDelta(u - c.u)));
                    if (taper <= 0.0f) continue;
                    float wobble = (noise(u * 6.0f, c.v * 37.0f, 6, 8, 0x707u) - 0.5f) * 0.012f;
                    float dv = fabsf(wrapDelta(v - (c.v + wobble)));
                    float width = c.width * (0.35f + 0.65f * taper);
                    crack = fmaxf(crack, taper * smoothStep(width, 0.0f, dv));
                }
                float weather = smoothStep(0.42f, 0.80f, fbm(u, v, 2, 6, 0x808u, 3));
                // Dark mildew and water-stain blotches settle into the rough
                // weathered grain, giving patchy grey-green rot.
                float mildew = smoothStep(0.58f, 0.84f, fbm(u, v, 3, 4, 0x909u, 3)) *
                               (0.35f + 0.65f * weather);

                float tone = 0.86f - 0.20f * latewood
                                   - 0.20f * (mottle - 0.5f)
                                   - 0.12f * (fibre - 0.5f)
                                   - 0.08f * (midGrain - 0.5f)
                                   - 0.06f * (fine - 0.5f)
                                   - 0.10f * pore
                                   - 0.10f * streak
                                   - 0.68f * crack
                                   - 0.58f * knotCore
                                   - 0.32f * knotRim
                                   - 0.24f * knotRing
                                   + 0.02f * weather;
                tone = fmaxf(0.08f, fminf(1.0f, tone));
                // Sun bleaching pulls the exposed wood toward cool silver-grey
                // while the unweathered latewood keeps its warm brown.
                float r = 0.99f - 0.10f * latewood - 0.16f * weather;
                float g = 0.95f - 0.15f * latewood - 0.09f * weather;
                float b = 0.89f - 0.20f * latewood + 0.06f * weather;
                r *= tone;
                g *= tone;
                b *= tone;
                float knotBlend = fmaxf(0.0f, fminf(0.92f, knotCore * 0.92f));
                r += (0.24f - r) * knotBlend;
                g += (0.15f - g) * knotBlend;
                b += (0.09f - b) * knotBlend;
                float crackBlend = fmaxf(0.0f, fminf(0.94f, crack * 0.94f));
                r += (0.05f - r) * crackBlend;
                g += (0.04f - g) * crackBlend;
                b += (0.028f - b) * crackBlend;
                float mildewBlend = fmaxf(0.0f, fminf(0.65f, mildew * 0.65f));
                r += (0.14f - r) * mildewBlend;
                g += (0.16f - g) * mildewBlend;
                b += (0.11f - b) * mildewBlend;

                size_t i = (static_cast<size_t>(y) * size + x) * 4u;
                wood[i]     = static_cast<u8>(clamp01(r) * 255.0f);
                wood[i + 1] = static_cast<u8>(clamp01(g) * 255.0f);
                wood[i + 2] = static_cast<u8>(clamp01(b) * 255.0f);
                wood[i + 3] = 255;

                size_t p = static_cast<size_t>(y) * size + x;
                height[p] = 0.06f * latewood - 0.01f * (1.0f - latewood) +
                            0.035f * (fibre - 0.5f) + 0.012f * (fine - 0.5f) -
                            0.05f * pore - 0.03f * streak - 0.80f * crack +
                            0.18f * knotCore - 0.04f * knotRing - 0.05f * mildew;
                roughness[p] = fmaxf(0.62f, fminf(0.99f,
                    0.90f - 0.13f * latewood - 0.10f * knotCore +
                    0.08f * crack + 0.04f * (fibre - 0.5f) +
                    0.05f * weather + 0.06f * mildew));
            }
        }

        for (u32 y = 0; y < size; y++) {
            for (u32 x = 0; x < size; x++) {
                float hL = height[static_cast<size_t>(y) * size + wrap(static_cast<i32>(x) - 1, size)];
                float hR = height[static_cast<size_t>(y) * size + wrap(static_cast<i32>(x) + 1, size)];
                float hU = height[static_cast<size_t>(wrap(static_cast<i32>(y) - 1, size)) * size + x];
                float hD = height[static_cast<size_t>(wrap(static_cast<i32>(y) + 1, size)) * size + x];
                // Relief runs mainly across the grain (V); keep the along-grain
                // slope gentle so the normal map does not turn into ridges.
                float nx = -(hR - hL) * 0.30f;
                float ny = -(hD - hU) * 1.05f;
                float invLen = 1.0f / sqrtf(nx * nx + ny * ny + 1.0f);
                size_t i = (static_cast<size_t>(y) * size + x) * 4u;
                normalRough[i]     = static_cast<u8>((nx * invLen * 0.5f + 0.5f) * 255.0f);
                normalRough[i + 1] = static_cast<u8>((ny * invLen * 0.5f + 0.5f) * 255.0f);
                normalRough[i + 2] = static_cast<u8>((invLen * 0.5f + 0.5f) * 255.0f);
                normalRough[i + 3] = static_cast<u8>(
                    roughness[static_cast<size_t>(y) * size + x] * 255.0f);
            }
        }

        *outWood = createGeneratedTexture("bridge", 0, "wood", size, size, wood);
        *outNormalRough =
            createGeneratedTexture("bridge", 0, "normal_rough", size, size, normalRough, true);
    }

    // ── Variant disk cache ─────────────────────────────────────────────────────
    // Generated variants are a pure function of (generator version, recipe,
    // seed, LOD plan), so they are cached in `cache/trees/` next to the
    // executable (utils::platform.cacheDirectory).  The generator version is
    // part of the file name, so bumping kTreeGeneratorVersion invalidates the
    // cache automatically.
    static const u32 kTreeCacheMagic       = 0x32535450u;  // 'PTS2'
    static const u32 kTreeCacheVersion     = 6u;
    static const u32 kTreeGeneratorVersion = 6u;

    static void treeCachePutU32(std::vector<u8>& buf, u32 value) {
        const u8 bytes[4] = {static_cast<u8>(value & 0xFFu),
                             static_cast<u8>((value >> 8) & 0xFFu),
                             static_cast<u8>((value >> 16) & 0xFFu),
                             static_cast<u8>((value >> 24) & 0xFFu)};
        buf.insert(buf.end(), bytes, bytes + 4);
    }

    static void treeCachePutRaw(std::vector<u8>& buf, const void* data, size_t bytes) {
        if (bytes == 0) return;
        const u8* p = static_cast<const u8*>(data);
        buf.insert(buf.end(), p, p + bytes);
    }

    static void treeCachePutMesh(std::vector<u8>& buf, const engine::proctree::Mesh& mesh) {
        treeCachePutU32(buf, static_cast<u32>(mesh.positions.size()));
        treeCachePutU32(buf, static_cast<u32>(mesh.normals.size()));
        treeCachePutU32(buf, static_cast<u32>(mesh.uvs.size()));
        treeCachePutU32(buf, static_cast<u32>(mesh.indices.size()));
        treeCachePutU32(buf, static_cast<u32>(mesh.colors.size()));
        treeCachePutRaw(buf, mesh.positions.data(), mesh.positions.size() * sizeof(float));
        treeCachePutRaw(buf, mesh.normals.data(), mesh.normals.size() * sizeof(float));
        treeCachePutRaw(buf, mesh.uvs.data(), mesh.uvs.size() * sizeof(float));
        treeCachePutRaw(buf, mesh.indices.data(), mesh.indices.size() * sizeof(u32));
        treeCachePutRaw(buf, mesh.colors.data(), mesh.colors.size() * sizeof(float));
    }

    static void treeCachePath(char* out,
                              size_t outSize,
                              const char* treesDir,
                              const char* kind,
                              u32 variant,
                              u32 seed) {
        snprintf(out,
                 outSize,
                 "%s%s_v%u_%08x_g%u.bin",
                 treesDir,
                 kind,
                 variant,
                 seed,
                 kTreeGeneratorVersion);
    }

    static bool treeCacheSave(const char* path,
                              u32 seed,
                              const engine::proctree::Variant& variant) {
        std::vector<u8> buf;
        buf.reserve(1024);
        treeCachePutU32(buf, kTreeCacheMagic);
        treeCachePutU32(buf, kTreeCacheVersion);
        treeCachePutU32(buf, seed);
        treeCachePutU32(buf, kTreeGeneratorVersion);
        treeCachePutU32(buf, static_cast<u32>(variant.lods.size()));
        for (const engine::proctree::Lod& lod : variant.lods) {
            treeCachePutMesh(buf, lod.bark);
            treeCachePutMesh(buf, lod.leaf);
        }
        treeCachePutU32(buf, variant.barkWidth);
        treeCachePutU32(buf, variant.barkHeight);
        treeCachePutU32(buf, static_cast<u32>(variant.barkRgba.size()));
        treeCachePutRaw(buf, variant.barkRgba.data(), variant.barkRgba.size());
        treeCachePutU32(buf, variant.leafWidth);
        treeCachePutU32(buf, variant.leafHeight);
        treeCachePutU32(buf, static_cast<u32>(variant.leafRgba.size()));
        treeCachePutRaw(buf, variant.leafRgba.data(), variant.leafRgba.size());

        FILE* file = fopen(path, "wb");
        if (!file) return false;
        const bool ok = fwrite(buf.data(), 1, buf.size(), file) == buf.size();
        fclose(file);
        return ok;
    }

    struct TreeCacheReader {
        const u8* data;
        size_t size;
        size_t pos;

        bool readU32(u32& out) {
            if (pos + 4 > size) return false;
            out = static_cast<u32>(data[pos]) | (static_cast<u32>(data[pos + 1]) << 8) |
                  (static_cast<u32>(data[pos + 2]) << 16) | (static_cast<u32>(data[pos + 3]) << 24);
            pos += 4;
            return true;
        }

        bool readRaw(void* dst, size_t bytes) {
            if (pos + bytes > size) return false;
            if (bytes > 0) memcpy(dst, data + pos, bytes);
            pos += bytes;
            return true;
        }
    };

    static bool treeCacheGetMesh(TreeCacheReader& r, engine::proctree::Mesh& mesh) {
        u32 posCount = 0, normCount = 0, uvCount = 0, idxCount = 0, colorCount = 0;
        if (!r.readU32(posCount) || !r.readU32(normCount) || !r.readU32(uvCount) ||
            !r.readU32(idxCount) || !r.readU32(colorCount))
            return false;
        const u32 vertexCount = posCount / 3;
        if (posCount % 3 != 0 || normCount != vertexCount * 3 || uvCount != vertexCount * 2 ||
            idxCount % 3 != 0 || (colorCount != 0 && colorCount != vertexCount * 3))
            return false;
        mesh.positions.resize(posCount);
        mesh.normals.resize(normCount);
        mesh.uvs.resize(uvCount);
        mesh.indices.resize(idxCount);
        mesh.colors.resize(colorCount);
        if (!r.readRaw(mesh.positions.data(), posCount * sizeof(float)) ||
            !r.readRaw(mesh.normals.data(), normCount * sizeof(float)) ||
            !r.readRaw(mesh.uvs.data(), uvCount * sizeof(float)) ||
            !r.readRaw(mesh.indices.data(), idxCount * sizeof(u32)) ||
            !r.readRaw(mesh.colors.data(), colorCount * sizeof(float)))
            return false;
        for (u32 index : mesh.indices) {
            if (index >= vertexCount) return false;
        }
        return true;
    }

    static bool treeCacheGetRgba(TreeCacheReader& r,
                                 u32& width,
                                 u32& height,
                                 std::vector<u8>& rgba) {
        u32 size = 0;
        if (!r.readU32(width) || !r.readU32(height) || !r.readU32(size)) return false;
        if (static_cast<u64>(width) * height * 4u != size) return false;
        rgba.resize(size);
        return r.readRaw(rgba.data(), size);
    }

    static bool treeCacheLoad(const char* path, u32 seed, engine::proctree::Variant& out) {
        FILE* file = fopen(path, "rb");
        if (!file) return false;
        fseek(file, 0, SEEK_END);
        const long fileSize = ftell(file);
        fseek(file, 0, SEEK_SET);
        if (fileSize <= 0) {
            fclose(file);
            return false;
        }
        std::vector<u8> buf(static_cast<size_t>(fileSize));
        const bool readOk = fread(buf.data(), 1, buf.size(), file) == buf.size();
        fclose(file);
        if (!readOk) return false;

        TreeCacheReader r{buf.data(), buf.size(), 0};
        u32 magic = 0, version = 0, cachedSeed = 0, generator = 0, lodCount = 0;
        if (!r.readU32(magic) || magic != kTreeCacheMagic || !r.readU32(version) ||
            version != kTreeCacheVersion || !r.readU32(cachedSeed) || cachedSeed != seed ||
            !r.readU32(generator) || generator != kTreeGeneratorVersion ||
            !r.readU32(lodCount) || lodCount == 0 || lodCount > 8)
            return false;

        engine::proctree::Variant variant;
        variant.lods.resize(lodCount);
        for (engine::proctree::Lod& lod : variant.lods) {
            if (!treeCacheGetMesh(r, lod.bark) || !treeCacheGetMesh(r, lod.leaf)) return false;
        }
        if (!treeCacheGetRgba(r, variant.barkWidth, variant.barkHeight, variant.barkRgba) ||
            !treeCacheGetRgba(r, variant.leafWidth, variant.leafHeight, variant.leafRgba))
            return false;
        out = std::move(variant);
        return true;
    }

    // Every generated group uses the configured pool size. Single-LOD groups
    // cycle their catalog species when the pool exceeds their authored names.
    static u32 propVariantLimit(const PropSpeciesGroup& group) {
        (void)group;
        return g_treeVariantLimit;
    }

    static u32 propVariantSeed(u32 groupIndex, u32 variant) {
        const PropSpeciesGroup& group = kSpeciesGroups[groupIndex];
        if (variant < 8 && group.seeds[variant] != 0) return group.seeds[variant];
        // Extra variants: derive a seed inside the generator's [0, 999999] range
        // instead of the old hash, which clamped to 999999 for every variant.
        const u32 h = g_treeSeedBase ^ ((groupIndex + 1) * 0x9E3779B9u) ^
                      ((variant + 1) * 0x85EBCA77u);
        return (h % 999998u) + 1u;
    }

    // The library grows in its own units (a tree is tens of units tall), so the
    // mesh is normalised to unit height with its base at y=0 and its XZ centre
    // on the origin — the contract every prop builder follows.
    static void normalizeLod(engine::proctree::Mesh& mesh,
                             float scale,
                             float cx,
                             float baseY,
                             float cz) {
        for (size_t i = 0; i < mesh.positions.size(); i += 3) {
            mesh.positions[i]     = (mesh.positions[i] - cx) * scale;
            mesh.positions[i + 1] = (mesh.positions[i + 1] - baseY) * scale;
            mesh.positions[i + 2] = (mesh.positions[i + 2] - cz) * scale;
        }
    }

    static bool normalizeVariant(engine::proctree::Variant& variant) {
        engine::proctree::Mesh* reference = nullptr;
        for (engine::proctree::Lod& lod : variant.lods) {
            if (!lod.bark.positions.empty()) {
                reference = &lod.bark;
                break;
            }
            if (!lod.leaf.positions.empty()) {
                reference = &lod.leaf;
                break;
            }
        }
        if (!reference || reference->positions.size() < 3) return false;
        float bmin[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
        float bmax[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
        for (size_t i = 0; i < reference->positions.size(); i += 3) {
            for (u32 c = 0; c < 3; c++) {
                const float value = reference->positions[i + c];
                if (!std::isfinite(value)) return false;
                bmin[c] = fminf(bmin[c], value);
                bmax[c] = fmaxf(bmax[c], value);
            }
        }
        const float height = bmax[1] - bmin[1];
        if (height <= 1e-6f) return false;
        const float scale = 1.0f / height;
        const float cx    = (bmin[0] + bmax[0]) * 0.5f;
        const float cz    = (bmin[2] + bmax[2]) * 0.5f;
        for (engine::proctree::Lod& lod : variant.lods) {
            normalizeLod(lod.bark, scale, cx, bmin[1], cz);
            normalizeLod(lod.leaf, scale, cx, bmin[1], cz);
        }
        return true;
    }

    static void recomputeVariantStats(engine::proctree::Variant& variant) {
        engine::proctree::MeshStats stats{};
        for (const engine::proctree::Lod& lod : variant.lods) {
            stats.barkVertices += static_cast<u32>(lod.bark.positions.size() / 3);
            stats.barkIndices += static_cast<u32>(lod.bark.indices.size());
            stats.leafVertices += static_cast<u32>(lod.leaf.positions.size() / 3);
            stats.leafIndices += static_cast<u32>(lod.leaf.indices.size());
        }
        variant.stats = stats;
    }

    struct PropVariantTask {
        u32 groupIndex;
        u32 variant;
        u32 seed;
        const char* species;
        const char* kind;
        const engine::proctree::KindPlan* plan;
        char path[2048];
    };

    struct PropVariantOutcome {
        bool valid  = false;
        bool cached = false;
    };

    // One variant's CPU-only work (cache read, or generate + normalise + cache
    // write).  Pure: no GPU or shared state, so workers can run in parallel.
    static void generateOnePropVariant(const PropVariantTask& t,
                                       PropGeneratedVariant& slot,
                                       PropVariantOutcome& outcome,
                                       bool useCache) {
        outcome = {};
        if (useCache && treeCacheLoad(t.path, t.seed, slot.data)) {
            recomputeVariantStats(slot.data);
            outcome.valid  = true;
            outcome.cached = true;
            return;
        }
        const engine::proctree::Recipe* recipe = engine::proctree::recipeFind(t.species);
        if (!recipe ||
            !engine::proctree::generate(*recipe,
                                        t.seed,
                                        std::span<const double>(t.plan->factors, t.plan->count),
                                        slot.data))
            return;
        // The dead-tree prop group is bare wood: the generator still grows the
        // (unused) leaf cards, so drop that mesh.
        if (strcmp(t.kind, "dead") == 0) {
            for (engine::proctree::Lod& lod : slot.data.lods)
                lod.leaf = engine::proctree::Mesh{};
            recomputeVariantStats(slot.data);
        }
        if (!normalizeVariant(slot.data)) {
            slot.data = engine::proctree::Variant{};
            return;
        }
        if (useCache) treeCacheSave(t.path, t.seed, slot.data);
        outcome.valid = true;
    }

    // Generates every variant of every group up front (before the scatter), so
    // the variant table is complete when the world starts streaming tiles.  The
    // CPU half runs in parallel across cores; texture uploads stay on the main
    // thread.
    static void generatePropVariants(std::vector<PropGeneratedVariant>& out) {
        out.clear();
        out.resize(kSpeciesGroupCount * kTreeVariants);

        const char* cacheEnv = getenv("ENGINE_PROCTREE_CACHE");
        // Disk caching is enabled by default; set ENGINE_PROCTREE_CACHE=0 to
        // regenerate variants instead.
        const bool useCache = !cacheEnv ||
                              (strcmp(cacheEnv, "1") == 0 ||
                               strcmp(cacheEnv, "true") == 0 ||
                               strcmp(cacheEnv, "on") == 0);
        if (!useCache)
            utils::info("azgaarProps: ProcThreeTree disk cache disabled; regenerating variants");

        char treesDir[1024] = {};
        snprintf(treesDir,
                 sizeof(treesDir),
                 "%strees%s",
                 utils::platform.cacheDirectory,
                 utils::platform.seperator);
        if (useCache) utils::createDirectory(treesDir);

        std::vector<PropVariantTask> tasks;
        for (u32 groupIndex = 0; groupIndex < kSpeciesGroupCount; groupIndex++) {
            const PropSpeciesGroup& group          = kSpeciesGroups[groupIndex];
            const engine::proctree::KindPlan* plan = engine::proctree::kindPlanFind(group.kind);
            if (!plan) {
                utils::warn("azgaarProps: unknown ProcThreeTree kind '%s'", group.kind);
                continue;
            }
            const u32 limit = propVariantLimit(group);
            for (u32 variant = 0; variant < limit; variant++) {
                PropVariantTask t = {};
                t.groupIndex      = groupIndex;
                t.variant         = variant;
                t.seed            = propVariantSeed(groupIndex, variant);
                t.species         = group.names[variant % group.nameCount];
                t.kind            = group.kind;
                t.plan            = plan;
                treeCachePath(t.path, sizeof(t.path), treesDir, t.kind, t.variant, t.seed);
                tasks.push_back(t);
            }
        }

        std::vector<PropVariantOutcome> outcomes(tasks.size());
        const double start = utils::nanos();
        if (!tasks.empty()) {
            u32 threadCount = static_cast<u32>(utils::numberOfCores());
            if (threadCount > tasks.size()) threadCount = static_cast<u32>(tasks.size());
            if (threadCount > 1) {
                std::atomic<u32> cursor{0};
                auto worker = [&]() {
                    for (;;) {
                        const u32 index = cursor.fetch_add(1, std::memory_order_relaxed);
                        if (index >= tasks.size()) break;
                        const PropVariantTask& t = tasks[index];
                        PropGeneratedVariant& slot = out[t.groupIndex * kTreeVariants + t.variant];
                        generateOnePropVariant(t, slot, outcomes[index], useCache);
                    }
                };
                std::vector<std::thread> threads;
                threads.reserve(threadCount);
                for (u32 i = 0; i < threadCount; i++) threads.emplace_back(worker);
                for (std::thread& thread : threads) thread.join();
            } else {
                for (size_t i = 0; i < tasks.size(); i++) {
                    const PropVariantTask& t = tasks[i];
                    PropGeneratedVariant& slot = out[t.groupIndex * kTreeVariants + t.variant];
                    generateOnePropVariant(t, slot, outcomes[i], useCache);
                }
            }
        }
        const double generateMs = (utils::nanos() - start) / MILLION;

        u32 cachedCount = 0, generatedCount = 0, failedCount = 0;
        for (size_t i = 0; i < tasks.size(); i++) {
            const PropVariantTask& t   = tasks[i];
            PropGeneratedVariant& slot = out[t.groupIndex * kTreeVariants + t.variant];
            if (!outcomes[i].valid) {
                failedCount++;
                if (g_propsDebug)
                    utils::warn("azgaarProps: ProcThreeTree failed for %s variant %u",
                                t.species,
                                t.variant);
                continue;
            }
            if (outcomes[i].cached) cachedCount++;
            else generatedCount++;

            slot.barkTex = createGeneratedTexture(t.species,
                                                  t.seed,
                                                  "bark",
                                                  slot.data.barkWidth,
                                                  slot.data.barkHeight,
                                                  slot.data.barkRgba);
            slot.leafTex = createGeneratedTexture(t.species,
                                                  t.seed,
                                                  "leaf",
                                                  slot.data.leafWidth,
                                                  slot.data.leafHeight,
                                                  slot.data.leafRgba);
            const PropSpeciesGroup& group = kSpeciesGroups[t.groupIndex];
            for (u32 lod = 0; lod < group.lodCount; lod++)
                g_runtimeTextured[group.species[lod]] |= slot.leafTex != NO_PROPS_TEX;
            slot.valid = true;
            if (g_propsDebug) {
                utils::info("azgaarProps: ProcThreeTree %s variant %u seed=%u (%zu LODs)%s",
                            t.species,
                            t.variant,
                            t.seed,
                            slot.data.lods.size(),
                            outcomes[i].cached ? " cached" : "");
            }
        }
        utils::info(
            "azgaarProps: ProcThreeTree variants ready: %u cached, %u generated in %.1f ms%s",
            cachedCount,
            generatedCount,
            generateMs,
            failedCount > 0 ? " (some variants failed)" : "");
    }

    // Which group/LOD a prop species is generated as, or false for hand-written
    // species.
    static bool propSpeciesLod(u32 species, u32* outGroup, u32* outLod) {
        for (u32 g = 0; g < kSpeciesGroupCount; g++) {
            for (u32 lod = 0; lod < kSpeciesGroups[g].lodCount; lod++) {
                if (kSpeciesGroups[g].species[lod] == species) {
                    *outGroup = g;
                    *outLod   = lod;
                    return true;
                }
            }
        }
        return false;
    }

    // Mineral material look for one generated variant (catalog minerals only).
    // Fills the PROPS_VARIANT_FLAG_MINERAL* bits and the clarity / metalness /
    // roughness scalars (upstream mineralUniforms() rules); leaves everything
    // zero for non-mineral recipes.
    static void propsMineralMaterial(u32 species,
                                     u32 variant,
                                     u32* outFlags,
                                     float* outClarity,
                                     float* outMetal,
                                     float* outRough) {
        *outFlags   = 0;
        *outClarity = 0.0f;
        *outMetal   = 0.0f;
        *outRough   = 0.0f;
        u32 groupIndex = 0, lod = 0;
        if (!propSpeciesLod(species, &groupIndex, &lod)) return;
        const PropSpeciesGroup& group = kSpeciesGroups[groupIndex];
        if (group.nameCount == 0) return;
        const engine::proctree::MineralLook* look =
            engine::proctree::mineralFind(group.names[variant % group.nameCount]);
        if (!look) return;
        const bool whole =
            strcmp(look->layout, "solid") == 0 || strcmp(look->layout, "botryoid") == 0;
        const bool rounded = strcmp(look->layout, "balls") == 0 ||
                             strcmp(look->layout, "nodule") == 0 ||
                             strcmp(look->form, "puff") == 0;
        *outFlags = PROPS_VARIANT_FLAG_MINERAL;
        if (!whole) *outFlags |= PROPS_VARIANT_FLAG_MINERAL_PAGES;
        if (!(whole || rounded)) *outFlags |= PROPS_VARIANT_FLAG_MINERAL_FACETS;
        *outClarity = static_cast<float>(look->clarity);
        *outMetal   = static_cast<float>(look->metal);
        *outRough   = static_cast<float>(look->rough);
    }

    // Vertex/index budget for one (species, variant) builder.  The generator
    // reports its exact output size, so a generated species never overflows its
    // builder (which would silently drop geometry).
    static void propsMeshCaps(const PropGeneratedVariant* generated,
                              u32 species,
                              u32 variant,
                              u32 defaultVertCap,
                              u32 defaultIdxCap,
                              u32* outVertCap,
                              u32* outIdxCap) {
        *outVertCap = defaultVertCap;
        *outIdxCap  = defaultIdxCap;
        if (!generated || variant >= kTreeVariants) return;
        u32 groupIndex = 0, lod = 0;
        if (!propSpeciesLod(species, &groupIndex, &lod)) return;
        if (variant >= propVariantLimit(kSpeciesGroups[groupIndex])) return;
        const PropGeneratedVariant& g = generated[groupIndex * kTreeVariants + variant];
        if (!g.valid || lod >= g.data.lods.size()) return;
        const engine::proctree::Lod& mesh = g.data.lods[lod];
        *outVertCap = static_cast<u32>(mesh.bark.positions.size() / 3 +
                                       mesh.leaf.positions.size() / 3);
        *outIdxCap  = static_cast<u32>(mesh.bark.indices.size() + mesh.leaf.indices.size());
    }

    // ── Merged mesh buffer + variant metadata ─────────────────────────────────

    // Records the cull sphere (AABB circumsphere, unit space) for one variant row.
    static void propsStoreVariantSphere(u32 row, const float bmin[3], const float bmax[3]) {
        for (u32 c = 0; c < 3; c++) {
            g_variantSphereC[row * 3 + c] = (bmin[c] + bmax[c]) * 0.5f;
        }
        float hx              = (bmax[0] - bmin[0]) * 0.5f;
        float hy              = (bmax[1] - bmin[1]) * 0.5f;
        float hz              = (bmax[2] - bmin[2]) * 0.5f;
        g_variantSphereR[row] = sqrtf(hx * hx + hy * hy + hz * hz);
    }

    static void buildAllMeshes(std::vector<engine::PropVariantRange>& outVariants,
                               u32& outVariantCount,
                               u32& outVertCount,
                               u32& outVertCap,
                               u32& outIdxCount,
                               u32& outIdxCap,
                               std::vector<engine::PropsVertex>& outVerts,
                               std::vector<u32>& outIdx) {
        // Build each species into a temp builder, track the total, then concatenate.
        // One builder per (species, variant): most species use variant 0 only,
        // grass has one card per texture, and the generated tree species grow one
        // mesh per seed, so a forest mixes silhouettes instead of cloning one.
        static const u32 kMaxVariants = kTreeVariants;
        static_assert(kGrassTexCount <= kTreeVariants,
                      "grass textures exceed the variant builder slots");
        static const u32 kVertCap = 256;
        static const u32 kIdxCap  = 640;  // initial procedural-mesh budget; builders may grow

        grassLoadTextures();
        memset(g_runtimeTextured, 0, sizeof(g_runtimeTextured));

        // Generate every ProcThreeTree variant up front.  The generator reports
        // its exact vertex/index counts, so the builders are sized from the real
        // output below and no geometry is ever dropped for lack of room.
        std::vector<PropGeneratedVariant> generated;
        generatePropVariants(generated);
        u32 bridgeWoodTex = NO_PROPS_TEX;
        u32 bridgeNormalTex = NO_PROPS_TEX;
        createBridgeTexture(&bridgeWoodTex, &bridgeNormalTex);
        g_runtimeTextured[AZGAAR_PROP_BRIDGE] = bridgeWoodTex != NO_PROPS_TEX;

        MeshBuilder builders[AZGAAR_PROP_COUNT][kMaxVariants];
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            for (u32 v = 0; v < kMaxVariants; v++) {
                u32 vertCap = kVertCap, idxCap = kIdxCap;
                propsMeshCaps(generated.data(), s, v, kVertCap, kIdxCap, &vertCap, &idxCap);
                mbInit(&builders[s][v], vertCap, idxCap);
            }
        }
        // Grass: one crossed card per loaded texture, compacted into variant
        // order (variant index == position among the valid textures).
        u32 grassValid = 0;
        for (u32 i = 0; i < kGrassTexCount; i++) {
            if (g_grassTexIds[i] == NO_PROPS_TEX) continue;
            buildGrassCard(&builders[AZGAAR_PROP_GRASS_TUFT][grassValid],
                           g_grassTexIds[i],
                           g_grassAspects[i],
                           g_grassBottomVs[i]);
            grassValid++;
        }

        // Generated vegetation and rocks: one mesh per (group, variant, LOD).
        // The near and *_FAR builders of a group share the variant's seed, so
        // variant v is the same tree at different bark tessellations.
        for (u32 groupIndex = 0; groupIndex < kSpeciesGroupCount; groupIndex++) {
            const PropSpeciesGroup& group = kSpeciesGroups[groupIndex];
            const u32 limit = propVariantLimit(group);
            for (u32 variant = 0; variant < limit; variant++) {
                const PropGeneratedVariant& g = generated[groupIndex * kTreeVariants + variant];
                if (!g.valid || g.data.lods.size() < group.lodCount) continue;
                for (u32 lod = 0; lod < group.lodCount; lod++) {
                    const u32 speciesId = group.species[lod];
                    if (speciesId >= AZGAAR_PROP_COUNT) continue;
                    appendGeneratedMesh(
                        &builders[speciesId][variant], g.data.lods[lod].bark, g.barkTex, false);
                    appendGeneratedMesh(
                        &builders[speciesId][variant], g.data.lods[lod].leaf, g.leafTex, true);
                }
            }
        }

        buildReed(&builders[AZGAAR_PROP_REED][0]);
        buildHut(&builders[AZGAAR_PROP_HUT][0]);
        buildHouse(&builders[AZGAAR_PROP_HOUSE][0]);
        buildInn(&builders[AZGAAR_PROP_HOUSE][1]);
        buildMerchantHouse(&builders[AZGAAR_PROP_HOUSE][2]);
        buildGuildHall(&builders[AZGAAR_PROP_HOUSE][3]);
        buildLibrary(&builders[AZGAAR_PROP_HOUSE][4]);
        buildFarm(&builders[AZGAAR_PROP_FARM][0]);
        buildCamp(&builders[AZGAAR_PROP_CAMP][0]);
        buildCircus(&builders[AZGAAR_PROP_CAMP][1]);
        buildFair(&builders[AZGAAR_PROP_CAMP][2]);
        buildBattlefieldCamp(&builders[AZGAAR_PROP_CAMP][3]);
        buildWorkshop(&builders[AZGAAR_PROP_WORKSHOP][0]);
        if (getenv("ENGINE_AZGAAR_ECONOMIC_DISABLED") == nullptr)
            buildMarket(&builders[AZGAAR_PROP_MARKET][0]);
        buildNpc(&builders[AZGAAR_PROP_NPC][0]);
        buildTower(&builders[AZGAAR_PROP_TOWER][0]);
        buildWall(&builders[AZGAAR_PROP_WALL][0]);
        buildTemple(&builders[AZGAAR_PROP_TEMPLE][0]);
        buildDock(&builders[AZGAAR_PROP_DOCK][0]);
        buildGate(&builders[AZGAAR_PROP_GATE][0]);
        buildVolcano(&builders[AZGAAR_PROP_VOLCANO][0]);
        buildLighthouse(&builders[AZGAAR_PROP_LIGHTHOUSE][0]);
        buildLighthouseCap(&builders[AZGAAR_PROP_LIGHTHOUSE_CAP][0]);
        buildRuinColumn(&builders[AZGAAR_PROP_RUIN_COLUMN][0]);
        buildStatue(&builders[AZGAAR_PROP_RUIN_COLUMN][1]);
        buildRuinArch(&builders[AZGAAR_PROP_RUIN_ARCH][0]);
        buildCave(&builders[AZGAAR_PROP_RUIN_ARCH][1]);
        buildMineFrame(&builders[AZGAAR_PROP_MINE_FRAME][0]);
        buildBridge(&builders[AZGAAR_PROP_BRIDGE][0], bridgeWoodTex, kBridgePlanks, true);
        buildBridge(&builders[AZGAAR_PROP_BRIDGE][1], bridgeWoodTex, kBridgePlanks * 2u, false);

        if (getenv("ENGINE_AZGAAR_PROPS_DEBUG")) {
            utils::info("azgaarProps: Phase 5 NPC mesh verts=%u indices=%u triangles=%u",
                        builders[AZGAAR_PROP_NPC][0].vertCount,
                        builders[AZGAAR_PROP_NPC][0].idxCount,
                        builders[AZGAAR_PROP_NPC][0].idxCount / 3u);
            const u32 poiVariants[][2] = {
                {AZGAAR_PROP_HOUSE, 1u}, {AZGAAR_PROP_HOUSE, 2u},
                {AZGAAR_PROP_HOUSE, 3u}, {AZGAAR_PROP_HOUSE, 4u},
                {AZGAAR_PROP_CAMP, 1u}, {AZGAAR_PROP_CAMP, 2u}, {AZGAAR_PROP_CAMP, 3u},
                {AZGAAR_PROP_RUIN_COLUMN, 1u}, {AZGAAR_PROP_RUIN_ARCH, 1u},
            };
            u32 poiVerts = 0u, poiIndices = 0u;
            for (const auto& row : poiVariants) {
                poiVerts += builders[row[0]][row[1]].vertCount;
                poiIndices += builders[row[0]][row[1]].idxCount;
            }
            utils::info("azgaarProps: Phase 3 POI variants=9 verts=%u indices=%u geometry-bytes=%u",
                        poiVerts, poiIndices, poiVerts * 48u + poiIndices * 4u);
        }

        // [TEMP DEBUG]
        if (getenv("ENGINE_AZGAAR_PROPS_DUMP")) {
            propsDumpBuilder("/tmp/props_lighthouse.obj", &builders[AZGAAR_PROP_LIGHTHOUSE][0]);
            propsDumpBuilder("/tmp/props_lighthouse_cap.obj",
                             &builders[AZGAAR_PROP_LIGHTHOUSE_CAP][0]);
            propsDumpBuilder("/tmp/props_tower.obj", &builders[AZGAAR_PROP_TOWER][0]);
            propsDumpBuilder("/tmp2/props_conifer.obj", &builders[AZGAAR_PROP_CONIFER][0]);
            propsDumpBuilder("/tmp2/props_conifer_far.obj", &builders[AZGAAR_PROP_CONIFER_FAR][0]);
            propsDumpBuilder("/tmp2/props_shrub.obj", &builders[AZGAAR_PROP_SHRUB][0]);
            propsDumpBuilder("/tmp2/props_dead_tree.obj", &builders[AZGAAR_PROP_DEAD_TREE][0]);
            propsDumpBuilder("/tmp2/props_deciduous.obj", &builders[AZGAAR_PROP_DECIDUOUS][0]);
            propsDumpBuilder("/tmp2/props_deciduous_far.obj",
                             &builders[AZGAAR_PROP_DECIDUOUS_FAR][0]);
        }

        // Per-species variant slot counts: 1 for the hand-written species,
        // overridden for grass and the generated tree species.  Count only
        // contiguous, non-empty variants; a failed species leaves empty slots
        // that are skipped instead of producing empty draws.
        u32 realCount[AZGAAR_PROP_COUNT] = {};
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            u32 count = 0;
            while (count < kMaxVariants && builders[s][count].idxCount > 0) count++;
            realCount[s] = count;
            g_variantCount[s] = count;
        }
        g_variantCount[AZGAAR_PROP_GRASS_TUFT] = grassValid;
        realCount[AZGAAR_PROP_GRASS_TUFT]     = grassValid;

        // Snow species reuse the ordinary conifer mesh rows. Their variant
        // counts participate in scatter/LOD grouping, while realCount stays
        // zero so no duplicate vertices or indices enter the merged buffers.
        const u32 coniferSpecies[3] = {
            AZGAAR_PROP_CONIFER, AZGAAR_PROP_CONIFER_FAR, AZGAAR_PROP_CONIFER_FAR2};
        const u32 snowSpecies[3] = {
            AZGAAR_PROP_CONIFER_SNOW, AZGAAR_PROP_CONIFER_SNOW_FAR,
            AZGAAR_PROP_CONIFER_SNOW_FAR2};
        if (g_snowEnabled) {
            for (u32 lod = 0; lod < 3; lod++)
                g_variantCount[snowSpecies[lod]] = g_variantCount[coniferSpecies[lod]];
        }

        u32 totalVerts = 0, totalIdx = 0;
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            const u32 real = realCount[s];
            if (g_variantCount[s] == 0) continue;
            for (u32 v = 0; v < real; v++) {
                totalVerts += builders[s][v].vertCount;
                totalIdx += builders[s][v].idxCount;
            }
        }
        outVerts.resize(totalVerts);
        outIdx.resize(totalIdx);
        engine::PropsVertex* mergedVerts = outVerts.data();
        u32* mergedIdx                   = outIdx.data();
        u32 vOff = 0, iOff = 0;
        u32 spIdxOffset[AZGAAR_PROP_COUNT][kMaxVariants];
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            const u32 real = realCount[s];
            if (real == 0) continue;
            for (u32 v = 0; v < real; v++) {
                spIdxOffset[s][v] = iOff;
                const u32 vc      = builders[s][v].vertCount;
                const u32 ic      = builders[s][v].idxCount;
                memcpy(mergedVerts + vOff,
                       builders[s][v].verts.data(),
                       sizeof(engine::PropsVertex) * vc);
                for (u32 k = 0; k < ic; k++) {
                    mergedIdx[iOff + k] = builders[s][v].idx[k] + vOff;
                }
                vOff += vc;
                iOff += ic;
            }
        }

        // Build the flat (species, variant) metadata table (+ cull spheres).
        u32 totalRows = 0;
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) totalRows += g_variantCount[s];
        outVariants.resize(totalRows);
        g_variantColliderRadius.assign(totalRows, 0.0f);
        engine::PropVariantRange* variants = outVariants.data();
        g_variantSphereC.assign(3 * totalRows, 0.0f);
        g_variantSphereR.assign(totalRows, 0.0f);
        g_variantSphereRows = totalRows;
        u32 row             = 0;
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            const u32 real = realCount[s];
            if (real == 0) continue;
            // One row per variant (grass = one card per texture, generated
            // trees = one mesh per seed).  The scatter picks a variant
            // deterministically per instance, so a field mixes silhouettes.
            for (u32 v = 0; v < real; v++) {
                const MeshBuilder& mb = builders[s][v];
                engine::PropVariantRange* vr = &variants[row];
                vr->species                  = s;
                vr->variant                  = v;
                vr->indexOffset              = spIdxOffset[s][v];
                vr->indexCount               = mb.idxCount;
                float bmin[3]                = {1e9f, 1e9f, 1e9f};
                float bmax[3]                = {-1e9f, -1e9f, -1e9f};
                for (u32 k = 0; k < mb.vertCount; k++) {
                    for (u32 c = 0; c < 3; c++) {
                        float val = mb.verts[k].position[c];
                        if (val < bmin[c]) bmin[c] = val;
                        if (val > bmax[c]) bmax[c] = val;
                    }
                }
                for (u32 c = 0; c < 3; c++) {
                    vr->boundsMin[c] = bmin[c];
                    vr->boundsMax[c] = bmax[c];
                }
                // Capsule radius for trees / cacti, from the lowest 15% of the
                // unit-height mesh (canopy cards start higher).  Clamped so a
                // stray low branch cannot turn a tree into a fat cylinder.
                // Rocks use a box from boundsMin/Max instead (radius stays 0).
                float colliderRadius = 0.0f;
                if (propsSpeciesIsCapsuleCollider(s)) {
                    float maxR = 0.0f;
                    for (u32 k = 0; k < mb.vertCount; k++) {
                        const float* p = mb.verts[k].position;
                        if (p[1] <= 0.15f) {
                            float r = sqrtf(p[0] * p[0] + p[2] * p[2]);
                            if (r > maxR) maxR = r;
                        }
                    }
                    if (maxR <= 0.0f) maxR = 0.05f;
                    colliderRadius = fminf(fmaxf(maxR, 0.03f), 0.45f);
                }
                g_variantColliderRadius[row] = colliderRadius;
                vr->swayFactor = kSpecies[s].sway;
                vr->playerPush = kSpecies[s].playerPush;
                vr->flags      = kSpecies[s].flags;
                if (mb.hasVertexColors) vr->flags |= PROPS_VARIANT_FLAG_VERTEX_COLOR;
                vr->lodRole    = propsLodRole(s);
                vr->mineralClarity = 0.0f;
                vr->mineralMetal   = 0.0f;
                vr->mineralRough   = 0.0f;
                vr->cullDistance   = propsCullDist(s);
                vr->detailNormalTex =
                    s == AZGAAR_PROP_BRIDGE ? bridgeNormalTex : NO_PROPS_TEX;
                u32 mineralFlags = 0;
                propsMineralMaterial(s,
                                     v,
                                     &mineralFlags,
                                     &vr->mineralClarity,
                                     &vr->mineralMetal,
                                     &vr->mineralRough);
                vr->flags |= mineralFlags;
                propsStoreVariantSphere(row, bmin, bmax);
                row++;
            }
        }

        // Append snow metadata rows that alias the corresponding conifer
        // index ranges, bounds and cull spheres. Only the material flag and
        // species identity differ; geometry storage is shared.
        if (g_snowEnabled) {
            for (u32 lod = 0; lod < 3; lod++) {
                const u32 sourceSpecies = coniferSpecies[lod];
                const u32 targetSpecies = snowSpecies[lod];
                u32 sourceRow = 0;
                for (u32 s = 0; s < sourceSpecies; s++) sourceRow += realCount[s];
                for (u32 v = 0; v < realCount[sourceSpecies]; v++) {
                    const engine::PropVariantRange* source = &outVariants[sourceRow + v];
                    engine::PropVariantRange* target = &outVariants[row++];
                    *target = *source;
                    target->species = targetSpecies;
                    target->variant = v;
                    target->flags |= PROPS_VARIANT_FLAG_SNOW;
                    target->lodRole = propsLodRole(targetSpecies);
                    target->cullDistance = propsCullDist(targetSpecies);
                    target->swayFactor = kSpecies[targetSpecies].sway;
                    target->playerPush = kSpecies[targetSpecies].playerPush;
                    const u32 targetRow = row - 1u;
                    g_variantColliderRadius[targetRow] = g_variantColliderRadius[sourceRow + v];
                    for (u32 c = 0; c < 3; c++)
                        g_variantSphereC[targetRow * 3u + c] = g_variantSphereC[(sourceRow + v) * 3u + c];
                    g_variantSphereR[targetRow] = g_variantSphereR[sourceRow + v];
                }
            }
        }

        outVertCount    = totalVerts;
        outIdxCount     = totalIdx;
        outVertCap      = totalVerts;
        outIdxCap       = totalIdx;
        outVariantCount = totalRows;

        // [TEMP DEBUG] merged mesh dump
        if (getenv("ENGINE_AZGAAR_PROPS_DUMP")) {
            FILE* fm = fopen("/tmp/props_merged.idx.bin", "wb");
            if (fm) {
                fwrite(outIdx.data(), sizeof(u32), outIdx.size(), fm);
                fclose(fm);
            }
            FILE* fv = fopen("/tmp/props_merged_verts.txt", "w");
            if (fv) {
                for (u32 i = 0; i < outVertCount; i++) {
                    const engine::PropsVertex* p = &outVerts[i];
                    fprintf(fv, "%d %f %f %f\n", i, p->position[0], p->position[1], p->position[2]);
                }
                fclose(fv);
            }
            FILE* ft = fopen("/tmp/props_merged_variants.txt", "w");
            if (ft) {
                for (u32 r = 0; r < outVariantCount; r++) {
                    const engine::PropVariantRange* vr = &outVariants[r];
                    fprintf(ft,
                            "row=%u species=%u variant=%u idxOff=%u idxCnt=%u bmin=(%f,%f,%f) "
                            "bmax=(%f,%f,%f) sway=%.2f flags=%u lod=%u\n",
                            r,
                            vr->species,
                            vr->variant,
                            vr->indexOffset,
                            vr->indexCount,
                            vr->boundsMin[0],
                            vr->boundsMin[1],
                            vr->boundsMin[2],
                            vr->boundsMax[0],
                            vr->boundsMax[1],
                            vr->boundsMax[2],
                            vr->swayFactor,
                            vr->flags,
                            vr->lodRole);
                }
                fclose(ft);
            }
            utils::info("azgaarProps: dumped merged mesh (%u verts, %u idx, %u variant rows)",
                        outVertCount,
                        outIdxCount,
                        outVariantCount);
            FILE* fr = fopen("/tmp/props_merged_verts_raw.bin", "wb");
            if (fr) {
                fwrite(outVerts.data(), sizeof(engine::PropsVertex), outVerts.size(), fr);
                fclose(fr);
            }
        }

        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            for (u32 v = 0; v < kMaxVariants; v++) {
                mbFree(&builders[s][v]);
            }
        }
    }

    // ── Deterministic RNG + fBm clumping noise (world-anchored) ────────────────

    static u32 propsHash3(u32 a, u32 b, u32 c) {
        u32 h = a * 0x8da6b343u ^ b * 0xc2b2ae35u ^ c * 0x27d4eb2fu;
        h     = (h ^ (h >> 15)) * 0x2c1b3c6du;
        h     = (h ^ (h >> 12)) * 0x297a2d39u;
        return h ^ (h >> 15);
    }

    static u64 propsInstanceHash(const engine::PropInstance* instances, u32 count) {
        u64 hash = 1469598103934665603ull;
        for (u32 i = 0u; i < count; ++i) {
            const u8* bytes = reinterpret_cast<const u8*>(&instances[i]);
            for (size_t k = 0u; k < sizeof(engine::PropInstance); ++k) {
                hash ^= bytes[k];
                hash *= 1099511628211ull;
            }
        }
        return hash;
    }

    // Stable [0,1) random from a tile seed + texel index + salt.  Pure function of
    // (mapSeed, tileX, tileZ, texX, texZ, salt) → eviction + regeneration is
    // bit-identical.
    static float propsRand(u32 tileSeed, u32 tx, u32 tz, u32 salt) {
        u32 h = propsHash3(tileSeed ^ (tx * 0x9E3779B9u) ^ (tz * 0x85EBCA77u), salt, 0x9E3779B9u);
        return static_cast<float>(h >> 8) / 16777216.0f;
    }

    // Two-octave value noise in WORLD space (lattice 10 m / 20 m) for the
    // vegetation clumping gate (plan workstream B step 5).  Fixed seed so the
    // patch pattern is map-stable.  Output in [0,1].
    static const u32 kFbmSeed = 0x9E3779B9u;

    static float valueNoise10(float x, float z, u32 seed) {
        i32 xi   = static_cast<i32>(floorf(x));
        i32 zi   = static_cast<i32>(floorf(z));
        float xf = x - static_cast<float>(xi);
        float zf = z - static_cast<float>(zi);
        float u  = xf * xf * (3.0f - 2.0f * xf);
        float v  = zf * zf * (3.0f - 2.0f * zf);
        u32 kx = static_cast<u32>(xi), kz = static_cast<u32>(zi);
        float a = static_cast<float>((propsHash3(kx, kz, seed) >> 8) & 0xFFFFFF) / 16777216.0f;
        float b = static_cast<float>((propsHash3(kx + 1, kz, seed) >> 8) & 0xFFFFFF) / 16777216.0f;
        float c = static_cast<float>((propsHash3(kx, kz + 1, seed) >> 8) & 0xFFFFFF) / 16777216.0f;
        float d =
            static_cast<float>((propsHash3(kx + 1, kz + 1, seed) >> 8) & 0xFFFFFF) / 16777216.0f;
        float top    = a + (b - a) * u;
        float bottom = c + (d - c) * u;
        return top + (bottom - top) * v;  // [0,1]
    }

    static float propsClumpNoise(float wx, float wz) {
        float n = 0.6f * valueNoise10(wx * 0.1f, wz * 0.1f, kFbmSeed);
        n += 0.3f * valueNoise10(wx * 0.05f, wz * 0.05f, kFbmSeed + 1013904223u);
        return n;  // ~[0,0.9]
    }

    // Vegetation colour variation.  The old single scalar jitter only scaled the
    // uniform biome tint, so a dense field of grass read as one flat mint-green
    // carpet (identical hue everywhere).  Three stacked signals break that up:
    //   1. Coarse world-anchored patch noise (~50 / ~125 m octaves): open ground
    //      shows clumps of lighter/darker turf at a scale the eye registers.
    //   2. Per-instance brightness jitter (±25% at jitter = 1).
    //   3. Per-channel micro-shifts: individual plants drift toward yellowed or
    //      blue-green instead of merely brightening/darkening (the two classic
    //      dry/fresh grass extremes).
    // `jitter` scales the per-instance deviation (terms 2./3.): 1.0 keeps trees
    // subtle, grass passes a larger value so neighbouring tufts clearly differ.
    // Every term is a pure function of world position + tile seed (world-anchored
    // noise for 1., hashed texel randoms for 2./3.), so eviction + regeneration
    // stays bit-identical (determinism contract).
    // `saltBase` must leave the next three salt values free (+1..+3).
    static void propsVegetationColor(const AzgaarWorld* world,
                                     u32 biome,
                                     float wx,
                                     float wz,
                                     u32 tileSeed,
                                     u32 tx,
                                     u32 tz,
                                     u32 saltBase,
                                     float out[3],
                                     float jitter = 1.0f) {
        float bc[3];
        azgaarWorldBiomeColor(world, biome, bc);
        float n     = 0.6f * valueNoise10(wx * 0.02f, wz * 0.02f, 0x51A7435Fu) +
                      0.4f * valueNoise10(wx * 0.008f, wz * 0.008f, 0x51A7435Fu + 1013904223u);
        float patch = 0.78f + 0.44f * n;  // ~±22% field-scale clumps
        float r0    = propsRand(tileSeed, tx, tz, saltBase);
        float r1    = propsRand(tileSeed, tx, tz, saltBase + 1u);
        float r2    = propsRand(tileSeed, tx, tz, saltBase + 2u);
        float r3    = propsRand(tileSeed, tx, tz, saltBase + 3u);
        float j     = (1.0f + (2.0f * r0 - 1.0f) * 0.25f * jitter) * patch;  // brightness
        float jr    = 1.0f + (2.0f * r1 - 1.0f) * 0.18f * jitter;            // dry/yellowed drift
        float jg    = 1.0f + (2.0f * r2 - 1.0f) * 0.10f * jitter;
        float jb    = 1.0f + (2.0f * r3 - 1.0f) * 0.25f * jitter;  // fresh blue-green drift
        out[0]      = bc[0] * j * jr;
        out[1]      = bc[1] * j * jg;
        out[2]      = bc[2] * j * jb;
    }

    // A tintable, TEXTURED canopy multiplies the leaf texture by the per-instance
    // colour, so that colour has to set the hue without stealing the texture's
    // brightness (same reasoning as kGrassTintScale).  The FMG biome colours are
    // map-icon greens - Temperate rainforest is #409c43 = (0.25,0.61,0.26) -
    // which crush albedo when multiplied raw: red drops to a quarter and the
    // canopy reads as flat, dark, cool green.  Upstream's viewer instead uses a
    // pure white leaf tint (ash_medium: leaves.tint = 0xFFFFFF) and lets the
    // sprig texture carry the colour.
    //
    // So: normalise the tint to its strongest channel (hue preserved, value
    // restored), then pull it most of the way back to white so the biome still
    // reads as a hue shift without dominating the texture.
    static void propsCanopyTintToTexture(float color[3]) {
        float m = fmaxf(color[0], fmaxf(color[1], color[2]));
        if (m > 1e-4f) {
            const float s = 1.0f / m;
            color[0] *= s;
            color[1] *= s;
            color[2] *= s;
        }
        // The biome still has to read as a hue (taiga vs rainforest vs savanna),
        // but only as a hue: the reference viewer's leaf tint is pure white, so
        // the texture carries the value.  0.35 keeps a visible biome shift for a
        // ~4/255 brightness cost.
        const float kHueMix = 0.35f;  // 1 = biome colour as-is, 0 = pure white
        color[0] = 1.0f + (color[0] - 1.0f) * kHueMix;
        color[1] = 1.0f + (color[1] - 1.0f) * kHueMix;
        color[2] = 1.0f + (color[2] - 1.0f) * kHueMix;
    }

    // ── Road distance hash (section-37 routes, "no trees on roads" gate) ──────
    // A coarse uniform-grid hash of road centreline points (world space, `bucket`
    // m buckets).  Query checks the 3x3 neighbourhood for any point within `maxD`.
    struct RoadHash {
        u32 bucket;               // bucket edge (m)
        float invBucket;          // 1 / bucket
        float minX, minZ;         // world-space origin of bucket (0,0)
        u32 gridW, gridH;         // bucket grid dimensions
        std::vector<u32> starts;  // bucket -> index into points (0 = empty)
        u32 bucketCount;
        std::vector<float> pts;  // [x, z] pairs
        u32 pointCount;
    };

    static void roadHashBuild(RoadHash* rh, const AzgaarWorld* world, float bucket) {
        *rh = RoadHash{};
        if (!world || world->routeCount == 0) return;
        rh->bucket    = static_cast<u32>(bucket);
        rh->invBucket = 1.0f / bucket;
        // Count land routes (roads + trails; searoutes have no ground clearance).
        u32 totalPoints = 0;
        for (u32 r = 0; r < world->routeCount; r++) {
            const AzgaarRoute* route = &world->routes[r];
            if (route->group == AZGAAR_ROUTE_SEAROUTE) continue;
            totalPoints += route->pointCount;
        }
        if (totalPoints == 0) return;
        rh->pointCount = totalPoints;
        rh->pts.resize(2 * totalPoints);

        // World extent → bucket grid dimensions (map is metres; use a padded box).
        float halfW =
            static_cast<float>(world->widthPx * 0.5) * static_cast<float>(world->metersPerPixel) +
            512.0f;
        float halfH =
            static_cast<float>(world->heightPx * 0.5) * static_cast<float>(world->metersPerPixel) +
            512.0f;
        rh->minX        = -halfW;  // map is centred at world origin
        rh->minZ        = -halfH;
        u32 gridW       = static_cast<u32>(2.0f * halfW / bucket) + 1u;
        u32 gridH       = static_cast<u32>(2.0f * halfH / bucket) + 1u;
        rh->gridW       = gridW;
        rh->gridH       = gridH;
        rh->bucketCount = gridW * gridH;
        rh->starts.assign(rh->bucketCount, 0);

        // Two passes: count points per bucket, prefix-sum to starts, then place.
        std::vector<u32> counts(rh->bucketCount, 0);
        u32 write = 0;
        for (u32 r = 0; r < world->routeCount; r++) {
            const AzgaarRoute* route = &world->routes[r];
            if (route->group == AZGAAR_ROUTE_SEAROUTE) continue;
            for (u32 p = 0; p < route->pointCount; p++) {
                float wx, wz;
                azgaarMapToWorld(world, route->points[p].x, route->points[p].y, &wx, &wz);
                i32 bx = static_cast<i32>((wx - rh->minX) * rh->invBucket);
                i32 bz = static_cast<i32>((wz - rh->minZ) * rh->invBucket);
                if (bx < 0) bx = 0;
                if (bz < 0) bz = 0;
                if (bx >= static_cast<i32>(gridW)) bx = static_cast<i32>(gridW) - 1;
                if (bz >= static_cast<i32>(gridH)) bz = static_cast<i32>(gridH) - 1;
                u32 b                  = static_cast<u32>(bz) * gridW + static_cast<u32>(bx);
                rh->pts[write * 2]     = wx;
                rh->pts[write * 2 + 1] = wz;
                counts[b]++;
                write++;
            }
        }
        u32 acc = 0;
        for (u32 b = 0; b < rh->bucketCount; b++) {
            rh->starts[b] = acc;
            acc += counts[b];
        }
        // Second pass: place each point into its bucket (stable order not required).
        std::vector<u32> cursor(rh->starts.begin(), rh->starts.end());
        write = 0;
        for (u32 r = 0; r < world->routeCount; r++) {
            const AzgaarRoute* route = &world->routes[r];
            if (route->group == AZGAAR_ROUTE_SEAROUTE) continue;
            for (u32 p = 0; p < route->pointCount; p++) {
                float wx, wz;
                azgaarMapToWorld(world, route->points[p].x, route->points[p].y, &wx, &wz);
                i32 bx = static_cast<i32>((wx - rh->minX) * rh->invBucket);
                i32 bz = static_cast<i32>((wz - rh->minZ) * rh->invBucket);
                if (bx < 0) bx = 0;
                if (bz < 0) bz = 0;
                if (bx >= static_cast<i32>(gridW)) bx = static_cast<i32>(gridW) - 1;
                if (bz >= static_cast<i32>(gridH)) bz = static_cast<i32>(gridH) - 1;
                u32 b                      = static_cast<u32>(bz) * gridW + static_cast<u32>(bx);
                rh->pts[cursor[b] * 2]     = wx;
                rh->pts[cursor[b] * 2 + 1] = wz;
                cursor[b]++;
            }
        }
    }

    // True when (wx, wz) is within `maxD` metres of any road centreline point.
    static bool roadNear(RoadHash* rh, float wx, float wz, float maxD) {
        if (!rh || rh->pointCount == 0) return false;
        u32 gridW = rh->gridW, gridH = rh->gridH;
        if (gridW == 0 || gridH == 0) return false;
        i32 bx      = static_cast<i32>((wx - rh->minX) * rh->invBucket);
        i32 bz      = static_cast<i32>((wz - rh->minZ) * rh->invBucket);
        float d2max = maxD * maxD;
        for (i32 oz = -1; oz <= 1; oz++) {
            for (i32 ox = -1; ox <= 1; ox++) {
                i32 nx = bx + ox, nz = bz + oz;
                if (nx < 0 || nz < 0 || nx >= static_cast<i32>(gridW) ||
                    nz >= static_cast<i32>(gridH))
                    continue;
                u32 b  = static_cast<u32>(nz) * gridW + static_cast<u32>(nx);
                u32 lo = rh->starts[b];
                u32 hi = (b + 1 < rh->bucketCount) ? rh->starts[b + 1] : rh->pointCount;
                for (u32 i = lo; i < hi; i++) {
                    float dx = rh->pts[i * 2] - wx;
                    float dz = rh->pts[i * 2 + 1] - wz;
                    if (dx * dx + dz * dz < d2max) return true;
                }
            }
        }
        return false;
    }

    // ── Road + settlement vegetation clear mask ─────────────────────────────
    // The same R8 mask is uploaded to the procedural grass pass and sampled by
    // the CPU scatter. Zero marks a road or a settlement footprint; 255 is open
    // ground. Rasterizing segments (rather than only route points) also covers
    // the space between widely spaced route controls.
    static constexpr u32 kVegetationMaskMaxSize = 8192u;
    static constexpr float kVegetationMaskTargetMeters = 8.0f;
    static constexpr float kVegetationRoadClearRadius = 20.0f;
    static constexpr float kVegetationSettlementMargin = 30.0f;
    static std::vector<u8> g_vegetationClearMask;
    static u32 g_vegetationMaskW;
    static u32 g_vegetationMaskH;
    static float g_vegetationMaskMinX;
    static float g_vegetationMaskMinZ;
    static float g_vegetationMaskMaxX;
    static float g_vegetationMaskMaxZ;
    static float g_vegetationMaskSizeX;
    static float g_vegetationMaskSizeZ;

    // Clear a capsule around a route segment. A zero-length segment is a disc,
    // which also handles isolated route points without a special case.
    static void vegetationMaskClearSegment(float ax, float az, float bx, float bz, float radius) {
        if (g_vegetationClearMask.empty() || radius <= 0.0f) return;
        const float texelX = g_vegetationMaskSizeX / g_vegetationMaskW;
        const float texelZ = g_vegetationMaskSizeZ / g_vegetationMaskH;
        const float expandedRadius = radius + 0.5f * sqrtf(texelX * texelX + texelZ * texelZ);
        const float minWX = fminf(ax, bx) - expandedRadius;
        const float maxWX = fmaxf(ax, bx) + expandedRadius;
        const float minWZ = fminf(az, bz) - expandedRadius;
        const float maxWZ = fmaxf(az, bz) + expandedRadius;
        i32 x0 = static_cast<i32>(floorf((minWX - g_vegetationMaskMinX) /
                                        g_vegetationMaskSizeX * g_vegetationMaskW));
        i32 x1 = static_cast<i32>(ceilf((maxWX - g_vegetationMaskMinX) /
                                       g_vegetationMaskSizeX * g_vegetationMaskW));
        i32 z0 = static_cast<i32>(floorf((minWZ - g_vegetationMaskMinZ) /
                                        g_vegetationMaskSizeZ * g_vegetationMaskH));
        i32 z1 = static_cast<i32>(ceilf((maxWZ - g_vegetationMaskMinZ) /
                                       g_vegetationMaskSizeZ * g_vegetationMaskH));
        if (x1 < 0 || z1 < 0 || x0 >= static_cast<i32>(g_vegetationMaskW) ||
            z0 >= static_cast<i32>(g_vegetationMaskH)) return;
        x0 = x0 < 0 ? 0 : x0;
        z0 = z0 < 0 ? 0 : z0;
        x1 = x1 >= static_cast<i32>(g_vegetationMaskW) ? static_cast<i32>(g_vegetationMaskW) - 1 : x1;
        z1 = z1 >= static_cast<i32>(g_vegetationMaskH) ? static_cast<i32>(g_vegetationMaskH) - 1 : z1;

        const float ex = bx - ax;
        const float ez = bz - az;
        const float len2 = ex * ex + ez * ez;
        // Include the farthest of the four texels surrounding any point in
        // the original shape. Bilinear sampling then returns zero everywhere
        // on a road or inside a settlement, not just at texel centres.
        const float radius2 = expandedRadius * expandedRadius;
        for (i32 z = z0; z <= z1; ++z) {
            const float wz = g_vegetationMaskMinZ +
                             (static_cast<float>(z) + 0.5f) * g_vegetationMaskSizeZ / g_vegetationMaskH;
            for (i32 x = x0; x <= x1; ++x) {
                const float wx = g_vegetationMaskMinX +
                                 (static_cast<float>(x) + 0.5f) * g_vegetationMaskSizeX / g_vegetationMaskW;
                float t = 0.0f;
                if (len2 > 1e-8f) {
                    t = ((wx - ax) * ex + (wz - az) * ez) / len2;
                    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                }
                const float dx = wx - (ax + ex * t);
                const float dz = wz - (az + ez * t);
                if (dx * dx + dz * dz <= radius2) {
                    g_vegetationClearMask[static_cast<size_t>(z) * g_vegetationMaskW + x] = 0u;
                }
            }
        }
    }

    // Clear a capsule around a river segment.  Rivers are narrow relative to
    // the mask texel (~12-23 m), so only texel centres inside the channel
    // radius plus half a texel are zeroed; bilinear sampling feathers the
    // bank.  This keeps grass blades from growing through the carved river
    // bed (the blade pass samples this mask as coverage).
    static void vegetationMaskClearRiverSegment(const AzgaarRiverCarveSeg& s) {
        if (g_vegetationClearMask.empty()) return;
        const float texelX = g_vegetationMaskSizeX / g_vegetationMaskW;
        const float texelZ = g_vegetationMaskSizeZ / g_vegetationMaskH;
        const float radius = fmaxf(s.widthA, s.widthB) * 0.5f +
                             0.25f * fminf(texelX, texelZ);
        const float minWX = fminf(s.ax, s.bx) - radius;
        const float maxWX = fmaxf(s.ax, s.bx) + radius;
        const float minWZ = fminf(s.az, s.bz) - radius;
        const float maxWZ = fmaxf(s.az, s.bz) + radius;
        i32 x0 = static_cast<i32>(floorf((minWX - g_vegetationMaskMinX) /
                                        g_vegetationMaskSizeX * g_vegetationMaskW));
        i32 x1 = static_cast<i32>(ceilf((maxWX - g_vegetationMaskMinX) /
                                       g_vegetationMaskSizeX * g_vegetationMaskW));
        i32 z0 = static_cast<i32>(floorf((minWZ - g_vegetationMaskMinZ) /
                                        g_vegetationMaskSizeZ * g_vegetationMaskH));
        i32 z1 = static_cast<i32>(ceilf((maxWZ - g_vegetationMaskMinZ) /
                                       g_vegetationMaskSizeZ * g_vegetationMaskH));
        if (x1 < 0 || z1 < 0 || x0 >= static_cast<i32>(g_vegetationMaskW) ||
            z0 >= static_cast<i32>(g_vegetationMaskH)) return;
        x0 = x0 < 0 ? 0 : x0;
        z0 = z0 < 0 ? 0 : z0;
        x1 = x1 >= static_cast<i32>(g_vegetationMaskW) ? static_cast<i32>(g_vegetationMaskW) - 1 : x1;
        z1 = z1 >= static_cast<i32>(g_vegetationMaskH) ? static_cast<i32>(g_vegetationMaskH) - 1 : z1;

        // The mask texel is much coarser than a narrow river, so a texel
        // centre can be farther than `radius` from the centerline even when
        // the river passes through that texel.  Always clear the texels the
        // segment itself crosses (endpoints + midpoint) in addition to the
        // radius splat, otherwise narrow rivers leave grass blades standing
        // in the channel.
        auto clearTexelAt = [&](float wx, float wz) {
            i32 tx = static_cast<i32>(floorf((wx - g_vegetationMaskMinX) /
                                            g_vegetationMaskSizeX * g_vegetationMaskW));
            i32 tz = static_cast<i32>(floorf((wz - g_vegetationMaskMinZ) /
                                            g_vegetationMaskSizeZ * g_vegetationMaskH));
            if (tx < 0 || tz < 0 ||
                tx >= static_cast<i32>(g_vegetationMaskW) ||
                tz >= static_cast<i32>(g_vegetationMaskH)) return;
            g_vegetationClearMask[static_cast<size_t>(tz) * g_vegetationMaskW +
                                  static_cast<size_t>(tx)] = 0u;
        };
        clearTexelAt(s.ax, s.az);
        clearTexelAt(s.bx, s.bz);
        clearTexelAt((s.ax + s.bx) * 0.5f, (s.az + s.bz) * 0.5f);

        const float ex = s.bx - s.ax;
        const float ez = s.bz - s.az;
        const float len2 = ex * ex + ez * ez;
        // Walk the segment at half-texel steps so every texel the centerline
        // crosses is cleared, not just the texels containing the endpoints
        // and midpoint.
        const float step = fminf(texelX, texelZ) * 0.5f;
        if (step > 0.0f && len2 > 0.0f) {
            const float len = sqrtf(len2);
            const u32 steps = static_cast<u32>(ceilf(len / step));
            for (u32 i = 0u; i <= steps; ++i) {
                const float t = steps > 0u ? static_cast<float>(i) / static_cast<float>(steps) : 0.0f;
                clearTexelAt(s.ax + ex * t, s.az + ez * t);
            }
        }
        const float radius2 = radius * radius;
        for (i32 z = z0; z <= z1; ++z) {
            const float wz = g_vegetationMaskMinZ +
                             (static_cast<float>(z) + 0.5f) * g_vegetationMaskSizeZ / g_vegetationMaskH;
            for (i32 x = x0; x <= x1; ++x) {
                const float wx = g_vegetationMaskMinX +
                                 (static_cast<float>(x) + 0.5f) * g_vegetationMaskSizeX / g_vegetationMaskW;
                float t = 0.0f;
                if (len2 > 1e-8f) {
                    t = ((wx - s.ax) * ex + (wz - s.az) * ez) / len2;
                    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                }
                const float dx = wx - (s.ax + ex * t);
                const float dz = wz - (s.az + ez * t);
                if (dx * dx + dz * dz <= radius2) {
                    g_vegetationClearMask[static_cast<size_t>(z) * g_vegetationMaskW + x] = 0u;
                }
            }
        }
    }

    static void vegetationMaskBuild(const AzgaarWorld* world) {
        g_vegetationClearMask = {};
        g_vegetationMaskW = g_vegetationMaskH = 0u;
        if (!world || (world->settlementCount == 0u && world->routeCount == 0u &&
                       world->riverCarve.segs.empty())) return;

        const float halfW = static_cast<float>(world->widthPx * 0.5) *
                            static_cast<float>(world->metersPerPixel);
        const float halfH = static_cast<float>(world->heightPx * 0.5) *
                            static_cast<float>(world->metersPerPixel);
        const float worldW = 2.0f * halfW;
        const float worldH = 2.0f * halfH;
        g_vegetationMaskW = static_cast<u32>(ceilf(worldW / kVegetationMaskTargetMeters));
        g_vegetationMaskH = static_cast<u32>(ceilf(worldH / kVegetationMaskTargetMeters));
        g_vegetationMaskW = g_vegetationMaskW < 256u ? 256u :
                            (g_vegetationMaskW > kVegetationMaskMaxSize ? kVegetationMaskMaxSize : g_vegetationMaskW);
        g_vegetationMaskH = g_vegetationMaskH < 256u ? 256u :
                            (g_vegetationMaskH > kVegetationMaskMaxSize ? kVegetationMaskMaxSize : g_vegetationMaskH);
        g_vegetationMaskMinX = -halfW;
        g_vegetationMaskMinZ = -halfH;
        g_vegetationMaskMaxX = halfW;
        g_vegetationMaskMaxZ = halfH;
        g_vegetationMaskSizeX = worldW;
        g_vegetationMaskSizeZ = worldH;
        if (g_vegetationMaskSizeX <= 0.0f || g_vegetationMaskSizeZ <= 0.0f) {
            g_vegetationClearMask = {};
            g_vegetationMaskW = g_vegetationMaskH = 0u;
            return;
        }
        g_vegetationClearMask.assign(static_cast<size_t>(g_vegetationMaskW) * g_vegetationMaskH, 255u);

        // Clear the complete settlement footprint, including the margin used
        // by the zone/building layout. Buildings themselves are registered
        // separately and are not removed by this mask.
        for (u32 i = 0; i < world->settlementCount; ++i) {
            const AzgaarSettlement* s = &world->settlements[i];
            vegetationMaskClearSegment(s->wx, s->wz, s->wx, s->wz,
                                       s->radiusM + kVegetationSettlementMargin);
        }

        for (u32 r = 0; r < world->routeCount; ++r) {
            const AzgaarRoute* route = &world->routes[r];
            if (route->group == AZGAAR_ROUTE_SEAROUTE || route->pointCount == 0u) continue;
            if (route->pointCount == 1u) {
                float wx, wz;
                azgaarMapToWorld(world, route->points[0].x, route->points[0].y, &wx, &wz);
                vegetationMaskClearSegment(wx, wz, wx, wz, kVegetationRoadClearRadius);
                continue;
            }
            for (u32 p = 0; p + 1u < route->pointCount; ++p) {
                float ax, az, bx, bz;
                azgaarMapToWorld(world, route->points[p].x, route->points[p].y, &ax, &az);
                azgaarMapToWorld(world, route->points[p + 1u].x, route->points[p + 1u].y, &bx, &bz);
                const float dx = bx - ax;
                const float dz = bz - az;
                const float len = sqrtf(dx * dx + dz * dz);
                // Keep each rasterization bounding box small even for long SVG
                // segments; splitting does not change the capsule geometry.
                const u32 pieces = len > 64.0f ? static_cast<u32>(ceilf(len / 64.0f)) : 1u;
                for (u32 piece = 0; piece < pieces; ++piece) {
                    const float t0 = static_cast<float>(piece) / pieces;
                    const float t1 = static_cast<float>(piece + 1u) / pieces;
                    vegetationMaskClearSegment(ax + dx * t0, az + dz * t0,
                                               ax + dx * t1, az + dz * t1,
                                               kVegetationRoadClearRadius);
                }
            }
        }

        // Rivers: clear the carved channel so the blade pass does not grow
        // grass through the water surface.
        for (size_t i = 0; i < world->riverCarve.segs.size(); ++i) {
            vegetationMaskClearRiverSegment(world->riverCarve.segs[i]);
        }
    }

    // Match the GPU's linear mask sampling. Requiring a fully open texel
    // neighbourhood keeps prop candidates out of the one-texel feathered edge.
    static bool vegetationMaskAllows(float wx, float wz) {
        if (g_vegetationClearMask.empty()) return true;
        if (wx < g_vegetationMaskMinX || wz < g_vegetationMaskMinZ ||
            wx > g_vegetationMaskMaxX || wz > g_vegetationMaskMaxZ) return true;

        float fx = (wx - g_vegetationMaskMinX) / g_vegetationMaskSizeX * g_vegetationMaskW - 0.5f;
        float fz = (wz - g_vegetationMaskMinZ) / g_vegetationMaskSizeZ * g_vegetationMaskH - 0.5f;
        fx = fmaxf(0.0f, fminf(fx, static_cast<float>(g_vegetationMaskW - 1u)));
        fz = fmaxf(0.0f, fminf(fz, static_cast<float>(g_vegetationMaskH - 1u)));
        const i32 x0 = static_cast<i32>(fx);
        const i32 z0 = static_cast<i32>(fz);
        const i32 x1 = x0 + 1 < static_cast<i32>(g_vegetationMaskW) ? x0 + 1 : x0;
        const i32 z1 = z0 + 1 < static_cast<i32>(g_vegetationMaskH) ? z0 + 1 : z0;
        const float tx = fx - x0;
        const float tz = fz - z0;
        const u8* row0 = g_vegetationClearMask.data() + static_cast<size_t>(z0) * g_vegetationMaskW;
        const u8* row1 = g_vegetationClearMask.data() + static_cast<size_t>(z1) * g_vegetationMaskW;
        const float v0 = row0[x0] + (row0[x1] - row0[x0]) * tx;
        const float v1 = row1[x0] + (row1[x1] - row1[x0]) * tx;
        return v0 + (v1 - v0) * tz >= 254.99f;
    }

    // ── Per-biome species mix (from the biome table's icons / iconsDensity) ──

    struct BiomeSpecies {
        u32 species[AZGAAR_PROP_COUNT];
        u32 weight[AZGAAR_PROP_COUNT];
        u32 count;
        u32 totalWeight;
        u32 grassWeight;  // summed "grass" icon weight; 0 = no grass cards
        // Fraction of the icon mix made of tree icons (0..1).  Drives the
        // understory shrub roll (see kUnderstoryDensity): FMG forest biomes
        // list only trees ("Temperate deciduous forest" = ["deciduous"]), so
        // the weighted species roll can never pick the shrub species.
        float understory;
    };

#define AZGAAR_PROPS_MAX_BIOMES 32

    // Per-species within-patch base density (instances/m^2 before the biome's
    // iconsDensity/120 scale; tree species are then scaled by
    // propsTreeDensity).  Grass is dense, forests moderate, deserts sparse
    // (workstream B density table, expressed per species so it generalises across
    // maps rather than hardcoding per-biome species).  Grass runs 4× the old
    // blade-tuft value in the main pass (plus the uniform undergrowth pass below
    // for a lush meadow): the crossed alpha-tested card is far cheaper per
    // instance than the old 3–5-blade tuft, so we scatter it densely.
    static const float kSpeciesDensity[AZGAAR_PROP_COUNT] = {
        [AZGAAR_PROP_GRASS_TUFT]    = 0.40f,
        [AZGAAR_PROP_CONIFER]       = 0.008f,
        [AZGAAR_PROP_CONIFER_FAR]   = 0.008f,
        [AZGAAR_PROP_CONIFER_SNOW]  = 0.008f,
        [AZGAAR_PROP_CONIFER_SNOW_FAR] = 0.008f,
        [AZGAAR_PROP_DECIDUOUS]     = 0.008f,
        [AZGAAR_PROP_DECIDUOUS_FAR] = 0.008f,
        [AZGAAR_PROP_ACACIA]        = 0.008f,
        [AZGAAR_PROP_PALM]          = 0.008f,
        [AZGAAR_PROP_CACTUS]        = 0.001f,
        [AZGAAR_PROP_DEAD_TREE]     = 0.0002f,
        [AZGAAR_PROP_REED]          = 0.015f,
        [AZGAAR_PROP_SHRUB]         = 0.004f,
        // Authored biome rock icons use the same base density as the separate
        // steep/high-ground geology roll; the icon weight controls frequency.
        [AZGAAR_PROP_ROCK]          = 0.001f,
        [AZGAAR_PROP_FLOWER]        = 0.004f,
        // Buildings never enter the biome scatter; AzgaarSettlements places them.
        [AZGAAR_PROP_HUT]    = 0.0f,
        [AZGAAR_PROP_HOUSE]  = 0.0f,
        [AZGAAR_PROP_TOWER]  = 0.0f,
        [AZGAAR_PROP_WALL]   = 0.0f,
        [AZGAAR_PROP_TEMPLE] = 0.0f,
        [AZGAAR_PROP_DOCK]   = 0.0f,
        [AZGAAR_PROP_GATE]   = 0.0f,
        // Landmarks are placed by AzgaarLandmarks from section-35 markers.
        [AZGAAR_PROP_VOLCANO]        = 0.0f,
        [AZGAAR_PROP_LIGHTHOUSE]     = 0.0f,
        [AZGAAR_PROP_LIGHTHOUSE_CAP] = 0.0f,
        [AZGAAR_PROP_RUIN_COLUMN]    = 0.0f,
        [AZGAAR_PROP_RUIN_ARCH]      = 0.0f,
        [AZGAAR_PROP_MINE_FRAME]     = 0.0f,
        [AZGAAR_PROP_BRIDGE]         = 0.0f,
        [AZGAAR_PROP_MINERAL]       = 0.0f,
        [AZGAAR_PROP_DUNE]          = 0.003f,
        [AZGAAR_PROP_FARM]          = 0.0f,
        [AZGAAR_PROP_CAMP]          = 0.0f,
        [AZGAAR_PROP_WORKSHOP]      = 0.0f,
        [AZGAAR_PROP_MARKET]        = 0.0f,
        [AZGAAR_PROP_NPC]           = 0.0f,
    };

    // Forest understory shrub density (instances/m^2 at full tree cover and
    // iconsDensity 120), scaled per biome by BiomeSpecies::understory and the
    // biome's iconsDensity.  Forest biomes' FMG icon lists carry tree icons
    // only, so this independent roll is what spreads the shrub variants
    // as undergrowth (the forest looked bare-thin without it).
    // ENGINE_AZGAAR_UNDERSTORY scales it (0 = no understory at all) for A/B
    // perf runs; read once at boot like the other ENGINE_* knobs.
    static float propsUnderstoryDensity(void) {
        static const float density = [] {
            const float base = 0.025f;
            const char* env  = getenv("ENGINE_AZGAAR_UNDERSTORY");
            if (!env || !*env) return base;
            const float v = static_cast<float>(atof(env));
            return (v > 0.0f) ? base * v : 0.0f;
        }();
        return density;
    }

    // Tree density multiplier (main vegetation roll only: conifer / deciduous /
    // acacia / palm / dead tree).  Default 3.0 over the kSpeciesDensity 0.008/m^2
    // base — at 1.0 forests read sparse (and savanna's single acacia icon in
    // ten dilutes it to ~1 tree per 1250 m^2).  ENGINE_AZGAAR_TREE_DENSITY
    // overrides it (1.0 = old look, 0 = no trees); read once at boot like the
    // other ENGINE_* knobs.  The canopy overlap gate (kCanopyFactor) is sized
    // so this multiplier is actually realised instead of saturating on packing.
    static float propsTreeDensity(void) {
        static const float density = [] {
            const float base = 3.0f;
            const char* env  = getenv("ENGINE_AZGAAR_TREE_DENSITY");
            if (!env || !*env) return base;
            const float v = static_cast<float>(atof(env));
            return (v > 0.0f) ? v : 0.0f;
        }();
        return density;
    }

    // Desert density multiplier (main vegetation roll only, FMG Hot/Cold
    // desert biomes: cactus / dead tree / dune).  The FMG icon mix for Hot
    // desert is sparse (cactus 6, dune 3, deadTree 1 with iconsDensity 27), so
    // the raw scatter reads nearly empty; default 3.0 lifts the whole desert
    // mix.  ENGINE_AZGAAR_DESERT_DENSITY overrides it (1.0 = old density,
    // 0 = no desert vegetation); read once at boot like the other knobs.
    static float propsDesertDensity(void) {
        static const float density = [] {
            const float base = 3.0f;
            const char* env  = getenv("ENGINE_AZGAAR_DESERT_DENSITY");
            if (!env || !*env) return base;
            const float v = static_cast<float>(atof(env));
            return (v > 0.0f) ? v : 0.0f;
        }();
        return density;
    }

    // Fraction of rock placements that become mineral specimens (the catalog's
    // mineral assets, rendered with the mineral material branch).  Default 0
    // keeps the existing rock scatter untouched: scattering the catalog's
    // minerals is a game decision, so it is opt-in via ENGINE_AZGAAR_MINERALS
    // (fraction 0..1; 1 = minerals only).  Read once at boot like the other
    // ENGINE_* knobs.
    static float propsMineralChance(void) {
        static const float chance = [] {
            const float base = 0.0f;
            const char* env  = getenv("ENGINE_AZGAAR_MINERALS");
            if (!env || !*env) return base;
            const float v = static_cast<float>(atof(env));
            return v >= 0.0f ? v : 0.0f;
        }();
        return chance;
    }

    // Per-species minimum separation (m) for the overlap gate.  Trees get the
    // largest value (placeholder canopy radius reaches ~3.4 m at max scale) so
    // trees on the ~4 m candidate lattice stop interpenetrating; grass/reed/
    // shrub are small (grass cards are 0.3–1 m wide and crossed-card overlap is
    // visually harmless, so the floor stays low even at the dense 0.4/m²
    // scatter); buildings/landmarks are 0 (placed by their own modules, never
    // by the biome scatter).
    static const float kMinDist[AZGAAR_PROP_COUNT] = {
        [AZGAAR_PROP_GRASS_TUFT] = 0.5f,     [AZGAAR_PROP_CONIFER] = 5.0f,
        [AZGAAR_PROP_CONIFER_FAR] = 5.0f,    [AZGAAR_PROP_CONIFER_SNOW] = 5.0f,
        [AZGAAR_PROP_CONIFER_SNOW_FAR] = 5.0f, [AZGAAR_PROP_DECIDUOUS] = 5.0f,
        [AZGAAR_PROP_DECIDUOUS_FAR] = 5.0f,  [AZGAAR_PROP_ACACIA] = 5.0f,
        [AZGAAR_PROP_PALM] = 5.0f,           [AZGAAR_PROP_CACTUS] = 2.0f,
        [AZGAAR_PROP_DEAD_TREE] = 4.0f,      [AZGAAR_PROP_REED] = 1.5f,
        [AZGAAR_PROP_SHRUB] = 1.5f,          [AZGAAR_PROP_ROCK] = 3.0f,
        [AZGAAR_PROP_FLOWER] = 1.0f,         [AZGAAR_PROP_HUT] = 0.0f,
        [AZGAAR_PROP_HOUSE] = 0.0f,          [AZGAAR_PROP_TOWER] = 0.0f,
        [AZGAAR_PROP_WALL] = 0.0f,           [AZGAAR_PROP_TEMPLE] = 0.0f,
        [AZGAAR_PROP_DOCK] = 0.0f,           [AZGAAR_PROP_GATE] = 0.0f,
        [AZGAAR_PROP_VOLCANO] = 0.0f,        [AZGAAR_PROP_LIGHTHOUSE] = 0.0f,
        [AZGAAR_PROP_LIGHTHOUSE_CAP] = 0.0f, [AZGAAR_PROP_RUIN_COLUMN] = 0.0f,
        [AZGAAR_PROP_RUIN_ARCH] = 0.0f,      [AZGAAR_PROP_MINE_FRAME] = 0.0f,
        [AZGAAR_PROP_BRIDGE] = 0.0f,         [AZGAAR_PROP_MINERAL] = 1.0f,
        [AZGAAR_PROP_DUNE] = 1.5f,          [AZGAAR_PROP_FARM] = 6.0f,
        [AZGAAR_PROP_CAMP] = 3.0f,          [AZGAAR_PROP_WORKSHOP] = 6.0f,
        [AZGAAR_PROP_MARKET] = 2.0f,
        [AZGAAR_PROP_NPC] = 0.0f,
    };

    // Effective canopy radius as a fraction of the instance's height (scale),
    // from the placeholder mesh builders (conifer cone 0.38, deciduous blob
    // 0.42, acacia disc 0.55, palm fronds 0.40, cactus 0.14, dead tree 0.12).
    // The overlap gate uses this to reject two trees whose canopy discs would
    // intersect (center distance < r_cand + r_placed).  Deciduous / acacia sit
    // slightly BELOW the mesh radius so neighbouring canopies overlap a little
    // instead of the old inflated factors (0.70-0.80) packing trees ~14 m
    // apart and saturating the density roll before propsTreeDensity could
    // bite; the 5 m kMinDist floor still keeps trunks from merging.
    // Non-tree species keep the fixed kMinDist floor only (zero canopy factor).
    static const float kCanopyFactor[AZGAAR_PROP_COUNT] = {
        [AZGAAR_PROP_GRASS_TUFT] = 0.0f,     [AZGAAR_PROP_CONIFER] = 0.38f,
        [AZGAAR_PROP_CONIFER_FAR] = 0.38f,   [AZGAAR_PROP_CONIFER_SNOW] = 0.38f,
        [AZGAAR_PROP_CONIFER_SNOW_FAR] = 0.38f, [AZGAAR_PROP_DECIDUOUS] = 0.38f,
        [AZGAAR_PROP_DECIDUOUS_FAR] = 0.38f, [AZGAAR_PROP_ACACIA] = 0.40f,
        [AZGAAR_PROP_PALM] = 0.40f,          [AZGAAR_PROP_CACTUS] = 0.14f,
        [AZGAAR_PROP_DEAD_TREE] = 0.12f,     [AZGAAR_PROP_REED] = 0.0f,
        [AZGAAR_PROP_SHRUB] = 0.0f,          [AZGAAR_PROP_ROCK] = 0.0f,
        [AZGAAR_PROP_FLOWER] = 0.0f,         [AZGAAR_PROP_HUT] = 0.0f,
        [AZGAAR_PROP_HOUSE] = 0.0f,          [AZGAAR_PROP_TOWER] = 0.0f,
        [AZGAAR_PROP_WALL] = 0.0f,           [AZGAAR_PROP_TEMPLE] = 0.0f,
        [AZGAAR_PROP_DOCK] = 0.0f,           [AZGAAR_PROP_GATE] = 0.0f,
        [AZGAAR_PROP_VOLCANO] = 0.0f,        [AZGAAR_PROP_LIGHTHOUSE] = 0.0f,
        [AZGAAR_PROP_LIGHTHOUSE_CAP] = 0.0f, [AZGAAR_PROP_RUIN_COLUMN] = 0.0f,
        [AZGAAR_PROP_RUIN_ARCH] = 0.0f,      [AZGAAR_PROP_MINE_FRAME] = 0.0f,
        [AZGAAR_PROP_BRIDGE] = 0.0f,         [AZGAAR_PROP_MINERAL] = 0.0f,
        [AZGAAR_PROP_DUNE] = 0.0f,          [AZGAAR_PROP_FARM] = 0.0f,
        [AZGAAR_PROP_CAMP] = 0.0f,          [AZGAAR_PROP_WORKSHOP] = 0.0f,
        [AZGAAR_PROP_MARKET] = 0.0f,
        [AZGAAR_PROP_NPC] = 0.0f,
    };

    // Solid-radius factor (fraction of instance height/scale) at undergrowth
    // height, used by the shrub gate: a shrub must stay outside this radius so a
    // bush never grows through a trunk or a boulder.  0 = no solid volume at
    // shrub height (ground cover: grass, flower, reed), which therefore never
    // blocks a shrub — every texel carries ground cover, so blocking on it would
    // remove the undergrowth entirely.  Trees take their trunk + low-branch
    // radius (not the canopy, so bushes still fill the gaps between trees).
    static const float kSolidFactor[AZGAAR_PROP_COUNT] = {
        [AZGAAR_PROP_GRASS_TUFT] = 0.0f,     [AZGAAR_PROP_CONIFER] = 0.16f,
        [AZGAAR_PROP_CONIFER_FAR] = 0.16f,   [AZGAAR_PROP_CONIFER_SNOW] = 0.16f,
        [AZGAAR_PROP_CONIFER_SNOW_FAR] = 0.16f, [AZGAAR_PROP_DECIDUOUS] = 0.16f,
        [AZGAAR_PROP_DECIDUOUS_FAR] = 0.16f, [AZGAAR_PROP_ACACIA] = 0.16f,
        [AZGAAR_PROP_PALM] = 0.16f,          [AZGAAR_PROP_CACTUS] = 0.35f,
        [AZGAAR_PROP_DEAD_TREE] = 0.16f,     [AZGAAR_PROP_REED] = 0.0f,
        [AZGAAR_PROP_SHRUB] = 0.50f,         [AZGAAR_PROP_ROCK] = 0.60f,
        [AZGAAR_PROP_FLOWER] = 0.0f,         [AZGAAR_PROP_HUT] = 0.0f,
        [AZGAAR_PROP_HOUSE] = 0.0f,          [AZGAAR_PROP_TOWER] = 0.0f,
        [AZGAAR_PROP_WALL] = 0.0f,           [AZGAAR_PROP_TEMPLE] = 0.0f,
        [AZGAAR_PROP_DOCK] = 0.0f,           [AZGAAR_PROP_GATE] = 0.0f,
        [AZGAAR_PROP_VOLCANO] = 0.0f,        [AZGAAR_PROP_LIGHTHOUSE] = 0.0f,
        [AZGAAR_PROP_LIGHTHOUSE_CAP] = 0.0f, [AZGAAR_PROP_RUIN_COLUMN] = 0.0f,
        [AZGAAR_PROP_RUIN_ARCH] = 0.0f,      [AZGAAR_PROP_MINE_FRAME] = 0.0f,
        [AZGAAR_PROP_BRIDGE] = 0.0f,         [AZGAAR_PROP_MINERAL] = 0.25f,
        [AZGAAR_PROP_DUNE] = 0.35f,         [AZGAAR_PROP_FARM] = 0.80f,
        [AZGAAR_PROP_CAMP] = 0.35f,         [AZGAAR_PROP_WORKSHOP] = 0.80f,
        [AZGAAR_PROP_MARKET] = 0.0f,
        [AZGAAR_PROP_NPC] = 0.0f,
    };

#define AZGAAR_PROPS_TILE_CAP 2000000u  // hard per-tile instance cap (plan B)

    // ── Placed-instance hash (overlap gate) ───────────────────────────────────
    // Per-tile uniform-grid hash of instances already placed during the scatter.
    // Before committing a candidate, the gate rejects it if any placed instance
    // is within the max of the two species' minimum separations, so trees (and
    // rocks) on the ~4 m candidate lattice stop interpenetrating.  The hash is
    // job-local (rebuilt per tile), keeping the scatter deterministic.
    struct PlacedHash {
        u32 bucket;  // bucket edge (m)
        float invBucket;
        float minX, minZ;  // tile origin (world)
        u32 gridW, gridH;
        u32 bucketCount;
        std::vector<u32> head;     // bucket -> first point index (0xFFFFFFFF = empty)
        std::vector<float> pts;    // [x, z] pairs
        std::vector<u32> sp;       // species id per point
        std::vector<float> scale;  // instance height (m) per point (drives canopy radius)
        std::vector<i32> next;     // next point index within the same bucket
        u32 count;
    };

    static void placedHashBuild(PlacedHash* ph, float minX, float minZ, float sizeM) {
        *ph                = PlacedHash{};
        const float bucket = 8.0f;
        ph->bucket         = static_cast<u32>(bucket);
        ph->invBucket      = 1.0f / bucket;
        ph->minX           = minX;
        ph->minZ           = minZ;
        ph->gridW          = static_cast<u32>(sizeM / bucket) + 1u;
        ph->gridH          = static_cast<u32>(sizeM / bucket) + 1u;
        ph->bucketCount    = ph->gridW * ph->gridH;
        ph->head.assign(ph->bucketCount, 0xFFFFFFFF);
        const u32 cap = AZGAAR_PROPS_TILE_CAP;
        ph->pts.resize(2 * cap);
        ph->sp.resize(cap);
        ph->scale.resize(cap);
        ph->next.resize(cap);
        ph->count = 0;
    }

    static void placedHashFree(PlacedHash* ph) {
        *ph = PlacedHash{};
    }

    static u32 placedBucket(PlacedHash* ph, float x, float z) {
        i32 bx = static_cast<i32>((x - ph->minX) * ph->invBucket);
        i32 bz = static_cast<i32>((z - ph->minZ) * ph->invBucket);
        if (bx < 0) bx = 0;
        if (bz < 0) bz = 0;
        if (bx >= static_cast<i32>(ph->gridW)) bx = static_cast<i32>(ph->gridW) - 1;
        if (bz >= static_cast<i32>(ph->gridH)) bz = static_cast<i32>(ph->gridH) - 1;
        return static_cast<u32>(bz) * ph->gridW + static_cast<u32>(bx);
    }

    static void placedHashInsert(PlacedHash* ph, float x, float z, u32 species, float scale) {
        u32 i              = ph->count;
        ph->pts[i * 2]     = x;
        ph->pts[i * 2 + 1] = z;
        ph->sp[i]          = species;
        ph->scale[i]       = scale;
        u32 b              = placedBucket(ph, x, z);
        ph->next[i]        = static_cast<i32>(ph->head[b]);
        ph->head[b]        = i;
        ph->count++;
    }

    // True if (x, z) is too close to a placed instance.  Required separation is
    // the max of the fixed per-species floor (kMinDist) and the sum of the two
    // canopy radii (kCanopyFactor * scale), so two trees whose canopy discs would
    // intersect are rejected.  Non-tree species (canopy factor 0) fall back to
    // the kMinDist floor only.  Undergrowth (shrub) candidates are the exception:
    // they only yield to the solid radius (kSolidFactor) of trees, rocks and
    // other shrubs, and a placed shrub never rejects a tree or a rock.
    static bool placedTooClose(PlacedHash* ph, float x, float z, u32 candSpecies, float candScale) {
        if (ph->count == 0) return false;
        i32 bx = static_cast<i32>((x - ph->minX) * ph->invBucket);
        i32 bz = static_cast<i32>((z - ph->minZ) * ph->invBucket);
        for (i32 oz = -1; oz <= 1; oz++) {
            for (i32 ox = -1; ox <= 1; ox++) {
                i32 nx = bx + ox, nz = bz + oz;
                if (nx < 0 || nz < 0 || nx >= static_cast<i32>(ph->gridW) ||
                    nz >= static_cast<i32>(ph->gridH))
                    continue;
                u32 b = static_cast<u32>(nz) * ph->gridW + static_cast<u32>(nx);
                for (i32 i = static_cast<i32>(ph->head[b]); i >= 0; i = ph->next[i]) {
                    float dx = ph->pts[i * 2] - x;
                    float dz = ph->pts[i * 2 + 1] - z;
                    const u32 other = ph->sp[i];
                    // A placed shrub yields to anything with a larger floor: it
                    // must not carve holes into the tree / rock scatter.
                    if (other == AZGAAR_PROP_SHRUB &&
                        kMinDist[candSpecies] > kMinDist[AZGAAR_PROP_SHRUB])
                        continue;
                    // Fixed floor (small species) + canopy-disc intersection (trees).
                    // Ground-level candidates (grass, flower, reed, shrub) only
                    // respect their own min distance — a placed tree's large
                    // minDist/canopy must not block grass from growing at its base.
                    float sep = kMinDist[candSpecies];
                    const bool ruralStructure = candSpecies == AZGAAR_PROP_FARM ||
                                                candSpecies == AZGAAR_PROP_CAMP ||
                                                candSpecies == AZGAAR_PROP_WORKSHOP;
                    if (kCanopyFactor[candSpecies] > 0.0f || ruralStructure) {
                        if (kMinDist[other] > sep) sep = kMinDist[other];
                        if (kCanopyFactor[candSpecies] > 0.0f) {
                            float need = kCanopyFactor[candSpecies] * candScale +
                                         kCanopyFactor[other] * ph->scale[i];
                            if (need > sep) sep = need;
                        }
                    } else if (candSpecies == AZGAAR_PROP_SHRUB) {
                        // Undergrowth clearance: only props with real geometry at
                        // shrub height reject a shrub, and only by their solid
                        // radius — a bush may still grow under a tree's canopy.
                        const float otherSolid = kSolidFactor[other];
                        if (otherSolid <= 0.0f) continue;  // ground cover: ignore
                        float need = kSolidFactor[candSpecies] * candScale +
                                     otherSolid * ph->scale[i];
                        if (need > sep) sep = need;
                    }
                    if (sep > 0.0f && dx * dx + dz * dz < sep * sep) return true;
                }
            }
        }
        return false;
    }

    static u32 iconToSpecies(const char* name) {
        if (!name || !name[0]) return (u32)-1;
        if (strcmp(name, "grass") == 0) return AZGAAR_PROP_GRASS_TUFT;
        if (strcmp(name, "conifer") == 0) return AZGAAR_PROP_CONIFER;
        if (strcmp(name, "coniferSnow") == 0)
            return g_snowEnabled ? AZGAAR_PROP_CONIFER_SNOW : AZGAAR_PROP_CONIFER;
        if (strcmp(name, "deciduous") == 0) return AZGAAR_PROP_DECIDUOUS;
        if (strcmp(name, "acacia") == 0) return AZGAAR_PROP_ACACIA;
        if (strcmp(name, "palm") == 0) return AZGAAR_PROP_PALM;
        if (strcmp(name, "cactus") == 0) return AZGAAR_PROP_CACTUS;
        if (strcmp(name, "deadTree") == 0) return AZGAAR_PROP_DEAD_TREE;
        if (strcmp(name, "swamp") == 0) return AZGAAR_PROP_REED;
        if (strcmp(name, "shrub") == 0) return AZGAAR_PROP_SHRUB;
        if (strcmp(name, "flower") == 0) return AZGAAR_PROP_FLOWER;
        if (strcmp(name, "rock") == 0) return AZGAAR_PROP_ROCK;
        if (strcmp(name, "dune") == 0) return AZGAAR_PROP_DUNE;
        return (u32)-1;  // unsupported icon
    }

    // FMG habitability is authored on a 0..100 scale.  Use it as a bounded
    // density multiplier; unknown biomes retain the legacy neutral density.
    static float propsHabitabilityFactor(const AzgaarWorld* world, u32 biome) {
        return azgaarWorldBiomeHabitability(world, biome);
    }

    // Precompute the per-biome species mix (weighted by the biome's icon
    // weights) from the world's biome table.  Grassy biomes get a small flower
    // sprinkle added.
    static void precomputeBiomeSpecies(const AzgaarWorld* world, BiomeSpecies* out, u32 count) {
        for (u32 b = 0; b < count && b < world->biomeCount; b++) {
            out[b]                   = BiomeSpecies{};
            const AzgaarBiome* biome = &world->biomes[b];
            if (biome->iconCount == 0) continue;
            // Add each species' authored weight.  Fold duplicates into one slot.
            for (u32 k = 0; k < biome->iconCount; k++) {
                u32 sp = iconToSpecies(biome->icons[k]);
                if (sp == (u32)-1 || sp >= AZGAAR_PROP_COUNT) continue;
                u32 w = biome->iconWeight[k];
                if (w == 0u) continue;
                u32 slot = (u32)-1;
                for (u32 s = 0; s < out[b].count; s++) {
                    if (out[b].species[s] == sp) {
                        slot = s;
                        break;
                    }
                }
                if (slot == (u32)-1) {
                    slot                 = out[b].count++;
                    out[b].species[slot] = sp;
                }
                out[b].weight[slot] += w;
                out[b].totalWeight += w;
            }
            // Grassy biomes: add a flower sprinkle (10% of the grass weight).
            u32 grassW = 0;
            for (u32 s = 0; s < out[b].count; s++) {
                if (out[b].species[s] == AZGAAR_PROP_GRASS_TUFT) grassW = out[b].weight[s];
            }
            out[b].grassWeight = grassW;
            if (grassW > 0) {
                u32 fslot = (u32)-1;
                for (u32 s = 0; s < out[b].count; s++) {
                    if (out[b].species[s] == AZGAAR_PROP_FLOWER) {
                        fslot = s;
                        break;
                    }
                }
                if (fslot == (u32)-1) {
                    fslot                 = out[b].count++;
                    out[b].species[fslot] = AZGAAR_PROP_FLOWER;
                }
                out[b].weight[fslot] += static_cast<u32>(grassW * 0.1f + 0.5f);
                out[b].totalWeight += static_cast<u32>(grassW * 0.1f + 0.5f);
            }
            // Forest understory fraction: the tree-icon share of the mix (the
            // *_FAR twins never enter the mix, so only base species count).
            u32 treeW = 0;
            for (u32 s = 0; s < out[b].count; s++) {
                u32 sp = out[b].species[s];
                if (sp == AZGAAR_PROP_CONIFER || sp == AZGAAR_PROP_CONIFER_SNOW ||
                    sp == AZGAAR_PROP_DECIDUOUS || sp == AZGAAR_PROP_ACACIA ||
                    sp == AZGAAR_PROP_PALM) {
                    treeW += out[b].weight[s];
                }
            }
            out[b].understory =
                (out[b].totalWeight > 0)
                    ? static_cast<float>(treeW) / static_cast<float>(out[b].totalWeight)
                    : 0.0f;
        }
    }

    // ── Per-tile scatter state + job ───────────────────────────────────────────

    // Solid-prop collider proxies.  Trees / cacti get a vertical capsule (trunk
    // / body), rocks a box from the variant AABB.  Bodies are streamed per
    // 64 m cell around the player on the main thread (frame-budgeted) and
    // destroyed when the cell leaves the radius or the tile is evicted.
    static constexpr u32   kPropColliderCellsPerSide = 32;
    static constexpr u32   kPropColliderCellCount =
        kPropColliderCellsPerSide * kPropColliderCellsPerSide;
    static constexpr float kPropColliderRadiusM         = 200.0f;
    static constexpr float kPropColliderHysteresisM     = 32.0f;
    static constexpr u32   kPropColliderBodiesPerFrame  = 64u;

    struct PropColliderDesc {
        float pos[3];
        float yaw;
        float scale;
        u16   species;
        u16   pad;
        u32   variantRow;  // row in g_variantTable (bounds + capsule radius)
    };

    struct PropColliderCell {
        u32  start   = 0;  // first desc index in this cell
        u32  count   = 0;  // descs in this cell
        u32  created = 0;  // bodies created so far (0..count)
        bool active  = false;
    };

    // Immutable scatter output shared by the main thread and cull workers.
    // Workers retain a shared_ptr, so replacing or dropping a tile never
    // invalidates the source data used by an in-flight compaction.
    struct PropsSourceSet {
        std::vector<engine::PropInstance> instances;
        std::vector<engine::PropTileRange> ranges;
    };
    using PropsSourcePtr = std::shared_ptr<const PropsSourceSet>;

    struct PropsTileState {
        i32 tileX = 0, tileZ = 0;
        u64 readyStamp = 0;  // readyStamp this tile was built for
        bool inUse = false;
        bool building = false;  // a scatter job is in flight for this tile
        PropsSourcePtr source = {};
        u32 instanceCount                               = 0;
        u32 rangeCount                                  = 0;
        u32 perSpecies[AZGAAR_PROP_COUNT]               = {};  // debug counts
        std::vector<engine::PropInstance> cullInstances = {};
        u32 cullCount                                   = 0;
        std::vector<engine::PropTileRange> cullRanges   = {};
        u32 cullRangeCount                              = 0;
        bool needsCull      = false;  // a cull is pending (fresh scatter)
        u32 cullHold        = 0;  // frames a pending cull has waited for the planes to settle
        bool culling        = false;  // a cull job is in flight through completion
        u64 cullActiveId    = 0;  // request owned by the in-flight job
        float cullMoveMargin = 0.0f;
        float cullCapMargin = 0.0f;
        float cullCamPos[3] = {};
        float cullYaw = 0.0f, cullPitch = 0.0f;
        bool cullCamValid = false;
        // Lazily built solid-prop collider proxies (main thread only; built
        // when the tile is near the player, freed when it leaves the window).
        bool collidersBuilt = false;
        std::vector<PropColliderDesc> colliderDescs = {};
        std::vector<PropColliderCell> colliderCells = {};
        std::vector<JoltBody*> colliderBodies = {};
    };

    static const AzgaarWorld* g_world = nullptr;
    static utils::ThreadPool* g_pool;
    static RoadHash g_roadHash;
    static BiomeSpecies g_biomeSpecies[AZGAAR_PROPS_MAX_BIOMES];
    static std::vector<PropsTileState> g_tiles = {};
    static utils::Thread g_stateLock           = {};
    static bool g_initialized;
    static bool g_propsDisabled;

    // Bodies dropped by propsTileDrop (which may run on a scatter worker) are
    // queued here and destroyed on the main thread (Jolt is not thread-safe).
    static std::vector<JoltBody*> g_pendingBodyDestroy = {};

    static void propsTileDrop(PropsTileState* t) {
        for (JoltBody* b : t->colliderBodies) {
            if (b) g_pendingBodyDestroy.push_back(b);
        }
        *t = PropsTileState{};
    }

    static inline void propsColliderCellOf(float wx,
                                           float wz,
                                           float originX,
                                           float originZ,
                                           float cellSize,
                                           u32* cx,
                                           u32* cz) {
        i32 ix = static_cast<i32>(floorf((wx - originX) / cellSize));
        i32 iz = static_cast<i32>(floorf((wz - originZ) / cellSize));
        if (ix < 0) ix = 0;
        else if (ix >= static_cast<i32>(kPropColliderCellsPerSide))
            ix = static_cast<i32>(kPropColliderCellsPerSide) - 1;
        if (iz < 0) iz = 0;
        else if (iz >= static_cast<i32>(kPropColliderCellsPerSide))
            iz = static_cast<i32>(kPropColliderCellsPerSide) - 1;
        *cx = static_cast<u32>(ix);
        *cz = static_cast<u32>(iz);
    }

    // Build the tile's solid-instance cell table from the full scatter set
    // (tile->source->instances / tile->source->ranges, not the camera-culled
    // copy).  Main thread only, under g_stateLock.
    static void propsColliderBuildTile(PropsTileState* tile) {
        if (!tile->source) return;
        tile->collidersBuilt = true;
        tile->colliderDescs.clear();
        tile->colliderCells.clear();
        tile->colliderBodies.clear();
        if (tile->instanceCount == 0 || tile->rangeCount == 0) return;

        engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
        const float tileSize = ht ? ht->tileSizeMeters : 2048.0f;
        const float cellSize = tileSize / static_cast<float>(kPropColliderCellsPerSide);
        const float originX  = static_cast<float>(tile->tileX) * tileSize;
        const float originZ  = static_cast<float>(tile->tileZ) * tileSize;

        std::array<u32, kPropColliderCellCount> counts = {};
        u32 total                                      = 0;
        for (u32 r = 0; r < tile->rangeCount; r++) {
            const engine::PropTileRange& range = tile->source->ranges[r];
            if (!propsSpeciesIsSolidCollider(range.species)) continue;
            for (u32 i = 0; i < range.count; i++) {
                const engine::PropInstance& inst = tile->source->instances[range.start + i];
                u32 cx, cz;
                propsColliderCellOf(inst.pos[0], inst.pos[2], originX, originZ, cellSize, &cx, &cz);
                counts[cz * kPropColliderCellsPerSide + cx]++;
                total++;
            }
        }
        if (total == 0) return;

        tile->colliderDescs.resize(total);
        tile->colliderBodies.assign(total, nullptr);
        tile->colliderCells.assign(kPropColliderCellCount, PropColliderCell{});
        u32 acc = 0;
        for (u32 c = 0; c < kPropColliderCellCount; c++) {
            tile->colliderCells[c].start = acc;
            tile->colliderCells[c].count = counts[c];
            acc += counts[c];
        }

        std::array<u32, kPropColliderCellCount> cursor = {};
        for (u32 r = 0; r < tile->rangeCount; r++) {
            const engine::PropTileRange& range = tile->source->ranges[r];
            if (!propsSpeciesIsSolidCollider(range.species)) continue;
            const u32 rowBase = g_variantBase[range.species];
            for (u32 i = 0; i < range.count; i++) {
                const engine::PropInstance& inst = tile->source->instances[range.start + i];
                u32 cx, cz;
                propsColliderCellOf(inst.pos[0], inst.pos[2], originX, originZ, cellSize, &cx, &cz);
                const u32 cell = cz * kPropColliderCellsPerSide + cx;
                const u32 dst  = tile->colliderCells[cell].start + cursor[cell]++;
                PropColliderDesc& d = tile->colliderDescs[dst];
                d.pos[0]           = inst.pos[0];
                d.pos[1]           = inst.pos[1];
                d.pos[2]           = inst.pos[2];
                d.yaw              = inst.yaw;
                d.scale            = inst.scale;
                d.species          = static_cast<u16>(range.species);
                d.pad              = 0;
                d.variantRow       = rowBase + range.variant;
            }
        }
        if (g_propsDebug) {
            utils::info("azgaarProps: tile(%d,%d) collider proxies: %u",
                        tile->tileX,
                        tile->tileZ,
                        total);
        }
    }

    static JoltBody* propsColliderCreateBody(const PropColliderDesc& d) {
        if (d.variantRow >= g_variantTable.size()) return nullptr;
        const engine::PropVariantRange& vr = g_variantTable[d.variantRow];
        const float cy = cosf(d.yaw);
        const float sy = sinf(d.yaw);
        float rot[4]   = {0.0f, sinf(d.yaw * 0.5f), 0.0f, cosf(d.yaw * 0.5f)};

        if (!propsSpeciesIsCapsuleCollider(d.species)) {
            // Rock: box from the variant's local AABB, scaled by the instance
            // height and rotated about Y.
            const float hx = (vr.boundsMax[0] - vr.boundsMin[0]) * 0.5f * d.scale;
            const float hy = (vr.boundsMax[1] - vr.boundsMin[1]) * 0.5f * d.scale;
            const float hz = (vr.boundsMax[2] - vr.boundsMin[2]) * 0.5f * d.scale;
            if (hx <= 0.0f || hy <= 0.0f || hz <= 0.0f) return nullptr;
            const float lx = (vr.boundsMin[0] + vr.boundsMax[0]) * 0.5f * d.scale;
            const float ly = (vr.boundsMin[1] + vr.boundsMax[1]) * 0.5f * d.scale;
            const float lz = (vr.boundsMin[2] + vr.boundsMax[2]) * 0.5f * d.scale;
            float pos[3]   = {d.pos[0] + lx * cy + lz * sy,
                              d.pos[1] + ly,
                              d.pos[2] - lx * sy + lz * cy};
            float halfExtents[3] = {hx, hy, hz};
            return joltCreateBoxShape(halfExtents,
                                      pos,
                                      rot,
                                      JOLT_MOTION_STATIC,
                                      0.0f,
                                      0.6f,
                                      0.0f,
                                      engine::PHYSICS_PROP_USER_DATA);
        }

        // Tree / cactus: vertical capsule covering the trunk/body height.
        float radiusFrac = (d.variantRow < g_variantColliderRadius.size())
                               ? g_variantColliderRadius[d.variantRow]
                               : 0.05f;
        if (radiusFrac <= 0.0f) radiusFrac = 0.05f;
        float radius = radiusFrac * d.scale;
        const float height = d.scale;
        if (radius > height * 0.45f) radius = height * 0.45f;
        if (radius < 0.03f) radius = 0.03f;
        float halfHeight = height * 0.5f - radius;
        if (halfHeight < 0.0f) halfHeight = 0.0f;
        float pos[3] = {d.pos[0], d.pos[1] + height * 0.5f, d.pos[2]};
        return joltCreateCapsuleShape(halfHeight,
                                      radius,
                                      pos,
                                      rot,
                                      JOLT_MOTION_STATIC,
                                      0.0f,
                                      0.6f,
                                      0.0f,
                                      engine::PHYSICS_PROP_USER_DATA);
    }

    // Landmark bridges live in the whole-map render set, not in the per-tile
    // scatter set.  Keep a compact, X-sorted collider index for just those
    // instances; nearby bridges get oriented deck boxes streamed like the
    // vegetation proxies instead of allocating collision for the whole map.
    struct PropsBridgeCollider {
        engine::PropInstance instance;
        std::array<JoltBody*, kBridgeColliderBodyCount> bodies = {};
        bool active = false;
    };

    static std::vector<PropsBridgeCollider> g_bridgeColliders = {};
    static std::vector<PropsBridgeCollider*> g_activeBridgeColliders = {};

    static void propsBridgeReleaseBody(JoltBody* body) {
        if (!body) return;
        if (engine::physicsSystemJoltActive())
            joltBodyDestroy(body);
        else
            g_pendingBodyDestroy.push_back(body);
    }

    static void propsBridgeRelease(PropsBridgeCollider& c) {
        for (JoltBody* body : c.bodies) propsBridgeReleaseBody(body);
        c.bodies.fill(nullptr);
        c.active = false;
    }

    static void propsBridgeCollidersClear(void) {
        for (PropsBridgeCollider& c : g_bridgeColliders) propsBridgeRelease(c);
        g_bridgeColliders.clear();
        g_activeBridgeColliders.clear();
    }

    static void propsBridgeCollidersBuild(const engine::PropInstance* instances, u32 count) {
        propsBridgeCollidersClear();
        for (u32 i = 0; i < count; ++i) {
            if (instances[i].species != AZGAAR_PROP_BRIDGE) continue;
            PropsBridgeCollider c = {};
            c.instance = instances[i];
            g_bridgeColliders.push_back(c);
        }
        std::sort(g_bridgeColliders.begin(), g_bridgeColliders.end(),
                  [](const PropsBridgeCollider& a, const PropsBridgeCollider& b) {
                      if (a.instance.pos[0] != b.instance.pos[0])
                          return a.instance.pos[0] < b.instance.pos[0];
                      return a.instance.pos[2] < b.instance.pos[2];
                  });
    }

    // Create a box in bridge-local coordinates, then apply the same pitch,
    // roll/twist, yaw, scale, and translation as the rendered prop.
    static JoltBody* propsBridgeCreateBox(const engine::PropInstance& inst,
                                          u32 segment,
                                          float x,
                                          float z0,
                                          float y0,
                                          float z1,
                                          float y1,
                                          float hx,
                                          float hy,
                                          float halfLengthScale) {
        if (inst.scale <= 0.0f) return nullptr;
        const float widthScale = propsBridgeWidthScale(inst);
        const float dz = z1 - z0;
        const float dy = (y1 - y0) * widthScale;
        const float length = sqrtf(dz * dz + dy * dy);
        const float angle = -atanf(dy / dz);
        vec3 xAxis = {1.0f, 0.0f, 0.0f};
        vec3 yAxis = {0.0f, 1.0f, 0.0f};
        vec3 zAxis = {0.0f, 0.0f, 1.0f};
        versor qYaw, qPitch, qRoll, qYawPitch, qInstance, qSegment, qFinal;
        glm_quatv(qYaw, inst.yaw, yAxis);
        glm_quatv(qPitch, inst.pitch, xAxis);
        const float segmentZ0 = static_cast<float>(segment) /
                                    static_cast<float>(kBridgeColliderSegments) - 0.5f;
        const float segmentZ1 = static_cast<float>(segment + 1u) /
                                    static_cast<float>(kBridgeColliderSegments) - 0.5f;
        const float segmentRoll =
            inst.roll + inst.twist * ((segmentZ0 + segmentZ1) * 0.5f + 0.5f);
        glm_quatv(qRoll, segmentRoll, zAxis);
        glm_quat_mul(qYaw, qPitch, qYawPitch);
        glm_quat_mul(qYawPitch, qRoll, qInstance);
        glm_quat_normalize(qInstance);

        vec3 local = {x * widthScale, (y0 + y1) * 0.5f * widthScale, (z0 + z1) * 0.5f};
        vec3 rotated;
        glm_quat_rotatev(qInstance, local, rotated);
        float pos[3] = {inst.pos[0] + rotated[0] * inst.scale,
                        inst.pos[1] + rotated[1] * inst.scale,
                        inst.pos[2] + rotated[2] * inst.scale};
        float halfExtents[3] = {hx * inst.scale * widthScale,
                                hy * inst.scale * widthScale,
                                length * inst.scale * halfLengthScale};
        glm_quatv(qSegment, angle, xAxis);
        glm_quat_mul(qInstance, qSegment, qFinal);
        glm_quat_normalize(qFinal);
        return joltCreateBoxShape(halfExtents,
                                  pos,
                                  qFinal,
                                  JOLT_MOTION_STATIC,
                                  0.0f,
                                  0.6f,
                                  0.0f,
                                  engine::PHYSICS_PROP_USER_DATA);
    }

    // One continuous box per deck segment.  The small length overlap hides
    // seams between the angled boxes; the top follows the rendered planks.
    static JoltBody* propsBridgeCreateDeckBody(const engine::PropInstance& inst, u32 segment) {
        const float z0 = static_cast<float>(segment) /
                             static_cast<float>(kBridgeColliderSegments) - 0.5f;
        const float z1 = static_cast<float>(segment + 1u) /
                             static_cast<float>(kBridgeColliderSegments) - 0.5f;
        const float y0 = bridgeDeckY(z0) - kBridgeThickness * 0.5f;
        const float y1 = bridgeDeckY(z1) - kBridgeThickness * 0.5f;
        return propsBridgeCreateBox(inst,
                                    segment,
                                    0.0f,
                                    z0,
                                    y0,
                                    z1,
                                    y1,
                                    kBridgeHalfWidth,
                                    kBridgeThickness * 0.5f,
                                    0.51f);
    }

    // Match the two open rails on each side.  The end extensions at post
    // stations mirror the rendered members and keep the collision continuous.
    static JoltBody* propsBridgeCreateRailBody(const engine::PropInstance& inst,
                                               u32 segment,
                                               u32 side,
                                               u32 rail) {
        float z0 = static_cast<float>(segment) /
                       static_cast<float>(kBridgeColliderSegments) - 0.5f;
        float z1 = static_cast<float>(segment + 1u) /
                       static_cast<float>(kBridgeColliderSegments) - 0.5f;
        const float h = rail == 0 ? kBridgeRailHeight : kBridgeRailHeight * 0.52f;
        float y0 = bridgeDeckY(z0) + h;
        float y1 = bridgeDeckY(z1) + h;
        const float slope = (y1 - y0) / (z1 - z0);
        if (segment > 0 && segment % kBridgeRailStationStep == 0) {
            z0 -= kBridgePostHalfDepth;
            y0 -= slope * kBridgePostHalfDepth;
        }
        if (segment + 1u < kBridgeColliderSegments &&
            (segment + 1u) % kBridgeRailStationStep == 0) {
            z1 += kBridgePostHalfDepth;
            y1 += slope * kBridgePostHalfDepth;
        }
        const float x = side ? kBridgeHalfWidth - kBridgePostInset
                             : -kBridgeHalfWidth + kBridgePostInset;
        return propsBridgeCreateBox(inst,
                                    segment,
                                    x,
                                    z0,
                                    y0,
                                    z1,
                                    y1,
                                    kBridgePostHalfWidth,
                                    kBridgeRailHalfThickness,
                                    0.5f);
    }

    static u32 propsBridgeCollidersSync(float playerX,
                                        float playerZ,
                                        float radius,
                                        float radiusHyst,
                                        u32* budget) {
        const float radiusSq = radius * radius;
        const float hystSq = radiusHyst * radiusHyst;

        // Only the small active list is scanned for departure; the sorted
        // index below finds new bridges without scanning the whole map.
        for (auto it = g_activeBridgeColliders.begin();
             it != g_activeBridgeColliders.end();) {
            PropsBridgeCollider* c = *it;
            const float dx = c->instance.pos[0] - playerX;
            const float dz = c->instance.pos[2] - playerZ;
            if (dx * dx + dz * dz > hystSq) {
                propsBridgeRelease(*c);
                it = g_activeBridgeColliders.erase(it);
            } else {
                ++it;
            }
        }

        u32 created = 0;
        const float minX = playerX - radius;
        const float maxX = playerX + radius;
        auto first = std::lower_bound(
            g_bridgeColliders.begin(), g_bridgeColliders.end(), minX,
            [](const PropsBridgeCollider& c, float x) {
                return c.instance.pos[0] < x;
            });
        auto last = std::upper_bound(
            g_bridgeColliders.begin(), g_bridgeColliders.end(), maxX,
            [](float x, const PropsBridgeCollider& c) {
                return x < c.instance.pos[0];
            });
        for (auto it = first;
             it != last && *budget >= kBridgeColliderBodyCount;
             ++it) {
            if (it->active) continue;
            const float dx = it->instance.pos[0] - playerX;
            const float dz = it->instance.pos[2] - playerZ;
            if (dx * dx + dz * dz > radiusSq) continue;
            for (u32 s = 0; s < kBridgeColliderSegments; ++s) {
                const u32 deckIndex = s * kBridgeBodiesPerSegment;
                JoltBody* body = propsBridgeCreateDeckBody(it->instance, s);
                it->bodies[deckIndex] = body;
                if (body) created++;
                for (u32 side = 0; side < 2; side++) {
                    for (u32 rail = 0; rail < 2; rail++) {
                        const u32 index = deckIndex + 1 + side * 2 + rail;
                        body = propsBridgeCreateRailBody(it->instance, s, side, rail);
                        it->bodies[index] = body;
                        if (body) created++;
                    }
                }
            }
            it->active = true;
            g_activeBridgeColliders.push_back(&*it);
            *budget -= kBridgeColliderBodyCount;
        }
        return created;
    }

    static void propsColliderDrainPending(void) {
        std::vector<JoltBody*> pending;
        utils::threadLock(&g_stateLock);
        pending.swap(g_pendingBodyDestroy);
        utils::threadUnlock(&g_stateLock);
        for (JoltBody* b : pending) {
            if (b) joltBodyDestroy(b);
        }
    }

    // Per-frame collider streaming: activate cells within kPropColliderRadiusM
    // of the player, deactivate cells past the hysteresis radius, and free
    // tiles that left the collider window.  Body creation is frame-budgeted
    // (nearest tiles first) so a tile entry does not hitch.  Main thread only.
    static void propsColliderSync(void) {
        if (!engine::physicsSystemJoltActive()) return;
        vec3 playerPos = {};
        if (!playerGetPosition(playerPos)) return;

        engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
        if (!ht || !ht->initialized) return;

        const float tileSize     = ht->tileSizeMeters;
        const float cellSize     = tileSize / static_cast<float>(kPropColliderCellsPerSide);
        const float radius       = kPropColliderRadiusM;
        const float radiusSq     = radius * radius;
        const float radiusHyst   = kPropColliderRadiusM + kPropColliderHysteresisM;
        const float radiusHystSq = radiusHyst * radiusHyst;
        const float tileReach    = radiusHyst + cellSize;
        const float tileReachSq  = tileReach * tileReach;

        struct TileCand {
            PropsTileState* tile;
            float dist2;
        };
        TileCand cands[64];
        u32 candCount = 0;

        utils::threadLock(&g_stateLock);

        // Free tiles that left the collider window; collect the ones near the
        // player, nearest first for the body budget.
        for (u32 i = 0; i < g_tiles.size(); i++) {
            PropsTileState* t = &g_tiles[i];
            if (!t->inUse || t->building) continue;
            const float originX = static_cast<float>(t->tileX) * tileSize;
            const float originZ = static_cast<float>(t->tileZ) * tileSize;
            const float dx = (playerPos[0] < originX) ? originX - playerPos[0]
                             : (playerPos[0] > originX + tileSize) ? playerPos[0] - (originX + tileSize)
                             : 0.0f;
            const float dz = (playerPos[2] < originZ) ? originZ - playerPos[2]
                             : (playerPos[2] > originZ + tileSize) ? playerPos[2] - (originZ + tileSize)
                             : 0.0f;
            const float tileDist2 = dx * dx + dz * dz;
            if (tileDist2 > tileReachSq) {
                if (t->collidersBuilt) {
                    for (JoltBody* b : t->colliderBodies) {
                        if (b) joltBodyDestroy(b);
                    }
                    t->colliderBodies.clear();
                    t->colliderDescs.clear();
                    t->colliderCells.clear();
                    t->collidersBuilt = false;
                }
                continue;
            }
            if (candCount < 64) {
                cands[candCount].tile  = t;
                cands[candCount].dist2 = tileDist2;
                candCount++;
            }
        }

        // Insertion sort nearest first (candCount is tiny).
        for (u32 i = 1; i < candCount; i++) {
            TileCand key = cands[i];
            u32 j        = i;
            while (j > 0 && cands[j - 1].dist2 > key.dist2) {
                cands[j] = cands[j - 1];
                j--;
            }
            cands[j] = key;
        }

        u32 budget           = kPropColliderBodiesPerFrame;
        u32 createdThisFrame = 0;
        createdThisFrame += propsBridgeCollidersSync(playerPos[0],
                                                     playerPos[2],
                                                     radius,
                                                     radiusHyst,
                                                     &budget);
        for (u32 ci = 0; ci < candCount; ci++) {
            PropsTileState* t = cands[ci].tile;
            if (!t->collidersBuilt) propsColliderBuildTile(t);
            if (!t->collidersBuilt || t->colliderCells.empty()) continue;

            const float originX = static_cast<float>(t->tileX) * tileSize;
            const float originZ = static_cast<float>(t->tileZ) * tileSize;
            for (u32 cellIndex = 0; cellIndex < kPropColliderCellCount; cellIndex++) {
                PropColliderCell& cell = t->colliderCells[cellIndex];
                if (cell.count == 0 && !cell.active) continue;

                const u32 cx = cellIndex % kPropColliderCellsPerSide;
                const u32 cz = cellIndex / kPropColliderCellsPerSide;
                const float minX = originX + static_cast<float>(cx) * cellSize;
                const float maxX = minX + cellSize;
                const float minZ = originZ + static_cast<float>(cz) * cellSize;
                const float maxZ = minZ + cellSize;
                const float ddx = (playerPos[0] < minX) ? minX - playerPos[0]
                                  : (playerPos[0] > maxX) ? playerPos[0] - maxX
                                  : 0.0f;
                const float ddz = (playerPos[2] < minZ) ? minZ - playerPos[2]
                                  : (playerPos[2] > maxZ) ? playerPos[2] - maxZ
                                  : 0.0f;
                const float d2 = ddx * ddx + ddz * ddz;

                if (cell.active) {
                    if (d2 > radiusHystSq) {
                        for (u32 k = 0; k < cell.created; k++) {
                            JoltBody* b = t->colliderBodies[cell.start + k];
                            if (b) {
                                joltBodyDestroy(b);
                                t->colliderBodies[cell.start + k] = nullptr;
                            }
                        }
                        cell.created = 0;
                        cell.active  = false;
                    } else if (cell.created < cell.count && budget > 0) {
                        u32 n = cell.count - cell.created;
                        if (n > budget) n = budget;
                        for (u32 k = 0; k < n; k++) {
                            const u32 idx = cell.start + cell.created + k;
                            JoltBody* body = propsColliderCreateBody(t->colliderDescs[idx]);
                            t->colliderBodies[idx] = body;
                            if (body) createdThisFrame++;
                        }
                        cell.created += n;
                        budget -= n;
                    }
                } else if (cell.count > 0 && d2 <= radiusSq && budget > 0) {
                    cell.active = true;
                    u32 n = cell.count;
                    if (n > budget) n = budget;
                    for (u32 k = 0; k < n; k++) {
                        const u32 idx = cell.start + k;
                        JoltBody* body = propsColliderCreateBody(t->colliderDescs[idx]);
                        t->colliderBodies[idx] = body;
                        if (body) createdThisFrame++;
                    }
                    cell.created = n;
                    budget -= n;
                }
            }
        }
        utils::threadUnlock(&g_stateLock);
        if (g_propsDebug && createdThisFrame > 0) {
            utils::info("azgaarProps: collider bodies created this frame: %u", createdThisFrame);
        }
    }

    // ── Per-instance culling (v2) ─────────────────────────────────────────────
    // The scatter produces the full per-tile instance set (source of truth); the
    // cull stage compacts it to what the current camera can see (frustum +
    // per-species distance cap) and uploads the compacted set.  Re-culling is
    // dirty-checked: only when the camera has moved beyond its speed-aware travel
    // budget or rotated more than PROPS_CULL_ROT since the last cull, and only for tiles
    // whose inflated AABB actually straddles the frustum edge or a distance cap.
    // The margin keeps stale culls between re-culls from popping (screen-space
    // error shrinks with distance, so the far field is safe).

    // Per-species distance caps (metres): trees 800, grass/reed/flower/
    // cactus 400, shrub 180, rocks 500, buildings + landmarks 2000.
    // The grass tuft cap is the far-card ring while blades are live; the dense
    // fallback (blades off) keeps the old 400 m cap via propsCullDist.
    static const float kCullDist[AZGAAR_PROP_COUNT] = {
        [AZGAAR_PROP_GRASS_TUFT]     = 2200.0f,
        [AZGAAR_PROP_CONIFER]        = 800.0f,
        [AZGAAR_PROP_CONIFER_FAR]    = 800.0f,
        [AZGAAR_PROP_CONIFER_FAR2]   = 800.0f,
        [AZGAAR_PROP_CONIFER_SNOW]   = 800.0f,
        [AZGAAR_PROP_CONIFER_SNOW_FAR] = 800.0f,
        [AZGAAR_PROP_CONIFER_SNOW_FAR2] = 800.0f,
        [AZGAAR_PROP_DECIDUOUS]      = 800.0f,
        [AZGAAR_PROP_DECIDUOUS_FAR]  = 800.0f,
        [AZGAAR_PROP_DECIDUOUS_FAR2] = 800.0f,
        [AZGAAR_PROP_ACACIA]         = 800.0f,
        [AZGAAR_PROP_PALM]           = 800.0f,
        [AZGAAR_PROP_CACTUS]         = 400.0f,
        [AZGAAR_PROP_DEAD_TREE]      = 800.0f,
        [AZGAAR_PROP_REED]           = 400.0f,
        // Understory bushes are ~1 m tall and hidden by the grass blades beyond
        // a short distance, so they get a much tighter cap than the grass cards
        // (beyond this range they are sub-pixel dots, so the far shrub LOD also
        // keeps them cheap while they are still visible).
        [AZGAAR_PROP_SHRUB]          = 180.0f,
        [AZGAAR_PROP_SHRUB_FAR]      = 180.0f,
        [AZGAAR_PROP_ROCK]           = 500.0f,
        [AZGAAR_PROP_FLOWER]         = 400.0f,
        [AZGAAR_PROP_HUT]            = 2000.0f,
        [AZGAAR_PROP_HOUSE]          = 2000.0f,
        [AZGAAR_PROP_TOWER]          = 2000.0f,
        [AZGAAR_PROP_WALL]           = 2000.0f,
        [AZGAAR_PROP_TEMPLE]         = 2000.0f,
        [AZGAAR_PROP_DOCK]           = 2000.0f,
        [AZGAAR_PROP_GATE]           = 2000.0f,
        [AZGAAR_PROP_VOLCANO]        = 2000.0f,
        [AZGAAR_PROP_LIGHTHOUSE]     = 2000.0f,
        [AZGAAR_PROP_LIGHTHOUSE_CAP] = 2000.0f,
        [AZGAAR_PROP_RUIN_COLUMN]    = 2000.0f,
        [AZGAAR_PROP_RUIN_ARCH]      = 2000.0f,
        [AZGAAR_PROP_MINE_FRAME]     = 2000.0f,
        [AZGAAR_PROP_BRIDGE]         = 2000.0f,
        [AZGAAR_PROP_MINERAL]        = 400.0f,
        [AZGAAR_PROP_DUNE]           = 180.0f,
        [AZGAAR_PROP_FARM]           = 1200.0f,
        [AZGAAR_PROP_CAMP]           = 800.0f,
        [AZGAAR_PROP_WORKSHOP]       = 1200.0f,
        [AZGAAR_PROP_MARKET]         = 2000.0f,
        [AZGAAR_PROP_NPC]            = 512.0f,
    };

    // ── Impostor tier state (plans/proctree-impostors.md Phase 2) ─────────────
    // A mesh row is "impostor ready" when every active variant has a baked
    // atlas; only then does its cull cap extend past the old mesh cap, so the
    // extended instance ring is never uploaded without a card to draw it.  The
    // main thread writes the flags (azgaarPropsUpdate), cull workers read them
    // (relaxed atomics: a stale value only costs one extra upload/cull).
    static std::atomic<bool> g_impostorReady[AZGAAR_PROP_COUNT] = {};
    // Tree cull distance (m) once the impostor card tier is live: extends the
    // far ring past the old 800 m mesh cap.  The heightmap tile window is
    // 5 x 5 x 2048 m around the camera, so the instances exist well past it.
    static const float kImpostorTreeCullDist = 1600.0f;
    // Set when a row's readiness flips so propsCullUpdate re-compacts every
    // tile once (the uploaded survivor set was capped at the old distance).
    static bool g_impostorCullDirty = false;
    // Per atlas-species bitmask (bit v) of variants whose card atlas is loaded
    // and matches the active world.  Written on the main thread in
    // propsPollImpostorAtlases; cull workers read it relaxed to keep a near row
    // uploaded out to its mesh cap while that variant has no card (fallback).
    static std::atomic<u32> g_impostorAtlasMask[AZGAAR_PROP_COUNT] = {};

    // Lazy atlas requests (Phase 4): one entry per (atlas species, variant)
    // that a card tier can draw, built once at world init from the active
    // variant counts.  The per-frame request scan maps tile scatter range
    // species through g_impostorVariantLookup and queues only the variants
    // that actually occur within the impostor cull range of the camera.
    struct ImpostorVariantDef {
        u32 atlasSp = 0;
        u32 variant = 0;
        u32 seed    = 0;
        u32 bakeSp  = 0;  // mesh LOD row rendered by the bake (group's lowest LOD)
    };
    static std::vector<ImpostorVariantDef> g_impostorVariants = {};
    static const u32 kImpostorVariantSlots = 32;  // kTreeVariants
    static i32 g_impostorVariantLookup[AZGAAR_PROP_COUNT][kImpostorVariantSlots] = {};
    // Variants of a row that currently occur in tiles within the impostor cull
    // range (bitmask per variant, rebuilt on every lazy scan).  A row's cull cap
    // extends to kImpostorTreeCullDist only when every variant it actually uses
    // near the camera has a usable atlas, so a far-ring instance is always
    // covered by a card (or its far2 fallback) instead of vanishing.
    static u32 g_impostorSeenMask[AZGAAR_PROP_COUNT] = {};
    static const float kImpostorRequestIntervalM = 32.0f;  // rescan after this travel

    static float propsCullDist(u32 sp) {
        if (sp == AZGAAR_PROP_GRASS_TUFT && engine::vulkanGrassIsDisabled()) {
            return 400.0f;  // dense 0.25/m² fallback, original range
        }
        if (sp < AZGAAR_PROP_COUNT && g_impostorReady[sp].load(std::memory_order_relaxed)) {
            return kImpostorTreeCullDist;
        }
        return kCullDist[sp];
    }

#define PROPS_CULL_MARGIN 40.0f  // conservative margin on frustum + caps
#define PROPS_CULL_MOVE 8.0f     // base re-cull travel threshold
#define PROPS_CULL_MAX_MOVE 32.0f
#define PROPS_CULL_GLOBAL_MOVE 64.0f
#define PROPS_CULL_GLOBAL_MAX_MOVE 256.0f
#define PROPS_CULL_TILE_SPEED_SCALE 0.10f
#define PROPS_CULL_GLOBAL_SPEED_SCALE 0.50f
// Whole-map global sets (settlements / landmarks) are expensive to compact
// (~50 ms for the full map) and only their 2000 m distance caps depend on the
// camera position.  Their threshold therefore grows faster with speed than
// the per-tile threshold; cap margins below cover the additional travel.
// Re-culling every tile on every ~5 deg turn meant a tile compaction + GPU
// upload every few frames while mouse-turning.  A wider rotation budget keeps
// the number of re-culls low; the sweep margin below grows with it so trees
// entering the frustum between re-culls are already in the uploaded set.
#define PROPS_CULL_ROT (15.0f * static_cast<float>(M_PI) / 180.0f)  // ... or rotates more than this
// Frustum sweep between re-culls: a point at distance d moves ~d*sin(ROT) under
// a ROT rotation (plus MOVE of translation).  Inflates the per-instance frustum
// test so distant trees stay "warm" and don't pop as the frustum sweeps.  The
// 1.2 factor covers one frame of rotation quantization past PROPS_CULL_ROT.
#define PROPS_CULL_ROT_SWEEP sinf(PROPS_CULL_ROT * 1.2f)
// Upper bound on how many frames a pending cull may wait for the frustum planes
// to stop moving (see propsCullUpdate).  Normally 1-2; the cap is the safety
// valve so a camera that never converges bit-exactly cannot starve props.
#define PROPS_CULL_HOLD_MAX 10

// Near/far LOD switch threshold (m).  Pushed to the GPU each frame
// (propsLodRange in globalset.shader steps on this live camera distance).
// The switch dissolves over the dithered fade band (PROPS_LOD_FADE).  The
// species cull edge additionally fades opacity to zero in the shader.
#define PROPS_LOD_SWITCH 100.0f

// Second far LOD switch (m): trees beyond this use the *_FAR2 meshes.  Far2
// tessellates the bark down further and keeps the far tier's leaf fields, so
// the crown geometry is identical and the switch cannot be seen.  The
// hysteresis ring below keeps both tiers alive across the fade band.
#define PROPS_LOD_FAR2_SWITCH 250.0f

// Impostor card switch (m): the impostor cards are an extra tier past the old
// tree mesh cull cap (kCullDist trees = 800 m), not a replacement for the
// far2 mesh tier.  Pushed as props.lod.w; 0 disables the card tier.  The mesh
// tiers stay unchanged below this switch (near < 100, far 100..250, far2
// 250..800); past it the far2 mesh collapses and the card tier draws the
// extended 800..1600 m ring.  Hysteresis for this switch needs no cull change:
// the card and the far2 mesh share the same instance rows, which already stay
// uploaded from FAR2_SWITCH - PROPS_LOD_CULL_MARGIN out to the cull cap.
#define PROPS_IMPOSTOR_SWITCH 800.0f

// Half-width (m) of the dithered cross-fade band around each LOD switch.  The
// vertex shader hands the fragment shaders a visibility interval in noise
// space; fragments outside it are dithered out, so the tier dissolves over the
// band instead of popping.  Must fit inside the hysteresis ring so both sides
// are uploaded for the whole fade, and the two bands must not overlap.
#define PROPS_LOD_FADE 12.0f

// Hysteresis margin (m) around the switch.  The cull stage keeps BOTH LOD
// instances within [SWITCH-margin, SWITCH+margin] so both sides are uploaded
// across the dithered fade band and a tree at the boundary does not flicker as
// the camera moves between re-culls.  It must cover the fade half-width plus
// the max camera movement between re-culls (the runtime move margin): a tier culled for
// sitting outside SWITCH-margin can still become visible in the fade band
// before the next re-cull, leaving dithered holes in the tree.
#define PROPS_LOD_CULL_MARGIN 24.0f

// The cull stage keeps the far side outside SWITCH-margin; if the switch ever
// drops below the margin that ring inverts and trees near the camera vanish
// entirely (both sides culled/hidden at once).
static_assert(PROPS_LOD_SWITCH > PROPS_LOD_CULL_MARGIN,
              "PROPS_LOD_SWITCH must stay outside PROPS_LOD_CULL_MARGIN");
static_assert(PROPS_LOD_FADE <= PROPS_LOD_CULL_MARGIN,
              "PROPS_LOD_FADE must stay inside PROPS_LOD_CULL_MARGIN");
static_assert(PROPS_LOD_CULL_MARGIN >= PROPS_LOD_FADE + PROPS_CULL_MOVE,
              "PROPS_LOD_CULL_MARGIN must cover the fade band plus camera travel between re-culls");
static_assert(PROPS_LOD_SWITCH > PROPS_LOD_FADE + PROPS_CULL_MAX_MOVE,
              "PROPS_LOD_SWITCH must cover the maximum high-speed travel margin");
static_assert(PROPS_LOD_FAR2_SWITCH - PROPS_LOD_SWITCH > 2.0f * PROPS_LOD_FADE,
              "PROPS_LOD_FADE bands must not overlap");
static_assert(PROPS_IMPOSTOR_SWITCH - PROPS_LOD_FAR2_SWITCH > 2.0f * PROPS_LOD_FADE,
              "PROPS_LOD_FADE bands must not overlap");
static_assert(PROPS_IMPOSTOR_SWITCH > PROPS_LOD_CULL_MARGIN,
              "PROPS_IMPOSTOR_SWITCH must stay outside PROPS_LOD_CULL_MARGIN");

    // Active mesh/card switch distance (m): 0 when the card tier is off, the
    // near-only experiment value when set, else PROPS_IMPOSTOR_SWITCH (the
    // additive 800..1600 m ring past the mesh tiers).  Pushed as props.lod.w.
    static float propsImpostorSwitchM(void) {
        if (!g_impostorsEnabled) return 0.0f;
        return g_impostorNearOnlyM > 0.0f ? g_impostorNearOnlyM : PROPS_IMPOSTOR_SWITCH;
    }

    // True when the card switch sits inside the mesh tiers: the far and far2
    // mesh tiers are dropped, the near mesh is the only mesh tier, and the far2
    // instances feed the card tier from the switch out to the cull cap.
    static bool propsNearOnlyCards(void) {
        return g_impostorsEnabled && g_impostorNearOnlyM > 0.0f;
    }

    // Atlas species whose card atlas covers a near-LOD tree mesh row.  The atlas
    // is keyed on the near species (conifer / deciduous), so the near row reads
    // the same atlas bitmask as its far2 twin's card row.
    static u32 propsNearRowAtlasSpecies(u32 sp) {
        if (sp == AZGAAR_PROP_CONIFER || sp == AZGAAR_PROP_DECIDUOUS) return sp;
        return NO_IMPOSTOR_SPECIES;
    }

    struct CullCam {
        float pos[3];
        float yaw, pitch;
        bool valid;
    };

    static CullCam g_cullCam = {};

    struct PropsCullMotion {
        float tileMove;
        float globalMove;
        float tileCapMargin;
        float globalCapMargin;
    };

    static float g_motionPrevPos[3] = {};
    static bool g_motionHavePrev = false;
    static u64 g_cullJobId = 0;

    static void propsCullMotionReset() {
        g_cullCam = {};
        g_motionHavePrev = false;
    }

    // azgaarPropsUpdate runs in the fixed ECS update.  Estimate speed from the
    // actual camera displacement and the fixed dt, rather than assuming a
    // particular fast-fly speed.  The first sample uses the conservative base
    // thresholds; subsequent samples scale the travel budget with speed.
    static PropsCullMotion propsCullMotionForCamera(const float camPos[3]) {
        float distance = 0.0f;
        if (g_motionHavePrev) {
            const float dx = camPos[0] - g_motionPrevPos[0];
            const float dy = camPos[1] - g_motionPrevPos[1];
            const float dz = camPos[2] - g_motionPrevPos[2];
            distance = sqrtf(dx * dx + dy * dy + dz * dz);
        }
        const float dt = utils::timer.dt > 0.0f ? utils::timer.dt : 1.0f / 60.0f;
        const float speed = g_motionHavePrev ? distance / dt : 0.0f;
        memcpy(g_motionPrevPos, camPos, sizeof(g_motionPrevPos));
        g_motionHavePrev = true;

        PropsCullMotion motion = {};
        motion.tileMove = std::clamp(speed * PROPS_CULL_TILE_SPEED_SCALE,
                                     PROPS_CULL_MOVE, PROPS_CULL_MAX_MOVE);
        motion.globalMove = std::clamp(speed * PROPS_CULL_GLOBAL_SPEED_SCALE,
                                       PROPS_CULL_GLOBAL_MOVE, PROPS_CULL_GLOBAL_MAX_MOVE);
        motion.tileCapMargin = fmaxf(PROPS_CULL_MARGIN, motion.tileMove);
        motion.globalCapMargin = fmaxf(PROPS_CULL_MARGIN, motion.globalMove);
        return motion;
    }

    // Whole-map global instance sets (settlement buildings / landmarks).  The
    // owning module registers its full set once; the cull stage compacts it like
    // the tiles and re-uploads it as the camera moves.
    struct PropsGlobalSet {
        bool inUse;
        PropsSourcePtr source;
        u32 instanceCount;
        u32 rangeCount;
        float aabbMin[3], aabbMax[3];
        std::vector<engine::PropInstance> cullInstances;
        u32 cullCount;
        std::vector<engine::PropTileRange> cullRanges;
        u32 cullRangeCount;
        bool needsCull;
        u32 cullHold;  // frames a pending cull has waited for the planes to settle
        bool culling;  // a cull job is in flight through completion
        u64 cullActiveId;
        float cullMoveMargin;
        float cullCapMargin;
        // Camera that produced the current compacted set.  Whole-map sets keep
        // all instances within the distance caps and rely on their bucketed
        // range AABBs for frustum culling, so rotation alone never invalidates
        // them; only camera translation (distance caps) does.
        float cullCamPos[3];
        bool cullCamValid;
    };

    static PropsGlobalSet g_globalSet   = {};  // settlement buildings
    static PropsGlobalSet g_landmarkSet = {};  // landmarks

    // One cull job (runs on the pool thread).  It owns a shared immutable
    // source snapshot; compaction and upload never hold g_stateLock.  Lock
    // order when both are needed: g_stateLock → uploadLock.
    struct CullJob {
        bool isGlobal;
        bool landmarks;
        i32 tileX, tileZ;
        u64 readyStamp;
        u64 requestId;
        PropsSourcePtr source;
        float moveMargin;
        float capMargin;
        float camPos[3];
        float planes[6][4];
        float yaw, pitch;
    };

    // AABB vs frustum-plane helpers (plane inside test: dot(n,p)+w >= 0).
    static bool propsAabbOutsideFrustum(const float bmin[3],
                                        const float bmax[3],
                                        const float planes[6][4]) {
        for (int i = 0; i < 6; i++) {
            float px = planes[i][0] >= 0.0f ? bmax[0] : bmin[0];
            float py = planes[i][1] >= 0.0f ? bmax[1] : bmin[1];
            float pz = planes[i][2] >= 0.0f ? bmax[2] : bmin[2];
            if (planes[i][0] * px + planes[i][1] * py + planes[i][2] * pz + planes[i][3] < 0.0f) {
                return true;
            }
        }
        return false;
    }

    static bool propsAabbInsideFrustum(const float bmin[3],
                                       const float bmax[3],
                                       const float planes[6][4]) {
        for (int i = 0; i < 6; i++) {
            float px = planes[i][0] >= 0.0f ? bmin[0] : bmax[0];
            float py = planes[i][1] >= 0.0f ? bmin[1] : bmax[1];
            float pz = planes[i][2] >= 0.0f ? bmin[2] : bmax[2];
            if (planes[i][0] * px + planes[i][1] * py + planes[i][2] * pz + planes[i][3] < 0.0f) {
                return false;
            }
        }
        return true;
    }

    // Squared distance from p to the farthest point of the AABB.
    static float propsAabbFarDistSq(const float p[3], const float bmin[3], const float bmax[3]) {
        float dx = (p[0] < bmin[0])   ? (bmin[0] - p[0])
                   : (p[0] > bmax[0]) ? (p[0] - bmax[0])
                                      : fmaxf(p[0] - bmin[0], bmax[0] - p[0]);
        float dy = (p[1] < bmin[1])   ? (bmin[1] - p[1])
                   : (p[1] > bmax[1]) ? (p[1] - bmax[1])
                                      : fmaxf(p[1] - bmin[1], bmax[1] - p[1]);
        float dz = (p[2] < bmin[2])   ? (bmin[2] - p[2])
                   : (p[2] > bmax[2]) ? (p[2] - bmax[2])
                                      : fmaxf(p[2] - bmin[2], bmax[2] - p[2]);
        return dx * dx + dy * dy + dz * dz;
    }

    // Squared distance from p to the closest point of the AABB (0 if p is inside).
    static float propsAabbNearDistSq(const float p[3], const float bmin[3], const float bmax[3]) {
        float dx = (p[0] < bmin[0]) ? (bmin[0] - p[0]) : (p[0] > bmax[0]) ? (p[0] - bmax[0]) : 0.0f;
        float dy = (p[1] < bmin[1]) ? (bmin[1] - p[1]) : (p[1] > bmax[1]) ? (p[1] - bmax[1]) : 0.0f;
        float dz = (p[2] < bmin[2]) ? (bmin[2] - p[2]) : (p[2] > bmax[2]) ? (p[2] - bmax[2]) : 0.0f;
        return dx * dx + dy * dy + dz * dz;
    }

    // Compacts `src` (grouped by (species, variant) per `ranges`) into `dst`,
    // keeping instances inside the frustum + per-species distance cap.  Fills
    // `outRanges` (capacity >= total survivors; each surviving instance may
    // start a new range) with spatially bucketed ranges so the GPU pass can
    // cull tightly per range (shadow cascades, colour/prepass frustum).
    // Returns the survivor counts via outCount / outRangeCount.
    static const float PROPS_RANGE_CELL = 128.0f; // metres, spatial bucket side
    struct PropsSurvivor {
        engine::PropInstance inst;
        float sx, sy, sz, sr;
        u64 bucket;
    };
    static void propsCullCompact(const engine::PropInstance* src,
                                 const engine::PropTileRange* ranges,
                                 u32 rangeCount,
                                 engine::PropInstance* dst,
                                 engine::PropTileRange* outRanges,
                                 const float camPos[3],
                                 const float planes[6][4],
                                 bool clipFrustum,
                                 float moveMargin,
                                 float capMargin,
                                 u32* outCount,
                                 u32* outRangeCount) {
        u32 base[AZGAAR_PROP_COUNT];
        u32 a = 0;
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            base[s] = a;
            a += g_variantCount[s];
        }

        const float lodMargin = fmaxf(PROPS_LOD_CULL_MARGIN, PROPS_LOD_FADE + moveMargin);
        std::vector<PropsSurvivor> surv;
        u32 w = 0, rc = 0;
        for (u32 r = 0; r < rangeCount; r++) {
            const engine::PropTileRange* rng = &ranges[r];
            u32 sp                           = rng->species;
            if (sp >= AZGAAR_PROP_COUNT) continue;
            const u32 variant = rng->variant;
            u32 c0 = rng->start, c1 = rng->start + rng->count;
            float cap = propsCullDist(sp) + capMargin;
            cap *= cap;
            // LOD gate (XZ distance, matching propsLodRange in globalset.shader):
            // the hidden LOD side collapses to a point on the GPU, so it needs no
            // upload outside the hysteresis ring — the GPU would only process its
            // geometry to collapse it.  Near is kept inside SWITCH+margin, far is
            // kept outside SWITCH-margin; both are kept in between so the
            // dithered fade band has both tiers.
            float lodMinSq = 0.0f, lodMaxSq = 0.0f;
            u32 role = propsLodRole(sp);
            const bool nearOnly = propsNearOnlyCards();
            if (role == 0) {
                const u32 cardSp = nearOnly ? propsNearRowAtlasSpecies(sp) : NO_IMPOSTOR_SPECIES;
                if (cardSp != NO_IMPOSTOR_SPECIES) {
                    // Near-only cards: the near mesh dies at the card switch once
                    // the variant's card atlas is loaded; while the card is
                    // missing the near mesh stays uploaded to its mesh cap as the
                    // fallback (no max gate, the species cap applies).
                    if (variant < kImpostorVariantSlots &&
                        (g_impostorAtlasMask[cardSp].load(std::memory_order_relaxed) &
                         (1u << variant)) != 0) {
                        float m  = g_impostorNearOnlyM + lodMargin;
                        lodMaxSq = m * m;
                    }
                } else {
                    float m  = PROPS_LOD_SWITCH + lodMargin;
                    lodMaxSq = m * m;
                }
            } else if (role == 1) {
                // Near-only cards drop the far mesh tier entirely.
                if (nearOnly) continue;
                float m  = PROPS_LOD_SWITCH - lodMargin;
                lodMinSq = m * m;
                float m2 = PROPS_LOD_FAR2_SWITCH + lodMargin;
                lodMaxSq = m2 * m2;
            } else if (role == 3) {
                // far2 rows feed the card tier; in near-only mode they are needed
                // from the card switch out instead of from the far2 switch.
                float sw = nearOnly ? g_impostorNearOnlyM : PROPS_LOD_FAR2_SWITCH;
                float m  = sw - lodMargin;
                lodMinSq = m * m;
            } else if (role == 4) {
                float m  = PROPS_LOD_SWITCH - lodMargin;
                lodMinSq = m * m;
            }
            surv.clear();
            for (u32 i = c0; i < c1; i++) {
                const engine::PropInstance* inst = &src[i];
                float dx                         = inst->pos[0] - camPos[0];
                float dy                         = inst->pos[1] - camPos[1];
                float dz                         = inst->pos[2] - camPos[2];
                if (dx * dx + dy * dy + dz * dz > cap) continue;
                float xzsq = dx * dx + dz * dz;
                if ((lodMaxSq > 0.0f && xzsq > lodMaxSq) || (lodMinSq > 0.0f && xzsq < lodMinSq)) {
                    continue;
                }
                u32 row = base[sp] + inst->variant;
                // Inflated variant sphere: centre + radius in world space.
                float sx = inst->pos[0], sy = inst->pos[1], sz = inst->pos[2];
                float sr = inst->scale;
                if (row < g_variantSphereRows) {
                    const float widthScale = inst->widthScale > 0.0f ? inst->widthScale : 1.0f;
                    const float cullWidthScale = fmaxf(1.0f, widthScale);
                    sx += inst->scale * cullWidthScale * g_variantSphereC[row * 3 + 0];
                    sy += inst->scale * g_variantSphereC[row * 3 + 1];
                    sz += inst->scale * g_variantSphereC[row * 3 + 2];
                    sr  = inst->scale * g_variantSphereR[row] * cullWidthScale;
                }
                if (clipFrustum && row < g_variantSphereRows) {
                    // Distance-scaled frustum margin: covers the frustum sweep
                    // between re-culls (rotation ~d*sin(ROT), translation ~MOVE).
                    float cdx   = sx - camPos[0];
                    float cdy   = sy - camPos[1];
                    float cdz   = sz - camPos[2];
                    float cdist = sqrtf(cdx * cdx + cdy * cdy + cdz * cdz);
                    float rad   = sr + cdist * PROPS_CULL_ROT_SWEEP + moveMargin;
                    bool out    = false;
                    for (int p = 0; p < 6; p++) {
                        const float* pl = planes[p];
                        if (pl[0] * sx + pl[1] * sy + pl[2] * sz + pl[3] < -rad) {
                            out = true;
                            break;
                        }
                    }
                    if (out) continue;
                }
                float cellX = floorf(sx / PROPS_RANGE_CELL);
                float cellZ = floorf(sz / PROPS_RANGE_CELL);
                u64   bucket = (static_cast<u64>(static_cast<u32>(static_cast<i32>(cellZ))) << 32) |
                               static_cast<u32>(static_cast<i32>(cellX));
                surv.push_back(PropsSurvivor{*inst, sx, sy, sz, sr, bucket});
            }
            if (surv.empty()) continue;
            std::sort(surv.begin(), surv.end(),
                      [](const PropsSurvivor& l, const PropsSurvivor& rr) {
                          return l.bucket < rr.bucket;
                      });
            // Emit one range per spatial bucket with a tight AABB.
            u32 start = 0;
            while (start < surv.size()) {
                u32 end = start + 1;
                while (end < surv.size() && surv[end].bucket == surv[start].bucket) end++;
                float aabbMin[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
                float aabbMax[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
                for (u32 k = start; k < end; k++) {
                    const PropsSurvivor& s = surv[k];
                    // Small sway/player-push margin so a tight range AABB never
                    // clips geometry displaced beyond the rest-pose sphere.
                    float rad = s.sr + 2.0f;
                    if (s.sx - rad < aabbMin[0]) aabbMin[0] = s.sx - rad;
                    if (s.sy - rad < aabbMin[1]) aabbMin[1] = s.sy - rad;
                    if (s.sz - rad < aabbMin[2]) aabbMin[2] = s.sz - rad;
                    if (s.sx + rad > aabbMax[0]) aabbMax[0] = s.sx + rad;
                    if (s.sy + rad > aabbMax[1]) aabbMax[1] = s.sy + rad;
                    if (s.sz + rad > aabbMax[2]) aabbMax[2] = s.sz + rad;
                    dst[w + (k - start)] = s.inst;
                }
                u32 c = end - start;
                outRanges[rc] = engine::PropTileRange{.species = sp,
                                                      .variant = rng->variant,
                                                      .start   = w,
                                                      .count   = c,
                                                      .aabb    = {aabbMin[0],
                                                                  aabbMin[1],
                                                                  aabbMin[2],
                                                                  aabbMax[0],
                                                                  aabbMax[1],
                                                                  aabbMax[2]}};
                rc++;
                w += c;
                start = end;
            }
        }
        *outCount      = w;
        *outRangeCount = rc;
    }

    // One cull job.  Compaction runs on the worker using the job-owned shared
    // source, and the GPU upload runs without g_stateLock.  The active ID is
    // retained through the hand-off so a newer job cannot overtake it.
    // Called with g_stateLock held.  A compacted set remains valid while the
    // camera is inside the translation/rotation sweep used to build it.
    static bool propsCullPoseCurrent(const CullJob* job) {
        if (!g_cullCam.valid) return false;
        const float dx = g_cullCam.pos[0] - job->camPos[0];
        const float dy = g_cullCam.pos[1] - job->camPos[1];
        const float dz = g_cullCam.pos[2] - job->camPos[2];
        const float move = fmaxf(PROPS_CULL_MOVE, job->moveMargin);
        if (dx * dx + dy * dy + dz * dz > move * move) return false;
        if (job->isGlobal) return true;
        const float dyaw = g_cullCam.yaw - job->yaw;
        const float dpitch = g_cullCam.pitch - job->pitch;
        return dyaw * dyaw + dpitch * dpitch <= PROPS_CULL_ROT * PROPS_CULL_ROT;
    }

    static PropsTileState* propsCullTileFind(const CullJob* job) {
        for (u32 i = 0; i < g_tiles.size(); i++) {
            PropsTileState& tile = g_tiles[i];
            if (tile.tileX == job->tileX && tile.tileZ == job->tileZ &&
                tile.readyStamp == job->readyStamp && tile.cullActiveId == job->requestId) {
                return &tile;
            }
        }
        return nullptr;
    }

    static void propsCullJob(void* userData) {
        CullJob* job        = (CullJob*)userData;
        double cT0          = utils::nanos();
        static int cHitchOn = -1;
        if (cHitchOn < 0) cHitchOn = getenv("ENGINE_HITCH_DEBUG") != nullptr;

        std::vector<engine::PropInstance> cullOut;
        std::vector<engine::PropTileRange> cullRO;
        double compactMs = 0.0;
        u32 w = 0, rc = 0;
        if (job->source && !job->source->instances.empty()) {
            cullOut.resize(job->source->instances.size());
            cullRO.resize(job->source->instances.size());
            propsCullCompact(job->source->instances.data(),
                             job->source->ranges.data(),
                             static_cast<u32>(job->source->ranges.size()),
                             cullOut.data(),
                             cullRO.data(),
                             job->camPos,
                             job->planes,
                             !job->isGlobal,
                             job->moveMargin,
                             job->capMargin,
                             &w,
                             &rc);
            compactMs = (utils::nanos() - cT0) / 1e6;
        }

        if (job->isGlobal) {
            PropsGlobalSet* gs = job->landmarks ? &g_landmarkSet : &g_globalSet;
            float aabbMin[3], aabbMax[3];
            bool upload = false;
            utils::threadLock(&g_stateLock);
            memcpy(aabbMin, gs->aabbMin, sizeof(aabbMin));
            memcpy(aabbMax, gs->aabbMax, sizeof(aabbMax));
            if (gs->culling && gs->cullActiveId == job->requestId) {
                if (gs->source == job->source && gs->inUse &&
                    propsCullPoseCurrent(job) && gs->instanceCount > 0) {
                    upload = true;
                } else {
                    gs->culling = false;
                    gs->cullActiveId = 0;
                    gs->needsCull = gs->inUse;
                }
            }
            utils::threadUnlock(&g_stateLock);

            if (upload) {
                if (g_propsDebug) {
                    utils::info("azgaarProps: cull %s: %u -> %u instances",
                                job->landmarks ? "landmarks" : "settlements",
                                static_cast<unsigned>(job->source->instances.size()), w);
                }
                if (job->landmarks) {
                    engine::vulkanAzgaarPropsSetLandmarks(cullOut.data(), w, cullRO.data(), rc,
                                                          aabbMin, aabbMax);
                } else {
                    engine::vulkanAzgaarPropsSetGlobal(cullOut.data(), w, cullRO.data(), rc,
                                                       aabbMin, aabbMax);
                }

                utils::threadLock(&g_stateLock);
                if (gs->culling && gs->cullActiveId == job->requestId) {
                    const bool current = gs->source == job->source && gs->inUse &&
                                         propsCullPoseCurrent(job);
                    gs->culling = false;
                    gs->cullActiveId = 0;
                    if (current) {
                        gs->cullInstances  = std::move(cullOut);
                        gs->cullRanges     = std::move(cullRO);
                        gs->cullCount      = w;
                        gs->cullRangeCount = rc;
                        memcpy(gs->cullCamPos, job->camPos, sizeof(gs->cullCamPos));
                        gs->cullMoveMargin = job->moveMargin;
                        gs->cullCapMargin = job->capMargin;
                        gs->cullCamValid = true;
                        gs->needsCull = false;
                    } else {
                        gs->needsCull = gs->inUse;
                    }
                }
                utils::threadUnlock(&g_stateLock);
            }
        } else {
            bool upload = false;
            utils::threadLock(&g_stateLock);
            PropsTileState* tile = propsCullTileFind(job);
            if (tile && tile->culling) {
                if (tile->source == job->source && tile->inUse && !tile->building &&
                    propsCullPoseCurrent(job) && tile->instanceCount > 0) {
                    upload = true;
                } else {
                    tile->culling = false;
                    tile->cullActiveId = 0;
                    tile->needsCull = tile->inUse;
                }
            }
            utils::threadUnlock(&g_stateLock);

            if (upload) {
                if (g_propsDebug) {
                    utils::info("azgaarProps: cull tile(%d,%d): %u -> %u instances",
                                job->tileX, job->tileZ,
                                static_cast<unsigned>(job->source->instances.size()), w);
                }
                engine::vulkanAzgaarPropsSetTile(job->tileX, job->tileZ, job->readyStamp,
                                                 cullOut.data(), w, cullRO.data(), rc);

                utils::threadLock(&g_stateLock);
                tile = propsCullTileFind(job);
                if (tile && tile->culling) {
                    const bool current = tile->source == job->source && tile->inUse &&
                                         !tile->building && propsCullPoseCurrent(job);
                    tile->culling = false;
                    tile->cullActiveId = 0;
                    if (current) {
                        tile->cullInstances  = std::move(cullOut);
                        tile->cullRanges     = std::move(cullRO);
                        tile->cullCount      = w;
                        tile->cullRangeCount = rc;
                        memcpy(tile->cullCamPos, job->camPos, sizeof(job->camPos));
                        tile->cullYaw = job->yaw;
                        tile->cullPitch = job->pitch;
                        tile->cullMoveMargin = job->moveMargin;
                        tile->cullCapMargin = job->capMargin;
                        tile->cullCamValid = true;
                        tile->needsCull = false;
                    } else {
                        tile->needsCull = tile->inUse;
                    }
                }
                utils::threadUnlock(&g_stateLock);
            }
        }
        if (cHitchOn) {
            utils::info("HITCH: cull job %s(%d,%d) %.1f ms (worker; compact %.3f ms)",
                        job->isGlobal ? (job->landmarks ? "landmarks" : "global") : "tile",
                        job->tileX,
                        job->tileZ,
                        (utils::nanos() - cT0) / 1e6,
                        compactMs);
        }
        delete job;
    }

    // Per-frame cull pass (dirty-checked).  Evaluates each resident tile + the
    // global sets against the current camera and enqueues cull jobs where the
    // uploaded set no longer matches what is visible.
    static void propsCullUpdate(engine::HeightmapTerrain* ht,
                                const engine::HeightmapTileView* views,
                                u32 n,
                                const PropsCullMotion& motion) {
        engine::Entity* camEntity = engine::cameraGetEntity();
        if (!camEntity) return;
        engine::Camera* cam = getComponent(camEntity->scene, engine::Camera, camEntity->id);
        if (!cam) return;
        engine::Transform* t = getComponent(camEntity->scene, engine::Transform, camEntity->id);
        if (!t) return;
        float camPos[3] = {t->pos[0], t->pos[1], t->pos[2]};

        const bool cameraCurrent = engine::cameraIsCurrent();

        // Each set is dirty-checked against its own uploaded camera pose.
        // The latest pose is published under g_stateLock for worker completion.

        float planes[6][4];
        for (int i = 0; i < 6; i++) {
            for (int c = 0; c < 4; c++) planes[i][c] = cam->cameraUbo.frustumPlanes[i][c];
        }

        // The camera UBO's frustum planes can lag the camera transform by a
        // frame: the transform is written by the player/camera systems, the UBO
        // is rebuilt later by CameraSystem.  Right after load (and after any
        // teleport) the saved transform is applied while the UBO still holds the
        // planes of the previous view, so a cull taken in that window describes
        // a frustum the camera is not in — which is how the tree line vanished
        // at load and only came back once the player rotated past the re-cull
        // threshold.
        //
        // Track the planes frame to frame: a pending corrective cull waits
        // while the UBO planes are still settling (see the hold below), so a
        // cull never bakes a transient frustum.
        static float s_prevPlanes[6][4];
        static bool s_prevPlanesValid = false;
        bool planesStable = true;
        if (s_prevPlanesValid) {
            for (int i = 0; i < 6 && planesStable; i++) {
                for (int c = 0; c < 4; c++) {
                    float d = planes[i][c] - s_prevPlanes[i][c];
                    if (d > 1e-4f || d < -1e-4f) {
                        planesStable = false;
                        break;
                    }
                }
            }
        }
        for (int i = 0; i < 6; i++) {
            for (int c = 0; c < 4; c++) s_prevPlanes[i][c] = planes[i][c];
        }
        s_prevPlanesValid = true;
        // A stale camera (UBO planes not matching the transform, e.g. the
        // first gameplay frame or a teleport) invalidates the cull.  Normal
        // camera motion is handled by the dirty thresholds above: treating
        // every moving frame as "planes changed" forced a re-cull of every
        // tile and both global sets on every mouse-look frame.
        if (!cameraCurrent) planesStable = false;
        const bool planesChanged = !cameraCurrent;
        float tileSize = ht->tileSizeMeters;
        float yMax = (g_world && g_world->maxLandHeightM > 0.0f) ? g_world->maxLandHeightM + 64.0f
                                                                 : 64.0f;

        u32 enqueued = 0;
        // An impostor atlas completing mid-run extends the tree cull distance;
        // the tiles' uploaded survivor sets were compacted with the old cap, so
        // force one re-compact of every tile.
        const bool impostorDirty = g_impostorCullDirty;
        g_impostorCullDirty      = false;
        utils::threadLock(&g_stateLock);
        g_cullCam.pos[0] = camPos[0];
        g_cullCam.pos[1] = camPos[1];
        g_cullCam.pos[2] = camPos[2];
        g_cullCam.yaw = cam->yaw;
        g_cullCam.pitch = cam->pitch;
        g_cullCam.valid = cameraCurrent;
        for (u32 k = 0; k < g_tiles.size(); k++) {
            PropsTileState* tile = &g_tiles[k];
            if (!tile->inUse || tile->building || tile->instanceCount == 0 || !tile->source)
                continue;
            if (planesChanged || impostorDirty) tile->needsCull = true;
            bool tileDirty = planesChanged || !tile->cullCamValid;
            if (!tileDirty) {
                const float dx = camPos[0] - tile->cullCamPos[0];
                const float dy = camPos[1] - tile->cullCamPos[1];
                const float dz = camPos[2] - tile->cullCamPos[2];
                const float dyaw = cam->yaw - tile->cullYaw;
                const float dpitch = cam->pitch - tile->cullPitch;
                const float moveLimit = fminf(motion.tileMove,
                                              fmaxf(PROPS_CULL_MOVE, tile->cullMoveMargin));
                tileDirty = (dx * dx + dy * dy + dz * dz >= moveLimit * moveLimit) ||
                            (dyaw * dyaw + dpitch * dpitch >= PROPS_CULL_ROT * PROPS_CULL_ROT);
            }
            if (tile->culling) continue;
            if (!tileDirty && !tile->needsCull) continue;
            bool resident = false;
            for (u32 v = 0; v < n; v++) {
                if (views[v].tileX == tile->tileX && views[v].tileZ == tile->tileZ) {
                    resident = true;
                    break;
                }
            }
            if (!resident) continue;

            float half    = 64.0f + PROPS_CULL_MARGIN;
            float bmin[3] = {tile->tileX * tileSize - half, -20.0f, tile->tileZ * tileSize - half};
            float bmax[3] = {tile->tileX * tileSize + tileSize + half,
                             yMax,
                             tile->tileZ * tileSize + tileSize + half};

            // (1) Fully outside the frustum → the pass culls the whole tile;
            //     keep whatever is uploaded.
            if (propsAabbOutsideFrustum(bmin, bmax, planes)) {
                tile->needsCull = false;
                continue;
            }
            // (2) Entirely beyond the farthest species cap (the nearest point of the
            //     inflated box is already beyond it) → upload an empty set.
            float maxCap = 0.0f;
            for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
                if (tile->perSpecies[s] > 0 && propsCullDist(s) > maxCap) maxCap = propsCullDist(s);
            }
            maxCap += tile->cullCamValid ? fmaxf(PROPS_CULL_MARGIN, tile->cullCapMargin)
                                         : motion.tileCapMargin;
            if (propsAabbNearDistSq(camPos, bmin, bmax) > maxCap * maxCap) {
                if (tile->cullCount != 0) {
                    tile->cullCount      = 0;
                    tile->cullRangeCount = 0;
                    engine::vulkanAzgaarPropsSetTile(tile->tileX,
                                                     tile->tileZ,
                                                     tile->readyStamp,
                                                     nullptr,
                                                     0,
                                                     nullptr,
                                                     0);
                }
                memcpy(tile->cullCamPos, camPos, sizeof(tile->cullCamPos));
                tile->cullYaw = cam->yaw;
                tile->cullPitch = cam->pitch;
                tile->cullMoveMargin = motion.tileMove;
                tile->cullCapMargin = motion.tileCapMargin;
                tile->cullCamValid = true;
                tile->needsCull = false;
                continue;
            }
            // (3) Fully inside the frustum, entirely within the cap, with the full
            //     set already uploaded → nothing to do.  A pending needsCull means
            //     the uploaded set came from the scatter-time cull, which may have
            //     run against stale UBO frustum planes — that must be replaced by
            //     a per-frame cull before it can be trusted.
            if (!tile->needsCull && propsAabbInsideFrustum(bmin, bmax, planes) &&
                propsAabbFarDistSq(camPos, bmin, bmax) <= maxCap * maxCap &&
                tile->cullCount == tile->instanceCount) {
                tile->needsCull = false;
                continue;
            }
            // (4) Straddling the frustum edge / a cap, or a stale partial upload →
            //     enqueue a per-instance cull.  A pending needsCull is a fresh
            //     scatter's provisional cull waiting for its corrective pass: hold
            //     it until the UBO planes stop moving, or it bakes the transient
            //     load-time frustum and nothing corrects it again while parked.
            if (tile->needsCull && !planesStable && ++tile->cullHold < PROPS_CULL_HOLD_MAX)
                continue;
            tile->needsCull = false;
            tile->cullHold  = 0;
            tile->culling   = true;
            tile->cullActiveId = ++g_cullJobId;
            CullJob* job    = new CullJob{};
            job->isGlobal   = false;
            job->landmarks  = false;
            job->tileX      = tile->tileX;
            job->tileZ      = tile->tileZ;
            job->readyStamp = tile->readyStamp;
            job->requestId  = tile->cullActiveId;
            job->source     = tile->source;
            job->moveMargin = motion.tileMove;
            job->capMargin  = motion.tileCapMargin;
            memcpy(job->camPos, camPos, sizeof(camPos));
            memcpy(job->planes, planes, sizeof(planes));
            job->yaw   = cam->yaw;
            job->pitch = cam->pitch;
            utils::threadPoolAddWork(g_pool, propsCullJob, job);
            enqueued++;
        }

        // Global sets (settlement buildings / landmarks).
        PropsGlobalSet* sets[2] = {&g_globalSet, &g_landmarkSet};
        for (u32 s = 0; s < 2; s++) {
            PropsGlobalSet* gs = sets[s];
            if (!gs->inUse || gs->instanceCount == 0 || !gs->source) continue;
            if (planesChanged) gs->needsCull = true;
            bool globalDirty = planesChanged || !gs->cullCamValid;
            if (!globalDirty) {
                const float dx = camPos[0] - gs->cullCamPos[0];
                const float dy = camPos[1] - gs->cullCamPos[1];
                const float dz = camPos[2] - gs->cullCamPos[2];
                const float moveLimit = fminf(motion.globalMove,
                                              fmaxf(PROPS_CULL_GLOBAL_MOVE, gs->cullMoveMargin));
                globalDirty = dx * dx + dy * dy + dz * dz >= moveLimit * moveLimit;
            }
            if (gs->culling) continue;
            if (!globalDirty && !gs->needsCull) continue;
            float bmin[3] = {gs->aabbMin[0] - PROPS_CULL_MARGIN,
                             gs->aabbMin[1] - PROPS_CULL_MARGIN,
                             gs->aabbMin[2] - PROPS_CULL_MARGIN};
            float bmax[3] = {gs->aabbMax[0] + PROPS_CULL_MARGIN,
                             gs->aabbMax[1] + PROPS_CULL_MARGIN,
                             gs->aabbMax[2] + PROPS_CULL_MARGIN};
            if (propsAabbOutsideFrustum(bmin, bmax, planes)) {
                gs->needsCull = false;
                continue;
            }
            float maxCap = 0.0f;
            for (u32 r = 0; r < gs->rangeCount; r++) {
                u32 sp = gs->source->ranges[r].species;
                if (sp < AZGAAR_PROP_COUNT && propsCullDist(sp) > maxCap) maxCap = propsCullDist(sp);
            }
            maxCap += gs->cullCamValid ? fmaxf(PROPS_CULL_MARGIN, gs->cullCapMargin)
                                       : motion.globalCapMargin;
            if (propsAabbNearDistSq(camPos, bmin, bmax) > maxCap * maxCap) {
                if (gs->cullCount != 0) {
                    gs->cullCount      = 0;
                    gs->cullRangeCount = 0;
                    if (gs == &g_landmarkSet) {
                        engine::vulkanAzgaarPropsSetLandmarks(nullptr,
                                                              0,
                                                              nullptr,
                                                              0,
                                                              gs->aabbMin,
                                                              gs->aabbMax);
                    } else {
                        engine::vulkanAzgaarPropsSetGlobal(nullptr,
                                                           0,
                                                           nullptr,
                                                           0,
                                                           gs->aabbMin,
                                                           gs->aabbMax);
                    }
                }
                gs->needsCull = false;
                memcpy(gs->cullCamPos, camPos, sizeof(gs->cullCamPos));
                gs->cullMoveMargin = motion.globalMove;
                gs->cullCapMargin = motion.globalCapMargin;
                gs->cullCamValid = true;
                continue;
            }
            if (!gs->needsCull && propsAabbInsideFrustum(bmin, bmax, planes) &&
                propsAabbFarDistSq(camPos, bmin, bmax) <= maxCap * maxCap &&
                gs->cullCount == gs->instanceCount) {
                gs->needsCull = false;
                continue;
            }
            // Same hold as the tile path: while the planes are still settling the
            // un-culled full set stays uploaded (a superset of what is visible),
            // which is a correct-but-wasteful frame instead of a wrong one.
            if (gs->needsCull && !planesStable && ++gs->cullHold < PROPS_CULL_HOLD_MAX) continue;
            gs->needsCull   = false;
            gs->cullHold    = 0;
            gs->culling     = true;
            gs->cullActiveId = ++g_cullJobId;
            CullJob* job    = new CullJob{};
            job->isGlobal   = true;
            job->landmarks  = (gs == &g_landmarkSet);
            job->tileX      = 0;
            job->tileZ      = 0;
            job->requestId  = gs->cullActiveId;
            job->source     = gs->source;
            job->moveMargin = motion.globalMove;
            job->capMargin  = motion.globalCapMargin;
            memcpy(job->camPos, camPos, sizeof(camPos));
            memcpy(job->planes, planes, sizeof(planes));
            job->yaw   = cam->yaw;
            job->pitch = cam->pitch;
            utils::threadPoolAddWork(g_pool, propsCullJob, job);
            enqueued++;
        }
        utils::threadUnlock(&g_stateLock);

        if (g_propsDebug && enqueued > 0) {
            utils::info("azgaarProps: cull: %u jobs enqueued", enqueued);
        }
    }

    void azgaarPropsRegisterGlobal(const engine::PropInstance* instances,
                                   u32 instanceCount,
                                   const engine::PropTileRange* ranges,
                                   u32 rangeCount,
                                   const float aabbMin[3],
                                   const float aabbMax[3],
                                   bool landmarks) {
        auto source = std::make_shared<PropsSourceSet>();
        if (instanceCount > 0) source->instances.assign(instances, instances + instanceCount);
        if (rangeCount > 0) source->ranges.assign(ranges, ranges + rangeCount);
        if (getenv("ENGINE_AZGAAR_PROPS_DEBUG")) {
            utils::info("azgaarProps: %s global instance-hash=%016llx count=%u",
                        landmarks ? "landmark" : "settlement",
                        static_cast<unsigned long long>(propsInstanceHash(instances, instanceCount)),
                        instanceCount);
        }

        PropsGlobalSet* gs = landmarks ? &g_landmarkSet : &g_globalSet;
        utils::threadLock(&g_stateLock);
        const bool wasCulling = gs->culling;
        gs->source         = std::move(source);
        gs->instanceCount  = instanceCount;
        gs->rangeCount     = rangeCount;
        memcpy(gs->aabbMin, aabbMin, sizeof(gs->aabbMin));
        memcpy(gs->aabbMax, aabbMax, sizeof(gs->aabbMax));
        gs->cullInstances.clear();
        gs->cullRanges.clear();
        gs->cullCount      = instanceCount;
        gs->cullRangeCount = rangeCount;
        gs->cullCamValid   = false;
        gs->cullMoveMargin = 0.0f;
        gs->cullCapMargin = 0.0f;
        gs->inUse          = true;
        gs->needsCull      = true;
        if (!wasCulling) {
            gs->cullActiveId = 0;
        }
        if (landmarks) propsBridgeCollidersBuild(instances, instanceCount);
        utils::threadUnlock(&g_stateLock);
        if (landmarks) {
            engine::vulkanAzgaarPropsSetLandmarks(instances,
                                                  instanceCount,
                                                  ranges,
                                                  rangeCount,
                                                  aabbMin,
                                                  aabbMax);
        } else {
            engine::vulkanAzgaarPropsSetGlobal(instances,
                                               instanceCount,
                                               ranges,
                                               rangeCount,
                                               aabbMin,
                                               aabbMax);
        }
    }

    void azgaarPropsClearGlobal(bool landmarks) {
        PropsGlobalSet* gs = landmarks ? &g_landmarkSet : &g_globalSet;
        utils::threadLock(&g_stateLock);
        if (landmarks) propsBridgeCollidersClear();
        bool wasInUse = gs->inUse;
        if (wasInUse) {
            const bool wasCulling = gs->culling;
            const u64 activeId = gs->cullActiveId;
            *gs = PropsGlobalSet{};
            gs->culling = wasCulling;
            gs->cullActiveId = activeId;
        }
        utils::threadUnlock(&g_stateLock);
        if (wasInUse) {
            if (landmarks)
                engine::vulkanAzgaarPropsClearLandmarks();
            else
                engine::vulkanAzgaarPropsClearGlobal();
        }
    }

    // One scatter job (runs on the pool thread).  Fills the tile's grouped
    // instance buffer + ranges, then enqueues the GPU upload.  Deterministic.
    struct ScatterJob {
        i32 tileX, tileZ;
        u64 readyStamp;
        float moveMargin;
        float capMargin;
        float camPos[3];     // camera position at enqueue (cull capture)
        float planes[6][4];  // build-time frustum planes (cull capture)
        float yaw, pitch;    // build-time camera rotation (cull capture)
        bool havePlanes;     // false when no camera was available at enqueue
        bool planesCurrent;  // captured planes match the camera transform
    };

    // Rural sites are owned by the tile containing their lattice centre.  A
    // scatter job also evaluates the neighbouring owner tiles, then keeps only
    // instances whose final position belongs to the current tile.  Site caps
    // are therefore independent of camera movement and tile eviction.
    static constexpr float kRuralLatticeM       = 16.0f;
    static constexpr float kRuralQueryMarginM   = 16.0f;
    static constexpr u32 kRuralMaxSitesPerOwner = 14u;
    static constexpr u32 kRuralMaxPerSite       = 4u;
    static constexpr u32 kRuralMaxPerTile       = 512u;
    static constexpr u32 kEconomicMaxSites      = 512u;
    static constexpr u32 kEconomicMaxPerTile    = 64u;
    static constexpr u32 kEconomicPerSite       = 2u;
    static constexpr float kEconomicQueryMarginM = 16.0f;
    static_assert(9u * kRuralMaxSitesPerOwner * kRuralMaxPerSite <= kRuralMaxPerTile,
                  "rural owner-neighbourhood must fit the per-tile budget");

    enum RuralSiteKind : u32 {
        RURAL_SITE_FARM,
        RURAL_SITE_CAMP,
        RURAL_SITE_WORKSHOP,
        RURAL_SITE_RESOURCE,
        RURAL_SITE_GOOD,
    };

    enum RuralRejectReason : u32 {
        RURAL_REJECT_OUTSIDE,
        RURAL_REJECT_BOUNDARY,
        RURAL_REJECT_WATER,
        RURAL_REJECT_RIVER,
        RURAL_REJECT_ROAD,
        RURAL_REJECT_BURG,
        RURAL_REJECT_MASK,
        RURAL_REJECT_SLOPE,
        RURAL_REJECT_OVERLAP,
        RURAL_REJECT_CAP,
        RURAL_REJECT_ASSET,
        RURAL_REJECT_POI,
        RURAL_REJECT_BRIDGE,
    };

    struct RuralSite {
        float x, z;
        i32   lx, lz;
        u32   seed;
        u32   kind;
        u32   count;
        u32   packCell;
        u32   biome;
        u32   goodId;
        u32   species;
        float tint[3];
    };

    struct RuralReport {
        u64 candidates = 0u;
        u64 populated = 0u;
        u64 unpopulated = 0u;
        u64 unsuitable = 0u;
        u64 rollRejected = 0u;
        u64 siteCapRejected = 0u;
        u64 sites = 0u;
        u64 instances = 0u;
        double populationSum = 0.0;
        float populationMax = 0.0f;
        u64 biomeCandidates[AZGAAR_PROPS_MAX_BIOMES] = {};
        u64 biomeSites[AZGAAR_PROPS_MAX_BIOMES] = {};
        u64 farmSites = 0u, campSites = 0u, workshopSites = 0u, resourceSites = 0u;
        u64 farmInstances = 0u, campInstances = 0u, workshopInstances = 0u, resourceInstances = 0u;
        u64 economicCandidates = 0u, economicSites = 0u, economicInstances = 0u;
        u64 rejectOutside = 0u, rejectBoundary = 0u, rejectWater = 0u, rejectRiver = 0u, rejectRoad = 0u;
        u64 rejectBurg = 0u, rejectMask = 0u, rejectSlope = 0u, rejectOverlap = 0u;
        u64 rejectCap = 0u, rejectAsset = 0u, rejectPoi = 0u, rejectBridge = 0u;
    };

    struct RuralScatterContext {
        const AzgaarWorld* world = nullptr;
        i32 tileX = 0, tileZ = 0;
        float tileSize = 0.0f;
        float originX = 0.0f, originZ = 0.0f;
        float halfW = 0.0f, halfH = 0.0f, mpp = 1.0f;
        float seaY = 0.0f, psnScale = 1.0f;
        u32 psn = 0u;
        const float* physHeights = nullptr;
        std::vector<engine::PropInstance>* temp = nullptr;
        u32* tempCount = nullptr;
        u32* perSpecies = nullptr;
        PlacedHash* placed = nullptr;
        u32 economicCount = 0u;
        RuralReport report = {};
    };

    static void propsRuralReject(RuralReport* report, u32 reason) {
        switch (reason) {
            case RURAL_REJECT_OUTSIDE: report->rejectOutside++; break;
            case RURAL_REJECT_BOUNDARY: report->rejectBoundary++; break;
            case RURAL_REJECT_WATER: report->rejectWater++; break;
            case RURAL_REJECT_RIVER: report->rejectRiver++; break;
            case RURAL_REJECT_ROAD: report->rejectRoad++; break;
            case RURAL_REJECT_BURG: report->rejectBurg++; break;
            case RURAL_REJECT_MASK: report->rejectMask++; break;
            case RURAL_REJECT_SLOPE: report->rejectSlope++; break;
            case RURAL_REJECT_OVERLAP: report->rejectOverlap++; break;
            case RURAL_REJECT_CAP: report->rejectCap++; break;
            case RURAL_REJECT_ASSET: report->rejectAsset++; break;
            case RURAL_REJECT_POI: report->rejectPoi++; break;
            case RURAL_REJECT_BRIDGE: report->rejectBridge++; break;
            default: break;
        }
    }

    static RuralSiteKind propsRuralChooseKind(const AzgaarWorld* world,
                                               const AzgaarPackCell* cell,
                                               u32 seed,
                                               i32 lx,
                                               i32 lz) {
        const float roll = propsRand(seed, static_cast<u32>(lx), static_cast<u32>(lz), 0x6100u);
        const float habitability = azgaarWorldBiomeHabitability(world, cell->biome);
        bool rocky = cell->height >= 30u;
        if (cell->biome < world->biomeCount && cell->biome < AZGAAR_PROPS_MAX_BIOMES) {
            const BiomeSpecies& mix = g_biomeSpecies[cell->biome];
            for (u32 i = 0u; i < mix.count; ++i) {
                if (mix.species[i] == AZGAAR_PROP_ROCK) rocky = true;
            }
        }
        if (cell->burg != 0u && roll < 0.30f) return RURAL_SITE_WORKSHOP;
        if (habitability >= 0.50f && roll < 0.65f) return RURAL_SITE_FARM;
        if (rocky && roll < 0.85f) return RURAL_SITE_RESOURCE;
        return RURAL_SITE_CAMP;
    }

    static u32 propsRuralInstanceSpecies(const RuralSite& site, u32 index) {
        if (site.kind == RURAL_SITE_GOOD) return site.species;
        if (site.kind == RURAL_SITE_RESOURCE) {
            if (index == 0u && g_variantCount[AZGAAR_PROP_MINERAL] > 0u &&
                propsRand(site.seed, static_cast<u32>(site.lx), static_cast<u32>(site.lz),
                          0x6110u + index) < 0.25f)
                return AZGAAR_PROP_MINERAL;
            return AZGAAR_PROP_ROCK;
        }
        if (site.kind == RURAL_SITE_FARM) return index == 0u ? AZGAAR_PROP_FARM : AZGAAR_PROP_HUT;
        if (site.kind == RURAL_SITE_WORKSHOP)
            return index == 0u ? AZGAAR_PROP_WORKSHOP : AZGAAR_PROP_HUT;
        return AZGAAR_PROP_CAMP;
    }

    struct RuralSiteCacheEntry {
        std::vector<RuralSite> sites;
        RuralReport report = {};
    };
    static utils::Thread g_ruralCacheLock = {};
    static std::unordered_map<u64, RuralSiteCacheEntry> g_ruralSiteCache;
    static std::vector<RuralSite> g_economicSites;
    static std::unordered_map<u32, u32> g_economicSiteByCell;

    static u64 propsRuralCacheKey(i32 x, i32 z) {
        return (static_cast<u64>(static_cast<u32>(x)) << 32) | static_cast<u32>(z);
    }

    static RuralSiteCacheEntry propsRuralBuildOwnerEntry(const AzgaarWorld* world,
                                                          i32 ownerX,
                                                          i32 ownerZ,
                                                          float tileSize,
                                                          float halfW,
                                                          float halfH,
                                                          float mpp) {
        RuralSiteCacheEntry entry = {};
        const float ownerOriginX = static_cast<float>(ownerX) * tileSize;
        const float ownerOriginZ = static_cast<float>(ownerZ) * tileSize;
        const i32 lx0 = static_cast<i32>(floorf(ownerOriginX / kRuralLatticeM));
        const i32 lz0 = static_cast<i32>(floorf(ownerOriginZ / kRuralLatticeM));
        const i32 lx1 = static_cast<i32>(floorf((ownerOriginX + tileSize - 0.001f) / kRuralLatticeM));
        const i32 lz1 = static_cast<i32>(floorf((ownerOriginZ + tileSize - 0.001f) / kRuralLatticeM));
        u32 acceptedSites = 0u;
        for (i32 lz = lz0; lz <= lz1; ++lz) {
            for (i32 lx = lx0; lx <= lx1; ++lx) {
                const float x = static_cast<float>(lx) * kRuralLatticeM;
                const float z = static_cast<float>(lz) * kRuralLatticeM;
                if (x < ownerOriginX || x >= ownerOriginX + tileSize ||
                    z < ownerOriginZ || z >= ownerOriginZ + tileSize)
                    continue;
                entry.report.candidates++;
                const float mapX = (halfW - x) / mpp;
                const float mapY = (halfH - z) / mpp;
                if (mapX < 0.0f || mapY < 0.0f ||
                    mapX > static_cast<float>(world->widthPx) ||
                    mapY > static_cast<float>(world->heightPx)) {
                    propsRuralReject(&entry.report, RURAL_REJECT_OUTSIDE);
                    continue;
                }
                const u32 cellIndex = azgaarWorldFindPackCell(world, mapX, mapY);
                const AzgaarPackCell* cell = azgaarWorldPackCellAt(world, cellIndex);
                if (!cell) continue;
                const float density = azgaarWorldRuralDensity(world, cellIndex);
                if (cell->biome < AZGAAR_PROPS_MAX_BIOMES)
                    entry.report.biomeCandidates[cell->biome]++;
                entry.report.populationSum += cell->population;
                entry.report.populationMax = fmaxf(entry.report.populationMax, cell->population);
                if (cell->population <= 0.0f) entry.report.unpopulated++;
                else if (density <= 0.0f) entry.report.unsuitable++;
                else entry.report.populated++;
                if (density <= 0.0f) continue;
                u32 siteSeed = g_ruralSeed ^ (cell->id * 374761393u) ^
                               (static_cast<u32>(lx) * 668265263u) ^
                               (static_cast<u32>(lz) * 2246822519u);
                if (siteSeed == 0u) siteSeed = 1u;
                const float expected = density * kRuralLatticeM * kRuralLatticeM;
                if (propsRand(siteSeed, static_cast<u32>(lx), static_cast<u32>(lz), 0x6102u) >= expected) {
                    entry.report.rollRejected++;
                    continue;
                }
                if (acceptedSites >= kRuralMaxSitesPerOwner) {
                    entry.report.siteCapRejected++;
                    continue;
                }
                acceptedSites++;
                RuralSite site = {};
                site.x = x;
                site.z = z;
                site.lx = lx;
                site.lz = lz;
                site.seed = siteSeed;
                site.kind = propsRuralChooseKind(world, cell, siteSeed, lx, lz);
                site.count = 2u + static_cast<u32>(
                    propsRand(siteSeed, static_cast<u32>(lx), static_cast<u32>(lz), 0x6103u) * 3.0f);
                if (site.count > kRuralMaxPerSite) site.count = kRuralMaxPerSite;
                site.packCell = cell->id;
                site.biome = cell->biome;
                entry.sites.push_back(site);
                entry.report.sites++;
                if (site.biome < AZGAAR_PROPS_MAX_BIOMES) entry.report.biomeSites[site.biome]++;
                if (site.kind == RURAL_SITE_FARM) entry.report.farmSites++;
                else if (site.kind == RURAL_SITE_CAMP) entry.report.campSites++;
                else if (site.kind == RURAL_SITE_WORKSHOP) entry.report.workshopSites++;
                else entry.report.resourceSites++;
            }
        }
        return entry;
    }

    static const RuralSiteCacheEntry* propsRuralOwnerEntry(const AzgaarWorld* world,
                                                            i32 ownerX,
                                                            i32 ownerZ,
                                                            float tileSize,
                                                            float halfW,
                                                            float halfH,
                                                            float mpp) {
        const u64 key = propsRuralCacheKey(ownerX, ownerZ);
        utils::threadLock(&g_ruralCacheLock);
        auto found = g_ruralSiteCache.find(key);
        if (found != g_ruralSiteCache.end()) {
            const RuralSiteCacheEntry* result = &found->second;
            utils::threadUnlock(&g_ruralCacheLock);
            return result;
        }
        utils::threadUnlock(&g_ruralCacheLock);

        RuralSiteCacheEntry built = propsRuralBuildOwnerEntry(world, ownerX, ownerZ, tileSize, halfW, halfH, mpp);
        utils::threadLock(&g_ruralCacheLock);
        auto inserted = g_ruralSiteCache.emplace(key, std::move(built));
        const RuralSiteCacheEntry* result = &inserted.first->second;
        utils::threadUnlock(&g_ruralCacheLock);
        return result;
    }

    static float propsRuralGroundAt(const RuralScatterContext* ctx, float x, float z) {
        return engine::heightmapGridBilinear(ctx->physHeights,
                                             ctx->psn,
                                             (x - ctx->originX) * ctx->psnScale,
                                             (z - ctx->originZ) * ctx->psnScale);
    }

    static float propsRuralSlopeAt(const RuralScatterContext* ctx, float x, float z) {
        const float gx = (x - ctx->originX) * ctx->psnScale;
        const float gz = (z - ctx->originZ) * ctx->psnScale;
        const float e = 2.0f * ctx->psnScale;
        // Neighbouring height grids are not available in this job.  Do not
        // clamp across a tile edge and accidentally accept water or a steep
        // slope on the other side; report it as a boundary rejection instead.
        if (gx - e < 0.0f || gx + e > static_cast<float>(ctx->psn - 1u) ||
            gz - e < 0.0f || gz + e > static_cast<float>(ctx->psn - 1u))
            return -1.0f;
        const float dx = (engine::heightmapGridBilinear(ctx->physHeights, ctx->psn, gx + e, gz) -
                          engine::heightmapGridBilinear(ctx->physHeights, ctx->psn, gx - e, gz)) / 4.0f;
        const float dz = (engine::heightmapGridBilinear(ctx->physHeights, ctx->psn, gx, gz + e) -
                          engine::heightmapGridBilinear(ctx->physHeights, ctx->psn, gx, gz - e)) / 4.0f;
        return sqrtf(dx * dx + dz * dz);
    }

    static void propsRuralPlaceSite(RuralScatterContext* ctx, const RuralSite& site, u32& ruralCount) {
        const AzgaarWorld* world = ctx->world;
        const i32 lx = site.lx;
        const i32 lz = site.lz;
        const bool economic = site.kind == RURAL_SITE_GOOD;
        bool economicPlaced = false;
        for (u32 index = 0u; index < site.count; ++index) {
            const u32 sp = propsRuralInstanceSpecies(site, index);
            if (sp >= AZGAAR_PROP_COUNT || g_variantCount[sp] == 0u) {
                if (economic) propsRuralReject(&ctx->report, RURAL_REJECT_ASSET);
                continue;
            }
            const PropSpeciesDef* def = &kSpecies[sp];
            float scale = def->baseMin + (def->baseMax - def->baseMin) *
                propsRand(site.seed, static_cast<u32>(lx), static_cast<u32>(lz), 0x6220u + index);
            if (economic && sp == AZGAAR_PROP_MINERAL) scale *= 1.5f;
            const float yaw = propsRand(site.seed, static_cast<u32>(lx), static_cast<u32>(lz),
                                        0x6230u + index) * 2.0f * static_cast<float>(M_PI);
            const float angle = propsRand(site.seed, static_cast<u32>(lx), static_cast<u32>(lz),
                                          0x6200u + index) * 2.0f * static_cast<float>(M_PI);
            const float radius = index == 0u ? 0.0f :
                2.5f + 7.5f * propsRand(site.seed, static_cast<u32>(lx), static_cast<u32>(lz), 0x6210u + index);
            const float px = site.x + cosf(angle) * radius;
            const float pz = site.z + sinf(angle) * radius;
            if (px < ctx->originX || px >= ctx->originX + ctx->tileSize ||
                pz < ctx->originZ || pz >= ctx->originZ + ctx->tileSize)
                continue;
            const float finalMapX = (ctx->halfW - px) / ctx->mpp;
            const float finalMapY = (ctx->halfH - pz) / ctx->mpp;
            if (finalMapX < 0.0f || finalMapY < 0.0f ||
                finalMapX > static_cast<float>(world->widthPx) ||
                finalMapY > static_cast<float>(world->heightPx)) {
                propsRuralReject(&ctx->report, RURAL_REJECT_OUTSIDE);
                continue;
            }
            const float ground = propsRuralGroundAt(ctx, px, pz);
            u32 rejection = 0u;
            if (ground < ctx->seaY + 0.05f) rejection = RURAL_REJECT_WATER;
            else if (azgaarRiverCarveDepth(world, px, pz) > 0.04f) rejection = RURAL_REJECT_RIVER;
            else if (roadNear(&g_roadHash, px, pz, 20.0f)) rejection = RURAL_REJECT_ROAD;
            else if (azgaarSettlementsNearest(world, px, pz)) rejection = RURAL_REJECT_BURG;
            else if (!vegetationMaskAllows(px, pz)) rejection = RURAL_REJECT_MASK;
            if (!rejection) {
                float footprint = (sp == AZGAAR_PROP_FARM || sp == AZGAAR_PROP_WORKSHOP)
                    ? 0.85f * kSpecies[sp].baseMax
                    : 0.45f * kSpecies[sp].baseMax;
                if (economic) footprint = 0.45f * scale;
                for (u32 corner = 0u; corner < 4u && !rejection; ++corner) {
                    const float a = (static_cast<float>(corner) + 0.5f) * 0.5f * static_cast<float>(M_PI);
                    const float qx = px + cosf(a) * footprint;
                    const float qz = pz + sinf(a) * footprint;
                    if (qx < ctx->originX || qx >= ctx->originX + ctx->tileSize ||
                        qz < ctx->originZ || qz >= ctx->originZ + ctx->tileSize) {
                        rejection = RURAL_REJECT_BOUNDARY;
                        break;
                    }
                    if (propsRuralGroundAt(ctx, qx, qz) < ctx->seaY + 0.05f)
                        rejection = RURAL_REJECT_WATER;
                    else if (azgaarRiverCarveDepth(world, qx, qz) > 0.04f)
                        rejection = RURAL_REJECT_RIVER;
                    else if (roadNear(&g_roadHash, qx, qz, 4.0f))
                        rejection = RURAL_REJECT_ROAD;
                    else if (azgaarSettlementsNearest(world, qx, qz))
                        rejection = RURAL_REJECT_BURG;
                    else if (!vegetationMaskAllows(qx, qz))
                        rejection = RURAL_REJECT_MASK;
                }
            }
            if (!rejection) {
                const float slope = propsRuralSlopeAt(ctx, px, pz);
                if (slope < 0.0f) rejection = RURAL_REJECT_BOUNDARY;
                else if (slope > kSpecies[sp].slopeMax) rejection = RURAL_REJECT_SLOPE;
            }
            if (economic && !rejection) {
                const float halfFootprint = 0.45f * scale;
                if (azgaarLandmarksPoiFootprintOverlap(px, pz, yaw, halfFootprint, halfFootprint))
                    rejection = RURAL_REJECT_POI;
                else if (azgaarLandmarksBridgeFootprintOverlap(px, pz, yaw, halfFootprint, halfFootprint))
                    rejection = RURAL_REJECT_BRIDGE;
            }
            if (!rejection && placedTooClose(ctx->placed, px, pz, sp, scale))
                rejection = RURAL_REJECT_OVERLAP;
            u32& instanceCount = economic ? ctx->economicCount : ruralCount;
            const u32 instanceCap = economic ? kEconomicMaxPerTile : kRuralMaxPerTile;
            if (!rejection && (*ctx->tempCount >= AZGAAR_PROPS_TILE_CAP || instanceCount >= instanceCap))
                rejection = RURAL_REJECT_CAP;
            if (rejection) {
                propsRuralReject(&ctx->report, rejection);
                continue;
            }

            engine::PropInstance inst = {};
            inst.pos[0] = px;
            inst.pos[1] = ground;
            inst.pos[2] = pz;
            inst.yaw = yaw;
            inst.scale = scale;
            inst.color[0] = inst.color[1] = inst.color[2] = 1.0f;
            if (sp == AZGAAR_PROP_HUT) {
                inst.color[0] = 0.62f;
                inst.color[1] = 0.48f;
                inst.color[2] = 0.30f;
            } else if (sp == AZGAAR_PROP_ROCK) {
                inst.color[0] = 0.45f;
                inst.color[1] = 0.43f;
                inst.color[2] = 0.40f;
            }
            if (economic) {
                inst.color[0] = site.tint[0];
                inst.color[1] = site.tint[1];
                inst.color[2] = site.tint[2];
            }
            inst.species = sp;
            const u32 variants = g_variantCount[sp];
            inst.variant = variants > 1u ? static_cast<u32>(
                propsRand(site.seed, static_cast<u32>(lx), static_cast<u32>(lz),
                          0x6240u + index) * static_cast<float>(variants)) : 0u;
            (*ctx->temp)[(*ctx->tempCount)++] = inst;
            ctx->perSpecies[sp]++;
            placedHashInsert(ctx->placed, px, pz, sp, scale);
            instanceCount++;
            if (economic) {
                economicPlaced = true;
                ctx->report.economicInstances++;
                continue;
            }
            ctx->report.instances++;
            if (sp == AZGAAR_PROP_FARM || (sp == AZGAAR_PROP_HUT && site.kind == RURAL_SITE_FARM))
                ctx->report.farmInstances++;
            else if (sp == AZGAAR_PROP_CAMP)
                ctx->report.campInstances++;
            else if (sp == AZGAAR_PROP_WORKSHOP ||
                     (sp == AZGAAR_PROP_HUT && site.kind == RURAL_SITE_WORKSHOP))
                ctx->report.workshopInstances++;
            else if (site.kind == RURAL_SITE_RESOURCE)
                ctx->report.resourceInstances++;
        }
        if (economic && economicPlaced) ctx->report.economicSites++;
    }

    static void propsEconomicScatter(RuralScatterContext* ctx, u32& ruralCount) {
        if (!g_economicEnabled) return;
        const AzgaarWorld* world = ctx->world;
        const AzgaarCellGrid* grid = &world->packCellGrid;
        if (!world->packDataValid || grid->bucketStart.empty() || grid->bucketCells.empty() ||
            grid->cols == 0u || grid->rows == 0u || grid->invBucketSize <= 0.0f)
            return;

        const float margin = kEconomicQueryMarginM;
        float minMapX = (ctx->halfW - (ctx->originX + ctx->tileSize + margin)) / ctx->mpp;
        float maxMapX = (ctx->halfW - (ctx->originX - margin)) / ctx->mpp;
        float minMapY = (ctx->halfH - (ctx->originZ + ctx->tileSize + margin)) / ctx->mpp;
        float maxMapY = (ctx->halfH - (ctx->originZ - margin)) / ctx->mpp;
        if (maxMapX < 0.0f || maxMapY < 0.0f ||
            minMapX > static_cast<float>(world->widthPx) ||
            minMapY > static_cast<float>(world->heightPx))
            return;
        minMapX = fmaxf(minMapX, 0.0f);
        minMapY = fmaxf(minMapY, 0.0f);
        maxMapX = fminf(maxMapX, static_cast<float>(world->widthPx));
        maxMapY = fminf(maxMapY, static_cast<float>(world->heightPx));
        if (minMapX > maxMapX || minMapY > maxMapY) return;

        i32 bx0 = static_cast<i32>(floorf(minMapX * grid->invBucketSize));
        i32 bx1 = static_cast<i32>(floorf(maxMapX * grid->invBucketSize));
        i32 by0 = static_cast<i32>(floorf(minMapY * grid->invBucketSize));
        i32 by1 = static_cast<i32>(floorf(maxMapY * grid->invBucketSize));
        bx0 = std::max(0, std::min(bx0, static_cast<i32>(grid->cols) - 1));
        bx1 = std::max(0, std::min(bx1, static_cast<i32>(grid->cols) - 1));
        by0 = std::max(0, std::min(by0, static_cast<i32>(grid->rows) - 1));
        by1 = std::max(0, std::min(by1, static_cast<i32>(grid->rows) - 1));
        for (i32 by = by0; by <= by1; ++by) {
            for (i32 bx = bx0; bx <= bx1; ++bx) {
                const u32 bucket = static_cast<u32>(by) * grid->cols + static_cast<u32>(bx);
                if (bucket + 1u >= grid->bucketStart.size()) continue;
                for (u32 n = grid->bucketStart[bucket]; n < grid->bucketStart[bucket + 1u]; ++n) {
                    const u32 cellIndex = grid->bucketCells[n];
                    const AzgaarPackCell* cell = azgaarWorldPackCellAt(world, cellIndex);
                    if (!cell || cell->good == 0u) continue;
                    ctx->report.economicCandidates++;
                    auto found = g_economicSiteByCell.find(cellIndex);
                    if (found == g_economicSiteByCell.end()) continue;
                    propsRuralPlaceSite(ctx, g_economicSites[found->second], ruralCount);
                }
            }
        }
    }

    static void propsRuralScatter(RuralScatterContext* ctx) {
        static int hitchOn = -1;
        if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != nullptr;
        const AzgaarWorld* world = ctx->world;
        if (!world || !world->packDataValid || !ctx->temp || !ctx->tempCount ||
            !ctx->perSpecies || !ctx->placed || !ctx->physHeights)
            return;

        u32 ruralCount = 0u;
        const RuralSiteCacheEntry* current = propsRuralOwnerEntry(world,
                                                                  ctx->tileX,
                                                                  ctx->tileZ,
                                                                  ctx->tileSize,
                                                                  ctx->halfW,
                                                                  ctx->halfH,
                                                                  ctx->mpp);
        ctx->report = current->report;
        for (const RuralSite& site : current->sites) propsRuralPlaceSite(ctx, site, ruralCount);

        const i32 ownerMinX = static_cast<i32>(floorf((ctx->originX - kRuralQueryMarginM) / ctx->tileSize));
        const i32 ownerMaxX = static_cast<i32>(floorf((ctx->originX + ctx->tileSize + kRuralQueryMarginM) / ctx->tileSize));
        const i32 ownerMinZ = static_cast<i32>(floorf((ctx->originZ - kRuralQueryMarginM) / ctx->tileSize));
        const i32 ownerMaxZ = static_cast<i32>(floorf((ctx->originZ + ctx->tileSize + kRuralQueryMarginM) / ctx->tileSize));
        for (i32 ownerZ = ownerMinZ; ownerZ <= ownerMaxZ; ++ownerZ) {
            for (i32 ownerX = ownerMinX; ownerX <= ownerMaxX; ++ownerX) {
                if (ownerX == ctx->tileX && ownerZ == ctx->tileZ) continue;
                const RuralSiteCacheEntry* entry = propsRuralOwnerEntry(world,
                                                                         ownerX,
                                                                         ownerZ,
                                                                         ctx->tileSize,
                                                                         ctx->halfW,
                                                                         ctx->halfH,
                                                                         ctx->mpp);
                for (const RuralSite& site : entry->sites) propsRuralPlaceSite(ctx, site, ruralCount);
            }
        }
        const double economicT0 = utils::nanos();
        propsEconomicScatter(ctx, ruralCount);
        if (hitchOn) {
            utils::info("HITCH: economic scatter tile(%d,%d) %.3f ms",
                        ctx->tileX, ctx->tileZ, (utils::nanos() - economicT0) / 1e6);
        }
    }

    static const char* propsGoodDispositionName(u32 disposition) {
        switch (disposition) {
            case AZGAAR_GOOD_DISPOSITION_IMPLEMENTED: return "implemented";
            case AZGAAR_GOOD_DISPOSITION_DEFERRED: return "deferred";
            case AZGAAR_GOOD_DISPOSITION_UNSUPPORTED: return "unsupported";
            case AZGAAR_GOOD_DISPOSITION_PLACEHOLDER: return "placeholder";
            default: return "unknown";
        }
    }

    static const char* propsGoodAssetName(u32 asset) {
        switch (asset) {
            case AZGAAR_GOOD_ASSET_ROCK: return "rock";
            case AZGAAR_GOOD_ASSET_MINERAL: return "mineral";
            default: return "none";
        }
    }

    static void propsEconomicBuild(const AzgaarWorld* world) {
        g_economicSites.clear();
        g_economicSiteByCell.clear();
        if (!g_economicEnabled || !world || !world->populationDataEnabled || !world->packDataValid) return;

        std::vector<u32> authored(world->goods.size(), 0u);
        std::vector<u32> suitable(world->goods.size(), 0u);
        u32 unknownGoodCells = 0u;
        u32 siteCapRejected = 0u;
        for (u32 i = 0u; i < world->packCellCount; ++i) {
            const AzgaarPackCell& cell = world->packCells[i];
            if (cell.good == 0u) continue;
            const AzgaarGood* good = azgaarWorldGoodById(world, cell.good);
            if (!good) {
                unknownGoodCells++;
                continue;
            }
            const u32 goodIndex = static_cast<u32>(good - world->goods.data());
            authored[goodIndex]++;
            const u32 species = good->asset == AZGAAR_GOOD_ASSET_MINERAL
                ? AZGAAR_PROP_MINERAL : AZGAAR_PROP_ROCK;
            const bool assetReady = good->disposition == AZGAAR_GOOD_DISPOSITION_IMPLEMENTED &&
                                    good->asset != AZGAAR_GOOD_ASSET_NONE &&
                                    species < AZGAAR_PROP_COUNT && g_variantCount[species] > 0u;
            if (assetReady && cell.height >= 20u) suitable[goodIndex]++;
            if (!assetReady || cell.height < 20u) continue;
            if (g_economicSites.size() >= kEconomicMaxSites) {
                siteCapRejected++;
                continue;
            }

            RuralSite site = {};
            azgaarMapToWorld(world, cell.x, cell.y, &site.x, &site.z);
            site.lx = static_cast<i32>(floorf(site.x / kRuralLatticeM));
            site.lz = static_cast<i32>(floorf(site.z / kRuralLatticeM));
            site.seed = azgaarWorldContentSeed(world) ^ cell.id * 374761393u ^ good->id * 668265263u;
            if (site.seed == 0u) site.seed = 1u;
            site.kind = RURAL_SITE_GOOD;
            site.count = kEconomicPerSite;
            site.packCell = cell.id;
            site.biome = cell.biome;
            site.goodId = good->id;
            site.species = species;
            site.tint[0] = good->tint[0];
            site.tint[1] = good->tint[1];
            site.tint[2] = good->tint[2];
            g_economicSiteByCell.emplace(i, static_cast<u32>(g_economicSites.size()));
            g_economicSites.push_back(site);
        }

        u32 implemented = 0u, deferred = 0u, unsupported = 0u, placeholder = 0u;
        for (u32 i = 0u; i < world->goods.size(); ++i) {
            const AzgaarGood& good = world->goods[i];
            if (good.disposition == AZGAAR_GOOD_DISPOSITION_IMPLEMENTED) implemented++;
            else if (good.disposition == AZGAAR_GOOD_DISPOSITION_DEFERRED) deferred++;
            else if (good.disposition == AZGAAR_GOOD_DISPOSITION_UNSUPPORTED) unsupported++;
            else if (good.disposition == AZGAAR_GOOD_DISPOSITION_PLACEHOLDER) placeholder++;
            const u32 species = good.asset == AZGAAR_GOOD_ASSET_MINERAL
                ? AZGAAR_PROP_MINERAL : AZGAAR_PROP_ROCK;
            const bool assetReady = good.disposition == AZGAAR_GOOD_DISPOSITION_IMPLEMENTED &&
                                    good.asset != AZGAAR_GOOD_ASSET_NONE &&
                                    species < AZGAAR_PROP_COUNT && g_variantCount[species] > 0u;
            utils::info(
                "azgaarEconomy: good=%u name=%s disposition=%s asset=%s asset_ready=%u "
                "authored_cells=%u suitable_cells=%u reason=%s",
                good.id, good.name, propsGoodDispositionName(good.disposition),
                propsGoodAssetName(good.asset), assetReady ? 1u : 0u,
                authored[i], suitable[i], good.dispositionReason);
        }
        if (unknownGoodCells > 0u) {
            utils::warn("Azgaar pack cells reference %u unknown good IDs; economic placement skipped for them",
                        unknownGoodCells);
        }
        utils::info(
            "azgaarEconomy: goods implemented=%u deferred=%u unsupported=%u placeholder=%u resource_sites=%u "
            "site_cap_rejected=%u unknown_good_cells=%u",
            implemented, deferred, unsupported, placeholder, static_cast<u32>(g_economicSites.size()),
            siteCapRejected, unknownGoodCells);
    }

    static void propsRuralLogReport(i32 tileX, i32 tileZ, const RuralReport* report) {
        utils::info(
            "azgaarRural: tile(%d,%d) candidates=%llu populated=%llu unpopulated=%llu unsuitable=%llu "
            "sites=%llu instances=%llu population_sum=%.3f population_max=%.3f",
            tileX,
            tileZ,
            static_cast<unsigned long long>(report->candidates),
            static_cast<unsigned long long>(report->populated),
            static_cast<unsigned long long>(report->unpopulated),
            static_cast<unsigned long long>(report->unsuitable),
            static_cast<unsigned long long>(report->sites),
            static_cast<unsigned long long>(report->instances),
            report->populationSum,
            static_cast<double>(report->populationMax));
        utils::info(
            "azgaarRural: tile(%d,%d) rejected roll=%llu site_cap=%llu outside=%llu boundary=%llu water=%llu river=%llu "
            "road=%llu burg=%llu mask=%llu slope=%llu overlap=%llu instance_cap=%llu",
            tileX,
            tileZ,
            static_cast<unsigned long long>(report->rollRejected),
            static_cast<unsigned long long>(report->siteCapRejected),
            static_cast<unsigned long long>(report->rejectOutside),
            static_cast<unsigned long long>(report->rejectBoundary),
            static_cast<unsigned long long>(report->rejectWater),
            static_cast<unsigned long long>(report->rejectRiver),
            static_cast<unsigned long long>(report->rejectRoad),
            static_cast<unsigned long long>(report->rejectBurg),
            static_cast<unsigned long long>(report->rejectMask),
            static_cast<unsigned long long>(report->rejectSlope),
            static_cast<unsigned long long>(report->rejectOverlap),
            static_cast<unsigned long long>(report->rejectCap));
        utils::info(
            "azgaarEconomy: tile(%d,%d) candidates=%llu sites=%llu instances=%llu "
            "rejected asset=%llu poi=%llu bridge=%llu overlap=%llu cap=%llu",
            tileX, tileZ,
            static_cast<unsigned long long>(report->economicCandidates),
            static_cast<unsigned long long>(report->economicSites),
            static_cast<unsigned long long>(report->economicInstances),
            static_cast<unsigned long long>(report->rejectAsset),
            static_cast<unsigned long long>(report->rejectPoi),
            static_cast<unsigned long long>(report->rejectBridge),
            static_cast<unsigned long long>(report->rejectOverlap),
            static_cast<unsigned long long>(report->rejectCap));
        utils::info(
            "azgaarRural: tile(%d,%d) sites farm=%llu camp=%llu workshop=%llu resource=%llu; "
            "instances farm=%llu camp=%llu workshop=%llu resource=%llu",
            tileX,
            tileZ,
            static_cast<unsigned long long>(report->farmSites),
            static_cast<unsigned long long>(report->campSites),
            static_cast<unsigned long long>(report->workshopSites),
            static_cast<unsigned long long>(report->resourceSites),
            static_cast<unsigned long long>(report->farmInstances),
            static_cast<unsigned long long>(report->campInstances),
            static_cast<unsigned long long>(report->workshopInstances),
            static_cast<unsigned long long>(report->resourceInstances));
        for (u32 b = 0u; b < AZGAAR_PROPS_MAX_BIOMES; ++b) {
            if (report->biomeCandidates[b] == 0u && report->biomeSites[b] == 0u) continue;
            utils::info("azgaarRural: tile(%d,%d) biome=%u candidates=%llu sites=%llu",
                        tileX,
                        tileZ,
                        b,
                        static_cast<unsigned long long>(report->biomeCandidates[b]),
                        static_cast<unsigned long long>(report->biomeSites[b]));
        }
    }

    static void propsScatterJob(void* userData) {
        ScatterJob* job    = (ScatterJob*)userData;
        static int hitchOn = -1;
        if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != nullptr;
        double jobT0                 = utils::nanos();
        engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
        if (!ht || !g_world) {
            if (hitchOn)
                utils::info("HITCH: scatter tile(%d,%d) aborted %.1f ms",
                            job->tileX,
                            job->tileZ,
                            (utils::nanos() - jobT0) / 1e6);
            return;
        }

        // Lock-safe copy of the tile's 512^2 CPU height grid (heap: ~1 MB).
        std::vector<float> heights(HEIGHTMAP_TEX * HEIGHTMAP_TEX);
        if (!heightmapTerrainCopyTile(ht, job->tileX, job->tileZ, heights.data())) {
            delete job;
            if (hitchOn)
                utils::info("HITCH: scatter tile(%d,%d) evicted-mid-job %.1f ms",
                            job->tileX,
                            job->tileZ,
                            (utils::nanos() - jobT0) / 1e6);
            return;
        }

        // Lock-safe copy of the tile's 256^2 physics grid (heap: ~256 KB).
        // Instances must sit on THIS surface: the render lattice (255 segments
        // per tile edge) lifts the 512^2 texture at the 256 physics positions,
        // so the rendered ground == the Jolt heightfield == bilinear over these
        // 256^2 control points.  Placing instances on the finer 512^2 grid
        // (the old behaviour) left up to a few cm of gap on the 64/128 m
        // noise band, with the sign flipping every ~8 m physics cell — the
        // "grass hovering here, piercing there" artifact.
        std::vector<float> physHeights(HEIGHTMAP_PHYSICS_PSN * HEIGHTMAP_PHYSICS_PSN);
        if (!heightmapTerrainCopyPhysicsTile(ht, job->tileX, job->tileZ, physHeights.data())) {
            delete job;
            if (hitchOn)
                utils::info("HITCH: scatter tile(%d,%d) evicted-mid-job (physics) %.1f ms",
                            job->tileX,
                            job->tileZ,
                            (utils::nanos() - jobT0) / 1e6);
            return;
        }

        const u32 TEX        = HEIGHTMAP_TEX;
        const u32 PSN        = HEIGHTMAP_PHYSICS_PSN;
        const float tileSize = ht->tileSizeMeters;
        const float tsz      = tileSize / static_cast<float>(TEX - 1u);  // texel world size (m)
        const float psnScale =
            static_cast<float>(PSN - 1u) / tileSize;  // world metres -> 256^2 grid units
        const float originX  = static_cast<float>(job->tileX) * tileSize;
        const float originZ  = static_cast<float>(job->tileZ) * tileSize;
        const u32 tileSeed   = g_mapSeed ^ static_cast<u32>(job->tileX * 374761393u) ^
                               static_cast<u32>(job->tileZ * 668265263u);
        const float seaY     = azgaarSeaLevelMeters(g_world);
        const float maxLand  = g_world->maxLandHeightM;
        const float halfW    = static_cast<float>(g_world->widthPx * 0.5f) *
                               static_cast<float>(g_world->metersPerPixel);
        const float halfH    = static_cast<float>(g_world->heightPx * 0.5f) *
                               static_cast<float>(g_world->metersPerPixel);
        const float mpp      = static_cast<float>(g_world->metersPerPixel);
        // Per-tile hash of instances placed so far (overlap gate, see PlacedHash).
        PlacedHash ph;
        placedHashBuild(&ph, originX, originZ, tileSize);
        // The world's biome grid (nearest-cell id field) for per-texel biome lookup.
        const u8* biomeGrid  = g_world->biomeGrid.data();
        const u32 bw         = g_world->climateGridWidth;
        const u32 bh         = g_world->climateGridHeight;
        const float invMppPx = 1.0f / mpp;  // world m -> map px (via azgaarMapToWorld inverse)

        // Unsorted temp scatter, then group by species into the tile's buffer.
        std::vector<engine::PropInstance> temp(AZGAAR_PROPS_TILE_CAP);
        u32 tempCount                     = 0;
        u32 perSpecies[AZGAAR_PROP_COUNT] = {};
        u32 snowInstances                 = 0;
        const float* heightsData          = heights.data();

        // ── Riparian detail ───────────────────────────────────────────────
        // The ordinary biome scatter is deliberately sparse on sand and does
        // not know about river banks.  Walk the immutable river-point hash
        // once per tile and grow reeds / embed rocks just outside the carved
        // channel.  Candidates are keyed by world position, not tile index,
        // and only the tile containing the final position accepts them, so
        // eviction and neighbouring-tile rebuilds stay bit-identical.
        if (!g_world->riverCarve.segs.empty()) {
            constexpr u32 kRiverPointCapacity = 8192u;
            constexpr float kRiverQueryMargin = 14.0f;
            std::vector<AzgaarRiverNearHit> riverPoints(kRiverPointCapacity);
            const u32 riverPointCount = azgaarRiversInRect(
                originX - kRiverQueryMargin, originZ - kRiverQueryMargin,
                originX + tileSize + kRiverQueryMargin,
                originZ + tileSize + kRiverQueryMargin,
                riverPoints.data(), kRiverPointCapacity);

            auto groundAtWorld = [&](float x, float z) {
                return engine::heightmapGridBilinear(
                    physHeights.data(), PSN, (x - originX) * psnScale, (z - originZ) * psnScale);
            };

            for (u32 rpIndex = 0; rpIndex < riverPointCount; ++rpIndex) {
                const AzgaarRiverNearHit& rp = riverPoints[rpIndex];
                const u32 riverQx = static_cast<u32>(static_cast<i32>(floorf(rp.wx * 0.5f)));
                const u32 riverQz = static_cast<u32>(static_cast<i32>(floorf(rp.wz * 0.5f)));
                auto riverRand = [&](u32 salt) {
                    return propsRand(g_mapSeed ^ rp.riverId, riverQx, riverQz, salt);
                };

                const float halfW = fmaxf(rp.carveWidthM,
                                          static_cast<float>(AZGAAR_RIVER_MIN_CARVE_WIDTH_M)) * 0.5f;
                const float crossX = -rp.tz;
                const float crossZ = rp.tx;
                const float reedSide = riverRand(0x300u) < 0.5f ? -1.0f : 1.0f;
                // Six reed clumps and two rocks per hash point.  Offsets are
                // flow-aligned and alternate banks, so both sides receive
                // detail instead of a radial ring around each sample.
                for (u32 k = 0; k < 8u; ++k) {
                    const bool isReed = k < 6u;
                    const bool inWaterRock = !isReed && k == 6u &&
                                             riverRand(0x300u + k) < 0.28f;
                    const u32 sp = isReed ? AZGAAR_PROP_REED : AZGAAR_PROP_ROCK;
                    if (g_variantCount[sp] == 0u) continue;

                    const float side = isReed
                        ? ((k & 1u) ? -reedSide : reedSide)
                        : ((k & 1u) ? -1.0f : 1.0f);
                    const float radial = inWaterRock
                        ? halfW * (0.55f + 0.25f * riverRand(0x330u + k))
                        : halfW * 1.12f + (isReed
                            ? 0.35f + riverRand(0x330u + k) * 2.20f
                            : 0.10f + riverRand(0x340u + k) * 2.40f);
                    const float along = (riverRand(0x350u + k) - 0.5f) *
                                        (isReed ? 3.0f : 5.0f);
                    const float px = rp.wx + rp.tx * along + crossX * side * radial;
                    const float pz = rp.wz + rp.tz * along + crossZ * side * radial;
                    // Assign each final instance to exactly one tile.
                    if (px < originX || px >= originX + tileSize ||
                        pz < originZ || pz >= originZ + tileSize) continue;
                    // Reeds and rocks belong on the dry bank, not in the
                    // carved water surface.  The small tolerance keeps the
                    // waterline irregular instead of making a perfect edge.
                    if (!inWaterRock && azgaarRiverCarveDepth(g_world, px, pz) > 0.04f) continue;
                    const float ground = groundAtWorld(px, pz);
                    if (inWaterRock) {
                        // Keep the rock base below the local water surface so
                        // its top breaks the surface like a real river boulder.
                        if (ground > rp.waterY + 0.15f) continue;
                    } else if (ground < seaY + 0.05f) {
                        continue;
                    }
                    if (roadNear(&g_roadHash, px, pz, isReed ? 4.0f : 12.0f)) continue;

                    float scale = isReed
                        ? 0.40f + 0.65f * riverRand(0x350u + k)
                        : 0.22f + 1.25f * riverRand(0x360u + k);
                    if (inWaterRock) scale = 0.45f + 1.35f * riverRand(0x360u + k);
                    if (!isReed && !inWaterRock && riverRand(0x365u + k) < 0.10f) scale *= 1.45f;
                    if (placedTooClose(&ph, px, pz, sp, scale)) continue;

                    engine::PropInstance inst = {};
                    inst.pos[0] = px;
                    inst.pos[1] = ground - (isReed ? 0.03f : (inWaterRock ? 0.12f : 0.06f) * scale);
                    inst.pos[2] = pz;
                    inst.yaw = riverRand(0x370u + k) * 2.0f * static_cast<float>(M_PI);
                    inst.scale = scale;
                    if (isReed) {
                        const float tint = riverRand(0x380u + k);
                        inst.color[0] = 0.24f + 0.12f * tint;
                        inst.color[1] = 0.40f + 0.20f * tint;
                        inst.color[2] = 0.12f + 0.08f * tint;
                    } else {
                        const float tint = riverRand(0x390u + k);
                        inst.color[0] = 0.32f + 0.16f * tint;
                        inst.color[1] = 0.31f + 0.15f * tint;
                        inst.color[2] = 0.28f + 0.13f * tint;
                    }
                    inst.phase = riverRand(0x3a0u + k) * 2.0f * static_cast<float>(M_PI);
                    inst.species = sp;
                    const u32 vc = g_variantCount[sp];
                    if (isReed) {
                        inst.variant = vc > 1u
                            ? static_cast<u32>(riverRand(0x3b0u + k) * static_cast<float>(vc))
                            : 0u;
                    } else {
                        // River Basalt is the dark, water-worn variant; Granite
                        // supplies occasional lighter stones.  Avoid the warm
                        // desert variants that made the first riparian pass
                        // look like a pile of orange boulders.
                        const float pick = riverRand(0x3b0u + k);
                        inst.variant = vc > 3u && pick < 0.75f ? 3u : 0u;
                    }
                    if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                        temp[tempCount++] = inst;
                        perSpecies[sp]++;
                        placedHashInsert(&ph, px, pz, sp, scale);
                    }
                }

                // Fine gravel in the shallows.  These are deliberately not
                // inserted into the large-prop overlap hash: pebbles may
                // cluster naturally around boulders and other pebbles.
                for (u32 p = 0; p < 3u; ++p) {
                    const float angle = riverRand(0x400u + p) * 2.0f * static_cast<float>(M_PI);
                    const float radial = halfW * (0.15f + 0.70f * riverRand(0x401u + p));
                    const float along = (riverRand(0x402u + p) - 0.5f) * 6.0f;
                    const float px = rp.wx + rp.tx * along + cosf(angle) * radial;
                    const float pz = rp.wz + rp.tz * along + sinf(angle) * radial;
                    if (px < originX || px >= originX + tileSize ||
                        pz < originZ || pz >= originZ + tileSize) continue;
                    if (azgaarRiverCarveDepth(g_world, px, pz) <= 0.05f) continue;
                    const float ground = groundAtWorld(px, pz);
                    if (ground > rp.waterY - 0.03f) continue;

                    const float scale = 0.10f + 0.20f * riverRand(0x403u + p);
                    engine::PropInstance inst = {};
                    inst.pos[0] = px;
                    inst.pos[1] = ground - 0.02f * scale;
                    inst.pos[2] = pz;
                    inst.yaw = riverRand(0x404u + p) * 2.0f * static_cast<float>(M_PI);
                    inst.scale = scale;
                    const float tint = riverRand(0x405u + p);
                    inst.color[0] = 0.34f + 0.16f * tint;
                    inst.color[1] = 0.34f + 0.15f * tint;
                    inst.color[2] = 0.32f + 0.14f * tint;
                    inst.species = AZGAAR_PROP_ROCK;
                    const u32 vc = g_variantCount[AZGAAR_PROP_ROCK];
                    inst.variant = vc > 3u && riverRand(0x406u + p) < 0.65f ? 3u : 0u;
                    if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                        temp[tempCount++] = inst;
                        perSpecies[AZGAAR_PROP_ROCK]++;
                    }
                }

                // Occasional fern / shrub clumps on the dry bank.  The far
                // twin is required because shrubs use a separate LOD mesh.
                if ((rpIndex & 3u) == 0u &&
                    g_variantCount[AZGAAR_PROP_SHRUB] > 0u &&
                    g_variantCount[AZGAAR_PROP_SHRUB_FAR] > 0u) {
                    const float side = riverRand(0x500u) < 0.5f ? -1.0f : 1.0f;
                    const float radial = halfW * 1.12f + 1.5f + riverRand(0x501u) * 3.0f;
                    const float along = (riverRand(0x502u) - 0.5f) * 5.0f;
                    const float px = rp.wx + rp.tx * along + crossX * side * radial;
                    const float pz = rp.wz + rp.tz * along + crossZ * side * radial;
                    if (px < originX || px >= originX + tileSize ||
                        pz < originZ || pz >= originZ + tileSize) continue;
                    if (azgaarRiverCarveDepth(g_world, px, pz) > 0.04f) continue;
                    const float ground = groundAtWorld(px, pz);
                    if (ground < seaY + 0.05f || roadNear(&g_roadHash, px, pz, 8.0f)) continue;
                    const float scale = 0.55f + 0.65f * riverRand(0x503u);
                    if (placedTooClose(&ph, px, pz, AZGAAR_PROP_SHRUB, scale)) continue;

                    engine::PropInstance inst = {};
                    inst.pos[0] = px;
                    inst.pos[1] = ground - 0.03f;
                    inst.pos[2] = pz;
                    inst.yaw = riverRand(0x504u) * 2.0f * static_cast<float>(M_PI);
                    inst.scale = scale;
                    inst.color[0] = 0.20f + 0.08f * riverRand(0x505u);
                    inst.color[1] = 0.34f + 0.16f * riverRand(0x506u);
                    inst.color[2] = 0.12f + 0.08f * riverRand(0x507u);
                    propsCanopyTintToTexture(inst.color);
                    inst.phase = riverRand(0x508u) * 2.0f * static_cast<float>(M_PI);
                    inst.species = AZGAAR_PROP_SHRUB;
                    const u32 vc = g_variantCount[AZGAAR_PROP_SHRUB];
                    inst.variant = vc > 7u && riverRand(0x509u) < 0.55f
                        ? 7u  // Autumn Fern
                        : static_cast<u32>(riverRand(0x50au) * static_cast<float>(vc));
                    if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                        temp[tempCount++] = inst;
                        perSpecies[AZGAAR_PROP_SHRUB]++;
                        placedHashInsert(&ph, px, pz, AZGAAR_PROP_SHRUB, scale);
                    }
                    if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                        engine::PropInstance finst = inst;
                        finst.species = AZGAAR_PROP_SHRUB_FAR;
                        const u32 fvc = g_variantCount[AZGAAR_PROP_SHRUB_FAR];
                        finst.variant = fvc > 1u ? (inst.variant < fvc ? inst.variant : 0u) : 0u;
                        temp[tempCount++] = finst;
                        perSpecies[AZGAAR_PROP_SHRUB_FAR]++;
                    }
                }
            }
        }

        if (g_world->populationDataEnabled && g_world->packDataValid) {
            RuralScatterContext rural = {};
            rural.world = g_world;
            rural.tileX = job->tileX;
            rural.tileZ = job->tileZ;
            rural.tileSize = tileSize;
            rural.originX = originX;
            rural.originZ = originZ;
            rural.halfW = halfW;
            rural.halfH = halfH;
            rural.mpp = mpp;
            rural.seaY = seaY;
            rural.psnScale = psnScale;
            rural.psn = PSN;
            rural.physHeights = physHeights.data();
            rural.temp = &temp;
            rural.tempCount = &tempCount;
            rural.perSpecies = perSpecies;
            rural.placed = &ph;
            propsRuralScatter(&rural);
            if (g_propsDebug) propsRuralLogReport(job->tileX, job->tileZ, &rural.report);
        }

        for (u32 tz = 0; tz < TEX; tz++) {
            const float* row  = heightsData + static_cast<size_t>(tz) * TEX;
            const u32 tzN     = (tz + 1u < TEX) ? tz + 1u : TEX - 1u;
            const u32 tzS     = (tz > 0u) ? tz - 1u : 0u;
            const float* rowN = heightsData + static_cast<size_t>(tzN) * TEX;
            const float* rowS = heightsData + static_cast<size_t>(tzS) * TEX;
            for (u32 tx = 0; tx < TEX; tx++) {
                float wx = originX + static_cast<float>(tx) * tsz;
                float wz = originZ + static_cast<float>(tz) * tsz;

                // Ground height on the 256^2 render/physics surface (bilinear at
                // this texel's world position).  All instance Ys below use this,
                // not the 512^2 texel value the surface is lifted from.
                float hGround =
                    engine::heightmapGridBilinear(physHeights.data(),
                                                  PSN,
                                                  (wx - originX) * psnScale,
                                                  (wz - originZ) * psnScale);
                if (hGround < seaY + 0.5f) continue;  // water / below the grass line

                // Slope (finite difference over the grid; clamped at the borders).
                const u32 txL = (tx > 0u) ? tx - 1u : 0u;
                const u32 txR = (tx + 1u < TEX) ? tx + 1u : TEX - 1u;
                float dhdx    = (row[txR] - row[txL]) * (0.5f / tsz);
                float dhdz    = (rowN[tx] - rowS[tx]) * (0.5f / tsz);
                float slope   = sqrtf(dhdx * dhdx + dhdz * dhdz);

                // Nearest-cell biome (from the world's biome grid, in map px).
                u32 biome = AZGAAR_BIOME_NONE;
                if (biomeGrid && bw > 1 && bh > 1) {
                    // world -> map px (inverse of azgaarMapToWorld).
                    float mapX = (halfW - wx) * invMppPx;
                    float mapY = (halfH - wz) * invMppPx;
                    u32 gx     = static_cast<u32>(
                        mapX * (static_cast<float>(bw) / static_cast<float>(g_world->widthPx)) +
                        0.5f);
                    u32 gy = static_cast<u32>(
                        mapY * (static_cast<float>(bh) / static_cast<float>(g_world->heightPx)) +
                        0.5f);
                    if (gx >= bw) gx = bw - 1u;
                    if (gy >= bh) gy = bh - 1u;
                    biome = static_cast<u32>(biomeGrid[static_cast<size_t>(gy) * bw + gx]);
                }

                // Clumping gate (world-anchored fBm).  Purely a function of the
                // world position: the scatter must not depend on the live camera,
                // or moving/re-scattering a tile rearranges its trees and pops
                // them in around the player.
                float clump = propsClumpNoise(wx, wz);
                float keep  = clump > 0.55f ? 1.0f : 0.0f;

                // Sacred-forest landmark discs (workstream E): force keep + 3x
                // density inside the 300 m radius.  Read-only query (the module
                // publishes its disc count last), so it is pool-thread safe.
                float forestBoost = azgaarLandmarksForestBoost(wx, wz);
                if (forestBoost > 1.5f) keep = 1.0f;

                // ── Grass undergrowth (runs before the main pass so its `continue` can't skip it)
                // ── Only biomes whose FMG icon mix carries grass get grass cards; deserts,
                // forests and wetlands have no grass icon and must not grow a grass card layer.
                // ── Independent density roll, 2 m offset to avoid the tree at the texel centre. No
                // overlap gate: grass-vs-grass overlap is visually harmless and the offset avoids
                // the tree.
                if (biome < g_world->biomeCount && biome < AZGAAR_PROPS_MAX_BIOMES &&
                    g_biomeSpecies[biome].grassWeight > 0 &&
                    g_variantCount[AZGAAR_PROP_GRASS_TUFT] > 0 && grassCardsActive() &&
                    slope <= kSpecies[AZGAAR_PROP_GRASS_TUFT].slopeMax &&
                    !roadNear(&g_roadHash, wx, wz, 20.0f) &&
                    vegetationMaskAllows(wx, wz)) {
                    // With blades live the cards are a sparse crossed-clump
                    // layer (larger so they still read at distance) over the
                    // whole card range.  With blades off they stay the dense
                    // 4-card 0.25/m² undergrowth they always were.
                    const bool  farCards     = !engine::vulkanGrassIsDisabled() && !grassCardsForceAll();
                    const u32   clusterCards = farCards ? 2u : 4u;
                    const float cardArm      = farCards ? 0.25f : 2.0f;
                    const float cardSpawnP   = (farCards ? 0.08f : 1.0f) *
                                               propsHabitabilityFactor(g_world, biome);
                    if (propsRand(tileSeed, tx, tz, 0xD1) < cardSpawnP) {
                        const PropSpeciesDef* gdef = &kSpecies[AZGAAR_PROP_GRASS_TUFT];
                        float baseAng =
                            propsRand(tileSeed, tx, tz, 0xD6) * 2.0f * static_cast<float>(M_PI);
                        // The far blade-on clump packs its two cards 0.25 m apart
                        // at 2.5x scale, so the cards are one plant: they must
                        // share variant, height and tint, or two unrelated grass
                        // textures fuse into one two-species bush.  The dense
                        // blades-off mode places four separate tufts 2 m out, so
                        // each keeps its own silhouette and jitter.
                        u32 gvc = g_variantCount[AZGAAR_PROP_GRASS_TUFT];
                        u32 clumpVariant = (gvc > 1)
                                               ? static_cast<u32>(propsRand(tileSeed, tx, tz, 0xD8) *
                                                                  static_cast<float>(gvc))
                                               : 0;
                        for (u32 gi = 0; gi < clusterCards; gi++) {
                            float ang = baseAng + static_cast<float>(gi) * 0.5f *
                                                             static_cast<float>(M_PI);
                            float gwx = wx + cosf(ang) * cardArm;
                            float gwz = wz + sinf(ang) * cardArm;
                            if (!vegetationMaskAllows(gwx, gwz) ||
                                roadNear(&g_roadHash, gwx, gwz, 20.0f)) continue;
                            // Ground under THIS card (its own xz, not the
                            // cluster centre): a 2 m arm on any slope changes
                            // the ground height by up to slope * 2 m, so
                            // sharing the centre height left cards hovering
                            // or biting into the rendered surface.
                            float gGround = engine::heightmapGridBilinear(
                                physHeights.data(), PSN, (gwx - originX) * psnScale, (gwz - originZ) * psnScale);
                            float gScale =
                                gdef->baseMin + (gdef->baseMax - gdef->baseMin) *
                                                    propsRand(tileSeed, tx, tz,
                                                              farCards ? 0xD2u : 0xD2u + gi);
                            if (farCards) gScale *= 2.5f;  // smaller distant clumps
                            engine::PropInstance inst = {};
                            inst.pos[0]               = gwx;
                            inst.pos[1]               = gGround;
                            inst.pos[2]               = gwz;
                            inst.yaw   = propsRand(tileSeed, tx, tz, 0xD4 + gi) * 2.0f *
                                         static_cast<float>(M_PI);
                            inst.scale = gScale;
                            propsVegetationColor(g_world,
                                                 biome,
                                                 gwx,
                                                 gwz,
                                                 tileSeed,
                                                 tx,
                                                 tz,
                                                 farCards ? 0xD7u : 0xD7u + gi * 4u,
                                                 inst.color,
                                                 1.0f);
                            {
                                // The grass card is tintable: this colour multiplies
                                // the texture, so boost it to ~unit magnitude (see
                                // kGrassTintScale) instead of the old 0.55 albedo pull.
                                inst.color[0] *= kGrassTintScale;
                                inst.color[1] *= kGrassTintScale;
                                inst.color[2] *= kGrassTintScale;
                            }
                            inst.phase   = propsRand(tileSeed, tx, tz, 0xD5 + gi) * 2.0f *
                                           static_cast<float>(M_PI);
                            inst.species = AZGAAR_PROP_GRASS_TUFT;
                            // Deterministic variant pick (one card per grass
                            // texture), same scheme as the main vegetation pass.
                            inst.variant =
                                farCards
                                    ? clumpVariant
                                    : ((gvc > 1)
                                           ? static_cast<u32>(propsRand(tileSeed, tx, tz,
                                                                       0xD8 + gi) *
                                                              static_cast<float>(gvc))
                                           : 0);
                            if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                                temp[tempCount++] = inst;
                                perSpecies[AZGAAR_PROP_GRASS_TUFT]++;
                            }
                        }
                    }
                }

                // ── Vegetation ──
                // In a lambda so a rejected candidate returns out of this pass
                // instead of `continue`-ing the texel loop: the understory shrub
                // pass below must still run for this texel.
                auto placeVegetation = [&]() {
                    if (!(keep > 0.0f && biome < g_world->biomeCount &&
                          biome < AZGAAR_PROPS_MAX_BIOMES && g_biomeSpecies[biome].count > 0))
                        return;  // nothing to place at this texel
                    BiomeSpecies* bs = &g_biomeSpecies[biome];
                    // Weighted species pick (icon repetition = weight).
                    u32 roll = static_cast<u32>(propsRand(tileSeed, tx, tz, 0xAB) *
                                                static_cast<float>(bs->totalWeight));
                    u32 acc = 0, chosen = bs->species[0];
                    for (u32 s = 0; s < bs->count; s++) {
                        acc += bs->weight[s];
                        if (roll < acc) {
                            chosen = bs->species[s];
                            break;
                        }
                        chosen = bs->species[s];
                    }
                    // Near-LOD instance (a tree's far-LOD twin follows below).
                    u32 sp = chosen;
                    if (g_variantCount[sp] == 0)
                        return;  // species has no mesh (e.g. its textures failed to load)
                    const PropSpeciesDef* def = &kSpecies[sp];
                    if (slope > def->slopeMax) return;  // too steep for this species
                    if (roadNear(&g_roadHash, wx, wz, 20.0f) || !vegetationMaskAllows(wx, wz)) return;
                    float density =
                        kSpeciesDensity[sp] *
                        (static_cast<float>(g_world->biomes[biome].iconsDensity) / 120.0f) *
                        propsHabitabilityFactor(g_world, biome);
                    // Trees get the extra density dial (see propsTreeDensity);
                    // the _FAR twins are never picked here, but share the dial
                    // if that ever changes.  Grass / reed / shrub keep the
                    // flat kSpeciesDensity values above.
                    if (sp == AZGAAR_PROP_CONIFER || sp == AZGAAR_PROP_CONIFER_FAR ||
                        sp == AZGAAR_PROP_CONIFER_SNOW || sp == AZGAAR_PROP_CONIFER_SNOW_FAR ||
                        sp == AZGAAR_PROP_DECIDUOUS || sp == AZGAAR_PROP_DECIDUOUS_FAR ||
                        sp == AZGAAR_PROP_ACACIA || sp == AZGAAR_PROP_PALM ||
                        sp == AZGAAR_PROP_DEAD_TREE)
                        density *= propsTreeDensity();
                    if (biome == AZGAAR_BIOME_HOT_DESERT || biome == AZGAAR_BIOME_COLD_DESERT)
                        density *= propsDesertDensity();
                    if (density <= 0.0f) return;
                    float expected = density * keep * forestBoost * (tsz * tsz);
                    if (expected <= 0.0f) return;
                    if (propsRand(tileSeed, tx, tz, 0xCD) >= expected) return;
                    float instScale = def->baseMin + (def->baseMax - def->baseMin) *
                                                         propsRand(tileSeed, tx, tz, 0xE2);
                    if (placedTooClose(&ph, wx, wz, sp, instScale)) return;  // overlap gate

                    engine::PropInstance inst = {};
                    inst.pos[0]               = wx;
                    inst.pos[1]               = hGround;
                    inst.pos[2]               = wz;
                    inst.yaw = propsRand(tileSeed, tx, tz, 0xE1) * 2.0f * static_cast<float>(M_PI);
                    inst.scale = instScale;
                    // Colour: biome tint x patch + per-instance variation
                    // (see propsVegetationColor).
                    if (sp == AZGAAR_PROP_GRASS_TUFT) {
                        // Grass gets a per-instance spread (see propsVegetationColor).
                        // The grass card is tintable (this colour multiplies the
                        // texture), so keep it near unit magnitude (see
                        // kGrassTintScale).
                        propsVegetationColor(g_world,
                                             biome,
                                             wx,
                                             wz,
                                             tileSeed,
                                             tx,
                                             tz,
                                             0xE6u,
                                             inst.color,
                                             1.0f);
                        inst.color[0] *= kGrassTintScale;
                        inst.color[1] *= kGrassTintScale;
                        inst.color[2] *= kGrassTintScale;
                    } else {
                        // Colour: biome tint x patch + per-instance variation
                        // (see propsVegetationColor).
                        propsVegetationColor(g_world,
                                             biome,
                                             wx,
                                             wz,
                                             tileSeed,
                                             tx,
                                             tz,
                                             0xE6u,
                                             inst.color);
                        // Generated species whose canopy is an alpha-masked leaf
                        // CARD multiply this colour by the generated leaf
                        // texture, so keep the texture's value (see
                        // propsCanopyTintToTexture).  Flat-card species take the
                        // tint as albedo directly, so they must keep it raw.
                        if (g_runtimeTextured[sp]) propsCanopyTintToTexture(inst.color);
                    }
                    inst.phase =
                        propsRand(tileSeed, tx, tz, 0xE4) * 2.0f * static_cast<float>(M_PI);
                    inst.species = sp;
                    // Deterministic per-instance variant pick (pure function of the tile
                    // seed + texel, so eviction + regeneration is bit-identical).
                    u32 vc       = g_variantCount[sp];
                    inst.variant = (vc > 1) ? static_cast<u32>(propsRand(tileSeed, tx, tz, 0xE5) *
                                                               static_cast<float>(vc))
                                            : 0;
                    if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                        temp[tempCount++] = inst;
                        if (sp < AZGAAR_PROP_COUNT) perSpecies[sp]++;
                        if (g_propsDebug && sp == AZGAAR_PROP_CONIFER_SNOW &&
                            snowInstances < 3u) {
                            utils::info("azgaarProps: tile(%d,%d) snow sample=%u pos=(%.1f,%.1f,%.1f) biome=%u",
                                        job->tileX, job->tileZ, snowInstances,
                                        inst.pos[0], inst.pos[1], inst.pos[2], biome);
                        }
                        if (sp == AZGAAR_PROP_CONIFER_SNOW) snowInstances++;
                        placedHashInsert(&ph, wx, wz, sp, instScale);
                        // Far LOD tiers: twin instances carrying the coarser
                        // meshes, same transform, and the GPU shows exactly one
                        // by live camera distance (azgaar_props.vert).  The
                        // meshes differ in tessellation only, so the switches
                        // cannot be seen.
                        u32 twinSp = kSpecies[chosen].farVariant;
                        for (u32 tier = 0; tier < 2 && twinSp != sp &&
                                           twinSp < AZGAAR_PROP_COUNT &&
                                           g_variantCount[twinSp] > 0 &&
                                           tempCount < AZGAAR_PROPS_TILE_CAP;
                             tier++) {
                            engine::PropInstance finst = inst;
                            finst.species              = twinSp;
                            u32 fvc                    = g_variantCount[twinSp];
                            finst.variant = (fvc > 1) ? (inst.variant < fvc ? inst.variant : 0) : 0;
                            temp[tempCount++] = finst;
                            perSpecies[twinSp]++;
                            u32 nextSp = kSpecies[twinSp].farVariant;
                            if (nextSp == twinSp) break;
                            twinSp = nextSp;
                        }
                    }
                };
                placeVegetation();

                // ── Forest understory shrubs ──
                // Independent density roll, run AFTER the vegetation pass so the
                // trees (and rocks) of this texel are already committed: a shrub
                // then yields to them through the overlap gate below.  Scaled by
                // the biome's tree-icon fraction and iconsDensity, so grassland
                // gets none, taiga some, temperate rainforest plenty.
                //
                // Shrubs are inserted into the placed hash like any other prop,
                // but they never reject a tree or a rock candidate (they only
                // clear the trees' trunk radius, see kSolidFactor), so the tree
                // layout is unchanged.
                if (biome < g_world->biomeCount && biome < AZGAAR_PROPS_MAX_BIOMES &&
                    g_biomeSpecies[biome].understory > 0.0f &&
                    g_variantCount[AZGAAR_PROP_SHRUB] > 0 &&
                    slope <= kSpecies[AZGAAR_PROP_SHRUB].slopeMax &&
                    !roadNear(&g_roadHash, wx, wz, 20.0f) &&
                    vegetationMaskAllows(wx, wz)) {
                    float usD = propsUnderstoryDensity() * g_biomeSpecies[biome].understory *
                                (static_cast<float>(g_world->biomes[biome].iconsDensity) / 120.0f) *
                                propsHabitabilityFactor(g_world, biome);
                    if (propsRand(tileSeed, tx, tz, 0x1B) < usD * keep * forestBoost * (tsz * tsz)) {
                        const PropSpeciesDef* sdef = &kSpecies[AZGAAR_PROP_SHRUB];
                        float usScale =
                            sdef->baseMin + (sdef->baseMax - sdef->baseMin) *
                                                propsRand(tileSeed, tx, tz, 0x1C);
                        // Overlap gate: rejects a bush that would grow through a
                        // tree trunk, a boulder or another shrub.
                        if (!placedTooClose(&ph, wx, wz, AZGAAR_PROP_SHRUB, usScale)) {
                            engine::PropInstance inst = {};
                            inst.pos[0]               = wx;
                            inst.pos[1]               = hGround;
                            inst.pos[2]               = wz;
                            inst.yaw =
                                propsRand(tileSeed, tx, tz, 0x1D) * 2.0f * static_cast<float>(M_PI);
                            inst.scale = usScale;
                            propsVegetationColor(
                                g_world, biome, wx, wz, tileSeed, tx, tz, 0x22u, inst.color);
                            // The bush canopy is an alpha-masked leaf card (ash
                            // sprig), same as the trees: keep the texture's value.
                            propsCanopyTintToTexture(inst.color);
                            inst.phase =
                                propsRand(tileSeed, tx, tz, 0x1E) * 2.0f * static_cast<float>(M_PI);
                            inst.species = AZGAAR_PROP_SHRUB;
                            u32 uvc      = g_variantCount[AZGAAR_PROP_SHRUB];
                            inst.variant =
                                (uvc > 1)
                                    ? static_cast<u32>(propsRand(tileSeed, tx, tz, 0x26) *
                                                       static_cast<float>(uvc))
                                    : 0;
                            if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                                temp[tempCount++] = inst;
                                perSpecies[AZGAAR_PROP_SHRUB]++;
                                placedHashInsert(&ph, wx, wz, AZGAAR_PROP_SHRUB, usScale);
                            }
                        }
                    }
                }

                // ── Rocks (non-biome, on steep / high ground) ──
                if ((slope > 0.35f || hGround > 0.5f * maxLand) &&
                    !roadNear(&g_roadHash, wx, wz, 12.0f)) {
                    float rockD = 0.001f * (tsz * tsz);
                    if (propsRand(tileSeed, tx, tz, 0xF1) < rockD) {
                        // Mineral specimens: a rare fraction of the geology
                        // placements are crystals / ores from the catalog
                        // minerals, drawn with the mineral material branch.
                        if (g_variantCount[AZGAAR_PROP_MINERAL] > 0 &&
                            propsRand(tileSeed, tx, tz, 0xF4) < propsMineralChance()) {
                            const PropSpeciesDef* sdef = &kSpecies[AZGAAR_PROP_MINERAL];
                            float mScale =
                                sdef->baseMin + (sdef->baseMax - sdef->baseMin) *
                                                    propsRand(tileSeed, tx, tz, 0xF5);
                            if (placedTooClose(&ph, wx, wz, AZGAAR_PROP_MINERAL, mScale))
                                continue;  // overlap gate
                            engine::PropInstance inst = {};
                            inst.pos[0]               = wx;
                            inst.pos[1]               = hGround;
                            inst.pos[2]               = wz;
                            inst.yaw = propsRand(tileSeed, tx, tz, 0xF6) * 2.0f *
                                       static_cast<float>(M_PI);
                            inst.scale    = mScale;
                            inst.color[0] = 1.0f;
                            inst.color[1] = 1.0f;
                            inst.color[2] = 1.0f;
                            inst.phase    = 0.0f;
                            inst.species  = AZGAAR_PROP_MINERAL;
                            u32 mvc = g_variantCount[AZGAAR_PROP_MINERAL];
                            inst.variant =
                                (mvc > 1)
                                    ? static_cast<u32>(propsRand(tileSeed, tx, tz, 0xF7) *
                                                       static_cast<float>(mvc))
                                    : 0;
                            if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                                temp[tempCount++] = inst;
                                perSpecies[AZGAAR_PROP_MINERAL]++;
                                placedHashInsert(&ph, wx, wz, AZGAAR_PROP_MINERAL, mScale);
                            }
                            continue;
                        }
                        float rockScale = 0.5f + 2.5f * propsRand(tileSeed, tx, tz, 0xF3);
                        if (placedTooClose(&ph, wx, wz, AZGAAR_PROP_ROCK, rockScale))
                            continue;  // overlap gate
                        engine::PropInstance inst = {};
                        inst.pos[0]               = wx;
                        inst.pos[1]               = hGround;
                        inst.pos[2]               = wz;
                        inst.yaw =
                            propsRand(tileSeed, tx, tz, 0xF2) * 2.0f * static_cast<float>(M_PI);
                        inst.scale    = rockScale;
                        inst.color[0] = 0.45f;
                        inst.color[1] = 0.43f;
                        inst.color[2] = 0.40f;
                        inst.phase    = 0.0f;
                        inst.species  = AZGAAR_PROP_ROCK;
                        u32 rvc = g_variantCount[AZGAAR_PROP_ROCK];
                        inst.variant = (rvc > 1)
                            ? static_cast<u32>(propsRand(tileSeed, tx, tz, 0xF8) *
                                               static_cast<float>(rvc))
                            : 0;
                        if (tempCount < AZGAAR_PROPS_TILE_CAP) {
                            temp[tempCount++] = inst;
                            perSpecies[AZGAAR_PROP_ROCK]++;
                            placedHashInsert(&ph, wx, wz, AZGAAR_PROP_ROCK, rockScale);
                        }
                    }
                }
            }
        }

        // Debug preview: ENGINE_AZGAAR_MINERAL_PREVIEW=x,y,z[,variant] places
        // one mineral specimen at that world point in whichever tile contains
        // it, so the mineral material branch can be checked in a close-up shot.
        if (const char* preview = getenv("ENGINE_AZGAAR_MINERAL_PREVIEW");
            preview && *preview && g_variantCount[AZGAAR_PROP_MINERAL] > 0) {
            float px = 0.0f, py = 0.0f, pz = 0.0f;
            u32 variant = 0;
            const int fields = sscanf(preview, "%f,%f,%f,%u", &px, &py, &pz, &variant);
            if (fields >= 3 && px >= originX && px < originX + tileSize &&
                pz >= originZ && pz < originZ + tileSize &&
                tempCount < AZGAAR_PROPS_TILE_CAP) {
                engine::PropInstance inst = {};
                inst.pos[0]               = px;
                inst.pos[1]               = py;
                inst.pos[2]               = pz;
                inst.scale                = 0.40f;
                inst.color[0]             = 1.0f;
                inst.color[1]             = 1.0f;
                inst.color[2]             = 1.0f;
                inst.species              = AZGAAR_PROP_MINERAL;
                const u32 mvc             = g_variantCount[AZGAAR_PROP_MINERAL];
                inst.variant              = variant < mvc ? variant : 0u;
                temp[tempCount++]         = inst;
                perSpecies[AZGAAR_PROP_MINERAL]++;
            }
        }

        // ── Phase A (lock): resolve/claim this tile's state entry ──
        // `building` stays true until the GPU hand-over (Phase D) so the entry
        // cannot be evicted or culled while the upload is in flight.
        utils::threadLock(&g_stateLock);
        {
            PropsTileState* tile = nullptr;
            for (u32 i = 0; i < g_tiles.size(); i++) {
                if (g_tiles[i].inUse && g_tiles[i].tileX == job->tileX &&
                    g_tiles[i].tileZ == job->tileZ) {
                    tile = &g_tiles[i];
                    break;
                }
            }
            if (tile && tile->readyStamp != job->readyStamp) {
                if (tile->building || tile->culling) {
                    // Defer this scatter until the older hand-off finishes.  The
                    // update loop will retry with the new terrain stamp.
                    utils::threadUnlock(&g_stateLock);
                    placedHashFree(&ph);
                    delete job;
                    return;
                }
                // Tile was regenerated while the job ran; drop the stale entry so it
                // is re-scattered (the update loop will re-enqueue it).
                propsTileDrop(tile);
                tile = nullptr;
            }
            if (!tile) {
                g_tiles.push_back(PropsTileState{});
                tile = &g_tiles[static_cast<i32>(g_tiles.size()) - 1u];
            }
            tile->tileX      = job->tileX;
            tile->tileZ      = job->tileZ;
            tile->readyStamp = job->readyStamp;
            tile->inUse      = true;
            tile->building     = true;  // released in Phase D after the hand-over
        }
        utils::threadUnlock(&g_stateLock);

        // ── Phase B (no lock): group the unsorted instances by (species, variant)
        // ── into job-owned buffers; the GPU upload (Phase C) must not hold
        // ── g_stateLock (it fence-waits on the worker), and it must not read
        // ── tile-owned memory (eviction could free it mid-upload).
        u32 n = tempCount;
        if (tempCount >= AZGAAR_PROPS_TILE_CAP) {
            utils::warn("azgaarProps: tile(%d,%d) hit the %u instance cap (truncated)",
                        job->tileX,
                        job->tileZ,
                        AZGAAR_PROPS_TILE_CAP);
        }
        u32 totalV = 0;
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) totalV += g_variantCount[s];
        std::vector<u32> counts(totalV, 0);
        u32 base[AZGAAR_PROP_COUNT];
        {
            u32 a = 0;
            for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
                base[s] = a;
                a += g_variantCount[s];
            }
        }
        for (u32 i = 0; i < n; i++) {
            u32 sp = temp[i].species;
            u32 vv = temp[i].variant;
            // NB: perSpecies was already tallied when each instance was pushed
            // into `temp` — counting it again here doubled every species figure
            // in the debug log (and made "built N instances" look inconsistent
            // with the per-species breakdown).
            if (sp < AZGAAR_PROP_COUNT) {
                counts[base[sp] + vv]++;
            }
        }

        struct SVPair {
            u32 species;
            u32 variant;
            u32 count;
            u32 offset;
        };

        std::vector<SVPair> pairs(totalV);
        u32 pairCount = 0;
        u32 acc       = 0;
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            for (u32 v = 0; v < g_variantCount[s]; v++) {
                u32 c = counts[base[s] + v];
                if (c > 0) {
                    pairs[pairCount].species = s;
                    pairs[pairCount].variant = v;
                    pairs[pairCount].count   = c;
                    pairs[pairCount].offset  = acc;
                    acc += c;
                    pairCount++;
                }
            }
        }

        std::vector<engine::PropInstance> grouped(n);
        std::vector<engine::PropTileRange> rangesArr(pairCount);

        if (n > 0) {
            std::vector<u32> cursor(totalV, 0);
            std::vector<u32> flatOffset(totalV, 0);
            for (u32 p = 0; p < pairCount; p++) {
                flatOffset[base[pairs[p].species] + pairs[p].variant] = pairs[p].offset;
            }
            for (u32 i = 0; i < n; i++) {
                u32 sp       = temp[i].species;
                u32 vv       = temp[i].variant;
                u32 flat     = base[sp] + vv;
                u32 dst      = flatOffset[flat] + cursor[flat]++;
                grouped[dst] = temp[i];
            }

            for (u32 p = 0; p < pairCount; p++) {
                rangesArr[p] = engine::PropTileRange{
                    .species = pairs[p].species,
                    .variant = pairs[p].variant,
                    .start   = pairs[p].offset,
                    .count   = pairs[p].count,
                    .aabb    = {} /* filled by the cull stage when planes are known */,
                };
            }
        }

        // Scatter-time cull: when the captured camera frustum is current, compact
        // the tile before uploading instead of uploading the full set and drawing
        // it unculled until the corrective cull lands (a full tile of instances
        // costs tens of ms per frame in depth/props/shadow while flying fast).
        // The sweep margins inside propsCullCompact cover camera motion up to the
        // next re-cull, and the cull camera stored below lets propsCullUpdate keep
        // the compacted set until the camera moves past its travel margin.  With a
        // stale UBO (load, teleport) the full set is uploaded and needsCull is
        // left set so the per-frame cull replaces it once the planes settle.
        std::vector<engine::PropInstance> uploadInsts;
        std::vector<engine::PropTileRange> uploadRanges;
        u32 uploadCount       = n;
        u32 uploadRangeCount  = pairCount;
        bool scatterCullValid = false;
        if (job->planesCurrent && n > 0) {
            uploadInsts.resize(static_cast<size_t>(n));
            // Bucketing emits one range per spatial cell, so the range capacity
            // must cover the survivor count (not the scatter range count).
            uploadRanges.resize(static_cast<size_t>(n));
            u32 w = 0, rc = 0;
            propsCullCompact(grouped.data(),
                             rangesArr.data(),
                             pairCount,
                             uploadInsts.data(),
                             uploadRanges.data(),
                             job->camPos,
                             job->planes,
                             true,
                             job->moveMargin,
                             job->capMargin,
                             &w,
                             &rc);
            uploadInsts.resize(w);
            uploadRanges.resize(rc);
            uploadCount      = w;
            uploadRangeCount = rc;
            scatterCullValid = true;
        }
        engine::vulkanAzgaarPropsSetTile(job->tileX,
                                         job->tileZ,
                                         job->readyStamp,
                                         scatterCullValid ? uploadInsts.data() : grouped.data(),
                                         uploadCount,
                                         scatterCullValid ? uploadRanges.data() : rangesArr.data(),
                                         uploadRangeCount);

        auto source = std::make_shared<PropsSourceSet>();
        source->instances = std::move(grouped);
        source->ranges = std::move(rangesArr);

        utils::threadLock(&g_stateLock);
        PropsTileState* tile = nullptr;
        for (u32 i = 0; i < g_tiles.size(); i++) {
            if (g_tiles[i].inUse && g_tiles[i].tileX == job->tileX &&
                g_tiles[i].tileZ == job->tileZ && g_tiles[i].readyStamp == job->readyStamp &&
                g_tiles[i].building) {
                tile = &g_tiles[i];
                break;
            }
        }
        if (tile) {
            tile->source        = std::move(source);
            tile->rangeCount    = pairCount;
            tile->instanceCount = n;
            for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
                tile->perSpecies[s] = perSpecies[s];
            }
            tile->cullInstances.clear();
            tile->cullRanges.clear();
            tile->cullCount      = uploadCount;
            tile->cullRangeCount = uploadRangeCount;
            tile->needsCull      = !scatterCullValid;
            tile->cullHold       = 0;
            tile->cullCamValid   = false;
            tile->cullMoveMargin = job->moveMargin;
            tile->cullCapMargin = job->capMargin;
            if (scatterCullValid) {
                tile->cullInstances = std::move(uploadInsts);
                tile->cullRanges    = std::move(uploadRanges);
                memcpy(tile->cullCamPos, job->camPos, sizeof(job->camPos));
                tile->cullYaw      = job->yaw;
                tile->cullPitch    = job->pitch;
                tile->cullCamValid = true;
            }
            tile->building = false;
            if (g_propsDebug) {
                for (u32 p = 0; p < pairCount; p++) {
                    const SVPair& pair = pairs[p];
                    if (pair.species == AZGAAR_PROP_ROCK || pair.species == AZGAAR_PROP_DUNE) {
                        utils::info("azgaarProps: tile(%d,%d) species=%u variant=%u count=%u",
                                    job->tileX,
                                    job->tileZ,
                                    pair.species,
                                    pair.variant,
                                    pair.count);
                    }
                }
                u32 total = tile->instanceCount;
                utils::info("azgaarProps: tile(%d,%d) instance-hash=%016llx count=%u",
                            job->tileX,
                            job->tileZ,
                            static_cast<unsigned long long>(
                                propsInstanceHash(tile->source->instances.data(), total)),
                            total);
                utils::info(
                    "azgaarProps: tile(%d,%d) built %u instances in %.1f KB (species: %u/%u/%u... snow=%u rural=%u/%u/%u)",
                    job->tileX,
                    job->tileZ,
                    total,
                    static_cast<float>(total * sizeof(engine::PropInstance)) / 1024.0f,
                    tile->perSpecies[AZGAAR_PROP_GRASS_TUFT],
                    tile->perSpecies[AZGAAR_PROP_CONIFER],
                    tile->perSpecies[AZGAAR_PROP_DECIDUOUS],
                    snowInstances,
                    tile->perSpecies[AZGAAR_PROP_FARM],
                    tile->perSpecies[AZGAAR_PROP_CAMP],
                    tile->perSpecies[AZGAAR_PROP_WORKSHOP]);
            }
        }
        utils::threadUnlock(&g_stateLock);

        placedHashFree(&ph);
        if (hitchOn)
            utils::info("HITCH: scatter tile(%d,%d) %u insts total %.1f ms (worker)",
                        job->tileX,
                        job->tileZ,
                        tempCount,
                        (utils::nanos() - jobT0) / 1e6);
        delete job;
    }

    // ── Per-frame poll: enqueue READY tiles not yet built, push wind ─────────

    // Player-vegetation reaction state: the horizontal speed fed to the props
    // data is a per-frame position delta (the character controller's desired
    // velocity is not exposed), clamped so teleports (playerTeleportTo, world
    // respawn) cannot create a one-frame mega-push.
    static vec3 propsPrevPlayerPos = {};
    static bool propsHavePrevPlayerPos = false;

    static void propsPushWind(const AzgaarWorld* world) {
        // v1 uses winds[0] (plan F: seasons later).  Falls back to a default
        // direction when the map has no authored wind.  When the weather module
        // is live, the direction and a strength modulation come from its shared
        // gust (D8) so grass sway, water
        // ripples and particle drift stay coherent.
        float deg      = world && world->winds[0] != 0.0f ? world->winds[0] : 45.0f;
        float rad      = deg * static_cast<float>(M_PI) / 180.0f;
        float strength = 0.15f;
        float speed    = 0.10f;  // sway angular speed (rad/s)
        float gustDirX, gustDirZ, gustSpeed;
        if (azgaarWeatherGetWind(&gustDirX, &gustDirZ, &gustSpeed)) {
            rad      = atan2f(gustDirZ, gustDirX);
            strength = 0.12f + 0.06f * gustSpeed;  // 2.6..4.4 m/s → 0.17..0.38
        }
        // Test overrides (TAA debugging): freeze the sway with strength 0.
        const char* sEnv = getenv("ENGINE_PROPS_WIND_STRENGTH");
        if (sEnv && *sEnv) {
            strength = static_cast<float>(atof(sEnv));
        }
        const char* pEnv = getenv("ENGINE_PROPS_WIND_SPEED");
        if (pEnv && *pEnv) {
            speed = static_cast<float>(atof(pEnv));
        }
        float enabled                      = (!g_propsDisabled) ? 1.0f : 0.0f;
        engine::VulkanAzgaarPropsData data = {
            .wind    = {cosf(rad), sinf(rad), speed, strength},
            .density = {1.0f, 1.0f, 1.0f, enabled},
            .lod     = {PROPS_LOD_SWITCH,
                        PROPS_LOD_FAR2_SWITCH,
                        PROPS_LOD_FADE,
                        propsImpostorSwitchM()},
        };

        // Player reaction: push the ground position + horizontal speed into the
        // props data; the vertex shader displaces the vegetation away from it.
        // With no loaded player (or push disabled, see below) the position sits
        // far away so the falloff is 0.
        // Test override: ENGINE_PROPS_PLAYER_PUSH=0 disables the reaction.
        const char* pushEnv = getenv("ENGINE_PROPS_PLAYER_PUSH");
        bool pushOn = !(pushEnv && *pushEnv && atof(pushEnv) <= 0.0f);
        vec3 pPos = {};
        if (pushOn && playerGetPosition(pPos)) {
            float pSpeed = 0.0f;
            if (propsHavePrevPlayerPos && utils::timer.dt > 0.0f) {
                float dx = pPos[0] - propsPrevPlayerPos[0];
                float dz = pPos[2] - propsPrevPlayerPos[2];
                pSpeed = sqrtf(dx * dx + dz * dz) / utils::timer.dt;
                if (pSpeed > 30.0f) pSpeed = 30.0f;
            }
            propsPrevPlayerPos[0] = pPos[0];
            propsPrevPlayerPos[1] = pPos[1];
            propsPrevPlayerPos[2] = pPos[2];
            propsHavePrevPlayerPos = true;
            data.playerPos[0] = pPos[0];
            data.playerPos[1] = pPos[1];
            data.playerPos[2] = pPos[2];
            data.playerPos[3] = pSpeed;
        } else {
            propsHavePrevPlayerPos = false;
            data.playerPos[0] = 1.0e9f;
            data.playerPos[1] = 1.0e9f;
            data.playerPos[2] = 1.0e9f;
            data.playerPos[3] = 0.0f;
        }
        engine::vulkanResourceSetAzgaarPropsData(&data);
    }

    // ── Impostor switches (plans/proctree-impostors.md) ────────────────────
    // ENGINE_AZGAAR_IMPOSTORS=0 disables the runtime impostor bake/cache and
    // the card draw tier (default 1 since Phase 4; the tier is lazy: atlases
    // are only requested/baked for variants present near the camera);
    // ENGINE_AZGAAR_IMPOSTOR_PRESET selects the view grid/tile size
    // ("<grid>x<grid>@<tile>", default 5x5@128: 28 atlases = 43.7 MiB, fits the
    // 64 MiB budget); ENGINE_AZGAAR_IMPOSTOR_BLEND=0/1 overrides bilinear frame
    // blending (default on for grid >= 4); ENGINE_AZGAAR_IMPOSTOR_PARALLAX
    // sets the parallax ray steps (default 3, 0 disables);
    // ENGINE_AZGAAR_IMPOSTOR_CUTOFF (0..1, default 0.35) and
    // ENGINE_AZGAAR_IMPOSTOR_DITHER (0..1, default 0.25) set the card coverage
    // cutout threshold and the 4x4 ordered-dither width around it;
    // ENGINE_AZGAAR_IMPOSTOR_DEBUG=1 keeps RGBA8 atlases (no BC) and dumps the
    // channel atlases to /tmp2; ENGINE_AZGAAR_IMPOSTOR_DUMP=1 only dumps (BC
    // path stays on, for compressed-vs-uncompressed diffs);
    // ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB sets the atlas memory cap (default 64);
    // ENGINE_AZGAAR_IMPOSTOR_FRAME_BUDGET_MS (default 2.0) caps the render
    // thread's lazy cache-load/upload time per frame;
    // ENGINE_AZGAAR_IMPOSTOR_ENCODE_WORKERS (default 2) caps concurrent CPU
    // encode workers (cold bake).
    static void propsReadImpostorConfig(void) {
        g_impostorsEnabled = true;
        if (const char* env = getenv("ENGINE_AZGAAR_IMPOSTORS")) {
            g_impostorsEnabled = *env && atoi(env) != 0;
        }
        g_impostorGrid = 5;
        g_impostorTile = 128;
        if (const char* preset = getenv("ENGINE_AZGAAR_IMPOSTOR_PRESET")) {
            unsigned g1 = 0, g2 = 0, t = 0;
            if (sscanf(preset, "%ux%u@%u", &g1, &g2, &t) == 3 && g1 == g2 && g1 >= 1 && t >= 4) {
                g_impostorGrid = g1 < 16u ? static_cast<u32>(g1) : 16u;
                g_impostorTile = t < 1024u ? static_cast<u32>(t) : 1024u;
            } else {
                utils::warn("azgaarProps: ignoring bad ENGINE_AZGAAR_IMPOSTOR_PRESET '%s'", preset);
            }
        }
        g_impostorDebugUncompressed = false;
        g_impostorBlend          = g_impostorGrid >= 4u;
        g_impostorParallaxSteps  = 3;
        g_impostorCutoffMilli    = 350;
        g_impostorDitherMilli    = 250;
        g_impostorBudgetMb       = 64;
        g_impostorDumpPrefix[0]  = 0;
        if (const char* blend = getenv("ENGINE_AZGAAR_IMPOSTOR_BLEND")) {
            if (*blend) g_impostorBlend = atoi(blend) != 0;
        }
        if (const char* par = getenv("ENGINE_AZGAAR_IMPOSTOR_PARALLAX")) {
            if (*par) {
                const long steps = atol(par);
                g_impostorParallaxSteps = steps < 0 ? 0u : (steps > 6 ? 6u
                                                                   : static_cast<u32>(steps));
            }
        }
        if (const char* cut = getenv("ENGINE_AZGAAR_IMPOSTOR_CUTOFF")) {
            if (*cut) {
                float v = static_cast<float>(atof(cut));
                if (v < 0.005f) v = 0.005f;
                if (v > 0.995f) v = 0.995f;
                g_impostorCutoffMilli = static_cast<u32>(v * 1000.0f + 0.5f);
            }
        }
        if (const char* dith = getenv("ENGINE_AZGAAR_IMPOSTOR_DITHER")) {
            if (*dith) {
                float v = static_cast<float>(atof(dith));
                if (v < 0.0f) v = 0.0f;
                if (v > 1.0f) v = 1.0f;
                g_impostorDitherMilli = static_cast<u32>(v * 1000.0f + 0.5f);
            }
        }
        if (const char* dbg = getenv("ENGINE_AZGAAR_IMPOSTOR_DEBUG")) {
            if (*dbg && atoi(dbg) != 0) {
                g_impostorDebugUncompressed = true;
                snprintf(g_impostorDumpPrefix, sizeof(g_impostorDumpPrefix), "/tmp2/impostor");
            }
        }
        if (const char* dump = getenv("ENGINE_AZGAAR_IMPOSTOR_DUMP")) {
            if (*dump && atoi(dump) != 0 && g_impostorDumpPrefix[0] == 0) {
                snprintf(g_impostorDumpPrefix, sizeof(g_impostorDumpPrefix), "/tmp2/impostor");
            }
        }
        if (const char* budget = getenv("ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB")) {
            if (*budget) {
                const long mb = atol(budget);
                if (mb > 0) {
                    g_impostorBudgetMb = static_cast<u32>(mb);
                } else {
                    utils::warn("azgaarProps: ignoring bad ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB '%s'",
                                budget);
                }
            }
        }
        g_impostorNearOnlyM = 0.0f;
        if (const char* nearOnly = getenv("ENGINE_AZGAAR_IMPOSTOR_NEAR_ONLY_M")) {
            if (*nearOnly) {
                const float v         = static_cast<float>(atof(nearOnly));
                const float maxSwitch = PROPS_LOD_FAR2_SWITCH - 2.0f * PROPS_LOD_FADE;
                if (v > 0.0f && v <= maxSwitch) {
                    g_impostorNearOnlyM = v;
                } else if (v > 0.0f) {
                    utils::warn("azgaarProps: ignoring ENGINE_AZGAAR_IMPOSTOR_NEAR_ONLY_M '%s' "
                                "(must be > 0 and <= %.0f m so the fade bands do not overlap)",
                                nearOnly,
                                static_cast<double>(maxSwitch));
                }
            }
        }
    }

    // True when an atlas record matches the active world's variant seed,
    // generator version and preset (a stale record is treated as missing).
    static bool propsImpostorAtlasUsable(const engine::ImpostorAtlasInfo& info, u32 seed) {
        return info.seed == seed && info.generatorVersion == kTreeGeneratorVersion &&
               info.grid == g_impostorGrid && info.tile == g_impostorTile;
    }

    // Impostor atlas readiness poll (main thread, every azgaarPropsUpdate): a
    // mesh row becomes ready once every variant it uses near the camera
    // (g_impostorSeenMask) has a usable atlas, and only then does its cull cap
    // extend to kImpostorTreeCullDist.  A flip marks the tiles for one
    // re-compact so the extended ring is uploaded.
    static void propsPollImpostorAtlases(void) {
        if (!g_impostorsEnabled) return;
        bool cullDistancesChanged = false;
        for (u32 sp = 0; sp < AZGAAR_PROP_COUNT; sp++) {
            g_impostorAtlasMask[sp].store(0, std::memory_order_relaxed);
        }
        for (u32 sp = 0; sp < AZGAAR_PROP_COUNT; sp++) {
            const u32 atlasSp = propsImpostorAtlasSpecies(sp);
            if (atlasSp == NO_IMPOSTOR_SPECIES) continue;
            u32 loadedMask = 0;
            for (u32 v = 0; v < g_variantCount[sp] && v < kImpostorVariantSlots; v++) {
                const i32 def = g_impostorVariantLookup[sp][v];
                if (def < 0) continue;
                engine::ImpostorAtlasInfo info = {};
                if (engine::vulkanAzgaarImpostorGetAtlas(atlasSp, v, &info) &&
                    propsImpostorAtlasUsable(info,
                                             g_impostorVariants[static_cast<u32>(def)].seed)) {
                    loadedMask |= 1u << v;
                }
            }
            g_impostorAtlasMask[atlasSp].store(loadedMask, std::memory_order_relaxed);
            const u32  seen  = g_impostorSeenMask[sp];
            const bool ready = g_variantCount[sp] > 0 && seen != 0 && (seen & loadedMask) == seen;
            const bool was   = g_impostorReady[sp].load(std::memory_order_relaxed);
            if (ready != was) {
                g_impostorReady[sp].store(ready, std::memory_order_relaxed);
                g_impostorCullDirty = true;
                cullDistancesChanged = true;
                if (ready) {
                    u32 loaded = 0;
                    for (u32 v = 0; v < kImpostorVariantSlots; v++) {
                        if ((seen & loadedMask) & (1u << v)) loaded++;
                    }
                    utils::info("azgaarProps: impostor tier live for species %u (%u/%u atlases), "
                                "cull distance %.0f m",
                                sp,
                                loaded,
                                g_variantCount[sp],
                                static_cast<double>(kImpostorTreeCullDist));
                }
            }
        }
        if (cullDistancesChanged && !g_variantTable.empty()) {
            for (engine::PropVariantRange& v : g_variantTable) {
                v.cullDistance = propsCullDist(v.species);
            }
            engine::vulkanAzgaarPropsSetVariants(
                g_variantTable.data(), static_cast<u32>(g_variantTable.size()));
        }
    }

    // Phase 4 lazy atlas requests: queue the atlases of variants that actually
    // have an instance in the card distance band (past PROPS_IMPOSTOR_SWITCH -
    // PROPS_LOD_FADE up to the extended cull cap), nearest instance first.  The
    // impostor cards are an extra tier past the 800 m mesh cap, so a variant
    // that only occurs inside the mesh tiers needs no atlas at all.  The probe
    // uses the same XZ distance as propsLodRange in the shaders.  The impostor
    // pass deduplicates the queue and schedules the work under its frame
    // budget; atlases already loaded (and matching the active world) are only
    // touched for LRU recency.
    static void propsRequestImpostorAtlases(const float camPos[3]) {
        if (!g_impostorsEnabled || g_impostorVariants.empty()) return;

        const i32 defCount = static_cast<i32>(g_impostorVariants.size());
        std::vector<float> needSq(static_cast<size_t>(defCount), FLT_MAX);
        for (u32 sp = 0; sp < AZGAAR_PROP_COUNT; sp++) g_impostorSeenMask[sp] = 0;

        const float bandMin   = propsImpostorSwitchM() - PROPS_LOD_FADE;
        const float bandMax   = kImpostorTreeCullDist + PROPS_CULL_MARGIN;
        const float bandMinSq = bandMin * bandMin;
        const float bandMaxSq = bandMax * bandMax;
        utils::threadLock(&g_stateLock);
        for (u32 t = 0; t < g_tiles.size(); t++) {
            const PropsTileState& tile = g_tiles[t];
            if (!tile.inUse || tile.building || tile.instanceCount == 0 || tile.rangeCount == 0) {
                continue;
            }
            // Tile gate: skip tiles wholly outside the card ring (2048 m tiles
            // at tileX/tileZ * 2048).  A tile the camera sits in has distance 0
            // and is scanned, since the ring can still cross it.
            const float x0 = static_cast<float>(tile.tileX) * 2048.0f;
            const float z0 = static_cast<float>(tile.tileZ) * 2048.0f;
            float tdx = 0.0f, tdz = 0.0f;
            if (camPos[0] < x0) tdx = x0 - camPos[0];
            else if (camPos[0] > x0 + 2048.0f) tdx = camPos[0] - (x0 + 2048.0f);
            if (camPos[2] < z0) tdz = z0 - camPos[2];
            else if (camPos[2] > z0 + 2048.0f) tdz = camPos[2] - (z0 + 2048.0f);
            if (tdx * tdx + tdz * tdz > bandMaxSq) continue;
            if (!tile.source) continue;
            for (u32 r = 0; r < tile.rangeCount; r++) {
                const engine::PropTileRange& range = tile.source->ranges[r];
                if (range.count == 0 || range.species >= AZGAAR_PROP_COUNT) continue;
                if (range.variant >= kImpostorVariantSlots) continue;
                if (propsImpostorAtlasSpecies(range.species) == NO_IMPOSTOR_SPECIES) continue;
                const i32 def = g_impostorVariantLookup[range.species][range.variant];
                if (def < 0) continue;
                const engine::PropInstance* inst = &tile.source->instances[range.start];
                float best = FLT_MAX;
                for (u32 i = 0; i < range.count; i++) {
                    const float dx = inst[i].pos[0] - camPos[0];
                    const float dz = inst[i].pos[2] - camPos[2];
                    const float d2 = dx * dx + dz * dz;
                    if (d2 < bandMinSq || d2 > bandMaxSq) continue;
                    if (d2 < best) best = d2;
                }
                if (best == FLT_MAX) continue;
                g_impostorSeenMask[range.species] |= (1u << range.variant);
                float& need = needSq[static_cast<u32>(def)];
                if (best < need) need = best;
            }
        }
        utils::threadUnlock(&g_stateLock);

        for (i32 def = 0; def < defCount; def++) {
            const float d2 = needSq[static_cast<u32>(def)];
            if (d2 == FLT_MAX) continue;
            const ImpostorVariantDef& vd = g_impostorVariants[static_cast<u32>(def)];
            engine::ImpostorAtlasInfo info = {};
            if (engine::vulkanAzgaarImpostorGetAtlas(vd.atlasSp, vd.variant, &info) &&
                propsImpostorAtlasUsable(info, vd.seed)) {
                engine::vulkanAzgaarImpostorTouchAtlas(vd.atlasSp, vd.variant);
                continue;
            }
            engine::ImpostorBakeParams params = {};
            params.species           = vd.atlasSp;
            params.variant           = vd.variant;
            params.grid              = g_impostorGrid;
            params.tile              = g_impostorTile;
            params.seed              = vd.seed;
            params.generatorVersion  = kTreeGeneratorVersion;
            params.meshSpecies       = vd.bakeSp;
            params.bakeNearMesh      = propsNearOnlyCards();
            params.budgetMb          = g_impostorBudgetMb;
            params.debugUncompressed = g_impostorDebugUncompressed;
            params.blend             = g_impostorBlend;
            params.parallaxSteps     = g_impostorParallaxSteps;
            params.cutoffMilli       = g_impostorCutoffMilli;
            params.ditherMilli       = g_impostorDitherMilli;
            params.priority          = sqrtf(d2);
            params.dumpPrefix        = g_impostorDumpPrefix[0] ? g_impostorDumpPrefix : nullptr;
            engine::vulkanAzgaarImpostorRequestBake(params);
        }
    }

    // Phase 0 (plans/proctree-impostors.md): put the per-LOD triangle counts of
    // one tree group (conifer: near / far / far2) on record, so the impostor
    // card can be compared against the far2 mesh it replaces.
    static void propsLogImpostorLodTris(void) {
        static const u32 lodSpecies[3] = {
            AZGAAR_PROP_CONIFER, AZGAAR_PROP_CONIFER_FAR, AZGAAR_PROP_CONIFER_FAR2};
        static const char* lodNames[3] = {"near", "far", "far2"};
        u64 total[3]    = {0, 0, 0};
        u64 variant0[3] = {0, 0, 0};
        u32 variantCount = 0;
        for (const engine::PropVariantRange& v : g_variantTable) {
            for (u32 r = 0; r < 3; r++) {
                if (v.species != lodSpecies[r]) continue;
                total[r] += v.indexCount / 3u;
                if (v.variant == 0) variant0[r] = v.indexCount / 3u;
                if (r == 0) variantCount++;
            }
        }
        utils::info("azgaarProps: impostor LOD tris (conifer variant 0): %s=%llu %s=%llu %s=%llu",
                    lodNames[0],
                    static_cast<unsigned long long>(variant0[0]),
                    lodNames[1],
                    static_cast<unsigned long long>(variant0[1]),
                    lodNames[2],
                    static_cast<unsigned long long>(variant0[2]));
        utils::info("azgaarProps: impostor LOD tris (conifer %u variants total): "
                    "%s=%llu %s=%llu %s=%llu",
                    variantCount,
                    lodNames[0],
                    static_cast<unsigned long long>(total[0]),
                    lodNames[1],
                    static_cast<unsigned long long>(total[1]),
                    lodNames[2],
                    static_cast<unsigned long long>(total[2]));
    }

    // ── Lifecycle ─────────────────────────────────────────────────────────────

    void azgaarPropsInit(const AzgaarWorld* world) {
        if (!world) return;
        azgaarPropsDestroy();  // idempotent
        propsCullMotionReset();
        // Landmarks are registered during world load, before props init.  The
        // cleanup above owns their collision bodies, so rebuild the index from
        // the still-live global render set.
        propsBridgeCollidersBuild(g_landmarkSet.source ? g_landmarkSet.source->instances.data() : nullptr,
                                  g_landmarkSet.instanceCount);

        g_world         = world;
        g_propsDebug    = getenv("ENGINE_AZGAAR_PROPS_DEBUG") != nullptr;
        g_propsDisabled = getenv("ENGINE_AZGAAR_PROPS_DISABLED") != nullptr;
        g_economicEnabled = getenv("ENGINE_AZGAAR_ECONOMIC_DISABLED") == nullptr;
        g_snowEnabled = getenv("ENGINE_AZGAAR_SNOW_DISABLED") == nullptr;

        // Map seed for deterministic scatter (FNV-1a of the map name, same as the
        // heightmap detail seed).
        u32 h = 2166136261u;
        for (const char* p = world->mapName; *p; p++) {
            h ^= static_cast<u32>(static_cast<unsigned char>(*p));
            h *= 16777619u;
        }
        // The seed is derived from the map only, so every load places the same
        // props at the same world positions (eviction + regeneration stays
        // deterministic too).  ENGINE_PROCTREE_SEED overrides it for tests.
        u32 loadSeed = 0;
        if (const char* fixed = getenv("ENGINE_PROCTREE_SEED"); fixed && *fixed)
            loadSeed = static_cast<u32>(strtoul(fixed, nullptr, 0));
        g_mapSeed = h ^ loadSeed;
        if (g_mapSeed == 0) g_mapSeed = 1;
        g_ruralSeed = azgaarWorldRuralSeed(world);
        // Generated variants are cached in cache/trees/, so their seeds must not
        // depend on the per-load seed: the shapes stay the same on every load and
        // the cache can be reused.
        g_treeSeedBase = h;
        if (g_treeSeedBase == 0) g_treeSeedBase = 1;

        g_treeVariantLimit = 8;
        if (const char* count = getenv("ENGINE_PROCTREE_VARIANTS"); count && *count) {
            const u32 requested = static_cast<u32>(strtoul(count, nullptr, 0));
            if (requested > 0) g_treeVariantLimit = requested < kTreeVariants ? requested : kTreeVariants;
        }
        utils::info("azgaarProps: map seed=0x%08x, proctree variants=%u",
                    g_mapSeed,
                    g_treeVariantLimit);

        precomputeBiomeSpecies(world, g_biomeSpecies, AZGAAR_PROPS_MAX_BIOMES);
        // The 80 m bucket is larger than roadNear's 20 m maximum radius, so its
        // existing 3x3 neighborhood remains conservative.
        roadHashBuild(&g_roadHash, world, 80.0f);
        vegetationMaskBuild(world);
        engine::vulkanGrassSetClearMask(g_vegetationClearMask.data(),
                                        g_vegetationMaskW, g_vegetationMaskH,
                                        g_vegetationMaskMinX, g_vegetationMaskMinZ,
                                        g_vegetationMaskMaxX, g_vegetationMaskMaxZ);

        // Build the merged species-mesh buffer + variant table, push to the engine pass.
        std::vector<engine::PropsVertex> verts;
        std::vector<u32> idx;
        u32 vCount = 0, vCap = 0, iCount = 0, iCap = 0, variantCount = 0;
        g_variantTable.clear();
        buildAllMeshes(g_variantTable, variantCount, vCount, vCap, iCount, iCap, verts, idx);
        {
            u32 base = 0;
            for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
                g_variantBase[s] = base;
                base += g_variantCount[s];
            }
        }
        engine::vulkanAzgaarPropsSetMeshes(verts.data(), vCount, vCap, idx.data(), iCount, iCap);
        engine::vulkanAzgaarPropsSetVariants(g_variantTable.data(), variantCount);
        propsEconomicBuild(world);

        // Impostor atlases (plans/proctree-impostors.md Phase 4): build the
        // per-variant table the lazy request scan maps tile ranges through.
        // Nothing is baked here: atlases are requested for the variants that
        // occur near the camera (nearest first, frame-budgeted by the impostor
        // pass).  Until a row's atlases are ready the far2 mesh tier keeps its
        // old visibility (no pop, no vanishing trees).
        propsReadImpostorConfig();
        g_impostorVariants.clear();
        for (u32 sp = 0; sp < AZGAAR_PROP_COUNT; sp++) {
            g_impostorSeenMask[sp] = 0;
            for (u32 v = 0; v < kImpostorVariantSlots; v++) g_impostorVariantLookup[sp][v] = -1;
        }
        if (g_impostorsEnabled) {
            propsLogImpostorLodTris();
            for (u32 sp = 0; sp < AZGAAR_PROP_COUNT; sp++) {
                const u32 atlasSp = propsImpostorAtlasSpecies(sp);
                if (atlasSp == NO_IMPOSTOR_SPECIES) continue;
                u32 groupIndex = 0, lod = 0;
                const u32 lodSource = atlasSp == AZGAAR_PROP_CONIFER_SNOW
                                          ? AZGAAR_PROP_CONIFER
                                          : atlasSp;
                propSpeciesLod(lodSource, &groupIndex, &lod);
                const u32 count = g_variantCount[sp];
                for (u32 v = 0; v < count && v < kImpostorVariantSlots; v++) {
                    i32 def = -1;
                    for (u32 d = 0; d < g_impostorVariants.size(); d++) {
                        if (g_impostorVariants[d].atlasSp == atlasSp &&
                            g_impostorVariants[d].variant == v) {
                            def = static_cast<i32>(d);
                            break;
                        }
                    }
                    if (def < 0) {
                        ImpostorVariantDef vd = {};
                        vd.atlasSp = atlasSp;
                        vd.variant = v;
                        vd.seed    = propVariantSeed(groupIndex, v);
                        // Bake source: the near-only experiment replaces the
                        // near mesh at the card switch, so its atlas is baked
                        // from the near LOD row.  Otherwise bake from the
                        // group's lowest LOD row (far2 for the multi-LOD trees)
                        // so the card matches the far tier visible up to the
                        // 800 m switch.  Single-LOD groups bake from themselves.
                        const PropSpeciesGroup& group = kSpeciesGroups[groupIndex];
                        u32 bakeSp = propsNearOnlyCards() ? group.species[0]
                                                          : group.species[group.lodCount - 1u];
                        if (atlasSp == AZGAAR_PROP_CONIFER_SNOW) {
                            bakeSp = propsNearOnlyCards() ? AZGAAR_PROP_CONIFER_SNOW
                                                          : AZGAAR_PROP_CONIFER_SNOW_FAR2;
                        }
                        if (bakeSp >= AZGAAR_PROP_COUNT || v >= g_variantCount[bakeSp]) {
                            bakeSp = atlasSp;
                        }
                        vd.bakeSp = bakeSp;
                        g_impostorVariants.push_back(vd);
                        def = static_cast<i32>(g_impostorVariants.size()) - 1;
                    }
                    g_impostorVariantLookup[sp][v] = def;
                }
            }
            utils::info("azgaarProps: impostor atlases lazy (%u variants, %ux%u @ %upx, %s, %s, parallax %u%s)",
                        static_cast<u32>(g_impostorVariants.size()),
                        g_impostorGrid,
                        g_impostorGrid,
                        g_impostorTile,
                        g_impostorDebugUncompressed ? "RGBA8 debug" : "BC",
                        g_impostorBlend ? "blend" : "nearest",
                        g_impostorParallaxSteps,
                        g_impostorDumpPrefix[0] ? ", dump to /tmp2" : "");
            if (propsNearOnlyCards()) {
                utils::info("azgaarProps: impostor near-only mode: near mesh < %.0f m, "
                            "cards %.0f..%.0f m (far/far2 mesh tiers dropped, atlas baked "
                            "from the near LOD row)",
                            static_cast<double>(g_impostorNearOnlyM),
                            static_cast<double>(g_impostorNearOnlyM),
                            static_cast<double>(kImpostorTreeCullDist));
            }
        }

        // Give the pass' per-tile frustum cull a Y range that covers this world's
        // terrain (its default [-20, 40] m wrongly culls whole tiles whenever the
        // bottom frustum plane drops between the box top and highland ground).
        float tileYMin = azgaarSeaLevelMeters(world) - 20.0f;
        float tileYMax = fmaxf(40.0f, world->maxLandHeightM + 64.0f);
        engine::vulkanAzgaarPropsSetTileYBounds(tileYMin, tileYMax);

        // Reuse the pool from a previous world: azgaarPropsDestroy() must not
        // destroy it (thpool's keepalive flag is process-wide — destroying any
        // pool kills the workers of every pool, see azgaarPropsDestroy).
        if (!g_pool) g_pool = utils::threadPoolInit(3);
        g_initialized = true;
        utils::info("azgaarProps: variant table built: %u rows", variantCount);
        if (g_propsDebug) {
            utils::info(
                "azgaarProps: %u species, %u verts / %u idx; road hash %u pts; seed=0x%08x%s",
                AZGAAR_PROP_COUNT,
                vCount,
                iCount,
                g_roadHash.pointCount,
                g_mapSeed,
                g_propsDisabled ? " (DISABLED)" : "");
        }
    }

    void azgaarPropsUpdate(void) {
        if (!g_initialized || !g_world) return;
        static int hitchOn = -1;
        if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != nullptr;
        u32 enqNew = 0;
        propsPushWind(g_world);
        propsPollImpostorAtlases();
        propsColliderDrainPending();

        engine::HeightmapTerrain* ht = engine::heightmapTerrainGetActive();
        if (!ht || !ht->initialized) return;

        u32 cap = ht->windowSize * ht->windowSize + 4u;
        std::vector<engine::HeightmapTileView> views(cap);
        u32 n = heightmapTerrainSnapshotTiles(ht, views.data(), cap);

        // Get the camera position plus the frustum / rotation captured for the
        // scatter-time cull.
        float camPos[3]    = {0.0f, 0.0f, 0.0f};
        float planes[6][4] = {};
        float camYaw = 0.0f, camPitch = 0.0f;
        bool havePlanes           = false;
        bool haveCamPos           = false;
        engine::Entity* camEntity = engine::cameraGetEntity();
        if (camEntity) {
            engine::Transform* t = getComponent(camEntity->scene, engine::Transform, camEntity->id);
            if (t) {
                memcpy(camPos, t->pos, sizeof(camPos));
                haveCamPos = true;
            }
            engine::Camera* cam = getComponent(camEntity->scene, engine::Camera, camEntity->id);
            if (cam) {
                for (int i = 0; i < 6; i++) {
                    for (int c = 0; c < 4; c++) planes[i][c] = cam->cameraUbo.frustumPlanes[i][c];
                }
                camYaw     = cam->yaw;
                camPitch   = cam->pitch;
                havePlanes = true;
            }
        }

        PropsCullMotion cullMotion = {PROPS_CULL_MOVE, PROPS_CULL_GLOBAL_MOVE,
                                      PROPS_CULL_MARGIN, PROPS_CULL_GLOBAL_MOVE};
        if (haveCamPos) cullMotion = propsCullMotionForCamera(camPos);

        for (u32 i = 0; i < n; i++) {
            engine::HeightmapTileView* v = &views[i];
            if (!g_propsDisabled) {
                // Enqueue scatter for READY tiles not yet built / building for this stamp.
                PropsTileState* tile = nullptr;
                utils::threadLock(&g_stateLock);
                for (u32 k = 0; k < g_tiles.size(); k++) {
                    if (g_tiles[k].inUse && g_tiles[k].tileX == v->tileX &&
                        g_tiles[k].tileZ == v->tileZ) {
                        tile = &g_tiles[k];
                        break;
                    }
                }
                // Tile scatter is deterministic, so it only rebuilds for a new
                // terrain tile stamp, never because the camera moved.
                bool needsBuild = (!tile || tile->readyStamp != v->readyStamp || !tile->inUse);
                const bool deferBuild = tile && tile->readyStamp != v->readyStamp &&
                                        (tile->building || tile->culling);
                utils::threadUnlock(&g_stateLock);
                if (deferBuild) continue;
                if (needsBuild) {
                    utils::threadLock(&g_stateLock);
                    // Re-check + claim the tile (avoid double-claim by the poll).
                    bool claimed = false;
                    for (u32 k = 0; k < g_tiles.size(); k++) {
                        if (g_tiles[k].inUse && g_tiles[k].tileX == v->tileX &&
                            g_tiles[k].tileZ == v->tileZ &&
                            g_tiles[k].readyStamp == v->readyStamp && !g_tiles[k].building) {
                            g_tiles[k].building = true;
                            claimed             = true;
                            break;
                        }
                    }
                    if (!claimed) {
                        PropsTileState ns = {.tileX      = v->tileX,
                                             .tileZ      = v->tileZ,
                                             .readyStamp = v->readyStamp,
                                             .inUse      = true,
                                             .building   = true};
                        g_tiles.push_back(ns);
                        claimed = true;
                    }
                    utils::threadUnlock(&g_stateLock);
                    if (claimed && g_pool) {
                        ScatterJob* job   = new ScatterJob{};
                        job->tileX        = v->tileX;
                        job->tileZ        = v->tileZ;
                        job->readyStamp = v->readyStamp;
                        job->moveMargin = cullMotion.tileMove;
                        job->capMargin  = cullMotion.tileCapMargin;
                        memcpy(job->camPos, camPos, sizeof(camPos));
                        memcpy(job->planes, planes, sizeof(planes));
                        job->yaw        = camYaw;
                        job->pitch      = camPitch;
                        job->havePlanes = havePlanes;
                        job->planesCurrent = havePlanes && engine::cameraIsCurrent();
                        utils::threadPoolAddWork(g_pool, propsScatterJob, job);
                        enqNew++;
                    }
                }
            }
        }

        if (hitchOn && enqNew > 0) {
            utils::info("HITCH: scatter enqueue %u jobs", static_cast<unsigned>(enqNew));
        }

        // Drop CPU state for tiles that left the window (their GPU buffer is
        // cleared by the engine pass' ClearAll on world teardown; here we just
        // free the CPU arrays so a 25-tile window doesn't retain evicted data).
        utils::threadLock(&g_stateLock);
        for (i32 i = static_cast<i32>(static_cast<i32>(g_tiles.size())) - 1; i >= 0; i--) {
            PropsTileState* t = &g_tiles[i];
            if (!t->inUse) continue;
            bool resident = false;
            for (u32 k = 0; k < n; k++) {
                if (views[k].tileX == t->tileX && views[k].tileZ == t->tileZ) {
                    resident = true;
                    break;
                }
            }
            if (!resident && !t->building && !t->culling) {
                i32 dropX = t->tileX, dropZ = t->tileZ;
                propsTileDrop(t);
                g_tiles.erase(g_tiles.begin() + static_cast<u32>(i));
                // Free the engine pass' GPU instance buffer for the evicted tile so
                // flying across many tiles doesn't accumulate GPU memory.
                engine::vulkanAzgaarPropsClearTile(dropX, dropZ);
            }
        }
        utils::threadUnlock(&g_stateLock);

        // Per-instance culling (dirty-checked): compact the full tile / global
        // sets to what the current camera can see and re-upload.
        if (!g_propsDisabled) {
            propsCullUpdate(ht, views.data(), n, cullMotion);
        }

        // Lazy impostor atlas requests (Phase 4): rescan when the camera moved
        // more than kImpostorRequestIntervalM or every 10 frames, so freshly
        // scattered tiles trigger their variants too.
        if (g_impostorsEnabled) {
            static float lastCam[3]    = {1.0e30f, 1.0e30f, 1.0e30f};
            static u32 framesSinceScan = 0;
            framesSinceScan++;
            const float mdx = camPos[0] - lastCam[0];
            const float mdy = camPos[1] - lastCam[1];
            const float mdz = camPos[2] - lastCam[2];
            const float moveSq = mdx * mdx + mdy * mdy + mdz * mdz;
            if (framesSinceScan >= 10 ||
                moveSq > kImpostorRequestIntervalM * kImpostorRequestIntervalM) {
                propsRequestImpostorAtlases(camPos);
                memcpy(lastCam, camPos, sizeof(lastCam));
                framesSinceScan = 0;
            }
        }

        // Stream solid-prop collider bodies around the player (main thread,
        // frame-budgeted).  Runs after the scatter/cull hand-over so freshly
        // built tiles are eligible.
        propsColliderSync();
    }

    void azgaarPropsDestroy(void) {
        g_variantTable.clear();
        g_variantColliderRadius.clear();
        if (g_pool) {
            utils::threadPoolWait(g_pool);
        }
        utils::threadLock(&g_ruralCacheLock);
        g_ruralSiteCache.clear();
        g_economicSites.clear();
        g_economicSiteByCell.clear();
        utils::threadUnlock(&g_ruralCacheLock);
        utils::threadLock(&g_stateLock);
        propsBridgeCollidersClear();
        g_globalSet.cullCamValid = false;
        g_landmarkSet.cullCamValid = false;
        g_globalSet.needsCull = true;
        g_landmarkSet.needsCull = true;
        g_globalSet.culling = false;
        g_landmarkSet.culling = false;
        g_globalSet.cullActiveId = 0;
        g_landmarkSet.cullActiveId = 0;
        for (u32 i = 0; i < g_tiles.size(); i++) {
            if (g_tiles[i].inUse || !g_tiles[i].colliderBodies.empty()) {
                propsTileDrop(&g_tiles[i]);
            }
        }
        utils::threadUnlock(&g_stateLock);
        propsColliderDrainPending();

        // The whole-map global sets (settlement buildings / landmarks) are NOT
        // cleared here: they are registered by AzgaarSettlements/AzgaarLandmarks
        // during world load — BEFORE this function first runs (azgaarPropsInit is
        // called from the streaming system' added, i.e. at gameplay start).  Their
        // lifetime is owned by those modules: loadingAzgaarReleaseWorld calls
        // azgaarSettlementsClear/azgaarLandmarksClear, which push the GPU clears.
        // (Clearing them here wiped the load-time uploads right after gameplay
        // started, so no houses or landmarks ever rendered.)
        g_roadHash = RoadHash{};
        g_vegetationClearMask = {};
        g_vegetationMaskW = g_vegetationMaskH = 0u;
        engine::vulkanGrassSetClearMask(nullptr, 0u, 0u, 0.0f, 0.0f, 1.0f, 1.0f);

        engine::vulkanAzgaarPropsClearAll();
        engine::vulkanAzgaarPropsSetMeshes(nullptr, 0, 0, nullptr, 0, 0);
        engine::vulkanAzgaarPropsSetVariants(nullptr, 0);
        engine::VulkanAzgaarPropsData off = {
            .wind    = {0, 0, 0, 0},
            .density = {0, 0, 0, 0},
            .lod     = {PROPS_LOD_SWITCH, PROPS_LOD_FAR2_SWITCH, PROPS_LOD_FADE, 0.0f},
            .playerPos = {1.0e9f, 1.0e9f, 1.0e9f, 0.0f}};
        engine::vulkanResourceSetAzgaarPropsData(&off);
        for (u32 sp = 0; sp < AZGAAR_PROP_COUNT; sp++) {
            g_impostorReady[sp].store(false, std::memory_order_relaxed);
            g_impostorAtlasMask[sp].store(0, std::memory_order_relaxed);
        }
        g_impostorCullDirty = false;
        g_impostorVariants.clear();
        for (u32 sp = 0; sp < AZGAAR_PROP_COUNT; sp++) {
            g_impostorSeenMask[sp] = 0;
            for (u32 v = 0; v < kImpostorVariantSlots; v++) g_impostorVariantLookup[sp][v] = -1;
        }

        g_variantSphereC.clear();
        g_variantSphereR.clear();
        g_variantSphereRows = 0;
        memset(g_runtimeTextured, 0, sizeof(g_runtimeTextured));

        propsCullMotionReset();
        g_world       = nullptr;
        g_initialized = false;
    }

}  // namespace game
