#include "azgaar/AzgaarWorld.h"
#include "azgaar/AzgaarIce.h"
#include "azgaar/AzgaarSettlements.h"
#include "azgaar/AzgaarMapDocument.h"
#include "azgaar/AzgaarPack.h"
#include <jansson.h>
#include <cfloat>
#include <map>
#include <math.h>
#include <ctype.h>
#include <algorithm>

namespace game {
static void azgaarHexToRgb(const char* hex, float out[3]);

static bool azgaarDebugPlaceholdersEnabled() {
    const char* enabled = getenv("ENGINE_AZGAAR_PLACEHOLDERS");
    return enabled && atoi(enabled) != 0;
}

static const char* azgaarRecordData(const AzgaarMapRecord* record, u32* outLen) {
    if (!record || record->size == 0u) {
        *outLen = 0u;
        return nullptr;
    }
    *outLen = record->size;
    return record->data;
}

static double jsonNumberOr(json_t* object, const char* key, double fallback) {
    json_t* value = json_object_get(object, key);
    if (!value) return fallback;
    if (json_is_number(value)) return json_number_value(value);
    if (json_is_string(value)) {
        char* end     = nullptr;
        double parsed = strtod(json_string_value(value), &end);
        if (end && end != json_string_value(value)) return parsed;
    }
    return fallback;
}

static const char* jsonStringOr(json_t* object, const char* key, const char* fallback) {
    json_t* value = json_object_get(object, key);
    if (!value || !json_is_string(value)) return fallback;
    return json_string_value(value);
}

static double unitToMeters(const char* unit) {
    if (strcmp(unit, "km") == 0) return 1000.0;
    if (strcmp(unit, "mi") == 0) return 1609.344;
    if (strcmp(unit, "m") == 0) return 1.0;
    if (strcmp(unit, "ft") == 0) return 0.3048;
    return 1.0;
}

void azgaarMapToWorld(const AzgaarWorld* world,
                      float mapX,
                      float mapY,
                      float* outWx,
                      float* outWz) {
    *outWx = -((mapX - static_cast<float>(world->widthPx) * 0.5f) * static_cast<float>(world->metersPerPixel));
    *outWz = -((mapY - static_cast<float>(world->heightPx) * 0.5f) * static_cast<float>(world->metersPerPixel));
}

float azgaarSeaLevelMeters(const AzgaarWorld* world) {
    // Sea level (h = AZGAAR_SEA_LEVEL_HEIGHT) maps to 0 m of land height.
    // Kept as a function so future height offsets/scales can shift it consistently.
    return azgaarHeightToMeters(world, AZGAAR_SEA_LEVEL_HEIGHT);
}

float azgaarHeightToMeters(const AzgaarWorld* world, float h) {
    float exponent = world && world->heightExponent > 0.0 ? static_cast<float>(world->heightExponent) : 1.0f;

    // Land (h >= sea level): 0 m at the coast, rising via the height exponent.
    // FMG uses (h - 18)^exp; we subtract the coast baseline so h=20 maps to 0 m.
    // The first AZGAAR_WATER_BLEND band is smoothed so the coastline isn't a
    // hard cliff where land cells first emerge.
    if (h >= AZGAAR_SEA_LEVEL_HEIGHT) {
        float coastBase = world ? world->heightCoastBaseMeters : 0.0f;
        if (coastBase <= 0.0f) {
            coastBase = powf(AZGAAR_SEA_LEVEL_HEIGHT - AZGAAR_HEIGHT_OFFSET, exponent);
        }
        if (h >= AZGAAR_WATER_BLEND_HIGH)
            return powf(h - AZGAAR_HEIGHT_OFFSET, exponent) - coastBase;
        float t =
            (h - AZGAAR_SEA_LEVEL_HEIGHT) / (AZGAAR_WATER_BLEND_HIGH - AZGAAR_SEA_LEVEL_HEIGHT);
        float landH = powf(h - AZGAAR_HEIGHT_OFFSET, exponent) - coastBase;
        return t * landH;
    }

    // Water (h < sea level): seabed below sea level.  Shelves from 0 m at the
    // coast (h=20) down to -AZGAAR_OCEAN_DEPTH_METERS offshore (h=0).
    float f = (AZGAAR_SEA_LEVEL_HEIGHT - h) / AZGAAR_SEA_LEVEL_HEIGHT;  // 0..1
    return -AZGAAR_OCEAN_DEPTH_METERS * f;
}

// ── SVG river-path parsing (workstream C) ─
// The .map's section 5 is a single SVG blob holding the river centerlines as
// `<path id="riverN" d="M... C...">`.  Section 32 is a JSON array of river
// metadata.  parseRivers() joins them by id and flattens each cubic at 16
// samples into a map-px polyline (world->rivers[].pointsPx).

#define AZGAAR_RIVER_SVG_FLAT 16u

// Bounded substring search (avoids non-portable memmem).  Returns the first
// occurrence of `needle` in hay[0..hayLen) or nullptr.
static const char* azgaarMemFind(const char* hay, u32 hayLen, const char* needle, u32 needleLen) {
    if (!hay || !needle || needleLen == 0u || needleLen > hayLen) return nullptr;
    for (u32 i = 0; i + needleLen <= hayLen; i++) {
        bool ok = true;
        for (u32 j = 0; j < needleLen; j++) {
            if (hay[i + j] != needle[j]) { ok = false; break; }
        }
        if (ok) return hay + i;
    }
    return nullptr;
}

// Read `n` comma/space separated numbers starting at d[*i]; advance *i past
// them.  Stops (returns false) on a command letter or end-of-string.
static bool azgaarReadSvgCoords(const char* d, u32 len, u32* i, float* out, u32 n) {
    for (u32 k = 0; k < n; k++) {
        while (*i < len && (d[*i] == ' ' || d[*i] == ',')) (*i)++;
        if (*i >= len) return false;
        char ch = d[*i];
        if (ch == 'M' || ch == 'm' || ch == 'L' || ch == 'l' || ch == 'C' || ch == 'c') return false;
        char* end = nullptr;
        double val = strtod(d + *i, &end);
        if (end == d + *i) return false;
        out[k] = static_cast<float>(val);
        *i = static_cast<u32>(end - d);
    }
    return true;
}

// Tokenize an SVG path `d` attribute into a map-px polyline.  Supports
// M/m, L/l, C/c (absolute + relative).  Chilerel rivers use `M` + a chain of
// `C`.  Each cubic is flattened at AZGAAR_RIVER_SVG_FLAT samples so the ribbon
// follows the authored curve.
static void azgaarParseSvgPathD(const char* d, u32 len, float* out, u32* outCount, u32 cap) {
    u32 count = 0;
    float curX = 0.0f, curY = 0.0f;  // running pen position (for relative cmds)
    u32 i = 0;

    while (i < len) {
        char ch = d[i];
        bool isCmd = (ch == 'M' || ch == 'm' || ch == 'L' || ch == 'l' || ch == 'C' || ch == 'c');
        if (!isCmd) { i++; continue; }
        bool rel   = ch == 'm' || ch == 'l' || ch == 'c';
        char cmd   = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
        i++;

        if (cmd == 'C') {
            float c[6];
            if (!azgaarReadSvgCoords(d, len, &i, c, 6)) break;
            float p1x = c[0], p1y = c[1], p2x = c[2], p2y = c[3], p3x = c[4], p3y = c[5];
            if (rel) { p1x += curX; p1y += curY; p2x += curX; p2y += curY; p3x += curX; p3y += curY; }
            // Flatten the cubic Bezier P0=cur -> P1 -> P2 -> P3.
            for (u32 s = 1u; s <= AZGAAR_RIVER_SVG_FLAT; s++) {
                float t  = static_cast<float>(s) / static_cast<float>(AZGAAR_RIVER_SVG_FLAT);
                float it = 1.0f - t;
                float a = it * it * it;
                float b = 3.0f * it * it * t;
                float ccoef = 3.0f * it * t * t;
                float dcoef = t * t * t;
                if (count < cap) {
                    out[count * 2]     = a * curX + b * p1x + ccoef * p2x + dcoef * p3x;
                    out[count * 2 + 1] = a * curY + b * p1y + ccoef * p2y + dcoef * p3y;
                    count++;
                }
            }
            curX = p3x;
            curY = p3y;
        } else { // M or L
            float c[2];
            if (!azgaarReadSvgCoords(d, len, &i, c, 2)) break;
            if (rel) { curX += c[0]; curY += c[1]; }
            else     { curX = c[0]; curY = c[1]; }
            if (count < cap) {
                out[count * 2]     = curX;
                out[count * 2 + 1] = curY;
                count++;
            }
        }
    }
    *outCount = count;
}

struct SvgRiverPath { u32 id; const char* d; u32 dLen; };

// Scan the SVG section for every `<path id="riverN" ... d="...">`, capturing the
// numeric id and the d-attribute (up to the closing quote).
static void azgaarScanSvgRivers(const char* svg, u32 len, SvgRiverPath* out, u32* outCount, u32 cap) {
    u32 count = 0;
    u32 i = 0;
    while (i < len && count < cap) {
        if (svg[i] != '<') { i++; continue; }
        if (strncmp(svg + i, "<path", 5) == 0) {
            u32 tagEnd = i;
            while (tagEnd < len && svg[tagEnd] != '>') tagEnd++;
            u32 tagLen = tagEnd - i;
            const char* tag = svg + i;
            const char* idTok = azgaarMemFind(tag, tagLen, "id=\"river", 9);
            if (idTok) {
                const char* numStart = idTok + 9;
                u32 id = 0;
                while (numStart < tag + tagLen && isdigit(static_cast<unsigned char>(*numStart))) {
                    id = id * 10 + (static_cast<u32>(*numStart++) - '0');
                }
                // Search for ` d="` (leading space) so we don't accidentally match
                // the tail of `id="riverN"` (which also ends in `d="`).
                const char* dTok = azgaarMemFind(tag, tagLen, " d=\"", 4);
                if (dTok) {
                    const char* dVal = dTok + 4;
                    u32 dRemain = static_cast<u32>((tag + tagLen) - dVal);
                    const char* dEnd = static_cast<const char*>(memchr(dVal, '"', dRemain));
                    u32 dLen2 = dEnd ? static_cast<u32>(dEnd - dVal) : dRemain;
                    if (count < cap) {
                        out[count].id   = id;
                        out[count].d    = dVal;
                        out[count].dLen = dLen2;
                        count++;
                    }
                }
            }
            i = tagEnd + 1;
            continue;
        }
        i++;
    }
    *outCount = count;
}

// Bilinear height-grid sample at map px (raw FMG height units).  Used to
// orient the extracted river centerline: the source is the high end, the
// mouth the low end.
static float azgaarHeightGridAtPx(const AzgaarWorld* world, float xPx, float yPx) {
    if (!world || world->heightGrid.empty() ||
        world->heightGridWidth < 2u || world->heightGridHeight < 2u) return 0.0f;
    float cellW = static_cast<float>(world->widthPx) / static_cast<float>(world->heightGridWidth);
    float cellH = static_cast<float>(world->heightPx) / static_cast<float>(world->heightGridHeight);
    float gx = xPx / cellW - 0.5f;
    float gy = yPx / cellH - 0.5f;
    i32 x1 = static_cast<i32>(floorf(gx));
    i32 y1 = static_cast<i32>(floorf(gy));
    float tx = gx - static_cast<float>(x1);
    float ty = gy - static_cast<float>(y1);
    if (x1 < 0) { x1 = 0; tx = 0.0f; }
    if (y1 < 0) { y1 = 0; ty = 0.0f; }
    if (x1 > static_cast<i32>(world->heightGridWidth) - 2) {
        x1 = static_cast<i32>(world->heightGridWidth) - 2;
        tx = 1.0f;
    }
    if (y1 > static_cast<i32>(world->heightGridHeight) - 2) {
        y1 = static_cast<i32>(world->heightGridHeight) - 2;
        ty = 1.0f;
    }
    u32 w = world->heightGridWidth;
    float top = world->heightGrid[static_cast<u32>(y1) * w + static_cast<u32>(x1)]
              + (world->heightGrid[static_cast<u32>(y1) * w + static_cast<u32>(x1 + 1)] -
                 world->heightGrid[static_cast<u32>(y1) * w + static_cast<u32>(x1)]) * tx;
    float bottom = world->heightGrid[static_cast<u32>(y1 + 1) * w + static_cast<u32>(x1)]
                 + (world->heightGrid[static_cast<u32>(y1 + 1) * w + static_cast<u32>(x1 + 1)] -
                    world->heightGrid[static_cast<u32>(y1 + 1) * w + static_cast<u32>(x1)]) * tx;
    return top + (bottom - top) * ty;
}

// FMG's SVG river paths are closed outlines: one bank from mouth to source,
// then the other bank back to the mouth.  Flattening the whole path as a
// centerline makes the river double back on itself (reversed flow halfway,
// overlapping ribbon, wrong width profile).  Split the outline at its
// arc-length midpoint (the source turn-around), resample both banks to a
// common arc length, average them into a single centerline, and orient it
// source -> mouth using the height grid.
static void azgaarRiverCenterline(const AzgaarWorld* world,
                                  const float* pts, u32 n,
                                  std::vector<float>& out) {
    out.clear();
    if (n < 2u) return;

    std::vector<float> cumRaw(n);
    cumRaw[0] = 0.0f;
    for (u32 i = 0u; i + 1u < n; ++i) {
        float dx = pts[(i + 1u) * 2u] - pts[i * 2u];
        float dy = pts[(i + 1u) * 2u + 1u] - pts[i * 2u + 1u];
        cumRaw[i + 1u] = cumRaw[i] + sqrtf(dx * dx + dy * dy);
    }
    float totalLen = cumRaw[n - 1u];
    float closeDx = pts[(n - 1u) * 2u] - pts[0];
    float closeDy = pts[(n - 1u) * 2u + 1u] - pts[1];
    float closeDist = sqrtf(closeDx * closeDx + closeDy * closeDy);
    bool closed = n >= 4u && totalLen > 1e-4f && closeDist < 0.05f * totalLen;
    if (!closed) {
        out.assign(pts, pts + n * 2u);
        return;
    }

    // The outline turns around at the far end of the river (the source).
    // Use the arc-length midpoint of the closed outline rather than the
    // Euclidean farthest point: on a meandering river a bend can be farther
    // from the mouth than the source is, which would split the banks at the
    // wrong place.
    u32 turn = 0u;
    float halfLen = totalLen * 0.5f;
    for (u32 i = 1u; i < n; ++i) {
        if (cumRaw[i] >= halfLen) { turn = i; break; }
    }
    if (turn < 2u || turn + 2u >= n) {
        out.assign(pts, pts + n * 2u);
        return;
    }

    u32 na = turn + 1u;
    u32 nb = n - turn;
    std::vector<float> bankB(nb * 2u);
    for (u32 i = 0u; i < nb; ++i) {
        u32 src = n - 1u - i;
        bankB[i * 2u] = pts[src * 2u];
        bankB[i * 2u + 1u] = pts[src * 2u + 1u];
    }
    std::vector<float> cumA(na), cumB(nb);
    cumA[0] = 0.0f;
    for (u32 i = 1u; i < na; ++i) {
        float dx = pts[i * 2u] - pts[(i - 1u) * 2u];
        float dy = pts[i * 2u + 1u] - pts[(i - 1u) * 2u + 1u];
        cumA[i] = cumA[i - 1u] + sqrtf(dx * dx + dy * dy);
    }
    cumB[0] = 0.0f;
    for (u32 i = 1u; i < nb; ++i) {
        float dx = bankB[i * 2u] - bankB[(i - 1u) * 2u];
        float dy = bankB[i * 2u + 1u] - bankB[(i - 1u) * 2u + 1u];
        cumB[i] = cumB[i - 1u] + sqrtf(dx * dx + dy * dy);
    }

    auto sample = [](const float* p, const std::vector<float>& cum, u32 count,
                     float s, float& ox, float& oy) {
        if (s <= 0.0f || count < 2u) { ox = p[0]; oy = p[1]; return; }
        if (s >= cum[count - 1u]) {
            ox = p[(count - 1u) * 2u];
            oy = p[(count - 1u) * 2u + 1u];
            return;
        }
        u32 lo = 0u, hi = count - 1u;
        while (lo + 1u < hi) {
            u32 mid = (lo + hi) >> 1;
            if (cum[mid] <= s) lo = mid;
            else hi = mid;
        }
        float seg = cum[lo + 1u] - cum[lo];
        float t = seg > 1e-8f ? (s - cum[lo]) / seg : 0.0f;
        ox = p[lo * 2u] + (p[(lo + 1u) * 2u] - p[lo * 2u]) * t;
        oy = p[lo * 2u + 1u] + (p[(lo + 1u) * 2u + 1u] - p[lo * 2u + 1u]) * t;
    };

    u32 m = na > nb ? na : nb;
    out.resize(m * 2u);
    float lenA = cumA[na - 1u];
    float lenB = cumB[nb - 1u];
    for (u32 k = 0u; k < m; ++k) {
        float t = m > 1u ? static_cast<float>(k) / static_cast<float>(m - 1u) : 0.0f;
        float ax, ay, bx, by;
        sample(pts, cumA, na, lenA * t, ax, ay);
        sample(bankB.data(), cumB, nb, lenB * t, bx, by);
        out[k * 2u] = (ax + bx) * 0.5f;
        out[k * 2u + 1u] = (ay + by) * 0.5f;
    }

    // Orient source -> mouth: the outline starts at the mouth (low ground)
    // for most rivers; reverse when the start is not higher than the end.
    float hStart = azgaarHeightGridAtPx(world, out[0], out[1]);
    float hEnd = azgaarHeightGridAtPx(world, out[(m - 1u) * 2u], out[(m - 1u) * 2u + 1u]);
    if (hStart <= hEnd) {
        for (u32 i = 0u; i < m / 2u; ++i) {
            u32 j = m - 1u - i;
            float x = out[i * 2u], y = out[i * 2u + 1u];
            out[i * 2u] = out[j * 2u];
            out[i * 2u + 1u] = out[j * 2u + 1u];
            out[j * 2u] = x;
            out[j * 2u + 1u] = y;
        }
    }
}

// Smooth the averaged bank centerline and resample it in map space.  The SVG
// outline is dense, but averaging the two banks leaves small kinks and long
// straight runs.  A couple of Laplacian passes followed by Catmull-Rom
// interpolation gives both the terrain carve and the ribbon the same smooth
// curve.  Spacing is four metres in world space (map px are scaled by
// metersPerPixel), so no additional faceting is introduced by the ribbon.
static void azgaarRiverSmoothCenterline(const AzgaarWorld* world, std::vector<float>& points) {
    u32 n = static_cast<u32>(points.size() / 2u);
    if (n < 3u) return;

    std::vector<float> src = points;
    std::vector<float> dst(points.size());
    for (u32 pass = 0; pass < 2u; ++pass) {
        dst = src;
        for (u32 i = 1u; i + 1u < n; ++i) {
            dst[i * 2u] = src[i * 2u] * 0.5f +
                (src[(i - 1u) * 2u] + src[(i + 1u) * 2u]) * 0.25f;
            dst[i * 2u + 1u] = src[i * 2u + 1u] * 0.5f +
                (src[(i - 1u) * 2u + 1u] + src[(i + 1u) * 2u + 1u]) * 0.25f;
        }
        src.swap(dst);
    }
    points = src;

    std::vector<float> cum(n);
    cum[0] = 0.0f;
    float totalLen = 0.0f;
    for (u32 i = 0u; i + 1u < n; ++i) {
        float dx = points[(i + 1u) * 2u] - points[i * 2u];
        float dy = points[(i + 1u) * 2u + 1u] - points[i * 2u + 1u];
        totalLen += sqrtf(dx * dx + dy * dy);
        cum[i + 1u] = totalLen;
    }
    if (totalLen < 1e-5f) return;

    float spacingPx = world && world->metersPerPixel > 0.0f
                          ? 4.0f / world->metersPerPixel : 0.04f;
    if (spacingPx < 0.01f) spacingPx = 0.01f;
    u32 outCount = static_cast<u32>(ceilf(totalLen / spacingPx)) + 1u;
    if (outCount < 2u) outCount = 2u;
    if (outCount > 65536u) outCount = 65536u;

    std::vector<float> smoothed(static_cast<size_t>(outCount) * 2u);
    float step = totalLen / static_cast<float>(outCount - 1u);
    u32 seg = 0u;
    auto catmullRom = [](float p0, float p1, float p2, float p3, float t) {
        float t2 = t * t;
        float t3 = t2 * t;
        return 0.5f * (2.0f * p1 + (-p0 + p2) * t +
                       (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                       (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
    };
    for (u32 k = 0u; k < outCount; ++k) {
        float target = fminf(static_cast<float>(k) * step, totalLen);
        while (seg + 1u < n && cum[seg + 1u] < target) ++seg;
        if (seg >= n - 1u) seg = n - 2u;
        float segLen = cum[seg + 1u] - cum[seg];
        float t = segLen > 1e-8f ? (target - cum[seg]) / segLen : 0.0f;
        t = fmaxf(0.0f, fminf(1.0f, t));
        u32 i0 = seg > 0u ? seg - 1u : 0u;
        u32 i1 = seg;
        u32 i2 = seg + 1u;
        u32 i3 = i2 + 1u < n ? i2 + 1u : i2;
        smoothed[k * 2u] = catmullRom(points[i0 * 2u], points[i1 * 2u],
                                      points[i2 * 2u], points[i3 * 2u], t);
        smoothed[k * 2u + 1u] = catmullRom(points[i0 * 2u + 1u], points[i1 * 2u + 1u],
                                           points[i2 * 2u + 1u], points[i3 * 2u + 1u], t);
    }
    points = std::move(smoothed);
}

static AzgaarRiverGroup parseRiverGroup(const char* group) {
    if (group && strcmp(group, "frozen") == 0) return AZGAAR_RIVER_FROZEN;
    if (group && strcmp(group, "regular") == 0) return AZGAAR_RIVER_REGULAR;
    return group ? AZGAAR_RIVER_UNKNOWN : AZGAAR_RIVER_REGULAR;
}

static void parseRivers(AzgaarWorld* world, const AzgaarMapDocument& document) {
    u32 svgLen = 0, riversLen = 0;
    const char* svg    = azgaarRecordData(document.get(AzgaarMapSvg), &svgLen);
    const char* rivers = azgaarRecordData(document.get(AzgaarMapRivers), &riversLen);

    // Section 32 metadata (JSON array)
    u32 metaCount = 0;
    world->riverMetadata.clear();
    if (rivers && riversLen > 0u) {
        json_error_t jerr = {};
        json_t* arr = json_loadb(rivers, riversLen, 0, &jerr);
        if (arr && json_is_array(arr)) {
            metaCount = static_cast<u32>(json_array_size(arr));
            world->riverMetadata.resize(metaCount);
            for (u32 i = 0; i < metaCount; i++) {
                AzgaarRiver* r = &world->riverMetadata[i];
                *r = AzgaarRiver{};
                json_t* obj = json_array_get(arr, i);
                if (!json_is_object(obj)) continue;
                r->id            = static_cast<u32>(jsonNumberOr(obj, "i", static_cast<double>(i + 1)));
                r->source        = static_cast<u32>(jsonNumberOr(obj, "source", 0.0));
                r->mouth         = static_cast<u32>(jsonNumberOr(obj, "mouth", 0.0));
                r->discharge     = static_cast<float>(jsonNumberOr(obj, "discharge", 0.0));
                r->lengthPx      = static_cast<float>(jsonNumberOr(obj, "length", 0.0));
                r->widthPx       = static_cast<float>(jsonNumberOr(obj, "width", 0.0));
                r->widthFactor   = static_cast<float>(jsonNumberOr(obj, "widthFactor", 1.0));
                r->sourceWidthPx = static_cast<float>(jsonNumberOr(obj, "sourceWidth", 0.0));
                r->parent        = static_cast<u32>(jsonNumberOr(obj, "parent", 0.0));
                r->basin         = static_cast<u32>(jsonNumberOr(obj, "basin", 0.0));
                r->group         = parseRiverGroup(jsonStringOr(obj, "group", nullptr));
                snprintf(r->name, sizeof(r->name), "%s", jsonStringOr(obj, "name", ""));
            }
        }
        if (arr) json_decref(arr);
    }

    // Section 5 SVG polylines (one AzgaarRiver per SVG river path)
    const u32 SVG_CAP = 512u;
    SvgRiverPath svgPaths[SVG_CAP];
    u32 svgCount = 0;
    if (svg && svgLen > 0u) {
        azgaarScanSvgRivers(svg, svgLen, svgPaths, &svgCount, SVG_CAP);
    }

    world->riverCount = svgCount;
    if (svgCount) {
        world->rivers.resize(svgCount);
        // Long outlined rivers can contain thousands of cubic samples.
        std::vector<float> tmp(32768u);
        for (u32 p = 0; p < svgCount; p++) {
            AzgaarRiver* r = &world->rivers[p];
            *r = AzgaarRiver{};
            r->id = svgPaths[p].id;

            // Merge matching section 32 metadata by id; fall back to a default
            // 4 m width (in px) when the metadata entry is missing.
            const AzgaarRiver* m = nullptr;
            for (u32 k = 0; k < metaCount; k++) {
                if (world->riverMetadata[k].id == r->id) {
                    m = &world->riverMetadata[k];
                    break;
                }
            }
            if (m) {
                r->source        = m->source;
                r->mouth         = m->mouth;
                r->discharge     = m->discharge;
                r->lengthPx      = m->lengthPx;
                r->widthPx       = m->widthPx;
                r->widthFactor   = m->widthFactor;
                r->sourceWidthPx = m->sourceWidthPx;
                r->parent        = m->parent;
                r->basin         = m->basin;
                r->group         = m->group;
                snprintf(r->name, sizeof(r->name), "%s", m->name);
            } else {
                r->widthPx       = 4.0 / static_cast<double>(world->metersPerPixel);
                r->sourceWidthPx = 2.0 / static_cast<double>(world->metersPerPixel);
            }

            u32 pc = 0;
            azgaarParseSvgPathD(svgPaths[p].d, svgPaths[p].dLen, tmp.data(), &pc, 16384u);
            if (pc) {
                std::vector<float> centerline;
                azgaarRiverCenterline(world, tmp.data(), pc, centerline);
                azgaarRiverSmoothCenterline(world, centerline);
                if (!centerline.empty()) {
                    r->pointsPx = std::move(centerline);
                    r->pointCount = static_cast<u32>(r->pointsPx.size() / 2u);
                }
            }
        }
    }

    u32 withGeom = 0;
    for (u32 p = 0; p < world->riverCount; p++)
        if (world->rivers[p].pointCount) withGeom++;
    u32 regularMetadata = 0u, frozenMetadata = 0u, unknownMetadata = 0u;
    for (const AzgaarRiver& river : world->riverMetadata) {
        if (river.group == AZGAAR_RIVER_REGULAR) regularMetadata++;
        else if (river.group == AZGAAR_RIVER_FROZEN) frozenMetadata++;
        else unknownMetadata++;
    }
    utils::info("Azgaar rivers parsed: %u paths, %u with geometry, %u metadata entries "
                "(regular=%u frozen=%u other=%u)",
          world->riverCount, withGeom, metaCount, regularMetadata, frozenMetadata, unknownMetadata);
}

float azgaarRiverWidthMeters(const AzgaarWorld* world, const AzgaarRiver* river,
                             float frac) {
    if (!world || !river) return 0.0f;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    float mpp  = static_cast<float>(world->metersPerPixel);
    float wPx  = river->sourceWidthPx + (river->widthPx - river->sourceWidthPx) * frac;
    float w    = wPx * mpp;
    if (w < 2.0f)  w = 2.0f;
    if (w > 40.0f) w = 40.0f;
    return w;
}

float azgaarRiverCarveWidthMeters(const AzgaarWorld* world, const AzgaarRiver* river,
                                  float frac) {
    float w = azgaarRiverWidthMeters(world, river, frac);
    if (w < AZGAAR_RIVER_MIN_CARVE_WIDTH_M) w = AZGAAR_RIVER_MIN_CARVE_WIDTH_M;
    // Organic width variation along the river: a deterministic, arc-length
    // phase modulation so the carved banks and the ribbon edge are not
    // ruler-straight.  Shared by the carve index and the ribbon builder, so
    // the ribbon always covers the carved channel.  Keep the phase at a
    // few dozen cycles over the whole river (not 1000) so the width changes
    // over tens/hundreds of metres instead of every few metres.
    float phase = frac * 2.0f * 3.14159265f * 25.0f +
                  static_cast<float>(river->id) * 1.7f;
    float wobble = 0.18f * sinf(phase) + 0.08f * sinf(phase * 2.3f + 0.9f);
    return w * (1.0f + wobble);
}

static inline float azgaarRiverSmoothstep(float edge0, float edge1, float x) {
    float t = (x - edge0) / (edge1 - edge0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

void azgaarRiverBankProfile(float w, float bankNoise,
                            float* outHw, float* outDep, float* outInner) {
    // Bank falloff is at least 8 m (>= 2 heightmap texels on the 4 m lattice),
    // so the carved trough resolves smoothly instead of stepping across cells.
    float hw = w * 0.5f * (1.0f + 0.10f * bankNoise);
    if (hw < 10.0f) hw = 10.0f;
    // Deep enough that the coarse 4 m terrain lattice cannot poke through
    // the water plane; the water follows the bank while the bed stays well
    // below it.
    float dep = 2.0f + 0.06f * w;
    if (dep < 2.4f) dep = 2.4f;
    if (dep > 4.5f) dep = 4.5f;
    dep *= 1.0f + 0.06f * bankNoise;
    float falloff = 8.0f + 0.10f * w;
    float inner = hw - falloff;
    if (inner < 0.0f) inner = 0.0f;
    if (inner > hw) inner = hw;
    *outHw    = hw;
    *outDep   = dep;
    *outInner = inner;
}

void azgaarRiverCarveBuild(AzgaarWorld* world,
                           float (*naturalHeightAt)(void* userData, float wx, float wz),
                           void* userData) {
    if (!world) return;
    AzgaarRiverCarveIndex& idx = world->riverCarve;
    idx = AzgaarRiverCarveIndex{};

    const char* env = getenv("ENGINE_AZGAAR_RIVERS_DISABLED");
    if (env && atoi(env)) return;
    if (world->riverCount == 0u || world->rivers.empty()) return;

    float halfW = static_cast<float>(world->widthPx) * 0.5f *
                  static_cast<float>(world->metersPerPixel);
    float halfH = static_cast<float>(world->heightPx) * 0.5f *
                  static_cast<float>(world->metersPerPixel);
    float worldW = 2.0f * halfW;
    float worldH = 2.0f * halfH;
    if (worldW <= 0.0f || worldH <= 0.0f) return;
    const float seaLevel = azgaarSeaLevelMeters(world);

    idx.minX     = -halfW;
    idx.minZ     = -halfH;
    idx.cellSize = 64.0f;
    idx.cellsX   = static_cast<u32>(ceilf(worldW / idx.cellSize));
    idx.cellsZ   = static_cast<u32>(ceilf(worldH / idx.cellSize));
    if (idx.cellsX == 0u || idx.cellsZ == 0u) return;

    // World-space centerline segments with the same width profile as the
    // ribbon builder.
    for (u32 r = 0; r < world->riverCount; ++r) {
        const AzgaarRiver* river = &world->rivers[r];
        u32 n = river->pointCount;
        if (river->pointsPx.empty() || n < 2u) continue;
        std::vector<float> wx(n), wz(n), cumDist(n, 0.0f);
        float totalLen = 0.0f;
        for (u32 i = 0; i < n; ++i) {
            azgaarMapToWorld(world, river->pointsPx[i * 2], river->pointsPx[i * 2 + 1],
                             &wx[i], &wz[i]);
            cumDist[i] = totalLen;
            if (i + 1u < n) {
                float ex = wx[i + 1u] - wx[i];
                float ez = wz[i + 1u] - wz[i];
                totalLen += sqrtf(ex * ex + ez * ez);
            }
        }
        // Precompute the bed elevation along the centerline once, then smooth
        // it along the flow.  This removes step-to-step discontinuities at
        // polyline corners and avoids 3 expensive natural-height queries per
        // terrain/ribbon height sample.
        std::vector<float> bedSmooth(n, 0.0f);
        std::vector<float> bedFloor(n, -1e30f);
        {
            std::vector<float> bedRaw(n, 0.0f);
            for (u32 i = 0; i < n; ++i) {
                float frac = totalLen > 1e-6f ? cumDist[i] / totalLen : 0.0f;
                float w = azgaarRiverCarveWidthMeters(world, river, frac);
                float bankNoise = azgaarRiverBankNoiseAt(wx[i], wz[i]);
                float hw, dep, inner;
                azgaarRiverBankProfile(w, bankNoise, &hw, &dep, &inner);
                u32 prev = i > 0u ? i - 1u : 0u;
                u32 next = i + 1u < n ? i + 1u : i;
                float dx = wx[next] - wx[prev];
                float dz = wz[next] - wz[prev];
                float len = sqrtf(dx * dx + dz * dz);
                float px = len > 1e-6f ? -dz / len : 0.0f;
                float pz = len > 1e-6f ? dx / len : 1.0f;
                auto naturalAt = [&](float x, float z) {
                    if (naturalHeightAt) return naturalHeightAt(userData, x, z);
                    float mapX = static_cast<float>(world->widthPx) * 0.5f - x / static_cast<float>(world->metersPerPixel);
                    float mapY = static_cast<float>(world->heightPx) * 0.5f - z / static_cast<float>(world->metersPerPixel);
                    return azgaarSettlementsPlateauY(
                        world, x, z,
                        azgaarHeightToMeters(world, azgaarWorldSampleHeightSmooth(world, mapX, mapY)));
                };
                float centerY = naturalAt(wx[i], wz[i]);
                float bankL   = naturalAt(wx[i] + px * hw, wz[i] + pz * hw);
                float bankR   = naturalAt(wx[i] - px * hw, wz[i] - pz * hw);
                float bankMin = fminf(bankL, bankR);
                // Floor the channel bed above sea level only where the lower
                // bank is high enough to keep the ribbon above that floor
                // (freeboard + minimum water depth).  Low coastal flats have
                // banks barely above sea level: flooring those channels leaves
                // no room for water and the ribbon is occluded by the bank
                // terrain, so carve normally and let the global water plane
                // fill the channel (the river joins the lake/sea there).
                if (bankMin > seaLevel + AZGAAR_RIVER_SEA_BED_FLOOR_M +
                                   AZGAAR_RIVER_BANK_FREEBOARD_M +
                                   AZGAAR_RIVER_MIN_RIBBON_DEPTH_M) {
                    bedFloor[i] = seaLevel + AZGAAR_RIVER_SEA_BED_FLOOR_M;
                }
                bedRaw[i] = fminf(centerY, bankMin) - dep;
            }
            // +/-3 samples (~12 m) triangular smoothing along the flow.
            for (u32 i = 0; i < n; ++i) {
                float sum = 0.0f;
                float wsum = 0.0f;
                for (i32 j = -3; j <= 3; ++j) {
                    i32 k = static_cast<i32>(i) + j;
                    if (k < 0 || k >= static_cast<i32>(n)) continue;
                    float weight = 4.0f - static_cast<float>(j < 0 ? -j : j);
                    sum += bedRaw[static_cast<u32>(k)] * weight;
                    wsum += weight;
                }
                bedSmooth[i] = sum / wsum;
            }
        }
        for (u32 i = 0; i + 1u < n; ++i) {
            float ex = wx[i + 1u] - wx[i];
            float ez = wz[i + 1u] - wz[i];
            float segLen = sqrtf(ex * ex + ez * ez);
            float fracA = totalLen > 1e-6f ? cumDist[i] / totalLen : 0.0f;
            float fracB = totalLen > 1e-6f ? (cumDist[i] + segLen) / totalLen : 1.0f;
            if (segLen < 1e-4f) continue;
            AzgaarRiverCarveSeg s;
            s.ax = wx[i];      s.az = wz[i];
            s.bx = wx[i + 1u]; s.bz = wz[i + 1u];
            s.widthA = azgaarRiverCarveWidthMeters(world, river, fracA);
            s.widthB = azgaarRiverCarveWidthMeters(world, river, fracB);
            s.bedYA  = bedSmooth[i];
            s.bedYB  = bedSmooth[i + 1u];
            s.floorYA = bedFloor[i];
            s.floorYB = bedFloor[i + 1u];
            s.riverId = river->id;
            s.riverIndex = r;
            s.pointA = i;
            s.pointB = i + 1u;
            idx.segs.push_back(s);
        }
    }
    if (idx.segs.empty()) return;

    const size_t cells = static_cast<size_t>(idx.cellsX) * idx.cellsZ;
    std::vector<u32> counts(cells, 0u);

    auto cellRange = [&](const AzgaarRiverCarveSeg& s,
                         i32& x0, i32& x1, i32& z0, i32& z1) {
        // Include the ribbon's shoreline margin as well as the carve.  The
        // grass mask uses these cell lists to suppress blades through the water.
        float radius = fmaxf(s.widthA, s.widthB) * 0.5f * AZGAAR_RIVER_RIBBON_WIDTH_SCALE;
        float minx = fminf(s.ax, s.bx) - radius;
        float maxx = fmaxf(s.ax, s.bx) + radius;
        float minz = fminf(s.az, s.bz) - radius;
        float maxz = fmaxf(s.az, s.bz) + radius;
        x0 = static_cast<i32>(floorf((minx - idx.minX) / idx.cellSize));
        x1 = static_cast<i32>(floorf((maxx - idx.minX) / idx.cellSize));
        z0 = static_cast<i32>(floorf((minz - idx.minZ) / idx.cellSize));
        z1 = static_cast<i32>(floorf((maxz - idx.minZ) / idx.cellSize));
        if (x0 < 0) x0 = 0;
        if (z0 < 0) z0 = 0;
        if (x1 >= static_cast<i32>(idx.cellsX)) x1 = static_cast<i32>(idx.cellsX) - 1;
        if (z1 >= static_cast<i32>(idx.cellsZ)) z1 = static_cast<i32>(idx.cellsZ) - 1;
    };

    for (size_t i = 0; i < idx.segs.size(); ++i) {
        i32 x0, x1, z0, z1;
        cellRange(idx.segs[i], x0, x1, z0, z1);
        for (i32 z = z0; z <= z1; ++z) {
            for (i32 x = x0; x <= x1; ++x) {
                counts[static_cast<size_t>(z) * idx.cellsX + static_cast<size_t>(x)]++;
            }
        }
    }

    idx.cellStart.resize(cells + 1u);
    u32 running = 0;
    for (size_t c = 0; c < cells; ++c) {
        idx.cellStart[c] = running;
        running += counts[c];
    }
    idx.cellStart[cells] = running;

    idx.cellSegs.resize(running);
    std::vector<u32> cursor(idx.cellStart.begin(), idx.cellStart.end() - 1);
    for (size_t i = 0; i < idx.segs.size(); ++i) {
        i32 x0, x1, z0, z1;
        cellRange(idx.segs[i], x0, x1, z0, z1);
        for (i32 z = z0; z <= z1; ++z) {
            for (i32 x = x0; x <= x1; ++x) {
                size_t cell = static_cast<size_t>(z) * idx.cellsX + static_cast<size_t>(x);
                idx.cellSegs[cursor[cell]++] = static_cast<u32>(i);
            }
        }
    }

    utils::info("Azgaar river carve index: %u segments, %u cells, %u cell entries",
                static_cast<u32>(idx.segs.size()), static_cast<u32>(cells), running);
}

float azgaarRiverBankNoiseAt(float wx, float wz) {
    return sinf(wx * 0.17f + wz * 0.11f) * 0.60f +
           sinf(wx * 0.043f - wz * 0.071f) * 0.40f;
}

static float azgaarRiverCarveDepthImpl(
    const AzgaarWorld* world, float wx, float wz, float naturalY, bool useBedY,
    float* outFloorY = nullptr) {
    if (outFloorY) *outFloorY = -1e30f;
    if (!world) return 0.0f;
    const AzgaarRiverCarveIndex& idx = world->riverCarve;
    if (idx.segs.empty()) return 0.0f;

    float fx = (wx - idx.minX) / idx.cellSize;
    float fz = (wz - idx.minZ) / idx.cellSize;
    i32 cx = static_cast<i32>(floorf(fx));
    i32 cz = static_cast<i32>(floorf(fz));
    if (cx < 0 || cz < 0 ||
        cx >= static_cast<i32>(idx.cellsX) || cz >= static_cast<i32>(idx.cellsZ)) {
        return 0.0f;
    }
    size_t cell = static_cast<size_t>(cz) * idx.cellsX + static_cast<size_t>(cx);
    u32 start = idx.cellStart[cell];
    u32 end   = idx.cellStart[cell + 1u];
    if (start == end) return 0.0f;

    float best = 0.0f;
    float overlap = 0.0f;
    float winnerFloor = -1e30f;
    u32 bestRiverId = 0xFFFFFFFFu;
    for (u32 i = start; i < end; ++i) {
        const AzgaarRiverCarveSeg& s = idx.segs[idx.cellSegs[i]];
        // Bounding-box reject with the full minimum half-width (10 m bank
        // floor + bank noise), so no carving segment is culled.
        float segHalfW = fmaxf(fmaxf(s.widthA, s.widthB) * 0.55f, 11.0f);
        if (wx < fminf(s.ax, s.bx) - segHalfW || wx > fmaxf(s.ax, s.bx) + segHalfW ||
            wz < fminf(s.az, s.bz) - segHalfW || wz > fmaxf(s.az, s.bz) + segHalfW) {
            continue;
        }
        float ex = s.bx - s.ax;
        float ez = s.bz - s.az;
        float len2 = ex * ex + ez * ez;
        float t = len2 > 1e-8f ? ((wx - s.ax) * ex + (wz - s.az) * ez) / len2 : 0.0f;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        float centerX = s.ax + ex * t;
        float centerZ = s.az + ez * t;
        float dx = wx - centerX;
        float dz = wz - centerZ;
        float d2 = dx * dx + dz * dz;
        float w  = s.widthA + (s.widthB - s.widthA) * t;

        // Evaluate the bank frame at the centerline, not at the query point.
        // Every point in a cross-section then sees the same width and depth,
        // which is what makes the carved bed level across the river.
        float bankNoise = azgaarRiverBankNoiseAt(centerX, centerZ);
        float hw, dep, inner;
        azgaarRiverBankProfile(w, bankNoise, &hw, &dep, &inner);
        float d = sqrtf(d2);
        // Include the maximum shoreline displacement in the early-out.  The
        // noise is applied to the falloff distance below, so the carve still
        // reaches exactly zero at its (slightly irregular) outer edge.
        if (d >= hw + 0.45f) continue;

        // Organic shoreline without a height discontinuity.  Perturb only the
        // falloff portion of the cross-section: the centre stays flat, and the
        // noise vanishes with the profile at the outer bank.  Adding noise to
        // (1 - profile) instead makes a non-zero carve jump to zero at hw and
        // produces the saw-tooth notches visible on the 4 m terrain lattice.
        float edgeNoise = sinf(wx * 0.35f + wz * 0.21f) * 0.60f +
                          sinf(wx * 0.09f - wz * 0.27f) * 0.40f;
        float falloffT = azgaarRiverSmoothstep(inner, hw, d);
        float bankD = d + edgeNoise * 0.45f * falloffT;
        float profile = 1.0f - azgaarRiverSmoothstep(inner, hw, bankD);
        float carve;
        if (useBedY) {
            float bedY = s.bedYA + (s.bedYB - s.bedYA) * t;
            // Carve toward a level trough whose banks rise from the bed to
            // bedY + dep at the outer edge, rather than scaling the natural
            // height difference by the profile.  On steep cross-slopes the
            // old profile left a natural ridge mid-channel, splitting the
            // water into disconnected strips.
            float targetY = bedY + (1.0f - profile) * dep;
            float oldCarve = (naturalY - bedY) * profile;
            carve = fmaxf(naturalY - targetY, oldCarve);
            if (carve < 0.0f) carve = 0.0f;
        } else {
            carve = dep * profile;
        }
        if (carve > best) {
            if (s.riverId != bestRiverId) overlap = best;
            best = carve;
            bestRiverId = s.riverId;
            winnerFloor = s.floorYA + (s.floorYB - s.floorYA) * t;
        } else if (s.riverId != bestRiverId && carve > overlap) {
            overlap = carve;
        }
    }
    // At river confluences, blend intersecting tributaries into a single
    // basin so the coarse 4 m lattice cannot leave a visible ridge.
    if (useBedY && best > 0.1f) {
        float nearOther = 0.0f;
        for (u32 i = start; i < end; ++i) {
            const AzgaarRiverCarveSeg& s = idx.segs[idx.cellSegs[i]];
            if (s.riverId == bestRiverId) continue;
            float ex = s.bx - s.ax, ez = s.bz - s.az;
            float len2 = ex * ex + ez * ez;
            float t = len2 > 1e-8f ? ((wx - s.ax) * ex + (wz - s.az) * ez) / len2 : 0.0f;
            t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            float dx = wx - (s.ax + ex * t), dz = wz - (s.az + ez * t);
            float d2 = dx * dx + dz * dz;
            float reach = fmaxf(fmaxf(s.widthA, s.widthB) * 0.55f, 11.0f) * 1.25f;
            if (d2 < reach * reach) {
                float w = 1.0f - azgaarRiverSmoothstep(0.0f, reach, sqrtf(d2));
                if (w > nearOther) nearOther = w;
            }
        }
        best += 1.2f * overlap + 1.5f * nearOther;
    }
    if (outFloorY) *outFloorY = winnerFloor;
    return best;
}

float azgaarRiverCarveDepth(const AzgaarWorld* world, float wx, float wz) {
    return azgaarRiverCarveDepthImpl(world, wx, wz, 0.0f, false);
}

float azgaarRiverCarveHeight(const AzgaarWorld* world, float wx, float wz,
                             float naturalY) {
    float segFloor = -1e30f;
    float carve = azgaarRiverCarveDepthImpl(world, wx, wz, naturalY, true, &segFloor);
    float y = naturalY - carve;
    // Dry-land channels stay above sea level so the global water plane does
    // not flood them, but only where the banks can actually hold the ribbon
    // above that floor (segFloor is unset for low coastal flats, where the
    // plane has to fill the channel instead).
    float seaLevel = azgaarSeaLevelMeters(world);
    if (naturalY >= seaLevel && segFloor > -1e20f) {
        float bedFloor = fminf(naturalY, segFloor);
        if (y < bedFloor) y = bedFloor;
    }
    return y;
}

// FMG burg group strings (section 15 "group" field) -> AzgaarBurgGroup.
// Unknown groups default to village (the most common burg type).
static AzgaarBurgGroup parseBurgGroup(const char* group) {
    if (group && strcmp(group, "capital") == 0) return AZGAAR_BURG_CAPITAL;
    if (group && strcmp(group, "city") == 0) return AZGAAR_BURG_CITY;
    if (group && strcmp(group, "town") == 0) return AZGAAR_BURG_TOWN;
    if (group && strcmp(group, "village") == 0) return AZGAAR_BURG_VILLAGE;
    if (group && strcmp(group, "hamlet") == 0) return AZGAAR_BURG_HAMLET;
    if (group && strcmp(group, "fort") == 0) return AZGAAR_BURG_FORT;
    if (group && strcmp(group, "monastery") == 0) return AZGAAR_BURG_MONASTERY;
    if (group && strcmp(group, "caravanserai") == 0) return AZGAAR_BURG_CARAVANSERAI;
    if (group && strcmp(group, "trading_post") == 0) return AZGAAR_BURG_TRADING_POST;
    return AZGAAR_BURG_VILLAGE;
}

// Truthy test for FMG feature flags: accepts JSON booleans, non-zero numbers,
// or the strings "true"/"1".  Missing keys read as false (D9: failure-tolerant).
static bool azgaarJsonFlag(json_t* obj, const char* key) {
    json_t* v = json_object_get(obj, key);
    if (!v) return false;
    if (json_is_true(v)) return true;
    if (json_is_number(v)) return json_number_value(v) != 0.0;
    if (json_is_string(v)) {
        const char* s = json_string_value(v);
        return strcmp(s, "true") == 0 || strcmp(s, "1") == 0;
    }
    return false;
}

// Named settlements (workstream D).
// Parses section 15 (the burg JSON array) into world->settlements: positions
// (x,y) are converted to world space, population drives the footprint radius,
// and the state id resolves the section 14 state colour.  Failure-tolerant:
// a missing/malformed section leaves zero settlements (warn + empty, D9).
static void parseSettlements(AzgaarWorld* world, const AzgaarMapDocument& document) {
    u32 len = 0u;
    const char* json = azgaarRecordData(document.get(AzgaarMapBurgs), &len);
    if (!json || len == 0u) {
        utils::warn("Azgaar .map has no burgs section (15); no settlements");
        return;
    }
    json_error_t jerr = {};
    json_t* arr = json_loadb(json, len, 0, &jerr);
    if (!arr || !json_is_array(arr)) {
        utils::warn("Azgaar .map burgs section is malformed; no settlements (%s)", jerr.text);
        if (arr) json_decref(arr);
        return;
    }
    u32 count = static_cast<u32>(json_array_size(arr));
    if (count == 0u) {
        json_decref(arr);
        return;
    }

    world->settlements.resize(count);
    world->settlementCount = count;
    u32 capital = 0, city = 0, town = 0, village = 0;
    for (u32 i = 0u; i < count; i++) {
        AzgaarSettlement* s = &world->settlements[i];
        *s = AzgaarSettlement{};
        s->id = static_cast<u32>(i + 1);
        json_t* obj = json_array_get(arr, i);
        if (!json_is_object(obj)) continue;
        s->sourceId = static_cast<u32>(jsonNumberOr(obj, "i", static_cast<double>(i + 1)));
        float x = static_cast<float>(jsonNumberOr(obj, "x", 0.0));
        float y = static_cast<float>(jsonNumberOr(obj, "y", 0.0));
        azgaarMapToWorld(world, x, y, &s->wx, &s->wz);
        float popK = static_cast<float>(jsonNumberOr(obj, "population", 0.0));
        s->populationK = popK;
        // Footprint radius (plan D): hamlet ~15 m, town ~50 m, capital ~120 m.
        s->radiusM = fminf(160.0f, fmaxf(12.0f, 14.0f + 26.0f * sqrtf(fmaxf(popK, 0.0f))));
        // Natural terrain height at the centre, sampled BEFORE any plateau
        // (D8).  Used by the heightmap source's settlement flattening.
        s->flatY = azgaarHeightToMeters(world, azgaarWorldSampleHeightSmooth(world, x, y));
        AzgaarClimateSample climate = {};
        azgaarWorldSampleClimate(world, x, y, &climate);
        s->suitability = azgaarWorldBiomeHabitability(world, climate.biome);
        s->group = parseBurgGroup(jsonStringOr(obj, "group", "village"));
        u32 flags = 0u;
        if (azgaarJsonFlag(obj, "walls"))     flags |= AZGAAR_SETT_FLAG_WALLS;
        if (azgaarJsonFlag(obj, "citadel"))   flags |= AZGAAR_SETT_FLAG_CITADEL;
        if (azgaarJsonFlag(obj, "port"))      flags |= AZGAAR_SETT_FLAG_PORT;
        if (azgaarJsonFlag(obj, "plaza"))     flags |= AZGAAR_SETT_FLAG_PLAZA;
        if (azgaarJsonFlag(obj, "temple"))    flags |= AZGAAR_SETT_FLAG_TEMPLE;
        if (azgaarJsonFlag(obj, "shanty"))    flags |= AZGAAR_SETT_FLAG_SHANTY;
        s->flags     = flags;
        s->stateId   = static_cast<u32>(jsonNumberOr(obj, "state", 0.0));
        s->cultureId = static_cast<u32>(jsonNumberOr(obj, "culture", 0.0));
        // State colour from the section 14 states (fall back to neutral grey).
        // The id indexes the array directly (index 0 is the FMG placeholder),
        // matching azgaarWorldSampleZone's convention.
        if (s->stateId > 0 && s->stateId < world->stateCount && !world->states.empty()) {
            memcpy(s->stateColor, world->states[s->stateId].color, sizeof(s->stateColor));
        } else {
            s->stateColor[0] = 0.6f;
            s->stateColor[1] = 0.6f;
            s->stateColor[2] = 0.6f;
        }
        snprintf(s->name, sizeof(s->name), "%s", jsonStringOr(obj, "name", ""));
        if (s->group == AZGAAR_BURG_CAPITAL) capital++;
        else if (s->group == AZGAAR_BURG_CITY) city++;
        else if (s->group == AZGAAR_BURG_TOWN) town++;
        else village++;
    }
    json_decref(arr);
    utils::info("Azgaar settlements parsed: %u total (capitals=%u cities=%u towns=%u villages/other=%u)",
         count, capital, city, town, village);
}

// ── Markers (section 35, workstream E landmarks) ───────────────────────────

// The .map stores marker `type` as a plural string; accept singular fallbacks
// too so hand-edited maps still classify. The registry is the single place that
// assigns both a stable kind and an explicit implementation disposition.
struct AzgaarMarkerTypeDef {
    const char* plural;
    const char* singular;
    AzgaarMarkerKind kind;
    AzgaarMarkerDisposition disposition;
    const char* reason;
};

static const AzgaarMarkerTypeDef kMarkerTypeDefs[] = {
    {"volcanoes", "volcano", AZGAAR_MARKER_VOLCANO, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"lighthouses", "lighthouse", AZGAAR_MARKER_LIGHTHOUSE, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"hot-springs", "hot-spring", AZGAAR_MARKER_HOT_SPRING, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"water-sources", "water-source", AZGAAR_MARKER_WATER_SOURCE, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"ruins", "ruin", AZGAAR_MARKER_RUINS, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"mines", "mine", AZGAAR_MARKER_MINE, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"bridges", "bridge", AZGAAR_MARKER_BRIDGE, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"sacred-forests", "sacred-forest", AZGAAR_MARKER_SACRED_FOREST, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"sacred-pineries", "sacred-pinery", AZGAAR_MARKER_SACRED_FOREST, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"inns", "inn", AZGAAR_MARKER_INN, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"merchant-houses", "merchant-house", AZGAAR_MARKER_MERCHANT_HOUSE, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"guild-halls", "guild-hall", AZGAAR_MARKER_GUILD_HALL, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"libraries", "library", AZGAAR_MARKER_LIBRARY, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"circuses", "circus", AZGAAR_MARKER_CIRCUS, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"fairs", "fair", AZGAAR_MARKER_FAIR, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"statues", "statue", AZGAAR_MARKER_STATUE, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"caves", "cave", AZGAAR_MARKER_CAVE, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"battlefields", "battlefield", AZGAAR_MARKER_BATTLEFIELD, AZGAAR_MARKER_DISPOSITION_IMPLEMENTED, nullptr},
    {"brigands", "brigand", AZGAAR_MARKER_BRIGAND, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final character model deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"dungeons", "dungeon", AZGAAR_MARKER_DUNGEON, AZGAAR_MARKER_DISPOSITION_DEFERRED, "gameplay behavior is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"encounters", "encounter", AZGAAR_MARKER_ENCOUNTER, AZGAAR_MARKER_DISPOSITION_DEFERRED, "gameplay behavior is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"hill-monsters", "hill-monster", AZGAAR_MARKER_HILL_MONSTER, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final character model deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"lake-monsters", "lake-monster", AZGAAR_MARKER_LAKE_MONSTER, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final character model deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"pirates", "pirate", AZGAAR_MARKER_PIRATE, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final character model deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"portals", "portal", AZGAAR_MARKER_PORTAL, AZGAAR_MARKER_DISPOSITION_DEFERRED, "gameplay behavior is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"sea-monsters", "sea-monster", AZGAAR_MARKER_SEA_MONSTER, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final character model deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"canoes", "canoe", AZGAAR_MARKER_CANOE, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"customs-houses", "customs-house", AZGAAR_MARKER_CUSTOMS_HOUSE, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"dances", "dance", AZGAAR_MARKER_DANCE, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"disturbed-burials", "disturbed-burial", AZGAAR_MARKER_DISTURBED_BURIAL, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"jousts", "joust", AZGAAR_MARKER_JOUST, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"migration", "migration", AZGAAR_MARKER_MIGRATION, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"mirage", "mirage", AZGAAR_MARKER_MIRAGE, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"necropolises", "necropolis", AZGAAR_MARKER_NECROPOLIS, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"party", "party", AZGAAR_MARKER_PARTY, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
    {"rifts", "rift", AZGAAR_MARKER_RIFT, AZGAAR_MARKER_DISPOSITION_DEFERRED, "final model is deferred; debug placeholder available with ENGINE_AZGAAR_PLACEHOLDERS=1"},
};

static const AzgaarMarkerTypeDef* findMarkerTypeDef(const char* type) {
    if (!type) return nullptr;
    for (const AzgaarMarkerTypeDef& def : kMarkerTypeDefs) {
        if (strcmp(type, def.plural) == 0 || strcmp(type, def.singular) == 0) return &def;
    }
    return nullptr;
}

static AzgaarMarkerDisposition effectiveMarkerDisposition(const AzgaarMarkerTypeDef* def) {
    if (!def) return AZGAAR_MARKER_DISPOSITION_UNSUPPORTED;
    if (azgaarDebugPlaceholdersEnabled() &&
        def->disposition == AZGAAR_MARKER_DISPOSITION_DEFERRED) {
        return AZGAAR_MARKER_DISPOSITION_PLACEHOLDER;
    }
    return def->disposition;
}

static const char* markerDispositionName(AzgaarMarkerDisposition disposition) {
    switch (disposition) {
    case AZGAAR_MARKER_DISPOSITION_IMPLEMENTED: return "implemented";
    case AZGAAR_MARKER_DISPOSITION_DEFERRED: return "deferred";
    case AZGAAR_MARKER_DISPOSITION_UNSUPPORTED: return "unsupported";
    case AZGAAR_MARKER_DISPOSITION_PLACEHOLDER: return "placeholder";
    }
    return "unsupported";
}

static i32 azgaarHex4(const char* s) {
    i32 v = 0;
    for (i32 k = 0; k < 4; k++) {
        char c = s[k];
        if (c >= '0' && c <= '9')
            v = (v << 4) + (c - '0');
        else if (c >= 'a' && c <= 'f')
            v = (v << 4) + (c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            v = (v << 4) + (c - 'A' + 10);
        else
            return -1;
    }
    return v;
}

// FMG notes/HTML fragments can carry orphan surrogate escapes (\uD800..\uDFFF)
// that Jansson rejects.  Retry the parse with those code units replaced by
// U+FFFD; the replacement is the same 6 bytes, so offsets stay valid.
static json_t* azgaarJsonLoadLenient(const char* data, u32 len, json_error_t* jerr) {
    json_t* root = json_loadb(data, len, 0, jerr);
    if (root) return root;

    std::vector<char> sanitized(data, data + len);
    u32 i = 0u;
    while (i + 1u < len) {
        if (sanitized[i] != '\\') {
            i++;
            continue;
        }
        if (sanitized[i + 1u] != 'u') {
            i += 2u;
            continue;
        }
        if (i + 6u > len) break;
        i32 v = azgaarHex4(sanitized.data() + i + 2u);
        if (v < 0) {
            i += 2u;
            continue;
        }
        bool high = v >= 0xd800 && v <= 0xdbff;
        bool low  = v >= 0xdc00 && v <= 0xdfff;
        if (high && i + 12u <= len && sanitized[i + 6u] == '\\' && sanitized[i + 7u] == 'u') {
            i32 lo = azgaarHex4(sanitized.data() + i + 8u);
            if (lo >= 0xdc00 && lo <= 0xdfff) {
                i += 12u;
                continue;
            }
        }
        if (high || low) {
            memcpy(sanitized.data() + i, "\\uFFFD", 6u);
            i += 6u;
            continue;
        }
        i += 6u;
    }
    return json_loadb(sanitized.data(), sanitized.size(), 0, jerr);
}

// Parse section 35 markers into world->markers (positions -> world space).
// All markers are kept (kind OTHER included) so ids stay stable; the landmark
// system filters by kind.  Failure-tolerant: a missing section leaves zero
// markers.
static void parseMarkers(AzgaarWorld* world, const AzgaarMapDocument& document) {
    u32 len = 0u;
    const char* json = azgaarRecordData(document.get(AzgaarMapMarkers), &len);
    if (!json || len == 0u) {
        utils::warn("Azgaar .map has no markers section (35); no landmarks");
        return;
    }
    json_error_t jerr = {};
    json_t* arr = azgaarJsonLoadLenient(json, len, &jerr);
    if (!arr || !json_is_array(arr)) {
        utils::warn("Azgaar .map markers section is malformed; no landmarks (%s)", jerr.text);
        if (arr) json_decref(arr);
        return;
    }
    u32 count = static_cast<u32>(json_array_size(arr));
    if (count == 0u) {
        json_decref(arr);
        return;
    }

    world->markers.resize(count);
    world->markerCount = count;
    u32 implemented = 0u, deferred = 0u, unsupported = 0u, placeholders = 0u;
    std::map<std::string, u32> typeCounts;
    for (u32 i = 0u; i < count; i++) {
        AzgaarMarker* m = &world->markers[i];
        *m = AzgaarMarker{};
        m->id = static_cast<u32>(i + 1u);
        json_t* obj = json_array_get(arr, i);
        if (!json_is_object(obj)) {
            m->disposition = AZGAAR_MARKER_DISPOSITION_UNSUPPORTED;
            unsupported++;
            typeCounts["<missing>"]++;
            continue;
        }
        const char* rawType = jsonStringOr(obj, "type", "");
        const AzgaarMarkerTypeDef* def = findMarkerTypeDef(rawType);
        m->type = rawType ? rawType : "";
        m->name = jsonStringOr(obj, "name", "");
        m->note = jsonStringOr(obj, "note", "");
        m->kind = def ? def->kind : AZGAAR_MARKER_OTHER;
        m->disposition = def ? effectiveMarkerDisposition(def) : AZGAAR_MARKER_DISPOSITION_UNSUPPORTED;
        float x = static_cast<float>(jsonNumberOr(obj, "x", 0.0));
        float y = static_cast<float>(jsonNumberOr(obj, "y", 0.0));
        m->x    = x;
        m->y    = y;
        azgaarMapToWorld(world, x, y, &m->wx, &m->wz);
        m->cell = static_cast<u32>(jsonNumberOr(obj, "cell", 0.0));
        m->size = static_cast<float>(jsonNumberOr(obj, "size", 1.0));
        typeCounts[m->type]++;
        switch (m->disposition) {
        case AZGAAR_MARKER_DISPOSITION_IMPLEMENTED: implemented++; break;
        case AZGAAR_MARKER_DISPOSITION_DEFERRED: deferred++; break;
        case AZGAAR_MARKER_DISPOSITION_UNSUPPORTED: unsupported++; break;
        case AZGAAR_MARKER_DISPOSITION_PLACEHOLDER: placeholders++; break;
        }
    }
    json_decref(arr);

    // Log one registry entry per raw type, including aliases and unknown types.
    // This makes deferred content visible in the load log instead of silently
    // disappearing into the old OTHER/skipped category.
    for (const auto& entry : typeCounts) {
        const char* rawType = entry.first.empty() ? "" : entry.first.c_str();
        const AzgaarMarkerTypeDef* def = findMarkerTypeDef(rawType);
        const AzgaarMarkerDisposition disposition = effectiveMarkerDisposition(def);
        const char* reason = def && def->reason ? def->reason
                                                : (disposition == AZGAAR_MARKER_DISPOSITION_UNSUPPORTED
                                                       ? "unknown marker type"
                                                       : "rendered by AzgaarLandmarks");
        utils::info("Azgaar marker registry: type=%s count=%u disposition=%s reason=%s",
                    entry.first.empty() ? "<missing>" : entry.first.c_str(), entry.second,
                    markerDispositionName(disposition), reason);
    }
    utils::info("Azgaar markers parsed: %u total (implemented=%u deferred=%u unsupported=%u placeholders=%u)",
                count, implemented, deferred, unsupported, placeholders);
}

// Parse pack.cells into a parallel array used only for zone (province/state)
// lookups. Positions and ids come straight from the pack; index 0 is skipped
// naturally because it has no zone data worth showing.
static AzgaarRouteGroup parseRouteGroup(const char* group) {
    if (group && strcmp(group, "trails") == 0) return AZGAAR_ROUTE_TRAIL;
    if (group && strcmp(group, "searoutes") == 0) return AZGAAR_ROUTE_SEAROUTE;
    return AZGAAR_ROUTE_ROAD;
}

static bool azgaarParseRoutePoints(json_t* points, std::vector<AzgaarRoutePoint>* out) {
    if (!json_is_array(points)) return false;
    out->clear();
    u32 count = static_cast<u32>(json_array_size(points));
    out->resize(count);
    for (u32 i = 0u; i < count; ++i) {
        json_t* point = json_array_get(points, i);
        AzgaarRoutePoint* result = &(*out)[i];
        *result = AzgaarRoutePoint{};
        if (json_is_array(point) && json_array_size(point) >= 2u &&
            json_is_number(json_array_get(point, 0u)) && json_is_number(json_array_get(point, 1u))) {
            result->x = static_cast<float>(json_number_value(json_array_get(point, 0u)));
            result->y = static_cast<float>(json_number_value(json_array_get(point, 1u)));
            if (json_array_size(point) >= 3u && json_is_number(json_array_get(point, 2u))) {
                result->cell = static_cast<u32>(json_number_value(json_array_get(point, 2u)));
            }
        } else if (json_is_object(point) && json_is_number(json_object_get(point, "x")) &&
                   json_is_number(json_object_get(point, "y"))) {
            result->x = static_cast<float>(jsonNumberOr(point, "x", 0.0));
            result->y = static_cast<float>(jsonNumberOr(point, "y", 0.0));
            result->cell = static_cast<u32>(jsonNumberOr(point, "cell", 0.0));
        } else {
            out->clear();
            return false;
        }
    }
    return true;
}

static bool parseRoutesArray(AzgaarWorld* world, json_t* routes) {
    if (!json_is_array(routes)) return false;

    world->routeCount = static_cast<u32>(json_array_size(routes));
    if (!world->routeCount) return true;

    world->routes.resize(world->routeCount);
    u32 roadCount = 0, trailCount = 0, seaCount = 0;

    for (u32 i = 0; i < world->routeCount; ++i) {
        AzgaarRoute* route = &world->routes[i];
        *route             = AzgaarRoute{};
        json_t* obj        = json_array_get(routes, i);
        if (!json_is_object(obj)) continue;

        const char* group = jsonStringOr(obj, "group", "roads");
        route->group      = parseRouteGroup(group);
        if (route->group == AZGAAR_ROUTE_ROAD)
            roadCount++;
        else if (route->group == AZGAAR_ROUTE_TRAIL)
            trailCount++;
        else
            seaCount++;

        snprintf(route->name, sizeof(route->name), "%s", jsonStringOr(obj, "name", ""));
        route->length  = static_cast<float>(jsonNumberOr(obj, "length", 0.0));
        route->feature = static_cast<u32>(jsonNumberOr(obj, "feature", 0.0));

        json_t* points = json_object_get(obj, "points");
        if (!azgaarParseRoutePoints(points, &route->points)) continue;
        route->pointCount = static_cast<u32>(route->points.size());
    }

    utils::info("Azgaar routes parsed: roads=%u trails=%u searoutes=%u", roadCount, trailCount, seaCount);
    return true;
}

static void parseNamedRegions(AzgaarNamedRegion* out, u32 count, json_t* arr) {
    for (u32 i = 0; i < count; i++) {
        out[i].id = i;
        out[i].name[0] = '\0';
        out[i].type[0] = '\0';
        out[i].center = 0u;
        json_t* entry  = json_array_get(arr, i);
        // Azgaar uses index 0 as a placeholder (e.g. provinces[0] is the bare
        // integer 0); non-object entries are left with an empty name.
        if (!json_is_object(entry)) continue;
        const char* name = jsonStringOr(entry, "name", "");
        snprintf(out[i].name, sizeof(out[i].name), "%s", name);
        snprintf(out[i].type, sizeof(out[i].type), "%s", jsonStringOr(entry, "type", ""));
        out[i].center = static_cast<u32>(jsonNumberOr(entry, "center", 0.0));
        // Authored region colour (FMG hex string).  States feed the settlement
        // trim/band colour (workstream D); provinces ignore it.
        const char* color = jsonStringOr(entry, "color", nullptr);
        if (color) {
            azgaarHexToRgb(color, out[i].color);
        } else {
            out[i].color[0] = 0.6f;
            out[i].color[1] = 0.6f;
            out[i].color[2] = 0.6f; // neutral grey fallback
        }
    }
}

static i32 clampGridIndex(i32 i, u32 count) {
    if (i < 0) return 0;
    if (i >= static_cast<i32>(count)) return static_cast<i32>(count) - 1;
    return i;
}

static float catmullRom(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

static bool buildCellGrid(AzgaarWorld* world) {
    if (world->cells.empty() || world->cellCount == 0) return false;
    if (world->widthPx <= 0.0 || world->heightPx <= 0.0) return false;

    const float area = static_cast<float>(world->widthPx * world->heightPx);
    float spacing    = sqrtf(area / static_cast<float>(world->cellCount));
    if (spacing < 1.0f) spacing = 1.0f;

    AzgaarCellGrid* g = &world->cellGrid;
    g->bucketSize     = spacing;
    g->invBucketSize  = 1.0f / spacing;
    g->cols           = static_cast<u32>(ceilf(static_cast<float>(world->widthPx) / spacing));
    g->rows           = static_cast<u32>(ceilf(static_cast<float>(world->heightPx) / spacing));
    if (g->cols == 0) g->cols = 1;
    if (g->rows == 0) g->rows = 1;
    const u32 bucketCount = g->cols * g->rows;

    std::vector<u32> counts(bucketCount, 0u);
    std::vector<u32> cellBucket(world->cellCount);

    for (u32 i = 0; i < world->cellCount; i++) {
        i32 bx = static_cast<i32>(world->cells[i].x * g->invBucketSize);
        i32 by = static_cast<i32>(world->cells[i].y * g->invBucketSize);
        if (bx < 0)
            bx = 0;
        else if (bx >= static_cast<i32>(g->cols))
            bx = static_cast<i32>(g->cols) - 1;
        if (by < 0)
            by = 0;
        else if (by >= static_cast<i32>(g->rows))
            by = static_cast<i32>(g->rows) - 1;
        u32 b         = static_cast<u32>(by) * g->cols + static_cast<u32>(bx);
        cellBucket[i] = b;
        counts[b]++;
    }

    g->bucketStart.resize(bucketCount + 1u);
    u32 sum        = 0;
    for (u32 i = 0; i < bucketCount; i++) {
        g->bucketStart[i] = sum;
        sum += counts[i];
    }
    g->bucketStart[bucketCount] = sum;

    g->bucketCells.resize(world->cellCount);
    for (u32 i = 0; i < bucketCount; i++) counts[i] = 0;
    for (u32 i = 0; i < world->cellCount; i++) {
        u32 b               = cellBucket[i];
        u32 pos             = g->bucketStart[b] + counts[b]++;
        g->bucketCells[pos] = i;
    }

    return true;
}

static bool buildPackCellGrid(AzgaarWorld* world) {
    if (world->packCells.empty() || world->packCellCount == 0u || world->widthPx <= 0.0 || world->heightPx <= 0.0) {
        return false;
    }
    const float area = static_cast<float>(world->widthPx * world->heightPx);
    float spacing = sqrtf(area / static_cast<float>(world->packCellCount));
    if (spacing < 1.0f) spacing = 1.0f;

    AzgaarCellGrid* g = &world->packCellGrid;
    g->bucketSize = spacing;
    g->invBucketSize = 1.0f / spacing;
    g->cols = static_cast<u32>(ceilf(static_cast<float>(world->widthPx) / spacing));
    g->rows = static_cast<u32>(ceilf(static_cast<float>(world->heightPx) / spacing));
    if (g->cols == 0u) g->cols = 1u;
    if (g->rows == 0u) g->rows = 1u;
    size_t bucketCount64 = static_cast<size_t>(g->cols) * g->rows;
    if (bucketCount64 > 0xFFFFFFFFu) return false;
    u32 bucketCount = static_cast<u32>(bucketCount64);

    std::vector<u32> counts(bucketCount, 0u);
    std::vector<u32> cellBucket(world->packCellCount);
    for (u32 i = 0u; i < world->packCellCount; ++i) {
        i32 bx = static_cast<i32>(world->packCells[i].x * g->invBucketSize);
        i32 by = static_cast<i32>(world->packCells[i].y * g->invBucketSize);
        if (bx < 0) bx = 0;
        else if (bx >= static_cast<i32>(g->cols)) bx = static_cast<i32>(g->cols) - 1;
        if (by < 0) by = 0;
        else if (by >= static_cast<i32>(g->rows)) by = static_cast<i32>(g->rows) - 1;
        u32 bucket = static_cast<u32>(by) * g->cols + static_cast<u32>(bx);
        cellBucket[i] = bucket;
        counts[bucket]++;
    }

    g->bucketStart.resize(static_cast<size_t>(bucketCount) + 1u);
    u32 sum = 0u;
    for (u32 i = 0u; i < bucketCount; ++i) {
        g->bucketStart[i] = sum;
        sum += counts[i];
    }
    g->bucketStart[bucketCount] = sum;
    g->bucketCells.resize(world->packCellCount);
    for (u32 i = 0u; i < bucketCount; ++i) counts[i] = 0u;
    for (u32 i = 0u; i < world->packCellCount; ++i) {
        u32 bucket = cellBucket[i];
        u32 position = g->bucketStart[bucket] + counts[bucket]++;
        g->bucketCells[position] = i;
    }
    return true;
}

static void azgaarVisitBucket(const AzgaarWorld* world,
                              const AzgaarCellGrid* g,
                              i32 i,
                              i32 j,
                              float xPx,
                              float yPx,
                              u32 K,
                              float* dist2,
                              float* h,
                              bool* exact,
                              float* exactH) {
    if (i < 0 || j < 0 || i >= static_cast<i32>(g->cols) || j >= static_cast<i32>(g->rows)) return;
    u32 b = static_cast<u32>(j) * g->cols + static_cast<u32>(i);
    u32 s = g->bucketStart[b];
    u32 e = g->bucketStart[b + 1];
    for (u32 n = s; n < e; n++) {
        const AzgaarCell* cell = &world->cells[g->bucketCells[n]];
        float dx               = cell->x - xPx;
        float dy               = cell->y - yPx;
        float d                = dx * dx + dy * dy;
        if (d < 0.0001f) {
            *exact  = true;
            *exactH = cell->height;
            return;
        }
        u32 worst = 0;
        for (u32 k = 1; k < K; k++) {
            if (dist2[k] > dist2[worst]) worst = k;
        }
        if (d < dist2[worst]) {
            dist2[worst] = d;
            h[worst]     = cell->height;
        }
    }
}

static void azgaarKNearestCells(const AzgaarWorld* world,
                                float xPx,
                                float yPx,
                                u32 K,
                                float* dist2,
                                float* h,
                                bool* exact,
                                float* exactH) {
    const AzgaarCellGrid* g = &world->cellGrid;

    if (g->bucketStart.empty() || g->bucketCells.empty() || g->cols == 0 || g->rows == 0) {
        for (u32 i = 0; i < world->cellCount; i++) {
            const AzgaarCell* cell = &world->cells[i];
            float dx               = cell->x - xPx;
            float dy               = cell->y - yPx;
            float d                = dx * dx + dy * dy;
            if (d < 0.0001f) {
                *exact  = true;
                *exactH = cell->height;
                return;
            }
            u32 worst = 0;
            for (u32 k = 1; k < K; k++) {
                if (dist2[k] > dist2[worst]) worst = k;
            }
            if (d < dist2[worst]) {
                dist2[worst] = d;
                h[worst]     = cell->height;
            }
        }
        return;
    }

    // Clamp the query to the data extent (see nearestTwoCellIndices): keeps
    // the ring search O(1) for the many samples that fall outside the map.
    if (xPx < 0.0f)
        xPx = 0.0f;
    else if (xPx > static_cast<float>(world->widthPx))
        xPx = static_cast<float>(world->widthPx);
    if (yPx < 0.0f)
        yPx = 0.0f;
    else if (yPx > static_cast<float>(world->heightPx))
        yPx = static_cast<float>(world->heightPx);

    i32 bx = static_cast<i32>(xPx * g->invBucketSize);
    i32 by = static_cast<i32>(yPx * g->invBucketSize);
    if (bx < 0)
        bx = 0;
    else if (bx >= static_cast<i32>(g->cols))
        bx = static_cast<i32>(g->cols) - 1;
    if (by < 0)
        by = 0;
    else if (by >= static_cast<i32>(g->rows))
        by = static_cast<i32>(g->rows) - 1;

    const i32 maxR = static_cast<i32>(g->cols > g->rows ? g->cols : g->rows);
    const float bs = g->bucketSize;

    for (i32 r = 0; r < maxR; r++) {
        if (r == 0) {
            azgaarVisitBucket(world, g, bx, by, xPx, yPx, K, dist2, h, exact, exactH);
        } else {
            i32 i0 = bx - r, i1 = bx + r;
            i32 j0 = by - r, j1 = by + r;
            for (i32 i = i0; i <= i1; i++) {
                azgaarVisitBucket(world, g, i, j0, xPx, yPx, K, dist2, h, exact, exactH);
                azgaarVisitBucket(world, g, i, j1, xPx, yPx, K, dist2, h, exact, exactH);
            }
            for (i32 j = j0 + 1; j < j1; j++) {
                azgaarVisitBucket(world, g, i0, j, xPx, yPx, K, dist2, h, exact, exactH);
                azgaarVisitBucket(world, g, i1, j, xPx, yPx, K, dist2, h, exact, exactH);
            }
        }

        if (*exact) return;

        float dmax = dist2[0];
        for (u32 k = 1; k < K; k++) {
            if (dist2[k] > dmax) dmax = dist2[k];
        }
        float thr = static_cast<float>(r) * bs;
        thr       = thr * thr;
        if (dmax <= thr) return;
    }
}

static void nearestTwoConsider(const AzgaarWorld* world,
                               u32 cellIndex,
                               float xPx,
                               float yPx,
                               float bestDist2[2],
                               u32 bestIndex[2]) {
    const AzgaarCell* cell = &world->cells[cellIndex];
    float dx               = cell->x - xPx;
    float dy               = cell->y - yPx;
    float d                = dx * dx + dy * dy;

    if (d < bestDist2[0]) {
        bestDist2[1] = bestDist2[0];
        bestIndex[1] = bestIndex[0];
        bestDist2[0] = d;
        bestIndex[0] = cellIndex;
    } else if (d < bestDist2[1]) {
        bestDist2[1] = d;
        bestIndex[1] = cellIndex;
    }
}

static void visitNearestTwoBucket(const AzgaarWorld* world,
                                  const AzgaarCellGrid* g,
                                  i32 i,
                                  i32 j,
                                  float xPx,
                                  float yPx,
                                  float bestDist2[2],
                                  u32 bestIndex[2]) {
    if (i < 0 || j < 0 || i >= static_cast<i32>(g->cols) || j >= static_cast<i32>(g->rows)) return;
    u32 b = static_cast<u32>(j) * g->cols + static_cast<u32>(i);
    for (u32 n = g->bucketStart[b]; n < g->bucketStart[b + 1]; n++) {
        nearestTwoConsider(world, g->bucketCells[n], xPx, yPx, bestDist2, bestIndex);
    }
}

static void nearestTwoCellIndices(const AzgaarWorld* world,
                                  float xPx,
                                  float yPx,
                                  u32 bestIndex[2],
                                  float bestDist2[2]) {
    bestIndex[0] = bestIndex[1] = (u32)-1;
    bestDist2[0] = bestDist2[1] = FLT_MAX;
    if (!world || world->cells.empty() || world->cellCount == 0) return;

    const AzgaarCellGrid* g = &world->cellGrid;
    if (g->bucketStart.empty() || g->bucketCells.empty() || g->cols == 0 || g->rows == 0) {
        for (u32 i = 0; i < world->cellCount; i++) {
            nearestTwoConsider(world, i, xPx, yPx, bestDist2, bestIndex);
        }
        return;
    }

    // Clamp the query to the data extent. Streamed terrain tiles are far larger
    // than the Azgaar map world, so most height samples land well outside the
    // map; without clamping the expanding ring search has to walk out to the
    // query distance and degrades to ~O(cellCount) per sample. Out-of-map
    // points resolve to the nearest boundary cell, which is the right height
    // for an edge sample anyway.
    if (xPx < 0.0f)
        xPx = 0.0f;
    else if (xPx > static_cast<float>(world->widthPx))
        xPx = static_cast<float>(world->widthPx);
    if (yPx < 0.0f)
        yPx = 0.0f;
    else if (yPx > static_cast<float>(world->heightPx))
        yPx = static_cast<float>(world->heightPx);

    i32 bx = static_cast<i32>(xPx * g->invBucketSize);
    i32 by = static_cast<i32>(yPx * g->invBucketSize);
    if (bx < 0)
        bx = 0;
    else if (bx >= static_cast<i32>(g->cols))
        bx = static_cast<i32>(g->cols) - 1;
    if (by < 0)
        by = 0;
    else if (by >= static_cast<i32>(g->rows))
        by = static_cast<i32>(g->rows) - 1;

    const i32 maxR = static_cast<i32>(g->cols > g->rows ? g->cols : g->rows);
    const float bs = g->bucketSize;
    for (i32 r = 0; r < maxR; r++) {
        if (r == 0) {
            visitNearestTwoBucket(world, g, bx, by, xPx, yPx, bestDist2, bestIndex);
        } else {
            i32 i0 = bx - r, i1 = bx + r;
            i32 j0 = by - r, j1 = by + r;
            for (i32 i = i0; i <= i1; i++) {
                visitNearestTwoBucket(world, g, i, j0, xPx, yPx, bestDist2, bestIndex);
                visitNearestTwoBucket(world, g, i, j1, xPx, yPx, bestDist2, bestIndex);
            }
            for (i32 j = j0 + 1; j < j1; j++) {
                visitNearestTwoBucket(world, g, i0, j, xPx, yPx, bestDist2, bestIndex);
                visitNearestTwoBucket(world, g, i1, j, xPx, yPx, bestDist2, bestIndex);
            }
        }

        float thr = static_cast<float>(r) * bs;
        if (bestIndex[1] != (u32)-1 && bestDist2[1] <= thr * thr) return;
    }
}

static u32 nearestCellIndex(const AzgaarWorld* world, float xPx, float yPx) {
    u32 bestIndex[2];
    float bestDist2[2];
    nearestTwoCellIndices(world, xPx, yPx, bestIndex, bestDist2);
    return bestIndex[0];
}

float azgaarWorldSampleHeightNearest(const AzgaarWorld* world, float xPx, float yPx) {
    u32 cellIndex = nearestCellIndex(world, xPx, yPx);
    return cellIndex != (u32)-1 ? world->cells[cellIndex].height : 0.0f;
}

float azgaarWorldSampleHeightCell(const AzgaarWorld* world,
                                  float xPx,
                                  float yPx,
                                  u32* outCellIndex) {
    u32 cellIndex = nearestCellIndex(world, xPx, yPx);
    if (outCellIndex) *outCellIndex = cellIndex;
    return cellIndex != (u32)-1 ? world->cells[cellIndex].height : 0.0f;
}

float azgaarWorldSampleHeightSmooth(const AzgaarWorld* world, float xPx, float yPx) {
    if (!world || world->cells.empty() || world->cellCount == 0) return 0.0f;

    if (!world->heightGrid.empty() && world->heightGridWidth > 1 && world->heightGridHeight > 1) {
        float cellW = static_cast<float>(world->widthPx) / static_cast<float>(world->heightGridWidth);
        float cellH = static_cast<float>(world->heightPx) / static_cast<float>(world->heightGridHeight);
        float gx    = xPx / cellW - 0.5f;
        float gy    = yPx / cellH - 0.5f;

        i32 x1   = static_cast<i32>(floorf(gx));
        i32 y1   = static_cast<i32>(floorf(gy));
        float tx = gx - static_cast<float>(x1);
        float ty = gy - static_cast<float>(y1);

        if (x1 < 0) {
            x1 = 0;
            tx = 0.0f;
        }
        if (y1 < 0) {
            y1 = 0;
            ty = 0.0f;
        }
        if (x1 >= static_cast<i32>(world->heightGridWidth) - 1) {
            x1 = static_cast<i32>(world->heightGridWidth) - 2;
            tx = 1.0f;
        }
        if (y1 >= static_cast<i32>(world->heightGridHeight) - 1) {
            y1 = static_cast<i32>(world->heightGridHeight) - 2;
            ty = 1.0f;
        }

        u32 w = world->heightGridWidth;
        float rows[4];
        for (i32 r = -1; r <= 2; r++) {
            i32 sy = clampGridIndex(y1 + r, world->heightGridHeight);
            float p[4];
            for (i32 c = -1; c <= 2; c++) {
                i32 sx   = clampGridIndex(x1 + c, world->heightGridWidth);
                p[c + 1] = world->heightGrid[static_cast<u32>(sy) * w + static_cast<u32>(sx)];
            }
            rows[r + 1] = catmullRom(p[0], p[1], p[2], p[3], tx);
        }

        float h = catmullRom(rows[0], rows[1], rows[2], rows[3], ty);
        if (h < 0.0f)
            h = 0.0f;
        else if (h > 100.0f)
            h = 100.0f;
        return h;
    }

    enum { K = 16 };

    float dist2[K];
    float h[K];
    for (u32 k = 0; k < K; k++) {
        dist2[k] = FLT_MAX;
        h[k]     = 0.0f;
    }
    bool exact   = false;
    float exactH = 0.0f;
    azgaarKNearestCells(world, xPx, yPx, K, dist2, h, &exact, &exactH);
    if (exact) return exactH;

    const float cellSpacing = world->cellGrid.bucketSize > 0.0f ? world->cellGrid.bucketSize : 1.0f;
    const float softR       = cellSpacing * 1.5f;
    const float soft2       = softR * softR;

    float weighted  = 0.0f;
    float weightSum = 0.0f;
    for (u32 k = 0; k < K; k++) {
        if (dist2[k] == FLT_MAX) continue;
        float w = 1.0f / (dist2[k] + soft2);
        weighted += h[k] * w;
        weightSum += w;
    }

    return weightSum > 0.0f ? weighted / weightSum : 0.0f;
}

u32 azgaarWorldFindPackCell(const AzgaarWorld* world, float xPx, float yPx) {
    if (!world || !world->packDataValid || world->packCells.empty() || world->packCellCount == 0u) {
        return 0xFFFFFFFFu;
    }

    const AzgaarCellGrid* g = &world->packCellGrid;
    if (g->bucketStart.empty() || g->bucketCells.empty() || g->cols == 0u || g->rows == 0u) {
        u32 best = 0xFFFFFFFFu;
        float bestDist2 = FLT_MAX;
        for (u32 i = 0u; i < world->packCellCount; ++i) {
            float dx = world->packCells[i].x - xPx;
            float dy = world->packCells[i].y - yPx;
            float d = dx * dx + dy * dy;
            if (d < bestDist2) {
                bestDist2 = d;
                best = i;
            }
        }
        return best;
    }

    if (xPx < 0.0f) xPx = 0.0f;
    else if (xPx > static_cast<float>(world->widthPx)) xPx = static_cast<float>(world->widthPx);
    if (yPx < 0.0f) yPx = 0.0f;
    else if (yPx > static_cast<float>(world->heightPx)) yPx = static_cast<float>(world->heightPx);

    i32 bx = static_cast<i32>(xPx * g->invBucketSize);
    i32 by = static_cast<i32>(yPx * g->invBucketSize);
    if (bx < 0) bx = 0;
    else if (bx >= static_cast<i32>(g->cols)) bx = static_cast<i32>(g->cols) - 1;
    if (by < 0) by = 0;
    else if (by >= static_cast<i32>(g->rows)) by = static_cast<i32>(g->rows) - 1;

    u32 best = 0xFFFFFFFFu;
    float bestDist2 = FLT_MAX;
    auto visit = [&](i32 i, i32 j) {
        if (i < 0 || j < 0 || i >= static_cast<i32>(g->cols) || j >= static_cast<i32>(g->rows)) return;
        u32 bucket = static_cast<u32>(j) * g->cols + static_cast<u32>(i);
        for (u32 n = g->bucketStart[bucket]; n < g->bucketStart[bucket + 1u]; ++n) {
            u32 index = g->bucketCells[n];
            const AzgaarPackCell& cell = world->packCells[index];
            float dx = cell.x - xPx;
            float dy = cell.y - yPx;
            float d = dx * dx + dy * dy;
            if (d < bestDist2) {
                bestDist2 = d;
                best = index;
            }
        }
    };

    const i32 maxR = static_cast<i32>(g->cols > g->rows ? g->cols : g->rows);
    for (i32 r = 0; r < maxR; ++r) {
        if (r == 0) {
            visit(bx, by);
        } else {
            i32 i0 = bx - r, i1 = bx + r;
            i32 j0 = by - r, j1 = by + r;
            for (i32 i = i0; i <= i1; ++i) {
                visit(i, j0);
                visit(i, j1);
            }
            for (i32 j = j0 + 1; j < j1; ++j) {
                visit(i0, j);
                visit(i1, j);
            }
        }
        float threshold = static_cast<float>(r) * g->bucketSize;
        if (best != 0xFFFFFFFFu && bestDist2 <= threshold * threshold) break;
    }
    return best;
}

static bool azgaarValidatePackSpatialIndex(const AzgaarWorld* world) {
    if (!world->packDataValid) return true;
    auto distance2 = [&](u32 index, float x, float y) {
        float dx = world->packCells[index].x - x;
        float dy = world->packCells[index].y - y;
        return dx * dx + dy * dy;
    };
    auto linearNearest = [&](float x, float y) {
        u32 best = 0xFFFFFFFFu;
        float bestDistance = FLT_MAX;
        for (u32 i = 0u; i < world->packCellCount; ++i) {
            float distance = distance2(i, x, y);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = i;
            }
        }
        return best;
    };
    auto checkQuery = [&](float x, float y) {
        u32 indexed = azgaarWorldFindPackCell(world, x, y);
        u32 linear = linearNearest(x, y);
        if (indexed == 0xFFFFFFFFu || linear == 0xFFFFFFFFu ||
            distance2(indexed, x, y) > distance2(linear, x, y) + 0.05f) {
            utils::warn("Azgaar pack spatial query mismatch at %.3f,%.3f (indexed=%u linear=%u)",
                        x,
                        y,
                        indexed,
                        linear);
            return false;
        }
        return true;
    };

    const float queries[][2] = {
        {0.0f, 0.0f},
        {static_cast<float>(world->widthPx), static_cast<float>(world->heightPx)},
        {-1.0f, -1.0f},
        {static_cast<float>(world->widthPx) + 1.0f, static_cast<float>(world->heightPx) + 1.0f},
    };
    for (const auto& query : queries) {
        if (!checkQuery(query[0], query[1])) return false;
    }
    for (u32 k = 0u; k < 32u; ++k) {
        float x = static_cast<float>((k * 73u) % 257u) / 256.0f * static_cast<float>(world->widthPx);
        float y = static_cast<float>((k * 151u) % 251u) / 250.0f * static_cast<float>(world->heightPx);
        if (!checkQuery(x, y)) return false;
    }
    for (u32 k = 0u; k < 16u; ++k) {
        u32 index = (k * 7919u) % world->packCellCount;
        const AzgaarPackCell& cell = world->packCells[index];
        if (!checkQuery(cell.x, cell.y)) return false;
    }
    return true;
}

const AzgaarPackCell* azgaarWorldPackCellAt(const AzgaarWorld* world, u32 index) {
    if (!world || !world->packDataValid || index >= world->packCellCount) return nullptr;
    return &world->packCells[index];
}

void azgaarWorldSampleZone(const AzgaarWorld* world,
                           float xPx,
                           float yPx,
                           AzgaarZoneInfo* out,
                           u32* outPackCellIndex) {
    if (out) {
        out->provinceId = 0u;
        out->stateId = 0u;
        out->provinceName = "";
        out->stateName = "";
    }
    if (outPackCellIndex) *outPackCellIndex = 0u;
    if (!out) return;

    u32 index = azgaarWorldFindPackCell(world, xPx, yPx);
    if (index == 0xFFFFFFFFu) return;
    const AzgaarPackCell* cell = azgaarWorldPackCellAt(world, index);
    if (!cell) return;
    if (outPackCellIndex) *outPackCellIndex = index;
    out->provinceId = cell->province;
    out->stateId = cell->state;
    if (out->provinceId > 0u && out->provinceId < world->provinceCount && !world->provinces.empty()) {
        out->provinceName = world->provinces[out->provinceId].name;
    }
    if (out->stateId > 0u && out->stateId < world->stateCount && !world->states.empty()) {
        out->stateName = world->states[out->stateId].name;
    }
}

// ===================== .map (native Azgaar save) loading =====================
//
// Azgaar's native ".map" save is a text format: pipe-delimited lines joined by
// CRLF. The loader retains the point positions and scalar arrays needed by the
// heightmap/climate grids and the nearest-cell spatial index.

// Returns a pointer (within `line`) and length of the k-th pipe-delimited field.
static const char* azgaarMapField(const char* line, u32 len, u32 index, u32* outLen) {
    u32 start = 0;
    u32 cur   = 0;
    while (start <= len) {
        u32 end = start;
        while (end < len && line[end] != '|') end++;
        if (cur == index) {
            *outLen = end - start;
            return line + start;
        }
        cur++;
        if (end >= len) return nullptr;
        start = end + 1u;
    }
    return nullptr;
}

static double azgaarMapFieldDouble(const char* line, u32 len, u32 index, double fallback) {
    u32 fLen      = 0;
    const char* f = azgaarMapField(line, len, index, &fLen);
    if (!f || fLen == 0 || fLen >= 64) return fallback;
    char buf[64];
    memcpy(buf, f, fLen);
    buf[fLen] = '\0';
    char* end = nullptr;
    double v  = strtod(buf, &end);
    if (end == buf) return fallback;
    return v;
}

static void azgaarMapFieldStr(const char* line,
                              u32 len,
                              u32 index,
                              char* out,
                              u32 outSize,
                              const char* fallback) {
    u32 fLen      = 0;
    const char* f = azgaarMapField(line, len, index, &fLen);
    if (!f || fLen == 0) {
        snprintf(out, outSize, "%s", fallback);
        return;
    }
    u32 n = fLen < outSize - 1u ? fLen : outSize - 1u;
    memcpy(out, f, n);
    out[n] = '\0';
}

// Parse a comma-separated signed-integer section (FMG .map stores the grid
// cell scalar arrays this way) into `out[0..count)`.  Missing/short sections
// leave the buffer zeroed.  Tolerates stray commas / whitespace like the
// height parser does.
static void azgaarParseCsvInts(const char* csv, u32 csvLen, i32* out, u32 count) {
    if (!csv || csvLen == 0u || !out || count == 0u) return;
    u32 i            = 0u;
    const char* s    = csv;
    const char* endp = csv + csvLen;
    while (i < count && s < endp) {
        while (s < endp && (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t')) s++;
        if (s >= endp) break;
        char* term = nullptr;
        long v     = strtol(s, &term, 10);
        if (term == s) break;
        out[i++] = static_cast<i32>(v);
        s        = term;
        while (s < endp && *s == ',') s++;
    }
}

static bool azgaarPackReadCsv(const AzgaarMapRecord* record, u32 expected, std::vector<double>* out) {
    out->clear();
    if (!record || !record->data || record->size == 0u) return false;
    const char* s = record->data;
    const char* end = record->data + record->size;
    while (true) {
        while (s < end && (isspace(static_cast<unsigned char>(*s)) || *s == ',')) ++s;
        if (s >= end) break;
        char* term = nullptr;
        double value = strtod(s, &term);
        if (term == s || term > end || !isfinite(value)) return false;
        out->push_back(value);
        s = term;
        while (s < end && isspace(static_cast<unsigned char>(*s))) ++s;
        if (s < end && *s != ',') return false;
        if (s < end) ++s;
    }
    return out->size() == expected;
}

static bool azgaarPackReadArray(const AzgaarMapDocument& document,
                                AzgaarMapLogicalSection section,
                                u32 expected,
                                bool required,
                                std::vector<double>* out) {
    const AzgaarMapRecord* record = document.get(section);
    if (!record || record->size == 0u) {
        utils::warn("Azgaar %s is %s; %s",
                    azgaarMapLogicalSectionName(section),
                    record ? "empty" : "missing",
                    required ? "pack data is disabled" : "optional collection stays empty");
        out->clear();
        return !required;
    }
    if (!azgaarPackReadCsv(record, expected, out)) {
        utils::warn("Azgaar %s does not contain exactly %u numeric values; %s",
                    azgaarMapLogicalSectionName(section),
                    expected,
                    required ? "pack data is disabled" : "optional collection stays empty");
        out->clear();
        return !required;
    }
    return true;
}

static bool azgaarPackAssignU32(const std::vector<double>& values, u32 index, u32* out) {
    if (values.empty()) {
        *out = 0u;
        return true;
    }
    double value = values[index];
    if (value < 0.0 || value > 4294967295.0 || floor(value) != value) return false;
    *out = static_cast<u32>(value);
    return true;
}

static bool azgaarPackAssignI32(const std::vector<double>& values, u32 index, i32* out) {
    if (values.empty()) {
        *out = 0;
        return true;
    }
    double value = values[index];
    if (value < -2147483648.0 || value > 2147483647.0 || floor(value) != value) return false;
    *out = static_cast<i32>(value);
    return true;
}

static json_t* azgaarPackJsonArray(const AzgaarMapDocument& document, AzgaarMapLogicalSection section) {
    const AzgaarMapRecord* record = document.get(section);
    if (!record || record->size == 0u) {
        utils::warn("Azgaar optional %s is %s; collection stays empty",
                    azgaarMapLogicalSectionName(section),
                    record ? "empty" : "missing");
        return nullptr;
    }
    json_error_t error = {};
    json_t* root = azgaarJsonLoadLenient(record->data, record->size, &error);
    if (!json_is_array(root)) {
        utils::warn("Azgaar optional %s is malformed (%s); collection stays empty",
                    azgaarMapLogicalSectionName(section),
                    error.text);
        if (root) json_decref(root);
        return nullptr;
    }
    return root;
}

static void azgaarPackParseGoodsArray(AzgaarWorld* world, json_t* goods) {
    if (!json_is_array(goods)) return;
    u32 count = static_cast<u32>(json_array_size(goods));
    world->goods.resize(count);
    for (u32 i = 0u; i < count; ++i) {
        AzgaarGood& good = world->goods[i];
        good = AzgaarGood{};
        good.id = i + 1u;
        json_t* obj = json_array_get(goods, i);
        if (!json_is_object(obj)) {
            good.disposition = AZGAAR_GOOD_DISPOSITION_UNSUPPORTED;
            snprintf(good.dispositionReason, sizeof(good.dispositionReason),
                     "malformed goods record");
            utils::warn("Azgaar goods record %u is not an object", i);
            continue;
        }
        good.id = static_cast<u32>(jsonNumberOr(obj, "i", static_cast<double>(i) + 1.0));
        snprintf(good.name, sizeof(good.name), "%s", jsonStringOr(obj, "name", ""));
        snprintf(good.icon, sizeof(good.icon), "%s", jsonStringOr(obj, "icon", ""));
        snprintf(good.color, sizeof(good.color), "%s", jsonStringOr(obj, "color", ""));
        snprintf(good.distribution, sizeof(good.distribution), "%s", jsonStringOr(obj, "distribution", ""));
        snprintf(good.unit, sizeof(good.unit), "%s", jsonStringOr(obj, "unit", ""));
        good.value = static_cast<float>(jsonNumberOr(obj, "value", 0.0));
        good.carriage = static_cast<float>(jsonNumberOr(obj, "carriage", 0.0));
        azgaarHexToRgb(good.color, good.tint);

        json_t* tags = json_object_get(obj, "tags");
        auto hasTag = [&](const char* wanted) {
            if (!json_is_array(tags)) return false;
            size_t index = 0;
            json_t* tag = nullptr;
            json_array_foreach(tags, index, tag) {
                if (json_is_string(tag) && strcmp(json_string_value(tag), wanted) == 0) return true;
            }
            return false;
        };
        const bool rock = strcmp(good.name, "Stone") == 0 || strcmp(good.name, "Marble") == 0 ||
                          strcmp(good.name, "Coal") == 0 || strcmp(good.name, "Oil") == 0 ||
                          strcmp(good.name, "Clay") == 0 || strcmp(good.name, "White sand") == 0;
        const bool hasDistribution = good.distribution[0] != '\0';
        if (hasDistribution && rock) good.asset = AZGAAR_GOOD_ASSET_ROCK;
        else if (hasDistribution && (hasTag("ore") || hasTag("metal") || hasTag("mineral")))
            good.asset = AZGAAR_GOOD_ASSET_MINERAL;
        if (good.asset != AZGAAR_GOOD_ASSET_NONE) {
            good.disposition = AZGAAR_GOOD_DISPOSITION_IMPLEMENTED;
        } else {
            good.disposition = azgaarDebugPlaceholdersEnabled()
                ? AZGAAR_GOOD_DISPOSITION_PLACEHOLDER
                : AZGAAR_GOOD_DISPOSITION_DEFERRED;
            snprintf(good.dispositionReason, sizeof(good.dispositionReason),
                     "no Phase 4 resource-node asset");
        }
    }
}

bool azgaarPackParseSettingsGoods(AzgaarWorld* world, json_t* settings) {
    if (!world->populationDataEnabled || !json_is_object(settings)) return true;
    json_t* goods = json_object_get(settings, "goods");
    if (!json_is_array(goods)) return true;  // legacy record 41 is the fallback
    azgaarPackParseGoodsArray(world, goods);
    return true;
}

static void azgaarPackParseNamedCollection(const AzgaarMapDocument& document,
                                           AzgaarMapLogicalSection section,
                                           std::vector<AzgaarNamedRegion>* out) {
    json_t* array = azgaarPackJsonArray(document, section);
    if (!array) return;
    out->resize(json_array_size(array));
    parseNamedRegions(out->data(), static_cast<u32>(out->size()), array);
    json_decref(array);
}

static void azgaarPackParseMarkets(AzgaarWorld* world, const AzgaarMapDocument& document) {
    json_t* array = azgaarPackJsonArray(document, AzgaarMapMarkets);
    if (!array) return;
    u32 count = static_cast<u32>(json_array_size(array));
    world->markets.resize(count);
    for (u32 i = 0u; i < count; ++i) {
        AzgaarMarket& market = world->markets[i];
        market = AzgaarMarket{};
        json_t* obj = json_array_get(array, i);
        if (!json_is_object(obj)) continue;
        market.id = static_cast<u32>(jsonNumberOr(obj, "i", static_cast<double>(i) + 1.0));
        market.centerBurgId = static_cast<u32>(jsonNumberOr(obj, "centerBurgId", 0.0));
        azgaarHexToRgb(jsonStringOr(obj, "color", "#999999"), market.color);
    }
    json_decref(array);
}

static void azgaarPackParseDeals(AzgaarWorld* world, const AzgaarMapDocument& document) {
    json_t* array = azgaarPackJsonArray(document, AzgaarMapDeals);
    if (!array) return;
    const u32 count = static_cast<u32>(json_array_size(array));
    std::vector<AzgaarDeal> parsed(count);
    bool valid = true;
    for (u32 i = 0u; i < count; ++i) {
        json_t* entry = json_array_get(array, i);
        if (!json_is_array(entry) || json_array_size(entry) != 9u) {
            utils::warn("Azgaar deal record %u is not a nine-value tuple; collection stays empty", i);
            valid = false;
            break;
        }
        AzgaarDeal deal = {};
        for (u32 k = 0u; k < 9u; ++k) {
            json_t* value = json_array_get(entry, k);
            if (!json_is_number(value)) {
                utils::warn("Azgaar deal record %u has a non-numeric value at %u; collection stays empty", i, k);
                valid = false;
                break;
            }
            deal.values[k] = json_number_value(value);
        }
        if (!valid) break;
        parsed[i] = deal;
    }
    if (valid) world->deals = std::move(parsed);
    else world->deals.clear();
    json_decref(array);
}

static bool azgaarPackReadU32Array(json_t* array, std::vector<u32>* out) {
    if (!json_is_array(array)) return false;
    out->clear();
    u32 count = static_cast<u32>(json_array_size(array));
    out->resize(count);
    for (u32 i = 0u; i < count; ++i) {
        json_t* value = json_array_get(array, i);
        if (!json_is_number(value)) {
            utils::warn("Azgaar U32 array entry %u is not numeric", i);
            out->clear();
            return false;
        }
        double number = json_number_value(value);
        if (number < 0.0 || number > 4294967295.0 || floor(number) != number) {
            utils::warn("Azgaar U32 array entry %u has invalid value %.17g", i, number);
            out->clear();
            return false;
        }
        (*out)[i] = static_cast<u32>(number);
    }
    return true;
}

static void azgaarPackParseZones(AzgaarWorld* world, const AzgaarMapDocument& document) {
    json_t* array = azgaarPackJsonArray(document, AzgaarMapZones);
    if (!array) return;
    u32 count = static_cast<u32>(json_array_size(array));
    world->zones.resize(count);
    for (u32 i = 0u; i < count; ++i) {
        AzgaarZone& zone = world->zones[i];
        zone = AzgaarZone{};
        json_t* obj = json_array_get(array, i);
        if (!json_is_object(obj)) continue;
        zone.id = static_cast<u32>(jsonNumberOr(obj, "i", static_cast<double>(i)));
        snprintf(zone.name, sizeof(zone.name), "%s", jsonStringOr(obj, "name", ""));
        snprintf(zone.type, sizeof(zone.type), "%s", jsonStringOr(obj, "type", ""));
        if (!azgaarPackReadU32Array(json_object_get(obj, "cells"), &zone.cells)) {
            utils::warn("Azgaar zone %u has an invalid cells array", zone.id);
            continue;
        }
        for (u32 cell : zone.cells) {
            if (cell >= world->packCellCount) {
                utils::warn("Azgaar zone %u references missing pack cell %u", zone.id, cell);
                zone.cells.clear();
                break;
            }
        }
    }
    json_decref(array);
}

static void azgaarPackParseIce(AzgaarWorld* world, const AzgaarMapDocument& document) {
    json_t* array = azgaarPackJsonArray(document, AzgaarMapIce);
    if (!array) return;
    u32 count = static_cast<u32>(json_array_size(array));
    world->ice.resize(count);
    for (u32 i = 0u; i < count; ++i) {
        AzgaarIce& ice = world->ice[i];
        ice = AzgaarIce{};
        ice.cell = 0xFFFFFFFFu;
        ice.size = 1.0f;
        json_t* obj = json_array_get(array, i);
        if (!json_is_object(obj)) {
            utils::warn("Azgaar ice record %u is not an object", i);
            continue;
        }
        ice.id = static_cast<u32>(jsonNumberOr(obj, "i", static_cast<double>(i)));
        const double cell = jsonNumberOr(obj, "cell", jsonNumberOr(obj, "cellId", -1.0));
        if (cell >= 0.0 && cell <= 4294967295.0 && floor(cell) == cell) {
            ice.cell = static_cast<u32>(cell);
        } else if (json_object_get(obj, "cell") || json_object_get(obj, "cellId")) {
            utils::warn("Azgaar ice record %u has an invalid cell reference", ice.id);
        }
        const double size = jsonNumberOr(obj, "size", 1.0);
        if (isfinite(size) && size >= 0.0) ice.size = static_cast<float>(size);
        else utils::warn("Azgaar ice record %u has an invalid size; using 1", ice.id);
        const char* type = jsonStringOr(obj, "type", "unknown");
        snprintf(ice.type, sizeof(ice.type), "%s", type);
        if (strcmp(type, "iceberg") == 0) ice.kind = AZGAAR_ICE_ICEBERG;
        else if (strcmp(type, "glacier") == 0) ice.kind = AZGAAR_ICE_GLACIER;
        else {
            ice.kind = AZGAAR_ICE_UNKNOWN;
            utils::warn("Azgaar ice record %u has unsupported type '%s'", ice.id, type);
        }
        json_t* points = json_object_get(obj, "points");
        if (!json_is_array(points)) continue;
        u32 pointCount = static_cast<u32>(json_array_size(points));
        ice.pointsPx.reserve(static_cast<size_t>(pointCount) * 2u);
        for (u32 p = 0u; p < pointCount; ++p) {
            json_t* point = json_array_get(points, p);
            if (!json_is_array(point) || json_array_size(point) < 2u ||
                !json_is_number(json_array_get(point, 0u)) || !json_is_number(json_array_get(point, 1u))) {
                utils::warn("Azgaar ice record %u has a malformed polyline", ice.id);
                ice.pointsPx.clear();
                break;
            }
            ice.pointsPx.push_back(static_cast<float>(json_number_value(json_array_get(point, 0u))));
            ice.pointsPx.push_back(static_cast<float>(json_number_value(json_array_get(point, 1u))));
        }
    }
    json_decref(array);
}

static void azgaarPackParseJourneys(AzgaarWorld* world, const AzgaarMapDocument& document) {
    json_t* array = azgaarPackJsonArray(document, AzgaarMapJourneys);
    if (!array) return;
    u32 count = static_cast<u32>(json_array_size(array));
    world->journeys.resize(count);
    for (u32 i = 0u; i < count; ++i) {
        AzgaarJourney& journey = world->journeys[i];
        journey = AzgaarJourney{};
        json_t* obj = json_array_get(array, i);
        if (!json_is_object(obj)) continue;
        journey.id = i;
        snprintf(journey.name, sizeof(journey.name), "%s", jsonStringOr(obj, "name", ""));
        snprintf(journey.type, sizeof(journey.type), "%s", jsonStringOr(obj, "type", ""));
        json_t* segments = json_object_get(obj, "segments");
        if (!json_is_array(segments)) continue;
        u32 segmentCount = static_cast<u32>(json_array_size(segments));
        journey.segments.resize(segmentCount);
        for (u32 s = 0u; s < segmentCount; ++s) {
            AzgaarJourneySegment& segment = journey.segments[s];
            segment = AzgaarJourneySegment{};
            json_t* segmentObj = json_array_get(segments, s);
            if (!json_is_object(segmentObj)) continue;
            segment.id = static_cast<u32>(jsonNumberOr(segmentObj, "i", static_cast<double>(s)));
            snprintf(segment.name, sizeof(segment.name), "%s", jsonStringOr(segmentObj, "name", ""));
            segment.from = static_cast<u32>(jsonNumberOr(segmentObj, "from", 0.0));
            segment.to = static_cast<u32>(jsonNumberOr(segmentObj, "to", 0.0));
            snprintf(segment.transport, sizeof(segment.transport), "%s", jsonStringOr(segmentObj, "transport", ""));
            segment.speed = static_cast<float>(jsonNumberOr(segmentObj, "speed", 0.0));
            segment.distance = static_cast<float>(jsonNumberOr(segmentObj, "distance", 0.0));
            segment.duration = static_cast<float>(jsonNumberOr(segmentObj, "duration", 0.0));
            if (!azgaarParseRoutePoints(json_object_get(segmentObj, "points"), &segment.points)) {
                utils::warn("Azgaar journey %u segment %u has a malformed polyline", i, s);
            } else {
                for (const AzgaarRoutePoint& point : segment.points) {
                    if (point.cell >= world->packCellCount) {
                        utils::warn("Azgaar journey %u segment %u references missing pack cell %u",
                                    i,
                                    s,
                                    point.cell);
                        segment.points.clear();
                        break;
                    }
                }
            }
        }
    }
    json_decref(array);
}

static void azgaarPackParseText(json_t* obj, const char* key, char* out, u32 outSize) {
    const char* text = jsonStringOr(obj, key, nullptr);
    if (text) {
        snprintf(out, outSize, "%s", text);
        return;
    }
    json_t* value = json_object_get(obj, key);
    if (json_is_number(value)) snprintf(out, outSize, "%.17g", json_number_value(value));
    else if (outSize) out[0] = '\0';
}

static void azgaarPackParseEvents(AzgaarWorld* world, const AzgaarMapDocument& document) {
    json_t* array = azgaarPackJsonArray(document, AzgaarMapEvents);
    if (!array) return;
    u32 count = static_cast<u32>(json_array_size(array));
    world->events.resize(count);
    for (u32 i = 0u; i < count; ++i) {
        AzgaarEvent& event = world->events[i];
        event = AzgaarEvent{};
        json_t* obj = json_array_get(array, i);
        if (!json_is_object(obj)) continue;
        event.id = static_cast<u32>(jsonNumberOr(obj, "i", static_cast<double>(i)));
        azgaarPackParseText(obj, "type", event.type, sizeof(event.type));
        azgaarPackParseText(obj, "name", event.name, sizeof(event.name));
        azgaarPackParseText(obj, "start", event.start, sizeof(event.start));
        azgaarPackParseText(obj, "end", event.end, sizeof(event.end));
        if (strcmp(event.type, "vassalage") == 0) {
            event.vassal = static_cast<u32>(jsonNumberOr(obj, "vassal", 0.0));
            event.suzerain = static_cast<u32>(jsonNumberOr(obj, "suzerain", 0.0));
        } else {
            json_t* attackers = json_object_get(obj, "attackers");
            json_t* defenders = json_object_get(obj, "defenders");
            if (attackers || defenders || strcmp(event.type, "war") == 0) {
                if (!azgaarPackReadU32Array(attackers, &event.attackers)) {
                    utils::warn("Azgaar event %u has an invalid attackers array", event.id);
                }
                if (!azgaarPackReadU32Array(defenders, &event.defenders)) {
                    utils::warn("Azgaar event %u has an invalid defenders array", event.id);
                }
            }
        }
    }
    json_decref(array);
}

static bool azgaarPackKeyU32(const char* text, u32* out) {
    if (!text || !*text) return false;
    char* end = nullptr;
    unsigned long value = strtoul(text, &end, 10);
    if (end == text || !end || *end != '\0' || value > 0xFFFFFFFFul) return false;
    *out = static_cast<u32>(value);
    return true;
}

static void azgaarPackParseRouteLinks(AzgaarWorld* world, const AzgaarMapDocument& document) {
    const AzgaarMapRecord* record = document.get(AzgaarMapCellRoutes);
    if (!record || record->size == 0u) {
        utils::warn("Azgaar optional pack.cells.routes is %s; route links stay empty",
                    record ? "empty" : "missing");
        return;
    }
    json_error_t error = {};
    json_t* root = azgaarJsonLoadLenient(record->data, record->size, &error);
    if (!json_is_object(root)) {
        utils::warn("Azgaar pack.cells.routes is malformed (%s); route links stay empty", error.text);
        if (root) json_decref(root);
        return;
    }
    const char* cellKey;
    json_t* links;
    json_object_foreach(root, cellKey, links) {
        u32 cell = 0u;
        if (!azgaarPackKeyU32(cellKey, &cell) || cell >= world->packCellCount || !json_is_object(links)) {
            utils::warn("Azgaar route-link cell key '%s' is invalid", cellKey);
            continue;
        }
        const char* neighborKey;
        json_t* route;
        json_object_foreach(links, neighborKey, route) {
            u32 neighbor = 0u;
            if (!azgaarPackKeyU32(neighborKey, &neighbor) || neighbor >= world->packCellCount ||
                !json_is_number(route)) {
                utils::warn("Azgaar route link %u/%s is invalid", cell, neighborKey);
                continue;
            }
            double routeId = json_number_value(route);
            if (routeId < 0.0 || routeId > 4294967295.0 || floor(routeId) != routeId) {
                utils::warn("Azgaar route link %u/%s has an invalid route id", cell, neighborKey);
                continue;
            }
            world->routeLinks.push_back({cell, neighbor, static_cast<u32>(routeId)});
        }
    }
    json_decref(root);
}

bool azgaarPackParse(AzgaarWorld* world, const AzgaarMapDocument& document) {
    if (world->packCells.empty() || world->packCellCount != world->packCells.size()) return false;
    const u32 count = world->packCellCount;
    std::vector<double> biome, burg, conf, culture, fl, population, river, s, state;
    std::vector<double> religion, province, good, market, prosperity, development;
    bool valid = true;
    valid = azgaarPackReadArray(document, AzgaarMapPackBiome, count, true, &biome) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackBurg, count, true, &burg) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackConf, count, true, &conf) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackCulture, count, true, &culture) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackFl, count, true, &fl) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackPopulation, count, true, &population) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackRiver, count, true, &river) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackS, count, true, &s) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackState, count, true, &state) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackReligion, count, false, &religion) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackProvince, count, false, &province) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackGoods, count, false, &good) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackMarket, count, false, &market) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackProsperity, count, false, &prosperity) && valid;
    valid = azgaarPackReadArray(document, AzgaarMapPackDevelopment, count, false, &development) && valid;
    if (!valid) return false;

    for (u32 i = 0u; i < count; ++i) {
        AzgaarPackCell& cell = world->packCells[i];
        if (!azgaarPackAssignU32(biome, i, &cell.biome) || !azgaarPackAssignU32(burg, i, &cell.burg) ||
            !azgaarPackAssignU32(conf, i, &cell.conf) || !azgaarPackAssignU32(culture, i, &cell.culture) ||
            !azgaarPackAssignU32(fl, i, &cell.fl) || !azgaarPackAssignU32(river, i, &cell.river) ||
            !azgaarPackAssignI32(s, i, &cell.s) || !azgaarPackAssignU32(state, i, &cell.state) ||
            !azgaarPackAssignU32(religion, i, &cell.religion) || !azgaarPackAssignU32(province, i, &cell.province) ||
            !azgaarPackAssignU32(good, i, &cell.good) || !azgaarPackAssignU32(market, i, &cell.market) ||
            !azgaarPackAssignU32(prosperity, i, &cell.prosperity) ||
            !azgaarPackAssignU32(development, i, &cell.development)) {
            utils::warn("Azgaar pack array contains an invalid ID at cell %u", i);
            return false;
        }
        if (population[i] < 0.0) {
            utils::warn("Azgaar pack population is negative at cell %u", i);
            return false;
        }
        cell.population = static_cast<float>(population[i]);
    }
    world->packDataValid = true;

    if (world->goods.empty()) {
        json_t* goods = azgaarPackJsonArray(document, AzgaarMapGoods);
        if (goods) {
            azgaarPackParseGoodsArray(world, goods);
            json_decref(goods);
        }
    }
    azgaarPackParseRouteLinks(world, document);
    azgaarPackParseNamedCollection(document, AzgaarMapCultures, &world->cultures);
    azgaarPackParseNamedCollection(document, AzgaarMapReligions, &world->religions);
    azgaarPackParseMarkets(world, document);
    azgaarPackParseDeals(world, document);
    azgaarPackParseZones(world, document);
    azgaarPackParseIce(world, document);
    azgaarPackParseJourneys(world, document);
    azgaarPackParseEvents(world, document);
    return true;
}

// Convert a "#rrggbb" hex colour to [0,1] RGB.  Returns neutral grey on error.
static void azgaarHexToRgb(const char* hex, float out[3]) {
    out[0] = out[1] = out[2] = 0.8f;
    if (!hex) return;
    const char* h   = (hex[0] == '#') ? hex + 1 : hex;
    char* end       = nullptr;
    unsigned long v = strtoul(h, &end, 16);
    if (end == h || end - h < 6) return;
    out[0] = ((v >> 16) & 0xff) / 255.0f;
    out[1] = ((v >> 8) & 0xff) / 255.0f;
    out[2] = (v & 0xff) / 255.0f;
}

// FMG biome classification matrix — rows are moisture bands [0..4] (dry→wet),
// columns are temperature bands [0..25] (hot→cold, index = clamp(20-temp,0,25)).
// Values are biome ids (0=Marine … 12=Wetland).  Lifted verbatim from FMG's
// biomes-generator.ts `biomesMatrix` so our per-grid-cell classification matches
// what Fantasy Map Generator renders.
static const u8 AZGAAR_BIOME_MATRIX[5][26] = {
    {1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 10},
    {3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 9, 9, 9, 9, 10, 10, 10},
    {5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 9, 9, 9, 9, 9, 10, 10, 10},
    {5, 6, 6, 6, 6, 6, 6, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 10, 10, 10},
    {7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 10, 10},
};

// FMG `Biomes.getId` — same rules, same matrix.  `moisture`/`temperature` use
// FMG units (precipitation-ish, °C); height is the FMG 0..100 cell height.
static u32 azgaarBiomeId(float moisture, float temperature, float height) {
    if (height < 20.0f) return 0u;                           // water → Marine
    if (temperature < -5.0f) return 11u;                     // too cold → Glacier
    if (temperature >= 25.0f && moisture < 8.0f) return 1u;  // hot+dry → Hot desert
    // Wetland: near-coast very wet, or inland wet lowlands/midlands.
    if (temperature > -2.0f) {
        if (moisture > 40.0f && height < 25.0f) return 12u;
        if (moisture > 24.0f && height > 24.0f && height < 60.0f) return 12u;
    }
    u32 moistureBand = static_cast<u32>(moisture / 5.0f);
    if (moistureBand > 4u) moistureBand = 4u;
    float tb = 20.0f - temperature;
    if (tb < 0.0f)
        tb = 0.0f;
    else if (tb > 25.0f)
        tb = 25.0f;
    u32 tempBand = static_cast<u32>(tb);
    return static_cast<u32>(AZGAAR_BIOME_MATRIX[moistureBand][tempBand]);
}

float azgaarWorldBiomeHabitability(const AzgaarWorld* world, u32 biomeId) {
    if (!world || biomeId >= world->biomeCount) return 1.0f;
    const float value = static_cast<float>(world->biomes[biomeId].habitability) / 100.0f;
    return fmaxf(0.0f, fminf(1.0f, value));
}

float azgaarWorldRuralDensity(const AzgaarWorld* world, u32 packCellIndex) {
    if (!world || !world->packDataValid || packCellIndex >= world->packCellCount) return 0.0f;
    const AzgaarPackCell& cell = world->packCells[packCellIndex];
    if (cell.population <= 0.0f) return 0.0f;
    const float density = cell.population * azgaarWorldBiomeHabitability(world, cell.biome) *
                          AZGAAR_RURAL_SITE_DENSITY_BASE;
    return fminf(density, AZGAAR_RURAL_SITE_DENSITY_CAP);
}

u32 azgaarWorldContentSeed(const AzgaarWorld* world) {
    if (!world) return 1u;
    u32 h = 2166136261u;
    auto mix = [&](u32 value) {
        h ^= value & 0xFFu;
        h *= 16777619u;
    };
    const bool nameFallback =
        (!world->seed[0] || strcmp(world->seed, "0") == 0) && world->mapId == 0u;
    if (nameFallback) {
        for (const char* p = world->mapName; *p; ++p)
            mix(static_cast<u32>(static_cast<unsigned char>(*p)));
    } else {
        for (const char* p = world->seed; *p; ++p)
            mix(static_cast<u32>(static_cast<unsigned char>(*p)));
        mix(0xA5u);
        for (u32 i = 0u; i < 8u; ++i) mix(static_cast<u32>(world->mapId >> (i * 8u)));
    }
    return h ? h : 1u;
}

u32 azgaarWorldRuralSeed(const AzgaarWorld* world) {
    return azgaarWorldContentSeed(world);
}

const AzgaarGood* azgaarWorldGoodById(const AzgaarWorld* world, u32 id) {
    if (!world || id == 0u) return nullptr;
    if (id <= world->goods.size() && world->goods[id - 1u].id == id)
        return &world->goods[id - 1u];
    for (const AzgaarGood& good : world->goods) {
        if (good.id == id) return &good;
    }
    return nullptr;
}

void azgaarWorldBiomeColor(const AzgaarWorld* world, u32 biomeId, float outColor[3]) {
    if (world && !world->biomes.empty() && biomeId < world->biomeCount) {
        outColor[0] = world->biomes[biomeId].color[0];
        outColor[1] = world->biomes[biomeId].color[1];
        outColor[2] = world->biomes[biomeId].color[2];
    } else {
        outColor[0] = outColor[1] = outColor[2] = 0.8f;
    }
}

void azgaarWorldSampleBiomeColorSmooth(const AzgaarWorld* world,
                                       float xPx,
                                       float yPx,
                                       float outColor[3]) {
    if (world && !world->biomeColorGrid.empty() && world->biomeColorGridWidth > 1u &&
        world->biomeColorGridHeight > 1u) {
        // Bilinear at texel centres (same addressing as the height grid).  The
        // grid is already low-passed at bake time, so bilinear is enough and —
        // unlike the bicubic used for heights — cannot overshoot into invalid
        // (negative / >1) colours.
        float cellW = static_cast<float>(world->widthPx) / static_cast<float>(world->biomeColorGridWidth);
        float cellH = static_cast<float>(world->heightPx) / static_cast<float>(world->biomeColorGridHeight);
        float gx    = xPx / cellW - 0.5f;
        float gy    = yPx / cellH - 0.5f;

        i32 x1   = static_cast<i32>(floorf(gx));
        i32 y1   = static_cast<i32>(floorf(gy));
        float tx = gx - static_cast<float>(x1);
        float ty = gy - static_cast<float>(y1);
        if (x1 < 0) {
            x1 = 0;
            tx = 0.0f;
        }
        if (y1 < 0) {
            y1 = 0;
            ty = 0.0f;
        }
        if (x1 >= static_cast<i32>(world->biomeColorGridWidth) - 1) {
            x1 = static_cast<i32>(world->biomeColorGridWidth) - 2;
            tx = 1.0f;
        }
        if (y1 >= static_cast<i32>(world->biomeColorGridHeight) - 1) {
            y1 = static_cast<i32>(world->biomeColorGridHeight) - 2;
            ty = 1.0f;
        }

        u32 w   = world->biomeColorGridWidth;
        u32 gi  = static_cast<u32>(y1) * w + static_cast<u32>(x1);
        const u8* p00 = world->biomeColorGrid.data() + static_cast<size_t>(gi) * 3u;
        const u8* p10 = p00 + 3u;
        const u8* p01 = world->biomeColorGrid.data() + static_cast<size_t>(gi + w) * 3u;
        const u8* p11 = p01 + 3u;

        for (u32 c = 0u; c < 3u; c++) {
            float top    = static_cast<float>(p00[c]) + (static_cast<float>(p10[c]) - static_cast<float>(p00[c])) * tx;
            float bottom = static_cast<float>(p01[c]) + (static_cast<float>(p11[c]) - static_cast<float>(p01[c])) * tx;
            float v      = (top + (bottom - top) * ty) * (1.0f / 255.0f);
            outColor[c]  = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        }
        return;
    }

    // No colour grid (old saves / load failure): flat nearest-cell colour.
    u32 cellIndex =
        (world && !world->cells.empty() && world->cellCount) ? nearestCellIndex(world, xPx, yPx) : (u32)-1;
    if (cellIndex == (u32)-1) {
        outColor[0] = 0.42f;
        outColor[1] = 0.46f;
        outColor[2] = 0.42f;
        return;
    }
    azgaarWorldBiomeColor(world, world->cells[cellIndex].biome, outColor);
}

// Texel-centre bilinear sample of a float grid at the pre-computed grid
// coordinates (same addressing as azgaarWorldSampleBiomeColorSmooth).
// Coordinates must already be clamped to [0, w-2] x [0, h-2] by the caller.
static float azgaarSampleGridBilinear(const float* grid,
                                      u32 w,
                                      i32 x1,
                                      i32 y1,
                                      float tx,
                                      float ty) {
    const u32 gi  = static_cast<u32>(y1) * w + static_cast<u32>(x1);
    const float a = grid[gi];
    const float b = grid[gi + 1u];
    const float c = grid[gi + w];
    const float d = grid[gi + w + 1u];
    const float top    = a + (b - a) * tx;
    const float bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

void azgaarWorldSampleClimate(const AzgaarWorld* world,
                              float xPx,
                              float yPx,
                              AzgaarClimateSample* out) {
    if (out) *out = AzgaarClimateSample{.temperature = 0.0f,
                                          .precipitation = 0.0f,
                                          .coastCells = 0.0f,
                                          .biome = AZGAAR_BIOME_NONE};
    if (!world || !out) return;

    if (!world->tempGrid.empty() && world->climateGridWidth > 1u && world->climateGridHeight > 1u) {
        u32 w = world->climateGridWidth;
        u32 h = world->climateGridHeight;
        float cellW = static_cast<float>(world->widthPx) / static_cast<float>(w);
        float cellH = static_cast<float>(world->heightPx) / static_cast<float>(h);
        float gx    = xPx / cellW - 0.5f;
        float gy    = yPx / cellH - 0.5f;

        i32 x1   = static_cast<i32>(floorf(gx));
        i32 y1   = static_cast<i32>(floorf(gy));
        float tx = gx - static_cast<float>(x1);
        float ty = gy - static_cast<float>(y1);
        if (x1 < 0) {
            x1 = 0;
            tx = 0.0f;
        }
        if (y1 < 0) {
            y1 = 0;
            ty = 0.0f;
        }
        if (x1 >= static_cast<i32>(w) - 1) {
            x1 = static_cast<i32>(w) - 2;
            tx = 1.0f;
        }
        if (y1 >= static_cast<i32>(h) - 1) {
            y1 = static_cast<i32>(h) - 2;
            ty = 1.0f;
        }

        out->temperature   = azgaarSampleGridBilinear(world->tempGrid.data(), w, x1, y1, tx, ty);
        out->precipitation = azgaarSampleGridBilinear(world->precGrid.data(), w, x1, y1, tx, ty);
        out->coastCells    = azgaarSampleGridBilinear(world->coastGrid.data(), w, x1, y1, tx, ty);
        out->biome         = world->biomeGrid[static_cast<u32>(y1) * w + static_cast<u32>(x1)];
        return;
    }

    // No climate grids (old saves / missing sections): flat per-cell values.
    if (!world->cells.empty() && world->cellCount) {
        u32 i = nearestCellIndex(world, xPx, yPx);
        if (i != (u32)-1) {
            out->temperature   = world->cells[i].temp;
            out->precipitation = world->cells[i].prec;
            out->coastCells    = world->cells[i].coast;
            out->biome         = world->cells[i].biome;
        }
    }
}

static u8 azgaarFloatToU8(float v) {
    v += 0.5f;
    if (v <= 0.0f) return 0u;
    if (v >= 255.0f) return 255u;
    return static_cast<u8>(v);
}

std::vector<u8> azgaarWorldPackClimateTexture(const AzgaarWorld* world, u32* outWidth, u32* outHeight) {
    std::vector<u8> px;
    if (!world || world->tempGrid.empty() || !world->climateGridWidth || !world->climateGridHeight) {
        return px;
    }
    const u32 w     = world->climateGridWidth;
    const u32 h     = world->climateGridHeight;
    const size_t n  = static_cast<size_t>(w) * h;
    px.resize(n * 4u);
    const float tBias = 64.0f;   // deg C    -> byte (filter-safe, see header)
    const float cBias = 11.0f;   // cell units -> byte
    for (size_t i = 0; i < n; i++) {
        px[i * 4u + 0u] = azgaarFloatToU8(world->tempGrid[i] + tBias);
        px[i * 4u + 1u] = azgaarFloatToU8(world->precGrid[i]);
        px[i * 4u + 2u] = azgaarFloatToU8(world->coastGrid[i] + cBias);
        px[i * 4u + 3u] = world->biomeGrid[i];
    }
    if (outWidth) *outWidth = w;
    if (outHeight) *outHeight = h;
    return px;
}

// Ocean distance is measured in cell-grid buckets (~5 px, ~500 m per bucket).
// Seeds are FMG ocean cells (feature id 1); an 8-neighbour BFS spreads
// distance outward.  Ocean cells and the land immediately along the coast
// stay at 1; inland lakes are several km away and drop to 0.
#define AZGAAR_SEA_MASK_NEAR_BUCKETS 1.0f
#define AZGAAR_SEA_MASK_FAR_BUCKETS  2.0f

static float azgaarSeaMaskFromDistance(float bucketDist) {
    float t = (bucketDist - AZGAAR_SEA_MASK_NEAR_BUCKETS) /
              (AZGAAR_SEA_MASK_FAR_BUCKETS - AZGAAR_SEA_MASK_NEAR_BUCKETS);
    if (t < 0.0f) t = 0.0f;
    else if (t > 1.0f) t = 1.0f;
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

std::vector<u8> azgaarWorldPackSeaMaskTexture(const AzgaarWorld* world, u32* outWidth, u32* outHeight) {
    std::vector<u8> px;
    const AzgaarCellGrid& g = world ? world->cellGrid : AzgaarCellGrid{};
    if (!world || world->cells.empty() || !world->climateGridWidth || !world->climateGridHeight ||
        !g.cols || !g.rows || g.bucketSize <= 0.0f) {
        return px;
    }

    const u32 cols = g.cols;
    const u32 rows = g.rows;
    const size_t bucketCount = static_cast<size_t>(cols) * rows;
    const float far = 1e6f;
    std::vector<float> dist(bucketCount, far);
    std::vector<u32> queue;
    queue.reserve(bucketCount);

    for (u32 i = 0u; i < world->cellCount; i++) {
        if (world->cells[i].feature != 1u) continue;
        i32 bx = static_cast<i32>(world->cells[i].x * g.invBucketSize);
        i32 by = static_cast<i32>(world->cells[i].y * g.invBucketSize);
        if (bx < 0) bx = 0;
        else if (bx >= static_cast<i32>(cols)) bx = static_cast<i32>(cols) - 1;
        if (by < 0) by = 0;
        else if (by >= static_cast<i32>(rows)) by = static_cast<i32>(rows) - 1;
        u32 b = static_cast<u32>(by) * cols + static_cast<u32>(bx);
        if (dist[b] >= far) {
            dist[b] = 0.0f;
            queue.push_back(b);
        }
    }

    // Without ocean cells (e.g. a malformed .map), keep foam enabled
    // everywhere rather than disabling it across the whole world.
    if (queue.empty()) {
        dist.assign(bucketCount, 0.0f);
    } else {
        for (size_t head = 0u; head < queue.size(); head++) {
            u32 b = queue[head];
            float nextDist = dist[b] + 1.0f;
            i32 bx = static_cast<i32>(b % cols);
            i32 by = static_cast<i32>(b / cols);
            for (i32 dy = -1; dy <= 1; dy++) {
                i32 ny = by + dy;
                if (ny < 0 || ny >= static_cast<i32>(rows)) continue;
                for (i32 dx = -1; dx <= 1; dx++) {
                    i32 nx = bx + dx;
                    if (nx < 0 || nx >= static_cast<i32>(cols)) continue;
                    u32 n = static_cast<u32>(ny) * cols + static_cast<u32>(nx);
                    if (dist[n] > nextDist) {
                        dist[n] = nextDist;
                        queue.push_back(n);
                    }
                }
            }
        }
    }

    const u32 w = world->climateGridWidth;
    const u32 h = world->climateGridHeight;
    const size_t n = static_cast<size_t>(w) * h;
    px.resize(n * 4u);
    for (u32 gy = 0u; gy < h; gy++) {
        float yPx = (static_cast<float>(gy) + 0.5f) * static_cast<float>(world->heightPx) / h;
        for (u32 gx = 0u; gx < w; gx++) {
            float xPx = (static_cast<float>(gx) + 0.5f) * static_cast<float>(world->widthPx) / w;
            u32 cell = nearestCellIndex(world, xPx, yPx);
            float m = 1.0f;
            if (cell != static_cast<u32>(-1)) {
                i32 bx = static_cast<i32>(world->cells[cell].x * g.invBucketSize);
                i32 by = static_cast<i32>(world->cells[cell].y * g.invBucketSize);
                if (bx < 0) bx = 0;
                else if (bx >= static_cast<i32>(cols)) bx = static_cast<i32>(cols) - 1;
                if (by < 0) by = 0;
                else if (by >= static_cast<i32>(rows)) by = static_cast<i32>(rows) - 1;
                m = azgaarSeaMaskFromDistance(dist[static_cast<u32>(by) * cols + static_cast<u32>(bx)]);
            }
            u8 v = static_cast<u8>(m * 255.0f + 0.5f);
            size_t i = (static_cast<size_t>(gy) * w + gx) * 4u;
            px[i + 0u] = px[i + 2u] = px[i + 3u] = v;
            px[i + 1u] = 0u;
        }
    }
    const char* iceDisabled = getenv("ENGINE_AZGAAR_ICE_DISABLED");
    const char* maskDisabled = getenv("ENGINE_AZGAAR_GLACIER_MASK_DISABLED");
    if ((!iceDisabled || !atoi(iceDisabled)) &&
        (!maskDisabled || !atoi(maskDisabled))) {
        azgaarIceRasterizeGlacierMask(world, &px, w, h);
    }
    if (outWidth) *outWidth = w;
    if (outHeight) *outHeight = h;
    return px;
}

std::vector<u8> azgaarWorldPackBiomeColorTexture(const AzgaarWorld* world, u32* outWidth, u32* outHeight) {
    std::vector<u8> px;
    if (!world || world->biomeColorGrid.empty() || !world->biomeColorGridWidth ||
        !world->biomeColorGridHeight) {
        return px;
    }
    const u32 w    = world->biomeColorGridWidth;
    const u32 h    = world->biomeColorGridHeight;
    const size_t n = static_cast<size_t>(w) * h;
    px.resize(n * 4u);
    for (size_t i = 0; i < n; i++) {
        px[i * 4u + 0u] = world->biomeColorGrid[i * 3u + 0u];
        px[i * 4u + 1u] = world->biomeColorGrid[i * 3u + 1u];
        px[i * 4u + 2u] = world->biomeColorGrid[i * 3u + 2u];
        px[i * 4u + 3u] = world->desertGrid.empty()
                              ? 0u
                              : azgaarFloatToU8(world->desertGrid[i] * 255.0f);
    }
    if (outWidth) *outWidth = w;
    if (outHeight) *outHeight = h;
    return px;
}

// Generic separable-Gaussian low-pass over a float grid (clamped edges).
// Shared by the height grid and the climate grids (workstream A): they all
// start as nearest-cell Voronoi plateaus and need the same ~0.35 x FMG sample
// spacing cut-off so their transitions land at the same scale.
// `envName` optionally overrides sigma in texels for live tuning.
//
// Both separable passes are split into disjoint output-row bands so the pool
// can use every worker. Each texel keeps the original tap order, so results
// are bit-identical to the serial implementation.
static constexpr i32 AZGAAR_BLUR_KERNEL_MAX = 2 * 15 + 1;  // ceil(6.0 * 2.5) = 15 max radius

struct AzgaarBlurGrid {
    std::vector<float>* grid;
    std::vector<float> tmp;
    u32 w;
    u32 h;
    float spacingTex;
    float sigma;
    i32 radius;
    float kernel[AZGAAR_BLUR_KERNEL_MAX];
    double t0;
    const char* label;
};

static bool azgaarBlurGridPrepare(AzgaarBlurGrid* state,
                                  AzgaarWorld* world,
                                  std::vector<float>& grid,
                                  u32 w,
                                  u32 h,
                                  const char* envName,
                                  const char* label) {
    if (grid.empty() || w < 3u || h < 3u) return false;

    // Average FMG sample spacing, expressed in grid texels.
    const float areaPx     = static_cast<float>(world->widthPx) * static_cast<float>(world->heightPx);
    const float spacingPx  = world->cellCount ? sqrtf(areaPx / static_cast<float>(world->cellCount)) : 1.0f;
    const float spacingTex = spacingPx * (static_cast<float>(w) / static_cast<float>(world->widthPx));

    // σ = 0.35 × sample spacing: the plateau square wave's fundamental lands
    // at ~-21 dB (invisible on distant silhouettes) while >=2-cell relief
    // keeps ~55% and >=3-cell ~77% of its amplitude, so cell-scale variation
    // stays visible.  (0.5× was tried first: waves gone, but the whole map
    // read as unnaturally smooth.)  The env var (texels) overrides
    // for live tuning without a rebuild.
    float sigma          = spacingTex * 0.35f;
    const char* envSigma = getenv(envName ? envName : "");
    if (envSigma) {
        float s = static_cast<float>(atof(envSigma));
        if (s > 0.0f) sigma = s;
    }
    if (sigma < 1.0f) sigma = 1.0f;  // tiny maps: still soften the 1-texel walls
    if (sigma > 6.0f) sigma = 6.0f;  // huge maps: don't erase real relief
    const i32 radius = static_cast<i32>(ceilf(sigma * 2.5f));

    state->grid       = &grid;
    state->w          = w;
    state->h          = h;
    state->spacingTex = spacingTex;
    state->sigma      = sigma;
    state->radius     = radius;
    state->label      = label;
    float sum         = 0.0f;
    for (i32 i = -radius; i <= radius; ++i) {
        float g                      = expf(-(static_cast<float>(i * i)) / (2.0f * sigma * sigma));
        state->kernel[i + radius]    = g;
        sum += g;
    }
    for (i32 i = 0; i < 2 * radius + 1; ++i) state->kernel[i] /= sum;
    state->tmp.resize(static_cast<size_t>(w) * h);
    state->t0 = utils::nanos();
    return true;
}

struct AzgaarBlurPassJob {
    AzgaarBlurGrid* state;
    u32 rowBegin;
    u32 rowEnd;
    bool vertical;
};

static void azgaarBlurPassJobFn(void* userData) {
    AzgaarBlurPassJob* job = static_cast<AzgaarBlurPassJob*>(userData);
    AzgaarBlurGrid* s      = job->state;
    const u32 w            = s->w;
    const i32 wi           = static_cast<i32>(w);
    const i32 radius       = s->radius;
    const float* kernel    = s->kernel;

    if (!job->vertical) {
        // Horizontal pass (clamped edges), grid -> tmp. Interior pixels need
        // no per-tap bounds clamp; arithmetic order is unchanged.
        const i32 leftCount  = std::min(wi, radius);
        const i32 rightStart = std::max(leftCount, wi - radius);
        for (u32 y = job->rowBegin; y < job->rowEnd; ++y) {
            const float* row = s->grid->data() + static_cast<size_t>(y) * w;
            float* outRow    = s->tmp.data() + static_cast<size_t>(y) * w;
            for (i32 x = 0; x < leftCount; ++x) {
                float acc = 0.0f;
                for (i32 k = -radius; k <= radius; ++k) {
                    i32 sx = x + k;
                    if (sx < 0) sx = 0;
                    if (sx >= wi) sx = wi - 1;
                    acc += row[sx] * kernel[k + radius];
                }
                outRow[x] = acc;
            }
            for (i32 x = leftCount; x < rightStart; ++x) {
                float acc = 0.0f;
                for (i32 k = -radius; k <= radius; ++k) {
                    acc += row[x + k] * kernel[k + radius];
                }
                outRow[x] = acc;
            }
            for (i32 x = rightStart; x < wi; ++x) {
                float acc = 0.0f;
                for (i32 k = -radius; k <= radius; ++k) {
                    i32 sx = x + k;
                    if (sx < 0) sx = 0;
                    if (sx >= wi) sx = wi - 1;
                    acc += row[sx] * kernel[k + radius];
                }
                outRow[x] = acc;
            }
        }
    } else {
        // Vertical pass (clamped edges), tmp -> grid. The kernel rows are
        // resolved once per output row, not per tap/pixel.
        const i32 hi = static_cast<i32>(s->h);
        const float* vrows[AZGAAR_BLUR_KERNEL_MAX];
        for (u32 y = job->rowBegin; y < job->rowEnd; ++y) {
            for (i32 k = -radius; k <= radius; ++k) {
                i32 sy = static_cast<i32>(y) + k;
                if (sy < 0) sy = 0;
                if (sy >= hi) sy = hi - 1;
                vrows[k + radius] = s->tmp.data() + static_cast<size_t>(sy) * w;
            }
            float* outRow = s->grid->data() + static_cast<size_t>(y) * w;
            for (u32 x = 0u; x < w; ++x) {
                float acc = 0.0f;
                for (i32 k = -radius; k <= radius; ++k) {
                    acc += vrows[k + radius][x] * kernel[k + radius];
                }
                outRow[x] = acc;
            }
        }
    }
}

static void azgaarBlurRunPhase(AzgaarBlurGrid* grids,
                               u32 gridCount,
                               bool vertical,
                               std::vector<AzgaarBlurPassJob>& jobs) {
    if (gridCount == 0u) return;
    const u32 cores = static_cast<u32>(std::max(1, utils::numberOfCores() - 1));
    jobs.clear();
    jobs.reserve(static_cast<size_t>(gridCount) * cores);
    for (u32 gi = 0u; gi < gridCount; ++gi) {
        AzgaarBlurGrid* s  = &grids[gi];
        const u32 jobCount = std::min(s->h, cores);
        for (u32 j = 0u; j < jobCount; ++j) {
            AzgaarBlurPassJob job = {};
            job.state             = s;
            job.rowBegin          = static_cast<u32>((static_cast<size_t>(s->h) * j) / jobCount);
            job.rowEnd            = static_cast<u32>((static_cast<size_t>(s->h) * (j + 1u)) / jobCount);
            job.vertical          = vertical;
            if (job.rowBegin < job.rowEnd) jobs.push_back(job);
        }
    }
    for (AzgaarBlurPassJob& job : jobs) {
        utils::threadPoolAddWork(nullptr, azgaarBlurPassJobFn, &job);
    }
    utils::threadPoolWait(nullptr);
}

static void azgaarBlurGridLog(const AzgaarBlurGrid* s) {
    utils::info("Azgaar %s grid smoothed: %ux%u, spacing=%.1f texels, sigma=%.1f (radius=%d) in %.1f "
         "ms",
         s->label,
         s->w,
         s->h,
         s->spacingTex,
         s->sigma,
         s->radius,
         (utils::nanos() - s->t0) / 1e6);
}

// Low-pass the rasterized height grid.
//
// The .map stores one Uint8 height per FMG grid point (spacing ~8 px here,
// i.e. ~800 m in world space).  Nearest-cell rasterization turns that into
// Voronoi plateaus separated by 1-texel walls, so the terrain reads as a
// rounded staircase ("wave/sawtooth" hills) whose period is the FMG sample
// spacing.  A separable Gaussian low-pass kills the plateau edges (the
// ~800 m square wave) while leaving the real relief — which is band-limited
// to >= one sample spacing anyway — intact.
//
// Coastline note: blurring across the sea-level boundary gently smooths
// shores (no more cliffed plateau edges at the coast); islets only one FMG
// cell wide may sink to sandbars.  Water depth sampling shares this grid, so
// terrain, roads and water all stay consistent.
//
// Each blur touches only its own grid vector; all grids' horizontal/vertical
// row bands are scheduled together in two pool phases.

// Biome-colour counterpart of azgaarSmoothHeightGrid.  The raw colour grid is
// nearest-cell Voronoi plateaus, so every biome border renders as a pixel-hard
// hue seam once the terrain tint samples it per texel.  A separable Gaussian
// blends neighbouring biomes over ~one FMG cell spacing (same 0.35 × spacing
// rationale as the height grid).  A land/water mask (height grid vs sea
// level) keeps land hues from bleeding into the Marine seabed tint and vice
// versa: land texels average only land neighbours (so each blend extends to
// the coastline), while water texels keep their flat Marine colour and the
// shoreline itself stays crisp.
static void azgaarSmoothBiomeColorGrid(AzgaarWorld* world) {
    const u32 w = world->biomeColorGridWidth;
    const u32 h = world->biomeColorGridHeight;
    if (world->biomeColorGrid.empty() || world->heightGrid.empty() || w < 3u || h < 3u) return;

    const float areaPx     = static_cast<float>(world->widthPx) * static_cast<float>(world->heightPx);
    const float spacingPx  = world->cellCount ? sqrtf(areaPx / static_cast<float>(world->cellCount)) : 1.0f;
    const float spacingTex = spacingPx * (static_cast<float>(w) / static_cast<float>(world->widthPx));

    // σ = 0.35 × sample spacing (see azgaarSmoothHeightGrid).
    // ENGINE_AZGAAR_TINT_SIGMA (texels) overrides for live tuning.
    float sigma          = spacingTex * 0.35f;
    const char* envSigma = getenv("ENGINE_AZGAAR_TINT_SIGMA");
    if (envSigma) {
        float s = static_cast<float>(atof(envSigma));
        if (s > 0.0f) sigma = s;
    }
    if (sigma < 1.0f) sigma = 1.0f;  // tiny maps: still soften the 1-texel walls
    if (sigma > 6.0f) sigma = 6.0f;  // huge maps: don't erase biome identity
    const i32 radius = static_cast<i32>(ceilf(sigma * 2.5f));

    enum { AZGAAR_TINT_KERNEL_MAX = 2 * 15 + 1 };  // ceil(6.0 * 2.5) = 15 max radius

    float kernel[AZGAAR_TINT_KERNEL_MAX];
    float sum = 0.0f;
    for (i32 i = -radius; i <= radius; ++i) {
        float g            = expf(-(static_cast<float>(i * i)) / (2.0f * sigma * sigma));
        kernel[i + radius] = g;
        sum += g;
    }
    for (i32 i = 0; i < 2 * radius + 1; ++i) kernel[i] /= sum;

    // Packed RGBW accumulators: colour channels are pre-multiplied by the
    // land mask, W accumulates the mask weight used to renormalize the
    // average (so partial spans still yield a convex combination).
    // Water texels are skipped in the horizontal pass; their accumulators must
    // stay zero because the vertical land pass reads the whole neighbourhood.
    std::vector<float> tmp(4u * static_cast<size_t>(w) * h, 0.0f);
    double t0  = utils::nanos();

    struct TintJob {
        AzgaarWorld* world;
        u32 w;
        u32 h;
        i32 radius;
        const float* kernel;
        std::vector<float>* tmp;
        u32 rowBegin;
        u32 rowEnd;
        bool vertical;
    };

    auto tintPassJob = [](void* userData) {
        TintJob* job = static_cast<TintJob*>(userData);
        AzgaarWorld* world = job->world;
        const u32 w = job->w;
        const u32 h = job->h;
        const i32 radius = job->radius;
        const float* kernel = job->kernel;
        std::vector<float>& tmp = *job->tmp;

        if (!job->vertical) {
            // Horizontal pass (clamped edges), grid -> tmp.
            for (u32 y = job->rowBegin; y < job->rowEnd; ++y) {
                for (u32 x = 0u; x < w; ++x) {
                    float accR = 0.0f, accG = 0.0f, accB = 0.0f, accW = 0.0f;
                    for (i32 k = -radius; k <= radius; ++k) {
                        i32 sx = static_cast<i32>(x) + k;
                        if (sx < 0) sx = 0;
                        if (sx >= static_cast<i32>(w)) sx = static_cast<i32>(w) - 1;
                        u32 gi = y * w + static_cast<u32>(sx);
                        if (world->heightGrid[gi] < AZGAAR_SEA_LEVEL_HEIGHT) continue;  // water: no bleed
                        float kk      = kernel[k + radius];
                        const u8* px = world->biomeColorGrid.data() + static_cast<size_t>(gi) * 3u;
                        accR += static_cast<float>(px[0]) * kk;
                        accG += static_cast<float>(px[1]) * kk;
                        accB += static_cast<float>(px[2]) * kk;
                        accW += kk;
                    }
                    float* out = tmp.data() + (static_cast<size_t>(y) * w + x) * 4u;
                    out[0]     = accR;
                    out[1]     = accG;
                    out[2]     = accB;
                    out[3]     = accW;
                }
            }
        } else {
            // Vertical pass (clamped edges) + renormalization, tmp -> grid.
            // Only land texels are written back; water texels keep the Marine
            // colour.
            for (u32 y = job->rowBegin; y < job->rowEnd; ++y) {
                for (u32 x = 0u; x < w; ++x) {
                    u32 gi = y * w + x;
                    if (world->heightGrid[gi] < AZGAAR_SEA_LEVEL_HEIGHT) continue;

                    float accR = 0.0f, accG = 0.0f, accB = 0.0f, accW = 0.0f;
                    for (i32 k = -radius; k <= radius; ++k) {
                        i32 sy = static_cast<i32>(y) + k;
                        if (sy < 0) sy = 0;
                        if (sy >= static_cast<i32>(h)) sy = static_cast<i32>(h) - 1;
                        const float* in = tmp.data() + (static_cast<size_t>(sy) * w + x) * 4u;
                        accR += in[0];
                        accG += in[1];
                        accB += in[2];
                        accW += in[3];
                    }
                    // A land texel always accumulates its own weight, so accW > 0.
                    u8* px = world->biomeColorGrid.data() + static_cast<size_t>(gi) * 3u;
                    px[0]  = static_cast<u8>(accR / accW + 0.5f);
                    px[1]  = static_cast<u8>(accG / accW + 0.5f);
                    px[2]  = static_cast<u8>(accB / accW + 0.5f);
                }
            }
        }
    };

    const u32 cores    = static_cast<u32>(std::max(1, utils::numberOfCores() - 1));
    const u32 jobCount = std::min(h, cores);
    std::vector<TintJob> jobs;
    jobs.reserve(jobCount);
    for (i32 pass = 0; pass < 2; ++pass) {
        jobs.clear();
        for (u32 j = 0u; j < jobCount; ++j) {
            TintJob job  = {};
            job.world    = world;
            job.w        = w;
            job.h        = h;
            job.radius   = radius;
            job.kernel   = kernel;
            job.tmp      = &tmp;
            job.rowBegin = static_cast<u32>((static_cast<size_t>(h) * j) / jobCount);
            job.rowEnd   = static_cast<u32>((static_cast<size_t>(h) * (j + 1u)) / jobCount);
            job.vertical = pass == 1;
            if (job.rowBegin < job.rowEnd) jobs.push_back(job);
        }
        for (TintJob& job : jobs) {
            utils::threadPoolAddWork(nullptr, tintPassJob, &job);
        }
        utils::threadPoolWait(nullptr);
    }

    utils::info(
        "Azgaar biome colour grid smoothed: %ux%u, spacing=%.1f texels, sigma=%.1f (radius=%d) in "
        "%.1f ms",
        w,
        h,
        spacingTex,
        sigma,
        radius,
        (utils::nanos() - t0) / 1e6);
}

// Wind directions (degrees) live in the settings section's JSON blob
// (section 1, field 19, key "winds" — FMG emits one per season/quadrant).
// Missing/malformed leaves the array untouched (0 = not authored).
static void azgaarParseWinds(const char* settings, u32 settingsLen, float winds[6]) {
    u32 jsonLen   = 0u;
    const char* json = azgaarMapField(settings, settingsLen, 19u, &jsonLen);
    if (!json || jsonLen == 0u) return;
    json_t* root = json_loadb(json, jsonLen, 0, nullptr);
    if (!root) return;
    json_t* arr  = json_object_get(root, "winds");
    if (json_is_array(arr)) {
        for (u32 i = 0u; i < 6u && i < json_array_size(arr); i++) {
            json_t* v = json_array_get(arr, i);
            if (json_is_number(v)) winds[i] = static_cast<float>(json_number_value(v));
        }
    }
    json_decref(root);
}

static void azgaarParseWindsArray(json_t* arr, float winds[6]) {
    if (!json_is_array(arr)) return;
    for (u32 i = 0u; i < 6u && i < json_array_size(arr); i++) {
        json_t* v = json_array_get(arr, i);
        if (json_is_number(v)) winds[i] = static_cast<float>(json_number_value(v));
    }
}

struct AzgaarRasterJob {
    AzgaarWorld* world;
    float xScale;
    float yScale;
    u32 rowBegin;
    u32 rowEnd;
};

static void azgaarRasterJobFn(void* userData) {
    AzgaarRasterJob* job = static_cast<AzgaarRasterJob*>(userData);
    AzgaarWorld* world   = job->world;

    // Each row writes disjoint texels; nearest-cell queries only read the
    // immutable cell grid, so rows can be rasterized independently.
    for (u32 gy = job->rowBegin; gy < job->rowEnd; gy++) {
        for (u32 gx = 0u; gx < world->heightGridWidth; gx++) {
            float xPx     = (gx + 0.5f) / job->xScale;
            float yPx     = (gy + 0.5f) / job->yScale;
            u32 cellIndex = nearestCellIndex(world, xPx, yPx);
            if (cellIndex != (u32)-1) {
                u32 gi            = gy * world->heightGridWidth + gx;
                world->heightGrid[gi] = world->cells[cellIndex].height;
                u32 biome         = world->cells[cellIndex].biome;
                if (biome < world->biomeCount) {
                    const float* c = world->biomes[biome].color;
                    u8* px         = world->biomeColorGrid.data() + static_cast<size_t>(gi) * 3u;
                    px[0]          = static_cast<u8>(c[0] * 255.0f + 0.5f);
                    px[1]          = static_cast<u8>(c[1] * 255.0f + 0.5f);
                    px[2]          = static_cast<u8>(c[2] * 255.0f + 0.5f);
                }
                if (!world->tempGrid.empty()) {
                    const AzgaarCell* cell = &world->cells[cellIndex];
                    world->tempGrid[gi]    = cell->temp;
                    world->precGrid[gi]    = cell->prec;
                    world->coastGrid[gi]   = cell->coast;
                    world->biomeGrid[gi]   = static_cast<u8>(biome <= 255u ? biome : 255u);
                    world->desertGrid[gi]  = (biome == AZGAAR_BIOME_HOT_DESERT ||
                                              biome == AZGAAR_BIOME_COLD_DESERT)
                                                 ? 1.0f
                                                 : 0.0f;
                }
            }
        }
    }
}

static bool azgaarWorldLoadMap(AzgaarWorld* world, const char* path) {
    if (!utils::dataManagerFileExists(path)) {
        utils::warn("Azgaar .map not found: %s", path);
        return false;
    }

    world->jsonData = utils::dataManagerRead(path);
    if (!world->jsonData.data || world->jsonData.size == 0u) {
        utils::warn("Azgaar .map is empty: %s", path);
        azgaarWorldDestroy(world);
        return false;
    }
    const char* data = world->jsonData.data;
    u32 size         = world->jsonData.size;

    AzgaarMapDocument document;
    if (!document.load(data, size, path)) {
        azgaarWorldDestroy(world);
        return false;
    }
    const char* populationEnv = getenv("ENGINE_AZGAAR_POPULATION_PARSER");
    world->populationDataEnabled = !populationEnv || atoi(populationEnv) != 0;

    // --- header / settings ---
    u32 paramsLen = 0u;
    const char* params = azgaarRecordData(document.get(AzgaarMapParams), &paramsLen);
    u32 settingsLen = 0u;
    const char* settings = azgaarRecordData(document.get(AzgaarMapSettings), &settingsLen);
    if (!params || !settings) {
        utils::warn("Azgaar .map is missing header/settings: %s", path);
        azgaarWorldDestroy(world);
        return false;
    }

    azgaarMapFieldStr(params,
                      paramsLen,
                      0u,
                      world->version,
                      sizeof(world->version),
                      "unknown");
    azgaarMapFieldStr(params, paramsLen, 3u, world->seed, sizeof(world->seed), "0");
    world->mapId = static_cast<u64>(azgaarMapFieldDouble(params, paramsLen, 6u, 0.0));
    world->widthPx  = azgaarMapFieldDouble(params, paramsLen, 4u, 0.0);
    world->heightPx = azgaarMapFieldDouble(params, paramsLen, 5u, 0.0);

    // FMG 1.16x stores settings as a JSON object; older saves use pipe-delimited
    // fields.  Support both: the JSON payload carries distance/height units and
    // winds nested under `units` / `climate`.
    char graphSampling[24] = "square";
    double graphJitter = 0.9;
    bool settingsParsed = false;
    if (settingsLen > 0u && settings[0] == '{') {
        json_error_t settingsErr = {};
        json_t* root = json_loadb(settings, settingsLen, 0, &settingsErr);
        if (!json_is_object(root)) {
            utils::warn("Azgaar .map settings JSON is malformed: %s", settingsErr.text);
            if (root) json_decref(root);
            azgaarWorldDestroy(world);
            return false;
        }
        if (json_is_object(root)) {
            json_t* units    = json_object_get(root, "units");
            json_t* distance = json_is_object(units) ? json_object_get(units, "distance") : nullptr;
            json_t* height   = json_is_object(units) ? json_object_get(units, "height") : nullptr;

            world->distanceScale = jsonNumberOr(distance, "scale", 1.0);
            const char* distUnit = jsonStringOr(distance, "unit", nullptr);
            snprintf(world->distanceUnit,
                     sizeof(world->distanceUnit),
                     "%s",
                     (distUnit && *distUnit) ? distUnit : "px");
            const char* heightUnit = jsonStringOr(height, "unit", nullptr);
            snprintf(world->heightUnit,
                     sizeof(world->heightUnit),
                     "%s",
                     (heightUnit && *heightUnit) ? heightUnit : "m");
            world->heightExponent = jsonNumberOr(height, "exponent", 1.0);

            json_t* lore   = json_object_get(root, "lore");
            const char* mn = json_is_object(lore) ? jsonStringOr(lore, "name", nullptr) : nullptr;
            snprintf(world->mapName,
                     sizeof(world->mapName),
                     "%s",
                     (mn && *mn) ? mn : "Unnamed");

            json_t* climate = json_object_get(root, "climate");
            json_t* winds   = json_is_object(climate) ? json_object_get(climate, "winds")
                                                      : json_object_get(root, "winds");
            azgaarParseWindsArray(winds, world->winds);
            json_t* graph = json_object_get(root, "graph");
            snprintf(graphSampling,
                     sizeof(graphSampling),
                     "%s",
                     jsonStringOr(graph, "sampling", "square"));
            graphJitter = jsonNumberOr(graph, "jitter", 0.9);
            const char* settingsSeed = jsonStringOr(root, "seed", nullptr);
            if (settingsSeed && *settingsSeed && strcmp(world->seed, "0") == 0) {
                snprintf(world->seed, sizeof(world->seed), "%s", settingsSeed);
            }
            if (world->populationDataEnabled) azgaarPackParseSettingsGoods(world, root);
            settingsParsed = true;
        }
        json_decref(root);
    }
    if (!settingsParsed) {
        world->distanceScale = azgaarMapFieldDouble(settings, settingsLen, 1u, 1.0);
        azgaarMapFieldStr(settings,
                          settingsLen,
                          0u,
                          world->distanceUnit,
                          sizeof(world->distanceUnit),
                          "px");
        azgaarMapFieldStr(settings, settingsLen, 3u, world->heightUnit, sizeof(world->heightUnit), "m");
        world->heightExponent = azgaarMapFieldDouble(settings, settingsLen, 4u, 1.0);
        azgaarMapFieldStr(settings,
                          settingsLen,
                          20u,
                          world->mapName,
                          sizeof(world->mapName),
                          "Unnamed");
        azgaarMapFieldStr(settings,
                          settingsLen,
                          2u,
                          graphSampling,
                          sizeof(graphSampling),
                          "square");
        azgaarParseWinds(settings, settingsLen, world->winds);
    }
    if (world->heightExponent <= 0.0) world->heightExponent = 1.0;
    world->heightCoastBaseMeters = powf(AZGAAR_SEA_LEVEL_HEIGHT - AZGAAR_HEIGHT_OFFSET,
                                        static_cast<float>(world->heightExponent));

    // FMG .map distance: settings[0] = unit ("km"/"mi"/"m"/"ft"),
    // settings[1] = scale, so 1 pixel = scale * unitToMeters(unit) metres.
    // e.g. "km|0.1" -> 0.1 km/px = 100 m/px; an 800px map is then 80 km wide
    // (exactly the size set on the FMG web UI).  Do NOT renormalise by the
    // pixel extent — that corrupts the authored scale and changes the world
    // size with the chosen resolution.
    world->metersPerPixel = world->distanceScale * unitToMeters(world->distanceUnit);
    if (world->widthPx <= 0.0 || world->heightPx <= 0.0 || world->metersPerPixel <= 0.0) {
        utils::warn("Azgaar .map has invalid dimensions or distance scale: %s", path);
        azgaarWorldDestroy(world);
        return false;
    }

    // --- grid points + boundary + heights ---
    u32 gridLen = 0u;
    const char* gridJson = azgaarRecordData(document.get(AzgaarMapGrid), &gridLen);
    if (!gridJson) {
        utils::warn("Azgaar .map has no grid section: %s", path);
        azgaarWorldDestroy(world);
        return false;
    }
    json_error_t jerr = {};
    json_t* grid      = json_loadb(gridJson, gridLen, 0, &jerr);
    if (!grid) {
        utils::warn("Azgaar .map grid parse failed: %s", jerr.text);
        azgaarWorldDestroy(world);
        return false;
    }
    json_t* pointsArr = json_object_get(grid, "points");
    if (!json_is_array(pointsArr)) {
        utils::warn("Azgaar .map grid has no points");
        json_decref(grid);
        azgaarWorldDestroy(world);
        return false;
    }
    u32 pointCount = static_cast<u32>(json_array_size(pointsArr));
    std::vector<AzgaarPackPoint> gridPoints(pointCount);
    std::vector<AzgaarPackPoint> boundaryPoints;
    std::vector<u8> lakeFeatures;
    double gridSpacing = jsonNumberOr(grid, "spacing", 1.0);
    json_t* boundaryArr = json_object_get(grid, "boundary");
    if (json_is_array(boundaryArr)) {
        u32 count = static_cast<u32>(json_array_size(boundaryArr));
        boundaryPoints.resize(count);
        for (u32 i = 0u; i < count; ++i) {
            json_t* point = json_array_get(boundaryArr, i);
            if (json_is_array(point) && json_array_size(point) >= 2u) {
                boundaryPoints[i].x = json_number_value(json_array_get(point, 0u));
                boundaryPoints[i].y = json_number_value(json_array_get(point, 1u));
            }
        }
    }
    json_t* featuresArr = json_object_get(grid, "features");
    if (json_is_array(featuresArr)) {
        u32 count = static_cast<u32>(json_array_size(featuresArr));
        lakeFeatures.assign(count, 0u);
        for (u32 i = 0u; i < count; ++i) {
            json_t* feature = json_array_get(featuresArr, i);
            if (!json_is_object(feature)) continue;
            u32 id = static_cast<u32>(jsonNumberOr(feature, "i", static_cast<double>(i)));
            if (id >= lakeFeatures.size()) lakeFeatures.resize(static_cast<size_t>(id) + 1u, 0u);
            const char* type = jsonStringOr(feature, "type", "");
            lakeFeatures[id] = strcmp(type, "lake") == 0 ? 1u : 0u;
        }
    }
    // cellsX/cellsY no longer used — pixel-resolution heightmap replaces the coarse grid
    if (pointCount == 0u) {
        utils::warn("Azgaar .map grid has no points");
        json_decref(grid);
        azgaarWorldDestroy(world);
        return false;
    }

    // heights (section 7): exactly one integer Uint8 value per grid cell.
    std::vector<double> heightValues;
    if (!azgaarPackReadCsv(document.get(AzgaarMapGridHeights), pointCount, &heightValues)) {
        utils::warn("Azgaar .map heights do not contain exactly %u values: %s", pointCount, path);
        json_decref(grid);
        azgaarWorldDestroy(world);
        return false;
    }
    std::vector<u8> heights(pointCount, 0u);
    for (u32 i = 0u; i < pointCount; ++i) {
        double value = heightValues[i];
        if (value < 0.0 || value > 100.0 || floor(value) != value) {
            utils::warn("Azgaar .map height at cell %u is outside 0..100: %s", i, path);
            json_decref(grid);
            azgaarWorldDestroy(world);
            return false;
        }
        heights[i] = static_cast<u8>(value);
    }

    // precipitation (section 8) + temperature (section 11): per-grid-cell
    // scalars needed to classify biomes (FMG stores biome only per *pack* cell,
    // which we don't reconstruct, so we recompute it from these grid inputs
    // using FMG's own biome matrix).  They are now ALSO kept per cell (and
    // rasterized into the climate grids below) for the world-population
    // workstream A — snow line, weather, scatter gates.
    // Section 9 (`grid.cells.f`, waterbody/landmass id) and section 10
    // (`grid.cells.t`, signed coast distance) complete the climate fields.
    std::vector<i32> prec(pointCount, 0);
    std::vector<i32> temp(pointCount, 0);
    std::vector<i32> feature(pointCount, 0);
    std::vector<i32> coast(pointCount, 0);
    bool hasClimate = false;
    {
        u32 precLen = 0u, tempLen = 0u, featLen = 0u, coastLen = 0u;
        const char* precCsv = azgaarRecordData(document.get(AzgaarMapGridPrecipitation), &precLen);
        const char* tempCsv = azgaarRecordData(document.get(AzgaarMapGridTemperature), &tempLen);
        const char* featCsv = azgaarRecordData(document.get(AzgaarMapGridFeatures), &featLen);
        const char* coastCsv = azgaarRecordData(document.get(AzgaarMapGridCoast), &coastLen);
        azgaarParseCsvInts(precCsv, precLen, prec.data(), pointCount);
        azgaarParseCsvInts(tempCsv, tempLen, temp.data(), pointCount);
        azgaarParseCsvInts(featCsv, featLen, feature.data(), pointCount);
        azgaarParseCsvInts(coastCsv, coastLen, coast.data(), pointCount);
        // Temperature drives the snow line; without it the climate textures
        // stay unset (failure-tolerant parse, plan decision D9).
        hasClimate = tempCsv != nullptr && tempLen > 0u;
    }

    // Allocate cells and fill their positions + heights (biome is not stored
    // per grid cell in .map).
    world->cellCount = pointCount;
    world->cells.resize(pointCount);

    // Fill cell positions + heights (biome is not stored per grid cell in .map,
    // so it is recomputed below from height/precipitation/temperature).
    float maxLandH = 0.0f;
    for (u32 i = 0u; i < pointCount; i++) {
        json_t* pt = json_array_get(pointsArr, i);
        if (json_is_array(pt) && json_array_size(pt) >= 2) {
            gridPoints[i].x = json_number_value(json_array_get(pt, 0u));
            gridPoints[i].y = json_number_value(json_array_get(pt, 1u));
            world->cells[i].x = static_cast<float>(gridPoints[i].x);
            world->cells[i].y = static_cast<float>(gridPoints[i].y);
        }
        world->cells[i].height = static_cast<float>(heights[i]);
        // Moisture approximates FMG's `4 + mean(land-neighbour prec + self)`;
        // without river flux / neighbour averaging this is `4 + prec`, which
        // is close enough for the coarse 5-band moisture index FMG uses.
        float moisture        = 4.0f + static_cast<float>(prec[i]);
        world->cells[i].biome = azgaarBiomeId(moisture, static_cast<float>(temp[i]), static_cast<float>(heights[i]));
        // Climate / coast scalars (kept per cell for the climate grids and
        // the flat fallback in azgaarWorldSampleClimate).
        world->cells[i].temp    = static_cast<float>(temp[i]);
        world->cells[i].prec    = static_cast<float>(prec[i]);
        world->cells[i].coast   = coast[i] != 0
                                     ? static_cast<float>(coast[i])
                                     : (heights[i] >= AZGAAR_SEA_LEVEL_HEIGHT
                                            ? AZGAAR_COAST_INTERIOR_LAND
                                            : AZGAAR_COAST_DEEP_WATER);
        world->cells[i].coastType = coast[i];
        world->cells[i].feature = feature[i] > 0 ? static_cast<u32>(feature[i]) : 0u;
        if (heights[i] >= AZGAAR_SEA_LEVEL_HEIGHT && static_cast<float>(heights[i]) > maxLandH) {
            maxLandH = static_cast<float>(heights[i]);
        }
    }
    world->maxLandHeightM = azgaarHeightToMeters(world, maxLandH);

    // Biome table (section 3): authored per-biome name + colour.  FMG emits a
    // JSON array; entry 0 is Marine.  Colours drive the terrain tint.
    {
        u32 biomesLen          = 0u;
        const char* biomesJson = azgaarRecordData(document.get(AzgaarMapBiomes), &biomesLen);
        if (biomesJson && biomesLen > 0u) {
            json_t* biomesArr = json_loadb(biomesJson, biomesLen, 0, &jerr);
            if (json_is_array(biomesArr)) {
                world->biomeCount = static_cast<u32>(json_array_size(biomesArr));
                world->biomes.resize(world->biomeCount);
                for (u32 i = 0u; i < world->biomeCount; i++) {
                    AzgaarBiome* b = &world->biomes[i];
                    *b             = AzgaarBiome{};
                    json_t* obj    = json_array_get(biomesArr, i);
                    if (!json_is_object(obj)) continue;
                    b->id = static_cast<u32>(jsonNumberOr(obj, "i", static_cast<double>(i)));
                    snprintf(b->name, sizeof(b->name), "%s", jsonStringOr(obj, "name", ""));
                    azgaarHexToRgb(jsonStringOr(obj, "color", "#cccccc"), b->color);
                    // Older maps may omit habitability; neutral preserves their
                    // existing scatter instead of silently making them barren.
                    b->habitability = static_cast<u32>(jsonNumberOr(obj, "habitability", 100.0));
                    b->iconsDensity = static_cast<u32>(jsonNumberOr(obj, "iconsDensity", 0.0));
                    // Species icon names + weights.  FMG >= 1.16 stores an
                    // object (`{"grass":{"weight":1}}`); older saves store an
                    // array where repetition is the weight.  Only used by the
                    // props scatter (workstream B); harmless if absent (empty
                    // list → no vegetation for that biome).
                    json_t* icons = json_object_get(obj, "icons");
                    if (json_is_array(icons)) {
                        u32 n = json_array_size(icons);
                        if (n > AZGAAR_BIOME_MAX_ICONS) n = AZGAAR_BIOME_MAX_ICONS;
                        for (u32 k = 0u; k < n; k++) {
                            const char* s = json_string_value(json_array_get(icons, k));
                            b->iconWeight[k] = 1u;
                            if (!s) continue;
                            snprintf(b->icons[k], AZGAAR_ICON_NAME_LEN, "%s", s);
                        }
                        b->iconCount = n;
                    } else if (json_is_object(icons)) {
                        // Sort by name so jansson's hashtable iteration order
                        // cannot change the scatter's weighted species picks.
                        struct IconEntry {
                            char name[AZGAAR_ICON_NAME_LEN];
                            u32  weight;
                        };
                        IconEntry entries[AZGAAR_BIOME_MAX_ICONS] = {};
                        u32 n = 0u;
                        const char* key;
                        json_t* value;
                        json_object_foreach(icons, key, value) {
                            if (n >= AZGAAR_BIOME_MAX_ICONS) break;
                            double weight = 1.0;
                            if (json_is_object(value)) {
                                weight = jsonNumberOr(value, "weight", 1.0);
                            } else if (json_is_number(value)) {
                                weight = json_number_value(value);
                            }
                            if (!(weight > 0.0)) continue;
                            snprintf(entries[n].name, AZGAAR_ICON_NAME_LEN, "%s", key);
                            entries[n].weight = static_cast<u32>(weight);
                            n++;
                        }
                        std::sort(entries, entries + n, [](const IconEntry& a, const IconEntry& b) {
                            return strcmp(a.name, b.name) < 0;
                        });
                        for (u32 k = 0u; k < n; k++) {
                            memcpy(b->icons[k], entries[k].name, AZGAAR_ICON_NAME_LEN);
                            b->iconWeight[k] = entries[k].weight;
                        }
                        b->iconCount = n;
                    }
                }
            }
            json_decref(biomesArr);
        }
    }
    if (world->populationDataEnabled) {
        AzgaarPackBuildInput input = {};
        input.cells = &world->cells;
        input.points = &gridPoints;
        input.boundary = &boundaryPoints;
        input.lakeFeatures = &lakeFeatures;
        input.spacing = static_cast<float>(gridSpacing);
        input.sampling = graphSampling;
        input.jitter = graphJitter;
        char packError[256] = {};
        if (!azgaarPackBuild(world, input, packError, sizeof(packError))) {
            utils::warn("Azgaar pack geometry was not enabled: %s", packError);
        } else if (!buildPackCellGrid(world)) {
            utils::warn("Azgaar pack spatial index could not be built; population queries stay disabled");
            world->packCells.clear();
            world->packCellCount = 0u;
            world->packCellGrid = AzgaarCellGrid{};
        } else if (!azgaarPackParse(world, document)) {
            utils::warn("Azgaar pack arrays failed validation; population queries stay disabled");
            world->packCells.clear();
            world->packCellCount = 0u;
            world->packCellGrid = AzgaarCellGrid{};
            world->packDataValid = false;
        } else if (!azgaarValidatePackSpatialIndex(world)) {
            utils::warn("Azgaar pack spatial index failed validation; population queries stay disabled");
            world->packCells.clear();
            world->packCellCount = 0u;
            world->packCellGrid = AzgaarCellGrid{};
            world->packDataValid = false;
        } else {
            utils::info("Azgaar pack cells reconstructed and validated: %u; records: links=%u goods=%u markets=%u "
                        "deals=%u zones=%u ice=%u journeys=%u events=%u cultures=%u religions=%u",
                        world->packCellCount,
                        static_cast<u32>(world->routeLinks.size()),
                        static_cast<u32>(world->goods.size()),
                        static_cast<u32>(world->markets.size()),
                        static_cast<u32>(world->deals.size()),
                        static_cast<u32>(world->zones.size()),
                        static_cast<u32>(world->ice.size()),
                        static_cast<u32>(world->journeys.size()),
                        static_cast<u32>(world->events.size()),
                        static_cast<u32>(world->cultures.size()),
                        static_cast<u32>(world->religions.size()));
        }
    }
    json_decref(grid);

    // Build the spatial hash used by nearest-cell height/climate sampling.
    buildCellGrid(world);

    // Height grid — rasterize each cell into a full-resolution grid at map pixel
    // dimensions (e.g. 1920x993).  For each pixel, find the nearest cell using
    // the spatial hash and assign its height.  Bicubic interpolation on this
    // dense grid produces smooth, natural terrain instead of faceted Voronoi cells.
    // Cap at 2048x1024 to bound memory for very large maps.
    const u32 gridW = static_cast<u32>(world->widthPx);
    const u32 gridH = static_cast<u32>(world->heightPx);
    const u32 capW  = 2048u;
    const u32 capH  = 1024u;
    if (gridW > capW || gridH > capH) {
        float scale             = fminf(static_cast<float>(capW) / gridW, static_cast<float>(capH) / gridH);
        world->heightGridWidth  = static_cast<u32>(gridW * scale);
        world->heightGridHeight = static_cast<u32>(gridH * scale);
    } else {
        world->heightGridWidth  = gridW;
        world->heightGridHeight = gridH;
    }
    world->heightGrid.resize(static_cast<size_t>(world->heightGridWidth) * world->heightGridHeight, 0.0f);

    // Biome colour grid (RGB u8) shares the height grid's dimensions and is
    // filled in the same nearest-cell rasterization pass; it is blurred
    // separately below (see azgaarSmoothBiomeColorGrid).  Default fill is the
    // neutral grey used by azgaarWorldBiomeColor for unknown biomes.
    world->biomeColorGridWidth  = world->heightGridWidth;
    world->biomeColorGridHeight = world->heightGridHeight;
    world->biomeColorGrid.assign(3u * static_cast<size_t>(world->biomeColorGridWidth) * world->biomeColorGridHeight, 204u);

    // Climate grids (temperature / precipitation / coast distance / biome id)
    // share the height grid's dimensions and are filled in the same
    // nearest-cell rasterization pass (workstream A).
    if (hasClimate) {
        world->climateGridWidth  = world->heightGridWidth;
        world->climateGridHeight = world->heightGridHeight;
        const size_t texels = static_cast<size_t>(world->climateGridWidth) * world->climateGridHeight;
        world->tempGrid.resize(texels, 0.0f);
        world->precGrid.resize(texels, 0.0f);
        world->coastGrid.resize(texels, 0.0f);
        world->biomeGrid.resize(texels, 0u);
        world->desertGrid.resize(texels, 0.0f);
    }

    // Rasterize independent row ranges on the default thread pool. The
    // nearest-cell queries are read-only and every output texel has one owner.
    const float xScale = static_cast<float>(world->heightGridWidth) / world->widthPx;
    const float yScale = static_cast<float>(world->heightGridHeight) / world->heightPx;
    const u32 rasterJobCount =
        std::min(world->heightGridHeight, static_cast<u32>(std::max(1, utils::numberOfCores() - 1)));
    std::vector<AzgaarRasterJob> rasterJobs(rasterJobCount);
    for (u32 j = 0u; j < rasterJobCount; ++j) {
        rasterJobs[j] = {.world = world,
                         .xScale = xScale,
                         .yScale = yScale,
                         .rowBegin = static_cast<u32>((static_cast<size_t>(world->heightGridHeight) * j) / rasterJobCount),
                         .rowEnd = static_cast<u32>((static_cast<size_t>(world->heightGridHeight) * (j + 1u)) / rasterJobCount)};
        utils::threadPoolAddWork(nullptr, azgaarRasterJobFn, &rasterJobs[j]);
    }
    utils::threadPoolWait(nullptr);

    // Low-pass the plateau steps (see azgaarBlurGridPrepare) so the terrain
    // doesn't read as an ~800 m period staircase on distant hills.  All
    // independent float grids (height + temp/prec/coast/desert) are prepared
    // first, then their horizontal and vertical row bands run as two pool
    // phases so every worker is used.  The biome-colour blur stays after this
    // because it must see the FINAL blurred heights as its land/water mask.
    AzgaarBlurGrid blurGrids[5] = {};
    u32 blurGridCount           = 0u;
    if (azgaarBlurGridPrepare(&blurGrids[blurGridCount],
                              world,
                              world->heightGrid,
                              world->heightGridWidth,
                              world->heightGridHeight,
                              "ENGINE_AZGAAR_HM_SIGMA",
                              "height")) {
        blurGridCount++;
    }
    if (hasClimate) {
        // Smooth the climate scalar fields and the desert-biome mask with the
        // same Gaussian so the snow line / weather fields and the grass->sand
        // transition don't follow pixel-hard Voronoi borders.  The biome id
        // field stays nearest (ids are not interpolable).
        const char* climateEnv = "ENGINE_AZGAAR_CLIMATE_SIGMA";
        if (azgaarBlurGridPrepare(&blurGrids[blurGridCount], world, world->tempGrid,
                                  world->climateGridWidth, world->climateGridHeight,
                                  climateEnv, "temperature")) {
            blurGridCount++;
        }
        if (azgaarBlurGridPrepare(&blurGrids[blurGridCount], world, world->precGrid,
                                  world->climateGridWidth, world->climateGridHeight,
                                  climateEnv, "precipitation")) {
            blurGridCount++;
        }
        if (azgaarBlurGridPrepare(&blurGrids[blurGridCount], world, world->coastGrid,
                                  world->climateGridWidth, world->climateGridHeight,
                                  climateEnv, "coast")) {
            blurGridCount++;
        }
        if (azgaarBlurGridPrepare(&blurGrids[blurGridCount], world, world->desertGrid,
                                  world->climateGridWidth, world->climateGridHeight,
                                  climateEnv, "desert mask")) {
            blurGridCount++;
        }
    }
    if (blurGridCount > 0u) {
        std::vector<AzgaarBlurPassJob> blurJobs;
        azgaarBlurRunPhase(blurGrids, blurGridCount, false, blurJobs);
        azgaarBlurRunPhase(blurGrids, blurGridCount, true, blurJobs);
        for (u32 i = 0u; i < blurGridCount; ++i) azgaarBlurGridLog(&blurGrids[i]);
    }

    // Blend biome colours across cell borders (runs after the height blur so
    // the land/water mask matches the final heights the water pass uses).
    azgaarSmoothBiomeColorGrid(world);

    if (hasClimate) {
        utils::info("Azgaar climate grids built: %ux%u (temp/prec/coast/desert-mask blurred, biome nearest), "
             "winds=[%.0f %.0f %.0f %.0f %.0f %.0f], maxLand=%.0f m",
             world->climateGridWidth,
             world->climateGridHeight,
             world->winds[0],
             world->winds[1],
             world->winds[2],
             world->winds[3],
             world->winds[4],
             world->winds[5],
             world->maxLandHeightM);
    }

    // Political regions (states / provinces) for zone name lookups.
    u32 statesLen          = 0u;
    const char* statesJson = azgaarRecordData(document.get(AzgaarMapStates), &statesLen);
    if (statesJson && statesLen > 0u) {
        json_t* states = json_loadb(statesJson, statesLen, 0, &jerr);
        if (json_is_array(states)) {
            world->stateCount = static_cast<u32>(json_array_size(states));
            world->states.resize(world->stateCount);
            parseNamedRegions(world->states.data(), world->stateCount, states);
        }
        json_decref(states);
    }
    u32 provLen          = 0u;
    const char* provJson = azgaarRecordData(document.get(AzgaarMapProvinces), &provLen);
    if (provJson && provLen > 0u) {
        json_t* provinces = json_loadb(provJson, provLen, 0, &jerr);
        if (json_is_array(provinces)) {
            world->provinceCount = static_cast<u32>(json_array_size(provinces));
            world->provinces.resize(world->provinceCount);
            parseNamedRegions(world->provinces.data(), world->provinceCount, provinces);
        }
        json_decref(provinces);
    }
    // Note: pack cell positions (needed for azgaarWorldSampleZone) are not
    // stored in .map (FMG derives them via reGraph), so zone lookups from a
    // .map resolve to neutral until pack cells are reconstructed.

    // Routes (section 37).  Keep the authored pack-cell IDs on each point.
    // They are not grid-cell IDs; the road corridor deliberately samples
    // height by position instead of indexing the grid with these values.
    u32 routesLen          = 0u;
    const char* routesJson = azgaarRecordData(document.get(AzgaarMapRoutes), &routesLen);
    if (routesJson && routesLen > 0u) {
        json_t* routes = json_loadb(routesJson, routesLen, 0, &jerr);
        if (json_is_array(routes)) {
            parseRoutesArray(world, routes);
        }
        json_decref(routes);
    }

    // Workstream C (rivers): parse section 32 (metadata) + section 5 (SVG
    // centerlines) and join them into world->rivers.  Failure-tolerant: a
    // missing section simply yields zero rivers (warn + empty).
    parseRivers(world, document);

    // Workstream D (settlements): parse section 15 burgs into world->settlements
    // (positions -> world space, footprint from population, state colours).
    // Failure-tolerant: a missing section leaves zero settlements (D9).
    parseSettlements(world, document);

    // Workstream E (landmarks): parse section 35 markers into world->markers
    // (positions -> world space, kind from the `type` string).  Failure-
    // tolerant: a missing section leaves zero markers.
    parseMarkers(world, document);

    utils::info(
        "Azgaar .map loaded: %s %.0fx%.0f px, %.3f %s/px (%.1f m/px), height=%s exponent=%.2f, "
        "cells=%u routes=%u rivers=%u settlements=%u",
        world->mapName,
        world->widthPx,
        world->heightPx,
        world->distanceScale,
        world->distanceUnit,
        world->metersPerPixel,
        world->heightUnit,
        world->heightExponent,
        world->cellCount,
        world->routeCount,
        world->riverCount,
        world->settlementCount);
    return true;
}

bool azgaarWorldLoad(AzgaarWorld* world, const char* path) {
    *world = AzgaarWorld{};
    return azgaarWorldLoadMap(world, path);
}

void azgaarWorldDestroy(AzgaarWorld* world) {
    if (world->jsonData.data) {
        utils::stringDestroy(&world->jsonData);
    }
    world->cells.clear();
    world->cellGrid = AzgaarCellGrid{};
    world->heightGrid.clear();
    world->biomeColorGrid.clear();
    world->tempGrid.clear();
    world->precGrid.clear();
    world->coastGrid.clear();
    world->biomeGrid.clear();
    world->desertGrid.clear();
    world->routes.clear();
    world->rivers.clear();
    world->riverMetadata.clear();
    world->settlements.clear();
    world->markers.clear();
    world->packCells.clear();
    world->packCellGrid = AzgaarCellGrid{};
    world->routeLinks.clear();
    world->goods.clear();
    world->markets.clear();
    world->deals.clear();
    world->zones.clear();
    world->ice.clear();
    world->journeys.clear();
    world->events.clear();
    world->cultures.clear();
    world->religions.clear();
    world->states.clear();
    world->provinces.clear();
    world->biomes.clear();
    *world = AzgaarWorld{};
}}  // namespace game
