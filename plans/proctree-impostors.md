# ProcThreeTree impostor plan (runtime-baked tree impostors)

_Add far-distance impostor cards to `azgaar_props`: bake multi-view atlases from
the already-generated tree variants at runtime, compress them with BC formats,
cache them on disk, and draw cards past the mesh LOD tiers._

**Status:** proposed — nothing built yet. Phase 0 not started.

**Related:** `plans/proctree-catalog.md` (Phases A–F done; impostors are listed
there as a deferred renderer extra: "optional, only if the renderer wants them:
impostors, wind, shader presets — not built"), `plans/proctree-port.md`
(generator port; `wind.js`, `leaf-wind.js`, `shader/presets.js` not ported).
Upstream reference: TreeGen Studio docs `docs/guides/impostors.md` at v2.27.0
(`https://raw.githubusercontent.com/SamG-Coder/ProcThreeTree/v2.27.0/docs/guides/impostors.md`),
package `threejs-tree-gen` v2.27.0 ("relightable depth impostors").
No upstream checkout is needed for this workstream; `/tmp2/ptree-src2` was
wiped on 2026-12-27.

## 1. Goal

Trees are rendered as real procedural meshes with three LOD tiers today
(`AzgaarProps.cpp`):

- near → far switch at `PROPS_LOD_SWITCH` = 100 m,
- far → far2 switch at `PROPS_LOD_FAR2_SWITCH` = 250 m,
- dithered cross-fade band `PROPS_LOD_FADE` = 12 m, hysteresis margin 24 m,
- per-species cull caps `kCullDist`: trees 800 m, grass/reed/flower/cactus
  400 m, shrub 180 m, rocks 500 m, buildings/landmarks 2000 m,
- variant pool `kTreeVariants` = 32 per species (48 cached variants in the
  current shipped table + 4 minerals; 114 variant rows).

An **impostor** replaces the distant mesh with one or more textured quads. The
atlas is baked once from the generated variant mesh (a grid of views around the
tree). Per-instance cost becomes a few textured pixels instead of the full tree
mesh, so impostors let us:

- extend tree draw distance past the 800 m cap and fill distant forests,
- keep more trees visible while staying within the mesh/Vulkan prop budget,
- avoid adding more mesh LOD tiers (far3, far4, ...).

**Non-goals:**

- No change to the generator or catalog parity. Impostors are renderer-side;
  `generate()` and the v2.27.0 parity sets stay untouched.
- Impostors do not replace near/far meshes; the mesh tiers stay under the
  impostor switch.
- Not a new tree scatter system. Catalog species remain opt-in (see
  `plans/proctree-catalog.md` §5 question 3).

## 2. What upstream does (reference)

From `docs/guides/impostors.md` (v2.27.0):

| preset | capture | grid / tile | shared textures |
|---|---|---|---|
| Balanced | hemispherical | 5 × 5 @ 192 px | 7.03 MiB |
| Mobile | nearest view | 3 × 3 @ 96 px | 0.63 MiB |
| Dense foliage | adaptive hemisphere | 7 × 7 @ 192 px | 13.78 MiB |
| Full orbit | octahedral sphere | 9 × 9 @ 256 px | 40.5 MiB |
| Ground camera | blended ring | 5 × 5 @ 256 px | 12.5 MiB |
| High detail | hemisphere | 9 × 9 @ 384 px | 91.13 MiB |

- Memory formula: `8 × (grid × tile)²` bytes for both textures; bake temporary
  target `12 × (tile × supersample)²`.
- Capture systems: depth blend hemispherical, octahedral sphere, latitude rows,
  nearest view, 360° ring / ring blend, single billboard.
- Cards fit the plant: 8 stacked strips (16 triangles) or one tight box
  (2 triangles) — 12–24% cheaper than square cards in the upstream test.
- Channels: albedo (sRGB), object-space normals (XY encoded, Z reconstructed),
  linear depth, coverage, roughness. Relight at runtime.
- Playback: frame blending (nearest / 3-neighbour / bilinear / adaptive),
  parallax (off / single / iterative), alpha dither + coverage cutoff, depth
  write (reconstructed surface or flat card).
- Known limits: a single captured depth cannot recover branches hidden behind
  leaves; a camera outside a ring's elevation can expose gaps.

## 3. Design

### 3.1 Bake (GPU, runtime)

- **Input:** the variant mesh already generated and cached in `cache/trees/`
  (`kTreeGeneratorVersion`-keyed), plus its bark/leaf texture ids. No geometry
  regeneration; the bake only renders the existing mesh.
- **Pass:** a new offscreen bake pass that reuses the `azgaar_props` vertex
  layout and mesh buffers, plus a bake fragment variant that writes surface
  channels (albedo RGB, coverage/alpha, object-space normal XY, depth,
  roughness) instead of final lit colour. Render from `grid` fixed views
  (azimuth × elevation) around the variant pivot.
- **Capture setup:** orthographic camera framing the variant AABB; identity
  tint (per-instance biome tint is applied at draw time); alpha cutoff for leaf
  cards; depth 0 at the capture start; two-sided foliage.
- **Relighting:** bake albedo/normal/depth/roughness only and relight the card
  at draw time with the sun + sky + IBL (the sun and time of day move, so baked
  lit colour would be wrong at dawn/dusk). A fixed-sun lit bake is only a cheap
  Phase 0 prototype.
- **Cost:** 5 × 5 @ 192 px = 0.9 MPix per variant, 25 small draws of an
  already-built mesh → milliseconds of GPU time per variant. Bake
  asynchronously, amortised across frames (`viewsPerFrame` style) or during the
  loading screen — never synchronously in a frame.
- **Capture camera:** orthographic first (simple grid math, matches depth 0..1);
  perspective capture is an open question.

### 3.2 Atlas + memory budget

- **Presets:** start with `3 × 3 @ 96` nearest view (0.63 MiB RGBA, ~0.2 MiB
  compressed) for distant forest; add `5 × 5 @ 192` hemispherical blend for a
  closer impostor switch, and `9 × 9 @ 256` octahedral only if flying cameras
  need underside views.
- **Variant budget:** bake lazily per (species, variant); only far-tier variants
  get an atlas (target 1–4 per species, not all 32). LRU evict species/variants
  outside the view range.
- **Memory cap:** default budget via `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB` (start
  ~64 MiB); log per-atlas and total bytes; never exceed the budget silently.
- **Layout:** tile padding 1–4 px; tile origins and sizes multiples of 4 (BC
  block alignment); no mip chain across tile borders (sample one level or build
  tile-local mips).

### 3.3 BC compression

The engine already handles BC formats:

- `utils::imageLoad` (`c-utils/image/Image.cpp`) transcodes KTX2: 1 channel →
  `BC4_R`, 2 channels → `BC5_RG`, else `BC7_RGBA`;
- `vulkanLoadTexture` (`c-engine/renderer/vulkan/resources/VulkanImage.cpp`)
  uploads `image.vkFormat` directly — BC textures already sample natively;
- raw uploads (`createTextureFromRgba` → `rendererUploadTexture`) are RGBA8
  only, so the runtime bake needs an encoder or cached KTX2.

Planned channel layout:

| channel | uncompressed | compressed | saving |
|---|---|---|---|
| albedo RGB + coverage A | 4 B/px | BC7: 1 B/px | 4× |
| normal XY (Z reconstructed in shader) | 4 B/px | BC5: 1 B/px | 4× |
| depth / roughness | 4 B/px | BC4: 0.5 B/px | 8× |

`5 × 5 @ 192` drops from ~7.0 MiB RGBA to ~2.3 MiB; `3 × 3 @ 96` from 0.63 MiB
to ~0.2 MiB. Dozens of far variants then fit in a few MiB.

Caveats to verify:

- BC7 alpha precision is mode-dependent — test dithered cutout thresholds; if
  they are noisy, move coverage to its own BC4 and keep BC7 for RGB.
- BC4 8-bit depth can band in parallax reconstruction; upstream stores 8-bit
  depth too, but test at the LOD switch distance. BC6H (+ HDR radiance) only if
  we ever bake lit/HDR colour.
- `textureCompressionBC` device feature: fine on desktop and Steam Deck; mobile
  GPUs use ASTC/ETC2, and the engine's KTX2 path already targets BC.
- **Encoder:** CPU BC7/BC5/BC4 encoder on the thread pool (roughly tens of ms
  per 0.9 MPix variant) or GPU encode. Store the result as KTX2 under
  `cache/trees/impostors/<species>-<variant>-<preset>.ktx2`, keyed on
  `kTreeGeneratorVersion` + seed + preset + channel layout + compressor version.
  Warm boot loads the KTX2 directly (no bake, no encode).
- Keep an uncompressed RGBA8 debug mode (`ENGINE_AZGAAR_IMPOSTOR_DEBUG`) to
  compare pixels and isolate compression artifacts from shading bugs.

### 3.4 Card draw path

The props pass draws meshes only; it has no billboarded alpha path
(`AzgaarLandmarks.cpp` comment: "the props pass has no billboarded alpha
quads"). Add:

- **Instanced card draw** inside the props pass: per-instance quad attributes
  (position, yaw, scale, atlas index, tile choice) and a 4-vertex quad
  (box card first; 8-strip outline fit later).
- **Per-variant data:** atlas texture ids (albedo / normal / depth), preset and
  grid, switch distance, card outline. Reuse the `PropVariantRange` flag pattern
  used by `PROPS_VARIANT_FLAG_MINERAL` / `_PAGES` / `_FACETS`. Textures are
  indexed through the global descriptor set 0 `textures[id]` (`MAX_IMAGES`
  4096, `globalset.shader`).
- **Shader:** view direction → tile selection (nearest first; bilinear
  hemispherical blend and parallax later), alpha dither/cutout, object-space
  normal XY rotated to world by instance yaw + Z reconstructed, relight with
  sun/sky/IBL, write `outMaterial` roughness/metallic (SSR/composite already
  read it), alpha-masked for the FSR reactive mask.
- **LOD switch:** impostor past far2 (250 m), or a separate
  `PROPS_IMPOSTOR_SWITCH` (~300–350 m). Dithered fade band and hysteresis copied
  from the mesh LOD logic (`PROPS_LOD_FADE` / `PROPS_LOD_CULL_MARGIN`). Extend
  the tree cull cap (currently 800 m) for impostor species.
- **Depth and shadow:** card depth write (reconstructed surface depth or flat
  card depth), shadow-pass card variant, wind sway with previous-frame time
  (same pattern as `azgaar_props_depth.vert` / `_shadow.vert`).
- **Wind:** whole-card top-weighted sway (no leaf-level motion at distance);
  reuses per-instance phase and `swayFactor` + the shared wind vector.
- **Kill switches:** `ENGINE_AZGAAR_IMPOSTORS` (default 0 until Phase 2 ships,
  then 1), `ENGINE_AZGAAR_IMPOSTOR_PRESET`, `ENGINE_AZGAAR_IMPOSTOR_DEBUG`
  (dump atlas via `vulkanSaveImage`), `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB`.

## 4. Phases

### Phase 0 — bake prototype (one variant)

- New offscreen bake pass; render one shipped variant from a 3 × 3 view grid;
  dump the atlas with `vulkanSaveImage`; screenshot the mesh at the same view
  from ~250 m and compare.
- Acceptance: all tiles filled, depth/normal/albedo tiles sane, bake millisecond
  log; no change to the mesh render path.

### Phase 1 — atlas cache + BC compression

- BC encoder + KTX2 writer, versioned `cache/trees/impostors/` cache, warm-boot
  load, uncompressed debug mode, memory accounting log.
- Acceptance: cold boot logs bake+encode time; warm boot reads the cache; total
  atlas bytes within budget; compressed and uncompressed screenshots match
  within compression noise (`vulkanSaveImage` diffs).

### Phase 2 — card draw path

- Instanced card draw in the props pass, nearest-view 3 × 3 preset, box card,
  switch past far2 with dithered fade + hysteresis, tree cull extension, env
  switch.
- Acceptance: `./scripts/run.sh play hidden screenshot /tmp2/impostor.jpg` shows
  trees past the old 800 m cap; no LOD popping in the fade band; boot log clean;
  shipped meshes and generation unchanged.

### Phase 3 — quality

- Hemispherical 5 × 5 blend, parallax steps, strip outline fit, shadows, wind
  sway, depth/TSR/FSR reactive-mask handling, card alpha dither.
- Acceptance: screenshots at 250 m / 350 m / 800 m show no silhouette gaps or
  shadow acne; distant trees look continuous with the mesh tier.

### Phase 4 — budget, lazy bake and tuning

- Lazy bake scheduling on a frame budget, LRU eviction, preset/budget defaults,
  perf validation against the current mesh far path.
- Acceptance: frame time in a far forest is equal or better than the mesh path;
  budget log never exceeds `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB`; docs updated.

## 5. Risks and quirks

- **Hidden geometry.** A single captured depth cannot recover branches behind
  leaves; a camera outside the capture ring can expose gaps (upstream caveat).
  Do not switch to impostors inside the mesh tier where parallax matters.
- **BC artifacts.** BC7 alpha precision for cutouts, BC4 depth banding in
  parallax; keep the uncompressed debug path and compare screenshots.
- **Tile layout.** BC blocks are 4 × 4; tile padding and tile dimensions must
  stay aligned; no mip filtering across tile borders.
- **Descriptor budget.** One texture per channel per atlas; `MAX_IMAGES` is 4096
  and every atlas adds texture ids to the global descriptor set — count against
  the budget.
- **Bake stalls.** Never bake synchronously in a frame; use a job + frame budget
  or the loading screen. Do not bake per frame.
- **Lighting coupling.** Relighting needs baked normals/roughness and the IBL
  environment; a baked lit colour is only valid for one fixed sun.
- **TAA/TSR/FSR.** Alpha-cutout cards and dithered fade need the same color
  rejection / reactive-mask handling as mesh leaf cards; verify motion vectors
  with card sway.
- **Cache invalidation.** Generator version, variant seed, preset, channel
  layout and compressor version all go in the cache key.
- **No shipped regression.** Meshes, variant rows and generation must stay
  identical; impostor rows/flags are additive.

## 6. Open questions

1. Impostor as an extra tier past far2 (recommended) or a replacement for far2?
2. Orthographic vs perspective capture; own grid layout or copy upstream's
   preset grid/tile sizes?
3. Relightable channels vs fixed-sun baked lit colour for the first pass
   (recommended relightable).
4. Which species get atlases: shipped pool only, or opt-in catalog species once
   the catalog scatter decision is made?
5. Default preset and memory budget (start: 3 × 3 @ 96, ~64 MiB).
6. Box card first vs 8-strip outline fit from Phase 0.
7. BC7 alpha for coverage vs dedicated BC4 coverage mask.

## 7. Progress log

_Not started._
