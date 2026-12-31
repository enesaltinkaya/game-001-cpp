# Headless Runs (Hidden Window, Silent Audio)

The user works on this machine while coding agents boot the game, so an
automated run must not map a window over their screen, steal input focus, or
open an audio device. Two env vars do that; `run.sh` / `dev_run.sh` set both
when you pass the `hidden` token.

## Env vars

| Var | Read in | Effect |
| --- | --- | --- |
| `ENGINE_HIDDEN_WINDOW` | `createWindow()` in `c-engine/ecs/system/window/SDLWindowSystem.cpp` | adds `SDL_WINDOW_HIDDEN` to the create flags, so the window is never mapped and never focused. Logs `windowSystem: window hidden (ENGINE_HIDDEN_WINDOW)`. |
| `ENGINE_SOUND_DISABLED` | `SoundSystem::added()` in `c-engine/ecs/system/sound/SoundSystem.cpp` | builds no SoLoud mixer and opens no audio device. `soundPlay`, `soundStop` and the `settingsSaved` volume sync become no-ops; samples still load so no caller has to care. Logs `soundSystem: ENGINE_SOUND_DISABLED is set, no mixer is built and the run stands silent`. |

Both are read once per process and cached. Unset, empty, or `0` means off.

## The `hidden` token

`scripts/run.sh` and `scripts/dev_run.sh` scan the whole command line for the
word `hidden`, export both vars, and drop the token from the arguments. Its
position does not matter:

```bash
./scripts/run.sh play hidden screenshot /tmp2/shot.jpg   # gameplay, one frame
./scripts/run.sh play hidden log 8000                    # gameplay, 8 s of log
./scripts/run.sh hidden screenshot /tmp2/menu.jpg        # main menu
ENGINE_HIDDEN_WINDOW=1 ENGINE_SOUND_DISABLED=1 ./scripts/run.sh play   # by hand
```

`ENGINE_HIDE_GUI=1` (drop HUD, compass, zone and debug GUIs) is independent and
composes with `hidden`.

## Scripted flight

`ENGINE_FLY_TEST_MS=<ms>` drives the flying camera without window input: while
flying is active it holds `W` + `Shift` for that many ms after gameplay load,
then releases both keys. It logs `flyTest: holding W+Shift for <ms> ms` and
`flyTest: released W+Shift after <ms> ms, travelled <m> m to (<x>, <y>, <z>)`, so
a run can fly, stop and keep logging:

```bash
TERM=xterm ENGINE_FLY_TEST_MS=3500 ENGINE_AZGAAR_PROPS_DEBUG=1 \
  ./scripts/run.sh play hidden log 14000
```

It does nothing when unset; real input still wins over it.

## Scripted mouse look

With the orbit camera active, `ENGINE_TAA_GHOST_MOUSE_LOOK=1` feeds synthetic
vertical mouse deltas through the normal left-button drag path. This reproduces
holding mouse button 1 and moving the mouse up/down, including the camera's
orbit around the player and its normal pitch limits. Parked transform saves are
suppressed while the test is active.

```bash
TERM=xterm ENGINE_TAA_GHOST_MOUSE_LOOK=1 \
  ./scripts/run.sh play hidden log 8000
```

## What still works while hidden

- The full Vulkan chain: swapchain, every pass, TAA/FSR, and
  `vulkanScreenshot` / `vulkanSaveImage`. Captured frames are identical to a
  visible run, so a hidden run is a valid visual witness.
- Screenshot runs still exit on their own after the last shot.
- Asset loading, heightmap streaming, physics, navmesh, ECS, Lua.

## What changes

- The window has no input focus, so `input.focused` is false and
  `sdlInputShouldProcess()` returns false. No stray key or mouse events reach
  the run (the parked player and camera stay exactly where the user left them),
  but an input-driven witness has to synthesize events instead of relying on
  the OS.
- A display server is still required: the window exists, it is only unmapped.
  There is no offscreen/`headless` SDL backend in this project.
- Cursor and GUI hover state receive no OS motion events.

## Verification recipe

```bash
TERM=xterm ./scripts/run.sh play hidden screenshot /tmp2/shot.jpg
grep -E "window hidden|ENGINE_SOUND_DISABLED|vulkanScreenshot" \
  build/c-game/data/game.log
```

Expected: both boot lines plus `vulkanScreenshot: saved /tmp2/shot.jpg`, exit
code 0, and a non-empty jpg at the path.
