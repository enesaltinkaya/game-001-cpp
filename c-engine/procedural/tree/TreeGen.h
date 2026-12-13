#pragma once

/*
 * TreeGen — procedural tree generator
 * -----------------------------------
 * C++ port of the generation logic of "ez-tree"
 * (https://github.com/dgreenheck/ez-tree, MIT license, (c) 2024 Daniel
 * Greenheck), studied at upstream commit dcf309b.  Only the generator is
 * ported: the library's Three.js scene-graph / material / wind-shader half is
 * host plumbing we already solve differently (the azgaar_props pass sways by
 * normalised mesh height, in the colour, shadow and depth passes alike).
 *
 * Two phases, kept strictly separate (this is the upstream design, and its
 * best idea):
 *   generateSkeleton() consumes ALL randomness — a breadth-first queue of
 *                      branches, each grown into a chain of section rings.
 *   meshSkeleton()     consumes NO randomness — so one skeleton can be meshed
 *                      at any number of detail levels (LODs) without the
 *                      tree's shape changing between them.
 *
 * Deterministic: the output is a pure function of (options, detail).  No
 * global state, no rand(), no frame data — a regenerated tree is
 * bit-identical, which is what the world streaming's determinism contract
 * needs.
 *
 * All skeleton math runs in double: the JS reference is double throughout and
 * the gnarliness perturbation accumulates over dozens of sections, so a
 * float port would drift into a different tree.  Only the emitted buffers are
 * float.  The Euler convention is three.js 'XYZ' (matrix Rx*Ry*Rz), matching
 * cglm's glm_euler_xyz / glm_euler_xyz_quat — see TreeGen.cpp.
 */

#include <array>
#include <cstdint>
#include <vector>

namespace engine {
namespace tree {

enum class Type : uint8_t {
    Deciduous,  /* recursive: every branch tips into a child branch (or leaves) */
    Evergreen,  /* no terminal branch; children shorten with height (conical) */
};

enum class Billboard : uint8_t {
    FromOptions, /* use Options::doubleBillboard */
    Single,      /* one leaf card */
    Double,      /* two crossed cards, 90 deg apart */
};

/* Per-branch-level parameters.  Index == branch level (0 = trunk, max 3). */
struct LevelParams {
    std::array<double, 4> angle = {0.0, 70.0, 60.0, 60.0};  /* child angle vs parent, DEGREES */
    std::array<int, 4> children = {7, 7, 5, 0};             /* children per branch at this level */
    std::array<double, 4> gnarliness = {0.15, 0.2, 0.3, 0.02};
    std::array<double, 4> length = {20.0, 20.0, 10.0, 1.0};
    std::array<double, 4> radius = {1.5, 0.7, 0.7, 0.7};
    std::array<int, 4> sections = {12, 10, 8, 6};  /* rings along the branch */
    std::array<int, 4> segments = {8, 6, 4, 3};    /* ring vertex count */
    std::array<double, 4> start = {0.0, 0.4, 0.3, 0.3};  /* where children may start (0..1 of parent) */
    std::array<double, 4> taper = {0.7, 0.7, 0.7, 0.7};  /* radius loss from base to tip (0..1) */
    std::array<double, 4> twist = {0.0, 0.0, 0.0, 0.0};  /* radians, per section */
};

struct Options {
    uint32_t seed = 0;
    Type type = Type::Deciduous;
    int levels = 3;  /* 0 = trunk only */

    LevelParams branch;

    /* Growth force: bends every section toward (positive strength) or away
       from forceDirection.  Scaled by 1/radius, so thin branches bend more. */
    double forceDirection[3] = {0.0, 1.0, 0.0};
    double forceStrength = 0.01;

    /* Leaf cards, placed along the last-level branches. */
    int leafCount = 1;  /* per last-level branch */
    double leafStart = 0.0;
    double leafSize = 2.5;
    double leafSizeVariance = 0.7;
    double leafAngle = 10.0;  /* degrees vs parent branch */
    bool doubleBillboard = true;
    /* Blend the card's face normal with its radial direction so a canopy of
       flat cards shades like a rounded volume.  Size-dependent, so it is
       authored in the same units as leafSize. */
    bool roundedNormals = true;

    /* Bark texture wraps around the branch = max(1, round(radius * scale)). */
    double barkTextureScaleX = 1.0;
};

/* Meshing detail — the LOD knob.  Consumes no randomness, so several Detail
   specs can be meshed from one skeleton. */
struct Detail {
    int sectionStride = 1;      /* emit every Nth ring (first + last always kept) */
    double segmentFactor = 1.0; /* ring vertices = max(3, round(segments * factor)) */
    int leafStride = 1;         /* emit every Nth leaf */
    double leafScale = 1.0;     /* leaf card size multiplier (compensates thinning) */
    Billboard billboard = Billboard::FromOptions;
};

/* Flat output: one Mesh per material (bark / leaf). */
struct Mesh {
    std::vector<float> positions;  /* 3 per vertex */
    std::vector<float> normals;    /* 3 per vertex */
    std::vector<float> uvs;        /* 2 per vertex */
    std::vector<uint32_t> indices;

    void clear();
    size_t vertexCount() const { return positions.size() / 3; }
    size_t triangleCount() const { return indices.size() / 3; }
};

/* One section ring of a grown branch: the frame the tube is swept along. */
struct Section {
    double origin[3];
    double orientation[3];  /* Euler XYZ, radians */
    double radius;
};

struct SkeletonBranch {
    std::vector<Section> sections;
    int segmentCount = 0;
    double baseRadius = 0.0;
};

struct SkeletonLeaf {
    double origin[3];
    double orientation[3];  /* Euler XYZ, radians */
    double size;
};

struct Skeleton {
    std::vector<SkeletonBranch> branches;
    std::vector<SkeletonLeaf> leaves;

    void clear();
};

/* Grows the tree.  All randomness is consumed here. */
void generateSkeleton(const Options& options, Skeleton& out);

/* Sweeps the skeleton into two meshes.  Deterministic and RNG-free. */
void meshSkeleton(const Options& options,
                  const Skeleton& skeleton,
                  const Detail& detail,
                  Mesh& branches,
                  Mesh& leaves);

/* Convenience: skeleton + one detail level. */
void generate(const Options& options, const Detail& detail, Mesh& branches, Mesh& leaves);

/* Upstream presets, copied from ez-tree's preset JSON files so the tuned
   shapes come along.  Seed is the preset's own seed; override it for
   variation. */
enum class Preset : uint8_t {
    OakSmall,
    OakMedium,
    OakLarge,
    AshSmall,
    AshMedium,
    AshLarge,
    AspenMedium,
    PineSmall,
    PineMedium,
    PineLarge,
    Bush1,
    Bush2,
};

Options presetOptions(Preset preset);

/* Rough output size for a (preset-independent) budget check before generating:
   the same formula the meshing pass uses. */
struct SizeEstimate {
    uint32_t branchCount;
    uint32_t branchVertices;
    uint32_t branchIndices;
    uint32_t leafCount;
    uint32_t leafVertices;
    uint32_t leafIndices;
};
SizeEstimate estimateSize(const Options& options, const Detail& detail);

}  // namespace tree
}  // namespace engine
