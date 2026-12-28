#include "renderer/vulkan/pass/azgaar_impostor/ImpostorAtlas.h"
#include "Utils.h"

#include <stdio.h>
#include <string.h>

namespace engine {

u64 ImpostorMipChain::totalBytes() const {
    u64 total = 0;
    for (const std::vector<u8>& level : levels) {
        total += static_cast<u64>(level.size());
    }
    return total;
}

u32 impostorTilePad(u32 tile) {
    // Keep at least 4 px of content when the tile is too small to pad.
    if (tile >= 2u * kImpostorAtlasTilePad + 4u) return kImpostorAtlasTilePad;
    return 0u;
}

u32 impostorContentTile(u32 tile) {
    return tile - 2u * impostorTilePad(tile);
}

u32 impostorLevelCount(u32 tile) {
    // BC blocks are 4 x 4, so every level's atlas width/height must stay a
    // multiple of 4 (grid * tile_k is a multiple of 4 whenever tile_k is).
    u32 levels = 1u;
    u32 tk     = tile;
    while ((tk & 1u) == 0u) {
        tk >>= 1u;
        if (tk < 4u || (tk % 4u) != 0u) break;
        levels++;
    }
    return levels;
}

u64 impostorEstimateAtlasBytes(u32 grid, u32 tile, bool compress) {
    const u32 levels = impostorLevelCount(tile);
    u64 pixels       = 0;
    for (u32 level = 0; level < levels; level++) {
        const u64 w = static_cast<u64>(grid) * (tile >> level);
        pixels += w * w;
    }
    // BC: BC7 albedo (1 B/px) + BC5 normal (1 B/px) + BC5 depth/rough (1 B/px).
    // RGBA8 debug/fallback: RGBA8 (4 B/px) + RG8 (2 B/px) + RG8 (2 B/px).
    return pixels * (compress ? 3ull : 8ull);
}

// Maps a tile pixel coordinate into the content region, replicating the edge
// pixels into the padding border.
static inline u32 impostorPadSource(u32 coord, u32 pad, u32 content) {
    if (coord < pad) return 0u;
    const u32 rel = coord - pad;
    return rel >= content ? content - 1u : rel;
}

// Packs one tile's padded base level from an RGBA8 bake attachment.
// `components` is the destination channel count (4 = RGBA, 2 = RG).
static void impostorBuildBase(const u8* srcRgba,
                              u32 grid,
                              u32 tile,
                              u32 pad,
                              u32 content,
                              u32 components,
                              std::vector<u8>* out) {
    const u32 atlasW = grid * tile;
    out->assign(static_cast<u64>(atlasW) * atlasW * components, 0);
    for (u32 ty = 0; ty < grid; ty++) {
        for (u32 tx = 0; tx < grid; tx++) {
            for (u32 y = 0; y < tile; y++) {
                const u32 sy   = impostorPadSource(y, pad, content);
                const u32 srcY = ty * tile + pad + sy;
                for (u32 x = 0; x < tile; x++) {
                    const u32 sx   = impostorPadSource(x, pad, content);
                    const u32 srcX = tx * tile + pad + sx;
                    const u64 srcPos = (static_cast<u64>(srcY) * atlasW + srcX) * 4u;
                    const u64 dstPos =
                        (static_cast<u64>(ty * tile + y) * atlasW + (tx * tile + x)) * components;
                    for (u32 c = 0; c < components; c++) {
                        (*out)[dstPos + c] = srcRgba[srcPos + c];
                    }
                }
            }
        }
    }
}

// Albedo mip step: coverage-weighted RGB average (transparent background does
// not darken the foliage edge) plus plain average coverage alpha.
static void impostorDownsampleAlbedo(const std::vector<u8>& src,
                                     u32 grid,
                                     u32 srcTile,
                                     std::vector<u8>* dst) {
    const u32 srcW  = grid * srcTile;
    const u32 dstTile = srcTile / 2u;
    const u32 dstW    = grid * dstTile;
    dst->assign(static_cast<u64>(dstW) * dstW * 4u, 0);
    for (u32 ty = 0; ty < grid; ty++) {
        for (u32 tx = 0; tx < grid; tx++) {
            for (u32 y = 0; y < dstTile; y++) {
                for (u32 x = 0; x < dstTile; x++) {
                    u32 rSum = 0, gSum = 0, bSum = 0, wSum = 0;
                    for (u32 dy = 0; dy < 2u; dy++) {
                        for (u32 dx = 0; dx < 2u; dx++) {
                            const u64 sp = (static_cast<u64>(ty * srcTile + y * 2u + dy) * srcW +
                                            (tx * srcTile + x * 2u + dx)) * 4u;
                            const u32 w  = src[sp + 3u];
                            rSum += static_cast<u32>(src[sp]) * w;
                            gSum += static_cast<u32>(src[sp + 1u]) * w;
                            bSum += static_cast<u32>(src[sp + 2u]) * w;
                            wSum += w;
                        }
                    }
                    const u64 dp = (static_cast<u64>(ty * dstTile + y) * dstW +
                                    (tx * dstTile + x)) * 4u;
                    if (wSum != 0u) {
                        (*dst)[dp]      = static_cast<u8>((rSum + wSum / 2u) / wSum);
                        (*dst)[dp + 1u] = static_cast<u8>((gSum + wSum / 2u) / wSum);
                        (*dst)[dp + 2u] = static_cast<u8>((bSum + wSum / 2u) / wSum);
                    }
                    (*dst)[dp + 3u] = static_cast<u8>((wSum + 2u) / 4u);
                }
            }
        }
    }
}

// RG mip step weighted by the albedo coverage of the same source texels, so
// transparent background pixels (normal 0.5,0.5 / depth 1.0) do not pollute
// the mip normal or depth.
static void impostorDownsampleRg(const std::vector<u8>& src,
                                 const std::vector<u8>& coverageRgba,
                                 u32 grid,
                                 u32 srcTile,
                                 std::vector<u8>* dst) {
    const u32 srcW    = grid * srcTile;
    const u32 dstTile = srcTile / 2u;
    const u32 dstW    = grid * dstTile;
    dst->assign(static_cast<u64>(dstW) * dstW * 2u, 0);
    for (u32 ty = 0; ty < grid; ty++) {
        for (u32 tx = 0; tx < grid; tx++) {
            for (u32 y = 0; y < dstTile; y++) {
                for (u32 x = 0; x < dstTile; x++) {
                    u32 rSum = 0, gSum = 0, wSum = 0;
                    for (u32 dy = 0; dy < 2u; dy++) {
                        for (u32 dx = 0; dx < 2u; dx++) {
                            const u64 pixel = static_cast<u64>(ty * srcTile + y * 2u + dy) * srcW +
                                              (tx * srcTile + x * 2u + dx);
                            const u32 w = coverageRgba[pixel * 4u + 3u];
                            rSum += static_cast<u32>(src[pixel * 2u]) * w;
                            gSum += static_cast<u32>(src[pixel * 2u + 1u]) * w;
                            wSum += w;
                        }
                    }
                    if (wSum == 0u) continue;
                    const u64 dp = (static_cast<u64>(ty * dstTile + y) * dstW +
                                    (tx * dstTile + x)) * 2u;
                    (*dst)[dp]      = static_cast<u8>((rSum + wSum / 2u) / wSum);
                    (*dst)[dp + 1u] = static_cast<u8>((gSum + wSum / 2u) / wSum);
                }
            }
        }
    }
}

void impostorBuildAtlasCpu(const u8* albedoRgba,
                           const u8* normalRgba,
                           const u8* depthRoughRgba,
                           u32 grid,
                           u32 tile,
                           ImpostorAtlasCpu* out) {
    if (!out) return;
    *out = ImpostorAtlasCpu{};
    if (!albedoRgba || !normalRgba || !depthRoughRgba) return;
    if (grid == 0 || grid > 16u || tile < 4u || tile > 1024u) return;

    out->grid        = grid;
    out->tile        = tile;
    out->pad         = impostorTilePad(tile);
    out->contentTile = tile - 2u * out->pad;
    out->levels      = impostorLevelCount(tile);

    const u32 atlasW = grid * tile;
    out->albedo.width      = atlasW;
    out->albedo.height     = atlasW;
    out->albedo.components = 4;
    out->normal.width      = atlasW;
    out->normal.height     = atlasW;
    out->normal.components = 2;
    out->depthRough.width      = atlasW;
    out->depthRough.height     = atlasW;
    out->depthRough.components = 2;

    out->albedo.levels.resize(out->levels);
    out->normal.levels.resize(out->levels);
    out->depthRough.levels.resize(out->levels);

    impostorBuildBase(albedoRgba, grid, tile, out->pad, out->contentTile,
                      out->albedo.components, &out->albedo.levels[0]);
    impostorBuildBase(normalRgba, grid, tile, out->pad, out->contentTile,
                      out->normal.components, &out->normal.levels[0]);
    impostorBuildBase(depthRoughRgba, grid, tile, out->pad, out->contentTile,
                      out->depthRough.components, &out->depthRough.levels[0]);

    for (u32 level = 1; level < out->levels; level++) {
        const u32 srcTile = tile >> (level - 1u);
        impostorDownsampleAlbedo(out->albedo.levels[level - 1u], grid, srcTile,
                                 &out->albedo.levels[level]);
        impostorDownsampleRg(out->normal.levels[level - 1u],
                             out->albedo.levels[level - 1u], grid, srcTile,
                             &out->normal.levels[level]);
        impostorDownsampleRg(out->depthRough.levels[level - 1u],
                             out->albedo.levels[level - 1u], grid, srcTile,
                             &out->depthRough.levels[level]);
    }
}

static u32 impostorChannelSourceFormat(bool albedo) {
    return albedo ? static_cast<u32>(VK_FORMAT_R8G8B8A8_SRGB)
                  : static_cast<u32>(VK_FORMAT_R8G8_UNORM);
}

bool impostorEncodeChannelKtx2(const ImpostorMipChain& chain,
                               bool albedo,
                               bool compress,
                               const char* meta,
                               ImpostorChannelEncode* out,
                               double* encodeMs) {
    if (encodeMs) *encodeMs = 0.0;
    if (!out) return false;
    *out = ImpostorChannelEncode{};
    if (chain.levels.empty() || chain.width == 0 || chain.height == 0) return false;

    const double t0    = utils::nanos();
    const u32 levels   = static_cast<u32>(chain.levels.size());
    const u32 srcFmt   = impostorChannelSourceFormat(albedo);

    ktxTextureCreateInfo ci = {};
    ci.vkFormat       = srcFmt;
    ci.baseWidth      = chain.width;
    ci.baseHeight     = chain.height;
    ci.baseDepth      = 1;
    ci.numDimensions  = 2;
    ci.numLevels      = levels;
    ci.numLayers      = 1;
    ci.numFaces       = 1;

    ktxTexture2* tex = nullptr;
    if (ktxTexture2_Create(&ci, KTX_TEXTURE_CREATE_ALLOC_STORAGE, &tex) != KTX_SUCCESS) {
        utils::warn("impostor encode: KTX2 create failed (%s)", albedo ? "albedo" : "rg");
        return false;
    }

    bool ok = true;
    for (u32 level = 0; level < levels && ok; level++) {
        const u32 w      = chain.width >> level;
        const u32 h      = chain.height >> level;
        const u64 bytes  = static_cast<u64>(w) * h * chain.components;
        ktx_size_t offset = 0;
        if (ktxTexture2_GetImageOffset(tex, level, 0, 0, &offset) != KTX_SUCCESS ||
            chain.levels[level].size() != bytes ||
            static_cast<u64>(offset) + bytes > static_cast<u64>(tex->dataSize)) {
            utils::warn("impostor encode: level %u layout mismatch (%ux%u)", level, w, h);
            ok = false;
            break;
        }
        memcpy(tex->pData + offset, chain.levels[level].data(), static_cast<size_t>(bytes));
    }

    if (ok && meta && *meta) {
        // Cache key: generator version, seed, preset, layout and compressor
        // version.  Read back by impostorCacheLoad().
        ok = ktxHashList_AddKVPair(&tex->kvDataHead,
                                   "c-game.impostor",
                                   static_cast<unsigned>(strlen(meta)) + 1u,
                                   meta) == KTX_SUCCESS;
    }

    u32 outFormat = srcFmt;
    if (ok && compress) {
        ktxBasisParams params = {};
        params.structSize  = sizeof(params);
        params.uastc       = KTX_TRUE;
        params.uastcFlags  = KTX_PACK_UASTC_LEVEL_DEFAULT | KTX_PACK_UASTC_FAVOR_BC7_ERROR;
        params.threadCount = 1;
        // The RG chains need the normal-map swizzle (R stays R, G moves to A)
        // because the BC5 transcode reads channels 0 and 3 of the UASTC block.
        params.normalMap   = albedo ? KTX_FALSE : KTX_TRUE;
        ok = ktxTexture2_CompressBasisEx(tex, &params) == KTX_SUCCESS;
        if (ok) {
            const ktx_transcode_fmt_e target = albedo ? KTX_TTF_BC7_RGBA : KTX_TTF_BC5_RG;
            ok = ktxTexture2_TranscodeBasis(tex, target, 0) == KTX_SUCCESS;
        }
        if (ok) outFormat = tex->vkFormat;
    }

    if (ok) {
        ktx_uint8_t* bytes = nullptr;
        ktx_size_t size    = 0;
        ok = ktxTexture2_WriteToMemory(tex, &bytes, &size) == KTX_SUCCESS &&
             bytes != nullptr && size > 0;
        if (ok) {
            out->ktx2.assign(bytes, bytes + size);
            free(bytes);
            out->vkFormat  = outFormat;
            out->dataBytes = static_cast<u64>(tex->dataSize);
            out->ok        = true;
        }
    }

    ktxTexture2_Destroy(tex);
    if (encodeMs) *encodeMs = (utils::nanos() - t0) / MILLION;
    if (!ok) {
        utils::warn("impostor encode: KTX2 encode failed (%s, %s)",
                    albedo ? "albedo" : "rg",
                    compress ? "BC" : "raw");
    }
    return ok;
}

void impostorMetaString(u32 generatorVersion,
                        u32 seed,
                        u32 grid,
                        u32 tile,
                        bool rgba,
                        bool nearBake,
                        char* out,
                        size_t outSize) {
    if (!out || outSize == 0) return;
    snprintf(out,
             outSize,
             "g%u;s%u;p%ux%u@%u;l%u;c%u;%s%s",
             generatorVersion,
             seed,
             grid,
             grid,
             tile,
             kImpostorAtlasLayoutVersion,
             kImpostorAtlasCompressorVersion,
             rgba ? "rgba" : "bc",
             nearBake ? ";near" : "");
}

void impostorCachePaths(u32 species,
                        u32 variant,
                        u32 grid,
                        u32 tile,
                        bool rgba,
                        bool nearBake,
                        ImpostorCachePaths* out) {
    if (!out) return;
    *out = ImpostorCachePaths{};
    const char* sep = utils::platform.seperator;
    snprintf(out->dir, sizeof(out->dir), "%strees%simpostors%s",
             utils::platform.cacheDirectory, sep, sep);
    char base[1024];
    snprintf(base, sizeof(base), "%s%u-%u-%ux%u@%u%s%s",
             out->dir,
             species,
             variant,
             grid,
             grid,
             tile,
             nearBake ? "-near" : "",
             rgba ? "-rgba" : "");
    snprintf(out->albedo, sizeof(out->albedo), "%s-albedo.ktx2", base);
    snprintf(out->normal, sizeof(out->normal), "%s-normal.ktx2", base);
    snprintf(out->depthRough, sizeof(out->depthRough), "%s-depth.ktx2", base);
}

static bool impostorReadFile(const char* path, std::vector<u8>& out) {
    FILE* file = fopen(path, "rb");
    if (!file) return false;
    fseek(file, 0, SEEK_END);
    const long fileSize = ftell(file);
    fseek(file, 0, SEEK_SET);
    if (fileSize <= 0) {
        fclose(file);
        return false;
    }
    out.resize(static_cast<size_t>(fileSize));
    const bool ok = fread(out.data(), 1, out.size(), file) == out.size();
    fclose(file);
    return ok;
}

static bool impostorLoadCacheChannel(const char* path,
                                     const ImpostorCacheExpect& expect,
                                     u32 expectFormat,
                                     ImpostorCacheChannel* out) {
    std::vector<u8> bytes;
    if (!impostorReadFile(path, bytes)) return false;

    ktxTexture2* tex = nullptr;
    if (ktxTexture2_CreateFromMemory(bytes.data(), bytes.size(), 0, &tex) != KTX_SUCCESS) {
        return false;
    }
    bool ok = tex->baseWidth == expect.width && tex->baseHeight == expect.height &&
              tex->numLevels == expect.levels && tex->vkFormat == expectFormat &&
              tex->numLayers == 1 && tex->numFaces == 1 && !tex->isArray &&
              tex->supercompressionScheme == KTX_SS_NONE;
    if (ok && expect.meta && *expect.meta) {
        unsigned len   = 0;
        void* value    = nullptr;
        const size_t wantLen = strlen(expect.meta) + 1u;
        ok = ktxHashList_FindValue(&tex->kvDataHead, "c-game.impostor", &len, &value) ==
                 KTX_SUCCESS &&
             value != nullptr && len == wantLen &&
             memcmp(value, expect.meta, wantLen) == 0;
    }
    if (ok) {
        out->bytes     = std::move(bytes);
        out->width     = tex->baseWidth;
        out->height    = tex->baseHeight;
        out->levels    = tex->numLevels;
        out->vkFormat  = tex->vkFormat;
        out->dataBytes = static_cast<u64>(tex->dataSize);
    }
    ktxTexture2_Destroy(tex);
    return ok;
}

bool impostorCacheLoad(const ImpostorCachePaths& paths,
                       const ImpostorCacheExpect& expect,
                       ImpostorCacheLoaded* out) {
    if (!out) return false;
    *out = ImpostorCacheLoaded{};
    if (!impostorLoadCacheChannel(paths.albedo, expect, expect.albedoFormat, &out->albedo)) {
        *out = ImpostorCacheLoaded{};
        return false;
    }
    if (!impostorLoadCacheChannel(paths.normal, expect, expect.normalFormat, &out->normal) ||
        !impostorLoadCacheChannel(paths.depthRough, expect, expect.depthRoughFormat,
                                  &out->depthRough)) {
        *out = ImpostorCacheLoaded{};
        return false;
    }
    out->totalBytes = out->albedo.dataBytes + out->normal.dataBytes + out->depthRough.dataBytes;
    return true;
}

bool impostorCacheWriteChannel(const char* path, const ImpostorChannelEncode& channel) {
    if (!channel.ok || channel.ktx2.empty()) return false;
    FILE* file = fopen(path, "wb");
    if (!file) return false;
    const bool ok = fwrite(channel.ktx2.data(), 1, channel.ktx2.size(), file) ==
                    channel.ktx2.size();
    fclose(file);
    return ok;
}

}  // namespace engine
