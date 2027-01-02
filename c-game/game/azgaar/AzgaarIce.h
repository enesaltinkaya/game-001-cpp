#pragma once

#include "Defines.h"
#include <vector>

namespace game {

// Clean an authored closed or implicitly closed X/Y polygon and triangulate it
// with ear clipping. Output points are map-space X/Y pairs; output indices refer
// to those cleaned points. Malformed, degenerate, and self-intersecting outlines
// fail atomically with empty outputs.
bool azgaarIceTriangulatePolygon(const std::vector<float>& pointsPx,
                                 std::vector<float>* outPointsPx,
                                 std::vector<u32>* outIndices);

}  // namespace game
