#pragma once

/*
 * ProcThreeTree — procedural tree, shrub, flower and rock generator
 * ---------------------------------------------------------------
 * C++ port of the generation logic of "ProcThreeTree"
 * (https://github.com/SamG-Coder/ProcThreeTree, MIT license, (c) 2026
 * SamG-Coder).  Recipes/profiles are dumped from upstream v2.27.0 into the
 * generated catalog table (ProcThreeTreeCatalog.cpp, one record per asset of
 * the whole catalog; the 40 shipped species and 100 minerals are rows of it).
 * Only the generator is ported: the library's Three.js scene-graph / material /
 * wind / shader half is host plumbing the engine solves elsewhere (the
 * azgaar_props pass sways by normalised mesh height).
 *
 * This module is pure: no ECS, no Vulkan, no frame state.  generate() is a
 * deterministic function of (recipe, seed, lod plan).
 *
 * All skeleton math runs in double, matching the JS reference; only the
 * emitted buffers are float.
 */

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace engine::proctree {

// ── Recipe vocabulary ────────────────────────────────────────────────────────

enum class Detail : uint8_t { Balanced, Closeup };

enum class Habit : uint8_t {
    Natural, Sapling, Old, Windswept, Winter, Dead, Charred,
    Lightning, Storm, Snow, Moss, Pollarded, Pruned, Uprooted,
};

enum class Shape : uint8_t {
    Oak, Maple, Needle, Oval, Pine, Lance, Frond, Compound, Bloom, Palmate,
    Fan, Scale, Sword, Flame, Redbud, Round, Pleated, Star, Magnolia, Floss,
    Raceme, Brush, Silk, Tulip, Fern, Wattle, Firebush, Succulent, Paddle,
    Seagrape, Rhododendron, Apple, Citrus, Cone, None,
};

enum class BarkType : uint8_t {
    Furrowed, Paper, Plate, Mottled, Ringed, Fine, Rainbow, Ironbark,
    Stringybark, Box, Block, Diamond, Cork, Shaggy, Ribbon, Scroll, Smooth,
    Lenticel, Satin, Spotted, Scribbly, Lace, Scaly, Fibrous, Reticulate,
};

enum class LeafForm : uint8_t {
    Native, Ellipse, Ovate, Obovate, Lance, Strap, Oblong, Diamond, Triangle,
    Pointed, Elm, Chestnut, Cordate, Fiddle, Mitten, Lobed, Bilobed, Spoon,
};

enum class Margin : uint8_t { Native, Entire, Serrate, Double, Scalloped, Spiny, Wavy };

enum class Venation : uint8_t { Native, Pinnate, Palmate, Parallel, Arcuate, Marginal, Forked };

enum class Arrangement : uint8_t { Native, Alternate, Opposite, Whorled, Spiral };

enum class TerminalLeaf : uint8_t { Native, Present, Absent };

enum class Organ : uint8_t { Native, None, Flower, Fruit, Cone };

enum class BranchCards : uint8_t { Off, Single, Crossed };

enum class CutBranches : uint8_t { Keep, Clear };

enum class HeightMode : uint8_t { Natural, Legacy };

enum class PlaneLayout : uint8_t { None, Flat, Cross, Star, Hash };

enum class Asset : uint8_t { None, Nature, Rock, Mineral };

enum class PlantKind : uint8_t { None, Shrub, Fern, Flower, Crop, Grass, Nature };

using Opt = std::optional<double>;
using OptBool = std::optional<bool>;

// One resolved species recipe (rules({species, resolution:128, barkResolution:0})
// with `seed` stripped: generate() takes the seed separately).
struct Recipe {
    const char* species = "";

    Detail detail = Detail::Balanced;
    Habit habit = Habit::Natural;
    Shape shape = Shape::Oak;
    BarkType barkType = BarkType::Furrowed;
    PlaneLayout planes = PlaneLayout::None;
    Asset asset = Asset::None;
    Organ organ = Organ::Native;
    BranchCards branchCards = BranchCards::Off;
    CutBranches cutBranches = CutBranches::Keep;
    HeightMode heightMode = HeightMode::Natural;
    LeafForm leafForm = LeafForm::Native;
    Margin margin = Margin::Native;
    Venation venation = Venation::Native;
    Arrangement arrangement = Arrangement::Native;
    TerminalLeaf terminalLeaf = TerminalLeaf::Native;

    const char* variant = "natural";
    const char* leafSource = "native";
    const char* barkSource = "native";
    const char* pattern = nullptr;  // rock pattern (granite, strata, river, lava)
    const char* matrix = nullptr;   // rock matrix colour
    const char* mineral = nullptr;  // rock inclusion colour
    const char* accent = nullptr;   // mineral accent colour

    // Colours are sRGB hex strings, like the JS recipe.
    const char* leaf = nullptr;
    const char* tips = nullptr;
    const char* bark = nullptr;
    const char* autumnColour = nullptr;
    const char* underside = nullptr;
    const char* organColour = nullptr;
    const char* youngBark = nullptr;
    const char* cutColour = nullptr;

    // Scalars always present in the shipped recipes.
    double curveRes = 0.0;
    double ringRes = 0.0;
    double weathering = 0.0;
    double spots = 0.0;
    double lean = 0.0;
    double leanZ = 0.0;
    double irregularity = 0.0;
    double height = 0.0;
    double radius = 0.0;
    double bend = 0.0;
    double trunkNoise = 0.0;
    double trunkNoiseScale = 0.0;
    double trunkSmooth = 0.0;
    double flare = 0.0;
    double surfaceRoots = 0.0;
    double branches = 0.0;
    double start = 0.0;
    double spread = 0.0;
    double lift = 0.0;
    double twist = 0.0;
    double forks = 0.0;
    double tipRadius = 0.0;
    double density = 0.0;
    double leafSize = 0.0;
    double droop = 0.0;
    double ridges = 0.0;
    double barkScale = 0.0;
    double scars = 0.0;
    double lichen = 0.0;
    double roughness = 0.0;
    double veins = 0.0;
    double variation = 0.0;
    double resolution = 0.0;
    double barkResolution = 0.0;
    double toothDepth = 0.0;
    double asymmetry = 0.0;
    double apex = 0.0;
    double basalNotch = 0.0;
    double splitTip = 0.0;
    double taper = 0.0;
    double veinWidth = 0.0;
    double whorlSize = 0.0;
    double leafSpacing = 0.0;
    double leafCurl = 0.0;
    double leafTwist = 0.0;
    double leafFold = 0.0;
    double leafCup = 0.0;
    double leafAge = 0.0;
    double autumn = 0.0;
    double leafRoughness = 0.0;
    double undersideMix = 0.0;
    double transmission = 0.0;
    double organDensity = 0.0;
    double organSize = 0.0;
    double grooveScale = 0.0;
    double grooveDepth = 0.0;
    double grainLean = 0.0;
    double peelLift = 0.0;
    double peelAmount = 0.0;
    double barkTransition = 0.0;
    double barkDevelopment = 1.0;
    double twigSmooth = 0.0;
    double cardLeaves = 0.0;
    double cardFan = 0.0;
    double cardSplits = 0.0;
    double cardThickness = 0.0;
    double cardRelief = 0.0;
    double cardAlignment = 0.0;
    double cardVariation = 0.0;
    double cardDistribution = 0.0;
    double cardDroop = 0.0;
    double cutHeight = 0.0;
    double cutAngle = 0.0;
    double cutWeathering = 0.0;
    double leafLow = 0.0;
    double leafHigh = 1.0;
    double regrowthYears = 0.0;
    double heightCap = 0.0;
    double widthCap = 0.0;
    double depthCap = 0.0;
    double vigour = 1.0;
    double leafOpacity = 1.0;

    // Nullable scalars (JS null when the profile inherits from the donor).
    Opt leafWidth;
    Opt leafBend;
    Opt leafRibs;
    Opt leafTeeth;
    Opt leafLobes;
    Opt lobeDepth;
    Opt leafPairs;
    Opt pinnae;
    Opt leafFingers;
    Opt needleBundle;
    Opt needleRise;
    Opt scaleRows;

    // Rock-only scalars.
    Opt width;
    Opt depth;
    Opt roundness;
    Opt fractures;
    Opt layers;
    Opt pores;
    Opt grain;
    Opt relief;

    // Mineral-only scalars (rocks/minerals/catalog.js presets).
    double crystalSize = 1.0;
    double crystalCount = 1.0;
    double clarity = 0.0;
    double metal = 0.0;

    // Palm / Australian / coastal species scalars.
    Opt coastalExposure;
    Opt frondWidth;
    Opt frondArch;
    Opt unfurl;
    Opt windAngle;

    // Bamboo scalars (nature/catalog.js makePreset).
    Opt stemCount;
    Opt stemThickness;
    Opt branchCount;
    Opt subBranches;
    Opt bladeCount;
    Opt bladeScale;
};

// ── Resolved species profiles ────────────────────────────────────────────────
// foliageProfile(p) and the catalog helpers are resolved per shipped species
// into static tables (ProcThreeTreeRecipe.cpp) instead of porting the preset
// tables and the donor-selection cascade.

struct BranchletProfile {
    bool present = false;
    double forks = 0.0;
    double length = 0.0;
    double size = 0.0;
    double width = 0.0;
    double aspect = 1.0;
    double scale = 0.0;
    double weep = 0.0;
    bool burst = false;
    const char* layout = nullptr;
    // branchletProfile() options beyond the catalog profile columns.
    const char* plan = nullptr;
    double angle = 0.0;
    double fingers = 0.0;
    double tilt = 0.0;
    double gap = 0.0;
    bool square = false;
};

struct PineProfile {
    bool present = false;
    double needle = 0.0;
    double length = 0.0;
    double aspect = 0.0;
    double scale = 0.0;
    double weep = 0.0;
    bool burst = false;
    bool foxtail = false;
};

struct SpruceProfile {
    bool present = false;
    double min = 0.0;
    double max = 0.0;
    double length = 0.0;
    double sweep = 0.0;
    double depth = 0.0;
    double aspect = 0.0;
    double scale = 0.0;
};

struct ShrubSpec {
    bool present = false;
    double height = 0.0;
    double spread = 0.0;
    double branches = 0.0;
    double leafSize = 0.0;
    double lift = 0.0;
    const char* leaf = nullptr;
    const char* tips = nullptr;
    const char* shape = nullptr;
    const char* bloom = nullptr;
};

struct FlowerSpec {
    bool present = false;
    double size = 0.0;
    double per = 0.0;
    double hair = 0.0;
    double core = 0.0;
    double f = 0.0;
    double r = 0.0;
    double from = 0.0;
    double taper = 0.0;
    double shrink = 0.0;
    double bare = 0.0;
    double light = 0.0;
    double apex = 0.0;
    double cover = 0.0;
    double girth = 0.0;
    double shade = 0.0;
    double stem = 0.0;
    double stemWidth = 0.0;
    bool hasHairs = false;
    bool hasN = false;
    bool hasAlong = false;
    bool hasApexAt = false;
    bool hasSides = false;
    double hairs[2] = {0.0, 0.0};
    double n[2] = {0.0, 0.0};
    double along[2] = {0.0, 0.0};
    double apexAt[2] = {0.0, 0.0};
    double sides[2] = {0.0, 0.0};    const char* pose = nullptr;
    const char* kind = nullptr;
    const char* head = nullptr;
    const char* profile = nullptr;
    const char* colour = nullptr;
    const char* stalk = nullptr;
    const char* shades[8] = {nullptr, nullptr, nullptr, nullptr,
                             nullptr, nullptr, nullptr, nullptr};
    int shadeCount = 0;
    double scale[2] = {1.0, 1.0};
    const char* style = nullptr;
    const char* boss = nullptr;
    const char* filament = nullptr;
    const char* anther = nullptr;
    const char* sepals = nullptr;
    const char* tubeColour = nullptr;
    const char* marked = nullptr;
    const char* eye = nullptr;
    double petals = 5.0;
    double wide = 0.42;
    double cup = 0.3;
    double fold = 0.18;
    double bossSize = 0.16;
    double bossHeight = 0.0;
    bool hasBossHeight = false;
    double bossAt = 0.06;
    bool hasStamens = false;
    double stamens[2] = {0.0, 0.0};
    double stamen = 0.4;
    double stamenSpread = 0.24;
    double stamenWidth = 0.035;
    double rise = 0.3;
    bool hasRise = false;
    double whorls = 1.0;
    bool hasWhorls = false;
    double tube = 0.0;
    bool hasTube = false;

    // treeFlower() fields the catalog profile dump omits (flowerExtra).
    double pale = 0.0;
    double curl = 0.0;
    double clawAt = 0.35;
    double arch = 0.55;
    double berries = 0.0;
    double bore = 0.09;
    double calyx = 0.35;
    double coarse = 4.0;
    double crest = 0.0;
    double end = 0.96;
    double eyeReach = 1.0;
    double face = 0.0;
    double frill = 0.0;
    double hairCover = 1.0;
    double lean = 0.4;
    double leanTip = 0.4;
    double lip = 1.0;
    double lobe = 0.75;
    double lobeCup = 0.15;
    double lobes = 1.0;
    double bellLong = 2.0;
    double outer = 0.0;
    double rib = 0.12;
    double ribs = 0.0;
    double sag = 1.0;
    double spin = 0.0;
    double steps = 12.0;
    double throat = 0.6;
    double tilt = 0.0;
    double waist = 0.4;
    double wood = 0.0;
    double trunk = 0.0;
    double w = 0.5;
    double around = 5.0;
    bool hasWide = false;
    bool nArray = false;
    double rays = 0.0;
    bool hasRays = false;
    bool hasBossSize = false;
    const char* core0 = nullptr;
    const char* core1 = nullptr;
    const char* solid = nullptr;
    const char* tips = nullptr;
    bool airy = false;
    bool round = false;
    bool show = false;
    bool reflex = false;
    bool hasStem = false;
    bool hasStemWidth = false;
    bool hasF = false;
    bool hasR = false;
    bool hasCover = false;
    bool hasFrom = false;
    bool hasTaper = false;
    bool hasShrink = false;
    bool hasCalyx = false;
    bool hasTilt = false;
    bool hasLobes = false;
    bool hasSpin = false;
    bool hasLean = false;
    bool hasLeanTip = false;
    bool hasBore = false;
    bool hasLip = false;
    bool hasThroat = false;
    bool hasWaist = false;
    bool hasLobe = false;
    bool hasLobeCup = false;
    bool hasRib = false;
    bool hasRibs = false;
    bool hasSag = false;
    bool hasSteps = false;
    bool hasCoarse = false;
    bool hasLong = false;
    bool hasEnd = false;
    bool hasAround = false;
    bool hasEyeReach = false;
    bool hasHairCover = false;
    bool hasClawAt = false;
    bool hasArch = false;
};

// Remaining cover-preset keys the painters read that the fields above do not
// cover (seed, arch, spikelets, tuft, head, arrangement, ...).  JS booleans are
// stored as 1/0 — the painters multiply them — strings keep their text, and
// the nested `habit` object is part of the same numeric list under
// "habit.<key>".
struct CoverExtras {
    std::vector<std::pair<const char*, double>> numbers;
    std::vector<std::pair<const char*, const char*>> strings;

    double num(const char* key, double fallback = 0.0) const;
    const char* str(const char* key) const;
    bool has(const char* key) const;
};

// Card cover preset (plants/catalog.js cover[species] / fernCover[species]).
// Fields that are absent in JS stay absent here (Opt).
struct CoverSpec {
    bool present = false;
    const char* form = nullptr;
    double height = 0.0;
    double spread = 0.0;
    const char* leaf = nullptr;
    const char* tips = nullptr;
    double count = 0.0;
    Opt size;
    const char* core = nullptr;
    Opt stems;
    Opt bladeLength;
    Opt bladeWidth;
    Opt stature;
    Opt stipe;
    Opt pairs;
    Opt width;
    bool whiteTips = false;
    CoverExtras extras;
};

// Nature catalog entry (nature/catalog.js): metadata for asset == nature.
struct NatureSpec {
    bool present = false;
    const char* name = nullptr;
    const char* latin = nullptr;
    const char* kind = nullptr;       // cactus, succulent, bamboo, ...
    const char* type = nullptr;       // Cactus, Succulent, ...
    const char* form = nullptr;       // barrel, pear, ears, pachycladus, ...
    const char* collection = nullptr; // newGroups key, null for the base catalog
    const char* traits = nullptr;
    const char* habitat = nullptr;
    const char* region = nullptr;
    double height = 0.0;
    double width = 0.0;
    double count = 0.0;
    const char* leaf = nullptr;
    const char* tips = nullptr;
    double id = 0.0;
    double seed = 0.0;
};

struct Profile {
    const char* species = "";
    PlantKind plantKind = PlantKind::None;
    Shape organShape = Shape::Oak;
    bool customOrgan = false;
    bool isCard = false;
    bool isTreeMesh = false;
    bool usesBranchCards = false;
    bool isPatchMesh = false;
    bool meshAtlas = false;
    bool bareShoots = false;
    bool floweringShape = false;
    bool fruitShape = false;
    double shootScale = 0.0;
    double shootEdge = 0.42;
    double gumSprayScale = 0.0;
    int branchCardCount = 0;
    int branchCardTiles[3] = {0, 0, 0};
    ShrubSpec shrubs;
    CoverSpec cover;
    const char* coverPaint = nullptr;
    NatureSpec nature;
    bool hasFlower = false;
    FlowerSpec flower;

    // foliageProfile() values (absent = JS undefined)
    Opt width;
    Opt lengthScale;
    Opt petiole;
    Opt bend;
    Opt split;
    Opt dense;
    Opt thin;
    Opt ribs;
    Opt teeth;
    Opt tooth;
    Opt lobes;
    Opt depth;
    Opt pairs;
    Opt pinnae;
    Opt rise;
    Opt fingers;
    Opt tuft;
    Opt rows;
    OptBool rounded;
    OptBool needled;
    OptBool scales;
    OptBool terminal;
    const char* oak = nullptr;
    const char* palm = nullptr;
    const char* form = nullptr;
    const char* blade = nullptr;
    BranchletProfile branchlet;
    PineProfile pine;
    SpruceProfile spruce;

    // Foliage fields dumped into the shrub profileExtra table (absent = JS
    // undefined).  paintLeaves() copies the profile and fills these from the
    // generated record before painting.
    Opt slender;
    Opt petiolule;
    OptBool compound;
    OptBool divided;
    OptBool finePinnules;
    OptBool lobedPinnae;
    OptBool alternatePinnules;
    OptBool butterfly;
    OptBool largeUpperPair;
    OptBool equalPairs;
    OptBool bifoliate;
    Opt firstPair;
    Opt lastPair;
    Opt terminalWidth;
    Opt stagger;
    Opt curve;
    Opt bracts;
    Opt gumWax;
    Opt spread;
    Opt acuminate;
    Opt leafletWidth;
    const char* marks = nullptr;
    bool arcuate = false;

    Opt fingerWidth;
    Opt bloom;
    Opt bloomScale;
    Opt terminalTeeth;
    Opt twigs;
    Opt secondary;
    Opt sweep;
    Opt gumJuvenile;
    OptBool wedge;
    OptBool pointedHeart;
    OptBool gumBlade;
    OptBool waist;
    OptBool deepSinus;
    OptBool lobed;
    OptBool pointed;
    const char* axillary = nullptr;
    const char* dry = nullptr;
    OptBool tipSpray;
    // Remaining foliageProfile() extras read by paintLeaves()/paintConifer().
    Opt marble;
    Opt cleft;
    Opt youth;
    bool hasFlush = false;
    double flush[3] = {0.0, 0.0, 0.0};
    OptBool basalRibs;
    OptBool threeLobed;
    OptBool angled;
    OptBool serrated;
    OptBool obovate;
    OptBool circular;
    OptBool blunt;
    OptBool jointed;
    Opt joints;
    bool hasPinnule = false;
    Opt pinnuleHalf;
    Opt pinnuleDepth;
    Opt pinnuleLobes;
    Opt pinnuleTip;
    Opt pinnuleRound;
};

// ── Minerals (rocks/minerals/catalog.js) ────────────────────────────────────
// One hand-specimen look per mineral species.  -1 marks a JS `undefined`
// optional (sunk / round / tall / thick / lean), which the generator fills in
// with a per-layout default.
struct MineralLook {
    const char* species = "";
    const char* layout = "";
    const char* form = "";
    const char* host = "";
    const char* speckle = "#ffffff";
    const char* zone = "patch";
    const char* rim[3] = {nullptr, nullptr, nullptr};
    uint8_t rimCount = 0;
    const char* bandColours[6] = {};
    uint8_t bandColoursCount = 0;

    double n = 1.0;
    double l0 = 1.0, l1 = 1.0;
    double s0 = 0.2, s1 = 0.3;
    double clarity = 0.0, metal = 0.0, rough = 0.14, stria = 0.0, veil = 0.2;
    double speckles = 0.0, scale = 1.0;
    double naturalWidth = 1.4, naturalDepth = 1.2;
    double main = 0.0;
    double sunk = -1.0;
    double flat = 0.0;
    double round = -1.0;
    double tall = -1.0;
    double thick = -1.0;
    double bands = 0.0;
    double align = 0.0;
    double steps = 0.0;
    double cleave = 0.0;
    double lean = -1.0;
    double sand = 0.0;
    double mica = 0.0;
    double books = 0.0;
    double sheen = 0.0;
    double half = 0.0;
    double tarnish = 0.0;
    double tight = 0.0;
    double tumble = 0.0;
    double fine = 0.0;
    double needles = 0.0;
};

// ── Generated tables ─────────────────────────────────────────────────────────

const Recipe* recipeFind(std::string_view species);
const Profile* profileFind(std::string_view species);
const Recipe* mineralRecipeFind(std::string_view species);
std::span<const Recipe> mineralRecipeList();
const MineralLook* mineralFind(std::string_view species);
std::span<const MineralLook> mineralList();
std::span<const Recipe> recipeList();
std::span<const Profile> profileList();

// ── Output ───────────────────────────────────────────────────────────────────

struct Mesh {
    std::vector<float> positions;
    std::vector<float> normals;
    std::vector<float> uvs;
    std::vector<uint32_t> indices;
    std::vector<float> colors;  // optional rgb per vertex (nature meshes)
};

struct Lod {
    Mesh bark;
    Mesh leaf;
};

// Perimeter of vertex counts / triangles for capacity planning; filled by
// generate() so the props builder can size its merged buffer up front.
struct MeshStats {
    uint32_t barkVertices = 0;
    uint32_t barkIndices = 0;
    uint32_t leafVertices = 0;
    uint32_t leafIndices = 0;
};

struct Variant {
    std::vector<Lod> lods;
    // 128×128 RGBA8 albedo maps generated by the library (raw pixels; the
    // engine uploads them without a PNG round trip).
    uint32_t barkWidth = 0;
    uint32_t barkHeight = 0;
    std::vector<uint8_t> barkRgba;
    uint32_t leafWidth = 0;
    uint32_t leafHeight = 0;
    std::vector<uint8_t> leafRgba;
    MeshStats stats;
};

// Mesh-detail factors per generation kind (runtime-entry.js lodPlans).
struct KindPlan {
    const char* kind;
    double factors[3];
    uint32_t count;
};

const KindPlan* kindPlanFind(std::string_view kind);

// Generates every LOD of one variant plus its bark/leaf albedo maps.
// Returns false when the recipe or kind is unknown.
bool generate(const Recipe& recipe,
              uint32_t seed,
              std::span<const double> lodFactors,
              Variant& out);

}  // namespace engine::proctree
