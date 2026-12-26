// Generated file - do not edit by hand.
//
// Source: ProcThreeTree v2.27.0 (commit 1f01a078431417b9f16c0e23292354a81f133fa9),
// https://github.com/SamG-Coder/ProcThreeTree, MIT license, (c) 2026 SamG-Coder.
// Recipes are rocks/minerals/catalog.js mineralPresets (rules() output with
// seed stripped and resolution 128), looks are mineralLooks and the natural
// proportions are sizes.js.  The dump script lives outside the repository
// (see plans/proctree-port.md section 5, Phase 5).

#include "procedural/tree/ProcThreeTree.h"
#include <iterator>
#include <string_view>

namespace engine {
    namespace proctree {
        namespace {

Recipe makeRecipe_clear_quartz_cluster() {
    Recipe r;
    r.species = "Clear Quartz Cluster";
    r.asset = Asset::Mineral;
    r.pattern = "cluster";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#dbe3e8";
    r.accent = "#f3f3ef";
    r.detail = Detail::Balanced;
    r.height = 0.14;
    r.width = 2.004;
    r.depth = 2.017;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.9;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_clear_quartz_cluster() {
    MineralLook m;
    m.species = "Clear Quartz Cluster";
    m.layout = "cluster";
    m.form = "quartz";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "base";
    m.n = 64;
    m.l0 = 2.6;
    m.l1 = 6;
    m.s0 = 0.05;
    m.s1 = 0.2;
    m.clarity = 0.9;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = -0.5;
    m.veil = 0.3;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 2.004;
    m.naturalDepth = 2.017;
    return m;
}

Recipe makeRecipe_amethyst_cluster() {
    Recipe r;
    r.species = "Amethyst Cluster";
    r.asset = Asset::Mineral;
    r.pattern = "druse";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#6b35ac";
    r.accent = "#cfc0de";
    r.detail = Detail::Balanced;
    r.height = 0.12;
    r.width = 2.29;
    r.depth = 2.517;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.75;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_amethyst_cluster() {
    MineralLook m;
    m.species = "Amethyst Cluster";
    m.layout = "druse";
    m.form = "quartz";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "base";
    m.n = 190;
    m.l0 = 1.5;
    m.l1 = 2.2;
    m.s0 = 0.09;
    m.s1 = 0.19;
    m.clarity = 0.75;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 2.29;
    m.naturalDepth = 2.517;
    return m;
}

Recipe makeRecipe_citrine_cluster() {
    Recipe r;
    r.species = "Citrine Cluster";
    r.asset = Asset::Mineral;
    r.pattern = "cluster";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#dd8a1e";
    r.accent = "#f1e6cd";
    r.detail = Detail::Balanced;
    r.height = 0.13;
    r.width = 2.181;
    r.depth = 2.362;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.8;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_citrine_cluster() {
    MineralLook m;
    m.species = "Citrine Cluster";
    m.layout = "cluster";
    m.form = "quartz";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "base";
    m.n = 70;
    m.l0 = 1.8;
    m.l1 = 3.6;
    m.s0 = 0.08;
    m.s1 = 0.22;
    m.clarity = 0.8;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 2.181;
    m.naturalDepth = 2.362;
    return m;
}

Recipe makeRecipe_smoky_quartz() {
    Recipe r;
    r.species = "Smoky Quartz";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#4a392d";
    r.accent = "#b3a392";
    r.detail = Detail::Balanced;
    r.height = 0.19;
    r.width = 1.188;
    r.depth = 1.154;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.8;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_smoky_quartz() {
    MineralLook m;
    m.species = "Smoky Quartz";
    m.layout = "perch";
    m.form = "quartz";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "base";
    m.n = 34;
    m.l0 = 4.2;
    m.l1 = 5.4;
    m.s0 = 0.05;
    m.s1 = 0.34;
    m.clarity = 0.8;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = -0.3;
    m.veil = 0.12;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.188;
    m.naturalDepth = 1.154;
    m.main = 1;
    return m;
}

Recipe makeRecipe_rose_quartz() {
    Recipe r;
    r.species = "Rose Quartz";
    r.asset = Asset::Mineral;
    r.pattern = "cloud";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#d88d9f";
    r.accent = "#f3cdd4";
    r.detail = Detail::Balanced;
    r.height = 0.09;
    r.width = 1.35;
    r.depth = 1.275;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.55;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.3;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_rose_quartz() {
    MineralLook m;
    m.species = "Rose Quartz";
    m.layout = "solid";
    m.form = "cloud";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.55;
    m.metal = 0;
    m.rough = 0.3;
    m.stria = 0;
    m.veil = 0.6;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.35;
    m.naturalDepth = 1.275;
    return m;
}

Recipe makeRecipe_milky_quartz() {
    Recipe r;
    r.species = "Milky Quartz";
    r.asset = Asset::Mineral;
    r.pattern = "cluster";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#e9e5dc";
    r.accent = "#f7f5f0";
    r.detail = Detail::Balanced;
    r.height = 0.13;
    r.width = 1.665;
    r.depth = 1.682;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.28;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_milky_quartz() {
    MineralLook m;
    m.species = "Milky Quartz";
    m.layout = "cluster";
    m.form = "quartz";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "base";
    m.n = 46;
    m.l0 = 2.2;
    m.l1 = 4.2;
    m.s0 = 0.1;
    m.s1 = 0.27;
    m.clarity = 0.28;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = -0.4;
    m.veil = 0.8;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.665;
    m.naturalDepth = 1.682;
    return m;
}

Recipe makeRecipe_rutilated_quartz() {
    Recipe r;
    r.species = "Rutilated Quartz";
    r.asset = Asset::Mineral;
    r.pattern = "solo";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#ddd8cc";
    r.accent = "#b9721f";
    r.detail = Detail::Balanced;
    r.height = 0.1;
    r.width = 1.301;
    r.depth = 1.602;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.85;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_rutilated_quartz() {
    MineralLook m;
    m.species = "Rutilated Quartz";
    m.layout = "solo";
    m.form = "quartz";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "none";
    m.n = 3;
    m.l0 = 4.6;
    m.l1 = 6.2;
    m.s0 = 0.17;
    m.s1 = 0.32;
    m.clarity = 0.85;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.1;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.301;
    m.naturalDepth = 1.602;
    m.needles = 1;
    return m;
}

Recipe makeRecipe_herkimer_quartz() {
    Recipe r;
    r.species = "Herkimer Quartz";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#8b8274";
    r.mineral = "#e3e9ec";
    r.accent = "#fbfbf8";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.829;
    r.depth = 1.813;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.95;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_herkimer_quartz() {
    MineralLook m;
    m.species = "Herkimer Quartz";
    m.layout = "perch";
    m.form = "herkimer";
    m.host = "dolostone";
    m.speckle = "#b9ae9a";
    m.zone = "patch";
    m.n = 9;
    m.l0 = 1.35;
    m.l1 = 1.6;
    m.s0 = 0.08;
    m.s1 = 0.31;
    m.clarity = 0.95;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.08;
    m.speckles = 0.4;
    m.scale = 1.5;
    m.naturalWidth = 1.829;
    m.naturalDepth = 1.813;
    m.main = 2;
    m.sunk = 0.3;
    m.flat = 1;
    return m;
}

Recipe makeRecipe_scepter_amethyst() {
    Recipe r;
    r.species = "Scepter Amethyst";
    r.asset = Asset::Mineral;
    r.pattern = "scepter";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#7a48b4";
    r.accent = "#dcd8e2";
    r.detail = Detail::Balanced;
    r.height = 0.12;
    r.width = 1.167;
    r.depth = 1.02;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.8;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_scepter_amethyst() {
    MineralLook m;
    m.species = "Scepter Amethyst";
    m.layout = "scepter";
    m.form = "quartz";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "base";
    m.n = 14;
    m.l0 = 3;
    m.l1 = 4.6;
    m.s0 = 0.07;
    m.s1 = 0.2;
    m.clarity = 0.8;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.167;
    m.naturalDepth = 1.02;
    return m;
}

Recipe makeRecipe_green_aventurine() {
    Recipe r;
    r.species = "Green Aventurine";
    r.asset = Asset::Mineral;
    r.pattern = "sparkle";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#5b9a7c";
    r.accent = "#b4d6bc";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.386;
    r.depth = 1.259;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.2;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.42;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_green_aventurine() {
    MineralLook m;
    m.species = "Green Aventurine";
    m.layout = "solid";
    m.form = "sparkle";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.2;
    m.metal = 0;
    m.rough = 0.42;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.386;
    m.naturalDepth = 1.259;
    return m;
}

Recipe makeRecipe_tiger_s_eye() {
    Recipe r;
    r.species = "Tiger’s Eye";
    r.asset = Asset::Mineral;
    r.pattern = "chatoyant";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#5f3110";
    r.accent = "#e2a233";
    r.detail = Detail::Balanced;
    r.height = 0.07;
    r.width = 1.47;
    r.depth = 1.211;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.15;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.16;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_tiger_s_eye() {
    MineralLook m;
    m.species = "Tiger’s Eye";
    m.layout = "solid";
    m.form = "chatoyant";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.15;
    m.metal = 0;
    m.rough = 0.16;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.47;
    m.naturalDepth = 1.211;
    return m;
}

Recipe makeRecipe_blue_chalcedony() {
    Recipe r;
    r.species = "Blue Chalcedony";
    r.asset = Asset::Mineral;
    r.pattern = "satin";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#9fb6d3";
    r.accent = "#e3e9f0";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.333;
    r.depth = 1.329;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.6;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.48;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_blue_chalcedony() {
    MineralLook m;
    m.species = "Blue Chalcedony";
    m.layout = "botryoid";
    m.form = "satin";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.n = 70;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.42;
    m.clarity = 0.6;
    m.metal = 0;
    m.rough = 0.48;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.333;
    m.naturalDepth = 1.329;
    return m;
}

Recipe makeRecipe_carnelian() {
    Recipe r;
    r.species = "Carnelian";
    r.asset = Asset::Mineral;
    r.pattern = "glow";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#a5300f";
    r.accent = "#e58a45";
    r.detail = Detail::Balanced;
    r.height = 0.045;
    r.width = 1.423;
    r.depth = 1.216;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.65;
    r.metal = 0;
    r.roundness = 0.93;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.22;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_carnelian() {
    MineralLook m;
    m.species = "Carnelian";
    m.layout = "solid";
    m.form = "glow";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.65;
    m.metal = 0;
    m.rough = 0.22;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.423;
    m.naturalDepth = 1.216;
    m.round = 0.93;
    return m;
}

Recipe makeRecipe_brecciated_jasper() {
    Recipe r;
    r.species = "Brecciated Jasper";
    r.asset = Asset::Mineral;
    r.pattern = "breccia";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#95321d";
    r.accent = "#e6cda3";
    r.detail = Detail::Balanced;
    r.height = 0.09;
    r.width = 1.48;
    r.depth = 1.196;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.3;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_brecciated_jasper() {
    MineralLook m;
    m.species = "Brecciated Jasper";
    m.layout = "solid";
    m.form = "breccia";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.3;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.48;
    m.naturalDepth = 1.196;
    return m;
}

Recipe makeRecipe_chrysoprase() {
    Recipe r;
    r.species = "Chrysoprase";
    r.asset = Asset::Mineral;
    r.pattern = "rind";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#4fbd86";
    r.accent = "#cdeed3";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.398;
    r.depth = 1.172;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.45;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.34;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_chrysoprase() {
    MineralLook m;
    m.species = "Chrysoprase";
    m.layout = "solid";
    m.form = "rind";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.45;
    m.metal = 0;
    m.rough = 0.34;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.398;
    m.naturalDepth = 1.172;
    return m;
}

Recipe makeRecipe_boulder_opal() {
    Recipe r;
    r.species = "Boulder Opal";
    r.asset = Asset::Mineral;
    r.pattern = "opal";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#2f63b5";
    r.accent = "#48c79a";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.372;
    r.depth = 1.165;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.4;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.18;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_boulder_opal() {
    MineralLook m;
    m.species = "Boulder Opal";
    m.layout = "solid";
    m.form = "opal";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.4;
    m.metal = 0;
    m.rough = 0.18;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.372;
    m.naturalDepth = 1.165;
    return m;
}

Recipe makeRecipe_amethyst_geode() {
    Recipe r;
    r.species = "Amethyst Geode";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#6530a6";
    r.accent = "#d3c9dd";
    r.detail = Detail::Balanced;
    r.height = 0.2;
    r.width = 1.315;
    r.depth = 1.019;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.75;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_amethyst_geode() {
    MineralLook m;
    m.species = "Amethyst Geode";
    m.layout = "geode";
    m.form = "quartz";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "base";
    m.rim[0] = "#8fa09a";
    m.rim[1] = "#e8e6e6";
    m.rimCount = 2;
    m.n = 330;
    m.l0 = 1.5;
    m.l1 = 2.1;
    m.s0 = 0.05;
    m.s1 = 0.105;
    m.clarity = 0.75;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 1.315;
    m.naturalDepth = 1.019;
    return m;
}

Recipe makeRecipe_amethyst_cathedral() {
    Recipe r;
    r.species = "Amethyst Cathedral";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#5b2b9c";
    r.accent = "#cbbfd8";
    r.detail = Detail::Balanced;
    r.height = 1.1;
    r.width = 0.588;
    r.depth = 0.354;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.75;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_amethyst_cathedral() {
    MineralLook m;
    m.species = "Amethyst Cathedral";
    m.layout = "geode";
    m.form = "quartz";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "base";
    m.rim[0] = "#7e918a";
    m.rim[1] = "#e3e0e2";
    m.rimCount = 2;
    m.n = 560;
    m.l0 = 1.4;
    m.l1 = 2;
    m.s0 = 0.036;
    m.s1 = 0.075;
    m.clarity = 0.75;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 0.588;
    m.naturalDepth = 0.354;
    m.tall = 1.75;
    return m;
}

Recipe makeRecipe_quartz_geode() {
    Recipe r;
    r.species = "Quartz Geode";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#dfe3e4";
    r.accent = "#f7f6f2";
    r.detail = Detail::Balanced;
    r.height = 0.11;
    r.width = 1.247;
    r.depth = 1.089;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.85;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_quartz_geode() {
    MineralLook m;
    m.species = "Quartz Geode";
    m.layout = "geode";
    m.form = "quartz";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "base";
    m.rim[0] = "#c9c2b2";
    m.rim[1] = "#f3f1ea";
    m.rimCount = 2;
    m.n = 420;
    m.l0 = 1.3;
    m.l1 = 1.9;
    m.s0 = 0.045;
    m.s1 = 0.1;
    m.clarity = 0.85;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.247;
    m.naturalDepth = 1.089;
    return m;
}

Recipe makeRecipe_citrine_geode() {
    Recipe r;
    r.species = "Citrine Geode";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#c9670f";
    r.accent = "#f0e2c4";
    r.detail = Detail::Balanced;
    r.height = 0.17;
    r.width = 1.331;
    r.depth = 1.119;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.7;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_citrine_geode() {
    MineralLook m;
    m.species = "Citrine Geode";
    m.layout = "geode";
    m.form = "quartz";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "base";
    m.rim[0] = "#a29c8c";
    m.rim[1] = "#f1ead9";
    m.rimCount = 2;
    m.n = 320;
    m.l0 = 1.5;
    m.l1 = 2.1;
    m.s0 = 0.05;
    m.s1 = 0.105;
    m.clarity = 0.7;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 1.331;
    m.naturalDepth = 1.119;
    return m;
}

Recipe makeRecipe_celestine_geode() {
    Recipe r;
    r.species = "Celestine Geode";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#9dbdd3";
    r.accent = "#e2ebef";
    r.detail = Detail::Balanced;
    r.height = 0.24;
    r.width = 1.106;
    r.depth = 1.017;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.8;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_celestine_geode() {
    MineralLook m;
    m.species = "Celestine Geode";
    m.layout = "geode";
    m.form = "celestine";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "base";
    m.rim[0] = "#c9bfa8";
    m.rim[1] = "#e9e8e0";
    m.rimCount = 2;
    m.n = 230;
    m.l0 = 1.2;
    m.l1 = 1.9;
    m.s0 = 0.06;
    m.s1 = 0.14;
    m.clarity = 0.8;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.106;
    m.naturalDepth = 1.017;
    return m;
}

Recipe makeRecipe_calcite_geode() {
    Recipe r;
    r.species = "Calcite Geode";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#d59a45";
    r.accent = "#f4e3bd";
    r.detail = Detail::Balanced;
    r.height = 0.16;
    r.width = 1.202;
    r.depth = 1.108;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.6;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_calcite_geode() {
    MineralLook m;
    m.species = "Calcite Geode";
    m.layout = "geode";
    m.form = "scalenohedron";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.rim[0] = "#b7a788";
    m.rim[1] = "#efe6cf";
    m.rimCount = 2;
    m.n = 210;
    m.l0 = 1.7;
    m.l1 = 2.6;
    m.s0 = 0.05;
    m.s1 = 0.1;
    m.clarity = 0.6;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.202;
    m.naturalDepth = 1.108;
    return m;
}

Recipe makeRecipe_smoky_quartz_geode() {
    Recipe r;
    r.species = "Smoky Quartz Geode";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#54443a";
    r.accent = "#d8d0c6";
    r.detail = Detail::Balanced;
    r.height = 0.13;
    r.width = 1.398;
    r.depth = 1.055;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.75;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_smoky_quartz_geode() {
    MineralLook m;
    m.species = "Smoky Quartz Geode";
    m.layout = "geode";
    m.form = "quartz";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "base";
    m.rim[0] = "#9c948a";
    m.rim[1] = "#eae6de";
    m.rimCount = 2;
    m.n = 290;
    m.l0 = 1.4;
    m.l1 = 2;
    m.s0 = 0.05;
    m.s1 = 0.1;
    m.clarity = 0.75;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.398;
    m.naturalDepth = 1.055;
    return m;
}

Recipe makeRecipe_agate_geode() {
    Recipe r;
    r.species = "Agate Geode";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#dfe5ea";
    r.accent = "#f6f6f4";
    r.detail = Detail::Balanced;
    r.height = 0.12;
    r.width = 1.3;
    r.depth = 1.075;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.8;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_agate_geode() {
    MineralLook m;
    m.species = "Agate Geode";
    m.layout = "geode";
    m.form = "quartz";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.rim[0] = "#3d6d9a";
    m.rim[1] = "#dbe7ef";
    m.rim[2] = "#a9562d";
    m.rimCount = 3;
    m.n = 230;
    m.l0 = 1.2;
    m.l1 = 1.8;
    m.s0 = 0.045;
    m.s1 = 0.08;
    m.clarity = 0.8;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.3;
    m.naturalDepth = 1.075;
    m.thick = 0.5;
    m.bands = 9;
    return m;
}

Recipe makeRecipe_fortification_agate() {
    Recipe r;
    r.species = "Fortification Agate";
    r.asset = Asset::Mineral;
    r.pattern = "nodule";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#b8421f";
    r.accent = "#e9e3dc";
    r.detail = Detail::Balanced;
    r.height = 0.1;
    r.width = 1.318;
    r.depth = 0.922;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.3;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_fortification_agate() {
    MineralLook m;
    m.species = "Fortification Agate";
    m.layout = "nodule";
    m.form = "agate";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.bandColours[0] = "#5c6f8c";
    m.bandColours[1] = "#dfe3e8";
    m.bandColours[2] = "#8ea3bd";
    m.bandColours[3] = "#f2eee9";
    m.bandColours[4] = "#b8421f";
    m.bandColours[5] = "#e08a4a";
    m.bandColoursCount = 6;
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.3;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.318;
    m.naturalDepth = 0.922;
    return m;
}

Recipe makeRecipe_thunderegg() {
    Recipe r;
    r.species = "Thunderegg";
    r.asset = Asset::Mineral;
    r.pattern = "nodule";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#a7b9d8";
    r.accent = "#f0eee9";
    r.detail = Detail::Balanced;
    r.height = 0.095;
    r.width = 1.121;
    r.depth = 0.926;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.25;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.2;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_thunderegg() {
    MineralLook m;
    m.species = "Thunderegg";
    m.layout = "nodule";
    m.form = "thunderegg";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.bandColours[0] = "#8a4a3b";
    m.bandColours[1] = "#b0705a";
    m.bandColours[2] = "#d9c36a";
    m.bandColours[3] = "#8fa5cb";
    m.bandColours[4] = "#dfe6f0";
    m.bandColoursCount = 5;
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.25;
    m.metal = 0;
    m.rough = 0.2;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.121;
    m.naturalDepth = 0.926;
    return m;
}

Recipe makeRecipe_septarian_nodule() {
    Recipe r;
    r.species = "Septarian Nodule";
    r.asset = Asset::Mineral;
    r.pattern = "nodule";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#d59a2e";
    r.accent = "#f4e7c0";
    r.detail = Detail::Balanced;
    r.height = 0.13;
    r.width = 1.097;
    r.depth = 0.927;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.3;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_septarian_nodule() {
    MineralLook m;
    m.species = "Septarian Nodule";
    m.layout = "nodule";
    m.form = "septarian";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.bandColours[0] = "#8d8371";
    m.bandColours[1] = "#5a3a22";
    m.bandColours[2] = "#d59a2e";
    m.bandColours[3] = "#f6eccb";
    m.bandColoursCount = 4;
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.3;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.097;
    m.naturalDepth = 0.927;
    return m;
}

Recipe makeRecipe_okenite_geode() {
    Recipe r;
    r.species = "Okenite Geode";
    r.asset = Asset::Mineral;
    r.pattern = "geode";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#f1efe6";
    r.accent = "#fdfcf8";
    r.detail = Detail::Balanced;
    r.height = 0.12;
    r.width = 1.216;
    r.depth = 1.08;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.1;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.92;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_okenite_geode() {
    MineralLook m;
    m.species = "Okenite Geode";
    m.layout = "geode";
    m.form = "puff";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "patch";
    m.rim[0] = "#d8d6cb";
    m.rim[1] = "#f4f2ea";
    m.rimCount = 2;
    m.n = 34;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.12;
    m.s1 = 0.25;
    m.clarity = 0.1;
    m.metal = 0;
    m.rough = 0.92;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 1.216;
    m.naturalDepth = 1.08;
    return m;
}

Recipe makeRecipe_purple_fluorite() {
    Recipe r;
    r.species = "Purple Fluorite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#8b8274";
    r.mineral = "#6c469f";
    r.accent = "#a994cf";
    r.detail = Detail::Balanced;
    r.height = 0.09;
    r.width = 1.546;
    r.depth = 1.412;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.75;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_purple_fluorite() {
    MineralLook m;
    m.species = "Purple Fluorite";
    m.layout = "mass";
    m.form = "cube";
    m.host = "dolostone";
    m.speckle = "#b9ae9a";
    m.zone = "bands";
    m.n = 58;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.13;
    m.s1 = 0.34;
    m.clarity = 0.75;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.4;
    m.scale = 1.5;
    m.naturalWidth = 1.546;
    m.naturalDepth = 1.412;
    m.align = 0.8;
    return m;
}

Recipe makeRecipe_green_fluorite() {
    Recipe r;
    r.species = "Green Fluorite";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#2f9a72";
    r.accent = "#9adabd";
    r.detail = Detail::Balanced;
    r.height = 0.085;
    r.width = 1.942;
    r.depth = 1.93;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.8;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_green_fluorite() {
    MineralLook m;
    m.species = "Green Fluorite";
    m.layout = "perch";
    m.form = "octahedron";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 12;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.1;
    m.s1 = 0.42;
    m.clarity = 0.8;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.942;
    m.naturalDepth = 1.93;
    m.main = 2;
    m.sunk = 0.35;
    return m;
}

Recipe makeRecipe_halite() {
    Recipe r;
    r.species = "Halite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#ece6e0";
    r.accent = "#e9b9a8";
    r.detail = Detail::Balanced;
    r.height = 0.09;
    r.width = 1.298;
    r.depth = 1.322;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.6;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_halite() {
    MineralLook m;
    m.species = "Halite";
    m.layout = "mass";
    m.form = "cube";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.n = 62;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.13;
    m.s1 = 0.34;
    m.clarity = 0.6;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.6;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.298;
    m.naturalDepth = 1.322;
    m.align = 0.7;
    m.steps = 1;
    return m;
}

Recipe makeRecipe_dogtooth_calcite() {
    Recipe r;
    r.species = "Dogtooth Calcite";
    r.asset = Asset::Mineral;
    r.pattern = "cluster";
    r.variant = "natural";
    r.matrix = "#8b8274";
    r.mineral = "#ddb673";
    r.accent = "#f6ead0";
    r.detail = Detail::Balanced;
    r.height = 0.12;
    r.width = 1.726;
    r.depth = 1.749;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.65;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_dogtooth_calcite() {
    MineralLook m;
    m.species = "Dogtooth Calcite";
    m.layout = "cluster";
    m.form = "scalenohedron";
    m.host = "dolostone";
    m.speckle = "#b9ae9a";
    m.zone = "patch";
    m.n = 46;
    m.l0 = 2;
    m.l1 = 3.1;
    m.s0 = 0.1;
    m.s1 = 0.22;
    m.clarity = 0.65;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.35;
    m.speckles = 0.4;
    m.scale = 1.5;
    m.naturalWidth = 1.726;
    m.naturalDepth = 1.749;
    m.sunk = 0.8;
    return m;
}

Recipe makeRecipe_iceland_spar() {
    Recipe r;
    r.species = "Iceland Spar";
    r.asset = Asset::Mineral;
    r.pattern = "solo";
    r.variant = "natural";
    r.matrix = "#d9d5cc";
    r.mineral = "#d5dedf";
    r.accent = "#fbfbf7";
    r.detail = Detail::Balanced;
    r.height = 0.055;
    r.width = 2.865;
    r.depth = 2.046;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.95;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_iceland_spar() {
    MineralLook m;
    m.species = "Iceland Spar";
    m.layout = "solo";
    m.form = "rhomb";
    m.host = "marble";
    m.speckle = "#bdb8ae";
    m.zone = "patch";
    m.n = 3;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.3;
    m.s1 = 0.7;
    m.clarity = 0.95;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.15;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 2.865;
    m.naturalDepth = 2.046;
    m.cleave = 1;
    return m;
}

Recipe makeRecipe_pink_dolomite() {
    Recipe r;
    r.species = "Pink Dolomite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#8b8274";
    r.mineral = "#e8c8bb";
    r.accent = "#f7e9e1";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.479;
    r.depth = 1.311;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.35;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.38;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_pink_dolomite() {
    MineralLook m;
    m.species = "Pink Dolomite";
    m.layout = "mass";
    m.form = "rhomb";
    m.host = "dolostone";
    m.speckle = "#b9ae9a";
    m.zone = "patch";
    m.n = 120;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.09;
    m.s1 = 0.2;
    m.clarity = 0.35;
    m.metal = 0;
    m.rough = 0.38;
    m.stria = 0;
    m.veil = 0.5;
    m.speckles = 0.4;
    m.scale = 1.5;
    m.naturalWidth = 1.479;
    m.naturalDepth = 1.311;
    return m;
}

Recipe makeRecipe_aragonite_star() {
    Recipe r;
    r.species = "Aragonite Star";
    r.asset = Asset::Mineral;
    r.pattern = "ball";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#a65b3c";
    r.accent = "#d9a88a";
    r.detail = Detail::Balanced;
    r.height = 0.055;
    r.width = 0.93;
    r.depth = 0.986;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.35;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.4;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_aragonite_star() {
    MineralLook m;
    m.species = "Aragonite Star";
    m.layout = "ball";
    m.form = "beryl";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "tip";
    m.n = 58;
    m.l0 = 3.6;
    m.l1 = 5.6;
    m.s0 = 0.1;
    m.s1 = 0.17;
    m.clarity = 0.35;
    m.metal = 0;
    m.rough = 0.4;
    m.stria = 0.5;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 0.93;
    m.naturalDepth = 0.986;
    return m;
}

Recipe makeRecipe_golden_barite() {
    Recipe r;
    r.species = "Golden Barite";
    r.asset = Asset::Mineral;
    r.pattern = "rosette";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#d9b768";
    r.accent = "#f0e2b6";
    r.detail = Detail::Balanced;
    r.height = 0.1;
    r.width = 1.641;
    r.depth = 1.471;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.6;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_golden_barite() {
    MineralLook m;
    m.species = "Golden Barite";
    m.layout = "rosette";
    m.form = "tabular";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "bands";
    m.n = 52;
    m.l0 = 0.7;
    m.l1 = 0.95;
    m.s0 = 0.2;
    m.s1 = 0.42;
    m.clarity = 0.6;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.641;
    m.naturalDepth = 1.471;
    return m;
}

Recipe makeRecipe_selenite() {
    Recipe r;
    r.species = "Selenite";
    r.asset = Asset::Mineral;
    r.pattern = "parallel";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#e6e9e4";
    r.accent = "#f7f6ef";
    r.detail = Detail::Balanced;
    r.height = 0.18;
    r.width = 0.894;
    r.depth = 0.82;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.85;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_selenite() {
    MineralLook m;
    m.species = "Selenite";
    m.layout = "parallel";
    m.form = "gypsum";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.n = 18;
    m.l0 = 6;
    m.l1 = 9.5;
    m.s0 = 0.12;
    m.s1 = 0.26;
    m.clarity = 0.85;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0.7;
    m.veil = 0.35;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 0.894;
    m.naturalDepth = 0.82;
    m.lean = 0.3;
    return m;
}

Recipe makeRecipe_desert_rose() {
    Recipe r;
    r.species = "Desert Rose";
    r.asset = Asset::Mineral;
    r.pattern = "rosette";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#b98a60";
    r.accent = "#e0c19c";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.491;
    r.depth = 1.328;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.88;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_desert_rose() {
    MineralLook m;
    m.species = "Desert Rose";
    m.layout = "rosette";
    m.form = "petal";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.n = 74;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.22;
    m.s1 = 0.5;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.88;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.491;
    m.naturalDepth = 1.328;
    m.sand = 1;
    return m;
}

Recipe makeRecipe_blue_apatite() {
    Recipe r;
    r.species = "Blue Apatite";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#d9d5cc";
    r.mineral = "#1f7f9c";
    r.accent = "#7fd0d3";
    r.detail = Detail::Balanced;
    r.height = 0.07;
    r.width = 1.423;
    r.depth = 1.437;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.65;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_blue_apatite() {
    MineralLook m;
    m.species = "Blue Apatite";
    m.layout = "perch";
    m.form = "apatite";
    m.host = "marble";
    m.speckle = "#bdb8ae";
    m.zone = "patch";
    m.n = 7;
    m.l0 = 2.6;
    m.l1 = 3.4;
    m.s0 = 0.08;
    m.s1 = 0.27;
    m.clarity = 0.65;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0.4;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.423;
    m.naturalDepth = 1.437;
    m.main = 2;
    return m;
}

Recipe makeRecipe_aquamarine() {
    Recipe r;
    r.species = "Aquamarine";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#d8cdbd";
    r.mineral = "#8cccd8";
    r.accent = "#d5eef0";
    r.detail = Detail::Balanced;
    r.height = 0.11;
    r.width = 1.408;
    r.depth = 1.65;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.85;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_aquamarine() {
    MineralLook m;
    m.species = "Aquamarine";
    m.layout = "perch";
    m.form = "beryl";
    m.host = "pegmatite";
    m.speckle = "#7e766c";
    m.zone = "patch";
    m.n = 9;
    m.l0 = 3.4;
    m.l1 = 5;
    m.s0 = 0.08;
    m.s1 = 0.25;
    m.clarity = 0.85;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0.35;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.8;
    m.naturalWidth = 1.408;
    m.naturalDepth = 1.65;
    m.main = 3;
    m.mica = 1;
    return m;
}

Recipe makeRecipe_emerald() {
    Recipe r;
    r.species = "Emerald";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#d9d5cc";
    r.mineral = "#0f9a5c";
    r.accent = "#6ed7a4";
    r.detail = Detail::Balanced;
    r.height = 0.06;
    r.width = 1.799;
    r.depth = 1.735;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.7;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_emerald() {
    MineralLook m;
    m.species = "Emerald";
    m.layout = "perch";
    m.form = "beryl";
    m.host = "marble";
    m.speckle = "#bdb8ae";
    m.zone = "patch";
    m.n = 9;
    m.l0 = 2;
    m.l1 = 2.9;
    m.s0 = 0.08;
    m.s1 = 0.29;
    m.clarity = 0.7;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0.2;
    m.veil = 0.25;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.799;
    m.naturalDepth = 1.735;
    m.main = 2;
    return m;
}

Recipe makeRecipe_watermelon_tourmaline() {
    Recipe r;
    r.species = "Watermelon Tourmaline";
    r.asset = Asset::Mineral;
    r.pattern = "parallel";
    r.variant = "natural";
    r.matrix = "#d8cdbd";
    r.mineral = "#cf4778";
    r.accent = "#3f9b55";
    r.detail = Detail::Balanced;
    r.height = 0.1;
    r.width = 1.05;
    r.depth = 1.064;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.7;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_watermelon_tourmaline() {
    MineralLook m;
    m.species = "Watermelon Tourmaline";
    m.layout = "parallel";
    m.form = "tourmaline";
    m.host = "pegmatite";
    m.speckle = "#7e766c";
    m.zone = "tip";
    m.n = 15;
    m.l0 = 4.5;
    m.l1 = 7;
    m.s0 = 0.12;
    m.s1 = 0.24;
    m.clarity = 0.7;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0.7;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.8;
    m.naturalWidth = 1.05;
    m.naturalDepth = 1.064;
    m.lean = 0.35;
    return m;
}

Recipe makeRecipe_black_tourmaline() {
    Recipe r;
    r.species = "Black Tourmaline";
    r.asset = Asset::Mineral;
    r.pattern = "parallel";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#131418";
    r.accent = "#2b2c33";
    r.detail = Detail::Balanced;
    r.height = 0.11;
    r.width = 1.228;
    r.depth = 1.312;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.24;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_black_tourmaline() {
    MineralLook m;
    m.species = "Black Tourmaline";
    m.layout = "parallel";
    m.form = "tourmaline";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 20;
    m.l0 = 4;
    m.l1 = 6.4;
    m.s0 = 0.12;
    m.s1 = 0.27;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.24;
    m.stria = 1.3;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.228;
    m.naturalDepth = 1.312;
    m.lean = 0.4;
    return m;
}

Recipe makeRecipe_almandine_garnet() {
    Recipe r;
    r.species = "Almandine Garnet";
    r.asset = Asset::Mineral;
    r.pattern = "studs";
    r.variant = "natural";
    r.matrix = "#8d8a84";
    r.mineral = "#6a1c28";
    r.accent = "#a13a40";
    r.detail = Detail::Balanced;
    r.height = 0.09;
    r.width = 1.835;
    r.depth = 1.847;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.35;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.7;
    r.pores = 0.1;
    r.roughness = 0.24;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_almandine_garnet() {
    MineralLook m;
    m.species = "Almandine Garnet";
    m.layout = "studs";
    m.form = "dodecahedron";
    m.host = "schist";
    m.speckle = "#d3d0c8";
    m.zone = "patch";
    m.n = 22;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.1;
    m.s1 = 0.22;
    m.clarity = 0.35;
    m.metal = 0;
    m.rough = 0.24;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.8;
    m.scale = 1.7;
    m.naturalWidth = 1.835;
    m.naturalDepth = 1.847;
    m.sunk = 0.42;
    return m;
}

Recipe makeRecipe_spessartine_garnet() {
    Recipe r;
    r.species = "Spessartine Garnet";
    r.asset = Asset::Mineral;
    r.pattern = "druse";
    r.variant = "natural";
    r.matrix = "#d3bfa8";
    r.mineral = "#d4550f";
    r.accent = "#f29a45";
    r.detail = Detail::Balanced;
    r.height = 0.06;
    r.width = 2.249;
    r.depth = 2.34;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.7;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_spessartine_garnet() {
    MineralLook m;
    m.species = "Spessartine Garnet";
    m.layout = "druse";
    m.form = "trapezohedron";
    m.host = "feldspar";
    m.speckle = "#ece2d2";
    m.zone = "patch";
    m.n = 46;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.1;
    m.s1 = 0.26;
    m.clarity = 0.7;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 2.249;
    m.naturalDepth = 2.34;
    m.sunk = 0.3;
    return m;
}

Recipe makeRecipe_imperial_topaz() {
    Recipe r;
    r.species = "Imperial Topaz";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#d9822f";
    r.accent = "#f2c98d";
    r.detail = Detail::Balanced;
    r.height = 0.055;
    r.width = 1.633;
    r.depth = 1.618;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.85;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_imperial_topaz() {
    MineralLook m;
    m.species = "Imperial Topaz";
    m.layout = "perch";
    m.form = "topaz";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 6;
    m.l0 = 2.8;
    m.l1 = 3.6;
    m.s0 = 0.09;
    m.s1 = 0.27;
    m.clarity = 0.85;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0.4;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.633;
    m.naturalDepth = 1.618;
    m.main = 2;
    return m;
}

Recipe makeRecipe_ruby() {
    Recipe r;
    r.species = "Ruby";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#d9d5cc";
    r.mineral = "#a80f33";
    r.accent = "#e2466a";
    r.detail = Detail::Balanced;
    r.height = 0.05;
    r.width = 2.169;
    r.depth = 2.13;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.55;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_ruby() {
    MineralLook m;
    m.species = "Ruby";
    m.layout = "perch";
    m.form = "ruby";
    m.host = "marble";
    m.speckle = "#bdb8ae";
    m.zone = "patch";
    m.n = 7;
    m.l0 = 0.55;
    m.l1 = 0.9;
    m.s0 = 0.1;
    m.s1 = 0.4;
    m.clarity = 0.55;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = -0.3;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 2.169;
    m.naturalDepth = 2.13;
    m.main = 2;
    m.sunk = 0.2;
    return m;
}

Recipe makeRecipe_blue_sapphire() {
    Recipe r;
    r.species = "Blue Sapphire";
    r.asset = Asset::Mineral;
    r.pattern = "solo";
    r.variant = "natural";
    r.matrix = "#d9d5cc";
    r.mineral = "#23428f";
    r.accent = "#7f9fd8";
    r.detail = Detail::Balanced;
    r.height = 0.04;
    r.width = 2.453;
    r.depth = 1.824;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.7;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_blue_sapphire() {
    MineralLook m;
    m.species = "Blue Sapphire";
    m.layout = "solo";
    m.form = "sapphire";
    m.host = "marble";
    m.speckle = "#bdb8ae";
    m.zone = "bands";
    m.n = 2;
    m.l0 = 2.4;
    m.l1 = 2.9;
    m.s0 = 0.3;
    m.s1 = 0.42;
    m.clarity = 0.7;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = -1;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 2.453;
    m.naturalDepth = 1.824;
    return m;
}

Recipe makeRecipe_red_spinel() {
    Recipe r;
    r.species = "Red Spinel";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#d9d5cc";
    r.mineral = "#b3123c";
    r.accent = "#ee5b7d";
    r.detail = Detail::Balanced;
    r.height = 0.05;
    r.width = 1.854;
    r.depth = 1.849;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.65;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_red_spinel() {
    MineralLook m;
    m.species = "Red Spinel";
    m.layout = "perch";
    m.form = "octahedron";
    m.host = "marble";
    m.speckle = "#bdb8ae";
    m.zone = "patch";
    m.n = 8;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.1;
    m.s1 = 0.38;
    m.clarity = 0.65;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.854;
    m.naturalDepth = 1.849;
    m.main = 2;
    m.sunk = 0.3;
    return m;
}

Recipe makeRecipe_peridot() {
    Recipe r;
    r.species = "Peridot";
    r.asset = Asset::Mineral;
    r.pattern = "solo";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#7fae2c";
    r.accent = "#c5dd74";
    r.detail = Detail::Balanced;
    r.height = 0.045;
    r.width = 1.588;
    r.depth = 1.381;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.85;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_peridot() {
    MineralLook m;
    m.species = "Peridot";
    m.layout = "solo";
    m.form = "peridot";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "patch";
    m.n = 2;
    m.l0 = 1.4;
    m.l1 = 1.8;
    m.s0 = 0.4;
    m.s1 = 0.62;
    m.clarity = 0.85;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0.5;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 1.588;
    m.naturalDepth = 1.381;
    return m;
}

Recipe makeRecipe_blue_kyanite() {
    Recipe r;
    r.species = "Blue Kyanite";
    r.asset = Asset::Mineral;
    r.pattern = "parallel";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#3f70b3";
    r.accent = "#cfdcea";
    r.detail = Detail::Balanced;
    r.height = 0.09;
    r.width = 1.095;
    r.depth = 0.98;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.45;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_blue_kyanite() {
    MineralLook m;
    m.species = "Blue Kyanite";
    m.layout = "parallel";
    m.form = "blade";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 26;
    m.l0 = 4.5;
    m.l1 = 8;
    m.s0 = 0.12;
    m.s1 = 0.25;
    m.clarity = 0.45;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 1;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.095;
    m.naturalDepth = 0.98;
    m.lean = 0.7;
    return m;
}

Recipe makeRecipe_staurolite_cross() {
    Recipe r;
    r.species = "Staurolite Cross";
    r.asset = Asset::Mineral;
    r.pattern = "twin";
    r.variant = "natural";
    r.matrix = "#8d8a84";
    r.mineral = "#5a3a27";
    r.accent = "#8a6040";
    r.detail = Detail::Balanced;
    r.height = 0.045;
    r.width = 1.557;
    r.depth = 1.585;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.7;
    r.pores = 0.1;
    r.roughness = 0.55;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_staurolite_cross() {
    MineralLook m;
    m.species = "Staurolite Cross";
    m.layout = "twin";
    m.form = "staurolite";
    m.host = "schist";
    m.speckle = "#d3d0c8";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 2.6;
    m.l1 = 2.6;
    m.s0 = 0.27;
    m.s1 = 0.27;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.55;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.8;
    m.scale = 1.7;
    m.naturalWidth = 1.557;
    m.naturalDepth = 1.585;
    return m;
}

Recipe makeRecipe_epidote() {
    Recipe r;
    r.species = "Epidote";
    r.asset = Asset::Mineral;
    r.pattern = "cluster";
    r.variant = "natural";
    r.matrix = "#8d877d";
    r.mineral = "#4c5b14";
    r.accent = "#9aa83e";
    r.detail = Detail::Balanced;
    r.height = 0.09;
    r.width = 1.959;
    r.depth = 1.915;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.45;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.2;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_epidote() {
    MineralLook m;
    m.species = "Epidote";
    m.layout = "cluster";
    m.form = "epidote";
    m.host = "grey";
    m.speckle = "#c9c3b6";
    m.zone = "patch";
    m.n = 44;
    m.l0 = 5;
    m.l1 = 8;
    m.s0 = 0.05;
    m.s1 = 0.14;
    m.clarity = 0.45;
    m.metal = 0;
    m.rough = 0.2;
    m.stria = 1;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 1;
    m.naturalWidth = 1.959;
    m.naturalDepth = 1.915;
    return m;
}

Recipe makeRecipe_rhodonite() {
    Recipe r;
    r.species = "Rhodonite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#2f2c2a";
    r.mineral = "#c53a55";
    r.accent = "#f0929c";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.39;
    r.depth = 1.223;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.5;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_rhodonite() {
    MineralLook m;
    m.species = "Rhodonite";
    m.layout = "mass";
    m.form = "feldspar";
    m.host = "black";
    m.speckle = "#5b554d";
    m.zone = "patch";
    m.n = 66;
    m.l0 = 1.2;
    m.l1 = 1.7;
    m.s0 = 0.1;
    m.s1 = 0.25;
    m.clarity = 0.5;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.4;
    m.scale = 1;
    m.naturalWidth = 1.39;
    m.naturalDepth = 1.223;
    return m;
}

Recipe makeRecipe_labradorite() {
    Recipe r;
    r.species = "Labradorite";
    r.asset = Asset::Mineral;
    r.pattern = "labrador";
    r.variant = "natural";
    r.matrix = "#8d877d";
    r.mineral = "#4d5558";
    r.accent = "#3f8fd0";
    r.detail = Detail::Balanced;
    r.height = 0.1;
    r.width = 1.498;
    r.depth = 1.2;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.15;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.2;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_labradorite() {
    MineralLook m;
    m.species = "Labradorite";
    m.layout = "solid";
    m.form = "labrador";
    m.host = "grey";
    m.speckle = "#c9c3b6";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.15;
    m.metal = 0;
    m.rough = 0.2;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 1;
    m.naturalWidth = 1.498;
    m.naturalDepth = 1.2;
    return m;
}

Recipe makeRecipe_amazonite() {
    Recipe r;
    r.species = "Amazonite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#4db5a5";
    r.accent = "#d2ece2";
    r.detail = Detail::Balanced;
    r.height = 0.1;
    r.width = 1.045;
    r.depth = 0.885;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.15;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.38;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_amazonite() {
    MineralLook m;
    m.species = "Amazonite";
    m.layout = "mass";
    m.form = "feldspar";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "perthite";
    m.n = 36;
    m.l0 = 1.4;
    m.l1 = 2;
    m.s0 = 0.17;
    m.s1 = 0.34;
    m.clarity = 0.15;
    m.metal = 0;
    m.rough = 0.38;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.045;
    m.naturalDepth = 0.885;
    m.align = 0.55;
    return m;
}

Recipe makeRecipe_lapis_lazuli() {
    Recipe r;
    r.species = "Lapis Lazuli";
    r.asset = Asset::Mineral;
    r.pattern = "lapis";
    r.variant = "natural";
    r.matrix = "#d9d5cc";
    r.mineral = "#1f35a0";
    r.accent = "#d8b04a";
    r.detail = Detail::Balanced;
    r.height = 0.085;
    r.width = 1.425;
    r.depth = 1.184;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.42;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_lapis_lazuli() {
    MineralLook m;
    m.species = "Lapis Lazuli";
    m.layout = "solid";
    m.form = "lapis";
    m.host = "marble";
    m.speckle = "#bdb8ae";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.42;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.425;
    m.naturalDepth = 1.184;
    return m;
}

Recipe makeRecipe_turquoise() {
    Recipe r;
    r.species = "Turquoise";
    r.asset = Asset::Mineral;
    r.pattern = "web";
    r.variant = "natural";
    r.matrix = "#7d5432";
    r.mineral = "#3db8ad";
    r.accent = "#7fd3c6";
    r.detail = Detail::Balanced;
    r.height = 0.07;
    r.width = 1.259;
    r.depth = 1.276;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.6;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_turquoise() {
    MineralLook m;
    m.species = "Turquoise";
    m.layout = "botryoid";
    m.form = "web";
    m.host = "limonite";
    m.speckle = "#b98544";
    m.zone = "patch";
    m.n = 110;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.16;
    m.s1 = 0.34;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.6;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.259;
    m.naturalDepth = 1.276;
    return m;
}

Recipe makeRecipe_nephrite_jade() {
    Recipe r;
    r.species = "Nephrite Jade";
    r.asset = Asset::Mineral;
    r.pattern = "cloud";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#5f8a5c";
    r.accent = "#b3cba0";
    r.detail = Detail::Balanced;
    r.height = 0.07;
    r.width = 1.446;
    r.depth = 1.245;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.35;
    r.metal = 0;
    r.roundness = 0.8;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.3;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_nephrite_jade() {
    MineralLook m;
    m.species = "Nephrite Jade";
    m.layout = "solid";
    m.form = "cloud";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.35;
    m.metal = 0;
    m.rough = 0.3;
    m.stria = 0;
    m.veil = 0.4;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.446;
    m.naturalDepth = 1.245;
    m.round = 0.8;
    return m;
}

Recipe makeRecipe_muscovite_mica() {
    Recipe r;
    r.species = "Muscovite Mica";
    r.asset = Asset::Mineral;
    r.pattern = "rosette";
    r.variant = "natural";
    r.matrix = "#d3bfa8";
    r.mineral = "#c9c1a2";
    r.accent = "#efead8";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.356;
    r.depth = 1.347;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.45;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.16;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_muscovite_mica() {
    MineralLook m;
    m.species = "Muscovite Mica";
    m.layout = "rosette";
    m.form = "hexplate";
    m.host = "feldspar";
    m.speckle = "#ece2d2";
    m.zone = "patch";
    m.n = 34;
    m.l0 = 0.03;
    m.l1 = 0.09;
    m.s0 = 0.22;
    m.s1 = 0.5;
    m.clarity = 0.45;
    m.metal = 0;
    m.rough = 0.16;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.356;
    m.naturalDepth = 1.347;
    m.books = 1;
    m.sheen = 0.5;
    return m;
}

Recipe makeRecipe_lepidolite() {
    Recipe r;
    r.species = "Lepidolite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#b27cb3";
    r.accent = "#e6c4dc";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.508;
    r.depth = 1.398;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.3;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.24;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_lepidolite() {
    MineralLook m;
    m.species = "Lepidolite";
    m.layout = "mass";
    m.form = "hexplate";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 150;
    m.l0 = 0.12;
    m.l1 = 0.3;
    m.s0 = 0.1;
    m.s1 = 0.26;
    m.clarity = 0.3;
    m.metal = 0;
    m.rough = 0.24;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.508;
    m.naturalDepth = 1.398;
    m.sheen = 0.45;
    return m;
}

Recipe makeRecipe_stilbite() {
    Recipe r;
    r.species = "Stilbite";
    r.asset = Asset::Mineral;
    r.pattern = "sheaves";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#eec39c";
    r.accent = "#fbeada";
    r.detail = Detail::Balanced;
    r.height = 0.09;
    r.width = 1.812;
    r.depth = 1.617;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.45;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.24;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_stilbite() {
    MineralLook m;
    m.species = "Stilbite";
    m.layout = "sheaves";
    m.form = "blade";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "patch";
    m.n = 7;
    m.l0 = 4;
    m.l1 = 5;
    m.s0 = 0.12;
    m.s1 = 0.2;
    m.clarity = 0.45;
    m.metal = 0;
    m.rough = 0.24;
    m.stria = 0.6;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 1.812;
    m.naturalDepth = 1.617;
    return m;
}

Recipe makeRecipe_natrolite() {
    Recipe r;
    r.species = "Natrolite";
    r.asset = Asset::Mineral;
    r.pattern = "ball";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#efefe9";
    r.accent = "#ffffff";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.598;
    r.depth = 1.592;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.5;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_natrolite() {
    MineralLook m;
    m.species = "Natrolite";
    m.layout = "ball";
    m.form = "needle";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "patch";
    m.n = 620;
    m.l0 = 22;
    m.l1 = 40;
    m.s0 = 0.012;
    m.s1 = 0.022;
    m.clarity = 0.5;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 1.598;
    m.naturalDepth = 1.592;
    m.half = 1;
    return m;
}

Recipe makeRecipe_green_apophyllite() {
    Recipe r;
    r.species = "Green Apophyllite";
    r.asset = Asset::Mineral;
    r.pattern = "cluster";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#93d6b2";
    r.accent = "#e6f6ec";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 2.511;
    r.depth = 2.564;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.85;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_green_apophyllite() {
    MineralLook m;
    m.species = "Green Apophyllite";
    m.layout = "cluster";
    m.form = "apophyllite";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "patch";
    m.n = 34;
    m.l0 = 1.5;
    m.l1 = 2.4;
    m.s0 = 0.1;
    m.s1 = 0.25;
    m.clarity = 0.85;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0.6;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 2.511;
    m.naturalDepth = 2.564;
    return m;
}

Recipe makeRecipe_prehnite() {
    Recipe r;
    r.species = "Prehnite";
    r.asset = Asset::Mineral;
    r.pattern = "balls";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#9fc78f";
    r.accent = "#dcebc4";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 2.242;
    r.depth = 2.191;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.6;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.34;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_prehnite() {
    MineralLook m;
    m.species = "Prehnite";
    m.layout = "balls";
    m.form = "satin";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "patch";
    m.n = 36;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.16;
    m.s1 = 0.42;
    m.clarity = 0.6;
    m.metal = 0;
    m.rough = 0.34;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 2.242;
    m.naturalDepth = 2.191;
    return m;
}

Recipe makeRecipe_dioptase() {
    Recipe r;
    r.species = "Dioptase";
    r.asset = Asset::Mineral;
    r.pattern = "druse";
    r.variant = "natural";
    r.matrix = "#7d5432";
    r.mineral = "#04735c";
    r.accent = "#29b892";
    r.detail = Detail::Balanced;
    r.height = 0.06;
    r.width = 2.461;
    r.depth = 2.466;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.65;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_dioptase() {
    MineralLook m;
    m.species = "Dioptase";
    m.layout = "druse";
    m.form = "dioptase";
    m.host = "limonite";
    m.speckle = "#b98544";
    m.zone = "patch";
    m.n = 170;
    m.l0 = 1.5;
    m.l1 = 2.2;
    m.s0 = 0.06;
    m.s1 = 0.15;
    m.clarity = 0.65;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 2.461;
    m.naturalDepth = 2.466;
    return m;
}

Recipe makeRecipe_autunite() {
    Recipe r;
    r.species = "Autunite";
    r.asset = Asset::Mineral;
    r.pattern = "rosette";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#c3cf2b";
    r.accent = "#e9ee7c";
    r.detail = Detail::Balanced;
    r.height = 0.055;
    r.width = 1.463;
    r.depth = 1.477;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.35;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.26;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_autunite() {
    MineralLook m;
    m.species = "Autunite";
    m.layout = "rosette";
    m.form = "squareplate";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.n = 90;
    m.l0 = 0.03;
    m.l1 = 0.08;
    m.s0 = 0.16;
    m.s1 = 0.36;
    m.clarity = 0.35;
    m.metal = 0;
    m.rough = 0.26;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.463;
    m.naturalDepth = 1.477;
    m.sheen = 0.3;
    return m;
}

Recipe makeRecipe_torbernite() {
    Recipe r;
    r.species = "Torbernite";
    r.asset = Asset::Mineral;
    r.pattern = "rosette";
    r.variant = "natural";
    r.matrix = "#8d877d";
    r.mineral = "#118a45";
    r.accent = "#69d08a";
    r.detail = Detail::Balanced;
    r.height = 0.05;
    r.width = 1.501;
    r.depth = 1.516;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.5;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.2;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_torbernite() {
    MineralLook m;
    m.species = "Torbernite";
    m.layout = "rosette";
    m.form = "squareplate";
    m.host = "grey";
    m.speckle = "#c9c3b6";
    m.zone = "patch";
    m.n = 80;
    m.l0 = 0.05;
    m.l1 = 0.13;
    m.s0 = 0.14;
    m.s1 = 0.34;
    m.clarity = 0.5;
    m.metal = 0;
    m.rough = 0.2;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 1;
    m.naturalWidth = 1.501;
    m.naturalDepth = 1.516;
    return m;
}

Recipe makeRecipe_crocoite() {
    Recipe r;
    r.species = "Crocoite";
    r.asset = Asset::Mineral;
    r.pattern = "jackstraw";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#dd4312";
    r.accent = "#f99a4a";
    r.detail = Detail::Balanced;
    r.height = 0.07;
    r.width = 2.085;
    r.depth = 2.021;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.55;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.16;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_crocoite() {
    MineralLook m;
    m.species = "Crocoite";
    m.layout = "jackstraw";
    m.form = "needle4";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 120;
    m.l0 = 8;
    m.l1 = 16;
    m.s0 = 0.025;
    m.s1 = 0.06;
    m.clarity = 0.55;
    m.metal = 0;
    m.rough = 0.16;
    m.stria = 0.6;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 2.085;
    m.naturalDepth = 2.021;
    return m;
}

Recipe makeRecipe_charoite() {
    Recipe r;
    r.species = "Charoite";
    r.asset = Asset::Mineral;
    r.pattern = "swirl";
    r.variant = "natural";
    r.matrix = "#2f2c2a";
    r.mineral = "#6d3fa0";
    r.accent = "#cdb0e0";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.455;
    r.depth = 1.209;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.2;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.28;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_charoite() {
    MineralLook m;
    m.species = "Charoite";
    m.layout = "solid";
    m.form = "swirl";
    m.host = "black";
    m.speckle = "#5b554d";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.2;
    m.metal = 0;
    m.rough = 0.28;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.4;
    m.scale = 1;
    m.naturalWidth = 1.455;
    m.naturalDepth = 1.209;
    return m;
}

Recipe makeRecipe_native_sulfur() {
    Recipe r;
    r.species = "Native Sulfur";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#b9a88c";
    r.mineral = "#e4cb1c";
    r.accent = "#f7ee84";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.411;
    r.depth = 1.278;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.6;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.2;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_native_sulfur() {
    MineralLook m;
    m.species = "Native Sulfur";
    m.layout = "mass";
    m.form = "sulfur";
    m.host = "clay";
    m.speckle = "#8b7657";
    m.zone = "patch";
    m.n = 70;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.1;
    m.s1 = 0.3;
    m.clarity = 0.6;
    m.metal = 0;
    m.rough = 0.2;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.411;
    m.naturalDepth = 1.278;
    return m;
}

Recipe makeRecipe_diamond_in_kimberlite() {
    Recipe r;
    r.species = "Diamond in Kimberlite";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#4c5352";
    r.mineral = "#dfe6e2";
    r.accent = "#fffdf2";
    r.detail = Detail::Balanced;
    r.height = 0.05;
    r.width = 2.051;
    r.depth = 2.019;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.95;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_diamond_in_kimberlite() {
    MineralLook m;
    m.species = "Diamond in Kimberlite";
    m.layout = "perch";
    m.form = "octahedron";
    m.host = "kimberlite";
    m.speckle = "#8d9384";
    m.zone = "patch";
    m.n = 3;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.12;
    m.s1 = 0.34;
    m.clarity = 0.95;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.8;
    m.scale = 1.2;
    m.naturalWidth = 2.051;
    m.naturalDepth = 2.019;
    m.main = 1;
    m.sunk = 0.42;
    return m;
}

Recipe makeRecipe_pyrite_cubes() {
    Recipe r;
    r.species = "Pyrite Cubes";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#5e5b55";
    r.mineral = "#dcc684";
    r.accent = "#8f7a3e";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.307;
    r.depth = 1.173;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.2;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_pyrite_cubes() {
    MineralLook m;
    m.species = "Pyrite Cubes";
    m.layout = "mass";
    m.form = "cube";
    m.host = "sulphide";
    m.speckle = "#a89a6c";
    m.zone = "none";
    m.n = 44;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.15;
    m.s1 = 0.42;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.2;
    m.stria = 0.3;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 1;
    m.naturalWidth = 1.307;
    m.naturalDepth = 1.173;
    m.align = 0.75;
    return m;
}

Recipe makeRecipe_chalcopyrite() {
    Recipe r;
    r.species = "Chalcopyrite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#d9ae48";
    r.accent = "#7c5b93";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.437;
    r.depth = 1.449;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.26;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_chalcopyrite() {
    MineralLook m;
    m.species = "Chalcopyrite";
    m.layout = "mass";
    m.form = "tetrahedron";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 90;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.12;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.26;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.437;
    m.naturalDepth = 1.449;
    m.tarnish = 0.35;
    return m;
}

Recipe makeRecipe_bornite() {
    Recipe r;
    r.species = "Bornite";
    r.asset = Asset::Mineral;
    r.pattern = "tarnish";
    r.variant = "natural";
    r.matrix = "#5e5b55";
    r.mineral = "#8a4f3c";
    r.accent = "#4a55b0";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.443;
    r.depth = 1.184;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0.95;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.32;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_bornite() {
    MineralLook m;
    m.species = "Bornite";
    m.layout = "solid";
    m.form = "tarnish";
    m.host = "sulphide";
    m.speckle = "#a89a6c";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 0.95;
    m.rough = 0.32;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 1;
    m.naturalWidth = 1.443;
    m.naturalDepth = 1.184;
    m.tarnish = 1;
    return m;
}

Recipe makeRecipe_galena() {
    Recipe r;
    r.species = "Galena";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#8b8274";
    r.mineral = "#8b9099";
    r.accent = "#c3c8cf";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.435;
    r.depth = 1.302;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.24;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_galena() {
    MineralLook m;
    m.species = "Galena";
    m.layout = "mass";
    m.form = "cuboctahedron";
    m.host = "dolostone";
    m.speckle = "#b9ae9a";
    m.zone = "patch";
    m.n = 56;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.13;
    m.s1 = 0.34;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.24;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.4;
    m.scale = 1.5;
    m.naturalWidth = 1.435;
    m.naturalDepth = 1.302;
    m.align = 0.7;
    m.cleave = 1;
    return m;
}

Recipe makeRecipe_sphalerite() {
    Recipe r;
    r.species = "Sphalerite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#8b8274";
    r.mineral = "#33211a";
    r.accent = "#8a4a1f";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.46;
    r.depth = 1.311;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.25;
    r.metal = 0.25;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.17;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_sphalerite() {
    MineralLook m;
    m.species = "Sphalerite";
    m.layout = "mass";
    m.form = "tetrahedron";
    m.host = "dolostone";
    m.speckle = "#b9ae9a";
    m.zone = "patch";
    m.n = 80;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.12;
    m.s1 = 0.3;
    m.clarity = 0.25;
    m.metal = 0.25;
    m.rough = 0.17;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.4;
    m.scale = 1.5;
    m.naturalWidth = 1.46;
    m.naturalDepth = 1.311;
    return m;
}

Recipe makeRecipe_specular_hematite() {
    Recipe r;
    r.species = "Specular Hematite";
    r.asset = Asset::Mineral;
    r.pattern = "rosette";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#3b3f45";
    r.accent = "#70767e";
    r.detail = Detail::Balanced;
    r.height = 0.07;
    r.width = 1.585;
    r.depth = 1.473;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.15;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_specular_hematite() {
    MineralLook m;
    m.species = "Specular Hematite";
    m.layout = "rosette";
    m.form = "hexplate";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 72;
    m.l0 = 0.05;
    m.l1 = 0.14;
    m.s0 = 0.18;
    m.s1 = 0.42;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.15;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.585;
    m.naturalDepth = 1.473;
    return m;
}

Recipe makeRecipe_kidney_hematite() {
    Recipe r;
    r.species = "Kidney Hematite";
    r.asset = Asset::Mineral;
    r.pattern = "kidney";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#57322d";
    r.accent = "#8d5049";
    r.detail = Detail::Balanced;
    r.height = 0.085;
    r.width = 1.263;
    r.depth = 1.238;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0.6;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.3;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_kidney_hematite() {
    MineralLook m;
    m.species = "Kidney Hematite";
    m.layout = "botryoid";
    m.form = "kidney";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 54;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.24;
    m.s1 = 0.5;
    m.clarity = 0;
    m.metal = 0.6;
    m.rough = 0.3;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.263;
    m.naturalDepth = 1.238;
    return m;
}

Recipe makeRecipe_magnetite() {
    Recipe r;
    r.species = "Magnetite";
    r.asset = Asset::Mineral;
    r.pattern = "druse";
    r.variant = "natural";
    r.matrix = "#8d877d";
    r.mineral = "#33343a";
    r.accent = "#5d6068";
    r.detail = Detail::Balanced;
    r.height = 0.07;
    r.width = 2.084;
    r.depth = 1.998;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0.9;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.28;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_magnetite() {
    MineralLook m;
    m.species = "Magnetite";
    m.layout = "druse";
    m.form = "octahedron";
    m.host = "grey";
    m.speckle = "#c9c3b6";
    m.zone = "patch";
    m.n = 50;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.1;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 0.9;
    m.rough = 0.28;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 1;
    m.naturalWidth = 2.084;
    m.naturalDepth = 1.998;
    m.sunk = 0.25;
    return m;
}

Recipe makeRecipe_goethite() {
    Recipe r;
    r.species = "Goethite";
    r.asset = Asset::Mineral;
    r.pattern = "kidney";
    r.variant = "natural";
    r.matrix = "#7d5432";
    r.mineral = "#2c1f19";
    r.accent = "#7b4d24";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.247;
    r.depth = 1.248;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0.35;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.34;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_goethite() {
    MineralLook m;
    m.species = "Goethite";
    m.layout = "botryoid";
    m.form = "kidney";
    m.host = "limonite";
    m.speckle = "#b98544";
    m.zone = "patch";
    m.n = 80;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.18;
    m.s1 = 0.36;
    m.clarity = 0;
    m.metal = 0.35;
    m.rough = 0.34;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.247;
    m.naturalDepth = 1.248;
    m.tarnish = 0.2;
    return m;
}

Recipe makeRecipe_banded_iron_ore() {
    Recipe r;
    r.species = "Banded Iron Ore";
    r.asset = Asset::Mineral;
    r.pattern = "banded";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#5b5f66";
    r.accent = "#96321f";
    r.detail = Detail::Balanced;
    r.height = 0.12;
    r.width = 1.356;
    r.depth = 1.203;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0.7;
    r.roundness = 0.18;
    r.fractures = 0.5;
    r.layers = 0.7;
    r.pores = 0.1;
    r.roughness = 0.36;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_banded_iron_ore() {
    MineralLook m;
    m.species = "Banded Iron Ore";
    m.layout = "solid";
    m.form = "banded";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 0.7;
    m.rough = 0.36;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.356;
    m.naturalDepth = 1.203;
    m.round = 0.18;
    return m;
}

Recipe makeRecipe_malachite() {
    Recipe r;
    r.species = "Malachite";
    r.asset = Asset::Mineral;
    r.pattern = "malachite";
    r.variant = "natural";
    r.matrix = "#7d5432";
    r.mineral = "#0c6b45";
    r.accent = "#58bd8a";
    r.detail = Detail::Balanced;
    r.height = 0.085;
    r.width = 1.284;
    r.depth = 1.247;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.32;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_malachite() {
    MineralLook m;
    m.species = "Malachite";
    m.layout = "botryoid";
    m.form = "malachite";
    m.host = "limonite";
    m.speckle = "#b98544";
    m.zone = "patch";
    m.n = 64;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.22;
    m.s1 = 0.46;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.32;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.284;
    m.naturalDepth = 1.247;
    return m;
}

Recipe makeRecipe_azurite() {
    Recipe r;
    r.species = "Azurite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#7d5432";
    r.mineral = "#15259a";
    r.accent = "#3f66d6";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.519;
    r.depth = 1.374;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.25;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.2;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_azurite() {
    MineralLook m;
    m.species = "Azurite";
    m.layout = "mass";
    m.form = "azurite";
    m.host = "limonite";
    m.speckle = "#b98544";
    m.zone = "patch";
    m.n = 210;
    m.l0 = 1.2;
    m.l1 = 1.8;
    m.s0 = 0.07;
    m.s1 = 0.17;
    m.clarity = 0.25;
    m.metal = 0;
    m.rough = 0.2;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.519;
    m.naturalDepth = 1.374;
    return m;
}

Recipe makeRecipe_cinnabar() {
    Recipe r;
    r.species = "Cinnabar";
    r.asset = Asset::Mineral;
    r.pattern = "cinnabar";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#a3131c";
    r.accent = "#d8d1c4";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.395;
    r.depth = 1.107;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0.12;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.42;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_cinnabar() {
    MineralLook m;
    m.species = "Cinnabar";
    m.layout = "solid";
    m.form = "cinnabar";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 0.12;
    m.rough = 0.42;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.395;
    m.naturalDepth = 1.107;
    return m;
}

Recipe makeRecipe_stibnite() {
    Recipe r;
    r.species = "Stibnite";
    r.asset = Asset::Mineral;
    r.pattern = "cluster";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#6a7480";
    r.accent = "#a4b0bd";
    r.detail = Detail::Balanced;
    r.height = 0.16;
    r.width = 0.999;
    r.depth = 1.008;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.18;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_stibnite() {
    MineralLook m;
    m.species = "Stibnite";
    m.layout = "cluster";
    m.form = "stibnite";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 62;
    m.l0 = 8;
    m.l1 = 15;
    m.s0 = 0.045;
    m.s1 = 0.115;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.18;
    m.stria = 1.2;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 0.999;
    m.naturalDepth = 1.008;
    m.tight = 1;
    return m;
}

Recipe makeRecipe_molybdenite() {
    Recipe r;
    r.species = "Molybdenite";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#7d828c";
    r.accent = "#b7bcc6";
    r.detail = Detail::Balanced;
    r.height = 0.07;
    r.width = 1.814;
    r.depth = 1.797;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.24;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_molybdenite() {
    MineralLook m;
    m.species = "Molybdenite";
    m.layout = "perch";
    m.form = "hexplate";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 16;
    m.l0 = 0.1;
    m.l1 = 0.22;
    m.s0 = 0.09;
    m.s1 = 0.38;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.24;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.814;
    m.naturalDepth = 1.797;
    m.main = 3;
    m.sunk = 0.1;
    m.flat = 1;
    m.books = 1;
    return m;
}

Recipe makeRecipe_cassiterite() {
    Recipe r;
    r.species = "Cassiterite";
    r.asset = Asset::Mineral;
    r.pattern = "mass";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#1f1712";
    r.accent = "#5a3a20";
    r.detail = Detail::Balanced;
    r.height = 0.065;
    r.width = 1.304;
    r.depth = 1.131;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0.25;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.12;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_cassiterite() {
    MineralLook m;
    m.species = "Cassiterite";
    m.layout = "mass";
    m.form = "tetragonal";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 56;
    m.l0 = 1.1;
    m.l1 = 1.7;
    m.s0 = 0.12;
    m.s1 = 0.28;
    m.clarity = 0;
    m.metal = 0.25;
    m.rough = 0.12;
    m.stria = 0.5;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.304;
    m.naturalDepth = 1.131;
    return m;
}

Recipe makeRecipe_rutile() {
    Recipe r;
    r.species = "Rutile";
    r.asset = Asset::Mineral;
    r.pattern = "jackstraw";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#5a1a14";
    r.accent = "#a8412a";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.868;
    r.depth = 1.988;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0.6;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.15;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_rutile() {
    MineralLook m;
    m.species = "Rutile";
    m.layout = "jackstraw";
    m.form = "tetragonal";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 54;
    m.l0 = 4;
    m.l1 = 7;
    m.s0 = 0.06;
    m.s1 = 0.14;
    m.clarity = 0;
    m.metal = 0.6;
    m.rough = 0.15;
    m.stria = 1.3;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.868;
    m.naturalDepth = 1.988;
    return m;
}

Recipe makeRecipe_bauxite() {
    Recipe r;
    r.species = "Bauxite";
    r.asset = Asset::Mineral;
    r.pattern = "pisolite";
    r.variant = "natural";
    r.matrix = "#4b2f22";
    r.mineral = "#a04f30";
    r.accent = "#d9a27c";
    r.detail = Detail::Balanced;
    r.height = 0.1;
    r.width = 1.533;
    r.depth = 1.25;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.9;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_bauxite() {
    MineralLook m;
    m.species = "Bauxite";
    m.layout = "solid";
    m.form = "pisolite";
    m.host = "iron";
    m.speckle = "#8a4f2c";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 0;
    m.rough = 0.9;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.533;
    m.naturalDepth = 1.25;
    return m;
}

Recipe makeRecipe_rhodochrosite() {
    Recipe r;
    r.species = "Rhodochrosite";
    r.asset = Asset::Mineral;
    r.pattern = "perch";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#d2324c";
    r.accent = "#f59a9c";
    r.detail = Detail::Balanced;
    r.height = 0.065;
    r.width = 1.849;
    r.depth = 1.829;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.7;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_rhodochrosite() {
    MineralLook m;
    m.species = "Rhodochrosite";
    m.layout = "perch";
    m.form = "rhomb";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 16;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.12;
    m.s1 = 0.46;
    m.clarity = 0.7;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.849;
    m.naturalDepth = 1.829;
    m.main = 3;
    m.sunk = 0.3;
    return m;
}

Recipe makeRecipe_vanadinite() {
    Recipe r;
    r.species = "Vanadinite";
    r.asset = Asset::Mineral;
    r.pattern = "druse";
    r.variant = "natural";
    r.matrix = "#7d5432";
    r.mineral = "#b82410";
    r.accent = "#ef6a2a";
    r.detail = Detail::Balanced;
    r.height = 0.055;
    r.width = 2.302;
    r.depth = 2.411;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.35;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.2;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_vanadinite() {
    MineralLook m;
    m.species = "Vanadinite";
    m.layout = "druse";
    m.form = "beryl";
    m.host = "limonite";
    m.speckle = "#b98544";
    m.zone = "patch";
    m.n = 105;
    m.l0 = 0.5;
    m.l1 = 0.85;
    m.s0 = 0.07;
    m.s1 = 0.19;
    m.clarity = 0.35;
    m.metal = 0;
    m.rough = 0.2;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 2.302;
    m.naturalDepth = 2.411;
    m.sunk = 0.05;
    m.tumble = 1;
    return m;
}

Recipe makeRecipe_wulfenite() {
    Recipe r;
    r.species = "Wulfenite";
    r.asset = Asset::Mineral;
    r.pattern = "rosette";
    r.variant = "natural";
    r.matrix = "#7d5432";
    r.mineral = "#e2720f";
    r.accent = "#f9b545";
    r.detail = Detail::Balanced;
    r.height = 0.055;
    r.width = 1.356;
    r.depth = 1.356;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.65;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.14;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_wulfenite() {
    MineralLook m;
    m.species = "Wulfenite";
    m.layout = "rosette";
    m.form = "squareplate";
    m.host = "limonite";
    m.speckle = "#b98544";
    m.zone = "edge";
    m.n = 34;
    m.l0 = 0.05;
    m.l1 = 0.12;
    m.s0 = 0.2;
    m.s1 = 0.46;
    m.clarity = 0.65;
    m.metal = 0;
    m.rough = 0.14;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 1.356;
    m.naturalDepth = 1.356;
    return m;
}

Recipe makeRecipe_smithsonite() {
    Recipe r;
    r.species = "Smithsonite";
    r.asset = Asset::Mineral;
    r.pattern = "balls";
    r.variant = "natural";
    r.matrix = "#7d5432";
    r.mineral = "#72bfc0";
    r.accent = "#cdeae4";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 2.227;
    r.depth = 2.151;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.45;
    r.metal = 0;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.36;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_smithsonite() {
    MineralLook m;
    m.species = "Smithsonite";
    m.layout = "balls";
    m.form = "satin";
    m.host = "limonite";
    m.speckle = "#b98544";
    m.zone = "patch";
    m.n = 58;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.14;
    m.s1 = 0.34;
    m.clarity = 0.45;
    m.metal = 0;
    m.rough = 0.36;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.7;
    m.scale = 0.9;
    m.naturalWidth = 2.227;
    m.naturalDepth = 2.151;
    return m;
}

Recipe makeRecipe_gold_nugget() {
    Recipe r;
    r.species = "Gold Nugget";
    r.asset = Asset::Mineral;
    r.pattern = "nugget";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#e8ab2e";
    r.accent = "#f7d673";
    r.detail = Detail::Balanced;
    r.height = 0.032;
    r.width = 1.309;
    r.depth = 1.162;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.3;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_gold_nugget() {
    MineralLook m;
    m.species = "Gold Nugget";
    m.layout = "solid";
    m.form = "nugget";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.3;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.309;
    m.naturalDepth = 1.162;
    return m;
}

Recipe makeRecipe_gold_in_quartz() {
    Recipe r;
    r.species = "Gold in Quartz";
    r.asset = Asset::Mineral;
    r.pattern = "goldvein";
    r.variant = "natural";
    r.matrix = "#c4bfb4";
    r.mineral = "#e9e3d8";
    r.accent = "#e2a52c";
    r.detail = Detail::Balanced;
    r.height = 0.08;
    r.width = 1.478;
    r.depth = 1.207;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0.15;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.36;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_gold_in_quartz() {
    MineralLook m;
    m.species = "Gold in Quartz";
    m.layout = "solid";
    m.form = "goldvein";
    m.host = "quartz";
    m.speckle = "#e4e0d6";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0.15;
    m.metal = 1;
    m.rough = 0.36;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.6;
    m.scale = 0.6;
    m.naturalWidth = 1.478;
    m.naturalDepth = 1.207;
    return m;
}

Recipe makeRecipe_native_copper() {
    Recipe r;
    r.species = "Native Copper";
    r.asset = Asset::Mineral;
    r.pattern = "dendrite";
    r.variant = "natural";
    r.matrix = "#4a4a48";
    r.mineral = "#c4683d";
    r.accent = "#7a4a36";
    r.detail = Detail::Balanced;
    r.height = 0.085;
    r.width = 1.664;
    r.depth = 1.108;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.34;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_native_copper() {
    MineralLook m;
    m.species = "Native Copper";
    m.layout = "dendrite";
    m.form = "dodecahedron";
    m.host = "basalt";
    m.speckle = "#74736b";
    m.zone = "patch";
    m.n = 100;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.07;
    m.s1 = 0.17;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.34;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.35;
    m.scale = 1.2;
    m.naturalWidth = 1.664;
    m.naturalDepth = 1.108;
    return m;
}

Recipe makeRecipe_native_silver() {
    Recipe r;
    r.species = "Native Silver";
    r.asset = Asset::Mineral;
    r.pattern = "dendrite";
    r.variant = "natural";
    r.matrix = "#d9d5cc";
    r.mineral = "#d6d5d1";
    r.accent = "#96928c";
    r.detail = Detail::Balanced;
    r.height = 0.075;
    r.width = 1.444;
    r.depth = 1.055;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.28;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_native_silver() {
    MineralLook m;
    m.species = "Native Silver";
    m.layout = "dendrite";
    m.form = "cuboctahedron";
    m.host = "marble";
    m.speckle = "#bdb8ae";
    m.zone = "patch";
    m.n = 210;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.03;
    m.s1 = 0.07;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.28;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 0.8;
    m.naturalWidth = 1.444;
    m.naturalDepth = 1.055;
    m.fine = 1;
    return m;
}

Recipe makeRecipe_bismuth_crystal() {
    Recipe r;
    r.species = "Bismuth Crystal";
    r.asset = Asset::Mineral;
    r.pattern = "hopper";
    r.variant = "natural";
    r.matrix = "#8d877d";
    r.mineral = "#c0a07c";
    r.accent = "#5f86c4";
    r.detail = Detail::Balanced;
    r.height = 0.06;
    r.width = 1.033;
    r.depth = 1.056;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.16;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_bismuth_crystal() {
    MineralLook m;
    m.species = "Bismuth Crystal";
    m.layout = "hopper";
    m.form = "cube";
    m.host = "grey";
    m.speckle = "#c9c3b6";
    m.zone = "patch";
    m.n = 9;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.28;
    m.s1 = 0.6;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.16;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 1;
    m.naturalWidth = 1.033;
    m.naturalDepth = 1.056;
    m.tarnish = 1;
    return m;
}

Recipe makeRecipe_platinum_nugget() {
    Recipe r;
    r.species = "Platinum Nugget";
    r.asset = Asset::Mineral;
    r.pattern = "nugget";
    r.variant = "natural";
    r.matrix = "#8d877d";
    r.mineral = "#a5a49f";
    r.accent = "#d6d5cf";
    r.detail = Detail::Balanced;
    r.height = 0.024;
    r.width = 1.152;
    r.depth = 1.22;
    r.crystalSize = 1;
    r.crystalCount = 1;
    r.clarity = 0;
    r.metal = 1;
    r.roundness = 0.3;
    r.fractures = 0.5;
    r.layers = 0.2;
    r.pores = 0.1;
    r.roughness = 0.4;
    r.lichen = 0;
    r.grain = 1;
    r.relief = 1;
    r.resolution = 128;
    return r;
}

MineralLook makeLook_platinum_nugget() {
    MineralLook m;
    m.species = "Platinum Nugget";
    m.layout = "solid";
    m.form = "nugget";
    m.host = "grey";
    m.speckle = "#c9c3b6";
    m.zone = "patch";
    m.n = 1;
    m.l0 = 1;
    m.l1 = 1;
    m.s0 = 0.2;
    m.s1 = 0.3;
    m.clarity = 0;
    m.metal = 1;
    m.rough = 0.4;
    m.stria = 0;
    m.veil = 0.2;
    m.speckles = 0.5;
    m.scale = 1;
    m.naturalWidth = 1.152;
    m.naturalDepth = 1.22;
    return m;
}

const Recipe kMineralRecipeTable[] = {
    makeRecipe_clear_quartz_cluster(),
    makeRecipe_amethyst_cluster(),
    makeRecipe_citrine_cluster(),
    makeRecipe_smoky_quartz(),
    makeRecipe_rose_quartz(),
    makeRecipe_milky_quartz(),
    makeRecipe_rutilated_quartz(),
    makeRecipe_herkimer_quartz(),
    makeRecipe_scepter_amethyst(),
    makeRecipe_green_aventurine(),
    makeRecipe_tiger_s_eye(),
    makeRecipe_blue_chalcedony(),
    makeRecipe_carnelian(),
    makeRecipe_brecciated_jasper(),
    makeRecipe_chrysoprase(),
    makeRecipe_boulder_opal(),
    makeRecipe_amethyst_geode(),
    makeRecipe_amethyst_cathedral(),
    makeRecipe_quartz_geode(),
    makeRecipe_citrine_geode(),
    makeRecipe_celestine_geode(),
    makeRecipe_calcite_geode(),
    makeRecipe_smoky_quartz_geode(),
    makeRecipe_agate_geode(),
    makeRecipe_fortification_agate(),
    makeRecipe_thunderegg(),
    makeRecipe_septarian_nodule(),
    makeRecipe_okenite_geode(),
    makeRecipe_purple_fluorite(),
    makeRecipe_green_fluorite(),
    makeRecipe_halite(),
    makeRecipe_dogtooth_calcite(),
    makeRecipe_iceland_spar(),
    makeRecipe_pink_dolomite(),
    makeRecipe_aragonite_star(),
    makeRecipe_golden_barite(),
    makeRecipe_selenite(),
    makeRecipe_desert_rose(),
    makeRecipe_blue_apatite(),
    makeRecipe_aquamarine(),
    makeRecipe_emerald(),
    makeRecipe_watermelon_tourmaline(),
    makeRecipe_black_tourmaline(),
    makeRecipe_almandine_garnet(),
    makeRecipe_spessartine_garnet(),
    makeRecipe_imperial_topaz(),
    makeRecipe_ruby(),
    makeRecipe_blue_sapphire(),
    makeRecipe_red_spinel(),
    makeRecipe_peridot(),
    makeRecipe_blue_kyanite(),
    makeRecipe_staurolite_cross(),
    makeRecipe_epidote(),
    makeRecipe_rhodonite(),
    makeRecipe_labradorite(),
    makeRecipe_amazonite(),
    makeRecipe_lapis_lazuli(),
    makeRecipe_turquoise(),
    makeRecipe_nephrite_jade(),
    makeRecipe_muscovite_mica(),
    makeRecipe_lepidolite(),
    makeRecipe_stilbite(),
    makeRecipe_natrolite(),
    makeRecipe_green_apophyllite(),
    makeRecipe_prehnite(),
    makeRecipe_dioptase(),
    makeRecipe_autunite(),
    makeRecipe_torbernite(),
    makeRecipe_crocoite(),
    makeRecipe_charoite(),
    makeRecipe_native_sulfur(),
    makeRecipe_diamond_in_kimberlite(),
    makeRecipe_pyrite_cubes(),
    makeRecipe_chalcopyrite(),
    makeRecipe_bornite(),
    makeRecipe_galena(),
    makeRecipe_sphalerite(),
    makeRecipe_specular_hematite(),
    makeRecipe_kidney_hematite(),
    makeRecipe_magnetite(),
    makeRecipe_goethite(),
    makeRecipe_banded_iron_ore(),
    makeRecipe_malachite(),
    makeRecipe_azurite(),
    makeRecipe_cinnabar(),
    makeRecipe_stibnite(),
    makeRecipe_molybdenite(),
    makeRecipe_cassiterite(),
    makeRecipe_rutile(),
    makeRecipe_bauxite(),
    makeRecipe_rhodochrosite(),
    makeRecipe_vanadinite(),
    makeRecipe_wulfenite(),
    makeRecipe_smithsonite(),
    makeRecipe_gold_nugget(),
    makeRecipe_gold_in_quartz(),
    makeRecipe_native_copper(),
    makeRecipe_native_silver(),
    makeRecipe_bismuth_crystal(),
    makeRecipe_platinum_nugget(),
};

const MineralLook kMineralLookTable[] = {
    makeLook_clear_quartz_cluster(),
    makeLook_amethyst_cluster(),
    makeLook_citrine_cluster(),
    makeLook_smoky_quartz(),
    makeLook_rose_quartz(),
    makeLook_milky_quartz(),
    makeLook_rutilated_quartz(),
    makeLook_herkimer_quartz(),
    makeLook_scepter_amethyst(),
    makeLook_green_aventurine(),
    makeLook_tiger_s_eye(),
    makeLook_blue_chalcedony(),
    makeLook_carnelian(),
    makeLook_brecciated_jasper(),
    makeLook_chrysoprase(),
    makeLook_boulder_opal(),
    makeLook_amethyst_geode(),
    makeLook_amethyst_cathedral(),
    makeLook_quartz_geode(),
    makeLook_citrine_geode(),
    makeLook_celestine_geode(),
    makeLook_calcite_geode(),
    makeLook_smoky_quartz_geode(),
    makeLook_agate_geode(),
    makeLook_fortification_agate(),
    makeLook_thunderegg(),
    makeLook_septarian_nodule(),
    makeLook_okenite_geode(),
    makeLook_purple_fluorite(),
    makeLook_green_fluorite(),
    makeLook_halite(),
    makeLook_dogtooth_calcite(),
    makeLook_iceland_spar(),
    makeLook_pink_dolomite(),
    makeLook_aragonite_star(),
    makeLook_golden_barite(),
    makeLook_selenite(),
    makeLook_desert_rose(),
    makeLook_blue_apatite(),
    makeLook_aquamarine(),
    makeLook_emerald(),
    makeLook_watermelon_tourmaline(),
    makeLook_black_tourmaline(),
    makeLook_almandine_garnet(),
    makeLook_spessartine_garnet(),
    makeLook_imperial_topaz(),
    makeLook_ruby(),
    makeLook_blue_sapphire(),
    makeLook_red_spinel(),
    makeLook_peridot(),
    makeLook_blue_kyanite(),
    makeLook_staurolite_cross(),
    makeLook_epidote(),
    makeLook_rhodonite(),
    makeLook_labradorite(),
    makeLook_amazonite(),
    makeLook_lapis_lazuli(),
    makeLook_turquoise(),
    makeLook_nephrite_jade(),
    makeLook_muscovite_mica(),
    makeLook_lepidolite(),
    makeLook_stilbite(),
    makeLook_natrolite(),
    makeLook_green_apophyllite(),
    makeLook_prehnite(),
    makeLook_dioptase(),
    makeLook_autunite(),
    makeLook_torbernite(),
    makeLook_crocoite(),
    makeLook_charoite(),
    makeLook_native_sulfur(),
    makeLook_diamond_in_kimberlite(),
    makeLook_pyrite_cubes(),
    makeLook_chalcopyrite(),
    makeLook_bornite(),
    makeLook_galena(),
    makeLook_sphalerite(),
    makeLook_specular_hematite(),
    makeLook_kidney_hematite(),
    makeLook_magnetite(),
    makeLook_goethite(),
    makeLook_banded_iron_ore(),
    makeLook_malachite(),
    makeLook_azurite(),
    makeLook_cinnabar(),
    makeLook_stibnite(),
    makeLook_molybdenite(),
    makeLook_cassiterite(),
    makeLook_rutile(),
    makeLook_bauxite(),
    makeLook_rhodochrosite(),
    makeLook_vanadinite(),
    makeLook_wulfenite(),
    makeLook_smithsonite(),
    makeLook_gold_nugget(),
    makeLook_gold_in_quartz(),
    makeLook_native_copper(),
    makeLook_native_silver(),
    makeLook_bismuth_crystal(),
    makeLook_platinum_nugget(),
};

        }  // namespace

        const Recipe* mineralRecipeFind(std::string_view species) {
            for (const Recipe& recipe : kMineralRecipeTable) {
                if (std::string_view(recipe.species) == species) return &recipe;
            }
            return nullptr;
        }

        std::span<const Recipe> mineralRecipeList() {
            return std::span<const Recipe>(kMineralRecipeTable,
                                           std::size(kMineralRecipeTable));
        }

        const MineralLook* mineralFind(std::string_view species) {
            for (const MineralLook& look : kMineralLookTable) {
                if (std::string_view(look.species) == species) return &look;
            }
            return nullptr;
        }

        std::span<const MineralLook> mineralList() {
            return std::span<const MineralLook>(kMineralLookTable,
                                                std::size(kMineralLookTable));
        }
    }  // namespace proctree
}  // namespace engine
