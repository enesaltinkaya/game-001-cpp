#pragma once

#include "Defines.h"
#include <vector>

namespace game {

struct AzgaarWorld;

struct AzgaarIceMaskStats {
    u32 implemented = 0;
    u32 deferred = 0;
};

// Clean an authored closed or implicitly closed X/Y polygon and triangulate it
// with ear clipping. Output points are map-space X/Y pairs; output indices refer
// to those cleaned points. Malformed, degenerate, and self-intersecting outlines
// fail atomically with empty outputs.
bool azgaarIceTriangulatePolygon(const std::vector<float>& pointsPx,
                                 std::vector<float>* outPointsPx,
                                 std::vector<u32>* outIndices);

// Rasterize valid glacier outlines into the G channel of an RGBA8 world mask.
// The R channel is left untouched so the same texture can retain the sea mask.
AzgaarIceMaskStats azgaarIceRasterizeGlacierMask(const AzgaarWorld* world,
                                                  std::vector<u8>* rgba,
                                                  u32 width,
                                                  u32 height);

}  // namespace game
