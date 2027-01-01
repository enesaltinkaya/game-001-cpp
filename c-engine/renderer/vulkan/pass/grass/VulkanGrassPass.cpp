#include "renderer/vulkan/pass/grass/VulkanGrassPass.h"

#include "ecs/system/camera/CameraComponent.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/heightmap/HeightmapTerrain.h"
#include "events/Events.h"
#include "renderer/Renderer.h"
#include "renderer/vulkan/Vulkan.h"
#include "renderer/vulkan/command/VulkanCommand.h"
#include "renderer/vulkan/pass/heightmap_terrain/VulkanHeightmapTerrainPass.h"
#include "renderer/vulkan/pipeline/VulkanPipe.h"
#include "renderer/vulkan/resources/VulkanBuffer.h"
#include "renderer/vulkan/resources/VulkanImage.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "Utils.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <utility>

namespace engine {

// ── Layout shared with shaders/includes/grass.shader ──────────────────────

#define GRASS_BAND_COUNT   7
#define GRASS_MAX_TUFTS    265216u
#define GRASS_TUFT_BYTES   96
#define GRASS_MAX_SEGMENTS 8
#define GRASS_MAX_TILES    32
#define GRASS_STAT_STAGES  8
#define GRASS_MB           (1024.0 * 1024.0)

// 7 indexed indirect commands (20 B) + 7 counters (28 B) + 7 x 8 stats (224 B)
// = 392 B, rounded up to a clean 448 B (also what vkCmdFillBuffer clears).  The
// offsets must match the shader's GrassIndirectRef (std430, all-scalar members
// pack exactly): commands at 0, counters at 140, stats at 168.
#define GRASS_INDIRECT_BYTES     448
#define GRASS_STATS_DATA_OFFSET  (GRASS_BAND_COUNT * (i32)sizeof(VkDrawIndexedIndirectCommand))
#define GRASS_STATS_DATA_BYTES   (GRASS_BAND_COUNT * 4 + GRASS_BAND_COUNT * GRASS_STAT_STAGES * 4)

#define GRASS_BAND_FADE      0.30f
#define GRASS_BAND_FADE_MAX  6.0f
#define GRASS_RANGE_SCALE    2.0f
#define GRASS_DEBUG_MAX      7

// 24 B/band: recordOffset/blades/segments are packed into one word so seven
// bands fit the 256 B push-constant budget (8 B tufts + 7*24 B + 80 B params).
// Bit layout must match shader GrassBand helpers in includes/grass.shader.
typedef struct GrassBandPc {
    u32   packed;      // bits 0..19 recordOffset, 20..22 blades-1, 23..25 segments-1
    float widthScale;
    float inner;
    float outer;
    float innerFade;
    float outerFade;
} GrassBandPc;
static_assert(sizeof(GrassBandPc) == 24, "GrassBandPc must keep the shader GrassBand layout");

#define GRASS_BAND_RECORD_MASK 0xFFFFFu
static inline u32 grassBandPack(u32 recordOffset, u32 blades, u32 segments) {
    return (recordOffset & GRASS_BAND_RECORD_MASK) | (((blades - 1u) & 0x7u) << 20) |
           (((segments - 1u) & 0x7u) << 23);
}

typedef struct GrassDrawPush {
    u64          tufts;
    GrassBandPc  bands[GRASS_BAND_COUNT];
    u32          bandCount;
    u32          debugMode;
    float        windMul;
    float        windTimeOverride;
    float        depthBiasMax;
    float        depthBiasScale;
    float        floorMinPx;
    float        floorMaxMul;
    float        floorFarPx;
    float        tCurve;
    float        fieldCenterX;
    float        fieldCenterZ;
    float        lodShape;
    float        specNormalBlend;
    float        tipPow;
    float        seamRamp;
    float        tipStart;
    float        tipAsym;
    float        bendArc;
    float        bendDrop;
} GrassDrawPush;
static_assert(sizeof(GrassDrawPush) <= 256, "GrassDrawPush must fit the 256 byte push budget");

typedef struct GrassGenPush {
    u64   tufts;
    u64   indirect;
    u64   tileTable;
    u32   band;
    u32   bladesPerTuft;
    u32   segments;
    u32   gridCells;
    u32   recordOffset;
    u32   capacity;
    float cell;
    float inner;
    float outer;
    float width;
    float height;
    float heightVar;
    float bendBase;
    float bendVar;
    float density;
    float seed;
    float jitterMul;
    float sink;
    float tintStrength;
    float albedoGain;
    float coverageBias;
    float coverageOffset;
    float coverageGain;
    float fieldOuter;
    float centerX;
    float centerZ;
    float innerFade;
    float outerFade;
    float clumpSize;
    float clumpHeight;
    float clumpPull;
    float clumpFacing;
    float clumpRadial;
    float clumpColor;
    float clumpDensity;
    float nestCell;
    i32   nestLevel;
    float seamFade;
    float prevCenterX;
    float prevCenterZ;
    float flipWatch;
    u32   clearMaskIndex;
    float clearMaskMinX;
    float clearMaskMinZ;
    float clearMaskSizeX;
    float clearMaskSizeZ;
    u32   riverMaskIndex;
    float riverMaskMinX;
    float riverMaskMinZ;
    float riverMaskSizeX;
    float riverMaskSizeZ;
} GrassGenPush;
static_assert(sizeof(GrassGenPush) <= 256, "GrassGenPush must fit the 256 byte push budget");

// Matches engine::HeightmapGpuTileInfo and the shader's GrassTile.
typedef struct GrassTileGpu {
    u32   heightIndex;
    float originX;
    float originZ;
    float sizeMeters;
} GrassTileGpu;

typedef struct GrassTileTableGpu {
    u32          count;
    u32          pad0;
    u32          pad1;
    u32          pad2;
    GrassTileGpu tiles[GRASS_MAX_TILES];
} GrassTileTableGpu;
static_assert(sizeof(GrassTileTableGpu) == 16 + 16 * GRASS_MAX_TILES,
              "GrassTileTableGpu must keep the shader layout");
static_assert(GRASS_STATS_DATA_OFFSET + GRASS_STATS_DATA_BYTES <= GRASS_INDIRECT_BYTES,
              "grass indirect buffer must hold commands, counters and stats");
static_assert(sizeof(VkDrawIndexedIndirectCommand) == 20,
              "shader GrassDrawIndexedCommand layout assumes a 20 byte indexed indirect command");
static_assert(GRASS_STATS_DATA_BYTES == (i32)(GRASS_BAND_COUNT * 4 +
                                              GRASS_BAND_COUNT * GRASS_STAT_STAGES * 4),
              "grass stats mirror must match the shader layout");

typedef struct GrassStatsData {
    u32 counters[GRASS_BAND_COUNT];
    u32 stats[GRASS_BAND_COUNT * GRASS_STAT_STAGES];
} GrassStatsData;

// ── Band table ────────────────────────────────────────────────────────────
// inner/outer metres, cell metres, blade width metres, height scale, blades per
// tuft, ribbon segments, tuft capacity, offset into the tuft buffer.

typedef struct GrassBandCfg {
    float inner;
    float outer;
    float cell;
    float width;
    float heightScale;
    u32   blades;
    u32   segments;
    u32   capacity;
    u32   recordOffset;
} GrassBandCfg;

static const GrassBandCfg bandUnit[GRASS_BAND_COUNT] = {
    {0.0f, 8.0f, 0.10f, 0.017f, 1.00f, 4u, 3u, 30720u, 0u},
    {8.0f, 16.0f, 0.20f, 0.030f, 1.05f, 4u, 3u, 28672u, 30720u},
    {16.0f, 32.0f, 0.40f, 0.044f, 1.10f, 4u, 2u, 41984u, 59392u},
    {32.0f, 64.0f, 0.80f, 0.062f, 1.15f, 4u, 2u, 49152u, 101376u},
    {64.0f, 128.0f, 1.60f, 0.118f, 1.20f, 4u, 2u, 49152u, 150528u},
    {128.0f, 256.0f, 3.20f, 0.200f, 2.20f, 8u, 1u, 32768u, 199680u},
    {256.0f, 512.0f, 6.40f, 0.320f, 2.60f, 12u, 1u, 32768u, 232448u},
};

static GrassBandCfg bandCfg[GRASS_BAND_COUNT];
static const float bandUnitWidth[GRASS_BAND_COUNT] = {1.0f, 1.05f, 1.20f, 1.45f, 1.55f, 1.70f, 1.80f};
static const float bandFadeDefault[GRASS_BAND_COUNT] = {
    0.50f, GRASS_BAND_FADE, GRASS_BAND_FADE, GRASS_BAND_FADE,
    GRASS_BAND_FADE, GRASS_BAND_FADE, GRASS_BAND_FADE,
};
static float bandFadeFactor[GRASS_BAND_COUNT];
static float bandInnerFade[GRASS_BAND_COUNT];
static float bandOuterFade[GRASS_BAND_COUNT];

// ── State ─────────────────────────────────────────────────────────────────

VulkanGrassPass vulkanGrassPass;

VulkanGrassPass::VulkanGrassPass() : System("grass") {}

static VulkanPipe scenePipe;
static VulkanPipe depthPipe;
static VulkanPipe generatePipe;

static VulkanBuffer tuftBuffer[FRAMES_IN_FLIGHT];
static VulkanBuffer indirectBuffer[FRAMES_IN_FLIGHT];
static VulkanBuffer tileTableBuffer[FRAMES_IN_FLIGHT];
static VulkanBuffer statsStaging[FRAMES_IN_FLIGHT];
static VulkanBuffer bladeIbo;

static VulkanImage clearMaskImage;
static u32 clearMaskIndex = 0xFFFFFFFFu;
static float clearMaskMinX;
static float clearMaskMinZ;
static float clearMaskSizeX;
static float clearMaskSizeZ;

static void clearMaskDestroy(void) {
    if (clearMaskImage.img) {
        vulkanDestroyImage(&clearMaskImage, VK_NULL_HANDLE);
        clearMaskImage = VulkanImage{};
    }
    clearMaskIndex = 0xFFFFFFFFu;
}

struct PendingRiverMaskUpload {
    VulkanImage image = {};
    VulkanCommand* cmd = nullptr;
    u32 width = 0;
    u32 height = 0;
    float minX = 0.0f;
    float minZ = 0.0f;
    float maxX = 0.0f;
    float maxZ = 0.0f;
};

static VulkanImage riverMaskImage;
static u32 riverMaskIndex = 0xFFFFFFFFu;
static float riverMaskMinX;
static float riverMaskMinZ;
static float riverMaskSizeX;
static float riverMaskSizeZ;

// A single pending upload keeps the queue bounded. Replacing it waits on the
// worker that produced the mask, never on the render/main thread.
static PendingRiverMaskUpload pendingRiverMaskUpload;
static utils::Thread riverMaskUploadLock = {.mutex = PTHREAD_MUTEX_INITIALIZER};

struct RetiredRiverMaskImage {
    VulkanImage image;
};
static std::vector<RetiredRiverMaskImage> retiredRiverMaskImages;

static void retireRiverMaskImage(VulkanImage* image) {
    if (!image->img) return;
    retiredRiverMaskImages.push_back(RetiredRiverMaskImage{std::move(*image)});
    *image = VulkanImage{};
}

static void retireRiverMaskImages(bool force) {
    if (force) {
        for (RetiredRiverMaskImage& retired : retiredRiverMaskImages) {
            vulkanDestroyImage(&retired.image, VK_NULL_HANDLE);
        }
        retiredRiverMaskImages.clear();
        return;
    }
    // The render loop does not fence per frame. Keep replaced images alive for
    // the same in-flight window used by the other render-pass resources.
    while (static_cast<i32>(retiredRiverMaskImages.size()) > FRAMES_IN_FLIGHT) {
        vulkanDestroyImage(&retiredRiverMaskImages.front().image, VK_NULL_HANDLE);
        retiredRiverMaskImages.erase(retiredRiverMaskImages.begin());
    }
}

static void finishPendingRiverMaskUpload(PendingRiverMaskUpload* upload) {
    if (upload->cmd) {
        vulkanTransientFinish(upload->cmd);
        upload->cmd = nullptr;
    }
    if (upload->image.img) {
        vulkanDestroyImage(&upload->image, VK_NULL_HANDLE);
        upload->image = VulkanImage{};
    }
}

static void riverMaskDestroy(bool force) {
    PendingRiverMaskUpload pending;
    utils::threadLock(&riverMaskUploadLock);
    pending = std::move(pendingRiverMaskUpload);
    pendingRiverMaskUpload = {};
    utils::threadUnlock(&riverMaskUploadLock);
    finishPendingRiverMaskUpload(&pending);

    retireRiverMaskImage(&riverMaskImage);
    riverMaskIndex = 0xFFFFFFFFu;
    riverMaskMinX = riverMaskMinZ = 0.0f;
    riverMaskSizeX = riverMaskSizeZ = 0.0f;
    retireRiverMaskImages(force);
    vulkanResourceSetRiverWetnessMask(0xFFFFFFFFu, 0.0f, 0.0f, 1.0f, 1.0f);
}

static GrassBandPc bands[GRASS_BAND_COUNT];
static u32 bandCount;
static u32 activeCfg[GRASS_BAND_COUNT];
static u32 activeFlight;

static float activeFieldCenter[2];
static float prevFieldCenter[2];
static float activeFieldOuter;
static bool  fieldCenterValid;
static bool  fieldCenterComputed;
static float fieldCenterAbs[2];

static bool resourcesReady;
static bool generatedFrame;
static bool loggedSetup;

static bool statsEnabled;
static i32  statsFrames;
static i32  statsStartFrame;
static i32  statsWindow;

static bool  grassDisabled;
static int   debugMode;
static float densityMul;
static float bladeHeight;
static float depthBiasMax;
static float depthBiasScale;
static float rangeMeters;
static float rangeScale;
static float coverageBias;
static float coverageOffset;
static float coverageGain;
static float tintStrength;
static float albedoGain;
static float windMul;
static float windTimeOverride;
static float bandFadeMax;
static float widthFloorPx;
static float widthFloorMaxMul;
static float widthFloorFarPx;
static float tCurve;
static float lodShape;
static float heightRangeMul;
static float unitSegments[GRASS_BAND_COUNT];
static float unitBlades[GRASS_BAND_COUNT];
static float unitHeightScale[GRASS_BAND_COUNT];
static float unitWidthScale[GRASS_BAND_COUNT];
static float unitCell[GRASS_BAND_COUNT];
static float grassNest;
static float nestBaseCell;
static i32   nestLevel[GRASS_BAND_COUNT];
static float seamFadeBand[GRASS_BAND_COUNT];
static float seamFadeOn;
static float centerDollyAmp;
static i32   centerDollyFrames;
static float clumpSize;
static float clumpHeight;
static float clumpPull;
static float clumpFacing;
static float clumpRadial;
static float clumpColor;
static float clumpDensity;
static float specNormalBlend;
static float tipPow;
static float seamRamp;
static float tipStart;
static float tipAsym;
static float bendArc;
static float bendDrop;
static float bendBase;
static float bendVar;

static double elapsedCPU;
static double elapsedGPU;

static void recreatePipelines(void);

// ── Small helpers ─────────────────────────────────────────────────────────

static float clamp01(float value) {
    if (value < 0.0f) return 0.0f;
    if (value > 1.0f) return 1.0f;
    return value;
}

static float envFloat(const char* name, float fallback) {
    const char* env = getenv(name);
    if (!env || !*env) return fallback;
    return (float)atof(env);
}

static void envFloatList(const char* name, float* out, int count) {
    const char* env = getenv(name);
    if (!env || !*env) return;

    for (int i = 0; i < count && *env; i++) {
        char*  end   = NULL;
        float  value = (float)strtod(env, &end);
        if (!end || end == env) break;
        out[i] = value;
        env    = end;
        while (*env == ',' || *env == ' ') env++;
    }
}

static Camera* grassCamera(void) {
    Entity* cameraEntity = cameraGetEntity();
    if (!cameraEntity) return NULL;
    return getComponent(cameraEntity->scene, Camera, cameraEntity->id);
}

static u64 tuftBytesPerFlight(void) {
    return (u64)GRASS_MAX_TUFTS * GRASS_TUFT_BYTES;
}

// ── Band setup ────────────────────────────────────────────────────────────

template <typename T>
static void formatBandList(char* out, size_t cap, const T* values, u32 count) {
    if (!out || cap == 0u) return;
    size_t pos = 0;
    out[0]     = '\0';
    for (u32 b = 0; b < count; b++) {
        int n = snprintf(out + pos, cap - pos, b ? "/%d" : "%d", (i32)values[b]);
        if (n <= 0 || (size_t)n >= cap - pos) break;
        pos += (size_t)n;
    }
}

static void scaleBands(void) {
    for (u32 b = 0; b < GRASS_BAND_COUNT; b++) {
        const GrassBandCfg* unit = &bandUnit[b];
        bandCfg[b]               = *unit;
        bandCfg[b].inner         = unit->inner * rangeScale;
        bandCfg[b].outer         = unit->outer * rangeScale;
        bandCfg[b].cell          = (unitCell[b] > 0.0f ? unitCell[b] : unit->cell) * rangeScale;
        bandCfg[b].width =
            unit->width * rangeScale * (unitWidthScale[b] > 0.0f ? unitWidthScale[b] : 1.0f);
        bandCfg[b].heightScale =
            (unitHeightScale[b] > 0.0f ? unitHeightScale[b] : unit->heightScale) * heightRangeMul;
        if (unitSegments[b] > 0.0f) bandCfg[b].segments = (u32)(unitSegments[b] + 0.5f);
        if (bandCfg[b].segments < 1u) bandCfg[b].segments = 1u;
        if (bandCfg[b].segments > GRASS_MAX_SEGMENTS) bandCfg[b].segments = GRASS_MAX_SEGMENTS;
        if (unitBlades[b] > 0.0f) bandCfg[b].blades = (u32)(unitBlades[b] + 0.5f);
        if (bandCfg[b].blades < 1u) bandCfg[b].blades = 1u;
    }

    // Nesting: band cells must be integer subdivisions of the base cell, or the
    // rings cannot share tuft positions and the field flickers while moving.
    nestBaseCell = bandCfg[0].cell;
    for (u32 b = 0; b < GRASS_BAND_COUNT; b++) nestLevel[b] = grassNest > 0.0f ? 0 : -1;
    if (grassNest > 0.0f) {
        for (u32 b = 1; b < GRASS_BAND_COUNT; b++) {
            float ratio   = bandCfg[b].cell / nestBaseCell;
            float level   = log2f(ratio);
            float rounded = roundf(level);
            if (fabsf(level - rounded) > 1e-3f || rounded < (float)nestLevel[b - 1]) {
                for (u32 r = 0; r < GRASS_BAND_COUNT; r++) nestLevel[r] = -1;
                break;
            }
            nestLevel[b] = (i32)rounded;
        }
    }
    if (nestLevel[0] >= 0) {
        for (u32 b = 1; b < GRASS_BAND_COUNT; b++) {
            if (bandCfg[b].blades > bandCfg[b - 1].blades) bandCfg[b].blades = bandCfg[b - 1].blades;
        }
    }

    for (u32 b = 0; b < GRASS_BAND_COUNT; b++) {
        seamFadeBand[b] = seamFadeOn > 0.0f && b + 1u < GRASS_BAND_COUNT && nestLevel[b] >= 0 &&
                                  nestLevel[b + 1] == nestLevel[b] + 1
                              ? 1.0f
                              : 0.0f;
    }

    bandFadeMax = GRASS_BAND_FADE_MAX * rangeScale;

    char nestBuf[96];
    char segBuf[96];
    char bladeBuf[96];
    formatBandList(nestBuf, sizeof(nestBuf), nestLevel, GRASS_BAND_COUNT);
    // bandCfg is an array of structs: format segments/blades manually.
    {
        size_t p = 0;
        for (u32 b = 0; b < GRASS_BAND_COUNT; b++) {
            int n = snprintf(segBuf + p, sizeof(segBuf) - p, b ? "/%d" : "%d",
                             (i32)bandCfg[b].segments);
            if (n <= 0 || (size_t)n >= sizeof(segBuf) - p) break;
            p += (size_t)n;
        }
        p = 0;
        for (u32 b = 0; b < GRASS_BAND_COUNT; b++) {
            int n = snprintf(bladeBuf + p, sizeof(bladeBuf) - p, b ? "/%d" : "%d",
                             (i32)bandCfg[b].blades);
            if (n <= 0 || (size_t)n >= sizeof(bladeBuf) - p) break;
            p += (size_t)n;
        }
    }
    utils::info("grass: nesting %s, base cell %.2f m, levels %s, seam fade %s",
                nestLevel[0] >= 0 ? "on" : "off",
                nestBaseCell,
                nestBuf,
                seamFadeOn > 0.0f ? "on" : "off");
    utils::info("grass: bands segments %s, blades %s, "
                "range scale %.2f, height mul %.2f, t curve %.2f, width floor %.2f px (far %.2f, "
                "max x%.2f), wind x%.2f",
                segBuf,
                bladeBuf,
                rangeScale,
                heightRangeMul,
                tCurve,
                widthFloorPx,
                widthFloorFarPx,
                widthFloorMaxMul,
                windMul);
    utils::info("grass: clump %.2f m (h %.2f pull %.2f facing %.2f radial %.2f colour %.2f density "
                "%.2f), bend base %.2f var %.2f arc %.2f drop %.2f, tip %.2f/%.2f/%.2f",
                clumpSize,
                clumpHeight,
                clumpPull,
                clumpFacing,
                clumpRadial,
                clumpColor,
                clumpDensity,
                bendBase,
                bendVar,
                bendArc,
                bendDrop,
                tipPow,
                tipStart,
                tipAsym);
}

static float bandOuterClamped(const GrassBandCfg* cfg) {
    return cfg->outer > rangeMeters ? rangeMeters : cfg->outer;
}

static float fieldOuterRadius(void) {
    if (!bandCount) return 0.0f;

    float outer = bandCfg[bandCount - 1].outer;
    return outer > rangeMeters ? rangeMeters : outer;
}

static void setupBands(void) {
    bandCount = 0;

    for (u32 b = 0; b < GRASS_BAND_COUNT; b++) {
        const GrassBandCfg* cfg = &bandCfg[b];
        if (cfg->inner >= rangeMeters) break;

        bands[bandCount] = GrassBandPc{.packed     = grassBandPack(cfg->recordOffset,
                                                                   cfg->blades,
                                                                   cfg->segments),
                                       .widthScale = 1.0f,
                                       .inner         = cfg->inner,
                                       .outer         = bandOuterClamped(cfg),
                                       .innerFade     = 0.0f,
                                       .outerFade     = 0.0f};
        bandCount++;
        activeCfg[bandCount - 1u] = b;
    }

    float fieldOuter = fieldOuterRadius();
    for (u32 b = 0; b < bandCount; b++) {
        bandOuterFade[b] = bands[b].outer >= fieldOuter - 0.001f
                             ? 0.0f
                             : fminf(bands[b].outer * bandFadeFactor[b], bandFadeMax);
    }
    for (u32 b = 0; b < bandCount; b++) {
        bandInnerFade[b]  = b > 0 ? bandOuterFade[b - 1] : 0.0f;
        bands[b].innerFade = bandInnerFade[b];
        bands[b].outerFade = bandOuterFade[b];
    }
    // Width ratio to the next (coarser) band, so the LOD cross-fade can grow a
    // blade's width as it hands over to the sparser ring.
    for (u32 i = 0; i + 1u < bandCount; i++) {
        bands[i].widthScale = bandCfg[activeCfg[i + 1u]].width / bandCfg[activeCfg[i]].width;
    }
    if (bandCount > 0u) bands[bandCount - 1u].widthScale = 1.0f;

    char fadeBuf[128];
    size_t fadePos = 0;
    fadeBuf[0] = '\0';
    for (u32 b = 0; b < bandCount; b++) {
        int n = snprintf(fadeBuf + fadePos, sizeof(fadeBuf) - fadePos, b ? "/%.1f" : "%.1f",
                         (double)bandOuterFade[b]);
        if (n <= 0 || (size_t)n >= sizeof(fadeBuf) - fadePos) break;
        fadePos += (size_t)n;
    }
    utils::info("grass: %d bands, field outer %.1f m, fades %s m",
                (i32)bandCount,
                fieldOuter,
                fadeBuf);
}

// ── Resources ─────────────────────────────────────────────────────────────

// Shared unit blade ladder: quad q references rings q and q+1, so the first
// 6 * segments indices are a valid index range for any segment count.
static bool bladeIboEnsure(void) {
    if (bladeIbo.buf) return true;

    const u32 idxCount = 6u * GRASS_MAX_SEGMENTS;
    std::vector<u32> idx(idxCount);
    for (u32 q = 0; q < (u32)GRASS_MAX_SEGMENTS; q++) {
        u32 a = 2u * q, b = 2u * q + 1u, c = 2u * q + 2u, d = 2u * q + 3u;
        idx[q * 6u + 0u] = a;
        idx[q * 6u + 1u] = b;
        idx[q * 6u + 2u] = c;
        idx[q * 6u + 3u] = b;
        idx[q * 6u + 4u] = d;
        idx[q * 6u + 5u] = c;
    }

    bladeIbo = vulkanCreateGpuBuffer("grass_blade_ibo",
                                     (u64)idxCount * sizeof(u32),
                                     VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                         VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                         VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    if (!bladeIbo.buf) {
        utils::warn("grass: blade IBO creation failed");
        return false;
    }
    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanCopy(.cmd         = cmd,
               .source.data = idx.data(),
               .target.buf  = &bladeIbo,
               .size        = (u32)(idxCount * sizeof(u32)));
    vulkanTransientEnd(cmd, 1);
    return true;
}

static void createResources(void) {
    if (resourcesReady) return;
    if (!bladeIboEnsure()) return;

    for (i32 f = 0; f < FRAMES_IN_FLIGHT; f++) {
        tuftBuffer[f] = vulkanCreateGpuBuffer("grass tufts",
                                              tuftBytesPerFlight(),
                                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        indirectBuffer[f] = vulkanCreateGpuBuffer("grass indirect",
                                                  GRASS_INDIRECT_BYTES,
                                                  VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                                                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                                      VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        // Host-visible + coherent: rewritten from the CPU every frame (the
        // streaming tile window changes as the camera moves).
        tileTableBuffer[f] = vulkanCreateCpuBuffer("grass tiles",
                                                   sizeof(GrassTileTableGpu),
                                                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (statsEnabled) {
            statsStaging[f] = vulkanCreateReadbackBuffer("grass stats", sizeof(GrassStatsData), 0);
        }
    }

    resourcesReady = true;
    utils::info("grass: %d tuft slots x %d B (%.1f MB/flight), footprint %.1f MB x%d flights",
                (i32)GRASS_MAX_TUFTS,
                (i32)GRASS_TUFT_BYTES,
                (double)tuftBytesPerFlight() / GRASS_MB,
                ((double)tuftBytesPerFlight() + (double)GRASS_INDIRECT_BYTES * FRAMES_IN_FLIGHT) /
                    GRASS_MB,
                (i32)FRAMES_IN_FLIGHT);
}

static void destroyResources(void) {
    for (i32 f = 0; f < FRAMES_IN_FLIGHT; f++) {
        if (tuftBuffer[f].buf) vulkanDestroyBuffer(&tuftBuffer[f], VK_NULL_HANDLE);
        if (indirectBuffer[f].buf) vulkanDestroyBuffer(&indirectBuffer[f], VK_NULL_HANDLE);
        if (tileTableBuffer[f].buf) vulkanDestroyBuffer(&tileTableBuffer[f], VK_NULL_HANDLE);
        if (statsStaging[f].buf) vulkanDestroyBuffer(&statsStaging[f], VK_NULL_HANDLE);
    }
    if (bladeIbo.buf) vulkanDestroyBuffer(&bladeIbo, VK_NULL_HANDLE);
    clearMaskDestroy();
    riverMaskDestroy(true);
    resourcesReady = false;
}

// ── Pipelines ─────────────────────────────────────────────────────────────

static void recreatePipelines(void) {
    if (scenePipe.pipe) {
        vulkanDestroyPipe(&scenePipe);
        vulkanDestroyPipe(&depthPipe);
    }

    // Depth/velocity pre-pass: same attachments as the terrain / props pre-pass.
    depthPipe = vulkanCreatePipe(.name        = "grass_depth_prepass",
                                 .vs          = "shaders/pass/grass/spv/grass_depth.vert.spv",
                                 .fs          = "shaders/pass/grass/spv/grass_depth.frag.spv",
                                 .colorFormat1 = VK_FORMAT_R16G16_SFLOAT,
                                 .colorFormat2 = VK_FORMAT_R16G16_SNORM,
                                 .depthFormat = VK_FORMAT_D32_SFLOAT,
                                 .noCull      = true);

    // Scene pass: the G-buffer the terrain / props passes write, depth-tested
    // only (the pre-pass above already wrote the depth).
    scenePipe = vulkanCreatePipe(.name         = "grass_graphics",
                                 .vs           = "shaders/pass/grass/spv/grass.vert.spv",
                                 .fs           = "shaders/pass/grass/spv/grass.frag.spv",
                                 .colorFormat1 = VK_FORMAT_R16G16B16A16_SFLOAT,
                                 .colorFormat2 = VK_FORMAT_R16G16_SFLOAT,
                                 .colorFormat3 = VK_FORMAT_R8G8B8A8_UNORM,
                                 .colorFormat4 = VK_FORMAT_R16G16B16A16_SFLOAT,
                                 .depthFormat  = VK_FORMAT_D32_SFLOAT,
                                 .depthTestOnly = true,
                                 .noCull        = true);
}

static void swapchainCreated(void*) {
    recreatePipelines();
}

// ── Public API ────────────────────────────────────────────────────────────

void vulkanGrassSetDisabled(bool disabled) {
    grassDisabled = disabled;
}

bool vulkanGrassIsDisabled(void) {
    return grassDisabled;
}

bool vulkanGrassIsEnabled(void) {
    return generatedFrame && !grassDisabled;
}

int vulkanGrassDebugMode(void) {
    return debugMode;
}

void vulkanGrassSetClearMask(const u8* pixels, u32 width, u32 height,
                             float minX, float minZ, float maxX, float maxZ) {
    clearMaskDestroy();
    if (!pixels || width == 0u || height == 0u || maxX <= minX || maxZ <= minZ) return;

    VulkanImage img = vulkanCreateImage(.name   = "grass_vegetation_clear_mask",
                                        .format = VK_FORMAT_R8_UNORM,
                                        .usage  = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                        .width  = (int)width,
                                        .height = (int)height);
    if (!img.img) {
        utils::warn("grass: vegetation clear mask creation failed");
        return;
    }

    VulkanCommand* cmd = vulkanTransientBegin();
    vulkanTransition(cmd, &img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = cmd,
               .source.data = (void*)pixels,
               .target.img = &img,
               .size = static_cast<u32>(static_cast<u64>(width) * height));
    vulkanTransition(cmd, &img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransientEnd(cmd, 1);

    clearMaskImage  = img;
    clearMaskIndex  = static_cast<u32>(img.sampledPoolIndex);
    clearMaskMinX   = minX;
    clearMaskMinZ   = minZ;
    clearMaskSizeX  = maxX - minX;
    clearMaskSizeZ  = maxZ - minZ;
}

void vulkanGrassSetRiverMask(const u8* pixels, u32 width, u32 height,
                             float minX, float minZ, float maxX, float maxZ) {
    if (!pixels || width == 0u || height == 0u || maxX <= minX || maxZ <= minZ) {
        riverMaskDestroy(false);
        return;
    }

    // Each update owns a distinct image. It is not published until its copy
    // fence signals, so the currently sampled image is never overwritten.
    PendingRiverMaskUpload upload = {};
    upload.width  = width;
    upload.height = height;
    upload.minX   = minX;
    upload.minZ   = minZ;
    upload.maxX   = maxX;
    upload.maxZ   = maxZ;
    upload.image  = vulkanCreateImage(.name   = "grass_river_mask",
                                      .format = VK_FORMAT_R8G8B8A8_UNORM,
                                      .usage  = VK_IMAGE_USAGE_SAMPLED_BIT |
                                                VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                      .width  = static_cast<int>(width),
                                      .height = static_cast<int>(height));
    if (!upload.image.img) {
        utils::warn("grass: river mask creation failed");
        return;
    }

    upload.cmd = vulkanTransientBegin();
    vulkanTransition(upload.cmd, &upload.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    vulkanCopy(.cmd = upload.cmd,
               .source.data = (void*)pixels,
               .target.img = &upload.image,
               .size = static_cast<u32>(static_cast<u64>(width) * height * 4u));
    vulkanTransition(upload.cmd, &upload.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
    vulkanTransientEndAsync(upload.cmd);

    PendingRiverMaskUpload previous;
    utils::threadLock(&riverMaskUploadLock);
    previous = std::move(pendingRiverMaskUpload);
    pendingRiverMaskUpload = std::move(upload);
    upload = {};
    utils::threadUnlock(&riverMaskUploadLock);

    // This runs on the mask producer thread. If a newer mask supersedes an
    // unpublished one, finish it here rather than stalling the render thread.
    finishPendingRiverMaskUpload(&previous);
}

static void applyPendingRiverMaskUpload(void) {
    utils::threadLock(&riverMaskUploadLock);
    if (!pendingRiverMaskUpload.cmd ||
        vkGetFenceStatus(vulkan.device, pendingRiverMaskUpload.cmd->fence) != VK_SUCCESS) {
        utils::threadUnlock(&riverMaskUploadLock);
        return;
    }

    vulkanTransientFinish(pendingRiverMaskUpload.cmd);
    pendingRiverMaskUpload.cmd = nullptr;
    retireRiverMaskImage(&riverMaskImage);
    riverMaskImage = std::move(pendingRiverMaskUpload.image);
    pendingRiverMaskUpload.image = VulkanImage{};
    riverMaskIndex = static_cast<u32>(riverMaskImage.sampledPoolIndex);
    riverMaskMinX  = pendingRiverMaskUpload.minX;
    riverMaskMinZ  = pendingRiverMaskUpload.minZ;
    riverMaskSizeX = pendingRiverMaskUpload.maxX - pendingRiverMaskUpload.minX;
    riverMaskSizeZ = pendingRiverMaskUpload.maxZ - pendingRiverMaskUpload.minZ;
    u32 index = riverMaskIndex;
    float minX = riverMaskMinX, minZ = riverMaskMinZ;
    float maxX = minX + riverMaskSizeX, maxZ = minZ + riverMaskSizeZ;
    pendingRiverMaskUpload = {};
    vulkanResourceSetRiverWetnessMask(index, minX, minZ, maxX, maxZ);
    static int hitchOn = -1;
    if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != nullptr;
    if (hitchOn) {
        utils::info("HITCH: river mask published %ux%u (async)",
                    riverMaskImage.extent.width, riverMaskImage.extent.height);
    }
    utils::threadUnlock(&riverMaskUploadLock);
}

u32 vulkanGrassGetRiverMask(float* minX, float* minZ, float* sizeX, float* sizeZ) {
    if (!riverMaskImage.img) return 0xFFFFFFFFu;
    if (minX) *minX = riverMaskMinX;
    if (minZ) *minZ = riverMaskMinZ;
    if (sizeX) *sizeX = riverMaskSizeX;
    if (sizeZ) *sizeZ = riverMaskSizeZ;
    return riverMaskIndex;
}

void vulkanGrassSetFieldCenter(const float* world) {
    if (!world) {
        fieldCenterValid = false;
        return;
    }
    fieldCenterAbs[0] = world[0];
    fieldCenterAbs[1] = world[2];
    fieldCenterValid  = true;
}

bool vulkanGrassFieldCenter(float* outXZ) {
    if (!outXZ || !fieldCenterComputed) return false;
    outXZ[0] = activeFieldCenter[0];
    outXZ[1] = activeFieldCenter[1];
    return true;
}

float vulkanGrassFieldRadius(void) {
    return fieldCenterComputed ? activeFieldOuter : 0.0f;
}

// ── Field centre ──────────────────────────────────────────────────────────

static void grassFieldCenter(const Camera* camera, float* out) {
    out[0] = camera->cameraUbo.renderLocation[0];
    out[1] = camera->cameraUbo.renderLocation[2];
    if (!fieldCenterValid) return;

    // Follow the player, but hand over to the camera once it gets too far away
    // for the field to cover both (flying debug camera, distant cutscene shot):
    // a field parked on the player would leave that camera staring at bare
    // ground, and at that distance the player is not on screen anyway.
    float dx      = fieldCenterAbs[0] - out[0];
    float dz      = fieldCenterAbs[1] - out[1];
    float maxDist = fieldOuterRadius();
    if (maxDist < 1.0f) maxDist = 1.0f;
    if (sqrtf(dx * dx + dz * dz) <= maxDist) {
        out[0] = fieldCenterAbs[0];
        out[1] = fieldCenterAbs[1];
    }
}

static u32 bandGridCells(float cell, float outer, float fadeWidth) {
    return 2u * (u32)ceilf((outer + fadeWidth) / cell) + 1u;
}

// ── Generation ────────────────────────────────────────────────────────────

// Publish the streaming height tiles the generator may sample.  The buffer is
// host-visible, so this is a plain memcpy - no upload, no staging.
static u32 writeTileTable(u32 fi) {
    GrassTileTableGpu* table = NULL;
    if (fi < (u32)FRAMES_IN_FLIGHT && tileTableBuffer[fi].buf) {
        table = static_cast<GrassTileTableGpu*>(tileTableBuffer[fi].vmaInfo.pMappedData);
    }
    if (!table) return 0;

    HeightmapGpuTileInfo infos[GRASS_MAX_TILES];
    u32 n = heightmapTerrainSnapshotGpuTiles(infos, GRASS_MAX_TILES);

    table->count = n;
    table->pad0 = table->pad1 = table->pad2 = 0u;
    for (u32 i = 0; i < (u32)GRASS_MAX_TILES; i++) {
        if (i < n) {
            table->tiles[i].heightIndex = infos[i].heightIndex;
            table->tiles[i].originX     = infos[i].originX;
            table->tiles[i].originZ     = infos[i].originZ;
            table->tiles[i].sizeMeters  = infos[i].sizeMeters;
        } else {
            table->tiles[i].heightIndex = 0u;
            table->tiles[i].originX     = 0.0f;
            table->tiles[i].originZ     = 0.0f;
            table->tiles[i].sizeMeters  = 0.0f;
        }
    }
    return n;
}

static void generate(VulkanCommand* cmd, u32 fi, u32 tileCount) {
    vkCmdFillBuffer(cmd->cmd, indirectBuffer[fi].buf, 0, GRASS_INDIRECT_BYTES, 0);

    VkMemoryBarrier fillBarrier = {
        .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .pNext         = nullptr,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
    };
    vkCmdPipelineBarrier(cmd->cmd,
                         VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0,
                         1,
                         &fillBarrier,
                         0,
                         NULL,
                         0,
                         NULL);

    GrassGenPush base = {};
    base.tufts         = tuftBuffer[fi].address;
    base.indirect      = indirectBuffer[fi].address;
    base.tileTable     = tileTableBuffer[fi].address;
    base.height        = bladeHeight;
    base.heightVar     = 0.55f;
    base.bendBase      = bendBase;
    base.bendVar       = bendVar;
    base.density       = densityMul;
    base.seed          = 17.31f;
    base.jitterMul     = 0.85f;
    base.sink          = envFloat("ENGINE_GRASS_SINK", 0.02f);
    base.tintStrength  = tintStrength;
    base.albedoGain    = albedoGain;
    base.coverageBias  = coverageBias;
    base.coverageOffset = coverageOffset;
    base.coverageGain  = coverageGain;
    base.fieldOuter    = activeFieldOuter;
    base.centerX       = activeFieldCenter[0];
    base.centerZ       = activeFieldCenter[1];
    base.clumpSize     = clumpSize;
    base.clumpHeight   = clumpHeight;
    base.clumpPull     = clumpPull;
    base.clumpFacing   = clumpFacing;
    base.clumpRadial   = clumpRadial;
    base.clumpColor    = clumpColor;
    base.clumpDensity  = clumpDensity;
    base.nestCell      = nestBaseCell;
    base.clearMaskIndex = clearMaskIndex;
    base.clearMaskMinX  = clearMaskMinX;
    base.clearMaskMinZ  = clearMaskMinZ;
    base.clearMaskSizeX = clearMaskSizeX;
    base.clearMaskSizeZ = clearMaskSizeZ;
    base.riverMaskIndex = riverMaskIndex;
    base.riverMaskMinX  = riverMaskMinX;
    base.riverMaskMinZ  = riverMaskMinZ;
    base.riverMaskSizeX = riverMaskSizeX;
    base.riverMaskSizeZ = riverMaskSizeZ;

    (void)tileCount;

    vulkanBindPipe(cmd, &generatePipe);

    for (u32 b = 0; b < bandCount; b++) {
        const GrassBandCfg* cfg = &bandCfg[activeCfg[b]];
        GrassGenPush        pc  = base;

        pc.band          = b;
        pc.bladesPerTuft = cfg->blades;
        pc.segments      = cfg->segments;
        pc.recordOffset  = cfg->recordOffset;
        pc.capacity      = cfg->capacity;
        pc.cell          = cfg->cell;
        pc.nestLevel     = nestLevel[activeCfg[b]];
        pc.seamFade      = seamFadeBand[activeCfg[b]];
        pc.prevCenterX   = prevFieldCenter[0];
        pc.prevCenterZ   = prevFieldCenter[1];
        pc.flipWatch     = statsEnabled ? 1.0f : 0.0f;
        pc.inner         = cfg->inner;
        pc.outer         = bandOuterClamped(cfg);
        pc.width         = cfg->width;
        pc.height        = bladeHeight * cfg->heightScale;
        pc.innerFade     = bandInnerFade[b];
        pc.outerFade     = bandOuterFade[b];
        pc.gridCells     = bandGridCells(cfg->cell, pc.outer, bandOuterFade[b]);

        vulkanPush(cmd, &generatePipe, sizeof(pc), &pc);
        vulkanDispatch(cmd, &generatePipe, (i32)((pc.gridCells * pc.gridCells + 63u) / 64u), 1, 1);
    }

    VkMemoryBarrier computeBarrier = {
        .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .pNext         = nullptr,
        .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT,
    };
    vkCmdPipelineBarrier(cmd->cmd,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                         0,
                         1,
                         &computeBarrier,
                         0,
                         NULL,
                         0,
                         NULL);

    if (statsEnabled && statsStaging[fi].buf) {
        VkMemoryBarrier statsBarrier = {
            .sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .pNext         = nullptr,
            .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
        };
        vkCmdPipelineBarrier(cmd->cmd,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0,
                             1,
                             &statsBarrier,
                             0,
                             NULL,
                             0,
                             NULL);

        VkBufferCopy statsCopy = {
            .srcOffset = GRASS_STATS_DATA_OFFSET,
            .dstOffset = 0,
            .size      = sizeof(GrassStatsData),
        };
        vkCmdCopyBuffer(cmd->cmd, indirectBuffer[fi].buf, statsStaging[fi].buf, 1, &statsCopy);
    }
}

static void logStats(void) {
    if (!statsEnabled || !statsStaging[activeFlight].buf) return;

    statsFrames++;
    if (statsFrames < statsStartFrame) return;
    if (statsFrames > statsStartFrame + statsWindow - 1) {
        statsEnabled = false;
        return;
    }

    const GrassStatsData* data =
        static_cast<const GrassStatsData*>(statsStaging[activeFlight].vmaInfo.pMappedData);
    if (!data) return;

    const Camera* camera = grassCamera();
    utils::info("grass: stats frame %d (camera frame %u) bands %d",
                statsFrames,
                camera ? camera->frameIndex : 0u,
                (i32)bandCount);
    for (u32 b = 0; b < bandCount; b++) {
        const u32* st = &data->stats[b * GRASS_STAT_STAGES];
        utils::info("grass: band %d cells %d ring %d ground %d coverage %d frustum %d tufts %d/%d "
                    "overflow %d flips %d",
                    (i32)b,
                    (i32)st[0],
                    (i32)st[1],
                    (i32)st[2],
                    (i32)st[3],
                    (i32)st[4],
                    (i32)data->counters[b],
                    (i32)bandCfg[activeCfg[b]].capacity,
                    (i32)st[6],
                    (i32)st[7]);
    }
}

// ── Lifecycle ─────────────────────────────────────────────────────────────

void VulkanGrassPass::added() {
    utils::signalSubscribe("swapchainCreated", swapchainCreated);
    recreatePipelines();

    generatePipe = vulkanCreatePipe(.name = "grass_generate",
                                    .comp = "shaders/pass/grass/spv/grass_generate.comp.spv");

    const char* envOff = getenv("ENGINE_GRASS");
    if (envOff && *envOff && !atoi(envOff)) grassDisabled = true;

    debugMode        = (int)envFloat("ENGINE_GRASS_DEBUG", 0.0f);
    densityMul       = envFloat("ENGINE_GRASS_DENSITY", 1.0f);
    bladeHeight      = envFloat("ENGINE_GRASS_HEIGHT", 0.34f);
    depthBiasMax     = envFloat("ENGINE_GRASS_BIAS", 0.25f);
    depthBiasScale   = envFloat("ENGINE_GRASS_BIAS_SCALE", 0.015f);
    rangeMeters      = envFloat("ENGINE_GRASS_RANGE", 0.0f);
    rangeScale       = envFloat("ENGINE_GRASS_RANGE_SCALE", GRASS_RANGE_SCALE);
    windMul          = envFloat("ENGINE_GRASS_WIND", 1.0f);
    windTimeOverride = envFloat("ENGINE_GRASS_WIND_TIME", -1.0f);
    if (windMul < 0.0f) windMul = 0.0f;
    tintStrength   = envFloat("ENGINE_GRASS_TINT", 0.35f);
    albedoGain     = envFloat("ENGINE_GRASS_GAIN", 1.6f);
    // ENGINE_GRASS_ALL=1 ignores the terrain coverage and grows grass everywhere
    // (debugging / preview of the field shape).
    coverageBias   = envFloat("ENGINE_GRASS_ALL", 0.0f) > 0.0f ? 1.0f : 0.0f;
    coverageOffset = envFloat("ENGINE_GRASS_COVER_OFFSET", 0.02f);
    coverageGain   = envFloat("ENGINE_GRASS_COVER_GAIN", 1.05f);
    statsEnabled   = envFloat("ENGINE_GRASS_STATS", 0.0f) > 0.0f;
    statsStartFrame = (i32)envFloat("ENGINE_GRASS_STATS_FRAME", 4.0f);
    statsWindow     = (i32)envFloat("ENGINE_GRASS_STATS_WINDOW", 3.0f);
    if (statsStartFrame < 1) statsStartFrame = 1;
    if (statsWindow < 1) statsWindow = 1;
    if (rangeScale < 1.0f) rangeScale = 1.0f;
    if (rangeScale > 4.0f) rangeScale = 4.0f;
    heightRangeMul = rangeScale;
    for (u32 b = 0; b < GRASS_BAND_COUNT; b++) {
        unitSegments[b]    = 0.0f;
        unitBlades[b]      = 0.0f;
        unitHeightScale[b] = 0.0f;
        unitWidthScale[b]  = bandUnitWidth[b];
        unitCell[b]        = bandUnit[b].cell;
    }
    envFloatList("ENGINE_GRASS_SEGMENTS", unitSegments, GRASS_BAND_COUNT);
    envFloatList("ENGINE_GRASS_BLADES", unitBlades, GRASS_BAND_COUNT);
    envFloatList("ENGINE_GRASS_HEIGHT_SCALE", unitHeightScale, GRASS_BAND_COUNT);
    envFloatList("ENGINE_GRASS_WIDTH_SCALE", unitWidthScale, GRASS_BAND_COUNT);
    envFloatList("ENGINE_GRASS_CELL", unitCell, GRASS_BAND_COUNT);
    grassNest = clamp01(envFloat("ENGINE_GRASS_NEST", 1.0f));
    for (u32 b = 0; b < GRASS_BAND_COUNT; b++) {
        if (unitWidthScale[b] < 0.0f) unitWidthScale[b] = 0.0f;
        if (unitCell[b] <= 0.0f) unitCell[b] = bandUnit[b].cell;
    }
    for (u32 b = 0; b < GRASS_BAND_COUNT; b++) bandFadeFactor[b] = bandFadeDefault[b];
    envFloatList("ENGINE_GRASS_FADE", bandFadeFactor, GRASS_BAND_COUNT);
    for (u32 b = 0; b < GRASS_BAND_COUNT; b++) {
        if (bandFadeFactor[b] < 0.0f) bandFadeFactor[b] = 0.0f;
        if (bandFadeFactor[b] > 1.5f) bandFadeFactor[b] = 1.5f;
    }
    heightRangeMul = envFloat("ENGINE_GRASS_HEIGHT_RANGE", heightRangeMul);
    if (heightRangeMul < 0.0f) heightRangeMul = 0.0f;
    clumpSize    = envFloat("ENGINE_GRASS_CLUMP", 0.9f);
    clumpHeight  = envFloat("ENGINE_GRASS_CLUMP_HEIGHT", 1.0f);
    clumpPull    = envFloat("ENGINE_GRASS_CLUMP_PULL", 0.25f);
    clumpFacing  = envFloat("ENGINE_GRASS_CLUMP_FACING", 1.0f);
    clumpRadial  = envFloat("ENGINE_GRASS_CLUMP_RADIAL", 0.5f);
    clumpColor   = envFloat("ENGINE_GRASS_CLUMP_COLOR", 1.0f);
    clumpDensity = envFloat("ENGINE_GRASS_CLUMP_DENSITY", 0.0f);
    if (clumpSize <= 0.0f) {
        clumpSize    = 0.0f;
        clumpHeight  = 0.0f;
        clumpPull    = 0.0f;
        clumpFacing  = 0.0f;
        clumpRadial  = 0.0f;
        clumpColor   = 0.0f;
        clumpDensity = 0.0f;
    }
    clumpPull    = clamp01(clumpPull);
    clumpHeight  = clamp01(clumpHeight);
    clumpFacing  = clamp01(clumpFacing);
    clumpRadial  = clamp01(clumpRadial);
    clumpColor   = clamp01(clumpColor);
    clumpDensity = clamp01(clumpDensity);
    specNormalBlend = clamp01(envFloat("ENGINE_GRASS_SPEC_NORMAL", 0.7f));
    tipPow          = envFloat("ENGINE_GRASS_TIP", 2.0f);
    if (tipPow < 0.0f) tipPow = 0.0f;
    if (tipPow > 8.0f) tipPow = 8.0f;
    tipStart = envFloat("ENGINE_GRASS_TIP_START", 0.8f);
    if (tipStart < 0.2f) tipStart = 0.2f;
    if (tipStart > 0.99f) tipStart = 0.99f;
    tipAsym  = clamp01(envFloat("ENGINE_GRASS_TIP_ASYM", 1.0f));
    bendArc  = clamp01(envFloat("ENGINE_GRASS_BEND_ARC", 0.16f));
    bendDrop = clamp01(envFloat("ENGINE_GRASS_BEND_DROP", 0.45f));
    bendBase = envFloat("ENGINE_GRASS_BEND_BASE", 0.45f);
    bendVar  = envFloat("ENGINE_GRASS_BEND_VAR", 0.45f);
    if (bendBase < 0.0f) bendBase = 0.0f;
    if (bendVar < 0.0f) bendVar = 0.0f;
    seamRamp          = clamp01(envFloat("ENGINE_GRASS_RAMP", 1.0f));
    seamFadeOn        = clamp01(envFloat("ENGINE_GRASS_SEAMFADE", 1.0f));
    centerDollyAmp    = envFloat("ENGINE_GRASS_CENTER_DOLLY", 0.0f);
    centerDollyFrames = (i32)envFloat("ENGINE_GRASS_CENTER_FRAMES", 24.0f);
    if (centerDollyFrames < 2) centerDollyFrames = 2;
    widthFloorPx     = envFloat("ENGINE_GRASS_WIDTH_FLOOR", 5.0f);
    widthFloorMaxMul = envFloat("ENGINE_GRASS_WIDTH_FLOOR_MAX", 4.0f);
    widthFloorFarPx  = envFloat("ENGINE_GRASS_WIDTH_FLOOR_FAR", 2.5f);
    tCurve           = envFloat("ENGINE_GRASS_TCURVE", 1.25f);
    if (tCurve <= 0.0f) tCurve = 1.0f;
    lodShape = envFloat("ENGINE_GRASS_XFADE", 1.0f);
    if (lodShape < 0.0f) lodShape = 0.0f;
    if (lodShape > 1.0f) lodShape = 1.0f;
    if (widthFloorMaxMul < 0.0f) widthFloorMaxMul = 0.0f;
    if (widthFloorFarPx < 0.0f) widthFloorFarPx = 0.0f;

    scaleBands();
    float outermost = bandCfg[GRASS_BAND_COUNT - 1].outer;
    if (rangeMeters < 1.0f) rangeMeters = outermost;
    if (rangeMeters > outermost) rangeMeters = outermost;
    if (densityMul < 0.0f) densityMul = 0.0f;

    setupBands();
}

void VulkanGrassPass::removed() {
    vulkanDestroyPipe(&scenePipe);
    vulkanDestroyPipe(&depthPipe);
    vulkanDestroyPipe(&generatePipe);
    destroyResources();
    generatedFrame = false;
    fieldCenterComputed = false;
}

void VulkanGrassPass::preUpdate() {
    generatedFrame = false;
    retireRiverMaskImages(false);
    if (vulkan.skipFrame || grassDisabled) return;
    applyPendingRiverMaskUpload();

    HeightmapTerrain* ht = heightmapTerrainGetActive();
    if (!ht || !ht->initialized) return;

    if (!scenePipe.pipe) recreatePipelines();
    createResources();
    if (vulkan.currentCmd) vulkanResetProfile(vulkan.currentCmd, &generatePipe.profile, 0);
}

void VulkanGrassPass::update() {
    if (vulkan.skipFrame || grassDisabled) return;
    if (!heightmapTerrainGetActive() || !resourcesReady || !bandCount) return;

    Camera* camera = grassCamera();
    if (!camera) return;

    double t0 = utils::nanos();

    float center[2];
    grassFieldCenter(camera, center);
    if (centerDollyAmp != 0.0f) {
        const float* dir = camera->cameraUbo.renderDirection;
        float        dx  = dir[0];
        float        dz  = dir[2];
        float        len = sqrtf(dx * dx + dz * dz);
        if (len > 1e-3f) {
            u32   step  = camera->frameIndex % (u32)centerDollyFrames;
            float phase = 6.28318530718f * (float)step / (float)centerDollyFrames;
            float amp   = centerDollyAmp * sinf(phase);
            center[0]  += amp * dx / len;
            center[1]  += amp * dz / len;
        }
    }
    prevFieldCenter[0]  = activeFieldCenter[0];
    prevFieldCenter[1]  = activeFieldCenter[1];
    activeFieldCenter[0] = center[0];
    activeFieldCenter[1] = center[1];
    activeFieldOuter     = fieldOuterRadius();
    fieldCenterComputed  = true;

    u32           fi = (u32)renderer.flightIndex;
    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd) return;

    u32 tileCount = writeTileTable(fi);
    if (!tileCount) return;  // no height tiles uploaded yet: nothing to grow on

    vulkanBeginProfile(cmd, &generatePipe.profile, 0);
    generate(cmd, fi, tileCount);
    vulkanEndProfile(cmd, &generatePipe.profile, 0);

    activeFlight   = fi;
    generatedFrame = true;
    logStats();

    if (!loggedSetup) {
        loggedSetup = true;
        utils::info("grass: generating %d bands, %.0f m range (x%.2f range scale), density x%.2f, "
                    "blade height %.2f m, tint %.2f, gain %.2f, coverage offset %.2f gain %.2f",
                    (i32)bandCount,
                    rangeMeters,
                    rangeScale,
                    densityMul,
                    bladeHeight,
                    tintStrength,
                    albedoGain,
                    coverageOffset,
                    coverageGain);
    }

    elapsedCPU = (utils::nanos() - t0) / 1e6;
    elapsedGPU = generatePipe.profile.elapsed;
}

void VulkanGrassPass::postUpdate() {
    vulkanGrassPass.cpuElapsed = elapsedCPU;
    vulkanGrassPass.gpuElapsed = elapsedGPU;
}

// ── Draw hooks ────────────────────────────────────────────────────────────

static void grassDraw(VulkanCommand* cmd, VulkanPipe* pipe) {
    GrassDrawPush pc = {};
    pc.tufts            = tuftBuffer[activeFlight].address;
    pc.bandCount        = bandCount;
    pc.debugMode        = (u32)debugMode;
    pc.windMul          = windMul;
    pc.windTimeOverride = windTimeOverride;
    pc.depthBiasMax     = depthBiasMax;
    pc.depthBiasScale   = depthBiasScale;
    pc.floorMinPx       = widthFloorPx;
    pc.floorMaxMul      = widthFloorMaxMul;
    pc.floorFarPx       = widthFloorFarPx;
    pc.tCurve           = tCurve;
    pc.fieldCenterX     = activeFieldCenter[0];
    pc.fieldCenterZ     = activeFieldCenter[1];
    pc.lodShape         = lodShape;
    pc.specNormalBlend  = specNormalBlend;
    pc.tipPow           = tipPow;
    pc.seamRamp         = seamRamp;
    pc.tipStart         = tipStart;
    pc.tipAsym          = tipAsym;
    pc.bendArc          = bendArc;
    pc.bendDrop         = bendDrop;
    for (u32 i = 0; i < bandCount; i++) pc.bands[i] = bands[i];

    vulkanBindPipe(cmd, pipe);
    vulkanBindIndex(cmd, &bladeIbo, 0, VK_INDEX_TYPE_UINT32);
    vulkanPush(cmd, pipe, sizeof(pc), &pc);
    vkCmdDrawIndexedIndirect(cmd->cmd,
                             indirectBuffer[activeFlight].buf,
                             0,
                             bandCount,
                             sizeof(VkDrawIndexedIndirectCommand));

    renderer.drawCalls += bandCount;
}

void vulkanGrassDrawPrepass(void) {
    if (!vulkanGrassIsEnabled()) return;
    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd || !depthPipe.pipe) return;
    grassDraw(cmd, &depthPipe);
}

void vulkanGrassDrawScene(void) {
    if (!vulkanGrassIsEnabled()) return;
    VulkanCommand* cmd = vulkan.currentCmd;
    if (!cmd || !scenePipe.pipe) return;
    grassDraw(cmd, &scenePipe);
}

}  // namespace engine
