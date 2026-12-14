# DittoSR as a third upscaler option

**Goal:** the player can pick DittoSR as the temporal upscaler instead of FSR 3.1
(or TAA), from the graphics settings, with everything that implies: render
resolution, jitter, sharpening, persistence, and a measured quality comparison.

`docs/dittosr.md` is the technical reference (provenance, licences, the dxc
toolchain, the descriptor layout, the GLSL port mapping, the diff harness).
This file is the plan: what is done, what is left, and in what order.

---

## Status

### Done and verified

| | |
| --- | --- |
| Toolchain | DXC 1.10.2611.19 vendored at `cpp-thirdparty/dxc` (`bin/` + `lib/` must stay together — `$ORIGIN/../lib` RPATH). `scripts/shaders.sh` gained a `checkHlsl` branch that rebuilds on any `.hlsli` change. |
| Upstream shaders | `convert / motion / motion_core / upscale / sharpen` vendored **unedited** under `c-engine/data/pak_0_engine/shaders/pass/dittosr/` — they are the reference the harness diffs against. 5 SPIR-V variants compile and pass `spirv-val`. |
| Licences | `licenses/dittosr.license.txt` (MIT), `licenses/snapdragon-gsr.license.txt` (BSD-3). |
| GLSL ports | `dittosr_common.shader`, `convert.comp`, `motion_core.shader`, `motion.comp`, `upscale.comp`, `sharpen.comp` — in the engine's bindless idiom (constants in a set-1 UBO, images from the bindless pools via push-constant indices). |
| Diff harness | `ENGINE_DITTO_SR_DIFF=<dir>` + `scripts/dittosr_diff.py`. Runs the HLSL and the GLSL over identical synthetic inputs and dumps both raw. Covers the **whole chain with history feedback** (3 frames by default, `…_FRAMES=1..12`), both history formats, CAS / RCAS / fused, plus `…_DEBUGVIEW=<n>` to ask which intermediate diverges. |
| **Result** | `convert`, `motion`, `change`, `exposure` **bit-identical** to upstream (6.5 M channels each), and so is the whole chain on a `reset` frame. With history in play the upscale's blend differs from upstream by **one ULP of the storage format** at 103–245 of 14.7 M channels — measured, bounded, and stable over a 12-frame soak. `docs/dittosr.md` *How close is close enough* has the numbers and the three checks that say it is the compilers, not the port. |
| Engine touchpoints | `vulkanCreateShader` / `vulkanDestroyShader` exported from `VulkanPipe`; `vulkanGetSampler(int)` added to the resource manager; `VulkanDittoSrPass` registered in `Vulkan.cpp` after the FSR pass. |
| **Phase B — host code** | `VulkanDittoSrChain.{h,cpp}` dispatches convert → motion → upscale → sharpen over the real frame behind `ENGINE_DITTO_SR=1`; `DittoSrAbi.h` holds the shared `DittoConstants` / `DittoIndices`; `UpscalerPrep.{h,cpp}` holds the sky / reflection velocity fill and the reactive mask, hoisted out of `VulkanFsrPass.cpp` and shared by both providers. FSR stands down while DittoSR is enabled; bloom and final take the new output. Verified: gate passes, live screenshot at 1706×960 → 2560×1440 with an RGB10A2 history, FSR control run unchanged, both clean under syncval, and two 4-run determinism sweeps (CAS and fused) identical. |
| Clear-ordering fix | `stageFlagsForLayout()` mapped the transfer layouts to `COPY\|BLIT`, but `vkCmdClearColorImage` runs at `CLEAR_BIT` — so the barriers around every `vulkanClearColorImage` never waited for the clear. Now `COPY\|BLIT\|RESOLVE\|CLEAR`. Syncval-confirmed (`SYNC-HAZARD-WRITE-AFTER-WRITE` on `WeatherMaskA` at frame 0, now gone). Also: the validation callback now logs the message id, so a fatal validation error can be muted by id. |
| **Phase C — provider plumbing** | `RendererUpscalerProvider { FSR, DITTO }` + `rendererSet/GetUpscalerProvider()` in `Renderer.h/.cpp`, read at boot from the new `upscalerProvider` setting (declared in the `Settings.cpp` template — a key missing there asserts in `settingsGetDouble`), with `ENGINE_DITTO_SR` demoted to a developer override of it (non-zero = DittoSR, `0` = FSR, unset = the setting). One `rendererGetUpscaledColor()` now feeds bloom (×2) and final, gated on the active provider actually running. Each side restarts its own history when it takes the frame back (chain `wasEnabled`, FSR `fsrWasRunning` → `dispatch.reset`). Verified: FSR control run 0.650 ms FSR / 0 DittoSR, DittoSR run 0.367 ms DittoSR / ~0 FSR (`ENGINE_GPULOG`), both 2560×1440 and visibly different, Phase A gate still 1 ULP, and a mid-session switch in both directions clean under syncval. |
| **Phase D — graphics options** | New "Upscaler" row (FSR 3.1 / DittoSR) above the renamed "Upscale Mode" row in `graphics.html` + `upscalerProviderPrev/Next` with the same 500 ms debounce and `flushPendingTasks()` flush as the mode row, persisted; keyboard nav moved (`first` → the provider, new `upscalerMode` id → the mode). The sharpening row's kernel name follows the provider (RCAS / CAS) — DittoSR clamps `aaCasStrength` to 100%, so the top of the slider is FSR-only. Verified by screenshot through `ENGINE_OPEN_SETTINGS_GUI=graphics`. |

| **Phase E — measure** | Three ways on the parked camera (`ENGINE_UPSCALER_MODE` / `ENGINE_UPSCALER_PROVIDER` / `ENGINE_TAA_ENABLED` added to `Renderer.cpp` for this, documented in `scripts/shimtest.sh`): DittoSR is **1.6× less stable at rest** (mean consecutive-frame difference 2.39 vs FSR 1.51 / TAA 1.46), **not sharper** (mean \|Laplacian\| 1559 / 1550 / 1547) and **~2× cheaper than FSR** (0.367 ms vs 0.650 ms; frame total 3.11 / 3.38 / 4.86). The excess survives a 2×2 blur (crawl, not noise) and does not come from grass motion (freezing `ENGINE_GRASS_WIND` changes nothing; the sky rows show the same ratio). Motion is **not** measured — the pan capture is not frame-locked. Numbers in Phase E and `docs/dittosr.md` *Measurements*. |

### Not started

**A loose end from the harness, still open but not blocking.** Two runs of the
same scenario differed on the GLSL side in about one channel in 44 M (the HLSL
side was bit-stable run to run), and when it landed on the output that pixel was
off by three orders of magnitude. See `docs/dittosr.md` *Open: a rare
nondeterministic channel on the GLSL side*.

- The planned next step (run the harness under syncval) **cannot work**: syncval
  resolves image accesses from the declared descriptor, and the GLSL port reaches
  every image through the bindless `textures[]` / `storageImages[]` arrays. A
  control experiment — deleting the load-bearing `COMPUTE_TO_COMPUTE` barrier
  between the GLSL upscale and sharpen — produced no syncval report and no
  output change. A clean syncval run over the harness proves nothing.
- A bug of exactly the reported shape (*a lagging clear zeroing texels a compute
  pass already wrote*) was found and fixed engine-wide — see the *Clear-ordering
  fix* row above and *The clear was never ordered* in the doc. It was real and
  it was hurting ordinary rendering, but it is **not proven** to be this flake.
- The flake did not reproduce in ~20 repeat runs before the fix, ~8 after, and
  again in two 4-run sweeps after Phase B landed (`cas` and `fused`, both
  identical across runs). At the originally reported rate it should have shown
  several times, so either it was the clear bug or it needs conditions not yet
  found.

Re-run `./scripts/sweep-dittosr.sh "ENGINE_DITTO_SR_DIFF_FUSED=1" fused 6` after
any change to the clear or barrier paths.

---

## The seams in today's upscaler plumbing

Everything a new provider has to plug into:

| Seam | Today | |
| --- | --- | --- |
| Ratio axis | `RendererUpscalerMode` (`Renderer.h:99`) — Off / Native AA / Quality / Balanced / Performance / Ultra Performance | shared by both providers |
| AA axis | `AAMode` — `AA_OFF` / `AA_TAA`, **mutually exclusive** with the upscaler (`rendererSetAAMode` / `rendererSetUpscalerMode` force each other off) | DittoSR sits on this axis too |
| Render size | `rendererUpdateRenderDimensions()` (`Renderer.cpp:408`) asks `vulkanFsrGetRenderResolution()` | reusable — DittoSR mirrors FSR's ratios by design |
| Jitter | `rendererGetJitterPhaseCount()` / `rendererGetJitterOffset()` (`Renderer.cpp:299` / `:309`) delegate to FSR; `CameraSystem.cpp:202` turns jitter on when TAA or the upscaler is active and writes `cameraUbo.jitterX/Y` | reusable — DittoSR mirrors FSR's jitter too |
| Output | `vulkanFsrPassGetOutput()` consumed by `VulkanFinalPass.cpp:55` and `VulkanBloomPass.cpp:233` / `:265` | ✅ now one `rendererGetUpscaledColor()` |
| Reactive mask | `vulkanFsrPassGetReactiveMaskImage()` — render-res R32F, owned by the FSR pass; `vulkanDofPassApplyReactiveMask()` (`VulkanDofPass.cpp:464`) max-blends the CoC into it | shared resource, currently FSR-owned |
| Sky / reflection velocity | `fillSkyVelocity` / `reflVelocityPipe` inside `VulkanFsrPass.cpp` | shared preprocessing |
| Sharpening | FSR runs RCAS inside its own dispatch; the final pass applies RCAS only when the upscaler is off (`VulkanFinalPass.cpp:96`) | DittoSR has its own sharpen pass |
| Settings | `upscalerMode` key, `SettingsGraphicsGui.cpp` `upscalerPrev/Next`, `graphics.html` row 24–26 | ✅ gained an `upscalerProvider` key and a provider row |
| Other temporal | `VulkanShadowPass.cpp:840` and `VulkanResourceManager.cpp:814` branch on `rendererIsUpscalerEnabled()` | provider-agnostic already |

---

## Design decisions

1. **Provider axis, not a bigger enum.** `RendererUpscalerMode` stays the ratio
   axis. Add `RendererUpscalerProvider { FSR, DITTO }` with
   `rendererSet/GetUpscalerProvider()`. Growing the mode enum would double the
   quality list and break the saved `upscalerMode` value.
2. **Do not vendor DittoSR's `src/dittosr_vk.cpp`.** It allocates its own
   `VkImage`/`VkDeviceMemory` and does its own layout transitions, which fight
   the engine's resource manager and bindless pools. The shaders are ported, so
   the host side is written against `VulkanImage` instead. Upstream's HLSL stays
   in the tree purely as the harness reference.
3. **Keep the harness as the gate.** No pass ships into the render path until
   the differ says bit-identical. The harness is cheap (one headless run) and
   has already caught three real bugs — see *Harness lessons* below.
4. **One name per use, not per register.** Upstream reuses register numbers
   between passes (`convert`'s `u0` and `motion`'s `u0` are both `Out`), so the
   single push-constant block names every *use*. This is the one deliberate
   divergence from upstream naming; it is commented in `dittosr_common.shader`.

---

## Phase A — port `upscale.hlsl` ✅

The hard part, and the only unverified pass. Done and verified.

- [x] Port `upscale.hlsl` → `upscale.comp`. Two history formats mean two
      variants (`HISTFMT` `rgb10a2` / `rgba16f`), as upstream builds them, plus
      `ANTI_SHIMMER=1` always compiled in — `common.hlsli` notes the Vulkan
      upscale always has it; runtime strength 0 turns it off, and upstream's
      default is -1 = by the ratio (0.4 up to 2×, 0.2 from 3×).
- [x] `sharpenMode` 2 is the fused path: no sharpen pass at all, the upscale
      sharpens and writes the game's output itself. Both are ported and both are
      verified (`ENGINE_DITTO_SR_DIFF_FUSED=1`). **Whether the engine exposes 2
      is still open** — one less dispatch, one more variant in the shipping
      matrix. Upstream's 1× variant with the motion pass fused in
      (`psoUpscaleFm_`) is deliberately **not** ported: the engine always runs
      the motion pass separately.
- [x] Extend the harness to the **full chain with history feedback**: the upscale
      reads the history the *previous* frame wrote, so a single-frame diff proves
      nothing about the temporal blend. The chain now runs `convert → motion →
      upscale → sharpen` over 3 frames (frame 0 with `reset`), with history /
      stability / moments ping-ponged per variant and the exposure
      double-buffered.
- [x] Add `upscale` to `scripts/dittosr_diff.py`'s pass list and to the dump set
      (history and stability outputs, not just the colour).
- [x] Move the harness's stability image from R8 to R8G8 — the upscale writes the
      anti-shimmer's running sign into `.y`, and it is now compared.
- [x] Cover both history formats and a `reset` frame in the matrix. Both formats
      run per scenario; frame 0 *is* the reset frame, and `…_FRAMES=1` runs only
      it.

**Acceptance (met, with the criterion made precise).** Bit-identical for
convert / motion / change / exposure and for the whole chain on a `reset` frame.
Once the history feeds back, the gate is on the **state the upscale
recirculates** — no history / stability / moment channel more than one ULP of its
storage format, which is what
`dittosr_diff.py --only hist,stab,mom --max-ulp 1` checks (it exits 0 today:
103–245 channels of 14.7 M sit at exactly 1 ULP, the count is flat from 3 frames
to 12). The colour output is read, not gated: upstream's own CAS limiter
(`-sqrt(saturate(min(mn, 1-mx)/mx)) * k`) has infinite slope where the local
range touches black or white, so it turns one history step into a few percent at
a dozen isolated pixels. Chasing the last bit further means matching DXC's
instruction selection, which no GLSL flag reaches.

## Phase B — engine host code ✅

Turned `VulkanDittoSrPass` from a loader into a pass. The live chain lives in
`VulkanDittoSrChain.{h,cpp}`; the shader ABI both it and the harness use moved to
`DittoSrAbi.h`. See `docs/dittosr.md` *The live chain* for the image inventory,
the layout choreography and the two input conventions.

- [x] Persistent images (the harness's `DiffImages` list was the working
      inventory): `mda[2]` RGBA16F and `motion[2]` RGBA8 at render size,
      `hist[2]` (RGB10A2 — `VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT` is present on
      this device, with an RGBA16F fallback wired), `stab[2]` **R8G8** and
      `mom[2]` RG16F at output size, `change[2]` and `exposure[2]` 1×1 R32F, and
      `output`. The previous-frame copies are the ping-pong slots rather than
      separate textures — upstream does the same (`mda_[2]`, `hist_[2]`, …).
- [x] Ping-pong across frames; reset on provider/mode change, resolution change,
      `swapchainCreated` and `camera->frameIndex <= 2`. A reset clears history /
      stability / moments / mda / motion / exposure through
      `vulkanClearColorImage` **before** the frame's layout transitions, so the
      barriers that follow (whose stage masks now name `CLEAR_BIT`) are what
      order it against the upscale. The images are moved off `UNDEFINED` once at
      creation, because `vulkanClearColorImage` restores `img->layout` and
      `UNDEFINED` is not a legal barrier source.
- [x] `fillConstants()` takes `rs/os/rsRcp/osRcp`, `ratio`, `jit` (from
      `rendererGetJitterOffset` at the same phase index `CameraSystem` uses),
      `mvScale = -1/renderSize` + `mvSize` + `jitCancel = 0` (the engine's
      velocity is `prevUv = uv - mv/res` and carries no jitter),
      `depthInverted = 1`, `hdr = 1`, `preExposure = 1`, `encodePower`,
      `sharpness` (from `rendererGetCasStrength()`, clamped to [0, 1]),
      `sharpenMode`, `autoExposure`.
- [x] The rest of the block takes **upstream's defaults** (`DittoSettings`) with
      `ditto_fill_constants()`'s ratio-dependent formulas reproduced: `width`,
      `shareFar`, `antiShimmer`, `historySharpen`, `frameWeight`, `farNear`,
      `upBits = 147`, and the "CAS at its own 0.6 default ⇒ skip the pass"
      promotion. `mvSign` is folded into `mvScale`'s sign as upstream does.
- [x] Dispatch chain in `update()` on `vulkan.currentCmd`:
      convert (with its extra reduction group row) → motion → upscale →
      sharpen, `COMPUTE_TO_COMPUTE` between, all scratch images `GENERAL` while
      written and `SHADER_READ_ONLY` while sampled. The sharpen pass is skipped
      when `fusedSharpen > 0` or `sharpenMode > 1.5`, exactly as upstream gates
      it.
- [x] `vulkanDittoSrPassGetOutput()` / `IsEnabled()` mirroring the FSR pass, plus
      `vulkanDittoSrPassSetGpuElapsed()` so `ENGINE_LOG_PASS_GPU` shows the cost.
      The bloom (×2) and final passes take DittoSR's output ahead of FSR's, and
      `VulkanFsrPass::update()` returns early while DittoSR is enabled.
- [x] Reuse, don't duplicate: `fillSkyVelocity`, the reflection-velocity fill and
      the reactive-mask generation hoisted to
      `c-engine/renderer/vulkan/pass/upscaler/UpscalerPrep.{h,cpp}`; the FSR
      accessors forward to it, so `Vulkan.cpp` and the DOF CoC blend needed no
      change. Side benefit: FSR's dispatch used to bind the masks whenever
      `reactiveMaskEnabled` was set, even when the image was null — it now binds
      them only when they exist.

**Acceptance (met).** `ENGINE_DITTO_SR=1` runs the chain behind the existing
ratio axis: a headless `play hidden screenshot` produced a correct 2560×1440
frame from 1706×960 with an RGB10A2 history, no validation or syncval reports,
and the FSR control run is unchanged (context created, same frame, also clean).
The Phase A gate still passes after the refactor (`--only hist,stab,mom
--max-ulp 1`: worst 1 ULP) and two 4-run sweeps (CAS and fused) are byte-identical.

**Deliberate Phase B scope limit** (lifted by Phases C and D): the switch was the
`ENGINE_DITTO_SR` env var, and the output was picked up by an explicit DittoSR
branch in bloom / final rather than by `rendererGetUpscaledColor()`. Both are
gone now — the env var only overrides the stored provider.

## Phase C — provider plumbing ✅

- [x] `RendererUpscalerProvider` + `rendererSet/GetUpscalerProvider()` in
  `Renderer.h/.cpp`; persist as `upscalerProvider` (declared in the
  `Settings.cpp` template, default 0 = FSR, so existing settings files are
  seeded rather than rejected).
- [x] `rendererUpdateRenderDimensions()` asks the active provider for the
      render resolution — and this one is free: DittoSR answers the quality
      modes with **FSR 3.1's own ratios on purpose** (`ditto_ratio_from_quality`
      is documented as "the FSR 3.1 formulas for the upscale queries", and its
      `ratio[4]` override defaults to 0 = FSR's 1.5 / 1.7 / 2 / 3). So
      `vulkanFsrGetRenderResolution()` is the implementation for both providers
      unchanged; a DittoSR-specific table is only worth adding if the ini's
      `ratio[4]` overrides ever get exposed.
- [x] `rendererGetJitterPhaseCount()` / `rendererGetJitterOffset()` delegate to
      the provider — likewise free: upstream's `ditto_jitter_phase_count` and
      `ditto_jitter_offset` sit under the same "the FSR 3.1 formulas" comment as
      the ratio one, so FSR's stay the implementation.
- [x] Replace the three `vulkanFsrPassGetOutput()` call sites (final / bloom ×2)
      with one `rendererGetUpscaledColor()` that returns whichever provider
      produced a frame — gated on `vulkanDittoSrPassIsEnabled()` /
      `vulkanFsrPassIsEnabled()`, because the idle provider's output image is
      still allocated and would otherwise be read stale.
- [x] Keep the TAA mutual exclusion working for both providers — it lives on the
      ratio axis (`rendererSetAAMode` / `rendererSetUpscalerMode` force each
      other off), so it never needed to know about the provider.
- [x] Added while wiring the switch: **each provider restarts its own history
      when it takes the frame back** (chain `wasEnabled` → `chain.reset`, FSR
      `fsrWasRunning` → `dispatch.reset`). The idle provider's history images
      are untouched by the other one, so without this the first frames after a
      switch blend against a state from a different session.

**Acceptance (met).** Switching provider needs no manual steps: same render
resolution and jitter by design, and the output slot follows the provider —
`ENGINE_GPULOG` shows `fsr` 0.650 ms / `dittosr` 0 in the control run and
`dittosr` 0.367 ms / `fsr` ≈ 0 with `ENGINE_DITTO_SR=1`, both producing a
correct 2560×1440 frame. A mid-session switch in both directions (temporary
frame-count hook, since the GUI row arrived in Phase D) is clean under syncval
with the provider change visible in the per-pass columns at the right frames.
The Phase A gate still passes after the refactor (`--only hist,stab,mom
--max-ulp 1`: worst 1 ULP).

## Phase D — graphics options ✅

- [x] A provider row above the (renamed) mode row in
      `c-game/data/pak_1/gui/settings/graphics/graphics.html` +
      `SettingsGraphicsGui.cpp` (`upscalerProviderPrev/Next`, the same 500 ms
      debounce as `upscalerTaskKey`, flushed by `flushPendingTasks()` before the
      mode task, persisted as `upscalerProvider`). "FSR3" became "Upscale
      Mode"; `graphics.lua`'s `cycleHandlers` moved `first` to the provider and
      gained an `upscalerMode` id for the mode row.
- [x] The mode row's label list stays shared between providers.
- [x] The sharpening slider (`aaCasStrength`) maps to DittoSR's `sharpness`.
      The ranges do **not** match: FSR's RCAS takes 0–1.5 (1.0 = AMD reference
      max) while DittoSR clamps to 1.0 and skips its sharpening pass at CAS's
      own 0.6 default. The row's kernel name now follows the provider
      ("Sharpening — RCAS" / "Sharpening — CAS") so the label does not lie;
      the 100–150% stretch of the slider is FSR-only.
- [x] Switching provider while the upscaler is on does not require a restart —
      and unlike the mode, it needs no swapchain recreate either, because both
      providers answer the mode list with the same resolution.

**Acceptance (met).** Off / TAA / FSR / DittoSR all selectable, all persisted.
Verified by screenshot (`ENGINE_OPEN_SETTINGS_GUI=graphics
ENGINE_SCREENSHOT_DELAY_MS=7000 ./scripts/run.sh play hidden screenshot …`):
the page shows "Upscaler: FSR 3.1", "Upscale Mode: Quality", "TAA: Off",
"Sharpening — RCAS (55%)", with Resolution Scale greyed out while the upscaler
is on; the runtime switch itself was exercised in Phase C.

## Phase E — measure (measured; go/no-go left to the user)

All runs on the parked camera (2560×1440 output, upscaler Quality = 1706×960
render), `aaCasStrength` 55% (shared by both providers), weather off, props wind
frozen, GUI hidden (`ENGINE_HIDE_GUI=1` so the fps counter is not part of the
frame difference). Harness env overrides added for this: `ENGINE_UPSCALER_MODE`,
`ENGINE_UPSCALER_PROVIDER`, `ENGINE_TAA_ENABLED` (documented in
`scripts/shimtest.sh`'s header).

- [x] `scripts/shimtest.sh` three ways. **Temporal difference** (mean absolute
      difference between consecutive frames, 8 frames — the number shimtest
      reports, lower is steadier):

| | frozen sway | animated sway |
| --- | --- | --- |
| TAA (native) | 1.46 | 1.53 |
| FSR Quality | 1.51 | 1.54 |
| **DittoSR Quality** | **2.39** | **2.42** |

  DittoSR is ~1.6× FSR's / TAA's frame-to-frame change **at rest**, and the gap
  is not grass motion: freezing the blade wind too (`ENGINE_GRASS_WIND=0`) moves
  nothing, and in the grass rows alone it is 2.01 against FSR's 1.13 and TAA's
  1.04. In the sky rows (no geometry at all) it is 1.10 against 0.62 / 0.91.
- [x] **Sharpness** on the same frames (mean |Laplacian|): TAA 1547, FSR 1550,
      DittoSR 1559 — within 1%, i.e. DittoSR buys **no measurable sharpness** on
      this scene to pay for the extra instability. Gradient energy is slightly
      *lower* for DittoSR (8.93 vs 10.0 / 10.2). The excess difference is also
      spatially coherent (a 2×2 box blur preserves it identically for all three
      providers), so it is reconstruction crawl, not per-pixel noise.
- [x] Per-pass GPU ms (`ENGINE_GPULOG`, mean over ~2 k frames):

| | render | pass ms | frame total ms |
| --- | --- | --- | --- |
| TAA | 2560×1440 | taa 0.196 | 4.86 |
| FSR Quality | 1706×960 | fsr 0.650 | 3.38 |
| DittoSR Quality | 1706×960 | dittosr 0.367 | **3.11** |

  DittoSR is roughly half FSR's pass cost and the cheapest frame overall.
- [x] The foliage-at-rest regression upstream itself warns about is **confirmed
      here**: measurably less stable, not sharper, at rest. Its claim of being
      sharper **in motion** could not be tested with this harness — under a
      scripted pan (`ENGINE_TAA_GHOST_PAN=25`) the capture is not frame-locked,
      so each run sweeps a different angle and shimmer_check's metric measures
      the motion itself. Visual inspection of a 25 deg/s pan shows no ghosting
      in any provider and DittoSR's grass a touch softer.

**Recommendation (not applied).** Keep DittoSR as the opt-in provider Phases C
and D shipped — do not make it the default and do not promote it in the GUI text
until a frame-locked motion A/B says otherwise. The cheap next step for that is
a capture trigger tied to the pan angle rather than to a wall-clock delay.

---

## Harness lessons (why the order above is the order)

Three real bugs surfaced only under the differ, none of which a screenshot
would have shown:

1. **Aliased outputs.** `convert` and `motion` both write `u0`; one push block
   needs `iMdaOut` / `iMotionOut` or motion silently overwrites the
   MotionDepthClip and everything downstream is garbage.
2. **History and stability are output-sized**, not render-sized — that is where
   the upscale writes them and what `sharpen` fetches by output pixel.
   Render-sized reads fall out of bounds and return zero, which looks exactly
   like a port bug.
3. **The exposure is double-buffered** upstream (`t5` in, `u2` out); reading and
   writing one slot changes the auto-exposure smoothing.
4. **`round()` is not the same function in the two languages.** dxc lowers HLSL
   `round` to `GLSL.std.450 RoundEven`, glslang lowers GLSL `round` to `Round`.
   The ports use `roundEven()`; at an exact tie `convert`'s motion snap would
   otherwise be off by a whole texel.
5. **Syncval is blind to bindless.** It looks like a clean bill of health on the
   DittoSR harness while being unable to see a single one of its image accesses.
   Prove any validation tooling detects a fault before trusting it to be absent
   — the control experiment (delete a real barrier, confirm it is caught) costs
   one build and one run.

Also worth remembering when the harness itself misbehaves:
`vulkanClearColorImage` restores `img->layout`, which for a fresh image is
`UNDEFINED` (an illegal barrier target), and every declared binding must be
written even when a pass never reads it. And — the bug behind the clear-ordering
fix — a layout's *stage* mask has to name every stage that touches it in that
layout: `vkCmdClearColorImage` runs at `CLEAR_BIT`, which is **not** part of
`COPY|BLIT`.

---

## Risks

- **`upscale.hlsl` is the whole algorithm.** The three ported passes are
  supporting casts; if the port stalls here the feature stalls. Budget the
  history-feedback harness work as part of it, not after it.
- **RGB10A2 history.** DittoSR's default history format is RGB10A2 for memory.
  If the AMD driver lacks the storage bit, the RGBA16F variant is the only one
  usable, which doubles the history's memory versus upstream's own numbers.
  **Measured on this device (RADV / vulkaninfo):** `A2B10G10R10_UNORM_PACK32`,
  `R8_UNORM`, `R8G8_UNORM`, `R16G16_SFLOAT` and `R16G16B16A16_SFLOAT` all carry
  `FORMAT_FEATURE_2_STORAGE_IMAGE_BIT`, and the harness writes and reads a
  2560x1440 RGB10A2 history every run — so the fallback is a Phase B checkbox
  for other vendors, not a blocker here.
- **Quality regression on foliage — confirmed, see Phase E.** DittoSR is ~1.6×
  less stable at rest on the parked camera and no sharper, while being ~2×
  cheaper than FSR. Wiring it up was cheap; it ships as an opt-in provider and
  the measurement says do not promote it to a default on this scene.
- **Two temporal upscalers in the tree** means two sets of history images, two
  jitter paths and two reactive-mask consumers. The shared-helper hoist in
  Phase B is what keeps that from rotting.
- **The GLSL port is not proven bit-reproducible.** The flake did not reproduce
  after the clear-ordering fix, but absence of a repro is not a proof of a fix.
  `scripts/sweep-dittosr.sh` is the check; see *Not started* above.
