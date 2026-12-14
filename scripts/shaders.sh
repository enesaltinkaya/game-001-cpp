#!/bin/bash

# if there no shaders directories, exit
if ls data/pak_*/shaders 1> /dev/null 2>&1; then
    :
else
    return 0
fi

doFullCompile=0

function compile () {
    includeDir=$(echo $2 | cut -d'/' -f1-3)/shaders/includes
    if [[ $RELEASE == 1 ]]; then
        echo "compiling optimized $3"
        glslc -O -fpreserve-bindings $2 -o $3 -I ${includeDir}
    else
        echo "compiling $3"
        glslc $2 -o $3 -I ${includeDir}
    fi
}

function checkShader () {
    shaderPath=$1
    fileName="$(basename $shaderPath)"

    if [[ $RELEASE == 1 ]]; then
        spvDir="$(dirname $shaderPath)/spv"
        spvFileName="$fileName.spv.release"
    else
        spvDir="$(dirname $shaderPath)/spv"
        spvFileName="$fileName.spv.debug"
    fi
    spvFullPath="$spvDir/$spvFileName"
    mkdir -p $spvDir

    if [ ! -f $spvFullPath ]; then
        compile "$fileName" "$shaderPath" "$spvFullPath"
        return
    fi

    sourceLastModified=$(date -r $shaderPath +%s)
    spvLastModified=$(date -r $spvFullPath +%s)

    if [ "$sourceLastModified" -gt "$spvLastModified" ] || [ $doFullCompile == 1 ]; then
        compile "$fileName" "$shaderPath" "$spvFullPath"
    fi
}

md5=($(tar -cf - data/pak_*/shaders/includes | md5sum))
tmpFile="${SCRIPTS_TMP}/includeShadersMD5"
if [ ! -f "$tmpFile" ]; then
    doFullCompile=1
    touch $tmpFile
    echo $md5 > $tmpFile
else
    savedMD5=$(cat $tmpFile | xargs)
    if [ "$savedMD5" != "$md5" ]; then
        doFullCompile=1
        echo $md5 > $tmpFile
    fi
fi

readarray -t vertexShaders < <(find ./data/pak_*/shaders -name "*.vert")
for i in "${vertexShaders[@]}"
do
    [ -n "$i" ] && checkShader "$i"
done

readarray -t fragShaders < <(find ./data/pak_*/shaders -name "*.frag")
for i in "${fragShaders[@]}"
do
    [ -n "$i" ] && checkShader "$i"
done

readarray -t compShaders < <(find ./data/pak_*/shaders -name "*.comp")
for i in "${compShaders[@]}"
do
    [ -n "$i" ] && checkShader "$i"
done

readarray -t tese < <(find ./data/pak_*/shaders -name "*.tese")
for i in "${tese[@]}"
do
    [ -n "$i" ] && checkShader "$i"
done

readarray -t tesc < <(find ./data/pak_*/shaders -name "*.tesc")
for i in "${tesc[@]}"
do
    [ -n "$i" ] && checkShader "$i"
done

# ── HLSL (DittoSR) ──────────────────────────────────────────────────────────
# DittoSR's temporal passes ship as HLSL and are compiled to SPIR-V by the
# vendored DXC (cpp-thirdparty/dxc; it finds libdxcompiler.so through
# $ORIGIN/../lib, so its bin/ + lib/ layout must stay together).
#
# The -fvk-*-shift binding conventions and -D DITTO_VK=1 must stay in sync
# with the engine's host-side descriptor setup — see
# c-engine/renderer/vulkan/pass/dittosr/.
#
# Variants mirror upstream build.bat's SPIR-V matrix, trimmed to what the
# engine dispatches: the HDR target's output format (rgba16f) and both history
# formats (rgb10a2 is DittoSR's default, rgba16f the fallback it uses when
# RGB10A2 is not a storage format on the GPU). -O3 in both configurations:
# upstream only ever builds -O3, and matching it keeps A/B comparisons honest.
DXC=/home/enes/Projects/c/cpp-thirdparty/dxc/bin/dxc
DXC_ARGS=(-nologo -spirv -fspv-target-env=vulkan1.1
          -fvk-b-shift 0 0 -fvk-t-shift 10 0 -fvk-u-shift 20 0 -fvk-s-shift 30 0
          -D DITTO_VK=1 -T cs_6_0 -E main -O3)

# checkHlsl <shader-path> <out-name> [extra -D defines...]
# Rebuilds when the shader, or any .hlsli beside it, is newer than the .spv.
function checkHlsl () {
    shaderPath=$1
    outName=$2
    shift 2

    shaderDir="$(dirname "$shaderPath")"
    if [[ $RELEASE == 1 ]]; then
        spvFullPath="$shaderDir/spv/$outName.spv.release"
    else
        spvFullPath="$shaderDir/spv/$outName.spv.debug"
    fi

    newest=$(date -r "$shaderPath" +%s)
    for inc in "$shaderDir"/*.hlsli; do
        [ -f "$inc" ] || continue
        m=$(date -r "$inc" +%s)
        if [ "$m" -gt "$newest" ]; then newest=$m; fi
    done

    if [ -f "$spvFullPath" ] && [ "$newest" -le "$(date -r "$spvFullPath" +%s)" ]; then
        return 0
    fi

    mkdir -p "$shaderDir/spv"
    echo "compiling hlsl $spvFullPath"
    "$DXC" "${DXC_ARGS[@]}" "$@" "$shaderPath" -Fo "$spvFullPath"
}

DITTO_SR=data/pak_0_engine/shaders/pass/dittosr
if [ -d "$DITTO_SR" ]; then
    checkHlsl "$DITTO_SR/convert.hlsl" convert
    checkHlsl "$DITTO_SR/motion.hlsl"  motion
    # The upscale always carries the anti-shimmer (its strength 0 turns it off
    # at runtime), once per history format.
    checkHlsl "$DITTO_SR/upscale.hlsl" upscale_h10_rgba16f \
        -DANTI_SHIMMER=1 -D'HISTFMT="rgb10a2"' -D'OUTFMT="rgba16f"'
    checkHlsl "$DITTO_SR/upscale.hlsl" upscale_h16_rgba16f \
        -DANTI_SHIMMER=1 -D'HISTFMT="rgba16f"' -D'OUTFMT="rgba16f"'
    checkHlsl "$DITTO_SR/sharpen.hlsl" sharpen_rgba16f -D'OUTFMT="rgba16f"'
fi
