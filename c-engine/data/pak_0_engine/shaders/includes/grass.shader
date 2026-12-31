#ifndef GRASS_SHADER
#define GRASS_SHADER

/*
 * Procedural grass blades (port of game-002's grass pass).
 * --------------------------------------------------------
 * A compute pass scatters "tufts" into a GPU buffer each frame (one per grid
 * cell of a distance-band ring around the camera), and two indirect draws
 * render them: a depth/velocity pre-pass and the scene (G-buffer) pass.  Each
 * blade is generated procedurally in the vertex shader from the tuft record
 * (no vertex buffer), as a quadratic-bezier ribbon.
 *
 * Engine adaptations vs the source pass:
 *   - tuft positions are plain world metres; the vertex shaders subtract the
 *     camera world anchor and render through viewProjectionRender (like
 *     skinned meshes), so blade motion stays precise far from the origin;
 *   - the blade ribbon is drawn as an INDEXED triangle list (this engine's
 *     pipeline helper has no triangle-strip topology).  The vertex ladder is
 *     identical to the strip version - 2 vertices per ring, ring i at
 *     gl_VertexIndex / 2 - so the vertex work is unchanged;
 *   - wind and the player parting reaction come from the same sceneBuffer
 *     fields the instanced props use (AzgaarPropsData), so grass and trees
 *     sway in the same breeze;
 *   - ground height / normal / colour come from the streaming heightmap tiles
 *     and the shared terrain surface chain (terrain_surface.shader), instead
 *     of a rendered terrain proxy target.
 */

#define GRASS_BAND_COUNT 7
#define GRASS_GOLDEN_ANGLE 2.39996323
#define GRASS_FLOOR_NEAR 8.0
#define GRASS_FLOOR_FAR  40.0

// Streaming heightmap geometry (must match HeightmapTerrain.h /
// VulkanHeightmapTerrainPass.cpp): HEIGHTMAP_TEX height samples per tile,
// lifted into a (LATTICE_SEG+1)^2 render lattice of corners.
#define GRASS_HEIGHT_TEX    512.0
#define GRASS_HEIGHT_TEX_I  512
#define GRASS_LATTICE_SEG   511.0
// Texel-space position of lattice corner i: localX = i * size / 511 maps to
// texel space sx = localX / size * (TEX - 1) = i * 511 / 511 = i.
#define GRASS_CORNER_TEXEL (511.0 / GRASS_LATTICE_SEG)

// Player parting (matches the instanced props' reaction so both react alike).
#define GRASS_PUSH_REACH        2.0   // metres of radial falloff
#define GRASS_PUSH_BASE         0.15  // metres of lean while the player stands
#define GRASS_PUSH_SPEED_SCALE  0.05  // extra metres per (m/s)
#define GRASS_PUSH_BEND         0.35  // downward lean per unit of lateral lean
#define GRASS_PUSH_JITTER       0.4   // per-blade randomisation of the lean

// Streaming heightmap tiles the generator may sample (window is 5x5).
#define GRASS_MAX_TILES 32

struct GrassTuft {
    vec4 base;    // xyz world base position, w per-tuft seed
    vec4 shape;   // x height, y width, z bend, w facing
    vec4 color;   // rgb terrain-derived albedo, a coverage (0..1)
    vec4 clump;   // xyz clump normal, w clump hash
    float fade;   // seam cross-fade weight (1 = fully on)
    vec4 push;    // xy current lean, zw previous lean
};

layout(buffer_reference, std430) buffer GrassTuftBufferRef {
    GrassTuft tufts[];
};

// vkCmdDrawIndexedIndirect payload (the blade ladder is drawn through a shared
// unit index buffer, see VulkanGrassPass).
struct GrassDrawIndexedCommand {
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int vertexOffset;
    uint firstInstance;
};

#define GRASS_STAT_STAGES 8

layout(buffer_reference, std430) buffer GrassIndirectRef {
    GrassDrawIndexedCommand commands[GRASS_BAND_COUNT];
    uint counters[GRASS_BAND_COUNT];
    uint stats[GRASS_BAND_COUNT * GRASS_STAT_STAGES];
};

// One streaming heightmap tile: bindless index of its R32F height texture plus
// its world footprint.  Layout matches engine::HeightmapGpuTileInfo.
struct GrassTile {
    uint heightIndex;
    float originX;
    float originZ;
    float sizeMeters;
};

layout(buffer_reference, std430) buffer GrassTileTableRef {
    uint count;
    uint pad0;
    uint pad1;
    uint pad2;
    GrassTile tiles[GRASS_MAX_TILES];
};

// 24 B: recordOffset/blades/segments are packed into one word so seven bands
// fit the 256 B push-constant budget.  Bit layout mirrors GrassBandPc in
// VulkanGrassPass.cpp.
struct GrassBand {
    uint packed;      // bits 0..19 recordOffset, 20..22 blades-1, 23..25 segments-1
    float widthScale;
    float inner;
    float outer;
    float innerFade;
    float outerFade;
};

uint grassBandRecordOffset(GrassBand b) { return b.packed & 0xFFFFFu; }
uint grassBandBlades(GrassBand b) { return ((b.packed >> 20u) & 7u) + 1u; }
uint grassBandSegments(GrassBand b) { return ((b.packed >> 23u) & 7u) + 1u; }

#ifdef GRASS_GEN_PUSH
layout(push_constant) uniform PushConstants {
    GrassTuftBufferRef tufts;
    GrassIndirectRef indirect;
    GrassTileTableRef tileTable;
    uint band;
    uint bladesPerTuft;
    uint segments;
    uint gridCells;
    uint recordOffset;
    uint capacity;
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
    int nestLevel;
    float seamFade;
    float prevCenterX;
    float prevCenterZ;
    float flipWatch;
    uint clearMaskIndex;
    float clearMaskMinX;
    float clearMaskMinZ;
    float clearMaskSizeX;
    float clearMaskSizeZ;
    uint riverMaskIndex;
    float riverMaskMinX;
    float riverMaskMinZ;
    float riverMaskSizeX;
    float riverMaskSizeZ;
};

#else
layout(push_constant) uniform PushConstants {
    GrassTuftBufferRef tufts;
    GrassBand bands[GRASS_BAND_COUNT];
    uint bandCount;
    uint debugMode;
    float windMul;
    float windTimeOverride;
    float depthBiasMax;
    float depthBiasScale;
    float floorMinPx;
    float floorMaxMul;
    float floorFarPx;
    float tCurve;
    float fieldCenterX;
    float fieldCenterZ;
    float lodShape;
    float specNormalBlend;
    float tipPow;
    float seamRamp;
    float tipStart;
    float tipAsym;
    float bendArc;
    float bendDrop;
};
#endif

struct GrassBandWeights {
    float innerFade;
    float outerFade;
    float weightIn;
    float weightOut;
};

GrassBandWeights grassBandWeights(float inner, float outer, float innerFade, float outerFade,
                                  float dist) {
    GrassBandWeights w;
    w.innerFade = innerFade;
    w.outerFade = outerFade;
    w.weightIn  = w.innerFade > 0.0
                ? smoothstep(inner - w.innerFade, inner + w.innerFade, dist)
                : 1.0;
    w.weightOut = w.outerFade > 0.0
                ? 1.0 - smoothstep(outer - w.outerFade, outer + w.outerFade, dist)
                : 1.0;
    return w;
}

struct GrassClump {
    vec2 toCenter;
    vec2 cell;
    float dist;
    float hash;
};

// Nearest "clump centre" of a Worley-like cell grid: tufts pull towards it so
// grass grows in bushes instead of a uniform lawn.
GrassClump grassClump(vec2 worldXZ, float size, float salt) {
    GrassClump c;
    vec2 g = worldXZ / max(size, 0.01);
    ivec2 base = ivec2(floor(g));
    vec2 bestPoint = g;
    ivec2 bestCell = base;
    float bestDist = 1e30;

    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            ivec2 p = base + ivec2(dx, dy);
            vec2 point = vec2(p) + 0.15 + 0.7 * hash2(vec2(p) + vec2(salt, salt * 1.37));
            float d = dot(point - g, point - g);
            if (d < bestDist) {
                bestDist = d;
                bestPoint = point;
                bestCell = p;
            }
        }
    }

    c.toCenter = (bestPoint - g) * size;
    c.cell     = vec2(bestCell);
    c.dist     = length(c.toCenter);
    c.hash     = hash(vec2(bestCell) + vec2(salt * 5.31, salt * 3.19));
    return c;
}

vec3 grassClumpNormal(vec2 cell, float salt) {
    float angle = hash(vec2(cell) + vec2(salt * 3.77, salt * 2.29)) * 6.2831853;
    return normalize(mix(vec3(0.0, 1.0, 0.0), vec3(cos(angle), 0.0, sin(angle)), 0.45));
}

// ── Wind (shared with the instanced props) ────────────────────────────
// sceneBuffer.props.wind: xy = direction (unit), z = speed (rad/s),
// w = strength.  Clock is sceneBuffer.time (ms), the same one the props sway
// on, so blades and tree canopies move together.  prevTime gives the previous
// frame's phase for the velocity pre-pass.
// Draw stages only: the generator does not animate, and the override push
// constant below exists only in the draw push block.

#ifndef GRASS_GEN_PUSH

vec2 grassWindDirection(void) {
    return sceneBuffer.props.wind.xy;
}

float grassWindStrength(void) {
    return sceneBuffer.props.wind.w;
}

float grassWindSwayFrequency(void) {
    return sceneBuffer.props.wind.z;
}

float grassWindTime(void) {
    if (windTimeOverride >= 0.0) return windTimeOverride;
    return float(sceneBuffer.time) * 0.001;
}

float grassWindPrevTime(void) {
    if (windTimeOverride >= 0.0) return windTimeOverride;
    return float(sceneBuffer.prevTime) * 0.001;
}

#endif /* GRASS_GEN_PUSH */

// ── Heightmap surface sampling (generator only) ───────────────────────

#ifdef GRASS_GEN_PUSH

float grassHeightTexel(uint idx, ivec2 c) {
    // sampler2D() wrapper rather than a bare texelFetch: samplerless texture
    // functions need GL_EXT_samplerless_texture_functions.
    return texelFetch(sampler2D(textures[nonuniformEXT(idx)], samplers[SAMPLER_CLAMP_NEAREST]), c, 0)
        .r;
}

// Zero inside roads and settlement footprints, one elsewhere. The mask is
// uploaded by the game with the world and sampled linearly for a soft edge.
float grassClearMask(vec2 worldXZ) {
    if (clearMaskIndex == 0xFFFFFFFFu) return 1.0;
    vec2 uv = (worldXZ - vec2(clearMaskMinX, clearMaskMinZ)) /
              vec2(clearMaskSizeX, clearMaskSizeZ);
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return 1.0;
    return texture(sampler2D(textures[nonuniformEXT(clearMaskIndex)],
                             samplers[SAMPLER_CLAMP_LINEAR]), uv).r;
}

// One inside the carved river channel (near-field RGBA mask uploaded by the
// game, sampled linearly; R is channel coverage, G is terrain wetness).  The
// full-world vegetation mask texel is ~20 m, so its feather still leaves blades
// standing in the water; this one follows the channel footprint at a couple of
// metres.
float grassRiverMask(vec2 worldXZ) {
    if (riverMaskIndex == 0xFFFFFFFFu) return 0.0;
    vec2 uv = (worldXZ - vec2(riverMaskMinX, riverMaskMinZ)) /
              vec2(riverMaskSizeX, riverMaskSizeZ);
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return 0.0;
    return texture(sampler2D(textures[nonuniformEXT(riverMaskIndex)],
                             samplers[SAMPLER_CLAMP_LINEAR]), uv).r;
}

// Bilinear fetch of the raw height grid in TEXEL SPACE (texel centres at
// integers), replicating the linear sampler's formula and the clamping of
// engine::latticeBilinear, so the generator lifts exactly the surface the
// terrain pass renders.
float grassGridBilinear(uint idx, vec2 s) {
    const float lim = GRASS_HEIGHT_TEX - 1.0;
    s = clamp(s, vec2(0.0), vec2(lim));
    ivec2 b = ivec2(floor(s));
    b = min(b, ivec2(GRASS_HEIGHT_TEX_I - 2));
    vec2 f  = s - vec2(b);
    float h00 = grassHeightTexel(idx, b);
    float h10 = grassHeightTexel(idx, b + ivec2(1, 0));
    float h01 = grassHeightTexel(idx, b + ivec2(0, 1));
    float h11 = grassHeightTexel(idx, b + ivec2(1, 1));
    float x0  = mix(h00, h10, f.x);
    float x1  = mix(h01, h11, f.x);
    return mix(x0, x1, f.y);
}

// Height of the RENDERED lattice surface at tile-local [0,1]^2.  The terrain
// pass does not draw the raw 512^2 grid: it lifts a 512^2 corner lattice
// (each corner itself bilinearly sampled from the grid) and interpolates
// between corners, so reproducing that two-step sampling is what keeps the
// blade bases flush with the ground.
float grassLatticeHeight(uint idx, vec2 l) {
    vec2 p  = clamp(l, vec2(0.0), vec2(1.0)) * GRASS_LATTICE_SEG;
    vec2 p0 = floor(p);
    p0 = min(p0, vec2(GRASS_LATTICE_SEG - 1.0));
    vec2 f  = p - p0;
    vec2 s0 = p0 * GRASS_CORNER_TEXEL;
    vec2 s1 = (p0 + vec2(1.0)) * GRASS_CORNER_TEXEL;

    float h00 = grassGridBilinear(idx, vec2(s0.x, s0.y));
    float h10 = grassGridBilinear(idx, vec2(s1.x, s0.y));
    float h01 = grassGridBilinear(idx, vec2(s0.x, s1.y));
    float h11 = grassGridBilinear(idx, vec2(s1.x, s1.y));
    // Match the terrain's a-d triangle split (see latticeIboEnsure and
    // heightmapTerrainSamplePhysics), rather than bilinearly blending the quad.
    return f.x >= f.y
         ? (1.0 - f.x) * h00 + (f.x - f.y) * h10 + f.y * h11
         : (1.0 - f.y) * h00 + (f.y - f.x) * h01 + f.x * h11;
}

// Geometry normal of the height field at texel-space `s`, from the same
// one-sided / border-aware central differences the terrain pass bakes into its
// lattice corner normals.  `metersPerTexel` converts the height delta to a
// slope.
vec3 grassGridNormal(uint idx, vec2 s, float metersPerTexel) {
    const float invTex = 1.0 / GRASS_HEIGHT_TEX;
    vec2 uvs = (s + 0.5) * invTex;

    float spanX = 2.0 * metersPerTexel;
    float spanZ = 2.0 * metersPerTexel;
    float hC    = grassGridBilinear(idx, s);
    float hL, hR, hD, hU;

    if (uvs.x < invTex) {
        hL = hC;
        hR = grassGridBilinear(idx, s + vec2(1.0, 0.0));
        spanX = metersPerTexel;
    } else if (uvs.x > 1.0 - invTex) {
        hR = hC;
        hL = grassGridBilinear(idx, s - vec2(1.0, 0.0));
        spanX = metersPerTexel;
    } else {
        hL = grassGridBilinear(idx, s - vec2(1.0, 0.0));
        hR = grassGridBilinear(idx, s + vec2(1.0, 0.0));
    }
    if (uvs.y < invTex) {
        hD = hC;
        hU = grassGridBilinear(idx, s + vec2(0.0, 1.0));
        spanZ = metersPerTexel;
    } else if (uvs.y > 1.0 - invTex) {
        hU = hC;
        hD = grassGridBilinear(idx, s - vec2(0.0, 1.0));
        spanZ = metersPerTexel;
    } else {
        hD = grassGridBilinear(idx, s - vec2(0.0, 1.0));
        hU = grassGridBilinear(idx, s + vec2(0.0, 1.0));
    }

    float nx = (hL - hR) / spanX;
    float nz = (hD - hU) / spanZ;
    float inv = inversesqrt(nx * nx + 1.0 + nz * nz);
    return vec3(nx * inv, inv, nz * inv);
}

// Ground at world (x, z): height + geometry normal, from whichever streaming
// tile covers the point.  False when no tile does (outside the loaded window).
bool grassSurfaceAt(vec2 xz, out float height, out vec3 normal) {
    uint count = min(tileTable.count, uint(GRASS_MAX_TILES));
    for (uint i = 0u; i < count; i++) {
        GrassTile t = tileTable.tiles[i];        if (t.heightIndex == 0u || t.sizeMeters <= 0.0) continue;

        vec2 l = (xz - vec2(t.originX, t.originZ)) / t.sizeMeters;
        if (l.x < 0.0 || l.x > 1.0 || l.y < 0.0 || l.y > 1.0) continue;

        height = grassLatticeHeight(t.heightIndex, l);
        vec2 s = l * (GRASS_HEIGHT_TEX - 1.0);
        normal = grassGridNormal(t.heightIndex, s, t.sizeMeters / (GRASS_HEIGHT_TEX - 1.0));
        return true;
    }
    height = 0.0;
    normal = vec3(0.0, 1.0, 0.0);
    return false;
}
#endif /* GRASS_GEN_PUSH */

#ifdef GRASS_VERTEX_HELPERS
struct GrassVertexRef {
    GrassTuft tuft;
    uint bladeIndex;
    uint vertexInBlade;
    uint segments;
    uint coarseSegments;
    float widthScale;
    float lodBlend;
    float lodDist;
    bool valid;
};

struct GrassBlade {
    vec3 offset;
    vec3 normal;
    float t;
    float tint;
};

float grassHash(float seed, uint index, float salt) {
    return hash(vec2(seed * 0.617 + float(index) * 1.137 + salt,
                     seed * 1.713 - float(index) * 2.719 + salt * 3.17));
}

// Map (gl_DrawID, gl_VertexIndex, gl_InstanceIndex) onto a tuft + blade +
// position along the blade, and resolve the LOD blend against the neighbouring
// band (segment count + width) so the ring transitions cross-fade instead of
// popping.
GrassVertexRef grassResolveVertex(void) {
    GrassVertexRef r;
    r.valid = false;
    r.segments = 1u;
    r.coarseSegments = 1u;
    r.widthScale = 1.0;
    r.lodBlend = 0.0;
    r.lodDist = 0.0;
    r.bladeIndex = 0u;
    r.vertexInBlade = 0u;
    r.tuft = GrassTuft(vec4(0.0), vec4(0.0), vec4(0.0), vec4(0.0, 1.0, 0.0, 0.5), 1.0, vec4(0.0));

    if (gl_DrawID >= bandCount) return r;

    GrassBand band = bands[gl_DrawID];
    uint bandSegments = grassBandSegments(band);
    uint vertsPerBlade = 2u * (bandSegments + 1u);
    if (uint(gl_VertexIndex) >= vertsPerBlade) return r;

    uint bandBlades  = grassBandBlades(band);
    uint tuftIndex   = gl_InstanceIndex / bandBlades;
    r.tuft           = tufts.tufts[grassBandRecordOffset(band) + tuftIndex];
    r.bladeIndex     = gl_InstanceIndex - tuftIndex * bandBlades;
    r.vertexInBlade  = uint(gl_VertexIndex);
    r.segments = bandSegments;
    r.widthScale = 1.0;
    r.coarseSegments = bandSegments;
    vec2 rel       = r.tuft.base.xz - vec2(fieldCenterX, fieldCenterZ);
    r.lodDist      = sqrt(dot(rel, rel));

    if (lodShape > 0.0 || seamRamp > 0.0) {
        GrassBandWeights w = grassBandWeights(band.inner,
                                              band.outer,
                                              band.innerFade,
                                              band.outerFade,
                                              r.lodDist);
        float blendOut = (gl_DrawID + 1u < bandCount) ? 1.0 - w.weightOut : 0.0;
        float blend    = blendOut;
        float ratio  = band.widthScale;
        float blendIn = (gl_DrawID > 0u) ? 1.0 - w.weightIn : 0.0;
        if (blendIn > blend) {
            blend = blendIn;
            ratio = 1.0 / max(bands[gl_DrawID - 1u].widthScale, 1e-3);
        }

        r.widthScale = mix(1.0, ratio, clamp(seamRamp, 0.0, 1.0) * blend);

        if (gl_DrawID + 1u < bandCount) {
            GrassBand coarse = bands[gl_DrawID + 1];
            uint coarseSegments = grassBandSegments(coarse);
            if (coarseSegments != bandSegments && lodShape > 0.0) {
                r.coarseSegments = coarseSegments;
                r.lodBlend = lodShape * blendOut;
            }
        }
    }

    r.valid = true;
    return r;
}

// Push the blade bases slightly toward the camera so thin blades cannot be
// rejected by the depth test against the ground they grow out of.  The
// position is anchor-relative (world minus the camera world anchor).
vec3 grassDepthBias(vec3 anchorRelPos) {
    if (depthBiasMax <= 0.0) return anchorRelPos;

    vec3 toCam = cameraAnchorPosition() - anchorRelPos;
    float dist = length(toCam);
    if (dist < 1e-3) return anchorRelPos;

    float bias = min(depthBiasScale * dist, depthBiasMax);
    return anchorRelPos + toCam * (bias / dist);
}

float grassWindSway(vec4 base, uint bladeIndex, float time) {
    if (windMul <= 0.0) return 0.0;
    float perBlade = grassHash(base.w, bladeIndex, 3.0);
    return (0.60 + 0.80 * perBlade)
         * sin(perBlade * 6.2831853 + time * grassWindSwayFrequency()) * windMul;
}

vec3 grassWindOffset(vec4 base, uint bladeIndex, float time) {
    float sway = grassWindSway(base, bladeIndex, time) * grassWindStrength();
    if (sway == 0.0) return vec3(0.0);

    vec2 dir = grassWindDirection();
    return vec3(dir.x * sway, -0.30 * abs(sway), dir.y * sway);
}

// Player parting: `push` is the lean stored per tuft (metres of tip displacement
// per unit blade height), so the displacement scales with the blade.
vec3 grassPushOffset(vec2 push, float seed, uint bladeIndex, float height) {
    float s = length(push);
    if (s <= 0.0) return vec3(0.0);

    float jitter = (1.0 - GRASS_PUSH_JITTER) + 2.0 * GRASS_PUSH_JITTER * grassHash(seed, bladeIndex, 7.0);
    return vec3(push.x, -GRASS_PUSH_BEND * s, push.y) * (jitter * height);
}

// Keep thin/far blades at least a few pixels wide, otherwise they alias into a
// shimmering moire the TAA cannot stabilise.
vec3 grassWidthFloor(vec3 sideDir, uint side, float localWidth, float lodDist) {
    if (floorMinPx <= 0.0 || lodDist <= 1e-3) return vec3(0.0);

    float pxPerMeter = sceneBuffer.cameras[0].projection[0][0] * sceneBuffer.cameras[0].viewport.x
                     * 0.5 / lodDist;
    float targetPx   = floorFarPx > 0.0
                     ? mix(floorMinPx, floorFarPx,
                           smoothstep(GRASS_FLOOR_NEAR, GRASS_FLOOR_FAR, lodDist))
                     : floorMinPx;
    float delta = min(targetPx / pxPerMeter - localWidth, floorMaxMul * localWidth);
    if (delta <= 0.0) return vec3(0.0);

    return sideDir * ((side == 0u) ? -0.5 * delta : 0.5 * delta);
}

// One blade: a quadratic bezier ribbon from the tuft base, `t` along its
// length, `vertexInBlade` picking (ring, side) of the indexed ladder.
GrassBlade grassBlade(GrassTuft tuft, uint bladeIndex, uint segments, uint coarseSegments,
                      float lodBlend, uint vertexInBlade, float widthScale, float lodDist,
                      float time, vec2 push) {
    uint stepIndex = vertexInBlade / 2u;
    uint side = vertexInBlade % 2u;
    float u = float(stepIndex) / float(segments);
    float coarse = round(u * float(coarseSegments)) / float(coarseSegments);
    float s = pow(mix(u, coarse, lodBlend), tCurve);
    float last = float(segments - 1u) / float(segments);
    float sLast = pow(last, tCurve);
    float t = segments > 1u && tipStart > 0.0
            ? (s <= sLast ? s * tipStart / max(sLast, 1e-4)
                          : tipStart + (s - sLast) * (1.0 - tipStart) / max(1.0 - sLast, 1e-4))
            : s;

    float h0 = grassHash(tuft.base.w, bladeIndex, 0.0);
    float h1 = grassHash(tuft.base.w, bladeIndex, 1.0);
    float h2 = grassHash(tuft.base.w, bladeIndex, 2.0);
    float h3 = grassHash(tuft.base.w, bladeIndex, 4.0);

    float height = tuft.shape.x * (0.70 + 0.60 * h0);
    float width = tuft.shape.y * widthScale;
    float bend = clamp(tuft.shape.z * (0.55 + 0.90 * h1), 0.0, 1.1);
    float facing = tuft.shape.w + float(bladeIndex) * GRASS_GOLDEN_ANGLE + (h2 - 0.5) * 0.7;

    vec3 sideDir = vec3(cos(facing), 0.0, sin(facing));
    vec3 up = vec3(0.0, 1.0, 0.0);
    vec3 leanDir = vec3(sideDir.z, 0.0, -sideDir.x);

    vec3 wind = grassWindOffset(tuft.base, bladeIndex, time) * height;
    vec3 move = grassPushOffset(push, tuft.base.w, bladeIndex, height);

    float arc   = bendArc * (0.55 + 0.90 * h3);
    float droop = min(bendDrop * bend * (0.70 + 0.60 * h3), 0.92);

    vec3 p1 = up * (height * 0.5) + leanDir * (height * bend * arc) + wind * 0.40 + move * 0.45;
    vec3 p2 = up * (height * (1.0 - droop)) + leanDir * (height * bend) + wind + move;

    vec3 curve = 2.0 * (1.0 - t) * t * p1 + t * t * p2;
    vec3 tangent = 2.0 * (1.0 - t) * p1 + 2.0 * t * (p2 - p1);

    float tipT  = clamp((t - tipStart) / max(1.0 - tipStart, 1e-3), 0.0, 1.0);
    float taper = tipPow > 0.0 ? 1.0 - pow(tipT, tipPow) : 1.0;
    float localWidth = width * taper;
    float halfWidth = 0.5 * localWidth;
    vec3 spread = sideDir * ((h2 - 0.5) * 0.30 * height) + leanDir * ((h1 - 0.5) * 0.30 * height);
    vec3 lateral = sideDir * ((side == 0u) ? -halfWidth : halfWidth);
    lateral += sideDir * (tipAsym * (0.5 * width - halfWidth));
    lateral += grassWidthFloor(sideDir, side, localWidth, lodDist);
    if (tuft.fade < 1.0) lateral *= tuft.fade;
    vec3 offset = spread + curve + lateral;

    vec3 ribbon = normalize(cross(normalize(tangent), sideDir));
    ribbon.y = abs(ribbon.y);
    vec3 normal = normalize(mix(ribbon, up, 0.30));

    return GrassBlade(offset, normal, t, h2);
}

#endif /* GRASS_VERTEX_HELPERS */

#endif /* GRASS_SHADER */
