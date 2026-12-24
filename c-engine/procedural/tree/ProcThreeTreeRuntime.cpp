#include "procedural/tree/ProcThreeTreeRuntime.h"
#include "datamanager/DataManager.h"
#include "logger/Logger.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>

namespace engine {
    namespace {
        struct JsGuard {
            JSContext* context;
            JSValue value;
            JsGuard(JSContext* context, JSValue value) : context(context), value(value) {}
            ~JsGuard() { JS_FreeValue(context, value); }
            JsGuard(const JsGuard&) = delete;
            JsGuard& operator=(const JsGuard&) = delete;
        };

        void logException(JSContext* context, const char* operation) {
            JsGuard exception(context, JS_GetException(context));
            const char* text = JS_ToCString(context, exception.value);
            JsGuard message(context, JS_GetPropertyStr(context, exception.value, "message"));
            const char* detail = JS_ToCString(context, message.value);
            utils::warn("ProcThreeTree: %s: %s (%s)",
                        operation,
                        text ? text : "unknown JavaScript error",
                        detail ? detail : "no message");
            if (text) JS_FreeCString(context, text);
            if (detail) JS_FreeCString(context, detail);
        }

        bool readBuffer(JSContext* context,
                        JSValueConst object,
                        const char* name,
                        std::vector<uint8_t>& out,
                        bool required = true) {
            JsGuard value(context, JS_GetPropertyStr(context, object, name));
            if (JS_IsUndefined(value.value) || JS_IsNull(value.value)) {
                out.clear();
                return !required;
            }
            if (!JS_IsArrayBuffer(value.value)) return false;
            size_t size = 0;
            uint8_t* data = JS_GetArrayBuffer(context, &size, value.value);
            if (!data && size != 0) return false;
            if (size == 0) {
                out.clear();
                return true;
            }
            out.assign(data, data + size);
            return true;
        }

        template <typename T>
        bool readTypedBuffer(JSContext* context,
                             JSValueConst object,
                             const char* name,
                             std::vector<T>& out,
                             bool required = true) {
            std::vector<uint8_t> bytes;
            if (!readBuffer(context, object, name, bytes, required)) return false;
            if (bytes.empty()) {
                out.clear();
                return !required;
            }
            if (bytes.size() % sizeof(T) != 0) return false;
            out.resize(bytes.size() / sizeof(T));
            memcpy(out.data(), bytes.data(), bytes.size());
            return true;
        }

        bool readMesh(JSContext* context, JSValueConst object, ProcTreeMesh& out) {
            if (!readTypedBuffer(context, object, "position", out.positions) ||
                !readTypedBuffer(context, object, "index", out.indices))
                return false;
            if (out.positions.empty() || out.positions.size() % 3 != 0 || out.indices.empty() ||
                out.indices.size() % 3 != 0)
                return false;
            const size_t vertices = out.positions.size() / 3;
            if (!readTypedBuffer(context, object, "normal", out.normals, false)) return false;
            if (out.normals.empty()) {
                out.normals.resize(vertices * 3);
                for (size_t i = 0; i < vertices; i++) out.normals[i * 3 + 1] = 1.0f;
            }
            if (out.normals.size() != vertices * 3) return false;
            if (!readTypedBuffer(context, object, "uv", out.uvs, false)) return false;
            if (out.uvs.empty()) out.uvs.assign(vertices * 2, 0.0f);
            if (out.uvs.size() != vertices * 2) return false;
            for (uint32_t index : out.indices) {
                if (index >= vertices) return false;
            }
            return true;
        }

        bool readLod(JSContext* context, JSValueConst object, ProcTreeLod& out) {
            JsGuard bark(context, JS_GetPropertyStr(context, object, "bark"));
            JsGuard leaf(context, JS_GetPropertyStr(context, object, "leaf"));
            if (!JS_IsUndefined(bark.value) && !JS_IsNull(bark.value) &&
                !readMesh(context, bark.value, out.bark))
                return false;
            if (!JS_IsUndefined(leaf.value) && !JS_IsNull(leaf.value) &&
                !readMesh(context, leaf.value, out.leaf))
                return false;
            return !out.bark.positions.empty() || !out.leaf.positions.empty();
        }

        void normalizeLod(ProcTreeMesh& mesh, float scale, float cx, float baseY, float cz) {
            for (size_t i = 0; i < mesh.positions.size(); i += 3) {
                mesh.positions[i] = (mesh.positions[i] - cx) * scale;
                mesh.positions[i + 1] = (mesh.positions[i + 1] - baseY) * scale;
                mesh.positions[i + 2] = (mesh.positions[i + 2] - cz) * scale;
            }
        }

        bool normalizeVariant(ProcTreeVariant& variant) {
            ProcTreeMesh* reference = nullptr;
            for (ProcTreeLod& lod : variant.lods) {
                if (!lod.bark.positions.empty()) {
                    reference = &lod.bark;
                    break;
                }
                if (!lod.leaf.positions.empty()) {
                    reference = &lod.leaf;
                    break;
                }
            }
            if (!reference || reference->positions.size() < 3) return false;
            float bmin[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
            float bmax[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
            for (size_t i = 0; i < reference->positions.size(); i += 3) {
                for (uint32_t c = 0; c < 3; c++) {
                    const float value = reference->positions[i + c];
                    if (!std::isfinite(value)) return false;
                    bmin[c] = fminf(bmin[c], value);
                    bmax[c] = fmaxf(bmax[c], value);
                }
            }
            const float height = bmax[1] - bmin[1];
            if (height <= 1e-6f) return false;
            const float scale = 1.0f / height;
            const float cx = (bmin[0] + bmax[0]) * 0.5f;
            const float cz = (bmin[2] + bmax[2]) * 0.5f;
            for (ProcTreeLod& lod : variant.lods) {
                normalizeLod(lod.bark, scale, cx, bmin[1], cz);
                normalizeLod(lod.leaf, scale, cx, bmin[1], cz);
            }
            return true;
        }
    }  // namespace

    ProcThreeTreeRuntime::~ProcThreeTreeRuntime() {
        shutdown();
    }

    bool ProcThreeTreeRuntime::initialize() {
        if (initialized()) return true;
        shutdown();
        const char* path = "proctree/runtime.js";
        if (!utils::dataManagerFileExists(path)) {
            utils::warn("ProcThreeTree: runtime bundle not found: %s", path);
            return false;
        }
        utils::String script = utils::dataManagerRead(path);
        runtime_ = JS_NewRuntime();
        if (runtime_) JS_SetMaxStackSize(runtime_, 16 * 1024 * 1024);
        if (!runtime_) {
            utils::stringDestroy(&script);
            return false;
        }
        JS_UpdateStackTop(runtime_);
        context_ = JS_NewContext(runtime_);
        if (!context_) {
            JS_FreeRuntime(runtime_);
            runtime_ = nullptr;
            utils::stringDestroy(&script);
            return false;
        }
        bool success = false;
        {
            JsGuard evaluated(context_, JS_Eval(context_,
                                               script.data,
                                               script.size,
                                               path,
                                               JS_EVAL_TYPE_GLOBAL));
            utils::stringDestroy(&script);
            if (JS_IsException(evaluated.value)) {
                logException(context_, "could not evaluate runtime bundle");
            } else {
                JsGuard global(context_, JS_GetGlobalObject(context_));
                generate_ = JS_GetPropertyStr(context_, global.value, "generateProcTreeSet");
                if (!JS_IsFunction(context_, generate_)) {
                    utils::warn("ProcThreeTree: generateProcTreeSet is missing from runtime bundle");
                } else {
                    success = true;
                }
            }
        }
        if (!success) {
            shutdown();
            return false;
        }
        return true;
    }

    void ProcThreeTreeRuntime::shutdown() {
        if (context_) {
            JS_FreeValue(context_, generate_);
            generate_ = JS_UNDEFINED;
            JS_FreeContext(context_);
            context_ = nullptr;
        }
        if (runtime_) {
            JS_FreeRuntime(runtime_);
            runtime_ = nullptr;
        }
    }

    bool ProcThreeTreeRuntime::generate(const char* species,
                                        uint32_t seed,
                                        const char* kind,
                                        uint32_t resolution,
                                        ProcTreeVariant& out) {
        out = {};
        if (!initialized() || !species || !kind) return false;
        // QuickJS caches the native stack top at runtime creation. Update it
        // when generation moves to the background pthread.
        JS_UpdateStackTop(runtime_);
        JSValue args[4] = {
            JS_NewString(context_, species),
            JS_NewUint32(context_, seed),
            JS_NewString(context_, kind),
            JS_NewUint32(context_, resolution),
        };
        JsGuard result(context_, JS_Call(context_, generate_, JS_UNDEFINED, 4, args));
        for (JSValue& arg : args) JS_FreeValue(context_, arg);
        if (JS_IsException(result.value)) {
            logException(context_, "generation failed");
            return false;
        }

        JsGuard lods(context_, JS_GetPropertyStr(context_, result.value, "lods"));
        if (!JS_IsArray(context_, lods.value)) return false;
        JsGuard length(context_, JS_GetPropertyStr(context_, lods.value, "length"));
        uint32_t lodCount = 0;
        if (JS_ToUint32(context_, &lodCount, length.value) != 0 || lodCount == 0 || lodCount > 8)
            return false;
        out.lods.resize(lodCount);
        for (uint32_t i = 0; i < lodCount; i++) {
            JsGuard lod(context_, JS_GetPropertyUint32(context_, lods.value, i));
            if (!readLod(context_, lod.value, out.lods[i])) {
                out = {};
                return false;
            }
        }
        if (!readBuffer(context_, result.value, "barkPng", out.barkPng, false) ||
            !readBuffer(context_, result.value, "leafPng", out.leafPng, false) ||
            !normalizeVariant(out)) {
            out = {};
            return false;
        }
        return true;
    }

}  // namespace engine
