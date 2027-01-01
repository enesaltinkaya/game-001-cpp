# AGENTS.md

scripts/run.sh runs clear under set -e and it fails when TERM env variable is unset
(TERM=dumb fails too, since `clear` refuses an ineffective terminal — use
`TERM=xterm` when launching from an agent shell).

- Temporary files go under `/tmp2`, never `/tmp`.

## Headless runs (no window, no sound)

The user works on this machine while coding agents run the game, so an agent
run must not pop a window over their screen or make noise. Pass the `hidden`
token (any position) to `run.sh` / `dev_run.sh` — it sets
`ENGINE_HIDDEN_WINDOW=1` (window created hidden) and `ENGINE_SOUND_DISABLED=1`
(no audio mixer at all):

```bash
./scripts/run.sh play hidden screenshot /tmp2/screenshot.jpg
./scripts/run.sh play hidden log 8000
```

Rendering and screenshots are unaffected by a hidden window, so this is the
default way to verify a change. Both vars are read once at boot; unset or `0`
means off. A hidden window has no input focus, so no stray key/mouse events
reach the run and the parked player/camera stays put. See
`docs/headless-run.md`.

## Screenshot capability

When a change affects rendering (shaders, passes, materials, lighting, etc.),
you can capture and inspect the final frame:

Read scripts/run.sh to learn how to take a screenshot. Use the `play` variant
to skip the main menu and capture gameplay directly, and `hidden` so the run
stays off the user's screen:

```bash
./scripts/run.sh play hidden screenshot /tmp2/screenshot.jpg
```

To capture frames without any in-world UI overlays (HUD, compass, zone,
camera/player debug GUIs), set `ENGINE_HIDE_GUI=1` before running — it is
inherited through `run.sh`:

```bash
ENGINE_HIDE_GUI=1 ./scripts/run.sh play hidden screenshot /tmp2/clean.jpg
```

USE scripts/build.sh to compile sources AND SHADERS.
If there is crash use gdb to find out where. You need ENGINE_DEBUG=1 when running the application via c-game executable.

**Do not run the game executable directly when testing.** Always use `./scripts/run.sh` (or its variants) to launch the game. The script sets up required environment variables, working directory, and asset paths that the bare executable does not configure on its own.

export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.json
export ENGINE_DEBUG=1
these are important if you want to debug and need to run c-game without run.sh.

### Parked player / camera

Where each `play` run starts comes from the saved transforms in
`build/c-game/data/db/db.db` (SQLite `transform` table: `player`, `camera`,
`flying_camera`; loaded via `transformDbLoad`, written back on exit). The
user parks the player next to the object under test so a screenshot run
frames exactly that object.

If the task requires for player location to change, inform the user, when the task is done restore its original location.

### File locations

Everything related to project is either here /home/enes/Projects/c/game-001-cpp or in thirdparty directory /home/enes/Projects/c/cpp-thirdparty.

Dont use "find / ..."

## RenderDoc (frame capture & inspection)

For any work involving RenderDoc, frame captures, or GPU debugging, read
`docs/renderdoc-capture.md` first. It documents the local v1.46-dev build,
the implicit-layer hooking setup (required because the engine uses volk),
the programmatic capture env vars, and the headless Python replay recipe.

Quick start (debug builds, Linux):

```bash
# Headless capture; .rdc lands in /tmp/RenderDoc/ (~1 GB each, clean up old ones)
ENGINE_RENDERDOC_CAPTURE=1 ENGINE_RENDERDOC_CAPTURE_DELAY_MS=6000 \
ENGINE_SKIP_MAIN_MENU=1 ENGINE_LOG_TIMEOUT=12000 \
./scripts/run.sh renderdoc

# Inspect:
qrenderdoc /tmp/RenderDoc/c-game_*.rdc          # GUI
PYTHONPATH=/home/enes/Apps/renderdoc/build/lib python3 <script>   # headless replay API
```

- `run.sh renderdoc` sets `LD_PRELOAD` **and** the implicit layer (`ENABLE_VULKAN_RENDERDOC_CAPTURE=1`) — both are required, since volk's dlopen/dlsym bypasses plain symbol interposition.
- The trigger delay must land in gameplay: a low value captures the asset-loading phase (0 draw calls).
- `renderdoc` cannot be combined with the `play` sub-arg (all sub-args test `$1`), hence the explicit `ENGINE_SKIP_MAIN_MENU` / `ENGINE_LOG_TIMEOUT` above.

## Project overview

- `game-001` is a C++23 game project built with CMake + Ninja.
- Main targets:
  - `c-utils`: shared utility library
  - `c-engine`: engine library built on top of `c-utils`
  - `c-game`: final executable
- Entry point: `c-game/main.cpp`

## Repository layout

- `CMakeLists.txt`: top-level build configuration
- `c-utils/`: utility modules, common headers, memory/platform/helpers
- `c-engine/`: engine systems, renderer, ECS, engine assets in `c-engine/data/`
- `c-game/`: game-specific code and assets in `c-game/data/`
- `scripts/`: build, run, packaging, shader, Blender export, and release scripts
- `docs/`: topic deep-dives (terrain format, navmesh, vegetation, FSR, RenderDoc, OIT bug) — read the relevant doc before working on that topic
- `plans/`: implementation plans / workstreams per subsystem (e.g. `proctree-port.md`, `proctree-catalog.md`)
- `tools/`: standalone offline builders (navmesh, terrain-chunker, vegetation, jolt-shape); built by scripts, not part of the game's CMake build
- `build/`: local generated build directory (do not edit manually)

## Build and run

### Debug build

- Configure/build: `./scripts/build.sh`
  - Besides compiling code, it runs the full asset pipeline: Blender exports,
    shader compilation, pak zips, offline tool builds (jolt-shape-builder,
    navmesh-builder) and the navmesh bake (`SKIP_NAVMESH=1` to skip the bake).
- Run: `./scripts/run.sh`
- Optional RenderDoc preload: `./scripts/run.sh renderdoc`
- Skip main menu (go straight to gameplay): `./scripts/run.sh play`
  - With screenshot: `./scripts/run.sh play screenshot /tmp/screenshot.jpg`
  - With log timeout: `./scripts/run.sh play log 10000`

The `play` variant sets `ENGINE_SKIP_MAIN_MENU=1`, which is useful for
automated testing since the game won't wait for main menu input.

### Release packaging

- Linux + Windows release: `./scripts/release.sh`
- Linux only: `./scripts/release.sh linux`
- Windows only: `./scripts/release.sh win`

## Toolchain assumptions

- Compiler: `clang++`
- Language standard: `C++23`
- Generator: `Ninja`
- Build flags are strict: `-Wall -Wextra -Wpedantic -pedantic-errors`
- External prebuilt dependencies are expected under:
  - `/home/enes/Projects/c/cpp-thirdparty`
- Vulkan SDK include paths are hardcoded for Linux/Windows in CMake.

## Important implementation notes

- Precompiled headers are used:
  - `c-utils/Utils.h`
  - `c-engine/pch.h` (wraps third-party C headers like Lua in `extern "C"` guards)
- Code is organized into per-module namespaces: `utils::`, `engine::`, `game::`.
- The codebase has been migrated to idiomatic modern C++ (STL containers, RAII,
  classes with access control, virtual-method `System` base class). Keep new
  code idiomatic; do not reintroduce C idioms (raw arrays, global singletons,
  macro-based containers).
- `c-engine` links publicly to `c-utils`.
- `c-game` links the engine plus a large set of prebuilt static third-party libraries.
- Asset packaging is part of the normal build workflow via scripts; building code alone may not be enough to run the game.

## Conventions for contributors and coding agents

- Read existing code before changing structure or conventions.
- Prefer small, focused changes over broad refactors.
- Do not edit generated content in `build/`.
- Keep CMake changes minimal and consistent with the current style.
- Preserve hardcoded toolchain/dependency paths unless the task explicitly asks to change them.
- When adding source files, use the `.cpp` extension (headers stay `.h`) and ensure they live under the appropriate module (`c-utils`, `c-engine`, or `c-game`).
- Be careful with shared headers because `Utils.h` and `pch.h` are precompiled and widely included.
- Avoid introducing compiler warnings; the project is configured to be warning-strict.

## Validation guidance

When making code changes, prefer validating with:

1. `./scripts/build.sh`
2. `./scripts/run.sh` if runtime verification is needed

### Saving Vulkan images to disk

- `vulkanScreenshot(path)` — saves the current swapchain image as JPG.
- `vulkanSaveImage(img, path)` — saves any `VulkanImage` (render targets, depth buffers, etc.) as JPG.
  - Float formats are auto-scaled to 0–255 per channel.
  - Integer formats get BGRA→RGBA swizzle for swapchain-like formats.

### Log analysis via timeout

For debugging crashes or investigating runtime issues, run the game with a
timeout so it automatically exits and produces a complete log file:

```bash
./scripts/run.sh log           # runs 5 seconds, then exits
./scripts/run.sh log 3000      # runs 3 seconds, then exits
./scripts/run.sh log && cat build/c-game/data/game.log
```

The engine checks `ENGINE_LOG_TIMEOUT` on startup and breaks from the main
loop after the specified duration (in ms). This follows the same env-var
pattern used for screenshots (`ENGINE_SCREENSHOT` / `ENGINE_LOG_TIMEOUT`).

**Important:** always use a timeout of at least `5000` ms when running with
the `play` variant (e.g. `./scripts/run.sh play log 5000`). The game needs
this time to finish loading assets after the main-menu skip. Exiting during
asset loading causes a crash.

## Terrain (heightmap streaming)

For any work involving terrain, heightmaps, or the Azgaar world, read
`docs/azgaar-terrain.md` (Azgaar `.map` format) first.

- The terrain surface is **not a mesh**: an implicit lattice enumerated in the
  vertex shader, lifted from a per-tile R32F height texture (512² per
  2048 m tile). The experimental full-mesh terrain pass was removed in the
  heightmap cutover.
- Engine side: `c-engine/ecs/system/heightmap/HeightmapTerrain.h` (streaming
  tile service around the camera; O(1) access via `heightmapTerrainGetActive()`)
  plus the render pass in `c-engine/renderer/vulkan/pass/heightmap_terrain/`.
- Game side: `c-game/game/azgaar/AzgaarHeightmapSource.h` implements the
  engine's `HeightmapSource` vtable over the parsed `.map` file (`AzgaarWorld`);
  the world loads through the `loadingAzgaar` game state.
- Physics: a Jolt heightfield collision body per tile is generated from the
  same heights, so the character controller walks exactly on the rendered
  surface.
- **Determinism contract:** tile data is never persisted to disk. Evicted
  tiles are regenerated bit-identically from the source, so `heightAt` must
  stay a pure function of (source, wx, wz).

## Vegetation / world population

Read `docs/vegetation-map.md` (painted UDIM placement textures) before touching
object placement. The CPU
side is `c-game/game/azgaar/AzgaarProps.h` (deterministic per-tile scatter
pushed to the domain-agnostic `azgaar_props` render pass); standalone helpers
live in `tools/` (`build-vegetation-builder.sh`, `build-terrain-chunker.sh`).

Tree, shrub, flower and rock variants are generated by the engine's C++ port of
ProcThreeTree (`c-engine/procedural/tree/`, pinned to upstream v2.24.0; see
`plans/proctree-port.md`). Every variant is generated up front during world load,
in parallel, before the scatter runs, and cached in `cache/trees/` next to the
executable (`utils::platform.cacheDirectory`, the general folder for generated
cache files). Cache file names carry `kTreeGeneratorVersion`, so bumping it
invalidates them.

Read `docs/tree-impostors.md` before touching distant-tree rendering. The
impostor card tier (`azgaar_props_impostor*`, `azgaar_impostor` bake/cache pass)
is an **extra** tier past the old tree mesh cap (`PROPS_IMPOSTOR_SWITCH` = 800 m):
the near/far/far2 mesh tiers below 800 m are unchanged, and cards fill the
extended 800..1600 m ring. Atlases are baked lazily for variants with instances
in the card band under a frame budget, compressed to BC7/BC5 KTX2 in
`cache/trees/impostors/`, and evicted LRU under `ENGINE_AZGAAR_IMPOSTOR_BUDGET_MB`
(default 64).

## Grass blades

Read `docs/grass-blades.md` before touching ground cover. Ground cover is
grown per blade by `c-engine/renderer/vulkan/pass/grass/VulkanGrassPass.*`
(compute-generated tufts, indirect draws, hooks inside the depth and scene
passes). Blade colour and density come from the terrain surface chain in
`c-engine/data/pak_0_engine/shaders/includes/terrain_surface.shader`, which is
shared with `heightmap_terrain.frag` — change that include and you change both
the ground and the grass. The crossed grass cards in `AzgaarProps.cpp` are
suppressed while the blade pass runs (`ENGINE_GRASS_CARDS` to override).

## Renderer gotchas

- OIT / AMD DCC: before touching the OIT reveal pass, `R8_UNORM` multiplicative
  blending, or renderpass fast-clears, read `docs/oit-amd-dcc.md` — AMD GPUs
  intermittently mis-decompress DCC tiles under exactly that combination
  (black-square flicker on transparent objects).

## FSR 3.1 (upscaling)

For any work involving FSR, upscaling, or the FidelityFX SDK, read
`docs/fsr3.1.md` first. It documents the static library build, source
patches, volk integration, and the C API usage.

The library source and build script live at:
`/home/enes/Projects/c/cpp-thirdparty/fsr3.1/`

## Camera

Key files:

- `c-engine/ecs/system/camera/CameraComponent.h` — `Camera` component and `CameraUbo` (view/projection matrices, jitter, exposure, frustum planes).
- `c-engine/ecs/system/camera/CameraSystem.h/.cpp` — ECS system that updates the active camera each frame (`cameraGetEntity()` returns the current camera entity).
- `c-engine/ecs/system/camera/flyingCamera/FlyingCamera.h/.cpp` — debug flying-camera controller.
- `c-game/game/cameraGui/CameraGui.h/.cpp` — in-game camera debug GUI.
- `c-game/game/player/Player.h/.cpp` — player-side camera setup.
- Fast-fly debug mode (`FAST_FLY=1`): holding Shift caps speed at **50 m/s**; holding Alt forces **1000 m/s** and takes priority when both are held.

### Camera-anchored rendering (world-space precision)

The camera is often many kilometres from the world origin (Azgaar worlds park
around 20+ km), so float32 world-space positions and the world-space
`viewProjection` / `invView` matrices lose millimetre-level precision. That
manifests as geometry or waterline shimmer/shaking while the camera moves — a
static camera hides it because the rounding error is constant.

Shader contract:
- Emit clip-space geometry through the anchored VP, not the world-space one:
  `gl_Position = sceneBuffer.cameras[0].viewProjectionRender *
  vec4(worldToAnchor(worldPos), 1.0);`. For motion vectors use
  `viewProjectionNoJitterRender` / `prevViewProjectionNoJitterRender` with
  `worldToAnchor` / `prevWorldToAnchor`.
- Reconstructing a scene-depth position must use the anchored inverse view:
  recover `viewPos` from NDC/depth, then `invViewRender` + `anchorToWorld(rel)`.
  Never use the world-space `invView` for this.
- Keep world-space coordinates for world-anchored effects (wave phase, noise,
  map UVs); anchor only camera/transform math.
- The anchor fields in `CameraUbo` (`c-engine/ecs/system/camera/CameraComponent.h`)
  must stay layout-identical to the `Camera` struct in
  `c-engine/data/pak_0_engine/shaders/includes/globalset.shader`;
  `invViewRender` is computed from the anchored `viewRender` in
  `CameraSystem.cpp`. Terrain, grass, props and the river pass are the reference
  implementations.

Validate moving-camera precision issues with
`ENGINE_TAA_GHOST_MOUSE_LOOK=1 ./scripts/run.sh play hidden screenshot <path> 8`
(a static camera hides anchor/precision jitter).

