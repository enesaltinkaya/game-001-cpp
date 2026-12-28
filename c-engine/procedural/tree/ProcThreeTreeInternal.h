#pragma once

/*
 * Internal types shared by the ProcThreeTree generator files.  Not part of the
 * public ProcThreeTree.h API.
 */

#include "procedural/tree/ProcThreeTree.h"
#include "procedural/tree/ProcThreeTreeMath.h"
#include "procedural/tree/ProcThreeTreeNoise.h"
#include "procedural/tree/ProcThreeTreeRandom.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

namespace engine::proctree::detail {

// JS Uint8ClampedArray store: NaN→0, clamp [0,255], round half to even.
inline uint8_t clamp8(double v) {
    if (!(v > 0.0)) return 0;
    if (v >= 255.0) return 255;
    return static_cast<uint8_t>(std::nearbyint(v));
}

inline float f32(double v) { return static_cast<float>(v); }

struct MapBuffers {
    uint32_t n = 0;
    std::vector<float> height;   // n*n Float32Array
    std::vector<uint8_t> albedo; // n*n*4 Uint8ClampedArray
    std::vector<uint8_t> normal; // n*n*4 Uint8ClampedArray
    std::vector<uint8_t> orm;    // n*n*4 Uint8ClampedArray
};

// ── rocks/field.js ────────────────────────────────────────────────────────────

struct StoneSample {
    double x = 0.0, y = 0.0, z = 0.0;
    double warp = 0.0, band = 0.0, bed = 0.0;
    double cut = 0.0, crack = 0.0, lip = 0.0, pit = 0.0;
    double macro = 0.0, radius = 0.0;
    double dish = 0.0, ripple = 0.0;
};

class StoneField {
public:
    StoneField(const Recipe& p, uint32_t seed);

    void sample(const math::Vec3& d, StoneSample& s) const;
    double noise(double x, double y, double z, double f) const;
    double lattice(double x, double y, double z) const;

private:
    std::vector<float> data_;
    bool column_ = false;
    bool glass_ = false;
    bool slab_ = false;
    double round_ = 0.0;
    double fracture_ = 0.0;
    double lean_ = 0.0;
    double tilt_ = 0.0;
    double nx_ = 0.0;
    double nz_ = 0.0;
    double split_ = 0.0;
    double secondary_ = 0.0;
    double weather_ = 0.0;
    double patternSchist_ = 0.0;
    double patternFolds_ = 0.0;
    double patternSlate_ = 0.0;
    double layers_ = 0.0;
    double pores_ = 0.0;
    struct Plane { double x, y, z; };
    Plane planes_[12] = {};
    int planeCount_ = 0;
    struct Scar { double px, py, pz, size, ax, ay, az; };
    Scar scars_[17] = {};
    int scarCount_ = 0;
};

// ── rocks/minerals/surface.js ────────────────────────────────────────────────

struct MoundOut {
    double height = 0.0, crease = 0.0, id = 0.0, q = 0.0;
    double x = 0.0, y = 0.0, z = 0.0;
};

struct Outline {
    struct Wave {
        double k, f, phase;
    };
    Wave waves[5] = {};
    double operator()(double a) const {
        double r = 1.0;
        for (const Wave& w : waves) r += w.k * std::sin(w.f * a + w.phase);
        return r;
    }
};
Outline makeOutline(uint32_t seed, double amount = 1.0);

struct MoundField {
    struct Knob {
        double a, b, c, size, id;
    };
    std::vector<Knob> knobs;
    double high = 0.0;
    double operator()(double x, double y, double z, MoundOut& out) const;
};
MoundField moundField(uint32_t seed, int count, double low, double high);

struct NuggetField {
    const StoneField* field = nullptr;
    double operator()(double x, double y, double z, MoundOut& out) const;
};

// ── maps.js / rocks/material.js ───────────────────────────────────────────────

constexpr double kStoneInset = 0.044;
void stoneProject(int face, double u, double v, math::Vec3& out);

void paintStone(const Recipe& p, uint32_t seed, const double tint[3], MapBuffers& out);

void generateRockMaps(const Recipe& p, uint32_t seed, Variant& out);

// ── rocks/geometry.js ─────────────────────────────────────────────────────────

void generateRock(const Recipe& p, uint32_t seed, std::span<const double> lodFactors, Variant& out);

// ── rocks/minerals/{crystal,geometry,material}.js ─────────────────────────────

void generateMineral(const Recipe& p,
                     const MineralLook& look,
                     uint32_t seed,
                     std::span<const double> lodFactors,
                     Variant& out);

void generateMineralMaps(const Recipe& p,
                         const MineralLook& look,
                         uint32_t seed,
                         Variant& out);

// ── plants/cards.js + lod.js planes branch ────────────────────────────────────

void generateCard(const Recipe& p,
                  const Profile& profile,
                  uint32_t seed,
                  std::span<const double> lodFactors,
                  Variant& out);

double wildPlanCutoutReach(const char* species);

bool generateCardMaps(const Recipe& p,
                      const Profile& profile,
                      uint32_t seed,
                      Variant& out);

// ── nature/geometry.js + nature/texture.js ───────────────────────────────────

bool generateNature(const Recipe& p,
                    const Profile& profile,
                    uint32_t seed,
                    std::span<const double> lodFactors,
                    Variant& out);

// ── lod.js grids()/writer() ──────────────────────────────────────────────────

// Grid metadata flags (leaf-wind.js): bits 0–13 tessellation/topology.
constexpr uint32_t kFlutterGrid = 1u << 14;
constexpr uint32_t kWispGrid = 1u << 15;

struct LodGrid {
    uint32_t rows = 0;
    uint32_t cols = 0;
    uint32_t flags = 0;
};

// Source geometry sampled by the LOD writer (position/normal/uv, optional
// source index for the organ bloom flip test).
struct GridSource {
    const float* position = nullptr;  // 3 floats per vertex
    const float* normal = nullptr;    // 3 floats per vertex
    const float* uv = nullptr;        // 2 floats per vertex
    const uint32_t* index = nullptr;  // source triangle indices
    uint32_t vertexCount = 0;
    uint32_t indexCount = 0;
    bool coniferShoots = false;
    const float* color = nullptr;  // optional 3 floats per vertex
};

struct BloomInfo {
    bool flip = false;
    double level = 0.0;
};

struct GridSpec {
    uint32_t start = 0;
    uint32_t rows = 0;
    uint32_t cols = 0;
    uint32_t h = 0;
    uint32_t w = 0;
    double scale = 1.0;
    const math::Vec3* support = nullptr;
    const math::Vec3* translation = nullptr;
    uint32_t cap = 0;
    const uint32_t* stations = nullptr;
    int64_t tipFace = -1;
    const BloomInfo* bloom = nullptr;
};

struct LodCounts {
    uint32_t barkVertices = 0;
    uint32_t barkTriangles = 0;
    uint32_t leafVertices = 0;
    uint32_t leafTriangles = 0;
    uint32_t leaves = 0;
};

// lod.js writer(): copies retained grid vertices into Mesh buffers.
class GridWriter {
public:
    GridWriter(const GridSource& source,
               uint32_t vertices,
               uint32_t triangles,
               Mesh& out,
               bool stone = false);

    void write(const GridSpec& spec);
    bool full() const { return vertex_ == vertices_; }

private:
    GridSource source_;
    bool stone_ = false;
    uint32_t vertices_ = 0;
    Mesh* out_ = nullptr;
    uint32_t vertex_ = 0;
    uint32_t cursor_ = 0;
};

// lod.js grids() input: wood/crown geometry metadata.
struct FruitMount {
    int32_t branch = 0;
    double t = 0.0;
    bool keep = false;
    uint32_t start = 0;
    uint32_t gridStart = 0;
};

struct LodModel {
    // Wood geometry (tree.children[0]).
    GridSource wood;
    const std::vector<LodGrid>* woodGrids = nullptr;
    const std::vector<float>* woodRigLinks = nullptr;  // 3 per grid: parent, t, extra
    const std::vector<uint8_t>* tipCaps = nullptr;       // 1 per grid
    const std::vector<uint32_t>* tipSources = nullptr;   // vertex indices
    const std::vector<std::vector<uint32_t>>* rootBuds = nullptr;
    bool rootSite = false;
    bool rootFocus = false;
    bool surfaceRoots = false;
    bool branchSketch = false;
    bool branchSketchTrunk = false;
    const std::vector<uint8_t>* strokes = nullptr;  // 1 per grid
    bool rock = false;
    bool polylepis = false;

    // Crown geometry (tree.children[1]).
    GridSource crown;
    const std::vector<LodGrid>* crownGrids = nullptr;
    const std::vector<float>* crownRigLinks = nullptr;  // 2 per blade: parent, t
    const float* leafFrames = nullptr;                    // stride 11, kind at +10
    bool coniferShoots = false;
    bool anchorShoots = false;
    uint32_t bladeStride = 0;  // 0 → crown.vertexCount / leaves
    uint32_t bladeCols = 0;    // 0 → derived from stride
    bool pairedLeaflets = false;
    const char* branchCards = nullptr;  // "single" / "crossed"
    bool shrub = false;
    bool rosettes = false;
    bool keepBlades = false;
    uint32_t fruitClusters = 0;
    bool planes = false;
    uint32_t planeCards = 0;
    bool patchMesh = false;
    bool nature = false;
    uint32_t leaves = 0;
    /* tree-fruit.js growFruit(): seasonal clusters (site mounts + extra leaf
       grids) appended after the blades. */
    const std::vector<LodGrid>* clusterGrids = nullptr;
    const std::vector<FruitMount>* clusterMounts = nullptr;
};

LodCounts planGrids(const LodModel& model, double factor);
void emitGrids(const LodModel& model, double factor, GridWriter& bark, GridWriter& leaf);

// ── grow.js: tree / shrub skeleton and foliage ───────────────────────────────

/* grow.js Batch: resizable vertex/index buffers written as float arrays. */
struct Batch {
    std::vector<float> pos, nor, tint, uv;
    std::vector<uint32_t> idx;
    uint32_t count = 0;
    uint32_t triangles = 0;

    void vertex(const math::Vec3& p, const math::Vec3& n, double u, double v, const math::Color& c);
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d);
    void tri(uint32_t a, uint32_t b, uint32_t c);
};

/* ── plants/tree-fruit.js fruit generation ────────────────────────────────── */

struct FruitSpec {
    const char* form = nullptr;    // knobbly, spiny, round, axil, ...
    const char* site = nullptr;    // trunk, bough, tip, twig
    const char* colour = nullptr;
    const char* second = nullptr;
    double count = 0.0;
    double size = 0.0;
    double group = 0.0;
    double presetHeight = 0.0;
};

struct FruitTip {
    math::Vec3 base;
    int32_t branch = 0;
};

struct FruitLimb {
    int32_t branch = 0;
    uint32_t start = 0, sides = 0, segments = 0;
    std::vector<math::Vec3> path;
};

struct FruitClusters {
    bool present = false;
    uint32_t first = 0;
    std::vector<LodGrid> grids;
    std::vector<FruitMount> mounts;
};
/* tree-fruit.js treeFruit(): the fruit spec for this recipe, or nullptr. */
bool treeFruitSpec(const Recipe& p, FruitSpec& out);
/* tree-fruit.js fruitPatch(): non-tree-mesh recipes reserve the leaf patch. */
bool fruitPatch(const Recipe& p, const Profile& profile);
/* Fill the flower fields the catalog profile dump omits from flowerExtra. */
void fillFlowerExtra(const char* species, FlowerSpec& spec);
/* tree-flower-geometry.js flowerSpan(): measure the blossom sketch in leaf units. */
struct FlowerMeasure {
    double unit = 1.0;
    double high = 0.0;
    double width = 0.0;
};
FlowerMeasure measureFlower(const Recipe& p, const Profile& profile);
/* Debug helper: one tile of the full flower sketch. */
void debugFlowerSketch(const Recipe& p, const Profile& profile, int tile,
                       std::vector<double>& pos, std::vector<uint32_t>& idx,
                       std::vector<double>& tint);
/* tree-fruit.js growFruit(): append the fruit solids to the foliage batch. */
void growFruit(Batch& batch,
               const Recipe& p,
               const Profile& profile,
               uint32_t seed,
               const FruitSpec& spec,
               const std::vector<FruitTip>& tips,
               const std::vector<FruitLimb>& limbs,
               const Batch& wood,
               FruitClusters& out);
/* tree-fruit.js paintFruitPatch(): reserve the white/pale fruit panel. */
void paintFruitPatch(MapBuffers& out);

/* trunk-base.js / junction.js: the trunk chart and its skirt. */
struct Trunk {
    std::vector<math::Vec3> path;
    std::vector<math::Vec3> axisPoints;
    uint32_t sides = 0;
    Batch* wood = nullptr;
    double loops = 0.0;
    double tileHeight = 0.0;
    double plank = 0.0;
    double reach = 1.0;
    double extent = 0.0;
    uint32_t axisPointsTag = 0;
    struct Skirt {
        std::vector<float> chart;
        double loops = 0.0;
        uint32_t rows = 0;
        bool valid = false;
    } skirt;
};

struct ShootTier {
    double t = 0.0;
    double angle = 0.0;
};

/* shoot-layout.js shootLayout(): one shoot's axes and placement. */
struct ShootLayout {
    const Recipe* p = nullptr;
    const Profile* profile = nullptr;
    math::Vec3* dir = nullptr;
    math::Vec3* side = nullptr;
    JsRandom* j = nullptr;
    bool pine = false;
    double length = 0.0;
    double weep = 0.0;
    bool burst = false;
    math::Vec3 flank, normal, tangent;
    const std::vector<math::Vec3>* line = nullptr;
    math::Vec3 chord;
    double phase = 0.0;
    double size = 0.0;

    void start(const std::vector<math::Vec3>& path, const math::Vec3& direction, double roll);
    double place(int k, int i, double t);
    double burstAt(int k, int i, double t);
    double jv() const { return (*j)() * 2.0 - 1.0; }
};

void branchTiers(const Recipe& p, uint32_t seed, std::vector<ShootTier>& tiers);
double shootLength(const Recipe& p, double scale);
void shootLayoutInit(ShootLayout& out,
                     const Recipe& p,
                     const Profile& profile,
                     math::Vec3& dir,
                     math::Vec3& side,
                     JsRandom& j);

/* trunk-base.js */
void skirtTrunk(Trunk& trunk,
                double radius,
                double tile,
                double height,
                std::vector<float>& joints,
                bool soft);
void spikeTrunk(const Recipe& p,
                Trunk& trunk,
                std::vector<LodGrid>& grids,
                std::vector<float>& links,
                uint32_t seed);

/* junction.js */
struct Junction {
    Trunk* parent = nullptr;
    const std::vector<math::Vec3>* points = nullptr;
    int k = 0;
    math::Vec3 d;
    double focus[7] = {};
    int extra = 5;
    double row = 0.0;
    double angle = 0.0, rise = 0.0, r = 0.0, centre = 0.0, pitch = 0.0;
    math::Vec3 tangent, out, across;
    int sides = 0;
    double pathLength = 0.0;

    void footprint(const math::Vec3& offset, double& rowOut, double& colOut) const;
    void project(const math::Vec3& point, const math::Vec3& surfacePoint, double& u, double& v) const;
};

bool junction(const Trunk& parent,
              double t,
              const std::vector<math::Vec3>& points,
              double radius,
              Junction& out);
void fitJunction(const Junction& join,
                 uint32_t start,
                 uint32_t sides,
                 const std::vector<math::Vec3>& points,
                 double tileHeight,
                 std::vector<float>& joints);

/* junction.js surface(): sample the trunk mesh at a fractional row/column. */
struct SurfaceSample {
    math::Vec3 pos, normal, tint;
    double u = 0.0, v = 0.0;
};
void surface(const Trunk& trunk, double row, double col, bool uvOnly, SurfaceSample& out);

/* trunk-base.js fin helpers */
constexpr int kFins = 7;
void finAt(double a, double t, double phase, double& wave, double& reach);
double finColumn(double a, double t);
double finAngle(double angle, double t);

/* bark-patterns.js barkField(): the bark relief/sculpt field sampled by the
   trunk geometry and paintBark(). */
struct BarkSample {
    double x = 0.0, y = 0.0;
    double edge = 1.0, face = 0.0;
    double drift = 0.0, grain = 0.0, chip = 0.0, grit = 0.0;
    double wound = 0.0, core = 0.0, rings = 0.0, collar = 0.0;
    double scar = 0.0, groove = 0.0, relief = 0.0;
    double stain = 0.0, fleck = 0.0, ink = 0.0, peelRoughness = 0.0;
    double tint[3] = {1.0, 1.0, 1.0};
    bool hasTint = false;
    bool hasStain = false;
};

struct BarkField {
    std::function<BarkSample(double, double)> sample;
    BarkSample operator()(double u, double v) const { return sample(u, v); }
    explicit operator bool() const { return static_cast<bool>(sample); }
};

BarkField makeBarkField(const Recipe& p, NoiseSource& noise, uint32_t seed);
/* bark.js barkSettings()/relatedBark(): species bark remaps. */
Recipe barkSettings(const Recipe& input);

/* bark.js paintBark(): paints the wood albedo/height/ORM buffers. */
void paintBark(const Recipe& p,
               NoiseSource& noise,
               uint32_t seed,
               const double tint[3],
               MapBuffers& out);

/* conifer.js: branchlet/pine/spruce shoot plans used by paintConifer(). */
struct ConiferStem {
    uint32_t a = 0;
    uint32_t b = 0;
    double radius = 0.0;
    bool green = false;
};

struct ConiferNeedle {
    uint32_t a = 0;
    uint32_t b = 0;
    uint32_t mid = 0;
    bool hasMid = false;
    double light = 0.0;
    double radius = 0.0;
    bool flat = false;
};

struct ConiferBud {
    uint32_t b = 0;
    math::Vec3 dir;
    double radius = 0.0;
};

struct ConiferShoot {
    std::vector<math::Vec3> points;
    std::vector<ConiferStem> stems;
    std::vector<ConiferNeedle> needles;
    std::vector<ConiferBud> buds;
    double length = 0.0;
    double span = 0.0;
    double needleScale = 1.0;
    double triangles = 0.0;

    uint32_t add(const math::Vec3& v) {
        points.push_back(v);
        return static_cast<uint32_t>(points.size() - 1u);
    }
    math::Vec3& at(uint32_t i) { return points[i]; }
    const math::Vec3& at(uint32_t i) const { return points[i]; }
};

ConiferShoot coniferShoot(const Recipe& p,
                          const Profile& profile,
                          uint32_t seed,
                          int tile);

void paintConifer(const Recipe& p,
                  const Profile& profile,
                  uint32_t seed,
                  const double tint[3],
                  const double tip[3],
                  MapBuffers& out,
                  uint32_t tiles);

/* foliage.js paintLeaves() and the shared leaf atlas painters. */
void paintLeaves(const Recipe& p,
                 const Profile& profile,
                 NoiseSource& noise,
                 uint32_t seed,
                 const double tint[3],
                 MapBuffers& out);

void paintShrubBlooms(const Recipe& p,
                      const Profile& profile,
                      uint32_t seed,
                      MapBuffers& out);

void paintFlowers(const Recipe& p,
                  const Profile& profile,
                  uint32_t seed,
                  MapBuffers& out);

/* maps.js generateMaps() for tree/shrub recipes. */
void generateTreeMaps(const Recipe& p,
                      const Profile& profile,
                      uint32_t seed,
                      Variant& out);

/* grow.js entry point */
void generateTree(const Recipe& p,
                  const Profile& profile,
                  uint32_t seed,
                  std::span<const double> lodFactors,
                  Variant& out);

/* Generated catalog tables (ProcThreeTreeCatalog.cpp): one recipe and one
   resolved profile per upstream asset, '|'-separated positional columns, one
   asset per line, split into string-literal chunks (whole lines).
   ProcThreeTreeRecipe.cpp decodes them. */
/* Generated plant data tables (ProcThreeTreeMeadowData.cpp): meadow habits and
   grass presets, seed heads, leafy shoots and tussock tweaks.  One record per
   line, table|name|numbers|strings with k=v pairs separated by ';'.
   ProcThreeTreePlantTable.cpp decodes them. */
struct PlantRecord {
    const char* table = nullptr;
    const char* name = nullptr;
    std::vector<std::pair<const char*, double>> numbers;
    std::vector<std::pair<const char*, const char*>> strings;

    double num(const char* key, double fallback = 0.0) const;
    Opt opt(const char* key) const;
    const char* str(const char* key) const;
    bool has(const char* key) const;
};

const PlantRecord* plantRecordFind(const char* table, const char* name);
extern const char* const kProfileTableChunks[];
extern const unsigned kProfileTableChunkCount;
extern const char* const kPlantTableChunks[];
extern const unsigned kPlantTableChunkCount;
extern const char* const kShrubTableChunks[];
extern const unsigned kShrubTableChunkCount;
extern const char* const kFruitTableChunks[];
extern const unsigned kFruitTableChunkCount;
extern const char* const kFlowerTableChunks[];
extern const unsigned kFlowerTableChunkCount;
extern const char* const kBranchletTableChunks[];
extern const unsigned kBranchletTableChunkCount;
extern const char* const kFrondTableChunks[];
extern const unsigned kFrondTableChunkCount;
extern const char* const kCrownTableChunks[];
extern const unsigned kCrownTableChunkCount;
extern const char* const kCountryTableChunks[];
extern const unsigned kCountryTableChunkCount;

extern const char* const kCatalogRecipeChunks[];
extern const unsigned kCatalogRecipeChunkCount;
extern const char* const kCatalogProfileChunks[];
extern const unsigned kCatalogProfileChunkCount;
extern const char* const kWildPlanChunks[];
extern const unsigned kWildPlanChunkCount;

}  // namespace engine::proctree::detail
