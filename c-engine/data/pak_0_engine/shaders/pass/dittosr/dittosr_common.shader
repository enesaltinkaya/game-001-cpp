// DittoSR — GLSL port of upstream's common.hlsli, in the engine's bindless idiom.
//
// Upstream's HLSL (kept beside this file as the reference) declares one cbuffer
// and per-resource register() bindings. Here:
//   * the constants are a UBO in set 1, field-for-field identical to upstream's
//     `cbuffer C` (same order, same names) so upstream changes diff cleanly;
//   * the images are the engine's bindless pools in set 0, selected by the
//     indices in the push-constant block below;
//   * the storage images are unformatted (the engine's global set declares
//     image2D without a format), so upstream's VKFMT() annotations are simply
//     dropped — the format comes from the bound view, which the host creates.
//
// Upstream's hf/hf3/hf4 (the DITTO_FP16 colour precision) are not ported: the
// engine's Vulkan path is FP32, which is what upstream itself compiles for
// Vulkan. ench()/ycch() are therefore enc()/ycc() — see the defines at the end.

// ---------------------------------------------------------------- constants --
// Field order and names match common.hlsli's `cbuffer C : register(b0)`
// exactly. 61 floats = 244 bytes.
layout(set = 1, binding = 0) uniform DittoConstants {
    vec2 rs;            // render size
    vec2 os;            // output size
    vec2 rsRcp;
    vec2 osRcp;
    vec2 jit;           // FSR's jitterOffset, render pixels
    float ratio;        // output / render width
    float width;        // the narrow Gaussian's width (1.4)
    float alphaRest;    // a stable pixel's share of each new frame at rest (0.1)
    float conf;         // the confidence the narrow estimate is taken alone from (0.3)
    float reset;        // 1: this frame alone
    float gammaRest;    // the history clip width at rest (3)
    float react;        // the reaction to changes (1)
    float reactiveScale;// the game's reactive mask: how far it raises the new frame's share (1)
    float stabStep;     // the stability level's step up each frame a sample lands near the pixel (0.34)
    float depthInverted;// 1: depth 1 = near (reversed-Z)
    vec2 mvScale;       // FSR motion vector -> this frame's uv - the previous one's
    vec2 mvSize;        // the motion vectors' resolution
    vec2 jitCancel;     // removed from the motion (uv) when the vectors carry the jitter
    float preExposure;
    float hdr;          // 1: linear HDR colour; 0: [0, 1] colour
    float exposureScale;// the encoding's exposure multiplier (ini)
    float hasExposure;  // 1: the exposure index holds the game's 1x1 exposure
    float hasReactive;  // 1: the reactive index holds the game's reactive mask
    float debugView;    // see upscale.hlsl's list
    float indicator;    // 1: DittoSR's face in the corner
    float motionGamma;  // the history clip width while moving (0.9 originally)
    float motionShare;  // the new frame's base share while moving (0.3)
    float motionMinMax; // how far the box is held within the samples' min / max while moving (1)
    float antiShimmer;  // the anti-shimmer's strength (0: off)
    float sharpness;    // 0 - 1 (sharpen)
    float changeScale;  // how far the share of the image that changed drives the reaction (1)
    float shareFar;     // the new frame's share x this where no sample landed close (0.6)
    float shareNear;    // ... x this where one did (1.4)
    float encodePower;  // the encoding's power after Reinhard (0.5: sqrt)
    float motionNear;   // shareNear while moving
    float splitClip;    // 1: the history clipped by its low frequencies only
    float history10;    // 1: the history is RGB10A2 - its stores dithered by half a step
    float frameWeight;  // x the new frame's share (1)
    float splitX;       // > 0: the comparison - the sharpening writes left of this column only
    float autoReactive; // the reactive mask DittoSR derives when the game gives none (0: off)
    float autoExposure; // 1: the convert pass measures the exposure
    float historySharpen; // the history's detail made up for its resampling blur, in motion
    float fusedSharpen; // > 0: the upscale sharpens and writes the output itself
    float upBits;       // upscale.hlsl's option bits
    float spare2;
    float depthStab;    // (an experiment, 0: off)
    float farNear;      // the nearness below which a pixel counts as far
    float rampLo, rampHi;
    float spare5, spare6;
    float alphaSlow;    // > 0: the base share in slow motion
    float sharpenMode;  // 0: CAS; 1: RCAS; 2: off
} dc;

// ------------------------------------------------------------------- images --
// The engine's bindless pools are in set 0 (globalset.shader); these select
// which slot each of upstream's registers reads. Unused slots are 0 and never
// touched by the pass that ignores them.
layout(push_constant) uniform DittoIndices {
    // Upstream reuses register numbers between passes (convert's u0 and motion's
    // u0 are both "Out"), so one push block needs one name per *use*, not per
    // register — otherwise two passes write the same image.
    uint iDepth;       // convert t0
    uint iVelocity;    // convert t1
    uint iColor;       // convert t2, motion t2, upscale t2
    uint iHist;        // convert t3, sharpen t0, upscale t0 (the history to read)
    uint iMdaOut;      // convert u0  (the MotionDepthClip it produces)
    uint iChange;      // convert u1
    uint iExposure;    // common t5 (last frame's 1x1 exposure, read-only)
    uint iExposureOut; // convert u2 (this frame's)
    uint iMda;         // motion t1, sharpen t1, upscale t1 (the MotionDepthClip to read)
    uint iMotionOut;   // motion u0
    uint iPrevMda;     // motion t3
    uint iPrevMotion;  // motion t0
    uint iStab;        // sharpen t7, upscale t7 (the stability levels to read)
    uint iOutput;      // sharpen u1, upscale u1 (the game's output)
    // (upscale.hlsl's registers. The read/write pairs are separate names
    // because the upscale reads last frame's history / stability / moments and
    // writes this frame's — different images, ping-ponged per frame.)
    uint iMotion;      // upscale t3 (the motion pass's output, read)
    uint iChangeIn;    // upscale t4 (the 1x1 change, read)
    uint iReactive;    // upscale t6 (the game's reactive mask)
    uint iMom;         // upscale t8 (last frame's luma moments)
    uint iHistOut;     // upscale u0 (the history to write)
    uint iStabOut;     // upscale u2 (the stability levels to write)
    uint iMomOut;      // upscale u3 (the luma moments to write)
    uint pad[3];
} di;

// upstream's one sampler
#define DITTO_SAMPLER samplers[SAMPLER_CLAMP_LINEAR]

// ------------------------------------------------------------- access helpers --
// sampler2D() wrappers rather than bare texelFetch/textureSize: the samplerless
// texture functions need GL_EXT_samplerless_texture_functions (same idiom as
// includes/grass.shader). The filter is irrelevant to a fetch.
vec4 dittoFetch(uint slot, ivec2 p) {
    return texelFetch(sampler2D(textures[nonuniformEXT(slot)], samplers[SAMPLER_CLAMP_NEAREST]), p, 0);
}
vec4 dittoSample(uint slot, vec2 uv) {
    return textureLod(sampler2D(textures[nonuniformEXT(slot)], DITTO_SAMPLER), uv, 0.0);
}
void dittoStore(uint slot, ivec2 p, vec4 v) { imageStore(storageImages[nonuniformEXT(slot)], p, v); }

// D3D's GatherAlpha(sampler, uv): the alpha of the four texels around uv, in
// the order x=(i,j) y=(i+1,j) z=(i,j+1) w=(i+1,j+1). Written out rather than
// as textureGather() because Vulkan leaves textureGather's result undefined
// unless the sampler's filters are NEAREST, and upstream passes its linear
// sampler here. Only the min of the four is ever read, but the order is kept
// so a future reader can compare against D3D's documented behaviour.
vec4 dittoGatherAlpha(uint slot, vec2 uv) {
    ivec2 sz = textureSize(sampler2D(textures[nonuniformEXT(slot)], samplers[SAMPLER_CLAMP_NEAREST]), 0);
    ivec2 lo = ivec2(0);
    ivec2 hi = sz - ivec2(1);
    ivec2 b = ivec2(floor(uv * vec2(sz) - 0.5));
    return vec4(dittoFetch(slot, clamp(b, lo, hi)).w,
                dittoFetch(slot, clamp(b + ivec2(1, 0), lo, hi)).w,
                dittoFetch(slot, clamp(b + ivec2(0, 1), lo, hi)).w,
                dittoFetch(slot, clamp(b + ivec2(1, 1), lo, hi)).w);
}

// ------------------------------------------------------------- HLSL aliases --
// saturate() is HLSL's clamp to [0, 1]; lerp/frac map onto GLSL's mix/fract.
// (lerp really is mix here: dxc lowers HLSL's lerp to SPIR-V's FMix, which is
// GLSL's mix's definition — x*(1-a) + y*a — not the x + a*(y-x) form. Writing
// the latter was tried and is measurably worse against the reference.)
float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec2 saturate(vec2 x) { return clamp(x, vec2(0.0), vec2(1.0)); }
vec3 saturate(vec3 x) { return clamp(x, vec3(0.0), vec3(1.0)); }
vec4 saturate(vec4 x) { return clamp(x, vec4(0.0), vec4(1.0)); }

// HLSL's select(cond, a, b) is component-wise; GLSL's ?: is not.
vec3 dittoSelect(vec3 c) {
    return vec3(c.r > 0.0 ? c.r : 0.0, c.g > 0.0 ? c.g : 0.0, c.b > 0.0 ? c.b : 0.0);
}

// -------------------------------------------------------------------- colour --
float max3(vec3 c) { return max(c.r, max(c.g, c.b)); }

float encExposure() {
    float e = dc.hasExposure > 0.5 ? dittoFetch(di.iExposure, ivec2(0)).x : 1.0;
    return max(e * dc.exposureScale, 1e-8) / max(dc.preExposure, 1e-8);
}

// The game's colour -> DittoSR's domain: [0, 1], roughly perceptual. HDR: x
// pre-exposure removed and exposed, Reinhard by the largest channel, then
// sqrt. NaN and negatives -> 0.
vec3 enc(vec3 c, float e) {
    c = dittoSelect(c);
    if (dc.hdr > 0.5) {
        c = min(c * e, vec3(65000.0));
        c = c / (1.0 + max3(c));
    }
    if (dc.encodePower == 0.5) return sqrt(saturate(c));
    return pow(saturate(c), vec3(dc.encodePower));
}

vec3 dec(vec3 g, float e) {
    vec3 t = saturate(g);
    if (dc.encodePower == 0.5) t = t * t;
    else t = pow(t, vec3(1.0 / dc.encodePower));
    if (dc.hdr > 0.5) {
        t = t / max(1.0 - max3(t), 1.0 / 4096.0);
        t = t / e;
    }
    return t;
}

vec3 ycc(vec3 c) { return vec3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * (c.r - c.b), 0.5 * c.g - 0.25 * (c.r + c.b)); }
vec3 rgb(vec3 y) { return vec3(y.x + y.y - y.z, y.x + y.z, y.x - y.y - y.z); }
float mxc(vec3 y) { return y.x + max(y.z, abs(y.y) - y.z); }

// FP32 only (see the note at the top): upstream's half-precision twins.
#define ench enc
#define ycch ycc

// The indicator: DittoSR's icon in hard pixels, top-left. true: id is one of
// its pixels, c its colour in the game's output domain.
bool indicatorAt(uvec2 id, float e, out vec3 c) {
    c = vec3(0.0);
    uint cell = max(1u, uint(dc.os.y / 720.0));
    ivec2 p = ivec2(id / cell) - 1;
    if (any(lessThan(p, ivec2(0))) || any(greaterThanEqual(p, ivec2(12)))) return false;
    const uint shape[12] = uint[12](0x3FCu, 0x7FEu, 0xFFFu, 0xFFFu, 0xFFFu, 0xFFFu,
                                    0xFFFu, 0xFFFu, 0xFFFu, 0xFFFu, 0x7FEu, 0x3FCu);
    const uint white[12] = uint[12](0u, 0u, 0u, 0u, 0x090u, 0u, 0u, 0x108u, 0x0F0u, 0u, 0u, 0u);
    uint bit = 1u << uint(p.x);
    if ((shape[p.y] & bit) == 0u) return false;
    vec3 pink = mix(vec3(0.965, 0.749, 0.902), vec3(0.910, 0.612, 0.839), float(p.y) / 11.0);
    c = ((white[p.y] & bit) != 0u) ? vec3(1.0) : pink;
    if (dc.hdr > 0.5) c = c * c * (0.3 + 0.7 * c);
    c /= e;
    return true;
}

// A history store: RGB10A2 rounds to 1/1023, so half a step of interleaved
// gradient noise (shifted by the jitter) makes the rounding right on average.
vec4 hstore(uvec2 id, vec3 g, float stab) {
    g = saturate(g);
    if (dc.history10 > 0.5) {
        vec2 p = vec2(id) + dc.jit * 97.0;
        float n = fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
        g = saturate(g + (n - 0.5) / 1023.0);
    }
    return vec4(g, stab);
}
