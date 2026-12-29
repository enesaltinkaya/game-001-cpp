# Procedural Grass Blades

## Overview

Ground cover in the Azgaar world is grown per blade instead of being scattered
as mesh cards. The system is a port of the grass pass from `game-002`; the part
that had to be rewritten is the ground it grows out of — here that is the
streaming heightmap terrain (`docs/azgaar-terrain.md`), not a static mesh with a
splat material.

The blades take their **colour and density from the terrain surface itself**: the
whitish dry patches, the green patches, sand, rock and snow all change what
grows there and what colour the blades are. See
[Terrain coupling](#terrain-coupling).

## Files

| Path | Role |
| ---- | ---- |
| `c-engine/renderer/vulkan/pass/grass/VulkanGrassPass.h/.cpp` | The pass: config, resources, generation dispatch, both draw hooks |
| `c-engine/data/pak_0_engine/shaders/includes/grass.shader` | Shared blade maths: tuft record, blade evaluation, wind, clumps, tile lookup |
| `c-engine/data/pak_0_engine/shaders/includes/terrain_surface.shader` | The terrain surface chain, shared by the terrain FS and the generator |
| `.../shaders/pass/grass/grass_generate.comp` | Per-band cell grid → tuft records + indirect commands |
| `.../shaders/pass/grass/grass.vert` / `grass.frag` | Scene (G-buffer) draw |
| `.../shaders/pass/grass/grass_depth.vert` / `grass_depth.frag` | Depth + velocity pre-pass draw |
| `c-game/game/azgaar/AzgaarProps.cpp` | `grassCardsActive()` — the crossed cards step aside for the blades |
| `c-game/game/player/Player.cpp` | Points the field centre at the player |

## Frame flow

The pass is registered **before** the depth pass (`Vulkan.cpp`, `addPass`), and
draws in two places:

1. **Generate** (`VulkanGrassPass::update`, compute): one dispatch per distance
   band over a jittered square grid covering the band's annulus. Each cell
   samples the streaming height tiles for ground height + normal, runs the
   terrain surface chain, and — if it survives coverage, density and frustum
   tests — writes one 96 B tuft record. The per-band instance count is
   accumulated atomically into an indexed indirect draw command, so the CPU never
   reads anything back.
2. **Depth/velocity** (`vulkanGrassDrawPrepass`, called from `VulkanDepthPass`):
   blades are drawn with depth-test-only into the pre-pass. The vertex shader
   evaluates the blade twice — current and previous frame wind phase — so the
   animated grass writes correct motion vectors for TAA, FSR, HiZ and contact
   shadows.
3. **Scene** (`vulkanGrassDrawScene`, called from `VulkanScenePass` after the
   meshes): blades are shaded into the G-buffer (colour / normal / material /
   albedo), so they pick up GI, SSR, decals-free lighting and fog like anything
   else.

There is no vertex buffer: blades are generated in the vertex shader from the
tuft record and replayed through a shared unit index buffer.

## Terrain coupling

`terrain_surface.shader` holds the terrain albedo/roughness/normal chain that
`heightmap_terrain.frag` used to own. The generator includes the same file, so a
tuft sees exactly the ground under it:

- `grassClearMask` — world-space road/settlement clear mask uploaded by the
  game. Zero suppresses blades on roads and village footprints; linear sampling
  feathers the boundary by one mask texel.
- `grassRiverMask` — near-field R8 river-channel footprint (built by
  `AzgaarRivers.cpp` from the carve index, ~2 m texels, re-centred on the grass
  field, sampled linearly). Coverage fades to zero across the carved channel,
  because the full-world vegetation mask texel (~20 m) is too coarse to keep
  blades out of the water.
- `TerrainSurface.grassMask` — turf density. 1.0 on soil, `0.22` on parched
  straw, `0.05` on beach sand, `0.03` on FMG desert sand, `0` on rock, snow
  and under water (`TERRAIN_GRASS_*_FLOOR` in the include). Snow buries blades
  early: density ramps out over `snowT` 0.15→0.55, so a dusted fringe keeps
  green tufts instead of white-tinted blades. It drives both whether a cell
  grows anything and how thick the patch is.
- `TerrainSurface.albedo` — the ground colour, brightened by
  `ENGINE_GRASS_GAIN` (1.6) and mixed into the blade base colour by
  `ENGINE_GRASS_TINT` (0.35). This is what makes the dry straw ground grow
  pale straw-coloured grass and the green ground grow saturated green.
- `TerrainSurface.desertT` — FMG Hot/Cold desert biomes blend the ground to
  warm brown sand (default sand albedo tinted by `TERRAIN_DESERT_SAND_TINT`)
  and drop turf density to `TERRAIN_GRASS_DESERT_FLOOR`; the few surviving
  blades skip the green nudge and stay short/dry.
- `TerrainSurface.dryMask` / `snowT` — push the blade hue toward dry straw /
  toward pale white independently of the albedo gain.

The height tiles are sampled bindlessly: `heightmapTerrainSnapshotGpuTiles()`
hands the pass the `sampledPoolIndex` + tile rect of every live tile each frame.
That is why the height images are **not** created with `.noPool` in
`VulkanHeightmapTerrainPass.cpp` — the terrain pass itself only needs its
per-tile descriptor sets.

## Distance bands

Seven nested bands (`bandUnit[]` in `VulkanGrassPass.cpp`), multiplied by
`ENGINE_GRASS_RANGE_SCALE` (default 2.0, so the numbers below are doubled at
runtime; outermost unit 512 m → 1024 m live radius):

| Band | Inner (m) | Outer (m) | Cell (m) | Segments | Blades/tuft | Capacity |
| ---- | --------- | --------- | -------- | -------- | ----------- | -------- |
| 0 | 0 | 8 | 0.10 | 3 | 4 | 30720 |
| 1 | 8 | 16 | 0.20 | 3 | 4 | 28672 |
| 2 | 16 | 32 | 0.40 | 2 | 4 | 41984 |
| 3 | 32 | 64 | 0.80 | 2 | 4 | 49152 |
| 4 | 64 | 128 | 1.60 | 2 | 4 | 49152 |
| 5 | 128 | 256 | 3.20 | 1 | 8 | 32768 |
| 6 | 256 | 512 | 6.40 | 1 | 12 | 32768 |

Cells are **nested** (each band's cell size is a power-of-two multiple of the
base), so a tuft keeps its world position when the LOD changes instead of
flickering; adjacent bands cross-fade over their shared border
(`ENGINE_GRASS_FADE`, `ENGINE_GRASS_SEAMFADE`). The two far bands are clumped
(8–12 single-segment blades per tuft) and span the wider ground rings where
individual blades are sub-pixel; their colour follows the terrain surface, so
they read as a grass haze over distant slopes.

Tuft slots live in a double-buffered (per flight) storage buffer, ~24 MB per
flight at the default settings (265216 slots × 96 B).

## Field centre

The field is centred on the **player** (`vulkanGrassSetFieldCenter`, called from
`PlayerSystem::postUpdate`), not on the camera, so a debug or cutscene camera
does not drag grass under geometry the player is not near. Once the camera gets
further from the player than the field's outer radius (1024 m at the default
range scale), the centre hands over to the camera — otherwise a flying camera
would stare at bare ground.

## Grass cards vs blades

`AzgaarProps.cpp` scatters crossed grass cards (`AZGAAR_PROP_GRASS_TUFT`) as a
second ground-cover tier:

- **Blades live (default):** the card scatter switches to a sparse clump
  layer — two crossed clumps per site (~0.08 texel probability), 5× scale, over
  the full card range up to the 2200 m cap. The clumps read as shrubs near the
  player and as grass cover far away, and use the same frustum and distance
  pass as every other prop, so they stay consistent while turning. Cards are
  only scattered in biomes whose FMG icon mix carries grass; deserts, forests
  and wetlands get no grass card layer (their ground cover comes from the
  blade pass and, for forests, the understory shrub roll).
- **Blades off (`ENGINE_GRASS=0`):** cards return to the dense 4-card
  0.25/m² undergrowth (the pre-port look), capped at 400 m.
- `ENGINE_GRASS_CARDS=1` → force the dense cards on together with the blades
  (A/B; disables the far-card scaling).
- `ENGINE_GRASS_CARDS=0` → force cards off even with blades off.

The gate is read at tile-scatter time, so a runtime toggle only affects tiles
scattered after it.

The card PNGs are straight-alpha with `RGB = 0` in transparent texels. On load
`AzgaarProps.cpp` bleeds the nearest opaque texel's RGB into the transparent
area and generates a mip chain; without both, bilinear/mip filtering mixes
black into the cutout edge and the minified card aliases into a shimmering
dark fringe. New grass textures added to the set get the same treatment
automatically.

## Debug views — `ENGINE_GRASS_DEBUG`

| Value | View |
| ----- | ---- |
| 0 | Shaded (normal) |
| 2 | Coverage: red = no turf, green = full turf |
| 3 | Raw blade albedo (unlit) |
| 4 | Blade shape / `t` along the blade |
| 5 | Band id per tuft |
| 6 | Clump structure |
| 7 | Wind sway amount |

## Stats — `ENGINE_GRASS_STATS=1`

Prints one line per band every frame (window: `ENGINE_GRASS_STATS_WINDOW`,
first frame: `ENGINE_GRASS_STATS_FRAME`), read back from the indirect buffer:

```
grass: band 0 cells 58081 ring 45221 ground 45221 coverage 45221 frustum 14491 tufts 14491/30720 overflow 0 flips 0
```

- `cells` grid invocations, `ring` inside the band annulus, `ground` found a
  height tile, `coverage` passed the turf-density roll, `frustum` passed the
  CPU-side frustum test, `tufts` written / capacity.
- `overflow` non-zero means the band's capacity was hit — raise
  `ENGINE_GRASS_DENSITY` down or the capacity in `bandUnit[]` up.

## Tuning

Main environment variables (all read once in `VulkanGrassPass::added()`; see
that function for the full list and the clamps):

| Variable | Default | Meaning |
| -------- | ------- | ------- |
| `ENGINE_GRASS` | 1 | 0 = pass off, cards return |
| `ENGINE_GRASS_DENSITY` | 1.0 | Multiplies the coverage-based reject roll |
| `ENGINE_GRASS_HEIGHT` | 0.34 | Blade height (m), before the per-band scale |
| `ENGINE_GRASS_HEIGHT_RANGE` | = range scale | Extra height multiplier |
| `ENGINE_GRASS_RANGE_SCALE` | 2.0 | Scales every band distance, cell and blade size |
| `ENGINE_GRASS_RANGE` | outer | Explicit outer radius of the field (m) |
| `ENGINE_GRASS_TINT` | 0.35 | How much the ground colour tints the blades |
| `ENGINE_GRASS_GAIN` | 1.6 | Brightness boost on the sampled ground colour |
| `ENGINE_GRASS_COVER_OFFSET` / `_GAIN` | 0.02 / 1.05 | Coverage → density curve |
| `ENGINE_GRASS_ALL` | 0 | Ignore coverage, grow grass everywhere (field-shape debug) |
| `ENGINE_GRASS_WIND` | 1.0 | Wind amplitude |
| `ENGINE_GRASS_WIND_TIME` | -1 | Freeze the wind phase (still frames) |
| `ENGINE_GRASS_CLUMP` | 0.9 | Clump radius (m); 0 disables clumping |
| `ENGINE_GRASS_SEGMENTS` / `_BLADES` / `_CELL` / `_WIDTH_SCALE` / `_HEIGHT_SCALE` / `_FADE` | — | Per-band lists (`a/b/c/d/e`) |
| `ENGINE_GRASS_WIDTH_FLOOR` | 5.0 | Minimum blade width in pixels (far: `_FAR` 2.5, cap: `_MAX` 4.0×) |
| `ENGINE_GRASS_BIAS` | 0.25 | Depth bias (m) pulling blades toward the camera |
| `ENGINE_GRASS_SINK` | — | Sink blade bases into the ground |
| `ENGINE_GRASS_XFADE` | 1.0 | Cross-fade strength between LOD shapes |

## Cost

Measured at 2880×1627 on the parked player view (RX 7900 XTX), same frame:

| | GPU |
| ------- | ------ |
| Cards (`ENGINE_GRASS=0`) | 7.47 ms |
| Blades | 9.29 ms |

~+1.8 ms for full per-blade cover, still inside the 16.67 ms frame.

## Not ported / known limits

- **No grass shadows.** game-002 had a separate `grass_shadow` pass; blades here
  cast nothing. Contact shadows still receive them (they are in the depth
  pre-pass).
- **No screen-space billboard LOD** (`ENGINE_GRASS_BILLBOARD`) and no
  `grass_fringe` / `grass_debug` passes.
- Blades are not in the navmesh or physics; they are decorative.
- The depth pre-pass draw relies on the depth bias making blades strictly nearer
  than their own scene-pass depth.
