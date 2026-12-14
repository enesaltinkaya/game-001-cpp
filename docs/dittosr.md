# DittoSR — vendored temporal upscaler

[DittoSR](https://github.com/Vancete/DittoSR) is a temporal upscaler derived
from Qualcomm's Snapdragon Game Super Resolution 2. It is being evaluated as a
**third upscaler option next to TAA and FSR 3.1** — not a replacement for
either. See `docs/fsr3.1.md` for the FSR side.

Upstream ships Windows DLLs that impersonate AMD's FidelityFX provider, so
there is no drop-in path for this engine. Instead the passes are vendored as
HLSL and compiled to SPIR-V here, which is also the only way to get DittoSR
running natively on Linux.

**Status: three of four passes ported and verified bit-exact; nothing wired
into the frame yet.** The HLSL reference loads on the device, the GLSL ports
compile, and the diff harness dispatches both sides over synthetic inputs. The
render path still only ever runs FSR — see `plans/dittosr-upscaler.md` for the
order the rest happens in.

## Provenance

| | |
| --- | --- |
| Upstream | `Vancete/DittoSR` |
| Tag | `v0.7.1` |
| Commit | `fa2b9ed4480ee0d3d3d55633960d28aa313baa74` (2026-12-09) |
| License | MIT (`licenses/dittosr.license.txt`), derives from Snapdragon GSR 2 BSD-3 (`licenses/snapdragon-gsr.license.txt`) |

Upstream moves fast (19 releases in 6 weeks, solo author, no ABI contract), so
**pin a tag and patch locally** — same policy as `cpp-thirdparty/fsr3.1`. Do
not track `main`.

## Vendored shaders

`c-engine/data/pak_0_engine/shaders/pass/dittosr/` — upstream files, **unedited**
so they stay diffable against a new tag:

| File | SHA-256 |
| --- | --- |
| `convert.hlsl` | `4bd1d609931222415b57726f18da5f84de38c2786271ddde8281600422e487dc` |
| `motion.hlsl` | `a647ef5e086afc612d1ae721cd41370188fd27ee3a0dedee23dcedef07f953aa` |
| `upscale.hlsl` | `b084816fde3104280e978bf71947c46480a2401cb1ca130fab2905e566483d4b` |
| `sharpen.hlsl` | `d153a81f658db0bcdceefa1b697ff478476ae3ff121917a164d5c3459bc4ce00` |
| `common.hlsli` | `ed6a1cdc4840783b44833ba30c96509992267458c46a69434c585007703ef0ff` |
| `motion_core.hlsli` | `8dd80847ae23177b821f51f7c3b843a64db49500e6ef17ca5d51024c828ce061` |

Upstream's `ao*.hlsl` (Ditto Relight — SSAO + one-bounce GI) are deliberately
**not** vendored: it is a separate feature crammed into an upscaler, it runs at
render resolution before the upscale, and the engine already has AO/GI passes.

## Compiler

`cpp-thirdparty/dxc/` — DXC **1.10.2611.19** (Linux x86-64). `bin/dxc` finds
`libdxcompiler.so` through `$ORIGIN/../lib`, so keep the `bin/` + `lib/`
layout together. See `cpp-thirdparty/dxc/README.md`.

## Shader variants

Compiled by the HLSL section of `scripts/shaders.sh`, into the usual
`spv/*.spv.{debug,release}` next to the sources:

```
dxc -spirv -fspv-target-env=vulkan1.1 \
    -fvk-b-shift 0 0 -fvk-t-shift 10 0 -fvk-u-shift 20 0 -fvk-s-shift 30 0 \
    -D DITTO_VK=1 -T cs_6_0 -E main -O3 [-DANTI_SHIMMER=1] \
    [-DHISTFMT="..."] [-DOUTFMT="..."] <pass>.hlsl
```

`-O3` in both configurations: upstream only ever builds `-O3`, and matching it
keeps A/B comparisons honest.

| Output | Source | Defines |
| --- | --- | --- |
| `convert.spv` | `convert.hlsl` | — |
| `motion.spv` | `motion.hlsl` | — |
| `upscale_h10_rgba16f.spv` | `upscale.hlsl` | `ANTI_SHIMMER`, `HISTFMT=rgb10a2`, `OUTFMT=rgba16f` |
| `upscale_h16_rgba16f.spv` | `upscale.hlsl` | `ANTI_SHIMMER`, `HISTFMT=rgba16f`, `OUTFMT=rgba16f` |
| `sharpen_rgba16f.spv` | `sharpen.hlsl` | `OUTFMT=rgba16f` |

Upstream's full Vulkan matrix is 17 modules (2 history formats × 5 output
formats for the upscale, 5 for the sharpen). Only the engine's HDR output
format (`rgba16f`) is built; add a row to `shaders.sh` for another. The anti-
shimmer is always compiled in — DittoSR turns it off at runtime with strength 0.

## Descriptor layout

All four passes share **one** descriptor set with individual bindings (the
`-fvk-*-shift` flags keep every HLSL space in set 0 and separate them by
binding instead):

| Binding | HLSL | Type | |
| --- | --- | --- | --- |
| 0 | `b0` | `UNIFORM_BUFFER` | `C` — per-dispatch parameters |
| 10–18 | `t0`–`t8` | `SAMPLED_IMAGE` | colour, depth, velocity, exposure, reactive, stability, moments |
| 20–23 | `u0`–`u3` | `STORAGE_IMAGE` | history, output, stability, moments |
| 30 | `s0` | `SAMPLER` | `linearClamp` |

**These numbers are duplicated** in `scripts/shaders.sh` (the shift flags) and
`VulkanDittoSrPass.cpp` (the layout constants). Change one, change the other.
Widen `kSampledCount` / `kStorageCount` if a new variant reaches for `t9` or `u4`.

## GLSL port

The upstream HLSL stays in the tree **unedited** (it is the reference the diff
harness runs against). Beside it sit GLSL ports in the engine's bindless idiom:

| File | Upstream | |
| --- | --- | --- |
| `dittosr_common.shader` | `common.hlsli` | constants, image access, the HDR encoding |
| `convert.comp` | `convert.hlsl` | ported |
| `motion_core.shader` | `motion_core.hlsli` | ported |
| `motion.comp` | `motion.hlsl` | ported |
| `sharpen.comp` | `sharpen.hlsl` | ported |
| `upscale.comp` | `upscale.hlsl` | ported (both history formats; `ANTI_SHIMMER` always on, as upstream has it for Vulkan) |

How the two models line up:

* **Constants** — `dittosr_common.shader`'s `DittoConstants` is a UBO in **set
  1**, field-for-field identical to upstream's `cbuffer C` (same order, same
  names, 61 floats = 244 bytes) so upstream changes diff cleanly. It cannot go
  in push constants: `VulkanPipe`'s range is 256 bytes and the block is 244,
  leaving no room for the indices.
* **Images** — the engine's bindless pools in **set 0**, selected by the
  `DittoIndices` push-constant block. `[[vk::image_format()]]` (`VKFMT`) is
  dropped: the engine's `storageImages[]` are unformatted, so the format comes
  from the bound view.
* **One name per use, not per register.** Upstream reuses register numbers
  between passes — `convert`'s `u0` and `motion`'s `u0` are both `Out`. A single
  push block has to distinguish them (`iMdaOut` vs `iMotionOut`), or two passes
  write the same image. This is the one place the port is deliberately not a
  rename of upstream.
* `hf`/`hf3`/`hf4` (the `DITTO_FP16` colour precision) are not ported: the
  engine's Vulkan path is FP32, which is what upstream itself compiles for
  Vulkan. `ench()`/`ycch()` are `enc()`/`ycc()`.
* `select()` is component-wise in HLSL and not in GLSL — `dittoSelect()` spells
  it out. `saturate()` gets float/vec2/vec3/vec4 overloads.
* **`round()` is not the same function in the two languages.** dxc lowers HLSL
  `round` to `GLSL.std.450 RoundEven` (ties to even); glslang lowers GLSL `round`
  to `Round` (ties away from zero). The ports use `roundEven()`. It only shows at
  an exact tie — but `convert`'s is the motion-vector texel snap, where a tie is
  a whole texel of motion error, so it is not a cosmetic difference.
* `GatherAlpha` becomes `dittoGatherAlpha()`, four fetches rather than
  `textureGather()`: Vulkan leaves `textureGather`'s result undefined unless the
  sampler's filters are NEAREST, and upstream passes its linear sampler there.

## Engine pass

`c-engine/renderer/vulkan/pass/dittosr/VulkanDittoSrPass.{h,cpp}`, registered in
`Vulkan.cpp` after the FSR pass. Two separate things sit behind that one System,
and they share only the shader ABI (`DittoSrAbi.h`: `DittoConstants`,
`DittoIndices`):

* the **translation harness** (below) — the upstream HLSL pipelines plus the
  synthetic inputs they are diffed with;
* the **live chain** (`VulkanDittoSrChain.{h,cpp}`) — the GLSL ports dispatched
  over the frame's real inputs. This is the shipping path.

The upstream pipelines are built directly rather than through `vulkanCreatePipe`:
the engine's `VulkanDesc` describes a set as **arrays** of resources indexed by
`VulkanImage.sampledPoolIndex` / `storagePoolIndex`, while the HLSL declares
**individual** bindings. The two models don't fit. `vulkanCreateShader` /
`vulkanDestroyShader` were un-static'd in `VulkanPipe` so this pass can reuse
the pak-loading path. The GLSL ports go through `vulkanCreatePipe` normally.

## The live chain

The renderer's **provider axis** (`rendererSetUpscalerProvider(FSR | DITTO)`, see
*Provider plumbing* below) picks the upscaler; with the ratio axis enabled that
makes `vulkanDittoSrPassIsEnabled()` true, and the FSR pass returns early from
its `update()` — the two temporal upscalers never both run. Bloom and final read
the frame through one `rendererGetUpscaledColor()`, which answers with the
active provider's output only while that provider actually runs (the other's
output image survives a switch, so it must not be handed out stale).

Each side restarts its own history when it takes the frame back: the chain tracks
`wasEnabled`, FSR tracks `fsrWasRunning` and ORs it into `dispatch.reset`.
Without that, switching back blends against a history written before the other
provider had the frame.

**Images** (`Chain` in `VulkanDittoSrChain.cpp`), all in the engine's bindless
pools, all rebuilt when the render or output size changes and on
`swapchainCreated`:

| | format | size | |
| --- | --- | --- | --- |
| `mda[2]` | RGBA16F | render | the motion and the nearest depth (convert's output) |
| `motion[2]` | RGBA8 | render | the motion pass' own output |
| `hist[2]` | RGB10A2, else RGBA16F | output | the temporal history |
| `stab[2]` | R8G8 | output | `.x` the level, `.y` the anti-shimmer's running sign |
| `mom[2]` | RG16F | output | the clip box's luma moments |
| `change[2]`, `exposure[2]` | R32F | 1×1 | the global change, the measured auto-exposure |
| `output` | RGBA16F | output | what the bloom / final passes consume |

Each pair is ping-ponged (`cur` written this frame, `cur ^ 1` read): the upscale
reads last frame's history and writes this frame's, and one image read and
written by the same dispatch would be a hazard. `change` is the exception —
convert writes it and the upscale reads it in the same frame, which is what the
`COMPUTE_TO_COMPUTE` barriers between the dispatches order.

**Layouts.** The bindless sampled descriptor wants `SHADER_READ_ONLY_OPTIMAL`
and the storage one `GENERAL`, so every image is transitioned to whatever its
next reader or writer wants, in dispatch order: the read slots in, the write
slots to `GENERAL`, then `mda[wr]` / `motion[wr]` / `change[wr]` to sampled as
their writer finishes, and `hist[wr]` / `stab[wr]` before the sharpening reads
them. The images are moved off `UNDEFINED` once, in a transient command buffer
at creation — `vulkanClearColorImage` saves and restores `img->layout`, and
`UNDEFINED` is not a legal barrier source.

**Reset** (a provider or ratio change, `camera->frameIndex <= 2`, a resource
rebuild) zeroes the recirculated images through `vulkanClearColorImage` before
the frame's transitions, so the barriers that follow are what order the clear
against the upscale — see *The clear was never ordered*. The shaders guard every
read of the previous state behind `dc.reset`, so this is belt and braces against
`UNDEFINED` memory rather than a correctness requirement.

**Constants** are a per-flight UBO ring (`FRAMES_IN_FLIGHT` slots indexed by
`renderer.flightIndex`, the same pattern as the scene's transform buffers),
filled by `fillConstants()` from upstream's `ditto_fill_constants()` formulas and
the `DittoSettings` defaults — see *Upstream's runtime defaults*.

The two conventions worth knowing, both verified against the existing consumers:

* `mvScale = (-1/renderW, -1/renderH)`. The engine's velocity buffer is read as
  `prevUv = uv - mv / renderSize` (what `taa.comp` does), and DittoSR's `mvToUv`
  is FSR 3.1's "previous uv = uv + mv × mvToUv" — which is also what the FSR pass
  passes (`motionVectorScale = -1`). `jitCancel` stays 0: the engine's motion
  vectors carry no jitter (`sky_velocity.comp` says so explicitly).
* `jit` is `rendererGetJitterOffset()` at phase index `(camera->frameIndex - 1) %
  phaseCount` — literally what `CameraSystem` applies to the projection, and
  already in FSR's sign convention.

**Shared preprocessing.** The sky / reflection motion-vector fill and the
reactive mask used to live inside `VulkanFsrPass.cpp`; both providers want
exactly the same result, so they now live in
`c-engine/renderer/vulkan/pass/upscaler/UpscalerPrep.{h,cpp}` and the FSR
accessors (`vulkanFsrPassGetReactiveMaskImage()` and friends) forward to it. The
mask images are named `UpscalerReactiveMask` / `UpscalerTCMask` and are allocated
by `upscalerPrepEnsure(renderW, renderH)`.

## Translation harness

`ENGINE_DITTO_SR_DIFF=<dir>` runs the upstream HLSL passes and the GLSL port
over the same inputs, into separate images, dumps both raw, and leaves the rest
of the frame alone. It is a **translation** check, not a quality check: anything
beyond the last bit of float arithmetic is a port bug (see *How close is close
enough* below for where that line sits).

```bash
mkdir -p /tmp2/dittosr
TERM=xterm ENGINE_DITTO_SR_DIFF=/tmp2/dittosr ./scripts/run.sh play hidden log 25000
python3 scripts/dittosr_diff.py /tmp2/dittosr --verbose

# and the other two ways the output can be produced (sharpenMode 1 and 2):
ENGINE_DITTO_SR_DIFF=/tmp2/dittosr ENGINE_DITTO_SR_DIFF_RCAS=1  ./scripts/run.sh play hidden log 25000
ENGINE_DITTO_SR_DIFF=/tmp2/dittosr ENGINE_DITTO_SR_DIFF_FUSED=1 ./scripts/run.sh play hidden log 25000
```

The differ prints max |difference|, max **ULP** (how far apart the worst channel
is in its own storage format), and the count of differing channels per pass.
`--tolerance <x>` / `--max-ulp <N>` make it exit non-zero, `--only a,b,c` narrows
it to some passes. Other knobs the harness answers to:

| | | |
| --- | --- | --- |
| `ENGINE_DITTO_SR_DIFF_FRAMES=<1..12>` | run more or fewer frames (default 3) | 1 = `reset`, no history; 12 = the soak for whether a difference grows |
| `ENGINE_DITTO_SR_DIFF_DEBUGVIEW=<n>` | run upstream's debug views in both variants | 2 the new frame's share, 3 the stability level, 4 `t-1` / `cut` / confidence — the way to ask *which* intermediate diverges |
| `ENGINE_DITTO_SR_DIFF_INPUTS=1` | also dump the synthetic inputs | files the differ ignores; for when the harness itself is suspect |

Worth knowing before reading a failure:

* **Inputs are synthetic, not the live frame.** The frame's colour / depth /
  velocity are render-pass attachments whose layout the frame graph owns;
  reading them from a transient command buffer means transitioning them out and
  back, and an image that has never been transitioned has layout `UNDEFINED`,
  which is not a legal restore target. Synthetic inputs are also the better
  check: fixed, reproducible, and able to put deep HDR, hard depth steps and
  large motion in front of every branch regardless of where the player is parked.
* The chain per variant is `convert -> motion -> upscale -> sharpen`, run over
  every frame so the upscale blends against the history the *previous* frame
  wrote. History and stability are **output-sized** (that is where the upscale
  writes them, and `sharpen` fetches them by output pixel) — a render-sized
  history reads as zeros out of bounds and looks like a port bug.
* Both variants get their own output images; the GLSL side writes the `[1]`
  images so it can never clobber the HLSL side's.
* Every declared binding is written, including the ones a pass never reads —
  the validation layer flags any descriptor the SPIR-V touches. Unused ones get
  a dummy image.
* `vulkanClearColorImage` restores `img->layout`, which for a fresh image is
  `UNDEFINED`; the harness clears its own scratch images instead.

### How close is close enough

Measured over the full chain with history feedback (1280x720 render →
2560x1440 output, both history formats, CAS / RCAS / fused, the default 3
frames):

| | | |
| --- | --- | --- |
| `convert`, `motion`, `change`, `exposure` | **bit-identical** | 6.5 M channels each, auto-exposure and change reductions included |
| `mom` | bit-identical | 7.4 M channels each |
| `stab` | 1 code (1/255) of 7.4 M at 12 frames | a `cut` threshold flipping |
| `hist` RGBA16F | 103–245 channels of 14.7 M, **every one exactly 1 f16 ULP** (2⁻¹¹) | 0.0007 % of the channels |
| `hist` RGB10A2 | 4 pixels of 3.7 M, each one 10-bit code | decoded to its fields, so the number means what it says |
| `sharpen` / `fused` output | 13–175 pixels of 3.7 M; worst 112 f16 ULP (≈10 % relative), 2–4 ULP at the ceiling pixels | each of those sits within 3 px of a history pixel that differs |
| frame 1 (`reset`, no history) | **bit-identical everywhere** | upscale, history, stability, sharpen alike |

The last row locates the whole residual: with no history to read, the upscale is
bit-exact, so the difference lives in the temporal feedback and nowhere else —
it is born in the blend, and `sharpen` only inherits it.

Three checks say that residual is the two compilers' last bit rather than a port
bug:

* **The count is the signature of one ULP.** A 1-fp32-ULP difference flips the
  f16 rounding of a stored value about once in 2¹³, so if every pixel differed
  ~1800 of 14.7 M channels would move. 103–245 moved. Had the underlying
  difference been 1e-4 relative, millions would have.
* **Inverting the encode puts it back to one ULP.** The worst output pixels read
  ~3·10⁴ because `dec()` divides by `1 - max3(t)`, which is ~3.3e-4 there: a
  1-ULP difference in the encoded value is worth ~1e-3 relative *after* that
  division. Undoing the division puts the underlying `shown` within ~1e-7 of the
  reference — one fp32 ULP. The upscale's `toLin()` divides by the same
  near-zero term, which is where a last bit is most visible.
* **Neither side moves on its own.** The GLSL port is bit-identical to itself
  built with and without `glslc -O`; the HLSL is bit-identical to itself at `-O0`
  and `-O3`. So the gap is the front-ends, not an optimiser getting lucky.

* **The colour output is the state's difference, amplified twice.** Every
  differing output pixel sits within 3 px of a differing history pixel, and two
  of upstream's own formulas have steep slopes: `sharpen`'s weight is
  `-sqrt(saturate(min(mn, 1 - mx) / mx)) * k`, which has infinite slope where the
  local luma range touches black or white, and `dec()` divides by `1 - max3(t)`.
  So one history step becomes a visible few percent at a dozen isolated pixels.
  `sharpen.comp` itself is bit-identical whenever its inputs are — the amplification
  is upstream's, not the port's.

And it does not grow: `ENGINE_DITTO_SR_DIFF_FRAMES=12` reports the same few
hundred channels and the same 1-ULP worst case as 3 does (239 → 245 → 103, with
one stability pixel stepping by 1/255). That is the check a temporal filter
actually needs — it feeds its own output back, so a divergence that doubled each
frame would be a real bug even at one ULP.

So the gate is on the **state the upscale recirculates** — history, stability,
moments — where no channel may differ by more than one ULP of its storage
format:

```bash
python3 scripts/dittosr_diff.py /tmp2/dittosr --only hist,stab,mom --max-ulp 1
```

The colour output is a derived view and is read, not gated: a dozen amplified
pixels out of 3.7 M is what upstream's limiter does with a last bit. Everything
the upscale does not touch — `convert`, `motion`, `change`, `exposure` — stays at
exactly 0, as does the whole chain with `reset`.

### Open (still): a rare nondeterministic channel on the GLSL side

Comparing two runs of the same scenario against each other (not HLSL against
GLSL) showed the port is not bit-reproducible:

```
run A vs run B, same command, fused scenario:
  glsl  mom_h10 1 channel,  mom_h16 1,  fused_h16 1     differing
  hlsl  nothing differing at all
```

About one channel in 44 M, in the images the GLSL upscale writes, while the HLSL
side is bit-stable run to run. When it lands on the output it is not small
either, and the *shape* of the wrong value is the clue:

| | | |
| --- | --- | --- |
| `mom_h16` y=1279 x=343 `.x` | 0.2622 (run A, = HLSL) vs **0.00102** (run B) | the moments' `.x` is `mix(pm.x, m1.x, wM)` — `pm` is last frame's moments |
| `mom_h10` y=1343 x=1503 `.x` | 0.2661 (= HLSL) vs **0.01663** | |
| `fused_h16` y=371 x=1375 `.b` | 0.1547 (= HLSL) vs **1.4e-05** | |

The wrong values are all near **zero** — what the harness clears the images to.
That shape is what a *lagging clear* looks like: a `vkCmdClearColorImage` that
has not landed yet, landing on top of texels a compute pass already wrote.

**A bug of exactly that shape was found and fixed** — see *The clear was never
ordered* below. It is the right mechanism and it was a real, engine-wide
mis-synchronization, but it is **not proven** to be this flake: the flake did not
reproduce in ~20 repeat runs afterwards (fused / CAS / RCAS, 3 and 12 frames),
and it was not reproducible in the ~14 runs before the fix either. Treat the
flake as still open, and re-run the check below after any change to the clear or
barrier paths.

#### The clear was never ordered (`stageFlagsForLayout`)

`stageFlagsForLayout()` in `VulkanImage.cpp` mapped both transfer layouts to
`COPY_BIT | BLIT_BIT`. But `vkCmdClearColorImage` executes at
`VK_PIPELINE_STAGE_2_CLEAR_BIT`, which the spec keeps **outside** `COPY|BLIT`
(`ALL_TRANSFER` = `COPY|BLIT|RESOLVE|CLEAR`). So the pair of barriers that
`vulkanClearColorImage()` / the harness's `clearToGeneral()` emit around a clear
did not name the stage the clear runs at:

* the barrier *into* `TRANSFER_DST_OPTIMAL` had a destination scope of `COPY|BLIT`,
  so the layout transition's implicit write was never ordered before the clear;
* the barrier *out* had a source scope of `COPY|BLIT`, so it never waited for the
  clear.

Syncval caught it independently, as a genuine `SYNC-HAZARD-WRITE-AFTER-WRITE` on
`image WeatherMaskA` at frame 0 — i.e. this was hurting ordinary rendering, not
just the harness:

> `vkCmdClearColorImage(): WRITE_AFTER_WRITE hazard detected. … The current
> synchronization allows VK_ACCESS_2_TRANSFER_WRITE_BIT accesses at
> COPY_BIT|BLIT_BIT, but to prevent this hazard, it must allow these accesses at
> CLEAR_BIT.`

The transfer layouts now map to `COPY|BLIT|RESOLVE|CLEAR` (= `ALL_TRANSFER`), and
that hazard is gone. Note the harness's own chain was *incidentally* protected:
`runScenario` follows its clears with a global `TRANSFER_TO_SHADER` barrier whose
source stage is `TRANSFER_BIT` — which *is* `ALL_TRANSFER` (both are `0x1000`)
and so does cover clears. Other call sites had no such backstop.

#### Syncval cannot see this harness — do not plan around it

The earlier note here proposed synchronization validation as the next step. It
does not work for the DittoSR port, and this was measured rather than assumed:

* **Control experiment.** Deleting the `COMPUTE_TO_COMPUTE` barrier between the
  GLSL upscale and the GLSL sharpen — a real, load-bearing barrier — produced
  *zero* syncval reports and *zero* change in the output. Syncval resolves image
  accesses from the declared descriptor, and the GLSL port reaches every image
  through the engine's bindless `textures[]` / `storageImages[]` arrays with a
  push-constant index, so it cannot tell which image a pass touches.
* It also cannot see the HLSL variant's per-image descriptors well enough to help
  here, and the harness is insensitive to missing barriers in general.

So a clean syncval run over the harness is **not** evidence of anything. Syncval
is still worth running for the rest of the engine — that is how the clear bug
above surfaced.

Enabling it (no code change; the engine's validation callback now prints the
message id so a fatal one can be muted):

```bash
cat > /tmp2/vk_sync.txt <<'EOF'
khronos_validation.validate_sync = true
khronos_validation.syncval_full_validation = true
khronos_validation.report_flags = error,warn
khronos_validation.enable_message_limit = false
EOF
TERM=xterm VK_LAYER_SETTINGS_PATH=/tmp2/vk_sync.txt \
  ./scripts/run.sh play hidden log 90000
```

Syncval hazards are reported as validation *errors*, which this engine treats as
fatal, so one pre-existing hazard stops the run before it reaches the code under
study. Mute the known ones by id (`khronos_validation.message_id_filter =
SYNC-HAZARD-WRITE-AFTER-READ,…`) to get past them. As of writing there is a
pre-existing, unrelated `SYNC-HAZARD-WRITE-AFTER-READ` on a swapchain image
layout transition after `vkAcquireNextImageKHR` that still needs fixing.

#### Re-running the determinism check

```bash
./scripts/sweep-dittosr.sh "ENGINE_DITTO_SR_DIFF_FUSED=1" fused 6
```

Runs a scenario N times and byte-compares every dump against the first; any line
printed is a nondeterministic channel. Note that removing a barrier does *not*
show up here, so this detects flake, not missing synchronization.

## Upstream's runtime defaults

`dittosr.h`'s `DittoSettings` is the shipping table the engine's host code
copies (`VulkanDittoSrChain.cpp`'s `Settings` + `fillConstants()`; the harness's
`fillConstants` uses other values on purpose, to light up branches). The derived
numbers — the ratio-dependent `width`, `shareFar`, `antiShimmer`,
`historySharpen` and `frameWeight` ramps — are reproduced from
`src/constants.h`'s `ditto_fill_constants()`.

| | | | |
| --- | --- | --- | --- |
| `sharpness` | 0.6 | at rest 0 soft, 0.6 as reconstructed, 1 sharpened | fed from `rendererGetCasStrength()`, clamped to [0, 1] |
| `sharpenMode` | 0 | 0 CAS, 1 RCAS (the sharpen pass always runs), 2 off (the upscale writes the output) | at CAS's own default 0.6 upstream promotes it to 2 and skips the pass |
| `fusedSharpen` | 1 | the upscale sharpens, no separate pass | applied while `sharpenMode` is still 0 and the ratio ≤ 2.55 |
| `antiShimmer` | -1 | by the ratio: 0.6 up to 2×, 0.45 from 3× | |
| `motionGamma` | 1.5 | the history clip width while moving | |
| `motionShare` | 0.15 | the new frame's base share while moving | |
| `motionMinMax` | 0 | hold the box within the samples' min/max while moving | 0 is current; it was 1 up to 0.6.9 |
| `stabStep` | 0.34 | the stability level's step up per frame a sample lands near | |
| `shareFar` / `shareNear` | 0.2 / 3.0 | the new frame's share where no sample landed near / did | `shareFar` × (1 − 0.5·hr) |
| `conf` | 0.05 | the confidence the narrow estimate is taken alone from | originally 0.3 |
| `mvSign` | 1 | folded into `mvScale`'s sign, not a constant of its own | |
| `ratio[4]` | 0 | 0 = FSR 3.1's 1.5 / 1.7 / 2 / 3 for the quality modes | so the FSR render-resolution helper serves both |
| `upBits` | 147 | `tempBox` 1 + `linBlend` 2 + blend-alone 16 + `upThinLock` 128 | |

## What's left before it's usable

Phased with acceptance criteria in `plans/dittosr-upscaler.md`.

1. ~~**Host code.**~~ Done — `VulkanDittoSrChain.cpp`, written against
   `VulkanImage` + the bindless pools. Upstream's `src/dittosr_vk.cpp` is not
   vendored and is not wanted: it allocates its own `VkImage`/`VkDeviceMemory`
   and does its own layout transitions, all of which fight the engine's resource
   manager. The HLSL passes stay in the tree purely as the harness reference.
2. ~~**Inputs.**~~ Done — the same set FSR already gets, with the reactive mask
   and the sky / reflection velocity fill hoisted into `UpscalerPrep`. FSR's
   jitter formulas stay the implementation for both providers.
3. ~~**A provider axis.**~~ Done — `RendererUpscalerProvider` (FSR / DITTO) with
   `rendererSet/GetUpscalerProvider()` in `Renderer.h/.cpp`, persisted as the
   `upscalerProvider` setting, and one `rendererGetUpscaledColor()` in place of
   the three `vulkanFsrPassGetOutput()` call sites (bloom ×2, final). The mode
   row in the graphics settings is now "Upscale Mode" behind a new "Upscaler"
   row; `ENGINE_DITTO_SR` survives as a developer override of the stored
   provider (non-zero = DittoSR, `0` = FSR, unset = the setting). The ratios and
   the jitter are not a problem: DittoSR answers the quality modes with FSR 3.1's
   own on purpose (`ditto_ratio_from_quality`, `ditto_jitter_phase_count`,
   `ditto_jitter_offset` in `dittosr.h` are all "the FSR 3.1 formulas for the
   upscale queries"), so `vulkanFsrGetRenderResolution()` and the jitter helpers
   serve both providers unchanged — see *Provider plumbing* for the seams.
4. ~~**Measure.**~~ Done — see *Measurements* below. DittoSR's own numbers say it
   is sharper than FSR in motion but **worse on dense foliage at rest**, which is
   this game's dominant case; the parked-camera measurement confirms the
   regression and finds no compensating sharpness gain.

## Provider plumbing

Where the two providers meet the engine, and what each seam costs:

| Seam | Implementation |
| --- | --- |
| Ratio axis | `RendererUpscalerMode` unchanged; one list for both providers. A switch therefore needs no resize and no swapchain recreate. |
| Render size | `rendererUpdateRenderDimensions()` → `vulkanFsrGetRenderResolution()` for both (the formulas are identical). |
| Jitter | `rendererGetJitterPhaseCount()` / `rendererGetJitterOffset()` → FSR's helpers for both. `CameraSystem` and the chain ask at the same phase index, so the chain's `dc.jit` is what the camera really applied. |
| Output | `rendererGetUpscaledColor()` — the active provider's image, and only while that provider runs. |
| History reset | Chain: `wasEnabled` + `mode` + `camera->frameIndex <= 2` + `swapchainCreated`. FSR: `contextJustCreated` \|\| `frameIndex <= 2` \|\| `!fsrWasRunning`. |
| Sharpening | The `aaCasStrength` slider feeds both. FSR uses RCAS inside its dispatch (range 0–1.5, 1.0 = AMD reference max); DittoSR uses its CAS, clamped to 1.0, and skips the sharpening pass at its own 0.6 default. The GUI row's kernel name follows the provider ("Sharpening — RCAS / CAS") so the label does not lie; the top of the slider's range is FSR-only. |
| TAA | Mutual exclusion is on the ratio axis, so it is provider-agnostic (`rendererSetAAMode` / `rendererSetUpscalerMode` force each other off). |
| Settings | `upscalerProvider` (0 = FSR, 1 = DittoSR), declared in the `Settings.cpp` template — every key must be there or `settingsGetDouble` asserts. |

The DittoSR pipelines and constants UBO are built at boot whether or not the
provider is DittoSR (four compute pipelines), so a settings switch never creates
a pipeline mid-frame.

## Measurements

One vantage point — the parked camera, dense grass, 2560×1440 output, upscaler
Quality (1706×960 render), `aaCasStrength` 55%, weather off, props wind frozen,
`ENGINE_HIDE_GUI=1` (the fps counter would otherwise be part of every frame
difference). Harness overrides for the three configurations:
`ENGINE_UPSCALER_MODE`, `ENGINE_UPSCALER_PROVIDER`, `ENGINE_TAA_ENABLED`.

| | temporal difference at rest | sharpness (mean \|Laplacian\|) | pass ms | frame total ms |
| --- | --- | --- | --- | --- |
| TAA (native 2560×1440) | 1.46 | 1547 | 0.196 | 4.86 |
| FSR Quality | 1.51 | 1550 | 0.650 | 3.38 |
| DittoSR Quality | **2.39** | 1559 | **0.367** | **3.11** |

What the numbers say:

* **Less stable at rest.** DittoSR's frame-to-frame difference at a static
  camera is ~1.6× FSR's and TAA's. It is not the grass moving: freezing the
  blade wind as well (`ENGINE_GRASS_WIND=0`) changes nothing, and the grass rows
  alone give 2.01 against FSR's 1.13 / TAA's 1.04. The sky rows (no geometry)
  give 1.10 against 0.62 / 0.91, so the excess is the reconstruction, not the
  scene.
* **Not sharper.** Sharpness is within 1% of the other two and gradient energy
  is slightly lower — so the extra instability buys nothing here. The excess
  difference survives a 2×2 box blur unchanged (as does everyone's), so it is
  coherent crawl rather than per-pixel noise.
* **Cheaper.** About half FSR's pass cost, and the cheapest frame overall —
  though that is also the least stable one.
* **Motion is unmeasured.** Under a scripted pan (`ENGINE_TAA_GHOST_PAN=25`) the
  screenshot schedule is not frame-locked, so each run sweeps a different angle
  and shimmer_check measures the camera motion itself. Visual inspection shows no
  ghosting from any provider. A real motion A/B needs a capture trigger tied to
  the pan angle.

So DittoSR is a genuine speed option and a genuine quality trade: it is shipped
as an opt-in provider, not the default.
