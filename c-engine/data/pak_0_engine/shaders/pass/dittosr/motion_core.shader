// DittoSR's motion checks for one render pixel — GLSL port of motion_core.hlsli.
// Used by motion.comp (and, later, by the upscale at 1x with FUSED_MOTION).
//
// Upstream names its textures through MC_* macros set by the includer; here the
// three slots come straight from the push-constant block (di.iMda,
// di.iPrevMda, di.iPrevMotion), which the caller fills the same way.
//
// uv: this pixel's uv. mda4: its convert-pass texel. lc/lmn/lmx: its encoded
// luma and its 3x3's range (0, 1, 0 when the reactive test is off).
// ax: x the motion's change against its neighbours' (rj), y the disocclusion,
// z the derived reactive mask, w the luma.

void motionCore(vec2 uv, vec4 mda4, float lc, float lmn, float lmx, out vec4 ax) {
    vec2 puv = uv - 0.5 * mda4.xy;
    bool off = any(lessThan(puv, vec2(0.0))) || any(greaterThan(puv, vec2(1.0)));
    if (dc.reset > 0.5 || off) {
        ax = vec4(0.0, 0.0, 0.0, lc);
        return;
    }
    // (the previous frame's motion where this pixel was: changed by over half
    // a pixel more than its neighbours' — another object's — less history, a
    // narrower box. Against the neighbours: the camera speeding up or slowing
    // down changes every pixel's motion alike and cut the whole history;
    // another object's edge changes it here and not a little way off.)
    vec4 pm = dittoSample(di.iPrevMda, puv);
    vec2 dlt = 0.5 * (mda4.xy - pm.xy) * dc.os;
    float rad = clamp(length(dlt), 2.0, 16.0), pdif = 0.0;
    for (int n = 0; n < 4; n++) {
        vec2 nuv = uv + vec2(n == 0 ? rad : n == 1 ? -rad : 0.0,
                             n == 2 ? rad : n == 3 ? -rad : 0.0) * dc.osRcp;
        vec2 nm = dittoSample(di.iMda, nuv).xy;
        vec2 npm = dittoSample(di.iPrevMda, nuv - 0.5 * nm).xy;
        pdif = max(pdif, length(dlt - 0.5 * (nm - npm) * dc.os));
    }
    float rj = smoothstep(0.5, 2.0, pdif);
    // (the disocclusion: where the pixel was, the previous frame's surfaces —
    // even the farthest of the four around it — nearer than this one, and
    // moving otherwise than it: it was hidden behind something that moved
    // away. A turn of the camera, a still scene, or a thin blade the jitter
    // hits one frame and misses the next keep the history.)
    vec4 pn = dittoGatherAlpha(di.iPrevMda, puv);
    float np = min(min(pn.x, pn.y), min(pn.z, pn.w)), nc = mda4.w;
    float nearer = np > 1e-7 ? smoothstep(0.03, 0.15, 1.0 - nc / np) : 0.0;
    float dz = nearer * smoothstep(0.25, 1.0, pdif);
    // (the derived reactive mask, where the game gives none: the luma here
    // against the previous frame's where this pixel was, beyond what the 3x3's
    // own spread explains — the jitter's aliasing of an edge or a blade stays
    // within it; a particle, smoke, a transparency or a flash does not.)
    float rv = 0.0;
    if (dc.autoReactive > 0.0) {
        float lp = dittoSample(di.iPrevMotion, puv).w;
        rv = dc.autoReactive * saturate((abs(lc - lp) - 2.0 * (lmx - lmn) - 0.06) * 5.0);
    }
    ax = vec4(rj, dz, rv, lc);
}
