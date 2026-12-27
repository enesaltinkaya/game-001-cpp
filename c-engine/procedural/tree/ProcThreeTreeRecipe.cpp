// Decoder and accessors for the generated catalog tables
// (ProcThreeTreeCatalog.cpp).  One recipe + one resolved profile per upstream
// asset, '|'-separated positional columns in the order documented in that
// file.  The tables are decoded on first use and stay immutable afterwards.

#include "procedural/tree/ProcThreeTree.h"
#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace engine::proctree {
    namespace {
        // ── Enum name tables (index == enumerator value) ────────────────────

        constexpr const char* kDetailNames[] = {"balanced", "closeup"};
        constexpr const char* kHabitNames[] = {
            "natural", "sapling", "old", "windswept", "winter", "dead", "charred",
            "lightning", "storm", "snow", "moss", "pollarded", "pruned", "uprooted",
        };
        constexpr const char* kShapeNames[] = {
            "oak", "maple", "needle", "oval", "pine", "lance", "frond", "compound", "bloom",
            "palmate", "fan", "scale", "sword", "flame", "redbud", "round", "pleated", "star",
            "magnolia", "floss", "raceme", "brush", "silk", "tulip", "fern", "wattle",
            "firebush", "succulent", "paddle", "seagrape", "rhododendron", "apple", "citrus",
            "cone", "none",
        };
        constexpr const char* kBarkTypeNames[] = {
            "furrowed", "paper", "plate", "mottled", "ringed", "fine", "rainbow", "ironbark",
            "stringybark", "box", "block", "diamond", "cork", "shaggy", "ribbon", "scroll",
            "smooth", "lenticel", "satin", "spotted", "scribbly", "lace", "scaly", "fibrous",
            "reticulate",
        };
        constexpr const char* kLeafFormNames[] = {
            "native", "ellipse", "ovate", "obovate", "lance", "strap", "oblong", "diamond",
            "triangle", "pointed", "elm", "chestnut", "cordate", "fiddle", "mitten", "lobed",
            "bilobed", "spoon",
        };
        constexpr const char* kMarginNames[] = {
            "native", "entire", "serrate", "double", "scalloped", "spiny", "wavy",
        };
        constexpr const char* kVenationNames[] = {
            "native", "pinnate", "palmate", "parallel", "arcuate", "marginal", "forked",
        };
        constexpr const char* kArrangementNames[] = {
            "native", "alternate", "opposite", "whorled", "spiral",
        };
        constexpr const char* kTerminalLeafNames[] = {"native", "present", "absent"};
        constexpr const char* kOrganNames[] = {"native", "none", "flower", "fruit", "cone"};
        constexpr const char* kBranchCardsNames[] = {"off", "single", "crossed"};
        constexpr const char* kCutBranchesNames[] = {"keep", "clear"};
        constexpr const char* kHeightModeNames[] = {"natural", "legacy"};
        constexpr const char* kPlaneLayoutNames[] = {"none", "flat", "cross", "star", "hash"};
        constexpr const char* kAssetNames[] = {"none", "nature", "rock", "mineral"};
        constexpr const char* kPlantKindNames[] = {"none", "shrub", "fern", "flower", "crop", "grass", "nature"};

        // ── Field cursor ────────────────────────────────────────────────────

        class Cursor {
        public:
            explicit Cursor(std::string_view line) : p_(line.data()), end_(line.data() + line.size()) {}

            std::string_view next() {
                const char* s = p_;
                if (p_ >= end_) return {};
                const void* bar = std::memchr(p_, '|', static_cast<size_t>(end_ - p_));
                if (bar == nullptr) {
                    p_ = end_;
                    return {s, static_cast<size_t>(end_ - s)};
                }
                const char* b = static_cast<const char*>(bar);
                p_ = b + 1;
                return {s, static_cast<size_t>(b - s)};
            }

            bool done() const { return p_ >= end_; }

        private:
            const char* p_;
            const char* end_;
        };

        double parseNum(std::string_view f, double fallback = 0.0) {
            if (f.empty()) return fallback;
            char buf[64];
            if (f.size() < sizeof(buf)) {
                std::memcpy(buf, f.data(), f.size());
                buf[f.size()] = '\0';
                return std::strtod(buf, nullptr);
            }
            const std::string copy(f);
            return std::strtod(copy.c_str(), nullptr);
        }

        Opt parseOpt(std::string_view f) {
            if (f.empty()) return std::nullopt;
            return parseNum(f);
        }

        OptBool parseOptBool(std::string_view f) {
            if (f.empty()) return std::nullopt;
            return f[0] == '1';
        }

        bool parseBool(std::string_view f) { return !f.empty() && f[0] == '1'; }

        template <typename E, size_t N>
        E parseEnum(std::string_view f, const char* const (&names)[N], E fallback) {
            for (size_t i = 0; i < N; i++) {
                if (f == names[i]) return static_cast<E>(i);
            }
            return fallback;
        }

        // ── String pool (pointer-stable interned strings) ───────────────────

        class StringPool {
        public:
            const char* intern(std::string_view s) {
                if (s.empty()) return nullptr;
                const auto it = seen_.find(s);
                if (it != seen_.end()) return it->second;
                strings_.emplace_back(s);
                const char* p = strings_.back().c_str();
                seen_.emplace(std::string_view(p, s.size()), p);
                return p;
            }

        private:
            std::deque<std::string> strings_;
            std::unordered_map<std::string_view, const char*> seen_;
        };

        // "key=value;key=value" lists (cover extras; strings are interned into
        // the pool, numbers are parsed as doubles).
        void parseExtras(std::string_view field,
                         StringPool& pool,
                         std::vector<std::pair<const char*, double>>* numbers,
                         std::vector<std::pair<const char*, const char*>>* strings,
                         const char* prefix = nullptr) {
            size_t pos = 0;
            while (pos < field.size()) {
                size_t end = field.find(';', pos);
                if (end == std::string_view::npos) end = field.size();
                const std::string_view pair = field.substr(pos, end - pos);
                pos = end + 1;
                if (pair.empty()) continue;
                const size_t eq = pair.find('=');
                if (eq == std::string_view::npos) continue;
                const std::string_view key = pair.substr(0, eq);
                const std::string_view value = pair.substr(eq + 1);
                if (numbers != nullptr) {
                    if (prefix != nullptr) {
                        const std::string name = std::string(prefix) + std::string(key);
                        numbers->emplace_back(pool.intern(name), parseNum(value));
                    } else {
                        numbers->emplace_back(pool.intern(key), parseNum(value));
                    }
                }
                if (strings != nullptr) {
                    strings->emplace_back(pool.intern(key), pool.intern(value));
                }
            }
        }

        // ── Record decoders (column order: see ProcThreeTreeCatalog.cpp) ────

        void decodeRecipe(std::string_view line, StringPool& pool, Recipe& r) {
            Cursor c(line);
            r = Recipe{};
            r.species = pool.intern(c.next());

            r.detail = parseEnum(c.next(), kDetailNames, Detail::Balanced);
            r.habit = parseEnum(c.next(), kHabitNames, Habit::Natural);
            r.shape = parseEnum(c.next(), kShapeNames, Shape::Oak);
            r.barkType = parseEnum(c.next(), kBarkTypeNames, BarkType::Furrowed);
            r.planes = parseEnum(c.next(), kPlaneLayoutNames, PlaneLayout::None);
            r.asset = parseEnum(c.next(), kAssetNames, Asset::None);
            r.organ = parseEnum(c.next(), kOrganNames, Organ::Native);
            r.branchCards = parseEnum(c.next(), kBranchCardsNames, BranchCards::Off);
            r.cutBranches = parseEnum(c.next(), kCutBranchesNames, CutBranches::Keep);
            r.heightMode = parseEnum(c.next(), kHeightModeNames, HeightMode::Natural);
            r.leafForm = parseEnum(c.next(), kLeafFormNames, LeafForm::Native);
            r.margin = parseEnum(c.next(), kMarginNames, Margin::Native);
            r.venation = parseEnum(c.next(), kVenationNames, Venation::Native);
            r.arrangement = parseEnum(c.next(), kArrangementNames, Arrangement::Native);
            r.terminalLeaf = parseEnum(c.next(), kTerminalLeafNames, TerminalLeaf::Native);

            const auto setDefault = [&pool](const char*& field, std::string_view v) {
                if (!v.empty()) field = pool.intern(v);
            };
            setDefault(r.variant, c.next());
            setDefault(r.leafSource, c.next());
            setDefault(r.barkSource, c.next());
            r.pattern = pool.intern(c.next());
            r.matrix = pool.intern(c.next());
            r.mineral = pool.intern(c.next());
            r.accent = pool.intern(c.next());
            r.leaf = pool.intern(c.next());
            r.tips = pool.intern(c.next());
            r.bark = pool.intern(c.next());
            r.autumnColour = pool.intern(c.next());
            r.underside = pool.intern(c.next());
            r.organColour = pool.intern(c.next());
            r.youngBark = pool.intern(c.next());
            r.cutColour = pool.intern(c.next());

            r.curveRes = parseNum(c.next());
            r.ringRes = parseNum(c.next());
            r.weathering = parseNum(c.next());
            r.spots = parseNum(c.next());
            r.lean = parseNum(c.next());
            r.leanZ = parseNum(c.next());
            r.irregularity = parseNum(c.next());
            r.height = parseNum(c.next());
            r.radius = parseNum(c.next());
            r.bend = parseNum(c.next());
            r.trunkNoise = parseNum(c.next());
            r.trunkNoiseScale = parseNum(c.next());
            r.trunkSmooth = parseNum(c.next());
            r.flare = parseNum(c.next());
            r.surfaceRoots = parseNum(c.next());
            r.branches = parseNum(c.next());
            r.start = parseNum(c.next());
            r.spread = parseNum(c.next());
            r.lift = parseNum(c.next());
            r.twist = parseNum(c.next());
            r.forks = parseNum(c.next());
            r.tipRadius = parseNum(c.next());
            r.density = parseNum(c.next());
            r.leafSize = parseNum(c.next());
            r.droop = parseNum(c.next());
            r.ridges = parseNum(c.next());
            r.barkScale = parseNum(c.next());
            r.scars = parseNum(c.next());
            r.lichen = parseNum(c.next());
            r.roughness = parseNum(c.next());
            r.veins = parseNum(c.next());
            r.variation = parseNum(c.next());
            r.resolution = parseNum(c.next());
            r.barkResolution = parseNum(c.next());
            r.toothDepth = parseNum(c.next());
            r.asymmetry = parseNum(c.next());
            r.apex = parseNum(c.next());
            r.basalNotch = parseNum(c.next());
            r.splitTip = parseNum(c.next());
            r.taper = parseNum(c.next());
            r.veinWidth = parseNum(c.next());
            r.whorlSize = parseNum(c.next());
            r.leafSpacing = parseNum(c.next());
            r.leafCurl = parseNum(c.next());
            r.leafTwist = parseNum(c.next());
            r.leafFold = parseNum(c.next());
            r.leafCup = parseNum(c.next());
            r.leafAge = parseNum(c.next());
            r.autumn = parseNum(c.next());
            r.leafRoughness = parseNum(c.next());
            r.undersideMix = parseNum(c.next());
            r.transmission = parseNum(c.next());
            r.organDensity = parseNum(c.next());
            r.organSize = parseNum(c.next());
            r.grooveScale = parseNum(c.next());
            r.grooveDepth = parseNum(c.next());
            r.grainLean = parseNum(c.next());
            r.peelLift = parseNum(c.next());
            r.peelAmount = parseNum(c.next());
            r.barkTransition = parseNum(c.next());
            r.barkDevelopment = parseNum(c.next(), 1.0);
            r.twigSmooth = parseNum(c.next());
            r.cardLeaves = parseNum(c.next());
            r.cardFan = parseNum(c.next());
            r.cardSplits = parseNum(c.next());
            r.cardThickness = parseNum(c.next());
            r.cardRelief = parseNum(c.next());
            r.cardAlignment = parseNum(c.next());
            r.cardVariation = parseNum(c.next());
            r.cardDistribution = parseNum(c.next());
            r.cardDroop = parseNum(c.next());
            r.cutHeight = parseNum(c.next());
            r.cutAngle = parseNum(c.next());
            r.cutWeathering = parseNum(c.next());
            r.leafLow = parseNum(c.next());
            r.leafHigh = parseNum(c.next(), 1.0);
            r.regrowthYears = parseNum(c.next());
            r.heightCap = parseNum(c.next());
            r.widthCap = parseNum(c.next());
            r.depthCap = parseNum(c.next());
            r.vigour = parseNum(c.next(), 1.0);
            r.leafOpacity = parseNum(c.next(), 1.0);
            r.crystalSize = parseNum(c.next(), 1.0);
            r.crystalCount = parseNum(c.next(), 1.0);
            r.clarity = parseNum(c.next());
            r.metal = parseNum(c.next());

            r.leafWidth = parseOpt(c.next());
            r.leafBend = parseOpt(c.next());
            r.leafRibs = parseOpt(c.next());
            r.leafTeeth = parseOpt(c.next());
            r.leafLobes = parseOpt(c.next());
            r.lobeDepth = parseOpt(c.next());
            r.leafPairs = parseOpt(c.next());
            r.pinnae = parseOpt(c.next());
            r.leafFingers = parseOpt(c.next());
            r.needleBundle = parseOpt(c.next());
            r.needleRise = parseOpt(c.next());
            r.scaleRows = parseOpt(c.next());
            r.width = parseOpt(c.next());
            r.depth = parseOpt(c.next());
            r.roundness = parseOpt(c.next());
            r.fractures = parseOpt(c.next());
            r.layers = parseOpt(c.next());
            r.pores = parseOpt(c.next());
            r.grain = parseOpt(c.next());
            r.relief = parseOpt(c.next());
            r.coastalExposure = parseOpt(c.next());
            r.frondWidth = parseOpt(c.next());
            r.frondArch = parseOpt(c.next());
            r.unfurl = parseOpt(c.next());
            r.windAngle = parseOpt(c.next());
            r.stemCount = parseOpt(c.next());
            r.stemThickness = parseOpt(c.next());
            r.branchCount = parseOpt(c.next());
            r.subBranches = parseOpt(c.next());
            r.bladeCount = parseOpt(c.next());
            r.bladeScale = parseOpt(c.next());
        }

        void decodeProfile(std::string_view line, StringPool& pool, Profile& p) {
            Cursor c(line);
            p = Profile{};
            p.species = pool.intern(c.next());
            p.plantKind = parseEnum(c.next(), kPlantKindNames, PlantKind::None);
            p.organShape = parseEnum(c.next(), kShapeNames, Shape::None);
            p.customOrgan = parseBool(c.next());
            p.isCard = parseBool(c.next());
            p.isTreeMesh = parseBool(c.next());
            p.usesBranchCards = parseBool(c.next());
            p.isPatchMesh = parseBool(c.next());
            p.meshAtlas = parseBool(c.next());
            p.bareShoots = parseBool(c.next());
            p.floweringShape = parseBool(c.next());
            p.fruitShape = parseBool(c.next());
            p.shootScale = parseNum(c.next());
            p.shootEdge = parseNum(c.next(), 0.42);
            p.gumSprayScale = parseNum(c.next());
            p.branchCardCount = static_cast<int>(parseNum(c.next()));
            for (int i = 0; i < 3; i++) p.branchCardTiles[i] = static_cast<int>(parseNum(c.next()));

            p.width = parseOpt(c.next());
            p.lengthScale = parseOpt(c.next());
            p.petiole = parseOpt(c.next());
            p.bend = parseOpt(c.next());
            p.split = parseOpt(c.next());
            p.dense = parseOpt(c.next());
            p.thin = parseOpt(c.next());
            p.ribs = parseOpt(c.next());
            p.teeth = parseOpt(c.next());
            p.tooth = parseOpt(c.next());
            p.lobes = parseOpt(c.next());
            p.depth = parseOpt(c.next());
            p.pairs = parseOpt(c.next());
            p.pinnae = parseOpt(c.next());
            p.rise = parseOpt(c.next());
            p.fingers = parseOpt(c.next());
            p.tuft = parseOpt(c.next());
            p.rows = parseOpt(c.next());
            p.rounded = parseOptBool(c.next());
            p.needled = parseOptBool(c.next());
            p.scales = parseOptBool(c.next());
            p.terminal = parseOptBool(c.next());
            p.oak = pool.intern(c.next());
            p.palm = pool.intern(c.next());
            p.form = pool.intern(c.next());
            p.blade = pool.intern(c.next());

            if (parseBool(c.next())) {
                BranchletProfile& b = p.branchlet;
                b.present = true;
                b.layout = pool.intern(c.next());
                b.forks = parseNum(c.next());
                b.length = parseNum(c.next());
                b.size = parseNum(c.next());
                b.width = parseNum(c.next());
                b.aspect = parseNum(c.next(), 1.0);
                b.scale = parseNum(c.next());
                b.weep = parseNum(c.next());
                b.burst = parseBool(c.next());
            } else {
                for (int i = 0; i < 9; i++) c.next();
            }
            if (parseBool(c.next())) {
                PineProfile& pi = p.pine;
                pi.present = true;
                pi.needle = parseNum(c.next());
                pi.length = parseNum(c.next());
                pi.aspect = parseNum(c.next());
                pi.scale = parseNum(c.next());
                pi.weep = parseNum(c.next());
                pi.burst = parseBool(c.next());
                pi.foxtail = parseBool(c.next());
            } else {
                for (int i = 0; i < 7; i++) c.next();
            }
            if (parseBool(c.next())) {
                SpruceProfile& s = p.spruce;
                s.present = true;
                s.min = parseNum(c.next());
                s.max = parseNum(c.next());
                s.length = parseNum(c.next());
                s.sweep = parseNum(c.next());
                s.depth = parseNum(c.next());
                s.aspect = parseNum(c.next());
                s.scale = parseNum(c.next());
            } else {
                for (int i = 0; i < 7; i++) c.next();
            }
            if (parseBool(c.next())) {
                ShrubSpec& s = p.shrubs;
                s.present = true;
                s.height = parseNum(c.next());
                s.spread = parseNum(c.next());
                s.branches = parseNum(c.next());
                s.leafSize = parseNum(c.next());
                s.lift = parseNum(c.next());
                s.leaf = pool.intern(c.next());
                s.tips = pool.intern(c.next());
                s.shape = pool.intern(c.next());
                s.bloom = pool.intern(c.next());
            } else {
                for (int i = 0; i < 9; i++) c.next();
            }
            if (parseBool(c.next())) {
                CoverSpec& s = p.cover;
                s.present = true;
                s.form = pool.intern(c.next());
                s.height = parseNum(c.next());
                s.spread = parseNum(c.next());
                s.leaf = pool.intern(c.next());
                s.tips = pool.intern(c.next());
                s.count = parseNum(c.next());
                s.size = parseOpt(c.next());
                s.core = pool.intern(c.next());
                s.stems = parseOpt(c.next());
                s.bladeLength = parseOpt(c.next());
                s.bladeWidth = parseOpt(c.next());
                s.stature = parseOpt(c.next());
                s.stipe = parseOpt(c.next());
                s.pairs = parseOpt(c.next());
                s.width = parseOpt(c.next());
                s.whiteTips = parseBool(c.next());
            } else {
                for (int i = 0; i < 16; i++) c.next();
            }
            parseExtras(c.next(), pool, &p.cover.extras.numbers, nullptr);
            parseExtras(c.next(), pool, nullptr, &p.cover.extras.strings);
            parseExtras(c.next(), pool, &p.cover.extras.numbers, nullptr, "habit.");
            p.coverPaint = pool.intern(c.next());
            if (parseBool(c.next())) {
                NatureSpec& n = p.nature;
                n.present = true;
                n.name = pool.intern(c.next());
                n.latin = pool.intern(c.next());
                n.kind = pool.intern(c.next());
                n.type = pool.intern(c.next());
                n.form = pool.intern(c.next());
                n.collection = pool.intern(c.next());
                n.traits = pool.intern(c.next());
                n.habitat = pool.intern(c.next());
                n.region = pool.intern(c.next());
                n.height = parseNum(c.next());
                n.width = parseNum(c.next());
                n.count = parseNum(c.next());
                n.leaf = pool.intern(c.next());
                n.tips = pool.intern(c.next());
                n.id = parseNum(c.next());
                n.seed = parseNum(c.next());
            } else {
                for (int i = 0; i < 16; i++) c.next();
            }
            if (parseBool(c.next())) {
                p.hasFlower = true;
                FlowerSpec& f = p.flower;
                f.present = true;
                f.size = parseNum(c.next(), 1.0);
                f.per = parseNum(c.next(), 0.5);
                f.hair = parseNum(c.next());
                f.core = parseNum(c.next());
                f.f = parseNum(c.next());
                f.r = parseNum(c.next());
                f.from = parseNum(c.next());
                f.taper = parseNum(c.next());
                f.shrink = parseNum(c.next());
                f.bare = parseNum(c.next());
                f.light = parseNum(c.next());
                f.apex = parseNum(c.next());
                f.cover = parseNum(c.next());
                f.girth = parseNum(c.next());
                f.shade = parseNum(c.next());
                f.stem = parseNum(c.next());
                f.stemWidth = parseNum(c.next());
                f.hasHairs = parseBool(c.next());
                f.hairs[0] = parseNum(c.next());
                f.hairs[1] = parseNum(c.next());
                f.hasN = parseBool(c.next());
                f.n[0] = parseNum(c.next());
                f.n[1] = parseNum(c.next());
                f.hasAlong = parseBool(c.next());
                f.along[0] = parseNum(c.next());
                f.along[1] = parseNum(c.next());
                f.hasApexAt = parseBool(c.next());
                f.apexAt[0] = parseNum(c.next());
                f.apexAt[1] = parseNum(c.next());
                f.hasSides = parseBool(c.next());
                f.sides[0] = parseNum(c.next());
                f.sides[1] = parseNum(c.next());
                f.pose = pool.intern(c.next());
                f.kind = pool.intern(c.next());
                f.head = pool.intern(c.next());
                f.profile = pool.intern(c.next());
                f.colour = pool.intern(c.next());
                f.stalk = pool.intern(c.next());
                f.shadeCount = static_cast<int>(parseNum(c.next()));
                for (int i = 0; i < 3; i++) f.shades[i] = pool.intern(c.next());
                f.scale[0] = parseNum(c.next(), 1.0);
                f.scale[1] = parseNum(c.next(), 1.0);
            }
            (void)c.done();
        }

        // ── The decoded catalog ─────────────────────────────────────────────

        struct Catalog {
            StringPool pool;
            std::vector<Recipe> recipes;
            std::vector<Profile> profiles;
            std::vector<Recipe> mineralRecipes;
        };

        void decodeRecipeChunks(Catalog& cat) {
            for (unsigned chunk = 0; chunk < detail::kCatalogRecipeChunkCount; chunk++) {
                const std::string_view blob(detail::kCatalogRecipeChunks[chunk]);
                size_t pos = 0;
                while (pos < blob.size()) {
                    size_t nl = blob.find('\n', pos);
                    if (nl == std::string_view::npos) nl = blob.size();
                    const std::string_view line = blob.substr(pos, nl - pos);
                    pos = nl + 1;
                    if (line.empty()) continue;
                    Recipe r;
                    decodeRecipe(line, cat.pool, r);
                    if (r.asset == Asset::Mineral) cat.mineralRecipes.push_back(r);
                    cat.recipes.push_back(r);
                }
            }
        }

        void decodeProfileChunks(Catalog& cat) {
            for (unsigned chunk = 0; chunk < detail::kCatalogProfileChunkCount; chunk++) {
                const std::string_view blob(detail::kCatalogProfileChunks[chunk]);
                size_t pos = 0;
                while (pos < blob.size()) {
                    size_t nl = blob.find('\n', pos);
                    if (nl == std::string_view::npos) nl = blob.size();
                    const std::string_view line = blob.substr(pos, nl - pos);
                    pos = nl + 1;
                    if (line.empty()) continue;
                    Profile p;
                    decodeProfile(line, cat.pool, p);
                    if (p.hasFlower) detail::fillFlowerExtra(p.species, p.flower);
                    cat.profiles.push_back(p);
                }
            }
        }

        const Catalog& catalog() {
            static const Catalog c = [] {
                Catalog table;
                table.recipes.reserve(2400);
                table.profiles.reserve(2400);
                decodeRecipeChunks(table);
                decodeProfileChunks(table);
                // The generated table is sorted by species name (byte order).
                std::sort(table.recipes.begin(), table.recipes.end(),
                          [](const Recipe& a, const Recipe& b) {
                              return std::string_view(a.species) < std::string_view(b.species);
                          });
                std::sort(table.profiles.begin(), table.profiles.end(),
                          [](const Profile& a, const Profile& b) {
                              return std::string_view(a.species) < std::string_view(b.species);
                          });
                std::sort(table.mineralRecipes.begin(), table.mineralRecipes.end(),
                          [](const Recipe& a, const Recipe& b) {
                              return std::string_view(a.species) < std::string_view(b.species);
                          });
                return table;
            }();
            return c;
        }

        template <typename T>
        const T* findBySpecies(const std::vector<T>& list, std::string_view species) {
            const auto it = std::lower_bound(
                list.begin(), list.end(), species,
                [](const T& row, std::string_view name) { return std::string_view(row.species) < name; });
            if (it == list.end() || std::string_view(it->species) != species) return nullptr;
            return &*it;
        }
    }  // namespace

    double CoverExtras::num(const char* key, double fallback) const {
        for (const auto& [k, v] : numbers) {
            if (std::strcmp(k, key) == 0) return v;
        }
        return fallback;
    }

    const char* CoverExtras::str(const char* key) const {
        for (const auto& [k, v] : strings) {
            if (std::strcmp(k, key) == 0) return v;
        }
        return nullptr;
    }

    bool CoverExtras::has(const char* key) const {
        for (const auto& [k, v] : numbers) {
            if (std::strcmp(k, key) == 0) return true;
        }
        for (const auto& [k, v] : strings) {
            if (std::strcmp(k, key) == 0) return true;
        }
        return false;
    }

    const Recipe* recipeFind(std::string_view species) {
        return findBySpecies(catalog().recipes, species);
    }

    const Profile* profileFind(std::string_view species) {
        return findBySpecies(catalog().profiles, species);
    }

    std::span<const Recipe> recipeList() {
        const Catalog& c = catalog();
        return std::span<const Recipe>(c.recipes);
    }

    std::span<const Profile> profileList() {
        const Catalog& c = catalog();
        return std::span<const Profile>(c.profiles);
    }

    const Recipe* mineralRecipeFind(std::string_view species) {
        const Recipe* recipe = findBySpecies(catalog().mineralRecipes, species);
        return recipe;
    }

    std::span<const Recipe> mineralRecipeList() {
        const Catalog& c = catalog();
        return std::span<const Recipe>(c.mineralRecipes);
    }
}  // namespace engine::proctree
