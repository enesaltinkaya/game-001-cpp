#pragma once

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "quickjs.h"
#pragma GCC diagnostic pop
#include <cstdint>
#include <vector>

namespace engine {

// Binary geometry returned by the in-engine ProcThreeTree JavaScript runtime.
// All arrays use the glTF/Three.js Y-up, metre-space convention.
struct ProcTreeMesh {
    std::vector<float> positions;
    std::vector<float> normals;
    std::vector<float> uvs;
    std::vector<uint32_t> indices;
};

struct ProcTreeLod {
    ProcTreeMesh bark;
    ProcTreeMesh leaf;
};

struct ProcTreeVariant {
    std::vector<ProcTreeLod> lods;
    std::vector<uint8_t> barkPng;
    std::vector<uint8_t> leafPng;
};

// Owns one QuickJS context. Generation is main-thread only; the resulting
// CPU meshes are uploaded to Vulkan before scatter workers start.
class ProcThreeTreeRuntime {
public:
    ProcThreeTreeRuntime() = default;
    ~ProcThreeTreeRuntime();
    ProcThreeTreeRuntime(const ProcThreeTreeRuntime&) = delete;
    ProcThreeTreeRuntime& operator=(const ProcThreeTreeRuntime&) = delete;

    bool initialize();
    void shutdown();
    bool initialized() const { return context_ != nullptr; }

    bool generate(const char* species,
                  uint32_t seed,
                  const char* kind,
                  uint32_t resolution,
                  ProcTreeVariant& out);

private:
    JSRuntime* runtime_ = nullptr;
    JSContext* context_ = nullptr;
    JSValue generate_ = JS_UNDEFINED;
};

}  // namespace engine
