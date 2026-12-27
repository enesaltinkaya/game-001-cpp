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
            loadChunks(kPlantTableChunks, kPlantTableChunkCount);
            loadChunks(kShrubTableChunks, kShrubTableChunkCount);
            loadChunks(kFruitTableChunks, kFruitTableChunkCount);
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
        spec.style = rec->str("style");
        spec.boss = rec->str("boss");
        spec.filament = rec->str("filament");
        spec.anther = rec->str("anther");
        spec.sepals = rec->str("sepals");
        spec.tubeColour = rec->str("tubeColour");
        spec.marked = rec->str("marked");
        spec.eye = rec->str("eye");
        spec.petals = rec->num("petals", spec.petals);
        spec.wide = rec->num("wide", spec.wide);
        spec.cup = rec->num("cup", spec.cup);
        spec.fold = rec->num("fold", spec.fold);
        spec.bossSize = rec->num("bossSize", spec.bossSize);
        spec.hasBossHeight = rec->has("bossHeight");
        spec.bossHeight = rec->num("bossHeight", 0.0);
        spec.bossAt = rec->num("bossAt", spec.bossAt);
        spec.hasStamens = rec->has("stamens0") || rec->has("stamens1");
        spec.stamens[0] = rec->num("stamens0", 0.0);
        spec.stamens[1] = rec->num("stamens1", 0.0);
        spec.stamen = rec->num("stamen", spec.stamen);
        spec.stamenSpread = rec->num("stamenSpread", spec.stamenSpread);
        spec.stamenWidth = rec->num("stamenWidth", spec.stamenWidth);
        spec.hasRise = rec->has("rise");
        spec.rise = rec->num("rise", spec.rise);
        spec.hasWhorls = rec->has("whorls");
        spec.whorls = rec->num("whorls", spec.whorls);
        spec.hasTube = rec->has("tube");
        spec.tube = rec->num("tube", spec.tube);
    }

    const PlantRecord* plantRecordFind(const char* table, const char* name) {
        if (table == nullptr || name == nullptr) return nullptr;
        for (const PlantRecord* row : rows()) {
            if (std::strcmp(row->table, table) == 0 && std::strcmp(row->name, name) == 0) return row;
        }
        return nullptr;
    }
}  // namespace engine::proctree::detail
