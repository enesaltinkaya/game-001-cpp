#extension GL_EXT_shader_image_load_formatted : enable

#define MAX_SAMPLERS 11
#define MAX_IMAGES 4096

#define SLOT_SAMPLER 0
#define SLOT_IMAGE 1
#define SLOT_CUBE_IMAGE 2
#define SLOT_STORAGE_IMAGE 3
#define SLOT_ADDRESS_BUFFER 4

#define SAMPLER_NEAREST 0
#define SAMPLER_LINEAR 1
#define SAMPLER_NORMALMAP 3
#define SAMPLER_SPLATMAP 4
#define SAMPLER_BORDER 5
#define SAMPLER_BORDER_NEAREST 6
#define SAMPLER_SHADOW_CMP 7
#define SAMPLER_CLAMP_LINEAR 8
#define SAMPLER_CLAMP_NEAREST 9
#define SAMPLER_CLAMP_LINEAR_MIPMAP 10

struct Transform {
    vec4 rot;
    vec4 pos; // last element is scale
};

layout(buffer_reference, std430) buffer TransformBufferRef {
    Transform transforms[];
};

struct Camera {
    mat4 view;
    mat4 projection;
    mat4 viewProjection;
    mat4 invViewProjection;
    mat4 invView;
    mat4 invProjection;
    mat4 viewProjectionNoJitter;
    mat4 invViewProjectionNoJitter;
    mat4 prevViewProjection;
    mat4 prevViewProjectionNoJitter;
    vec4 frustumPlanes[6];
    vec4 position;
    vec4 direction;
    vec2 viewport;
    uint frameIndex;
    float zNear;
    float zFar;
    float exposure;  /* scene exposure multiplier applied before tonemapping */
    float jitterX;   /* TAA sub-pixel jitter in UV space */
    float jitterY;
    float prevJitterX;
    float prevJitterY;
    vec4 prevPosition;  /* previous frame's camera position (card motion vectors) */
    vec4 worldAnchor;
    vec4 worldAnchorResidual;
    mat4 viewProjectionRender;
    mat4 invViewRender;
    mat4 viewProjectionNoJitterRender;
    mat4 prevViewProjectionNoJitterRender;
    vec4 prevWorldAnchor;
    vec4 prevWorldAnchorResidual;
};

struct DirectionalLight {
    vec4 direction;   // xyz: direction, w: intensity
    vec4 color;       // rgb: color, w: unused
    vec4 ambient;     // rgb: ambient color, w: unused
    vec4 skyParams;   // x: night factor (0 = day, 1 = night), yzw: unused
};

#define MAX_GPU_LIGHTS 1024

/* 64 bytes, fully vec4-aligned */
struct GpuLight {
    vec4 positionAndRange;   // xyz: world pos, w: range (0 = infinite)
    vec4 directionAndType;   // xyz: direction, w: type (0=dir,1=point,2=spot)
    vec4 colorAndIntensity;  // rgb: color, w: intensity
    vec4 spotAngles;         // x: cos(inner), y: cos(outer), zw: unused
};

#define SHADOW_CASCADE_COUNT 4

struct ShadowData {
    mat4 shadowViewProjection[SHADOW_CASCADE_COUNT];
    vec4 cascadeSplits;         // view-space far plane of each cascade
    vec4 shadowParams;          // x: bias, y: normalBias, z: mapSize, w: 1/mapSize
    uint shadowMapIndex[SHADOW_CASCADE_COUNT];
    uint cascadeCount;
    float lightSize;            // unused (PCSS removed), kept for struct alignment
    uint temporalActive;         // 1 when temporal upscaler (FSR) is active — enables temporal PCF noise
    uint contactShadowImageIndex;
    uint shadowPad3;
    uint shadowPad4;
    uint shadowPad5;
};

// Must match VulkanFogData in VulkanResourceManager.h (std430 layout).

#define FOG_TYPE_NONE        0
#define FOG_TYPE_LINEAR      1
#define FOG_TYPE_EXPONENTIAL 2
#define FOG_TYPE_EXP2        3

struct FogData {
    // Base fog (screen-space)
    vec4  fogColor;            // rgb: fog color, w: unused
    float fogDensity;          // density parameter
    float fogStartDistance;    // distance at which fog begins to appear
    float fogMaxDistance;      // linear fog end distance
    int   fogType;             // FOG_TYPE_*

    // Height fog
    float fogHeightBase;       // y-coordinate where fog is densest
    float fogHeightFalloff;    // exponential falloff rate above fogHeightBase
    float fogHeightDensity;    // density multiplier for height fog
    int   fogHeightEnabled;    // 0 = off, 1 = on

    // Animation
    float fogTime;             // elapsed time for animated noise
    float fogNoiseScale;       // spatial scale of the noise
    float fogNoiseStrength;    // how much noise modulates density
    float fogPad;              // padding for std430 alignment
};

struct PostProcessData {
    uint depthTextureIndex;
    uint pad[3];
};

#define MAX_SPLAT_GROUPS 4
#define MAX_SPLAT_CHANNELS 4
#define MAX_SPLAT_DETAIL_TEXTURES (MAX_SPLAT_GROUPS * MAX_SPLAT_CHANNELS)  // 16

#define SPLAT_UDIM_COUNT_X 10
#define SPLAT_UDIM_COUNT_Y 10
#define SPLAT_UDIM_TILES   (SPLAT_UDIM_COUNT_X * SPLAT_UDIM_COUNT_Y)  // 100

struct SplatGroup {
    uint weightTextures[SPLAT_UDIM_TILES];  // 100 UDIM tile texture IDs (0 = empty)
};

struct TerrainData {
    uint grassAlbedoIndex;
    uint grassNormalIndex;
    uint cliffAlbedoIndex;
    uint cliffNormalIndex;
    vec4 worldMin;
    vec4 worldMax;
    // Azgaar climate blending (workstream A): x = snow line low (deg C,
    // fully snowed below), y = snow line high (deg C, no snow above),
    // z = beach band height (m above sea level), w = enable flag (1 = on;
    // 0 when the world has no climate data / non-Azgaar scenes).
    vec4 climateParams;
    uint splatGroupCount;
    uint roadPomEnabled;
    uint biomeColorIndex;   // RGBA8 world biome tint (A = blurred desert mask)
    uint climateIndex;      // RGBA8: R=temp+64, G=prec, B=coast+11, A=biome id
    uint snowAlbedoIndex;
    uint sandAlbedoIndex;
    SplatGroup splatGroups[MAX_SPLAT_GROUPS];
};

#define MAX_CAMERA_OCCLUDERS 16
// Must match MAX_SILHOUETTE_ENTITIES in renderer/vulkan/scene/VulkanScene.h.
#define MAX_SILHOUETTE_ENTITIES 8
#define CAMERA_OCCLUDER_ACTIVE_ALPHA 0.9999
#define CAMERA_OCCLUDER_OPAQUE_UNDERLAY_ALPHA 0.75

struct CameraOccluderData {
    uint entityIds[MAX_CAMERA_OCCLUDERS];
    float alphas[MAX_CAMERA_OCCLUDERS];
    uint count;
    uint pad[3];
};

struct WaterData {
    vec4 surfaceY;
    vec4 shallowColor;
    vec4 deepColor;
    vec4 foamColor;
    vec4 waveDirAmp[4];
    vec4 waveSpeedSteep[4];
    float fresnelPower;
    float fresnelScale;
    float normalStrength;
    float rippleScale;
    float windAngle;
    float sunSpecularPower;
    float sunSpecularIntensity;
    float enabled;
    uint seaMaskIndex;   // Shared world mask: R = sea/foam, G = glacier; 0 = none
    uint waterPad[3];
};

// Azgaar props (instanced vegetation / landmarks, workstream B).
//   wind:    xy = wind direction (unit), z = speed (rad/s), w = strength (m)
//   density: xyz = global multipliers (grass / tree / rock), w = enabled (0/1)
//   lod:     x = near/far switch distance (m), y = far/far2 switch distance
//            (m), z = dithered cross-fade half-width (m), w = far2/impostor
//            switch distance (m, 0 = no impostor tier).  The vertex shader
//            hands each tier a visibility interval in noise space; the
//            fragment shaders discard outside it, so the switch dissolves
//            over the fade band instead of popping, and an empty interval
//            collapses to a point.
//   playerPos: xyz = player ground position (world metres), w = horizontal
//            speed (m/s).  Drives the vertex-shader reaction that pushes the
//            vegetation radially away from the player (amplitude = standing
//            base + speed-scaled term), so grass parts as the player runs.
//            When the player is absent, xyz sits far away so the falloff is
//            ~0 everywhere.
struct AzgaarPropsData {
    vec4 wind;
    vec4 density;
    vec4 lod;
    vec4 playerPos;
};

// Player vegetation-reaction tuning (azgaar_props vertex shaders, workstream B).
#define PROPS_PLAYER_REACH        2.0   // metres, radial falloff around the player
#define PROPS_PLAYER_BASE         0.15  // metres, static push amplitude while standing
#define PROPS_PLAYER_SPEED_SCALE  0.05  // metres per (m/s), extra amplitude while moving

// GPU weather particles (azgaar_weather pass, plans/azgaar-weather-gpu-
// particles.md).  Single source of truth read by the simulate compute, the
// billboard vertex expansion and the fragment shading.  Must match
// VulkanWeatherData in VulkanResourceManager.h (std430 layout).
struct WeatherData {
    vec4 wind;    // xy = dir (unit, world xz), z = speed m/s, w = turbulence 0..1
    vec4 types;   // spawn weights: x snow, y rain, z dust, w leaves (CPU-normalized)
    vec4 params;  // x = box half xz (m), y = box half y (m), z = density 0..1, w = size scale
    vec4 look;    // x = global opacity, y = fall speed scale, z = far fade start (m), w = enabled
    vec4 tint;    // rgb = particle tint (dust = biome colour), a unused
};

struct IblData {
    uint environmentMapIndex;
    uint irradianceMapIndex;
    uint prefilterMapIndex;
    uint brdfLutIndex;
    uint blueNoiseIndex;
    uint tonemapLutIndex;     // unused (FFX LPM does tone mapping); kept for layout
    float environmentMapMaxLod;
    float prefilterMapMaxLod;
    uint enabled;
    float intensity;
    float specularIntensity;
    float sunThreshold;
    uint hasSH;
    uint tonemapMode;         // unused (FFX LPM); kept for layout
    uint tonemapLutPunchyIndex;  // unused (FFX LPM); kept for layout
    uint pad_ibl2;
    // L1 Spherical Harmonics for diffuse irradiance (4 coefficients, RGB in xyz, w unused)
    vec4 shL0_M0;    // L0 band (DC term)
    vec4 shL1_Mn1;   // L1 band, M=-1 (Y component)
    vec4 shL1_M0;    // L1 band, M=0  (Z component)
    vec4 shL1_Mp1;   // L1 band, M=+1 (X component)
    mat4 envRotation; // inverse of sun rotation; applied to IBL sample dirs
};

struct RiverWetnessData {
    vec4 bounds;   // minX, minZ, sizeX, sizeZ
    uint maskIndex;
    uint pad[3];
};

layout(buffer_reference, std430) buffer SceneBuffer {
    Camera cameras[4];
    DirectionalLight directionalLight;
    ShadowData shadow;
    int time;
    int prevTime;
    int pad[2];
    ivec4 lightCounts;    // x=directional, y=point, z=spot, w=total
    GpuLight lights[MAX_GPU_LIGHTS];
    IblData ibl;
    PostProcessData post;
    TerrainData terrain;
    FogData     fog;
    CameraOccluderData cameraOccluders;
    WaterData water;
    AzgaarPropsData props;
    WeatherData weather;
    RiverWetnessData riverWetness;
};

#define MAT_HAS_TEXTURE_COLOR 0
#define MAT_HAS_TEXTURE_ROUGHNESS_METALLIC 1
#define MAT_HAS_TEXTURE_NORMAL 2
#define MAT_HAS_TEXTURE_EMISSIVE 3
#define MAT_HAS_TEXTURE_OCCLUSION 4

#define MAT_ALPHA_OPAQUE 5
#define MAT_ALPHA_MASK 6
#define MAT_ALPHA_BLEND 7
#define MAT_IS_DOUBLE_SIDED 8

#define MAT_HAS_CLEARCOAT 9
#define MAT_HAS_TRANSMISSION 10
#define MAT_HAS_SHEEN 11
#define MAT_HAS_SPECULAR 12
#define MAT_HAS_IOR 13
#define MAT_HAS_VOLUME 14
#define MAT_HAS_EMISSIVE_FACTOR 15
#define MAT_HAS_ANISOTROPY 16
#define MAT_HAS_SPLATMAP 17

struct Material {
    // Base PBR properties
    vec4 baseColor;  // RGB + Alpha
    vec4 emissive;   // RGB + emissiveStrength
    vec4 rmas;       // Roughness, Metallic, AlphaCutoff, NormalScale

    // Extension properties packed for std430 alignment
    vec4 clearcoatSheenTransmission;  // x: clearcoat, y: clearcoatRoughness, z: sheenRoughness, w: transmission
    vec4 sheenColorAnisotropy;        // xyz: sheenColor, w: anisotropyStrength
    vec4 specularColorIor;            // xyz: specularColor, w: ior
    vec4 specularAnisotropyRotation;  // x: specularFactor, y: anisotropyRotation, zw: pad
    vec4 volumeFactors;               // x: thicknessFactor, y: attenuationDistance, zw: pad
    vec4 volumeColor;                 // xyz: attenuationColor, w: pad

    // Base texture transforms
    vec4 baseColorOffsetScale;  // xy=offset, zw=scale
    vec4 rmaOffsetScale;
    vec4 normalOffsetScale;
    vec4 emissionOffsetScale;
    vec4 occlusionOffsetScale;

    // Texture indices
    uint colorTexture;
    uint rmTexture;
    uint normalTexture;
    uint emissiveTexture;
    uint occlusionTexture;

    // Sampler indices
    uint colorTextureSampler;
    uint rmTextureSampler;
    uint normalTextureSampler;
    uint emissiveTextureSampler;
    uint occlusionTextureSampler;

    // Splatmap terrain blending — detail textures only.
    uint splatGroupCount;
    uint splatPad[3];
    uint splatAlbedoTextures[MAX_SPLAT_DETAIL_TEXTURES];   // 4 groups x 4 channels = 16
    uint splatNormalTextures[MAX_SPLAT_DETAIL_TEXTURES];    // normal+AO+displacement packed

    // Meta
    uint featureMask;
    uint id;
    uint refCount;
    uint pad0;
    uint pad1;
    uint pad2;
};

layout(buffer_reference, std430) buffer MaterialBufferRef {
    Material materials[];
};

#define MAX_TILES_X         240
#define MAX_TILES_Y         135
#define MAX_LIGHTS_PER_TILE 64

/* Indexed by tileY * tileCountX + tileX.
   x = start index into LightIndexList, y = light count in this tile. */
layout(buffer_reference, std430) buffer LightGridBuffer {
    uvec2 tiles[];
};

/* Flat list of light indices written by the culling compute pass. */
layout(buffer_reference, std430) buffer LightIndexBuffer {
    uint indices[];
};

layout(buffer_reference, std430) buffer JointMatrixBuffer {
    mat4 matrices[];
};

layout(buffer_reference, std430) buffer EntitySkinMapBuffer {
    uint offsets[];
};

struct AddressBuffer {
    uint64_t sceneBufferAddress;
    uint64_t materialBufferAddress;
    uint64_t lightGridAddress;   /* LightGridBuffer  */
    uint64_t lightIndexAddress;  /* LightIndexBuffer */
    uint64_t jointMatrixBufferAddress;
    uint64_t entitySkinMapBufferAddress;
    uint64_t prevJointMatrixBufferAddress;
    /* Layout of the grid the two addresses above point at: tiles per row and
       the number of rows. Published with the addresses so the forward+ traversal
       can never use a row stride that does not match the allocation. */
    uint lightTileCountX;
    uint lightTileCountY;
};

layout(set = 0, binding = SLOT_SAMPLER) uniform sampler samplers[MAX_SAMPLERS];
layout(set = 0, binding = SLOT_IMAGE) uniform texture2D textures[MAX_IMAGES];
layout(set = 0, binding = SLOT_CUBE_IMAGE) uniform textureCube cubeTextures[MAX_IMAGES];
layout(set = 0, binding = SLOT_IMAGE) uniform texture3D textures3D[MAX_IMAGES];
layout(set = 0, binding = SLOT_STORAGE_IMAGE) uniform image2D storageImages[MAX_IMAGES];
layout(set = 0, binding = SLOT_STORAGE_IMAGE) uniform image3D storageImages3D[MAX_IMAGES];
// Cube storage views (same STORAGE_IMAGE binding — the pool stores whatever
// VkImageView type the image was created with).
layout(set = 0, binding = SLOT_STORAGE_IMAGE) uniform imageCube storageImagesCube[MAX_IMAGES];
layout(set = 0, binding = SLOT_ADDRESS_BUFFER) uniform AddressUniform { AddressBuffer addressBuffer; };

SceneBuffer sceneBuffer = SceneBuffer(addressBuffer.sceneBufferAddress);
MaterialBufferRef materialBuffer = MaterialBufferRef(addressBuffer.materialBufferAddress);
LightGridBuffer  lightGridBuffer  = LightGridBuffer(addressBuffer.lightGridAddress);
LightIndexBuffer lightIndexBuffer = LightIndexBuffer(addressBuffer.lightIndexAddress);

// Props LOD roles (PropVariantRange.lodRole in VulkanAzgaarPropsPass.h).
// Matching values are pushed as float push constants; keep in sync with the
// PROPS_LOD_ROLE_* defines in VulkanAzgaarPropsPass.cpp.
#define PROPS_LOD_ROLE_NEAR             0.0  // near mesh
#define PROPS_LOD_ROLE_FAR              1.0  // far mesh
#define PROPS_LOD_ROLE_ALWAYS           2.0  // no LOD gate (always visible)
#define PROPS_LOD_ROLE_FAR2             3.0  // far2 mesh, collapses at the card switch
#define PROPS_LOD_ROLE_FAR_ONLY         4.0  // single far mesh (shrubs)
#define PROPS_LOD_ROLE_IMPOSTOR         5.0  // impostor card (extra tier past the mesh cap)
#define PROPS_LOD_ROLE_MESH_TO_IMPOSTOR 6.0  // single mesh tier, dies at the card switch
#define PROPS_LOD_ROLE_FAR2_FALLBACK    7.0  // far2 mesh without an impostor atlas

// Dithered props LOD visibility interval [lo, hi) in noise space for one tier.
// A fragment survives when lo <= noise < hi (lodDitherDiscard in utils.shader).
// The intervals partition [0,1) across near / far / far2 / impostor, so exactly
// one tier draws each pixel and the switch dissolves instead of popping.
// lo >= hi means the tier is fully hidden (the vertex shader collapses it to a
// point).  Fade half-width comes from props.lod.z; 0 falls back to a hard
// switch.  props.lod.w carries the mesh/impostor threshold (the old tree mesh
// cull cap, 800 m): below it the mesh tiers behave exactly as before, above it
// far2 collapses and the card tier draws the extended 800..1600 m ring.  0
// (impostors off) leaves t3 at 0 so far2 keeps its old [0,t2) interval and the
// card tier is empty.
vec2 propsLodRange(float dist, float lodRole) {
    float s1 = sceneBuffer.props.lod.x;
    float s2 = sceneBuffer.props.lod.y;
    float s3 = sceneBuffer.props.lod.w;
    float f  = max(sceneBuffer.props.lod.z, 1e-3);
    float t1 = clamp((dist - (s1 - f)) / (2.0 * f), 0.0, 1.0);  // 0 inner, 1 outer
    float t2 = clamp((dist - (s2 - f)) / (2.0 * f), 0.0, 1.0);
    float t3 = (s3 > 0.0) ? clamp((dist - (s3 - f)) / (2.0 * f), 0.0, 1.0) : 0.0;
    if (lodRole < 0.5)      return vec2(t1, 1.0);  // near
    else if (lodRole < 1.5) return vec2(t2, t1);   // far
    else if (lodRole < 2.5) return vec2(0.0, 1.0); // no LOD
    else if (lodRole < 3.5) return vec2(t3, t2);   // far2
    else if (lodRole < 4.5) return vec2(0.0, t1);  // far-only
    else if (lodRole < 5.5) return vec2(0.0, t3);  // impostor card
    else if (lodRole < 6.5) return vec2(t3, 1.0);  // mesh tier dies at the card switch
    else                    return vec2(0.0, t2);  // far2 fallback (no atlas)
}

// Fade a prop out before the CPU cull stage removes it.  The final 25% of
// each species' range is the opacity ramp (clamped for very short/long
// ranges), so distant props dissolve into the terrain instead of popping.
float propsDistanceOpacity(float dist, float cullDistance) {
    if (cullDistance <= 0.0) return 1.0;
    float fadeWidth = clamp(cullDistance * 0.25, 64.0, 400.0);
    return 1.0 - smoothstep(cullDistance - fadeWidth, cullDistance, dist);
}

float cameraOccluderAlpha(uint entity) {
    uint count = min(sceneBuffer.cameraOccluders.count, uint(MAX_CAMERA_OCCLUDERS));
    for (uint i = 0u; i < count; i++) {
        if (sceneBuffer.cameraOccluders.entityIds[i] == entity) {
            return sceneBuffer.cameraOccluders.alphas[i];
        }
    }
    return 1.0;
}

vec3 anchorToWorld(vec3 anchorRelative) {
    return anchorRelative + sceneBuffer.cameras[0].worldAnchor.xyz +
           sceneBuffer.cameras[0].worldAnchorResidual.xyz;
}

vec3 worldToAnchor(vec3 worldPos) {
    return worldPos - sceneBuffer.cameras[0].worldAnchor.xyz -
           sceneBuffer.cameras[0].worldAnchorResidual.xyz;
}

vec3 prevWorldToAnchor(vec3 worldPos) {
    return worldPos - sceneBuffer.cameras[0].prevWorldAnchor.xyz -
           sceneBuffer.cameras[0].prevWorldAnchorResidual.xyz;
}

vec3 cameraAnchorPosition(void) {
    return sceneBuffer.cameras[0].position.xyz - sceneBuffer.cameras[0].worldAnchor.xyz -
           sceneBuffer.cameras[0].worldAnchorResidual.xyz;
}
