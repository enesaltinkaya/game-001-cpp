// Generated file - do not edit by hand.
//
// Source: ProcThreeTree v2.27.0 (commit 1f01a078431417b9f16c0e23292354a81f133fa9),
// https://github.com/SamG-Coder/ProcThreeTree, MIT license, (c) 2026 SamG-Coder.
//
// Crown architecture dumped from plants/woodlands.js (woodlandCrowns) and
// plants/broadleaves.js (broadleaf crown lower/upper/fork/tip).
// One record per line: table|name|numbers|strings, k=v pairs separated by ';'.
// Decoded by ProcThreeTreePlantTable.cpp.

#include "procedural/tree/ProcThreeTreeInternal.h"

namespace engine::proctree::detail {

    const char* const kCrownTableChunks[] = {
        R"CAT(crown|Babul|stem=0.8;widths0=0.61;widths1=0.96;widths2=1;widths3=0.82;widths4=0.17;arch=0.11;forkLift=0.84;spire=0|
crown|Ber Tree|stem=0.66;widths0=0.94;widths1=1;widths2=0.95;widths3=0.64;widths4=0.24;arch=0.22;forkLift=0.69;spire=0|
crown|Hingot|stem=0.76;widths0=0.89;widths1=1;widths2=0.85;widths3=0.61;widths4=0.26;arch=0.12;forkLift=0.74;spire=0|
crown|Grey Mangrove|stem=0.64;widths0=0.91;widths1=1;widths2=0.87;widths3=0.61;widths4=0.18;arch=0.081;forkLift=0.87;spire=0|
crown|Andean Oak|stem=0.81;widths0=0.89;widths1=1;widths2=0.95;widths3=0.82;widths4=0.21;arch=0.069;forkLift=1.08;spire=0|
crown|Polylepis|stem=0.68;widths0=0.9;widths1=0.92;widths2=0.82;widths3=0.7;widths4=0.31;arch=0.027;forkLift=0.9;spire=0|
crown|Pacific Silver Fir|stem=1;widths0=0.98;widths1=0.95;widths2=0.72;widths3=0.435;widths4=0.042;arch=-0.15;forkLift=1.17;spire=1;tiers=14|
crown|Pacific Dogwood|stem=0.76;widths0=0.84;widths1=1;widths2=0.92;widths3=0.76;widths4=0.31;arch=0.095;forkLift=0.87;spire=0|
crown|California Buckeye|stem=0.61;widths0=1;widths1=0.986;widths2=0.92;widths3=0.71;widths4=0.32;arch=0.165;forkLift=0.795;spire=0|
crown|Eastern Redcedar|stem=0.99;widths0=0.86;widths1=1;widths2=0.814;widths3=0.484;widths4=0.106;arch=-0.084;forkLift=1.16;spire=1|
crown|Atlantic White Cedar|stem=1;widths0=0.81;widths1=1;widths2=0.77;widths3=0.472;widths4=0.12;arch=-0.142;forkLift=1.02;spire=1;tiers=11|
crown|Velvet Mesquite|stem=0.547;widths0=0.87;widths1=1;widths2=0.949;widths3=0.77;widths4=0.42;arch=0.197;forkLift=0.573;spire=0|
crown|Gumbo Limbo|stem=0.669;widths0=0.889;widths1=1;widths2=0.884;widths3=0.724;widths4=0.326;arch=0.156;forkLift=0.74;spire=0|
crown|Alaska Yellow Cedar|stem=1;widths0=0.969;widths1=0.86;widths2=0.661;widths3=0.417;widths4=0.048;arch=-0.31;forkLift=0.674;spire=1;tiers=12|
crown|Coastal Sandalwood|stem=0.54;widths0=0.936;widths1=1;widths2=0.972;widths3=0.847;widths4=0.483;arch=0.135;forkLift=0.659;spire=0|
crown|American Mountain Ash|stem=0.725;widths0=0.756;widths1=0.98;widths2=0.984;widths3=0.816;widths4=0.342;arch=0.138;forkLift=1.03;spire=0|
crown|Sacred Fir|stem=1;widths0=0.964;widths1=1;widths2=0.715;widths3=0.35;widths4=0.067;arch=-0.174;forkLift=1.188;spire=1;tiers=13|
crown|Mexican Blue Pine|stem=0.753;widths0=0.93;widths1=0.99;widths2=0.885;widths3=0.704;widths4=0.235;arch=0.086;forkLift=0.96;spire=1|
crown|Mexican White Oak|stem=0.665;widths0=0.97;widths1=1;widths2=0.973;widths3=0.788;widths4=0.386;arch=0.201;forkLift=0.824;spire=0|
crown|Yellow Tingle|stem=0.806;widths0=0.618;widths1=0.96;widths2=0.918;widths3=0.742;widths4=0.194;arch=0.116;forkLift=0.91;spire=0|
crown|Sheoak|stem=0.88;widths0=0.71;widths1=0.978;widths2=0.967;widths3=0.738;widths4=0.31;arch=0.06;forkLift=0.8;spire=0;dome=0.9;curtain=0.3|
crown|Firewood Banksia|stem=0.689;widths0=0.787;widths1=1;widths2=0.782;widths3=0.65;widths4=0.358;arch=0.137;forkLift=0.927;spire=0|
crown|Blackwood|stem=0.871;widths0=0.685;widths1=0.93;widths2=0.99;widths3=0.731;widths4=0.317;arch=0.071;forkLift=1.164;spire=0|
crown|Japanese Hemlock|stem=0.995;widths0=0.91;widths1=1;widths2=0.875;widths3=0.528;widths4=0.129;arch=-0.114;forkLift=1.092;spire=1;tiers=11|
crown|Japanese Fir|stem=1;widths0=0.952;widths1=1;widths2=0.736;widths3=0.42;widths4=0.082;arch=-0.109;forkLift=1.115;spire=1;tiers=13|
crown|Japanese Cherry|stem=0.714;widths0=0.66;widths1=0.953;widths2=1;widths3=0.816;widths4=0.313;arch=0.143;forkLift=0.931;spire=0|
crown|Chinese Fringetree|stem=0.718;widths0=0.866;widths1=0.97;widths2=0.916;widths3=0.842;widths4=0.41;arch=0.156;forkLift=1.167;spire=0|
crown|Chinese Wingnut|stem=0.79;widths0=0.711;widths1=0.974;widths2=1;widths3=0.863;widths4=0.233;arch=0.129;forkLift=1.02;spire=0|
crown|Chinese Quince|stem=0.698;widths0=0.863;widths1=0.97;widths2=0.897;widths3=0.755;widths4=0.25;arch=0.116;forkLift=1.152;spire=0|
crown|Andean Alder|stem=0.892;widths0=0.646;widths1=0.96;widths2=1;widths3=0.742;widths4=0.201;arch=0.068;forkLift=1.133;spire=0|
crown|Andean Walnut|stem=0.746;widths0=0.783;widths1=0.994;widths2=0.937;widths3=0.736;widths4=0.361;arch=0.159;forkLift=1.04;spire=0|
crown|Trumpet Tree|stem=0.751;widths0=0.817;widths1=0.966;widths2=0.935;widths3=0.887;widths4=0.438;arch=0.039;forkLift=0.831;spire=0|
crown|Pink Trumpet Tree|stem=0.73;widths0=0.847;widths1=0.978;widths2=0.917;widths3=0.688;widths4=0.406;arch=0.095;forkLift=1.02;spire=0|
crown|Flame of the Forest|stem=0.68;widths0=0.818;widths1=0.946;widths2=0.953;widths3=0.726;widths4=0.388;arch=0.119;forkLift=1.093;spire=0|
crown|Indian Gooseberry|stem=0.723;widths0=0.746;widths1=0.981;widths2=0.939;widths3=0.714;widths4=0.353;arch=0.139;forkLift=0.968;spire=0|
crown|Arjun Tree|stem=0.753;widths0=0.723;widths1=1;widths2=0.942;widths3=0.831;widths4=0.38;arch=0.137;forkLift=1.093;spire=0|
crown|Silver Tree|stem=0.841;widths0=0.75;widths1=0.946;widths2=0.894;widths3=0.724;widths4=0.29;arch=0.077;forkLift=1.194;spire=0|
crown|Tree Wisteria|stem=0.717;widths0=0.79;widths1=1;widths2=0.938;widths3=0.81;widths4=0.327;arch=0.123;forkLift=0.967;spire=0|
crown|White Stinkwood|stem=0.798;widths0=0.754;widths1=0.973;widths2=0.981;widths3=0.749;widths4=0.277;arch=0.134;forkLift=1.057;spire=0|
crown|Bay Willow|stem=0.74;widths0=0.747;widths1=0.963;widths2=0.994;widths3=0.726;widths4=0.357;arch=0.145;forkLift=1.153;spire=0|
crown|Red Angelim|stem=0.92;widths0=0.82;widths1=1;widths2=0.963;widths3=0.78;widths4=0.51;arch=0.068;forkLift=0.69;spire=0;buttress=1|
crown|Tonka Bean Tree|stem=0.86;widths0=0.847;widths1=1;widths2=0.9;widths3=0.815;widths4=0.441;arch=0.065;forkLift=0.82;spire=0;buttress=1|
crown|West Indian Locust|stem=0.805;widths0=0.915;widths1=1;widths2=0.954;widths3=0.741;widths4=0.434;arch=0.104;forkLift=0.742;spire=0|
crown|Crabwood|stem=0.89;widths0=0.692;widths1=0.924;widths2=1;widths3=0.739;widths4=0.388;arch=0.032;forkLift=0.893;spire=0;buttress=1|
crown|Bigleaf Mahogany|stem=0.914;widths0=0.841;widths1=0.987;widths2=1;widths3=0.863;widths4=0.427;arch=0.074;forkLift=0.746;spire=0;buttress=1|
crown|Spanish Cedar|stem=0.945;widths0=0.71;widths1=0.955;widths2=1;widths3=0.68;widths4=0.296;arch=0.024;forkLift=0.956;spire=0|
crown|Cannonball Tree|stem=0.917;widths0=0.694;widths1=0.925;widths2=1;widths3=0.81;widths4=0.318;arch=0.038;forkLift=0.861;spire=0|
crown|Hanging Pod Tree|stem=0.849;widths0=1;widths1=0.99;widths2=0.887;widths3=0.711;widths4=0.47;arch=0.092;forkLift=0.569;spire=0;buttress=1|
crown|Virola surinamensis|stem=0.973;widths0=0.951;widths1=1;widths2=0.922;widths3=0.69;widths4=0.32;arch=0.022;forkLift=0.793;spire=0;buttress=1|
crown|Guiana Chestnut|stem=0.799;widths0=0.748;widths1=0.979;widths2=1;widths3=0.835;widths4=0.367;arch=0.039;forkLift=0.928;spire=0|
crown|Sandbox Tree|stem=0.867;widths0=0.91;widths1=1;widths2=0.988;widths3=0.843;widths4=0.456;arch=0.071;forkLift=0.781;spire=0;buttress=1|
crown|Lemonwood|stem=0.906;widths0=0.747;widths1=0.915;widths2=1;widths3=0.86;widths4=0.419;arch=0.039;forkLift=0.85;spire=0|
crown|Pseudobombax munguba|stem=0.847;widths0=0.716;widths1=1;widths2=0.937;widths3=0.761;widths4=0.381;arch=0.058;forkLift=0.887;spire=0|
crown|Cupuaçu|stem=0.867;widths0=0.891;widths1=1;widths2=0.961;widths3=0.73;widths4=0.312;arch=0.023;forkLift=0.918;spire=0|
crown|Ice Cream Bean|stem=0.811;widths0=0.932;widths1=1;widths2=0.934;widths3=0.712;widths4=0.43;arch=0.087;forkLift=0.712;spire=0|
crown|Brazilwood|stem=0.861;widths0=0.847;widths1=1;widths2=0.932;widths3=0.712;widths4=0.391;arch=0.074;forkLift=0.773;spire=0|
crown|Cariniana legalis|stem=0.965;widths0=0.808;widths1=1;widths2=0.857;widths3=0.651;widths4=0.337;arch=0.052;forkLift=0.854;spire=0;buttress=0.3|
crown|Brazilian Peroba|stem=0.925;widths0=0.718;widths1=0.959;widths2=1;widths3=0.757;widths4=0.234;arch=0.021;forkLift=0.836;spire=0|
crown|Imbuia|stem=0.873;widths0=0.727;widths1=1;widths2=0.93;widths3=0.819;widths4=0.38;arch=-0.02;forkLift=0.997;spire=0|
crown|Silver Cecropia|stem=0.852;widths0=0.832;widths1=1;widths2=0.97;widths3=0.684;widths4=0.233;arch=-0.092;forkLift=1.07;spire=0;parasol=5|
crown|Brazilian Pepper Tree|stem=0.754;widths0=0.952;widths1=1;widths2=0.966;widths3=0.824;widths4=0.482;arch=0.082;forkLift=0.693;spire=0|
crown|Rio Grande Cherry|stem=0.825;widths0=0.812;widths1=0.958;widths2=1;widths3=0.728;widths4=0.416;arch=0.044;forkLift=0.874;spire=0|
crown|Purple Glory Tree|stem=0.795;widths0=0.847;widths1=1;widths2=0.956;widths3=0.886;widths4=0.531;arch=0.063;forkLift=0.819;spire=0|
crown|Pleroma mutabile|stem=0.897;widths0=0.783;widths1=0.924;widths2=1;widths3=0.835;widths4=0.298;arch=0.041;forkLift=0.963;spire=0|
crown|Brazilian Coral Tree|stem=0.813;widths0=0.813;widths1=1;widths2=0.95;widths3=0.768;widths4=0.391;arch=-0.043;forkLift=0.985;spire=0|
crown|Pequi|stem=0.739;widths0=0.91;widths1=1;widths2=0.94;widths3=0.784;widths4=0.449;arch=0.076;forkLift=0.784;spire=0|
crown|Kielmeyera coriacea|stem=0.817;widths0=0.811;widths1=1;widths2=0.913;widths3=0.753;widths4=0.316;arch=-0.01;forkLift=0.977;spire=0|
crown|Sandpaper Tree|stem=0.765;widths0=0.799;widths1=0.946;widths2=1;widths3=0.877;widths4=0.474;arch=0.051;forkLift=0.823;spire=0|
crown|Annona crassiflora|stem=0.793;widths0=0.869;widths1=1;widths2=0.96;widths3=0.776;widths4=0.32;arch=0.081;forkLift=0.76;spire=0|
crown|Hancornia speciosa|stem=0.81;widths0=0.746;widths1=0.96;widths2=1;widths3=0.742;widths4=0.469;arch=0.072;forkLift=0.843;spire=0|
crown|Stryphnodendron adstringens|stem=0.774;widths0=0.92;widths1=1;widths2=0.97;widths3=0.813;widths4=0.384;arch=0.012;forkLift=0.851;spire=0|
crown|Bowdichia virgilioides|stem=0.873;widths0=0.767;widths1=0.911;widths2=1;widths3=0.742;widths4=0.362;arch=0.047;forkLift=0.916;spire=0|
crown|Baru Tree|stem=0.837;widths0=0.923;widths1=1;widths2=0.97;widths3=0.827;widths4=0.463;arch=0.083;forkLift=0.76;spire=0|
crown|Nance|stem=0.753;widths0=0.943;widths1=1;widths2=0.965;widths3=0.847;widths4=0.514;arch=0.046;forkLift=0.816;spire=0|
crown|Erythroxylum suberosum|stem=0.802;widths0=0.712;widths1=1;widths2=0.908;widths3=0.662;widths4=0.352;arch=-0.045;forkLift=0.983;spire=0|
crown|Qualea parviflora|stem=0.861;widths0=0.761;widths1=0.963;widths2=1;widths3=0.814;widths4=0.403;arch=0.02;forkLift=0.862;spire=0|
crown|Magonia pubescens|stem=0.838;widths0=0.719;widths1=0.942;widths2=1;widths3=0.751;widths4=0.363;arch=0.054;forkLift=0.886;spire=0|
crown|Hymenaea stigonocarpa|stem=0.752;widths0=0.935;widths1=1;widths2=0.977;widths3=0.769;widths4=0.487;arch=0.067;forkLift=0.704;spire=0|
crown|Umbu Tree|stem=0.634;widths0=1;widths1=0.979;widths2=0.965;widths3=0.785;widths4=0.473;arch=0.087;forkLift=0.672;spire=0|
crown|Myracrodruon urundeuva|stem=0.914;widths0=0.711;widths1=0.95;widths2=1;widths3=0.712;widths4=0.267;arch=0.026;forkLift=0.951;spire=0|
crown|Schinopsis brasiliensis|stem=0.852;widths0=0.779;widths1=0.92;widths2=1;widths3=0.83;widths4=0.378;arch=0.04;forkLift=0.896;spire=0|
crown|Amburana cearensis|stem=0.916;widths0=0.834;widths1=1;widths2=0.967;widths3=0.722;widths4=0.393;arch=0.052;forkLift=0.793;spire=0|
crown|Commiphora leptophloeos|stem=0.768;widths0=0.824;widths1=1;widths2=0.872;widths3=0.723;widths4=0.34;arch=-0.028;forkLift=0.943;spire=0|
crown|Cenostigma pyramidale|stem=0.846;widths0=0.709;widths1=0.939;widths2=1;widths3=0.787;widths4=0.377;arch=-0.052;forkLift=0.975;spire=0|
crown|Leopard Tree|stem=0.828;widths0=0.863;widths1=0.975;widths2=1;widths3=0.865;widths4=0.462;arch=0.084;forkLift=0.771;spire=0|
crown|Erythrina velutina|stem=0.801;widths0=0.864;widths1=1;widths2=0.967;widths3=0.696;widths4=0.427;arch=0.022;forkLift=0.926;spire=0|
crown|Pink Lapacho|stem=0.842;widths0=0.823;widths1=0.957;widths2=1;widths3=0.849;widths4=0.373;arch=0.065;forkLift=0.846;spire=0|
crown|Vochysia divergens|stem=0.84;widths0=0.947;widths1=1;widths2=0.934;widths3=0.786;widths4=0.431;arch=0.082;forkLift=0.737;spire=0|
crown|Silver Trumpet Tree|stem=0.843;widths0=0.808;widths1=0.946;widths2=1;widths3=0.84;widths4=0.432;arch=0.046;forkLift=0.887;spire=0|
crown|Genip Tree|stem=0.869;widths0=0.748;widths1=0.932;widths2=1;widths3=0.75;widths4=0.328;arch=0.036;forkLift=0.937;spire=0|
crown|Pacara Earpod Tree|stem=0.736;widths0=0.963;widths1=1;widths2=0.928;widths3=0.786;widths4=0.483;arch=0.096;forkLift=0.64;spire=0;buttress=0.3|
crown|Pseudobombax longiflorum|stem=0.876;widths0=0.643;widths1=0.86;widths2=1;widths3=0.754;widths4=0.319;arch=-0.021;forkLift=1.034;spire=0|
crown|Cockspur Coral Tree|stem=0.714;widths0=0.937;widths1=1;widths2=0.93;widths3=0.786;widths4=0.422;arch=0.117;forkLift=0.738;spire=0|
crown|Peruvian Pepper Tree|stem=0.771;widths0=0.936;widths1=1;widths2=0.919;widths3=0.782;widths4=0.491;arch=0.132;forkLift=0.621;spire=0;curtain=0.75|
crown|Ombu|stem=0.724;widths0=0.846;widths1=0.978;widths2=1;widths3=0.876;widths4=0.535;arch=0.077;forkLift=0.812;spire=0|
crown|Vachellia caven|stem=0.665;widths0=0.961;widths1=1;widths2=0.88;widths3=0.72;widths4=0.443;arch=0.073;forkLift=0.677;spire=0|
crown|Parapiptadenia rigida|stem=0.903;widths0=0.752;widths1=0.98;widths2=1;widths3=0.756;widths4=0.369;arch=0.043;forkLift=0.92;spire=0|
crown|Fony Baobab|stem=0.798;widths0=0.941;widths1=1;widths2=0.861;widths3=0.547;widths4=0.263;arch=0.034;forkLift=0.817;spire=0;bole=1;bole0=1.07;bole1=1.29;bole2=1.25;bole3=1.08;bole4=0.49|
crown|Madagascar Baobab|stem=0.714;widths0=0.894;widths1=1;widths2=0.98;widths3=0.794;widths4=0.417;arch=0.113;forkLift=0.903;spire=0;bole=1;bole0=1.65;bole1=1.42;bole2=1.36;bole3=1.17;bole4=0.61|
crown|Perrier’s Baobab|stem=0.849;widths0=0.84;widths1=0.956;widths2=1;widths3=0.698;widths4=0.311;arch=-0.069;forkLift=1.126;spire=0;bole=1;bole0=1.43;bole1=1.14;bole2=0.99;bole3=0.77;bole4=0.29|
crown|Suarez Baobab|stem=0.847;widths0=1;widths1=0.99;widths2=0.883;widths3=0.718;widths4=0.511;arch=0.099;forkLift=0.431;spire=0;bole=1;bole0=1.2;bole1=1.07;bole2=1;bole3=0.91;bole4=0.85|
crown|Za Baobab|stem=0.844;widths0=0.913;widths1=1;widths2=0.843;widths3=0.721;widths4=0.338;arch=-0.037;forkLift=0.784;spire=0;bole=1;bole0=1.44;bole1=1.19;bole2=1.01;bole3=0.77;bole4=0.58|
crown|Madagascar Bottle Tree|stem=0.809;widths0=0.723;widths1=0.977;widths2=1;widths3=0.709;widths4=0.236;arch=-0.072;forkLift=1.034;spire=0;bole=1;bole0=1.54;bole1=1.65;bole2=1.35;bole3=0.85;bole4=0.21|
crown|Hildebrandt’s Moringa|stem=0.856;widths0=0.628;widths1=0.816;widths2=1;widths3=0.811;widths4=0.417;arch=-0.033;forkLift=1.03;spire=0;bole=1;bole0=1.21;bole1=1.15;bole2=0.92;bole3=0.6;bole4=0.27|
crown|Decary’s Delonix|stem=0.766;widths0=0.934;widths1=1;widths2=0.855;widths3=0.753;widths4=0.492;arch=0.118;forkLift=0.649;spire=0;bole=1;bole0=1.63;bole1=1.44;bole2=1.18;bole3=0.85;bole4=0.48|
crown|Yellow Delonix|stem=0.756;widths0=0.913;widths1=1;widths2=0.922;widths3=0.591;widths4=0.341;arch=0.023;forkLift=0.82;spire=0|
crown|Colville’s Glory|stem=0.838;widths0=0.871;widths1=1;widths2=0.964;widths3=0.725;widths4=0.251;arch=0.092;forkLift=0.631;spire=0|
crown|Madagascar Elephant Tree|stem=0.75;widths0=0.729;widths1=0.991;widths2=1;widths3=0.778;widths4=0.351;arch=0.057;forkLift=0.874;spire=0|
crown|Operculicarya pachypus|stem=0.656;widths0=0.942;widths1=1;widths2=0.778;widths3=0.685;widths4=0.353;arch=-0.035;forkLift=0.9;spire=0;bole=1;bole0=1.9;bole1=1.54;bole2=1.23;bole3=0.58;bole4=0.14|
crown|Beach Calophyllum|stem=0.778;widths0=0.87;widths1=1;widths2=0.927;widths3=0.804;widths4=0.447;arch=0.122;forkLift=0.69;spire=0|
crown|Madagascar Almond|stem=0.967;widths0=0.973;widths1=1;widths2=0.854;widths3=0.642;widths4=0.348;arch=0.057;forkLift=0.264;spire=0;tiers=5|
crown|Strawberry Snowball Tree|stem=0.859;widths0=0.837;widths1=1;widths2=0.889;widths3=0.639;widths4=0.295;arch=0.104;forkLift=0.828;spire=0|
crown|Baron’s Rosewood|stem=0.864;widths0=0.842;widths1=1;widths2=0.951;widths3=0.756;widths4=0.343;arch=0.035;forkLift=0.905;spire=0|
crown|Giant Yellow Fig|stem=0.767;widths0=0.96;widths1=1;widths2=0.962;widths3=0.827;widths4=0.49;arch=0.165;forkLift=0.583;spire=0;buttress=1|
crown|Uapaca bojeri|stem=0.796;widths0=0.822;widths1=0.983;widths2=1;widths3=0.859;widths4=0.34;arch=0.093;forkLift=0.816;spire=0|
crown|Fish Poison Tree|stem=0.781;widths0=0.911;widths1=1;widths2=0.941;widths3=0.767;widths4=0.481;arch=0.137;forkLift=0.64;spire=0;parasol=8|
crown|Balsa|stem=0.934;widths0=0.822;widths1=1;widths2=0.812;widths3=0.672;widths4=0.326;arch=0.081;forkLift=0.64;spire=0|
crown|South American Cedar|stem=0.905;widths0=0.675;widths1=0.976;widths2=1;widths3=0.806;widths4=0.334;arch=0.092;forkLift=0.821;spire=0;buttress=1|
crown|Cecropia sciadophylla|stem=0.959;widths0=0.803;widths1=1;widths2=0.843;widths3=0.541;widths4=0.232;arch=0.059;forkLift=0.681;spire=0;parasol=5|
crown|Mountain Immortelle|stem=0.828;widths0=0.733;widths1=1;widths2=0.938;widths3=0.728;widths4=0.341;arch=0.05;forkLift=0.816;spire=0|
crown|Ant Tree|stem=0.946;widths0=0.58;widths1=0.86;widths2=1;widths3=0.852;widths4=0.302;arch=0.041;forkLift=0.967;spire=0|
crown|Wild Fig|stem=0.841;widths0=0.932;widths1=1;widths2=0.86;widths3=0.65;widths4=0.294;arch=0.087;forkLift=0.855;spire=0;buttress=1|
crown|Dipteryx micrantha|stem=0.929;widths0=0.737;widths1=0.912;widths2=1;widths3=0.873;widths4=0.452;arch=0.11;forkLift=0.704;spire=0;buttress=1|
crown|Swamp Immortelle|stem=0.779;widths0=0.765;widths1=0.958;widths2=1;widths3=0.688;widths4=0.219;arch=0.092;forkLift=0.734;spire=0|
crown|Jacaranda copaia|stem=0.898;widths0=0.691;widths1=0.951;widths2=1;widths3=0.782;widths4=0.372;arch=0.095;forkLift=0.684;spire=0|
crown|Yellow Mombin|stem=0.796;widths0=0.908;widths1=1;widths2=0.753;widths3=0.579;widths4=0.29;arch=0.115;forkLift=0.632;spire=0|
crown|Amazon Grape|stem=0.95;widths0=0.678;widths1=0.936;widths2=1;widths3=0.647;widths4=0.311;arch=0.053;forkLift=0.789;spire=0|
crown|Balsam of Peru|stem=0.883;widths0=0.614;widths1=0.952;widths2=1;widths3=0.829;widths4=0.39;arch=0.05;forkLift=0.907;spire=0|
crown|South American Sapote|stem=0.861;widths0=0.775;widths1=0.968;widths2=1;widths3=0.707;widths4=0.38;arch=0.067;forkLift=0.75;spire=0|
crown|Quinine Tree|stem=0.704;widths0=1;widths1=1;widths2=0.938;widths3=0.702;widths4=0.255;arch=0.065;forkLift=0.824;spire=0|
crown|Red Cinchona|stem=0.883;widths0=0.669;widths1=0.921;widths2=1;widths3=0.881;widths4=0.372;arch=0.088;forkLift=0.932;spire=0|
crown|Andean Cedar|stem=0.922;widths0=0.803;widths1=0.915;widths2=1;widths3=0.698;widths4=0.349;arch=0.108;forkLift=0.73;spire=0;buttress=1|
crown|Andean Podocarp|stem=0.939;widths0=0.861;widths1=1;widths2=0.796;widths3=0.553;widths4=0.184;arch=0.045;forkLift=0.887;spire=0|
crown|Andean Coral Tree|stem=0.758;widths0=0.821;widths1=1;widths2=0.893;widths3=0.681;widths4=0.303;arch=0.092;forkLift=0.711;spire=0|
crown|Andesanthus lepidotus|stem=0.857;widths0=0.844;widths1=1;widths2=0.976;widths3=0.677;widths4=0.334;arch=0.057;forkLift=0.887;spire=0|
crown|Polylepis reticulata|stem=0.659;widths0=0.845;widths1=1;widths2=0.83;widths3=0.759;widths4=0.269;arch=0.038;forkLift=0.836;spire=0|
crown|Polylepis incana|stem=0.722;widths0=0.815;widths1=0.943;widths2=1;widths3=0.684;widths4=0.266;arch=0.083;forkLift=0.905;spire=0|
crown|Polylepis pauta|stem=0.745;widths0=0.784;widths1=1;widths2=0.895;widths3=0.754;widths4=0.33;arch=0.061;forkLift=0.769;spire=0|
crown|Ceiba trischistandra|stem=0.808;widths0=0.995;widths1=1;widths2=0.892;widths3=0.61;widths4=0.277;arch=0.112;forkLift=0.853;spire=0;bole=1;bole0=1.12;bole1=1.25;bole2=1.03;bole3=0.663;bole4=0.216|
crown|Ceiba insignis|stem=0.829;widths0=0.832;widths1=1;widths2=0.933;widths3=0.705;widths4=0.292;arch=0.079;forkLift=0.786;spire=0;bole=1;bole0=1.063;bole1=1.542;bole2=1.344;bole3=0.666;bole4=0.249|
crown|Handroanthus chrysanthus|stem=0.805;widths0=0.815;widths1=1;widths2=0.979;widths3=0.723;widths4=0.294;arch=0.11;forkLift=0.772;spire=0|
crown|Palo Santo|stem=0.793;widths0=0.774;widths1=0.995;widths2=0.894;widths3=0.68;widths4=0.305;arch=0.055;forkLift=0.784;spire=0|
crown|Vachellia macracantha|stem=0.686;widths0=0.898;widths1=1;widths2=0.817;widths3=0.468;widths4=0.211;arch=0.078;forkLift=0.649;spire=0|
crown|Buttercup Tree|stem=0.818;widths0=0.758;widths1=1;widths2=0.861;widths3=0.669;widths4=0.183;arch=0.066;forkLift=0.842;spire=0|
crown|Loxopterygium huasango|stem=0.79;widths0=0.834;widths1=0.976;widths2=1;widths3=0.689;widths4=0.249;arch=0.089;forkLift=0.762;spire=0|
crown|Cavanillesia platanifolia|stem=0.919;widths0=0.973;widths1=1;widths2=0.89;widths3=0.678;widths4=0.198;arch=0.043;forkLift=0.58;spire=0;bole=1;bole0=1.154;bole1=1.087;bole2=0.984;bole3=0.784;bole4=0.271|
crown|Golden Wonder Tree|stem=0.768;widths0=0.868;widths1=1;widths2=0.978;widths3=0.668;widths4=0.275;arch=0.095;forkLift=0.717;spire=0|
crown|Black Mangrove|stem=0.687;widths0=0.949;widths1=1;widths2=0.865;widths3=0.579;widths4=0.262;arch=0.102;forkLift=0.661;spire=0|
crown|White Mangrove|stem=0.758;widths0=0.844;widths1=1;widths2=0.951;widths3=0.633;widths4=0.259;arch=0.065;forkLift=0.823;spire=0|
crown|Rhizophora racemosa|stem=0.837;widths0=0.922;widths1=1;widths2=0.842;widths3=0.579;widths4=0.311;arch=0.092;forkLift=0.777;spire=0|
crown|Buttonwood|stem=0.69;widths0=0.976;widths1=1;widths2=0.83;widths3=0.629;widths4=0.215;arch=0.116;forkLift=0.631;spire=0|
crown|Sea Hibiscus|stem=0.628;widths0=0.896;widths1=1;widths2=0.89;widths3=0.611;widths4=0.232;arch=0.047;forkLift=0.632;spire=0|
crown|Galápagos Tree Daisy|stem=0.839;widths0=0.731;widths1=0.963;widths2=1;widths3=0.803;widths4=0.384;arch=0.11;forkLift=0.763;spire=0|
crown|Coigüe|stem=0.989;widths0=0.816;widths1=1;widths2=0.956;widths3=0.642;widths4=0.168;arch=0.047;forkLift=0.926;spire=0;lowerDrop=0.32|
crown|Ulmo|stem=0.971;widths0=0.81;widths1=1;widths2=0.957;widths3=0.721;widths4=0.2;arch=0.031;forkLift=0.767;spire=0|
crown|Tepa|stem=0.947;widths0=0.864;widths1=0.97;widths2=0.998;widths3=0.789;widths4=0.244;arch=0.056;forkLift=0.7;spire=0;lowerDrop=1.079|
crown|Fuji Cherry|stem=0.748;widths0=0.91;widths1=1;widths2=0.961;widths3=0.749;widths4=0.277;arch=0.108;forkLift=0.773;spire=0|
crown|Longstalk Holly|stem=0.961;widths0=1;widths1=0.94;widths2=0.78;widths3=0.532;widths4=0.132;arch=0.069;forkLift=0.74;spire=0;lowerDrop=0.318|
crown|Mulberry 'Illinois Everbearing'|stem=0.68;widths0=0.92;widths1=1;widths2=0.97;widths3=0.74;widths4=0.39;arch=0.128;forkLift=0.86;spire=0;lowerDrop=0.19|
crown|Quince 'Vranja'|stem=0.654;widths0=0.93;widths1=1;widths2=0.94;widths3=0.73;widths4=0.364;arch=0.176;forkLift=0.71;spire=0;lowerDrop=0.14|
crown|Shipova|stem=0.745;widths0=0.83;widths1=0.99;widths2=1;widths3=0.75;widths4=0.293;arch=0.106;forkLift=0.87;spire=0;lowerDrop=0.17|
crown|Bohemian Whitebeam|stem=0.785;widths0=0.797;widths1=1;widths2=0.955;widths3=0.685;widths4=0.226;arch=0.105;forkLift=0.89;spire=0;lowerDrop=0.16|
crown|Danube Whitebeam|stem=0.63;widths0=0.885;widths1=1;widths2=0.899;widths3=0.694;widths4=0.335;arch=0.191;forkLift=0.72;spire=0;lowerDrop=0.262|
crown|Midland Hawthorn|stem=0.687;widths0=0.914;widths1=1;widths2=0.968;widths3=0.783;widths4=0.317;arch=0.108;forkLift=0.724;spire=0;lowerDrop=0.257|
crown|Saw-Toothed Hawthorn|stem=0.751;widths0=0.636;widths1=0.899;widths2=1;widths3=0.842;widths4=0.314;arch=0.077;forkLift=1.05;spire=0|
crown|Almond Willow|stem=0.689;widths0=0.863;widths1=1;widths2=0.967;widths3=0.691;widths4=0.345;arch=0.253;forkLift=0.762;spire=0;lowerDrop=0.456;stems=7;dome=0.8|
crown|Basket Willow|stem=0.731;widths0=0.811;widths1=0.939;widths2=1;widths3=0.727;widths4=0.261;arch=0.048;forkLift=1.224;spire=0;stems=9;dome=0.3|
crown|Cornelian Cherry|stem=0.667;widths0=0.857;widths1=1;widths2=0.878;widths3=0.64;widths4=0.273;arch=0.118;forkLift=0.797;spire=0;lowerDrop=0.214|
crown|Black Elder|stem=0.707;widths0=0.958;widths1=1;widths2=0.936;widths3=0.722;widths4=0.26;arch=0.309;forkLift=0.719;spire=0;lowerDrop=0.776|
crown|Bog Pine|stem=0.992;widths0=0.753;widths1=0.951;widths2=0.92;widths3=0.644;widths4=0.119;arch=-0.074;forkLift=0.951;spire=1;tiers=9;lowerDrop=0.152|
crown|Common Juniper|stem=0.967;widths0=0.96;widths1=1;widths2=0.98;widths3=0.826;widths4=0.275;arch=-0.018;forkLift=1.96;spire=1;lowerDrop=0.511|
crown|Zulu False-thorn|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Pambati Tree|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|White Pear|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Wild Laburnum|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Lemon Thorn|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0;stems=7;dome=1|
crown|Forest Bushwillow|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Forest Fever-berry|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Spiked Cabbage Tree|stem=0.75;widths0=0.94;widths1=1;widths2=0.83;widths3=0.64;widths4=0.25;arch=0.09;forkLift=1.16;spire=0;rosette=10|
crown|Bladder-nut|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|Lemon Pistil-bush|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0;stems=7;dome=1|
crown|Forest Myrtle|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Common Wild Fig|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0;buttress=1|
crown|Cape Ebony|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Forest Millettia|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Forest Elder|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Hard Pear|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Cape Cheesewood|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Red Currant Tree|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Cape Mahogany|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0;dome=1|
crown|Pepper-bark Tree|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Forest Cabbage Tree|stem=0.75;widths0=0.94;widths1=1;widths2=0.83;widths3=0.64;widths4=0.25;arch=0.09;forkLift=1.16;spire=0;rosette=10|
crown|Forest Fig|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0;buttress=1|
crown|Broad-leaved Laurel|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0;buttress=1|
crown|Large-leaved Forest Fig|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0;buttress=1|
crown|False Olive|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Cussonia paniculata|stem=0.75;widths0=0.94;widths1=1;widths2=0.83;widths3=0.64;widths4=0.25;arch=0.09;forkLift=1.16;spire=0;rosette=12|
crown|Pompon Tree|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Mountain Lavender Tree|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Wild Peach|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Oldwood|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Broad-leaved Waxberry|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Mountain Stinkwood|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Mountain Hard Pear|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Drooping-leaf Yellowwood|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|African Cherry|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Mountain Water Berry|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Cape Cypress|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=1|
crown|Willowmore Cedar|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=1|
crown|Large-leaved Curry Bush|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Thorny Spike-thorn|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|Forest Onionwood|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Monkey Thorn|stem=0.8;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.08;forkLift=0.7;spire=0;dome=1|
crown|Ankle Thorn|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0;dome=0.8|
crown|Forest Big-leaf|stem=0.75;widths0=0.94;widths1=1;widths2=0.83;widths3=0.64;widths4=0.25;arch=0.09;forkLift=1.16;spire=0;rosette=15|
crown|Wild Almond|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Coastal Goldenleaf|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|River Bushwillow|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Fever-berry|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Autumn Dombeya|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Cape Ash|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0;buttress=0.4|
crown|Winter Thorn|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Broom Cluster Fig|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Common Parsley Tree|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|False Assegaai|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|Soap Dogwood|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Water Elder|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Breede River Yellowwood|stem=0.72;widths0=0.96;widths1=1;widths2=0.9;widths3=0.7;widths4=0.4;arch=0.12;forkLift=0.9;spire=0|
crown|African Dogwood|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|African Willow|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0|
crown|Water Berry|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Nyala Tree|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0;buttress=0.4|
crown|African Holly|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Matumi|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|African Linden|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0;stems=6;dome=1|
crown|Snuff-box Tree|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Wild Mango|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Toad Tree|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Sandpaper Ehretia|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0|
crown|River Croton|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|Large-leaved Raisin|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Sandpaper Fig|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0;stems=8;dome=1|
crown|Kei Apple|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Dune Thorn|stem=0.74;widths0=0.86;widths1=1;widths2=0.95;widths3=0.8;widths4=0.42;arch=0.14;forkLift=0.62;spire=0;dome=0.5|
crown|Bushman's Poison|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Flat-crown Albizia|stem=0.62;widths0=1;widths1=0.98;widths2=0.9;widths3=0.78;widths4=0.55;arch=0.24;forkLift=0.3;spire=0;flat=0.9|
crown|Powder-puff Tree|stem=0.71;widths0=0.5;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.06;forkLift=0.6;spire=0;parasol=8;dome=1|
crown|Kei White Bauhinia|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Natal Plum|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0;stems=9;dome=1|
crown|Natal Elm|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Hiccup Nut|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Broad-leaved Quince|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Large-leaved Dragon Tree|stem=0.75;widths0=0.94;widths1=1;widths2=0.83;widths3=0.64;widths4=0.25;arch=0.09;forkLift=1.16;spire=0;rosette=68|
crown|Saffronwood|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Natal Guarri|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Hippo Fig|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0;buttress=1|
crown|Bush Red Milkwood|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|Carnival Ochna|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Weeping Bride's Bush|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|Sneezewood|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|Bell Gardenia|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|White Milkwood|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|White Ironwood|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Cat's Whiskers Tree|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|White Gardenia|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|Dune Poison Bush|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.06;forkLift=0.94;spire=0;stems=8;dome=0.6|
crown|Natal Ironplum|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Peppered Milkwood|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0;buttress=1|
crown|Coastal Corkwood|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Blue Thorn|stem=0.55;widths0=0.68;widths1=0.94;widths2=1;widths3=0.93;widths4=0.68;arch=0.27;forkLift=0.43;spire=0;flat=0.6|
crown|Candle Thorn|stem=0.62;widths0=0.9;widths1=1;widths2=0.95;widths3=0.8;widths4=0.5;arch=0.1;forkLift=0.55;spire=0;stems=7;dome=1|
crown|Black Thorn|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Three-hook Thorn|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Torchwood|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0;buttress=0.4|
crown|Velvet Bridelia|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Mouse-ear Bushwillow|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Grey Cabbage Tree|stem=0.75;widths0=0.94;widths1=1;widths2=0.83;widths3=0.64;widths4=0.25;arch=0.09;forkLift=1.16;spire=0;rosette=10|
crown|Jacket Plum|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Wing-leaved Wooden Pear|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Karoo Kuni-bush|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0;stems=8;dome=1|
crown|Karee|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0|
crown|Common Spike-thorn|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Velvet Corkwood|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Large-calyx Cordia|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Tall Corkwood|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0|
crown|Glossy-leaved Corkwood|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Satin-bark Corkwood|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Mozambique Shepherd's Tree|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|Purple-pod Cluster-leaf|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0|
crown|Common False-thorn|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|White Raisin|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0;stems=6;dome=1|
crown|Large-leaved Bride's Bush|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Drooping White Ironwood|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0|
crown|Rock Alder|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Lebombo Krantz Ash|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Sagewood|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Abyssinian Tea|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|Red Bushwillow|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Copper-stem Corkwood|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Lavender Croton|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Rock Cabbage Tree|stem=0.75;widths0=0.94;widths1=1;widths2=0.83;widths3=0.64;widths4=0.25;arch=0.09;forkLift=1.16;spire=0;rosette=10|
crown|Bluebush|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Wild Pear|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Transvaal Milkplum|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Bushveld Red Balloon|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Namaqua Fig|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Red-leaved Fig|stem=0.55;widths0=0.68;widths1=0.94;widths2=1;widths3=0.93;widths4=0.68;arch=0.27;forkLift=0.43;spire=0;buttress=1|
crown|Wild Pride of India|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0;dome=1|
crown|Donkey Berry|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0;stems=9;dome=0.8|
crown|Mountain Kirkia|stem=0.78;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.08;forkLift=0.8;spire=0;dome=1;parasol=10|
crown|Tarwood|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Mountain Karee|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Lowveld Star-chestnut|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Small Knobwood|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Rock Ash|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Beacon Tree|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Koko Tree|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|White Kirkia|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|African Myrrh|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Small Lavender Croton|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0;stems=5;dome=1|
crown|Paperbark Albizia|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Spine-leaved Monkey Orange|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Large-leaved Rock Fig|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0;buttress=1|
crown|Hairy Rock Fig|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0;buttress=1|
crown|Small-leaved Rock Fig|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Black Monkey Thorn|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Knob Thorn|stem=0.55;widths0=0.68;widths1=0.94;widths2=1;widths3=0.93;widths4=0.68;arch=0.27;forkLift=0.43;spire=0|
crown|Red Ivory|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Velvet Bushwillow|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Large-fruited Bushwillow|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Sacred Coral Tree|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Bushveld Saffron|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Bushveld Gardenia|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Live-long|stem=0.91;widths0=0.76;widths1=1;widths2=0.9;widths3=0.71;widths4=0.24;arch=0.06;forkLift=0.9;spire=0;dome=1|
crown|Cork Bush|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Peeling Plane|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Caterpillar Bush|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|African Wattle|stem=0.55;widths0=0.68;widths1=0.94;widths2=1;widths3=0.93;widths4=0.68;arch=0.27;forkLift=0.43;spire=0|
crown|Round-leaved Bloodwood|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Tamboti|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0|
crown|Lebombo Cluster-leaf|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Rehmann's Fingerleaf|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Buffalo Thorn|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Paperbark Thorn|stem=0.55;widths0=0.68;widths1=0.94;widths2=1;widths3=0.93;widths4=0.68;arch=0.27;forkLift=0.43;spire=0;flat=0.8|
crown|Apple-leaf|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Flame Thorn|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0;stems=6;dome=0.8|
crown|Large-leaved Albizia|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Tassel-berry|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Wild Seringa|stem=0.55;widths0=0.68;widths1=0.94;widths2=1;widths3=0.93;widths4=0.68;arch=0.27;forkLift=0.43;spire=0|
crown|Long-tail Cassia|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Weeping Bushwillow|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0|
crown|Willow Beech|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|Horned Gardenia|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Lavender Tree|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0|
crown|Common Red Milkwood|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Wild Gardenia|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Black Monkey Orange|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Wild Medlar|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Turkey Berry|stem=0.68;widths0=0.51;widths1=0.73;widths2=1;widths3=0.86;widths4=0.46;arch=0.17;forkLift=0.96;spire=0|
crown|Camel's Foot|stem=0.65;widths0=0.84;widths1=1;widths2=0.93;widths3=0.78;widths4=0.45;arch=0.18;forkLift=0.6;spire=0|
crown|Thin-veined Currant|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Green Corkwood|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Pod Mahogany|stem=0.77;widths0=0.61;widths1=0.93;widths2=1;widths3=0.74;widths4=0.32;arch=0.11;forkLift=0.81;spire=0|
crown|Wild Apricot|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.02;forkLift=1.16;spire=0|
crown|Common Carissa|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|Common Sourberry|stem=0.96;widths0=0.81;widths1=1;widths2=0.8;widths3=0.53;widths4=0.16;arch=0.06;forkLift=0.94;spire=0;stems=8;dome=0.6|
crown|Puzzle Bush|stem=0.71;widths0=0.81;widths1=1;widths2=0.93;widths3=0.77;widths4=0.43;arch=0.22;forkLift=0.43;spire=0;stems=8;dome=0.5|
crown|Common Wild Currant|stem=0.59;widths0=0.92;widths1=1;widths2=0.8;widths3=0.67;widths4=0.4;arch=0.19;forkLift=0.9;spire=0|
crown|Crossberry|stem=0.8;widths0=0.75;widths1=0.91;widths2=1;widths3=0.68;widths4=0.27;arch=0.06;forkLift=0.94;spire=0|
crown|Red Beech|stem=0.92;widths0=0.9;widths1=1;widths2=0.82;widths3=0.58;widths4=0.2;arch=0.05;forkLift=0.3;spire=0;tiers=11;plates=0.12;forkStart=0.24|
crown|Hard Beech|stem=0.8;widths0=0.8;widths1=1;widths2=1;widths3=0.84;widths4=0.5;arch=0.1;forkLift=0.4;spire=0;tiers=6;plates=0.24;forkStart=0.3|
crown|Mountain Beech|stem=1;widths0=1;widths1=0.88;widths2=0.64;widths3=0.4;widths4=0.12;arch=0.03;forkLift=0.3;spire=0;pointed=1|
crown|Black Beech|stem=0.88;widths0=0.8;widths1=1;widths2=0.9;widths3=0.7;widths4=0.3;arch=0.04;forkLift=0.2;spire=0;tiers=8;plates=0.07;forkStart=0.34|
crown|Miro|stem=0.92;widths0=0.86;widths1=1;widths2=0.95;widths3=0.76;widths4=0.42;arch=0.02;forkLift=0.75;spire=0;domed=1;dome=0.6|
crown|Tānekaha|stem=1;widths0=1;widths1=0.95;widths2=0.74;widths3=0.46;widths4=0.14;arch=0.03;forkLift=0.45;spire=0;pointed=1|
crown|Mountain Toatoa|stem=0.8;widths0=0.85;widths1=1;widths2=0.97;widths3=0.85;widths4=0.6;arch=0.08;forkLift=0.9;spire=0;flat=0.6;forkStart=0.4|
crown|Silver Pine|stem=1;widths0=1;widths1=0.94;widths2=0.72;widths3=0.46;widths4=0.13;arch=-0.04;forkLift=0.7;spire=0|
crown|Pink Pine|stem=0.78;widths0=0.8;widths1=1;widths2=0.97;widths3=0.8;widths4=0.5;arch=0.1;forkLift=1;spire=0;domed=1;dome=0.85|
crown|Kawaka|stem=1;widths0=1;widths1=0.93;widths2=0.7;widths3=0.44;widths4=0.13;arch=0;forkLift=0.75;spire=0|
crown|Pāhautea|stem=1;widths0=1;widths1=0.86;widths2=0.65;widths3=0.44;widths4=0.16;arch=0.04;forkLift=0.72;spire=0|
crown|Hall’s Tōtara|stem=0.8;widths0=1;widths1=1;widths2=0.92;widths3=0.76;widths4=0.46;arch=0.05;forkLift=0.56;spire=0;domed=1;dome=0.85|
crown|Rewarewa|stem=0.88;widths0=0.8;widths1=0.95;widths2=1;widths3=0.84;widths4=0.45;arch=0.02;forkLift=1.35;spire=0|
crown|Taraire|stem=0.74;widths0=0.84;widths1=1;widths2=0.95;widths3=0.76;widths4=0.44;arch=0.1;forkLift=0.72;spire=0;dome=0.9|
crown|Hīnau|stem=0.84;widths0=0.86;widths1=1;widths2=0.88;widths3=0.66;widths4=0.3;arch=0.08;forkLift=0.86;spire=0;dome=0.6|
crown|Northern Rātā|stem=0.72;widths0=0.82;widths1=1;widths2=0.97;widths3=0.83;widths4=0.5;arch=0.12;forkLift=0.8;spire=0;dome=0.9;ropes=15;forkStart=0.5|
crown|Southern Rātā|stem=0.62;widths0=0.87;widths1=1;widths2=0.97;widths3=0.8;widths4=0.5;arch=0.14;forkLift=0.66;spire=0;dome=0.95;ropes=9|
crown|Kāmahi|stem=0.7;widths0=0.87;widths1=1;widths2=0.95;widths3=0.77;widths4=0.42;arch=0.1;forkLift=0.72;spire=0;dome=0.9|
crown|Pukatea|stem=0.86;widths0=0.72;widths1=1;widths2=0.98;widths3=0.8;widths4=0.42;arch=0.06;forkLift=0.95;spire=0;buttress=1|
crown|Kohekohe|stem=0.78;widths0=0.82;widths1=1;widths2=0.95;widths3=0.76;widths4=0.4;arch=0.1;forkLift=0.86;spire=0|
crown|Tītoki|stem=0.76;widths0=0.9;widths1=1;widths2=0.96;widths3=0.8;widths4=0.5;arch=0.12;forkLift=0.78;spire=0;lowerDrop=0.2;forkStart=0.3|
crown|Black Maire|stem=0.8;widths0=0.84;widths1=1;widths2=0.94;widths3=0.74;widths4=0.4;arch=0.08;forkLift=0.88;spire=0|
crown|Whau|stem=0.7;widths0=0.95;widths1=1;widths2=0.92;widths3=0.74;widths4=0.45;arch=0.14;forkLift=0.78;spire=0;parasol=8;stems=3;lowerDrop=0.15;sag=0.62|
crown|Māhoe|stem=0.72;widths0=0.92;widths1=1;widths2=0.93;widths3=0.74;widths4=0.4;arch=0.14;forkLift=0.76;spire=0;stems=3;lowerDrop=0.2|
crown|Houhere|stem=0.84;widths0=0.86;widths1=1;widths2=0.92;widths3=0.72;widths4=0.36;arch=0.07;forkLift=0.98;spire=0|
crown|Ribbonwood|stem=0.86;widths0=0.84;widths1=1;widths2=0.94;widths3=0.74;widths4=0.36;arch=0.09;forkLift=0.95;spire=0|
crown|Marbleleaf|stem=0.86;widths0=0.9;widths1=1;widths2=0.88;widths3=0.68;widths4=0.36;arch=0.02;forkLift=0.62;spire=0;tiers=6|
crown|Wineberry|stem=0.8;widths0=0.92;widths1=1;widths2=0.92;widths3=0.72;widths4=0.38;arch=0.1;forkLift=0.86;spire=0;forkStart=0.2;lowerDrop=0.2|
crown|Kōtukutuku|stem=0.74;widths0=0.95;widths1=1;widths2=0.9;widths3=0.74;widths4=0.44;arch=0.16;forkLift=0.72;spire=0;forkStart=0.2;lowerDrop=0.1|
crown|Five Finger|stem=0.72;widths0=0.88;widths1=1;widths2=0.97;widths3=0.8;widths4=0.5;arch=0.12;forkLift=0.8;spire=0;parasol=7;stems=2;sag=0.25|
crown|Patē|stem=0.66;widths0=0.96;widths1=1;widths2=0.86;widths3=0.64;widths4=0.4;arch=0.18;forkLift=0.72;spire=0;parasol=7;stems=3;lowerDrop=0.1;sag=0.35|
crown|Kāpuka|stem=0.7;widths0=0.96;widths1=1;widths2=0.95;widths3=0.8;widths4=0.5;arch=0.13;forkLift=0.76;spire=0;lowerDrop=0.3;forkStart=0.25|
crown|Puka|stem=0.7;widths0=0.88;widths1=1;widths2=1;widths3=0.84;widths4=0.55;arch=0.1;forkLift=0.84;spire=0;parasol=11;sag=0.1|
crown|Tarata|stem=0.88;widths0=0.92;widths1=1;widths2=0.92;widths3=0.74;widths4=0.4;arch=0.08;forkLift=0.92;spire=0;lowerDrop=0.25|
crown|Kōhūhū|stem=0.93;widths0=1;widths1=1;widths2=0.94;widths3=0.78;widths4=0.42;arch=0.02;forkLift=0.95;spire=0;lowerDrop=0.3|
crown|Kānuka|stem=0.93;widths0=0.75;widths1=1;widths2=0.92;widths3=0.66;widths4=0.3;arch=0.12;forkLift=1.4;spire=0;stems=3|draw=kanuka
crown|Ngaio|stem=0.78;widths0=1;widths1=1;widths2=1;widths3=0.92;widths4=0.7;arch=0.1;forkLift=0.95;spire=0;stems=2;dome=1|
crown|Karo|stem=0.86;widths0=0.8;widths1=1;widths2=0.95;widths3=0.75;widths4=0.38;arch=0.05;forkLift=0.95;spire=0;stems=3;dome=0.85|
crown|Toro|stem=0.96;widths0=1;widths1=0.98;widths2=0.78;widths3=0.52;widths4=0.22;arch=0.03;forkLift=1.2;spire=0|
crown|Māpou|stem=0.9;widths0=0.86;widths1=1;widths2=0.98;widths3=0.8;widths4=0.46;arch=0.04;forkLift=1;spire=0;stems=4;dome=1|
crown|Kaikōmako|stem=0.88;widths0=0.72;widths1=1;widths2=0.96;widths3=0.74;widths4=0.36;arch=0.05;forkLift=1;spire=0;dome=0.7|
crown|Houpara|stem=0.88;widths0=0.9;widths1=1;widths2=1;widths3=0.84;widths4=0.5;arch=0.05;forkLift=0.9;spire=0;stems=4;dome=1|
crown|Toothed Lancewood|stem=0.985;widths0=1;widths1=1;widths2=1;widths3=1;widths4=1;arch=0;forkLift=1;spire=0|draw=ferox
crown|Large-leaved Kōwhai|stem=0.74;widths0=0.86;widths1=1;widths2=0.95;widths3=0.76;widths4=0.4;arch=0.07;forkLift=0.85;spire=0;stems=2;dome=1|
crown|Akiraho|stem=0.84;widths0=0.9;widths1=1;widths2=0.96;widths3=0.78;widths4=0.42;arch=0.05;forkLift=0.95;spire=0;stems=3;dome=1|
crown|Mountain Holly|stem=0.8;widths0=1;widths1=1;widths2=0.98;widths3=0.86;widths4=0.58;arch=0.07;forkLift=0.82;spire=0;dome=1|
crown|Mountain Neinei|stem=0.52;widths0=1;widths1=1;widths2=1;widths3=1;widths4=1;arch=0;forkLift=1;spire=0;bladeRows0=6;bladeRows1=9|draw=neinei
crown|Mugga Ironbark|stem=0.91;widths0=0.72;widths1=0.97;widths2=1;widths3=0.73;widths4=0.25;arch=0.094;forkLift=0.94;spire=0|
crown|Red Stringybark|stem=0.94;widths0=0.71;widths1=1;widths2=0.91;widths3=0.58;widths4=0.24;arch=0.085;forkLift=0.69;spire=0|
crown|Scribbly Gum|stem=0.78;widths0=0.93;widths1=1;widths2=0.93;widths3=0.65;widths4=0.23;arch=0.138;forkLift=1.04;spire=0|
crown|Spotted Gum|stem=0.976;widths0=0.75;widths1=0.92;widths2=1;widths3=0.7;widths4=0.14;arch=0.082;forkLift=0.83;spire=0|
crown|Manna Gum|stem=0.94;widths0=0.76;widths1=0.96;widths2=0.99;widths3=0.54;widths4=0.24;arch=0.085;forkLift=0.71;spire=0|
crown|Old Man Banksia|stem=0.71;widths0=0.92;widths1=1;widths2=0.79;widths3=0.86;widths4=0.28;arch=0.14;forkLift=1.03;spire=0|
crown|Lilly Pilly|stem=0.91;widths0=0.63;widths1=0.86;widths2=1;widths3=0.74;widths4=0.21;arch=0.09;forkLift=0.94;spire=0|
crown|Silver Wattle|stem=0.78;widths0=0.87;widths1=1;widths2=0.88;widths3=0.71;widths4=0.35;arch=0.12;forkLift=0.81;spire=0|
crown|Paperbark Maple|stem=0.79;widths0=0.72;widths1=0.86;widths2=1;widths3=0.72;widths4=0.26;arch=0.152;forkLift=1.08;spire=0|
crown|River Birch|stem=0.87;widths0=0.76;widths1=0.96;widths2=1;widths3=0.61;widths4=0.24;arch=0.139;forkLift=1.21;spire=0|
crown|Tibetan Cherry|stem=0.74;widths0=0.86;widths1=1;widths2=0.96;widths3=0.76;widths4=0.4;arch=0.15;forkLift=1.22;spire=0|
crown|Lacebark Pine|stem=0.93;widths0=0.75;widths1=1;widths2=0.91;widths3=0.76;widths4=0.34;arch=0.072;forkLift=0.64;spire=0;tiers=7|
crown|American Persimmon|stem=0.92;widths0=0.97;widths1=1;widths2=0.84;widths3=0.49;widths4=0.12;arch=0.122;forkLift=0.97;spire=0|
crown|American Beech|stem=0.95;widths0=0.78;widths1=0.93;widths2=1;widths3=0.8;widths4=0.33;arch=0.105;forkLift=0.73;spire=0|
crown|Sassafras|stem=0.88;widths0=0.62;widths1=0.91;widths2=1;widths3=0.75;widths4=0.31;arch=0.12;forkLift=0.93;spire=0|
crown|Orchid Tree|stem=0.73;widths0=0.81;widths1=1;widths2=0.97;widths3=0.69;widths4=0.22;arch=0.158;forkLift=1.24;spire=0|
crown|Sacred Fig|stem=0.79;widths0=0.91;widths1=1;widths2=0.97;widths3=0.81;widths4=0.36;arch=0.131;forkLift=1.12;spire=0|
crown|Fiddle-leaf Fig|stem=0.95;widths0=0.51;widths1=0.83;widths2=0.9;widths3=0.86;widths4=0.48;arch=0.092;forkLift=1.03;spire=0|
crown|Breadfruit|stem=0.87;widths0=0.69;widths1=0.99;widths2=1;widths3=0.82;widths4=0.41;arch=0.1;forkLift=0.81;spire=0|
crown|Silver Maple|stem=0.84;widths0=0.78;widths1=0.97;widths2=1;widths3=0.76;widths4=0.21;arch=0.189;forkLift=1.22;spire=0|
crown|Radiata Pine|stem=0.96;widths0=0.92;widths1=1;widths2=0.82;widths3=0.62;widths4=0.19;arch=0.052;forkLift=0.53;spire=1;tiers=9|
crown|Japanese Umbrella Pine|stem=0.994;widths0=1;widths1=0.86;widths2=0.62;widths3=0.36;widths4=0.065;arch=0.026;forkLift=0.36;spire=1;tiers=11|
crown|Lancewood|stem=0.983;widths0=0.57;widths1=0.85;widths2=1;widths3=0.89;widths4=0.42;arch=0.143;forkLift=1.26;spire=0|
crown|Surinam Cherry|stem=0.88;widths0=0.88;widths1=1;widths2=0.88;widths3=0.64;widths4=0.2;arch=0.096;forkLift=0.88;spire=0|
crown|Alpine Ash|stem=0.99;widths0=0.6715;widths1=0.9287133333333333;widths2=0.96;widths3=0.7050633333333334;widths4=0.23198;arch=0.067;forkLift=0.65;spire=0|
crown|Karri|stem=0.99;widths0=0.6579999999999999;widths1=0.9198933333333333;widths2=0.96;widths3=0.7110933333333334;widths4=0.23576;arch=0.067;forkLift=0.65;spire=0|
crown|Messmate|stem=0.85;widths0=0.8924861538461538;widths1=0.9926646153846153;widths2=0.79;widths3=0.6909538461538461;widths4=0.3312123076923077;arch=0.07;forkLift=0.75;spire=0|
crown|Blackbutt|stem=0.99;widths0=0.6707142857142857;widths1=0.9282;widths2=0.96;widths3=0.7054142857142858;widths4=0.2322;arch=0.067;forkLift=0.65;spire=0|
crown|Tallowwood|stem=0.94;widths0=0.6590861538461539;widths1=0.9293561538461539;widths2=1;widths3=0.7305053846153846;widths4=0.25034615384615383;arch=0.097;forkLift=0.91;spire=0|
crown|Sydney Blue Gum|stem=0.99;widths0=0.6499137931034482;widths1=0.9146103448275862;widths2=0.96;widths3=0.714705172413793;widths4=0.23802413793103447;arch=0.067;forkLift=0.65;spire=0|
)CAT",
        R"CAT(crown|Grey Ironbark|stem=0.85;widths0=0.8494363636363635;widths1=0.9684181818181817;widths2=0.79;widths3=0.7082727272727272;widths4=0.3480363636363637;arch=0.07;forkLift=0.75;spire=0|
crown|Broad-leaved Ironbark|stem=0.75;widths0=0.7731511111111111;widths1=1.0295555555555556;widths2=0.83;widths3=0.8831044444444445;widths4=0.2634488888888889;arch=0.121;forkLift=0.93;spire=0|
crown|Yellow Gum|stem=0.75;widths0=1.189142857142857;widths1=1.0617342857142857;widths2=0.85;widths3=0.5794742857142857;widths4=0.21893142857142858;arch=0.1;forkLift=0.93;spire=0|
crown|Candlebark|stem=0.72;widths0=0.8098588235294117;widths1=0.9335529411764706;widths2=1;widths3=0.8085176470588235;widths4=0.4267058823529412;arch=0.15;forkLift=1.28;spire=0|
crown|Mountain Grey Gum|stem=0.99;widths0=0.6964285714285714;widths1=0.945;widths2=0.96;widths3=0.6939285714285716;widths4=0.22499999999999998;arch=0.067;forkLift=0.65;spire=0|
crown|Swamp Gum|stem=0.75;widths0=1.112;widths1=1.0243200000000001;widths2=0.85;widths3=0.60416;widths4=0.23976000000000003;arch=0.1;forkLift=0.93;spire=0|
crown|Black Box|stem=0.75;widths0=0.89644;widths1=1.1139999999999999;widths2=0.83;widths3=0.8062600000000001;widths4=0.21616000000000002;arch=0.121;forkLift=0.93;spire=0|
crown|White Box|stem=0.85;widths0=0.9339933333333333;widths1=1.0160422222222223;widths2=0.79;widths3=0.6742555555555555;widths4=0.3149911111111111;arch=0.07;forkLift=0.75;spire=0|
crown|Grey Box|stem=0.78;widths0=0.9636899999999999;widths1=1.0295;widths2=0.95;widths3=0.69876;widths4=0.31994000000000006;arch=0.13;forkLift=1.1;spire=0|
crown|Forest Red Gum|stem=0.99;widths0=0.726;widths1=0.96432;widths2=0.96;widths3=0.6807200000000001;widths4=0.21672;arch=0.067;forkLift=0.65;spire=0|
crown|Rose Gum|stem=0.99;widths0=0.6625;widths1=0.9228333333333333;widths2=0.96;widths3=0.7090833333333334;widths4=0.2345;arch=0.067;forkLift=0.65;spire=0|
crown|Mountain Gum|stem=0.94;widths0=0.6226;widths1=0.9036500000000001;widths2=1;widths3=0.7506833333333333;widths4=0.26416666666666666;arch=0.097;forkLift=0.91;spire=0|
crown|Brown Stringybark|stem=0.85;widths0=0.9876507692307692;widths1=1.046263076923077;widths2=0.79;widths3=0.6526692307692307;widths4=0.29402153846153845;arch=0.07;forkLift=0.75;spire=0|
crown|Narrow-leaved Peppermint|stem=0.79;widths0=0.7984042105263158;widths1=0.9928421052631579;widths2=0.95;widths3=0.6647242105263158;widths4=0.4564421052631579;arch=0.235;forkLift=1.08;spire=0|
crown|Broad-leaved Peppermint|stem=0.72;widths0=0.8095266666666667;widths1=0.9333566666666667;widths2=1;widths3=0.8086966666666666;widths4=0.4269;arch=0.15;forkLift=1.28;spire=0|
crown|Red Tingle|stem=0.99;widths0=0.738;widths1=0.97216;widths2=0.96;widths3=0.6753600000000001;widths4=0.21336;arch=0.067;forkLift=0.65;spire=0|
crown|Wandoo|stem=0.75;widths0=0.80957;widths1=1.0545;widths2=0.83;widths3=0.8604050000000001;widths4=0.24948000000000004;arch=0.121;forkLift=0.93;spire=0|
crown|Coral Gum|stem=0.66;widths0=1.0927542857142858;widths1=1.0691428571428572;widths2=0.91;widths3=0.6702171428571428;widths4=0.3446857142857143;arch=0.098;forkLift=1.32;spire=0|
crown|Salmon Gum|stem=0.79;widths0=1.008;widths1=0.9638399999999999;widths2=0.76;widths3=0.51792;widths4=0.248;arch=0.074;forkLift=0.81;spire=0|
crown|Sugar Gum|stem=0.99;widths0=0.710590909090909;widths1=0.9542527272727273;widths2=0.96;widths3=0.6876027272727273;widths4=0.22103454545454543;arch=0.067;forkLift=0.65;spire=0|
crown|Red Flowering Gum|stem=0.78;widths0=1.1178844444444445;widths1=1.1142222222222222;widths2=0.95;widths3=0.63776;widths4=0.2623288888888889;arch=0.13;forkLift=1.1;spire=0|
crown|Lemon-scented Gum|stem=0.99;widths0=0.641888888888889;widths1=0.9093674074074074;widths2=0.96;widths3=0.7182896296296297;widths4=0.2402711111111111;arch=0.067;forkLift=0.65;spire=0|
crown|Red Bloodwood|stem=0.85;widths0=0.9235533333333333;widths1=1.0101622222222222;widths2=0.79;widths3=0.6784555555555555;widths4=0.31907111111111114;arch=0.07;forkLift=0.75;spire=0|
crown|Marri|stem=0.75;widths0=1.0733333333333333;widths1=1.0055666666666665;widths2=0.85;widths3=0.6165333333333334;widths4=0.25020000000000003;arch=0.1;forkLift=0.93;spire=0|
crown|Dwarf Apple|stem=0.75;widths0=0.92418;widths1=1.133;widths2=0.83;widths3=0.7889700000000001;widths4=0.20552;arch=0.121;forkLift=0.93;spire=0|
crown|Rough-barked Apple|stem=0.75;widths0=1.1556842105263159;widths1=1.0455068421052631;widths2=0.85;widths3=0.5901810526315789;widths4=0.22796526315789475;arch=0.1;forkLift=0.93;spire=0|
crown|Coastal Tea Tree|stem=0.84;widths0=1.1199066666666666;widths1=0.97034;widths2=1;widths3=0.5927266666666667;widths4=0.21541333333333335;arch=0.08;forkLift=0.56;spire=0;tiers=5|
crown|Swamp Paperbark|stem=0.8;widths0=1.11872;widths1=1.0826666666666667;widths2=0.91;widths3=0.66048;widths4=0.3338666666666667;arch=0.098;forkLift=1.32;spire=0;stems=6;dome=0.6|
crown|Narrow-leaved Paperbark|stem=0.98;widths0=0.6995857142857144;widths1=0.9031842857142857;widths2=1;widths3=0.7791042857142858;widths4=0.24940285714285715;arch=0.049;forkLift=1.05;spire=0|
crown|Sessile Oak|stem=0.75;widths0=1.0952;widths1=1.016172;widths2=0.85;widths3=0.6095360000000001;widths4=0.24429600000000004;arch=0.1;forkLift=0.93;spire=0|
crown|Turkey Oak|stem=0.94;widths0=0.68684;widths1=0.94891;widths2=1;widths3=0.7151566666666667;widths4=0.23983333333333334;arch=0.097;forkLift=0.91;spire=0|
crown|Downy Oak|stem=0.66;widths0=1.15328;widths1=1.1006666666666667;widths2=0.91;widths3=0.64752;widths4=0.3194666666666667;arch=0.098;forkLift=1.32;spire=0|
crown|Hungarian Oak|stem=0.78;widths0=0.9796347826086956;widths1=1.0382608695652173;widths2=0.95;widths3=0.6924521739130435;widths4=0.3139826086956522;arch=0.13;forkLift=1.1;spire=0|
crown|Pyrenean Oak|stem=0.75;widths0=0.8502066666666667;widths1=1.0823333333333334;widths2=0.83;widths3=0.8350766666666667;widths4=0.23389333333333337;arch=0.121;forkLift=0.93;spire=0|
crown|Portuguese Oak|stem=0.85;widths0=0.9979569230769231;widths1=1.0520676923076924;widths2=0.79;widths3=0.6485230769230769;widths4=0.28999384615384616;arch=0.07;forkLift=0.75;spire=0|
crown|Kermes Oak|stem=0.66;widths0=1.2096;widths1=1.13;widths2=0.91;widths3=0.6264;widths4=0.296;arch=0.098;forkLift=1.32;spire=0;stems=7;dome=1|
crown|Sawtooth Oak|stem=0.94;widths0=0.7296666666666668;widths1=0.9790833333333334;widths2=1;widths3=0.6914722222222222;widths4=0.2236111111111111;arch=0.097;forkLift=0.91;spire=0|
crown|Japanese Emperor Oak|stem=0.75;widths0=1.0968421052631578;widths1=1.0169684210526315;widths2=0.85;widths3=0.6090105263157896;widths4=0.24385263157894738;arch=0.1;forkLift=0.93;spire=0|
crown|Mongolian Oak|stem=0.78;widths0=1.013204705882353;widths1=1.0567058823529412;widths2=0.95;widths3=0.6791717647058824;widths4=0.30144000000000004;arch=0.13;forkLift=1.1;spire=0|
crown|Konara Oak|stem=0.94;widths0=0.69762;widths1=0.956505;widths2=1;widths3=0.709195;widths4=0.23575000000000002;arch=0.097;forkLift=0.91;spire=0|
crown|Japanese Evergreen Oak|stem=0.98;widths0=0.7251000000000001;widths1=0.9202592307692308;widths2=1;widths3=0.7632069230769231;widths4=0.2388046153846154;arch=0.049;forkLift=1.05;spire=0|
crown|Japanese Blue Oak|stem=0.78;widths0=1.02648;widths1=1.064;widths2=0.95;widths3=0.67392;widths4=0.29648;arch=0.13;forkLift=1.1;spire=0|
crown|Southern Live Oak|stem=0.79;widths0=1.3926666666666667;widths1=1.1484800000000002;widths2=0.76;widths3=0.41790666666666665;widths4=0.15183333333333332;arch=0.074;forkLift=0.81;spire=0;dome=1|
crown|Swamp White Oak|stem=0.75;widths0=1.1190526315789473;widths1=1.0277405263157895;widths2=0.85;widths3=0.6019031578947369;widths4=0.23785578947368421;arch=0.1;forkLift=0.93;spire=0|
crown|Post Oak|stem=0.75;widths0=0.8267771428571429;widths1=1.0662857142857143;widths2=0.83;widths3=0.84968;widths4=0.24288;arch=0.121;forkLift=0.93;spire=0|
crown|Chestnut Oak|stem=0.78;widths0=0.9555000000000001;widths1=1.025;widths2=0.95;widths3=0.702;widths4=0.323;arch=0.13;forkLift=1.1;spire=0|
crown|Chinkapin Oak|stem=0.85;widths0=0.9343800000000001;widths1=1.01626;widths2=0.79;widths3=0.6740999999999999;widths4=0.31484000000000006;arch=0.07;forkLift=0.75;spire=0|
crown|Overcup Oak|stem=0.94;widths0=0.7257066666666667;widths1=0.9762933333333333;widths2=1;widths3=0.6936622222222222;widths4=0.2251111111111111;arch=0.097;forkLift=0.91;spire=0|
crown|Pin Oak|stem=0.99;widths0=1.0948571428571428;widths1=0.8588914285714285;widths2=0.61;widths3=0.3048228571428572;widths4=0.036205714285714286;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Scarlet Oak|stem=0.94;widths0=0.6898434782608697;widths1=0.9510260869565217;widths2=1;widths3=0.713495652173913;widths4=0.23869565217391306;arch=0.097;forkLift=0.91;spire=0|
crown|Black Oak|stem=0.75;widths0=1.0354545454545454;widths1=0.9871954545454547;widths2=0.85;widths3=0.6286545454545455;widths4=0.26042727272727273;arch=0.1;forkLift=0.93;spire=0|
crown|Shumard Oak|stem=0.99;widths0=0.774111111111111;widths1=0.9957525925925926;widths2=0.96;widths3=0.6592303703703705;widths4=0.20324888888888887;arch=0.067;forkLift=0.65;spire=0|
crown|Willow Oak|stem=0.94;widths0=0.70788;widths1=0.9637336363636364;widths2=1;widths3=0.7035209090909091;widths4=0.23186363636363636;arch=0.097;forkLift=0.91;spire=0|
crown|Cherrybark Oak|stem=0.99;widths0=0.7228965517241379;widths1=0.9622924137931035;widths2=0.96;widths3=0.6821062068965518;widths4=0.21758896551724136;arch=0.067;forkLift=0.65;spire=0|
crown|Southern Red Oak|stem=0.75;widths0=1.0789523809523809;widths1=1.0082919047619048;widths2=0.85;widths3=0.6147352380952381;widths4=0.24868285714285715;arch=0.1;forkLift=0.93;spire=0|
crown|Coast Live Oak|stem=0.66;widths0=1.33184;widths1=1.1936666666666667;widths2=0.91;widths3=0.58056;widths4=0.24506666666666668;arch=0.098;forkLift=1.32;spire=0;dome=1|
crown|Blue Oak|stem=0.75;widths0=0.8765309090909091;widths1=1.1003636363636364;widths2=0.83;widths3=0.8186690909090909;widths4=0.22379636363636365;arch=0.121;forkLift=0.93;spire=0|
crown|California Black Oak|stem=0.85;widths0=0.96396;widths1=1.03292;widths2=0.79;widths3=0.6621999999999999;widths4=0.30328000000000005;arch=0.07;forkLift=0.75;spire=0|
crown|Garry Oak|stem=0.75;widths0=1.2396470588235293;widths1=1.0862288235294117;widths2=0.85;widths3=0.5633129411764707;widths4=0.20529529411764708;arch=0.1;forkLift=0.93;spire=0|
crown|Canyon Live Oak|stem=0.78;widths0=1.06184;widths1=1.0834285714285714;widths2=0.95;widths3=0.6599314285714286;widths4=0.2832685714285715;arch=0.13;forkLift=1.1;spire=0|
crown|Gambel Oak|stem=0.66;widths0=1.1717485714285714;widths1=1.1102857142857143;widths2=0.91;widths3=0.6405942857142857;widths4=0.3117714285714286;arch=0.098;forkLift=1.32;spire=0|
crown|Norway Maple|stem=0.78;widths0=0.9858333333333333;widths1=1.0416666666666667;widths2=0.95;widths3=0.69;widths4=0.3116666666666667;arch=0.13;forkLift=1.1;spire=0|
crown|Vine Maple|stem=0.66;widths0=1.089737142857143;widths1=1.0675714285714286;widths2=0.91;widths3=0.6713485714285714;widths4=0.34594285714285716;arch=0.098;forkLift=1.32;spire=0|
crown|Bigleaf Maple|stem=0.75;widths0=1.092;widths1=1.01462;widths2=0.85;widths3=0.61056;widths4=0.24516000000000002;arch=0.1;forkLift=0.93;spire=0|
crown|Striped Maple|stem=0.72;widths0=0.7900200000000001;widths1=0.9218299999999999;widths2=1;widths3=0.81921;widths4=0.4383;arch=0.15;forkLift=1.28;spire=0|
crown|Mountain Maple|stem=0.66;widths0=1.03872;widths1=1.041;widths2=0.91;widths3=0.69048;widths4=0.3672;arch=0.098;forkLift=1.32;spire=0|
crown|Black Maple|stem=0.99;widths0=0.7730999999999999;widths1=0.9950920000000001;widths2=0.96;widths3=0.6596820000000001;widths4=0.20353200000000002;arch=0.067;forkLift=0.65;spire=0|
crown|Chalk Maple|stem=0.94;widths0=0.6996000000000001;widths1=0.9579000000000001;widths2=1;widths3=0.7081;widths4=0.235;arch=0.097;forkLift=0.91;spire=0|
crown|Bigtooth Maple|stem=0.75;widths0=0.8174672727272727;widths1=1.059909090909091;widths2=0.83;widths3=0.8554827272727273;widths4=0.2464509090909091;arch=0.121;forkLift=0.93;spire=0|
crown|Fullmoon Maple|stem=0.75;widths0=1.1217777777777778;widths1=1.0290622222222223;widths2=0.85;widths3=0.6010311111111112;widths4=0.23712000000000003;arch=0.1;forkLift=0.93;spire=0|
crown|Korean Maple|stem=0.72;widths0=0.8339955555555556;widths1=0.9478155555555556;widths2=1;widths3=0.7955088888888888;widths4=0.4126;arch=0.15;forkLift=1.28;spire=0|
crown|Trident Maple|stem=0.78;widths0=0.9706666666666667;widths1=1.0333333333333334;widths2=0.95;widths3=0.696;widths4=0.31733333333333336;arch=0.13;forkLift=1.1;spire=0|
crown|Shantung Maple|stem=0.94;widths0=0.7003107692307692;widths1=0.9584007692307693;widths2=1;widths3=0.7077069230769231;widths4=0.23473076923076924;arch=0.097;forkLift=0.91;spire=0|
crown|Cappadocian Maple|stem=0.78;widths0=0.9540011764705881;widths1=1.0241764705882352;widths2=0.95;widths3=0.7025929411764706;widths4=0.32356;arch=0.13;forkLift=1.1;spire=0|
crown|Tatar Maple|stem=0.66;widths0=1.0996114285714285;widths1=1.0727142857142857;widths2=0.91;widths3=0.6676457142857143;widths4=0.3418285714285714;arch=0.098;forkLift=1.32;spire=0|
crown|Montpellier Maple|stem=0.75;widths0=0.8751888888888889;widths1=1.0994444444444444;widths2=0.83;widths3=0.8195055555555556;widths4=0.22431111111111113;arch=0.121;forkLift=0.93;spire=0|
crown|Himalayan Maple|stem=0.99;widths0=0.7135;widths1=0.9561533333333333;widths2=0.96;widths3=0.6863033333333334;widths4=0.22022;arch=0.067;forkLift=0.65;spire=0|
crown|Japanese Red Maple|stem=0.94;widths0=0.6692400000000001;widths1=0.93651;widths2=1;widths3=0.7248899999999999;widths4=0.2465;arch=0.097;forkLift=0.91;spire=0|
crown|Red Snakebark Maple|stem=0.72;widths0=0.78022;widths1=0.9160390909090909;widths2=1;widths3=0.8244918181818182;widths4=0.44402727272727277;arch=0.15;forkLift=1.28;spire=0|
crown|Yellow Birch|stem=0.94;widths0=0.6522;widths1=0.9245045454545455;widths2=1;widths3=0.7343136363636363;widths4=0.25295454545454543;arch=0.097;forkLift=0.91;spire=0|
crown|Sweet Birch|stem=0.99;widths0=0.714;widths1=0.95648;widths2=0.96;widths3=0.68608;widths4=0.22008;arch=0.067;forkLift=0.65;spire=0|
crown|Gray Birch|stem=0.98;widths0=1;widths1=0.9;widths2=0.66;widths3=0.4;widths4=0.14;arch=0.049;forkLift=1.05;spire=0;dome=0;pointed=1|
crown|Water Birch|stem=0.66;widths0=1.0656;widths1=1.055;widths2=0.91;widths3=0.6803999999999999;widths4=0.35600000000000004;arch=0.098;forkLift=1.32;spire=0;stems=6;dome=0.6|
crown|Erman’s Birch|stem=0.85;widths0=0.91176;widths1=1.00352;widths2=0.79;widths3=0.6831999999999999;widths4=0.32368;arch=0.07;forkLift=0.75;spire=0|
crown|Heart-leaved Paper Birch|stem=0.98;widths0=0.613829411764706;widths1=0.8457935294117647;widths2=1;widths3=0.8325370588235296;widths4=0.28502470588235296;arch=0.049;forkLift=1.05;spire=0|
crown|Dahurian Birch|stem=0.75;widths0=0.7699815384615384;widths1=1.0273846153846153;widths2=0.83;widths3=0.8850800000000001;widths4=0.2646646153846154;arch=0.121;forkLift=0.93;spire=0|
crown|Monarch Birch|stem=0.99;widths0=0.76;widths1=0.9865333333333333;widths2=0.96;widths3=0.6655333333333333;widths4=0.2072;arch=0.067;forkLift=0.65;spire=0|
crown|Japanese Cherry Birch|stem=0.72;widths0=0.75614;widths1=0.90181;widths2=1;widths3=0.8374699999999998;widths4=0.4581;arch=0.15;forkLift=1.28;spire=0|
crown|Manchurian Birch|stem=0.79;widths0=0.7938000000000001;widths1=0.99;widths2=0.95;widths3=0.6666000000000001;widths4=0.459;arch=0.235;forkLift=1.08;spire=0|
crown|Lodgepole Pine|stem=1;widths0=0.8256;widths1=0.9586666666666667;widths2=0.71;widths3=0.4269466666666666;widths4=0.06496;arch=-0.03;forkLift=0.33;spire=1;tiers=15|
crown|Sugar Pine|stem=0.97;widths0=0.8271066666666665;widths1=1.0043333333333333;widths2=0.97;widths3=0.68701;widths4=0.1487;arch=0.062;forkLift=0.58;spire=1;tiers=8|
crown|Jeffrey Pine|stem=0.99;widths0=1.0156923076923077;widths1=0.8264338461538461;widths2=0.61;widths3=0.3174892307692308;widths4=0.03937230769230769;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Coulter Pine|stem=0.91;widths0=0.8746666666666667;widths1=0.9001333333333333;widths2=1;widths3=0.7531333333333334;widths4=0.40800000000000003;arch=0.05;forkLift=0.6;spire=0;tiers=6;domed=1|
crown|Torrey Pine|stem=0.91;widths0=0.9376;widths1=0.93396;widths2=1;widths3=0.72206;widths4=0.3726;arch=0.05;forkLift=0.6;spire=0;tiers=6;domed=1|
crown|Knobcone Pine|stem=0.97;widths0=0.8719333333333332;widths1=1.0316666666666667;widths2=0.97;widths3=0.66815;widths4=0.14049999999999999;arch=0.062;forkLift=0.58;spire=1;tiers=8|
crown|Bishop Pine|stem=0.91;widths0=0.8358857142857143;widths1=0.8792885714285714;widths2=1;widths3=0.7722814285714286;widths4=0.42981428571428576;arch=0.05;forkLift=0.6;spire=0;tiers=6;domed=1|
crown|Western White Pine|stem=0.99;widths0=0.9911428571428571;widths1=0.8163685714285713;widths2=0.61;widths3=0.32141714285714285;widths4=0.04035428571428572;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Whitebark Pine|stem=0.86;widths0=0.9456;widths1=1.091;widths2=0.86;widths3=0.8453700000000001;widths4=0.37628000000000006;arch=0.06;forkLift=0.8;spire=0;tiers=6;domed=1|
crown|Limber Pine|stem=0.91;widths0=0.9098666666666667;widths1=0.9190533333333333;widths2=1;widths3=0.7357533333333334;widths4=0.38820000000000005;arch=0.05;forkLift=0.6;spire=0;tiers=6;domed=1|
crown|Rocky Mountain Bristlecone Pine|stem=0.86;widths0=1.048;widths1=1.155;widths2=0.86;widths3=0.78585;widths4=0.3174;arch=0.06;forkLift=0.8;spire=0;tiers=6;domed=1|
crown|Two-needle Pinyon|stem=0.84;widths0=1.172;widths1=1.086;widths2=0.93;widths3=0.6763600000000001;widths4=0.34775999999999996;arch=0.06;forkLift=1;spire=0;domed=1|
crown|Loblolly Pine|stem=0.97;widths0=0.7466685714285713;widths1=0.9552857142857143;widths2=0.97;widths3=0.7208528571428571;widths4=0.1634142857142857;arch=0.062;forkLift=0.58;spire=1;tiers=8|
crown|Slash Pine|stem=0.97;widths0=0.6469244444444444;widths1=0.9089977777777778;widths2=1;widths3=0.7652800000000001;widths4=0.29270222222222225;arch=0.02;forkLift=0.65;spire=0;tiers=8|
crown|Shortleaf Pine|stem=0.99;widths0=0.9546666666666667;widths1=0.8014133333333332;widths2=0.61;widths3=0.32725333333333334;widths4=0.04181333333333334;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Pitch Pine|stem=0.86;widths0=0.8793142857142858;widths1=1.0495714285714286;widths2=0.86;widths3=0.8838985714285714;widths4=0.4143942857142857;arch=0.06;forkLift=0.8;spire=0;tiers=6;domed=1|
crown|Red Pine|stem=0.97;widths0=0.738;widths1=0.95;widths2=0.97;widths3=0.7244999999999999;widths4=0.165;arch=0.062;forkLift=0.58;spire=1;tiers=8|
crown|Virginia Pine|stem=0.91;widths0=0.790523076923077;widths1=0.8549061538461539;widths2=1;widths3=0.7946792307692307;widths4=0.45533076923076926;arch=0.05;forkLift=0.6;spire=0;tiers=6;domed=1|
crown|Austrian Pine|stem=0.97;widths0=0.8526573913043477;widths1=1.0199130434782608;widths2=0.97;widths3=0.67626;widths4=0.14402608695652172;arch=0.062;forkLift=0.58;spire=1;tiers=8|
crown|Mountain Pine|stem=0.52;widths0=1.282;widths1=1.11818;widths2=0.86;widths3=0.54976;widths4=0.24412;arch=-0.06;forkLift=1.1;spire=0;domed=1|
crown|Canary Island Pine|stem=0.99;widths0=1.0207407407407407;widths1=0.8285037037037036;widths2=0.61;widths3=0.3166814814814815;widths4=0.03917037037037037;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Turkish Pine|stem=0.92;widths0=0.73776;widths1=0.9718399999999999;widths2=0.92;widths3=0.7506266666666667;widths4=0.40963999999999995;arch=0.03;forkLift=0.72;spire=0;tiers=7;domed=1|
crown|Japanese Red Pine|stem=0.94;widths0=0.8440673684210527;widths1=0.8019368421052632;widths2=1;widths3=0.8180147368421051;widths4=0.4776757894736842;arch=0.03;forkLift=0.45;spire=0;tiers=5;domed=1|
crown|Japanese White Pine|stem=0.94;widths0=0.9424799999999999;widths1=0.8488;widths2=1;widths3=0.76998;widths4=0.42144;arch=0.03;forkLift=0.45;spire=0;tiers=5;domed=1|
crown|Chinese Pine|stem=0.92;widths0=0.6388188235294117;widths1=0.832444705882353;widths2=1;widths3=0.9552788235294118;widths4=0.6399670588235294;arch=0.02;forkLift=0.5;spire=0;tiers=5;domed=1|
crown|Korean Pine|stem=0.99;widths0=1.0524;widths1=0.8414839999999999;widths2=0.61;widths3=0.311616;widths4=0.037904;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Chir Pine|stem=0.97;widths0=0.69856;widths1=0.9428399999999999;widths2=1;widths3=0.74016;widths4=0.27456;arch=0.02;forkLift=0.65;spire=0;tiers=8|
crown|White Spruce|stem=1;widths0=0.9646363636363636;widths1=1.035909090909091;widths2=0.71;widths3=0.3952772727272727;widths4=0.05569090909090909;arch=-0.03;forkLift=0.33;spire=1;tiers=15|
crown|Red Spruce|stem=0.99;widths0=1.0605714285714285;widths1=0.8448342857142856;widths2=0.61;widths3=0.31030857142857143;widths4=0.03757714285714286;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Engelmann Spruce|stem=1;widths0=0.980723076923077;widths1=1.0448461538461538;widths2=0.71;widths3=0.3916130769230769;widths4=0.05461846153846153;arch=-0.03;forkLift=0.33;spire=1;tiers=15|
crown|Serbian Spruce|stem=1;widths0=0.9505565217391304;widths1=1.0280869565217392;widths2=0.71;widths3=0.39848434782608694;widths4=0.0566295652173913;arch=-0.03;forkLift=0.33;spire=1;tiers=15|
crown|Oriental Spruce|stem=0.99;widths0=1.0968;widths1=0.8596879999999999;widths2=0.61;widths3=0.304512;widths4=0.036128;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Balsam Fir|stem=1;widths0=0.9782526315789474;widths1=1.0434736842105263;widths2=0.71;widths3=0.3921757894736842;widths4=0.05478315789473684;arch=-0.03;forkLift=0.33;spire=1;tiers=15|
crown|Grand Fir|stem=0.99;widths0=1.0873333333333333;widths1=0.8558066666666667;widths2=0.61;widths3=0.30602666666666667;widths4=0.036506666666666666;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Noble Fir|stem=1;widths0=0.9785172413793104;widths1=1.0436206896551723;widths2=0.71;widths3=0.3921155172413793;widths4=0.05476551724137931;arch=-0.03;forkLift=0.33;spire=1;tiers=15|
crown|White Fir|stem=0.99;widths0=1.0747692307692307;widths1=0.8506553846153846;widths2=0.61;widths3=0.3080369230769231;widths4=0.037009230769230766;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Nordmann Fir|stem=0.99;widths0=1.1228148148148147;widths1=0.870354074074074;widths2=0.61;widths3=0.30034962962962963;widths4=0.03508740740740741;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Korean Fir|stem=0.99;widths0=1.146;widths1=0.8798599999999999;widths2=0.61;widths3=0.29664;widths4=0.03416;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Western Larch|stem=1;widths0=0.8688;widths1=0.9826666666666667;widths2=0.71;widths3=0.4171066666666667;widths4=0.062079999999999996;arch=-0.03;forkLift=0.33;spire=1;tiers=15|
crown|Siberian Larch|stem=0.99;widths0=1.0549565217391303;widths1=0.8425321739130434;widths2=0.61;widths3=0.31120695652173913;widths4=0.03780173913043478;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Florida Maple|stem=0.94;widths0=0.6862114285714287;widths1=0.9484671428571428;widths2=1;widths3=0.7155042857142857;widths4=0.24007142857142857;arch=0.097;forkLift=0.91;spire=0|
crown|Red Alder|stem=0.99;widths0=0.7234565217391304;widths1=0.9626582608695653;widths2=0.96;widths3=0.6818560869565218;widths4=0.21743217391304345;arch=0.067;forkLift=0.65;spire=0|
crown|White Alder|stem=0.94;widths0=0.68376;widths1=0.94674;widths2=1;widths3=0.7168599999999999;widths4=0.241;arch=0.097;forkLift=0.91;spire=0|
crown|Balsam Poplar|stem=0.99;widths0=0.7484999999999999;widths1=0.97902;widths2=0.96;widths3=0.6706700000000001;widths4=0.21042;arch=0.067;forkLift=0.65;spire=0|
crown|Fremont Cottonwood|stem=0.75;widths0=1.170952380952381;widths1=1.0529119047619047;widths2=0.85;widths3=0.5852952380952381;widths4=0.22384285714285715;arch=0.1;forkLift=0.93;spire=0|
crown|Bigtooth Aspen|stem=0.98;widths0=0.5975666666666667;widths1=0.83491;widths2=1;widths3=0.84267;widths4=0.29178000000000004;arch=0.049;forkLift=1.05;spire=0|
crown|Black Willow|stem=0.79;widths0=0.9290700000000001;widths1=1.0735;widths2=0.95;widths3=0.61149;widths4=0.38385;arch=0.235;forkLift=1.08;spire=0|
crown|Peachleaf Willow|stem=0.85;widths0=0.9231369230769231;widths1=1.0099276923076923;widths2=0.79;widths3=0.6786230769230769;widths4=0.3192338461538462;arch=0.07;forkLift=0.75;spire=0|
crown|American Hornbeam|stem=0.66;widths0=1.0882133333333335;widths1=1.0667777777777778;widths2=0.91;widths3=0.67192;widths4=0.34657777777777776;arch=0.098;forkLift=1.32;spire=0|
crown|Slippery Elm|stem=0.72;widths0=0.7695947368421052;widths1=0.9097605263157895;widths2=1;widths3=0.8302184210526314;widths4=0.45023684210526316;arch=0.15;forkLift=1.28;spire=0|
crown|Rock Elm|stem=0.98;widths0=0.6630619047619049;widths1=0.8787414285714286;widths2=1;widths3=0.8018614285714286;widths4=0.26457428571428576;arch=0.049;forkLift=1.05;spire=0|
crown|Hackberry|stem=0.72;widths0=0.847090588235294;widths1=0.9555535294117646;widths2=1;widths3=0.7884511764705883;widths4=0.40494705882352944;arch=0.15;forkLift=1.28;spire=0|
crown|Sugarberry|stem=0.75;widths0=1.0917777777777777;widths1=1.0145122222222223;widths2=0.85;widths3=0.6106311111111111;widths4=0.24522000000000002;arch=0.1;forkLift=0.93;spire=0|
crown|White Ash|stem=0.94;widths0=0.64724;widths1=0.92101;widths2=1;widths3=0.7370566666666667;widths4=0.25483333333333336;arch=0.097;forkLift=0.91;spire=0|
crown|Green Ash|stem=0.72;widths0=0.794558947368421;widths1=0.924512105263158;widths2=1;widths3=0.8167636842105263;widths4=0.4356473684210526;arch=0.15;forkLift=1.28;spire=0|
crown|Black Ash|stem=0.98;widths0=0.6266;widths1=0.85434;widths2=1;widths3=0.8245800000000001;widths4=0.27972;arch=0.049;forkLift=1.05;spire=0|
crown|Pumpkin Ash|stem=0.99;widths0=0.762;widths1=0.9878399999999999;widths2=0.96;widths3=0.66464;widths4=0.20664;arch=0.067;forkLift=0.65;spire=0|
crown|Butternut|stem=0.85;widths0=0.95265;widths1=1.02655;widths2=0.79;widths3=0.66675;widths4=0.30770000000000003;arch=0.07;forkLift=0.75;spire=0|
crown|Pecan|stem=0.78;widths0=0.9779466666666667;widths1=1.0373333333333334;widths2=0.95;widths3=0.69312;widths4=0.31461333333333336;arch=0.13;forkLift=1.1;spire=0|
crown|Bitternut Hickory|stem=0.94;widths0=0.6408914285714286;widths1=0.9165371428571429;widths2=1;widths3=0.740567619047619;widths4=0.2572380952380952;arch=0.097;forkLift=0.91;spire=0|
crown|Shellbark Hickory|stem=0.99;widths0=0.731086956521739;widths1=0.9676434782608695;widths2=0.96;widths3=0.6784478260869565;widths4=0.21529565217391305;arch=0.067;forkLift=0.65;spire=0|
crown|Mockernut Hickory|stem=0.94;widths0=0.67188;widths1=0.9383699999999999;widths2=1;widths3=0.72343;widths4=0.2455;arch=0.097;forkLift=0.91;spire=0|
crown|Black Locust|stem=0.85;widths0=0.8930294117647058;widths1=0.992970588235294;widths2=0.79;widths3=0.690735294117647;widths4=0.331;arch=0.07;forkLift=0.75;spire=0|
crown|Honey Locust|stem=0.72;widths0=0.8350222222222221;widths1=0.9484222222222222;widths2=1;widths3=0.7949555555555555;widths4=0.41200000000000003;arch=0.15;forkLift=1.28;spire=0;dome=0.2|
crown|Northern Catalpa|stem=0.78;widths0=1.0647;widths1=1.085;widths2=0.95;widths3=0.6588;widths4=0.2822;arch=0.13;forkLift=1.1;spire=0|
crown|Water Tupelo|stem=0.99;widths0=0.8139545454545454;widths1=1.0217836363636363;widths2=0.96;widths3=0.6414336363636365;widths4=0.19209272727272728;arch=0.067;forkLift=0.65;spire=0|
crown|Sourwood|stem=0.85;widths0=0.90886;widths1=1.0018866666666666;widths2=0.79;widths3=0.6843666666666667;widths4=0.32481333333333334;arch=0.07;forkLift=0.75;spire=0|
crown|American Holly|stem=0.985;widths0=0.88244;widths1=0.9377866666666668;widths2=0.7;widths3=0.39242;widths4=0.08686666666666668;arch=0.03;forkLift=0.62;spire=0;dome=0|
crown|Turkish Hazel|stem=0.985;widths0=0.8511176470588235;widths1=0.9201176470588236;widths2=0.7;widths3=0.4008529411764706;widths4=0.09088235294117647;arch=0.03;forkLift=0.62;spire=0;dome=0|
crown|Grey Alder|stem=0.94;widths0=0.6567000000000001;widths1=0.9276750000000001;widths2=1;widths3=0.731825;widths4=0.25125;arch=0.097;forkLift=0.91;spire=0|
crown|Italian Alder|stem=0.985;widths0=0.7884568421052632;widths1=0.8847705263157896;widths2=0.7;widths3=0.4177231578947368;widths4=0.09891578947368422;arch=0.03;forkLift=0.62;spire=0;dome=0|
crown|White Beam|stem=0.94;widths0=0.71112;widths1=0.9660163636363637;widths2=1;widths3=0.7017290909090909;widths4=0.23063636363636364;arch=0.097;forkLift=0.91;spire=0;dome=1|
crown|Wild Service Tree|stem=0.78;widths0=0.9664200000000001;widths1=1.031;widths2=0.95;widths3=0.69768;widths4=0.31892;arch=0.13;forkLift=1.1;spire=0|
crown|Service Tree|stem=0.75;widths0=1.1148571428571428;widths1=1.0257057142857142;widths2=0.85;widths3=0.6032457142857143;widths4=0.23898857142857144;arch=0.1;forkLift=0.93;spire=0|
crown|Bird Cherry|stem=0.72;widths0=0.8382733333333333;widths1=0.9503433333333333;widths2=1;widths3=0.7932033333333333;widths4=0.4101;arch=0.15;forkLift=1.28;spire=0|
crown|Mahaleb Cherry|stem=0.66;widths0=1.10784;widths1=1.077;widths2=0.91;widths3=0.66456;widths4=0.33840000000000003;arch=0.098;forkLift=1.32;spire=0|
crown|Cherry Plum|stem=0.78;widths0=1.0576800000000002;widths1=1.0811428571428572;widths2=0.95;widths3=0.6615771428571428;widths4=0.28482285714285716;arch=0.13;forkLift=1.1;spire=0|
crown|European Crab Apple|stem=0.75;widths0=0.8978999999999999;widths1=1.115;widths2=0.83;widths3=0.80535;widths4=0.2156;arch=0.121;forkLift=0.93;spire=0|
crown|Almond-leaved Pear|stem=0.94;widths0=0.75988;widths1=1.0003700000000002;widths2=1;widths3=0.6747633333333333;widths4=0.21216666666666667;arch=0.097;forkLift=0.91;spire=0|
crown|European White Elm|stem=0.72;widths0=0.8057000000000001;widths1=0.9310954545454546;widths2=1;widths3=0.8107590909090908;widths4=0.42913636363636365;arch=0.15;forkLift=1.28;spire=0|
crown|Wych Elm|stem=0.75;widths0=1.1052727272727272;widths1=1.0210572727272726;widths2=0.85;widths3=0.6063127272727273;widths4=0.24157636363636364;arch=0.1;forkLift=0.93;spire=0|
crown|Field Elm|stem=0.94;widths0=0.6909852631578948;widths1=0.9518305263157896;widths2=1;widths3=0.7128642105263158;widths4=0.23826315789473684;arch=0.097;forkLift=0.91;spire=0|
crown|Large-leaved Lime|stem=0.78;widths0=1.007552;widths1=1.0536;widths2=0.95;widths3=0.681408;widths4=0.30355200000000004;arch=0.13;forkLift=1.1;spire=0|
crown|Silver Lime|stem=0.94;widths0=0.6980914285714287;widths1=0.9568371428571429;widths2=1;widths3=0.7089342857142856;widths4=0.23557142857142857;arch=0.097;forkLift=0.91;spire=0|
crown|Oriental Hackberry|stem=0.75;widths0=0.86432;widths1=1.092;widths2=0.83;widths3=0.82628;widths4=0.22848000000000004;arch=0.121;forkLift=0.93;spire=0|
crown|Grey Willow|stem=0.66;widths0=1.1232;widths1=1.085;widths2=0.91;widths3=0.6588;widths4=0.3320000000000001;arch=0.098;forkLift=1.32;spire=0;stems=7;dome=1|
crown|Goat Willow|stem=0.85;widths0=0.9761399999999999;widths1=1.03978;widths2=0.79;widths3=0.6573;widths4=0.29852;arch=0.07;forkLift=0.75;spire=0|
crown|Crack Willow|stem=0.79;widths0=0.92259;widths1=1.0695000000000001;widths2=0.95;widths3=0.6141300000000001;widths4=0.38745;arch=0.235;forkLift=1.08;spire=0|
crown|Manna Ash|stem=0.78;widths0=0.9991800000000001;widths1=1.049;widths2=0.95;widths3=0.68472;widths4=0.30668;arch=0.13;forkLift=1.1;spire=0|
crown|Narrow-leaved Ash|stem=0.94;widths0=0.6950533333333334;widths1=0.9546966666666666;widths2=1;widths3=0.7106144444444444;widths4=0.23672222222222222;arch=0.097;forkLift=0.91;spire=0|
crown|Bay Laurel|stem=0.98;widths0=0.7391222222222223;widths1=0.9296433333333333;widths2=1;widths3=0.75447;widths4=0.23298;arch=0.049;forkLift=1.05;spire=0|
crown|European Hop Hornbeam|stem=0.94;widths0=0.7045753846153846;widths1=0.9614053846153847;widths2=1;widths3=0.7053484615384615;widths4=0.2331153846153846;arch=0.097;forkLift=0.91;spire=0|
crown|Judas Tree|stem=0.66;widths0=1.0996114285714285;widths1=1.0727142857142857;widths2=0.91;widths3=0.6676457142857143;widths4=0.3418285714285714;arch=0.098;forkLift=1.32;spire=0|
crown|Chinese Zelkova|stem=0.72;widths0=0.8198666666666667;widths1=0.9394666666666667;widths2=1;widths3=0.8031238095238095;widths4=0.4208571428571429;arch=0.15;forkLift=1.28;spire=0|
crown|Chinese Elm|stem=0.72;widths0=0.89056;widths1=0.98124;widths2=1;widths3=0.7650228571428571;widths4=0.3795428571428571;arch=0.15;forkLift=1.28;spire=0|
crown|Siberian Elm|stem=0.85;widths0=0.9339784615384615;widths1=1.016033846153846;widths2=0.79;widths3=0.6742615384615385;widths4=0.3149969230769231;arch=0.07;forkLift=0.75;spire=0|
crown|Japanese Elm|stem=0.72;widths0=0.7965817391304347;widths1=0.9257073913043479;widths2=1;widths3=0.8156734782608696;widths4=0.43446521739130434;arch=0.15;forkLift=1.28;spire=0|
crown|Japanese Hornbeam|stem=0.94;widths0=0.7164553846153847;widths1=0.9697753846153846;widths2=1;widths3=0.6987784615384615;widths4=0.2286153846153846;arch=0.097;forkLift=0.91;spire=0|
crown|Japanese Hop Hornbeam|stem=0.99;widths0=0.7463333333333333;widths1=0.9776044444444444;widths2=0.96;widths3=0.6716377777777779;widths4=0.21102666666666667;arch=0.067;forkLift=0.65;spire=0|
crown|Japanese Linden|stem=0.78;widths0=0.9707305263157896;widths1=1.0333684210526315;widths2=0.95;widths3=0.6959747368421052;widths4=0.31730947368421053;arch=0.13;forkLift=1.1;spire=0|
crown|Japanese Snowbell|stem=0.94;widths0=1.06062;widths1=0.8596033333333334;widths2=0.97;widths3=0.6846766666666667;widths4=0.2878866666666667;arch=0.048;forkLift=0.62;spire=0;tiers=6|
crown|Japanese Stewartia|stem=0.94;widths0=0.67212;widths1=0.9385390909090909;widths2=1;widths3=0.7232972727272727;widths4=0.2454090909090909;arch=0.097;forkLift=0.91;spire=0|
crown|Japanese Pagoda Tree|stem=0.75;widths0=1.0769473684210527;widths1=1.0073194736842104;widths2=0.85;widths3=0.6153768421052631;widths4=0.2492242105263158;arch=0.1;forkLift=0.93;spire=0|
crown|Golden Rain Tree|stem=0.78;widths0=1.0264799999999998;widths1=1.064;widths2=0.95;widths3=0.67392;widths4=0.29648;arch=0.13;forkLift=1.1;spire=0|
crown|Empress Tree|stem=0.85;widths0=0.9694285714285714;widths1=1.036;widths2=0.79;widths3=0.6599999999999999;widths4=0.30114285714285716;arch=0.07;forkLift=0.75;spire=0|
crown|Dove Tree|stem=0.78;widths0=0.9620000000000001;widths1=1.0285714285714285;widths2=0.95;widths3=0.6994285714285714;widths4=0.32057142857142856;arch=0.13;forkLift=1.1;spire=0|
crown|Chinese Tulip Tree|stem=0.99;widths0=0.7277608695652175;widths1=0.9654704347826086;widths2=0.96;widths3=0.6799334782608696;widths4=0.21622695652173912;arch=0.067;forkLift=0.65;spire=0|
crown|Chinese Sweetgum|stem=0.99;widths0=0.7415;widths1=0.9744466666666666;widths2=0.96;widths3=0.6737966666666667;widths4=0.21238;arch=0.067;forkLift=0.65;spire=0;dome=0.4|
crown|Chinese Tallow Tree|stem=0.94;widths0=0.7282;widths1=0.9780500000000001;widths2=1;widths3=0.6922833333333334;widths4=0.22416666666666668;arch=0.097;forkLift=0.91;spire=0|
crown|Kobushi Magnolia|stem=0.72;widths0=0.88242;widths1=0.97643;widths2=1;widths3=0.76941;widths4=0.3843;arch=0.15;forkLift=1.28;spire=0|
crown|Star Magnolia|stem=0.66;widths0=1.1366399999999999;widths1=1.092;widths2=0.91;widths3=0.65376;widths4=0.3264;arch=0.098;forkLift=1.32;spire=0|
crown|Camphor Tree|stem=0.75;widths0=1.216421052631579;widths1=1.0749642105263157;widths2=0.85;widths3=0.5707452631578948;widths4=0.21156631578947369;arch=0.1;forkLift=0.93;spire=0|
crown|Chinese Toon|stem=0.99;widths0=0.7181666666666667;widths1=0.9592022222222222;widths2=0.96;widths3=0.6842188888888889;widths4=0.21891333333333335;arch=0.067;forkLift=0.65;spire=0|
crown|Indian Laburnum|stem=0.85;widths0=0.9216199999999999;widths1=1.0090733333333333;widths2=0.79;widths3=0.6792333333333334;widths4=0.3198266666666667;arch=0.07;forkLift=0.75;spire=0|
crown|Indian Beech|stem=0.78;widths0=1.0413000000000001;widths1=1.072142857142857;widths2=0.95;widths3=0.6680571428571428;widths4=0.29094285714285717;arch=0.13;forkLift=1.1;spire=0|
crown|Indian Almond|stem=0.94;widths0=1.0433435294117648;widths1=0.8523611764705882;widths2=0.97;widths3=0.6908717647058823;widths4=0.29329647058823527;arch=0.048;forkLift=0.62;spire=0;tiers=6|
crown|Teak|stem=0.99;widths0=0.695;widths1=0.9440666666666667;widths2=0.96;widths3=0.6945666666666667;widths4=0.22539999999999996;arch=0.067;forkLift=0.65;spire=0|
crown|Sal|stem=0.99;widths0=0.7011923076923077;widths1=0.9481123076923077;widths2=0.96;widths3=0.6918007692307694;widths4=0.22366615384615382;arch=0.067;forkLift=0.65;spire=0|
crown|Jackfruit|stem=0.94;widths0=0.7631485714285715;widths1=1.0026728571428571;widths2=1;widths3=0.6729557142857142;widths4=0.21092857142857144;arch=0.097;forkLift=0.91;spire=0|
crown|Chempedak|stem=0.99;widths0=0.7189736842105263;widths1=0.9597294736842106;widths2=0.96;widths3=0.6838584210526316;widths4=0.2186873684210526;arch=0.067;forkLift=0.65;spire=0|
crown|Durian|stem=0.99;widths0=0.7168695652173913;widths1=0.9583547826086957;widths2=0.96;widths3=0.6847982608695653;widths4=0.2192765217391304;arch=0.067;forkLift=0.65;spire=0|
crown|Rambutan|stem=0.78;widths0=0.9881200000000001;widths1=1.0429230769230768;widths2=0.95;widths3=0.6890953846153846;widths4=0.3108123076923077;arch=0.13;forkLift=1.1;spire=0|
crown|Lychee|stem=0.78;widths0=1.0647;widths1=1.085;widths2=0.95;widths3=0.6588;widths4=0.2822;arch=0.13;forkLift=1.1;spire=0;dome=1|
crown|Longan|stem=0.75;widths0=1.128923076923077;widths1=1.0325276923076925;widths2=0.85;widths3=0.5987446153846154;widths4=0.23519076923076926;arch=0.1;forkLift=0.93;spire=0;dome=1|
crown|Mangosteen|stem=0.985;widths0=0.85904;widths1=0.9245866666666667;widths2=0.7;widths3=0.39872;widths4=0.08986666666666668;arch=0.03;forkLift=0.62;spire=0;dome=0|
crown|Guava|stem=0.66;widths0=1.1456;widths1=1.0966666666666667;widths2=0.91;widths3=0.6504;widths4=0.32266666666666666;arch=0.098;forkLift=1.32;spire=0|
crown|Strawberry Guava|stem=0.94;widths0=0.73172;widths1=0.98053;widths2=1;widths3=0.6903366666666666;widths4=0.22283333333333333;arch=0.097;forkLift=0.91;spire=0|
crown|Java Plum|stem=0.75;widths0=1.0848421052631578;widths1=1.0111484210526316;widths2=0.85;widths3=0.6128505263157895;widths4=0.24709263157894737;arch=0.1;forkLift=0.93;spire=0|
crown|Rose Apple|stem=0.85;widths0=0.9761399999999999;widths1=1.03978;widths2=0.79;widths3=0.6573;widths4=0.29852;arch=0.07;forkLift=0.75;spire=0|
crown|Wax Apple|stem=0.78;widths0=1.0345688888888889;widths1=1.0684444444444445;widths2=0.95;widths3=0.67072;widths4=0.2934577777777778;arch=0.13;forkLift=1.1;spire=0|
crown|Malay Apple|stem=0.985;widths0=0.8666914285714287;widths1=0.9289028571428571;widths2=0.7;widths3=0.39665999999999996;widths4=0.08888571428571429;arch=0.03;forkLift=0.62;spire=0;dome=0|
crown|Starfruit|stem=0.79;widths0=0.8910000000000001;widths1=1.05;widths2=0.95;widths3=0.627;widths4=0.405;arch=0.235;forkLift=1.08;spire=0|
crown|Tamarind|stem=0.78;widths0=1.1238500000000002;widths1=1.1175;widths2=0.95;widths3=0.6354;widths4=0.2601;arch=0.13;forkLift=1.1;spire=0;dome=1|
crown|Cashew|stem=0.66;widths0=1.26912;widths1=1.161;widths2=0.91;widths3=0.60408;widths4=0.2712;arch=0.098;forkLift=1.32;spire=0|
crown|Soursop|stem=0.94;widths0=0.7282628571428572;widths1=0.9780942857142857;widths2=1;widths3=0.6922485714285714;widths4=0.22414285714285714;arch=0.097;forkLift=0.91;spire=0|
crown|Sugar Apple|stem=0.85;widths0=0.99528;widths1=1.05056;widths2=0.79;widths3=0.6496;widths4=0.29104;arch=0.07;forkLift=0.75;spire=0|
crown|Cherimoya|stem=0.75;widths0=1.104;widths1=1.02044;widths2=0.85;widths3=0.60672;widths4=0.24192000000000002;arch=0.1;forkLift=0.93;spire=0|
crown|Sapodilla|stem=0.94;widths0=0.7514571428571429;widths1=0.9944357142857144;widths2=1;widths3=0.6794214285714285;widths4=0.21535714285714286;arch=0.097;forkLift=0.91;spire=0|
crown|White Sapote|stem=0.75;widths0=1.1656363636363636;widths1=1.0503336363636364;widths2=0.85;widths3=0.5869963636363636;widths4=0.22527818181818185;arch=0.1;forkLift=0.93;spire=0|
crown|Grumichama|stem=0.94;widths0=0.7339200000000001;widths1=0.9820800000000001;widths2=1;widths3=0.68912;widths4=0.222;arch=0.097;forkLift=0.91;spire=0|
crown|Jaboticaba|stem=0.66;widths0=1.18464;widths1=1.117;widths2=0.91;widths3=0.63576;widths4=0.3064;arch=0.098;forkLift=1.32;spire=0|
crown|Black Sapote|stem=0.78;widths0=1.03264;widths1=1.0673846153846154;widths2=0.95;widths3=0.6714830769230768;widths4=0.29417846153846156;arch=0.13;forkLift=1.1;spire=0|
crown|Sausage Tree|stem=0.75;widths0=1.1493333333333333;widths1=1.0424266666666666;widths2=0.85;widths3=0.5922133333333334;widths4=0.22968000000000002;arch=0.1;forkLift=0.93;spire=0|
crown|African Tulip Tree|stem=0.72;widths0=0.8075273684210527;widths1=0.9321752631578948;widths2=1;widths3=0.8097742105263157;widths4=0.4280684210526316;arch=0.15;forkLift=1.28;spire=0|
crown|Natal Mahogany|stem=0.78;widths0=1.00919;widths1=1.0545;widths2=0.95;widths3=0.68076;widths4=0.30294000000000004;arch=0.13;forkLift=1.1;spire=0|
crown|African Blackwood|stem=0.66;widths0=1.18848;widths1=1.119;widths2=0.91;widths3=0.63432;widths4=0.3048;arch=0.098;forkLift=1.32;spire=0|
crown|Leadwood|stem=0.75;widths0=0.8469123076923076;widths1=1.0800769230769232;widths2=0.83;widths3=0.83713;widths4=0.23515692307692312;arch=0.121;forkLift=0.93;spire=0|
crown|African Wild Fig|stem=0.75;widths0=1.2955555555555556;widths1=1.1133444444444445;widths2=0.85;widths3=0.5454222222222223;widths4=0.1902;arch=0.1;forkLift=0.93;spire=0|
crown|Weeping Boer-bean|stem=0.78;widths0=1.09382;widths1=1.101;widths2=0.95;widths3=0.64728;widths4=0.27132000000000006;arch=0.13;forkLift=1.1;spire=0|
crown|Shea Tree|stem=0.78;widths0=1.1327018181818183;widths1=1.1223636363636365;widths2=0.95;widths3=0.6318981818181818;widths4=0.2567927272727273;arch=0.13;forkLift=1.1;spire=0|
crown|African Locust Bean|stem=0.79;widths0=1.1866666666666665;widths1=1.0495999999999999;widths2=0.76;widths3=0.4714666666666667;widths4=0.20333333333333334;arch=0.074;forkLift=0.81;spire=0|
crown|Wild Date Plum|stem=0.94;widths0=0.7402094117647059;widths1=0.9865111764705882;widths2=1;widths3=0.6856417647058823;widths4=0.21961764705882353;arch=0.097;forkLift=0.91;spire=0|
crown|Kiaat|stem=0.85;widths0=0.9483;widths1=1.0241;widths2=0.79;widths3=0.6685;widths4=0.3094;arch=0.07;forkLift=0.75;spire=0|
crown|Cape Beech|stem=0.98;widths0=0.6779999999999999;widths1=0.8887384615384615;widths2=1;widths3=0.7925538461538463;widths4=0.2583692307692308;arch=0.049;forkLift=1.05;spire=0|
crown|African Pencil Cedar|stem=1;widths0=0.9120000000000001;widths1=1.0066666666666666;widths2=0.71;widths3=0.4072666666666666;widths4=0.0592;arch=-0.03;forkLift=0.33;spire=1;tiers=15|
crown|Tree Fuchsia|stem=0.78;widths0=1.0647;widths1=1.085;widths2=0.95;widths3=0.6588;widths4=0.2822;arch=0.13;forkLift=1.1;spire=0|
crown|Msasa|stem=0.79;widths0=1.1548571428571428;widths1=1.0343314285714285;widths2=0.76;widths3=0.47973714285714286;widths4=0.2112857142857143;arch=0.074;forkLift=0.81;spire=0|
crown|Rimu|stem=0.79;widths0=0.7353553846153846;widths1=0.9539230769230769;widths2=0.95;widths3=0.6904107692307693;widths4=0.4914692307692308;arch=0.235;forkLift=1.08;spire=0|
crown|Kahikatea|stem=0.97;widths0=0.6438;widths1=0.90695;widths2=1;widths3=0.7667999999999999;widths4=0.2938;arch=0.02;forkLift=0.65;spire=0;tiers=8|
crown|Tōtara|stem=0.87;widths0=0.9886285714285714;widths1=1.0492380952380953;widths2=0.95;widths3=0.7225790476190477;widths4=0.3606095238095238;arch=0.09;forkLift=0.9;spire=0;domed=1|
crown|Mataī|stem=0.97;widths0=0.7167060869565217;widths1=0.9547330434782608;widths2=1;widths3=0.7313321739130435;widths4=0.26818434782608697;arch=0.02;forkLift=0.65;spire=0;tiers=8|
crown|Pūriri|stem=0.75;widths0=1.2396470588235293;widths1=1.0862288235294117;widths2=0.85;widths3=0.5633129411764707;widths4=0.20529529411764708;arch=0.1;forkLift=0.93;spire=0|
crown|Karaka|stem=0.94;widths0=0.7669199999999999;widths1=1.00533;widths2=1;widths3=0.67087;widths4=0.2095;arch=0.097;forkLift=0.91;spire=0|
crown|Mountain Cabbage Tree|stem=0.7;widths0=0.5900142857142857;widths1=0.8298557142857143;widths2=1;widths3=0.8473757142857142;widths4=0.2949171428571429;arch=0.049;forkLift=1.05;spire=0;tuft=118|
crown|Kōwhai|stem=0.79;widths0=0.89892;widths1=1.054888888888889;widths2=0.95;widths3=0.6237733333333334;widths4=0.4006;arch=0.235;forkLift=1.08;spire=0|
crown|Silver Beech|stem=0.94;widths0=0.698141052631579;widths1=0.956872105263158;widths2=1;widths3=0.7089068421052631;widths4=0.23555263157894737;arch=0.097;forkLift=0.91;spire=0|
crown|Antarctic Beech|stem=0.84;widths0=1.0911911111111112;widths1=0.9566133333333334;widths2=1;widths3=0.6032977777777778;widths4=0.22424888888888891;arch=0.08;forkLift=0.56;spire=0;tiers=5|
crown|Raulí|stem=0.99;widths0=0.7306153846153847;widths1=0.9673353846153846;widths2=0.96;widths3=0.6786584615384615;widths4=0.2154276923076923;arch=0.067;forkLift=0.65;spire=0|
crown|Roble Beech|stem=0.94;widths0=0.66528;widths1=0.9337200000000001;widths2=1;widths3=0.72708;widths4=0.248;arch=0.097;forkLift=0.91;spire=0|
crown|Chilean Myrtle|stem=0.75;widths0=0.8437472727272727;widths1=1.077909090909091;widths2=0.83;widths3=0.8391027272727273;widths4=0.2363709090909091;arch=0.121;forkLift=0.93;spire=0|
crown|Chilean Hazelnut|stem=0.78;widths0=1.0173800000000002;widths1=1.059;widths2=0.95;widths3=0.6775199999999999;widths4=0.29988000000000004;arch=0.13;forkLift=1.1;spire=0|
crown|Chilean Laurel|stem=0.99;widths0=0.7254999999999999;widths1=0.9639933333333334;widths2=0.96;widths3=0.6809433333333333;widths4=0.21685999999999997;arch=0.067;forkLift=0.65;spire=0|
crown|Chilean Plum Yew|stem=0.99;widths0=1.0796470588235294;widths1=0.8526552941176471;widths2=0.61;widths3=0.3072564705882353;widths4=0.036814117647058824;arch=-0.049;forkLift=0.42;spire=1;tiers=11|
crown|Brazilian Rosewood|stem=0.99;widths0=0.7051363636363636;widths1=0.9506890909090909;widths2=0.96;widths3=0.6900390909090909;widths4=0.22256181818181817;arch=0.067;forkLift=0.65;spire=0|
crown|Silky Oak|stem=0.99;widths0=0.7268181818181818;widths1=0.9648545454545454;widths2=0.96;widths3=0.6803545454545454;widths4=0.2164909090909091;arch=0.067;forkLift=0.65;spire=0|
crown|Queensland Kauri|stem=0.97;widths0=0.6063827586206897;widths1=0.84081;widths2=1;widths3=0.8371768965517242;widths4=0.2881179310344828;arch=0.049;forkLift=1.05;spire=0;dome=0.9|
crown|Bur Oak|stem=0.71;widths0=0.88;widths1=1;widths2=0.95;widths3=0.73;widths4=0.31;arch=0.094;forkLift=0.76|
crown|Maritime Pine|stem=0.94;widths0=0.74;widths1=0.92;widths2=1;widths3=0.72;widths4=0.3;arch=-0.06;forkLift=0.9;domed=1|
crown|Coast Banksia|stem=0.74;widths0=0.82;widths1=0.93;widths2=0.8;widths3=0.61;widths4=0.24;arch=0.039;forkLift=1.16|
crown|Mopane|stem=0.62;widths0=0.94;widths1=1;widths2=0.87;widths3=0.68;widths4=0.42;arch=0.18;forkLift=0.49|
crown|Japanese Larch|stem=1;spire=1;widths0=0.96;widths1=0.84;widths2=0.61;widths3=0.35;widths4=0.055;arch=-0.15;forkLift=1.38|
crown|Humboldt Willow|stem=0.86;widths0=0.69;widths1=0.94;widths2=0.88;widths3=0.65;widths4=0.18;arch=0.21;forkLift=0.58|
crown|Sitka Spruce|stem=1;widths0=0.89;widths1=0.96;widths2=0.66;widths3=0.35;widths4=0.052;arch=-0.21;forkLift=1.14;spire=1|
crown|Western Hemlock|stem=0.99;widths0=1;widths1=0.84;widths2=0.58;widths3=0.38;widths4=0.08;arch=-0.25;forkLift=1.05;spire=1|
crown|White Oak|stem=0.69;widths0=0.94;widths1=1;widths2=0.93;widths3=0.76;widths4=0.36;arch=0.13;forkLift=0.61;spire=0|
crown|Shagbark Hickory|stem=0.83;widths0=0.73;widths1=0.94;widths2=1;widths3=0.71;widths4=0.21;arch=0.14;forkLift=0.92;spire=0|
crown|European Aspen|stem=0.89;widths0=0.62;widths1=0.9;widths2=0.95;widths3=0.69;widths4=0.22;arch=0.09;forkLift=1.17;spire=0|
crown|Downy Birch|stem=0.86;widths0=0.88;widths1=0.99;widths2=0.78;widths3=0.57;widths4=0.21;arch=0.09;forkLift=0.79;spire=0|
crown|European Silver Fir|stem=1;widths0=0.95;widths1=0.96;widths2=0.76;widths3=0.59;widths4=0.26;arch=-0.09;forkLift=1.28;spire=1|
crown|Sycamore Maple|stem=0.72;widths0=0.81;widths1=1;widths2=0.91;widths3=0.68;widths4=0.32;arch=0.07;forkLift=0.86;spire=0|
crown|Holm Oak|stem=0.64;widths0=0.87;widths1=1;widths2=0.95;widths3=0.77;widths4=0.45;arch=0.13;forkLift=0.66;spire=0;dome=1|
crown|Aleppo Pine|stem=0.88;widths0=0.66;widths1=0.92;widths2=1;widths3=0.88;widths4=0.52;arch=0.04;forkLift=0.78;spire=0;tiers=6;domed=1|
crown|Japanese Cedar|stem=1;widths0=0.99;widths1=0.82;widths2=0.56;widths3=0.32;widths4=0.045;arch=-0.08;forkLift=1.35;spire=1|
crown|Japanese Beech|stem=0.75;widths0=0.85;widths1=1;widths2=0.94;widths3=0.77;widths4=0.3;arch=0.09;forkLift=0.82;spire=0|
crown|Yellow Box|stem=0.74;widths0=0.79;widths1=0.88;widths2=1;widths3=0.74;widths4=0.39;arch=0.19;forkLift=0.64;spire=0|
crown|Blakely’s Red Gum|stem=0.68;widths0=0.89;widths1=1;widths2=0.88;widths3=0.72;widths4=0.46;arch=0.15;forkLift=0.53;spire=0|
crown|Sweet Thorn|stem=0.57;widths0=0.75;widths1=1;widths2=0.96;widths3=0.77;widths4=0.48;arch=0.22;forkLift=0.42;spire=0|
crown|White Karee|stem=0.61;widths0=0.9;widths1=1;widths2=0.94;widths3=0.74;widths4=0.32;arch=0.25;forkLift=0.38;spire=0|
crown|Yellow Ipê|stem=0.72;widths0=0.73;widths1=0.92;widths2=1;widths3=0.72;widths4=0.29;arch=0.14;forkLift=0.91;spire=0|
crown|Pau-terra|stem=0.68;widths0=0.88;widths1=0.97;widths2=0.9;widths3=0.57;widths4=0.34;arch=0.07;forkLift=0.63;spire=0|
crown|Valley Oak|stem=0.6;widths0=1;widths1=0.96;widths2=0.83;widths3=0.76;widths4=0.41;arch=0.23;forkLift=0.44;spire=0|
crown|Gray Pine|stem=0.85;widths0=0.74;widths1=1;widths2=0.9;widths3=0.75;widths4=0.4;arch=-0.1;forkLift=1.04;spire=0;domed=1|
crown|Longleaf Pine|stem=0.96;widths0=0.66;widths1=0.92;widths2=1;widths3=0.8;widths4=0.42;arch=0.02;forkLift=0.5;spire=0;tiers=7|
crown|Water Oak|stem=0.76;widths0=0.68;widths1=0.94;widths2=1;widths3=0.81;widths4=0.37;arch=0.12;forkLift=0.78;spire=0|
crown|Flowering Dogwood|stem=0.72;widths0=0.73;widths1=1;widths2=0.93;widths3=0.75;widths4=0.39;arch=0.085;forkLift=0.55;spire=0;tiers=5|
crown|Sweetbay Magnolia|stem=0.84;widths0=0.61;widths1=0.96;widths2=0.97;widths3=0.66;widths4=0.28;arch=0.03;forkLift=1.09;spire=0|
crown|Eastern Hemlock|stem=1;widths0=0.92;widths1=1;widths2=0.73;widths3=0.41;widths4=0.074;arch=-0.31;forkLift=0.86;spire=1;tiers=11|
crown|American Basswood|stem=0.83;widths0=0.68;widths1=0.94;widths2=1;widths3=0.68;widths4=0.21;arch=0.12;forkLift=0.91;spire=0|
crown|Kentucky Coffeetree|stem=0.7;widths0=0.69;widths1=1;widths2=0.81;widths3=0.86;widths4=0.43;arch=0.084;forkLift=1.31;spire=0|
crown|American Hophornbeam|stem=0.8;widths0=0.87;widths1=1;widths2=0.93;widths3=0.69;widths4=0.31;arch=0.065;forkLift=0.88;spire=0|
crown|Ponderosa Pine|stem=0.97;widths0=0.81;widths1=0.96;widths2=0.68;widths3=0.48;widths4=0.18;arch=-0.12;forkLift=1.24;spire=1;tiers=8|
crown|Subalpine Fir|stem=1;widths0=0.98;widths1=0.82;widths2=0.58;widths3=0.29;widths4=0.032;arch=-0.04;forkLift=1.36;spire=1;tiers=15|
crown|Rocky Mountain Juniper|stem=0.95;widths0=0.81;widths1=0.95;widths2=0.74;widths3=0.61;widths4=0.2;arch=0.028;forkLift=1.47;spire=1|
crown|Boxelder|stem=0.63;widths0=0.97;widths1=0.82;widths2=1;widths3=0.77;widths4=0.43;arch=0.17;forkLift=0.74;spire=0|
crown|European Rowan|stem=0.79;widths0=0.61;widths1=0.96;widths2=0.99;widths3=0.73;widths4=0.31;arch=0.052;forkLift=1.08;spire=0|
crown|Field Maple|stem=0.69;widths0=0.83;widths1=1;widths2=0.92;widths3=0.78;widths4=0.42;arch=0.128;forkLift=0.79;spire=0|
crown|Common Hawthorn|stem=0.62;widths0=0.82;widths1=0.97;widths2=0.88;widths3=0.73;widths4=0.37;arch=0.116;forkLift=0.74;spire=0|
crown|White Willow|stem=0.68;widths0=0.87;widths1=0.94;widths2=1;widths3=0.79;widths4=0.41;arch=0.26;forkLift=0.66;spire=0|
crown|Oriental Plane|stem=0.74;widths0=0.976;widths1=0.84;widths2=1;widths3=0.71;widths4=0.38;arch=0.157;forkLift=0.82;spire=0|
crown|Carob|stem=0.74;widths0=0.91;widths1=1;widths2=0.93;widths3=0.81;widths4=0.49;arch=0.1;forkLift=0.42;spire=0;dome=1|
crown|European Nettle Tree|stem=0.74;widths0=0.74;widths1=0.986;widths2=1;widths3=0.776;widths4=0.313;arch=0.19;forkLift=0.764;spire=0|
crown|Strawberry Tree|stem=0.646;widths0=0.93;widths1=0.91;widths2=0.98;widths3=0.716;widths4=0.396;arch=0.089;forkLift=0.84;spire=0|
crown|Katsura|stem=0.9;widths0=0.71;widths1=0.94;widths2=0.93;widths3=0.61;widths4=0.15;arch=0.05;forkLift=1.26;spire=0|
crown|Hinoki Cypress|stem=1;widths0=0.98;widths1=0.83;widths2=0.74;widths3=0.427;widths4=0.109;arch=-0.106;forkLift=1.18;spire=1;tiers=9|
crown|Chinese Pistache|stem=0.68;widths0=0.78;widths1=0.97;widths2=0.96;widths3=0.77;widths4=0.36;arch=0.12;forkLift=0.84;spire=0|
crown|Kousa Dogwood|stem=0.728;widths0=0.89;widths1=1;widths2=0.87;widths3=0.71;widths4=0.363;arch=0.097;forkLift=0.73;spire=0;tiers=6|
crown|Himalayan Blue Pine|stem=0.99;widths0=0.88;widths1=1;widths2=0.64;widths3=0.386;widths4=0.096;arch=-0.263;forkLift=0.88;spire=1;tiers=9|
crown|West Himalayan Spruce|stem=1;widths0=0.98;widths1=0.914;widths2=0.639;widths3=0.34;widths4=0.072;arch=-0.36;forkLift=0.46;spire=1;tiers=13|
crown|Himalayan Horse Chestnut|stem=0.79;widths0=0.78;widths1=0.935;widths2=1;widths3=0.737;widths4=0.308;arch=0.183;forkLift=0.794;spire=0|
crown|Indian Rosewood|stem=0.715;widths0=0.92;widths1=0.853;widths2=1;widths3=0.679;widths4=0.349;arch=0.17;forkLift=0.94;spire=0|
crown|Sydney Red Gum|stem=0.62;widths0=0.87;widths1=0.975;widths2=0.77;widths3=0.844;widths4=0.441;arch=0.153;forkLift=0.67;spire=0|
crown|Mountain Ash Eucalypt|stem=0.94;widths0=0.69;widths1=1;widths2=0.813;widths3=0.74;widths4=0.288;arch=0.098;forkLift=0.78;spire=0|
crown|Broad-leaved Paperbark|stem=0.816;widths0=0.78;widths1=0.918;widths2=1;widths3=0.63;widths4=0.37;arch=0.079;forkLift=1.03;spire=0|
crown|Illawarra Flame Tree|stem=0.831;widths0=0.73;widths1=0.971;widths2=0.91;widths3=0.641;widths4=0.281;arch=0.094;forkLift=1.02;spire=0|
crown|Cape Chestnut|stem=0.722;widths0=0.743;widths1=0.99;widths2=0.94;widths3=0.81;widths4=0.398;arch=0.136;forkLift=0.77;spire=0|
crown|Real Yellowwood|stem=0.798;widths0=0.81;widths1=0.893;widths2=1;widths3=0.699;widths4=0.381;arch=0.084;forkLift=0.724;spire=0|
crown|Wild Plum|stem=0.704;widths0=0.89;widths1=0.945;widths2=0.98;widths3=0.728;widths4=0.46;arch=0.119;forkLift=0.63;spire=0|
crown|Camel Thorn|stem=0.517;widths0=1;widths1=0.95;widths2=0.83;widths3=0.77;widths4=0.51;arch=0.247;forkLift=0.31;spire=0;dome=0.6|
crown|Coihue|stem=0.91;widths0=1;widths1=0.91;widths2=0.732;widths3=0.65;widths4=0.24;arch=0.041;forkLift=0.5;spire=0;tiers=5;dome=0.9|
crown|Patagonian Cypress|stem=0.991;widths0=0.814;widths1=0.971;widths2=0.786;widths3=0.522;widths4=0.123;arch=-0.105;forkLift=0.614;spire=1|
crown|Chilean Cedar|stem=0.979;widths0=0.825;widths1=0.946;widths2=0.745;widths3=0.489;widths4=0.114;arch=-0.052;forkLift=1.272;spire=1|
crown|Winter’s Bark|stem=0.93;widths0=0.95;widths1=1;widths2=0.8;widths3=0.5;widths4=0.16;arch=0.05;forkLift=0.8;spire=0;dome=0.9|
crown|Northern White Cedar|stem=0.98;widths0=0.93;widths1=1;widths2=0.78;widths3=0.49;widths4=0.06;arch=0.13;forkLift=0.2;spire=0;tiers=5|
crown|Pagoda Dogwood|stem=0.98;widths0=0.98;widths1=1;widths2=0.86;widths3=0.81;widths4=0.52;arch=-0.06;forkLift=0.32;spire=0;tiers=5|
crown|Serviceberry|stem=0.039;widths0=0.61;widths1=0.83;widths2=1;widths3=0.91;widths4=0.51;arch=0.19;forkLift=1.22;spire=0|
crown|Staghorn Sumac|stem=0.036;widths0=0.95;widths1=1;widths2=0.89;widths3=0.74;widths4=0.43;arch=-0.22;forkLift=1.37;spire=0|
crown|Black Cherry|stem=0.91;widths0=0.74;widths1=1;widths2=0.96;widths3=0.88;widths4=0.48;arch=0.105;forkLift=0.85;spire=0|
crown|Scots Pine|stem=0.94;widths0=0.62;widths1=0.82;widths2=1;widths3=0.9;widths4=0.5;arch=0.02;forkLift=0.4;tiers=5;domed=1|
crown|Wollemi Pine|stem=1;widths0=0.73;widths1=0.97;widths2=1;widths3=0.72;widths4=0.09;arch=-0.185;forkLift=0.33;spire=1;tiers=12|
crown|Bunya Pine|stem=0.96;widths0=1.02;widths1=1.06;widths2=1;widths3=0.86;widths4=0.5;arch=0.07;forkLift=0.3;domed=1;dome=0.5;spire=1;tiers=13|
crown|Cedar of Lebanon|stem=0.91;widths0=1;widths1=0.94;widths2=0.86;widths3=0.63;widths4=0.34;arch=0.055;forkLift=0.49;domed=1;tiers=5;spire=1|
crown|Australian Boab|stem=0.665;widths0=0.92;widths1=1;widths2=0.78;widths3=0.63;widths4=0.26;arch=0.054;forkLift=1.42|
crown|Tasmanian Blue Gum|stem=0.94;widths0=0.83;widths1=0.97;widths2=0.92;widths3=0.66;widths4=0.21;arch=0.112;forkLift=0.75|
crown|Desert Oak|stem=0.86;widths0=0.85;widths1=1;widths2=0.9;widths3=0.7;widths4=0.35;arch=0.1;forkLift=0.8;dome=0.85;curtain=0.36|
crown|Horse Chestnut|stem=0.83;widths0=0.82;widths1=1;widths2=0.94;widths3=0.75;widths4=0.46;arch=0.17;forkLift=0.93|
crown|English Holly|stem=0.96;widths0=0.86;widths1=1;widths2=0.87;widths3=0.59;widths4=0.16;arch=0.089;forkLift=0.79|
crown|White Poplar|stem=0.93;widths0=0.64;widths1=0.84;widths2=0.97;widths3=0.69;widths4=0.19;arch=0.118;forkLift=0.87|
crown|American Elm|stem=0.68;widths0=0.93;widths1=1;widths2=0.87;widths3=0.64;widths4=0.33;arch=0.19;forkLift=0.56;dome=0.2|
crown|Black Walnut|stem=0.83;widths0=0.78;widths1=1;widths2=0.86;widths3=0.58;widths4=0.19;arch=0.051;forkLift=0.82|
crown|Eastern Cottonwood|stem=0.91;widths0=0.61;widths1=0.96;widths2=0.86;widths3=0.51;widths4=0.17;arch=0.085;forkLift=0.9|
crown|Western Redcedar|stem=0.99;widths0=0.99;widths1=0.83;widths2=0.59;widths3=0.31;widths4=0.025;arch=-0.11;forkLift=0.47;spire=1|
crown|Giant Sequoia|stem=0.98;widths0=0.75;widths1=0.96;widths2=0.92;widths3=0.58;widths4=0.105;arch=-0.07;forkLift=0.9;spire=1|
crown|English Yew|stem=0.79;widths0=1;widths1=0.88;widths2=0.72;widths3=0.53;widths4=0.25;arch=-0.045;forkLift=0.62|
crown|Sweet Chestnut|stem=0.72;widths0=0.86;widths1=1;widths2=0.93;widths3=0.68;widths4=0.29;arch=0.076;forkLift=0.86|
crown|Small-leaved Lime|stem=0.92;widths0=0.86;widths1=1;widths2=0.81;widths3=0.58;widths4=0.14;arch=0.052;forkLift=0.68|
crown|Japanese Zelkova|stem=0.62;widths0=1;widths1=0.91;widths2=0.76;widths3=0.58;widths4=0.34;arch=0.105;forkLift=0.76|
crown|Dawn Redwood|stem=0.99;widths0=1;widths1=0.79;widths2=0.55;widths3=0.25;widths4=0.01;arch=-0.035;forkLift=1.12;spire=1|
crown|Neem|stem=0.7;widths0=0.89;widths1=1;widths2=0.91;widths3=0.61;widths4=0.32;arch=0.09;forkLift=0.58|
crown|African Mahogany|stem=0.81;widths0=0.96;widths1=1;widths2=0.87;widths3=0.56;widths4=0.24;arch=0.097;forkLift=0.49|
crown|Outeniqua Yellowwood|stem=0.9;widths0=0.64;widths1=0.94;widths2=1;widths3=0.73;widths4=0.21;arch=0.016;forkLift=0.78|
crown|Jarrah|stem=0.83;widths0=0.78;widths1=1;widths2=0.88;widths3=0.69;widths4=0.32;arch=0.061;forkLift=0.8|
crown|Rubber Tree|stem=0.88;widths0=0.72;widths1=1;widths2=0.95;widths3=0.73;widths4=0.28;arch=0.025;forkLift=0.69|
broadleaf|English Oak|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Northern Red Oak|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Cork Oak|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Bur Oak|lower=1.11;upper=0.94;fork=0.81;tip=0.21|
broadleaf|European Beech|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|American Beech|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
broadleaf|Lenga Beech|lower=1.11;upper=0.94;fork=0.81;tip=0.21|
broadleaf|European Hornbeam|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Sweet Chestnut|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Black Alder|lower=1.33;upper=0.8;fork=0.63;tip=0.14|
broadleaf|Red Maple|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Japanese Maple|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
broadleaf|Sugar Maple|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Silver Maple|lower=1.12;upper=1.16;fork=0.77;tip=-0.36|
broadleaf|Paperbark Maple|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|American Sycamore|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Sweetgum|lower=1.33;upper=0.8;fork=0.63;tip=0.14|
broadleaf|American Tulip Tree|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Sassafras|lower=1.11;upper=0.94;fork=0.81;tip=0.21|
broadleaf|Breadfruit|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Golden Ash|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Weeping Willow|lower=1.08;upper=1.05;fork=0.92;tip=-0.1|
broadleaf|Black Tupelo|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
broadleaf|American Elm|lower=0.89;upper=1.29;fork=1.08;tip=-0.19|
broadleaf|Black Walnut|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Eastern Cottonwood|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Small-leaved Lime|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Japanese Zelkova|lower=0.89;upper=1.29;fork=1.08;tip=-0.19|
)CAT",
        R"CAT(broadleaf|Tibetan Cherry|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|American Persimmon|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Indian Banyan|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
broadleaf|Moreton Bay Fig|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Sacred Fig|lower=1.12;upper=1.16;fork=0.77;tip=-0.36|
broadleaf|Fiddle-leaf Fig|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Sweet Orange|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Apple Tree|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Mango|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Eastern Redbud|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Southern Magnolia|lower=1.33;upper=0.8;fork=0.63;tip=0.14|
broadleaf|Himalayan Rhododendron|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Orchid Tree|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Flat-top Acacia|lower=1.08;upper=0.96;fork=0.99;tip=0.09|
broadleaf|African Baobab|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Mediterranean Olive|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Silk Floss Tree|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Marula|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Grandidier’s Baobab|lower=1.12;upper=1.19;fork=0.89;tip=0.07|
broadleaf|Blue Palo Verde|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Fever Tree|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Desert Ironwood|lower=1.11;upper=0.94;fork=0.81;tip=0.21|
broadleaf|Argan Tree|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Mopane|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Royal Poinciana|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
broadleaf|Golden Chain Tree|lower=1.12;upper=1.16;fork=0.77;tip=-0.36|
broadleaf|Persian Silk Tree|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
broadleaf|Loop-root Mangrove|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Tualang|lower=1.24;upper=1.11;fork=0.91;tip=0.13|
broadleaf|Andean Polylepis|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Neem|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|African Mahogany|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Silver Wattle|lower=1.11;upper=0.94;fork=0.81;tip=0.21|
broadleaf|River Red Gum|lower=1.1;upper=1.13;fork=0.74;tip=-0.17|
broadleaf|Rainbow Eucalyptus|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Snow Gum|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
broadleaf|Mugga Ironbark|lower=1.11;upper=0.94;fork=0.81;tip=0.21|
broadleaf|Red Stringybark|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Scribbly Gum|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Spotted Gum|lower=0.89;upper=1.29;fork=1.08;tip=-0.19|
broadleaf|Manna Gum|lower=1.12;upper=1.16;fork=0.77;tip=-0.36|
broadleaf|Coast Banksia|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Old Man Banksia|lower=1.16;upper=1.16;fork=0.7;tip=0.035|
broadleaf|Pōhutukawa|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
broadleaf|Golden Wattle|lower=1.12;upper=1.16;fork=0.77;tip=-0.36|
broadleaf|Chilean Firebush|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Tawa|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Lilly Pilly|lower=1.33;upper=0.8;fork=0.63;tip=0.14|
broadleaf|Lancewood|lower=1.03;upper=1.12;fork=0.82;tip=-0.29|
broadleaf|Surinam Cherry|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Common Box|lower=1.21;upper=1.05;fork=0.76;tip=-0.08|
broadleaf|Rosemary|lower=1.1;upper=1.18;fork=0.92;tip=0.06|
broadleaf|Big Sagebrush|lower=1.11;upper=0.94;fork=0.81;tip=0.21|
broadleaf|Dwarf Birch|lower=1.21;upper=0.95;fork=0.59;tip=-0.18|
aussieForm|River Red Gum|arms=5;height=0.78;reach=0.64;drop=0.28;bend=0.94;adultLength=0.19|
aussieForm|Snow Gum|arms=3;height=0.69;reach=0.46;drop=0.14;bend=1.26;basal=1;adultLength=0.15|
aussieForm|Jarrah|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.13|
aussieForm|Yellow Box|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.11|
aussieForm|Blakely’s Red Gum|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.15|
aussieForm|Sydney Red Gum|arms=4;height=0.72;reach=0.5;drop=0.24;bend=1.19;adultLength=0.15|
aussieForm|Mountain Ash Eucalypt|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.17|
aussieForm|Ghost Gum|arms=3;height=0.79;reach=0.51;drop=0.21;bend=0.66;adultLength=0.12|
aussieForm|Red Mallee|arms=7;height=0.69;reach=0.72;drop=0.25;bend=0.66;basal=1;adultLength=0.1|
aussieForm|Tasmanian Blue Gum|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.24|
aussieForm|Mugga Ironbark|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.12|
aussieForm|Red Stringybark|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.13|
aussieForm|Scribbly Gum|arms=4;height=0.72;reach=0.5;drop=0.24;bend=1.19;adultLength=0.15|
aussieForm|Spotted Gum|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.17|
aussieForm|Manna Gum|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.17|
aussieForm|Alpine Ash|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.17|
aussieForm|Karri|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.13|
aussieForm|Messmate|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.16|
aussieForm|Blackbutt|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.15|
aussieForm|Tallowwood|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.12|
aussieForm|Sydney Blue Gum|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.16|
aussieForm|Grey Ironbark|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.13|
aussieForm|Broad-leaved Ironbark|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.13|
aussieForm|Yellow Gum|arms=5;height=0.73;reach=0.55;drop=0.21;bend=1;adultLength=0.15|
aussieForm|Candlebark|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.13|
aussieForm|Mountain Grey Gum|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.16|
aussieForm|Swamp Gum|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.12|
aussieForm|Black Box|arms=4;height=0.72;reach=0.5;drop=0.24;bend=1.19;adultLength=0.14|
aussieForm|White Box|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.14|
aussieForm|Grey Box|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.12|
aussieForm|Forest Red Gum|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.17|
aussieForm|Rose Gum|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.17|
aussieForm|Mountain Gum|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.15|
aussieForm|Brown Stringybark|arms=4;height=0.72;reach=0.5;drop=0.24;bend=1.19;adultLength=0.13|
aussieForm|Narrow-leaved Peppermint|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.12|
aussieForm|Broad-leaved Peppermint|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.14|
aussieForm|Red Tingle|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.11|
aussieForm|Wandoo|arms=4;height=0.72;reach=0.5;drop=0.24;bend=1.19;adultLength=0.12|
aussieForm|Coral Gum|arms=5;height=0.74;reach=0.43;drop=0.22;bend=0.55;fill=1;adultLength=0.12|
aussieForm|Salmon Gum|arms=4;height=0.8;reach=0.52;drop=0.13;bend=0.61;adultLength=0.1|
aussieForm|Sugar Gum|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39;adultLength=0.12|
aussieForm|Red Flowering Gum|arms=5;height=0.78;reach=0.41;drop=0.35;bend=0.76;fill=1;adultLength=0.15|
aussieForm|Lemon-scented Gum|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.17|
aussieForm|Red Bloodwood|arms=4;height=0.78;reach=0.49;drop=0.23;bend=0.8;adultLength=0.14|
aussieForm|Marri|arms=5;height=0.73;reach=0.55;drop=0.21;bend=1;adultLength=0.15|
aussieForm|Dwarf Apple|arms=5;height=0.71;reach=0.42;drop=0.18;bend=0.68;basal=1;fill=1;adultLength=0.1|
aussieForm|Rough-barked Apple|arms=5;height=0.73;reach=0.55;drop=0.21;bend=1;adultLength=0.14|
aussieForm|Yellow Tingle|arms=3;height=0.865;reach=0.38;drop=0.175;bend=0.24;adultLength=0.11|
aussieForm|Moreton Bay Fig|arms=6;height=0.71;reach=0.55;drop=0.33;bend=0.69;fill=1|
aussieForm|Golden Wattle|arms=5;height=0.74;reach=0.43;drop=0.22;bend=0.55;fill=1|
aussieForm|Coast Banksia|arms=5;height=0.74;reach=0.43;drop=0.22;bend=0.55;fill=1|
aussieForm|Broad-leaved Paperbark|arms=3;height=0.82;reach=0.32;drop=0.13;bend=0.48;fill=1|
aussieForm|Illawarra Flame Tree|arms=5;height=0.74;reach=0.43;drop=0.22;bend=0.55;fill=1|
aussieForm|Mulga|arms=4;height=0.7;reach=0.41;drop=0.15;bend=0.54;fill=1|
aussieForm|Australian Boab|arms=4;height=0.61;reach=0.48;drop=0.1;bend=0.94|
aussieForm|Old Man Banksia|arms=4;height=0.72;reach=0.47;drop=0.21;bend=1.14;fill=1|
aussieForm|Lilly Pilly|arms=5;height=0.74;reach=0.43;drop=0.22;bend=0.55;fill=1|
aussieForm|Silver Wattle|arms=5;height=0.74;reach=0.43;drop=0.22;bend=0.55;fill=1|
aussieForm|Coastal Tea Tree|arms=4;height=0.64;reach=0.51;drop=0.18;bend=1.4;basal=1;fill=1|
aussieForm|Narrow-leaved Paperbark|arms=5;height=0.71;reach=0.42;drop=0.18;bend=0.68;basal=1;fill=1|
aussieForm|Silky Oak|arms=3;height=0.825;reach=0.42;drop=0.21;bend=0.39|
aussieForm|Firewood Banksia|arms=5;height=0.74;reach=0.43;drop=0.22;bend=0.55;fill=1|
aussieForm|Blackwood|arms=5;height=0.74;reach=0.43;drop=0.22;bend=0.55;fill=1|
profileExtra|Durian|acuminate=0.42|
profileExtra|Rambutan|slender=0.283;stagger=0.089|
profileExtra|Lychee|slender=0.33;stagger=0.14;curve=0.32;curve=0.32|
profileExtra|Longan|slender=0.277;stagger=0.096;curve=0.19;curve=0.19|
profileExtra|Tamarind|twigs=2.6|
profileExtra|Carob|twigs=2;slender=0.4;petiolule=0.05;lastPair=0.8|
profileExtra|Long-tail Cassia|slender=0.394|
profileExtra|Sausage Tree|slender=0.363|
profileExtra|European Rowan|slender=0.4|
profileExtra|American Mountain Ash|slender=0.308|
profileExtra|Longstalk Holly|acuminate=0.212|axillary=longstalk
profileExtra|Peruvian Pepper Tree|slender=0.302;terminalWidth=0.122;curve=0.254;curve=0.254|
profileExtra|Bushveld Red Balloon|slender=0.205|
profileExtra|Kiaat|slender=0.334;stagger=0.221|
profileExtra|Round-leaved Bloodwood|slender=0.42;butterfly=1;firstPair=0.22;lastPair=0.58;terminalWidth=0.31|
profileExtra|African Baobab|petiolule=0.045;fingerWidth=0.84|
profileExtra|Tītoki|slender=0.25;terminalWidth=0.13;stagger=0.4;leafletWidth=0.34|
profileExtra|Whau|acuminate=0.24|
flowerExtra|Whau|petals=5;wide=0.5;cup=0.22;fold=0.3;bossSize=0.2;stamen=0.34;stamenSpread=0.34;rise=0.2;stamens0=6;stamens1=30|style=round;boss=#e8c33c;filament=#f6e9a0;anther=#e9b92e
profileExtra|Māhoe|acuminate=0.15|
)CAT",
    };
    const unsigned kCrownTableChunkCount =
        sizeof(kCrownTableChunks) / sizeof(kCrownTableChunks[0]);

}  // namespace engine::proctree::detail
