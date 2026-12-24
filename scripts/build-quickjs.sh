#!/bin/bash
set -e
ROOT="$(dirname "$(realpath "$0")")/.."
QUICKJS=/home/enes/Projects/c/cpp-thirdparty/quickjs
if [ ! -f "$QUICKJS/quickjs.c" ]; then
    echo "QuickJS source is missing at $QUICKJS" >&2
    exit 1
fi
JOBS="$(nproc 2>/dev/null || echo 2)"
make -C "$QUICKJS" -j"$JOBS" libquickjs.a
