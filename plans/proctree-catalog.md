# ProcThreeTree catalog plan (the rest of the upstream asset catalog)

_Extend the in-engine generator from the 40 shipped species + 100 minerals to
the **whole** upstream catalog: 2,237 assets at v2.27.0._

**Status:** Phases A–F are done. All 354 non-tree nature assets, all 571
card assets (241/241 non-country cards and 330/330 country cards) and all
1,187 catalog trees and shrubs (958 trees + 229 shrubs) are byte-exact against
the v2.27.0 reference. The full catalog smoke is **2,237/2,237 ok, 0 false,
0 crash**. Fruit trees are **52/52 geometry byte-exact**, 51/52 maps
byte-exact; Whau flower tiles retain a small libm residual (279 bytes,
maxCh 14), like the shipped Golden Wattle/Coconut flower tiles. Phase F adds
the mineral / crystal material branch to `azgaar_props` and wires a 4-mineral
prop group (114 variant rows; mineral specimens render through the new
material path). Scattering the catalog's minerals is opt-in
(`ENGINE_AZGAAR_MINERALS`), because scattering new species is a game decision;
the optional impostor / wind / shader-preset renderer extras were not built.
The open questions in §5 are resolved or explicitly deferred.

**Decision:** **full catalog** — every asset family is in scope, nothing is
dropped. Order by dependency (below), but the target is all 2,237 assets
generating cleanly through `engine::proctree::generate()`.

**Predecessor:** `plans/proctree-port.md` (Phases 0–5, done) — the generator,
game wiring, QuickJS removal and minerals. Read its §2 (why the port is smaller
than it looks), §6 (risks/quirks) and §8 (how the numbers are measured) first;
the method there is reused for every parity step here.

**Resume here:** Phases A–F are complete. Phases A–E closed the generator port:
all nature assets, all card assets (including the UK, Czechia and New Zealand
country draw modules), the generic `drawFlowers()` / `fieldLeaves()` /
`fieldHeads` path and the full tree/shrub catalog are done. The tree/shrub
sweep is **1,187/1,187 ok** and the catalog smoke is **2,237/2,237 ok**. Phase F
adds the mineral material path in the `azgaar_props` shader and a mineral prop
group; the generator port and the Phase F render path are closed. Remaining
work is optional renderer features (impostors, wind, shader presets) and the
game decision on scattering catalog species. The full v2.27.0 checkout is
`/tmp2/ptree-src2`; `/tmp2/ptree-upstream` and `/tmp2/ptree2` are partial/older
copies. Reference sets and harnesses live in `/tmp2` (they can be wiped by
cleanup; the `ref_*` directories and `/tmp2/catalog_compare.cpp` are the
current set).

---

## 1. Scope

| | shipped port (done) | full catalog (this plan) |
|---|---|---|
| species | 40 shipped + 100 minerals | **2,237 assets** |
| executed JS lines | ~17k (plus 1.6k minerals) | **49,360** across 311 files, 3,382 functions |
| generation time (V8) | — | 328 s for all 2,237 assets |

Measured cost by area (V8 coverage over the whole catalog, same method as
`plans/proctree-port.md` §8):

| area | executed JS lines | ported today |
|---|---|---|
| `src/` core (`grow.js` 3683, `maps.js` 1060, bark/foliage/conifer/flower) | 10,518 | mostly (tree/shrub/conifer/leaf/bark) |
| `src/nature/` (new-zealand-alpine/ferns/scrub, arid, edible, wilds, pond, forest-floor, jungle, cushions, tropics, bower, ...) | 14,543 | cactus + 4 nature paths |
| `src/plants/` (herb 1595, paint 829, crop-geometry 806, shrub 767, shrub-blooms 699, fern-geometry 554, tree-fruit 492, flowers 472, wild-plans 442, ...) | 10,676 | shrub/card/fern/flowers showpieces |
| `src/plants/countries/` (cz-glades, new-zealand, ...) | 9,607 + 1,328 | none |
| `src/rocks/minerals/` | 1,618 | **done** (`plans/proctree-port.md` Phase 5) |
| `src/rocks/` | 922 | done |

So the remaining work is roughly **32k JS lines** beyond the ~20k already ported,
plus a recipe table for ~2,200 species.

## 2. What that means for the code

- **Reuse the existing shape.** `generate(recipe, seed, lodFactors, out)` is
  already the entry point for every asset (`tree`, `shrub`, `dead`, `single`,
  `flower`, `rock`, `mineral`). New families add `Asset` kinds / recipe flags and
  dispatch branches inside `c-engine/procedural/tree/`, not new entry points.
- **Module layout:** keep the per-fragment `ProcThreeTree<Name>.cpp` convention
  (one file per upstream fragment family), added to `c-engine/CMakeLists.txt`.
  Proposed new files, to be refined per phase:
  - `ProcThreeTreeHerb.cpp`, `ProcThreeTreeCrop.cpp` (`plants/herb.js`,
    `crop-geometry.js`, `crop-atlas.js`), `ProcThreeTreePlantFruit.cpp`
    (`tree-fruit.js`), `ProcThreeTreeWildPlan.cpp` (the remaining
    `wild-plans.js` plans + interpreter branches)
  - `ProcThreeTreeNatureOrgans.cpp` (the missing organs: `pulp`, `lamina`,
    `clefts`, `heart`, `petiole`) and per-region files or one file per
    `nature/` group (`ProcThreeTreeNatureRegion.cpp`, ...)
  - `ProcThreeTreeCountries.cpp` (or per country) for `plants/countries/`
- **Parity bar is unchanged:** geometry bit-exact or ≤1e-4 (libm rounding),
  indices exact, maps within ±1–2/channel (byte-exact where possible), checked
  with a per-family reference dump from v2.27.0.

## 3. Phases

### Phase A — rebuild tooling + recipe table for the whole catalog

**Status: done.** See §6 for the scripts, the table format decision and the
validation numbers.

The `/tmp2` checkout and scripts from the survey were gone; rebuilt first:

1. Clone upstream `v2.27.0` to `/tmp2/ProcThreeTree` (`npm install --no-save
   three@0.187.0`), recreate the survey/coverage scripts
   (`all-assets.mjs`, `cov-report.mjs`, `catalog-survey.mjs`) and, per family,
   the reference dump + parity harness pattern used in
   `plans/proctree-port.md` Phase 0 / Phase 5.
2. **Recipe + profile dump for all 2,237 assets.** `rules()` /
   `conditionMaterial()` / `growthParameters()` are seed-independent, so one dump
   covers the catalog. Enumerate `assetCatalog` and emit recipe + resolved
   profile records, the same field set as the current 40-species table.
3. **Compact recipe table format.** The current generated table is 119 KB of C++
   struct literals for 40 species; ~2,200 species in the current style is too
   big to compile and review. Options to pick from in this phase:
   - generated `.cpp` with a flat byte blob + offset/index tables and an interned
     string pool (keeps it compiled in and deterministic, no runtime file read);
   - a generated binary asset under `c-engine/data/pak_0_engine/` loaded at boot
     (smaller source tree, one more file to ship and version).
   Either way the generator accessors (`recipeFind`, `profileFind`,
   `mineralFind`, ...) stay the same so nothing downstream changes.
4. Extend the parity harness to take a *list* of catalog assets so every later
   phase reuses one binary.

Acceptance: the generator exposes recipe + profile records for all 2,237
catalog assets; `./scripts/build.sh` builds with the new table; the existing
40-species + 100-mineral parity harnesses still pass; a smoke generator run
enumerates the catalog and reports counts per `Asset` kind.

### Phase B — `plants/` family paths (~10.7k JS lines)

Crop geometry/maps, `herb.js`, field flowers, ferns (remaining paths),
`tree-fruit.js`, the rest of the `wild-plans.js` plans and interpreter branches
(umbel/raceme/corymb/cyme/panicle heads, calyx, tube, bud/fruit, `draw` hooks,
inline `palm()` outlines), remaining shrub bloom styles.

**Survey (measured this session, coverage over the whole catalog with geometry +
maps: `/tmp2/all-assets.mjs` + `/tmp2/cov-report.mjs` → 49,360 lines, 311 files,
exactly the survey number).**

Card species (`isCard`, 571) against a full JS reference dump (`/tmp2/ref_cards`,
571 cases, seed 1234, LOD 0.028): **49 ok, 522 fail** — 499 with empty maps
(no painter yet) and 23 with geometry diffs (all wildflower plans):

| coverPaint | total | ok | fail | what is missing |
|---|---|---|---|---|
| fern | 19 | 19 | 0 | — |
| flowers | 29 | 29 | 0 | — |
| wildflowers | 398 | 1 | 397 | plan interpreter (112), `herb.js` (48), 232 are country draws (Phase D), 6 `wildLeaf` (`wildflowerProfile`) |
| tussock | 81 | 0 | 81 | `tussock.js` + `spikelets.js` + `seed-heads.js` + paint.js bits |
| crop | 32 | 0 | 32 | `crop-geometry.js` + `crop-surfaces.js` + `crop-atlas.js` |
| grass | 12 | 0 | 12 | paint.js `grass` painter |

The non-plan wildflowers split (per `drawFlowers` dispatch): 216 `countryDraw`
+ 16 `countryFlowers` (both Phase D), 48 `herb`, 112 `wildPlans`, 6
`wildflowerProfile` (`wildLeaf`).  112 plans: single 37, cyme 22, raceme 20,
heads 8, umbel 7, corymb 6, panicle 6, double 6; ~40 plans carry JS hook
functions (`flower.draw` 18, `head.draw` 8, `petal.shade` 29, `leaf.shade` 8,
`calyx.shade` 3, `tubeShade` 3, …) that need hand-written C++ counterparts.

Harnesses this session: `/tmp2/catalog-ref.mjs` (v2.27.0 reference dump, any
case list) and `/tmp2/catalog_compare.cpp` (C++ `generate()` vs that dump:
index exact, positions 1e-4, normals 1e-3, maps hex-exact).

Acceptance: reference dump for every `plants/` asset + parity harness
(geometry bit-exact, maps within ±1–2/channel); every `plants/` species in the
catalog generates cleanly.

### Phase C — `nature/` family (~14.5k JS lines)

The regional generators (new-zealand, arid, edible, wilds, pond, forest-floor,
jungle, cushions, tropics, bower, ...), the missing organs (`pulp`, `lamina`,
`clefts`, `heart`, `petiole`) and every non-cactus `paintNature` branch (fungi,
debris, coral, shore, carpets, wool/lithops/whipcord forms, ...).

Acceptance: same harness over every `nature/` asset; all generate cleanly.

### Phase D — `plants/countries/` (~10.9k JS lines)

Country-specific species generators (`cz-glades`, `new-zealand`, ...). These are
data-heavy builds on the Phase B/C primitives; port after both so the shared
geometry/paint the country catalogs call already exists.

Acceptance: same harness over every country asset; all generate cleanly.

### Phase E — core deltas (the Phase 1 omissions)

**Status: done.** All core gaps below are closed and the full tree/shrub
catalog is byte-exact (1,187/1,187).

Close the gaps that the 40 shipped species never hit (listed in
`plans/proctree-port.md` Phase 1 log):

- `grow.js` habits / drawn trunks (traveller, tuft, quiver, Norfolk/Paraná,
  Joshua, puzzle, dragon, wax palm, branch sketch)
- `barkField` gum `shedBark` / tree-fern / flake / cane sculptors, cork/hickory
  special cases
- `paintBark` gum skin, paper, rainbow, ringed and other skin branches
- `paintLeaves` non-shipped shape branches (seagrape/paddle/succulent/fern/fan/
  sword/scale/palmate/plume, ...), species bloom colour rules, autumn/youth/
  marks/cleft/basalRibs/gum wax/marble paths
- `paintShrubBlooms` remaining bloom styles; `paintFlowers` beyond Coconut /
  Golden Wattle
- `lod.js` `seasonalClusters` / `epiphytes`, `reducedLeafWriter` / `leafFrames`

Acceptance: the full smoke run has no gap left; the cases that hit these
branches are in the reference parity set.

### Phase F — game-side rendering (separate from the generator)

**Status: done (mineral material path; optional extras deferred).**

- Mineral / crystal material: upstream has a dedicated `mineralShader`
  (translucency, metal, fresnel); `azgaar_props` is matte vegetation. First pass
  reuses the props shader with the painted albedo; a proper look needs a mineral
  material path (per-instance flag + second shader or a shader branch).
  **Implemented** as a shader branch: per-variant flags in
  `PropVariantRange` (`PROPS_VARIANT_FLAG_MINERAL` / `_PAGES` / `_FACETS`) plus
  `mineralClarity` / `mineralMetal` / `mineralRough` pushed in `PropPushConstants`;
  `azgaar_props.frag` ports the upstream crystal look (Fresnel reflections,
  metal F0, gem body with UV palette cells, sun specular cap, roughness /
  metalness written to the G-buffer material target). It uses the IBL
  environment map when enabled, else the upstream studio-surround fallback
  derived from the sun colour.
- Optional, only if the renderer wants them: impostors, wind, shader presets.
  **Not built** (deferred; no catalog asset needs them for rendering).
- Scattering the new species is a game decision, not part of the port.
  **Left opt-in**: the rock scatter has an `ENGINE_AZGAAR_MINERALS` fraction
  (default 0 = unchanged rocks only; `0.12` = ~12% of geology placements are
  mineral specimens); `ENGINE_AZGAAR_MINERAL_PREVIEW=x,y,z[,variant]` places one
  specimen for close-up verification.

## 4. Risks and quirks

- **Upstream drift.** Upstream is active (v2.24 → v2.27 in weeks). This plan
  targets v2.27.0; later upstream art changes are manual ports. Recipes live in
  the generated table, so a species tweak is a re-dump, not a C++ edit.
- **Recipe table size** is the one real design constraint of the whole plan —
  decide it in Phase A before porting families, because every phase adds data.
- **Build time.** ~2,200 profile records in headers/translation units will cost
  compile time unless the compact format is used.
- **Parity harness cost** grows with the catalog: 2,237 assets × 2 seeds × LODs +
  128² maps is a lot of reference data. Prefer a per-family fixed reference set
  (one or two species per layout/plan, both seeds) plus a full-catalog *smoke*
  run, the same way minerals were checked (29 of 100 reference, 100 smoke).
- **No shipped-species regression:** the 40 shipped + 100 mineral parity
  harnesses must keep passing after every step.
- **Game perf:** the 48-variant pool stays as it is; the catalog adds species to
  choose from, not more live variants, unless the game asks for it.
- **Tooling is not committed.** Reference dumps and harnesses live in `/tmp2`
  and do not survive cleanup. Keep the parity-compare sources small and
  re-creatable (document the commands in the progress log, like the port plan).
- **Scope is big.** ~32k JS lines is larger than everything ported so far; expect
  the plan to take many sessions. Phase order is dependency order, and each
  phase is independently shippable.

## 5. Open questions

1. Compact recipe table: **decided in Phase A** — compiled-in chunked text
   table (`ProcThreeTreeCatalog.cpp`), decoded lazily into `Recipe`/`Profile`
   vectors on first lookup.  No packed asset file in `pak_0` (see §6).
2. **Resolved in Phase D:** `plants/countries/` is data plus thin draw modules on
   top of the Phase B/C geometry/paint primitives; all 330 country cards are
   byte-exact, so no separate geometry code is needed.
3. **Resolved for Phase F:** the catalog stays a library the game picks from.
   The props table carries the shipped species plus a 4-mineral mineral group;
   scattering the rest of the catalog (including the mineral specimens) remains
   an opt-in game decision (`ENGINE_AZGAAR_MINERALS`).
4. **Resolved in Phase E:** the full tree/shrub catalog is byte-exact without
   `reducedLeafWriter` / `leafFrames`, so the omission stays (nothing in the
   catalog needs leaf frames).

## 6. Progress log

### Phase A — done

- **Tooling rebuilt** (all in `/tmp2`, upstream checkout is `git clone --depth 1
  --branch v2.27.0`, commit `1f01a07`, `npm install --no-save three@0.187.0`):
  - `/tmp2/catalog-survey.mjs` → `/tmp2/catalog-survey.json` (key census of
    `rules()` for all 2,237 assets: 147 keys, no arrays/objects)
  - `/tmp2/dump-recipes.mjs` → `/tmp2/catalog-recipes.json` (2,237 recipes,
    `rules({species, resolution:128, barkResolution:0})`, seed stripped)
  - `/tmp2/dump-profiles.mjs` → `/tmp2/catalog-profiles.json` (2,237 resolved
    profiles: `foliageProfile`, `organShape`, catalog flags, `shootScale`/
    `shootEdge`/`gumSprayScale`, `branchCardTiles`, `shrubs`/`cover`/`nature`
    presets, `treeFlower` + `flowerColour`/`flowerScale`, and the `coverPaint`
    path derived from the `paintCover` dispatch)
  - `/tmp2/gen-catalog-cpp.mjs` → `ProcThreeTreeCatalog.cpp`
  - `/tmp2/proctree_fields.cpp` (field-by-field dump), `/tmp2/proctree_gen.cpp`
    (per-species output hash), `/tmp2/catalog_smoke.cpp` (fork-per-species smoke
    run)
  - The recipe/profile dumps were checked against the old hand-shaped tables
    first (40 shipped species: 0 mismatches; 100 minerals: 0 mismatches; the
    old `branchCardTiles` fan fallback `[1,2,3]` is kept for parity).
- **Table format decision:** compiled-in, not a `pak_0` asset.  The data is a
  positional text table — one asset per line, `|`-separated fields
  in a fixed order, empty field = absent — stored as `< 60 kB` raw-string-literal
  chunks (the standard's 65,536-byte string-literal limit is a `-Wpedantic`
  error).  `ProcThreeTreeRecipe.cpp` now decodes it on first lookup into
  `std::vector<Recipe>` / `std::vector<Profile>` plus an interned string pool,
  and `recipeFind`/`profileFind` binary-search the sorted vectors.  Rationale:
  compiles in a second (one literal per chunk), keeps the generator pure and
  deterministic with no runtime file read, and keeps the 2,237 records out of
  the C++ source structure.  Size: `ProcThreeTreeCatalog.cpp` is 1.49 MB
  (1,428 kB of data: 906 kB recipes + 522 kB profiles), vs ~6.6 MB if the old
  struct-literal style were scaled up.
- **Files:** new generated `ProcThreeTreeCatalog.cpp`; `ProcThreeTreeRecipe.cpp`
  is now the hand-written decoder/accessors; `ProcThreeTreeMineralRecipe.cpp`
  keeps only `MineralLook` (its 100 `Recipe` rows are rows of the catalog
  table now, `mineralRecipeFind`/`mineralRecipeList` filter on
  `Asset::Mineral`); `ProcThreeTree.h` gained the six bamboo recipe fields
  (`stemCount`, `stemThickness`, `branchCount`, `subBranches`, `bladeCount`,
  `bladeScale`, all `Opt`); `ProcThreeTreeInternal.h` declares the chunks.  The
  engine globs `*.cpp`, so no CMake edit.
- **v2.24.0 → v2.27.0 recipe delta for the 40 shipped species:** only
  `cardLeaves` (0 → 17 on Bismarck/California Fan/Coconut/Date Palm) and the
  two fan palms' `branchCardTiles` ([] vs `[1,2,3]`) differ; both fields are
  read by no generator code, so the shipped output is unchanged.
- **Validation:**
  - field dump of every `Recipe`/`Profile`/`MineralLook` row: unchanged for all
    40 shipped species + 100 minerals except those two fields.
  - generation hash (both seeds 1/1234, kind-plan LODs, meshes + maps) for all
    140 known species: **identical** to the pre-change build.
  - `cmake --build build --target c-game` clean; `play hidden log 8000` boots,
    loads `48 cached, 0 generated`, `variant table built: 110 rows`.
  - catalog smoke run (`catalog_smoke --generate`, one fork per asset, 28 s):
    **1,902 ok, 0 fail, 335 crash** — every crash is a non-cactus `nature/`
    kind (Phase C).  `ok` today only means `generate()` returns true; the
    unported branches inside tree/card still need their reference parity.
    Counts per family: tree/shrub 1,187, rock 25, card 571 (crop 32, fern 19,
    flowers 29, grass 12, tussock 81, wildflowers 398), mineral 100, cactus 19,
    other nature 335.

### Phase B — done

- Card survey done (see the table in §3 Phase B): 49/571 card species match the
  v2.27.0 reference today.  Work items, in dependency order: tussock + grass
  painters (93 species, smallest), crop (32), `herb.js` (48), wild-plan
  interpreter + plan table (112), then the non-card plants (shrub blooms,
  tree fruit).
- Harnesses: `/tmp2/catalog-ref.mjs`, `/tmp2/catalog_compare.cpp`,
  `/tmp2/all-assets.mjs`, `/tmp2/cov-report.mjs`, `/tmp2/classify_wild.mjs`,
  reference data in `/tmp2/ref_cards` (571 cases) and `/tmp2/ref_plants`
  (29 sample cases).

**Cover presets extended (generic extras).** `CoverSpec` gained
`CoverExtras extras` (`numbers` / `strings`, `num()`, `str()`, `has()`): every
`plants/catalog.js` `cover[species]` key that the typed fields do not cover is
dumped into the generated table as `key=value;...` lists (JS booleans as 1/0,
which is what the painters multiply; `habit` nested object as `habit.<key>`).
This is how `seed`, `arch`, `spikelets`, `length`, `tuft`, `head`, `branching`,
`habit.*`, ... reach C++ without one struct field per key per phase.  Shipped
species generation re-checked: identical.

**Grass painter ported (12/12 species byte-exact).**
`ProcThreeTreeCardPaint.cpp` gained `plants/paint.js` `panicle()` + `plume()`,
`plants/spikelets.js` `seedHead()` and `plants/paint.js` `grass()`, and
`paintCover()` now dispatches `plantKind == grass` to it.  Card parity
(`catalog_compare /tmp2/ref_cards`): **61 ok / 510 fail** (was 49/522) — grass
12/12, flowers 29/29, fern 19/19, wildflowers 1/398, tussock 0/81, crop 0/32.

**Next:** tussock (81) needs `tussock.js` `draw()` + `meadow.js` `drawMeadow`
(351 lines) + `seed-heads.js` (180 lines + a 78-entry `seedHeads` table); crop
(32) needs `crop-geometry.js`/`crop-surfaces.js`; then `herb.js` (48) and the
wild-plan interpreter + 112-plan table.

**Tussock / meadow ported (81/81 species byte-exact).**  New generated data file
`ProcThreeTreeMeadowData.cpp` (214 records: 45 meadow habits, 78 meadow grass
presets, 64 seed heads, 15 leafy shoots, 12 tussock tweaks) in the generic
`table|name|numbers|strings` record format, decoded by the new
`ProcThreeTreePlantTable.cpp` (`detail::PlantRecord`, `plantRecordFind(table,
name)`).  `ProcThreeTreeCardPaint.cpp` gained `plants/surfaces.js` `Surfaces`
(`tube`/`bead`/`blade`/`strip` with the panel-3 UV/height mapping),
`plants/seed-heads.js` `seedHead`, `plants/meadow.js` `meadowProfile` /
`drawMeadow` / `drawShoots` (leafy shoots) and `plants/tussock.js` `draw()`
(paramo) / `paintTussockCard()`.  `ProjectedAtlas` got `leanShift` (the
windswept shear).  `paintCover()` now dispatches: `tuft`/`arrangement` (herb,
not ported) → tussock forms (`form == paramo` or `panicle` or a `seedHeads` /
`leafyShoots` record or a patch-mesh grass) → wildflowers → flowers/grass.

One rng-order trap found and fixed: JS evaluates the `strip(...)` arguments left
to right, so `perpendicular(twig)` (one rng draw) must run before the colour
`tint(seed, vary(1.4))`; computing the colour first shifted the whole head.

Card parity after tussock: **142 ok / 429 fail** — grass 12/12, tussock 81/81,
flowers 29/29, fern 19/19, wildflowers 1/398, crop 0/32.  Shipped species
hashes unchanged; `cmake --build build --target c-game` clean; catalog smoke
still 1,902 ok / 0 fail / 335 crash (non-cactus nature).

**Crop / wild leaves / wild plans / herbs ported (all card plants except
countries).**

- **Crop (32/32 byte-exact).** `ProcThreeTreeCardPaint.cpp` gained
  `plants/crop-surfaces.js` (fruit/palmate/lamina/wrap/pod over `Surfaces`) and
  `plants/crop-geometry.js` `draw()` (`CropDraw`: grain tassel/panicle/head,
  sunflower, strawberry, vine, pea flower, rapeseed, pinnate/truss/branch,
  rosette/carrot/beet/onion/leek/cabbage/lettuce/radish). `paintCover`
  dispatches `coverPaint == crop` to `paintCropCard`. Card parity 142 → 174.
  Note the reference crop cards use the card geometry path; `cropFinish` and
  `growCrop` patch-mesh geometry are not exercised by the card harness yet.
- **Cutout reach for plan cards.** `growCards()` now widens cards by
  `wildPlanCutoutReach(species)` (the plan's `girdle`), exposed from
  `ProcThreeTreeCardPaint.cpp`; this fixed the card geometry mismatches on
  girdled plans (Trout Lily, Spring Beauty, ...). `paintWildflowersPlan`
  scales its atlas spread by `plan->girdle` too.
- **Wild leaves (6/6 byte-exact).** `plants/flowers.js` `blossom()` for
  daisy/cone/fringe/star + `plants/wildflowers.js` `wildLeaves()` in
  `paintWildflowerLeafCard`, with the 10-entry `wildflowerProfile` table.
  Card parity 174 → 180. Also ported the `padCutouts` `fineStems` flag from
  `paintCover` (`preset.arrangement && (stems ?? count) <= 5`).
- **Wild plans (112/112 byte-exact).** Replaced the hardcoded Crown Anemone
  plan with a generated data table `ProcThreeTreeWildPlanData.cpp` (112 plan
  records as 3 JSON chunks, 74 hook keys) and a JSON decoder + hook binder in
  `ProcThreeTreeCardPaint.cpp`. The interpreter (`PlanDraw`) now covers the
  whole `wild-plan.js` path: basal sets/arrays, stem leaves, branches +
  `armHead`, all head types (single/umbel/raceme/corymb/double/cyme/panicle/
  heads), flower calyx/tube/button/disc/stamens/pistil/draw/bud/fruit,
  inline `palm()` outlines, `CurveOpts` `end` colour, and all 74 hooks
  (eye/mottle/pencil/sedum/lipped/pea/bell/violet factories + the per-plan
  draw/shade hooks; `paint` colour helpers; `calyx.rows` array quirk kept via
  a `noGeometry` flag). Card parity 180 → 291.
- **Herbs (48/48 byte-exact).** Ported the season-free `plants/herb.js` path
  into `CardPaint.cpp` (`HerbDraw`): tuft mound/june/panicle/low/fountain,
  milkweed branch, woodland ginger/strawberry, understory
  seal/bell/breeches/zig/blue/heart, inflorescences (onion/thimble/beard/
  senna/bells/phlox/vervain/obedient), shoot spike/button/branches/jointed/
  satellite/ray clusters, and all foliage leaf forms. Added
  `Surfaces::compassLeaf`/`fanLeaf` and `paintHerbCard` dispatch. Card parity
  291 → 339; the remaining 232 card failures are exactly the Phase D
  `countryDraw`/`countryFlowers` species.
- **Validation:** shipped 140-species hash (`baseline_species.txt`) identical;
  `cmake --build build --target c-game` clean; card parity
  `catalog_compare /tmp2/ref_cards`: **339 ok / 232 fail** (all countries),
  with crop 32/32, wildLeaf 6/6, wild plans 112/112, herb 48/48
  byte-exact maps + geometry.

**Next:** non-card `plants/` work — `tree-fruit.js` (52 catalog fruit trees:
geometry + `paintFruitPatch`) and the v2.27 `shrub.js` / `shrub-styles.js` /
`shrub-shoot.js` / `shrub-blooms.js` deltas for the 229 catalog shrubs.

**Tooling rebuilt this session** (the previous `/tmp2` checkout/scripts had been
cleaned): upstream cloned to `/tmp2/ptree2` (`git clone --depth 1 --branch
v2.27.0 https://github.com/SamG-Coder/ProcThreeTree.git`, commit `1f01a07`,
`npm install --no-save three@0.187.0`) — the repo URL is
`SamG-Coder/ProcThreeTree`, not `nvkelso`. Rebuilt:
- `/tmp2/catalog-ref.mjs` — v2.27.0 reference dump for any case list (manifest +
  one binary case file per case: header counts, then per-lod bark/leaf
  positions/normals/uvs/indices, then bark/leaf albedo maps).
- `/tmp2/catalog_compare.cpp` — C++ `generate()` vs that dump; criteria: index
  exact, positions ≤1e-4, normals ≤1e-3, uvs ≤1e-4, maps byte-exact. Compiled
  from repo root: `clang++ -std=c++23 -O2 -Ic-engine /tmp2/catalog_compare.cpp
  c-engine/procedural/tree/*.cpp -o /tmp2/catalog_compare`.
- `/tmp2/cases_shrubs.json` (229 shrubs, seed 1234, kind shrub) and
  `/tmp2/cases_fruit.json` (52 fruit trees, seed 1234, kind tree) generated by
  `/tmp2/ptree2/gen_cases.mjs`.
- Reference dumps regenerated: `/tmp2/ref_shrubs` (229 cases) and
  `/tmp2/ref_fruit` (52 cases). Baselines reproduce the previous numbers:
  shrubs **10 ok / 219 fail**, fruit **0 ok / 52 fail**.

**Phase B shrub/fruit task breakdown** (each is a small, independently
verifiable step; run `catalog_compare` after each):

| # | task | scope | status |
|---|---|---|---|
| A | shrub data plumbing | wire generated shrub tables (159 styles, 13 habits, 43 leaves, profile extras) into the decoder + accessors | **done** |
| B | shrub stem geometry | faithful port of `shrub.js` `shrubStem` (habits, caudex, joints, skirt, forks, in-shoot blooms, species special cases) | **done** |
| C | shrub organs geometry | `shrubOrgans` + `shrubBloom`/`arrange` (place modes: open/ball/axis/column/beads/whorls/head/goblet/fruit) + `floweringSpray` | **done** |
| D | shrub card paint | `shrub-shoot.js` `paintShrubShoot` — **not exercised by catalog shrubs** (all 229 use `branchCards: off`), so only needed if the shipped/shrub card set grows | deferred |
| E | shrub bloom paint | `shrub-blooms.js` painters (`face/patch/puff/brush/panicle/spike/bracts/tube/berry/silk/capsule`) + `paintShrubBlooms` organ dispatch | **done** |
| F | fruit trees | `tree-fruit.js` geometry + `paintFruitPatch` (needs Phase E core deltas too) | next |

Note: catalog shrubs never set `branchCards`, so `cards`/`bough`/`shareStem`
paths are inert for the 229-shrub set (Task B can guard them `cards == false`);
the shipped shrubs still pass via the existing paths.

**Task A done — shrub data plumbing.**
- New generated `ProcThreeTreeShrubData.cpp` (`kShrubTableChunks`, 44 kB): 159
  `shrubStyle` records (nested `second.*`/`fruit.*` flattened with a `.`
  prefix), 13 `shrubHabit`, 43 `shrubLeaf`, and per-species `shrubProfile`
  extras (`architecture`, `berries`, `nodes`, `caudex`, `bellScale`,
  `bellSpike`, `flowerDrop`, `flowerFrequency`, `flowerScale`, `fruitScale`,
  `funnel`, `tubeLength`, `finish.*`, `anchorShoots`). Generated by
  `/tmp2/ptree2/gen_shrub_cpp.mjs` from `plants/shrub-styles.js` +
  `plants/catalog.js`. Same `table|name|numbers|strings` format as MeadowData.
- `ProcThreeTreePlantTable.cpp` now loads both chunk arrays (`loadChunks`
  helper); `ProcThreeTreeInternal.h` declares `kShrubTableChunks` /
  `kShrubTableChunkCount`. The engine globs `*.cpp`, so no CMake edit.
- Verified: table decode test (Mānuka style, Dewberry habit trailing=0.45,
  Beautyberry berries/nodes, King Protea `second.form=silk`, Rosemary leaf
  `needled/pairs/tuft`); `cmake --build build --target c-engine` clean (only
  pre-existing Mineral.cpp unused-variable warnings). Generation code is
  untouched, so shipped species are unchanged; shrub baseline still 10/219.

**Tasks B + C done — shrub stem + organs geometry byte-exact (229/229).**

- **`shrubStem`** replaced with the faithful v2.27 `plants/shrub.js` port:
  habits (prostrate/fountain/columnar/vase/cushion/layered/hedge overrides),
  caudex cluster, joint rings, skirt shoots, fork/spur/berry-cushion branches,
  and all in-shoot bloom kinds (`rings`/`cylinder`, `lacecap`, `pincushion`,
  `bracts`, berries/fruit raceme, `bells`/`trumpets`, `lantern`, `rays`, all
  head types + pendant/funnel/tube/drop/overlap quirks, catkin/kerda/gugal/
  forsythia branches, Ber/Pilu/Gugal/Kerda/Aak/Common Box/Rosemary/Big
  Sagebrush/Dwarf Birch cases). Style/profile/habit data comes from the
  generated records (`shrubStyle`/`shrubHabit`/`shrubProfile`).
- **`shrubOrgans` + `shrubBloom`/`arrangeShrub`** ported: fruit/flower/both
  organ selection, place modes open/ball/axis/column/beads/whorls/head/
  goblet/fruit, `stalk`/`facing`/`crossed`, `second` styles, `apart`/`clear`/
  `around`/`along` placement, and `floweringSpray`.
- **`plants/woody-shoots.js` `cane()`** ported (`TreeGrow::cane`) for the four
  native woody-leaf shrubs (Common Ninebark, American Elderberry, Black
  Chokeberry, Winterberry): basal root/stem, forks, terminal twigs, leaf
  dress and head cards. `canes` is now computed in `setup()`.
- **Profile extras that the catalog profile dump omits** are now dumped into the
  existing shrub table as `profileExtra` records (generated by the updated
  `/tmp2/ptree2/gen_shrub_cpp.mjs`): `tipSpray`, `upright`, `twigs`, `sprig`,
  `brush`, `turned`, `sunTile`, `juvenile`, `youth`, `marks`.
- **Geometry wiring fixed alongside:** `zigzag` from `Ber`/`Gugal`/coast habits,
  shrub `anchorShoots` passed to the LOD anchor builder, caudex trunk
  `stemHeight`/end-ratio, and blade `turned` side flip, `sunTile` variant and
  juvenile `dir`/size (all needed for byte-exact fallback/bloom geometry).
- **Validation:** `catalog_compare /tmp2/ref_shrubs`: **all 229 geometry ok**
  (index exact, positions ≤1e-4, normals ≤1e-3, uvs ≤1e-4), 0 geom failures;
  maps still fail on 208 species because `shrub-blooms.js` paint is Task E
  (21 species map-exact because they have no style/organ tiles). Fruit baseline
  unchanged (0/52). `cmake --build build --target c-engine` clean.

**Task E done — shrub bloom paint + shrub map gaps (229/229 byte-exact).**

- **`shrub-blooms.js` painters ported** into `ProcThreeTreeLeaves.cpp`
  (`StyleView` over the generated `shrubStyle` record, prefixes `""` flower,
  `"fruit."` fruit, `"second."`/`"fruit.second."` second). Replaced the
  hardcoded 4-species styles; `shrubOrgans` now selects fruit/flower/both from
  the generated style + `shrubProfile.berries`, paints tile 2/tile 3, handles
  `fresh` colour, cream-petal whitening, `second` tile and the stalk fallback.
  All painters are ported: `face`, `patch`, `puff`, `brush`, `panicle`, `bead`,
  `spike` (corolla/bell/tube/berry/pea/bract/fluff/hair kinds), `bracts`,
  `tube`, `berry`, `silk`, `capsule`, with `corolla` layers/blotch and the JS
  fractional berry loop. `cardWidth` reads the style `w`.
- **`paintLeaves` gaps needed by the shrubs closed** (these were what the 208
  mismatch count really covered): `gen_shrub_cpp.mjs` profileExtras now dump
  `compound`, `divided`, `finePinnules`, `lobedPinnae`, `firstPair`, `lastPair`,
  `terminalWidth`, `slender`, `petiolule`, `bracts`, `gumWax`, `arcuate`,
  `acuminate`, `spread`; `Profile` gained the matching optional fields and
  `paintLeavesImpl` copies the profile and fills them from the record. Ported
  full `broadleafSpray` (first/last pair, terminalWidth, slender/petiolule,
  fine/lobed pinnae, alternate pinnae, butterfly/equalPairs/bifoliate), the
  `cordate` outline branch, `acuminate` tip, `arcuate` venation override, the
  `berry`/`head`/`bracts`/shrubBloom silhouettes and colour rules, gum wax,
  and `markLeaf` for `horopito`/`kawakawa`/`slim`/`rangiora`.
- **`paintBark` gaps needed by the shrubs closed:** `BarkSample.hasStain` marks
  sculptors that set stain; `paintBarkImpl` now dispatches
  stain / `paper` / `rainbow` / `ringed` / generic branches (previously every
  recipe took the stain branch). Ported the paper, rainbow, ringed and generic
  paint branches (paper covers Common Ninebark/Myrtle species, ringed the
  palm-style bark, generic the 85 `fine` shrubs). Gum skin branch still not
  ported (no catalog shrub uses it; Phase E).
- **Validation:** `/tmp2/catalog_compare /tmp2/ref_shrubs`: **229 ok / 0 fail**
  (geometry + bark map + leaf map byte-exact; new `/tmp2/mapdiff.cpp` reports
  per-tile leaf/bark diffs). Shipped subset re-checked against
  `/tmp2/ref_shipped` (21 cases): 19 ok, Golden Wattle/Coconut Palm only the
  documented flower-tile libm residual (151/266 bytes ≤12/11 maxCh), bark all
  exact. Fruit baseline unchanged **0/52**. `./scripts/build.sh` clean;
  `play hidden log 8000` boots cleanly.

**Task F done — fruit trees byte-exact geometry (52/52), maps 51/52.**
- **Generated fruit spec table** `ProcThreeTreeFruitData.cpp` (52 records:
  `count`, `size`, `group`, `presetHeight`, `form`, `site`, `colour`, `second`;
  dumped from `plants/tree-fruit.js` rows + NZ `forestFruit`). Decoded by
  `ProcThreeTreePlantTable.cpp`.
- **`ProcThreeTreeFruit.cpp`** ports `tree-fruit.js`: `treeFruit()` predicate
  (organ native, density > 0.05, cut/development/habit gates), `brush()`
  grid/solid/cord/sheet/hair, all 23 forms (`knobbly`, `spiny`, `soursop`,
  `scaled`, `round`, `egg`, `pod`, `bell`, `cashew`, `star`, `hairy`, `bunch`,
  `corymb`, `axil`, `stalked`, `string`, `figs`, `wings`, `fourwing`,
  `balloon`, `disc`, `bean`, `sausage`) + NZ `aril`/`burr`, `outerTips()`,
  `oldWood()`, `growFruit()` site/mount placement, fruit triangle normals
  (per-triangle f32 accumulation + tube seam weld) and `paintFruitPatch()`
  (white 5×5 panel for non-tree-mesh recipes).
- **LOD seasonal clusters:** `LodModel` gained `clusterGrids`/`clusterMounts`;
  `walkGrids()` emits fruit grids through `patchesAt()` (same keep/drop rules
  as lod.js, `keepBranch` hoisted out of the wood block). Fruit trees set
  `bladeStride` explicitly when clusters are present.
- **`grow.js` / `CrownShell` wiring:** fruit tips/limbs are collected from
  `limb()` (`level >= 2` tips, trunk/branches limbs); `growFruit()` runs after
  canopy shading, like JS.
- **Core deltas needed by the fruit trees:**
  - crown architecture data table `ProcThreeTreeCrownData.cpp` (807 woodland
    crowns + 82 broadleaf crowns + Australian crown forms + fruit profile/flower
    extras), including width/arch/forkLift/tiers/flat/dome/bole/buttress/
    stem/parasol/sag/curtain/plates/draw/rosette/tuft/bladeRows fields.
  - `CrownShell` dome/shell branch, `shell.limb`/`trim` use in branch, fork
    and shoot paths; crown stems leaders (`Whau`, `Māhoe`); parasol shoot
    leaves and sag; buttress plank; bole radial profile; crown curtain willow
    flag; bladeRows override.
  - `junction()` `pathLength` fix: C++ stored `path.size() - 1` while JS clamps
    against `path.length - 1.001` (= `path.size() - 1.001`), which clipped high
    branch attachments (fixed Cashew/Bushveld junction collars).
  - tip-cap vertex emission (`tipPending` -> duplicated rim vertices, UV/normal
    projection, triangles, `tipSources`, grid-indexed `tipCaps`) for
    `tipRadius > 0.027` species (`Whau`).
  - blade spray cards: `sprayScale`/`sprayRand` for `profile.twigs`
    (`Tamarind`/`Carob` geometry), axillary spray organ blades and
    `organRand` blade draws (`Longstalk Holly`).
  - leaf/profile paint deltas: `profileExtra` now dumped for fruit species
    (acuminate, axillary, twigs, slender, petiolule, lastPair, stagger, curve,
    butterfly, fingerWidth, …); `outlineWidth` `teeth || 12`; axillary/longstalk
    tile scaling and colour; palmate finger mask (`African Baobab`);
    `flakeBark` mottled/lace-plane painter + broadleaf treatment lookup via
    generated broadleaf table; gum-spray twig stamp painter (`Tamarind`/`Carob`
    tile 1).
  - flower geometry/paint: flat head + open petal lamina/boss/stamens
    (`Whau`), flower extras table (`flowerExtra`, `fillFlowerExtra`).
- **Validation:** `catalog_compare /tmp2/ref_fruit`: **51 ok / 1 fail**
  (Whau flower tiles 279 bytes, maxCh 14 libm residual); all 52 geometry exact
  (indices exact, positions ≤ 1e-6, normals exact, UVs exact). Shipped subset
  unchanged (19 ok / 2 fail, only documented Golden Wattle/Coconut flower-tile
  residual). `./scripts/build.sh` clean; `play hidden log 8000` boots cleanly.
- Note: `/tmp2` files were partly wiped mid-session; upstream was re-cloned to
  `/tmp2/ptree2` (v2.27.0, commit `1f01a07`) and the fruit reference dump was
  regenerated (`/tmp2/catalog-ref.mjs` + `cases_fruit.json`).

**Phase C — progress (tooling + arid + forest floor).**

- **Tooling rebuilt:** `/tmp2/cases_nature.json` (354 non-tree nature assets),
  `/tmp2/ref_nature` (v2.27.0 reference dump, one case per asset),
  `/tmp2/catalog_compare` (rebuilt; use `-O1` when `-O2` runs out of memory),
  `/tmp2/nature_smoke.cpp`, `/tmp2/nature_counts.cpp`,
  `/tmp2/print_nature.cpp`. Classification helpers in `/tmp2/ptree2`
  (`class_nature.mjs`, `class_nature2.mjs`, `class_nature3.mjs`) write
  `/tmp2/nature_groups.txt` (per-module form/name census) and
  `/tmp2/nature_collections.json`.
- **Catalog table fix:** the Phase A profile dump left every nature
  `collection` field blank, but v2.27.0 dispatches on
  `m.collection` (`woodlandFungi`, `epiphytes`, `berries`, `kitchen`, `carpets`,
  `marshes`, `tideline`, `reef`). Patched all 64 nature profile records from
  `/tmp2/nature_collections.json` with `/tmp2/patch_collections.py` (raw-string
  chunk boundaries handled). Re-run it after any catalog re-dump.
- **Arid cactus fixes:** ported the `galapageia` woody trunk (bark sweep, stems,
  pads) and the cereus fruit-bead quirk (`apple && main !== 0` in JS emits beads
  for arm columns too). **19/19 cactus byte-exact.**
- **Shared vocabulary:** ported `organs.js pulp()`; extended `bead` with
  `shape`/`paint` options and `blade` with `edge`/`mid`/`paint` options and the
  JS `arch = 0.1 * length` default. `NatureBrush` now carries the input seed.
- **Arid succulent family (13/13 byte-exact):** `thor`, `pearls`, `sedum`,
  `stones`, `jade`, `aeonium` and the full agave/aloe/victoria/echeveria/chicks
  rosette path, including the Victoria imprint stripe and needle spines.
- **Forest floor + woodland fungi (30/30 byte-exact):** ported `turned.js`
  `vessel()`/`deadwood()`/`bracket()`/`brackets()` (with the `xf` transform used
  by `acorn`), `mast.js` `wedge()`/`cone()`/`acorn()`/`husk()`, and
  `forest-floor.js` `fungi()`/`timber()`/`litter()` plus all cap/chanterelle/
  ink-cap/puffball shapes. `woodland-fungi.js` `cup()`/`antler()`/`woodlandFungi()`
  is ported too; `brackets()` is shared. **16/16 fungi + 14/14 debris.**
  Fixed two RNG-order quirks found while porting: the bracket non-shelf
  `facing`/`tilt` draw order and the timber log end `random()`/`rng()` order.
- **`paintNature` fully ported** from `texture.js`, including the `brain` coral
  channels, `morel` pits, landscaping leaf carpet, alpine `woolRosettes`,
  `alpineParallel` forms, shell/lichen/shelf/puff/fungus/timber branches, and
  the `epiphytes` freckles (now that `collection` is decoded).
- **Dispatch:** `generateNature()` returns `false` for nature kinds whose
  generator is not ported yet, so the catalog smoke run no longer crashes;
  292 assets currently `generate() == false`. `AzgaarProps` already handles a
  false generate.
- **Validation:** shipped 140-species generation unchanged; `build.sh` clean
  (only the pre-existing Mineral.cpp unused-variable warnings);
  `./scripts/run.sh play hidden log 8000` boots cleanly
  (`48 cached, 0 generated`, `variant table built: 110 rows`).
  `/tmp2/catalog_compare /tmp2/ref_nature`: **62 ok / 292 fail** — cactus 19/19,
  arid succulent 13/13, fungus 16/16, debris 14/14.
- **Garden / bower / landscaping complete (18/18 byte-exact).** Ported
  `garden.js` `plantations()` (coffee, cocoa, tea, tobacco), `clipped.js` lawn,
  hedge, ball and spiral topiary, and the self-contained `bower.js` saltbush,
  emu bush, desert pea and grass tree. Added shared `pinnate()` / `petiole()`
  helpers and the ornamental rose, peony, dahlia, tulip and lavender forms.
  Marigold completes the group through new `parts.js` `sheet()` / `hair()` /
  `flower()` and `edible.js` `compound()` ports, including all six pompom
  whorls and sepals. Full nature parity is now **80 ok / 274 fail**; every
  garden form passes geometry, indices, UVs and both maps byte-exact.
  `./scripts/build.sh` is clean and `play hidden log 8000` boots cleanly.
- **Next:** the remaining regional modules in dependency order:
  `canopy.js`, `water.js` + `sheets.js`, `edible.js`, the Ecuador / Brazil /
  Madagascar / paraná modules, and finally the New Zealand / pond / field /
  cushions / dew / wilds / scrub / alpine form tables. Missing shared organs
  (`lamina`, `clefts`, `heart`) and the remaining `parts.js` primitives
  (`stamens`, `funnel`, `floret`, `speck`, `fan`, `mound`, `cover`) are needed by
  those modules. `sheet`, `hair`, `flower`, `petiole`, and `compound` are now
  ported.
- **Bamboo complete (8/8 byte-exact).** Ported `canopy.js` `bamboo()` with
  independent structure/branch RNG streams, cane and fountain forms, bud-belly
  joints, branch cards, and blade sprays. Fixed the first-stem RNG quirk: upstream
  does not draw the `j == 0` height value. Full nature parity rose 80 → 88.
- **Water + sheets complete (7/7 byte-exact).** Ported `sheets.js` `ruffle()`,
  recursive `bladderwrack()` straps/bladders/forks, and `giantKelp()` holdfast,
  stipes, floats and blades. Ported `water.js` water lettuce, sea lettuce,
  eelgrass, Venus flytrap and trumpet pitcher. Added shared `stamens()`,
  `floret()`, `speck()` and `fan()` primitives from `parts.js`. Parity rose
  88 → 95.
- **Edible complete (16/16 byte-exact).** Ported `edible.js` fruit geometry,
  low cloudberry/woodberry plants, cranberry runners, raspberry/blackberry canes,
  currant trusses, gooseberry shoots, and the complete kitchen group (basil, mint,
  sage, thyme, chives, dill, parsley, coriander), including umbels, plumes and
  fan sprays. Parity rose 95 → **111 ok / 243 fail**; berries 8/8 and kitchen 8/8.
- **Validation:** `/tmp2/catalog_compare /tmp2/ref_nature` reports 111/354
  byte-exact with indices, positions, normals, UVs and maps matching. `./scripts/build.sh`
  is clean; `play hidden log 8000` boots cleanly with `48 cached, 0 generated` and
  `variant table built: 110 rows`.
- **Base tropical forms + climbers complete (22/22 byte-exact).** Ported
  `tropics.js` aroids, banana, bromeliads, paradise, peace, croton, prayer,
  ginger, pandanus and Cordyline, plus all six `bower.js` vines. Added shared
  `lamina`, `clefts`, `heart` / `heartAxis` and palmate outlines. Parity rose
  111 → 133. Fixed Monstera's specific heart table entry and preserved JS RNG
  order throughout.
- **Ecuador complete (27/27 byte-exact).** Ported the ground carpet, all six
  ferns, Ball Moss / Snowball / rosettes / Mistletoe, the shared `orchidFlower()`
  lip vocabulary, and all 12 Ecuador orchid sprays and custom flowers. Parity
  rose 133 → 160. Also fixed `lamina()`'s returned surface closure to own its
  inputs instead of referencing destroyed locals.
- **Brazil + understory + base epiphytes complete (36/36 byte-exact).** Ported
  all 18 Brazil forms, all 10 understory forms, and all 8 base epiphytes,
  including dry / panicle bromeliads, Heliconia, Gloxinia, Begonia, the orchid
  collection and air plants. Parity rose 160 → 196. Corrected the winged-stem
  wisp flag and the shared `pulp()` flutter bit.
- **Madagascar flowers + wetlands complete (15/15 byte-exact).** Ported lace /
  bank plants, all eight long-spurred orchids, three Euphorbia forms and
  Madagascar Jewel. Parity rose 196 → **211 ok / 143 fail**.
- **Validation:** `/tmp2/catalog_compare /tmp2/ref_nature` reports 211/354
  byte-exact with indices, positions, normals, UVs and maps matching.
  `TERM=xterm ./scripts/build.sh` is clean; `TERM=xterm ./scripts/run.sh play
  hidden log 8000` boots cleanly with `48 cached, 0 generated` and
  `variant table built: 110 rows`.
- **Marsh collection complete (5/5 byte-exact).** Ported `marsh.js`: papyrus
  umbels, pendulous sedge droops, soft-rush side panicles, horsetail stem whorls
  and the recursive jointed glasswort. Preserved the published RNG order around
  blade options, rush rays and capsule colours. Focused references pass at the
  standard nature LOD and at 0.06 / 0.0025 / 0.001. Full nature parity rose
  286 → **291 ok / 63 fail**; full-catalog smoke is **2,174 ok / 63 false /
  0 crash**. Fruit remains **51/52** with only the documented Whau residual.
  `TERM=xterm ./scripts/build.sh` is clean; `TERM=xterm ./scripts/run.sh play
  hidden log 8000` boots cleanly with `48 cached, 0 generated` and
  `variant table built: 110 rows`.
- **Madagascar thickets + outcrops complete (33/33 byte-exact).** Ported all
  six `thicket.js` generators and the aloe / fleshy and flat
  `outcrops.js` generators. Parity rose 211 → **244 ok / 110 fail**. The
  cobble flower condition now follows the upstream `i % 6 !== 1 || t > 0.8`
  gate exactly; reduced-LOD grid counts match as well as the full mesh.
- **Paraná Pine byte-exact at all three tree LODs and near-full detail.** Ported
  the `araucaria()` arm / fork / terminal-twig hierarchy and native conifer
  sprays. Fixed the UTF-8 `Paraná` bark-table key (`C3 A1`, not Latin-1 `E1`),
  which had selected the generic scaly relief. Extended all 2,237 profile
  records with branchlet `weep` / `burst` fields (63 branchlets) and wired them
  through `BranchletProfile`, the decoder and `ShootLayout`. The regenerated
  profile chunks remain below 60 kB (largest 59,973 bytes).
- **Validation:** `/tmp2/catalog_compare /tmp2/ref_nature` reports **244/354**
  byte-exact; fruit remains 51/52 with only the documented Whau residual;
  Paraná passes both reference sets. The full catalog smoke run reports
  **2,127 ok / 110 false / 0 crash** across all 2,237 records.
  `TERM=xterm ./scripts/build.sh` is clean apart from pre-existing mineral
  warnings, and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots
  cleanly with `48 cached, 0 generated` and `variant table built: 110 rows`.
- **Branchlet schema spot checks:** Norway Spruce, Bunya Pine and Tōtara are
  byte-exact. Wollemi Pine geometry and bark are exact, but its leaf map still
  differs in 24,878 bytes; this remains a Phase E foliage-paint review item.
- **Dew + cushion/lichen forms complete (13/13 byte-exact).** Ported `dew.js`
  spoon-shaped sundews, the island stem form and both Nepenthes pitcher shapes.
  Ported `cushions.js` sphagnum, bryum, cushion moss, haircap, marchantia,
  lungwort, shield, reindeer and British Soldiers, plus the shared `mound()` /
  `cover()` helpers. Parity rose 244 → **257 ok / 97 fail**. The focused
  13-case set also passes the 0.06 / 0.0025 / 0.001 reduced-LOD reference plan.
  Preserved two upstream quirks: custom sheet `to` values need the C++ `hasTo`
  flag, and `thallus()` does not forward `style.relief` to `sheet()`.
  Full-catalog smoke is **2,140 ok / 97 false / 0 crash**. `TERM=xterm
  ./scripts/build.sh` is clean and `TERM=xterm ./scripts/run.sh play hidden
  log 8000` boots cleanly with `48 cached, 0 generated` and `variant table
  built: 110 rows`.
- **Pond complete (14/14 byte-exact).** Ported `pond.js` water lilies, duckweed,
  water hyacinth, hornwort, cattail / bulrush, Victoria water lily, duck potato,
  water poppy and alligator flag. Parity rose 257 → **271 ok / 83 fail**.
- **Páramo complete (3/3 byte-exact).** Ported both `frailejon()` rosettes and
  `paramoBamboo()`, including the skirt, live leaves, flowering axes and terminal
  panicles. `NatureBrush::bloom()` now accepts an optional heart colour without
  changing existing callers.
- **Field complete (12/12 byte-exact).** Ported cotton grass, avens, crowberry,
  saxifrage, arctic willow, upland cotton, dock, bindweed, clover, dandelion,
  thistle and nettle. Added the shared `parts.js` `funnel()` primitive. Full
  nature parity rose 271 → **286 ok / 68 fail**; full-catalog smoke is
  **2,169 ok / 68 false / 0 crash**.
- **Validation:** focused pond / páramo / field manifests all pass with exact
  indices, positions, normals, UVs and maps. Fruit remains **51/52**, with only
  the documented Whau libm residual. `TERM=xterm ./scripts/build.sh` is clean;
  `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with
  `48 cached, 0 generated` and `variant table built: 110 rows`.
- **Tideline + reef complete (16/16 byte-exact).** Ported all eight `tideline.js`
  forms (valves, scallop, mussel, spiral, barnacles, driftwood and kelp line) and
  all eight `reef.js` forms (tubes, barrel, tables, brain, colony, fan, lettuce
  and bubble). Full nature parity rose **291 → 307 ok / 47 fail**. The focused
  16-case set also passes at 0.06 / 0.028 / 0.0025 / 0.001. Full-catalog smoke is
  **2,190 ok / 47 false / 0 crash**. Fixed an owned-capture bug in `shorePatch()`
  and preserved the barnacle placement's 0.93 radial factor and Table Coral's
  height/radius arrays. `TERM=xterm ./scripts/build.sh` is clean and
  `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with
  `48 cached, 0 generated` and `variant table built: 110 rows`.
- **Phase C complete — all 354 nature assets byte-exact.** Ported the Fern Moss
  carpet, all 11 `wilds.js` forms, all eight New Zealand scrub forms, all 11 New
  Zealand fern forms and all 16 alpine forms. Added the shared scrub mound and
  fern spine/rank/crozier systems (including the upstream Float32 spine arrays),
  the alpine daisy/limb/strap vocabulary, Eximia's shared lobe-skin field and the
  remaining paint branches. Preserved JS RNG order, including dynamic loop
  conditions and per-vertex flower draws. Fixed the returned `petiole()` path to
  own its inputs, the whipcord scale coordinates and two missing direction
  normalizations. Full nature parity is **354 ok / 0 fail**; focused reduced-LOD
  sets for Fern Moss, wilds, scrub, ferns and alpine all pass. Full-catalog smoke
  is **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh` is clean
  and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with
  `48 cached, 0 generated` and `variant table built: 110 rows`.

### Phase D — country draws (done)

- **Country reference inventory rebuilt.** `/tmp2/classify_countries.mjs` writes
  `country_inventory.json` and `country_groups.txt`: 330 country card assets,
  including 262 custom draws. `/tmp2/gen_country_cases.mjs` and
  `catalog-ref.mjs` produce `cases_country_cards.json` and the 330-case
  `ref_country_cards` reference set. The fresh C++ baseline was **98 ok / 232
  fail**, matching the earlier full-card failure count. The 241 non-country
  cards were dumped separately into `ref_cards_noncountry` and remain
  **241/241 byte-exact**.
- **Module-aware dispatch registry.** `/tmp2/ptree2/gen_country_cpp.mjs` dumps
  all 262 custom draws to generated `ProcThreeTreeCountryData.cpp`. Records use
  the existing `countryDraw|name||module=...;draw=...;country=...` table format;
  the module is required because most UK and Czechia modules reuse the function
  name `draw`. `ProcThreeTreePlantTable.cpp` loads the new chunk array.
  `paintWildflowersPlan()` preserves wild-plan precedence and routes custom
  draws through `paintImplementedCountryDraw()`; unimplemented modules still
  return no map rather than falling through to an incompatible painter.
- **UK greens ported.** `ProcThreeTreeCardPaint.cpp` now ports
  `uk-greens.js drawGreen()` with projected-atlas `Surfaces`, mantle / mustard /
  goosefoot / stachys forms, flush-coloured spinach leaves and the original RNG
  order. All five references pass; Garlic Mustard already passed through its
  wild plan, so this adds four new exact assets.
- **Agrimony ported.** `uk-hedges.js agrimony()` is ported with its interrupted
  pinnate leaves, twelve-segment stems, spent ribbed burrs, buds and five-petal
  open flowers. It adds one new exact asset. Country card parity rose **98 →
  103 ok / 227 fail**; full card parity rose **339 → 344 ok / 227 fail**.
- **Generic country flowers ported (16/16 byte-exact).**
  `classify_country_flowers.mjs` writes `country_flower_dispatch.txt`. The generic
  3D `drawFlowers()` path now includes `fieldLeaves()` and Twinflower runners,
  non-wild blossom profiles, clustering, and the mayflower / twin / candelabra /
  meadow-rue / petunia / verbena heads. Western Trillium, Twinflower, Showy
  Fleabane, Desert Marigold, Boreal Bunchberry, Canada Mayflower, Mexican
  Sunflower, Japanese Primrose, Chinese Meadow Rue, Cape Daisy, Blue Felicia,
  all three Petunias, Purpletop Vervain and White Rain Lily pass. Country parity
  rose to **119 ok / 211 fail**; full card parity to **360/571**.
- **UK bells / meadow / spires ported.** `uk-bells.js` adds all five crocus,
  comfrey, forget-me-not, fritillary and harebell assets, including the projected
  fritillary tepals. `uk-meadow.js` adds Ragged-Robin, Poached Egg Plant, Chicory
  and Red Campion; Musk Mallow already passed through its wild plan.
  `uk-spires.js` adds Common Vetch, Ground Ivy, White Dead-nettle, Great Mullein
  and Teasel with their runners, axils, spike and burr. These modules bring
  country parity to **133 ok / 197 fail** and full card parity to **374/571**.
- **Validation:** `/tmp2/catalog_compare /tmp2/ref_country_cards` reports
  **133 ok / 197 fail** and `/tmp2/catalog_compare /tmp2/ref_cards_noncountry`
  reports **241 ok / 0 fail**. Full-catalog smoke remains **2,237 ok / 0 false /
  0 crash**. `TERM=xterm ./scripts/build.sh` succeeds with only the known
  Mineral / MineralMaps warnings, and `TERM=xterm ./scripts/run.sh play hidden
  log 8000` boots cleanly with `48 cached, 0 generated` and `variant table built:
  110 rows`.
- **UK umbels / whorls / mints ported (18 new byte-exact assets).** Added
  `countryUmbelsDraw()`, `countryWhorlsDraw()` and `countryMintsDraw()` to
  `ProcThreeTreeCardPaint.cpp`, including recursive divided foliage, umbels,
  spikes and racemes, pinnate and whorled leaves, axillary clusters, two-lipped
  florets and recursive mint shoots. Custom country draws now take the
  wildflowers route before the crop fallback, fixing Skirret while preserving
  wild-plan precedence. All 21 focused references pass; country parity rose
  **133 → 151 ok / 179 fail** and full card parity **374 → 392 ok / 179 fail**.
  Non-country cards remain **241/241** byte-exact. Full-catalog smoke remains
  **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh` and
  `TERM=xterm ./scripts/run.sh play hidden log 8000` both complete cleanly.
- **UK parsley / mustards / blades ported (26 references byte-exact).** Added
  `countryParsleyDraw()` for all 12 `uk-parsley.js` forms, including divided and
  palmate foliage, peripheral umbellets, Astrantia bracts and ribbed fruits;
  `countryMustardsDraw()` for all eight `uk-mustards.js` forms, including
  compass leaves, Weld flowers and Honesty discs; and `countryBladesDraw()` for
  all six `uk-blades.js` forms, including the custom pigmented petal sheets,
  snowflake bells and orchid lips. Focused parity is 12/12, 8/8 and 6/6. These
  modules add 18 new exact assets; seven parsley references and Larkspur already
  passed through their wild plans.
- **UK legumes / nettles ported (14 references byte-exact).** Added
  `countryLegumesDraw()` for all seven `uk-legumes.js` forms, including compound
  leaves, pea flowers, curled pods, toadflax spurs and snapdragon lips;
  `countryNettlesDraw()` for all seven `uk-nettles.js` forms, including custom
  leaf/lip sheets, calyx rings and recursive side shoots. Focused parity is 7/7
  for both modules. These add 13 new exact assets; Black Medick already passed
  through its wild plan. Country parity rose **151 → 182 ok / 148 fail** and
  full card parity **392 → 423 ok / 148 fail**.
- **Validation:** all 40 focused references across the five modules pass with
  exact indices, positions, normals, UVs and maps. `/tmp2/catalog_compare
  /tmp2/ref_country_cards` reports **182 ok / 148 fail** and
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**. Full-catalog smoke
  remains **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh`
  succeeds, and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly
  with `48 cached, 0 generated` and `variant table built: 110 rows`. Next:
  `uk-composites`.
- **UK composites ported (10/10 references byte-exact; 6 new exact assets).** Added
  `countryCompositesDraw()` for all ten `uk-composites.js` forms: layered painted
  rays, spiral disc florets, bracts and closed buds, Calendula's curled dry fruits,
  Chamomile's divided foliage, the Chrysanthemum lobes and Zinnia bands, plus
  Coltsfoot's toothed hoof blades. Preserved the JS RNG order, including the basal
  daisy leaf draws and branch-height draws. Coltsfoot, Daisy, Flat Top Aster and
  Strawflower already passed through their wild plans; the six custom-draw assets
  are new exact parity. Country parity rose **182 → 188 ok / 142 fail** and full
  card parity **423 → 429 ok / 142 fail**.
- **Validation:** all 10 focused composite references pass with exact indices,
  positions, normals, UVs and maps. `/tmp2/catalog_compare
  /tmp2/ref_country_cards` reports **188 ok / 142 fail** and
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**. Full-catalog smoke
  remains **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh`
  succeeds, and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly
  with `48 cached, 0 generated` and `variant table built: 110 rows`. Next:
  `uk-rosettes`.
- **UK rosettes ported (9/9 references byte-exact; 8 new exact assets).** Added
  `countryRosettesDraw()` for all nine `uk-rosettes.js` forms: divided and
  simple rosette foliage, hairy blades, spiral pincushions, hooked burdock
  heads, dry seed clocks, layered ligules and all stem/branch forms. Preserved
  the JS RNG order and mesh-only hair and red ligule-band branches. Lesser
  Burdock already passed through its wild plan; the other eight custom draws
  are new exact parity. Country parity rose **188 → 196 ok / 134 fail** and
  full card parity **429 → 437 ok / 134 fail**.
- **Validation:** all nine focused rosette references pass with exact indices,
  positions, normals, UVs and maps. `/tmp2/catalog_compare
  /tmp2/ref_country_cards` reports **196 ok / 134 fail** and
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**. Full-catalog smoke
  remains **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh`
  succeeds, and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly
  with `48 cached, 0 generated` and `variant table built: 110 rows`. Next:
  `uk-towers`.
- **UK towers ported (10/10 references byte-exact; 9 new exact assets).** Added
  `countryTowersDraw()` for all ten `uk-towers.js` forms: Bistort and Burnet
  heads, both Figworts, Foxglove's hollow spotted bells, Purple Loosestrife
  whorls, Mountain Sorrel flowers and winged fruits, and Amaranth's pendant
  tassels. Preserved the JS RNG order, including foliage, floret and tassel
  draws. Foxglove already passed through its wild plan; the other nine custom
  draws are new exact parity. Country parity rose **196 → 205 ok / 125 fail**
  and full card parity **437 → 446 ok / 125 fail**.
- **Validation:** all ten focused tower references pass with exact indices,
  positions, normals, UVs and maps. `/tmp2/catalog_compare
  /tmp2/ref_country_cards` reports **205 ok / 125 fail** and
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**. Full-catalog smoke
  remains **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh`
  succeeds, and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly
  with `48 cached, 0 generated` and `variant table built: 110 rows`. Next:
  `uk-campions`.
- **UK campions / bellflowers ported (8/8 references byte-exact; 2 new exact
  assets).** Added `countryCampionsDraw()` for all eight `uk-campions.js` forms:
  lobed marsh / mallow and nettle foliage, fused bell corollas, ribbed campion
  calyces, split petals, buds and cyme / spray placement. Preserved the custom
  sheet UVs and the JS RNG order. Six forms already passed through their wild
  plans; Nettle-Leaved Bellflower and Clustered Bellflower are the two new
  custom-draw exact assets. Country parity rose **205 → 207 ok / 123 fail** and
  full card parity **446 → 448 ok / 123 fail**.
- **Validation:** all eight focused campion references pass with exact indices,
  positions, normals, UVs and maps. `/tmp2/catalog_compare
  /tmp2/ref_country_cards` reports **207 ok / 123 fail** and
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**. Full-catalog smoke
  remains **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh`
  succeeds, and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly
  with `48 cached, 0 generated` and `variant table built: 110 rows`. Next:
  `uk-margins`.
- **UK margins ported (8/8 references byte-exact; 8 new exact assets).** Added
  `countryMarginsDraw()` for all eight `uk-margins.js` forms: Flowering Rush's
  sword leaves and umbel, Water Forget-Me-Not's curled cyme, Brooklime's
  opposite axillary sprays, Common Spike-Rush's glumes, Water Plantain's
  whorled panicle, Bogbean's fringed corollas, Amphibious Bistort's dense spike,
  and Watercress's pinnate leaves and pods. Preserved the JS RNG order and the
  card-atlas pedicel clamp of `2.55 * spread / resolution`. Country parity rose
  **207 → 215 ok / 115 fail** and full card parity **448 → 456 ok / 115 fail**.
- **Validation:** all eight focused margin references pass with exact indices,
  positions, normals, UVs and maps. `/tmp2/catalog_compare
  /tmp2/ref_country_cards` reports **215 ok / 115 fail** and
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**. Full-catalog smoke
  remains **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh`
  succeeds, and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly
  with `48 cached, 0 generated` and `variant table built: 110 rows`. Next:
  `uk-allotment`.
- **UK allotment ported (7/7 references byte-exact; 7 new exact assets).** Added
  `countryAllotmentDraw()` for all seven `uk-allotment.js` forms: young and
  mature asparagus sprays, Horseradish racemes, Rhubarb's custom puckered blades
  and compound panicles, Cardoon and Globe Artichoke foliage and globes, and
  Fibre Flax and Scorzonera heads. Preserved the JS RNG order, including
  cladode, globe-floret and branch draws. Fixed the small-head sepal axis and
  direction after the first parity run isolated the residual to that call.
  Country parity rose **215 → 222 ok / 108 fail** and full card parity
  **456 → 463 ok / 108 fail**.
- **Validation:** all seven focused allotment references pass with exact
  indices, positions, normals, UVs and maps. `/tmp2/catalog_compare
  /tmp2/ref_country_cards` reports **222 ok / 108 fail**,
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**, and the full card
  set is **463 ok / 108 fail**. Full-catalog smoke remains **2,237 ok / 0 false
  / 0 crash**. `TERM=xterm ./scripts/build.sh` succeeds without warnings, and
  `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with `48
  cached, 0 generated` and `variant table built: 110 rows`. Next: `uk-beds`.
- **UK beds ported (8/8 references byte-exact; 6 new exact assets).** Added
  `countryBedsDraw()` for all eight `uk-beds.js` forms: Orpine and the two Sedum
  stonecrops, Common Centaury, Evening Primrose, Gaura, Great Willowherb and
  Love-in-a-Mist. Ported the divided Nigella foliage, stonecrop and Centaury
  cymes, Nigella's bract whorl and horned pod, four-petal cup flowers, and the
  branched racemes with their complete JS RNG order. The two Sedum forms already
  passed through wild plans; the other six custom draws are new exact parity.
  Country parity rose **222 → 228 ok / 102 fail** and full card parity
  **463 → 469 ok / 102 fail**.
- **Validation:** all eight focused references in `/tmp2/ref_country_beds` pass
  with exact indices, positions, normals, UVs and maps.
  `/tmp2/catalog_compare /tmp2/ref_country_cards` reports **228 ok / 102 fail**,
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**, and the full card set
  is **469 ok / 102 fail**. Full-catalog smoke remains **2,237 ok / 0 false /
  0 crash**. `TERM=xterm ./scripts/build.sh` succeeds without warnings, and
  `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with `48
  cached, 0 generated` and `variant table built: 110 rows`. Next: `uk-mist`.
- **UK mist ported (9/9 references byte-exact; 6 new exact assets).** Added
  `countryMistDraw()` for all nine `uk-mist.js` forms: heart-shaped violet,
  Barrenwort and bugloss foliage; borage, speedwell and honeywort blades, mesh
  bristles and flecks; viola spurs and nectar guides; pendant Honeywort and
  Fringe Cups flowers; and the open, bud and dry-fruit forms. Preserved the JS
  RNG order, including explicit rise/scale/leaf-height draws and the side-zero
  branch variation. Sweet Violet, Common Dog-Violet and Fringe Cups already
  passed through wild plans; the six custom draws are new exact parity. Country
  parity rose **228 → 234 ok / 96 fail** and full card parity **469 → 475 ok /
  96 fail**.
- **Validation:** all nine focused references in `/tmp2/ref_country_mist` pass
  with exact indices, positions, normals, UVs and maps.
  `/tmp2/catalog_compare /tmp2/ref_country_cards` reports **234 ok / 96 fail**,
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**, and the full card
  set is **475 ok / 96 fail**. Full-catalog smoke remains **2,237 ok / 0 false
  / 0 crash**. `TERM=xterm ./scripts/build.sh` succeeds without warnings, and
  `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with `48
  cached, 0 generated` and `variant table built: 110 rows`.
- **UK pond ported (8/8 references byte-exact; 7 new exact assets).** Added
  `countryPondDraw()` for all eight `uk-pond.js` forms: pennywort shields and
  flower whorls, broad pondweed submerged joints and floating pads, milfoil
  feather whorls and spikes, starwort opposite leaves and rosettes, curled
  pondweed's rippled blades and recursive axillary shoot, fringed and cup
  water-lily flowers, and frogbit rosettes, roots and stolons. Preserved the JS
  RNG order through recursive shoots, pad colour/slope draws, floating runners
  and broad-leaf joints. Marsh Pennywort already passed through its wild plan;
  the other seven custom draws are new exact parity. Country parity rose
  **234 → 241 ok / 89 fail** and full card parity **475 → 482 ok / 89 fail**.
- **Validation:** all eight focused references in `/tmp2/ref_country_pond` pass
  with exact indices, positions, normals, UVs and maps.
  `/tmp2/catalog_compare /tmp2/ref_country_cards` reports **241 ok / 89 fail**,
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**, and the full card
  set is **482 ok / 89 fail**. Full-catalog smoke remains **2,237 ok / 0 false
  / 0 crash**. `TERM=xterm ./scripts/build.sh` succeeds without warnings, and
  `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with `48
  cached, 0 generated` and `variant table built: 110 rows`. Next: `uk-pasture`.
- **UK pasture ported (9/9 references byte-exact; 9 new exact assets).** Added
  `countryPastureDraw()` for all nine `uk-pasture.js` forms: floating and
  creeping runners, folded basal and stem blades, ranked spikelets and brome
  awns, foxtail silk and anthers, one-sided Cock's-Foot knots, and the branched
  panicles. Preserved the JS RNG order, including conditional draws and the
  basal rise factor `1 - outer^2.6`. Country parity rose **241 → 250 ok / 80
  fail** and full card parity **482 → 491 ok / 80 fail**.
- **Validation:** all nine focused references in `/tmp2/ref_country_pasture`
  pass with exact indices, positions, normals, UVs and maps.
  `/tmp2/catalog_compare /tmp2/ref_country_cards` reports **250 ok / 80 fail**,
  `/tmp2/ref_cards_noncountry` remains **241 ok / 0 fail**, and the full card
  set is **491 ok / 80 fail**. Full-catalog smoke remains **2,237 ok / 0 false
  / 0 crash**. `TERM=xterm ./scripts/build.sh` succeeds without warnings, and
  `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with `48
  cached, 0 generated` and `variant table built: 110 rows`.

- **Phase D complete — all 330 country cards and all 571 cards byte-exact.**
  Ported the remaining UK and Czechia draw modules and the New Zealand tussock
  pen. Focused references pass for `uk-sunny` (8/8), `uk-vines` (9/9),
  `cz-grasses` (10/10), `cz-wetlands` (10/10), `cz-woodland` (10/10),
  `cz-bulbs` (10/10), `cz-meadows` (10/10), `cz-spires` (10/10),
  `cz-glades` (10/10) and `new-zealand/scrub` (7/7). Country parity rose
  **250 → 330 ok / 0 fail** and full card parity **491 → 571 ok / 0 fail**.
  The 241 non-country cards remain byte-exact. Full-catalog smoke remains
  **2,237 ok / 0 false / 0 crash**.
- **Shared projected-atlas rounding fix.** `ProjectedAtlas::triangle()` now
  widens both depth endpoints before subtraction. C++ had subtracted two
  floats and then widened, while JavaScript subtracts doubles. This removed
  the last edge-pixel residuals in `cz-grasses` and keeps the complete 571-card
  set byte-exact. The New Zealand `pen().ribbon()` / `pen().stalk()` methods
  now take coordinates by value and return the tip only through `end`, matching
  JavaScript pass-by-value semantics; all seven tussocks are byte-exact.
- **Validation:** `/tmp2/catalog_compare /tmp2/ref_country_cards` reports
  **330 ok / 0 fail**, `/tmp2/ref_cards_noncountry` **241 ok / 0 fail**, and
  `/tmp2/ref_cards` **571 ok / 0 fail**. `/tmp2/catalog_smoke` reports
  **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh` succeeds,
  and `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly with
  `48 cached, 0 generated` and `variant table built: 110 rows`.

### Phase E — core deltas (done)

- **Wollemi Pine complete.** Fixed the ranked-spray row selection in
  `ProcThreeTreeConifer.cpp`: ranked layouts emit three rows, while rope layouts
  emit five. The four-case branchlet reference now passes **4/4**, including
  Wollemi geometry, bark and leaf maps.
- **Full tree/shrub reference sweep rebuilt.** `/tmp2/gen_tree_cases.mjs` and
  `/tmp2/catalog-ref.mjs` produced `/tmp2/ref_trees_shrubs` for all 958 trees and
  229 shrubs. Parity is **804 ok / 383 fail**; all **229/229 shrubs** remain
  byte-exact. `/tmp2/compare_trees_shrubs_gum_final.log` has the current report.
- **Gum bark ported.** `ProcThreeTreeBark.cpp` now includes all 16 `gumSkin`
  records and `shedBark()` styles (sheet/spots/powder/gallery), plus gum scar
  shaping and paint tint. Scribbly Gum's 1024² gallery mask uses the upstream
  seeded RNG. All 16 focused bark maps are byte-exact.
- **Complete foliage profile data.** New generated
  `ProcThreeTreeProfileData.cpp` contains 493 `profileExtra` records with all
  non-base `foliageProfile()` fields, including `gumBlade`, `gumJuvenile`,
  `gumWax`, `adultLength` and the original preset leaf size. It is loaded before
  the older partial tables by `ProcThreeTreePlantTable.cpp`.
- **Gum foliage and scaffold complete.** `ProcThreeTreeLeaves.cpp` ports
  `gumBranchlet()` and adult spray stamping; `ProcThreeTreeGrow.cpp` ports the
  separate gum random stream, leader/foliage placement, reduced gum forks,
  gum-specific shoot axes, spray scale and ring-radius/UV rules. All **16/16
  focused gum cases** pass at the raw source plan and at **0.06 / 0.0025 /
  0.001** LODs, with byte-exact bark and leaf maps.
- **Validation:** branchlets **4/4**, Paraná Pine **1/1**, cards **571/571**,
  catalog smoke **2,237 ok / 0 false / 0 crash**. `TERM=xterm ./scripts/build.sh`
  succeeds with only the known Mineral warnings. `TERM=xterm ./scripts/run.sh
  play hidden log 8000` boots with **48 cached, 0 generated** and **110 rows**.
  Next: the remaining habit, bark, leaf-shape and LOD gaps listed in §3 Phase E.
- **Tree/shrub sweep progress (1,115 ok / 72 fail; shrubs 229/229).** Rebuilt
  the wiped `/tmp2` tooling first: regenerated `/tmp2/catalog-ref.mjs` (the
  upstream v2.27.0 reference dumper for `grow()`/`createMeshLOD()`/`generateMaps()`)
  and `/tmp2/catalog_compare.cpp`, and regenerated `/tmp2/ref_trees_shrubs`
  (1,187 cases) from `/tmp2/cases_trees_shrubs.json`; the new dump matches a
  surviving Kōhūhū reference bin byte-for-byte. Closed the following core deltas:
  - **Orchard fruit blades:** ported the `fruit` shoot-tip blade block and the
    custom-organ (`extra`) blade conversion; all 9 catalog apple/citrus trees
    (Apple Tree, Sweet Orange, Lemon, Peach, Pear, Avocado, Almond, Apricot,
    Sweet Cherry) and Surinam Cherry now pass; Eastern Redbud and Golden Chain
    Tree pass via the new `flowers()` crowns (redbud/raceme mixed flowers).
  - **Conifer branchlet plans:** ported `cordShoot`/`fernShoot` (Silver Pine,
    Kawaka, Pāhautea) and the three NZ giant bark skins (Kawaka, Pāhautea,
    Hall’s Tōtara); Kōhūhū leaf map via `paintSprigs`.
  - **NZ giant flowers / sprays:** ported `openShoots()` (`outer`/`crest` crown
    blossom placement), `wood`/`trunk` inflorescences, the NZ `paintSprig`
    spray painter and twig-bark colour in `SprayStamp`; Rewarewa, Taraire,
    Hīnau, Kāmahi, Kohekohe, Houhere, Ribbonwood, Marbleleaf, Wineberry,
    Kōtukutuku, Five Finger, Patē, Kāpuka, Puka, Tarata, Star Magnolia and
    several tree-flower trees now pass. Southern Rātā passes; Northern Rātā
    retains a roof-rope/tint residual.
  - **Palm/fern core:** generated `ProcThreeTreeFrondData.cpp` (39 frond
    records) and set `palm`/`fanPalm`/`feather` from the catalog shape/frond
    data; ported cane bark skin, palm trunk radial profiles, feather/canes
    leaders, feather-palm `frond` paint and supportsSurfaceRoots shape gates.
    Most catalog palms now pass (Moriche, Caranday, Tahina, Satranala, Doum,
    Bismarck, California Fan, Coconut, Date, Canary Island Date, Cuban Royal,
    Windmill, Queen, Heart of Palm, Licuri, Jelly, Golden Cane, Madagascar Cane,
    Baron’s, Majesty, Ravenea, Tahina, etc.); Quindío Wax Palm and
    Açaí pass via waxPalm/frond handling. Ported `growThorns` (Peach Palm,
    Bactris major, Knob Thorn, Small Knobwood, Sacred Coral Tree, Ceiba
    insignis), `spikeTrunk` (Sandbox Tree), mangrove/stilt roots and pillars.
  - **Habit/arm helpers:** ported `whorl`, `dragonBranch`, `yuccaArm`,
    `aloeFork`, `rosette`, babul spines/plume sprays, Norfolk araucaria and
    Traveller petioles; Monkey Puzzle, Dragon’s Blood Tree, Joshua Tree,
    Cabbage Tree, Quiver Tree, all Cabbage Tree relatives, Cussonia, Forest
    Big-leaf, Large-leaved Dragon Tree, Norfolk Island Pine, Babul, Doum Palm,
    Cannonball Tree and Witch-Hazel/… now pass.
  - **Bark/leaf paint:** ported cane bark, bark spine/twig colour, `paintSprigs`
    leaf spray map and the `SprayStamp` bark path.

  **Phase E complete — all 1,187 catalog tree/shrub cases byte-exact.**

  Closed the remaining 72 tree failures:
  - **Peel ribbons and bark sculptors.** `peelBark()` now ports the gum ribbon
    path from `peeling.js` (`gum = aussieForm && adultLength > 0 && !paper &&
    !shag`: drop/twist rng draws, lift, gum shade, `ring()` vertex placement)
    and `ProcThreeTreeBark.cpp` gains the species-specific `structure()`
    branches (warty cork `Operculicarya pachypus`, Hackberry cork warts,
    Shagbark/Shellbark Hickory plates, Tamboti/American Persimmon block), the
    tessellated block bypass for Red Bloodwood/Marri, the Cavanillesia girdle
    marks, and `barkSettings` (Ant Tree shaggy→mottled, Dahurian Birch
    scroll→mottled) routed into `skirtTrunk` (its declaration is now in
    `ProcThreeTreeInternal.h`). Closed the eucalypt peel group (Mountain Ash,
    Tasmanian Blue Gum, Red Stringybark, Manna Gum, Alpine Ash, Messmate,
    Tallowwood, Sydney Blue Gum, Candlebark, Brown Stringybark,
    Narrow-/Broad-leaved Peppermint, Red/Yellow Tingle, Rough-barked Apple),
    plus Red Bloodwood, Marri, Shagbark/Shellbark Hickory, Hackberry,
    American Persimmon, Tamboti, Operculicarya pachypus, Cavanillesia
    platanifolia, Ant Tree and Dahurian Birch.
  - **Sprig/twigs foliage geometry.** `gumSprayScale` now uses `sprig.span`
    when present and non-spray blades scale by `sprig.span / twigs`; added
    the `crownForm.plates` blade-axis flatten/twist rule. Closed Red/Hard/
    Black/Mountain Beech, Tānekaha, Northern Rātā.
  - **NZ drawn crowns.** Ported `coastCrowns` `ferox`, `kanuka` and `neinei`
    plus `bendBlade` (last-blade grid arc, channel fold, dead-pinna UV/tint
    remap). Closed Toothed Lancewood, Kānuka, Mountain Neinei.
  - **Core habit/scaffold deltas.** Ported the `quadrijuga` limb bend and
    highest-bough heading, `jujube`/`hingot` shoot step, crown `bole` swell
    for UV loops (baobabs, Ceiba, Madagascar Bottle Tree), Hippo Fig pillar
    roots, Indian Banyan prop roots (with the JS `props` stream aliased to
    `rng`), Bald Cypress knees and flare decay (11 vs 20), Water Tupelo
    swelling flutes, Traveller’s paddle blade distortion, Dwarf Apple
    `gumJuvenile`/`gumWax` (removed a stale reset), Ginkgo fan group-4
    blades, Serviceberry season-free raceme head, and the remaining
    `paintLeaves` branches (`cleft` bilobed aperture, bilobed `splitTip`,
    `basalRibs` venation) plus `paintBrush` paperbark spray.
  - **Tree ferns.** Ported `growTreeFern()` (`arc`, `rod`, `pinnae`,
    `tintRows`, dead fronds, Kātote ribs, stubs, koru fiddleheads) and
    `treeFernBark()` (Mamaku hex scars, Whekī/Whekī-ponga/Kātote root mat).
    Closed Mamaku, Whekī, Whekī-ponga, Kātote.
  - **Nīkau crownshaft.** Added `shaftRadius` radial profile, UV fold and
    `shaftTint` colour plus `feather.trunk` stem height; closed Nīkau.
  - **Validation:** `/tmp2/catalog_compare /tmp2/ref_trees_shrubs` reports
    **1,187 ok / 0 fail** (229/229 shrubs, 958/958 trees). Focused sets
    `ref_babul` 5/5, `ref_dragon` 17/17, `ref_kohuhu` 1/1, `ref_mang` 10/10,
    `ref_nz` 32/32, `ref_palm` 68/68, `ref_sub` 6/6, `ref_tiny` 4/4.
    Full catalog smoke (`recipeList()`, 2,237 assets): **2,237 ok / 0 false /
    0 crash**. `TERM=xterm ./scripts/build.sh` clean with no warnings;
    `TERM=xterm ./scripts/run.sh play hidden log 8000` boots cleanly
    (`48 cached, 0 generated`, `variant table built: 110 rows`).
  - Note: `/tmp2/ptree-full` was wiped again mid-session; upstream was
    re-cloned to `/tmp2/ptree-src2` (v2.27.0, commit `1f01a07`,
    `npm install --no-save three@0.187.0`). Reference sets in `/tmp2/ref_*`
    survived. `/tmp2/smoke.cpp` is the `recipeList()` smoke source.

### Phase F — done (mineral material path)

- **Engine props pass.** `PropVariantRange` gained the per-variant material
  flags (`PROPS_VARIANT_FLAG_MINERAL`, `_MINERAL_PAGES`, `_MINERAL_FACETS`) and
  `mineralClarity` / `mineralMetal` / `mineralRough` fields.
  `PropPushConstants` grew to 64 B (static-asserted; mineral fields + flags)
  and every colour/prepass push now comes from `propsPushFromVariant()`.
  `azgaar_props.vert` / `azgaar_props.frag` declare the matching push block.
- **Mineral material branch** (`azgaar_props.frag`): `mineralSky()` ports the
  upstream studio surround, using the IBL environment map when enabled and the
  `mineralSky` window/top pattern from the sun colour otherwise. The mineral
  branch ports `minerals/shader.js`: clarity / pages gem mask, Fresnel specular
  with metal F0, refracted gem body with facet palette cells, GGX sun highlight
  with the upstream `.55/(.55+peak)` cap, diffuse attenuation by the gem term,
  and `outMaterial` writing the look's roughness/metallic (SSR/composite see
  it). Vegetation/rock/building variants keep the old matte path.
- **Game wiring.** `AZGAAR_PROP_MINERAL` (id 30, `AZGAAR_PROP_COUNT` 31) plus a
  mineral `kSpeciesGroups` entry with four catalog minerals across the layouts:
  Clear Quartz Cluster (cluster, crystal pages/facets), Amethyst Cluster
  (druse), Pyrite Cubes (mass, metal) and Malachite (botryoid, massive).
  Seeds `1601/1612/1623/1634`; they reuse the rock LOD plan (`kind="rock"`).
  `propsMineralMaterial()` derives the flags/material scalars from
  `mineralFind()` using the upstream `mineralUniforms()` rules
  (`pages = !(solid|botryoid)`, `facets = !(whole|balls|nodule|puff)`) and
  fills each variant row. Scatter arrays add a 1.0 m min distance, 0.25 solid
  factor, 400 m cull cap and density 0. `ENGINE_AZGAAR_MINERALS` (default 0)
  optionally replaces a fraction of rock placements with specimens;
  `ENGINE_AZGAAR_MINERAL_PREVIEW=x,y,z[,variant]` places one near the camera
  for a close-up.
- **Validation:** `TERM=xterm cmake --build build --target c-game` clean;
  `TERM=xterm SKIP_NAVMESH=1 ./scripts/build.sh` compiles and packs the shaders
  cleanly. Cold boot generated the 4 mineral variants in 74 ms and logged
  `variant table built: 114 rows`; warm boot logs `52 cached, 0 generated` and
  boots cleanly (`./scripts/run.sh play hidden log 8000`). Hidden close-up
  screenshots of variants 0/2/3 show the expected crystal look (quartz facets,
  golden metallic pyrite, glossy malachite). The catalog smoke remains
  **2,237 ok / 0 false / 0 crash**; shipped-species generation is unchanged
  (the mineral group only adds rows).
