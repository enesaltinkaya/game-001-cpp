# Tree impostors (runtime-baked, relightable cards)

## Overview

Distant trees draw as one instanced, camera-facing textured card instead of
the far2 mesh, extending the tree draw distance from the 800 m mesh cap to
1600 m without adding mesh LOD tiers. Impostor atlases are baked once at
runtime from the already-generated lowest-LOD variant mesh rows (far2 for the
multi-LOD trees, the row itself for single-LOD trees), compressed to BC7 / BC5
KTX2, cached on disk, and drawn as an extra tier past the 800 m mesh cap.

Code lives in:

- `c-engine/renderer/vulkan/pass/azgaar_impostor/VulkanAzgaarImpostorPass.*`
  (offscreen bake pass, cache, lazy scheduler, LRU budget)
- `c-engine/renderer/vulkan/pass/azgaar_impostor/ImpostorAtlas.{h,cpp}`
  (CPU tile-local mips, KTX2 encode/load, cache keys)
- `c-engine/renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.*` and the
  `azgaar_props` shaders (`azgaar_props_impostor*.{vert,frag}`,
  `includes/impostor_card.shader`) for the card draw path
- `c-game/game/azgaar/AzgaarProps.cpp` for the env switches, the lazy request
  scan, readiness/cull extension and per-variant seeds

Plan history: `plans/proctree-impostors.md`.

## Preset and atlas layout

- Default preset: `5x5@128` (`ENGINE_AZGAAR_IMPOSTOR_PRESET=<grid>x<grid>@<tile>`).
  The bake renders the variant AABB from `grid x grid` orthographic views
  (azimuth rows wrap, elevation rows span −10°..70°, tilted capture) using the
  group's lowest LOD mesh row: far2 (species 27/28) for conifer/deciduous
  (2.3–2.5 k tris/view instead of 19.8 k for the near mesh), and the species'
  own row for the single-LOD trees (acacia, palm, dead tree). The card
  silhouette therefore matches the far2 mesh it replaces at 800 m.
- Three channel atlases per variant:
  - albedo RGB + coverage alpha: BC7 sRGB (`BC7_SRGB_BLOCK`)
  - object-space normal XY, octahedral encoded: BC5 UNORM
  - linear depth + roughness: BC5 UNORM
- Tile borders carry 2 px edge-replicated padding; tile origins and sizes stay
  multiples of 4 (BC block alignment). Mips are built **per tile** (no filtering
  across tile borders, coverage-weighted albedo, coverage-weighted normals and
  depth) and stop when a level would not be a multiple of 4.
- `5x5@128` = 640² base, 6 tile-local mips, 1,638,000 B per atlas (546,000 B
  per channel). `3x3@96` = 330,480 B per atlas.

## Cache

Warm boot loads KTX2 files directly, with no bake and no encode:

```
cache/trees/impostors/<species>-<variant>-<grid>x<grid>@<tile>[-near][-rgba]-<channel>.ktx2
```

The `c-game.impostor` KTX2 key/value pair carries generator version, variant
seed, preset, layout version (`kImpostorAtlasLayoutVersion`) and compressor
version (`kImpostorAtlasCompressorVersion`); a near-only atlas adds `;near`.
Layout version 4 bakes from the lowest LOD mesh row (version 3 baked from the
near mesh) and stores unflipped foliage normals (octahedral, sky-facing) plus
the variant AABB for card framing. Changing the channel layout, bake source or
compressor requires bumping those versions (or the `;near` tag) so stale files
are ignored. The near-only experiment bakes from the near LOD row and is tagged
`-near` / `;near`, so it never overwrites the lowest-LOD-baked files of the
standard tier.

## Draw path

- One instanced, non-indexed quad per impostor range, over the same per-tile
  `PropInstance` buffer as the mesh tiers. Card geometry is the tight projected
  box of the baked variant AABB (no 8-strip outline fit: the tier is instanced).
- View tile selection: `col = round((camera azimuth − instance yaw) / (360°/grid))`,
  row by camera elevation. Grid ≥ 4 blends four surrounding tiles (hemispherical
  bilinear, coverage weighted); grid < 4 uses the nearest tile.
- Iterative parallax (default 3 steps) traces the eye ray through the nearest
  tile's baked depth field. The depth/velocity pre-pass draws card rows through
  a velocity-only pipeline (`azgaar_props_impostor_depth_prepass`): it matches
  the colour card coverage geometry and writes the card's own motion vector
  (previous-frame billboard rebuilt from `Camera.prevPosition` and the previous
  wind time), but masks off the view-normal attachment and depth writes, so
  contact shadow / HiZ keep seeing the background surface behind the card.
- Coverage uses a screen-anchored 4 × 4 ordered Bayer dither around
  `ENGINE_AZGAAR_IMPOSTOR_CUTOFF` (default 0.35) with width
  `ENGINE_AZGAAR_IMPOSTOR_DITHER` (default 0.25); alpha writes `alphaMask = 1`
  for the FSR reactive mask.
- Normals are octahedral-decoded, rotated by instance yaw and relit through the
  shared mesh path (sun, canopy compensation, shadows, IBL, forward+).
- Shadows: `azgaar_props_impostor_shadow.{vert,frag}` draws cards in the CSM
  pass over `[0, t3)` with the same geometry, wind sway and coverage test.
- **Additive tier.** The cards are an extra tier past the old tree mesh cap,
  not a replacement for far2: `PROPS_IMPOSTOR_SWITCH` = 800 m (the old
  `kCullDist` trees cap). Below 800 m the mesh tiers are unchanged (near
  < 100 m, far 100..250 m, far2 250..800 m); over the 788..812 m fade band the
  far2 mesh collapses and the card tier fills the extended 800..1600 m ring.
- Distance opacity fade: every prop variant carries its active cull distance
  (including the 1600 m impostor-ring extension).  The final 25% of that range
  is an alpha-blended opacity ramp, clamped to 64–400 m, and reaches zero before
  the CPU cull margin removes the instance.  Partially faded props skip the
  depth/velocity prepass and the colour pass is depth-test-only, so the terrain
  behind them remains visible; shadows dither the same fade.
- LOD roles in `globalset.shader` (`propsLodRange`): near `[t1,1)`, far
  `[t2,t1)`, far2 `[t3,t2)`, impostor `[0,t3)`, mesh-to-impostor `[t3,1)`,
  far2 fallback `[0,t2)`. `props.lod.w` carries the mesh/card switch
  (`PROPS_IMPOSTOR_SWITCH` = 800 m), `0` when impostors are off.
- Whole-card top-weighted wind sway reuses the instance phase and `swayFactor`.

## Lazy bake scheduling, budget and LRU (Phase 4)

Nothing is baked at world load. Every `azgaarPropsUpdate` (when the camera moved
> 32 m or every 10 frames) scans the tree scatter instances of tiles within the
card band and:

- rebuilds `g_impostorSeenMask[species]` for variants that have an instance in
  the card distance band `[PROPS_IMPOSTOR_SWITCH − fade, cull cap + margin]`
  (788..1640 m, same XZ distance as `propsLodRange`); a variant that only occurs
  inside the mesh tiers needs no atlas;
- touches already-loaded atlases for LRU recency;
- queues one request per missing variant with `priority = nearest card-band
  instance distance` (deduplicated per species/variant/preset in the pass).

The impostor pass consumes requests on the render thread under a per-frame CPU
budget (`ENGINE_AZGAAR_IMPOSTOR_FRAME_BUDGET_MS`, default 2.0 ms; always at
least one unit per frame so progress is guaranteed):

- warm cache hit: read + validate KTX2, upload, register;
- cold miss: submit one GPU bake (non-blocking, polled by fence), copy the raw
  attachments into job-owned vectors, then run tile-local mip build + UASTC
  encode + KTX2 write on a worker thread;
- up to `ENGINE_AZGAAR_IMPOSTOR_ENCODE_WORKERS` (default 2) encode workers run
  concurrently; completed jobs upload when the budget allows.

Memory accounting (`ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB`, default 64):

- each bake reserves its estimated bytes (`impostorEstimateAtlasBytes`) before
  starting; cache-hit uploads are admitted against the same accounting;
- admission evicts atlases that are strictly less desirable than the request
  (farther from the camera first, then least recently used) until the new atlas
  fits; if only more-desirable atlases could make room, the request is dropped
  and the record stays (no thrash);
- eviction detaches the three channel textures from `TextureManager`, points the
  bindless pool slots at the engine dummy, drains the device (`vulkanWaitIdle`)
  and frees the images — budget pressure is the only path that waits;
- an evicted or unbaked variant keeps its far2 mesh row (`PROPS_LOD_ROLE_FAR2_FALLBACK`,
  visible past 250 m to the cull cap), so trees never vanish;
- per-atlas and total-byte logs always show `total <= budget`.

A row's cull cap extends from 800 m to 1600 m only when every variant it uses in
the card band has a usable atlas (`seed`, `generatorVersion`, preset match the
active world), so the extended instance ring is never uploaded without cards.
Variants without an atlas keep the old far2 mesh row (`PROPS_LOD_ROLE_FAR2_FALLBACK`).
Readiness flips mark every tile for one re-compact.

## Environment switches

| variable | default | meaning |
|---|---|---|
| `ENGINE_PROCTREE_CACHE` | `1` | cache generated tree variants and impostor atlases (`0`, `false`, or `off` disables) |
| `ENGINE_AZGAAR_IMPOSTORS` | `1` | enable bake/cache + card draw tier (`0` disables) |
| `ENGINE_AZGAAR_IMPOSTOR_PRESET` | `5x5@128` | `<grid>x<grid>@<tile>` |
| `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB` | `64` | uploaded atlas memory cap |
| `ENGINE_AZGAAR_IMPOSTOR_FRAME_BUDGET_MS` | `2.0` | render-thread lazy work per frame |
| `ENGINE_AZGAAR_IMPOSTOR_ENCODE_WORKERS` | `2` | concurrent cold-bake encode workers |
| `ENGINE_AZGAAR_IMPOSTOR_BLEND` | on for grid ≥ 4 | bilinear frame blend |
| `ENGINE_AZGAAR_IMPOSTOR_PARALLAX` | `3` | parallax ray steps (0 disables) |
| `ENGINE_AZGAAR_IMPOSTOR_CUTOFF` | `0.35` | coverage cutout threshold |
| `ENGINE_AZGAAR_IMPOSTOR_DITHER` | `0.25` | ordered-dither width around cutoff |
| `ENGINE_AZGAAR_IMPOSTOR_DEBUG` | off | RGBA8 atlases + dump channel JPGs to `/tmp2` |
| `ENGINE_AZGAAR_IMPOSTOR_DUMP` | off | dump only (BC path stays on) |
| `ENGINE_AZGAAR_IMPOSTOR_NEAR_ONLY_M` | off (`0`) | near-mesh + card experiment: card switch in metres (must be <= 226 m) |

### Near-only experiment (`ENGINE_AZGAAR_IMPOSTOR_NEAR_ONLY_M`)

Setting the variable to a distance `d` (metres, `0 < d <= 226`) moves the card
switch inside the mesh tiers: the far and far2 mesh tiers are dropped and the
near mesh is the only mesh tier.

- Near mesh: `[t3, 1)` — full below `d - 12` m, dithered fade `d - 12..d + 12` m.
- Cards: `[0, t3)` — dithered fade into full coverage, out to the 1600 m cull cap.
- The near-only atlas is baked from the **near LOD row** (the mesh the card
  replaces at the switch), not from the far2 row: the cache key gets the `-near`
  filename suffix and the `;near` meta tag, so it never collides with the
  lowest-LOD-baked atlas of the standard tier.
- `props.lod.w` carries `d`; the far/far2 rows push `PROPS_LOD_ROLE_FAR2` whose
  interval `[t3, t2)` is empty when `d` is below the far2 switch, so their
  meshes collapse in the vertex shader.
- The far rows are dropped by the cull stage entirely. The far2 rows stay
  uploaded from `d - PROPS_LOD_CULL_MARGIN` out to the cull cap because their
  instances feed the cards.
- While a variant has no card atlas yet (cold bake, budget refusal) its near row
  stays `PROPS_LOD_ROLE_ALWAYS` and is uploaded to the 800 m mesh cap, so the
  near mesh is the fallback instead of a hole. Once every variant seen in the
  card band has an atlas, the far2 row extends its cull cap to 1600 m as usual.
- The value is rejected with a warning above `PROPS_LOD_FAR2_SWITCH - 2 * fade`
  (226 m); the standard additive tier then applies.
- **Leaf relighting matches the bake:** tintable tree leaf cards (species 1–5,
  8, 27/28) use the authored unflipped sky-facing normal on both faces in
  `azgaar_props.frag`, the same rule the bake uses, so the near mesh no longer
  reads darker than the card at the switch. Cards outside the shadow cascade
  still receive full sun (see Limits).

## Measured (Radeon, debug build, parked view)

- Lazy warm boot for the parked deciduous forest requests only the 8 deciduous
  atlases (13.1 MB) instead of the full 28-atlas pool (45.9 MB); cache hits take
  ~1.0–4.6 ms each, one upload per frame.
- Cold bake (`3x3@64`, 8 variants, 2 workers): every variant is baked once and
  ready in ~0.6 s wall time (119–617 ms per atlas, mips 2 ms, encode 82–190 ms).
  Layout version 4 (far2 source, 2.3–2.5 k tris/view) cold-rebakes the 8 visible
  deciduous atlases at `5x5@128` in ~5.3 s wall (~1.2–1.5 s encode each, 23 ms
  mips on the worker).
- Far-forest perf (`ENGINE_PROPS_STATS=1`, `ENGINE_FRAME_TIMES_LOG`, 60 fps
  vsync cap, parked view, post-load frames): the extra ring adds 493 card
  instances/frame (986 tris, 543 more trees visible) and +122 k tris overall
  (3.77 M vs 3.65 M); GPU mean 5.88 ms vs 5.82 ms, CPU mean 3.54 ms vs 3.32 ms
  (+1.1% GPU for 493 extra trees). Card shadows are 0 in this view because the
  shadow cascades do not reach past 800 m.
- Budget cap check (`ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB=3`): one 1,638,000 B atlas
  kept of the 3,145,728 B budget, one distance-based eviction, no load thrash.
- Default-vs-off screenshot diff in the parked view is the extra tree band on
  the far ridge (mean 1.25 /255, 84 k px > 8); the mesh tiers below 800 m are
  visually identical.

## Limits

- A single captured depth cannot recover branches hidden behind leaves; a
  camera outside the capture ring can expose gaps. Do not move the impostor
  switch inside the mesh tier where parallax matters.
- **Near-only switch and shadow range.** The mesh can be inside the cascaded
  shadow map while a card just past the switch is outside it (HIGH = 160 m,
  MEDIUM = 80 m; cards also write no depth or view-normal in the depth pass, so
  they get no screen-space contact self-shadow and do not occlude HiZ). Cells
  beyond the cascade relight with full sun and the canopy warm gain, which
  reads brighter/yellower than the shadowed near mesh at the switch.
- Card self-shadowing/AO is not represented per leaf: one averaged normal per
  texel, coverage-weighted tile mips and 4-tile blending relight the crown as
  a flat sky-facing surface. Bake occlusion into the atlas if a card must
  match a self-shadowed crown.
- BC7 alpha precision and BC4 depth banding are mitigated by the cutoff/dither
  defaults and 8-bit depth; the RGBA debug path is the reference for diffs.
- Cards tint the whole atlas (bark included); the mesh path's per-part tintable
  mask is not baked.
- Eviction requires a device drain and only happens under explicit budget
  pressure; the default budget holds the whole active pool.
- `textureCompressionBC` is enabled and checked at device selection; devices
  without BC fall back to RGBA8 atlases (`-rgba` cache files).
