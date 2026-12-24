# ProcThreeTree vegetation

ProcThreeTree is used in two ways:

1. **Baked GLB art**: selected recipes are exported to
   `c-game/data/pak_1/models/props/treegen/` and imported by `AzgaarProps`.
2. **In-engine generation**: the complete ProcThreeTree JavaScript generator is
   bundled into `c-engine/data/pak_0_engine/proctree/runtime.js` and executed by
   QuickJS inside the game process. A background pthread builds additional
   variants without blocking the first playable frame.

## Bake the selected GLBs

Requirements: Node.js 22+, Chromium with WebGL2, and a ProcThreeTree v2.24.0
checkout. Install dependencies in that checkout:

```bash
cd /path/to/ProcThreeTree
npm ci
```

From this repository's root:

```bash
node tools/treegen-export/export.mjs \
  /path/to/ProcThreeTree \
  c-game/data/pak_1/models/props/treegen
```

Set `CHROME` if Chromium is not at `/usr/bin/chromium`. Use `--only <group>` to
rebuild one group. The exporter embeds base-colour PNGs only; the current props
shader does not sample normal or ORM maps.

## Build the in-engine runtime bundle

```bash
node tools/treegen-export/build-runtime.mjs \
  /path/to/ProcThreeTree \
  c-engine/data/pak_0_engine/proctree/runtime.js
```

`./scripts/build.sh` also builds QuickJS from
`/home/enes/Projects/c/cpp-thirdparty/quickjs` and packs the runtime bundle.

## Runtime controls

- `ENGINE_PROCTREE_VARIANTS`: active pool size per tree/shrub species, from
  1 to 32. Default: 8 (the 4 baked GLB variants plus 4 background-generated
  ones). The single-LOD plants (acacia, palm, cactus, dead tree, flower, rock)
  keep their 4 baked variants and are not regenerated at runtime.
- `ENGINE_PROCTREE_SEED`: fixed seed for reproducible tests. If unset, a new
  random seed is chosen on every game load. The seed stays fixed for the whole
  load, so tile regeneration is deterministic within that load.
- `ENGINE_PROCTREE_ASYNC=0`: generate the pool synchronously instead of using
  the background pthread.
- `ENGINE_PROCTREE_DISABLE_RUNTIME=1`: use only baked GLBs and the ez-tree
  fallback generator.

`manifest.mjs` is the art-direction manifest. Keep its group keys and variant
counts in sync with `PropGlbGroup` and `kRuntimeSpecies` in `AzgaarProps.cpp`.

## Licenses

ProcThreeTree and its generated plants are MIT-licensed; see
`licenses/proc-three-tree.license.txt`. QuickJS is MIT-licensed; see
`licenses/quickjs.license.txt`. Imported source images, models, and fonts retain
their own licenses. ProcThreeTree's field-reference datasets are CC BY 4.0; see
`licenses/proc-three-tree-notice.txt`.
