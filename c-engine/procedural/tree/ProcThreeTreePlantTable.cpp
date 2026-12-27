// Decoder and accessors for the generated plant data tables
// (ProcThreeTreeMeadowData.cpp): the meadow/seed-head/tussock records.
// Record format: table|name|numbers|strings, k=v pairs separated by ';'.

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

namespace engine::proctree::detail {
    namespace {
        struct Row {
            const char* table = nullptr;
            PlantRecord record;
        };

        class Pool {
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

        double toNum(std::string_view f) {
            if (f.empty()) return 0.0;
            char buf[64];
            if (f.size() < sizeof(buf)) {
                std::memcpy(buf, f.data(), f.size());
                buf[f.size()] = '\0';
                return std::strtod(buf, nullptr);
            }
            const std::string copy(f);
            return std::strtod(copy.c_str(), nullptr);
        }

        void parsePairs(std::string_view field,
                        Pool& pool,
                        std::vector<std::pair<const char*, double>>* numbers,
                        std::vector<std::pair<const char*, const char*>>* strings) {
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
                if (numbers != nullptr) numbers->emplace_back(pool.intern(key), toNum(value));
                if (strings != nullptr) strings->emplace_back(pool.intern(key), pool.intern(value));
            }
        }

        std::vector<PlantRecord*> load() {
            static Pool pool;
            std::vector<PlantRecord*> rows;
            auto loadChunks = [&](const char* const* chunks, unsigned count) {
                for (unsigned chunk = 0; chunk < count; chunk++) {
                    const std::string_view blob(chunks[chunk]);
                    size_t pos = 0;
                    while (pos < blob.size()) {
                        size_t nl = blob.find('\n', pos);
                        if (nl == std::string_view::npos) nl = blob.size();
                        const std::string_view line = blob.substr(pos, nl - pos);
                        pos = nl + 1;
                        if (line.empty()) continue;
                        const size_t b1 = line.find('|');
                        if (b1 == std::string_view::npos) continue;
                        const size_t b2 = line.find('|', b1 + 1);
                        if (b2 == std::string_view::npos) continue;
                        const size_t b3 = line.find('|', b2 + 1);
                        const std::string_view table = line.substr(0, b1);
                        const std::string_view name = line.substr(b1 + 1, b2 - b1 - 1);
                        const std::string_view nums = line.substr(b2 + 1, (b3 == std::string_view::npos ? line.size() : b3) - b2 - 1);
                        const std::string_view strs = b3 == std::string_view::npos ? std::string_view{} : line.substr(b3 + 1);
                        auto* row = new PlantRecord();  // leaked on purpose: process-lifetime table
                        row->table = pool.intern(table);
                        row->name = pool.intern(name);
                        parsePairs(nums, pool, &row->numbers, nullptr);
                        parsePairs(strs, pool, nullptr, &row->strings);
                        rows.push_back(row);
                    }
                }
            };
            loadChunks(kProfileTableChunks, kProfileTableChunkCount);
            loadChunks(kPlantTableChunks, kPlantTableChunkCount);
            loadChunks(kShrubTableChunks, kShrubTableChunkCount);
            loadChunks(kFruitTableChunks, kFruitTableChunkCount);
            loadChunks(kFlowerTableChunks, kFlowerTableChunkCount);
            loadChunks(kBranchletTableChunks, kBranchletTableChunkCount);
            loadChunks(kFrondTableChunks, kFrondTableChunkCount);
            loadChunks(kCrownTableChunks, kCrownTableChunkCount);
            loadChunks(kCountryTableChunks, kCountryTableChunkCount);
            return rows;
        }

        const std::vector<PlantRecord*>& rows() {
            static const std::vector<PlantRecord*> table = load();
            return table;
        }
    }  // namespace

    double PlantRecord::num(const char* key, double fallback) const {
        for (const auto& [k, v] : numbers) {
            if (std::strcmp(k, key) == 0) return v;
        }
        return fallback;
    }

    Opt PlantRecord::opt(const char* key) const {
        for (const auto& [k, v] : numbers) {
            if (std::strcmp(k, key) == 0) return v;
        }
        return std::nullopt;
    }

    const char* PlantRecord::str(const char* key) const {
        for (const auto& [k, v] : strings) {
            if (std::strcmp(k, key) == 0) return v;
        }
        return nullptr;
    }

    bool PlantRecord::has(const char* key) const {
        for (const auto& [k, v] : numbers) {
            if (std::strcmp(k, key) == 0) return true;
        }
        for (const auto& [k, v] : strings) {
            if (std::strcmp(k, key) == 0) return true;
        }
        return false;
    }

    void fillFlowerExtra(const char* species, FlowerSpec& spec) {
        const PlantRecord* rec = plantRecordFind("flowerExtra", species);
        if (rec == nullptr) return;
        auto strIf = [&](const char* key, const char*& dst) {
            if (rec->has(key)) dst = rec->str(key);
        };
        auto numIf = [&](const char* key, double& dst) {
            if (rec->has(key)) dst = rec->num(key, dst);
        };
        strIf("style", spec.style);
        strIf("boss", spec.boss);
        strIf("filament", spec.filament);
        strIf("anther", spec.anther);
        strIf("sepals", spec.sepals);
        strIf("tubeColour", spec.tubeColour);
        strIf("marked", spec.marked);
        strIf("eye", spec.eye);
        strIf("kind", spec.kind);
        strIf("head", spec.head);
        strIf("pose", spec.pose);
        strIf("profile", spec.profile);
        strIf("colour", spec.colour);
        strIf("stalk", spec.stalk);
        strIf("core0", spec.core0);
        strIf("core1", spec.core1);
        strIf("solid", spec.solid);
        strIf("tips", spec.tips);

        numIf("size", spec.size);
        numIf("per", spec.per);
        numIf("hair", spec.hair);
        numIf("core", spec.core);
        numIf("f", spec.f);
        numIf("r", spec.r);
        numIf("from", spec.from);
        numIf("taper", spec.taper);
        numIf("shrink", spec.shrink);
        numIf("bare", spec.bare);
        numIf("light", spec.light);
        numIf("apex", spec.apex);
        numIf("cover", spec.cover);
        numIf("girth", spec.girth);
        numIf("shade", spec.shade);
        numIf("stem", spec.stem);
        numIf("stemWidth", spec.stemWidth);
        spec.hasStem = rec->has("stem");
        spec.hasStemWidth = rec->has("stemWidth");
        spec.hasF = rec->has("f");
        spec.hasR = rec->has("r");
        spec.hasCover = rec->has("cover");
        spec.hasFrom = rec->has("from");
        spec.hasTaper = rec->has("taper");
        spec.hasShrink = rec->has("shrink");
        numIf("petals", spec.petals);
        numIf("wide", spec.wide);
        spec.hasWide = rec->has("wide");
        numIf("bossSize", spec.bossSize);
        spec.hasBossSize = rec->has("bossSize");
        numIf("rays", spec.rays);
        spec.hasRays = rec->has("rays");
        numIf("cup", spec.cup);
        numIf("fold", spec.fold);
        numIf("curl", spec.curl);
        numIf("clawAt", spec.clawAt);
        spec.hasClawAt = rec->has("clawAt");
        numIf("bossSize", spec.bossSize);
        spec.hasBossHeight = rec->has("bossHeight");
        spec.bossHeight = rec->num("bossHeight", 0.0);
        numIf("bossAt", spec.bossAt);
        spec.hasStamens = rec->has("stamens0") || rec->has("stamens1");
        spec.stamens[0] = rec->num("stamens0", 0.0);
        spec.stamens[1] = rec->num("stamens1", 0.0);
        if (rec->has("stamens")) {
            const double count = rec->num("stamens", 0.0);
            spec.hasStamens = count != 0.0;
            spec.stamens[0] = count;
            spec.stamens[1] = count;
        }
        numIf("stamen", spec.stamen);
        numIf("stamenSpread", spec.stamenSpread);
        numIf("stamenWidth", spec.stamenWidth);
        spec.hasRise = rec->has("rise");
        spec.rise = rec->num("rise", spec.rise);
        spec.hasWhorls = rec->has("whorls");
        spec.whorls = rec->num("whorls", spec.whorls);
        spec.hasTube = rec->has("tube");
        spec.tube = rec->num("tube", spec.tube);

        numIf("pale", spec.pale);
        numIf("arch", spec.arch);
        spec.hasArch = rec->has("arch");
        numIf("berries", spec.berries);
        numIf("bore", spec.bore);
        spec.hasBore = rec->has("bore");
        numIf("calyx", spec.calyx);
        spec.hasCalyx = rec->has("calyx");
        numIf("coarse", spec.coarse);
        spec.hasCoarse = rec->has("coarse");
        numIf("crest", spec.crest);
        numIf("end", spec.end);
        spec.hasEnd = rec->has("end");
        numIf("eyeReach", spec.eyeReach);
        spec.hasEyeReach = rec->has("eyeReach");
        numIf("face", spec.face);
        numIf("frill", spec.frill);
        numIf("hairCover", spec.hairCover);
        spec.hasHairCover = rec->has("hairCover");
        numIf("lean", spec.lean);
        spec.hasLean = rec->has("lean");
        numIf("leanTip", spec.leanTip);
        spec.hasLeanTip = rec->has("leanTip");
        numIf("lip", spec.lip);
        spec.hasLip = rec->has("lip");
        numIf("lobe", spec.lobe);
        spec.hasLobe = rec->has("lobe");
        numIf("lobeCup", spec.lobeCup);
        spec.hasLobeCup = rec->has("lobeCup");
        numIf("lobes", spec.lobes);
        spec.hasLobes = rec->has("lobes");
        numIf("long", spec.bellLong);
        spec.hasLong = rec->has("long");
        numIf("outer", spec.outer);
        numIf("rib", spec.rib);
        spec.hasRib = rec->has("rib");
        numIf("ribs", spec.ribs);
        spec.hasRibs = rec->has("ribs");
        numIf("sag", spec.sag);
        spec.hasSag = rec->has("sag");
        numIf("spin", spec.spin);
        spec.hasSpin = rec->has("spin");
        numIf("steps", spec.steps);
        spec.hasSteps = rec->has("steps");
        numIf("throat", spec.throat);
        spec.hasThroat = rec->has("throat");
        numIf("tilt", spec.tilt);
        spec.hasTilt = rec->has("tilt");
        numIf("waist", spec.waist);
        spec.hasWaist = rec->has("waist");
        numIf("wood", spec.wood);
        numIf("trunk", spec.trunk);
        numIf("w", spec.w);
        numIf("around", spec.around);
        spec.hasAround = rec->has("around");
        spec.airy = rec->has("airy") && rec->num("airy", 0.0) != 0.0;
        spec.round = rec->has("round") && rec->num("round", 0.0) != 0.0;
        spec.show = rec->has("show") && rec->num("show", 0.0) != 0.0;
        spec.reflex = rec->has("reflex") && rec->num("reflex", 0.0) != 0.0;
        if (rec->has("n0") || rec->has("n1")) {
            spec.hasN = true;
            spec.nArray = true;
            spec.n[0] = rec->num("n0", 0.0);
            spec.n[1] = rec->num("n1", 0.0);
        }
        if (rec->has("n")) {
            const double value = rec->num("n", 0.0);
            spec.hasN = true;
            spec.nArray = false;
            spec.n[0] = value;
            spec.n[1] = value;
        }
        if (rec->has("hairs0") || rec->has("hairs1")) {
            spec.hasHairs = true;
            spec.hairs[0] = rec->num("hairs0", 0.0);
            spec.hairs[1] = rec->num("hairs1", 0.0);
        }
        if (rec->has("hairs")) {
            const double value = rec->num("hairs", 0.0);
            spec.hasHairs = true;
            spec.hairs[0] = value;
            spec.hairs[1] = value;
        }
        if (rec->has("sides0") || rec->has("sides1")) {
            spec.hasSides = true;
            spec.sides[0] = rec->num("sides0", 0.0);
            spec.sides[1] = rec->num("sides1", 0.0);
        }
        if (rec->has("sides")) {
            const double value = rec->num("sides", 0.0);
            spec.hasSides = true;
            spec.sides[0] = value;
            spec.sides[1] = value;
        }
        if (rec->has("along0") || rec->has("along1")) {
            spec.hasAlong = true;
            spec.along[0] = rec->num("along0", 0.0);
            spec.along[1] = rec->num("along1", 0.0);
        }
        if (rec->has("apexAt0") || rec->has("apexAt1")) {
            spec.hasApexAt = true;
            spec.apexAt[0] = rec->num("apexAt0", 0.0);
            spec.apexAt[1] = rec->num("apexAt1", 0.0);
        }
        if (rec->has("shadeCount")) {
            spec.shadeCount = static_cast<int>(rec->num("shadeCount", 0.0));
            if (spec.shadeCount > 8) spec.shadeCount = 8;
            for (int i = 0; i < 8; i++) {
                const std::string key = "shades" + std::to_string(i);
                if (rec->has(key.c_str())) spec.shades[i] = rec->str(key.c_str());
                else spec.shades[i] = nullptr;
            }
        }
    }

    const PlantRecord* plantRecordFind(const char* table, const char* name) {
        if (table == nullptr || name == nullptr) return nullptr;
        for (const PlantRecord* row : rows()) {
            if (std::strcmp(row->table, table) == 0 && std::strcmp(row->name, name) == 0) return row;
        }
        return nullptr;
    }
}  // namespace engine::proctree::detail
