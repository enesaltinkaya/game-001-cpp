#version 460
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_ARB_shading_language_include : enable

// ── Azgaar props fragment shader (workstream B) ───────────────────────────
// Cheap analytic lighting (Lambert) mirroring the old Azgaar
// pass, plus a Lambert-only Forward+ point/spot accumulation
// (full PBR is overkill at vegetation scale).
// Receives the scene's cascaded sun shadows, screen-space contact shadows
// and screen-space AO (same sources as the terrain/scene passes) so grass
// under tree canopies darkens with the ground instead of staying lit.
// Per-instance tint (biome colour x jitter) is multiplied into the result.
// Species 12 (flowers) gets a radial alpha test (dot look) via the mesh UV.

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;
layout(location = 3) in vec2 inUV;
layout(location = 4) flat in uint inSpecies;
layout(location = 5) flat in uint inTexId;   // texture-array index (0xFFFFFFFF = none)
layout(location = 6) in vec3 inVertColor;    // per-part colour (white = tintable)
layout(location = 7) flat in vec2 inLodRange; // dithered LOD survival interval
layout(location = 8) flat in float inImpostorYaw; // impostor cards: instance yaw
layout(location = 9)  flat in vec3  inImpostorViewDir; // unit camera dir, variant space
layout(location = 10) in vec2       inImpostorQ;       // card-plane coord / radius
layout(location = 11) flat in vec2  inImpostorTile;    // nearest baked tile (col, row)
layout(location = 12) flat in vec2  inImpostorBlend;   // continuous (col, row) grid units
layout(location = 13) flat in vec3  inImpostorTileDir; // nearest tile view dir (toward camera)
layout(location = 14) flat in float inDistanceOpacity; // cull-distance opacity ramp
layout(location = 15) flat in float inWearSeed; // bridge wood: per-instance UV/aging offset

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outNormal;   // oct-encoded world normal (R16G16)
layout(location = 2) out vec4 outMaterial; // roughness, metallic, alphaMask, ao (R8G8B8A8)
layout(location = 3) out vec4 outAlbedo;   // base albedo (R16G16B16A16)

#include "../../includes/utils.shader"
#include "../../includes/globalset.shader"
#include "../../includes/ibl_common.shader"
#include "../../includes/shadow.shader"
#include "../../includes/forwardplus.shader"

// PropPushConstants + impostor atlas helpers (shared with the card vertex
// geometry and the card depth/velocity pre-pass, so tile UVs, tile bases and
// the Bayer cutout rank stay identical across colour and velocity paths).
#include "../../includes/impostor_atlas.shader"

// ---------------------------------------------------------------------------
// IBL sampling (envRotation rotates sample directions so the IBL stays in
// sync with the rotated extracted sun). Diffuse-only — props are matte.
// ---------------------------------------------------------------------------
vec3 sampleEnvironment(vec3 dir, float lod) {
    dir = mat3(sceneBuffer.ibl.envRotation) * dir;
    return textureLod(sampler2D(textures[nonuniformEXT(sceneBuffer.ibl.environmentMapIndex)],
                                samplers[SAMPLER_LINEAR]),
                      directionToEquirectUv(dir),
                      clamp(lod, 0.0, sceneBuffer.ibl.environmentMapMaxLod))
        .rgb;
}

vec3 sampleIrradiance(vec3 dir) {
    dir = mat3(sceneBuffer.ibl.envRotation) * dir;
    return min(texture(samplerCube(cubeTextures[nonuniformEXT(sceneBuffer.ibl.irradianceMapIndex)],
                                   samplers[SAMPLER_LINEAR]),
                       normalize(dir))
                   .rgb,
               vec3(32.0));
}

// ── Mineral / crystal surround ──────────────────────────────────────────
// Upstream rocks/minerals/shader.js derives a soft studio surround from the
// scene's hemisphere light when there is no environment map.  Here the IBL
// environment map is sampled when it is available; otherwise the same window /
// top / horizon pattern is built from the sun colour (sky) and a darker floor
// (ground).  `blur` rises with roughness (0.12..0.8 in upstream).
vec3 mineralSky(vec3 dir, float blur, vec3 sky, vec3 ground) {
    if (sceneBuffer.ibl.enabled != 0u && sceneBuffer.ibl.environmentMapIndex != 0u) {
        float lod = blur * sceneBuffer.ibl.environmentMapMaxLod;
        return sampleEnvironment(dir, lod);
    }
    float turn  = atan(dir.z, dir.x);
    float soft  = 0.06 + 0.5 * blur;
    vec3  c     = mix(ground * 0.3, sky * 0.46, smoothstep(-0.35 - soft, 0.45 + soft, dir.y));
    c *= 1.0 - 0.62 * (1.0 - blur) * (1.0 - smoothstep(0.0, 0.1 + soft, abs(dir.y - 0.04)));
    float window = smoothstep(0.1 - soft, 0.1 + soft, sin(turn * 3.0 + 0.7)) *
                   smoothstep(0.12 - soft, 0.2 + soft, dir.y) * smoothstep(0.98, 0.72, dir.y);
    float top = smoothstep(0.8 - soft, 0.9 + soft, dir.y);
    return c + sky * (0.95 * window + 0.8 * top) * mix(1.0, 0.5, blur);
}

vec3 evaluateSHIrradiance(vec3 N) {
    vec3 rN         = mat3(sceneBuffer.ibl.envRotation) * N;
    const float A0  = PI;
    const float A1  = 2.0 * PI / 3.0;
    const float Y00 = 0.282095;
    const float Y1x = 0.488603;
    vec3 irr        = vec3(0.0);
    irr += sceneBuffer.ibl.shL0_M0.rgb * A0 * Y00;
    irr += sceneBuffer.ibl.shL1_Mp1.rgb * A1 * Y1x * rN.x;
    irr += sceneBuffer.ibl.shL1_Mn1.rgb * A1 * Y1x * rN.y;
    irr += sceneBuffer.ibl.shL1_M0.rgb * A1 * Y1x * rN.z;
    return max(irr, vec3(0.0));
}

void main() {
    // Dithered LOD cross-fade (must match azgaar_props_depth.frag: same
    // screen-anchored noise and gl_FragCoord, so colour and motion vectors
    // discard the same pixels).
    if (lodDitherDiscard(gl_FragCoord.xy, inLodRange)) discard;
    if (inDistanceOpacity <= 0.0) discard;

    // Impostor card tier (plans/proctree-impostors.md Phase 2): the card vertex
    // shader (azgaar_props_impostor.vert) selects a baked view tile and the
    // fragment samples the albedo / normal / depth+roughness atlases here
    // instead of the mesh texture path below.
    const bool isImpostor = pc.lodRole == PROPS_LOD_ROLE_IMPOSTOR;

    /* Jitter compensation for alpha-cutout: undo the UV shift caused by
     * the jittered projection so the discard boundary is pinned to the
     * same WORLD point every frame, regardless of jitter phase.  Without
     * this the hard alpha test below would shift ±0.5px per phase and the
     * TAA would see the edge flicker.  Must match azgaar_props_depth.frag.
     * (Same technique as scene.frag / scene_depth.frag.) */
    vec2 cutUV = inUV;
    if (!isImpostor && inTexId != 0xFFFFFFFFu) {
        vec2 jitterPx = -vec2(sceneBuffer.cameras[0].jitterX, sceneBuffer.cameras[0].jitterY)
                        * sceneBuffer.cameras[0].viewport;
        cutUV += dFdx(inUV) * jitterPx.x + dFdy(inUV) * jitterPx.y;
    }
    // Each bridge gets a different slice of the tileable weathered-timber map.
    vec2 sampleUV = cutUV;
    if (inSpecies == 26u) {
        sampleUV += vec2(inWearSeed * 0.73, fract(inWearSeed * 1.37) * 0.83);
    }

    // Procedural flower alpha test (species 12): keep only a small central
    // disc of the unit-UV quad. Textured GLB flowers already carry their own
    // atlas cutouts, so they must use the texture alpha path below instead.
    if (!isImpostor && inSpecies == 12u && inTexId == 0xFFFFFFFFu) {
        float d = length(cutUV - 0.5);
        if (d > 0.30) discard;
    }

    // Base colour / alpha test BEFORE any lighting: a discarded leaf-card
    // fragment must not pay for the cascade-shadow / contact-shadow samples
    // (and every textured leaf card is ~50% transparent pixels).
    // Base colour: per-instance tint, multiplied by the per-vertex base-color
    // texture when one is assigned (authored .glb species).  The texture lives
    // in the global set 0 `textures` array (globalset.shader), indexed by the
    // per-vertex texId.  Procedural species carry NO_PROPS_TEX (0xFFFFFFFF)
    // and keep the plain tint.
    // Per-part tint mask: a white vertex color marks a part as tintable
    // (leaves / canopy) and receives the per-instance biome tint; a
    // non-white vertex color (trunk) is NOT tinted.  For textured parts the
    // trunk keeps its own base-color texture (brown bark) as-is; for
    // untextured (procedural) parts the vertex color is the actual part
    // colour.
    vec3 albedo;
    vec3 N;
    float impostorRoughness = 0.9;
    float woodRoughness = 0.9;
    // 1 for tintable foliage (white vertex colour), 0 for non-tintable parts.
    // The mask also selects the unflipped relight normal for tree leaf cards,
    // matching the impostor bake (azgaar_impostor_bake.frag keeps authored
    // sky-facing foliage normals on both faces).
    float tintable = 0.0;
    if (isImpostor) {
        // Screen-space mip gradients from the interpolated nearest-tile UV
        // (tile origins are flat, so every tile UV has the same local
        // derivative) and the inverse TAA-jitter shift that keeps the cutout
        // boundary pinned to the same world point every frame.
        vec2 gradX    = dFdx(inUV);
        vec2 gradY    = dFdy(inUV);
        vec2 jitterPx = -vec2(sceneBuffer.cameras[0].jitterX, sceneBuffer.cameras[0].jitterY)
                        * sceneBuffer.cameras[0].viewport;
        vec2 uvShift  = gradX * jitterPx.x + gradY * jitterPx.y;

        vec3 camDir   = inImpostorViewDir;
        vec3 camRight = abs(camDir.y) > 0.99999
                            ? vec3(1.0, 0.0, 0.0)
                            : normalize(cross(vec3(0.0, 1.0, 0.0), camDir));
        vec3 camUp    = cross(camDir, camRight);
        vec3 pointCam = camRight * inImpostorQ.x + camUp * inImpostorQ.y;

        // Parallax: follow the eye ray through the nearest tile's baked depth
        // field (depth is linear across the capture sphere; zE = 1 - 2*depth
        // is the signed offset along the tile view direction, / radius).
        float tShift    = 0.0;
        float zFinal    = 0.0;
        bool  haveDepth = false;
        vec3  q3        = vec3(0.0);
        float denom     = 1.0;
        uint  steps     = min(pc.impostorParallaxSteps, 6u);
        if (steps > 0u) {
            vec3  tileDir = inImpostorTileDir;
            vec3  bRight  = normalize(cross(vec3(0.0, 1.0, 0.0), tileDir));
            vec3  bUp     = cross(tileDir, bRight);
            vec3  v       = vec3(dot(camDir, bRight), dot(camDir, bUp),
                                 dot(camDir, tileDir));
            denom         = max(0.35, v.z);
            q3            = vec3(dot(pointCam, bRight), dot(pointCam, bUp),
                                 dot(pointCam, tileDir));
            vec2  probe   = q3.xy;
            for (uint s = 0u; s < steps; s++) {
                vec2 pf = clamp(vec2(0.5 + 0.5 * probe.x, 0.5 - 0.5 * probe.y),
                                vec2(0.0), vec2(1.0));
                vec2 uv = impostorTileUV(inImpostorTile, pf) + uvShift;
                float cov = textureGrad(
                    sampler2D(textures[nonuniformEXT(pc.impostorAlbedo)], samplers[SAMPLER_LINEAR]),
                    uv, gradX, gradY).a;
                if (cov <= 0.05) break;
                float dep = textureGrad(
                    sampler2D(textures[nonuniformEXT(pc.impostorDepth)], samplers[SAMPLER_LINEAR]),
                    uv, gradX, gradY).r;
                float zE = 1.0 - 2.0 * dep;
                zFinal    = zE;
                haveDepth = true;
                float t   = (zE - q3.z) / denom;
                vec2 next = q3.xy + v.xy * t;
                if (s > 0u) {
                    if (length(next - probe) * 0.5 * float(pc.impostorTile) < 0.5) {
                        probe = next;
                        break;
                    }
                    next = mix(probe, next, 0.65);
                }
                probe = next;
            }
        }
        if (haveDepth) tShift = clamp((zFinal - q3.z) / denom, -1.0, 1.0);

        // Surface hit point along the eye ray (variant-local, / radius).  All
        // tile taps project this same 3D point onto their capture basis.
        vec3 hit   = pointCam + camDir * tShift;
        vec3 albPremul = vec3(0.0);
        vec3 nSum  = vec3(0.0);
        float cov  = 0.0;
        float roughSum = 0.0;

        if ((pc.impostorFlags & 1u) != 0u) {
            // Bilinear frame blend across the four surrounding tiles, weighted
            // by coverage so transparent background texels do not darken the
            // albedo, normals or depth.
            float grid   = float(pc.impostorGrid);
            vec2  bc     = inImpostorBlend;
            float c0     = floor(bc.x);
            float fx     = bc.x - c0;
            float c0m    = mod(c0, grid);
            float c1m    = mod(c0m + 1.0, grid);
            float r0     = clamp(floor(bc.y), 0.0, grid - 1.0);
            float fy     = clamp(bc.y - r0, 0.0, 1.0);
            float r1     = min(r0 + 1.0, grid - 1.0);
            if (r1 == r0) fy = 0.0;
            float w[4]  = {(1.0 - fx) * (1.0 - fy), fx * (1.0 - fy),
                           (1.0 - fx) * fy, fx * fy};
            vec2  tc[4] = {vec2(c0m, r0), vec2(c1m, r0), vec2(c0m, r1), vec2(c1m, r1)};
            for (int i = 0; i < 4; i++) {
                if (w[i] <= 0.0001) continue;
                vec2 frac = clamp(impostorTileFrac(tc[i], hit), vec2(0.0), vec2(1.0));
                vec2 uv   = impostorTileUV(tc[i], frac) + uvShift;
                vec4 a = textureGrad(
                    sampler2D(textures[nonuniformEXT(pc.impostorAlbedo)], samplers[SAMPLER_LINEAR]),
                    uv, gradX, gradY);
                if (a.a <= 0.0) continue;
                vec3 n = OctDecode(textureGrad(
                    sampler2D(textures[nonuniformEXT(pc.impostorNormal)], samplers[SAMPLER_LINEAR]),
                    uv, gradX, gradY).xy * 2.0 - 1.0);
                vec2 dr = textureGrad(
                    sampler2D(textures[nonuniformEXT(pc.impostorDepth)], samplers[SAMPLER_LINEAR]),
                    uv, gradX, gradY).rg;
                float weight = w[i] * a.a;
                albPremul += a.rgb * weight;
                nSum      += n * weight;
                roughSum  += dr.y * weight;
                cov       += weight;
            }
        } else {
            vec2 frac = clamp(impostorTileFrac(inImpostorTile, hit), vec2(0.0), vec2(1.0));
            vec2 uv   = impostorTileUV(inImpostorTile, frac) + uvShift;
            vec4 a = textureGrad(
                sampler2D(textures[nonuniformEXT(pc.impostorAlbedo)], samplers[SAMPLER_LINEAR]),
                uv, gradX, gradY);
            if (a.a > 0.0) {
                vec3 n = OctDecode(textureGrad(
                    sampler2D(textures[nonuniformEXT(pc.impostorNormal)], samplers[SAMPLER_LINEAR]),
                    uv, gradX, gradY).xy * 2.0 - 1.0);
                vec2 dr = textureGrad(
                    sampler2D(textures[nonuniformEXT(pc.impostorDepth)], samplers[SAMPLER_LINEAR]),
                    uv, gradX, gradY).rg;
                float weight = a.a;
                albPremul = a.rgb * weight;
                nSum      = n * weight;
                roughSum  = dr.y * weight;
                cov       = weight;
            }
        }
        if (cov <= 0.0) discard;

        // Card alpha dither: a 4x4 ordered/Bayer threshold spreads the
        // coverage cutout over a narrow band so the blended silhouette
        // resolves smoothly instead of switching hard per texel (screen-
        // anchored, so it is stable under TAA).
        vec2  px   = floor(gl_FragCoord.xy);
        float rank = 4.0 * impostorBayer2(px) + impostorBayer2(floor(px * 0.5));
        float cutoff = float(pc.impostorCutoffMilli) / 1000.0;
        float dither = float(pc.impostorDitherMilli) / 1000.0;
        float threshold = clamp(cutoff + dither * ((rank + 0.5) / 16.0 - 0.5),
                                0.005, 0.995);
        if (cov < threshold) discard;

        albedo = clamp(albPremul / cov, vec3(0.0), vec3(1.0)) * inColor;
        vec3 nLocal = normalize(nSum + vec3(0.0, 1e-6, 0.0));
        float cy = cos(inImpostorYaw);
        float sy = sin(inImpostorYaw);
        N = normalize(vec3(cy * nLocal.x + sy * nLocal.z,
                           nLocal.y,
                           -sy * nLocal.x + cy * nLocal.z));
        impostorRoughness = roughSum / cov;
    } else {
        tintable = step(0.99, min(inVertColor.r, min(inVertColor.g, inVertColor.b)));
        if (inTexId != 0xFFFFFFFFu) {
            /* Sample with the jitter-compensated UV so the colour and the
             * alpha discard below agree on the world point. */
            vec4 tex = texture(sampler2D(textures[nonuniformEXT(inTexId)],
                                        samplers[SAMPLER_LINEAR]), sampleUV);
            // Tint only the tintable (white) parts; non-tintable parts (trunk)
            // keep their own base-color texture (brown bark) unchanged.
            vec3 tint = mix(vec3(1.0), inColor, tintable);
            vec3 texColour = tex.rgb;
            if ((pc.flags & 16u) != 0u) texColour *= inVertColor;
            albedo = tint * texColour;
            // Alpha-masked textures (leaf / flower) discard transparent pixels.
            // HARD test (frameIndex 0) + the UV jitter compensation above:
            // the cutout boundary is pinned to the world point, so in a static
            // scene it is frozen and TAA accumulates fully (a per-frame
            // stochastic dither would instead make every boundary pixel flip
            // between leaf and background, which the TAA's color rejection
            // reads as a disocclusion and resets — full-canopy shimmer).
            // Under motion the velocity buffer (which captures the wind sway)
            // reprojects the edge to where it actually was, so the TAA only
            // reacts at the genuinely moving edge.
            if (stochasticAlphaDiscard(tex.a, 0.5, gl_FragCoord.xy, 0u))
                discard;
        } else {
            // Procedural (no texture): tintable parts get the biome tint,
            // non-tintable parts keep their baked vertex color.
            albedo = mix(inVertColor, inColor, tintable);
        }
        if ((pc.flags & 32u) != 0u && tintable > 0.5) {
            // Snow species share conifer geometry, but only tintable canopy
            // parts become blue-white; bark keeps its authored appearance.
            float lum = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
            vec3 snow = vec3(0.88, 0.93, 1.0) * (0.80 + 0.20 * lum);
            albedo = mix(albedo, snow, 0.90);
        }

        N = normalize(inNormal);
        // The props pipe renders double-sided (noCull), so back faces must
        // store the OUTWARD normal of the visible surface (matches the scene
        // pass).  Without this the G-buffer keeps the front-face normal on
        // back faces, which breaks normal-based consumers (decal GROUND_ONLY
        // check, SSR, ...).
        if (!gl_FrontFacing) N = -N;

        // Timber detail (species 26 = bridge): tangent-space normal and
        // roughness from the tileable wood map.  The cotangent frame comes
        // from screen-space UV/position derivatives, so every box face follows
        // its own grain axis without authored tangents.
        if (inSpecies == 26u && pc.detailNormalTex != 0xFFFFFFFFu) {
            vec4 nr = texture(sampler2D(textures[nonuniformEXT(pc.detailNormalTex)],
                                        samplers[SAMPLER_LINEAR]), sampleUV);
            float upFacing = smoothstep(0.55, 0.95, N.y);
            vec3 mapN = normalize(nr.xyz * 2.0 - 1.0);
            vec3 dp1 = dFdx(inWorldPos);
            vec3 dp2 = dFdy(inWorldPos);
            vec2 duv1 = dFdx(sampleUV);
            vec2 duv2 = dFdy(sampleUV);
            vec3 dp2perp = cross(dp2, N);
            vec3 dp1perp = cross(N, dp1);
            vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
            vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
            float invMax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-10);
            N = normalize(mat3(T * invMax, B * invMax, N) * mapN);
            woodRoughness = clamp(nr.a, 0.5, 0.99);
            // Sun-bleached horizontal deck / rail tops silver slightly while
            // shaded vertical members keep the warm oiled timber hue; the
            // amount varies per bridge so repeated spans do not look cloned.
            float luma = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
            vec3 weathered = mix(albedo, vec3(luma * 0.98, luma * 1.02, luma * 1.10),
                                 0.24 + 0.40 * inWearSeed);
            albedo = mix(albedo, weathered, upFacing * (0.45 + 0.35 * inWearSeed));
            albedo *= 0.86 + 0.24 * fract(inWearSeed * 3.17);
        }
    }
    // Thin double-sided vegetation (grass cards, reed blades, palm fronds,
    // flower heads — species 0/6/9/12, see AzgaarPropSpecies in
    // c-game/game/azgaar/AzgaarProps.h): both faces of a blade face the sky,
    // so both must catch the sun.  The flip above would leave back faces with
    // a down-facing normal (NdotL == 0) and render half of every tuft
    // near-black; light those species with the stored (unflipped) normal on
    // both sides.  Closed solids keep the flipped normal so slab undersides
    // (roof undersides, canopy bottoms) stay unsunlit.  An impostor card's
    // baked normal is the relight normal for the captured view, so it is used
    // as-is on both faces of the card.
    // Tintable tree leaf cards take the same unflipped authored normal: the
    // impostor bake stores it sky-facing on both faces (layout v4), so the
    // mesh tier must relight with it too or the near mesh reads darker than
    // the card at the impostor switch.  Non-tintable parts (trunk / bark)
    // keep the outward flip.
    const bool treeLeafCard =
        tintable > 0.5 &&
        (inSpecies == 1u || inSpecies == 2u || inSpecies == 3u || inSpecies == 4u ||
         inSpecies == 5u || inSpecies == 8u || inSpecies == 27u || inSpecies == 28u ||
         inSpecies == 31u || inSpecies == 37u || inSpecies == 38u || inSpecies == 39u);
    vec3 Nlight =
        isImpostor
            ? N
            : (treeLeafCard || inSpecies == 0u || inSpecies == 6u || inSpecies == 9u ||
               inSpecies == 12u)
                  ? normalize(inNormal)
                  : N;
    vec3 V = normalize(sceneBuffer.cameras[0].position.xyz - inWorldPos);

    vec3 sunDir   = normalize(-sceneBuffer.directionalLight.direction.xyz);
    vec3 sunColor = sceneBuffer.directionalLight.color.rgb
                  * sceneBuffer.directionalLight.direction.w;

    // ── Canopy light compensation ────────────────────────────────────────────
    // A generated tree's crown is thousands of thin, randomly oriented,
    // alpha-masked cards.  Three properties of this engine's lighting make them
    // read far darker and cooler than the ez-tree viewer the generator is ported
    // from:
    //   * LightSystem stores the sun as (colour / |colour|) x min(|colour|, 5).
    //     For the current IBL that divides by the norm (9.78) instead of the
    //     strongest channel (5.85), so the sun lands at ~2.85 where the
    //     reference viewer's intensity-5 sun is ~5.0;
    //   * that extracted sun is neutral-to-cool (~0.57,0.57,0.60), while the
    //     reference deliberately lights its trees with a warm 0xffe5b0 sun;
    //   * the cascaded shadow map resolves the cards against each other, so the
    //     canopy interior self-shadows to black (the reference's 512px shadow map
    //     cannot resolve them at all, so its leaves stay lit).
    // All three are world-wide grade choices, so instead of re-lighting the whole
    // scene they are compensated here, for the canopy species only.  Grass (0),
    // reeds (9) and flowers (12) are ground-level and tuned separately, and the
    // solid props (rock, hut, tower, dock, ...) must keep the scene's lighting
    // exactly.  Dead tree (8) is bare bark, so it is excluded too.
    // Tuned against the reference screenshot; see plans/eztree-port.md §9.
    bool   isCanopy       = (inSpecies >= 1u && inSpecies <= 6u) || inSpecies == 10u ||
                            inSpecies == 29u ||  // shrub far LOD
                            inSpecies == 27u || inSpecies == 28u ||  // far2 LOD tiers
                            (inSpecies >= 37u && inSpecies <= 39u);  // snow conifer LODs
    // Restores the sun the norm-division costs, then scaled down from 2.1 to
    // 1.4 because tintable leaf cards now relight with the unflipped sky-facing
    // normal on both faces (same as the impostor bake), which recovers the
    // back-face sun the old flip removed.
    const float kCanopySunGain   = 1.4;
    const vec3  kCanopySunTint   = vec3(1.0, 0.90, 0.70);  // the reference's warm sun
    const float kCanopyShadowLift = 0.6;  // stop the crown self-shadowing to black
    // Warmed from (1.0, 0.95, 0.62): with the unflipped leaf normals both faces
    // sample sky ambient, so the fill is bluer than before; pull the blue back
    // to keep the tuned canopy warmth (reference R-B ~ +48).
    const vec3  kCanopyAmbientTint = vec3(1.0, 0.95, 0.35);  // warm the fill
    if (isCanopy) sunColor *= kCanopySunTint * kCanopySunGain;

    float NdotL = max(dot(Nlight, sunDir), 0.0);

    // Shadows: cascaded directional (trees / props cast onto the vegetation)
    // multiplied by screen-space contact shadows.  Same sources as the
    // terrain / scene passes, so grass under a canopy darkens with the
    // ground instead of staying fully lit.
    vec4 shadowFull     = sampleShadowFull(inWorldPos, N);
    float contactShadow = sampleContactShadow();
    vec3 shadow         = shadowFull.rgb * contactShadow;

    // A canopy is thousands of thin, overlapping cards, so the cascaded shadow
    // map resolves them against each other and the interior reads as fully
    // occluded.  Lifting the sun shadow keeps the dappled pattern (it is a
    // relative variation) without crushing the crown to black.
    if (isCanopy) shadow = mix(shadow, vec3(1.0), kCanopyShadowLift);

    // Ambient / IBL — keep this matched with scene.frag.  Ambient comes
    // exclusively from the IBL resource (irradiance / SH / equirect
    // fallback) sampled with the visible-surface normal, diffuse-only:
    // props are matte. With IBL disabled there is no fill at all.
    vec3 ambientDiffuse = vec3(0.0);
    if (sceneBuffer.ibl.enabled != 0u) {
        vec3 irradiance;
        if (sceneBuffer.ibl.irradianceMapIndex != 0u)
            irradiance = sampleIrradiance(N);
        else if (sceneBuffer.ibl.hasSH != 0u)
            irradiance = evaluateSHIrradiance(N);
        else
            irradiance = sampleEnvironment(N, sceneBuffer.ibl.environmentMapMaxLod);
        ambientDiffuse = irradiance * albedo / PI * sceneBuffer.ibl.intensity;
    }

    // Leaf cards are thin and overlap heavily, so a large share of the canopy is
    // ambient-only.  That ambient comes from the sky IBL, which leaves the crown
    // cooler than the reference's warm yellow-green; real canopies also get warm
    // multiple scattering between leaves, which single-bounce IBL does not model.
    if (isCanopy) ambientDiffuse *= kCanopyAmbientTint;

    // Shadow darkening: reduce IBL in cascade-shadowed areas.  Use only the
    // cascade shadow (not contact shadows, which are screen-space and would
    // suppress IBL everywhere on the ground).  At grazing angles (NdotL → 0)
    // self-shadowing in the shadow map is an artifact (orthogonal faces
    // shadowing each other) — preserve the ambient fill for those faces so
    // they do not go pitch black.  Same behaviour as scene.frag.
    vec3 shadowDarkFactor = mix(vec3(1.0), vec3(1.0 - SHADOW_DARKNESS), vec3(1.0 - shadowFull.rgb));
    shadowDarkFactor      = mix(shadowDarkFactor, vec3(1.0), smoothstep(0.3, 0.0, NdotL));

    // ── Mineral / crystal material (upstream rocks/minerals/shader.js) ───
    // Matte vegetation by default.  Mineral variants (the per-variant
    // PROPS_VARIANT_FLAG_MINERAL bit) take the crystal look: Fresnel
    // reflections and metal F0 against the environment, plus the gem body term
    // that lets light bounce through clear faces.  The look's clarity /
    // metalness / roughness uniforms drive the terms.
    const bool isMineral = (pc.flags & 2u) != 0u;
    float mineralGem          = 0.0;
    float mineralRoughness    = 0.9;
    float mineralMetallic     = 0.0;
    vec3  mineralBody         = vec3(0.0);
    vec3  mineralDirectSpec   = vec3(0.0);
    vec3  mineralIndirectSpec = vec3(0.0);
    if (isMineral) {
        const bool  pages  = (pc.flags & 4u) != 0u;
        const bool  facets = (pc.flags & 8u) != 0u;
        mineralRoughness   = clamp(pc.mineralRough, 0.04, 1.0);
        mineralMetallic    = clamp(pc.mineralMetal, 0.0, 1.0);
        const float facing = clamp(dot(N, V), 0.0, 1.0);
        // Pages: only the crystal-face atlas half (rows 0..0.5) carries gem
        // light; massive/solid layouts glow evenly.
        const float pageMask = pages ? step(inUV.y, 0.5) : 1.0;
        mineralGem = clamp(pc.mineralClarity, 0.0, 1.0) * pageMask * (1.0 - mineralMetallic);
        const vec3 mF0 = mix(vec3(0.045), albedo, mineralMetallic);
        const vec3 mF  = mF0 + (1.0 - mF0) * pow(1.0 - facing, 5.0) * (1.0 - mineralRoughness);
        const vec3 studioSky    = sceneBuffer.directionalLight.color.rgb;
        const vec3 studioGround = studioSky * 0.5;
        const vec3 envReflect =
            mineralSky(reflect(-V, N), mineralRoughness, studioSky, studioGround);
        mineralIndirectSpec =
            envReflect * mF * (1.0 / PI) * mix(2.1, 3.1, mineralMetallic);
        // Light that enters a clear crystal bounces off its far faces.  Each
        // facet looks into a different part of the surround (the palette cell
        // comes from the atlas UV, exactly as upstream).
        const vec3  inDir = refract(-V, N, 0.65);
        const vec3  cell  = inDir * 2.6 + N * 1.7 + inUV.xyx * vec3(9.0, 7.0, 5.0);
        const vec3  back  = facets ? normalize(floor(cell) + 0.5) : normalize(inDir + 0.4 * N);
        const vec3  outDir = reflect(inDir, back);
        const vec3  body   = albedo * (0.75 + 0.25 * albedo);
        const float thin   = pow(1.0 - facing, 2.0);
        const vec3  bodySky = mineralSky(outDir, mix(0.7, 0.12, facets ? 1.0 : 0.0),
                                         studioSky, studioGround);
        const vec3  thinSky = mineralSky(-V, 0.8, studioSky, studioGround);
        mineralBody = mineralGem * (1.0 / PI) *
                      (body * bodySky * 2.4 + albedo * thinSky * thin * 0.9);
        // Sun highlight.  Upstream keeps the specular below a flat white sheet
        // by scaling it with .55 / (.55 + peak).
        const float NdotV = max(dot(N, V), 0.001);
        const vec3  L     = sunDir;
        const vec3  H     = normalize(V + L);
        const float HdotV = max(dot(H, V), 0.0);
        const float D     = DistributionGGX(N, H, mineralRoughness);
        const float G     = GeometrySmith(N, V, L, mineralRoughness);
        const vec3  Fsun  = fresnelSchlick(HdotV, mF0);
        vec3 spec = (D * G * Fsun) / (4.0 * NdotV * NdotL + 0.0001);
        spec *= sunColor * NdotL * shadow;
        const float peak = max(spec.r, max(spec.g, spec.b));
        mineralDirectSpec = spec * (0.55 / (0.55 + peak));
    }

    // Energy-consistent with the PBR passes: the Lambert diffuse integrates
    // to 1/PI, so the direct sun term carries the same /PI that scene.frag
    // and heightmap_terrain.frag apply.  Minerals attenuate their diffuse
    // light and add the bounced gem body on top.
    vec3 directDiffuse   = albedo * (sunColor / PI) * NdotL * shadow;
    vec3 indirectDiffuse = ambientDiffuse * shadowDarkFactor;
    if (isMineral) {
        directDiffuse *= 1.0 - 0.6 * mineralGem;
        indirectDiffuse *= 1.0 - 0.5 * mineralGem;
        indirectDiffuse += mineralBody * shadowDarkFactor;
    }
    vec3 color = indirectDiffuse + directDiffuse +
                 (mineralIndirectSpec + mineralDirectSpec) * shadowDarkFactor;

    // Weathered bridge timber has a broad low-gloss sheen on worn latewood
    // ridges; vegetation and minerals use their own material branches.
    if (inSpecies == 26u && !isImpostor) {
        const vec3 woodF0 = vec3(0.04);
        float NdotV = max(dot(N, V), 0.001);
        vec3 H = normalize(V + sunDir);
        float D = DistributionGGX(N, H, woodRoughness);
        float G = GeometrySmith(N, V, sunDir, woodRoughness);
        vec3 F = fresnelSchlick(max(dot(H, V), 0.0), woodF0);
        vec3 woodSpec = (D * G * F) / (4.0 * NdotV * max(NdotL, 0.001) + 0.0001)
                      * sunColor * NdotL * shadow * 0.35;
        if (sceneBuffer.ibl.enabled != 0u && sceneBuffer.ibl.environmentMapIndex != 0u) {
            vec3 Fenv = fresnelSchlickRoughness(NdotV, woodF0, woodRoughness);
            vec3 env = sampleEnvironment(reflect(-V, N),
                                         woodRoughness * sceneBuffer.ibl.environmentMapMaxLod);
            woodSpec += env * Fenv * sceneBuffer.ibl.intensity * 0.14 * shadowDarkFactor;
        }
        color += woodSpec;
    }

    // Forward+ point/spot lights: Lambert-only accumulation (vegetation is
    // matte, so the specular GGX term is skipped).  Same light-grid source
    // as the terrain / scene passes, so a torch near some trees reads as
    // lit canopies instead of sun-lit green.
    color += evaluateForwardPlusLightsDiffuse(inWorldPos, Nlight, albedo);

    if (any(isnan(color)) || any(isinf(color))) color = vec3(0.0);
    outColor    = vec4(color, inDistanceOpacity); // alpha=1 for opaque props; ramps at the cull edge
    outNormal   = OctEncode(N);
    // Vegetation is matte: high roughness, no metal.  Minerals carry their
    // look's roughness/metalness so SSR and the composite see them.  alphaMask
    // = 1 because leaf/flower textures are alpha-masked (FSR reactive mask).
    outMaterial = vec4(isMineral ? mineralRoughness
                                 : (isImpostor ? clamp(impostorRoughness, 0.04, 1.0)
                                               : (inSpecies == 26u ? woodRoughness : 0.9)),
                       isMineral ? mineralMetallic : 0.0,
                       1.0, 0.0);  // .a = ground flag: props (grass/trees) are not ground, so GROUND_ONLY decals don't paint onto canopies
    outAlbedo   = vec4(albedo, 0.0);
}