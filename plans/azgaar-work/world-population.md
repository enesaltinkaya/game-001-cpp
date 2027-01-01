# Azgaar world-population plan

_Status: Phase 0 IN PROGRESS — foundation implemented behind `ENGINE_AZGAAR_POPULATION_PARSER=1`, but Phase 0 is NOT complete. Continue from the remaining acceptance checklist below; Phases 1–6 are pending._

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
  not available; selected gameplay/debug placeholders only.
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

- Per-cell population, biome, burg, culture, state, province, religion, goods, and
  market arrays are not consumed.
- Biome `habitability` is parsed but does not affect placement.
- Burg `group` only affects UI/debug labels; `culture` and `plaza` do not affect generation.
- Authored `rock` icons have zero scatter density; rocks come from a separate slope/height rule.
- Marker `size` is parsed but unused, and unsupported marker types become `OTHER` and are skipped.
- Pack-cell zone lookup has no populated `packCells` array.

### Reference-map inventory

These counts were inspected in `azgaar1.map`; they are reference data, not guarantees
for every Azgaar file.

| data | reference-map count | current use |
|---|---:|---|
| markers | 408 | 36 recognized; 372 skipped |
| routes | 1,089 | 30 roads, 749 trails, 310 sea routes; sea routes skipped by ground systems |
| river metadata | 510 | 419 regular, 91 frozen; frozen grouping is not retained |
| goods definitions | 71 | not consumed |
| market records | 28 | not consumed |
| trade/deal records | 17,554 | not consumed |
| NPC journeys | 1 with 10 segments | not consumed |
| war/vassalage records | 14 | not consumed |
| zone records | 12 | not consumed |
| ice polygons | 6,002 | 5,970 icebergs and 32 glaciers; not consumed |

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
is an explicit logged deferral, not a visible placeholder. Use simple placeholders only
for explicitly selected gameplay-critical entities (for example, named journey NPCs) or
when `ENGINE_AZGAAR_PLACEHOLDERS=1` debug mode is enabled. Do not create default-visible
placeholders for every unsupported marker, good, resource, or NPC.

- Every registry entry has a disposition: implemented, deferred, unsupported, or an
  explicitly enabled gameplay/debug placeholder, with a reason where appropriate.
- When a placeholder is enabled, its label text must include the authored name when
  available and the role/type, with an explicit placeholder marker. For example:
  `Ser Dafydd of Rhyd — Wandering NPC (placeholder)`, `Pirate (placeholder)`, and
  `Brigand (placeholder)`.
- Render labels as screen-space RmlUI text above the placeholder. Use the camera's
  anchored, no-jitter transform (`viewProjectionNoJitterRender`) with an anchor-relative
  position; do not copy the current HUD projection unchanged, because it uses the
  world-space `viewProjectionNoJitter` path.
- Use a high-contrast background or outline so labels remain readable over terrain
  and props.
- Labels follow their placeholder's lifetime and streaming/culling state. Cull
  behind-camera/off-screen labels, fade by distance, and use a deterministic
  visible-label cap with distance/importance priority. Normal gameplay enables placeholders
  only for selected gameplay-critical categories; all other placeholder rendering and
  labels are debug-only. Provide a debug toggle for clean screenshots and performance tests.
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
are enabled. The new arrays and record collections are opt-in through
`ENGINE_AZGAAR_POPULATION_PARSER=1`; the default path does not build them.

Validation added so far:

- `build/c-game/azgaar-map-tests` covers synthetic layout failures and rebuilds
  both reference maps twice. The active map produces 38,609 pack cells and the
  legacy fixture produces 5,633, with deterministic representative positions.
- A headless enabled run validates all pack arrays and compares indexed nearest
  cell queries with linear queries at map boundaries and sampled cells.
- Clean headless frames were inspected with the flag off and on. Byte hashes are
  not a useful equality check because repeated default runs also vary at a
  similar pixel level; no new population props are generated in Phase 0.

### Remaining Phase 0 acceptance (not complete)

- Run the full `azgaarWorldLoad` path for the active map, the legacy fixture, and
  synthetic unknown-layout, missing-required, and missing-optional fixtures.
  The current standalone tests exercise the document resolver and pack builder
  directly, not that complete loader path.
- Record before/after existing-instance hashes and repeated-load/tile-regeneration
  hashes required by §4 and §5.
- Record expected zone and population query results at known pack cells and map
  boundaries, including the authored values they must return.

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

**Acceptance**

- Resource placement follows the authored good distribution and terrain rules.
- Market placement matches the associated burg and does not overlap existing buildings.
- The placement report accounts for goods with no available asset or suitable cells.
- Every deferred or placeholder fallback has an explicit registry disposition and, when
  placeholders are enabled, a visible label identifying its good/type.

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

**Acceptance**

- A journey NPC follows the authored polyline and pauses at authored stops.
- Agent count and update cost remain within the recorded numeric cap and budget.
- Conflict/zone placement is deterministic and does not spawn agents in invalid terrain.
- Selected gameplay-critical NPCs, pirates, and brigands have readable labels above their
  enabled placeholders, including while moving; deferred entries remain logged rather than
  default-visible.

### Phase 6 — environmental completeness and polish (follow-up)

**Goal:** cover the remaining authored environmental and route data after the main
population systems are stable.

Tasks:

- Add frozen-river and ice/glacier rendering or an explicit deferred asset decision.
- Add sea-route visualization or boat/agent paths if maritime population is desired.
- Add support for additional biome icons and region/culture-specific prop variants.
- Re-check trail corridor behavior and route/river/POI clearance after all content exists.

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
