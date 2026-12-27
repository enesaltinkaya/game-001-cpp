#include "procedural/tree/ProcThreeTreeInternal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

namespace engine::proctree::detail {
    namespace {
        inline bool same(const char* a, const char* b) {
            return a != nullptr && b != nullptr && std::strcmp(a, b) == 0;
        }

        inline double clamp01(double x) { return math::jsClamp01(x); }
        inline double smooth01(double x) {
            x = clamp01(x);
            return x * x * (3.0 - 2.0 * x);
        }
        inline double band(double x, double width) {
            const double f = clamp01(1.0 - std::fabs(x - math::jsRound(x)) / width);
            return f * f * (3.0 - 2.0 * f);
        }
        inline double ridge2(double t) {
            return std::fabs(t - math::jsRound(t)) * 2.0;
        }
        inline double cut(double d, double width) {
            const double t = clamp01(1.0 - std::fabs(d) / width);
            return t * t * (3.0 - 2.0 * t);
        }

        const char* barkTypeKey(BarkType type) {
            switch (type) {
                case BarkType::Furrowed: return "furrowed";
                case BarkType::Paper: return "paper";
                case BarkType::Plate: return "plate";
                case BarkType::Mottled: return "mottled";
                case BarkType::Ringed: return "ringed";
                case BarkType::Fine: return "fine";
                case BarkType::Rainbow: return "rainbow";
                case BarkType::Ironbark: return "ironbark";
                case BarkType::Stringybark: return "stringybark";
                case BarkType::Box: return "box";
                case BarkType::Block: return "block";
                case BarkType::Diamond: return "diamond";
                case BarkType::Cork: return "cork";
                case BarkType::Shaggy: return "shaggy";
                case BarkType::Ribbon: return "ribbon";
                case BarkType::Scroll: return "scroll";
                case BarkType::Smooth: return "smooth";
                case BarkType::Lenticel: return "lenticel";
                case BarkType::Satin: return "satin";
                case BarkType::Spotted: return "spotted";
                case BarkType::Scribbly: return "scribbly";
                case BarkType::Lace: return "lace";
                case BarkType::Scaly: return "scaly";
                case BarkType::Fibrous: return "fibrous";
                case BarkType::Reticulate: return "reticulate";
            }
            return "";
        }

        bool barkIsCoarse(BarkType type) {
            switch (type) {
                case BarkType::Furrowed:
                case BarkType::Plate:
                case BarkType::Ironbark:
                case BarkType::Stringybark:
                case BarkType::Box:
                case BarkType::Block:
                case BarkType::Diamond:
                case BarkType::Cork:
                case BarkType::Shaggy:
                case BarkType::Reticulate:
                case BarkType::Fibrous:
                case BarkType::Scaly:
                    return true;
                default:
                    return false;
            }
        }

        struct EvergreenTypeEntry {
            const char* species;
            const char* barkType;
        };
        const EvergreenTypeEntry kEvergreenTypes[] = {
            {"Coconut Palm", "ringed"},
            {"Canary Island Date Palm", "ringed"},
            {"Date Palm", "ringed"},
            {"Cuban Royal Palm", "fine"},
            {"Chilean Wine Palm", "ringed"},
            {"Bismarck Palm", "ringed"},
            {"California Fan Palm", "ringed"},
            {"Windmill Palm", "fibrous"},
            {"Doum Palm", "ringed"},
            {"Traveller\xE2\x80\x99s Tree", "ringed"},
            {"Dragon's Blood Tree", "fine"},
            {"Joshua Tree", "fibrous"},
            {"Cabbage Tree", "furrowed"},
            {"Quiver Tree", "smooth"},
            {"Tasmanian Tree Fern", "fibrous"},
            {"Silver Tree Fern", "fibrous"},
            {"Italian Cypress", "fibrous"},
            {"Monterey Cypress", "furrowed"},
            {"Monkey Puzzle", "scaly"},
            {"Siberian Fir", "fine"},
            {"English Yew", "fibrous"},
            {"Kauri", "lace"},
            {"Outeniqua Yellowwood", "plate"},
        };
        const char* evergreenBarkType(const char* species) {
            for (const EvergreenTypeEntry& e : kEvergreenTypes)
                if (same(species, e.species)) return e.barkType;
            return nullptr;
        }

        bool isBroadleaf(const char* species) {
            return plantRecordFind("broadleaf", species) != nullptr;
        }

        struct NativeBarkEntry {
            const char* species;
            const char* barkType;
        };
        const NativeBarkEntry kNativeBark[] = {
            {"European Beech", "smooth"},
            {"American Beech", "smooth"},
            {"European Hornbeam", "smooth"},
            {"African Baobab", "smooth"},
            {"Grandidier\xE2\x80\x99s Baobab", "smooth"},
            {"Indian Banyan", "smooth"},
            {"Moreton Bay Fig", "smooth"},
            {"Sacred Fig", "smooth"},
            {"Silk Floss Tree", "smooth"},
            {"Blue Palo Verde", "smooth"},
            {"Fever Tree", "smooth"},
            {"Common Box", "smooth"},
            {"Sugar Maple", "shaggy"},
            {"Silver Maple", "shaggy"},
            {"Red Maple", "lenticel"},
            {"Japanese Maple", "lenticel"},
            {"Tibetan Cherry", "satin"},
            {"Striped Maple", "satin"},
            {"Red Snakebark Maple", "fibrous"},
            {"Paperbark Maple", "scroll"},
            {"Andean Polylepis", "scroll"},
            {"Sweet Chestnut", "reticulate"},
            {"American Elm", "reticulate"},
            {"Black Walnut", "reticulate"},
            {"Northern Red Oak", "reticulate"},
            {"Weeping Willow", "reticulate"},
            {"Eastern Cottonwood", "diamond"},
            {"Small-leaved Lime", "diamond"},
            {"Golden Ash", "diamond"},
            {"Loop-root Mangrove", "box"},
            {"Sycamore Maple", "lace"},
            {"Oriental Plane", "lace"},
            {"American Sycamore", "lace"},
            {"Scribbly Gum", "scribbly"},
            {"Fiddle-leaf Fig", "fine"},
            {"Lancewood", "fine"},
            {"Lilly Pilly", "fine"},
            {"Sweet Orange", "fine"},
            {"Tawa", "fine"},
            {"Apricot Tree", "furrowed"},
            {"Chilean Firebush", "fine"},
            {"Golden Wattle", "fine"},
            {"Golden Chain Tree", "fine"},
            {"Persian Silk Tree", "fine"},
            {"Tualang", "fine"},
            {"Silver Birch", "paper"},
            {"Paper Birch", "paper"},
            {"River Birch", "paper"},
            {"Mountain Birch", "paper"},
            {"Himalayan Birch", "scroll"},
            {"Quaking Aspen", "lenticel"},
            {"Ginkgo", "reticulate"},
            {"Norway Spruce", "scaly"},
            {"Black Spruce", "scaly"},
            {"Norfolk Island Pine", "scaly"},
            {"Paran\xC3\xA1 Pine", "scaly"},
            {"Sitka Spruce", "scaly"},
            {"West Himalayan Spruce", "scaly"},
            {"Wollemi Pine", "scaly"},
            {"Bunya Pine", "scaly"},
            {"Mountain Pine", "scaly"},
            {"White Spruce", "scaly"},
            {"Red Spruce", "scaly"},
            {"Engelmann Spruce", "scaly"},
            {"Serbian Spruce", "scaly"},
            {"Oriental Spruce", "scaly"},
            {"Blue Spruce", "scaly"},
            {"European Larch", "scaly"},
            {"Japanese Larch", "scaly"},
            {"Tamarack", "scaly"},
            {"Western Redcedar", "fibrous"},
            {"Douglas Fir", "furrowed"},
            {"Aleppo Pine", "plate"},
            {"Bald Cypress", "fibrous"},
            {"Dawn Redwood", "fibrous"},
            {"Coast Redwood", "fibrous"},
            {"Giant Sequoia", "fibrous"},
        };
        const char* nativeBark(const char* species) {
            for (const NativeBarkEntry& e : kNativeBark)
                if (same(species, e.species)) return e.barkType;
            return nullptr;
        }

        const char* nativeFinish(const char* type) {
            if (same(type, "smooth")) return "fluted";
            if (same(type, "lenticel")) return "banded";
            if (same(type, "satin")) return "banded";
            if (same(type, "scroll")) return "curled";
            if (same(type, "lace")) return "patchy";
            if (same(type, "spotted")) return "patchy";
            if (same(type, "scribbly")) return "patchy";
            if (same(type, "fine")) return "fine-grain";
            if (same(type, "box")) return "horizontal";
            return nullptr;
        }

        struct FractureProfile {
            double across, along, forks, width, checks, rough;
        };
        struct FractureEntry {
            const char* key;
            FractureProfile profile;
        };
        const FractureEntry kFractures[] = {
            {"Douglas Fir", {10, 3, 26, 0.29, 0.16, 1.18}},
            {"Aleppo Pine", {11, 5, 28, 0.2, 0.66, 1.05}},
            {"Apricot Tree", {15, 9, 23, 0.23, 0.85, 1.0}},
            {"furrowed", {18, 5, 32, 0.235, 0.24, 0.83}},
            {"reticulate", {16, 6, 23, 0.245, 0.28, 0.93}},
            {"diamond", {13, 5, 16, 0.29, 0.24, 0.83}},
            {"plate", {14, 7, 32, 0.235, 0.88, 1.22}},
            {"block", {10, 7, 23, 0.235, 0.91, 1.22}},
            {"cork", {13, 5, 32, 0.29, 0.64, 1.8}},
            {"shaggy", {17, 3, 34, 0.19, 0.24, 0.83}},
        };
        const FractureProfile* fractureProfile(const char* pattern, const char* type) {
            for (const FractureEntry& e : kFractures)
                if (pattern && same(e.key, pattern)) return &e.profile;
            for (const FractureEntry& e : kFractures)
                if (type && same(e.key, type)) return &e.profile;
            return nullptr;
        }

        struct SheetSkin {
            const char* species;
            const char* style;
            double across, along, shed;
            double under[3], lip[3];
            double contrast;
        };
        const SheetSkin kPaperSkin{
            nullptr, "sheet", 5, 4, 0.42, {1.08, 0.9, 0.76}, {1.16, 1.1, 1}, 1.0};
        const SheetSkin kSkins[] = {
            {"Yellow Birch", "curl", 4, 17, 0.42, {0.76, 0.64, 0.48}, {1.24, 1.21, 1.13}, 1.15},
            {"Dahurian Birch", "curl", 4, 11, 0.6, {0.83, 0.6, 0.47}, {1.17, 1.15, 1.12}, 1.3},
            {"Manchurian Birch", "curl", 3, 10, 0.42, {0.98, 0.72, 0.52}, {1.12, 1.1, 1.06}, 0.95},
            {"Broad-leaved Paperbark", "layers", 9, 2, 0.4, {0.98, 0.79, 0.6}, {1.09, 1.09, 1.08}, 1.1},
            {"Narrow-leaved Paperbark", "layers", 11, 2, 0.42, {0.9, 0.78, 0.65}, {1.1, 1.1, 1.08}, 1.1},
            {"Coastal Tea Tree", "layers", 13, 2, 0.45, {0.88, 0.77, 0.66}, {1.1, 1.08, 1.04}, 1.0},
            {"Paperbark Maple", "sheet", 5, 5, 0.38, {0.77, 0.72, 0.72}, {1.24, 1.42, 1.5}, 1.0},
            {"Andean Polylepis", "layers", 10, 3, 0.45, {0.72, 0.58, 0.52}, {1.2, 1.34, 1.4}, 1.3},
            {"Polylepis", "layers", 10, 3, 0.45, {0.74, 0.62, 0.55}, {1.17, 1.28, 1.33}, 1.3},
            {"Polylepis reticulata", "layers", 10, 3, 0.45, {0.74, 0.62, 0.55}, {1.17, 1.28, 1.33}, 1.3},
            {"Polylepis incana", "layers", 10, 3, 0.45, {0.74, 0.62, 0.55}, {1.17, 1.28, 1.33}, 1.3},
            {"Polylepis pauta", "layers", 10, 3, 0.45, {0.74, 0.62, 0.55}, {1.17, 1.28, 1.33}, 1.3},
            {"Strawberry Tree", "layers", 14, 4, 0.42, {1.12, 0.79, 0.62}, {1.08, 1.06, 1.04}, 1.0},
            {"Gumbo Limbo", "sheet", 5, 5, 0.3, {0.62, 0.9, 0.79}, {1.24, 1.42, 1.48}, 1.0},
            {"Amburana cearensis", "sheet", 5, 5, 0.36, {0.9, 1.03, 0.92}, {1.22, 1.35, 1.38}, 1.0},
            {"Gugal", "sheet", 4, 4, 0.4, {0.78, 1.02, 0.8}, {1.17, 1.2, 1.15}, 1.0},
            {"Common Parsley Tree", "sheet", 5, 5, 0.35, {0.87, 0.78, 0.76}, {1.2, 1.26, 1.24}, 1.0},
            {"Blue Thorn", "sheet", 5, 5, 0.38, {0.83, 0.75, 0.61}, {1.13, 1.12, 1.06}, 1.0},
            {"Three-hook Thorn", "sheet", 5, 6, 0.4, {0.78, 0.71, 0.6}, {1.15, 1.13, 1.06}, 1.0},
            {"Paperbark Thorn", "sheet", 6, 5, 0.42, {0.79, 0.72, 0.61}, {1.13, 1.12, 1.06}, 1.0},
            {"Paperbark Albizia", "sheet", 4, 3, 0.45, {1.16, 1.17, 1.16}, {0.87, 0.65, 0.49}, 1.0},
            {"Peeling Plane", "sheet", 4, 3, 0.42, {0.6, 0.47, 0.37}, {1.2, 1.17, 1.1}, 1.0},
            {"Velvet Corkwood", "sheet", 5, 5, 0.27, {0.84, 0.92, 0.75}, {1.12, 1.11, 1.05}, 1.0},
            {"Tall Corkwood", "sheet", 5, 5, 0.38, {0.68, 0.84, 0.58}, {1.17, 1.12, 1}, 1.0},
            {"Glossy-leaved Corkwood", "sheet", 5, 5, 0.3, {0.76, 0.86, 0.68}, {1.16, 1.12, 1.02}, 1.0},
            {"Satin-bark Corkwood", "sheet", 4, 4, 0.25, {0.79, 0.9, 0.7}, {1.1, 1.08, 1.02}, 0.8},
            {"Copper-stem Corkwood", "sheet", 5, 5, 0.45, {0.45, 0.8, 0.72}, {1.2, 1.24, 1.16}, 1.0},
            {"African Myrrh", "sheet", 5, 5, 0.27, {0.77, 0.86, 0.68}, {1.15, 1.12, 1.07}, 0.8},
            {"K\xC4\x81nuka", "layers", 12, 2, 0.6, {0.66, 0.56, 0.48}, {1.32, 1.3, 1.24}, 1.7},
            {"Mountain Holly", "layers", 8, 6, 0.5, {0.82, 0.76, 0.68}, {1.2, 1.2, 1.18}, 1.35},
            {"Green Corkwood", "sheet", 7, 7, 0.62, {0.83, 0.98, 0.73}, {1.7, 1.33, 1.12}, 1.0},
            {"Kawaka", "layers", 9, 2, 0.36, {1.2, 0.78, 0.52}, {1.1, 1.12, 1.12}, 1.1},
            {"Pāhautea", "layers", 11, 2, 0.4, {1.02, 0.74, 0.6}, {1.16, 1.2, 1.2}, 1.15},
            {"Hall’s Tōtara", "layers", 13, 5, 0.36, {0.94, 0.68, 0.56}, {1.1, 1.12, 1.1}, 0.9},
        };
        const SheetSkin* sheetSkin(const char* type, const char* species) {
            if (!same(type, "scroll") || same(species, "Himalayan Birch")) return nullptr;
            for (const SheetSkin& s : kSkins)
                if (same(species, s.species)) return &s;
            return &kPaperSkin;
        }

        struct GumSkin {
            const char* species;
            const char* type;
            double across, along, contrast, warm, cool;
            const char* style;
        };
        const GumSkin kGumSkins[] = {
            {"River Red Gum", "spotted", 6, 3, 0.41, 0.132, 0.132, "sheet"},
            {"Blakely\xE2\x80\x99s Red Gum", "spotted", 6, 3, 0.42, 0.077, 0.136, "sheet"},
            {"Snow Gum", "spotted", 7, 2, 0.44, 0.015, 0.09, "sheet"},
            {"Sydney Red Gum", "spotted", 5, 4, 0.4, 0.07, 0.12, "sheet"},
            {"Spotted Gum", "spotted", 12, 7, 0.2, 0.02, 0.06, "spots"},
            {"Ghost Gum", "spotted", 5, 2, 0.06, 0.017, 0.028, "powder"},
            {"Scribbly Gum", "scribbly", 6, 4, 0.16, 0.025, 0.06, "gallery"},
            {"Mountain Grey Gum", "spotted", 6, 3, 0.42, 0.077, 0.136, "sheet"},
            {"Sugar Gum", "lace", 6, 3, 0.5, 0.1, 0.15, "sheet"},
            {"Karri", "spotted", 4, 2, 0.42, 0.164, 0.14, "sheet"},
            {"Salmon Gum", "satin", 5, 2, 0.24, 0.05, 0.075, "sheet"},
            {"Lemon-scented Gum", "smooth", 5, 3, 0.19, 0.065, 0.07, "sheet"},
            {"Mountain Gum", "smooth", 5, 3, 0.19, 0.065, 0.07, "sheet"},
            {"Yellow Gum", "smooth", 5, 3, 0.19, 0.065, 0.07, "sheet"},
            {"Wandoo", "smooth", 6, 3, 0.3, 0.095, 0.078, "sheet"},
            {"Forest Red Gum", "mottled", 6, 3, 0.47, 0.115, 0.126, "sheet"},
        };
        const GumSkin* gumSkin(const char* type, const char* species) {
            for (const GumSkin& skin : kGumSkins) {
                if (same(species, skin.species) && same(type, skin.type)) return &skin;
            }
            return nullptr;
        }

        constexpr int kGallerySize = 1024;
        std::vector<float> gumGalleries(uint32_t seed) {
            std::vector<float> mask(
                static_cast<size_t>(kGallerySize) * kGallerySize, 0.0f);
            JsRandom rand(seed + 5167u);
            auto wrap = [](int i) {
                return ((i % kGallerySize) + kGallerySize) % kGallerySize;
            };
            for (int i = 0; i < 34; i++) {
                double x = rand() * kGallerySize, y = rand() * kGallerySize;
                double heading = rand() * 2.0 * math::kPi;
                const double turn = (rand() - 0.5) * 0.004;
                const double wave = 26.0 + 34.0 * rand();
                const double sweep = 0.75 + 0.5 * rand();
                const double length = 380.0 + 620.0 * rand();
                const double phase = rand() * 6.28;
                for (double s = 0.0; s < length; s += 0.7) {
                    heading += turn + (rand() - 0.5) * 0.09;
                    const double swing =
                        sweep * (0.5 + s / length) *
                        std::sin((s / wave) * 2.0 * math::kPi + phase +
                                 2.0 * std::sin(s / 71.0));
                    x += 0.7 * std::cos(heading + swing * 1.3);
                    y += 0.7 * std::sin(heading + swing * 1.3);
                    const double radius = 1.0 + (0.7 * s) / length;
                    const int a = static_cast<int>(std::floor(x));
                    const int b = static_cast<int>(std::floor(y));
                    for (int j = b - 2; j <= b + 2; j++) {
                        for (int k = a - 2; k <= a + 2; k++) {
                            const double ink = clamp01(
                                radius + 0.5 -
                                std::hypot(k + 0.5 - x, j + 0.5 - y));
                            const size_t at = static_cast<size_t>(wrap(j)) * kGallerySize +
                                              wrap(k);
                            mask[at] = static_cast<float>(
                                math::jsMax(static_cast<double>(mask[at]), ink));
                        }
                    }
                }
            }
            return mask;
        }

        void shedGumBark(BarkSample& s, NoiseSource& noise, double u, double v,
                         const GumSkin& skin, const std::vector<float>& trails,
                         double grooveScale, double grooveDepth) {
            auto period = [grooveScale](double n) {
                return math::jsMax(2.0, math::jsRound(n / grooveScale));
            };
            const double nx = period(skin.across), ny = period(skin.along);
            const bool sheet = same(skin.style, "sheet");
            const double drift = s.drift, grain = s.grain, chip = s.chip, grit = s.grit;
            const double x = u + 0.058 * drift + 0.018 * grain + 0.008 * chip;
            const double y = v + 0.074 * grain + 0.028 * chip;
            const double breakup = smooth01(0.46 + 1.23 * drift + 0.24 * grain);
            const double age =
                (0.64 - 0.3 * breakup) * noise.noise(x, y, nx, ny) +
                (0.36 + 0.3 * breakup) * noise.noise(x, y, nx * 2.0, ny * 2.0) +
                0.052 * chip + 0.024 * grit;
            const double bandValue =
                0.41 * smooth01((age - 0.33) * 19.0) +
                0.38 * smooth01((age - 0.55) * 23.0) +
                0.21 * smooth01((age - 0.71) * 26.0);
            const double peel = std::min(
                std::min(std::fabs(age - 0.35), std::fabs(age - 0.57)),
                std::fabs(age - 0.73));
            const double edge =
                smooth01(1.0 - 30.0 * peel) *
                smooth01(0.7 + 0.9 * grain + 0.75 * chip);
            const double seam =
                noise.noise(x, y, nx * 4.0,
                            math::jsMax(2.0, math::jsRound(ny / 2.0))) +
                0.13 * grain;
            const double ribbon =
                sheet ? smooth01((seam - 0.72) * 12.0) *
                            smooth01(0.75 + 1.5 * drift)
                      : 0.0;
            const double lip = ribbon * smooth01(1.0 - std::fabs(seam - 0.78) * 17.0);
            const double powder = same(skin.style, "powder")
                                      ? smooth01(0.52 + 0.74 * chip + 0.58 * grit +
                                                 0.3 * drift)
                                      : 0.0;
            double gallery = 0.0;
            if (same(skin.style, "gallery")) {
                const int col = static_cast<int>(
                    std::floor((u - std::floor(u)) * kGallerySize));
                const int row = static_cast<int>(
                    std::floor((v - std::floor(v)) * kGallerySize));
                gallery = trails[static_cast<size_t>(row) * kGallerySize + col];
            }
            const double spot = same(skin.style, "spots")
                                    ? smooth01((0.62 * noise.noise(x, y, nx, ny) +
                                                0.38 * noise.noise(x, y, nx * 3.0, ny * 3.0) +
                                                0.06 * chip - 0.57) *
                                               26.0)
                                    : 0.0;
            s.groove = skin.contrast * (edge * 0.26 + 0.21 * ribbon) + 0.1 * gallery;
            s.relief = s.scar + grooveDepth *
                (0.029 * drift + 0.016 * grain +
                 skin.contrast * (0.081 * bandValue + 0.086 * edge + 0.17 * lip -
                                  0.038 * ribbon) -
                 0.015 * gallery + 0.05 * spot + 0.021 * powder);
            s.stain = skin.contrast *
                          (bandValue - 0.5 - 0.1 * edge - 0.12 * ribbon) -
                      0.3 * gallery - 0.44 * spot + 0.043 * powder;
            s.fleck = same(skin.style, "spots") ? spot : bandValue;
            s.ink = gallery;
            s.peelRoughness =
                0.13 * bandValue + 0.12 * powder + 0.046 * ribbon;
            s.hasStain = true;
        }

        struct FlakeTone {
            const char* species;
            double tones[3][3];
        };
        const FlakeTone kFlaked[] = {
            {"Lacebark Pine", {{0.86, 0.95, 0.77}, {1.2, 1.28, 1.34}, {0.94, 0.82, 0.83}}},
            {"Chinese Elm", {{0.86, 0.9, 0.9}, {1.24, 1.0, 0.76}, {0.93, 1.0, 0.94}}},
            {"Chinese Zelkova", {{0.87, 0.9, 0.9}, {1.24, 0.98, 0.77}, {0.96, 1.0, 0.98}}},
            {"Japanese Stewartia", {{0.85, 0.86, 0.9}, {1.25, 1.03, 0.84}, {1.02, 0.84, 0.72}}},
            {"Guava", {{0.94, 0.9, 0.85}, {1.05, 1.16, 1.02}, {1.1, 0.97, 0.83}}},
            {"Strawberry Guava", {{0.94, 0.9, 0.85}, {1.05, 1.16, 1.02}, {1.1, 0.97, 0.83}}},
            {"Chinese Quince", {{0.88, 0.9, 0.86}, {1.19, 1.1, 0.84}, {0.88, 1.0, 0.8}}},
            {"Leopard Tree", {{0.76, 0.78, 0.76}, {1.14, 1.12, 1.05}, {0.98, 0.98, 0.91}}},
            {"Commiphora leptophloeos", {{1.13, 0.94, 0.78}, {0.84, 1.03, 0.82}, {1.02, 0.94, 0.8}}},
            {"Queensland Kauri", {{1.28, 1.29, 1.36}, {1.32, 1.12, 0.94}, {1.42, 1.37, 1.35}}},
            {"Dahurian Birch", {{1.27, 1.31, 1.33}, {0.6, 0.48, 0.42}, {1.06, 0.95, 0.87}}},
            {"Ant Tree", {{1.3, 1.31, 1.3}, {1.62, 1.55, 1.38}, {1.44, 1.42, 1.36}}},
            {"White Kirkia", {{0.9, 0.9, 0.9}, {1.1, 1.08, 1.03}, {0.99, 0.98, 0.95}}},
        };
        const FlakeTone kPlanes[] = {
            {"American Sycamore", {{0.62, 0.56, 0.52}, {1.08, 1.1, 1.14}, {0.92, 0.9, 0.84}}},
            {"Oriental Plane", {{0.72, 0.7, 0.64}, {1.32, 1.27, 1.06}, {1.02, 1.03, 0.9}}},
            {"Sycamore Maple", {{0.9, 0.91, 0.92}, {1.17, 1.02, 0.91}, {1.02, 1.0, 0.97}}},
        };
        const double kFlakes[3][3] = {
            {0.87, 0.88, 0.89}, {1.13, 1.1, 1.04}, {1.01, 0.97, 0.92}};

        bool flakeBark(BarkSample& s, NoiseSource& noise, double u, double v,
                       const char* typeKey, const Recipe& p, double grooveScale,
                       double grooveDepth) {
            const FlakeTone* plane =
                same(typeKey, "lace") ? nullptr : nullptr;
            (void)plane;
            const bool isPlane = same(typeKey, "lace") &&
                                 (same(p.species, "American Sycamore") ||
                                  same(p.species, "Oriental Plane") ||
                                  same(p.species, "Sycamore Maple"));
            if (!same(typeKey, "mottled") && !isPlane) return false;
            const double* tones[3] = {kFlakes[0], kFlakes[1], kFlakes[2]};
            if (isPlane) {
                for (const FlakeTone& ft : kPlanes) {
                    if (same(p.species, ft.species)) {
                        tones[0] = ft.tones[0];
                        tones[1] = ft.tones[1];
                        tones[2] = ft.tones[2];
                        break;
                    }
                }
            } else {
                for (const FlakeTone& ft : kFlaked) {
                    if (same(p.species, ft.species)) {
                        tones[0] = ft.tones[0];
                        tones[1] = ft.tones[1];
                        tones[2] = ft.tones[2];
                        break;
                    }
                }
            }
            auto period = [&](double n) {
                return math::jsMin(
                    239.0,
                    math::jsMax(2.0, math::jsRound(
                                        n / (isPlane ? 0.8
                                                     : (grooveScale != 0.0 ? grooveScale : 1.0)))));
            };
            const double depth = isPlane ? 1.0 : (grooveDepth != 0.0 ? grooveDepth : 1.0);
            const double drift = s.drift, grain = s.grain, chip = s.chip, grit = s.grit;
            const double scar = s.scar;
            const double x = u + 0.024 * drift + 0.017 * grain + 0.011 * chip;
            const double y = v + 0.021 * grain + 0.013 * chip;
            const double age =
                0.5 * noise.noise(x, y, period(6.0), period(5.0)) +
                0.35 * noise.noise(x, y, period(15.0), period(12.0)) +
                0.15 * noise.noise(x, y, period(31.0), period(25.0)) +
                0.07 * chip + 0.05 * grit;
            const double fresh = smooth01((age - 0.565) * 34.0);
            const double worn = smooth01((age - 0.45) * 30.0) * (1.0 - fresh);
            const double rim =
                math::jsMax(smooth01(1.0 - std::fabs(age - 0.565) * 46.0),
                            0.7 * smooth01(1.0 - std::fabs(age - 0.45) * 52.0));
            const double lip = smooth01(1.0 - std::fabs(age - 0.541) * 50.0);
            const double seam =
                smooth01(1.0 - 7.0 * noise.cells(x, y, period(13.0), period(11.0))) *
                (1.0 - fresh) * clamp01(0.3 + 2.0 * grain);
            s.groove = clamp01(0.42 * rim + 0.33 * seam);
            s.relief = scar + depth * (0.13 * (1.0 - fresh) - 0.05 * worn +
                                       0.08 * lip + 0.05 * chip - 0.17 * rim - 0.1 * seam);
            s.stain = 0.12 * drift + 0.09 * chip + 0.05 * lip - 0.1 * rim;
            s.hasStain = true;
            s.fleck = 0.0;
            const double old = 1.0 - worn - fresh;
            for (int c = 0; c < 3; c++) {
                s.tint[c] = old * tones[0][c] + fresh * tones[1][c] + worn * tones[2][c];
            }
            s.hasTint = true;
            s.peelRoughness = -0.1 * fresh;
            return true;
        }

        double lenses(NoiseSource& noise, double u, double v, double cols, double rows,
                      double density) {
            const double x = u * cols, y = v * rows;
            const double i = std::floor(x), j = std::floor(y);
            const double id = i - cols * std::floor(i / cols) +
                              cols * (j - rows * std::floor(j / rows));
            auto rand = [&](int k) {
                return noise.noise(
                    std::fmod(id, 241.0) / 241.0,
                    (k * 7.0 + std::floor(id / 241.0)) / 239.0, 241.0, 239.0);
            };
            if (rand(1) > density) return 0.0;
            const double half = 0.17 + 0.29 * std::pow(rand(2), 1.2);
            const double dx =
                (x - i - half - 0.03 - (0.94 - 2.0 * half) * rand(3)) / half;
            const double dy =
                (y - j - 0.36 - 0.28 * rand(4)) / (0.13 + 0.17 * rand(5));
            return smooth01(1.9 * (1.0 - dx * dx - std::fabs(dy)));
        }

        double marks(NoiseSource& noise, double u, double v, double cols, double rows,
                     double density, bool diamond = false) {
            const double x = u * cols, y = v * rows;
            const double i = std::floor(x), j = std::floor(y);
            const double id = i - cols * std::floor(i / cols) +
                              cols * (j - rows * std::floor(j / rows));
            auto rand = [&](int k) {
                return noise.noise(
                    std::fmod(id, 241.0) / 241.0,
                    (k * 11.0 + 5.0 + std::floor(id / 241.0)) / 239.0, 241.0, 239.0);
            };
            if (rand(1) > density) return 0.0;
            const double half = 0.2 + 0.27 * rand(2);
            const double dx =
                std::fabs(x - i - half - 0.02 - (0.96 - 2.0 * half) * rand(3)) / half;
            const double dy =
                std::fabs(y - j - half - 0.02 - (0.96 - 2.0 * half) * rand(4)) / half;
            return math::jsMax(0.0, 1.0 - (diamond ? dx + dy : std::sqrt(dx * dx + dy * dy)));
        }

        void fractures(BarkSample& s, NoiseSource& noise, const char* typeKey,
                       const char* pattern, double grooveScale, double depth) {
            auto period2 = [grooveScale](double n) {
                return math::jsMin(255.0, math::jsMax(2.0, math::jsRound(n / grooveScale)));
            };
            const bool block = same(typeKey, "block");
            const bool cork = same(typeKey, "cork");
            const bool shag = same(typeKey, "shaggy");
            const bool net = same(typeKey, "reticulate");
            const bool diamond = same(typeKey, "diamond");
            const FractureProfile* profile = fractureProfile(pattern, typeKey);
            if (!profile) return;
            const double splitWidth = profile->width;
            const double checks = profile->checks;
            const double rough = profile->rough;
            const double columns = period2(profile->across);
            const double forks = period2(profile->forks);
            const bool ginkgo = same(pattern, "Ginkgo");
            const double length = period2(ginkgo ? 9.0 : profile->along);
            const bool redOak = same(pattern, "Northern Red Oak");

            const double x = s.x, y = s.y;
            const double grain = s.grain, chip = s.chip, grit = s.grit;
            const double face = s.face, drift = s.drift;
            const double splinter = noise.noise(x, y, 83.0, 14.0) - 0.5;
            const double ragged = rough * (0.15 * chip + 0.078 * grit + 0.16 * splinter);
            const double bend = noise.noise(x, y, columns, length) - 0.5;
            const double lean = diamond ? 3.0 * y : net ? 2.0 * y : 0.0;
            const double axis = x * columns + 0.94 * bend + ragged + lean + 0.33 * grain;
            const double gap = std::fabs(axis - math::jsRound(axis));
            const double width =
                splitWidth * (1.13 + 0.78 * grain + 0.52 * chip + 0.6 * splinter);
            const double open = clamp01(0.78 + 1.55 * (face - 0.5) + 0.75 * chip);
            const double seam = cut(gap, width) * open;
            const double lip = cut(gap - width, width) * open;
            const double fork =
                x * forks - lean + 1.54 * grain - 0.83 * bend + ragged;
            const double branch =
                cut(ridge2(fork), diamond ? 0.53 : 0.41) *
                clamp01((diamond || net ? 0.8 : 0.54) - 1.23 * (face - 0.5) + 0.62 * chip);
            const double cross =
                noise.noise(x, y + 0.016 * bend, columns, block ? 19.0 : 32.0) +
                0.097 * grit + 0.09 * splinter;
            const double check =
                cut(cross - 0.48, block ? 0.15 : 0.105) *
                clamp01((block ? 0.82 : 0.64) + 1.08 * chip - 0.63 * grain);
            const double split = math::jsMax(
                seam, math::jsMax((diamond || net ? 0.97 : 0.63) * branch, checks * check));
            const double splinters =
                cut(splinter + 0.19 * grit, 0.127) * clamp01(0.5 + grain + chip);
            const double channel =
                clamp01(split + (cork ? 0.42 : 0.2) * splinters);
            const double lift =
                (shag ? 0.43 : 0.18) * lip + 0.23 * splinter + 0.19 * bend +
                0.17 * rough * chip;
            s.edge = gap;
            s.groove = channel;
            s.relief = s.scar + depth * (lift + 0.18 * (face - 0.5) - 0.64 * channel);
            s.stain = 0.17 * grain + 0.12 * drift +
                      (redOak ? 0.34 * lip : ginkgo ? 0.21 * bend : 0.12 * splinter) +
                      (block ? 0.23 * (cross - 0.5) : 0.0);
            s.hasStain = true;
            s.fleck = shag ? lip : check * checks;
            if (same(pattern, "Douglas Fir")) {
                s.relief += depth * (0.17 * lip - 0.21 * seam);
                s.fleck = clamp01(lip + 0.45 * branch);
                s.stain += 0.17 * lip - 0.18 * seam;
            }
        }

        struct SocketSite {
            double x, y, size, slant, stretch;
        };
        std::vector<SocketSite> sockets(NoiseSource& noise, double amount) {
            std::vector<SocketSite> sites;
            sites.reserve(12);
            for (int j = 0; j < 3; j++) {
                for (int i = 0; i < 4; i++) {
                    auto rand = [&](int k) {
                        return noise.noise((i + k * 5.0) / 89.0,
                                           (j + k * 7.0) / 67.0, 89.0, 67.0);
                    };
                    const double radius =
                        (0.38 + 0.62 * rand(4)) * smooth01((amount - rand(1)) * 6.0);
                    sites.push_back({0.36 + rand(2) * 0.28,
                                     0.38 + rand(3) * 0.24,
                                     radius,
                                     (rand(5) - 0.5) * 0.7,
                                     0.81 + rand(6) * 0.34});
                }
            }
            return sites;
        }

        void sheetBark(BarkSample& s, NoiseSource& noise, double origU, double origV,
                       const char* typeKey, const Recipe& p, double grooveScale,
                       double grooveDepth) {
            const SheetSkin* skin = sheetSkin(typeKey, p.species);
            if (!skin) return;
            auto period2 = [grooveScale](double n) {
                return math::jsMin(239.0, math::jsMax(2.0, math::jsRound(n / grooveScale)));
            };
            const double depth = grooveDepth;
            const bool curl = same(skin->style, "curl");
            const bool layers = same(skin->style, "layers");
            const double nx = period2(skin->across);
            const double ny = period2(skin->along);
            const double drift = s.drift, grain = s.grain, chip = s.chip;
            const double grit = s.grit, scar = s.scar;
            const double x = origU + 0.022 * drift + 4e-3 * chip;
            const double y = origV + 0.012 * drift + 4e-3 * chip;
            const double ragged = 0.18 * chip + 0.09 * grit;
            double phase, reach;
            if (layers) {
                phase = nx * x + 1.7 * (noise.noise(x, y, nx, ny * 2.0) - 0.5) +
                        0.9 * grain + 1.4 * ragged;
                reach = noise.noise(x, y, nx, ny * 4.0);
            } else if (curl) {
                phase = ny * y + 1.7 * (noise.noise(x, y, nx, ny) - 0.5) +
                        0.8 * grain + 1.2 * ragged;
                reach = noise.noise(x, y, nx * 2.0, ny);
            } else {
                const double age = 0.7 * noise.noise(x, y, nx, ny) +
                                   0.3 * noise.noise(x, y, nx * 3.0, ny * 3.0);
                phase = ny * y + 3.4 * (age - 0.5) + 1.1 * grain + 1.7 * ragged;
                reach = noise.noise(x, y, nx * 2.0, ny * 2.0);
            }
            const double step = phase - std::floor(phase);
            const double torn = smooth01((reach - 1.0 + skin->shed +
                                          (curl ? 0.14 : layers ? 0.33 : 0.2) +
                                          0.4 * chip) * 7.0);
            const double edge = torn * smooth01(1.0 - step * (layers ? 9.0 : 11.0));
            const double bright =
                torn * smooth01(1.0 - std::fabs(step - (layers ? 0.86 : 0.9)) *
                                          (layers ? 9.0 : 12.0));
            const double bare =
                torn * smooth01((layers ? 1.05 : 1.25) - step * 1.6) *
                (0.6 + 0.6 * noise.noise(x, y, nx, ny));
            double pores;
            if (curl) {
                pores = lenses(noise, origU + 0.01 * grain, origV + 7e-3 * drift,
                               period2(9.0), period2(46.0), 0.55);
            } else if (layers) {
                pores = 0.0;
            } else {
                pores = 0.42 * lenses(noise, origU, origV + 7e-3 * drift,
                                      period2(11.0), period2(41.0), 0.3);
            }
            const double film =
                noise.noise(origU, y, 4.0, period2(curl ? 53.0 : 37.0)) - 0.5;
            const double lamina =
                layers ? noise.noise(x + 0.01 * chip, y, period2(67.0), 6.0) - 0.5 : 0.0;
            const double bloom = noise.noise(x, y, 9.0, 7.0) - 0.5;
            const double pane =
                curl || layers
                    ? 0.0
                    : smooth01((noise.noise(x, y, nx, ny * 2.0) + 0.16 * chip +
                                0.1 * grit - 0.56) * 13.0);
            s.groove = clamp01(skin->contrast * (0.74 * edge + 0.13 * bare) + 0.3 * pores);
            s.relief = scar + depth * (skin->contrast *
                                           (0.19 * torn * step + 0.17 * bright - 0.3 * edge) +
                                       0.045 * film + 0.24 * lamina + 0.05 * grain -
                                       0.05 * pores);
            s.stain = 0.12 * bloom + 0.07 * pane + 0.09 * film + 0.2 * lamina -
                      0.24 * edge * skin->contrast -
                      (curl ? 0.27 : 0.16) * pores;
            s.hasStain = true;
            s.fleck = 0.0;
            for (int c = 0; c < 3; c++) {
                s.tint[c] = 1.0 + skin->contrast *
                                      (math::jsMax(bare, 0.6 * pane) * (skin->under[c] - 1.0) +
                                       bright * (skin->lip[c] - 1.0));
            }
            s.hasTint = true;
            s.peelRoughness = 0.06 * bright - 0.11 * bare;
        }

        struct CaneSkin {
            const char* species;
            double rows;
            double weak;
        };
        const CaneSkin kCaneSkins[] = {
            {"Açaí Palm", 22, 0.8},
            {"Solitary Açaí Palm", 22, 0.8},
            {"Walking Palm", 17, 0.8},
            {"Iriartea deltoidea", 15, 0.8},
            {"Oenocarpus bataua", 15, 0.9},
            {"Quindío Wax Palm", 12, 1},
            {"Ceroxylon vogelianum", 16, 1},
            {"Peach Palm", 22, 0.9},
            {"Bactris major", 27, 0.9},
            {"Geonoma schottiana", 34, 0.8},
            {"Geonoma undata", 30, 0.8},
            {"Golden Cane Palm", 22, 0.8},
            {"Madagascar Cane Palm", 22, 0.8},
            {"Chrysalidocarpus decipiens", 19, 0.7},
            {"Baron’s Palm", 18, 0.8},
            {"Large-leaved Dragon Tree", 46, 0.55},
        };
        bool caneBark(BarkSample& s, NoiseSource& noise, double u, double v,
                      const char* typeKey, const Recipe& p, double grooveScale,
                      double grooveDepth) {
            if (!same(typeKey, "ringed")) return false;
            const CaneSkin* skin = nullptr;
            for (const CaneSkin& entry : kCaneSkins)
                if (same(p.species, entry.species)) {
                    skin = &entry;
                    break;
                }
            if (skin == nullptr) return false;
            const double rows = math::jsMin(
                239.0, math::jsMax(2.0, math::jsRound(skin->rows / grooveScale)));
            const double depth = grooveDepth;
            const double drift = s.drift, grain = s.grain, chip = s.chip;
            const double grit = s.grit;
            const double ring =
                rows * v + 0.16 * drift + 0.045 * grain + 0.016 * chip;
            const double step = ring - std::floor(ring);
            const double near = math::jsMin(step, 1.0 - step);
            const double width =
                0.05 + 0.045 * noise.noise(u, v, 5.0, rows);
            const double scar = smooth01(1.0 - near / width);
            const double collar =
                smooth01(1.0 - std::fabs(step - 0.17) * 9.0);
            const double checks =
                noise.noise(u + 0.004 * grain, v, 71.0, rows) - 0.5;
            const double bloom = noise.noise(u, v, 7.0, 5.0) - 0.5;
            s.groove = clamp01(skin->weak * 0.62 * scar);
            s.relief = depth * (0.12 * collar - 0.2 * scar + 0.05 * checks +
                                0.03 * grain);
            s.stain = -0.32 * skin->weak * scar + 0.1 * collar +
                      0.17 * bloom + 0.1 * checks + 0.05 * chip +
                      0.04 * grit;
            s.fleck = 0.0;
            s.hasStain = true;
            return true;
        }

        void structure(BarkSample& s, NoiseSource& noise, double origU, double origV,
                       const Recipe& p, const char* typeKey, const char* pattern,
                       double grooveScale, double grooveDepth, const char* treatment) {
            auto period2 = [grooveScale](double n) {
                return math::jsMin(255.0, math::jsMax(2.0, math::jsRound(n / grooveScale)));
            };
            const double depth = grooveDepth;
            const double x = s.x, y = s.y;
            const double chip = s.chip, grain = s.grain, grit = s.grit;
            const double face = s.face, drift = s.drift;
            const double w = period2(13.0), h = period2(9.0);
            const double u = x * w, v = y * h;
            double channel = 0.0, lift = 0.0, stain = 0.0, fleck = 0.0;
            const char* tr = treatment ? treatment : "";
            const bool warty = same(p.species, "Operculicarya pachypus");
            if (same(typeKey, "cork") && warty) {
                // Rounded knobs of every size stand close together on a grey skin.
                const double sizes[3] = {period2(13.0), period2(23.0), period2(41.0)};
                const double pa = origU + 0.05 * drift + 0.022 * grain + 0.006 * chip;
                const double pb = origV + 0.05 * drift + 0.024 * grain + 0.006 * grit;
                double dome = 0.0;
                for (int i = 0; i < 3; i++) {
                    const double d = marks(noise, pa + 0.19 * i, pb + 0.27 * i, sizes[i],
                                           math::jsRound(1.6 * sizes[i]), 0.86);
                    dome = math::jsMax(dome,
                                       (1.0 - 0.2 * i) * (1.0 - std::pow(1.0 - d, 2.0)));
                }
                const double foot = cut(dome - 0.12, 0.12);
                s.groove = clamp01(0.42 * foot + 0.3 * cut(grain + 0.6 * chip, 0.05));
                s.relief = s.scar + depth * (0.4 * dome + 0.09 * chip + 0.05 * grit - 0.14 * foot);
                s.stain = 0.16 * (face - 0.5) + 0.2 * (dome - 0.4) + 0.08 * chip;
                s.fleck = 0.0;
                s.hasStain = true;
                return;
            }
            if (same(typeKey, "cork") && same(p.species, "Hackberry")) {
                // Separate corky warts, often run together into short upright ridges,
                // project from a much smoother grey trunk.
                const double columns = period2(15.0), rows = period2(9.0),
                             layers = period2(43.0);
                const double pa = origU + 0.03 * drift + 0.02 * grain + 0.03 * chip + 0.008 * grit;
                const double pb = origV + 0.02 * drift + 0.034 * chip + 0.012 * grit;
                const double d = math::jsMax(
                    marks(noise, pa, pb, columns, rows, 0.62),
                    0.9 * marks(noise, pa + 0.31, pb + 0.43, 2.0 * columns, 2.0 * rows, 0.42));
                const double wart = clamp01(3.0 * d + 0.9 * chip * clamp01(9.0 * d));
                const double crest = clamp01(1.7 * d);
                const double step =
                    cut(ridge2(layers * origV + 1.4 * grain + 0.4 * chip), 0.42) * wart;
                const double foot = d > 0.0 ? cut(wart - 0.22, 0.22) : 0.0;
                s.groove = clamp01(0.4 * step + 0.5 * foot);
                s.relief = s.scar + depth * (0.55 * wart + 0.4 * crest + 0.07 * chip -
                                             0.2 * step - 0.16 * foot);
                s.stain = 0.14 * (face - 0.5) + 0.09 * grain + 0.07 * crest - 0.08 * foot;
                s.fleck = 0.14 * wart;
                s.hasStain = true;
                return;
            }
            const bool hickory = same(typeKey, "shaggy") &&
                                 (same(p.species, "Shagbark Hickory") ||
                                  same(p.species, "Shellbark Hickory"));
            if (hickory) {
                // Long straight plates hold on near the top and lift at their lower end.
                const double columns = period2(11.0), rows = period2(3.0);
                const double wander = noise.noise(origU, origV, columns, rows * 3.0) - 0.5;
                const double col = columns * origU + 0.11 * drift + 0.62 * wander +
                                   0.13 * chip + 0.05 * grit;
                const double strip = std::floor(col);
                const double rnd = noise.noise(
                    (strip - columns * std::floor(strip / columns)) / columns, 0.37,
                    columns, 9.0);
                const double end = rows * origV + rnd * 5.0 + 0.09 * chip + 0.22 * wander +
                                   0.12 * grain;
                const double step = end - std::floor(end);
                const double side = math::jsMin(col - strip, 1.0 - col + strip);
                const double gap = cut(side, 0.15) * clamp01(0.75 + 1.3 * grain + 0.5 * chip);
                const double foot = cut(step, 0.055);
                const double fibre =
                    noise.noise(origU + 0.004 * grain, origV, 91.0, 9.0) - 0.5;
                s.edge = side;
                s.groove = clamp01(math::jsMax(0.95 * gap, foot) + 0.25 * cut(fibre - 0.2, 0.1));
                s.relief = s.scar + depth * (0.34 * std::pow(1.0 - step, 2.0) + 0.24 * fibre +
                                             0.1 * chip + 0.12 * cut(side - 0.17, 0.12) -
                                             0.66 * math::jsMax(gap, foot));
                s.stain = 0.16 * (rnd - 0.5) + 0.13 * drift + 0.16 * fibre +
                          0.17 * cut(step - 0.1, 0.09);
                s.fleck = 0.1 * cut(step - 0.1, 0.09);
                s.hasStain = true;
                return;
            }
            if (same(typeKey, "block") &&
                (same(p.species, "Tamboti") || same(p.species, "American Persimmon"))) {
                // Small, squarish blocks in broken courses, like the back of a crocodile.
                const double columns = period2(17.0);
                const double rows = period2(same(p.species, "Tamboti") ? 21.0 : 17.0);
                const double row = rows * y + 0.5 * (noise.noise(x, y, columns, 5.0) - 0.5) +
                                   0.16 * chip + 0.05 * grit;
                const double course = std::floor(row);
                const double shift = noise.noise(
                    (course - rows * std::floor(course / rows)) / rows, 0.31, rows, 7.0);
                const double col = columns * x + 1.4 * shift + 0.7 * grain + 0.2 * chip;
                const double pa = std::fabs(col - math::jsRound(col));
                const double pb = std::fabs(row - course - 0.5);
                const double gap = math::jsMax(
                    cut(pa, 0.2), cut(0.5 - pb, 0.19) * clamp01(0.75 + 1.4 * grain + chip));
                const double dome = clamp01(2.4 * pa) * clamp01(2.4 * (0.5 - pb));
                s.edge = pa;
                s.groove = gap;
                s.relief = s.scar + depth * (0.3 * dome + 0.12 * chip + 0.09 * shift - 0.62 * gap);
                s.stain = 0.22 * dome +
                          0.3 * (noise.noise(col / columns, course / rows, columns, rows) -
                                 0.5) +
                          0.1 * drift;
                s.fleck = 0.0;
                s.hasStain = true;
                return;
            }
            if (same(tr, "fluted")) {
                const bool horn = same(pattern, "European Hornbeam");
                const double flutes =
                    noise.noise(x, y, period2(horn ? 13.0 : 8.0), period2(horn ? 2.0 : 3.0));
                const double wrinkle =
                    noise.noise(origU, origV + 0.012 * drift + 4e-3 * grain,
                                period2(13.0), period2(85.0));
                const double fold = cut(flutes - 0.23, 0.22);
                const double line = clamp01((wrinkle + 0.065 * grit - 0.76) * 7.0);
                const double mottling = noise.noise(x, y, period2(13.0), period2(16.0));
                channel = 0.18 * line + (horn ? 0.28 : 0.104) * fold;
                lift = (horn ? 0.39 : 0.14) * (flutes - 0.5) + 0.039 * wrinkle;
                stain = 0.24 * (flutes - 0.5) + 0.153 * (mottling - 0.5) - 0.117 * line;
                if (same(pattern, "Fever Tree") || same(pattern, "Blue Palo Verde"))
                    stain += 0.12 * cut(mottling - 0.68, 0.19);
            } else if (same(tr, "Striped Maple") || same(tr, "Red Snakebark Maple")) {
                const double column = origU + 0.021 * drift + 6e-3 * grain + 2e-3 * chip;
                const double columns =
                    period2(same(pattern, "Striped Maple") ? 19.0 : 24.0);
                const double stripe =
                    cut(noise.cells(column, y, columns, period2(2.0)), 0.19);
                const double fade = clamp01((same(pattern, "Striped Maple") ? 0.7 : 1.05) +
                                            1.6 * grain + 0.4 * chip);
                fleck = stripe * fade;
                lift = 0.055 * fleck + 0.04 * grain;
                stain = 0.89 * fleck + 0.23 * (face - 0.5);
            } else if (same(tr, "banded")) {
                const bool satin = same(pattern, "Tibetan Cherry");
                const double yy = origV + 9e-3 * drift + 3e-3 * grain + 1e-3 * grit;
                if (satin) {
                    const double pore =
                        lenses(noise, origU, yy, period2(4.0), period2(31.0), 0.6);
                    const double small =
                        lenses(noise, origU + 0.31, yy + 0.17, period2(13.0),
                               period2(57.0), 0.34);
                    const double film =
                        noise.noise(origU, yy, period2(3.0), period2(37.0)) - 0.5;
                    const double sheet =
                        noise.noise(origU, yy, period2(4.0), period2(13.0)) + 0.05 * chip;
                    const double torn = clamp01((sheet - 0.71) * 26.0);
                    const double rim = cut(sheet - 0.71, 0.035);
                    fleck = clamp01(pore + 0.62 * small + 0.34 * rim);
                    channel = 0.12 * pore + 0.36 * rim;
                    lift = 0.2 * pore + 0.1 * small + 0.1 * rim - 0.08 * torn + 0.05 * film;
                    stain = 0.26 * film + 0.22 * pore + 0.12 * small + 0.14 * torn - 0.13 * rim;
                } else {
                    const double mark =
                        noise.noise(origU, yy, period2(21.0), period2(109.0));
                    const double dash = clamp01((mark + 0.039 * grit - 0.703) * 9.0);
                    const double lip = cut(mark - 0.694, 0.091);
                    const double stripe =
                        noise.noise(origU, yy, period2(3.0), period2(31.0));
                    channel = 0.38 * dash;
                    lift = 0.13 * lip + 0.12 * (stripe - 0.5) + 0.06 * grain;
                    stain = 0.136 * (stripe - 0.5) + lip * 0.17 - 0.26 * dash;
                    fleck = lip;
                    if (same(pattern, "Japanese Maple")) {
                        channel *= 0.32;
                        lift *= 0.45;
                        stain = 0.26 * stain + 0.15 * grain;
                        fleck *= 0.19;
                    }
                    if (same(pattern, "Red Maple")) {
                        const double seam = ridge2(x * period2(19.0) + 0.82 * grain +
                                                  0.27 * chip + 0.09 * grit);
                        const double crack =
                            cut(seam, 0.22) *
                            clamp01(0.57 - 0.91 * drift + 0.59 * grain + 0.46 * chip);
                        channel = 0.094 * dash + crack;
                        lift = 0.12 * cut(seam - 0.24, 0.24) + 0.17 * grain;
                        stain = 0.22 * (face - 0.5) + 0.16 * chip - 0.09 * dash - 0.12 * crack;
                        fleck *= 0.23;
                    }
                }
            } else if (same(tr, "curled")) {
                const bool maple = same(pattern, "Paperbark Maple");
                const double layer =
                    noise.noise(x, y, period2(maple ? 11.0 : 18.0), period2(maple ? 9.0 : 13.0)) +
                    0.17 * chip + 0.074 * grit;
                const double phase = layer * 2.92;
                const double seam = cut(ridge2(phase), 0.26);
                const double flap = cut(ridge2(phase - 0.105), 0.21);
                channel = 0.61 * seam;
                lift = 0.24 * (phase - std::floor(phase)) + 0.122 * flap;
                stain = 0.63 * (layer - 0.5) + 0.21 * flap - 0.19 * seam;
                fleck = clamp01(1.6 * layer - 0.32);
            } else if (same(tr, "Oriental Plane") || same(tr, "Sycamore Maple") ||
                       same(tr, "patchy")) {
                const bool plane =
                    same(pattern, "American Sycamore") || same(pattern, "Oriental Plane");
                const bool maple = same(pattern, "Sycamore Maple");
                const bool track = same(pattern, "Scribbly Gum");
                const double patch =
                    noise.noise(x, y, period2(maple ? 17.0 : plane ? 8.0 : 9.0),
                                period2(maple ? 15.0 : plane ? 11.0 : 5.0)) +
                    0.119 * chip + 0.042 * grit;
                const double stage = clamp01(patch) * 3.99;
                const double lip = cut(ridge2(stage), 0.22);
                const double tone = std::floor(stage) / 3.0;
                channel = 0.133 * lip;
                lift = 0.129 * tone + 0.065 * lip;
                stain = (tone - 0.5) * (track ? 0.29 : plane ? 0.64 : 0.57) + 0.12 * drift;
                fleck = maple ? tone * tone * tone : tone;
                if (track) {
                    const double path =
                        origU * period2(5.0) +
                        0.42 * std::sin(12.0 * math::kPi * origV + 1.4 * drift) +
                        0.128 * std::sin(36.0 * math::kPi * origV) + 0.28 * grain;
                    const double ink =
                        cut(ridge2(path), 0.095) *
                        clamp01((noise.noise(origU, origV, period2(9.0), period2(7.0)) -
                                 0.45) * 9.0);
                    stain -= 0.68 * ink;
                    channel += 0.31 * ink;
                }
            } else if (same(tr, "fine-grain")) {
                const double crack = noise.cells(x, y, period2(28.0), period2(9.0));
                const double slit =
                    noise.noise(origU, origV + 0.01 * grain, period2(28.0), period2(118.0));
                const double dash = clamp01((slit - 0.78) * 8.0);
                channel = 0.39 * cut(crack, 0.16) * clamp01(0.58 + 0.93 * drift) + 0.19 * dash;
                lift = 0.09 * grain + 0.051 * chip;
                stain = -0.2 * dash + 0.12 * grain + 0.19 * (face - 0.5);
            } else if (same(tr, "Silver Birch") || same(tr, "Paper Birch") ||
                       same(tr, "River Birch") || same(tr, "Mountain Birch") ||
                       same(tr, "Himalayan Birch") || same(tr, "Quaking Aspen")) {
                const double yy = origV + 0.016 * drift + 6e-3 * grain + 18e-4 * grit;
                const bool aspen = same(pattern, "Quaking Aspen");
                const bool river = same(pattern, "River Birch");
                const bool smooth = same(pattern, "Himalayan Birch");
                const double lenticel =
                    noise.noise(origU, yy, period2(smooth ? 11.0 : aspen ? 28.0 : 17.0),
                                period2(134.0));
                const double dash =
                    clamp01((lenticel + 0.078 * chip - (aspen ? 0.77 : 0.735)) * 9.0);
                lift = 0.047 * cut(lenticel - 0.71, 0.09) + 0.025 * chip;
                if (aspen) {
                    const double eye = clamp01(s.wound + s.core);
                    channel = 0.26 * dash + 0.39 * eye;
                    stain = -0.29 * dash - 0.54 * eye - 0.21 * s.collar;
                } else {
                    const bool silver = same(pattern, "Silver Birch");
                    const bool mountain = same(pattern, "Mountain Birch");
                    const double sheet =
                        noise.noise(x, yy + (river ? 0.039 : 0.013) * chip,
                                    period2(river ? 11.0 : 6.0),
                                    period2(smooth ? 9.0 : 15.0)) +
                        (river ? 0.33 : 0.122) * chip + 0.096 * grit;
                    const double tear = river ? 0.55 : mountain ? 0.64 : silver ? 0.73 : 0.775;
                    const double peeled = clamp01((sheet - tear) * 18.0);
                    const double edge = cut(sheet - tear, 0.053);
                    const double lip = cut(sheet - tear + 0.07, 0.086);
                    const double dark =
                        smooth ? 0.12 : river ? 0.19 : mountain ? 0.55 : silver ? 0.51 : 0.19;
                    channel = 0.39 * dash + (river ? 0.62 : 0.3) * edge + dark * 0.53 * peeled;
                    lift += (river ? 0.22 : smooth ? 0.036 : 0.11) * lip - 0.067 * peeled;
                    stain = -dark * peeled - 0.3 * dash + 0.1 * lip - 0.047 +
                            0.12 * (sheet - 0.5);
                    fleck = peeled;
                }
            } else if (same(tr, "Coast Redwood") || same(tr, "Giant Sequoia") ||
                       same(tr, "Dawn Redwood") || same(tr, "Bald Cypress")) {
                const bool giant = same(pattern, "Giant Sequoia");
                const bool dawn = same(pattern, "Dawn Redwood");
                const bool bald = same(pattern, "Bald Cypress");
                const double columns =
                    period2(giant ? 10.0 : dawn ? 19.0 : bald ? 22.0 : 14.0);
                const double grainLine =
                    noise.noise(x, y, columns, period2(bald ? 4.0 : 2.0)) - 0.5;
                const double ribs =
                    noise.noise(x + 6e-3 * chip, y, period2(giant ? 77.0 : 96.0),
                                period2(dawn ? 13.0 : 7.0));
                const double grooves =
                    ridge2(columns * x + 0.78 * grainLine + 0.29 * (ribs - 0.5) +
                           0.14 * chip);
                const double seam =
                    cut(grooves, giant ? 0.57 : bald ? 0.29 : 0.43) *
                    clamp01(0.79 + grain + 0.54 * chip);
                const double split = cut(ribs - 0.78, 0.17);
                channel = clamp01(0.91 * seam + 0.33 * split);
                lift = 0.14 * cut(grooves - 0.31, 0.3) + 0.34 * (ribs - 0.5);
                stain = 0.18 * grain + 0.26 * (ribs - 0.5) - 0.08 * seam;
            } else if (same(tr, "Wollemi Pine")) {
                const double bumps =
                    noise.noise(x + 4e-3 * chip, y, period2(53.0), period2(46.0));
                const double knobs = clamp01((bumps - 0.37 + 0.13 * grain) * 2.2);
                const double dome = knobs * knobs * (3.0 - 2.0 * knobs);
                channel = 0.39 * (1.0 - dome) * clamp01(1.0 - 1.42 * bumps);
                lift = 0.41 * dome + 0.095 * chip;
                stain = 0.19 * grain + 0.23 * (dome - 0.5) + 0.22 * chip;
            } else if (same(tr, "Norway Spruce") || same(tr, "Black Spruce") ||
                       same(tr, "Norfolk Island Pine") || same(tr, "Paran\xC3\xA1 Pine") ||
                       same(tr, "Sitka Spruce") || same(tr, "West Himalayan Spruce") ||
                       same(tr, "Bunya Pine") || same(tr, "Mountain Pine") ||
                       same(tr, "White Spruce") || same(tr, "Red Spruce") ||
                       same(tr, "Engelmann Spruce") || same(tr, "Serbian Spruce") ||
                       same(tr, "Oriental Spruce") || same(tr, "Blue Spruce")) {
                const bool horizontal = same(pattern, "Paran\xC3\xA1 Pine");
                const double layer =
                    noise.noise(x, y, period2(horizontal ? 12.0 : 24.0),
                                period2(horizontal ? 31.0 : 22.0));
                const double scale =
                    noise.noise(x, y, period2(39.0), period2(51.0)) - 0.5;
                const double margin =
                    layer + 0.32 * scale + 0.16 * chip + 0.06 * grit - 0.49;
                const double worn =
                    clamp01(0.47 + 1.46 * grain + 1.27 * scale + 0.84 * chip);
                channel = 0.73 * cut(margin, 0.11) * worn + 0.21 * cut(scale, 0.1);
                lift = 0.23 * cut(margin - 0.14, 0.16) * worn + 0.34 * scale;
                stain = 0.17 * grain + 0.24 * chip + 0.23 * scale + 0.16 * (face - 0.5);
            } else if (same(tr, "European Larch") || same(tr, "Japanese Larch") ||
                       same(tr, "Tamarack")) {
                const bool fine = same(pattern, "Tamarack");
                const bool flaky = same(pattern, "Japanese Larch");
                const double plate =
                    noise.noise(x, y, period2(fine ? 34.0 : flaky ? 26.0 : 20.0),
                                period2(fine ? 19.0 : flaky ? 11.0 : 6.0));
                const double edge = plate + 0.25 * chip + 0.09 * grit - 0.51;
                const double scaleEdge =
                    cut(edge, flaky ? 0.09 : 0.12) *
                    clamp01(0.71 + grain + 0.58 * chip);
                const double flake =
                    clamp01((noise.noise(x, y, period2(14.0), period2(21.0)) +
                             0.1 * grit - 0.61) * 7.0);
                channel = clamp01(scaleEdge * 0.91 + 0.27 * flake);
                lift = 0.16 * face + 0.11 * chip +
                       (flaky ? 0.21 : 0.09) * cut(edge - 0.12, 0.13);
                fleck = flake;
                stain = 0.24 * grain + 0.16 * chip - 0.17 * flake;
            } else if (same(tr, "block")) {
                const double col = u + 0.21 * grain + 0.06 * chip;
                const double cross =
                    v + 0.54 * noise.noise(std::floor(col) / w, y, w, 3.0) + 0.075 * chip;
                channel = math::jsMax(cut(ridge2(col), 0.25), cut(ridge2(cross), 0.21));
                lift = 0.18 * math::jsMin(ridge2(col), ridge2(cross));
            } else if (same(tr, "horizontal")) {
                const double line =
                    noise.noise(x, y + 0.012 * drift, period2(9.0), period2(57.0)) +
                    0.09 * grit;
                channel = 0.74 * cut(line - 0.52, 0.16) *
                          clamp01(0.52 + 1.68 * grain + chip);
                lift = 0.085 * grain + 0.14 * chip;
                stain = 0.21 * drift - 0.13 * channel;
            } else if (same(tr, "Western Redcedar")) {
                const double strand = x + 9e-3 * grain + 2e-3 * grit;
                const double split = noise.cells(strand, y, period2(21.0), period2(2.0));
                const double fibre =
                    noise.noise(strand, y, period2(108.0), period2(6.0)) - 0.5;
                const double loose =
                    cut(fibre + 0.09 * grit, 0.12) *
                    clamp01(0.62 + grain + 0.6 * chip);
                channel = clamp01(0.84 * cut(split, 0.18) + 0.42 * loose);
                lift = 0.56 * fibre + 0.16 * cut(split - 0.22, 0.21);
                stain = 0.33 * drift + 0.22 * grain + 0.28 * fibre;
                fleck = clamp01(0.47 + 1.45 * fibre - 0.6 * drift);
            } else if (same(tr, "ironbark") || same(tr, "box") ||
                       same(tr, "stringybark") || same(tr, "fibrous")) {
                const bool iron = same(typeKey, "ironbark");
                const bool string = same(typeKey, "stringybark");
                const bool box = same(typeKey, "box");
                const double len = box ? 8.0 : iron ? 4.0 : 3.0;
                const double seam =
                    noise.cells(x, y, period2(iron ? 17.0 : box ? 23.0 : 31.0),
                                period2(len));
                const double fibres =
                    noise.noise(x + 2e-3 * grit, y,
                                period2(string ? 118.0 : 64.0),
                                period2(string ? 4.0 : 9.0));
                const double tear = cut(ridge2(3.0 * v + 0.5 * grain + 0.1 * chip), 0.18);
                channel = cut(seam, iron ? 0.38 : box ? 0.24 : 0.2);
                if (iron) {
                    channel = clamp01(channel + 0.3 * cut(fibres - 0.41, 0.18) +
                                      0.26 * tear);
                    lift = 0.26 * face + 0.12 * chip;
                    stain = -0.16 + 0.2 * grain;
                } else if (box) {
                    channel = math::jsMax(channel, 0.65 * tear);
                    lift = 0.16 * chip + 0.12 * fibres;
                    stain = 0.1 * grain + 0.11 * face;
                } else {
                    const double loose = cut(fibres - 0.53, string ? 0.12 : 0.24);
                    lift = (string ? 0.49 : 0.29) * (fibres - 0.5) + 0.09 * face;
                    channel = clamp01(channel * (string ? 0.62 : 0.35) + 0.37 * loose);
                    stain = string ? 0.31 * grain + 0.22 * loose : 0.14 * face;
                }
            } else if (same(tr, "scaly")) {
                const double q = u + 0.26 * std::sin(v * 2.0 * math::kPi);
                const double lip =
                    ridge2(v + 0.39 * std::pow(ridge2(q), 2.0) + 0.22 * chip);
                channel = math::jsMax(cut(lip, 0.26), 0.62 * cut(ridge2(q), 0.23));
                lift = 0.19 * face + 0.17 * cut(lip - 0.32, 0.31);
                stain = 0.14 * std::cos(2.0 * math::kPi * v);
            } else if (same(tr, "satin")) {
                const double yy = origV + 9e-3 * drift + 3e-3 * grain;
                const double pore =
                    lenses(noise, origU, yy, period2(7.0), period2(23.0), 0.6);
                const double small =
                    lenses(noise, origU + 0.37, yy + 0.21, period2(17.0),
                           period2(67.0), 0.3);
                const double film =
                    noise.noise(origU, yy, period2(4.0), period2(43.0)) - 0.5;
                const bool birch = same(p.species, "Sweet Birch");
                if (birch) {
                    const double line = math::jsMax(
                        pore, math::jsMax(0.8 * small,
                                          lenses(noise, origU + 0.11, yy + 0.4,
                                                 period2(5.0), period2(43.0), 0.5)));
                    channel = 0.1 * line;
                    lift = 0.17 * line + 0.05 * film;
                    fleck = 0.5 * line;
                    stain = 0.14 * film + 0.08 * drift + 0.85 * line;
                } else {
                    channel = 0.15 * pore;
                    lift = 0.15 * pore + 0.07 * small + 0.05 * film + 0.05 * grain;
                    fleck = 0.45 * pore + 0.2 * small;
                    stain = 0.17 * film + 0.14 * drift + 0.4 * pore + 0.2 * small;
                }
            } else if (same(tr, "lenticel") || same(tr, "smooth")) {
                const double yy = origV + 0.01 * drift + 4e-3 * grain + 1e-3 * grit;
                const bool smoothSkin = same(typeKey, "smooth");
                const double pore =
                    smoothSkin ? lenses(noise, origU, yy, period2(19.0), period2(73.0), 0.3)
                               : lenses(noise, origU, yy, period2(11.0), period2(37.0), 0.55);
                const double wrinkle =
                    noise.noise(origU, yy, period2(9.0), period2(83.0)) - 0.5;
                const bool poplar = same(typeKey, "lenticel") &&
                                    (same(p.species, "European Aspen") ||
                                     same(p.species, "Bigtooth Aspen"));
                if (poplar) {
                    const bool bigtooth = same(p.species, "Bigtooth Aspen");
                    const double eye = clamp01(
                        3.0 * marks(noise, origU + 6e-3 * chip, yy,
                                    period2(bigtooth ? 11.0 : 7.0),
                                    period2(bigtooth ? 27.0 : 23.0), 0.33, true));
                    const double dash =
                        lenses(noise, origU, yy, period2(17.0), period2(57.0), 0.36);
                    const double mark = math::jsMax(eye, 0.75 * dash);
                    lift = 0.05 * cut(eye - 0.35, 0.35) + 0.03 * wrinkle + 0.03 * grain;
                    channel = 0.42 * mark;
                    stain = 0.09 * drift + 0.06 * grain + 0.05 * wrinkle - 0.52 * mark;
                } else {
                    const double strength = smoothSkin ? 0.3 : 1.0;
                    lift = strength * (0.09 * pore + 0.06 * wrinkle) + 0.065 * grain;
                    channel = 0.3 * pore * strength;
                    stain = 0.12 * drift + 0.1 * grain + 0.11 * wrinkle - 0.31 * pore * strength;
                }
            } else {
                const bool scroll = same(typeKey, "scroll");
                const bool longStrip = same(typeKey, "ribbon");
                const bool pale = same(typeKey, "scribbly");
                if (!(same(typeKey, "spotted") || same(typeKey, "lace") ||
                      same(typeKey, "scribbly") || scroll || longStrip))
                    return;
                const double pattern2 =
                    same(typeKey, "lace")
                        ? noise.cells(x, y, w, h) * 0.48 + 0.3 * face + 0.14 * grain
                        : noise.noise(x, y, period2(longStrip ? 21.0 : scroll ? 6.0 : 8.0),
                                      period2(longStrip ? 3.0 : scroll ? 14.0 : 7.0)) +
                              0.18 * chip + 0.07 * grit;
                const double terrace =
                    pattern2 * (same(typeKey, "lace") ? 6.0 : scroll ? 3.0 : 4.0);
                const double boundary = cut(ridge2(terrace), scroll ? 0.37 : 0.2);
                const double layer = clamp01((std::floor(terrace) + 0.5) / 4.0);
                channel = boundary * (scroll ? 0.54 : longStrip ? 0.39 : 0.115);
                lift = (scroll ? 0.3 : longStrip ? 0.18 : 0.062) * layer +
                       0.12 * cut(ridge2(terrace) - 0.27, 0.2);
                stain = (layer - 0.45) * (pale ? 0.32 : longStrip ? 0.87 : 1.12);
                fleck = 1.0 - layer;
                if (pale) {
                    const double line =
                        u + 0.32 * std::sin(2.0 * math::kPi * v) +
                        0.085 * std::sin(6.0 * math::kPi * v) + 0.4 * grain;
                    const double track =
                        cut(ridge2(line), 0.1) *
                        clamp01((noise.noise(x, y, w, 4.0) - 0.62) * 10.0);
                    stain -= track * 0.73;
                    channel += track * 0.24;
                }
            }
            s.groove = clamp01(channel);
            s.relief = s.scar + depth * (lift - 0.56 * channel + 0.1 * (face - 0.5));
            s.stain = stain;
            s.hasStain = true;
            s.fleck = fleck;
            if (same(typeKey, "smooth") &&
                same(p.species, "Cavanillesia platanifolia")) {
                // Horizontal girdle marks on the smooth belted trunk.
                const double rows = period2(5.0);
                const double line = rows * origV + 0.34 * drift + 0.06 * grain;
                const double near = std::fabs(line - math::jsRound(line));
                const double mark =
                    smooth01(1.0 - near /
                                      (0.035 + 0.05 *
                                                   noise.noise(origU, origV, 6.0, rows))) *
                    smooth01(0.4 + 2.4 * noise.noise(origU, origV, 4.0, rows));
                const double strength = 0.7;
                s.groove = clamp01(s.groove + 0.5 * strength * mark);
                s.relief +=
                    strength *
                    (0.12 * smooth01(1.0 - std::fabs(near - 0.1) * 11.0) - 0.17 * mark);
                s.stain -= 0.24 * strength * mark;
            }
        }

        bool evergreenBark(BarkSample& s, NoiseSource& noise, double origU, double origV,
                           const Recipe& p, const char* typeKey, double grooveScale,
                           double grooveDepth) {
            const char* name = p.species;
            const bool stubs = same(typeKey, "ringed") &&
                               (same(name, "Jelly Palm") || same(name, "Madagascar Cycad"));
            const char* presetType = evergreenBarkType(name);
            if (!presetType || !same(presetType, typeKey)) {
                if (!stubs) return false;
            }
            auto period2 = [grooveScale](double n) {
                return math::jsMin(253.0, math::jsMax(2.0, math::jsRound(n / grooveScale)));
            };
            const double depth = grooveDepth;
            const bool cycad = same(name, "Madagascar Cycad");
            const bool phoenix = same(name, "Canary Island Date Palm") ||
                                 same(name, "Date Palm");
            const bool royal = same(name, "Cuban Royal Palm");
            const bool washingtonia = same(name, "California Fan Palm");
            const bool silver = same(name, "Silver Tree Fern");
            const bool puzzle = same(name, "Monkey Puzzle");
            const bool kauri = same(name, "Kauri");
            const bool quiver = same(name, "Quiver Tree");
            const bool yew = same(name, "English Yew");
            const bool joshua = same(name, "Joshua Tree");
            const double grain = s.grain, chip = s.chip, grit = s.grit;
            const double drift = s.drift;
            const double x = s.x, y = s.y;
            double cutVal = 0.0, lift = 0.0, colour = 0.0, flake = 0.0;
            double pewter[3] = {1.0, 1.0, 1.0};
            bool hasPewter = false;
            if (same(name, "Tasmanian Tree Fern")) {
                const double roots =
                    noise.noise(x + 0.013 * grain, y, period2(97.0), period2(19.0)) - 0.5;
                const double tangle =
                    noise.noise(x + 0.018 * chip, y, period2(53.0), period2(35.0)) - 0.5;
                cutVal = 0.46 * band(roots + 0.17 * grit, 0.17) + 0.21 * band(tangle, 0.13);
                lift = 0.31 * roots + 0.29 * tangle + 0.21 * chip;
                colour = 0.49 * roots + 0.37 * tangle + 0.12 * drift - 0.12;
            } else if (phoenix || same(name, "Bismarck Palm") || same(name, "Doum Palm") ||
                       silver || stubs) {
                const bool canary = same(name, "Canary Island Date Palm");
                const double rows =
                    period2(silver ? 4.0 : canary ? 6.0 : cycad ? 25.0 : 8.0);
                const double cols =
                    period2(silver ? 7.0 : canary ? 3.0 : cycad ? 7.0 : 4.0);
                const double across =
                    cols * (origU + 0.074 * grain + 0.037 * chip) + 0.06 * grit +
                    0.14 * drift;
                const double along =
                    rows * (origV + 0.034 * drift + 0.021 * grain + 0.011 * chip) +
                    0.05 * grit;
                const double bow =
                    (canary ? 0.071 : 0.049) * std::cos(4.0 * math::kPi * across) +
                    0.041 * std::sin(2.0 * math::kPi * along);
                const double a = across + along + bow;
                const double b = along - across + bow;
                const double outer = math::jsMax(band(a, 0.14), band(b, 0.14));
                const double bevel =
                    math::jsMax(band(a - 0.1, 0.18), band(b - 0.1, 0.18));
                const double top = a - std::floor(a) + b - std::floor(b) - 1.0;
                const double fibres =
                    noise.noise(x + 0.015 * std::sin(4.0 * math::kPi * y), y,
                                period2(85.0), period2(7.0)) - 0.5;
                if (silver) {
                    const double base = band(a - 0.48, 0.44) * band(b - 0.48, 0.46);
                    const double stub =
                        clamp01(2.7 * base + 0.48 * chip - 0.16) *
                        clamp01(0.81 + grain + drift);
                    cutVal = 0.31 * outer * clamp01(0.4 + grain + chip) +
                             0.2 * band(fibres, 0.16);
                    lift = 0.42 * stub + 0.37 * fibres + 0.16 * chip;
                    colour = 0.65 * fibres + 0.54 * stub + 0.23 * grain;
                    flake = stub;
                } else {
                    cutVal = (phoenix || stubs ? 0.76 : 0.46) * outer;
                    lift = 0.186 * bevel + 0.194 * top + 0.19 * fibres;
                    colour = 0.27 * top + 0.31 * bevel - 0.24 * outer + 0.43 * fibres +
                             0.53 * drift;
                    if (cycad) colour = 0.6 * colour - 0.36;
                    flake = clamp01(0.5 + 0.46 * top - outer);
                }
            } else if (same(typeKey, "ringed") || royal || same(name, "Siberian Fir") ||
                       same(name, "Dragon's Blood Tree")) {
                const bool fir = same(name, "Siberian Fir");
                const bool dragon = same(name, "Dragon's Blood Tree");
                const bool wine = same(name, "Chilean Wine Palm");
                const bool traveller = same(name, "Traveller\xE2\x80\x99s Tree");
                const double rows = period2(royal ? 9.0 : fir ? 16.0 : traveller ? 8.0
                                                     : wine ? 15.0 : 12.0);
                const double inter =
                    noise.noise(origU, origV, period2(9.0), period2(14.0));
                const double lines =
                    rows * origV + 0.31 * grain + 0.096 * chip + 0.042 * grit +
                    0.23 * drift +
                    (traveller ? 0.51 * std::cos(2.0 * math::kPi * origU) : 0.0);
                const double coverage =
                    dragon || fir ? clamp01(6.0 * inter - 3.51) : 0.67 + 0.46 * inter;
                const double scar = band(lines, royal ? 0.079 : 0.14) * coverage;
                const double lip = band(lines - 0.105, 0.125) * coverage;
                const double checks =
                    band(period2(washingtonia ? 26.0 : 17.0) * x + 0.18 * chip, 0.119) *
                    clamp01(3.0 * drift + 0.22);
                cutVal = (royal ? 0.24 : 0.56) * scar +
                         (royal || fir ? 0.03 : 0.28) * checks;
                lift = (royal ? 0.032 : 0.106) * lip + 0.058 * grain + 0.075 * drift;
                colour = 0.17 * lip - 0.22 * scar + 0.142 * drift +
                         0.19 * (inter - 0.5) - 0.1 * checks;
                if (dragon) {
                    const double fissure =
                        noise.cells(x, y, period2(12.0), period2(4.0));
                    const double seam =
                        clamp01(1.0 - 6.0 * fissure) * clamp01(0.48 - 1.62 * drift);
                    cutVal += 0.68 * seam;
                    colour -= 0.19 * seam;
                }
                flake = lip;
            } else if (puzzle) {
                const double crease =
                    noise.noise(x, y, period2(6.0), period2(23.0)) - 0.5;
                const double line =
                    period2(11.0) * origV + 0.58 * grain + 0.31 * chip +
                    0.31 * crease + 0.12 * grit;
                const double fold =
                    band(line, 0.21) * clamp01(0.63 + 1.36 * crease + 0.79 * grain);
                const double scale =
                    band(crease + 0.22 * chip, 0.13) * clamp01(0.39 + 1.26 * drift);
                cutVal = 0.73 * fold + 0.46 * scale;
                lift = 0.18 * band(line - 0.17, 0.18) + 0.21 * crease + 0.13 * chip;
                colour = 0.29 * grain + 0.25 * crease - 0.2 * fold;
                flake = scale;
            } else if (kauri) {
                const double a = origU + 0.02 * grain + 4e-3 * chip;
                const double b = origV + 0.016 * drift + 4e-3 * grit;
                const double dent =
                    clamp01(1.7 * noise.cells(a, b, period2(24.0), period2(27.0)));
                const double plate = math::jsMax(
                    marks(noise, a, b, period2(12.0), period2(16.0), 0.36),
                    marks(noise, a + 0.27, b + 0.41, period2(25.0), period2(32.0), 0.3));
                const double scar = clamp01(6.0 * plate + 1.3 * chip);
                const double rim =
                    plate > 0.0 ? band(clamp01(plate) - 0.1, 0.1) : 0.0;
                const double rust =
                    scar * clamp01(2.6 * noise.noise(a, b, period2(12.0), period2(16.0)) - 0.9);
                const double line =
                    band(period2(9.0) * origV + 0.4 * drift + 0.1 * grain, 0.022) *
                    clamp01(3.0 * noise.noise(origU, origV, 7.0, period2(9.0)) - 1.2);
                cutVal = 0.3 * rim + 0.3 * line;
                lift = -0.07 * dent - 0.05 * scar + 0.05 * chip;
                colour = 0.1 * drift + 0.08 * chip - 0.07 * dent - 0.12 * scar -
                         0.16 * line;
                pewter[0] = 1.26 + 0.17 * rust;
                pewter[1] = 1.34 - 0.09 * rust;
                pewter[2] = 1.49 - 0.36 * rust;
                hasPewter = true;
            } else if (quiver || same(name, "Outeniqua Yellowwood")) {
                const double islands =
                    noise.noise(x, y, period2(quiver ? 9.0 : 8.0), period2(quiver ? 7.0 : 8.0)) +
                    0.12 * chip + 0.049 * grit;
                const double plate = islands * 3.1;
                const double seam = band(plate, 0.112);
                const double lip = band(plate - 0.09, 0.108);
                const double age = std::floor(plate) / 3.0;
                const double scale = quiver ? 0.72 : 0.56;
                cutVal = scale * seam;
                lift = 0.155 * lip + 0.14 * age + 0.09 * chip;
                colour = (age - 0.5) * 0.46 + 0.23 * lip - 0.21 * seam;
                flake = clamp01(age + lip * 0.41);
            } else {
                const bool windmill = same(name, "Windmill Palm");
                const bool cabbage = same(name, "Cabbage Tree");
                const bool monterey = same(name, "Monterey Cypress");
                const double fibre =
                    noise.noise(x + 0.013 * grain, y, period2(82.0), period2(6.0)) - 0.5;
                const double columns = period2(yew ? 7.0 : monterey ? 12.0 : 18.0);
                const double folds = columns * x + 0.43 * drift + 0.083 * chip;
                if (windmill) {
                    const double locks =
                        band(37.0 * x + 15.0 * y + 0.48 * drift, 0.22) +
                        band(48.0 * x - 17.0 * y + 0.64 * grain, 0.18);
                    const double split =
                        band(folds, 0.175) * clamp01(0.93 + 1.15 * grain);
                    cutVal = 0.34 * split + 0.13 * locks;
                    lift = 0.25 * fibre + 0.13 * locks;
                    colour = 0.52 * fibre + 0.19 * locks + 0.18 * grain - 0.15;
                } else if (yew) {
                    const double split =
                        band(folds, 0.175) * clamp01(0.93 + 1.15 * grain);
                    const double rim = band(folds - 0.136, 0.19);
                    const double skin =
                        2.67 * (noise.noise(x, y, period2(13.0), period2(3.0)) +
                                0.088 * chip);
                    const double flap = band(skin - 0.105, 0.135);
                    cutVal = 0.44 * band(skin, 0.14) + 0.33 * split;
                    lift = 0.21 * flap + 0.19 * rim;
                    flake = clamp01(std::floor(skin) * 0.45);
                    colour = 0.31 * flap + 0.46 * fibre + 0.41 * (flake - 0.48);
                } else {
                    const double bend =
                        noise.noise(x, y, columns, period2(joshua ? 8.0 : 4.0)) - 0.5;
                    const double line =
                        folds + 0.95 * bend + 0.22 * fibre + 0.12 * grit;
                    const double open = clamp01(0.62 + 1.2 * grain + 0.72 * chip);
                    const double split = band(line, 0.175) * open;
                    const double rim = band(line - 0.136, 0.19) * open;
                    const double scale =
                        noise.noise(x, y, columns,
                                    period2(cabbage ? 27.0 : joshua ? 19.0 : 12.0)) - 0.5;
                    const double cross =
                        band(scale + 0.19 * chip + 0.08 * grit, 0.12) *
                        clamp01((joshua ? 0.93 : 0.58) - 1.27 * drift);
                    const double checks = cabbage || joshua ? 0.81
                                          : monterey ? 0.36
                                                     : 0.14;
                    cutVal = (monterey ? 0.46 : 0.67) * split + checks * cross;
                    lift = 0.17 * rim + 0.29 * fibre + 0.17 * bend + 0.22 * scale;
                    colour = 0.12 * rim + 0.46 * fibre + 0.21 * drift - 0.21 * cross +
                             0.16 * chip;
                    flake = rim;
                }
            }
            s.groove = clamp01(cutVal);
            s.relief = s.scar + depth * (lift - 0.57 * cutVal);
            s.stain = colour;
            s.hasStain = true;
            s.fleck = flake;
            if (hasPewter) {
                s.tint[0] = pewter[0];
                s.tint[1] = pewter[1];
                s.tint[2] = pewter[2];
                s.hasTint = true;
            }
            return true;
        }

        /* plants/countries/new-zealand/tree-ferns.js treeFernBark(). */
        bool treeFernBark(BarkSample& s, NoiseSource& noise, double origU, double origV,
                          const char* typeKey, const Recipe& p, double grooveDepth) {
            if (!same(typeKey, "fibrous")) return false;
            const int kind = same(p.species, "Mamaku")                       ? 1
                             : same(p.species, "Whek\xC4\xAB")             ? 2
                             : same(p.species, "Whek\xC4\xAB-ponga")       ? 3
                             : same(p.species, "K\xC4\x81tote")            ? 4
                                                                             : 0;
            if (kind == 0) return false;
            const double depth = grooveDepth;
            const double grain = s.grain, chip = s.chip, grit = s.grit, drift = s.drift;
            const double x = s.x, y = s.y;
            double cutVal = 0.0, lift = 0.0, tone = 0.0;
            if (kind == 1) {
                // Rows of six-sided frond scars, each with a pale rim and small pits.
                const double cols = 6.0, rows = 6.0;
                const double w = origV * rows + 0.05 * chip;
                const double foot = std::floor(w);
                double hex = 9.0, d = 0.0, e = 0.0;
                for (double row = foot; row < foot + 2.0; row++) {
                    const double q = origU * cols +
                                     (static_cast<int>(row) & 1) * 0.5 + 0.06 * grain;
                    const double dx = q - std::floor(q) - 0.5;
                    const double dy = w - row;
                    const double near =
                        2.0 * math::jsMax(std::fabs(dx),
                                          0.5 * std::fabs(dx) + 0.75 * std::fabs(dy));
                    if (near < hex) {
                        hex = near;
                        d = dx;
                        e = dy;
                    }
                }
                const double scar = clamp01((0.66 - hex) * 9.0);
                const double rim = clamp01(1.0 - std::fabs(hex - 0.7) * 8.0);
                const double gap = clamp01((hex - 0.86) * 7.0);
                const double pit = clamp01(
                    1.0 - 8.0 * math::jsMin(std::hypot(d, e + 0.12),
                                            std::hypot(std::fabs(d) - 0.17, e - 0.04)));
                const double fibre = noise.noise(x, y, 97.0, 23.0) - 0.5;
                cutVal = 0.62 * gap + 0.34 * pit;
                lift = 0.38 * rim + 0.12 * scar + 0.24 * fibre + 0.1 * grit;
                tone = 0.75 * rim + 0.42 * scar - 0.28 * gap - 0.4 * pit +
                       0.4 * fibre + 0.2 * drift;
            } else {
                // Matted roots and fibres. Wheki-ponga has the thickest mat.
                const double roots = noise.noise(x + 0.013 * grain, y,
                                                 kind == 3 ? 83.0 : 119.0,
                                                 kind == 3 ? 9.0 : 15.0) - 0.5;
                const double tangle = noise.noise(x + 0.03 * chip, y, 47.0,
                                                  kind == 3 ? 21.0 : 37.0) - 0.5;
                const double line = clamp01(1.0 - std::fabs(roots + 0.15 * grit) * 7.0);
                const double knot = clamp01(1.0 - std::fabs(tangle) * 9.0);
                cutVal = 0.42 * line + 0.24 * knot;
                lift = 0.42 * roots + 0.3 * tangle + 0.2 * chip;
                tone = 0.7 * roots + 0.42 * tangle + 0.2 * drift - 0.08;
            }
            s.groove = clamp01(cutVal);
            s.relief = s.scar + depth * (lift - 0.57 * cutVal);
            s.stain = tone;
            s.fleck = 0.0;
            s.hasStain = true;
            return true;
        }

        BarkField makeBarkFieldImpl(const Recipe& input, NoiseSource& noise,
                                    bool geometryGate, uint32_t seed) {
            Recipe p = barkSettings(input);
            const BarkType type = p.barkType;
            const char* typeKey = barkTypeKey(type);
            const GumSkin* gum = gumSkin(typeKey, p.species);
            const double grooveScale = p.grooveScale != 0.0 ? p.grooveScale : 1.0;
            const double grooveDepth = p.grooveDepth != 0.0 ? p.grooveDepth : 1.0;
            const double grainLean = p.grainLean;
            const char* presetType = evergreenBarkType(p.species);
            const bool nativeSkin = presetType != nullptr && same(presetType, typeKey);
            if (geometryGate && !barkIsCoarse(type) && !nativeSkin) return BarkField{};
            auto periodFace = [grooveScale](double n) {
                return math::jsMax(2.0, math::jsRound(n / grooveScale));
            };
            const bool plate = type == BarkType::Plate;
            const char* nb = nativeBark(p.species);
            const char* pattern = (nb != nullptr && same(nb, typeKey)) ? p.species : typeKey;
            const char* treatment = pattern;
            if (!same(pattern, typeKey) && isBroadleaf(pattern)) {
                treatment = nativeFinish(typeKey);
            } else if (same(typeKey, "fine") && same(p.species, "Sandbox Tree")) {
                treatment = "fine-grain";
            }
            const bool aspen = type == BarkType::Lenticel &&
                               same(p.species, "Quaking Aspen");
            const double scars = p.scars;
            const int knobCount =
                (type == BarkType::Fine && same(p.species, "Sandbox Tree"))
                    ? 13
                    : type == BarkType::Cork && same(p.species, "Knob Thorn") ? 5
                    : type == BarkType::Cork && same(p.species, "Small Knobwood") ? 7
                    : type == BarkType::Cork && same(p.species, "Sacred Coral Tree") ? 9
                                                                                   : 0;
            std::vector<SocketSite> sites;
            if (scars != 0.0 && type != BarkType::Ringed) sites = sockets(noise, scars);

            struct Knob {
                double x, y, size;
            };
            std::vector<Knob> bases;
            if (knobCount > 0) {
                for (int index = 0; index < knobCount * knobCount; index++) {
                    auto rand = [&](int k) {
                        return noise.noise(index / 97.0, k / 59.0, 97.0, 59.0);
                    };
                    const double size = rand(1) < 0.3 ? 0.0 : 0.105 + 0.143 * rand(2);
                    const double pad = 1.23 * size;
                    bases.push_back({pad + (1.0 - 2.0 * pad) * rand(3),
                                     pad + (1.0 - 2.0 * pad) * rand(4), size});
                }
            }

            std::vector<float> galleryTrails;
            if (gum != nullptr && same(gum->style, "gallery"))
                galleryTrails = gumGalleries(seed);

            NoiseSource* noisePtr = &noise;
            BarkField field;
            field.sample = [p, typeKey, pattern, treatment, grooveScale,
                            grooveDepth, grainLean, plate, aspen, sites, bases,
                            knobCount, noisePtr, periodFace, gum,
                            galleryTrails = std::move(galleryTrails)](double u, double v) -> BarkSample {
                BarkSample s;
                const double drift = noisePtr->noise(u, v, 5.0, 3.0) - 0.5;
                const double grain = noisePtr->noise(u, v, 15.0, 8.0) - 0.5;
                const double chip = noisePtr->noise(u, v, 47.0, 31.0) - 0.5;
                const double grit = noisePtr->noise(u, v, 133.0, 119.0) - 0.5;
                double x = u + 0.061 * drift + 0.024 * grain + 9e-3 * chip +
                           3e-3 * grit;
                x += grainLean * std::sin(2.0 * math::kPi * v) / 6.283185;
                double y = v + 0.058 * grain + 0.016 * chip + 5e-3 * grit;
                double wound = 0.0, rim = 0.0, rings = 0.0, core = 0.0;
                if (!sites.empty()) {
                    const double sx = (u - std::floor(u)) * (aspen ? 2.0 : 4.0);
                    const double sy = (v - std::floor(v)) * 3.0;
                    const size_t idx = static_cast<size_t>(std::floor(sy)) * 4u +
                                       static_cast<size_t>(std::floor(sx));
                    if (idx < sites.size() && sites[idx].size > 0.0) {
                        const SocketSite& site = sites[idx];
                        const double dy = (sy - std::floor(sy) - site.y) / site.size;
                        const double dx =
                            (sx - std::floor(sx) - site.x) / site.size + dy * site.slant;
                        const double d2 =
                            aspen ? std::pow(0.94 * std::fabs(dx) +
                                                 1.24 * std::fabs(dy + 0.57 * dx * dx),
                                             2.0)
                                  : 1.44 * dx * dx + site.stretch * dy * dy;
                        if (d2 < 0.105) {
                            const double bend = 1.0 - smooth01(d2 / 0.105);
                            x -= dx * bend * site.size * 0.188;
                            y += dy * bend * site.size * 0.054;
                            const double d = math::jsMax(
                                0.0, std::sqrt(d2) * 7.6 +
                                         chip * (gum != nullptr ? 0.76 : 0.29) +
                                         grit * 0.17);
                            core = 1.0 - smooth01((d - 0.27) * 2.6);
                            wound = 1.0 - smooth01(std::fabs(d - 0.53) * 6.0);
                            rim = (1.0 - smooth01(std::fabs(d - 0.86) * 2.75)) *
                                  (0.91 + grain);
                            rings = std::sin(d * 30.0 + 1.9 * grit) *
                                    (1.0 - smooth01(d * 0.74));
                            if (gum != nullptr) {
                                const double healed =
                                    bend * (0.32 + grain * 0.32 + chip * 0.25);
                                core *= healed;
                                wound *= healed;
                                rim *= healed * 0.52;
                                rings *= healed * 0.16;
                            }
                        }
                    }
                }
                const double face = noisePtr->noise(
                    x, y, periodFace(plate ? 11.0 : 24.0),
                    periodFace(plate ? 12.0 : 5.0));
                s.x = x;
                s.y = y;
                s.edge = 1.0;
                s.face = face;
                s.drift = drift;
                s.grain = grain;
                s.chip = chip;
                s.grit = grit;
                s.wound = wound;
                s.core = core;
                s.rings = rings;
                s.collar = rim;
                s.scar = 0.41 * rim - 0.39 * wound - 0.32 * core;
                s.groove = 0.0;
                s.relief = s.scar;
                s.stain = 0.0;
                s.fleck = 0.0;
                s.ink = 0.0;
                s.peelRoughness = 0.0;

                if (gum != nullptr) {
                    shedGumBark(s, *noisePtr, u, v, *gum, galleryTrails, grooveScale,
                                grooveDepth);
                } else if (treeFernBark(s, *noisePtr, u, v, typeKey, p, grooveDepth)) {
                    /* NZ tree fern roots */
                } else if (sheetSkin(typeKey, p.species) != nullptr) {
                    sheetBark(s, *noisePtr, u, v, typeKey, p, grooveScale, grooveDepth);
                } else if (evergreenBark(s, *noisePtr, u, v, p, typeKey, grooveScale,
                                         grooveDepth)) {
                    /* sculpted */
                } else if (flakeBark(s, *noisePtr, u, v, typeKey, p, grooveScale,
                                     grooveDepth)) {
                    /* scales */
                } else if (caneBark(s, *noisePtr, u, v, typeKey, p, grooveScale,
                                    grooveDepth)) {
                    /* cane */
                } else if (fractureProfile(pattern, typeKey) != nullptr &&
                           !(same(typeKey, "cork") &&
                             (same(p.species, "Operculicarya pachypus") ||
                              same(p.species, "Hackberry"))) &&
                           !(same(typeKey, "shaggy") &&
                             (same(p.species, "Shagbark Hickory") ||
                              same(p.species, "Shellbark Hickory"))) &&
                           !(same(typeKey, "block") &&
                             (same(p.species, "Tamboti") ||
                              same(p.species, "American Persimmon") ||
                              same(p.species, "Red Bloodwood") ||
                              same(p.species, "Marri")))) {
                    fractures(s, *noisePtr, typeKey, pattern, grooveScale, grooveDepth);
                } else {
                    structure(s, *noisePtr, u, v, p, typeKey, pattern, grooveScale,
                              grooveDepth, treatment);
                }
                if (knobCount > 0) {
                    const double a = (u + drift * 0.084 + chip * 6e-3) * knobCount;
                    const double b = (v + grain * 0.047) * knobCount;
                    const int col = static_cast<int>(std::floor(a)) -
                                    knobCount * static_cast<int>(std::floor(a / knobCount));
                    const int row = static_cast<int>(std::floor(b)) -
                                    knobCount * static_cast<int>(std::floor(b / knobCount));
                    const int idx = row * knobCount + col;
                    if (idx >= 0 && idx < static_cast<int>(bases.size()) &&
                        bases[idx].size > 0.0) {
                        const Knob& site = bases[idx];
                        const double d =
                            std::hypot(a - std::floor(a) - site.x,
                                       b - std::floor(b) - site.y) / site.size;
                        const double boss = math::jsMax(0.0, 1.0 - d);
                        const double collar =
                            1.0 - smooth01(std::fabs(d - 0.87) * 5.0);
                        const double rim2 =
                            1.0 - smooth01(std::fabs(d - 1.02) * 5.0);
                        const double cover = smooth01(boss * 4.0);
                        const bool spines =
                            same(typeKey, "fine") && same(p.species, "Sandbox Tree");
                        s.relief = s.relief * (1.0 - cover) + 0.91 * boss +
                                   0.17 * collar;
                        s.groove = math::jsMax(s.groove * (1.0 - cover), 0.86 * rim2);
                        s.stain += 0.21 * collar -
                                   (spines ? 0.62 : 0.36) *
                                       smooth01((boss - (spines ? 0.05 : 0.66)) * 4.0);
                    }
                }
                return s;
            };
            return field;
        }

        /* bark.js paintBark(). */
        void paintBarkImpl(const Recipe& input, NoiseSource& noise, uint32_t seed,
                           const double tint[3], MapBuffers& out) {
            Recipe p = barkSettings(input);
            const char* typeKey = barkTypeKey(p.barkType);
            const BarkField barkField = makeBarkFieldImpl(p, noise, false, seed);
            const GumSkin* gum = gumSkin(typeKey, p.species);
            const SheetSkin* sheet = sheetSkin(typeKey, p.species);
            const bool snakebark = same(typeKey, "fibrous") &&
                                   same(p.species, "Red Snakebark Maple");
            const bool cherry = same(typeKey, "plate") &&
                                same(p.species, "Black Cherry");
            const bool aleppo = same(typeKey, "plate") &&
                                same(p.species, "Aleppo Pine");
            const bool dogwood =
                (same(typeKey, "satin") && same(p.species, "Red Osier Dogwood")) ||
                (same(typeKey, "smooth") && same(p.species, "Common Dogwood"));
            const bool willow =
                (same(typeKey, "smooth") &&
                 (same(p.species, "Purple Willow") ||
                  same(p.species, "Creeping Willow"))) ||
                (same(typeKey, "fine") && same(p.species, "Pussy Willow"));
            const bool ninebark = same(typeKey, "paper") &&
                                  same(p.species, "Common Ninebark");
            const bool fineSkin =
                snakebark || sheet != nullptr || same(typeKey, "mottled") ||
                same(typeKey, "smooth") || same(typeKey, "satin") ||
                same(typeKey, "lenticel") || same(typeKey, "lace") ||
                same(typeKey, "spotted") || same(typeKey, "scribbly") ||
                (same(typeKey, "paper") &&
                 (same(p.species, "Silver Birch") ||
                  same(p.species, "Paper Birch") ||
                  same(p.species, "Mountain Birch") ||
                  same(p.species, "River Birch"))) ||
                (same(typeKey, "scroll") && same(p.species, "Himalayan Birch"));
            JsRandom randomGrain(seed);
            const double weather = p.weathering;
            const double juvenile = 1.0 - smooth01(p.barkDevelopment);
            const uint32_t n = out.n;
            for (uint32_t j = 0, i2 = 0; j < n; j++) {
                for (uint32_t k = 0; k < n; k++, i2++) {
                    const double u = (static_cast<double>(k) + 0.5) / n;
                    const double v = (static_cast<double>(j) + 0.5) / n;
                    const BarkSample sample = barkField(u, v);
                    const double x = sample.x;
                    const double y = sample.y;
                    const double edge = sample.edge;
                    const double drift = sample.drift;
                    const double grain = sample.grain;
                    const double chip = sample.chip;
                    const double grit = sample.grit;
                    const double groove = sample.groove;
                    const double relief = sample.relief;
                    const double stain = sample.stain;
                    const double underLayer = sample.fleck;
                    const double socket = sample.scar;
                    const double core = sample.core;
                    const double collar = sample.collar;
                    const double rings = sample.rings;
                    const double wound = sample.wound;
                    const double* tones = sample.hasTint ? sample.tint : nullptr;
                    const double ink = sample.ink;
                    const double peelRoughness = sample.peelRoughness;
                    const double dust = randomGrain() - 0.5;
                    const double fibre = noise.noise(x, y, 98.0, 18.0) - 0.5;
                    const double thread =
                        noise.noise(x + 2e-3 * grit, y, 237.0, 48.0) - 0.5;
                    const double flake = noise.noise(x, y, 86.0, 93.0) - 0.5;
                    const double pore = noise.noise(x, y, 213.0, 237.0) - 0.5;
                    const double streak = noise.noise(x, y, 42.0, 7.0) - 0.5;
                    const double mottling = noise.noise(u, v, 7.0, 10.0) - 0.5;
                    double h = 0.0;
                    double value = 0.0;
                    double exposed = 0.0;
                    double cavity = 0.0;
                    double ash = 0.0;
                    double tintBuf[3] = {1.0, 1.0, 1.0};
                    const double* layerTint = nullptr;

                    if (gum != nullptr) {
                        const double warm = gum->warm * (1.0 - underLayer);
                        const double cool = gum->cool * smooth01(underLayer);
                        tintBuf[0] = 1.0 + warm - cool * 0.54;
                        tintBuf[1] = 1.0 - 0.4 * warm;
                        tintBuf[2] = 1.0 - warm + cool;
                        if (ink != 0.0) {
                            tintBuf[0] *= 1.0 - 0.1 * ink;
                            tintBuf[1] *= 1.0 - 0.38 * ink;
                            tintBuf[2] *= 1.0 - 0.56 * ink;
                        }
                        layerTint = tintBuf;
                        h = 0.48 + relief - socket + 0.016 * fibre + 0.019 * streak +
                            0.017 * pore;
                        cavity = groove * 0.57;
                        exposed = 0.09 + 0.24 * groove;
                        value = (same(gum->style, "powder") ? 0.952 : 0.987) + stain +
                                0.11 * drift + 0.061 * grain + 0.052 * streak +
                                0.033 * chip;
                    } else if (sample.hasStain) {
                        const double roughness = fineSkin ? 0.24 : 1.0;
                        const double fissure = smooth01((groove - 0.36) * 2.4);
                        const double fibres =
                            (0.21 * fibre +
                             (same(typeKey, "stringybark") ? 0.21 : 0.16) * thread +
                             0.1 * streak) *
                            roughness;
                        h = 0.46 + relief - socket + fibres + 0.07 * pore -
                            0.12 * fissure;
                        cavity = clamp01(0.51 * groove + 0.39 * fissure +
                                         0.1 * roughness * flake);
                        exposed = clamp01(0.48 * groove + 0.72 * underLayer +
                                          0.11 * grain);
                        ash = clamp01(0.21 + 0.29 * grain + 0.27 * drift -
                                      0.51 * cavity) *
                              (same(typeKey, "ironbark") ? 0.2
                               : tones ? 0.22
                               : fineSkin ? 0.45
                                          : 0.74);
                        value = 0.94 + stain + 0.16 * grain + 0.11 * drift +
                                fibres + 0.11 * flake + 0.12 * chip + 0.32 * relief;
                        if (tones != nullptr) layerTint = tones;
                        if (same(typeKey, "smooth") &&
                            same(p.species, "Quiver Tree")) {
                            tintBuf[0] = 1.02;
                            tintBuf[1] = 0.88 + 0.21 * underLayer;
                            tintBuf[2] = 0.74 + 0.52 * underLayer;
                            layerTint = tintBuf;
                        } else if (same(typeKey, "fibrous") &&
                                   same(p.species, "English Yew")) {
                            tintBuf[0] = 1.08 - 0.24 * underLayer;
                            tintBuf[1] = 0.96 + 0.14 * underLayer;
                            tintBuf[2] = 0.91 + 0.24 * underLayer;
                            layerTint = tintBuf;
                        } else if (same(typeKey, "paper") &&
                                   same(p.species, "River Birch")) {
                            tintBuf[0] = 0.95 - 0.09 * underLayer;
                            tintBuf[1] = 1.18 - 0.38 * underLayer;
                            tintBuf[2] = 1.43 - 0.61 * underLayer;
                            layerTint = tintBuf;
                        } else if (same(typeKey, "lace") ||
                                   same(typeKey, "spotted")) {
                            if (tones != nullptr) {
                                layerTint = tones;
                            } else {
                                tintBuf[0] = 0.98 + 0.13 * underLayer;
                                tintBuf[1] = 1.0;
                                tintBuf[2] = 0.98 - 0.22 * underLayer;
                                layerTint = tintBuf;
                            }
                        } else if (same(typeKey, "satin") &&
                                   same(p.species, "Tibetan Cherry")) {
                            tintBuf[0] = 1.0;
                            tintBuf[1] = 0.92 + 0.75 * underLayer;
                            tintBuf[2] = 0.89 + 0.93 * underLayer;
                            layerTint = tintBuf;
                        } else if (same(typeKey, "satin") &&
                                   same(p.species, "Striped Maple")) {
                            tintBuf[0] = 1.0;
                            tintBuf[1] = 1.0 - 0.09 * underLayer;
                            tintBuf[2] = 1.0 + 0.65 * underLayer;
                            layerTint = tintBuf;
                        }
                        if (snakebark) {
                            const double rust =
                                smooth01((chip + 0.32 * grit - 0.36) * 8.0);
                            tintBuf[0] = 1.0 + 0.09 * rust;
                            tintBuf[1] = 1.0;
                            tintBuf[2] = 1.0 + 0.55 * underLayer - 0.07 * rust;
                            layerTint = tintBuf;
                        }
                        if (ink != 0.0 && layerTint != nullptr) {
                            tintBuf[0] = layerTint[0] * (1.0 - 0.1 * ink);
                            tintBuf[1] = layerTint[1] * (1.0 - 0.38 * ink);
                            tintBuf[2] = layerTint[2] * (1.0 - 0.56 * ink);
                            layerTint = tintBuf;
                        }
                    } else if (same(typeKey, "paper")) {
                        const double yy =
                            v + 0.022 * drift + 0.008 * grain + 0.002 * grit;
                        const double slit = smooth01(
                            (noise.noise(u + 0.01 * chip, yy, 22.0, 173.0) +
                             0.1 * dust + 0.16 * flake - 0.735) *
                            7.0);
                        const double peel =
                            noise.noise(x, yy, 9.0, 18.0) + 0.31 * chip +
                            0.21 * grit + 0.14 * pore;
                        const double scar = smooth01((peel - 0.71) * 11.0);
                        const double crease =
                            noise.noise(u, yy + 0.002 * pore, 7.0, 89.0);
                        const double strip =
                            smooth01((crease + chip * 0.24 - 0.72) * 12.0);
                        const double curl =
                            (1.0 - smooth01(std::fabs(crease - 0.77) * 19.0)) *
                            smooth01(0.47 + grain + chip);
                        const double lip =
                            1.0 - smooth01(std::fabs(peel - 0.69) * 22.0);
                        h = 0.48 + 0.14 * grain - 0.31 * slit - 0.4 * scar +
                            0.19 * lip + 0.055 * fibre + 0.17 * curl - 0.11 * strip;
                        cavity =
                            clamp01(0.88 * scar + 0.63 * slit + 0.24 * strip);
                        exposed = 0.52 * scar + 0.24 * slit + 0.18 * strip;
                        value = 1.01 + 0.26 * drift + 0.13 * chip + 0.17 * lip -
                                0.19 * scar + 0.19 * curl;
                    } else if (same(typeKey, "rainbow")) {
                        static const double layers[6][3] = {
                            {0.79, 1.03, 0.66}, {0.55, 0.82, 0.6}, {0.55, 0.74, 1.13},
                            {0.78, 0.63, 0.98}, {1.36, 0.77, 0.47}, {0.82, 0.48, 0.56}};
                        double top = 0.0, near = 1.0;
                        for (int s = 1; s < 6; s++) {
                            const double strip =
                                0.46 * noise.noise(x + 0.171 * s, y + 0.37 * s, 9.0, 2.0) +
                                0.54 * noise.noise(x + 0.31 * s, y + 0.23 * s, 27.0, 2.0) +
                                0.13 * streak + 0.09 * fibre + 0.02 * flake;
                            const double past = strip - 0.585 - 0.012 * s;
                            if (past > 0.0) {
                                top = static_cast<double>(s);
                                near = past;
                            } else {
                                near = math::jsMin(near, -past);
                            }
                        }
                        tintBuf[0] = layers[static_cast<int>(top)][0];
                        tintBuf[1] = layers[static_cast<int>(top)][1];
                        tintBuf[2] = layers[static_cast<int>(top)][2];
                        layerTint = tintBuf;
                        const double edge2 = 1.0 - smooth01(near * 34.0);
                        h = 0.57 - 0.021 * top + 0.08 * edge2 + 0.05 * fibre +
                            0.03 * thread;
                        cavity = 0.13 * edge2;
                        exposed = 0.0;
                        value = 0.99 + 0.2 * drift + 0.16 * grain + 0.42 * streak +
                                0.2 * fibre;
                    } else if (same(typeKey, "ringed")) {
                        const double ring =
                            v * 13.0 + 0.23 * std::sin(v * 12.0 * math::kPi) +
                            0.11 * std::sin(v * 4.0 * math::kPi) + 0.26 * drift +
                            0.13 * grain + 0.075 * chip + 0.035 * grit;
                        const double seam = ring - std::floor(ring);
                        const double scar = 1.0 - smooth01(seam * 4.7);
                        const double tear = smooth01(
                            (fibre + thread * 0.35 + 0.24 * chip - 0.27) * 8.0);
                        h = 0.32 + 0.29 * seam - 0.37 * scar + 0.18 * fibre -
                            0.14 * tear;
                        cavity = 0.68 * scar + 0.24 * tear;
                        exposed = 0.39 * tear + 0.28 * scar;
                        value = 0.79 + 0.36 * seam + 0.31 * grain + 0.18 * thread +
                                0.26 * fibre + 0.24 * flake;
                    } else {
                        const double line =
                            (1.0 - smooth01(std::fabs(fibre + 0.05 * thread) * 14.0)) *
                            smooth01(2.0 * chip + 0.57);
                        const double scar = smooth01(
                            (noise.noise(x, y, 14.0, 92.0) + 0.12 * grit - 0.77) * 7.0);
                        h = 0.44 + 0.16 * grain + 0.19 * streak + 0.09 * fibre +
                            0.09 * thread - 0.17 * line - 0.14 * scar;
                        cavity = 0.34 * line + 0.23 * scar;
                        ash = 0.31 + 0.43 * drift;
                        value = 0.97 + 0.36 * drift + 0.2 * chip + 0.19 * grain +
                                0.18 * streak + 0.12 * flake;
                    }

                    h += socket;
                    const double fleck =
                        noise.noise(x * 2.0, y * 2.0, 223.0, 177.0) - 0.5;
                    const double hair =
                        noise.noise((x + 16e-4 * pore) * 3.0, y, 227.0, 109.0) - 0.5;
                    const double fine = 0.41 * fleck + 0.29 * hair + 0.3 * dust;
                    const double pit = smooth01((pore + 0.63 * fine + 0.22 * grit -
                                                 0.33) *
                                                10.0);
                    const double crack =
                        (1.0 - smooth01(std::fabs(thread + 0.46 * hair +
                                                  0.14 * dust) *
                                        10.0)) *
                        smooth01((grain + fibre + 0.32) * 2.0);
                    const double worn =
                        smooth01(0.48 + 0.74 * mottling + 1.1 * chip + 0.97 * streak +
                                 0.61 * fine);
                    const double scuff =
                        smooth01((flake + 0.6 * pore + 0.62 * grit + fine * 0.62 -
                                  0.31) *
                                 10.0) *
                        worn;
                    const double splinters = 0.36 * hair + 0.28 * fleck + 0.18 * dust -
                                             0.27 * crack - 0.39 * pit + 0.28 * scuff;
                    const bool softMask = same(typeKey, "smooth") ||
                                          same(typeKey, "lenticel") ||
                                          same(typeKey, "satin") ||
                                          same(typeKey, "spotted") ||
                                          same(typeKey, "scribbly") ||
                                          same(typeKey, "mottled");
                    const double mask = (softMask || sheet != nullptr)
                                            ? 0.25
                                        : same(typeKey, "paper") ? 0.45
                                        : same(typeKey, "fine") ? 0.6
                                                                : 1.0;
                    const double weathered =
                        mask * (0.48 + 0.54 * worn) * (1.0 - 0.55 * cavity);
                    h += (0.26 * splinters + 0.11 * scuff) * weathered + 0.09 * rings;
                    value += (splinters + 0.13 * scuff) * weathered + 0.13 * rings +
                             0.17 * collar - 0.21 * core;
                    cavity = clamp01(cavity + 0.42 * wound + 0.34 * core +
                                     0.18 * pit * mask);
                    exposed = clamp01(exposed + 0.24 * scuff + 0.46 * core +
                                      0.19 * collar);
                    if (juvenile != 0.0) {
                        const double lenticel = smooth01(
                            (noise.noise(u, v, 24.0, 180.0) + 0.08 * grit - 0.73) * 8.0);
                        const double skin =
                            0.46 + 0.11 * grain + 0.07 * streak + 0.045 * hair +
                            0.057 * lenticel;
                        const double mix =
                            juvenile * (same(typeKey, "ringed") ? 0.42 : 0.92);
                        h += (skin - h) * mix;
                        value += (0.88 + 0.23 * drift + 0.26 * grain + 0.24 * lenticel -
                                  value) *
                                 mix;
                        cavity *= 1.0 - mix;
                        exposed *= 1.0 - mix;
                        ash *= 1.0 - mix;
                    }
                    if (aleppo && juvenile < 1.0) {
                        const double fiss = noise.cells(x + 0.014 * streak,
                                                        y + 0.012 * grain, 11.0, 5.0);
                        const double broken = smooth01(
                            (0.104 + 0.071 * chip + 0.087 * grit - fiss) * 15.0);
                        const double skin = smooth01(
                            0.68 + 1.9 * mottling + 1.2 * fibre + 0.73 * flake -
                            1.27 * broken);
                        const double mature = 1.0 - juvenile;
                        h += (0.12 * skin - 0.22 * broken) * mature *
                             (p.grooveDepth != 0.0 ? p.grooveDepth : 1.0);
                        cavity = math::jsMax(cavity, 0.69 * broken * mature);
                        ash += 0.42 * skin * mature;
                        exposed += 0.89 * (1.0 - skin) * mature;
                    }
                    const double island =
                        0.61 * noise.noise(u, v, 11.0, 13.0) +
                        0.24 * noise.noise(u, v, 34.0, 39.0) +
                        0.15 * noise.noise(u, v, 71.0, 85.0);
                    const double border =
                        island + 0.14 * grit + 0.11 * fine + 0.05 * pore -
                        (0.83 - p.lichen * 0.39);
                    const double spread =
                        math::jsMin(1.0, p.lichen * 4.0) * (1.0 - 0.78 * cavity);
                    const double colony = smooth01(border * 28.0) * spread;
                    const double margin =
                        (1.0 - smooth01(std::fabs(border - 0.022) * 29.0)) * spread;
                    const double chalk =
                        clamp01(0.41 + 0.9 * flake + 0.42 * pore + 0.6 * mottling +
                                0.43 * margin + 0.7 * fine);
                    const double texture =
                        0.115 * grit + 0.16 * pore + 0.09 * dust + 0.09 * flake;
                    const double faded =
                        weather * smooth01(0.56 + 1.4 * drift + 0.85 * mottling +
                                           0.66 * thread - 0.61 * cavity);
                    const double tone =
                        (value + texture + 0.21 * ash + 0.17 * faded) *
                        (1.0 - cavity * 0.58);
                    const double warmth = 0.19 * exposed - 0.115 * ash - 0.21 * faded;
                    double contrast = cherry
                                          ? 0.44 + 0.83 * smooth01(edge * 5.0)
                                          : 1.0;
                    if (ninebark) {
                        const double peel = noise.cells(x + 8e-3 * thread, y,
                                                        13.0, 1.0);
                        contrast = 0.57 + 0.45 * smooth01(peel * 9.0) +
                                   0.49 * std::exp(-std::fabs(peel - 0.105) * 52.0);
                    }
                    double lenticels = 0.0;
                    if (dogwood || willow) {
                        const double pore2 =
                            noise.noise(u + 8e-3 * chip, v, dogwood ? 26.0 : 39.0,
                                        dogwood ? 48.0 : 64.0);
                        lenticels =
                            smooth01((pore2 + 0.047 * grit - 0.824) * 13.0) *
                            (dogwood ? 0.84 : 0.48);
                        h += 0.14 * lenticels;
                        value += 0.24 * streak + 0.21 * drift;
                        if (willow)
                            exposed += 0.43 * smooth01(0.51 + 1.6 * grain + drift);
                    }
                    const size_t idx = static_cast<size_t>(i2) * 4u;
                    for (int c = 0; c < 3; c++) {
                        const double base =
                            tint[c] * (1.0 + (1.0 - static_cast<double>(c)) * warmth) *
                            (layerTint != nullptr ? layerTint[c] : 1.0);
                        const double lichen =
                            (c == 0 ? 0.28 : c == 1 ? 0.34 : 0.18) +
                            0.43 * chalk;
                        const double crust =
                            (c == 2 ? 0.625 : 0.71) + 0.13 * fine;
                        const double colour =
                            tone * base * (1.0 - 0.89 * colony) +
                            0.89 * colony * (lichen + texture);
                        const double surface =
                            (colour + (crust - colour) * margin * 0.76) * contrast;
                        out.albedo[idx + static_cast<size_t>(c)] = clamp8(
                            255.0 * (surface + lenticels *
                                                   (0.89 - 0.074 * static_cast<double>(c) -
                                                    surface)));
                    }
                    out.albedo[idx + 3u] = 255;
                    const double elevation =
                        h + 0.14 * texture + 0.084 * margin + 0.138 * colony;
                    out.height[i2] = f32(elevation * p.ridges);
                    out.orm[idx] = clamp8(
                        255.0 * clamp01(0.99 - 0.39 * cavity + 0.05 * grit));
                    out.orm[idx + 1u] = clamp8(
                        255.0 * clamp01(p.roughness + peelRoughness +
                                        0.16 * cavity - 0.19 * exposed +
                                        0.13 * ash + texture + 0.12 * fine -
                                        0.12 * colony));
                    out.orm[idx + 3u] = clamp8(
                        255.0 * clamp01(0.23 + 0.61 * elevation));
                }
            }
        }

    }  // namespace

    Recipe barkSettings(const Recipe& input) {
        Recipe p = input;
        if (p.barkSource != nullptr && !same(p.barkSource, "native")) {
            p.species = p.barkSource;
        } else if (same(p.species, "Ant Tree") && p.barkType == BarkType::Shaggy) {
            p.barkType = BarkType::Mottled;
            p.grooveDepth = 0.6;
        } else if (same(p.species, "Dahurian Birch") &&
                   p.barkType == BarkType::Scroll) {
            p.barkType = BarkType::Mottled;
            p.grooveScale = 0.4 * (p.grooveScale != 0.0 ? p.grooveScale : 1.0);
            p.grooveDepth = 3.0 * (p.grooveDepth != 0.0 ? p.grooveDepth : 1.0);
        } else if (p.barkType == BarkType::Ringed &&
                   (same(p.species, "Licuri Palm") ||
                    same(p.species, "Jelly Palm") ||
                    same(p.species, "Caranday Palm"))) {
            p.species = "Date Palm";
        }
        return p;
    }

    BarkField makeBarkField(const Recipe& p, NoiseSource& noise, uint32_t seed) {
        return makeBarkFieldImpl(p, noise, true, seed);
    }

    void paintBark(const Recipe& p,
                   NoiseSource& noise,
                   uint32_t seed,
                   const double tint[3],
                   MapBuffers& out) {
        paintBarkImpl(p, noise, seed, tint, out);
    }

}  // namespace engine::proctree::detail
