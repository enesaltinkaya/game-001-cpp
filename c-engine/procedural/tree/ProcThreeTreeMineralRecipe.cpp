// Generated file - do not edit by hand.
//
// Source: ProcThreeTree v2.27.0 (commit 1f01a078431417b9f16c0e23292354a81f133fa9),
// https://github.com/SamG-Coder/ProcThreeTree, MIT license, (c) 2026 SamG-Coder.
// Hand-specimen looks only: `mineralLooks` and the natural proportions from
// sizes.js.  The mineral recipes (rules() output) are rows of the generated
// catalog table in ProcThreeTreeCatalog.cpp.  The dump script lives outside
// the repository (see plans/proctree-port.md section 5, Phase 5).

#include "procedural/tree/ProcThreeTree.h"
#include <iterator>
#include <string_view>

namespace engine {
    namespace proctree {
        namespace {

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
