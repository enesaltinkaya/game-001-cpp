#!/usr/bin/env python3
"""Diff the HLSL reference against the GLSL port for the DittoSR passes.

ENGINE_DITTO_SR_DIFF=<dir> makes the engine run both variants over the same
synthetic inputs and dump each output raw (see
c-engine/renderer/vulkan/pass/dittosr/VulkanDittoSrPass.cpp). This reads that
directory's manifest and reports, per pass, how far apart the two are.

They should be identical up to what the two compilers do to transcendentals and
reassociation, so the interesting number is the worst single channel, not the
mean: one huge outlier is a port bug, a small spread everywhere is precision.
The `max ULP` column says how far apart the worst channel is **in its own
storage format** — one step of the RGBA16F / RGB10A2 / R8G8 it was written as —
which is the number the upscale's gate is set in.

    python3 scripts/dittosr_diff.py /tmp2/dittosr
    python3 scripts/dittosr_diff.py /tmp2/dittosr --max-ulp 1   # the upscale's gate
    python3 scripts/dittosr_diff.py /tmp2/dittosr --tolerance 1e-3
"""

import argparse
import os
import sys

import numpy as np

# The formats the harness dumps, as the manifest names them: the raw dtype to
# read them as, and how many channels that raw unit holds.
#
# The RGB10A2 history is decoded into its four fields rather than compared as a
# packed word: a packed-word difference of 1048576 means nothing to a reader,
# while "one channel moved by one 10-bit code" is the claim actually being
# tested (and is what --max-ulp counts).
FORMATS = {
    "R8_UNORM":            ("u8", 1),
    "R8G8_UNORM":          ("u8", 2),
    "R8G8B8A8_UNORM":      ("u8", 4),
    "A2B10G10R10_UNORM_PACK32": ("u4", 1),
    "R16_SFLOAT":          ("f2", 1),
    "R16G16_SFLOAT":       ("f2", 2),
    "R16G16B16A16_SFLOAT": ("f2", 4),
    "R32_SFLOAT":          ("f4", 1),
    "R32G32_SFLOAT":       ("f4", 2),
    "R32G32B32A32_SFLOAT": ("f4", 4),
}

DTYPES = {"u8": np.uint8, "u4": np.uint32, "f2": np.float16, "f4": np.float32}

# The integer type the same width as each raw unit, for bit-level comparisons.
INTS = {"u8": np.uint8, "u4": np.uint32, "f2": np.uint16, "f4": np.uint32}


def float_ulp(a, b, bits):
    """ULP distance between two arrays of raw float bit patterns.

    IEEE bit patterns ordered as sign-magnitude are not monotonic across zero,
    so flip to a linear order first: negatives get all bits inverted, positives
    get the sign bit set. Then the integer difference is the ULP count."""
    dtype = INTS["f4" if bits == 32 else "f2"]
    sign = np.array(1, dtype=dtype) << np.array(bits - 1, dtype=dtype)
    mask = (sign << np.array(1, dtype=dtype)) - np.array(1, dtype=dtype)

    def order(v):
        v = v.astype(dtype)
        return np.where(v & sign, (~v) & mask, v | sign)

    return np.abs(order(a).astype(np.int64) - order(b).astype(np.int64))


# How each format counts "one unit apart": the last bit of its own float, or
# one code of its integer field.
ULP_UNITS = {
    "R8_UNORM":            ("code", 0),
    "R8G8_UNORM":          ("code", 0),
    "R8G8B8A8_UNORM":      ("code", 0),
    "A2B10G10R10_UNORM_PACK32": ("code", 0),
    "R16_SFLOAT":          ("float", 16),
    "R16G16_SFLOAT":       ("float", 16),
    "R16G16B16A16_SFLOAT": ("float", 16),
    "R32_SFLOAT":          ("float", 32),
    "R32G32_SFLOAT":       ("float", 32),
    "R32G32B32A32_SFLOAT": ("float", 32),
}


def ulp_distance(fmt, a, b):
    """How far apart two loaded images are, in units of their storage format:
    one step of the float format for the SFLOATs, one code for the UNORMs (one
    10-bit code, or one 2-bit code, per field for the packed history)."""
    kind, bits = ULP_UNITS[fmt]
    if kind == "float":
        return float_ulp(a, b, bits)
    return np.abs(a - b)


def load(path, width, height, fmt):
    """Returns (values, ulp_codes): the decoded floats for the value columns,
    and each channel's storage code (the integer the format really stores), so
    the ULP column can count codes rather than value."""
    if fmt not in FORMATS:
        raise ValueError(f"{path}: the manifest lists an unknown format {fmt!r}")
    kind, channels = FORMATS[fmt]
    data = np.fromfile(path, dtype=DTYPES[kind])
    expect = width * height * channels
    if data.size != expect:
        raise ValueError(f"{path}: {data.size} values, expected {expect} ({width}x{height}x{channels})")
    if fmt == "A2B10G10R10_UNORM_PACK32":
        u = data.reshape(height, width).astype(np.uint32)
        codes = np.stack([(u & 0x3FF), ((u >> 10) & 0x3FF), ((u >> 20) & 0x3FF), (u >> 30)], axis=-1)
        scale = np.array([1023.0, 1023.0, 1023.0, 3.0])
        return codes.astype(np.float64) / scale, codes.astype(np.int64)
    values = data.reshape(height, width, channels).astype(np.float64)
    if kind in ("f2", "f4"):
        raw = data.view(INTS[kind]).reshape(height, width, channels)
        return values, raw
    # UNORM: report the normalised value (comparable with the float passes) and
    # keep the raw code for the ULP column.
    raw = data.reshape(height, width, channels).astype(np.int64)
    return values / float(np.iinfo(DTYPES[kind]).max), raw


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir", help="the ENGINE_DITTO_SR_DIFF directory")
    ap.add_argument("--tolerance", type=float, default=None,
                    help="exit non-zero if any pass exceeds this worst-case absolute difference")
    ap.add_argument("--max-ulp", type=int, default=None, metavar="N",
                    help="exit non-zero if any channel differs by more than N units of its own "
                         "storage format (the upscale's state - hist / stab / mom - is gated at 1)")
    ap.add_argument("--only", default=None, metavar="a,b,c",
                    help="report and gate only the passes whose name contains one of these "
                         "substrings (e.g. hist,stab,mom: what the upscale recirculates)")
    ap.add_argument("--verbose", action="store_true", help="print the worst pixel of each pass")
    args = ap.parse_args()

    manifest = os.path.join(args.dir, "manifest.txt")
    if not os.path.isfile(manifest):
        print(f"no manifest at {manifest}", file=sys.stderr)
        return 2

    entries = {}
    for line in open(manifest):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        name, w, h, fmt = line.split()
        entries[name] = (int(w), int(h), fmt)

    # "dittosr_<variant>_<pass>[_<tag>].raw" — the pass name may itself carry
    # underscores (hist_h10, stab_h16, ...), so the key is everything after the
    # variant.
    def key_of(name):
        parts = name.split("_")
        if len(parts) < 3 or parts[0] != "dittosr" or parts[1] not in ("hlsl", "glsl"):
            return None, None
        if not name.endswith(".raw"):
            return None, None
        return "_".join(parts[2:])[:-4], parts[1]

    by_key = {}
    for name, (w, h, fmt) in entries.items():
        key, variant = key_of(name)
        if key:
            by_key.setdefault(key, {})[variant] = (name, w, h, fmt)

    passes = sorted(by_key)
    if args.only:
        wanted = [s.strip() for s in args.only.split(",") if s.strip()]
        passes = [p for p in passes if any(s in p for s in wanted)]
    if not passes:
        print("the manifest lists no pass outputs", file=sys.stderr)
        return 2

    worst_overall = 0.0
    worst_ulp = 0
    failed = []
    print(f"{'pass':<16} {'max |d|':>12} {'max ULP':>8} {'differing':>12} {'of':>10}")
    print("-" * 62)
    for p in passes:
        pair = by_key[p]
        if "hlsl" not in pair or "glsl" not in pair:
            print(f"{p:<16} skipped (one of the two variants is missing)")
            continue
        hlsl, w, h, fmt = pair["hlsl"]
        if pair["glsl"][1:3] != (w, h):
            print(f"{p:<16} size mismatch {pair['glsl'][1:3]} vs {(w, h)}")
            failed.append(p)
            continue
        a, ra = load(os.path.join(args.dir, hlsl), w, h, fmt)
        b, rb = load(os.path.join(args.dir, pair["glsl"][0]), w, h, fmt)

        # NaN == NaN is False; treat matching NaNs as equal so a shared NaN does
        # not read as a difference.
        diff = np.abs(a - b)
        both_nan = np.isnan(a) & np.isnan(b)
        diff[both_nan] = 0.0
        one_nan = np.isnan(a) ^ np.isnan(b)
        diff[one_nan] = np.inf

        ulp = ulp_distance(fmt, ra, rb)
        ulp[both_nan] = 0
        ulp[one_nan] = np.iinfo(np.int64).max

        n_bad = int(np.count_nonzero(diff))
        max_d = float(diff.max()) if diff.size else 0.0
        max_u = int(ulp.max()) if ulp.size else 0
        worst_overall = max(worst_overall, max_d)
        worst_ulp = max(worst_ulp, max_u)
        print(f"{p:<16} {max_d:>12.6g} {max_u:>8} {n_bad:>12} {diff.size:>10}")

        if args.verbose and diff.size:
            idx = np.unravel_index(int(np.argmax(diff)), diff.shape)
            print(f"{'':<16} worst at y={idx[0]} x={idx[1]} ch={idx[2]}: "
                  f"hlsl={a[idx]:.6g} glsl={b[idx]:.6g}")
        if args.tolerance is not None and max_d > args.tolerance:
            failed.append(p)
        if args.max_ulp is not None and max_u > args.max_ulp:
            failed.append(p)

    if failed:
        print(f"\nover tolerance: {', '.join(sorted(set(failed)))}", file=sys.stderr)
        return 1
    if args.tolerance is not None or args.max_ulp is not None:
        print(f"\nwithin limits (worst {worst_overall:g} absolute, {worst_ulp} ULP)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
