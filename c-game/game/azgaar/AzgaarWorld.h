#pragma once

#include <string>

// Caps for the FMG biome table's icon arrays (section 3).  FMG's authored icon
// lists are short (<= ~10 entries); 16 is plenty.  Names are short species
// keys ("conifer", "grass", ...); 16 chars covers every FMG icon name.
#define AZGAAR_BIOME_MAX_ICONS 16
#define AZGAAR_ICON_NAME_LEN   16

namespace game {
struct AzgaarCell {
    float x;
    float y;
    float height;
    u32   biome;
    // Climate / coast scalars (sections 8/9/10/11).  `coast` is the signed
    // distance to the coast in cell units (+1 land coast, -1..-10 water,
    // 0 interior/deep water).  `feature` is the waterbody/landmass id
    // (section 9).  Filled by the climate parse; 0 when absent.
    float temp;     // degrees C
    float prec;     // 0..100
    float coast;    // cell units, see above
    i32   coastType; // raw FMG grid.cells.t value used by pack reconstruction
    u32   feature;  // waterbody / landmass id
};

struct AzgaarCellGrid {
    u32   cols;
    u32   rows;
    float bucketSize;
    float invBucketSize;
    std::vector<u32>  bucketStart;
    std::vector<u32>  bucketCells;
};

// A rendered pack cell used for political-zone lookups. Positions are in
// Azgaar map pixels (same space as AzgaarCell.x/.y). State/province ids use
// Azgaar's 1-based indexing; 0 means neutral / unclaimed.
struct AzgaarPackCell {
    float x;
    float y;
    u32   id;          // implicit FMG pack-cell index
    u32   gridCell;    // parent grid-cell index
    u32   height;      // authored grid height, 0..100
    u32   biome;
    u32   burg;
    u32   culture;
    u32   state;
    u32   province;
    u32   religion;
    u32   good;
    u32   market;
    u32   river;
    u32   conf;
    u32   fl;
    i32   s;
    u32   prosperity;
    u32   development;
    float population;
};

struct AzgaarNamedRegion {
    u32   id;
    char  name[32];
    float color[3]; // authored region colour ([0,1] RGB) from the section's "color" hex
    char  type[32];
    u32   center;
};

struct AzgaarRouteLink {
    u32 cell;
    u32 neighbor;
    u32 route;
};

enum AzgaarGoodAsset {
    AZGAAR_GOOD_ASSET_NONE = 0,
    AZGAAR_GOOD_ASSET_ROCK,
    AZGAAR_GOOD_ASSET_MINERAL,
};

enum AzgaarGoodDisposition {
    AZGAAR_GOOD_DISPOSITION_IMPLEMENTED = 0,
    AZGAAR_GOOD_DISPOSITION_DEFERRED,
    AZGAAR_GOOD_DISPOSITION_UNSUPPORTED,
    AZGAAR_GOOD_DISPOSITION_PLACEHOLDER,
};

struct AzgaarGood {
    u32  id;
    char name[64];
    char icon[64];
    char color[8];
    char distribution[128];
    char unit[32];
    float value;
    float carriage;
    float tint[3];
    AzgaarGoodAsset asset;
    AzgaarGoodDisposition disposition;
    char dispositionReason[96];
};

struct AzgaarMarket {
    u32  id;
    u32  centerBurgId;
    float color[3];
};

// FMG deal tuples are retained verbatim until the economy phase assigns
// semantic field names to all nine values.
struct AzgaarDeal {
    double values[9];
};

struct AzgaarZone {
    u32         id;
    char        name[64];
    char        type[32];
    std::vector<u32> cells;
};

enum AzgaarIceKind {
    AZGAAR_ICE_UNKNOWN = 0,
    AZGAAR_ICE_ICEBERG,
    AZGAAR_ICE_GLACIER,
};

struct AzgaarIce {
    u32              id;
    u32              cell; // 0xFFFFFFFF when the authored record has no cellId
    float            size;
    AzgaarIceKind    kind;
    char             type[16];
    std::vector<float> pointsPx;
};

struct AzgaarRoutePoint;

struct AzgaarJourneySegment {
    u32              id;
    char             name[96];
    u32              from;
    u32              to;
    char             transport[64];
    float            speed;
    float            distance;
    float            duration;
    std::vector<AzgaarRoutePoint> points;
};

struct AzgaarJourney {
    u32                        id;
    char                       name[128];
    char                       type[32];
    std::vector<AzgaarJourneySegment> segments;
};

struct AzgaarEvent {
    u32         id;
    char        type[32];
    char        name[128];
    char        start[16];
    char        end[16];
    std::vector<u32> attackers;
    std::vector<u32> defenders;
    u32         vassal;
    u32         suzerain;
};

// FMG biome definition (section 3 of the .map).  `color` is the authored
// biome tint in [0,1] RGB, converted from the FMG hex string.  Biome ids index
// this array; 0 is Marine (water).  Used by the Azgaar terrain pass to add
// per-biome colour variation over the default grass texture.
//
// `habitability` / `iconsDensity` / `icons` (workstream B, plans/azgaar-world-
// population.md) drive the props scatter: `icons` lists the species icon names
// to scatter in this biome with per-icon weights (FMG >= 1.16 stores an object;
// older saves repeat names to express weight, e.g. an eightfold "acacia");
// `iconsDensity` is the biome's base icon density (0..~250, scaled by /120).
struct AzgaarBiome {
    u32   id;
    char  name[32];
    float color[3];
    u32   habitability;
    u32   iconsDensity;
    u32   iconCount;
    u32   iconWeight[AZGAAR_BIOME_MAX_ICONS];
    char  icons[AZGAAR_BIOME_MAX_ICONS][AZGAAR_ICON_NAME_LEN];
};

// Result of a zone query at a map position. Name pointers reference the
// retained AzgaarWorld and stay valid until azgaarWorldDestroy(). They are
// "" (empty) when the cell has no such region (e.g. neutral wildlands).
struct AzgaarZoneInfo {
    u32         provinceId;
    u32         stateId;
    const char* provinceName;
    const char* stateName;
};

enum AzgaarRouteGroup {
    AZGAAR_ROUTE_ROAD,
    AZGAAR_ROUTE_TRAIL,
    AZGAAR_ROUTE_SEAROUTE,
};

struct AzgaarRoutePoint {
    float x;
    float y;
    u32   cell;
};

struct AzgaarRoute {
    AzgaarRouteGroup group;
    char             name[64];
    std::vector<AzgaarRoutePoint> points;
    u32                           pointCount;
    float            length;
    u32              feature;
};

// The ribbon includes a shoreline-noise margin beyond the carved channel.
// The grass mask must cover that same extent to avoid blades poking through
// the water surface.
constexpr float AZGAAR_RIVER_RIBBON_WIDTH_SCALE = 1.85f;

enum AzgaarRiverGroup {
    AZGAAR_RIVER_REGULAR = 0,
    AZGAAR_RIVER_FROZEN,
    AZGAAR_RIVER_UNKNOWN,
};

// Azgaar river (workstream C).  Metadata
// comes from section 32 JSON; the centerline polyline comes from the SVG
// paths in section 5, joined by `i == N`.  Widths (`width`, `sourceWidth`)
// are in map pixels; convert to metres with world->metersPerPixel.  `type`
// is "River" or "Fork".  When the section 32 entry for a path id is missing
// the width defaults to 4 m.
struct AzgaarRiver {
    u32   id;
    char  name[48];
    u32   source;
    u32   mouth;
    float discharge;
    // FMG's section-32 `length` is in map pixels (it matches the SVG
    // centerline length, not kilometres).  The width profile uses the
    // actual world-space centerline length instead; kept for reference.
    float lengthPx;
    float widthPx;
    float sourceWidthPx;
    float widthFactor;
    u32   parent;
    u32   basin;
    AzgaarRiverGroup group; // FMG `group`: regular water or frozen water
    // Centerline polyline in map px (x,y pairs) from the SVG `d` attribute.
    std::vector<float> pointsPx;
    u32     pointCount;
};

// River channel carve index (built once after parseRivers).  Segments are in
// world XZ; widths are in metres.  Used by the heightmap source to carve a
// deterministic channel and by the river ribbon builder to derive the water
// surface level.  Immutable after azgaarRiverCarveBuild(), so heightmap
// builder threads can query it without locking.
struct AzgaarRiverCarveSeg {
    float ax, az;
    float bx, bz;
    float widthA, widthB;
    float bedYA, bedYB; // smoothed bed elevation at each centerline endpoint
    // Sea-level bed floor (only when the banks can hold the ribbon above it);
    // A sentinel (< -1e20) means the channel is carved normally and the
    // global water plane fills it (low coastal flats / river mouths).
    float floorYA, floorYB;
    u32   riverId;      // source river id (for confluence overlap blending)
    u32   riverIndex;   // index into AzgaarWorld::rivers
    u32   pointA;       // centerline point indices for water-surface lookup
    u32   pointB;
};

struct AzgaarRiverCarveIndex {
    std::vector<AzgaarRiverCarveSeg> segs;
    std::vector<u32> cellStart;  // size cellsX * cellsZ + 1
    std::vector<u32> cellSegs;   // segment indices per cell
    float minX, minZ;
    float cellSize;
    u32   cellsX, cellsZ;
};

// Named settlement (section 15, workstream D).
// Positions are converted to world space at parse time (azgaarMapToWorld of x,y).
// `flatY` is the natural terrain height at the centre (sampled before any
// plateau is applied) and drives the D8 terrain flattening.
enum AzgaarBurgGroup {
    AZGAAR_BURG_CAPITAL,
    AZGAAR_BURG_CITY,
    AZGAAR_BURG_TOWN,
    AZGAAR_BURG_VILLAGE,
    AZGAAR_BURG_HAMLET,
    AZGAAR_BURG_FORT,
    AZGAAR_BURG_MONASTERY,
    AZGAAR_BURG_CARAVANSERAI,
    AZGAAR_BURG_TRADING_POST,
    AZGAAR_BURG_GROUP_COUNT,
};

#define AZGAAR_SETT_FLAG_WALLS    (1u << 0)
#define AZGAAR_SETT_FLAG_CITADEL  (1u << 1)
#define AZGAAR_SETT_FLAG_PORT     (1u << 2)
#define AZGAAR_SETT_FLAG_PLAZA    (1u << 3)
#define AZGAAR_SETT_FLAG_TEMPLE   (1u << 4)
#define AZGAAR_SETT_FLAG_SHANTY   (1u << 5)

struct AzgaarSettlement {
    u32   id;            // legacy internal index, retained for existing seeds/UI
    u32   sourceId;      // authored FMG burg `i` (zero for placeholder records)
    char  name[48];
    float wx, wz;        // world space (azgaarMapToWorld of x,y)
    float flatY;         // natural height at the centre (for the D8 plateau)
    float radiusM;       // footprint radius in metres
    float populationK;   // population in thousands
    float suitability;   // biome habitability in [0,1], sampled at the burg
    u32   group;        // AzgaarBurgGroup
    u32   flags;        // AZGAAR_SETT_FLAG_* union
    u32   stateId;
    u32   cultureId;
    float stateColor[3]; // from section 14 (state trim/band colour)
};

// Stable logical identities for every FMG marker family (section 35). Raw
// plural/singular spellings are resolved by AzgaarWorld.cpp; unknown types stay
// OTHER and are explicitly reported as unsupported rather than silently dropped.
enum AzgaarMarkerKind {
    AZGAAR_MARKER_OTHER = 0,
    AZGAAR_MARKER_VOLCANO,
    AZGAAR_MARKER_LIGHTHOUSE,
    AZGAAR_MARKER_HOT_SPRING,
    AZGAAR_MARKER_WATER_SOURCE,
    AZGAAR_MARKER_RUINS,
    AZGAAR_MARKER_MINE,
    AZGAAR_MARKER_BRIDGE,
    AZGAAR_MARKER_SACRED_FOREST,
    AZGAAR_MARKER_INN,
    AZGAAR_MARKER_MERCHANT_HOUSE,
    AZGAAR_MARKER_GUILD_HALL,
    AZGAAR_MARKER_LIBRARY,
    AZGAAR_MARKER_CIRCUS,
    AZGAAR_MARKER_FAIR,
    AZGAAR_MARKER_STATUE,
    AZGAAR_MARKER_CAVE,
    AZGAAR_MARKER_BATTLEFIELD,
    AZGAAR_MARKER_BRIGAND,
    AZGAAR_MARKER_CANOE,
    AZGAAR_MARKER_CUSTOMS_HOUSE,
    AZGAAR_MARKER_DANCE,
    AZGAAR_MARKER_DISTURBED_BURIAL,
    AZGAAR_MARKER_DUNGEON,
    AZGAAR_MARKER_ENCOUNTER,
    AZGAAR_MARKER_JOUST,
    AZGAAR_MARKER_HILL_MONSTER,
    AZGAAR_MARKER_LAKE_MONSTER,
    AZGAAR_MARKER_MIGRATION,
    AZGAAR_MARKER_MIRAGE,
    AZGAAR_MARKER_NECROPOLIS,
    AZGAAR_MARKER_PIRATE,
    AZGAAR_MARKER_PORTAL,
    AZGAAR_MARKER_RIFT,
    AZGAAR_MARKER_SEA_MONSTER,
    AZGAAR_MARKER_PARTY,
    AZGAAR_MARKER_KIND_COUNT,
};

enum AzgaarMarkerDisposition {
    AZGAAR_MARKER_DISPOSITION_IMPLEMENTED = 0,
    AZGAAR_MARKER_DISPOSITION_DEFERRED,
    AZGAAR_MARKER_DISPOSITION_UNSUPPORTED,
    AZGAAR_MARKER_DISPOSITION_PLACEHOLDER,
};

struct AzgaarMarker {
    AzgaarMarkerKind kind;
    u32   id;       // 1-based marker index in section 35
    float x, y;     // map px (FMG marker position)
    float wx, wz;   // world space (azgaarMapToWorld of x,y)
    u32   cell;     // pack cell (informational)
    float size;     // FMG size scalar ~0.2..1.0 (defaults to 1)
    AzgaarMarkerDisposition disposition;
    std::string type;  // authored raw type, including plural/singular spelling
    std::string name;
    std::string note;
};

struct AzgaarWorld {
    utils::String jsonData;
    std::vector<AzgaarCell>   cells;
    AzgaarCellGrid            cellGrid;
    std::vector<float>        heightGrid;
    u32    heightGridWidth;
    u32    heightGridHeight;
    // Smoothed biome-colour grid: RGB u8 triplets at the same dimensions as
    // heightGrid.  Baked from each texel's nearest-cell biome colour, then
    // low-passed (masked land/water) so biome transitions blend over roughly
    // one FMG cell spacing instead of switching at the pixel-hard Voronoi
    // border.  Sampled bilinearly by azgaarWorldSampleBiomeColorSmooth.
    std::vector<u8> biomeColorGrid;
    u32 biomeColorGridWidth;
    u32 biomeColorGridHeight;
    // Climate grids (workstream A).
    // Rasterized from the per-cell temp/prec/coast scalars at the same
    // dimensions as heightGrid, then Gaussian-blurred like it (biomeGrid is
    // a nearest-cell id field and is NOT blurred; desertGrid is the blurred
    // Hot/Cold-desert mask that eases the grass->sand transition).  Sampled
    // by azgaarWorldSampleClimate and baked into the terrain pass' `climate`
    // texture.  `climateGridWidth == heightGridWidth` when hasClimate.
    std::vector<float> tempGrid;    // degrees C
    std::vector<float> precGrid;    // 0..100
    std::vector<float> coastGrid;   // cell units, + land / - water (see AzgaarCell.coast)
    std::vector<u8>    biomeGrid;   // biome id per texel
    std::vector<float> desertGrid;  // 0..1 blurred Hot/Cold-desert biome mask
    u32    climateGridWidth;
    u32    climateGridHeight;
    // Peak land elevation in metres (azgaarHeightToMeters of the tallest
    // texel); drives the terrain pass' altitude rock band and the terrain
    // bounds' maxY.
    float maxLandHeightM;
    // Wind directions (degrees) from the settings JSON `winds[6]`
    // (section 1, field 19).  0 = not authored.
    float winds[6];
    char   mapName[128];
    char   version[32];
    char   seed[64];
    u64    mapId;
    double widthPx;
    double heightPx;
    double distanceScale;
    char   distanceUnit[16];
    double metersPerPixel;
    char   heightUnit[16];
    double heightExponent;
    // Cached powf(coast baseline, heightExponent), initialized after parsing
    // the height settings and shared by all natural-height samples.
    float heightCoastBaseMeters;
    u32    cellCount;
    std::vector<AzgaarSettlement> settlements; // section 15 (workstream D)
    u32    settlementCount;
    u32    routeCount;
    std::vector<AzgaarRoute> routes;
    std::vector<AzgaarRiver> rivers;
    // All section-32 metadata, including records without an SVG centerline.
    // Keep this separate so metadata-only frozen rivers are not dropped or
    // accidentally rendered as empty geometry.
    std::vector<AzgaarRiver> riverMetadata;
    u32    riverCount;
    AzgaarRiverCarveIndex riverCarve;
    std::vector<AzgaarMarker> markers; // section 35 (workstream E)
    u32    markerCount;

    // Political zone data parsed from pack.cells / pack.states / pack.provinces.
    std::vector<AzgaarPackCell>    packCells;
    u32                packCellCount;
    AzgaarCellGrid     packCellGrid;
    bool               populationDataEnabled;
    bool               packDataValid;
    std::vector<AzgaarRouteLink> routeLinks;
    std::vector<AzgaarGood>      goods;
    std::vector<AzgaarMarket>    markets;
    std::vector<AzgaarDeal>      deals;
    std::vector<AzgaarZone>      zones;
    std::vector<AzgaarIce>       ice;
    std::vector<AzgaarJourney>   journeys;
    std::vector<AzgaarEvent>     events;
    std::vector<AzgaarNamedRegion> cultures;
    std::vector<AzgaarNamedRegion> religions;
    std::vector<AzgaarNamedRegion> states;
    u32                stateCount;
    std::vector<AzgaarNamedRegion> provinces;
    u32                provinceCount;
    // FMG biome table (section 3) + per-grid-cell biome id.  The biome id is
    // recomputed from each grid cell's height/temperature/moisture using FMG's
    // biome matrix (biome is only stored per *pack* cell in the .map, which we
    // do not reconstruct, but the grid inputs yield the same classification).
    std::vector<AzgaarBiome> biomes;
    u32          biomeCount;
};

// Look up a biome's authored colour.  Returns a neutral grey for unknown ids
// (e.g. when the biome table failed to parse).  Safe to call before the world
// is fully loaded (returns grey).
void azgaarWorldBiomeColor(const AzgaarWorld* world, u32 biomeId, float outColor[3]);

// Authored biome habitability as a bounded [0,1] multiplier.  Unknown biomes
// are neutral so older/malformed maps retain their previous placement density.
float azgaarWorldBiomeHabitability(const AzgaarWorld* world, u32 biomeId);

// Rural site density is sites/m² per unit of authored population × habitability.
// The cap bounds dense cells before the per-owner-tile site budget is applied.
constexpr float AZGAAR_RURAL_SITE_DENSITY_BASE = 0.0000004f;
constexpr float AZGAAR_RURAL_SITE_DENSITY_CAP  = 0.000005f;

float azgaarWorldRuralDensity(const AzgaarWorld* world, u32 packCellIndex);
// New content uses the authored FMG seed and map ID, not the map name.  The
// map-name fallback is only for old files with neither value. The rural name is
// retained for compatibility; Phase 4 economic content uses the same seed.
u32 azgaarWorldContentSeed(const AzgaarWorld* world);
u32 azgaarWorldRuralSeed(const AzgaarWorld* world);

const AzgaarGood* azgaarWorldGoodById(const AzgaarWorld* world, u32 id);

void azgaarMapToWorld(const AzgaarWorld* world, float mapX, float mapY, float* outWx, float* outWz);

// FMG .map height convention: per-cell height is a Uint8 in [0,100].
// Heights 0..19 are water (rendered at sea level = 0 m); 20 is the coastline
// baseline.  These are properties of the FMG data format, not of any one map,
// so they live here as the single source of truth shared by the height->metres
// mapping and the debug colour ramp.
#define AZGAAR_SEA_LEVEL_HEIGHT   20.0f
#define AZGAAR_HEIGHT_OFFSET      18.0f   // FMG formula base: (h - 18)^exp
#define AZGAAR_MAX_HEIGHT        100.0f

// Maximum seabed depth in metres.  Water cells (h < SEA_LEVEL) map to a
// negative world-Y seabed that shelves from 0 m at the coast (h=20) down to
// -AZGAAR_OCEAN_DEPTH_METERS offshore (h=0).
#define AZGAAR_OCEAN_DEPTH_METERS 60.0f

// Land-side coastline blend: cells with h in [20, 25] ramp smoothly from
// sea level (0 m) to full land height, eliminating instant cliffs where
// land cells first emerge from the water.
#define AZGAAR_WATER_BLEND_HIGH 25.0f

// FMG .map coast-distance conventions (section 10, `grid.cells.t`):
// +1 = land coast cell, -1..-10 = water cells by distance from the shore,
// 0 = interior land OR deep water (disambiguated by the cell height).
// These fill values complete the rasterized coast field into a coarse
// signed distance: at least one cell inland, and beyond the shallow band
// offshore.  Properties of the FMG data format, like the constants above.
#define AZGAAR_COAST_INTERIOR_LAND 2.0f
#define AZGAAR_COAST_DEEP_WATER   -11.0f

// FMG biome ids (section 3 order) used by the scatter/terrain code.
#define AZGAAR_BIOME_HOT_DESERT  1u
#define AZGAAR_BIOME_COLD_DESERT 2u

// Biome id returned by azgaarWorldSampleClimate when nothing is known
// (no cells / no climate grids).  Distinct from every real FMG biome id
// (0..12).
#define AZGAAR_BIOME_NONE 13u

// World-space Y of the sea level.  With the default height offset/scale
// this is 0 m.
float azgaarSeaLevelMeters(const AzgaarWorld* world);

float azgaarHeightToMeters(const AzgaarWorld* world, float h);

// Width of a river at fraction `frac` along its length (0 = source,
// 1 = mouth), in metres, clamped to the ribbon's [2, 40] m band.
float azgaarRiverWidthMeters(const AzgaarWorld* world, const AzgaarRiver* river,
                             float frac);

// Minimum carve width in metres.  The terrain lattice is ~4 m per cell and
// azgaarRiverBankProfile spreads the bank falloff over >= 8 m, so even the
// smallest channel resolves smoothly; the ribbon extends past the carve so
// the terrain occludes its edge.
#define AZGAAR_RIVER_MIN_CARVE_WIDTH_M 12.0f
// Shared by the smoothed carve centerline and the water ribbon builder.
#define AZGAAR_RIVER_SPACING_M 4.0f
// The ribbon water surface stays this far below the lower uncarved bank.
#define AZGAAR_RIVER_BANK_FREEBOARD_M 0.35f
// Dry-land river beds are floored this far above sea level so the global
// ocean/lake water plane does not flood the carved channel.
#define AZGAAR_RIVER_SEA_BED_FLOOR_M 0.25f
// Minimum water depth that must fit between the bed floor and the lower bank
// for the ribbon to render; below that the channel is carved normally and the
// global water plane fills it (river mouth / low coastal flat).
#define AZGAAR_RIVER_MIN_RIBBON_DEPTH_M 0.15f

// Width of the carved channel at fraction `frac`: the river's ribbon width
// clamped up to AZGAAR_RIVER_MIN_CARVE_WIDTH_M.
float azgaarRiverCarveWidthMeters(const AzgaarWorld* world, const AzgaarRiver* river,
                                  float frac);
void azgaarRiverBankProfile(float w, float bankNoise,
                            float* outHw, float* outDep, float* outInner);

// Build the immutable river segment index and smoothed centerline bed
// elevations used for channel carving and water level queries.  Called once
// from azgaarHeightmapSourceInit after the world load.
void azgaarRiverCarveBuild(AzgaarWorld* world,
                           float (*naturalHeightAt)(void* userData, float wx, float wz),
                           void* userData);

// Depth (metres) to subtract from the terrain at world (wx, wz) to carve the
// river channel.  Pure function of the world's river data; returns 0 outside
// every river footprint.
float azgaarRiverCarveDepth(const AzgaarWorld* world, float wx, float wz);

// Carve the terrain toward a precomputed, flow-smoothed level river bed.
// No extra natural-height queries at sample time. Returns the final height
// at (wx, wz), or naturalY when no carve is available.
float azgaarRiverCarveHeight(const AzgaarWorld* world, float wx, float wz,
                             float naturalY);

// World-anchored bank-width modulation shared by terrain carving and the
// water ribbon (the value is interpolated to the river fragment shader).
float azgaarRiverBankNoiseAt(float wx, float wz);

float azgaarWorldSampleHeightNearest(const AzgaarWorld* world, float xPx, float yPx);
float azgaarWorldSampleHeightCell(const AzgaarWorld* world, float xPx, float yPx, u32* outCellIndex);
float azgaarWorldSampleHeightSmooth(const AzgaarWorld* world, float xPx, float yPx);

// Smoothed biome colour (RGB in [0,1]) at a map-space position: bilinear over
// the pre-blurred biomeColourGrid, so neighbouring biomes fade into each
// other instead of meeting at a hard Voronoi edge.  Falls back to the flat
// nearest-cell biome colour (azgaarWorldBiomeColor) when the grid is
// unavailable, and to neutral grey when there are no cells at all.
void azgaarWorldSampleBiomeColorSmooth(const AzgaarWorld* world,
                                       float xPx,
                                       float yPx,
                                       float outColor[3]);

// Climate sample at a map-space position (world-population plan, workstream
// A).  Fields come from the pre-blurred climate grids via bilinear
// interpolation (nearest for the biome id).  When the grids are unavailable
// the per-cell scalars are used as a flat fallback; with no cells at all the
// sample is neutral (biome 13 = none).
struct AzgaarClimateSample {
    float temperature;   // degrees C
    float precipitation; // 0..100
    float coastCells;    // + land side / - water side, cell units (0 = n/a)
    u32   biome;         // biome id (13 = none/water fallback)
};

void azgaarWorldSampleClimate(const AzgaarWorld* world,
                              float xPx,
                              float yPx,
                              AzgaarClimateSample* out);

// Pack the climate grids into an RGBA8 UNORM texture for the terrain pass:
//   R = temperature + 64 (deg C, filter-safe biased encode)
//   G = precipitation (0..255 clamped)
//   B = coast distance + 11 (cell units)
//   A = biome id
// The bias keeps every channel monotonic across its sign change so bilinear
// filtering cannot ring (a raw two's-complement Int8 byte would wrap 255<->1
// at 0).  Returns an empty vector when the climate grids are unavailable.
std::vector<u8> azgaarWorldPackClimateTexture(const AzgaarWorld* world, u32* outWidth, u32* outHeight);

// Pack biomeColorGrid (RGB u8) + the blurred desert mask into an RGBA8 buffer
// for GPU upload: RGB = smoothed biome tint, A = blurred Hot/Cold-desert mask
// (0..255, sampled bilinearly by the terrain shader).  Empty vector when the
// grid is absent.
std::vector<u8> azgaarWorldPackBiomeColorTexture(const AzgaarWorld* world, u32* outWidth, u32* outHeight);

// Pack a world-space mask at the climate-grid resolution (RGBA8): R = sea /
// coastal shallows (foam allowed), G = authored glacier coverage, and B/A
// retain the sea value.  Sea is 255 and inland water (lakes, no foam) is 0,
// derived from the distance to FMG ocean cells (section 9 feature id 1) with
// a ~0.5..1.0 km transition.  Glaciers are rasterized from section 39.
// Returns an empty vector when the world has no cells / climate grids.
std::vector<u8> azgaarWorldPackSeaMaskTexture(const AzgaarWorld* world, u32* outWidth, u32* outHeight);

// Samples the political zone (province + state) at a map-space position by
// finding the nearest pack cell. out->provinceName / out->stateName point into
// the retained world and are valid until azgaarWorldDestroy().
// outPackCellIndex (may be nullptr) receives the index of the nearest pack cell.
void azgaarWorldSampleZone(const AzgaarWorld* world,
                           float xPx,
                           float yPx,
                           AzgaarZoneInfo* out,
                           u32* outPackCellIndex);

u32 azgaarWorldFindPackCell(const AzgaarWorld* world, float xPx, float yPx);
const AzgaarPackCell* azgaarWorldPackCellAt(const AzgaarWorld* world, u32 index);

bool azgaarWorldLoad(AzgaarWorld* world, const char* path);
void azgaarWorldDestroy(AzgaarWorld* world);
}  // namespace game
