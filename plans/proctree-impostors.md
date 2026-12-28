# ProcThreeTree impostor plan (runtime-baked tree impostors)

_Add far-distance impostor cards to `azgaar_props`: bake multi-view atlases from
the already-generated tree variants at runtime, compress them with BC formats,
cache them on disk, and draw cards past the mesh LOD tiers._

**Status:** Phase 0 done — the offscreen bake pass renders one shipped conifer
variant into a 3 × 3 @ 96 atlas (9/9 tiles filled, 12.25 ms one-shot bake) and
the per-LOD triangle counts are on record. Phase 1 done — tile-local mips,
BC7/BC5 KTX2 encoding + versioned cache, warm-boot load, RGBA8 debug/fallback,
`textureCompressionBC` enabled/checked, memory accounting (cold boot 302 ms,
warm boot 0.76–1.56 ms, 330,480 B per 3 × 3 @ 96 atlas incl. mips). Phase 2
done — impostor card draw tier wired: instanced box card over the far2 instance
rows, 3 × 3 nearest-view tile selection, dithered fade into a third LOD
threshold (originally 300 m, corrected in Phase 4 to the 800 m mesh cap so the
cards are an extra tier past the mesh tiers), tree cull extension to 1600 m, 28
atlases (8.82 MiB) queued from the env switch. Phase 3 done — hemispherical 5 × 5 bilinear frame blend,
iterative parallax, camera-facing per-tile projected card, coverage-weighted
channels, ordered-dither alpha cutout, card shadows in the CSM pass, shared
colour/shadow wind sway; new default preset 5 × 5 @ 128 (28 atlases =
43.74 MiB, fits the 64 MiB budget). Phase 4 done — lazy per-variant atlas
requests (nearest tile first, rescan every 10 frames or 32 m), 2 ms/frame
render-thread budget, 2 concurrent encode workers, distance-then-LRU admission
with eviction under the 64 MiB budget, `ENGINE_AZGAAR_IMPOSTORS` default flipped
to 1, and the card switch moved to the old 800 m mesh cap so cards are an extra
800..1600 m tier (493 card instances/frame, +122 k tris, GPU 5.88 ms vs
5.82 ms vs impostors off), and atlases baked from the lowest LOD mesh row
(layout version 4), docs in `docs/tree-impostors.md`.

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
- variant pool cap `kTreeVariants` = 32 per species, active pool
  `g_treeVariantLimit` = 8 (`AzgaarProps.cpp:35, 4146`; env
  `ENGINE_PROCTREE_VARIANTS`); tree groups hold 8 (conifer, deciduous) or 4
  (acacia, palm, dead_tree) variants. The shipped table logs `52 cached,
  0 generated` and `variant table built: 114 rows`.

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

- **Input:** the variant's **lowest-LOD** mesh row of the merged props mesh
  arena (far2 for conifer/deciduous, the row itself for single-LOD trees; the
  same mesh already generated and cached in `cache/trees/`,
  `kTreeGeneratorVersion`-keyed), plus its bark/leaf texture ids. No geometry
  regeneration; the bake only renders the existing mesh. The arena grows and
  retires buffers on a grow (`retireMeshFlush`), so the bake reads the live
  arena on the render thread, never a buffer captured by a job.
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

- **Presets:** start with `3 × 3 @ 96` nearest view (~1 MiB RGBA, ~0.24 MiB
  compressed) for distant forest; add `5 × 5 @ 192` hemispherical blend for a
  closer impostor switch, and `9 × 9 @ 256` octahedral only if flying cameras
  need underside views.
- **Variant budget:** bake lazily per (species, variant). With the default
  `g_treeVariantLimit` = 8 the tree groups hold 28 atlases (conifer 8,
  deciduous 8, acacia 4, palm 4, dead_tree 4): `3 × 3 @ 96` holds all 28 in
  ~7 MiB, `5 × 5 @ 192` needs ~74 MiB and is already over the 64 MiB default.
  So either the preset fits the whole pool, or a rule says which variants get a
  blended atlas (e.g. the 4 authored seeds per species; the extra seeds reuse
  the nearest of them). LRU evict species/variants outside the view range, and
  make an evicted variant fall back to its far2 mesh row — never just vanish.
- **Memory cap:** default budget via `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB` (start
  ~64 MiB); log per-atlas and total bytes; never exceed the budget silently.
- **Layout:** tile padding 1–4 px; tile origins and sizes multiples of 4 (BC
  block alignment); no mip chain across tile borders — build tile-local mips in
  the bake and sample inside the tile.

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
| depth + roughness (RG) | 4 B/px | BC5: 1 B/px | 4× |

One BC4 holds a single channel, so depth and roughness cannot share one BC4.
The three viable packings all cost 3 B/px:

- BC5 (depth, roughness) — 1 B/px;
- two BC4s (depth, roughness) — 0.5 + 0.5 B/px;
- roughness in BC7 alpha and coverage in its own BC4 — 1 + 0.5 + 1 + 0.5 B/px.

`5 × 5 @ 192` (960² px) is three BC textures at 3 B/px = ~2.6 MiB, against
10.5 MiB for three RGBA8 textures (upstream's ~7.0 MiB figure counts their two
textures only); `3 × 3 @ 96` is ~0.24 MiB against ~1 MiB uncompressed. A 64 MiB
budget then holds about 24 `5 × 5 @ 192` atlases, and all 28 tree atlases fit
at `3 × 3 @ 96` in ~7 MiB.

Caveats to verify:

- **Encoder: the full libktx is already built, but the read-only one is
  linked.** `c-game/CMakeLists.txt:30` links `libktx_read.a` (755 symbols, no
  `ktxTexture2_CompressBasis`), and `utils::imageLoad` only decodes. The full
  `libktx.a` sits beside it for both platforms (linux 1028 / win 1351 symbols)
  and exports `ktxTexture2_CompressBasis`, `CompressBasisEx` and
  `ktxTexture2_WriteToNamedFile/WriteToMemory`. Swapping that one link line
  gives the Basis encode + KTX2 write path with no new dependency (static lib,
  unused objects are dropped). `libktx_read.a` already has the writers, which
  covers the uncompressed debug mode. Fall back to a small CPU BC7/BC5/BC4
  encoder only if Basis encode time or BC7 alpha quality is unacceptable.
- **Upload format and mips.** The baked blocks upload with `image.vkFormat` set
  and prebuilt mip sizes. `vulkanLoadTexture` builds mips with a blit when
  `genMips` is set (`VulkanImage.cpp:581`), and a blit chain cannot stay
  block-aligned (`96 → 48 → 24 → 12 → 6 → 3` is not all multiples of 4) — pass
  `genMips = false` and ship **tile-local mips built by the bake**. A single
  level is not an option: a 96 px tile sampled at 800 m aliases, and TSR/TAA
  cannot recover 1-texel tree detail.
- **sRGB comes from the KTX2 header.** With `image.vkFormat` set,
  `vulkanLoadTexture` skips the `nonColor` branch (`VulkanImage.cpp:544-556`).
  The albedo atlas must be `BC7_SRGB`; normal/depth/roughness atlases must be
  `*_UNORM`.
- BC7 alpha precision is mode-dependent — test dithered cutout thresholds; if
  they are noisy, move coverage to its own BC4 and keep BC7 for RGB.
- BC4 8-bit depth can band in parallax reconstruction; upstream stores 8-bit
  depth too, but test at the LOD switch distance. BC6H (+ HDR radiance) only if
  we ever bake lit/HDR colour.
- **`textureCompressionBC` is not enabled.** `Vulkan.cpp:777-792` does not set
  it, and device selection (`Vulkan.cpp:975-1050`) does not check it. BC works
  on desktop today because KTX2 textures already arrive as BC, but the spec
  requires the feature. Set `deviceFeatures.textureCompressionBC = VK_TRUE`,
  check it in selection, and fall back to RGBA8 when absent. Mobile GPUs use
  ASTC/ETC2, and the engine's KTX2 path only targets BC.
- Store the result as KTX2 under
  `cache/trees/impostors/<species>-<variant>-<preset>.ktx2`, keyed on
  `kTreeGeneratorVersion` + seed + preset + channel layout + compressor version.
  Warm boot loads the KTX2 directly (no bake, no encode).
- Keep an uncompressed RGBA8 debug mode (`ENGINE_AZGAAR_IMPOSTOR_DEBUG`) to
  compare pixels and isolate compression artifacts from shading bugs.

### 3.4 Card draw path

The props pass draws meshes only; it has no billboarded alpha path
(`AzgaarLandmarks.cpp` comment: "the props pass has no billboarded alpha
quads"). Add:

- **Instanced card draw** inside the props pass: a 4-vertex quad (box card
  first; 8-strip outline fit later) drawn over the *same* per-tile
  `PropInstance` buffer the mesh tiers upload — no second scatter, no second
  instance stream. Position, yaw and scale come from the instance; the atlas,
  tile selection and the per-instance LOD gate are derived in the shader.
- **Per-variant data:** atlas texture ids (albedo / normal / depth+roughness),
  preset and grid, switch distance, card outline. Reuse the `PropVariantRange`
  flag pattern used by `PROPS_VARIANT_FLAG_MINERAL` / `_PAGES` / `_FACETS`.
  Textures are
  indexed through the global descriptor set 0 `textures[id]` (`MAX_IMAGES`
  4096, `globalset.shader`).
- **Shader:** view direction → tile selection (nearest first; bilinear
  hemispherical blend and parallax later); the tile azimuth is
  `camera azimuth − instance yaw`, because the capture is in variant space and
  instances are yaw-rotated. Alpha dither/cutout (the props fragment shader
  already has the alpha-test branch against `PROPS_VARIANT_FLAG_ALPHA_TEST`),
  object-space normal XY rotated to world by instance yaw + Z reconstructed,
  relight with sun/sky/IBL, write `outMaterial` roughness/metallic
  (SSR/composite already read it), alpha-masked for the FSR reactive mask.
- **LOD switch:** the cards are an **extra** tier past the old tree mesh cap
  (`PROPS_IMPOSTOR_SWITCH` = `kCullDist` trees = 800 m), not a replacement for
  far2. Below the switch the mesh tiers are unchanged (near < 100 m, far
  100..250 m, far2 250..800 m); past it far2 collapses over the fade band and
  the card tier draws the extended 800..1600 m ring. The 4th float of
  `sceneBuffer.props.lod` (`AzgaarProps.cpp:4081`, `{switch, far2, fade, 0}`)
  carries the threshold, and the CPU cull gate has the matching `lodRole`
  branches. `propsLodRange` (`globalset.shader`) partitions the dither noise
  across near `[t1,1)`, far `[t2,t1)`, far2 `[t3,t2)`, impostor `[0,t3)`, mesh
  to impostor `[t3,1)` and far2 fallback `[0,t2)`. Fade half-width and
  hysteresis stay `PROPS_LOD_FADE` / `PROPS_LOD_CULL_MARGIN` (the same
  static_asserts apply). Extending the tree cull cap costs more than one constant: the scatter
  already stores every instance per tile (no scatter change), but the per-tile
  survivor set and uploaded instance buffer scale by area (~4× for 800 → 1600 m
  per tile), and `kCullDist` also drives the tile streaming distance
  (`AzgaarProps.cpp:3092, 3194`).
- **Depth and shadow:** card depth write in the scene pass only (reconstructed
  surface depth or flat card depth). The depth/velocity pre-pass draws card
  rows through a velocity-only pipeline (`azgaar_props_impostor_depth_prepass`)
  that mirrors the colour card geometry and coverage, writes the card's own
  motion vector (previous-frame billboard rebuilt from `Camera.prevPosition`
  and previous wind time), and masks off depth/view-normal writes so contact
  shadow / HiZ keep the background surface behind the card. Shadow-pass card
  variant, wind sway with previous-frame time (same pattern as
  `azgaar_props_depth.vert` / `_shadow.vert`).
- **Wind:** whole-card top-weighted sway (no leaf-level motion at distance);
  reuses per-instance phase and `swayFactor` + the shared wind vector.
- **Kill switches:** `ENGINE_AZGAAR_IMPOSTORS` (default 0 until Phase 2 ships,
  then 1), `ENGINE_AZGAAR_IMPOSTOR_PRESET`, `ENGINE_AZGAAR_IMPOSTOR_DEBUG`
  (dump atlas via `vulkanSaveImage` under `/tmp2`),
  `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB`. Phase 1 also reads
  `ENGINE_AZGAAR_IMPOSTOR_DUMP` (dump only; keeps the BC path on, for
  compressed-vs-uncompressed diffs).

## 4. Phases

### Phase 0 — bake prototype (one variant) — done

- New offscreen bake pass; render one shipped variant from a 3 × 3 view grid;
  dump the atlas under `/tmp2` with `vulkanSaveImage`; screenshot the mesh at
  the same view from ~250 m and compare.
- Also log the per-LOD triangle counts for one tree group: far2 is already a
  0.001 detail factor (`ProcThreeTree.cpp:13`), so a card (2 tris plus an
  alpha-tested fetch) is not obviously cheaper than the far2 mesh — the win is
  distance extension. Get the numbers on record before Phase 2.
- Acceptance: all tiles filled, depth/normal/albedo tiles sane, bake millisecond
  log; no change to the mesh render path.

### Phase 1 — atlas cache + BC compression — done

- BC encoder/transcoder + KTX2 writer, versioned `cache/trees/impostors/`
  cache, warm-boot load, uncompressed debug mode, memory accounting log;
  `textureCompressionBC` enabled and checked with an RGBA8 fallback.
- Acceptance: cold boot logs bake+encode time; warm boot reads the cache; total
  atlas bytes within budget; compressed and uncompressed screenshots match
  within compression noise (`vulkanSaveImage` diffs).

### Phase 2 — card draw path — done

- Instanced card draw in the props pass, nearest-view 3 × 3 preset, box card,
  switch past far2 with dithered fade + hysteresis, tree cull extension, env
  switch.
- Acceptance: `./scripts/run.sh play hidden screenshot /tmp2/impostor.jpg` shows
  trees past the old 800 m cap; no LOD popping in the fade band; boot log clean;
  shipped meshes and generation unchanged.

### Phase 3 — quality — done (strip outline fit deferred)

- Hemispherical 5 × 5 bilinear blend, iterative parallax steps, shadows, wind
  sway, depth/TSR/FSR reactive-mask handling, card alpha dither.
- Card fit uses a tight projected box (per-tile AABB projection preimage); the
  8-strip outline fit is deferred because the tier is instanced — upstream's
  own guidance is one tight box for many trees, 8 strips for a single tree.
- Acceptance: screenshots at 250 m / 350 m / 800 m show no silhouette gaps or
  shadow acne; distant trees look continuous with the mesh tier.

### Phase 4 — budget, lazy bake and tuning — done

- Lazy bake scheduling on a frame budget, LRU eviction, preset/budget defaults,
  perf validation against the current mesh far path.
- Acceptance: frame time in a far forest is equal or better than the mesh path;
  budget log never exceeds `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB`; docs updated.

## 5. Risks and quirks

- **Hidden geometry.** A single captured depth cannot recover branches behind
  leaves; a camera outside the capture ring can expose gaps (upstream caveat).
  Do not switch to impostors inside the mesh tier where parallax matters.
- **BC artifacts.** BC7 alpha precision for cutouts, BC4 depth banding in
  parallax; keep the uncompressed debug path and compare screenshots. Depth and
  roughness take 1 B/px together (BC5 or two BC4s), not the 0.5 B/px one BC4
  can give.
- **BC device support.** Enable and check `textureCompressionBC`; mobile/ASTC
  devices need the RGBA8 fallback.
- **Tile layout.** BC blocks are 4 × 4; tile padding and tile dimensions must
  stay aligned; no mip filtering across tile borders.
- **Descriptor budget.** Three textures per atlas (albedo, normal,
  depth+roughness) = 84 ids for the 28 tree atlases; `MAX_IMAGES` is 4096 and
  every atlas adds texture ids to the global descriptor set — count against
  the budget.
- **Draw-call growth.** The impostor tier adds one instanced draw per
  (tile, species, variant) per pass, like the mesh tiers; batch by atlas if the
  far tile ring makes draw calls the bottleneck.
- **Bake stalls.** Never bake synchronously in a frame; use a job + frame budget
  or the loading screen. Do not bake per frame.
- **Lighting coupling.** Relighting needs baked normals/roughness and the IBL
  environment; a baked lit colour is only valid for one fixed sun.
- **TAA/TSR/FSR.** Alpha-cutout cards and dithered fade need the same color
  rejection / reactive-mask handling as mesh leaf cards. Card pixels write
  their own motion vector in the depth/velocity pre-pass (card depth and
  view-normal stay background, so contact shadow/HiZ are unchanged); re-check
  if the switch moves inside the shadow cascade / ~250 m.
- **Cache invalidation.** Generator version, variant seed, preset, channel
  layout and compressor version all go in the cache key.
- **No shipped regression.** Meshes, variant rows and generation must stay
  identical; impostor rows/flags are additive.

## 6. Open questions

1. Impostor as an extra tier past the mesh cap (chosen: past the 800 m tree mesh
   cap, additive — the mesh tiers below 800 m are untouched).
2. Orthographic vs perspective capture; own grid layout or copy upstream's
   preset grid/tile sizes?
3. Relightable channels vs fixed-sun baked lit colour for the first pass
   (recommended relightable).
4. Which species get atlases: shipped pool only, or opt-in catalog species once
   the catalog scatter decision is made?
5. Default preset and memory budget. `3 × 3 @ 96` fits all 28 tree atlases in
   ~7 MiB and is the safe default; `5 × 5 @ 192` needs ~74 MiB for the whole
   pool, so it only fits in 64 MiB with a per-species atlas selection rule
   (~24 atlases) — pick that rule or raise the budget. **Phase 3 chose**
   `5 × 5 @ 128` (640², 6 mips): 1,638,000 B per atlas, 28 atlases =
   45,864,000 B = 43.74 MiB, so the whole pool fits the default 64 MiB budget
   with no selection rule; `3 × 3 @ 96` remains available through the preset
   env for the nearest-view mobile path.
6. Box card first vs 8-strip outline fit from Phase 0. **Phase 3 chose** the
   tight projected box (AABB projection preimage covers every sampled tile);
   the tier is instanced, and upstream's own guidance is one tight box for many
   trees (8 strips are for a single non-instanced tree). Strip outline fit stays
   a follow-up if the tier ever draws one tree per draw.
7. Channel packing (all 3 B/px): BC5 (depth, roughness), two BC4s, or roughness
   in BC7 alpha with a separate BC4 coverage mask. The last option also drops
   the BC7 alpha precision risk for cutout coverage. **Phase 1 chose** BC7
   (albedo RGBA sRGB) + BC5 (normal XY) + BC5 (depth + roughness): 330,480 B
   total for 3 × 3 @ 96 incl. 4 tile-local mips, alpha MAE 0.00 /255 (max 3)
   against the source (BC7 alpha precision is not a problem at this preset).
8. Encoder route — **answered:** the full `libktx.a` (both platforms)
   exports `ktxTexture2_CompressBasis` and the KTX2 writers; the build only
   linked `libktx_read.a`. Phase 1 links the full archive: UASTC encode
   (`KTX_PACK_UASTC_LEVEL_DEFAULT | FAVOR_BC7_ERROR`) then transcode to BC7/BC5.
   `libktx.a` bundles its own `zstd.c.o`, which collides with the project's
   `libzstd.a`; CMake strips that object from a private copy
   (`build/thirdparty/libktx_nozstd.a`) and KTX resolves the standard `ZSTD_*`
   calls from `libzstd.a`. A standalone CPU BC encoder stays the fallback if
   encode time becomes a problem (5 × 5 @ 192 currently takes ~2.5 s encode).
   `libktx_read.a` is no longer linked.

## 7. Progress log

**Phase 0 done (2026-12-27).**

- New offscreen bake pass `VulkanAzgaarImpostorPass`
  (`c-engine/renderer/vulkan/pass/azgaar_impostor/`), registered right after
  `azgaar_props`; shaders
  `c-engine/data/pak_0_engine/shaders/pass/azgaar_impostor/azgaar_impostor_bake.{vert,frag}`.
  It reads the live props mesh arena through the new
  `vulkanAzgaarPropsGetVariantMesh(species, variant, ...)` accessor and draws one
  variant's near-LOD range from a `grid × grid` orthographic azimuth/elevation
  lattice (elevations −10°..70°, azimuths spaced 360°/grid) into three RGBA8
  atlas attachments:
  - attachment 0: albedo RGB + coverage A (`R8G8B8A8_SRGB`)
  - attachment 1: object-space normal XY (`R8G8B8A8_UNORM`, `xy*0.5+0.5`)
  - attachment 2: linear depth R + roughness G (`R8G8B8A8_UNORM`)
  Depth attachment D32 `LESS`/clear 1.0, double-sided (`noCull`), hard 0.5
  alpha cutout on leaf cards, identity tint.
- Env switches on the game side: `ENGINE_AZGAAR_IMPOSTORS` (enable, default 0),
  `ENGINE_AZGAAR_IMPOSTOR_PRESET` (`<grid>x<grid>@<tile>`, default `3x3@96`),
  `ENGINE_AZGAAR_IMPOSTOR_DEBUG` (dump channel atlases to `/tmp2`).
- Measured on conifer variant 0 (seed 101), 3 × 3 @ 96 px: **12.25 ms**
  one-shot synchronous bake on a transient command buffer, 19,760 tris/view,
  288 × 288 atlas, **9/9 tiles filled** (min 4.6%, mean 5.5% coverage).
  Dumps: `/tmp2/impostor_s1_v0_{albedo,normal,depth}.jpg`; reference screenshot
  `/tmp2/impostor_compare.jpg`. Tiles are upright, silhouettes match the mesh
  tier, the normal atlas varies across bark/foliage, and the depth atlas has
  background 1.0 with covered pixels below 1.0.
- **LOD triangle counts (conifer variant 0):** near 19,760, far 3,630,
  far2 3,256 tris. Group totals (8 variants): near 159,776, far 28,110,
  far2 24,906. far2 is only ~10% cheaper than far — a box card (2 tris) saves
  ~3.2k tris per instance, but the real win is the extended draw distance.
- No mesh render path change: bake requests run only when
  `ENGINE_AZGAAR_IMPOSTORS` is set; the default run takes the normal screenshot
  path cleanly.
- Deliberate Phase 0 shortcuts to replace in Phase 1+: the bake blocks on its
  own transient submit (must become a frame-budgeted async job); no BC encoding
  or KTX2 cache yet; no tile padding / tile-local mips; debug atlas images are
  `noPool` and not sampled.

Plan review folded in earlier (no code): encoder answer (link `libktx.a`), real
atlas count (28 tree atlases from `g_treeVariantLimit` = 8), third LOD threshold
in `propsLodRange`, instance-buffer reuse, tile-local mips required, nearest-LOD
bake source, and the libktx/BC facts checked against the repo.

**Phase 1 done (2026-12-27).**

- **BC encoder + KTX2 writer.** `c-game` now links the full `libktx.a`:
  `ktxTexture2_CompressBasisEx` (UASTC,
  `KTX_PACK_UASTC_LEVEL_DEFAULT | KTX_PACK_UASTC_FAVOR_BC7_ERROR`) then
  `ktxTexture2_TranscodeBasis` to `BC7_SRGB` for the albedo RGBA chain and
  `BC5_UNORM` for the normal / depth+roughness RG chains (RG chains set
  `normalMap = KTX_TRUE` so R/G land in the two BC4 blocks; verified by
  decoding a block: RG 128/200 round-trips as R=128, G=200). The bundled KTX
  `zstd.c.o` collides with the project's `libzstd.a`; `c-game/CMakeLists.txt`
  strips it from a private copy (`build/thirdparty/libktx_nozstd.a`) and KTX
  resolves its nine standard `ZSTD_*` calls from `libzstd.a` (all present in
  1.5.8).
- **Atlas layout + tile-local mips.** Base atlas is `grid*tile` square; each
  tile has 2 px edge-replicated padding (tile origins/sizes stay multiples of
  4). Mips are built per tile, never across borders: albedo uses a
  coverage-weighted RGB average (no dark fringe from transparent background)
  and plain alpha average; normal/depth use the albedo coverage as weights so
  background texels do not pollute the normals/depth. Mip levels stop when a
  dimension would no longer be a multiple of 4: 3 × 3 @ 96 → 288², 4 mips;
  5 × 5 @ 192 → 960², 5 mips. New CPU helpers live in
  `c-engine/renderer/vulkan/pass/azgaar_impostor/ImpostorAtlas.{h,cpp}`.
- **Cache.** Files go to
  `cache/trees/impostors/<species>-<variant>-<g>x<g>@<t>-{albedo,normal,depth}.ktx2`
  (debug/RGBA fallback adds `-rgba`); the KTX2 `c-game.impostor` KV pair holds
  generator version, seed, preset, layout version (1), compressor version (1)
  and mode. Load validates key, vkFormat, dimensions and level count, then taps
  the KTX2 bytes directly into `TextureManager` (no bake, no encode).
- **Async bake + worker encode.** The bake command is submitted non-blocking
  (`vulkanTransientEndAsync`) and polled by fence; readback + mip build run on
  the render thread and UASTC encode + cache write run on a worker thread
  (`utils::threadNew`, joined on completion). No synchronous bake wait in a
  frame. Texture uploads keep their own mips (`createTextureFromData(...
  genMips = false)`).
- **Measured (Radeon, debug build, conifer variant 0):**
  - 3 × 3 @ 96 BC cold boot: bake submit 0.50 ms, fence + readback 41.16 ms
    (Phase 0 measured 12.25 ms for the synchronous bake; the rest is the
    frame-latency wait until the fence is polled), encode 232.67 ms
    (albedo 64.07 / normal 82.29 / depth 86.04 ms), atlas ready in 302.41 ms;
    warm boot cache hit 0.76–1.56 ms (no bake, no encode). Atlas bytes 330,480 B
    (albedo/normal/depth 110,160 B each incl. mips), budget 64 MiB.
  - 5 × 5 @ 192 BC: 3,682,800 B atlas (1,227,600 B per channel, 5 mips),
    encode 2.50 s — so 64 MiB holds ~18 atlases at that preset incl. mips
    (not 24 as the base-level estimate assumed); lazy scheduling is Phase 4.
  - Compression error vs uncompressed source (debug view samples the uploaded
    texture at LOD 0, CPU readback diff): BC7 albedo MAE r=0.24 / g=0.24 /
    b=0.20 / a=0.00 /255, max 42/48/35/3, PSNR 45.37 dB; BC5 normal MAE
    0.49 / 0.63, PSNR 39.09 dB; BC5 depth+rough MAE 0.27 / 0.02, PSNR
    46.64 dB. RGBA8 debug path: MAE 0.00 (PSNR 99), confirming upload/sampling.
    Dumps: `/tmp2/impostor_s1_v0_{albedo,normal,depth}.jpg` (raw padded base)
    and `..._{albedo,normal,depth}_tex.jpg` (uploaded texture sampled by the
    debug view).
- **`textureCompressionBC`.** `deviceFeatures.textureCompressionBC` is enabled
  from the selected device's reported features and logged
  (`vulkanCore: textureCompressionBC enabled`); a device without BC logs a
  warning and the pass falls back to RGBA8 (same layout, `-rgba` cache files).
- **Memory accounting / budget.** Per-atlas and total bytes (incl. mips) are
  logged against `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB` (default 64); an atlas that
  would exceed the cap is refused with a warning instead of silently
  over-allocating. `ENGINE_AZGAAR_IMPOSTOR_PRESET` still supports
  `<grid>x<grid>@<tile>`; tiles are rounded to multiples of 4.
- **Kill switches:** `ENGINE_AZGAAR_IMPOSTORS` (default 0),
  `ENGINE_AZGAAR_IMPOSTOR_PRESET`, `ENGINE_AZGAAR_IMPOSTOR_DEBUG` (RGBA8 +
  dump), `ENGINE_AZGAAR_IMPOSTOR_DUMP` (dump only, BC stays on),
  `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB`.
- **Fixed in passing:** `utils::imageLoadFromData` / `imageLoadKtx` created the
  KTX2 without `KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT`, so already-BC KTX2
  files (no transcode) dereferenced a null `pData`; both loaders now request
  image data explicitly.
- No mesh/scatter/generation changes; Phase 2 (card draw path) not started.

**Phase 2 done (2026-12-27).**

- **Card draw path.** `VulkanAzgaarPropsPass` gains an `azgaar_props_impostor`
  pipe: the new vertex shader
  `c-engine/data/pak_0_engine/shaders/pass/azgaar_props/azgaar_props_impostor.vert`
  draws one instanced, non-indexed quad per impostor range (6 vertices,
  corner from `gl_VertexIndex`) over the same per-tile `PropInstance` buffer the
  mesh tiers upload — no second scatter or instance stream. It shares
  `azgaar_props.frag`; the push-constant block grew 64 → 96 B (three atlas
  texture ids + grid + tile) in both vertex shaders and the fragment shader.
- **Card geometry.** Tight box around the baked variant AABB projected onto the
  nearest tile's view axes (support function; not the full square), billboarded
  to the camera around Y and tilted to the selected tile's elevation. Nearest
  tile: `col = round((camera azimuth − instance yaw) / (360°/grid))`, row by
  camera elevation (−10°/30°/70° at grid 3). Tile UVs map the box onto the tile
  content sub-rect; tile-local mips are sampled inside the tile. Whole-card
  top-weighted wind sway reuses the instance phase / sway factor; `visScale
  0` collapses the quad when the dithered interval is empty.
- **Fragment relight.** `lodRole == PROPS_LOD_ROLE_IMPOSTOR` samples BC7 albedo
  (0.5 alpha cutout, per-instance tint), octahedral normal rotated by instance
  yaw, and depth+roughness (roughness written to `outMaterial`); lighting,
  canopy compensation, shadows, IBL, forward+ and the G-buffer writes are the
  shared mesh path (`alphaMask = 1` for the FSR reactive mask).
- **Third LOD threshold.** `PROPS_IMPOSTOR_SWITCH` = 300 m is pushed in
  `props.lod.w` (0 when impostors are off, so the old behaviour is unchanged).
  `propsLodRange` now partitions the dither noise across four tiers: near
  `[t1,1)`, far `[t2,t1)`, far2 `[t3,t2)`, impostor `[0,t3)`; role 6
  (`MESH_TO_IMPOSTOR`, `[t3,1)`) lets a single-tier tree mesh die at the switch,
  and role 7 (`FAR2_FALLBACK`, `[0,t2)`) keeps the far2 mesh visible when a
  variant has no atlas, so nothing vanishes past the switch. The CPU cull gate
  needs no new hysteresis branch: card and far2 mesh share the far2 instance
  rows, which are already kept uploaded from `FAR2_SWITCH − margin` out to the
  cap.
- **Species and atlas queue.** Rows that feed cards: 27 CONIFER_FAR2 ← baked
  from 1 CONIFER, 28 DECIDUOUS_FAR2 ← 3 DECIDUOUS, and the single-tier trees
  5 ACACIA, 6 PALM, 8 DEAD_TREE ← baked from themselves. `azgaarPropsInit`
  queues one bake/warm load per active variant (28 atlases at the default
  pool: 4 + 4 + 4 + 8 + 8); each is 330,480 B → 9,253,440 B = 8.82 MiB of the
  64 MiB budget. Warm boot loads each in ~1 ms; cold boot of all 28 takes
  ~8 s of worker encodes queued one per render frame.
- **Cull extension.** When all active variants of a row have atlases,
  `propsCullDist` raises its cap from 800 m to 1600 m (checked by
  `g_impostorReady` atomics; used by the compaction cap, the tile streaming
  gate and the whole-map global gate). The readiness flip marks every tile for
  one re-compact so the extended ring is uploaded. The 5 × 5 × 2048 m heightmap
  window keeps the instances resident. Until ready the far2 tier keeps its old
  visibility, so there is no frame where extended instances exist without a
  card tier.
- **Range-level gate.** Mesh ranges (role 3 / 6) whose AABB is wholly beyond
  `s3 + fade` are skipped on the CPU instead of dispatching vertices that would
  collapse in the vertex shader; card ranges wholly inside `s3 − fade` are
  skipped too. Steady-state `ENGINE_PROPS_STATS=1` window (parked flying-camera
  view): colour tris 3.3 M → 1.4 M, ranges 494 → 633, instances 1660 → 1903,
  cards ≈ 1000 instances/frame (987 / 1030), GPU frame time 5.72 ms → 5.28 ms
  (both vsync-capped at 60 fps).
- **Shadow / prepass.** Shadow card casters use the complementary `[0,t3)`
  interval; far2 fallback keeps `[0,t2)` when there is no atlas. The
  depth/velocity pre-pass draws card rows through a velocity-only pipeline
  that mirrors the colour geometry/coverage, masks depth and view-normal
  writes, and gates the single-tier card rows past the switch.
- **Atlas / bake changes (layout version 3).** Normal channel is octahedral
  (`OctEncode(N)·0.5+0.5`, `OctDecode` at draw time): the XY-only encoding lost
  the Z sign. Foliage leaf-card normals are stored unflipped (sky-facing, as
  authored by `ProcThreeTreeCard`); flipping them on the back face made the
  baked normal mosaic camera-facing and relit the card like a dark flat
  billboard (card/far2 brightness ratio at the switch went from ~0.58× to
  ~0.85× on the same pixels). `ImpostorAtlasInfo` now carries the baked variant
  AABB for card framing. Layout version 1 → 3 invalidates old cache files
  (cold rebake ~8 s for 28 atlases).
- **Related shading fix.** Far2 species 27/28 now take the canopy sun/ambient
  compensation (`isCanopy` in `azgaar_props.frag`) like the far tier, so the
  far2 → card switch does not jump brightness.
- **Verification.** `ENGINE_AZGAAR_IMPOSTORS=1 ./scripts/run.sh play hidden
  screenshot /tmp2/impostor_final.jpg` (warm boot) vs the same view with
  impostors off: the diff is a clean band of tree silhouettes across the
  mid-distance valley (the 800–1600 m ring the mesh cap dropped). Boot log has
  no new warnings/errors; meshes, variant rows and generation untouched. The
  fade band was checked through the complementary dither intervals (exactly one
  tier survives per pixel, 288–312 m); a moving-camera pop test was not run
  because the parked player/camera must not be moved.
- **Known Phase 3/4 follow-ups.** 3 × 3 @ 96 nearest-view looks coarse at
  300–800 m (blobby crowns, no tile blend, no parallax) — the hemispherical
  `5 × 5 @ 192` blend, parallax steps, strip outline and card shadows are
  Phase 3. Lazy bake scheduling, LRU eviction, perf validation and flipping
  `ENGINE_AZGAAR_IMPOSTORS` to default 1 are Phase 4. Cards tint the whole
  atlas (bark included) instead of using the mesh path's per-part tintable
  mask.

**Phase 3 done (2026-12-27).**

- **Frame blend + card mapping.** New shared include
  `c-engine/data/pak_0_engine/shaders/includes/impostor_card.shader` holds the
  card geometry, tile selection and wind sway for the colour and shadow card
  vertex shaders. The card faces the camera (`camRight`/`camUp` from the eye
  direction); each sampled tile's content is projected through that tile's own
  capture basis (`dot(point, tileRight/tileUp)`), so the captured silhouette is
  foreshortened correctly instead of stretched when the tile view differs from
  the eye. Card extents cover the preimage of every sampled tile's projected
  AABB (one tile for nearest, four for the bilinear blend).
- **Hemispherical 5 × 5 bilinear blend.** With `impostorFlags` bit 0 the
  fragment samples the four surrounding tiles (azimuth wraps, elevation clamps)
  and blends coverage-weighted: albedo RGB/coverage, octahedral normals and
  depth/roughness all weight by `w_i * alpha`, so transparent background texels
  do not darken edges. Nearest view is preserved for grid < 4
  (`ENGINE_AZGAAR_IMPOSTOR_BLEND=0/1` overrides).
- **Parallax.** 3 iterative steps by default (`ENGINE_AZGAAR_IMPOSTOR_PARALLAX`,
  0 disables): the eye ray is traced through the nearest tile's baked depth
  field (`zE = 1 − 2·depth`, offset / radius), converging or falling back to the
  base card point; all tile taps project the same 3D hit point. The
  depth/velocity pre-pass draws card rows with the velocity-only pipeline
  described above (depth/view-normal writes masked off).
- **Alpha cutout + dither.** Card coverage uses a 4 × 4 ordered Bayer threshold
  (screen-anchored, TAA-stable) around `cutoff` with `dither` width; new env
  knobs `ENGINE_AZGAAR_IMPOSTOR_CUTOFF` (default 0.35) and
  `ENGINE_AZGAAR_IMPOSTOR_DITHER` (default 0.25) are packed in the push
  constants (`impostorCutoffMilli` / `impostorDitherMilli`). The old hard 0.5
  cutout + mip-averaged coverage dropped thin branches into solid blobs; 0.35
  keeps trunks/branches. `outMaterial` still writes `alphaMask = 1` for the FSR
  reactive mask.
- **Card shadows.** New pipe `azgaar_props_impostor_shadow` (shaders
  `azgaar_props_impostor_shadow.{vert,frag}`): the shadow pass now draws the
  card tier over `[0,t3)` with the shared geometry/sway and the active cascade
  VP, alpha-tests the blended baked coverage, and keeps the dithered LOD fade.
  Mesh shadow roles hand over cleanly: far2 rows cast over `[t3,t2)` (role 3),
  single-tier rows over `[t3,1)` (role 6), rows without atlases keep the old
  `[0,t2)` / always intervals. CPU mesh/card range gates mirror the colour
  pass. Card shadow instances show in `ENGINE_PROPS_STATS=1` (28–33 per
  cascade, colour cards ~199/frame in the parked view).
- **Push constants** grew 96 → 100 B: `impostorFlags`, `impostorParallaxSteps`,
  `cascadeIndex`, `impostorCutoffMilli`, `impostorDitherMilli` (new fields only;
  mesh path sets them inert). Blend/parallax/cutoff/dither are draw-time mode
  settings stored in `ImpostorAtlasInfo`; the baked pixels are unchanged, so
  the cache key and layout version stay at 3 (old 3 × 3 files still load).
- **Defaults.** `ENGINE_AZGAAR_IMPOSTOR_PRESET` default is now `5x5@128`
  (640² atlas, 6 tile-local mips, 1,638,000 B per atlas); 28 atlases =
  45,864,000 B = 43.74 MiB of the 64 MiB budget. Cold boot encodes ~1.2–1.6 s
  per atlas (albedo ~0.32–0.42 s, normal ~0.45–0.57 s, depth ~0.41–0.55 s);
  warm boot cache hits load in ~1.3–3.9 ms. Blend defaults on for grid ≥ 4;
  parallax default 3.
- **Verification.** Warm boot `ENGINE_AZGAAR_IMPOSTORS=1 ./scripts/run.sh play
  hidden screenshot /tmp2/phase3_c35.jpg` vs the same view with impostors off:
  the extended 800–1600 m tree line is filled, no silhouette gaps (the cutoff
  sweep compared 0.20 / 0.35 against 0.50; 0.35 removed the blobs while keeping
  trunks and branches), no boot warnings/errors, shadow pass has no acne in the
  parked view. `ENGINE_PROPS_STATS=1` shows card shadow draws; GPU frame time
  6.50 ms with cards vs 6.43 ms without at the parked view (both vsync-capped at
  60 fps). `3x3@96` (nearest) and `ENGINE_AZGAAR_IMPOSTOR_PARALLAX=0` paths still
  render.
- **Deliberate omissions / follow-ups.** 8-strip outline fit is deferred (see
  open question 6); card depth is the flat card depth (no `gl_FragDepth`
  reconstruction, which would disable early-Z for the whole shared mesh
  fragment shader). Cards baked from the near tree rows are denser than the
  far2 mesh (far2 detail factor 0.001); the fade band dissolves this, and the
  near bake is kept for full crowns (superseded by layout 4, which bakes from
  the lowest LOD row). Lazy bake scheduling, LRU eviction, preset
  selection rule, perf validation and flipping `ENGINE_AZGAAR_IMPOSTORS` to
  default 1 remain Phase 4.

**Phase 4 done (2026-12-27).**

- **Lazy requests.** `azgaarPropsInit` no longer queues the 28-variant pool; it
  builds the per-`(atlas species, variant)` definition table
  (`g_impostorVariants`, seed from the group) and
  `g_impostorVariantLookup[row species][variant]`. `azgaarPropsUpdate` rescans
  tiles every 10 frames or after 32 m of camera travel: it reads each tile's
  scatter ranges within the impostor cull range, rebuilds
  `g_impostorSeenMask[species]`, touches loaded atlases for LRU recency and
  queues one deduplicated request per missing variant with
  `priority = nearest tile XZ distance`. Only the variants that actually occur
  near the camera are baked (parked view: 8 deciduous atlases = 13.1 MB instead
  of 28 = 45.9 MB).
- **Readiness gating.** A row extends its cull cap to 1600 m only when every
  variant it uses near the camera (`g_impostorSeenMask`) has an atlas with the
  active world's seed, `kTreeGeneratorVersion` and preset; a stale record from
  another seed is treated as missing and replaced. Missing/evicted variants keep
  the far2 mesh fallback (`PROPS_LOD_ROLE_FAR2_FALLBACK`), so trees never vanish.
- **Frame-budget scheduler.** The impostor pass now keeps one GPU bake job plus a
  list of encode jobs. Per frame it polls the GPU fence (copying the three raw
  attachments into job-owned vectors on the render thread, ~1 ms), starts up to
  `ENGINE_AZGAAR_IMPOSTOR_ENCODE_WORKERS` (default 2) workers, joins finished
  workers and uploads completed atlases, all under
  `ENGINE_AZGAAR_IMPOSTOR_FRAME_BUDGET_MS` (default 2.0 ms; at least one unit per
  frame so progress is guaranteed). Tile-local mip build moved onto the worker
  thread (mips 2 ms at 3 × 3 @ 64; 5 × 5 @ 128 encode 1.2–1.6 s per atlas).
  Requests are deduplicated in the queue and dropped while the same cache
  identity is already in flight, so the lazy scan cannot start a second bake.
- **Budget and LRU eviction.** Each bake reserves its estimated atlas bytes
  (`impostorEstimateAtlasBytes`, exact: 3 B/px BC / 8 B/px RGBA8 incl. mips)
  before it starts; cache-hit uploads are admitted against the same accounting.
  Admission evicts strictly less desirable records (farther from the camera
  first, then oldest use tick) until the new atlas fits; if only more-desirable
  records could make room the request is dropped without evicting or baking.
  Eviction detaches the three channel textures from the new
  `textureManagerDetach` / `textureManagerFreeDetached`, points the bindless pool
  slot at the engine dummy (`vulkanRetireSampledPoolEntry`), drains the device
  and frees the images. The tick is stamped on the request at queue time and
  advances at end of frame so queued same-scan requests do not evict atlases
  loaded moments earlier (no thrash).
- **Defaults flipped.** `ENGINE_AZGAAR_IMPOSTORS` now defaults to 1; `0`
  disables the bake/cache and card tier. New env knobs:
  `ENGINE_AZGAAR_IMPOSTOR_FRAME_BUDGET_MS` (2.0) and
  `ENGINE_AZGAAR_IMPOSTOR_ENCODE_WORKERS` (2).
- **Verified (Radeon, debug, parked view).** Warm boot: only s3 v0–v7 loaded
  (13,104,000 / 67,108,864 B), cache hits 1.0–4.6 ms, tier live 8/8, no
  warnings. Cold bake `3x3@64`: all 8 variants baked exactly once, each ready in
  119–617 ms (2 workers overlapping), writes land in the cache. Budget cap test
  `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB=3`: one 1,638,000 B atlas kept under
  3,145,728 B, one distance-based eviction, no repeated loads. Screenshots with
  impostors on (default) vs off differ by a clean mid-distance tree band
  (mean 1.59 /255, 138 k px > 8); logs show no boot warnings/errors.
- **Design correction (2026-12-27).** Phase 2/3 put the card switch at 300 m,
  which replaced the far2 mesh tier; impostors were meant to be extra trees
  past the mesh cap. `PROPS_IMPOSTOR_SWITCH` is now 800 m (the old tree
  `kCullDist` cap): mesh tiers below 800 m are untouched (near < 100, far
  250, far2 250..800), far2 collapses over the 788..812 m fade and the card tier
  draws the extended 800..1600 m ring. The lazy scan now probes tree scatter
  instances and only requests variants with an instance in the card band
  (`[switch − fade, cull cap + margin]`, same XZ distance as `propsLodRange`).
- **Perf (additive tier).** 16 s runs with `ENGINE_PROPS_STATS=1` /
  `ENGINE_FRAME_TIMES_LOG` (vsync-capped 60 fps, parked view): the extra ring
  adds 493 card instances/frame (986 tris, 543 more trees visible) and +122 k
  tris overall (3.77 M vs 3.65 M; species 28 instances 1863 vs 1320); GPU mean
  5.88 ms vs 5.82 ms, CPU mean 3.54 ms vs 3.32 ms (+1.1% GPU for 493 extra
  trees). Card shadows are 0 in this view (cascades do not reach past 800 m).
  Budget never exceeded.
- **Screenshots.** Default-on vs off: the diff is the extra tree band on the far
  ridge (mean 1.25 /255, 84 k px > 8); the mesh tiers below 800 m look the
  same.
- **Low-LOD bake source (layout version 4).** The bake renders the group's
  lowest LOD mesh row instead of the near mesh: conifer/deciduous atlases come
  from species 27/28 (far2) while the atlas key and seed stay on the near
  species 1/3; single-LOD trees (acacia 5, palm 6, dead tree 8) bake from their
  own row. `ImpostorBakeParams.meshSpecies` carries the row, resolved at world
  init from `kSpeciesGroups` (fallback to the atlas species when missing).
  Bake cost drops from 19,760 to 2,296–2,536 tris/view; the card silhouette
  matches the far2 mesh visible up to the 800 m switch.
  `kImpostorAtlasLayoutVersion` 3 → 4 invalidates the near-baked cache files: a
  cold rebake of the 8 visible deciduous atlases at 5 × 5 @ 128 takes ~5.3 s
  wall with 2 encode workers (~1.2–1.5 s encode per atlas, mips 23 ms on the
  worker); warm boot loads the same 8 atlases in 1–5 ms and the tier is live.
- **Docs.** New `docs/tree-impostors.md` (presets, channels, cache, draw path,
  lazy scheduler/LRU, env table, measurements, limits) and an AGENTS.md pointer
  under Vegetation / world population.
