# ProcThreeTree catalog plan (the rest of the upstream asset catalog)

_Extend the in-engine generator from the 40 shipped species + 100 minerals to
the **whole** upstream catalog: 2,237 assets at v2.27.0._

**Status:** not started. Survey done (a full run of all 2,237 assets through
upstream v2.27.0 succeeded); no code written yet.

**Decision:** **full catalog** — every asset family is in scope, nothing is
dropped. Order by dependency (below), but the target is all 2,237 assets
generating cleanly through `engine::proctree::generate()`.

**Predecessor:** `plans/proctree-port.md` (Phases 0–5, done) — the generator,
game wiring, QuickJS removal and minerals. Read its §2 (why the port is smaller
than it looks), §6 (risks/quirks) and §8 (how the numbers are measured) first;
the method there is reused for every parity step here.

**Resume here:** Phase A. Rebuild the v2.27.0 checkout and the measurement
scripts in `/tmp2` (they were not kept), then take the recipe-table format
decision.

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

The `/tmp2` checkout and scripts from the survey are gone; rebuild them first:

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

- Mineral / crystal material: upstream has a dedicated `mineralShader`
  (translucency, metal, fresnel); `azgaar_props` is matte vegetation. First pass
  reuses the props shader with the painted albedo; a proper look needs a mineral
  material path (per-instance flag + second shader or a shader branch).
- Optional, only if the renderer wants them: impostors, wind, shader presets.
- Scattering the new species is a game decision, not part of the port.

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

1. Compact recipe table: compiled-in blob or a packed asset in `pak_0`?
2. How much of `plants/countries/` duplicates the general `plants/` paths — is
   it pure data on top of Phase B/C, or does it need its own geometry code?
3. Does the game ever scatter the full catalog, or is this a library the game
   picks from? (Affects only Phase F, not the generator port.)
4. `reducedLeafWriter` / `leafFrames` (lod.js): `Mesh` carries no leaf frames
   today — add them, or keep the omission if nothing in the catalog needs it?

## 6. Progress log

### Phase A — (not started)

- Survey evidence (from `plans/proctree-port.md` Phase 6): all 2,237 catalog
  assets generate cleanly in v2.27.0 (328 s); coverage 311 files / 3,382
  functions / 49,360 lines.
- `/tmp2/ProcThreeTree` and the survey scripts are gone — rebuild first.
