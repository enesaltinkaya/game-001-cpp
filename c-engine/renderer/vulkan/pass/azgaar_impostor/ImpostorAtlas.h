#pragma once

#include <vector>

// ── Impostor atlas CPU helpers (plans/proctree-impostors.md Phase 1) ────────
// Pure CPU code: tile-local mip chains, BC/KTX2 encoding, cache metadata.
// No Vulkan calls live here; VulkanAzgaarImpostorPass uploads the result.

namespace engine {

// Versions that participate in the cache key.  Bump when the channel layout
// or the compressor settings change, so stale cache files are ignored.
constexpr u32 kImpostorAtlasLayoutVersion     = 1u;
constexpr u32 kImpostorAtlasCompressorVersion = 1u;

// Per-tile border padding (px) replicated from the content edge at the base
// level, so bilinear filtering / BC blocks at a tile border never touch the
// neighbouring tile.  Tile origins and sizes stay multiples of 4.
constexpr u32 kImpostorAtlasTilePad = 2u;

// A channel's tile-local mip chain.  Level 0 is the full atlas (grid*tile
// square); every next level packs grid x grid tiles at half the previous tile
// size.  Normalized tile UVs stay valid across levels, and no mip texel is
// averaged across a tile border.
struct ImpostorMipChain {
    u32 width      = 0;
    u32 height     = 0;
    u32 components = 4;  // 4 = RGBA8 (albedo), 2 = RG8 (normal / depth+rough)
    std::vector<std::vector<u8>> levels;

    const std::vector<u8>& base() const { return levels[0]; }
    u64 totalBytes() const;
};

// The three CPU channel chains built from the GPU bake attachments (all
// RGBA8): albedo RGB + coverage A, normal XY (encoded *0.5+0.5), depth R +
// roughness G.
struct ImpostorAtlasCpu {
    ImpostorMipChain albedo;
    ImpostorMipChain normal;
    ImpostorMipChain depthRough;
    u32 grid        = 0;
    u32 tile        = 0;
    u32 pad         = 0;
    u32 contentTile = 0;
    u32 levels      = 0;
};

u32 impostorTilePad(u32 tile);
u32 impostorContentTile(u32 tile);
u32 impostorLevelCount(u32 tile);

void impostorBuildAtlasCpu(const u8* albedoRgba,
                           const u8* normalRgba,
                           const u8* depthRoughRgba,
                           u32 grid,
                           u32 tile,
                           ImpostorAtlasCpu* out);

struct ImpostorChannelEncode {
    std::vector<u8> ktx2;
    u32 vkFormat   = 0;
    u64 dataBytes  = 0;
    bool ok        = false;
};

// Builds the KTX2 file bytes for one channel.  `compress` selects the BC path
// (BC7 for the albedo RGBA chain, BC5 for the RG/RG8 chains); false writes an
// uncompressed RGBA8/RG8 KTX2 (debug / no-BC fallback).  `albedo` selects
// sRGB vs linear; the RG chains use the normal-map swizzle so both components
// land in the two BC4 blocks of a BC5 texture.  `meta` is stored as the
// `c-game.impostor` KTX2 key/value pair for cache validation.
bool impostorEncodeChannelKtx2(const ImpostorMipChain& chain,
                               bool albedo,
                               bool compress,
                               const char* meta,
                               ImpostorChannelEncode* out,
                               double* encodeMs);

struct ImpostorCachePaths {
    char dir[1024]        = {};
    char albedo[2048]     = {};
    char normal[2048]     = {};
    char depthRough[2048] = {};
};

// Cache directory is `cache/trees/impostors/` next to the executable; filenames
// are `<species>-<variant>-<grid>x<grid>@<tile>[-rgba]-<channel>.ktx2`.
void impostorCachePaths(u32 species,
                        u32 variant,
                        u32 grid,
                        u32 tile,
                        bool rgba,
                        ImpostorCachePaths* out);

void impostorMetaString(u32 generatorVersion,
                        u32 seed,
                        u32 grid,
                        u32 tile,
                        bool rgba,
                        char* out,
                        size_t outSize);

struct ImpostorCacheChannel {
    std::vector<u8> bytes;
    u32 width     = 0;
    u32 height    = 0;
    u32 levels    = 0;
    u32 vkFormat  = 0;
    u64 dataBytes = 0;
};

struct ImpostorCacheLoaded {
    ImpostorCacheChannel albedo;
    ImpostorCacheChannel normal;
    ImpostorCacheChannel depthRough;
    u64 totalBytes = 0;
};

struct ImpostorCacheExpect {
    const char* meta       = nullptr;
    u32 width              = 0;
    u32 height             = 0;
    u32 levels             = 0;
    u32 albedoFormat       = 0;
    u32 normalFormat       = 0;
    u32 depthRoughFormat   = 0;
};

// Reads and validates the three channel KTX2 files.  Returns false on any
// missing, stale or corrupt file; the caller then re-bakes.
bool impostorCacheLoad(const ImpostorCachePaths& paths,
                       const ImpostorCacheExpect& expect,
                       ImpostorCacheLoaded* out);

bool impostorCacheWriteChannel(const char* path, const ImpostorChannelEncode& channel);

}  // namespace engine
