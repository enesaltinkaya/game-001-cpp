# EzTree Port Plan (procedural tree generator)

_Procedural tree generation — recursive branching skeleton + tube/leaf-card
meshing — reimplemented as engine C++ instead of linking a library._

**Status:** superseded — the generator ported here (`TreeGen.{h,cpp}`, the
`buildGeneratedTree` wiring, the ez-tree leaf/bark textures and the license) was
removed once the ProcThreeTree port replaced it (see `plans/proctree-port.md`).
This document is kept as the tuning record for the leaf/lighting look.

## 0. What landed (summary)

| piece | where |
|---|---|
| generator (skeleton + meshing + presets + size estimate) | `c-engine/procedural/tree/TreeGen.{h,cpp}` |
| species wiring, variants, LOD specs, unit-height normalisation | `c-game/game/azgaar/AzgaarProps.cpp` (`buildGeneratedTree`, `kConiferSpec` & friends) |
| per-(species,variant) builder array (replaces the grass-only multi-variant special case) | same file, `buildAllMeshes` |
| attribution | `licenses/ez-tree.license.txt`, `c-game/data/pak_1/gui/credits/credits.html` |
| leaf / bark card textures | `c-game/data/pak_1/images/tree-textures/` |

Generated species today: `conifer`, `conifer_far`, `deciduous`, `deciduous_far`,
`shrub`, `dead_tree` (4 variants each, near/far sharing seeds so the LOD
cross-fade stays coherent).

**Authored models removed.** The Blender `deciduous.dat` / `deciduous_far.dat`
and the `ENGINE_DECIDUOUS_AUTHORED=1` switch that loaded them are gone: the
deciduous species are procedural only. The old A/B path (an async scene load,
a ready-callback that rebuilt the variant table, and the cylinder + sphere
`buildDeciduous()` fallback) was deleted along with it, so the variant table is
now built once at `azgaarPropsInit()`. The leaf / pod / bark card textures in
`c-game/data/pak_1/images/tree-textures/` were extracted from that GLB and are
still used by the generator.

Source studied: `https://github.com/dgreenheck/ez-tree` (MIT, © 2024 Daniel
Greenheck), cloned to `/home/enes/Projects/c/cpp-thirdparty/eztree`, HEAD
`dcf309b` (2026-07-16), npm `@dgreenheck/ez-tree` v1.1.0.

MIT license: copying the logic into C++ is allowed, attribution must stay
(`c-game/data/pak_1/gui/credits/credits.html` should gain a line, and the ported
files carry a header comment).

The library is ~1.7k lines of JavaScript over 7 files; only the generation half
is portable — the other half is Three.js scene/material plumbing:

| file | lines | port? |
|---|---|---|
| `src/lib/tree.js` | 1203 | yes (growth + meshing); no (materials, `THREE.LOD`, wind `onBeforeCompile`) |
| `src/lib/options.js` | 220 | yes (parameter POD) |
| `src/lib/trellis.js` | 135 | optional (support-grid visual + attraction force) |
| `src/lib/presets/*.json` | 17 files | yes — data, load as-is |
| `src/lib/rng.js` | 22 | yes (must stay bit-exact to keep presets) |
| `src/lib/branch.js`, `enums.js` | 36 | yes (trivial) |

---

## 1. The algorithm

Two strictly separated phases. **Skeleton generation consumes all randomness;
meshing consumes none.** That split is the library's best idea: one skeleton can
be meshed at any number of LOD levels without the tree's shape changing.

### 1.1 RNG (`rng.js`)

Multiply-with-carry pair (Marsaglia), 32-bit:

```
m_w = (123456789 + seed) & 0xFFFFFFFF
m_z = (987654321 - seed) & 0xFFFFFFFF
step: m_z = (36969 * (m_z & 0xFFFF) + (m_z >> 16)) & 0xFFFFFFFF
      m_w = (18000 * (m_w & 0xFFFF) + (m_w >> 16)) & 0xFFFFFFFF
      u   = (((m_z << 16) + (m_w & 0xFFFF)) >>> 0) / 2^32
      random(max, min) = (max - min) * u + min      // NOTE: max is the FIRST arg
```

Porting notes: JS bitwise ops are **int32**, so `>>` is arithmetic (sign
extending) while `>>> 0` and the final `/2^32` are unsigned. In C++ keep `m_w`/
`m_z` as `int32_t`, widen the multiply to `int64_t` (36969·65535 overflows
int32 — signed overflow is UB), then truncate to `uint32_t`. Do **not** reuse an
existing engine RNG: bit-exactness is what makes the shipped presets look like
they do.

### 1.2 Data model

```
Branch   { origin: vec3, orientation: euler(XYZ), length, radius, level, sectionCount, segmentCount }
Section  { origin: vec3, orientation: euler(XYZ), radius }        // one ring
Skeleton { branches: [{ sections[], segmentCount, baseRadius }],
           leaves:   [{ origin, orientation, size }] }
```

Options are per-branch-level arrays (`angle`, `children`, `gnarliness`,
`length`, `radius`, `sections`, `segments`, `start`, `taper`, `twist` — indices
0..3), plus tree `type` (`deciduous` | `evergreen`), `seed`, leaf params
(`count`, `start`, `size`, `sizeVariance`, `angle`, `billboard`,
`roundedNormals`), bark `textureScale`, and an optional trellis force.

### 1.3 Growth — breadth-first queue

Trunk (`level 0`) is pushed, then `while (queue) growBranch(queue.shift())` —
FIFO, so levels are grown breadth-first. **Queue order is part of the RNG
stream**; a port must keep it (a stack gives a different tree from the same seed).

`growBranch(branch)`:

1. `sectionLength = branch.length / branch.sectionCount` (see quirk Q1).
2. For `i = 0 .. sectionCount`:
   * section radius:
     * last section of the last level → `0.001` (pinched tip)
     * deciduous → `r * (1 - taper[level] * i/sectionCount)`
     * evergreen → `r * (1 - i/sectionCount)` (evergreens have no terminal tip)
   * push `{origin, orientation, radius}` into `sections[]`;
   * advance `origin += R(orientation) * (0, sectionLength, 0)`;
   * **gnarliness**: `g = max(1, 1/sqrt(r)) * gnarliness[level]`, then
     `orientation.x += rand(±g)`, `orientation.z += rand(±g)` — thin branches
     wiggle more (`1/sqrt(r)`);
   * **twist**: `q *= quatAxis(Y, twist[level])`;
   * **growth force**: rotate `q` toward `force.direction` about the axis
     `up × target` by `clamp(force.strength / radius, ±angleToTarget)`,
     **pre**multiplied (world-space). Because the axis is a cross product, a
     branch already aligned with the force gets zero correction — this is the
     fix for the old slerp form being degenerate at identity;
   * **trellis force** (optional): `rotateTowards` the direction of the nearest
     point on a vertical grid, strength `(1 - (d/maxDist)^falloff) * strength / radius`;
   * write the quaternion back to the Euler.
3. Push the finished branch (its rings) into the skeleton.
4. **Deciduous terminal branch**: the last section spawns one extra child at
   `level+1` from the tip, inheriting the tip's orientation and radius and the
   parent's `sectionCount`/`segmentCount` (so parent and child mesh at the same
   ring density and the junction stays sealed). At max level it records a leaf
   instead.
5. If `level == levels` → `generateLeaves(sections)`;
   else → `generateChildBranches(children[level], level+1, sections)`.

### 1.4 Child branches — stratified sampling

This is the part worth stealing for any "N things around/along a parent"
problem. For `count` children:

```
radialOffset = rand()                       // global rotation of the whole set
heightStep   = (1 - start[level]) / count
angleSlots   = fisherYatesShuffle([0..count-1])   // uses the same RNG
for i in 0..count-1:
    t = start[level] + (i + rand()) * heightStep            // 1 draw: stratified height
    ...
    jitter = rand(-0.5, 0.5)                                // 1 draw: stratified angle
    phi = 2*PI * (radialOffset + (angleSlots[i] + jitter) / count)
```

So children are evenly spread in height and around the parent (each owns a
`1/count` slot, jittered inside it) but never look periodic. The **slot
permutation** decorrelates height slot from angle slot — without it, evergreens
(where child length depends on height) spiral their longest branches to one
side.

Placement is then interpolated from the parent's rings:
`sectionIndex = floor(t * (n-1))`, `alpha` = normalised distance to the next
ring, then lerp origin, lerp radius (`× radius[level]`), slerp orientation
(quirk Q2), and finally

```
qChild = qParent * quatAxis(Y, phi) * quatAxis(X, angle[level] in radians)
```

Evergreen children additionally scale their length by `(1 - t)` (short branches
at the bottom, long at the top → conical crown).

### 1.5 Leaves

`generateLeaves` is the same stratified scheme over `leaves.count` /
`leaves.start` / `leaves.angle`, emitting a placement per hit. Each recorded
leaf samples its size here (`size * (1 + rand(±sizeVariance))`) so meshing
stays RNG-free. Deciduous trees also get one tip leaf, recorded **before** the
canopy loop — order matters for the RNG stream.

### 1.6 Meshing — branches (tubes)

Per skeleton branch, an open cylinder (no end caps):

* `segments = max(3, round(segmentCount * segmentFactor))`;
* rings sampled every `sectionStride`, always keeping first and last so
  endpoints don't move across LODs;
* ring vertex `= (cos θ, 0, sin θ) * radius`, rotated by the section
  orientation, translated by the section origin; normal is the same unit
  direction without the radius;
* `wrapsX = max(1, round(baseRadius * bark.textureScale.x))` bark wraps, held
  constant along the branch so tapering doesn't shear the texture;
* the ring's first vertex is **duplicated** as a UV seam (`u = wrapsX` ≡ `u = 0`
  since `wrapsX` is an integer), so the ring stride is `segments + 1`;
* `uv.y` alternates 0/1 per *sampled* ring (not per source section) so ring
  skipping keeps the tiling pattern;
* indices per quad: `(v1, v3, v2, v2, v3, v4)` with `N = segments + 1`.

### 1.7 Meshing — leaves (cards)

One quad per leaf, `W = L = size * leafScale`, corners
`(-W/2, L, 0), (-W/2, 0, 0), (W/2, 0, 0), (W/2, L, 0)` in local +XY with normal
+Z, then optional Y-rotation, the leaf orientation, then the origin.
`billboard == double` emits a second quad rotated 90° about Y (crossed cards).
`roundedNormals` blends the face normal with `(vertex - origin)` —
`normalize(n + (v - origin))` — which makes a canopy of flat cards shade like a
rounded volume while keeping the silhouette.

### 1.8 LOD (newer upstream addition)

`LODDetail { sectionStride, segmentFactor, leafStride, leafScale, billboard }`.
Defaults: LOD0 full, LOD1 @100 (`stride 3, seg 0.75, leafStride 2, leafScale
1.25`), LOD2 @250 (`stride 6, seg 0.4, leafStride 2, leafScale 1.3, single
billboard`). `leafScale` compensates thinned-out coverage (≈`1/sqrt(kept
fraction)`), deliberately under-compensated because full compensation reads as
"balloon leaves".

### 1.9 Not portable / not needed here

* Bark + leaf materials, `THREE.LOD`, GLTF export plumbing.
* The leaf wind shader (3D simplex noise + 3 sine harmonics weighted by
  `uv.y`). Our `azgaar_props` shaders already sway by normalised mesh height
  (`swayW = hN² * swayFactor`) in world space, replicated in the colour, shadow
  and depth passes — that beats per-mesh shader injection. Only port the
  simplex wind if a hero tree is ever drawn as a plain mesh.

---

## 2. Quirks found in upstream (decide: mirror or fix)

* **Q1 — dead divisor.** `tree.js:325` reads
  `this.options.type === 'Deciduous' ? levels - 1 : 1`. Options store the
  lowercase `'deciduous'`, so the comparison is never true and `sectionLength`
  is always `length / sectionCount`. The `/(levels-1)` branch is dead code (and
  would divide by `-1` for `levels == 0`). **Recommendation: mirror the
  effective behaviour (`length / sectionCount`), do not resurrect the divisor** —
  presets are tuned against what actually runs.
* **Q2 — reversed slerp.** `tree.js:511`/`:601` do `qB.slerp(qA, alpha)`, i.e.
  interpolate *from B toward A* while `alpha` measures A→B. Parent orientation
  is therefore slightly ahead of the sampled point. It is consistent and
  presets are tuned with it. **Recommendation: mirror exactly, with a comment**;
  fixing it changes every tree's silhouette.
* **Open tubes.** No end caps anywhere; junctions are sealed only because the
  child's first ring sits on the parent's surface. Fine for opaque bark, but
  thin twigs at low `segments` can show through.
* **16-bit indices.** `Uint16Array` caps a tree at 65535 verts — and the big
  presets get close (see §3). Our engine uses `u32` indices, so drop the limit.
* **Euler soup.** Orientations are stored as Eulers and mutated by adding to
  `.x`/`.z`, then round-tripped through quaternions every section, so the
  Euler↔quaternion convention must match Three.js bit for bit. Good news:
  Three.js `'XYZ'` order means the matrix is `Rx(x)·Ry(y)·Rz(z)` **and cglm's
  `glm_euler_xyz` builds exactly that matrix** — verified against three.js r167
  `Matrix4.makeRotationFromEuler` (`row0 = (cy·cz, −cy·sz, sy)`) and
  `cglm/euler.h`. `glm_euler_xyz_quat` (RH variant) matches
  `Quaternion.setFromEuler`, and `glm_euler_angles` matches
  `Euler.setFromRotationMatrix('XYZ')` (`y = asin(m13)`,
  `x = atan2(−m23, m33)`, `z = atan2(−m12, m11)`). So no custom math is needed —
  just a thin `Euler` wrapper struct. One divergence: three.js takes its gimbal
  branch at `|sin y| > 0.9999999`, cglm only at exactly `±1`; the formulas agree
  at exact gimbal, so the window is razor-thin but real. Branches that pitch
  near horizontal are the only ones at risk.

---

## 3. Cost — why LOD is mandatory for us

Measured vertex/triangle counts for the shipped presets at full detail
(computed from the option tables):

| preset | type | levels | branches | verts | tris |
|---|---|---|---|---|---|
| `aspen_medium` | deciduous | 2 | 56 | 7 168 | 6 440 |
| `oak_small` | deciduous | 3 | 81 | 8 656 | 5 354 |
| `bush_1` | deciduous | 3 | 137 | 16 283 | 13 744 |
| `ash_medium` | deciduous | 3 | 209 | 27 033 | 17 696 |
| `oak_large` | deciduous | 3 | 311 | 27 941 | 19 044 |
| `pine_large` | evergreen | 1 | 101 | 22 217 | 19 392 |

Our current placeholder `buildDeciduous()` is a 6-gon trunk + an 8×6 sphere
canopy (~120 verts) and it is **instanced** thousands of times through
`azgaar_props`. So: hero trees can take LOD0; world trees must take the
LOD2-style detail (or a custom `detail` with `leafStride 4`, `segmentFactor
0.3`), and the leaf cards must stay cheap because they are alpha-tested.

---

## 4. Proposed port shape

Keep it a pure generator: no ECS, no Vulkan, no allocation surprises — a
function from (options, seed, detail) to two vertex/index buffers. That keeps it
testable offline and usable from both the game and a baker tool.

```
c-engine/procedural/tree/TreeGen.h        // public API + options + presets
c-engine/procedural/tree/TreeGen.cpp      // skeleton + meshing (port of tree.js)
c-engine/procedural/tree/TreeEuler.h      // quat<->Euler XYZ matching three.js
c-engine/procedural/tree/TreePresets.cpp  // presets/*.json -> static tables (or load at runtime)
```

API sketch:

```cpp
namespace engine::tree {
struct MeshOut {                 // flat, interleaved later by the caller
    std::vector<float> positions;   // 3 per vert
    std::vector<float> normals;     // 3 per vert
    std::vector<float> uvs;         // 2 per vert
    std::vector<uint32_t> indices;
    utils::Aabb aabb;
};
struct Detail { int sectionStride = 1; float segmentFactor = 1.0f;
                int leafStride = 1; float leafScale = 1.0f; bool doubleBillboard = true; };
void generate(const Options&, uint32_t seed, const Detail&, MeshOut& branches, MeshOut& leaves);
}
```

Implementation notes for the port:

* Use cglm `vec3`/`quat` + `glm_*` (project convention: fixed arrays, non-const
  params, `static vec3` axis constants).
  `glm_euler_xyz_quat` / `glm_euler_angles` are the parity-correct conversions
  (§2, last bullet); `glm_euler()` is an alias of `glm_euler_xyz()`, so any of
  the other `glm_euler_*` orders would silently produce different trees.
* Keep the growth queue as `std::deque<Branch>` (`shift()` == `pop_front`) so the
  RNG stream matches; reserve the ring/leaf vectors from a cheap pre-pass count
  (the §3 formula) instead of growing JS-style dynamic arrays.
* Mirror the RNG call order **exactly**, including `shuffledIndices` before the
  child loop and the tip leaf before the leaf loop. Add a debug dump (OBJ) and
  compare against a Three.js reference render for 2–3 seeds — that is the only
  real parity test.
* Determinism contract: `heightAt`-style purity applies here too — a tile's
  trees must regenerate bit-identically, so the generator must depend only on
  (options, seed, detail). No `rand()`, no frame state. The existing scatter
  already relies on this (`AzgaarProps.h` header comment).

Game-side integration (later step, once the generator is parity-tested):

* `c-game/game/azgaar/AzgaarProps.cpp`: replace `buildDeciduous()` /
  `buildConifer()` bodies with generated trees, emitting through the existing
  `MeshBuilder` / `mbAddVert` (`PropsVertex`, 72 B). Trunk verts get
  `kTrunkColor` (bark must not take the biome tint), leaf verts stay white =
  tintable and carry the leaf `texId`.
* Bake `N` variants per species (`seed = f(species, variant)`) to exploit the
  existing per-`(species, variant)` metadata, and use the near/far species pair
  (`AZGAAR_PROP_DECIDUOUS` / `..._FAR`) as the LOD pair, driven by `detail`.
* Watch the merged species buffer caps (`mbInit(vertCap, idxCap)`) — 4 variants
  × 2 LODs of generated trees is a different order of magnitude from today's
  placeholders; budget it up front.
* Species presets: `deciduous` → oak/ash/aspen presets, `conifer` → the
  `evergreen` pine presets, `shrub` → the bush presets.

---

## 5. Decisions taken

1. **Q1/Q2 mirrored, not fixed** — presets port 1:1 (see the `P3`/`P4` parity
   notes at the top of `TreeGen.cpp`).
2. **Generator lives in `c-engine/procedural/tree`** — pure, no ECS/Vulkan, so a
   baker tool can use it later.
3. **Generated at boot** (`azgaarPropsInit` → `buildAllMeshes`), not baked
   offline: 16 trees cost ~9 ms at `-O2` (0.2–1 ms each), and the mesh build
   already runs there. The build runs twice (again when the authored deciduous
   scene finishes loading), so budget ~2× that in a Debug build.
4. **Presets are static C++ tables** (`presetOptions()`), copied from the
   upstream JSON. No runtime JSON dependency; add a preset by copying its JSON
   numbers into the table.

## 6. Verification

Parity harness: the upstream `src/lib` was run under Node (three.js r167) and
its raw vertex buffers compared against the C++ output for four presets
(`oak_medium`, `ash_small`, `pine_large`, `bush_2`), covering deciduous,
evergreen (including the P5 NaN path) and a 2-level bush:

* branch counts, leaf-placement counts, vertex counts and triangle counts:
  **identical**;
* index buffers: **0 mismatches**;
* positions: max |Δ| 2e-5 (a few float ULPs at ~100-unit coordinates), normals
  max |Δ| 7e-6, UVs exact.

`estimateSize()` matches the real output exactly for all 12 ported presets, so
the builder caps are computed, not guessed (`propsMeshCaps`).

Per-variant cost as reported by the merged variant dump (`idxCnt / 3`):

| species | preset / detail | tris per variant |
|---|---|---|
| `conifer` | `pine_medium`, near | 4 460 |
| `conifer_far` | `pine_medium`, far | 2 232 |
| `deciduous` | `oak_medium`, near | 4 826 |
| `deciduous_far` | `oak_medium`, far | 2 560 |
| `dead_tree` | `oak_medium`, leafless | 1 510 |
| `shrub` | `bush_2` | 676 |

In-engine: `ENGINE_AZGAAR_PROPS_DUMP=1` dumps the generated species to
`/tmp2/props_<species>.obj`; a `play hidden` screenshot shows branching trunks,
canopy cards taking the biome tint, brown untinted trunks, and correct shadows.

Note when re-packing by hand: `scripts/data.sh` derives `BIN_DIR` from
`realpath build` relative to the CWD, so running it from `c-game` without
`BIN_DIR` set writes a stray `c-game/build/data/pak_1.pak` instead of
`build/c-game/data/pak_1.pak`. `build.sh` exports `BIN_DIR="$BUILD_DIR/c-game"`;
match that (and clear `${SCRIPTS_TMP}/pak_1`, the content-md5 cache, when files
are added).

## 7. Still open

* ~~**Leaf cards are back-face culled.**~~ **Fixed** — the props pipelines set
  `noCull` (`VulkanAzgaarPropsPass.cpp`), and `azgaar_props.frag` flips the
  stored normal on back faces so they shade correctly. Tintable tree leaf
  cards (species 1–5, 8, 27/28) now light with the authored unflipped
  sky-facing normal on both faces, matching the impostor bake
  (`azgaar_impostor_bake.frag`); non-tintable bark keeps the outward flip.
  This is the lever that made canopies read dark from below: the near mesh
  and the card tier now agree on leaf normals. The canopy sun gain was
  retuned 2.1 → 1.4 and ambient tint blue 0.62 → 0.35 to keep the tuned look
  after the extra back-face sun.
* **Species coverage.** `acacia`, `palm`, `cactus` are still hand-written
  placeholders. The generator can drive any of them — add a `TreeSpeciesSpec`
  and list the species in `propsTreeSpec()`.
* **Deciduous density is gated by a stale canopy radius.**
  `kCanopyFactor[AZGAAR_PROP_DECIDUOUS] = 0.80` came from the old blob
  placeholder; the generated oak crown measures 0.33 × height (from the variant
  dump's `bmax.x`), so the overlap gate spaces deciduous ~13 m apart where the
  geometry would allow ~5 m. Lowering it would thicken deciduous stands (and
  cost more instances) — left alone deliberately, since it changes world
  density rather than the tree.
* **Card textures.** Generated deciduous / shrub leaves and the deciduous &
  dead-tree trunks are textured (`images/tree-textures/`): two alpha-masked
  Gleditsia leaf sprigs and one seed-pod sprite (all extracted from the authored
  `deciduous.dat` GLB, padded to the card's 1:2 aspect) and its bark.
  `TreeSpeciesSpec.leafTex` / `.barkTex` / `.podTex` pick them; the leaf index
  rotates through the variants so neighbouring trees differ. Conifers still use
  flat cards — a needle sprite would be the next asset.
* **Bark UV banding.** `meshBranch` alternates V between 0 and 1 on successive
  rings (upstream's scheme), so the bark texture repeats every two rings and
  shows faint horizontal bands on the trunk. Fixing it means accumulating arc
  length into V, which changes the UVs the parity harness compares against
  upstream — positions/normals/counts stay identical, but the UV-exact claim
  would have to be relaxed.
* **No wind shader** for generated leaves (upstream's simplex-noise sway). The
  props pass sways the whole tree by normalised height instead, so trunks sway
  as much as the canopy.

---

## 8. Why the generated trees did not look like `deciduous.dat` (and the fix)

The generated deciduous species read as a handful of giant fern fronds where the
authored model read as a fine, dense, green/rust canopy. The cause was **not** a
porting bug — the generator is bit-faithful to upstream (§6). It was that the
shipped `oak_medium` leaf parameters and the authored asset disagree by roughly
an order of magnitude, and nothing in the port compared them.

Measured directly out of `deciduous.dat` (zstd-compressed GLB; decode its
`EXT_meshopt_compression` bufferViews, then walk the primitives — the leaf
primitives are the ones whose material is `alphaMode: BLEND`):

| quantity | `deciduous.dat` (near) | generated, before | generated, after |
|---|---|---|---|
| leaf card height / tree height | **0.0198** | 0.0445 | 0.0207 |
| leaf card width / tree height | 0.0057 | 0.0223 | 0.0104 |
| leaf cards per tree (LOD0) | ~4.3k sprigs + ~14.6k pods | 1.8k | 11.5k |
| canopy card area / height² | 2.16 | 1.76 | 2.47 |

So the total card *area* was already about right — the problem was **size vs
count**: the reference spends the same area on cards that are 2.2× shorter and
2.7× narrower, and 6–10× more numerous. Same area, completely different read.

Three further findings from the same measurement pass:

* **The reference canopy's colour variation is a second card layer.** Its
  largest variant carries ~14.6k *seed-pod* cards (`beans color` texture, brown)
  against ~4.3k green sprig cards. That is the rust/brown mottling in the old
  screenshots. A single green card layer can never reproduce it, which is why
  `podTex` / `podEvery` now re-point 1 in 3 leaf cards at a pod sprite — free,
  since it reuses cards that already exist.
* **The engine ignores `KHR_texture_transform`.** Every leaf material in the
  authored GLB has a texture transform (e.g. `scale [1.02, 3.39]`,
  `offset [-0.015, -2.32]`), i.e. the card was authored to show the sprig
  texture tiled ~3.4× vertically. `SceneParser` never applies it, so the old
  render showed the full texture stretched once across the card — which is what
  produced the reference's *narrow, vertically stretched* leaflets. Any future
  texture-transform support would change how authored props look, so it is worth
  knowing this is load-bearing before adding it.
* **The far LOD had the LOD strategy backwards.** Upstream's `deciduous_far.dat`
  keeps card *size* identical to the near LOD and drops *count* ~10×. Our far
  spec did the opposite (`leafScale 1.9`, `leafStride 4`) — bigger, fewer cards,
  which is what made distant crowns read as blobs. `leafScale` is the wrong knob
  for sizing a species (it means "compensate for LOD thinning"), so
  `TreeSpeciesSpec` now carries explicit `leafCount` / `leafSize` overrides.

**Where the numbers live:** `kDeciduousSpec` / `kDeciduousFarSpec` in
`AzgaarProps.cpp`. `leafCount` and `leafSize` must stay identical across a
near/far pair — they feed the generator's RNG stream, so a mismatch makes
variant `v` cross-fade into a *different tree*.

**Cost** (exact, from `ENGINE_AZGAAR_PROPS_DUMP=1`):

| species | before | after |
|---|---|---|
| `deciduous` (near) | 4 826 tris | 24 238 tris |
| `deciduous_far` | 2 560 tris | 4 100 tris |

In the parked test scene that measured **GPU 8.4–8.7 ms vs 6.3 ms** before (still
60 fps). The near LOD only renders inside `PROPS_LOD_SWITCH` (100 m), so the
near-LOD cost is bounded by the trees within that radius; the far-LOD saving
lands in scenes with a lot of distant crown. `detail.leafStride` on
`kDeciduousSpecs[]` is the single dial back to ~12.8k tris (measured 6.4 ms) if a
dense forest ever needs it.

**Reproducing the measurements.** The `.dat` files are zstd-compressed GLBs:
`zstd -d deciduous.dat`. All mesh data lives in a second, meshopt-compressed
buffer — decode it with `meshopt_decodeVertexBuffer` / `meshopt_decodeIndexBuffer`
plus the `OCTAHEDRAL` / `EXPONENTIAL` filters (mirroring
`SceneParser.cpp:decompressMeshopt`). Attribute types to watch for: POSITION is
`float32`, NORMAL is *normalized* `int16×3`, TEXCOORD_0 is *normalized*
`uint16×2`, TANGENT is *normalized* `int8×4`.

### 8.1 Shape and colour diversity (the "all the trees look the same" follow-up)

Fixing leaf size left the canopy uniform, because the old asset's diversity came
from two places the port had flattened:

**Shape — seeds are not variants.** Four seeds of one preset are nearly the same
tree: the preset fixes `levels` / `children`, so branch count is *identical* and
only the gnarl wiggles. Measured on the shipped oak set:

| | tree height | crown/height | branches |
|---|---|---|---|
| 4 seeds of `oak_medium` | 68.2–70.2 (3%) | 0.632–0.682 (8%) | 183, 183, 183, 183 |
| 6 authored `deciduous.dat` models | 89.7–240.7 | **0.480–0.815** | n/a (hand-modelled) |

So `kDeciduousSpecs[]` / `kDeciduousFarSpecs[]` are now **one preset per
variant** (`oak_medium`, `oak_large`, `oak_small`, `aspen_medium`), spanning
crown/height 0.419–0.734 and 56–311 branches. Presets differ hugely in
last-level branch count, and leaves are placed *per last-level branch*, so
`leafCount` is solved per preset (40 / 23 / 93 / 127) to land every variant at
~5.7k leaf cards — otherwise the oaks would be 4x denser than the aspen. Per
variant that is 23.6k–26.7k tris near / 3.5k–5.6k far, i.e. budget-neutral
against the single-preset set.

**Colour — the biome is only half the story.** Per-instance tint is *not* the
problem: `propsVegetationColor` already gives trees ±25% brightness, ±18% red,
±10% green, ±25% blue plus ±22% world-anchored patch noise. The Azgaar biome
colour legitimately sets one base hue per biome — that part is by design.
What was missing is *per-variant* material mix. The authored models differed by
which alpha layers they carried (one variant leaf+flowers, another leaf+beans),
so variant-to-variant colour differed strongly. Sampling canopies off the
screenshots shows the consequence:

| | mean canopy RGB | cast |
|---|---|---|
| `deciduous.dat` | (99,109,85) (112,114,98) (105,107,84) | warm green, **R > B by ~15–20** |
| generated, single mix | (69,98,71) (46,71,46) (54,78,58) | cool green, **R ≈ B** |

The brown pod layer is what pulls R up and B down. `podEvery` is therefore set
per variant (2 / 3 / 4 / 5), so a stand mixes leaf-dominant and pod-dominant
trees the way the authored set did. If more hue range is ever wanted, the
authored GLB also carries a `flowers` texture that is currently unused.



---

## 9. Matching the eztree.dev look (leaf parity pass)

The port was bit-faithful to the generator (§6) but the canopies still read as
sparse, dark, cool-green combs next to the website.  Measured against the
reference screenshot (parked tree, biome 8 *Temperate rainforest* `#409c43`),
canopy pixels: mean `(65,99,44)`, std `35.1`, R−B `+21`, median `(56,88,36)` —
against the reference's `(101,134,53)`, `45.6`, `+48`, `(101,137,47)`.

Five separate causes, all fixed:

**1. Leaf textures had the wrong aspect (the shape bug).**  The generator's leaf
card is **square** — `tree.js` uses `W = L = leafSize`, and `meshLeafQuad` uses
`w = size*0.5` as a *half*-width, so total width = size = height.  Verified on
the dump: 11 487 cards, edge ratio 1.0000.  But `leaf-a/b.png` were 512×1024
(1:2) and UVs run 0..1 on both axes, so every leaflet was **stretched 2×
horizontally**.  Upstream's four leaf textures are all 1024×1024 and
`getLeafMap()` applies no repeat/offset/rotation (the only texture transform in
the library is bark's `repeat.y = 1/scale.y`), i.e. upstream maps its art onto
the card undistorted.  The old comment `leafSize; // card height … (width = size
/ 2)` was simply wrong, and §0's "padded to the card's 1:2 aspect" repeated the
same mistake — that is what led the art astray.

Fix: use the upstream textures directly (`leaf-ash.png`, `leaf-oak.png`, MIT,
same repo as the generator; credits line broadened to say "and leaf textures").
`pod-a.png` padded to 1:1.

**2. Sprig content.**  `ash.png` covers 15.7% of its card with ~21–43 small
roundish leaflets (5.6% × 6.6% of the card, aspect 0.85); the old Gleditsia
sprig covered 41.3% with ~20 large ones (27.3% × 9.3% stretched, aspect 2.94).
So the canopy read as scattered combs instead of a leafy mass.  Same asset swap
fixes this.

**3. Leaf size.**  Upstream Ash Medium uses leaf size 2.67 on a ~81-unit tree =
**0.033 × tree height**.  §8 had retargeted leafSize to the *authored*
`deciduous.dat` ratio (0.0198) — the wrong reference for this goal.  leafSize
1.45 → **2.30** gives 0.0323 on our oak_medium crown.  Costs no extra leaf area:
1.6² × (0.157/0.413) ≈ 1.0.

**4. Biome tint crushed albedo.**  `azgaar_props.frag` multiplies the leaf
texture by the per-instance colour, and `propsVegetationColor` feeds it the raw
FMG biome colour — a map-icon green like `#409c43` = (0.25, 0.61, 0.26), which
cuts red to a quarter.  Upstream's leaf tint is `0xFFFFFF` (ash_medium
`leaves.tint`).  `propsCanopyTintToTexture()` now normalises the tint to its
strongest channel and then blends 0.35 of the way back to white, so the biome
still sets a hue but not the value.  Only applied to species with a leaf
*texture* (`spec->leafTex >= 0`); flat-card species take the tint as albedo and
must keep it raw.

**5. Lighting grade.**  Three world-wide choices under-light the crown relative
to the reference viewer (sun intensity 5, warm `0xffe5b0`, white ambient 0.4,
exposure 2, Neutral tonemap):
* `LightSystem` stores the sun as `(colour / |colour|) × min(|colour|, 5)`, so
  for this IBL it divides by the norm (9.78) instead of the strongest channel
  (5.85) — the sun lands at ~2.85 where upstream's is ~5.0;
* the extracted sun is neutral-to-cool (~0.57, 0.57, 0.60) vs upstream's warm
  0xffe5b0;
* the CSM resolves the cards against each other, so the crown self-shadows to
  black (upstream's 512px map cannot resolve them at all).

All three are global grade decisions, so they are compensated **in the props
shader, for canopy species only** (`isCanopy` = 1–6 + 10; grass 0, reed 9,
flower 12 and the solid props keep the scene's lighting exactly): sun gain 2.1,
sun tint (1, 0.90, 0.70), shadow lift 0.6, ambient tint (1, 0.95, 0.62).  Named
constants at the top of the block.  After tintable leaf cards were switched to
two-sided unflipped normals (see §7), the sun gain is 1.4 and the ambient tint
is (1, 0.95, 0.35), which keeps the canopy mean near the reference (2026-12-28).

**Seed pods off.**  `podEvery` 2–5 meant 20–50% of canopy cards rendered a brown
pod sprite; the reference canopy is ~4% brown.  `podTex` is now −1 for the
deciduous species (the knob is documented in place if the authored look is ever
wanted back).

**Cost.**  Bigger cards cost alpha-tested overdraw: GPU **9.11 → 12.66 ms** at
`detail.leafStride 1`.  `leafStride 2` (now the shipped near-LOD value) halves
the cards, costs **11.55 ms**, and measures *closer* to the reference (fewer
cards self-shadow less): canopy mean `(94,121,60)`, std `43.4`, median
`(88,111,51)` vs the reference's `(101,134,53)`, `45.6`, `(101,137,47)`.

**Not copied from upstream.**  Upstream's leaf material is a plain
`MeshStandardMaterial` (roughness 1, metalness 0, DoubleSide, alphaTest, no SSS),
so the website's "glowing" leaves are bright warm sun + exposure 2 seen from
*below* against the sky — not translucency.  No transmission term was added; if
canopies are ever viewed from underneath a lot, that is the next lever.

**Ruled out along the way:** two-sided sun lighting for tree species (§7's
suspicion) moves the canopy only +3/255 because `roundedNormals` already spreads
the card normals; the props shadow pass already alpha-tests correctly.

---

## 10. Bare twigs at the branch tips (species switch to ash)

After §9 the canopies read as leafy, but bare sticks still jutted out of the
branch tips.  Two hypotheses were tested and one eliminated:

* **Leaf cards seen edge-on.**  Plausible — the crossed billboard collapses to a
  1-px sliver showing only the texture's dark veins.  Rejected: a screen-size
  fade (`fwidth(cutUV)`, gated on `isCanopy && tintable`) caught almost nothing,
  and marking the caught fragments red showed them to be ordinary leaf faces, not
  the sticks.  The fade was removed again.
* **Bark branch tubes.**  Confirmed.  `bark.clear()` in `buildGeneratedTree`
  makes the sticks vanish with the trunk; `leaf.clear()` leaves them untouched.
  They are grey-brown, tapered and straight in close-up — branch geometry.

**The port is not at fault.**  `presetOptions(Preset::OakMedium)` matches upstream
`oak_medium.json` field for field, so the generator is faithful.  The sticks are a
*preset choice*: the oak and aspen presets have `leaves.start` 0.12–0.16 and long,
thin last-level branches (oak `length[3]` 7.16), so the branch ends run past the
leaf cards.  Measured on the mesh dumps, crown bark sitting more than 4% of tree
height from any leaf card reaches 4.5% of crown verts on `OakSmall` and 2.9% on
`AspenMedium` (max 9% of tree height) — long bare runs.

**Fix: use the ash presets.**  `ash_*.json` sets `leaves.start` to 0 with shorter,
thicker twigs, so leaves run the full branch length and nothing pokes out.  The
four deciduous variants are now `AshMedium` / `AshLarge` / `AshSmall` /
`AspenMedium` — the first three being the family the ez-tree.dev screenshot uses.
Bare runs in the crown drop to 0.1–0.8% of crown verts (max 5.9%).

`leafSize` is no longer overridden at all: it stays at each preset's own value, so
the card/branch proportions are exactly upstream's.

**Coverage raised, not lowered.**  Upstream's default `leafCount` (ash medium 16)
is tuned for a viewer seen from *inside* the crown; from a game camera the same
crown is see-through.  leafCount is therefore 32 / 24 / 56 / 28 (near and far
identical, per the RNG-stream rule in §8).  GPU 9.57 ms at the re-parked camera.

**Result** (parked tree, whole crown in frame): canopy mean `(90,116,61)`, std
`41.8`, R−B `+29.0` against the reference's `(101,134,53)`, `45.6`, `+47.7`.  The
remaining gap is the same warm-sun/backlit difference documented in §9, not
coverage.  No sticks.

---

## 11. The sticks were leaf cards after all (leaf UVs were mirrored)

§10's "no sticks" was wrong: the spikes came straight back once the camera got
close, and they were still the crown's most obvious defect next to eztree.dev.
§10's own `bark.clear()` test was misleading — clearing the bark also removes the
branches the cards hang from, so the crown (and with it the spikes) disappears
regardless of which mesh is at fault.

**Root cause: the leaf card UVs are vertically mirrored in this engine.**
`tree.js:719` emits `uvs = (0,1) (0,0) (1,0) (1,1)` and depends on three.js
`Texture.flipY = true` (the default), which uploads the image upside down so
`v = 0` lands on the image's **bottom** row.  This engine uploads stb/KTX data
unflipped, so `v = 0` is the image's **top** row — the same rule
`buildGrassCard()` in `AzgaarProps.cpp` documents.  Copying upstream's literals
verbatim therefore mirrored every leaf card about its horizontal axis.

`leaf-ash.png` is a pinnate sprig: a dark rachis runs the full height of the card
with the leaflets branching off it, and the stem base sits at the image bottom.
Mirrored, the stem base landed at the card's **tip** and the leaflets bunched at
the card's **origin** (the branch).  So the visible result was exactly what the
screenshots show: leaflets glued to the branch, and a bare dark rachis sticking
out past them.  §10's rejected hypothesis ("leaf cards seen edge-on … showing
only the texture's dark veins") was in fact the mechanism — the veins were just
pointing the wrong way, so they read as twigs.

**Fix** (`meshLeafQuad` in `TreeGen.cpp`): emit `(0,0) (0,1) (1,1) (1,0)`.
Geometry, RNG stream and silhouette are untouched — only the V of the four card
corners — so no preset, seed or LOD pairing changes.  This is host plumbing, not
generator logic: the port's *positions* still match `tree.js` field for field.

**Result** (parked tree, same camera): the spikes are gone and the crown reads as
pinnate fronds growing outward from the twigs, which is the eztree.dev look.

**Follow-up, not done here:** the leaf sprite is chosen by rotating
`spec.leafTex + variant` over the two shipped textures, so `AshLarge` renders with
the oak sprig and `AspenMedium` with the oak sprig too.  Upstream picks the sprite
by preset (`leaves.type`: ash / oak / aspen / pine) and ships all four at
`https://eztree.dev/textures/leaves/<type>.png` (MIT).  Making the sprite follow
the preset needs `aspen.png` added to `c-game/data/pak_1/images/tree-textures/`.

---

## 12. Leaf budget cut for frame time (stride 3/6 → 5/10)

Trees were the frame's largest single pass.  Measured on the parked camera
(savanna: 2 near-LOD trees at ~25 m, several dozen far-LOD trees at 60–200 m),
avg of 600 frames via `ENGINE_LOG_PASS_GPU=1`:

| near / far `leafStride` | `azgaar_props` | `depth` | `shadow` | frame total | fps |
|---|---|---|---|---|---|
| 3 / 6 (was shipped) | 1.67 ms | 0.74 | 0.28 | 6.75 ms | 147 |
| 4 / 8 | 1.30 ms | 0.64 | 0.24 | 6.26 ms | 159 |
| **5 / 10 (now shipped)** | **1.12 ms** | 0.59 | 0.22 | **5.97 ms** | **165** |
| 6 / 12 | 1.00 ms | 0.56 | 0.21 | 5.85 ms | 166 |
| 7 / 13 | 0.94 ms | 0.54 | 0.20 | 5.73 ms | 173 |
| 9 / 17 | 0.81 ms | 0.50 | 0.19 | 5.60 ms | 178 |

Leaf cards are the whole cost: they are alpha-tested discards in **three** passes
(colour, depth/velocity prepass, CSM shadow), so cutting them moves `depth` and
`shadow` too, not just `azgaar_props`.  `leafScale` is deliberately untouched —
coverage is `cards × leafScale²`, so scaling cards up to "compensate" buys back
exactly the fragment cost that thinning removed.

**Why 5 / 10 rather than one stride for both LODs:** the two tiers are judged
differently.  The near LOD only renders inside `PROPS_LOD_SWITCH` (55 m), where the
crown is large on screen and inspectable, so it keeps the denser value; the far LOD
runs out to `kCullDist` (800 m), where a crown is a few dozen pixels and the extra
cards are almost pure overdraw.  Cropped screenshots across that table (taken by
driving `ENGINE_TREE_LEAF_DENSITY`, which divides both strides) show the silhouette
holding essentially unchanged from 3/6 through 5/10, still acceptable at 6/12, and
reading see-through with the twigs clearly visible against the sky by 9/17.  The
rows below 5/10 buy 1–13 more fps in this open scene for thinner crowns, so the cut
stops at 5/10.

Against upstream that is ~20% of the near card count and ~17% of the far one; the
crown is still thinnest in the far tier, where it matters least.  The saving scales
with tree count, so a closed forest gains much more than this open scene shows.

**Not touched (same lever, unverified here):** `kConiferSpec` /
`kConiferFarSpec` (`leafStride 4` both tiers) and `kShrubSpec` (`5`).  Conifers are
cheaper per tree than the deciduous near LOD (~1.2k cards vs ~2.1k) but their far
LOD carries `leafScale 1.9`, i.e. 3.6× the card area of the deciduous far LOD, so a
taiga scene is where that would bite.  No conifers are in the parked view, so they
were left alone rather than tuned blind — park the player in a conifer biome and
the same two numbers are the dial.
