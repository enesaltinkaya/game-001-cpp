#!/bin/bash
set -e

ROOT="$(dirname "$(realpath "$0")")/.."
clear

export ENGINE_DEBUG=1

"$ROOT/scripts/build.sh"

export ASAN_OPTIONS=symbolize=1:detect_leaks=1:check_initialization_order=1
export ASAN_SYMBOLIZER_PATH=/usr/bin/llvm-symbolizer
export LSAN_OPTIONS=suppressions="$ROOT/scripts/lsan_suppress.txt"

# hidden: run with no window on screen and no audio mixer, so an automated run
# does not steal the display or make noise while the user works elsewhere.
# The token may appear anywhere in the command line:
#   ./scripts/run.sh play hidden screenshot /tmp2/shot.jpg
args=()
for arg in "$@"; do
    if [[ $arg == "hidden" ]]; then
        export ENGINE_HIDDEN_WINDOW=1
        export ENGINE_SOUND_DISABLED=1
    else
        args+=("$arg")
    fi
done
set -- ${args[@]+"${args[@]}"}

if [[ $1 == "renderdoc" ]]; then
    # App-side API (TriggerCapture) via preload; hooks come from the implicit
    # Vulkan layer (required: the engine loads Vulkan entry points through
    # volk dlopen/dlsym, which plain symbol interposition cannot intercept).
    # Both use the same library file, so only one RenderDoc instance maps.
    export LD_PRELOAD=/home/enes/Apps/renderdoc/build/lib/librenderdoc.so
    export ENABLE_VULKAN_RENDERDOC_CAPTURE=1
    # RenderDoc appends /RenderDoc to RENDERDOC_TEMP. Accept the final capture
    # directory too, so setting it to .../RenderDoc does not nest it twice.
    if [[ ${RENDERDOC_TEMP:-} == */RenderDoc || ${RENDERDOC_TEMP:-} == */RenderDoc/ ]]; then
        RENDERDOC_TEMP="${RENDERDOC_TEMP%/}"
        RENDERDOC_TEMP="${RENDERDOC_TEMP%/RenderDoc}"
        export RENDERDOC_TEMP="${RENDERDOC_TEMP:-/}"
    fi
fi

if [[ $1 == "screenshot" ]]; then
    export ENGINE_SCREENSHOT="${2:-/tmp/screenshot.jpg}"
    export ENGINE_SCREENSHOT_COUNT="${3:-1}"
fi

if [[ $1 == "log" ]]; then
    export ENGINE_LOG_TIMEOUT="${2:-5000}"
    export ENGINE_LOG_FILE="${3:-build/c-game/data/game.log}"
fi

# play: skip main menu, go straight to gameplay
# Usage: ./scripts/run.sh play [screenshot|log]
if [[ $1 == "play" ]]; then
    export ENGINE_SKIP_MAIN_MENU=1
    shift
    # fall through to handle screenshot/log sub-args
    if [[ $1 == "screenshot" ]]; then
        export ENGINE_SCREENSHOT="${2:-/tmp/screenshot.jpg}"
        export ENGINE_SCREENSHOT_COUNT="${3:-1}"
    elif [[ $1 == "log" ]]; then
        export ENGINE_LOG_TIMEOUT="${2:-5000}"
        export ENGINE_LOG_FILE="${3:-build/c-game/data/game.log}"
    fi
fi

# export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/nvidia_icd.json
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.json
# export ENGINE_LOG_FPS=1
# export ENGINE_GRASS=0
# export ENGINE_AZGAAR_PROPS_DISABLED=1
# export ENGINE_AZGAAR_IMPOSTOR_NEAR_ONLY_M=100
export ENGINE_SKIP_MAIN_MENU=1
# export ENGINE_TAA_GHOST_DOLLY=1
# export ENGINE_TAA_GHOST_MOUSE_LOOK=1
# export FAST_FLY=1 FAST_FLY_SPEED=1000 FAST_FLY_CELL=72111
export ENGINE_AZGAAR_PLACEHOLDERS=1
"$ROOT/build/c-game/c-game"
