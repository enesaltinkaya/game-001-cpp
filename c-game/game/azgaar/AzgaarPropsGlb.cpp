#include "azgaar/AzgaarPropsGlb.h"
#include "cgltf/git/cgltf.h"
#include "datamanager/DataManager.h"
#include "logger/Logger.h"
#include "renderer/texture/TextureManager.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace game {
    namespace {
        struct PropGlbGroup {
            const char* key;
            u32 variants;
            u32 lodCount;
            u32 species[3];
        };

        // File names are shared with tools/treegen-export/manifest.mjs.
        static const PropGlbGroup kPropGlbGroups[] = {
            {"conifer", 4, 3, {AZGAAR_PROP_CONIFER, AZGAAR_PROP_CONIFER_FAR, AZGAAR_PROP_CONIFER_FAR2}},
            {"deciduous", 4, 3, {AZGAAR_PROP_DECIDUOUS, AZGAAR_PROP_DECIDUOUS_FAR, AZGAAR_PROP_DECIDUOUS_FAR2}},
            {"shrub", 8, 2, {AZGAAR_PROP_SHRUB, AZGAAR_PROP_SHRUB_FAR, AZGAAR_PROP_SHRUB}},
            {"acacia", 4, 1, {AZGAAR_PROP_ACACIA, AZGAAR_PROP_ACACIA, AZGAAR_PROP_ACACIA}},
            {"palm", 4, 1, {AZGAAR_PROP_PALM, AZGAAR_PROP_PALM, AZGAAR_PROP_PALM}},
            {"cactus", 4, 1, {AZGAAR_PROP_CACTUS, AZGAAR_PROP_CACTUS, AZGAAR_PROP_CACTUS}},
            {"dead_tree", 4, 1, {AZGAAR_PROP_DEAD_TREE, AZGAAR_PROP_DEAD_TREE, AZGAAR_PROP_DEAD_TREE}},
            {"flower", 4, 1, {AZGAAR_PROP_FLOWER, AZGAAR_PROP_FLOWER, AZGAAR_PROP_FLOWER}},
            {"rock", 4, 1, {AZGAAR_PROP_ROCK, AZGAAR_PROP_ROCK, AZGAAR_PROP_ROCK}},
        };

        static void glbTransformPoint(const float m[16], const float in[3], float out[3]) {
            out[0] = m[0] * in[0] + m[4] * in[1] + m[8] * in[2] + m[12];
            out[1] = m[1] * in[0] + m[5] * in[1] + m[9] * in[2] + m[13];
            out[2] = m[2] * in[0] + m[6] * in[1] + m[10] * in[2] + m[14];
        }

        static void glbTransformVector(const float m[16], const float in[3], float out[3]) {
            out[0] = m[0] * in[0] + m[4] * in[1] + m[8] * in[2];
            out[1] = m[1] * in[0] + m[5] * in[1] + m[9] * in[2];
            out[2] = m[2] * in[0] + m[6] * in[1] + m[10] * in[2];
            const float length = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
            if (length > 1e-8f) {
                out[0] /= length;
                out[1] /= length;
                out[2] /= length;
            } else {
                out[0] = 0.0f;
                out[1] = 1.0f;
                out[2] = 0.0f;
            }
        }

        static bool glbUnpackFloats(const cgltf_accessor* accessor,
                                    u32 count,
                                    u32 components,
                                    std::vector<float>& out) {
            if (!accessor || accessor->count != count) return false;
            out.resize(static_cast<size_t>(count) * components);
            return cgltf_accessor_unpack_floats(accessor, out.data(), out.size()) == out.size();
        }

        static u32 glbBaseColorTexture(cgltf_primitive* primitive, const char* textureKey) {
            cgltf_material* material = primitive->material;
            if (!material || !material->has_pbr_metallic_roughness) return NO_PROPS_TEX;
            cgltf_texture* texture =
                material->pbr_metallic_roughness.base_color_texture.texture;
            if (!texture || !texture->image || !texture->image->buffer_view) return NO_PROPS_TEX;
            cgltf_image* image = texture->image;

            // ProcThreeTree leaves image->name empty. Material + map slot is
            // stable across LODs, so all three GLBs share the same GPU images.
            const char* materialName = material->name ? material->name : "material";
            utils::String name = {};
            utils::stringPrintf(&name,
                                "models/props/treegen/%s/%s/albedo",
                                textureKey,
                                materialName);
            engine::Texture* uploaded = engine::createTextureFromData(
                name.data,
                cgltf_buffer_view_data(image->buffer_view),
                image->buffer_view->size,
                image->mime_type ? image->mime_type : "image/png",
                false);
            utils::stringDestroy(&name);
            return uploaded && uploaded->id >= 0 ? static_cast<u32>(uploaded->id) : NO_PROPS_TEX;
        }

        static bool glbMaterialIsLeaf(const cgltf_material* material) {
            if (!material || !material->name) return false;
            std::string name = material->name;
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return name.find("leaf") != std::string::npos ||
                   name.find("foliage") != std::string::npos;
        }

        static bool glbAppendPrimitive(cgltf_node* node,
                                       cgltf_primitive* primitive,
                                       const char* textureKey,
                                       PropGlbMesh& out) {
            if (primitive->type != cgltf_primitive_type_triangles) return true;
            const cgltf_accessor* position =
                cgltf_find_accessor(primitive, cgltf_attribute_type_position, 0);
            if (!position || position->count == 0 || position->count > UINT32_MAX) return false;
            const u32 vertexCount = static_cast<u32>(position->count);

            std::vector<float> positions, normals, uvs, colors;
            if (!glbUnpackFloats(position, vertexCount, 3, positions)) return false;

            const cgltf_accessor* normal =
                cgltf_find_accessor(primitive, cgltf_attribute_type_normal, 0);
            if (normal) {
                if (!glbUnpackFloats(normal, vertexCount, 3, normals)) return false;
            } else {
                normals.resize(static_cast<size_t>(vertexCount) * 3);
                for (u32 i = 0; i < vertexCount; i++) normals[i * 3 + 1] = 1.0f;
            }

            const cgltf_accessor* uv =
                cgltf_find_accessor(primitive, cgltf_attribute_type_texcoord, 0);
            if (uv) {
                if (!glbUnpackFloats(uv, vertexCount, 2, uvs)) return false;
            } else {
                uvs.assign(static_cast<size_t>(vertexCount) * 2, 0.0f);
            }

            // Tangents are not read by the props shaders (matte, no normal map),
            // so they are not unpacked.
            const cgltf_accessor* color =
                cgltf_find_accessor(primitive, cgltf_attribute_type_color, 0);
            u32 colorComponents = 0;
            if (color) {
                colorComponents = static_cast<u32>(cgltf_num_components(color->type));
                if (colorComponents < 3 ||
                    !glbUnpackFloats(color, vertexCount, colorComponents, colors))
                    return false;
            }

            float world[16];
            cgltf_node_transform_world(node, world);
            const u32 texId = glbBaseColorTexture(primitive, textureKey);
            const bool leaf = glbMaterialIsLeaf(primitive->material);
            const u32 baseVertex = static_cast<u32>(out.vertices.size());
            out.vertices.resize(out.vertices.size() + vertexCount);

            for (u32 i = 0; i < vertexCount; i++) {
                engine::PropsVertex vertex = {};
                glbTransformPoint(world, &positions[i * 3], vertex.position);
                glbTransformVector(world, &normals[i * 3], vertex.normal);
                vertex.uv[0] = uvs[i * 2];
                vertex.uv[1] = uvs[i * 2 + 1];
                vertex.texId = texId;
                if (texId != NO_PROPS_TEX) {
                    // White marks foliage as biome-tintable. Bark/stone keeps
                    // its own albedo, matching the procedural tree contract.
                    const float part = leaf ? 1.0f : 0.5f;
                    vertex.color[0] = vertex.color[1] = vertex.color[2] = part;
                } else if (colorComponents >= 3) {
                    vertex.color[0] = colors[i * colorComponents];
                    vertex.color[1] = colors[i * colorComponents + 1];
                    vertex.color[2] = colors[i * colorComponents + 2];
                } else {
                    vertex.color[0] = vertex.color[1] = vertex.color[2] = 0.5f;
                }
                out.vertices[baseVertex + i] = vertex;
            }

            const cgltf_accessor* indices = primitive->indices;
            if (indices) {
                if (indices->count == 0 || indices->count > UINT32_MAX - baseVertex) return false;
                const size_t oldSize = out.indices.size();
                out.indices.resize(oldSize + indices->count);
                if (cgltf_accessor_unpack_indices(indices,
                                                  out.indices.data() + oldSize,
                                                  sizeof(u32),
                                                  indices->count) != indices->count)
                    return false;
                for (size_t i = oldSize; i < out.indices.size(); i++) out.indices[i] += baseVertex;
            } else {
                for (u32 i = 0; i + 2 < vertexCount; i += 3) {
                    out.indices.push_back(baseVertex + i);
                    out.indices.push_back(baseVertex + i + 1);
                    out.indices.push_back(baseVertex + i + 2);
                }
            }
            return true;
        }

        static bool glbParseNode(cgltf_node* node,
                                 const char* textureKey,
                                 PropGlbMesh& out,
                                 u32 depth = 0) {
            if (!node || depth > 128) return false;
            if (node->mesh) {
                for (u32 i = 0; i < node->mesh->primitives_count; i++) {
                    if (!glbAppendPrimitive(node, &node->mesh->primitives[i], textureKey, out))
                        return false;
                }
            }
            for (u32 i = 0; i < node->children_count; i++) {
                if (!glbParseNode(node->children[i], textureKey, out, depth + 1)) return false;
            }
            return true;
        }

        static bool glbNormalize(PropGlbMesh& mesh) {
            if (mesh.vertices.empty() || mesh.indices.empty()) return false;
            float bmin[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
            float bmax[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
            for (const engine::PropsVertex& vertex : mesh.vertices) {
                for (u32 c = 0; c < 3; c++) {
                    const float value = vertex.position[c];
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
            for (engine::PropsVertex& vertex : mesh.vertices) {
                vertex.position[0] = (vertex.position[0] - cx) * scale;
                vertex.position[1] = (vertex.position[1] - bmin[1]) * scale;
                vertex.position[2] = (vertex.position[2] - cz) * scale;
            }
            return true;
        }

        static bool glbLoadFile(const char* path, const char* textureKey, PropGlbMesh& out) {
            out.vertices.clear();
            out.indices.clear();
            if (!utils::dataManagerFileExists(path)) {
                utils::warn("azgaarProps: TreeGen mesh not found: %s", path);
                return false;
            }

            utils::String file = {};
            cgltf_data* data = nullptr;
            bool success = false;
            file = utils::dataManagerRead(path);
            do {
                cgltf_options options = {};
                if (cgltf_parse(&options, file.data, file.size, &data) != cgltf_result_success) break;
                if (cgltf_load_buffers(&options, data, nullptr) != cgltf_result_success) break;
                if (cgltf_validate(data) != cgltf_result_success || !data->scene) break;
                bool nodesOk = true;
                for (u32 i = 0; i < data->scene->nodes_count; i++) {
                    if (!glbParseNode(data->scene->nodes[i], textureKey, out)) {
                        nodesOk = false;
                        break;
                    }
                }
                if (!nodesOk) break;
                success = glbNormalize(out);
            } while (false);

            if (data) cgltf_free(data);
            utils::stringDestroy(&file);
            if (!success) {
                utils::warn("azgaarProps: could not import TreeGen mesh: %s", path);
                out.vertices.clear();
                out.indices.clear();
            }
            return success;
        }
    }  // namespace

    void azgaarPropsGlbClear(PropGlbSet& set) {
        for (u32 s = 0; s < AZGAAR_PROP_COUNT; s++) {
            set.variantCount[s] = 0;
            for (u32 v = 0; v < PROP_GLB_MAX_VARIANTS; v++) set.meshes[s][v] = {};
        }
    }

    bool azgaarPropsGlbHas(const PropGlbSet& set, u32 species, u32 variant) {
        return species < AZGAAR_PROP_COUNT && variant < set.variantCount[species] &&
               variant < PROP_GLB_MAX_VARIANTS && !set.meshes[species][variant].indices.empty();
    }

    const PropGlbMesh* azgaarPropsGlbMesh(const PropGlbSet& set, u32 species, u32 variant) {
        return azgaarPropsGlbHas(set, species, variant) ? &set.meshes[species][variant] : nullptr;
    }

    void azgaarPropsGlbLoad(PropGlbSet& out) {
        azgaarPropsGlbClear(out);
        for (const PropGlbGroup& group : kPropGlbGroups) {
            PropGlbSet candidate;
            bool complete = group.variants <= PROP_GLB_MAX_VARIANTS && group.lodCount <= 3;
            u32 triangleCount = 0;
            for (u32 v = 0; complete && v < group.variants; v++) {
                char textureKey[64];
                snprintf(textureKey, sizeof(textureKey), "%s_%u", group.key, v);
                for (u32 lod = 0; lod < group.lodCount; lod++) {
                    const char* path = utils::strtmp("models/props/treegen/%s_%u_%u.glb",
                                                     group.key,
                                                     v,
                                                     lod);
                    PropGlbMesh& mesh = candidate.meshes[group.species[lod]][v];
                    if (!glbLoadFile(path, textureKey, mesh)) {
                        complete = false;
                        break;
                    }
                    triangleCount += static_cast<u32>(mesh.indices.size() / 3);
                }
            }
            if (!complete) {
                utils::warn("azgaarProps: TreeGen group '%s' incomplete; using procedural fallback",
                            group.key);
                continue;
            }

            u32 variants = 0;
            for (u32 lod = 0; lod < group.lodCount; lod++) {
                const u32 species = group.species[lod];
                for (u32 v = 0; v < group.variants; v++) {
                    out.meshes[species][v] = std::move(candidate.meshes[species][v]);
                }
                out.variantCount[species] = group.variants;
                variants = group.variants;
            }
            utils::info("azgaarProps: TreeGen '%s': %u variants, %u triangles (shared atlases)",
                        group.key,
                        variants,
                        triangleCount);
        }
    }

}  // namespace game
