// Shared procedural sky (skybox.frag, water/river reflections).
// Requires globalset.shader (sceneBuffer for the directional light).
// worldDir must be a normalized world-space direction.

// ── Star field helpers ──────────────────────────────────────────────────
float skyHash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

vec3 skyHash33(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}

// One layer of procedural stars.  The direction is quantised into a 3D cell
// grid on the unit sphere; each cell may hold one star at a hashed position.
// The star radius is widened to the pixel footprint (fwidth) so stars stay
// anti-aliased and do not shimmer under TAA.  fwidth is evaluated before any
// divergent branch (derivatives need uniform control flow).
vec3 skyStarLayer(vec3 dir, float scale, float density, float brightness) {
    float pixel = scale * length(fwidth(dir));

    vec3 p    = dir * scale;
    vec3 cell = floor(p);
    vec3 f    = fract(p);

    vec3 rnd = skyHash33(cell);
    if (rnd.x > density) return vec3(0.0);

    vec3 starPos = vec3(0.25) + 0.5 * skyHash33(cell + 19.19);
    float d      = length(f - starPos);
    float radius = max(0.06, pixel * 1.0);
    float core   = smoothstep(radius, 0.0, d);

    // Magnitude distribution: most stars faint, a few bright.
    float mag = pow(skyHash31(cell + 7.31), 4.0);
    // Slight colour variation: blue-white to warm yellow.
    vec3 tint = mix(vec3(0.72, 0.84, 1.0), vec3(1.0, 0.90, 0.74), rnd.y);
    return tint * core * (0.12 + 0.88 * mag) * brightness;
}

vec3 skyStars(vec3 dir) {
    vec3 stars = vec3(0.0);
    stars += skyStarLayer(dir,  90.0, 0.050, 3.2);   // sparse bright stars
    stars += skyStarLayer(dir, 160.0, 0.080, 1.3);   // mid field
    stars += skyStarLayer(dir, 280.0, 0.050, 0.55);  // dense faint field
    return stars;
}

vec3 skyEvaluateDiffuse(vec3 worldDir) {
    // Elevation: 1 at zenith, -1 at nadir
    float elevation = worldDir.y;
    // 0 = day, 1 = night (uploaded by LightSystem from renderer night mode)
    float night = clamp(sceneBuffer.directionalLight.skyParams.x, 0.0, 1.0);

    // ── Procedural blue-sky gradient ──────────────────────────────
    // Blend between a deep zenith blue and a lighter horizon color.
    // Below the horizon we fade into a darker ground colour.

    // Sky colours (linear)
    vec3 zenithColor  = vec3(0.15, 0.35, 0.75);   // deep blue
    vec3 groundColor  = vec3(0.25, 0.28, 0.32);   // muted dark

    // Horizon haze reacts to sun elevation: a bright pale wash while the
    // sun sits low (sunrise/sunset), a clearer bluer haze at noon.  Without
    // this the horizon reads the same white in every sun configuration.
    vec3 sunDirForElev = normalize(-sceneBuffer.directionalLight.direction.xyz);
    float sunElev    = clamp(sunDirForElev.y, 0.0, 1.0);
    float horizonWash = pow(1.0 - sunElev, 1.5);
    vec3 horizonColor = mix(vec3(0.42, 0.60, 0.88),  // clear-noon blue haze
                            vec3(0.72, 0.76, 0.80),  // low-sun bright wash
                            horizonWash);

    float t = clamp(elevation, 0.0, 1.0);
    // Use a pow curve so the transition spends more range near the horizon
    float skyMix = pow(t, 0.5);

    vec3 daySky = mix(horizonColor, zenithColor, skyMix);

    // Below-horizon fade
    float groundFade = smoothstep(0.0, -0.15, elevation);
    daySky = mix(daySky, groundColor, groundFade);

    // ── Night sky gradient ───────────────────────────────────────────────
    vec3 nightZenith  = vec3(0.0006, 0.0011, 0.0030);
    vec3 nightHorizon = vec3(0.0040, 0.0060, 0.0112);
    vec3 nightGround  = vec3(0.0006, 0.0007, 0.0012);
    vec3 nightSky = mix(nightHorizon, nightZenith, skyMix);
    nightSky = mix(nightSky, nightGround, groundFade);

    vec3 skyColor = mix(daySky, nightSky, night);

    // ── Stars ────────────────────────────────────────────────────────────
    // Stars fade out toward the horizon haze and are absent below it.
    float starFade = smoothstep(0.0, 0.20, elevation);
    skyColor += skyStars(worldDir) * night * starFade;

    return skyColor;
}

vec3 skyEvaluate(vec3 worldDir) {
    vec3 skyColor = skyEvaluateDiffuse(worldDir);

    // ── Sun / moon disc ──────────────────────────────────────────────────
    vec3 sunDir = normalize(-sceneBuffer.directionalLight.direction.xyz);
    float sunDot = max(dot(worldDir, sunDir), 0.0);

    // Small, crisp disc: solid core ~0.5deg, tight 0.5-1.0deg AA edge.
    float sunDisc = smoothstep(0.99985, 0.99995, sunDot);
    // Narrow halo hugging the disc (gone by ~8deg), not a wide soft halo.
    float sunGlow = pow(sunDot, 256.0) * 0.2;
    // Wide lobe so the sky visibly brightens in the sun's azimuth even when
    // the sun itself is out of frame (e.g. high noon looking at the horizon).
    float sunLobe = pow(sunDot, 8.0) * 0.12;

    vec3 sunColor = sceneBuffer.directionalLight.color.rgb
                  * sceneBuffer.directionalLight.direction.w;  // intensity
    skyColor += sunDisc * sunColor * 8.0;
    skyColor += sunGlow  * sunColor;
    skyColor += sunLobe  * sunColor;

    return skyColor;
}
