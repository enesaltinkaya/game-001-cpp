// Generated file - do not edit by hand.
//
// Source: ProcThreeTree v2.27.0 (commit 1f01a078431417b9f16c0e23292354a81f133fa9),
// https://github.com/SamG-Coder/ProcThreeTree, MIT license, (c) 2026 SamG-Coder.
//
// Plant data tables for the tussock / meadow family, dumped from
// plants/meadow.js (habits, meadowGrasses), plants/seed-heads.js (seedHeads,
// leafyShoots, tussocks).  One record per line:
//   table|name|numbers|strings
// with k=v pairs separated by ';' (JS arrays as k.0,k.1; booleans as 1/0).
// Decoded by ProcThreeTreeMeadow.cpp.

#include "procedural/tree/ProcThreeTreeInternal.h"

namespace engine::proctree::detail {

    const char* const kPlantTableChunks[] = {
        R"CAT(leafyShoot|Amur Silvergrass|shoots=27;tall.0=0.5;tall.1=0.74;tilt=0.09;leaves=8;from=0.1;leaf.0=0.32;leaf.1=0.0062;leaf.2=0.75;angle=0.62;stem=0.0032;root=0.36|
leafyShoot|Basketgrass|shoots=34;runner=0.86;tall.0=0.4;tall.1=0.68;tilt=0.85;leaves=7;from=0.05;leaf.0=0.25;leaf.1=0.021;leaf.2=0.3;angle=1.1;stem=0.0034;shape=0.62;wave=0.12|
leafyShoot|Beach Spinifex|shoots=48;runner=0.92;tuft=4;tall.0=0.1;tall.1=0.2;tilt=0.5;leaves=9;from=0;leaf.0=0.78;leaf.1=0.0058;leaf.2=0.5;angle=0.5;stem=0.005;ropes=0.0036;shape=0.26;light=1.4;old=0.06|
leafyShoot|Big Bluestem|shoots=12;tall.0=0.42;tall.1=0.62;tilt=0.12;leaves=5;from=0.1;leaf.0=0.28;leaf.1=0.0042;leaf.2=0.8;angle=0.6;stem=0.0022;root=0.3;tufted=0.8|
leafyShoot|Common Reed|shoots=17;tall.0=0.66;tall.1=0.86;tilt=0.06;leaves=9;from=0.2;leaf.0=0.21;leaf.1=0.0062;leaf.2=0.3;angle=0.72;stem=0.0036;root=0.34|
leafyShoot|Echinolaena inflexa|shoots=52;tall.0=0.42;tall.1=0.84;tilt=0.42;leaves=7;from=0.12;leaf.0=0.17;leaf.1=0.0115;leaf.2=0.12;angle=0.95;stem=0.0028;root=0.62|
leafyShoot|Frost Grass|shoots=18;tall.0=0.6;tall.1=0.82;tilt=0.13;leaves=7;from=0.08;leaf.0=0.25;leaf.1=0.0085;leaf.2=0.3;angle=1.12;stem=0.0026;root=0.26|
leafyShoot|Kuma Bamboo|shoots=27;tall.0=0.42;tall.1=0.84;tilt=0.16;leaves=7;from=0.06;fan=1;leaf.0=0.33;leaf.1=0.023;leaf.2=0.24;angle=1.02;stem=0.0028;root=0.6;shape=0.45;light=1.3|margin=#fffbe6
leafyShoot|Molasses Grass|shoots=46;tall.0=0.4;tall.1=0.78;tilt=0.52;leaves=6;from=0.12;leaf.0=0.21;leaf.1=0.0072;leaf.2=0.4;angle=0.9;stem=0.0022;root=0.6;tufted=0.25|
leafyShoot|Seashore Dropseed|shoots=38;runner=0.88;tall.0=0.42;tall.1=0.8;tilt=0.16;leaves=7;from=0.1;leaf.0=0.25;leaf.1=0.0066;leaf.2=0.08;angle=0.72;stem=0.003|
leafyShoot|Seashore Paspalum|shoots=60;runner=0.92;tall.0=0.24;tall.1=0.52;tilt=0.45;leaves=7;from=0.1;leaf.0=0.34;leaf.1=0.0075;leaf.2=0.12;angle=0.72;stem=0.0052|
leafyShoot|Stinkgrass|shoots=20;tall.0=0.42;tall.1=0.8;tilt=0.72;leaves=4;from=0.1;leaf.0=0.3;leaf.1=0.0068;leaf.2=0.4;angle=0.7;stem=0.0034;root=0.12;tufted=0.35|
leafyShoot|Water Paspalum|shoots=26;runner=0.92;tall.0=0.4;tall.1=0.72;tilt=0.45;leaves=7;from=0.16;leaf.0=0.36;leaf.1=0.0145;leaf.2=0.4;angle=0.9;stem=0.0058;ropes=0.0042|
leafyShoot|West Indian Marsh Grass|shoots=34;tall.0=0.6;tall.1=0.86;tilt=0.3;leaves=7;from=0.2;leaf.0=0.27;leaf.1=0.0135;leaf.2=0.4;angle=0.72;stem=0.0052;root=0.55|
leafyShoot|Wood Millet|shoots=15;tall.0=0.4;tall.1=0.7;tilt=0.2;leaves=4;from=0.18;leaf.0=0.3;leaf.1=0.0076;leaf.2=0.75;angle=0.75;stem=0.0026;root=0.4;tufted=0.42|
meadowGrass|Aristida laevis|height=0.972;spread=0.419;count=359;size=0.0054;rise=0.761;arch=0.113;heads=25;panicle=0.296;seed=655460|leaf=#827739;tips=#c2a06b;form=featherAwn
meadowGrass|Aristida rufescens|height=1.153;spread=0.339;count=416;size=0.0054;rise=0.547;arch=0.146;heads=34;panicle=0.238;seed=671672|leaf=#837e32;tips=#dcb677;form=featherAwn
meadowGrass|Bahia Grass|height=0.418;spread=0.711;count=396;size=0.012;rise=0.54;arch=0.138;heads=16;panicle=0.179;seed=654881|leaf=#688238;tips=#745431;form=carpet
meadowGrass|Black Speargrass|height=0.984;spread=0.476;count=319;size=0.0071;rise=0.678;arch=0.178;heads=32;panicle=0.271;seed=672637|leaf=#798043;tips=#674324;form=featherAwn
meadowGrass|Blanket Grass|height=0.209;spread=0.787;count=181;size=0.025;rise=0.434;arch=0.168;heads=11;panicle=0.236;seed=626124|leaf=#5d8836;tips=#b7ac69;form=carpet
meadowGrass|Blue Fescue|height=0.36;spread=0.74;count=740;size=0.0054;rise=0.68;arch=0.067;heads=14;panicle=0.193|leaf=#769ba3;tips=#d8c898;form=fine
meadowGrass|Bohemian Sedge|height=0.267;spread=0.72;count=86;size=0.0051;rise=0.52;arch=0.143;heads=8;panicle=0.084;seed=762961;tuft=1|leaf=#8aaa39;tips=#c0bf3f;form=digits
meadowGrass|Brownseed Paspalum|height=0.907;spread=0.435;count=318;size=0.0091;rise=0.582;arch=0.171;heads=21;panicle=0.238;seed=644073|leaf=#637532;tips=#705134;form=paspalum
meadowGrass|Cheatgrass|height=0.52;spread=0.54;count=202;size=0.0081;rise=0.56;arch=0.187;heads=18;panicle=0.276|leaf=#978345;tips=#bd8154;form=drooping
meadowGrass|Chinese Feather Grass|height=0.906;spread=0.411;count=362;size=0.0052;rise=0.597;arch=0.153;heads=23;panicle=0.233;seed=624580|leaf=#798048;tips=#dcc195;form=featherAwn
meadowGrass|Chinese Silver Grass|height=1.85;spread=0.61;count=272;size=0.0109;rise=0.76;arch=0.27;heads=19;panicle=0.205|leaf=#55773b;tips=#f0dcc5;form=fan
meadowGrass|Cock's-Foot|height=0.94;spread=0.414;count=197;size=0.0064;rise=0.49;arch=0.133;heads=10;panicle=0.174;seed=749451;tuft=1|leaf=#68905e;tips=#a49179;form=cocksfoot
meadowGrass|Cogon Grass|height=0.934;spread=0.29;count=311;size=0.0128;rise=0.819;arch=0.084;heads=19;panicle=0.201;seed=671865|leaf=#689132;tips=#f0e8d3;form=silk
meadowGrass|Common Bent|height=0.514;spread=0.502;count=269;size=0.0034;rise=0.337;arch=0.091;heads=16;panicle=0.262;seed=753504;tuft=1|leaf=#788e38;tips=#976078;form=bent
meadowGrass|Common Bristle Grass|height=1.267;spread=0.401;count=274;size=0.0096;rise=0.654;arch=0.197;heads=18;panicle=0.202;seed=629019|leaf=#688335;tips=#c59341;form=brush
meadowGrass|Common Tussock Grass|height=1.094;spread=0.584;count=561;size=0.0054;rise=0.697;arch=0.198;heads=29;panicle=0.263;seed=621492|leaf=#647d63;tips=#c5ad81;form=fine
meadowGrass|Compact Rush|height=0.816;spread=0.47;count=107;size=0.0021;rise=0.805;arch=0.087;heads=21;panicle=0.193;seed=764119;tuft=1|leaf=#86a14b;tips=#864221;form=matRush
meadowGrass|Creeping Bent|height=0.376;spread=0.72;count=218;size=0.006;rise=0.36;arch=0.082;heads=14;panicle=0.287;seed=740766;tuft=1|leaf=#628e49;tips=#ab665a;form=creeping
meadowGrass|Crimson Bluestem|height=1.16;spread=0.402;count=287;size=0.0061;rise=0.69;arch=0.187;heads=28;panicle=0.244;seed=644266|leaf=#727d45;tips=#a05c43;form=bluestem
meadowGrass|Dallisgrass|height=0.989;spread=0.528;count=339;size=0.0125;rise=0.699;arch=0.199;heads=22;panicle=0.249;seed=655074|leaf=#537731;tips=#887541;form=paspalum
meadowGrass|Echinolaena inflexa|height=0.562;spread=0.531;count=295;size=0.0093;rise=0.643;arch=0.152;heads=19;panicle=0.188;seed=644459|leaf=#618235;tips=#b9b44e;form=inflexa
meadowGrass|European Feather Grass|height=0.67;spread=0.56;count=208;size=0.0016;rise=0.398;arch=0.081;heads=8;panicle=0.165;seed=761610;tuft=1|leaf=#8c9953;tips=#f2e7c7;form=featherAwn
meadowGrass|Floating Sweet-Grass|height=1;spread=0.56;count=108;size=0.005;rise=0.325;arch=0.064;heads=9;panicle=0.332;seed=728800;tuft=1|leaf=#63953d;tips=#9ea963;form=floating
meadowGrass|Forest Reedgrass|height=1.24;spread=0.405;count=104;size=0.0053;rise=0.596;arch=0.157;heads=8;panicle=0.202;seed=762768;tuft=1|leaf=#50833f;tips=#a5818a;form=silk
meadowGrass|Fountain Grass|height=0.95;spread=0.73;count=510;size=0.0062;rise=0.74;arch=0.28;heads=26;panicle=0.184|leaf=#6f903c;tips=#dab98a;form=brush
meadowGrass|Greater Tussock-Sedge|height=1.17;spread=0.68;count=295;size=0.0039;rise=0.855;arch=0.326;heads=13;panicle=0.097;seed=763347;tuft=1|leaf=#57782e;tips=#996233;form=brush
meadowGrass|Hard Tussock|height=0.76;spread=0.6;count=950;size=0.0009;rise=0.45;arch=0.1;heads=24;panicle=0.15;tuft=1;seed=826844|leaf=#8a7a3c;tips=#c2a460;form=hardTussock
meadowGrass|Hare's-Tail Cottongrass|height=0.524;spread=0.491;count=244;size=0.0027;rise=0.562;arch=0.136;heads=13;panicle=0.081;seed=763540;tuft=1|leaf=#728434;tips=#fffcf4;form=silk
meadowGrass|Hawaiian Lovegrass|height=0.83;spread=0.655;count=535;size=0.0064;rise=0.71;arch=0.19;heads=28;panicle=0.26;seed=616474|leaf=#687a48;tips=#b8995c;form=spike
meadowGrass|Ichu Grass|height=0.837;spread=0.457;count=619;size=0.0041;rise=0.632;arch=0.236;heads=38;panicle=0.243;seed=684796|leaf=#847b42;tips=#e4cf8d;form=featherAwn
meadowGrass|Japanese Silver Sedge|height=0.438;spread=0.773;count=261;size=0.0116;rise=0.846;arch=0.249;heads=9;panicle=0.144;seed=623036|leaf=#456338;tips=#d2c398;form=spike
meadowGrass|Jaragua Grass|height=1.483;spread=0.382;count=368;size=0.0093;rise=0.651;arch=0.095;heads=33;panicle=0.239;seed=672830|leaf=#81783a;tips=#b36236;form=forked
meadowGrass|Kangaroo Grass|height=1.14;spread=0.55;count=276;size=0.0084;rise=0.49;arch=0.16;heads=23;panicle=0.25|leaf=#758040;tips=#ac5732;form=forked
meadowGrass|Kans Grass|height=2.763;spread=0.386;count=254;size=0.0086;rise=0.59;arch=0.222;heads=18;panicle=0.255;seed=627668|leaf=#688049;tips=#f7efd9;form=silk
meadowGrass|Little Bluestem|height=1.081;spread=0.431;count=433;size=0.0064;rise=0.79;arch=0.12;heads=39;panicle=0.321;seed=614351|leaf=#657d66;tips=#d6b699;form=bluestem
meadowGrass|Loudetia simplex|height=0.897;spread=0.327;count=326;size=0.0069;rise=0.627;arch=0.104;heads=28;panicle=0.227;seed=671479|leaf=#757e35;tips=#c38b50;form=fine
meadowGrass|Marram Grass|height=0.84;spread=0.49;count=470;size=0.0057;rise=0.84;arch=0.083;heads=19;panicle=0.174|leaf=#8b975f;tips=#e7d59a;form=spike
meadowGrass|Marsh Meadow-Grass|height=0.846;spread=0.459;count=114;size=0.0035;rise=0.37;arch=0.096;heads=8;panicle=0.307;seed=764698;tuft=1|leaf=#497a40;tips=#997540;form=drooping
meadowGrass|Mat-Grass|height=0.268;spread=0.641;count=242;size=0.0027;rise=0.573;arch=0.085;heads=12;panicle=0.238;seed=761996;tuft=1|leaf=#788743;tips=#755869;form=comb
meadowGrass|Meadow Fescue|height=0.856;spread=0.383;count=193;size=0.0042;rise=0.529;arch=0.145;heads=14;panicle=0.214;seed=753890;tuft=1|leaf=#568137;tips=#989956;form=fescue
meadowGrass|Meadow Foxtail|height=0.873;spread=0.397;count=217;size=0.0039;rise=0.434;arch=0.112;heads=14;panicle=0.105;seed=750802;tuft=1|leaf=#749643;tips=#804266;form=foxtail
meadowGrass|Mexican Feather Grass|height=0.78;spread=0.64;count=685;size=0.0033;rise=0.62;arch=0.16;heads=48;panicle=0.31|leaf=#899449;tips=#efdfb2;form=silk
meadowGrass|Molasses Grass|height=0.891;spread=0.649;count=468;size=0.0061;rise=0.594;arch=0.176;heads=54;panicle=0.323;seed=672058|leaf=#687338;tips=#d88882;form=cloud
meadowGrass|Mountain Melick|height=0.47;spread=0.513;count=73;size=0.0062;rise=0.45;arch=0.105;heads=7;panicle=0.193;seed=761417;tuft=1|leaf=#558039;tips=#834853;form=pendant
meadowGrass|Northern Sweetgrass|height=0.541;spread=0.504;count=268;size=0.0098;rise=0.796;arch=0.156;heads=16;panicle=0.227;seed=617439|leaf=#648734;tips=#bda267;form=fine
meadowGrass|Oioi|height=1.15;spread=0.66;count=330;size=0.0017;rise=1;arch=0.2;heads=264;panicle=0.3;tuft=1;seed=827423|leaf=#7b8c5c;tips=#5d3422;form=oioi
meadowGrass|Paspalum fasciculatum|height=1.545;spread=0.452;count=384;size=0.0117;rise=0.734;arch=0.182;heads=17;panicle=0.269;seed=651407|leaf=#547438;tips=#b49c5e;form=paspalum
meadowGrass|Perennial Ryegrass|height=0.493;spread=0.522;count=177;size=0.0046;rise=0.388;arch=0.131;heads=12;panicle=0.249;seed=762382;tuft=1|leaf=#418239;tips=#93a24e;form=spike
meadowGrass|Pine Muhly|height=0.896;spread=0.547;count=674;size=0.0048;rise=0.742;arch=0.152;heads=36;panicle=0.269;seed=619369|leaf=#7b8348;tips=#b59763;form=silk
meadowGrass|Pink Muhly|height=0.92;spread=0.675;count=534;size=0.0042;rise=0.51;arch=0.14;heads=81;panicle=0.395|leaf=#527140;tips=#d87eac;form=cloud
meadowGrass|Purple Pampas Grass|height=2.732;spread=0.396;count=468;size=0.0079;rise=0.479;arch=0.175;heads=18;panicle=0.317;seed=684989|leaf=#657347;tips=#c3959f;form=silk
meadowGrass|Pīngao|height=0.84;spread=1.28;count=810;size=0.0027;rise=0.6;arch=0.5;heads=9;panicle=0.2;tuft=1;seed=827230|leaf=#cf7c1c;tips=#eba935;form=pingao
meadowGrass|Pūkio|height=1.46;spread=0.76;count=1670;size=0.0023;rise=0.9;arch=0.6;heads=18;panicle=0.4;tuft=1;seed=827616|leaf=#567d2e;tips=#a2a34c;form=pukio
meadowGrass|Red Tussock|height=1.4;spread=0.9;count=1500;size=0.0019;rise=1.2;arch=0.5;heads=7;panicle=0.28;tuft=1;seed=826458|leaf=#8f4d26;tips=#c98548;form=redTussock
meadowGrass|Reed Canary-Grass|height=1.748;spread=0.346;count=39;size=0.0062;rise=0.397;arch=0.098;heads=7;panicle=0.117;seed=764312;tuft=1|leaf=#639551;tips=#ad7279;form=fan
meadowGrass|Reed Sweet-Grass|height=1;spread=0.46;count=105;size=0.0094;rise=0.541;arch=0.149;heads=8;panicle=0.321;seed=738450;tuft=1|leaf=#608c34;tips=#907680;form=reed
meadowGrass|Seashore Dropseed|height=0.384;spread=0.426;count=274;size=0.0064;rise=0.712;arch=0.143;heads=21;panicle=0.25;seed=688463|leaf=#6e815b;tips=#b4ad82;form=spike
meadowGrass|Seashore Paspalum|height=0.249;spread=0.682;count=448;size=0.0091;rise=0.523;arch=0.17;heads=26;panicle=0.195;seed=688656|leaf=#5b702d;tips=#95a350;form=forked
meadowGrass|Silver Beardgrass|height=0.894;spread=0.412;count=319;size=0.0056;rise=0.564;arch=0.178;heads=39;panicle=0.236;seed=655267|leaf=#7a8340;tips=#f0e7cd;form=silk
meadowGrass|Silver Tussock|height=1.02;spread=0.86;count=1500;size=0.0012;rise=0.8;arch=0.5;heads=20;panicle=0.22;tuft=1;seed=827037|leaf=#84904f;tips=#dcd6a8;form=silverTussock
meadowGrass|Slender Tufted-Sedge|height=1.09;spread=0.386;count=133;size=0.004;rise=0.76;arch=0.102;heads=8;panicle=0.24;seed=763154;tuft=1|leaf=#55873d;tips=#503327;form=spike
meadowGrass|Spiny Headed Mat Rush|height=0.845;spread=0.752;count=254;size=0.0124;rise=0.971;arch=0.282;heads=13;panicle=0.268;seed=621299|leaf=#708433;tips=#edc257;form=matRush
meadowGrass|Sporobolus pyramidalis|height=1.27;spread=0.354;count=412;size=0.0064;rise=0.557;arch=0.175;heads=26;panicle=0.293;seed=672444|leaf=#747e3a;tips=#9d7843;form=spike
meadowGrass|Stinkgrass|height=0.389;spread=0.613;count=167;size=0.0086;rise=0.474;arch=0.138;heads=14;panicle=0.366;seed=672251|leaf=#637938;tips=#b3ae6e;form=fan
meadowGrass|Sweet Vernal Grass|height=0.486;spread=0.441;count=289;size=0.0071;rise=0.565;arch=0.116;heads=21;panicle=0.157;seed=630756|leaf=#729146;tips=#b69d48;form=spike
meadowGrass|Timothy|height=0.92;spread=0.366;count=135;size=0.0046;rise=0.435;arch=0.12;heads=11;panicle=0.126;seed=761224;tuft=1|leaf=#609249;tips=#a3b65b;form=brush
meadowGrass|Toetoe|height=2.65;spread=0.62;count=330;size=0.0105;rise=1.6;arch=0.5;heads=14;panicle=0.55;tuft=1;seed=826651|leaf=#56783a;tips=#f1dfae;form=toetoe
meadowGrass|Tor-Grass|height=0.79;spread=0.458;count=112;size=0.0061;rise=0.49;arch=0.142;heads=8;panicle=0.166;seed=761803;tuft=1|leaf=#92ac41;tips=#a7a451;form=spike
meadowGrass|Upright Brome|height=0.968;spread=0.316;count=223;size=0.0029;rise=0.391;arch=0.083;heads=13;panicle=0.171;seed=754855;tuft=1|leaf=#85914c;tips=#a98167;form=brome
meadowGrass|Valais Fescue|height=0.418;spread=0.455;count=294;size=0.0017;rise=0.426;arch=0.048;heads=15;panicle=0.186;seed=762189;tuft=1|leaf=#6c9483;tips=#b18d78;form=fine
meadowGrass|Velvet Bent|height=0.421;spread=0.633;count=237;size=0.0025;rise=0.245;arch=0.055;heads=11;panicle=0.284;seed=764505;tuft=1|leaf=#7e9d39;tips=#903761;form=cloud
meadowGrass|Vetiver|height=1.839;spread=0.351;count=427;size=0.0063;rise=0.857;arch=0.127;heads=25;panicle=0.264;seed=627475|leaf=#5a772e;tips=#b57664;form=fine
meadowGrass|West Indian Marsh Grass|height=1.37;spread=0.391;count=421;size=0.0156;rise=0.819;arch=0.152;heads=18;panicle=0.221;seed=651214|leaf=#47682f;tips=#92a359;form=spike
meadowGrass|White Wood-Rush|height=0.553;spread=0.515;count=89;size=0.0061;rise=0.424;arch=0.107;heads=7;panicle=0.159;seed=763926;tuft=1|leaf=#6d943c;tips=#fff1c9;form=fine
meadowGrass|Wood Club-Rush|height=0.878;spread=0.548;count=46;size=0.0101;rise=0.601;arch=0.109;heads=5;panicle=0.173;seed=763733;tuft=1|leaf=#569231;tips=#647555;form=forked
meadowGrass|Wood Meadow-Grass|height=0.59;spread=0.49;count=95;size=0.0031;rise=0.378;arch=0.09;heads=9;panicle=0.218;seed=761031;tuft=1|leaf=#659343;tips=#b0bd74;form=cloud
meadowGrass|Yellow Oat-Grass|height=0.661;spread=0.409;count=143;size=0.0038;rise=0.382;arch=0.102;heads=10;panicle=0.179;seed=762575;tuft=1|leaf=#7e9f3e;tips=#edc65c;form=fan
meadowGrass|Yorkshire Fog|height=0.896;spread=0.427;count=184;size=0.0056;rise=0.447;arch=0.123;heads=13;panicle=0.211;seed=753118;tuft=1|leaf=#88a374;tips=#b16a88;form=fog
meadowHabit|awn|1=0.69;2=0.09;3=15;4=0.19|0=forked
meadowHabit|basket|1=0.8;2=0.16;3=6;4=0.15|0=drooping
meadowHabit|brome|1=0.62;2=0.19;3=11;4=0.27|0=drooping
meadowHabit|brush|1=0.58;2=0.18;3=12;4=0.23|0=brush
meadowHabit|buffel|1=0.6;2=0.12;3=21;4=0.18|0=brush
meadowHabit|bunny|1=0.57;2=0.12;3=18;4=0.086|0=brush
meadowHabit|cascade|1=0.62;2=0.35;3=10;4=0.22|0=silk
meadowHabit|comb|1=0.42;2=0.11;3=22;4=0.15|0=comb
meadowHabit|crest|1=0.52;2=0.1;3=19;4=0.14|0=spike
meadowHabit|fan|1=0.72;2=0.25;3=15;4=0.23|0=fan
meadowHabit|feather|1=0.45;2=0.12;3=15;4=0.24|0=featherAwn
meadowHabit|fine|1=0.75;2=0.06;3=12;4=0.16|0=fine
meadowHabit|flameBlade|1=0.91;2=0.055;3=0;4=0.16|0=spike
meadowHabit|floating|1=0.5;2=0.21;3=9;4=0.19|0=carpet
meadowHabit|flocks|1=0.53;2=0.19;3=18;4=0.21|0=brush
meadowHabit|hakone|1=0.66;2=0.31;3=8;4=0.18|0=silk
meadowHabit|hummock|1=0.78;2=0.08;3=7;4=0.15|0=spike
meadowHabit|millet|1=0.62;2=0.14;3=11;4=0.28|0=cloud
meadowHabit|mist|1=0.51;2=0.19;3=38;4=0.33|0=cloud
meadowHabit|moor|1=0.43;2=0.18;3=22;4=0.22|0=fine
meadowHabit|natal|1=0.52;2=0.13;3=25;4=0.22|0=cloud
meadowHabit|needleFan|1=0.68;2=0.13;3=22;4=0.19|0=silk
meadowHabit|oats|1=0.63;2=0.21;3=13;4=0.26|0=pendant
meadowHabit|paired|1=0.66;2=0.14;3=15;4=0.14|0=bluestem
meadowHabit|pendant|1=0.45;2=0.17;3=18;4=0.28|0=pendant
meadowHabit|pennant|1=0.58;2=0.16;3=19;4=0.29|0=comb
meadowHabit|plume|1=0.58;2=0.29;3=24;4=0.34|0=fan
meadowHabit|reed|1=0.47;2=0.1;3=12;4=0.24|0=fan
meadowHabit|rice|1=0.54;2=0.18;3=20;4=0.21|0=cloud
meadowHabit|rye|1=0.68;2=0.16;3=14;4=0.2|0=drooping
meadowHabit|sasa|1=0.86;2=0.09;3=0;4=0.1|0=fine
meadowHabit|sevan|1=0.69;2=0.11;3=15;4=0.21|0=spike
meadowHabit|silk|1=0.67;2=0.15;3=28;4=0.23|0=silk
meadowHabit|spike|1=0.61;2=0.12;3=16;4=0.21|0=spike
meadowHabit|spokes|1=0.48;2=0.2;3=10;4=0.28|0=digits
meadowHabit|spray|1=0.67;2=0.12;3=24;4=0.26|0=cloud
meadowHabit|tassel|1=0.73;2=0.073;3=17;4=0.14|0=fine
meadowHabit|tier|1=0.69;2=0.18;3=8;4=0.19|0=fan
meadowHabit|trident|1=0.71;2=0.14;3=17;4=0.16|0=digits
meadowHabit|tumble|1=0.64;2=0.1;3=7;4=0.13|0=digits
meadowHabit|turkeyFoot|1=0.54;2=0.13;3=14;4=0.16|0=digits
meadowHabit|twin|1=0.71;2=0.085;3=13;4=0.16|0=bluestem
meadowHabit|waterfall|1=0.66;2=0.32;3=23;4=0.25|0=silk
meadowHabit|weeping|1=0.63;2=0.33;3=17;4=0.26|0=drooping
meadowHabit|whip|1=0.64;2=0.22;3=14;4=0.21|0=drooping
seedHead|Alpine Timothy|cylinder=0.0056;rows=125;scale=0.8;bristle.0=0.0062;bristle.1=0.00034;bristles=1;length=0.07;tall.0=0.72;tall.1=1;lean=0.6;core=0.62;stout=1;line=0.0008;heads=0.78|
seedHead|Amur Silvergrass|nodes=6;whorl=3;reach=0.72;taper=0.2;open=0.42;close=0.15;sag=0.5;nod=0.3;grains=9;from=0.05;spikelet.0=0.05;spikelet.1=0.0046;loose=0.3;line=0.0022;pale=0.75;bends=2;glow=1.5;last=0.4;oneSided=0.4;length=0.19;tall.0=0.84;tall.1=1|shape=cone
seedHead|Aristida laevis|nodes=18;whorl=2;reach=0.12;taper=0.45;open=0.2;close=0.2;grains=3;from=0.2;spikelet.0=0.013;spikelet.1=0.001;awns=3;awn.0=0.028;awn.1=0.00034;flare=0.75;loose=0.2;line=0.0005;length=0.28|
seedHead|Aristida rufescens|nodes=11;whorl=2;reach=0.34;taper=0.45;open=0.36;close=0.2;grains=4;from=0.2;spikelet.0=0.012;spikelet.1=0.0011;awns=3;awn.0=0.03;awn.1=0.0004;flare=0.75;loose=0.2;line=0.0005;length=0.24|
seedHead|Bahia Grass|nodes=1;whorl=2;first=0;last=0.1;reach=1;taper=0.1;open=0.62;close=0.3;grains=22;from=0.06;ranks=0.24;spikelet.0=0.0048;spikelet.1=0.0011;solid=1;line=0.0007;sag=0.12;length=0.17;tall.0=0.84;tall.1=1|
seedHead|Basketgrass|nodes=7;whorl=3;last=0.95;reach=0.045;taper=0.4;open=0.6;close=0.4;oneSided=0.6;grains=1;spikelet.0=0.0042;spikelet.1=0.0009;solid=1;awns=1;awn.0=0.0095;awn.1=0.0002;flare=0.3;line=0.0004;length=0.27;tall.0=0.8;tall.1=1|awnColour=#8d3a4c
seedHead|Beach Spinifex|burr=78;length=0.19;tall.0=0.8;tall.1=1;lean=1.5;line=0.0018;pale=0.4|
seedHead|Big Bluestem|nodes=1;whorl=4;first=0;last=0.1;reach=0.92;taper=0.1;open=0.42;close=0.3;grains=19;from=0.06;ranks=0.24;spikelet.0=0.017;spikelet.1=0.0029;solid=1;line=0.0007;awns=1;awn.0=0.014;awn.1=0.0004;length=0.1;tall.0=0.84;tall.1=1;lean=0.8;leaves=2|
seedHead|Black Speargrass|nodes=1;whorl=1;first=0;last=0;reach=0.42;taper=0.1;open=0.06;close=0.3;grains=14;from=0.06;ranks=0.24;spikelet.0=0.012;spikelet.1=0.0014;solid=1;line=0.0007;sag=0;awns=1;awn.0=0.075;awn.1=0.0005;knee=0.6;flare=0.35;stream=0.4;length=0.17;dark=0.7|
seedHead|Blanket Grass|nodes=1;whorl=3;first=0;last=0.1;reach=1;taper=0.1;open=0.5;close=0.3;grains=18;from=0.06;ranks=0.24;spikelet.0=0.003;spikelet.1=0.0005;solid=1;line=0.0004;length=0.22;tall.0=0.84;tall.1=1|
seedHead|Blue Grama|nodes=1;whorl=1;first=0;last=0;reach=1;taper=0.1;open=1.25;close=0.3;grains=40;from=0.02;ranks=0;spikelet.0=0.0085;spikelet.1=0.0011;solid=0;line=0.0006;sag=-0.3;comb=1;hairs=1;hair.0=0.006;hair.1=0.0004;length=0.13;tall.0=0.86;tall.1=1|
seedHead|Bottlebrush Grass|nodes=15;whorl=3;reach=0.02;taper=0;open=1.25;close=1.05;sag=0;nod=0.05;grains=1;from=0.5;twig=0;spikelet.0=0.015;spikelet.1=0.0024;awns=2;awn.0=0.028;awn.1=0.0008;knee=0;line=0.001;solid=1;flare=0.14;loose=0.15;length=0.16;pale=0.1|
seedHead|Bristle-leaved Redtop|nodes=8;whorl=2;reach=0.3;open=0.42;close=0.5;taper=0.72;grains=5;from=0.3;twig=0.12;loose=0.5;line=0.0003;nod=0.22;sag=0.2;spikelet.0=0.0075;spikelet.1=0.0021;hairs=2;hair.0=0.0095;hair.1=0.0009;length=0.17;tall.0=0.8;tall.1=1;pale=0.1;heads=0.8|
seedHead|Brownseed Paspalum|nodes=7;whorl=1;first=0;last=0.85;reach=0.38;taper=0.4;open=0.95;close=0.6;grains=18;from=0.06;ranks=0.24;spikelet.0=0.0052;spikelet.1=0.0014;solid=1;line=0.0007;sag=0.15;nod=0.1;length=0.2|
seedHead|California Oatgrass|nodes=4;whorl=1;reach=0.38;taper=0.3;open=0.7;close=0.2;sag=0;nod=0.05;grains=1;from=0.7;twig=0;spikelet.0=0.019;spikelet.1=0.0036;awns=2;awn.0=0.012;awn.1=0.0004;knee=0.6;line=0.0004;solid=1;flare=0.25;length=0.13;tall.0=0.8;tall.1=1;pale=0.25|
seedHead|Canada Wild Rye|nodes=26;whorl=3;reach=0.045;taper=0.4;open=0.5;close=0.3;sag=0;nod=0.75;grains=1;from=0.6;twig=0;spikelet.0=0.02;spikelet.1=0.0036;awns=2;awn.0=0.034;awn.1=0.0006;knee=0.5;line=0.0004;flare=0.3;loose=0.3;length=0.19;tall.0=0.74;tall.1=1.04;pale=0.15;green=0.2|
seedHead|Cheatgrass|nodes=8;whorl=2;reach=0.44;taper=0.4;open=0.9;close=0.5;sag=1.15;nod=0.62;grains=2;from=0.68;twig=0.12;spikelet.0=0.017;spikelet.1=0.0022;awns=3;awn.0=0.013;awn.1=0.0003;knee=0;line=0.0004;oneSided=0.55;hang=1.4;flare=0.16;length=0.25;tall.0=0.72;tall.1=1.04;heads=0.8;pale=0.15|
seedHead|Chilean Needle Grass|nodes=7;whorl=2;reach=0.34;taper=0.6;open=0.45;close=0.25;sag=0.3;nod=0.45;grains=2;from=0.5;twig=0.1;spikelet.0=0.02;spikelet.1=0.0022;awns=1;awn.0=0.07;awn.1=0.00055;knee=0.35;line=0.0004;length=0.25;stream=0.3;pale=0.2|
seedHead|Chinese Feather Grass|nodes=6;whorl=2;reach=0.3;taper=0.6;open=0.24;close=0.25;sag=0.3;nod=0.3;grains=2;from=0.5;twig=0.1;spikelet.0=0.03;spikelet.1=0.0014;awns=1;awn.0=0.2;awn.1=0.0005;knee=0.35;line=0.0004;sweep=0.06;stream=0.5;length=0.24;pale=0.35|
seedHead|Chinese Silver Grass|nodes=5;whorl=3;reach=0.86;taper=0.2;open=0.52;close=0.18;sag=0.42;nod=0.16;grains=15;from=0.06;spikelet.0=0.03;spikelet.1=0.0026;loose=0.3;line=0.0015;pale=0.15;bends=2;glow=1.25;last=0.34;oneSided=0.15;leaves=1|shape=cone
seedHead|Cogon Grass|cylinder=0.0062;rows=150;bristles=2;bristle.0=0.013;bristle.1=0.0006;core=0.97;length=0.15;tall.0=0.74;tall.1=1;lean=1.9;nod=0.12;line=0.0006;pale=1;glow=1.75;heads=0.85|
seedHead|Common Bristle Grass|cylinder=0.0054;rows=170;bristle.0=0.0085;bristle.1=0.00036;bristles=2;length=0.17;tall.0=0.84;tall.1=1;nod=0.12;core=0.8;lean=0.8;pale=0.05|
seedHead|Common Finger Grass|nodes=2;whorl=5;first=0;last=0.12;reach=0.95;taper=0.1;open=0.62;close=0.4;grains=24;from=0.06;ranks=0.24;spikelet.0=0.0075;spikelet.1=0.0011;solid=1;line=0.0007;sag=0.12;length=0.15;tall.0=0.84;tall.1=1|
seedHead|Common Reed|nodes=14;whorl=3;reach=0.52;taper=0.55;open=0.5;close=0.25;sag=0.55;nod=0.3;grains=7;from=0.2;spikelet.0=0.042;spikelet.1=0.0034;loose=0.4;line=0.0014;pale=0;bends=2;glow=1.1;oneSided=0.5;length=0.21|shape=cone
seedHead|Dallisgrass|nodes=5;whorl=1;first=0;last=0.8;reach=0.44;taper=0.25;open=1.15;close=0.8;grains=22;from=0.06;ranks=0.24;spikelet.0=0.0085;spikelet.1=0.0029;solid=1;line=0.0008;sag=0.55;nod=0.35;green=0.3;length=0.2;tall.0=0.78;tall.1=1|
seedHead|Echinolaena inflexa|nodes=1;whorl=1;first=0;last=0;reach=1;taper=0.1;open=1.7;close=0.3;grains=14;from=0.05;ranks=0;spikelet.0=0.0125;spikelet.1=0.002;solid=1;line=0.0007;sag=0.15;comb=0.45;hairs=2;hair.0=0.006;hair.1=0.0004;length=0.085;tall.0=0.8;tall.1=1;pale=0.1|
seedHead|Esparto Grass|nodes=17;whorl=3;reach=0.24;taper=0.4;open=0.18;close=0.1;sag=0;nod=0.05;grains=3;from=0.2;twig=0;spikelet.0=0.028;spikelet.1=0.0017;awns=1;awn.0=0.045;awn.1=0.0004;knee=0.2;line=0.0008;loose=0.12;length=0.27;tall.0=0.86;tall.1=1;lean=0.5|
seedHead|False Brome|nodes=9;whorl=1;reach=0.03;taper=0;open=0.4;close=0.2;sag=0;nod=0.42;grains=1;from=0.5;twig=0;spikelet.0=0.031;spikelet.1=0.0021;awns=2;awn.0=0.011;awn.1=0.0003;knee=0;line=0.0004;alternate=1;solid=1;flare=0.1;length=0.2;tall.0=0.74;tall.1=1.02;lean=0.75;pale=0.05;green=0.2|
seedHead|Frost Grass|nodes=11;whorl=3;reach=0.4;open=0.6;close=0.3;taper=0.72;grains=5;from=0.3;twig=0.06;loose=0.5;line=0.0006;spikelet.0=0.014;spikelet.1=0.0022;hairs=1;hair.0=0.012;hair.1=0.0006;awns=1;awn.0=0.01;awn.1=0.0004;tall.0=0.86;tall.1=1|
seedHead|Giant Feather Grass|nodes=9;whorl=3;reach=0.44;taper=0.6;open=0.9;close=0.45;sag=0.35;nod=0.25;grains=4;from=0.35;twig=0.16;spikelet.0=0.032;spikelet.1=0.0042;awns=1;awn.0=0.07;awn.1=0.0006;knee=0;line=0.0008;hang=1.1;tall.0=0.82;tall.1=1;length=0.23;pale=0.12;lean=0.75|
seedHead|Hawaiian Lovegrass|nodes=15;whorl=3;reach=0.12;open=0.45;close=0.3;taper=0.4;grains=3;from=0.3;twig=0.1;loose=0.5;line=0.0004;nod=0.12;spikelet.0=0.0095;spikelet.1=0.0018;heads=0.75|
seedHead|Himalayan Fairy Grass|nodes=5;whorl=4;reach=0.72;taper=0.2;open=0.5;close=0.3;sag=0.6;nod=0.3;grains=10;from=0.1;spikelet.0=0.019;spikelet.1=0.0017;loose=0.4;line=0.0008;pale=0;bends=2;glow=1.2;last=0.4;oneSided=0.3;sweep=0.06;heads=0.75|shape=cone
seedHead|Ichu Grass|nodes=20;whorl=2;reach=0.22;taper=0.35;open=0.3;close=0.16;sag=0.3;nod=0.25;grains=3;from=0.3;spikelet.0=0.014;spikelet.1=0.0011;loose=0.4;line=0.0005;pale=0.35;bends=2;glow=1.2;hairs=1;hair.0=0.028;hair.1=0.0005;lean=0.55|shape=spindle
seedHead|Indian Ricegrass|nodes=7;whorl=2;reach=0.6;open=0.95;close=0.5;taper=0.72;grains=6;from=0.45;twig=0.42;loose=0.5;line=0.0003;spikelet.0=0.0065;spikelet.1=0.0014;pale=0.2|
seedHead|Japanese Forest Grass|nodes=5;whorl=1;reach=0.36;open=0.6;close=0.5;taper=0.72;grains=3;from=0.3;twig=0.1;loose=0.5;line=0.0003;nod=0.3;spikelet.0=0.012;spikelet.1=0.0012;length=0.16;tall.0=0.6;tall.1=0.8|
seedHead|Jaragua Grass|nodes=5;whorl=2;reach=0.42;taper=0.45;open=0.4;close=0.2;sag=0.3;nod=0.2;grains=7;from=0.62;twig=0;spikelet.0=0.012;spikelet.1=0.0024;awns=1;awn.0=0.018;awn.1=0.0003;knee=0.5;line=0.0006;ranks=0.2;length=0.27;leaves=2|
seedHead|Kans Grass|nodes=18;whorl=3;reach=0.24;taper=0.35;open=0.42;close=0.16;sag=0.35;nod=0.12;grains=4;from=0.3;spikelet.0=0.09;spikelet.1=0.0062;loose=0.4;line=0.004;pale=0.55;bends=2;glow=1.4;lean=0.75;heads=0.75|shape=spindle
seedHead|Molasses Grass|nodes=12;whorl=3;reach=0.28;open=0.5;close=0.25;taper=0.72;grains=5;from=0.3;twig=0.16;loose=0.5;line=0.0003;sag=0.1;nod=0.1;spikelet.0=0.0052;spikelet.1=0.0011;awns=1;awn.0=0.012;awn.1=0.00018;knee=0;length=0.2;heads=0.5;tall.0=0.7;tall.1=1;dark=0.12|
seedHead|Natal Grass|nodes=8;whorl=2;reach=0.34;open=0.5;close=0.5;taper=0.72;grains=5;from=0.3;twig=0.14;loose=0.5;line=0.0003;sag=0.25;nod=0.12;spikelet.0=0.0075;spikelet.1=0.0022;hairs=2;hair.0=0.0095;hair.1=0.0009;length=0.19;pale=0.12;heads=0.8|
seedHead|Northern Sea Oats|nodes=13;whorl=1;reach=0.17;taper=0.35;open=0.95;close=0.7;sag=1.1;nod=0.75;alternate=1;grains=1;from=1;hang=3;spikelet.0=0.031;spikelet.1=0.0068;scales=6;line=0.0006;length=0.27;tall.0=0.74;tall.1=1.05;lean=0.75;pale=0.12|
seedHead|Pampas Grass|nodes=26;whorl=3;reach=0.22;taper=0.35;open=0.42;close=0.16;sag=0.3;nod=0.12;grains=4;from=0.3;spikelet.0=0.1;spikelet.1=0.0066;loose=0.4;line=0.0045;pale=0.85;bends=2;glow=1.55;length=0.3;tall.0=0.78;tall.1=1;lean=0.72;heads=0.85|shape=spindle
seedHead|Paspalum fasciculatum|nodes=13;whorl=1;first=0;last=0.85;reach=0.42;taper=0.55;open=0.8;close=0.4;grains=16;from=0.06;ranks=0.24;spikelet.0=0.0075;spikelet.1=0.0017;solid=1;line=0.0007;sag=0.12;nod=0.15;length=0.16|
seedHead|Pine Muhly|nodes=24;whorl=2;reach=0.085;open=0.3;close=0.2;taper=0.55;grains=3;from=0.3;twig=0.05;loose=0.5;line=0.0004;spikelet.0=0.0105;spikelet.1=0.0011;length=0.33;tall.0=0.8;tall.1=1;lean=0.72;pale=0.28|
seedHead|Pink Muhly|nodes=13;whorl=3;reach=0.3;open=0.85;close=0.4;taper=0.6;grains=6;from=0.15;twig=0.3;loose=0.5;line=0.00026;spikelet.0=0.0085;spikelet.1=0.0008;heads=0.62;pale=0.12;glow=1.15;lean=0.75|
seedHead|Purple Needlegrass|nodes=6;whorl=2;reach=0.46;taper=0.6;open=0.62;close=0.25;sag=0.5;nod=0.5;grains=2;from=0.5;twig=0.1;spikelet.0=0.02;spikelet.1=0.0024;awns=1;awn.0=0.075;awn.1=0.00055;knee=0.35;line=0.0004;length=0.26;tall.0=0.66;tall.1=1;stream=0.3;pale=0.08|
seedHead|Purple Pampas Grass|nodes=20;whorl=3;reach=0.34;taper=0.35;open=0.5;close=0.16;sag=0.45;nod=0.2;grains=4;from=0.3;spikelet.0=0.1;spikelet.1=0.0064;loose=0.4;line=0.0036;pale=0.2;bends=2;glow=1.25;tall.0=0.76;tall.1=1;lean=0.8;heads=0.75|shape=spindle
seedHead|Quaking Grass|nodes=6;whorl=2;reach=0.46;taper=0.55;open=1;close=0.5;sag=0.1;nod=0.1;grains=2;from=0.62;twig=0.2;hang=2.4;spikelet.0=0.0105;spikelet.1=0.0029;scales=4;heart=1;line=0.0003;length=0.24;pale=0.12|
seedHead|Seashore Dropseed|nodes=12;whorl=2;reach=0.08;open=0.25;close=0.15;taper=0.5;grains=3;from=0.3;twig=0.05;loose=0.5;line=0.0004;spikelet.0=0.0072;spikelet.1=0.0012;length=0.19;tall.0=0.8;tall.1=1;pale=0.2|
seedHead|Seashore Paspalum|nodes=1;whorl=2;first=0;last=0.1;reach=1;taper=0.1;open=0.72;close=0.3;grains=18;from=0.06;ranks=0.24;spikelet.0=0.0042;spikelet.1=0.0011;solid=1;line=0.0005;length=0.17;tall.0=0.82;tall.1=1|
seedHead|Sideoats Grama|nodes=20;whorl=1;first=0.02;reach=0.028;taper=0.4;open=1.3;close=1;oneSided=1;sag=0.4;nod=0.28;grains=2;from=0.5;hang=2.1;loose=0.4;spikelet.0=0.0125;spikelet.1=0.0021;solid=1;line=0.0008;length=0.26;tall.0=0.86;tall.1=1.02;pale=0.08;heads=0.8|shape=even
seedHead|Silver Beardgrass|nodes=7;whorl=2;reach=0.42;taper=0.4;open=0.32;close=0.12;sag=0.05;nod=0.05;grains=7;from=0.1;spikelet.0=0.008;spikelet.1=0.0009;loose=0.4;line=0.0005;pale=0.5;bends=2;glow=1.2;last=0.6;hairs=1;hair.0=0.015;hair.1=0.0007;length=0.14|shape=cone
seedHead|Snow Tussock|nodes=10;whorl=2;reach=0.4;open=0.6;close=0.3;taper=0.72;grains=5;from=0.3;twig=0.14;loose=0.5;line=0.0005;sag=0.4;nod=0.4;spikelet.0=0.013;spikelet.1=0.0021;length=0.24;tall.0=0.82;tall.1=1.02;lean=1.1;pale=0.1;heads=1.5|
seedHead|Spear Beardgrass|nodes=1;whorl=1;first=0;last=0;reach=0.6;taper=0.1;open=0.05;close=0.3;grains=26;from=0.06;ranks=0.24;spikelet.0=0.015;spikelet.1=0.002;solid=1;line=0.0007;sag=0.05;awns=1;awn.0=0.07;awn.1=0.0007;knee=0.35;flare=0.3;stream=0.3;length=0.19;tall.0=0.84;tall.1=1;lean=0.75;pale=0.12;leaves=2|
seedHead|Stinkgrass|nodes=8;whorl=2;reach=0.34;open=0.8;close=0.5;taper=0.55;grains=4;from=0.35;twig=0.12;loose=0.5;line=0.0003;spikelet.0=0.011;spikelet.1=0.0021;scales=3;length=0.22;tall.0=0.6;tall.1=1;pale=0.05;heads=0.85|
seedHead|Switchgrass|nodes=10;whorl=3;reach=0.5;open=0.8;close=0.5;taper=0.75;grains=5;from=0.3;twig=0.2;loose=0.5;line=0.0005;spikelet.0=0.0085;spikelet.1=0.0016;leaves=2;heads=0.85|
seedHead|Tufted Hairgrass|nodes=11;whorl=3;reach=0.38;open=0.95;close=0.5;taper=0.72;grains=6;from=0.3;twig=0.24;loose=0.5;line=0.00028;sag=0.2;spikelet.0=0.0065;spikelet.1=0.0009;heads=0.85;pale=0.1;lean=0.8|
seedHead|Wallaby Grass|nodes=9;whorl=2;reach=0.2;taper=0.6;open=0.35;close=0.15;sag=0;nod=0.05;grains=2;from=0.5;twig=0;spikelet.0=0.012;spikelet.1=0.0022;awns=1;awn.0=0.009;awn.1=0.0003;knee=0;line=0.0004;hairs=4;hair.0=0.009;hair.1=0.0009;length=0.15;pale=0.35;glow=1.2|
seedHead|Water Paspalum|nodes=11;whorl=2;first=0;last=0.95;reach=0.4;taper=0.5;open=1.05;close=0.6;grains=5;from=0.06;ranks=0.24;spikelet.0=0.0075;spikelet.1=0.0011;solid=1;line=0.0006;sag=0.05;length=0.2;tall.0=0.8;tall.1=1|
seedHead|Wavy Hair-grass|nodes=9;whorl=2;reach=0.34;open=0.7;close=0.5;taper=0.72;grains=6;from=0.3;twig=0.24;loose=0.5;line=0.00024;spikelet.0=0.0065;spikelet.1=0.0009;length=0.27;heads=0.85|
seedHead|Weeping Grass|nodes=13;whorl=1;reach=0.12;taper=0.4;open=0.4;close=0.25;sag=0.5;nod=0.5;grains=2;from=0.5;twig=0.1;spikelet.0=0.012;spikelet.1=0.0009;awns=2;awn.0=0.013;awn.1=0.0002;knee=0;line=0.0004;hang=0.4;flare=0.1;length=0.26;tall.0=0.9;tall.1=1.04|
seedHead|Weeping Lovegrass|nodes=12;whorl=2;reach=0.34;open=0.6;close=0.3;taper=0.72;grains=7;from=0.3;twig=0.1;loose=0.5;line=0.00045;sag=0.22;nod=0.36;spikelet.0=0.014;spikelet.1=0.0019;length=0.29;tall.0=0.8;tall.1=1.02;lean=1.05;green=0.6|
seedHead|West Indian Marsh Grass|cylinder=0.0034;rows=96;bristle.0=0.0075;bristle.1=0.0007;bristles=1;length=0.18;tall.0=0.86;tall.1=1;nod=0.08;core=0.8|
seedHead|Wiregrass|nodes=14;whorl=2;reach=0.06;taper=0.45;open=0.25;close=0.2;grains=2;from=0.2;spikelet.0=0.012;spikelet.1=0.0011;awns=3;awn.0=0.02;awn.1=0.0004;flare=0.75;loose=0.2;line=0.0005;heads=0.85;length=0.3;tall.0=0.8;tall.1=1;nod=0.1|
seedHead|Wood Millet|nodes=7;whorl=4;reach=0.4;open=1.15;close=0.7;taper=0.55;grains=4;from=0.5;twig=0.1;loose=0.5;line=0.0006;sag=0.45;nod=0.12;hang=0.5;spikelet.0=0.011;spikelet.1=0.0027;green=0.2;length=0.27;tall.0=0.86;tall.1=1|
tussock|Alpine Timothy|count=0.92|
tussock|Amur Silvergrass|count=0|
tussock|Cheatgrass|count=0.62;size=0.42;rise=0.8;root=0.7|
tussock|Cogon Grass|count=0.72;size=0.4;rise=0.8;root=4;arch=1.5;upright=0.5|
tussock|Esparto Grass|size=0.75|
tussock|Japanese Blood Grass|count=0.9;size=0.48;rise=0.98;root=4;arch=1.5;low=9;upright=0.35|
tussock|Japanese Forest Grass|count=2.6;size=0.45;rise=0.62;arch=1.05;root=1.35;push=0.16;low=3|
tussock|Pampas Grass|count=1.25;size=0.66;arch=1.2|
tussock|Pine Muhly|size=0.8|
tussock|Snow Tussock|count=1.15;size=0.72;root=0.9;arch=0.85;low=3|
tussock|Weeping Lovegrass|size=0.72;arch=1.15|
tussock|Wood Millet|size=0.5;arch=1.5|
)CAT",
    };
    const unsigned kPlantTableChunkCount = 1;

}  // namespace engine::proctree::detail
