#pragma once

/* The host side of DittoSR's shader ABI, shared by the diff harness
 * (VulkanDittoSrPass.cpp) and the live chain (VulkanDittoSrChain.cpp).
 *
 * F2 is a plain pair: same size and alignment as GLSL's std140 vec2, without
 * depending on the engine's vec2. */
namespace engine {
struct F2 {
    float x, y;
};

/* Mirrors, field for field, upstream common.hlsli's `cbuffer C` and
 * dittosr_common.shader's `DittoConstants` (61 floats = 244 bytes). Keep the
 * three in step — the diff harness relies on it. */
struct DittoConstants {
    F2 rs, os, rsRcp, osRcp, jit;
    float ratio, width, alphaRest, conf, reset, gammaRest, react, reactiveScale, stabStep, depthInverted;
    F2 mvScale, mvSize, jitCancel;
    float preExposure, hdr, exposureScale, hasExposure, hasReactive, debugView, indicator;
    float motionGamma, motionShare, motionMinMax, antiShimmer, sharpness, changeScale;
    float shareFar, shareNear, encodePower, motionNear, splitClip, history10, frameWeight;
    float splitX, autoReactive, autoExposure, historySharpen, fusedSharpen, upBits, spare2;
    float depthStab, farNear, rampLo, rampHi, spare5, spare6, alphaSlow, sharpenMode;
};

/* dittosr_common.shader's DittoIndices push-constant block. One name per *use*,
 * not per upstream register — see the comment in that file. */
struct DittoIndices {
    u32 iDepth, iVelocity, iColor, iHist, iMdaOut, iChange, iExposure, iExposureOut;
    u32 iMda, iMotionOut, iPrevMda, iPrevMotion, iStab, iOutput;
    u32 iMotion, iChangeIn, iReactive, iMom, iHistOut, iStabOut, iMomOut;
    u32 pad[3];
};

static_assert(sizeof(DittoConstants) == 61 * sizeof(float), "DittoConstants must match the shader UBO");
static_assert(sizeof(DittoIndices) == 24 * sizeof(u32), "DittoIndices must match the push-constant block");
}  // namespace engine
