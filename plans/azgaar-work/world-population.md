# Azgaar world-population plan

_Status: Phases 0–4 COMPLETE; Phase 5 journey/zone/debug-placeholder, moving-camera label validation, eight-sea-route water/air expansion, whole-scene sea-route render-budget measurement, and debug-only placeholders for every deferred marker/good implemented; Phase 6 frozen-river, iceberg-polygon, glacier-mask, land-route clearance, and snowy-biome icon increments implemented. Actual gameplay behavior for those markers, final character assets, full event simulation, 46 metadata-only frozen river records, and culture-specific final prop variants follow up._

## 1. Objective

Use the authored data in an Azgaar `.map` file to make the 3D world feel populated:
rural settlements, points of interest, resources, trade, NPC movement, conflict, and
region-specific detail, while preserving the existing terrain and streaming system.

The reference file for the initial work is:

- `c-game/data/pak_1/azgaar/azgaar1.map`
- Azgaar version `1.162.0`, 57 CRLF-delimited sections.

The older format notes in `docs/azgaar-terrain.md` describe a 47-section layout. The
loader currently uses fixed physical section indices, so the first implementation task
is to make section lookup schema-aware rather than adding more hardcoded indices.

### In scope

- Version-aware parsing of the existing grid and pack-cell data.
- Rural population and settlement-adjacent props.
- Static and gameplay points of interest from Azgaar markers.
- Resource and market placement from goods, markets, and deals.
- Authored NPC journeys, patrols, and conflict placement.
- Explicit registry dispositions and logged deferrals for content whose final models are
  not available; normal-mode selected gameplay placeholders and debug-only labeled
  placeholders for every deferred marker and good.
- Culture/religion/political-region influence where it has a visible effect.
- Frozen water, ice, sea routes, and remaining route/biome fidelity.

### Out of scope

- Reimplementing the complete Fantasy Map Generator simulation.
- A full economy, AI, quest, or combat system as part of the first population pass.
- Replacing the terrain, props, or streaming renderers.
- Importing every asset in the ProcThreeTree catalog.

## 2. Current state and measured gaps

The relevant code is concentrated in:

| area | current implementation |
|---|---|
| map parser | `c-game/game/azgaar/AzgaarWorld.cpp` and `AzgaarWorld.h` |
| biome scatter | `c-game/game/azgaar/AzgaarProps.cpp` |
| burg clusters | `c-game/game/azgaar/AzgaarSettlements.cpp` |
| markers/landmarks | `c-game/game/azgaar/AzgaarLandmarks.cpp` |
| roads and corridors | `AzgaarRoadDecals.cpp`, `AzgaarRoadCorridor.cpp` |
| rivers and water | `AzgaarRivers.cpp`, `AzgaarWater.cpp` |
| load lifecycle | `c-game/game/loadingAzgaar/LoadingAzgaar.cpp` |

Current behavior includes biome icons/density, burg population and several burg flags,
land routes, rivers, and a small landmark set. Important omissions are:

- Per-cell goods and market arrays now drive bounded resource and market placement;
  population, biome, burg, culture, state, province, and religion data remain available
  to their implemented consumers. Deal tuples are retained but trade-route visualization
  and full economic simulation remain follow-up work.
- Biome `habitability` now drives scatter density and burg suitability (Phase 1); rural use remains Phase 2.
- Burg `group`, `plaza`, and culture type/palette now affect generation (Phase 1); culture-specific final models remain a follow-up asset decision.
- Authored `rock` icons now have scatter density; the separate slope/height geology rule is retained.
- Marker `size` scales implemented landmarks and Phase 3 POIs; every raw marker type now has an explicit registry disposition instead of being silently skipped.
- Pack-cell arrays are enabled by default in Phase 2; `ENGINE_AZGAAR_POPULATION_PARSER=0` retains the explicit-off compatibility/A-B path. Rural placement consumes population, biome, burg, and habitability data; Phase 4 economic placement is independently A/B-switchable with `ENGINE_AZGAAR_ECONOMIC_DISABLED=1`.

### Reference-map inventory

These counts were inspected in `azgaar1.map`; they are reference data, not guarantees
for every Azgaar file.

| data | reference-map count | current use |
|---|---:|---|
| markers | 408 | 100 implemented (36 legacy + 64 Phase 3), 308 deferred in normal mode with logged reasons; 76 POI instances placed after clearance; debug mode reports 308 placeholder dispositions and admits all 308 labeled stationary placeholders |
| routes | 1,089 | 30 roads, 749 trails, 310 sea routes; sea routes skipped by ground systems |
| river metadata | 510 | 419 regular, 91 frozen; 45 frozen SVG ribbons use the ice material, 46 metadata-only records deferred |
| goods definitions | 71 | 14 implemented generic resource nodes, 57 deferred in normal mode; debug mode reports 57 placeholder dispositions and admits one labeled representative per good (34 market-burg fallbacks for goods without authored cells) |
| market records | 28 | 28 placed at authored burgs in the settlement global set |
| trade/deal records | 17,554 | retained; route visualization/full simulation deferred |
| NPC journeys | 1 with 10 segments | land-agent runtime follows polylines and `Stay` pauses; water/air movement deferred |
| war/vassalage records | 14 | deterministic event conflict markers within the agent cap; full event simulation deferred |
| zone records | 12 | 9 deterministic land patrols placed; 3 water-crossing patrols explicitly deferred |
| ice polygons | 6,002 | 5,970 icebergs triangulated into the existing ice draw; 32 glaciers rasterized into the terrain world mask without a mesh |

## 3. Design decisions

### 3.1 Logical sections, not physical indices

Introduce logical section identifiers such as `Burgs`, `PackCellsPopulation`,
`PackCellsGoods`, `Markers`, `Routes`, `Journeys`, and `Wars`. Resolve them through
explicit layout profiles keyed by FMG version ranges, with structural validation of the
selected JSON/CSV payload. Use section count and payload signatures to distinguish
layouts that share a version; unknown or ambiguous layouts must stop dependent parsing
with an actionable warning rather than guessed indices.

Do not simply add more literal indices to `azgaarMapSection`. The active file proves
that the physical layout can change while the early sections remain compatible. Required
sections must fail clearly or disable the dependent feature; fail-soft warnings apply
only to optional sections, and a single load must not mix indices from different layouts.

### 3.2 Reconstruct and validate pack geometry first

FMG calls `reGraph()` while loading a map to reconstruct the lower-resolution pack
graph used by population, political, and economy arrays. The C++ loader currently does
not do this.

Phase 0 must either:

1. port the required `reGraph` behavior and validate it against FMG, or
2. generate a deterministic pack-geometry export offline and load that with the map.

If the offline export is used, cache metadata must record the source-map hash, FMG
version, and export/generator version so stale geometry cannot be reused.

Do not start rural/economy placement until cell positions and IDs are validated. If
neither approach reproduces the FMG graph, stop at that decision gate rather than
placing data on guessed coordinates.

### 3.3 Keep generation deterministic and streamed

All new placement must be a pure function of stable map data and a documented
generation seed:

- Parse and retain the authored FMG seed from the header for diagnostics and new-content
  seeding.
- Preserve the existing map-name-derived seeds for current terrain, props, settlements,
  and landmarks so Phase 0 does not change their output. Keep existing per-system test
  overrides; do not assume they are shared.
- Use a separate, namespaced generation seed for new content, derived from the authored
  FMG seed and map ID where available, with an explicit documented fallback. This keeps
  new content stable across map renames without changing existing output.
- Switching existing systems to the authored FMG seed is a separate, versioned migration
  with before/after instance hashes.
- Use stable source identities: prefer authored IDs. Where FMG provides only implicit
  indices (notably pack cells and routes), preserve and document those indices as the
  identity contract rather than claiming stability across reordered arrays. Include
  pack-cell, burg, marker, route, and journey IDs in placement seeds and reports.
- Use world-space position and tile coordinates for scattered props.
- Have no dependence on camera position or frame timing.
- Make eviction and regeneration of a tile produce identical instances.

Use the existing global-instance path for whole-map settlements/landmarks and the
existing per-tile path for vegetation and rural scatter. NPC agents need a separate
bounded agent/streaming policy rather than being baked into a tile.

### 3.4 Reuse existing render paths

Buildings, resource props, inns, markets, and static POIs should use `azgaar_props`.
Roads, rivers, water, and terrain masks should continue to supply clearance and ground
height queries. New gameplay markers should connect to existing character/enemy systems
where possible instead of creating a parallel simulation.

Whole-map global sets are culled per instance but remain resident; before adding large
POI/resource sets, measure memory, upload, and CPU cull cost and use the tiled path when
global residency is not justified.

### 3.5 Account for missing content without default debug clutter

This policy applies to follow-up phases; the initial population pass does not require
placeholder rendering or labels.

A missing final model must not silently remove an authored record from the world registry
or placement report. The default production fallback for a deferred static/resource entry
is an explicit logged deferral, not a visible placeholder. Normal gameplay uses simple
placeholders only for explicitly selected gameplay-critical entities (for example, named
journey NPCs). When `ENGINE_AZGAAR_PLACEHOLDERS=1` debug mode is enabled, every deferred
marker and good is represented by a labeled debug placeholder. Unsupported or malformed
records remain explicit deferrals/unsupported; do not create default-visible placeholders
for them.

- Every registry entry has a disposition: implemented, deferred, unsupported, or an
  explicitly enabled gameplay/debug placeholder, with a reason where appropriate.
- When a placeholder is enabled, its label text must include the authored name when
  available and the role/type, with an explicit placeholder marker. For example:
  `Ser Dafydd of Rhyd — Wandering NPC (placeholder)`, `Pirate (placeholder)`,
  `Brigand (placeholder)`, and `Silk — resource (placeholder; market fallback)`.
- Render labels as screen-space RmlUI text above the placeholder. Use the camera's
  anchored, no-jitter transform (`viewProjectionNoJitterRender`) with an anchor-relative
  position; do not copy the current HUD projection unchanged, because it uses the
  world-space `viewProjectionNoJitter` path.
- Use a high-contrast background or outline so labels remain readable over terrain
  and props.
- Labels follow their placeholder's lifetime and streaming/culling state. Cull
  behind-camera/off-screen labels, fade by distance, and use a deterministic
  visible-label cap with distance/importance priority. Normal gameplay enables placeholders
  only for selected gameplay-critical categories; debug mode enables them for every deferred
  marker/good. Rendered-agent and visible-label caps remain eight. Provide a debug toggle
  for clean screenshots and performance tests.
- A placeholder must retain its source ID and display metadata so replacing it with a
  final model later does not change placement or label identity.

## 3.6 Phase 0 implementation notes

The loader now resolves one logical layout per load instead of using physical
indices directly. The first 47 records retain their legacy logical order. Newer
layouts append records in this order:

| Physical index | Logical record |
| ---: | --- |
| 47 | `addedLabels` |
| 48 | `styleData` |
| 49 | `relief` |
| 50 | `layers` |
| 51 | `graphOverride` |
| 52 | `journeys` |
| 53 | `legends` |
| 54 | `pack.cells.prosperity` |
| 55 | `pack.cells.development` |
| 56 | `events` |

The resolver accepts the legacy 47-record family and the structurally validated
48–57-record extended families. Unknown version/count combinations fail with an
actionable warning. Missing params, settings, grid, or heights records are
required failures; missing or malformed optional records warn and disable only
their consumers. A trailing empty CRLF record is retained, matching FMG's split
behaviour.

Pack geometry is reconstructed with the FMG 1.162 `Pack.generate` rules and the
same Voronoi neighbor ordering. Raw `grid.cells.t` is preserved separately from
the climate-adjusted coast field. The Delaunator port now matches FMG's
`robust-predicates` orientation sign, seed circumcenter, and zero-angle hash
behaviour. Pack array lengths and IDs are validated before population queries
are enabled. During Phase 0 the new arrays and record collections were opt-in through
`ENGINE_AZGAAR_POPULATION_PARSER=1`. Phase 2 enables them by default; setting that
variable to `0` explicitly disables them for compatibility and A/B checks.

Validation added so far:

- `build/c-game/azgaar-map-tests` covers synthetic layout failures, full
  `azgaarWorldLoad` fixtures, and rebuilds both reference maps twice. The active
  map produces 38,609 pack cells and the legacy fixture produces 5,633, with
  deterministic representative positions.
- A headless enabled run validates all pack arrays and compares indexed nearest
  cell queries with linear queries at map boundaries and sampled cells.
- Clean headless frames were inspected with the flag off and on. Byte hashes are
  not a useful equality check because repeated default runs also vary at a
  similar pixel level; no new population props are generated in Phase 0.

### Phase 0 acceptance results (baseline)

- `build/c-game/azgaar-map-tests` now exercises the complete `azgaarWorldLoad`
  path for the active map, the legacy fixture, and synthetic unknown-layout,
  missing-required, missing-optional, and malformed-optional fixtures. Missing
  required pack arrays disable only pack queries; optional failures leave the
  world load successful.
- Authored query checks: active pack cell 5633 returns population `1.6971`,
  state `5` (`Poplarland`), province `133` (`Fairmarch`), biome `9`, culture
  `11`, religion `7`, market `21`, prosperity `23`, and development `36`.
  Legacy cell 1000 returns population `12.8298`, state `2`, province `99`, and
  burg `432`. Boundary and outside-map queries agree with nearest-cell zone
  lookups.
- At Phase 0 completion, standalone repeated-load hashes were existing world data
  `0x0e0de0016c858be4` with the parser off, on, and repeated on; population data
  was `0x13fe53fe26e239c1` on and repeated on. Phase 1 subsequently added river
  metadata and burg-suitability fields. Clean headless off/on frames were
  inspected; no new population props were generated in Phase 0.
- Phase 0 baseline headless runtime debug hashes (`ENGINE_AZGAAR_PROPS_DEBUG=1`)
  matched for parser off, on, and a repeated on run: 27 global/tile entries with manifest
  SHA-256 `e9328b8685429a726b5718ad1d66e80dc73b6515dabbcfa55a7ada096771a618`.
  Landmark global hash is `02f175ba76f447ba` (614 instances), settlement global
  hash is `2d7d98342f61cf5a` (26,534), and representative tile `(1,-9)` is
  `fb7c65363095a209` (102,114). The full 25-tile window was regenerated in each
  fresh run.
- Validation exposed and fixed two determinism issues: biome icon entries and
  biome-colour scratch accumulators are now zero-initialized. Deal parsing is
  atomic and fail-soft; legacy object-form deals produce one warning and an
  empty collection rather than per-record warnings and zero-filled records.
  Their semantic conversion remains a Phase 4 follow-up.

## 4. Phases

Phases 0–2 form the initial population pass: schema/pack foundation, small fidelity
fixes, and rural population. Phase 3 (marker registry/POIs) and Phases 4–6 are follow-up
workstreams: they depend on Phase 0 but are not prerequisites for declaring the initial
pass complete. Each follow-up needs its own scope, acceptance criteria, and performance
budget. Before each follow-up starts, record its concrete content targets and numeric
instance, agent, resident-memory, load-time, and render-cost budgets; acceptance must use
those values. Gameplay placeholders and their labels are a separate follow-up workstream
governed by §3.5, not part of the initial population pass.

### Phase 0 — schema and pack-geometry foundation

**Goal:** safely read the data needed by all later phases without changing the current
rendered world.

Tasks:

1. Document the logical section map for the legacy layout and Azgaar 1.162.0.
2. Add logical-section resolution with payload validation, explicit required-section
   failures, and fail-soft warnings for missing or malformed optional sections.
3. Reconstruct pack cells and validate positions, IDs, and array lengths against FMG.
4. Parse the pack-cell arrays needed later: biome, burg, population, culture, state,
   province, religion, goods, market, and route membership.
5. Parse the settings/record collections needed later: goods, cultures, religions,
   journeys, wars, zones, and ice.
6. Build a spatial index for pack cells and other whole-map queries. Replace the current
   empty-pack/linear-zone behavior only after the geometry is validated.
7. Keep the new data behind an initialization flag until Phase 1 acceptance passes.

**Acceptance**

- The active map, at least one legacy-format fixture, and synthetic unknown-layout/
  missing-section fixtures load according to §3.1 without changing existing terrain or
  prop output.
- Pack-cell counts, positions, and array lengths match the FMG reference.
- Zone and population queries return the expected values at known cells, including map
  boundaries.
- Missing optional sections produce warnings, not a failed world load; missing required
  sections fail clearly or disable only the dependent feature.

### Phase 1 — small fidelity fixes using existing data

**Goal:** remove the easiest underuses before adding new content systems.

Tasks:

- Use biome `habitability` as an explicit density/settlement suitability multiplier.
- Give authored `rock` icons a real density or remove them from the icon mix with a
  documented reason; retain the separate geology scatter.
- Apply marker `size` consistently to landmark scale and footprint.
- Use burg `group` for layout/architecture rules and implement `plaza`; use culture for
  style selection once culture records are available.
- Preserve frozen/regular river grouping in the parsed data; defer water/ice rendering to Phase 6.
- Decide whether trails receive a grade-limited corridor like roads; keep their current
  decal and vegetation-clearance behavior until then.

**Acceptance**

- The changes are visible in a headless screenshot or logged placement report.
- Existing roads, rivers, settlements, and vegetation masks still clear correctly.
- Repeated loads produce identical instance data.

### Phase 1 implementation and acceptance results

- Habitability is a bounded `habitability / 100` multiplier for the main species roll,
  grass cards, understory, and burg building counts. Missing values default to neutral
  `100` for older maps.
- Authored `rock` icons use a `0.001/m²` base density (the existing geology density),
  with authored icon weights and the existing overlap/clearance gates. Geology scatter
  is unchanged.
- Marker size scales generated landmark transforms, ruin/mine cluster radii, pool
  decals, and sacred-forest discs. Authored bridges keep their bank-determined span and
  scale the deck cross-section instead.
- Burg groups now provide count/house/height layout rules. `plaza` keeps an open central
  square; monasteries receive a temple; culture type and palette are used when the
  optional population records are enabled, with the state palette as the parser-off
  fallback.
- All 510 section-32 river metadata records are retained separately from the 280 SVG
  render paths: 419 regular and 91 frozen. Frozen/regular rendering remains deferred to
  Phase 6.
- Trails keep their current decal and vegetation-clearance behavior. They do not receive
  a grade-limited terrain corridor in Phase 1; changing 749 trail routes would alter
  traversal and terrain beyond this fidelity pass.
- `build/c-game/azgaar-map-tests` passes, including synthetic habitability/rock/marker/
  river fixtures and active/legacy reference checks. A clean headless frame was captured
  at `/tmp2/azgaar-phase1-clean.jpg`; parser-off and parser-on headless runs complete
  without new errors.
- Repeated parser-on runs produced identical records for all 27 global/tile entries.
  Representative final hashes are landmark `02f175ba76f447ba` (614 instances),
  settlement `444b7e6f2e15a632` (18,612), and tile `(1,-9)` `40722d6045e734cb`
  (74,932). Parser-off settlement output is `aa2adeccc77ae5b9` (18,610), with the same
  representative tile hash.
- Intentional before/after density changes from the Phase 0 measurements: settlements
  26,534 → 18,612 (parser on), and representative tile `(1,-9)` 102,114 → 74,932.
  Landmark count remains 614. Existing caps remain 2,000,000 instances/tile and 220
  regular buildings/burg plus special structures. No new global content category was
  added; load-time, resident-memory, and render-cost profiling remains a follow-up
  measurement rather than a claimed improvement.

### Phase 2 — rural population and settlement-adjacent props

**Goal:** populate land between burgs using the authored population field.

Tasks:

- Convert pack-cell population and biome habitability into bounded rural density.
- Place farms, huts, camps, workshops, and small resource clusters outside burg
  footprints; use `pack.cells.burg` to avoid duplicating the burg cluster system.
- Respect water, river channels, road corridors, settlement plateaus, slope limits, and
  existing prop overlap rules.
- Apply per-tile instance caps and deterministic LOD/culling through the existing props
  pipeline.
- Add a debug placement report with population, biome, and rejection-reason counts.

**Acceptance**

- Populated cells produce rural clusters; unpopulated and unsuitable cells do not.
- No rural building appears in water, on a road/river corridor, or inside a burg footprint.
- Population density scales with the authored values within the recorded numeric caps.
- Tile eviction and regeneration are bit-identical.

### Phase 2 implementation and acceptance results

- Rural density is `min(population × biomeHabitability × 0.0000004, 0.000005)` sites/m².
  New content uses a separate seed derived from the authored FMG seed and map ID, with
  the map-name fallback only when both are absent. Existing map-name scatter seeds are
  unchanged. `ENGINE_AZGAAR_POPULATION_PARSER=0` remains an explicit compatibility/A-B
  switch; the parser is enabled by default in Phase 2.
- A 16 m world-anchored lattice feeds deterministic farm, camp, workshop, hut, rock, and
  mineral clusters. Each owner tile accepts at most 14 sites with 2–4 instances; the
  3×3 owner neighbourhood is bounded by `9 × 14 × 4 = 504` rural instances, below the
  512 rural-instance budget and the existing 2,000,000 total-instance cap. A thread-safe
  owner-site cache avoids rebuilding neighbouring tiles. Farm/workshop cull distance is
  1,200 m and camp cull distance is 800 m; no whole-map rural instance set is resident.
- Placement checks final instance footprints against water, carved rivers, road/river
  masks, settlement footprints, slope, and the existing overlap hash. Footprint or slope
  samples that would cross into an unloaded neighbouring height tile are explicit boundary
  rejections rather than clamped samples. `ENGINE_AZGAAR_PROPS_DEBUG=1` reports candidate
  population, biome counts, site/type counts, and rejection reasons, including boundary.
- Acceptance budgets used for this pass: at most 25 ms added scatter time/tile, 0.5 s
  added load/screenshot time, 64 MiB peak-RSS delta, and 10% added camp-view triangles.
- Measured placement over the 25-tile window: 110 accepted sites and 298 reported rural
  instances, with at most 43 in one tile and rural instances in 10 tiles. Net total tile
  instances increased by 288 after overlap rejection. Repeated final parser-on runs produced
  identical hashes for all 25 tiles; parser-off tiles without rural sites retained their
  previous hashes.
- The uncached owner evaluation cost +47.9 ms/tile on average. The final cached repeat
  measured +19.2 ms/tile (124.0 ms parser-on versus 104.8 ms parser-off), within the 25 ms
  budget. Peak RSS was 1,563,520 KiB parser-on versus 1,524,780 KiB parser-off (+37.9 MiB,
  including parsed population records and the owner cache), within the 64 MiB budget.
  Final script-driven load/screenshot runs took 6.297 s versus 6.089 s (+0.208 s).
- Final camp-view render statistics were 62,265 instances / 249,572 triangles parser-on
  versus 62,258 / 249,032 parser-off: +7 instances and +540 triangles (+0.22%), within the
  10% budget. Species 33 accounted for 8 instances / 544 triangles in that sample. The normal
  parked view has no rural instances inside their cull distances; a temporary preview
  verified the farm, camp, and workshop meshes visually. Clean frames are
  `/tmp2/azgaar-phase2-final2-on.jpg` and `/tmp2/azgaar-final-load-off.jpg`; the camp
  frame is `/tmp2/azgaar-phase2-camp.jpg`.
- `build/c-game/azgaar-map-tests` passes, including new rural density/cap, invalid-cell,
  unsuitable-biome, authored-seed rename-stability, fallback-seed, and default-parser
  regression cases. Final hidden log and screenshot runs completed without new errors.
  The saved player/camera transform was restored byte-for-byte after visual checks.

### Phase 3 — marker registry and points of interest (follow-up)

**Goal:** account for every authored marker and implement the highest-value visual and
gameplay POIs in separate groups.

Tasks:

- Extend `AzgaarMarker` with raw type, name, note, size, and a stable kind registry.
- Implement static/visual types first: inns, merchant houses, guild halls, libraries,
  circuses, fairs, statues, caves, battlefields, and additional ruin/landmark variants.
- Implement gameplay types in a later step: brigands, pirates, sea/lake/hill monsters,
  dungeons, encounters, portals, and similar markers.
- Record every type without a final model as an intentional deferral or an explicitly
  selected gameplay/debug placeholder using §3.5; do not silently skip it or enable
  default-visible placeholders.
- Use marker size and position; avoid duplicate automatic bridges and overlapping POIs.
- Log every marker type as implemented, deferred, unsupported, or an explicitly enabled
  placeholder. Do not silently classify unknown types as `OTHER` without reporting them.

**Acceptance**

- Every reference-map marker type has an explicit disposition; this is registry accounting,
  not a substitute for implementing the phase's feature targets.
- Before implementation, record a concrete high-value static/visual POI subset and expected
  instance counts. Those named targets are required for feature completion; deferring the
  remaining markers is acceptable only as an explicit registry disposition.
- The remaining skipped markers are placed, explicitly deferred with a reason, or covered
  by an explicit gameplay/debug placeholder decision; none is silently dropped.
- Static POIs respect terrain, roads, rivers, settlements, and the recorded numeric
  instance, resident-memory, load-time, and render-cost budgets.

#### Phase 3 scope and budgets (recorded before implementation)

The first static/visual target is all 64 reference-map markers in the nine categories
below. Dedicated procedural mesh variants reuse the existing whole-map landmark slot;
no additional global instance set, agent, or default-visible placeholder is introduced.
Clearance rejections are reported, so 82 is the authored maximum rather than a promise
that invalid terrain will be filled.

| marker type | authored markers | maximum instances | generation |
|---|---:|---:|---|
| inns | 31 | 31 | one dedicated inn building variant |
| merchant houses | 13 | 13 | one dedicated merchant-house/stall variant |
| guild halls | 4 | 8 | hall variant + tower |
| libraries | 1 | 1 | one dedicated columned library variant |
| circuses | 6 | 6 | one multi-tent circus variant |
| fairs | 1 | 2 | fair tent variant + workshop stall |
| statues | 3 | 3 | one dedicated statue variant |
| caves | 2 | 6 | cave-mouth variant + two rock instances |
| battlefields | 3 | 12 | two ruin pieces + camp variant + rock rubble |
| **total** | **64** | **82** | |

Phase 3 acceptance budgets are: no more than 82 new landmark instances (4,920 bytes at
60 bytes/instance), no more than 1 MiB added resident mesh/metadata storage, no more
than 50 ms added landmark generation time, no more than 16 MiB peak-RSS delta, no more
than 0.25 ms added CPU cull time for the new global set, and no more than 10% added
triangles in a POI-view render sample. These are ceilings, not claimed improvements;
before/after measurements must be recorded in the acceptance results.

Registry dispositions are explicit for every raw type. The eight existing implemented
kinds remain implemented; the nine targets above bring the total to 17 implemented
kinds. Gameplay types
(`brigands`, `dungeons`, `encounters`, `hill-monsters`, `lake-monsters`, `pirates`,
`portals`, `sea-monsters`) are deferred to Phase 5. Static types without a final model
(`canoes`, `customs-houses`, `dances`, `disturbed-burials`, `jousts`, `migration`,
`mirage`, `necropolises`, `party`, `rifts`) are deferred with a missing-model reason.
Unknown types are `unsupported` and warned; no type is silently treated as `OTHER`.

### Phase 3 implementation and acceptance results

- `AzgaarMarker` now retains raw type, name, note, size, stable kind, and disposition.
  The load log accounts for every raw type; the reference map has 100 implemented,
  308 deferred, and zero unsupported markers. No default-visible placeholders were added.
- All nine static/visual targets have dedicated procedural variants in the existing
  landmark slot. The reference map placed 76 of the 82 maximum instances: inns 29,
  merchant houses 13, guild halls 8, libraries 1, circuses 5, fairs 2, statues 3,
  caves 3, and battlefields 12. Every category is represented.
- Placement uses source-height POI sampling, authored-plus-interpolated water checks,
  road/river/slope/bounds/overlap rejection, and a deterministic four-ring clearance
  search capped at 64 m. Settlement buildings and automatic bridges avoid POI
  footprints. Final candidate rejections were water=2, slope=4, overlap=1; river,
  road, boundary, and cap rejections were zero.
- `build/c-game/azgaar-map-tests` passes, including raw metadata, unknown-type,
  disposition, and repeated-load hash checks. Hidden log and screenshot runs pass.
  Two final debug runs produced identical placement records for all 76 instances.
- The nine new mesh rows contain 1,036 vertices / 1,914 indices (57,384 geometry
  bytes). The 76 instances occupy 4,560 bytes; retained raw marker text is 48,011
  bytes before object overhead. These are within the 1 MiB mesh/metadata budget.
- POI-off/on generation measured 7.045 ms versus 10.754 ms (+3.709 ms, below 50 ms).
  Peak RSS was 1,560,836 KiB versus 1,560,796 KiB (no increase, below 16 MiB).
  Screenshot runs took 6.347 s versus 6.377 s (+0.030 s). The cull compaction stage
  measured 0.006–0.023 ms across A/B runs, below 0.25 ms; startup upload/lock
  contention is reported separately by `ENGINE_HITCH_DEBUG` and is not included in
  that compaction figure.
- Settled battlefield-view statistics were 54,276 instances / 223,776 triangles
  POI-off versus 54,280 / 224,590 POI-on: +4 instances and +814 triangles (+0.36%),
  below the 10% render budget. Clean and variant screenshots are under `/tmp2/`
  (`azgaar-phase3-clean.jpg`, `azgaar-phase3-poi.jpg`, and the inn/cave/circus/
  statue/library captures). Saved player/camera transforms were restored byte-for-byte.

### Phase 4 — goods, resources, and markets (follow-up)

**Goal:** turn authored economic data into world placement without simulating the whole
FMG economy.

Tasks:

- Parse goods definitions, per-cell good IDs, market records, and deal records using the
  Phase 0 schema resolver.
- Place resource nodes according to goods distribution and biome/height constraints.
- Place markets/trade posts at their associated burgs and avoid duplicate mine/POI placements.
- Optionally visualize important trade/deal connections as routes or markers; do not
  require a full trade simulation for the initial pass.
- Record missing goods/resource/market assets as explicit deferrals; use placeholders
  only under §3.5's selected gameplay/debug policy.
- Add caps so dense economic data cannot exhaust the props budget.

#### Phase 4 scope and budgets (recorded before implementation)

The first economic target is the 14 raw extractable goods with an asset-backed generic
node: Stone, Marble, Iron, Copper, Tin, Silver, Gold, Salt, Gemstones, Saltpeter, Coal,
Oil, Clay, and White sand. In the reference map these occur in 49 pack cells (27 rock
and 22 mineral cells). Each authored cell contributes at most one two-instance site;
other goods remain explicit missing-asset deferrals rather than default placeholders.
Trade/deal route visualization is optional and is not part of this pass.

| target | authored reference count | instance cap | generation |
|---|---:|---:|---|
| rock resource cells | 27 | 54 instances | existing rock mesh, authored good tint |
| mineral resource cells | 22 | 44 instances | existing mineral mesh, authored good tint |
| markets | 28 | 28 instances | one dedicated market mesh in the existing settlement global set |
| **total** | **49 resource cells + 28 markets** | **126 instances** | no new global instance set |

General bounds are 512 precomputed resource sites, two instances/site, and 64 accepted
economic instances/streamed tile. Markets use one deterministic clearance search per
record and are accepted only inside their associated burg. Resource lookup uses the
existing pack-cell spatial index and final-instance tile ownership; no whole-map resource
instance buffer is resident.

Phase 4 acceptance budgets are: no more than 126 new instances (7,560 bytes at 60
bytes/instance), no more than 1 MiB added mesh/metadata storage, no more than 25 ms added
scatter time/tile, no more than 0.5 s added load/screenshot time, no more than 16 MiB
peak-RSS delta, no more than 10% added triangles in a resource/market render sample, no
more than 0.25 ms added CPU cull time, and no more than 5 ms added global upload time.
These are ceilings, not claimed improvements; before/after measurements must be recorded
in the acceptance results.

**Acceptance**

- Resource placement follows the authored good distribution and terrain rules.
- Market placement matches the associated burg and does not overlap existing buildings.
- The placement report accounts for goods with no available asset or suitable cells.
- Every deferred or placeholder fallback has an explicit registry disposition and, when
  placeholders are enabled, a visible label identifying its good/type.

### Phase 4 implementation and acceptance results

- `AzgaarGood` now retains its asset class, disposition, authored tint, and deferral
  reason. The reference registry has 14 implemented, 57 deferred, and zero unsupported
  goods; 49 resource sites (27 rock and 22 mineral) are bounded to 512 metadata entries,
  two instances/site, and 64 accepted economic instances/tile. Unknown pack-cell good
  IDs are warned and skipped. No default placeholders were added.
- `AzgaarSettlement::sourceId` retains the authored FMG burg ID while the legacy `id`
  remains unchanged for existing seeds/UI. Markets use `sourceId`, including waterburg
  stilt placement. All 28 reference markets placed in the existing settlement global
  set; resource instances are streamed through the pack-cell spatial index with final
  terrain, road, river, settlement, POI, bridge, slope, and overlap clearance.
- The sampled 25-tile window placed three resource sites/six instances. Final repeated
  parser-on runs produced identical hashes for all 27 global/tile entries: settlement
  `c96ebe616b4cf875` (18,634), landmark `b16fc801efdb37d1` (689), tile `(1,-9)`
  `40722d6045e734cb` (74,932), and tile `(-1,-10)` `15bdad7c954a2f94` (56,722).
- `build/c-game/azgaar-map-tests` passes, including active/synthetic good dispositions,
  unknown IDs, authored market-burg association, and content-seed rename stability.
  Hidden log and screenshot runs pass. Clean and targeted market frames are
  `/tmp2/azgaar-phase4-clean.jpg` and `/tmp2/azgaar-phase4-market-final2.jpg`; the
  saved transform database was restored byte-for-byte after visual checks.
- Final economic-only A/B measurements: direct economic scatter averaged 0.012 ms/tile
  with a 0.245 ms maximum (25 tiles), below 25 ms. Matched wrapper runs varied by at
  most 0.020 s, below 0.5 s. Final shutdown RSS readings were 1,559,380 KiB disabled
  versus 1,562,664 KiB enabled (+3.2 MiB), below 16 MiB. The market mesh adds 125
  vertices/192 indices (6,768 geometry bytes); the 126-instance ceiling is 7,560 bytes.
- Initial settlement global upload measured 0.582 ms disabled versus 0.646 ms enabled
  (+0.064 ms, below 5 ms). Global cull compaction measured 0.121 ms disabled versus
  0.102–0.107 ms enabled, below 0.25 ms. The market-view colour sample increased from
  10,978 instances/4,991,705 triangles to 11,043/5,123,076 (+65 instances, +131,371
  triangles, +2.63%), below 10%. Species 35 accounted for two visible market instances
  and 147 triangles in that sample.
- Trade/deal route visualization and full economic simulation remain optional later
  work; deal tuples are retained without being presented as a completed economy system.

### Phase 5 — NPC journeys, patrols, and conflict (follow-up)

**Goal:** use authored journeys and conflict zones for bounded, visible NPC activity.

Tasks:

- Parse journey names, segment types, transport, speed, duration, and polyline points.
- Spawn a bounded number of NPC agents and follow the authored points with terrain-height
  sampling; handle `Stay` segments as pauses.
- Use existing character/enemy movement where practical; stream or cap agents outside the
  player's area.
- Use war/vassalage and zone records to place camps, patrols, or conflict markers rather
  than starting a full war simulation.
- Connect brigand/pirate/monster markers to the same agent policy where appropriate.
- Use simple labeled placeholder characters only for explicitly selected gameplay-critical
  NPCs, pirates, brigands, and monsters under §3.5; other missing character assets remain
  logged deferrals. Labels follow moving agents when placeholders are enabled.

#### Phase 5 scope and budgets (recorded before implementation)

The first target is the authored journey plus deterministic zone patrols, with
brigand/pirate/monster placeholders available only through
`ENGINE_AZGAAR_PLACEHOLDERS=1`. Unknown transport domains and water/air routes are
explicit deferrals until their movement model exists; they are not treated as land
walks. The reference map's single journey and 12 zones are the initial content set.

The hard caps are 16 resident agents, 8 agents rendered inside a 512 m streaming
radius, and 8 visible labels. One shared 1.8 m procedural NPC mesh is instanced;
there is no per-agent mesh copy. Budgets are at most 1 MiB added mesh/metadata,
16 MiB peak-RSS delta, 0.5 s added load/screenshot time, 0.25 ms added agent
update time, 5 ms added dynamic upload time, and 10% added triangles in an
agent-view render sample. These are ceilings, not claimed improvements; before/after
measurements must be recorded in the acceptance results.

#### Phase 5 water/air increment scope and budgets (recorded before implementation)

The next increment targets four deterministic sea-route agents, selected in ascending
implicit route-index order from authored water-cell polylines. At most 32 water-cell
candidates are validated; routes that cross land or exceed the candidate cap remain
explicit deferrals. The reference map has no authored air journey, so air transport is
supported for valid authored/synthetic journeys but no air content is invented. Sea
routes use an 8 km/h fallback because their route records do not author a speed.

The resident-agent cap increases from 16 to 20 to add four sea routes without removing
existing journey, patrol, or event content. The rendered cap remains eight agents inside
the 512 m streaming radius and the visible-label cap remains eight. The existing shared
NPC placeholder mesh is reused; no per-agent mesh or new global instance set is added.
Budgets are at most four additional resident agents, 1 MiB added mesh/metadata, 16 MiB
peak-RSS delta, 0.5 s added load/screenshot time, 0.25 ms average added agent update
time, 5 ms added dynamic upload time, and 10% added triangles in a sea-route view sample.
These are ceilings, not claimed improvements; before/after measurements must be recorded
in the acceptance results.

#### Phase 5 gameplay-marker debug increment scope and budgets (recorded before implementation)

The next increment targets the reference map's 28 dungeons, six encounters, and 12
portals as debug-only placeholders through `ENGINE_AZGAAR_PLACEHOLDERS=1`. Normal mode
keeps all three categories deferred and does not add agents or instances. The five
existing NPC marker categories retain a six-resident debug allocation; the three new
categories have a 46-resident allocation. With the 14 journey/patrol/sea-route residents
and up to 14 event markers, the debug resident cap is 80 (normal cap remains 20). The
rendered-agent and visible-label caps remain eight, and the existing shared NPC mesh is
reused without a new mesh or global instance set.

Budgets are at most 60 additional debug-only resident agents, 1 MiB added mesh/metadata,
16 MiB peak-RSS delta, 0.5 s added load/screenshot time, 0.25 ms average added agent
update time, 5 ms added dynamic upload time, and 10% added triangles in a debug-marker
view sample. Invalid terrain and cap deferrals remain explicit; these are ceilings, not
claimed improvements, and before/after measurements must be recorded below.

**Acceptance**

- A journey NPC follows the authored polyline and pauses at authored stops.
- Agent count and update cost remain within the recorded numeric cap and budget.
- Conflict/zone placement is deterministic and does not spawn agents in invalid terrain.
- Selected gameplay-critical NPCs, pirates, and brigands have readable labels above their
  enabled placeholders, including while moving; deferred entries remain logged rather than
  default-visible.

### Phase 5 implementation and acceptance results (increment)

- `AzgaarJourney` now evaluates authored world-space polylines with kilometre/hour speed
  conversion, explicit-hour durations, and zero-distance `Stay` pauses. Synthetic tests cover
  transport domains, malformed routes, exact segment boundaries, and duration precedence;
  `build/c-game/azgaar-map-tests` passes.
- `AzgaarAgents` provides a bounded 16-resident/8-rendered/8-label policy with a 512 m streaming
  radius. Normal mode places one journey agent, nine zone patrols, and six event conflict
  markers; three zone patrols that crossed invalid terrain and overlapping/capped events are
  explicitly deferred. `ENGINE_AZGAAR_PLACEHOLDERS=1` reserves six slots for marker
  placeholders before event markers, and the registry reports 249 placeholder dispositions;
  normal mode leaves those records deferred.
- A shared procedural NPC mesh is instanced through a new asynchronous dynamic props slot;
  there is no per-agent mesh copy or combat-AI coupling. The mesh is 182 vertices / 348 indices
  (116 triangles, 10,128 geometry bytes), below the 1 MiB budget.
- The anchored no-jitter RmlUI label pool shows `Ser Dafydd of Rhyd — Wandering NPC
  (placeholder)` above the agent, with distance fade, off-screen culling, and an eight-label
  cap. Verified captures are `/tmp2/azgaar-phase5-journey3.jpg` and
  `/tmp2/azgaar-phase5-timing.jpg`; the original transform database was restored byte-for-byte.
  Moving-label tracking is implemented; moving-camera validation is recorded below.
- Agent update measured 0.086–0.105 ms/frame in steady state. After moving dropped async
  uploads to a fence-checked retire queue, the active-view first 60-frame warm-up averaged
  0.136 ms with a 0.551 ms maximum and no multi-millisecond slow frames; this is within the
  0.25 ms average update budget. Dynamic agent uploads remained below the 5 ms ceiling in the
  sampled runs. Matched wrapper runs took 10.477 s agents-off versus 9.419 s agents-on, and
  peak RSS was 1,456,484 KiB versus 1,443,384 KiB; these runs show variance, not a claimed
  improvement. The single NPC contributes 116 triangles in the agent-view sample, below the
  10% render budget.
- Moving-camera label precision is validated with hidden eight-frame
  `ENGINE_TAA_GHOST_MOUSE_LOOK=1` sequences at large world coordinates:
  `/tmp2/azgaar-phase5-moving-label_1.jpg` … `_8.jpg` cover the paused authored NPC, and
  `/tmp2/azgaar-phase5-patrol-moving-label_1.jpg` … `_8.jpg` cover the moving
  `Anratan Intervention` patrol. In the patrol run the label stayed above the agent while its
  logged position advanced from `(-28774.17, 10523.79)` to `(-28774.52, 10523.35)`; both
  sequences completed without the earlier props-worker teardown assertion. The saved transform
  database was restored byte-for-byte (SHA-256 `3f07b51643a851e861fc17e171e362420e228668c7bc5350e26de07083a2558b`).
  The earlier one-second screenshot could still hit that assertion in
  `azgaarWorldBiomeHabitability`; it reproduces with agents disabled and remains a separate
  pre-existing streaming race.
#### Phase 5 water/air implementation and acceptance results

- Transport domains now drive per-segment agent admission and height sampling: land uses
  terrain, water uses the sea surface, and air uses 80 m above the higher of terrain and
  sea level. Unknown transports remain deferred. Authored route point pack-cell IDs are
  retained; the road corridor explicitly uses position-based height sampling, preserving
  its previous behavior without treating pack IDs as grid IDs.
- The final reference run selected routes 784, 801, 804, and 813: four implemented and
  306 deferred. Of the deferrals, 262 routes failed the all-water prefilter and one
  additional candidate failed path validation; the remainder are cap/unexamined
  deferrals. The final 20 residents comprise one authored journey, nine zone patrols,
  four sea routes, and six event markers. Rendered and visible-label caps remain eight.
- Sea route 804 rendered one agent while its label advanced from `(11676.32, 314.16)`
  to `(11677.63, 322.95)` across the sampled frames. The final valid hidden runs and
  `build/c-game/azgaar-map-tests` pass. Transform rows were identical before and after;
  hidden/fast-fly save guards preserved the parked location.
- Matched screenshot wrapper runs took 6.383 s agents-disabled versus 6.356 s enabled
  (-0.027 s), with peak RSS 1,513,056 versus 1,514,384 KiB (+1.30 MiB). These are
  within the 0.5 s and 16 MiB ceilings, not a claimed improvement.
- The instrumented sea view measured 0.131–0.173 ms average agent updates (0.704 ms
  maximum sampled frame) and 284 dynamic agent uploads averaging 0.095 ms with a 0.474 ms
  maximum, within the 0.25 ms average-update and 5 ms upload ceilings.
- No new mesh or global instance set was added. One rendered sea agent contributes 116
  triangles in the agent slot (four-agent ceiling: 464). `ENGINE_LOG_FPS=1` `PERF` records
  now include whole-scene draw calls, instances, and triangles. Matched settled route-804
  views measured 2,056 draw calls / 37,493 instances / 9,713,539 triangles agents-off
  versus 2,061 / 37,498 / 9,714,011 agents-on: +5 / +5 / +472 triangles (+0.00486%),
  within the 10% whole-scene budget. The route capture is
  `/tmp2/azgaar-phase5-sea-on.jpg`; the matched logs are
  `/tmp2/azgaar-phase5-sea-off.log` and `/tmp2/azgaar-phase5-sea-on.log`. The temporary
  route camera and flying-camera status were restored byte-for-byte with the original
  player/camera transforms.
- Preserving authored route IDs intentionally changed the standalone existing-world hash
  from `0x2b5ca05556213551` to `0x22a676a7ef9eacb9`; parser-off, parser-on, and repeated
  loads remain identical, and the population hash remains `0x0dbd2859e614be5c`.
- Remaining Phase 5 work is explicit: actual dungeon/encounter/portal gameplay behavior
  (debug placeholders are implemented), final character models, and full war/event
  simulation. Phase 6 environmental/route polish is unchanged.

#### Phase 5 gameplay-marker debug implementation and acceptance results

- Normal mode remains at 100 implemented / 308 deferred / zero unsupported markers and
  20 resident agents. `ENGINE_AZGAAR_PLACEHOLDERS=1` reports 100 implemented / 13 deferred /
  zero unsupported / 295 placeholder dispositions: the existing 249 NPC markers plus the
  46 new dungeon/encounter/portal markers. The debug reference run accepted 70 residents
  (14 journey/patrol/sea-route agents, six core NPC placeholders, 43 extended markers, and
  seven event markers), below the 80-resident debug cap; rendered and visible-label caps
  remain eight. Dungeon 95, portal 387, and encounter 406 were rejected for invalid terrain
  and remain explicit deferrals. No normal-mode marker agents or instances were added.
- `AzgaarAgentGui` now fetches the full debug resident bound before selecting the eight
  highest-priority visible labels, preventing the larger pool from starving later labels.
  The shared NPC mesh is reused; no new mesh or global instance set was added.
- The synthetic normal/debug registry regression passes, the full build and
  `build/c-game/azgaar-map-tests` pass, and hidden normal/debug runs complete. The final
  nearby capture `/tmp2/azgaar-phase5-markers-final.jpg` shows `Dungeon — Dungeon
  (placeholder)` above source marker 82 with one rendered agent and one label. The saved
  transform database was restored byte-for-byte (SHA-256
  `ecad783d2317d1739c76ac92a51f6caa54e03150e2524b3aa5b52628ce4632ff`).
- Matched original-pose wrapper runs took 8.760 s normal versus 8.765 s debug (+0.005 s),
  with maximum RSS 1,530,920 versus 1,491,356 KiB (-38.6 MiB; variance, not a claimed
  improvement). Original-pose update averages were 0.032–0.048 ms normal versus
  0.059–0.093 ms debug. The nearby non-hitch run measured 0.223 ms for its first 60-frame
  window and 0.139–0.166 ms afterward; the hitch-instrumented steady windows were
  0.155–0.171 ms (its first instrumented warm-up window was 0.274 ms).
- The nearby hitch sample recorded 287 agent uploads averaging 0.096 ms with a 0.449 ms
  maximum, below the 5 ms ceiling. Matched settled nearby `PERF` views measured 178 draw
  calls / 222 instances / 3,648,929 triangles normal versus 185 / 229 / 3,649,617 debug:
  +7 / +7 / +688 triangles (+0.01885%), below the 10% render budget.

#### Debug placeholder expansion — all deferred markers and goods

The debug-only expansion covers every deferred registry entry, not only the original
gameplay categories. Normal mode keeps deferred markers/goods deferred. With
`ENGINE_AZGAAR_PLACEHOLDERS=1`, their dispositions become `placeholder` and stationary
instances are created through the existing dynamic agent slot. Each deferred marker uses
its authored position. Each deferred good uses its first valid authored pack cell, or a
deterministic market-burg fallback when no authored cell exists; fallback labels include
`market fallback`. Invalid or unplaceable records remain explicit deferrals.

The debug resident cap is 512 (normal cap 24), while the rendered-agent cap, visible-label
cap, and 512 m streaming radius remain eight/eight/512 m. The shared NPC mesh is reused;
no new mesh or global instance set is added. Stationary placeholders skip redundant
per-frame terrain samples.

Final reference-map debug run: 308 marker placeholders and 57 good placeholders accepted,
including 34 market-burg fallbacks, with zero rejected/no-location entries and 390 total
residents. `build/c-game/azgaar-map-tests` passes, including normal/debug registry
coverage for a deferred static marker and good. Hidden debug runs complete without errors;
a targeted run produced streamed label snapshots for marker source 299. Final parked
60-frame update averages were 0.041–0.060 ms with 390 residents; the targeted view was
0.110–0.171 ms. The saved transform database was restored byte-for-byte (SHA-256
`5caae9fe1d21e64aab29fbb4ce8447c81bcb529fe61162d28a9417fb86cf4aa1`).

### Phase 6 — environmental completeness and polish (follow-up)

**Goal:** cover the remaining authored environmental and route data after the main
population systems are stable.

Tasks:

- Add frozen-river and ice/glacier rendering or an explicit deferred asset decision.
- Extend sea-route visualization/boat/agent paths beyond the four-agent Phase 5 subset
  if maritime population is desired.
- Add support for additional biome icons and region/culture-specific prop variants.
- Re-check trail corridor behavior and route/river/POI clearance after all content exists.

#### Phase 6 frozen-river increment scope and budgets (recorded before implementation)

The first environmental target is the 45 reference-map frozen rivers that have an
SVG centerline. They reuse the existing carved river ribbon and pass; the vertex
material flag selects a static, opaque ice surface instead of flowing-water
refraction. The other 46 frozen metadata records have no SVG geometry and remain
explicitly deferred. No new global instance set, agent, mesh, or default-visible
placeholder is introduced. The 5,970 iceberg and 32 glacier polygons remain an
outstanding mesh/streaming decision and are not silently represented by rock or
other props.

The hard caps are 45 frozen ribbon paths, zero additional instances/agents/meshes,
and one existing river draw. Budgets are at most 50 ms added river-build time, 0.5 s
added load/screenshot time, 16 MiB peak-RSS delta, and 10% added whole-scene triangles
in a frozen-river view. These are ceilings, not claimed improvements; before/after
measurements must be recorded below.

#### Phase 6 frozen-river implementation and acceptance results

- `AzgaarRivers` marks frozen ribbon vertices through `SceneVertex::joints`; the
  Vulkan river pass consumes that field as vertex attribute 4. The vertex/fragment
  shaders select a static, opaque ice surface with world-anchored ice noise and
  cracks, while regular rivers retain the existing flowing-water path.
- The reference run logged 280 rivers, 45 frozen ribbons, 527,208 ribbon vertices,
  1,579,944 indices, and 132,013 hash points. The other 46 frozen metadata records
  have no SVG geometry and remain deferred. No new instance set, agent, mesh, or
  default-visible placeholder was added.
- `./scripts/build.sh` and `build/c-game/azgaar-map-tests` pass. The regression
  check covers the 45 frozen SVG centerlines. Hidden normal and top-down `Ebble`
  captures are `/tmp2/azgaar-phase6-frozen-current.jpg` and
  `/tmp2/azgaar-phase6-ebble-topdown.jpg`; the original transform database was
  restored byte-for-byte (SHA-256 `ecad783d2317d1739c76ac92a51f6caa54e03150e2524b3aa5b52628ce4632ff`).
- Matched original-pose wrapper runs measured 8.759776 s / 1,530,920 KiB before
  versus 8.777 s / 1,540,100 KiB after (+0.017 s, +8.97 MiB), within the 0.5 s and
  16 MiB ceilings. A first after-repeat measured 8.780 s / 1,575,040 KiB, showing
  run-to-run RSS variance rather than a claimed improvement. River-build timings
  were 758.4 ms before and 728.7/732.1 ms after; no additional build pass was added.
- Settled matched `PERF` samples had identical 1,771 draw calls, 57,118 instances,
  and 9,677,925 triangles before and after; GPU frame time was 4.317 ms versus
  4.293 ms (variance, not a claimed improvement). The instrumented top-down frozen
  view recorded 212 draw calls / 734 instances / 5,627,983 triangles at about
  3.49 ms GPU frame time. There is no added geometry or triangle delta by construction.
- Remaining Phase 6 work after the frozen-river increment was the 46
  metadata-only frozen records, 32 glacier polygons (subsequently implemented
  by the terrain-mask increment), optional expansion beyond four sea-route
  agents, additional biome/culture variants, and the final trail/route
  clearance re-check.

#### Phase 6 iceberg-polygon increment scope and budgets (recorded before implementation)

The first ice-polygon target is all 5,970 reference-map `iceberg` records. Their
closed or implicitly closed outlines are triangulated as authored and appended to
the existing river/ice mesh at sea level; this reuses the static opaque-ice shader
and one draw without substituting rock props or adding instances/agents. The 32
`glacier` polygons remain deferred to a separate terrain-aware increment. Duplicate
consecutive/closing points are removed, and unknown, degenerate, or self-intersecting
outlines receive explicit deferral/unsupported warnings rather than partial geometry.

The reference data cleans to 35,729 vertices and 23,789 triangles (71,367 indices).
Hard caps are 5,970 implemented iceberg polygons, 35,814 source vertices, and 71,622
indices. The increment adds no draw call, instance, agent, or new mesh/pass. Budgets
are at most 4 MiB added CPU/GPU mesh storage, 50 ms added river/ice build time, 0.5 s
added load/screenshot time, 16 MiB peak-RSS delta, and 10% added whole-scene triangles
in an iceberg-view sample. These are ceilings, not claimed improvements; before/after
measurements must be recorded below. `ENGINE_AZGAAR_ICE_DISABLED=1` provides an A/B
switch without disabling ordinary rivers.

#### Phase 6 iceberg-polygon implementation and acceptance results

- `AzgaarIce` retains the authored kind, size, raw type, and a missing-cell
  sentinel. A standalone ear-clipping triangulator removes consecutive/closing
  duplicates and rejects malformed, zero-area, and self-intersecting outlines
  atomically. The reference run implemented all 5,970 icebergs with zero
  deferrals; at that increment, 32 glaciers remained deferred to the following
  terrain-mask work, and unknown types are unsupported. The mesh contains
  35,729 vertices / 71,367 indices (23,789
  triangles), bringing the shared total to 562,937 vertices / 1,651,311 indices.
- Icebergs use a resident whole-map static mesh in the existing river/ice draw;
  no per-tile streaming was added because the complete increment is only 2.18 MiB
  of vertex/index data and 23,789 triangles. There are no new instances, agents,
  draw calls, meshes, or passes. `ENGINE_AZGAAR_ICE_DISABLED=1` provides the A/B
  control without disabling ordinary rivers.
- `./scripts/build.sh` and `build/c-game/azgaar-map-tests` pass. Tests cover the
  exact reference registry/triangulation totals plus concave, duplicate-point,
  self-intersecting, zero-area, and malformed synthetic outlines. Enabled and
  disabled hidden runs completed without new errors.
- Matched original-pose wrapper runs measured 8.773141 s / 1,539,484 KiB enabled
  versus 8.778361 s / 1,529,468 KiB disabled (-0.005220 s, +10,016 KiB / +9.78
  MiB). River/ice build time was 750.2 ms versus 720.6 ms (+29.6 ms). Vertex and
  index data add 2,286,292 bytes (2.18 MiB). All are within the recorded ceilings;
  the wall-time difference is variance, not a claimed improvement.
- Settled original-pose `PERF` samples had identical 1,771 draw calls and 57,118
  instances, with 9,677,925 triangles disabled versus 9,701,714 enabled (+23,789,
  +0.246%). The matched iceberg view had 75 draw calls / 65,595 instances in both
  runs and 5,360,275 versus 5,384,064 triangles (+23,789, +0.444%), within 10%.
- Enabled/disabled iceberg captures are `/tmp2/azgaar-ice-on-view.jpg` and
  `/tmp2/azgaar-ice-off-view.jpg`; the clean enabled capture is
  `/tmp2/azgaar-ice-clean.jpg`. The temporary flying-camera pose was restored
  from the pre-capture database backup, including flying status 0 and the original
  player transform at `(-3642.31, 364.64, -17204.89)`.

#### Phase 6 glacier-mask increment scope and budgets (recorded before implementation)

The next environmental target is all 32 reference-map `glacier` polygons. They
are rasterized into the G channel of the existing RGBA8 world-mask texture at
the climate-grid resolution and sampled by the terrain shader, which applies
the ice material directly to the rendered terrain. This avoids a large
terrain-conforming mesh and cannot clip through the heightfield. The R channel
retains the existing sea/foam mask. Invalid, degenerate, or self-intersecting
glacier outlines are rejected atomically with explicit deferral warnings.

The hard caps are 32 authored mask records and zero additional vertices,
indices, instances, agents, textures, or draw calls. Budgets are at most 50 ms
added world-mask build time, 0.5 s added load/screenshot time, 16 MiB peak-RSS
delta, and 10% added whole-scene triangles in a glacier-view sample (zero by
construction because the terrain geometry is unchanged). `ENGINE_AZGAAR_ICE_DISABLED=1`
clears the glacier mask as well as the existing ice mesh for A/B checks;
`ENGINE_AZGAAR_GLACIER_MASK_DISABLED=1` disables only the mask for a clean
render comparison with icebergs still enabled.

#### Phase 6 glacier-mask implementation and acceptance results

- `AzgaarIce` validates and cleans each authored outline with the existing
  triangulator, then scanline-rasterizes it into the G channel of the existing
  RGBA8 world-mask texture. The reference run reports 32 implemented and zero
  deferred; invalid synthetic outlines are rejected atomically with warnings.
  The R channel remains the sea/foam mask. The terrain shader applies a
  blue-white, world-anchored ice material and suppresses grass on covered ground.
  No new mesh, instance set, agent, texture, or draw call was added.
- `./scripts/build.sh` and `build/c-game/azgaar-map-tests` pass, including the
  32-reference-glacier mask check and synthetic valid/invalid coverage cases.
  Hidden normal and targeted zero-speed `FAST_FLY_CELL=11170` runs complete
  without new errors. Clean captures are `/tmp2/azgaar-glacier-clean-on.jpg`
  and `/tmp2/azgaar-glacier-clean-off.jpg`; the HUD captures are
  `/tmp2/azgaar-glacier-final-on.jpg` and `/tmp2/azgaar-glacier-final-off.jpg`.
  The saved transform rows were unchanged by the verification runs.
- Mask construction measured 17.9–18.0 ms, below the 50 ms ceiling. Warm
  matched wrapper runs measured 8.729 s on versus 8.735 s off (-0.006 s), below
  the 0.5 s ceiling; a cold on run including the rebuild (9.688 s) was excluded
  from the gameplay measurement. Peak RSS varied between pairs (warm on
  1,268,392 KiB versus off 1,310,204 KiB; earlier pair 1,311,884 versus
  1,314,148 KiB), so no positive RSS delta or improvement is claimed.
- Mask-only settled `PERF` samples were identical: 35 draw calls, 20 instances,
  and 10,475,082 triangles on and off. GPU frame-time samples were about 3.2 ms
  in both runs (variance, not a claimed improvement), with zero added triangles
  by construction. The all-ice A/B additionally removes the 23,789 iceberg
  triangles, which is why the mask-only switch is used for this comparison.
- Remaining Phase 6 work is the 46 metadata-only frozen river records and
  culture-specific final prop variants; expansion beyond eight sea-route agents
  remains optional future work.

#### Phase 6 land-route clearance increment scope and budgets (recorded before implementation)

The final clearance target is the existing 30 roads and 749 trails. Reuse the
road-corridor spatial index for a roads-plus-trails placement query, while
keeping roads as the only grade-limited height corridor. POI and house/hut/market
footprints check their centres and corners; sea routes remain excluded. Trails
keep their current natural-height decals rather than receiving a new terrain
corridor. This adds no content or render objects.

Hard caps are zero additional instances, agents, meshes, textures, and draw
calls; global landmark/settlement and streamed-tile instance counts must not
increase. Budgets are at most 50 ms added route-index build time, 0.5 s added
load/screenshot time, 16 MiB peak-RSS delta, and no added rendered triangles
(the 10% ceiling is therefore not expected to be approached). Before/after
reference-map counts, hashes, and timings are recorded below.

#### Phase 6 land-route clearance implementation and acceptance results

- `azgaarRoadCorridorBuild` now indexes roads and trails, including isolated
  authored points, while `azgaarRoadCorridorSample` remains roads-only for
  height/decal behavior. POI and house/hut/market clearance checks the centre
  and four footprint corners; sea routes remain excluded.
- Matched baseline/after reference runs used the same saved transforms:
  - Route-index build: 17.278 ms before versus 32.112 ms after (+14.834 ms,
    below the 50 ms ceiling). Landmark generation was 10.072 ms versus
    10.014 ms (run variance).
  - Wrapper time/RSS: 8.900 s / 1,614,396 KiB before versus 8.754 s /
    1,559,832 KiB after. These differences are run variance, not a claimed
    improvement, and are within the 0.5 s and 16 MiB ceilings.
  - Settled agents-disabled `PERF`: 2,263 draw calls / 65,244 instances /
    10,861,266 triangles before versus 2,269 / 65,295 / 10,891,254 after:
    +6 draw calls, +51 instances, +29,988 triangles (+0.276%). The triangle
    increase is below the 10% budget. The literal zero-additional-draw-call
    cap was not met; the user explicitly chose to retain the full clearance
    fix and record this deviation.
- Reference placement changed intentionally: landmark hash/count stayed at
  689 instances but changed from `b16fc801efdb37d1` to `ad2219eaef4a28ff`
  (POI instances 76 → 75, inns 29 → 28, automatic bridges 552 → 553).
  Settlement hash/count changed from `c96ebe616b4cf875` / 18,634 to
  `6c392919f8153c72` / 16,262 as house/hut footprints intersecting trails
  were rejected; all 28 markets still placed. All 25 streamed-tile instance
  hashes were identical before and after.
- `./scripts/build.sh` and `build/c-game/azgaar-map-tests` pass, including
  trail midpoint/edge, overlapping-road height, sea-route, isolated-point,
  and footprint regression cases. Final hidden log and clean screenshot
  `/tmp2/azgaar-clearance-final.jpg` completed without new errors; transform
  rows were unchanged.

#### Phase 6 snowy-biome icon increment scope and budgets (recorded before implementation)

The reference map's only distinct but currently collapsed biome icon is
`coniferSnow`: the Taiga biome (ID 9) has 4,455 pack cells using that icon,
while every other authored icon already has a species mapping. The final
implementation uses dedicated snow species IDs whose variant rows alias the
existing conifer near/far/far2 index ranges, bounds, and cull spheres. A
`PROPS_VARIANT_FLAG_SNOW` material flag makes only tintable canopy parts blue-white
in both the mesh shader and impostor bake; bark keeps its authored texture. Normal
and snow icons are separate weighted species when a biome authors both.
`ENGINE_AZGAAR_SNOW_DISABLED=1` maps the snow icon back to the ordinary conifer for
an A/B control without changing placement.

Implementation revision after the visual A/B: a tint-only approach was insufficient
because the green leaf textures remained green. Dedicated snow rows add 24 variant
metadata rows and up to eight snow impostor atlas variants, but no duplicated vertex
or index data. Tile instance counts must not increase and no agents are added.
Separate species ranges can change visible-instance and draw-call totals, and the
snow atlas variants add cache storage; these are measured deviations rather than
assumed zero. With that revision approved, budgets are at most 25 ms added scatter
time/tile, 0.5 s added load/screenshot time, 16 MiB peak-RSS delta, and 10% added
triangles in a snow view. Before/after reference-map counts, hashes, timings, and
targeted captures are recorded below.

#### Phase 6 snowy-biome icon implementation and acceptance results

- `./scripts/build.sh` (including shader compilation) and
  `build/c-game/azgaar-map-tests` pass. The reference Taiga icon is retained as a
  distinct snow species; disabled mode uses the ordinary conifer path. Snow variant
  rows share conifer geometry and carry the snow material flag through near, far,
  far2, and impostor rendering. Disabled mode also skips snow metadata and atlas
  requests (40 registered variants versus 48 enabled). Targeted captures
  `/tmp2/azgaar-snow-final-target-on.jpg` and
  `/tmp2/azgaar-snow-final-target-off.jpg` show white canopies with unchanged brown
  bark. The impostor log also shows all eight `s37` snow atlas variants ready and
  the species-39 card tier live, without new runtime errors.
- The 25-tile reference window contains 1,502 near snow instances in four tiles:
  `(-3,-10)=327`, `(-3,-11)=331`, `(-4,-10)=578`, and `(-4,-11)=266`. Tile totals
  are unchanged. Only those four tile hashes change; the other 21 hashes are
  identical. Final snow hashes are `5a399a7e20ebe40d`, `47bf605d5f8f37f3`,
  `a1ffe2f481f3e50b`, and `ff02ac7513bfb83f`, respectively. A repeated snow-on
  run reproduced all 25 tile hashes.
- Matched original-pose runs with agents disabled measured 10.785747 s / 1,590,192
  KiB snow-off versus 10.788897 s / 1,594,232 KiB snow-on (+0.003150 s, +3.95 MiB).
  Scatter averaged 110.396 ms versus 110.480 ms per tile (+0.084 ms), within the
  25 ms budget. Settled original-pose `PERF` was identical at 2,269 draw calls,
  65,295 instances, and 10,891,254 triangles.
- The targeted snow view measured 2,049 draw calls / 58,450 instances / 10,989,438
  triangles snow-off versus 2,075 / 58,487 / 11,435,738 snow-on: +26 draw calls,
  +37 visible instances, and +446,300 triangles (+4.061%). The triangle increase is
  within the 10% budget; the instance and draw-call increases are the explicitly
  approved separate-species deviation. The eight snow atlas variants occupy
  13,104,000 bytes of cache data (8 × 1,638,000); the matched peak-RSS delta was
  +3.95 MiB, within the 16 MiB budget.
- The saved transform database was restored byte-for-byte after the temporary
  targeted-camera checks (SHA-256
  `8e09193909eff75ffd7ae1c9d2f914dc83b7266a8fd4ba3890e9b643e3aa2c52`).

#### Phase 6 sea-route expansion increment scope and budgets (recorded before implementation)

The next increment extends the existing four deterministic sea-route agents to eight
total agents (four additional), selected in ascending implicit route-index order from
authored water-cell polylines. At most 64 water-cell candidates are validated; routes
that cross land, fail path validation, or exceed the candidate/agent caps remain
explicit deferrals. No air content is invented, and sea routes retain the 8 km/h
fallback because their route records do not author a speed.

The normal resident-agent cap increases from 20 to 24 and the debug cap from 80 to 84
so the additional routes do not remove existing journey, patrol, marker, or event
content. The rendered-agent cap remains eight inside the 512 m streaming radius and
the visible-label cap remains eight. The existing shared NPC placeholder mesh is
reused; no per-agent mesh or new global instance set is added.

Budgets are at most four additional resident agents, 1 MiB added mesh/metadata, 16 MiB
peak-RSS delta, 0.5 s added load/screenshot time (including candidate validation),
0.25 ms average added agent update time, 5 ms added dynamic upload time, and 10% added
whole-scene triangles in a sea-route view sample. These are ceilings, not claimed
improvements; before/after measurements must be recorded in the acceptance results.

#### Phase 6 sea-route expansion implementation and acceptance results

- The reference run examined 11 water-cell candidates and implemented eight routes
  (784, 801, 804, 813, 824, 828, 834, 836); routes 809, 819, and 830 were rejected
  for invalid terrain and remain explicit deferrals. Final normal/debug residents are
  24/74 with caps 24/84; rendered and visible-label caps remain eight.
- `./scripts/build.sh` and `build/c-game/azgaar-map-tests` pass. Final hidden normal
  and debug runs complete without new errors. The saved transform database was
  restored byte-for-byte (SHA-256
  `96560a12c2091df124769b6aa94d694992e08d3b94ee5938c104034f6ce39ff6`).
- Matched route-804 wrapper runs measured 10.751318 s / 1,355,696 KiB before versus
  10.774594 s / 1,367,996 KiB after (+0.023276 s, +12.01 MiB), within the 0.5 s and
  16 MiB ceilings. Steady 60-frame agent-update averages were 0.1323 ms versus
  0.1433 ms; 406 dynamic agent uploads averaged 0.0882 ms versus 0.0909 ms with
  maxima 0.666 ms versus 0.706 ms, below the update/upload ceilings.
- The matched new-route view (grid cell 30842) settled at 144 draw calls / 233
  instances / 9,432,236 triangles before versus 146 / 235 / 9,432,468 after:
  +2 draw calls, +2 instances, and +232 triangles (+0.00246%), below 10%. One shared
  116-triangle NPC mesh is reused; no new mesh or global instance set was added.
  The four added routes contain 28 authored points; fixed Agent/segment and
  route/path payloads total 4,240 bytes before allocator/vector overhead
  (4 × 600 + 4 × 208 + 28 × 12 + 28 × 24), below the 1 MiB metadata ceiling.

**Acceptance**

- Implement the phase's named environmental/route targets and pass their acceptance checks.
- Record every remaining reference-map data family's disposition separately as registry
  accounting; deferrals remain outstanding work and do not satisfy the targets above.
- No new content regresses terrain, water, road, or vegetation masking.

## 5. Verification strategy

### Parser and data validation

- Test the active 1.162.0 map, a legacy-format fixture, and synthetic unknown-layout,
  missing-required-section, and missing-optional-section fixtures.
- Verify section resolution, array lengths, stable IDs, and representative queries at
  known pack cells, burgs, markers, routes, and journeys, including map boundaries.
- Exercise missing, malformed, and older optional sections; loading must remain fail-soft.
  Required-section failures must follow §3.1 rather than being silently ignored.
- Use synthetic journey fixtures for transport, `Stay` pauses, and malformed polylines;
  the single reference-map journey is not sufficient coverage.

### Determinism and placement

- Load the same map twice and compare generated instance hashes; compare existing content
  hashes before and after Phase 0 to verify seed compatibility.
- Evict and rebuild representative tiles and compare their instance hashes.
- Check that rural props and POIs obey land, slope, road, river, settlement, and overlap rules.
- Verify that unknown data produces a logged registry disposition rather than silent loss.

### Placeholder labels (follow-up)

- Verify that selected gameplay-critical NPC, pirate, and brigand placeholders show their
  name/type and an explicit placeholder marker above the correct object when enabled.
- Enable `ENGINE_AZGAAR_PLACEHOLDERS=1` to verify debug placeholders for deferred entries;
  verify that normal mode does not render default-visible placeholders for every missing asset.
- Check that labels track moving NPCs, cull behind/off-screen objects, respect the
  visible-label cap, and remain stable at large world coordinates with a moving camera.
  Use the anchored no-jitter projection, not the current world-space HUD projection.
- Inspect a normal-HUD screenshot for selected labels and a debug-placeholder screenshot;
  inspect a `ENGINE_HIDE_GUI=1` screenshot for clean world rendering. Hiding the GUI must
  not be used to validate label visibility.

### Build and runtime checks

Use the repository scripts, not the bare executable:

```bash
./scripts/build.sh
./scripts/run.sh play hidden log 5000
./scripts/run.sh play hidden screenshot /tmp2/azgaar-labels.jpg
ENGINE_HIDE_GUI=1 ./scripts/run.sh play hidden screenshot /tmp2/azgaar-population-clean.jpg
```

Use a longer log timeout if asset loading needs it. Do not change the saved player
location for verification; if a location change is explicitly required, restore it when
the check is finished.

Before each content phase, record numeric instance/agent caps and load, memory, and render
budgets. For each content phase, record before/after instance counts, load time, memory use,
and render cost against those budgets. For whole-map global sets, also record resident
memory, upload time, and CPU cull cost. Do not claim a performance improvement without
measuring it.

## 6. Risks and decision gates

| risk | required handling |
|---|---|
| FMG pack geometry cannot be reproduced exactly | Use a deterministic offline pack-geometry export; do not guess coordinates. |
| New Azgaar section layouts | Use logical layout profiles, structural validation, and fixtures; reject unknown layouts for dependent parsing. |
| Missing meshes for many marker/goods/NPC types | Keep an explicit registry/log disposition; use selected gameplay or debug placeholders only, never silently drop authored records. |
| Too many instances or NPC agents | Enforce tile/agent caps and measure resident global-buffer memory, upload, and CPU cull cost before expanding density. |
| Gameplay scope expands too far | Keep economy and conflict to placement/activity first; full simulation is separate. |
| Existing terrain or streaming regressions | Keep Phase 0 output unchanged and validate masks and deterministic regeneration. |

## 7. Definition of done

### Initial population pass

The initial population pass (Phases 0–2) is complete when:

1. Map loading is schema-aware and validated against active, legacy, and synthetic
   unknown/missing-section fixtures.
2. Pack-cell population and political/economic arrays are available through indexed queries.
3. Rural population is implemented with bounded density, terrain/road/river/settlement
   clearance, and deterministic tile regeneration.
4. Determinism, instance caps, build, and runtime checks pass. Marker/POI implementation,
   registry dispositions, and placeholder labels belong to the follow-up phases.

### Full workstream

The complete world-population workstream additionally requires follow-up Phases 3–6.
Each phase must meet its named feature targets and pass its acceptance and performance
checks. An approved deferral may be recorded with a reason and owner, but it satisfies
registry accounting only; it does not count as an implemented feature and must remain
tracked as outstanding work. Placeholder use is optional and governed by §3.5.
