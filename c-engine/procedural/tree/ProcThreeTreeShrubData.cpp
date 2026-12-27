// Generated file - do not edit by hand.
//
// Source: ProcThreeTree v2.27.0 (commit 1f01a078431417b9f16c0e23292354a81f133fa9),
// https://github.com/SamG-Coder/ProcThreeTree, MIT license, (c) 2026 SamG-Coder.
//
// Shrub data tables dumped from plants/shrub-styles.js (shrubStyles,
// shrubHabits, shrubLeaves) and plants/catalog.js (shrubs profile extras),
// plus foliageProfile() fields the catalog profile dump omits (profileExtra).
// One record per line: table|name|numbers|strings, k=v pairs separated by ';'
// (nested style objects flattened with a '.' prefix, booleans as 1/0).
// Decoded by ProcThreeTreePlantTable.cpp.

#include "procedural/tree/ProcThreeTreeInternal.h"

namespace engine::proctree::detail {

    const char* const kShrubTableChunks[] = {
        R"CAT(shrubStyle|Blue Blossom|cm=13.5;count=560;planes=3;lean=0.3;round=0.2;petals=5;w=0.36;branches=11;forks=3;floret=0.082;width=0.44;eyeSize=0.18;tone=1.6|form=panicle;eye=#e8e6a0;stem=#6a6f8c
shrubStyle|Hairpin Banksia|cm=12.5;count=20;w=0.21;n=520;hook=0.03;hair=0.0085;foot=0.03;lean=0.12;seat=0.72;shade=0.86;apart=1.1;second.hairs=90;second.hair=0.022;second.coreSize=0.8;second.beaded=1;second.pin=0.03|form=spike;kind=hair;taper=blunt;stem=#a56a24;place=column;second.form=puff;second.anther=#c96a1c
shrubStyle|Common Heather|cm=5.4;count=560;w=0.15;n=22;floret=0.1;nod=-0.7;splay=0.2;sided=1;lean=0.55;young=0.4;gapEvery=7|form=spike;kind=bell
shrubStyle|Satsuki Azalea|cm=6.5;count=165;petals=5;width=0.5;pale=0.1;stamens=6;stamenLength=0.62;cup=0.3|form=face;tip=round;throat=#e23a72;thread=#ffc4d5;anther=#7a3148
shrubStyle|Bigleaf Hydrangea|cm=19;count=62;n=13;petals=4;width=0.56;pale=0.35;eyeSize=0.1;cards=12;rise=0.8;lift=0.1;apart=0.8|form=patch;head=globe;gap=#39549a;eye=#e9efff
shrubStyle|Rosemary|along=4;cm=2.5;count=1100;petals=4;width=0.4;eyeSize=0.14;cup=0.2|form=face;tip=notch;eye=#eef0ff
shrubStyle|Mānuka|along=3;cm=3.4;count=640;petals=5;width=0.47;eyeSize=0.24;stamens=18;stamenLength=0.42;cup=0.1|form=face;throat=#a51d4b;eye=#5b1c2b;thread=#ffd7e6
shrubStyle|Oleander|cm=6;count=52;petals=5;width=0.5;stamens=0;eyeSize=0.12;cup=0.22;n1=5|form=face;throat=#c93460;eye=#ffd6dd
shrubStyle|Japanese Spirea|cm=8;count=92;n=42;petals=5;width=0.42;stamens=5;stamenLength=1.2;antherSize=0.13;cards=6;depth=0.34|form=patch;head=flat;thread=#ffd9ea;anther=#ffe9f2
shrubStyle|King Protea|cm=27;count=26;n=3;width=0.24;w=0.3;pale=0.12;rows=3;cards=9;open=1.5;lift=0.05;apart=0.8;dome=0.5;second.w=0.42|form=bracts;place=goblet;second.form=silk;second.colour=#fffaf6;second.base=#e9cfd6
shrubStyle|Labrador Tea|cm=4.1;count=110;loose=1;floret=0.78;petals=5;width=0.25;n=9;stamens=7;stamenLength=1.15;antherSize=0.07;cards=5|form=patch;head=dome;thread=#ffffff;anther=#c9a25a
shrubStyle|Buttonbush|cm=7.4;count=320;hairs=40;hair=0.026;coreSize=0.5;beaded=1;ring=1;pin=0.045;lift=0.75;tone=1.6|form=puff;core=#f4f0dc;anther=#e8c94a
shrubStyle|Princess Flower|cm=8.5;count=160;petals=5;width=0.56;pale=0.12;stamens=9;stamenLength=0.44;cup=0.14|form=face;tip=round;thread=#c79af2;anther=#5b1f8a
shrubStyle|Jungle Geranium|cm=10;count=54;n=17;petals=4;width=0.32;eyeSize=0.12;cards=9;apart=1|form=patch;head=dome;tip=point;eye=#ffb04a
shrubStyle|Creosote Bush|cm=2.6;count=120;petals=5;width=0.34;eyeSize=0.18;stamens=10;stamenLength=0.36;cup=0.12|form=face;eye=#d9d49a
shrubStyle|Sage-leaved Rockrose|cm=5;count=130;petals=5;width=0.56;stamens=40;stamenLength=0.24;eyeSize=0.1;cup=0.18|form=face;tip=crumple;anther=#f2b51e;eye=#d9a420
shrubStyle|Brittlebush|cm=5;count=100;petals=15;width=0.17;eyeSize=0.24;cup=0.08;lift=3.4;rise=1.3|form=face;tip=strap;eye=#c98516
shrubStyle|Japanese Pieris|cm=13;count=105;hang=1;lean=0.5;n=20;w=0.16;floret=0.105;nod=1;n1=3;fan=0.75|form=spike;kind=bell;taper=loose
shrubStyle|Cape Honeysuckle|cm=7;count=120;neck=0.4;flare=5;stamens=4;lip=0.2;w=0.27;tone=1.65;n1=6;rise=0.8;fan=0.9;second.petals=5;second.width=0.36;second.eyeSize=0.14|form=tube;second.form=face;second.tip=round;second.throat=#c93a08;second.eye=#8f2406
shrubStyle|Leadplant|cm=11;count=62;w=0.105;n=96;floret=0.036;n1=5;leader=1;fan=0.6;vary=0.6|form=spike;kind=fluff;taper=cone;stem=#6d5a72;fresh=#7a55b0
shrubStyle|Western Gorse|cm=2.3;count=330;w=0.42;n=4;floret=0.62;foot=0.2;young=0.1;along=2|form=spike;kind=pea
shrubStyle|Coastal Rosemary|cm=2.7;count=200;petals=5;width=0.4;eyeSize=0.1;cup=0.1|form=face;tip=notch;eye=#c79ac8;blotch=#d8b7de
shrubStyle|Japanese Kerria|cm=5.6;count=240;petals=5;width=0.52;stamens=26;stamenLength=0.36;cup=0.16;along=2|form=face;tip=round;thread=#ffd84a;anther=#ffe88a;eye=#e2a50a
shrubStyle|Red Sesbania|cm=17;count=82;hang=1;lean=0.5;w=0.26;n=15;floret=0.2;young=0.2|form=spike;kind=pea;taper=loose
shrubStyle|Salal|cm=6;count=120;hang=1;lean=1;n=7;w=0.24;floret=0.2;nod=1|form=spike;kind=bell;taper=loose;stem=#c0564f;fresh=#f6c3c0
shrubStyle|Mountain Laurel|cm=12;count=58;n=10;petals=5;width=0.6;pale=0.5;eyeSize=0.13;stamens=10;stamenLength=0.62;antherSize=0.07;cards=8|form=patch;head=dome;tip=round;eye=#d5688a;thread=#f7e3e8;anther=#a3365a
shrubStyle|Alpine Rose|cm=3.4;count=74;neck=0.5;flare=2.6;lip=0.14;n1=6;fan=0.9;rise=0.8;second.petals=5;second.width=0.46;second.eyeSize=0.12|form=tube;second.form=face;second.tip=round;second.throat=#b81f52;second.eye=#8c1440
shrubStyle|Gum Rockrose|cm=8.5;count=72;petals=5;width=0.56;stamens=40;stamenLength=0.24;eyeSize=0.1;cup=0.18|form=face;tip=crumple;anther=#f2b51e;eye=#d9a420;blotch=#7b1535
shrubStyle|Panicle Hydrangea|cm=17;count=46;depth=1.55;cards=14;n=13;petals=4;width=0.55;eyeSize=0.09|form=patch;head=cone;eye=#dfe4b0
shrubStyle|Sweet Bursaria|cm=11;count=150;depth=1.25;cards=7;n=11;loose=1;floret=0.8;petals=5;width=0.2;eyeSize=0.16|form=patch;head=cone;eye=#cfc98a
shrubStyle|Cerrado Powder Puff|cm=4.4;count=60;planes=3;lean=0.75;round=0.1;hairs=42;pin=0.045;lift=0.5|form=brush;inner=#ffd9cf;anther=#ffb48c
shrubStyle|Chamise|cm=9;count=260;w=0.18;n=78;floret=0.075;petals=5;width=0.44;eyeSize=0.3;lean=0.5;gapEvery=9;tone=1.65|form=spike;kind=;taper=cone;eye=#d9c88a
shrubStyle|Oakleaf Hydrangea|cm=14;count=34;depth=1.9;cards=14;n=13;petals=4;width=0.56;eyeSize=0.09;rise=0.75|form=patch;head=cone;eye=#d9e3a8
shrubStyle|Antelope Bitterbrush|cm=2.4;count=380;petals=5;width=0.44;eyeSize=0.17;stamens=18;stamenLength=0.4;cup=0.14;along=2|form=face;tip=round;eye=#e8b832
shrubStyle|Dog Rose|cm=5.6;count=105;petals=5;width=0.52;pale=0.45;stamens=34;stamenLength=0.3;eyeSize=0.1;cup=0.24|form=face;tip=heart;eye=#e2b838
shrubStyle|Spanish Broom|cm=17;count=120;w=0.21;floret=0.25;n=10;foot=0.22;lean=0.12;rise=1.6|form=spike;kind=pea;stem=#6f8f45
shrubStyle|Myrtle|cm=3.2;count=330;petals=5;width=0.48;stamens=60;stamenLength=0.86;antherSize=0.035;cup=0.1|form=face;thread=#fffdf2;anther=#f0dc92
shrubStyle|Japanese Quince|cm=4.8;count=230;petals=5;width=0.58;pale=0.12;stamens=30;stamenLength=0.36;cup=0.3;along=2|form=face;tip=round;thread=#ffe6b0;anther=#f4c33c
shrubStyle|Himalayan Honeysuckle|cm=10;count=82;hang=1;lean=0.5;w=0.24;n=26;floret=0.2;foot=0.16;young=0.35|form=spike;kind=bract;taper=loose;tip=point
shrubStyle|Coastal Wattle|cm=9.5;count=1500;w=0.14;n=80;floret=0.09;foot=0.05;lean=1.1;tone=1.7;shade=0.9;along=5|form=spike;kind=fluff;taper=cyl
shrubStyle|Golden Conebush|cm=10;count=54;n=1;width=0.42;w=0.21;rows=2;cards=6;open=0.66;second.w=0.5;second.n=60;second.floret=0.18;second.scale=0.34|form=bracts;place=goblet;tip=point;second.form=spike;second.kind=bract;second.colour=#c9b43c;second.taper=round
shrubStyle|Wild Dagga|cm=7.4;count=46;n1=3;hairs=56;hair=0.05;coreSize=0.36|form=puff;place=whorls;core=#6d7a35;inner=#d95d0c
shrubStyle|Darwin’s Barberry|cm=6;count=230;hang=1;lean=0.5;n=14;w=0.24;floret=0.16;nod=1|form=spike;kind=bell;taper=loose;stem=#b0552c
shrubStyle|Silky Emu Bush|cm=4.8;count=420;neck=0.5;flare=3;lip=0.16;w=0.3;tone=1.6;along=2;rise=0.25;lean=1;second.petals=5;second.width=0.46;second.eyeSize=0.16|form=tube;second.form=face;second.tip=round;second.throat=#6d4aa0;second.eye=#4a2d78
shrubStyle|Native Fuchsia|cm=5.8;count=104;neck=0.62;flare=5;w=0.16;band=0.72;stamens=6;calyxLength=0.22;hang=1;lean=0.25|form=tube;mouth=#bcc65a;thread=#e8e4b0;calyx=#7d8a55
shrubStyle|White Correa|cm=3.6;count=210;petals=4;width=0.34;stamens=8;stamenLength=0.52;cup=0.24|form=face;tip=point;thread=#f4f2da;anther=#d9a441
shrubStyle|Grey Spider Flower|cm=6.5;count=92;hairs=64;hair=0.03;coreSize=0.4;pin=0.05;flat=0;lift=0.15;tone=1.32|form=puff;core=#8c7b70;inner=#a08d82;anther=#5b433c
shrubStyle|Sweet Mock Orange|cm=5.2;count=130;petals=4;width=0.6;stamens=28;stamenLength=0.34;cup=0.2;n1=3|form=face;tip=round;thread=#fff3bf;anther=#f0c33a;eye=#e8d98a
shrubStyle|Cape Jasmine|cm=8;count=44;petals=6;width=0.46;layers=3;eyeSize=0.07;cup=0.2|form=face;tip=round;eye=#efd98c
shrubStyle|Glossy Abelia|cm=5;count=210;neck=0.34;flare=4;lip=0.16;calyxLength=0.5;n1=3;rise=0.5;lean=0.8;second.petals=5;second.width=0.46;second.eyeSize=0.12|form=tube;calyx=#b0655a;second.form=face;second.tip=round;second.throat=#e2a5b5;second.eye=#c98a96
shrubStyle|Common Lilac|cm=17;count=74;depth=1.85;cards=10;n=24;petals=4;width=0.44;pale=0.24;eyeSize=0.1;rise=1.8|form=patch;head=cone;eye=#8a5bb0
shrubStyle|Japanese Camellia|cm=10.5;count=105;petals=7;width=0.52;layers=2;pale=0.06;stamens=44;stamenLength=0.26;antherSize=0.05;eyeSize=0.12;cup=0.28|form=face;tip=notch;thread=#ffe9a8;anther=#f5c22c;eye=#eab22a
shrubStyle|Arrowwood Viburnum|cm=15;count=100;petals=5;width=0.44;n=58;eyeSize=0.16;stamens=5;stamenLength=1.1;cards=4;depth=0.16;rise=0.75|form=patch;head=flat;eye=#eadf9c;anther=#efe3a5
shrubStyle|Red Flowering Currant|cm=11;count=170;hang=1;lean=0.7;w=0.24;n=27;floret=0.19;young=0.35|form=spike;kind=tube;taper=loose;mouth=#ffd9e2;stem=#8d3b4b
shrubStyle|New Jersey Tea|cm=7;count=170;planes=3;lean=0.3;round=0.2;petals=5;w=0.36;foot=0.34;branches=11;forks=3;floret=0.075;width=0.34;eyeSize=0.2;lift=0.4;rise=1.4;tone=1.65|form=panicle;taper=round;eye=#efe7bd
shrubStyle|Arizona Rosewood|cm=13;count=105;petals=5;width=0.44;n=24;eyeSize=0.16;stamens=6;stamenLength=0.9;cards=6;depth=0.5|form=patch;head=flat;eye=#eadf9c;anther=#e3cd82
shrubStyle|California Buckwheat|cm=3;count=120;loose=1;floret=0.95;n=13;petals=6;width=0.34;eyeSize=0.2;pale=0.55;stamens=5;stamenLength=1.1;antherSize=0.08;cards=6;lift=1.9;rise=1.9|form=patch;head=dome;fresh=#fff0f1;eye=#d2686a;thread=#ffffff;anther=#c9606a
shrubStyle|Texas Sage|cm=3.6;count=260;petals=5;width=0.52;eyeSize=0.1;cup=0.34;along=2|form=face;tip=round;throat=#f0c5f0;eye=#8e3f94
shrubStyle|Rubber Rabbitbrush|cm=6.5;count=210;loose=1;floret=0.95;n=22;petals=7;width=0.2;stamens=6;stamenLength=1.05;antherSize=0.09;cards=6;depth=0.7;tone=1.75|form=patch;head=flat;fresh=#ffd92e;tip=strap;thread=#ffd83c;anther=#fff0a0
shrubStyle|Black Sage|cm=5;count=88;n1=3;pitch=1.3;n=22;petals=3;width=0.5;eyeSize=0.2|form=patch;place=whorls;gap=#6d5a78;eye=#8b76a8
shrubStyle|California Flannelbush|cm=8.5;count=130;petals=5;width=0.55;stamens=5;stamenLength=0.34;antherSize=0.08;cup=0.2|form=face;tip=round;throat=#d98208;thread=#ffd23a;anther=#d9780a
shrubStyle|Apache Plume|cm=3.4;count=130;petals=5;width=0.5;stamens=22;stamenLength=0.3;cup=0.2;lift=0.4;fruit.cm=4.2;fruit.count=280;fruit.planes=3;fruit.lean=0.75;fruit.round=0.1;fruit.show=1;fruit.both=1;fruit.hairs=26;fruit.hair=0.035;fruit.feather=1;fruit.fan=1.25;fruit.w=0.7|form=face;colour=#fffdf8;anther=#e6c24a;fruit.form=brush;fruit.inner=#c9707e
shrubStyle|Winter Heath|cm=2.2;count=820;n=11;w=0.3;floret=0.2;nod=-0.8;splay=0.2;lean=0.6;sided=1;young=0.35;foot=0.12|form=spike;kind=bell;fresh=#e07ab0;mouth=#8f2454
shrubStyle|Bog Rosemary|cm=1.05;count=90;urn=1;w=0.36;lip=0.12;band=0.86;n1=5;hang=1;fan=0.12;lean=0.06;pedicel=0.95|form=tube;mouth=#fff3f7;stem=#e08aa8;fresh=#f7a5c2
shrubStyle|Showy Honey Myrtle|cm=5.4;count=480;hairs=44;hair=0.028;coreSize=0.5;pin=0.034;lift=0.45|form=puff;core=#c76bb4;fresh=#e08ad0;anther=#fff0c4
shrubStyle|Crimson Bottlebrush|cm=13;count=78;w=0.27;n=260;hook=0.03;hair=0.011;pin=0.01;foot=0.06;planes=3;lean=0.6;tone=1.6|form=spike;kind=hair;taper=cyl;anther=#ef9a5a
shrubStyle|Heath Banksia|cm=17;count=50;w=0.15;n=520;hook=0.02;hair=0.0085;foot=0.03;lean=0.2;seat=0.85;shade=0.86;apart=1.1;second.hairs=90;second.hair=0.022;second.coreSize=0.8;second.beaded=1;second.pin=0.03|form=spike;kind=hair;taper=blunt;stem=#a5521c;place=column;second.form=puff;second.anther=#a5421a
shrubStyle|Scarlet Honey Myrtle|cm=8;count=130;w=0.3;n=190;hook=0.04;hair=0.013;pin=0.012;foot=0.1;lean=0.8;tone=1.6|form=spike;kind=hair;taper=cyl;anther=#f6d26a
shrubStyle|Salmonberry|cm=5.5;count=120;petals=5;width=0.4;stamens=24;stamenLength=0.26;cup=0.3;rise=-0.1;fruit.cm=3.6;fruit.count=60;fruit.n=16;fruit.show=1;fruit.both=1;fruit.w=0.42|form=face;tip=point;thread=#f8d7c0;anther=#e8cf9a;eye=#d9a07a;fruit.form=berry;fruit.colour=#f5772e
shrubStyle|Fairy Duster|cm=3.5;count=120;planes=3;lean=0.75;round=0.1;hairs=32;hair=0.026;pin=0.05;lift=0.4;tone=1.6|form=brush;inner=#fff2f2;anther=#c7365e
shrubStyle|Hawaiian Hibiscus|cm=11;count=40;petals=5;width=0.56;cup=0.3;column=0.75;second.w=0.16;second.n=60;second.hook=0.05;second.pin=0.05;second.foot=0.4;second.axis=0.05|form=face;tip=crumple;throat=#ffd21a;blotch=#8c1f2c;second.form=spike;second.kind=hair;second.colour=#f7d24a
shrubStyle|Saskatoon Serviceberry|cm=15;count=420;w=0.42;n=9;floret=0.4;petals=5;width=0.22;stamens=6;stamenLength=0.24;eyeSize=0.15;foot=0.2;young=0.1;rise=0.7;lean=0.7;stand=1.2;planes=3;tone=1.8|form=spike;kind=;tip=strap;eye=#b9bd6a
shrubStyle|Dwarf Labrador Tea|cm=3.5;count=115;loose=1;floret=0.78;petals=5;width=0.25;n=9;stamens=7;stamenLength=1.15;antherSize=0.07;cards=5|form=patch;head=dome;thread=#ffffff;anther=#c9a25a
shrubStyle|White Arctic Heather|cm=0.9;count=130;neck=0.62;flare=3;w=0.44;lip=0.3;calyxLength=0.36;n1=2;hang=1;fan=0.12;lean=0.06;pedicel=0.7|form=tube;stem=#c0503c;calyx=#c9b24a
shrubStyle|Mexican Bush Sage|cm=24;count=60;w=0.085;n=90;floret=0.055;gapEvery=10;lean=0.6;young=0.35|form=spike;kind=fluff
shrubStyle|Poinsettia|cm=27;count=38;petals=7;layers=3;width=0.27;eyeSize=0.09;florets=14;cup=0.12;rise=0.75|form=face;tip=point;eye=#c9b83a
shrubStyle|Common Heath|cm=17;count=84;w=0.12;n=40;floret=0.075;nod=0;lean=0.1;young=0.2|form=spike;kind=tube;mouth=#ffe1ea;taper=cyl
shrubStyle|Sunshine Wattle|cm=11;count=170;w=0.34;n=16;floret=0.14;foot=0.25;lean=0.7;planes=2;young=0.15|form=spike;kind=fluff;taper=cone;stem=#8a8f4a
shrubStyle|Japanese Rose|cm=8.5;count=66;petals=5;width=0.58;pale=0.12;stamens=34;stamenLength=0.3;eyeSize=0.1;cup=0.24|form=face;tip=crumple;eye=#e2b838
shrubStyle|Chinese Snowball|cm=21;count=46;n=16;petals=5;width=0.5;eyeSize=0.08;cards=13;lift=0.05|form=patch;head=globe;eye=#e6ecb8
shrubStyle|Golden Bell|cm=4.6;count=4200;petals=4;width=0.3;eyeSize=0.08;cup=0.3;tone=1.8;along=9;rise=-0.15;hug=1;even=1|form=face;tip=strap;fresh=#ffe21f;throat=#f0a30a;eye=#e08a08
shrubStyle|Malabar Nut|cm=15;count=80;w=0.22;n=40;floret=0.17|form=spike;kind=bract;taper=round;top=#7d9a4a;tip=point;stem=#5f7d3a
shrubStyle|Indian Barberry|cm=8;count=150;hang=1;lean=0.5;w=0.24;n=17;floret=0.14;petals=6;width=0.5;eyeSize=0.26|form=spike;kind=;taper=loose;eye=#e39a12;stem=#a8432e
shrubStyle|Indian Indigo|cm=7.5;count=330;w=0.17;n=16;floret=0.15;lean=0.8;rise=1;tone=1.7;along=2|form=spike;kind=pea;taper=cone;fresh=#f0608a
shrubStyle|Guelder Rose|cm=11;count=84;rise=0.5;n=60;petals=5;width=0.4;bud=1;cards=3;depth=0.3;rays=8;second.petals=5;second.width=0.5;second.eyeSize=0.08|form=patch;head=flat;second.form=face;second.tip=round;second.eye=#e9eec4;second.colour=#fffef8
shrubStyle|Bell Heather|cm=3.8;count=330;n=22;w=0.22;floret=0.13;nod=-0.75;splay=0.4;gapEvery=4;lean=0.3;young=0.2|form=spike;kind=bell
shrubStyle|Common Rock Rose|cm=1.6;count=105;petals=5;width=0.54;stamens=40;stamenLength=0.24;eyeSize=0.1;cup=0.18|form=face;tip=crumple;anther=#f2b51e;eye=#d9a420
shrubStyle|Brunfelsia uniflora|cm=3.8;count=170;petals=5;width=0.52;eyeSize=0.11;cup=0.06|form=face;tip=round;eye=#fff7e2
shrubStyle|Brazilian Plume|cm=17;count=40;w=0.33;n=90;floret=0.15;nod=-0.72;splay=0.75;foot=0.05;planes=3;lean=0.12;young=0.1|form=spike;kind=tube;taper=round;mouth=#ffc3d8;stem=#6f8a45
shrubStyle|Wolf Apple|cm=9;count=100;petals=5;width=0.52;cup=0.08;stamens=0;eyeSize=0.17;fruit.cm=12;fruit.count=30;fruit.show=1;fruit.both=1;fruit.gloss=0.15|form=face;tip=point;eye=#f7c81e;fruit.form=berry;fruit.colour=#a5bd58
shrubStyle|Cochlospermum regium|cm=11;count=34;petals=5;width=0.6;stamens=46;stamenLength=0.32;cup=0.26|form=face;tip=heart;throat=#f0a000;thread=#f2a00c;anther=#d2700a
shrubStyle|Baccharis dracunculifolia|cm=5;count=150;depth=1.8;cards=7;n=26;petals=7;width=0.2|form=patch;head=cone;tip=strap
shrubStyle|Mimosa tenuiflora|cm=10;count=260;w=0.1;n=110;floret=0.07;foot=0.06;lean=0.35|form=spike;kind=fluff;taper=cyl
shrubStyle|Croton blanchetianus|cm=12;count=90;w=0.12;n=60;floret=0.06;petals=5;width=0.4|form=spike;kind=;taper=cone
shrubStyle|Jatropha mollissima|cm=7;count=40;n=14;petals=5;width=0.46;eyeSize=0.16;cards=5|form=patch;head=flat;eye=#c9b04a
shrubStyle|Ruellia asperula|cm=5;count=60;neck=0.4;flare=5;stamens=3;lip=0.18;n1=3;rise=0.8;second.petals=5;second.width=0.46;second.eyeSize=0.14|form=tube;second.form=face;second.tip=round;second.throat=#a81a12;second.eye=#6d0f0a
shrubStyle|Combretum lanceolatum|cm=12;count=84;w=0.24;n=200;hook=0.1;hair=0.012;pin=0.02;foot=0.05;lean=1.4;rise=0.4;tone=1.49|form=spike;kind=hair;taper=cyl
shrubStyle|Candle Bush|cm=34;count=30;w=0.11;n=120;floret=0.07;lean=0.04;planes=3;foot=0.08;young=0.25;rise=1.6|form=spike;kind=bract;taper=cone;stem=#a8842a;top=#e08a12
shrubStyle|Whitebrush|cm=9;count=330;w=0.17;n=34;floret=0.12;petals=4;width=0.5;lean=0.25|form=spike;kind=
shrubStyle|Trailing Lantana|cm=3.2;count=120;n=15;petals=5;width=0.54;eyeSize=0.16;cards=5;lift=0.3|form=patch;head=dome;eye=#fff6c8
shrubStyle|Brazilian Ragwort|cm=2.8;count=125;petals=10;width=0.13;eyeSize=0.24;cup=0.08;n1=6;rise=0.4;gather=0.95|form=face;tip=strap;eye=#d98a10
shrubStyle|Dwarf Delonix|cm=8;count=58;petals=5;width=0.4;stamens=10;stamenLength=0.95;antherSize=0.035;cup=0.16|form=face;tip=crumple;thread=#e8534a;anther=#8b3a2a;blotch=#f5d25a
shrubStyle|Pink Ball Tree|cm=19;count=95;n=19;petals=5;width=0.52;pale=0.3;eyeSize=0.12;cards=12;lift=1.1;hang=1|form=patch;head=globe;tip=round;eye=#ffe9c9
shrubStyle|Dombeya spectabilis|cm=9;count=90;n=18;petals=5;width=0.5;eyeSize=0.14;cards=7|form=patch;head=dome;eye=#eadb9a
shrubStyle|Uncarina grandidieri|cm=12;count=64;petals=5;width=0.6;eyeSize=0.17;cup=0.3;florets=0;clear=0.45|form=face;tip=round;blotch=#4d1238;eye=#3b0c2c
shrubStyle|Uncarina roeoesliana|cm=6;count=34;petals=5;width=0.6;eyeSize=0.12;cup=0.3;florets=0;clear=0.3|form=face;tip=round;throat=#d99a10;eye=#a86a10
shrubStyle|Miconia theaezans|cm=23;count=130;planes=3;lean=0.3;round=0.2;petals=5;w=0.4;branches=11;forks=4;floret=0.066;width=0.32;eyeSize=0.22;tone=1.65|form=panicle;eye=#e6d79a;stem=#9a9a62
shrubStyle|Brachyotum ledifolium|cm=4.6;count=230;neck=0.8;flare=2;w=0.33;band=0.6;lip=0.16;hang=1;lean=0.4|form=tube;fresh=#d3261f;mouth=#efe58a
shrubStyle|Gynoxys buxifolia|cm=2.8;count=80;petals=9;width=0.17;eyeSize=0.24;cup=0.08;n1=5;rise=1.2|form=face;tip=strap;eye=#c98a10
shrubStyle|Vallea stipularis|cm=5.2;count=150;petals=5;width=0.52;pale=0.1;stamens=12;stamenLength=0.26;cup=0.42;n1=3;rise=-0.25|form=face;tip=notch;throat=#8a1a3e
shrubStyle|Chuquiraga jussieui|cm=7.5;count=62;n=5;width=0.09;w=0.26;rows=2;cards=6;open=0.36;second.hairs=90;second.hair=0.024;second.coreSize=0.3;second.scale=0.66;second.stretch=0.8|form=bracts;place=goblet;second.form=puff;second.colour=#ffb03a;second.core=#d9741a
shrubStyle|Yellow Cordia|cm=6.4;count=140;petals=6;width=0.66;eyeSize=0.12;florets=0;cup=0.34;n1=2|form=face;tip=crumple;throat=#d9a50a;eye=#c98f08
shrubStyle|Scalesia affinis|cm=6;count=90;petals=11;width=0.2;eyeSize=0.4;cup=0.08;rise=0.9;florets=40|form=face;tip=notch;eye=#e8d79a
shrubStyle|Scalesia helleri|cm=8;count=90;petals=9;width=0.22;eyeSize=0.36;cup=0.08;rise=0.9;florets=40|form=face;tip=notch;eye=#e8dca6
shrubStyle|Miconia robinsoniana|cm=19;count=58;planes=3;lean=0.3;round=0.2;petals=5;w=0.4;branches=9;floret=0.075;width=0.3;eyeSize=0.2;tone=1.6|form=panicle;eye=#f3d7e2;stem=#c98a86;fresh=#c0508f
shrubStyle|Darwin’s Cotton|cm=8;count=46;petals=5;width=0.56;cup=0.3;column=0.75;second.w=0.16;second.n=60;second.hook=0.05;second.pin=0.05;second.foot=0.4;second.axis=0.05|form=face;tip=crumple;throat=#f7cf4a;blotch=#8a2346;second.form=spike;second.kind=hair;second.colour=#f5de9a
shrubStyle|Lecocarpus pinnatifidus|cm=5.5;count=58;petals=8;width=0.3;eyeSize=0.26;cup=0.08;rise=0.8|form=face;tip=notch;eye=#c98a12
shrubStyle|American Witch-hazel|cm=8.5;count=560;petals=4;width=0.13;eyeSize=0.12;cup=0.3;along=3;tone=1.8|form=face;tip=strap;eye=#8c4a22;fresh=#fff24d
shrubStyle|American Cranberrybush|cm=11;count=84;rise=0.5;n=60;petals=5;width=0.4;bud=1;cards=3;depth=0.3;rays=8;second.petals=5;second.width=0.5;second.eyeSize=0.08|form=patch;head=flat;second.form=face;second.tip=round;second.eye=#e9eec4;second.colour=#fffef8
shrubStyle|Pussy Willow|cm=4.8;count=1500;along=5;w=0.33;n=70;floret=0.14;foot=0.12;lean=0.8;tone=1.6;hug=1|form=spike;kind=fluff;taper=round;fresh=#e2e3e0;stem=#5a2f20
shrubStyle|Chokecherry|cm=17;count=165;hang=1;lean=0.5;w=0.2;n=26;floret=0.115;young=0.1;gloss=0.4;fruit.cm=17;fruit.count=165;fruit.hang=1;fruit.lean=0.5;fruit.w=0.2;fruit.n=26;fruit.floret=0.115;fruit.young=0.1;fruit.gloss=0.4|form=spike;kind=berry;taper=loose;fruit.form=spike;fruit.kind=berry;fruit.taper=loose
shrubStyle|Northern Bush-honeysuckle|cm=2;count=90;neck=0.34;flare=4;lip=0.24;stamens=4;n1=3;rise=0.6;second.petals=5;second.width=0.3;second.eyeSize=0.14|form=tube;second.form=face;second.tip=strap;second.eye=#d98a12
shrubStyle|Spindle|cm=3;count=260;n=9;petals=4;width=0.32;cards=3;fruit.cm=4.8;fruit.count=330;fruit.n1=2;fruit.show=1;fruit.planes=2|form=patch;head=dome;fruit.form=capsule;fruit.colour=#ee4a8c
shrubStyle|Goji|cm=1.8;count=230;petals=5;width=0.42;stamens=5;stamenLength=0.6;cup=0.2;along=2;fruit.cm=3.3;fruit.count=330;fruit.show=1;fruit.w=0.28;fruit.along=2|form=face;tip=round;throat=#5a2f73;fruit.form=berry;fruit.colour=#f0391c
shrubStyle|Goumi|cm=1.9;count=170;neck=0.6;flare=3;w=0.3;hang=1;along=2;fruit.cm=4.4;fruit.count=280;fruit.show=1;fruit.w=0.33;fruit.speckle=1;fruit.along=2;fruit.hang=1.4|form=tube;fruit.form=berry;fruit.colour=#d92a1c
shrubStyle|Common Cotoneaster|cm=1.2;count=120;urn=1;w=0.42;n1=2;hang=0.4;fruit.cm=0.95;fruit.count=240;fruit.n=2.6;fruit.show=1;fruit.hang=0.6;fruit.gloss=0.45;fruit.clear=0.08|form=tube;fruit.form=bead;fruit.colour=#c5252b
shrubStyle|Sweet Briar|cm=4.8;count=110;petals=5;width=0.52;pale=0.45;stamens=34;stamenLength=0.3;eyeSize=0.1;cup=0.24;fruit.cm=2.4;fruit.count=130;fruit.w=0.34|form=face;tip=heart;eye=#e2b838;fruit.form=berry
shrubStyle|Common Alpine Rose|cm=5;count=62;petals=5;width=0.52;pale=0.3;stamens=34;stamenLength=0.3;eyeSize=0.1;cup=0.24;fruit.cm=2.8;fruit.count=70;fruit.w=0.3|form=face;tip=heart;eye=#e2b838;fruit.form=berry
shrubStyle|French Rose|cm=5.8;count=26;petals=5;width=0.52;pale=0.35;stamens=34;stamenLength=0.3;eyeSize=0.1;cup=0.24;layers=2;rise=0.8;fruit.cm=2.2;fruit.count=36;fruit.w=0.4|form=face;tip=heart;eye=#e2b838;fruit.form=berry
shrubStyle|Burnet Rose|cm=4.2;count=84;petals=5;width=0.52;pale=0.1;stamens=34;stamenLength=0.3;eyeSize=0.1;cup=0.24;rise=0.6;fruit.cm=1.9;fruit.count=90|form=face;tip=heart;eye=#e2b838;throat=#fff3b8;fruit.form=berry
shrubStyle|European Dewberry|cm=3;count=74;petals=5;width=0.44;stamens=22;stamenLength=0.3;rise=0.8;fruit.cm=2.4;fruit.count=80;fruit.n=14|form=face;tip=round;eye=#cfd48e;fruit.form=berry
shrubStyle|Mezereon|cm=2.7;count=9000;petals=4;width=0.34;pale=0.3;eyeSize=0.12;cup=0.14;lift=0.15;along=13;rise=0.12;around=1;leafless=1;even=1;tone=1.7;fruit.cm=1.1;fruit.count=260;fruit.along=4;hug=1|form=face;tip=point;eye=#f7c64a;fresh=#f08cc4;fruit.form=berry
shrubStyle|Black Broom|cm=15;count=80;w=0.15;floret=0.14;n=24;lean=0.1;rise=1.5;fruit.cm=12;fruit.count=50;fruit.n=12;fruit.w=0.2;fruit.floret=0.2|form=spike;kind=pea;taper=cone;fruit.form=spike;fruit.kind=pea
shrubStyle|German Broom|cm=3.3;count=150;w=0.34;floret=0.29;n=9;lean=0.35;fruit.cm=3.4;fruit.count=60;fruit.n=8;fruit.w=0.24;fruit.floret=0.24|form=spike;kind=pea;fruit.form=spike;fruit.kind=pea
shrubStyle|Common Broom|cm=2.6;count=470;w=0.42;n=3;floret=0.68;foot=0.25;young=0.1;along=3;fruit.cm=3;fruit.count=220;fruit.n=2;fruit.w=0.3;fruit.floret=0.5|form=spike;kind=pea;fruit.form=spike;fruit.kind=pea
shrubStyle|Lingonberry|cm=2.2;count=60;hang=1;lean=0.5;n=7;w=0.34;floret=0.24;nod=1;fruit.cm=0.68;fruit.count=48;fruit.n=3.4;fruit.show=1;fruit.gloss=0.5;fruit.hang=0.8;fruit.seat=0.85;fruit.clear=0.17;fruit.stand=0.35|form=spike;kind=bell;taper=loose;fruit.form=bead;fruit.colour=#d81f2c
shrubStyle|Annatto|cm=8;count=90;petals=5;width=0.52;pale=0.3;stamens=44;stamenLength=0.34;cup=0.2;fruit.cm=6;fruit.count=74;fruit.hairs=80;fruit.hair=0.05;fruit.coreSize=0.62;fruit.show=1;fruit.both=1;fruit.n1=3;fruit.lift=0.3|form=face;tip=round;thread=#e9a7bd;anther=#a8487a;fruit.form=puff;fruit.core=#8e2a20;fruit.colour=#b83a2a
shrubStyle|Aak|cm=9;count=34;n=9;petals=5;width=0.4;pale=0.75;eyeSize=0.24;florets=8;cards=7|form=patch;head=dome;tip=point;eye=#efe6ea
shrubStyle|Dyer's Greenweed|cm=4.5;count=300;w=0.27;floret=0.24;n=9;lean=0.2;fruit.cm=6;fruit.count=110;fruit.n=10;fruit.w=0.2;fruit.floret=0.2|form=spike;kind=pea;taper=cone;fruit.form=spike;fruit.kind=pea
shrubStyle|Wild Privet|cm=15;count=330;planes=3;lean=0.6;round=0.2;petals=4;w=0.36;branches=11;forks=3;floret=0.125;width=0.46;eyeSize=0.13;stand=1;rise=0.8;tone=1.8;fruit.cm=6.5;fruit.count=120;fruit.n=11;fruit.cards=7;fruit.depth=1.2|form=panicle;tip=point;eye=#ddd694;fruit.form=berry;fruit.place=head;fruit.head=cone
shrubStyle|Common Dogwood|cm=9;count=105;n=24;petals=4;width=0.32;eyeSize=0.16;stamens=4;stamenLength=0.9;cards=6;depth=0.4;fruit.cm=7;fruit.count=90;fruit.n=12;fruit.cards=5|form=patch;head=flat;tip=point;eye=#e6e2a4;fruit.form=berry;fruit.place=head;fruit.head=flat
shrubStyle|Wayfaring Tree|cm=11;count=74;petals=5;width=0.44;n=30;eyeSize=0.16;stamens=5;stamenLength=1.1;cards=7;depth=0.5;fruit.cm=8;fruit.count=70;fruit.n=16;fruit.cards=6|form=patch;head=flat;eye=#eadf9c;anther=#efe3a5;fruit.form=berry;fruit.place=head;fruit.head=flat
shrubStyle|Bridewort|cm=14;count=120;planes=3;lean=0.1;round=0.2;petals=5;w=0.23;branches=15;forks=2;floret=0.075;width=0.46;eyeSize=0.24;rise=1.4;climb=0.7;fruit.cm=9;fruit.count=60;fruit.n=80;fruit.w=0.18;fruit.floret=0.06|form=panicle;eye=#f7d3e4;fruit.form=spike;fruit.kind=berry
shrubStyle|Common Barberry|cm=6;count=170;hang=1;lean=0.5;w=0.26;n=15;floret=0.15;petals=6;width=0.5;eyeSize=0.26;fruit.cm=5.5;fruit.count=170;fruit.hang=1;fruit.lean=0.5;fruit.w=0.24;fruit.n=11;fruit.floret=0.16;fruit.young=0.1|form=spike;kind=;taper=loose;eye=#e39a12;fruit.form=spike;fruit.kind=berry;fruit.taper=loose
shrubStyle|American Beautyberry|fruit.cm=4.6;fruit.count=520;fruit.n=15;fruit.cards=4;fruit.along=4;fruit.hug=1;fruit.tone=2.3|fruit.form=berry;fruit.place=head;fruit.head=globe
shrubStyle|Japanese Beautyberry|fruit.cm=3;fruit.count=560;fruit.n=12;fruit.cards=3;fruit.along=4;fruit.hug=1;fruit.tone=2.3|fruit.form=berry;fruit.place=head;fruit.head=globe
shrubStyle|Red Osier Dogwood|fruit.cm=8;fruit.count=125;fruit.n=14;fruit.cards=5|fruit.form=berry;fruit.place=head;fruit.head=flat;fruit.stem=#a8483a
shrubStyle|Common Snowberry|fruit.cm=1.5;fruit.count=150;fruit.n=5;fruit.tone=1.75;fruit.gloss=0.1;fruit.dome=0.25;fruit.hang=0.6|fruit.form=bead
shrubStyle|Mountain Snowberry|fruit.cm=1.35;fruit.count=190;fruit.n=2.4;fruit.tone=1.75;fruit.gloss=0.1;fruit.dome=0.25;fruit.hang=0.6|fruit.form=bead
shrubStyle|Red Elderberry|fruit.cm=10;fruit.count=62;fruit.n=34;fruit.cards=9;fruit.depth=1.3|fruit.form=berry;fruit.place=head;fruit.head=cone;fruit.stem=#7a3324
shrubStyle|Japanese Barberry|fruit.cm=1.9;fruit.count=330;fruit.w=0.34;fruit.along=3|fruit.form=berry
shrubStyle|Camu Camu|fruit.cm=3.2;fruit.count=480;fruit.w=0.42;fruit.along=3;fruit.tone=2|fruit.form=berry
shrubStyle|Japanese Skimmia|fruit.cm=1.15;fruit.count=62;fruit.n=13;fruit.rise=1.2;fruit.gloss=0.55;fruit.lift=1|fruit.form=bead
shrubStyle|Horopito|fruit.cm=0.9;fruit.count=150;fruit.n=2.2;fruit.along=2;fruit.hang=0.2;fruit.gloss=0.3|fruit.form=bead
shrubStyle|Rangiora|cm=27;count=40;n1=4;fan=0.75;planes=2;lean=0.9;round=0.35;petals=5;w=0.42;climb=0.2;foot=0.08;branches=20;forks=13;floret=0.032;width=0.56;stalk=0.009;eyeSize=0.2;tone=2.3;rise=-0.75;apart=0.6|form=panicle;eye=#f6ecb8;stem=#e4dcc0
shrubStyle|Kawakawa|cm=9;count=95;w=0.11;n=120;floret=0.046;lean=0.12;planes=3;foot=0.12;rise=2.2;tone=1.5;along=1|form=spike;kind=berry;taper=round;stem=#6d8a3a
shrubStyle|Karamū|fruit.cm=4.2;fruit.count=500;fruit.n=14;fruit.cards=3;fruit.along=4;fruit.hug=1;fruit.tone=1.9|fruit.form=berry;fruit.place=head;fruit.head=globe
shrubStyle|Taupata|fruit.cm=3;fruit.count=170;fruit.n=9;fruit.cards=3;fruit.along=3;fruit.hug=1;fruit.tone=1.9|fruit.form=berry;fruit.place=head;fruit.head=globe
shrubStyle|Inaka|cm=4.5;count=120;w=0.3;n=9;floret=0.17;nod=1;lean=0.6;planes=2;tone=1.5|form=spike;kind=bell;taper=loose;stem=#a8793f
shrubHabit|Lychnophora ericoides|stout=2.3;leggy=1|
shrubHabit|Cochlospermum regium|stout=1.3;leggy=1|
shrubHabit|Wolf Apple|stout=1.7|
shrubHabit|Dwarf Delonix|stout=2.4;leggy=1|
shrubHabit|Golden Bell|stout=0.8|
shrubHabit|King Protea|light=1.3|
shrubHabit|Silky Emu Bush|light=1.4|
shrubHabit|Goji|stout=0.62|
shrubHabit|European Dewberry|trailing=0.45;stout=0.8|
shrubHabit|Rangiora|stout=1.7;leggy=1|
shrubHabit|Kawakawa|stout=1.2;leggy=1;zigzag=1;joints=1.35;twigs=1.9|
shrubHabit|Taupata|stout=1.3|
shrubHabit|Inaka|stout=1.1;leggy=1|
shrubLeaf|Rosemary|width=0.2;pairs=10;rise=0.42;tuft=1;needled=1;thin=0.46;lengthScale=1.2;dense=0.95|
shrubLeaf|Winter Heath|width=0.17;pairs=9;rise=0.2;tuft=1;needled=1;thin=0.5;lengthScale=1.45;dense=1.05|
shrubLeaf|Bell Heather|width=0.16;pairs=9;rise=0.2;tuft=1;needled=1;thin=0.5;lengthScale=1.5;dense=1.05|
shrubLeaf|White Arctic Heather|width=0.05;scales=1;rows=17;rise=0.06;lengthScale=1.7;upright=2.4;dense=1.38|
shrubLeaf|Silky Emu Bush|width=0.13;dense=1.18|
shrubLeaf|Common Heath|width=0.18;pairs=8;rise=0.36;tuft=1;needled=1;thin=0.6;lengthScale=1.75;dense=1|
shrubLeaf|Western Gorse|width=0.05;lengthScale=0.95;dense=1.18|form=lance
shrubLeaf|Chuquiraga jussieui|width=0.2;pairs=8;rise=0.42;tuft=1;needled=1;thin=0.75;lengthScale=1.7;dense=0.95|
shrubLeaf|Lychnophora ericoides|width=0.055;lengthScale=0.95;dense=1.05;tipSpray=1|
shrubLeaf|Dwarf Birch|lengthScale=0.62;dense=1.08|
shrubLeaf|Cochlospermum regium|dense=0.6|
shrubLeaf|Guelder Rose|tooth=0.028;dense=0.95|
shrubLeaf|American Cranberrybush|tooth=0.024|
shrubLeaf|Princess Flower|width=0.23;dense=1.15|
shrubLeaf|Lingonberry|width=0.3;lengthScale=1.05|
shrubLeaf|Common Cotoneaster|width=0.36;lengthScale=0.76;dense=1|form=ellipse
shrubLeaf|Mezereon|dense=0.4|
shrubLeaf|Chokecherry|dense=1.35|
shrubLeaf|Common Hazel|width=0.41;ribs=9;teeth=21;lengthScale=0.72;dense=1.08|form=elm
shrubLeaf|American Witch-hazel|width=0.4;teeth=12;lengthScale=0.72;dense=0.62|form=elm
shrubLeaf|Japanese Spicebush|depth=0.34;tooth=0;lengthScale=0.8|palm=rounded
shrubLeaf|Native Fuchsia|width=0.27;lengthScale=0.72;dense=1.1|form=oblong
shrubLeaf|Glossy Abelia|lengthScale=0.84;dense=1|
shrubLeaf|Japanese Barberry|lengthScale=0.8;dense=1|
shrubLeaf|Common Snowberry|lengthScale=0.88;dense=1.1|
shrubLeaf|German Broom|width=0.17;lengthScale=0.82;dense=1.25|form=lance
shrubLeaf|Coastal Rosemary|lengthScale=0.8;dense=1.15|
shrubLeaf|Red Elderberry|compound=1;slender=0.4;petiolule=0.03;tooth=0.12;lengthScale=1.15|
shrubLeaf|Dog Rose|compound=1;slender=0.44;petiolule=0.03;tooth=0.14;lengthScale=1.1|
shrubLeaf|Leadplant|compound=1;slender=0.33;petiolule=0.02;pairs=9;lengthScale=1.35;dense=0.9|
shrubLeaf|Red Sesbania|compound=1;slender=0.3;petiolule=0.02;pairs=9;lengthScale=1.25;dense=0.8|
shrubLeaf|Candle Bush|compound=1;slender=0.36;petiolule=0.03;pairs=8;lengthScale=1.75;dense=0.62|
shrubLeaf|Indian Indigo|compound=1;slender=0.38;petiolule=0.03;lengthScale=1.05|
shrubLeaf|Cape Honeysuckle|compound=1;slender=0.42;petiolule=0.03;tooth=0.12|
shrubLeaf|Brazilian Ragwort|compound=1;slender=0.26;petiolule=0.03;tooth=0.2|
shrubLeaf|Sickle Bush|divided=1;finePinnules=1;pairs=6;pinnae=10|
shrubLeaf|Fairy Duster|divided=1;finePinnules=1;pairs=3;pinnae=9;dense=0.62|
shrubLeaf|Cerrado Powder Puff|divided=1;finePinnules=1;pairs=4;pinnae=12|
shrubLeaf|Mimosa tenuiflora|divided=1;finePinnules=1;pairs=5;pinnae=10;dense=0.8|
shrubLeaf|Sunshine Wattle|divided=1;finePinnules=1;pairs=5;pinnae=8|
shrubLeaf|Dwarf Delonix|divided=1;finePinnules=1;pairs=6;pinnae=8;lengthScale=1.3|
shrubLeaf|Scalesia helleri|divided=1;lobedPinnae=1;pairs=4;pinnae=4|
shrubLeaf|Lecocarpus pinnatifidus|compound=1;slender=0.4;petiolule=0;width=0.3;pairs=5;tooth=0.1;lengthScale=1.7|
profileExtra|American Elderberry|compound=1|
profileExtra|Salmonberry|compound=1|
profileExtra|Fairy Duster|compound=1;divided=1;finePinnules=1|
profileExtra|White Arctic Heather|upright=2.4|
profileExtra|Sunshine Wattle|compound=1;divided=1;finePinnules=1|
profileExtra|Japanese Rose|compound=1|
profileExtra|Indian Indigo|compound=1;slender=0.38;petiolule=0.03|
profileExtra|Blushing Bride|compound=1|
profileExtra|Lychnophora ericoides|tipSpray=1|
profileExtra|Mimosa tenuiflora|compound=1;divided=1;finePinnules=1|
profileExtra|Candle Bush|compound=1;slender=0.36;petiolule=0.03|
profileExtra|Brazilian Ragwort|compound=1;slender=0.26;petiolule=0.03|
profileExtra|Dwarf Delonix|compound=1;divided=1;finePinnules=1|
profileExtra|Galápagos Tomato|compound=1|
profileExtra|Lecocarpus pinnatifidus|compound=1;slender=0.4;petiolule=0|
profileExtra|Scalesia helleri|compound=1;divided=1;lobedPinnae=1|
profileExtra|Spindle|bracts=4|
profileExtra|Alder Buckthorn|arcuate=1|
profileExtra|Goji|bracts=5|
profileExtra|Dyer's Greenweed|bracts=3|
profileExtra|Spurge Laurel|bracts=4|
profileExtra|Wild Privet|bracts=4|
profileExtra|Goumi|gumWax=0.15|
profileExtra|Purging Buckthorn|bracts=4;arcuate=1|
profileExtra|Autumn Olive|bracts=4;gumWax=0.29|
profileExtra|Common Dogwood|bracts=4;arcuate=1|
profileExtra|Alpine Currant|bracts=5;spread=1.34|
profileExtra|Sweet Briar|compound=1;slender=0.45;petiolule=0.035;firstPair=0.124;lastPair=0.651;terminalWidth=0.32|
profileExtra|Common Alpine Rose|compound=1;slender=0.392;petiolule=0.026;firstPair=0.102;lastPair=0.716;terminalWidth=0.249|
profileExtra|Mezereon|tipSpray=1;bracts=4|
profileExtra|Rosemary-Leaved Willow|bracts=1;gumWax=0.23|
profileExtra|Purple Willow|bracts=1;gumWax=0.21;acuminate=0.19|
profileExtra|Creeping Willow|bracts=1;gumWax=0.46|
profileExtra|Bridewort|bracts=5;acuminate=0.24|
profileExtra|Black Broom|compound=1;slender=0.263;petiolule=0.084;terminalWidth=0.284;bracts=3|
profileExtra|Common Broom|compound=1;slender=0.222;terminalWidth=0.253;bracts=3|
profileExtra|German Broom|bracts=3;acuminate=0.22|
profileExtra|French Rose|compound=1;slender=0.407;petiolule=0.037;firstPair=0.195;lastPair=0.525;terminalWidth=0.332|
profileExtra|European Dewberry|compound=1;slender=0.362;petiolule=0.053;terminalWidth=0.451|
profileExtra|Burnet Rose|compound=1;slender=0.444;petiolule=0.027;firstPair=0.14;lastPair=0.733;terminalWidth=0.254|
profileExtra|Horopito|sunTile=1.22|marks=horopito
profileExtra|Rangiora|turned=19|marks=rangiora
profileExtra|Kawakawa||marks=kawakawa
profileExtra|Inaka|tipSpray=1;upright=0.9|marks=slim
profileExtra|Dog Rose|compound=1;slender=0.44;petiolule=0.03|
profileExtra|Red Elderberry|compound=1;slender=0.4;petiolule=0.03|
profileExtra|Cerrado Powder Puff|compound=1;divided=1;finePinnules=1|
profileExtra|Leadplant|compound=1;slender=0.33;petiolule=0.02|
profileExtra|Sickle Bush|compound=1;divided=1;finePinnules=1|
profileExtra|Red Sesbania|compound=1;slender=0.3;petiolule=0.02|
profileExtra|Cape Honeysuckle|compound=1;slender=0.42;petiolule=0.03|
shrubProfile|Nannyberry|berries=4;nodes=3;fruitScale=1.1|
shrubProfile|American Hazelnut|berries=4;nodes=3;fruitScale=1.1|
shrubProfile|Chokecherry|berries=13;nodes=2;fruitScale=0.24|architecture=vase
shrubProfile|Gray Dogwood|berries=4;nodes=3;fruitScale=1.1|
shrubProfile|Black Chokeberry|berries=8;nodes=1;fruitScale=1.48|
shrubProfile|Winterberry|berries=3;nodes=4|
shrubProfile|Ber|anchorShoots=1|architecture=cushion
shrubProfile|Pilu|anchorShoots=1|architecture=fountain
shrubProfile|Kerda|anchorShoots=1|
shrubProfile|Gugal|anchorShoots=1|
shrubProfile|Aak|anchorShoots=1|
shrubProfile|Red Huckleberry|berries=1;nodes=2|
shrubProfile|Bog Blueberry|berries=2;nodes=2|
shrubProfile|White Arctic Heather|bellScale=1.86|architecture=cushion
shrubProfile|Common Heath|bellScale=1.88|architecture=vase
shrubProfile|Japanese Spicebush||architecture=vase
shrubProfile|Chinese Snowball|flowerScale=1.59|architecture=fountain
shrubProfile|Golden Bell||architecture=fountain
shrubProfile|Andean Fuchsia|tubeLength=2.34|architecture=fountain
shrubProfile|Andean Blueberry|berries=2;nodes=3|
shrubProfile|Malabar Nut|flowerFrequency=0.43;flowerScale=1.056|architecture=vase
shrubProfile|Indian Barberry|bellScale=1.39|
shrubProfile|Pincushion Protea|flowerScale=1.396|architecture=cushion
shrubProfile|Blushing Bride|flowerScale=1.153|
shrubProfile|Bell Heather|bellScale=1.746;bellSpike=1|
shrubProfile|Common Rock Rose|flowerScale=1.336|architecture=prostrate
shrubProfile|Camu Camu|berries=2;nodes=4|architecture=vase
shrubProfile|Brunfelsia uniflora|flowerFrequency=0.53;flowerScale=1.08|
shrubProfile|Brazilian Plume|flowerFrequency=0.66;flowerScale=1.21|architecture=vase
shrubProfile|Climbing Fuchsia|flowerFrequency=0.697;flowerScale=1.24|architecture=fountain
shrubProfile|Dwarf Cashew||architecture=prostrate
shrubProfile|Wolf Apple|flowerFrequency=0.45;flowerScale=1.07|architecture=vase
shrubProfile|Cochlospermum regium|flowerFrequency=0.738;flowerScale=1.52|architecture=vase
shrubProfile|Lychnophora ericoides||architecture=columnar
shrubProfile|Baccharis dracunculifolia|flowerFrequency=0.398;flowerScale=0.626|architecture=vase
shrubProfile|Mimosa tenuiflora|flowerFrequency=0.289;flowerScale=0.776|architecture=vase
shrubProfile|Croton blanchetianus|flowerFrequency=0.338;flowerScale=0.559|
shrubProfile|Jatropha mollissima|flowerFrequency=0.322;flowerScale=0.713|architecture=vase
shrubProfile|Ruellia asperula|flowerFrequency=0.681;flowerScale=0.977|architecture=vase
shrubProfile|Combretum lanceolatum|flowerFrequency=0.478;flowerScale=0.88|architecture=fountain
shrubProfile|Candle Bush|flowerFrequency=0.702;flowerScale=1.46|architecture=vase
shrubProfile|Whitebrush|flowerFrequency=0.501;flowerScale=0.723|architecture=fountain
shrubProfile|Trailing Lantana|flowerFrequency=0.629;flowerScale=1.185|architecture=prostrate
shrubProfile|Brazilian Ragwort|flowerFrequency=0.71;flowerScale=0.936|architecture=vase
shrubProfile|Dwarf Delonix|flowerFrequency=0.614;flowerScale=1.64|architecture=cushion
shrubProfile|Pink Ball Tree|flowerDrop=2.67;flowerFrequency=0.52;flowerScale=1.548|
shrubProfile|Dombeya spectabilis|flowerFrequency=1.39;flowerScale=1.38|architecture=vase
shrubProfile|Dracaena reflexa||architecture=vase
shrubProfile|Uncarina grandidieri|caudex=0.34;flowerScale=1.416|architecture=vase
shrubProfile|Uncarina roeoesliana|caudex=0.214;flowerScale=1.536|
shrubProfile|Annatto|flowerFrequency=0.47;flowerScale=1.26|
shrubProfile|Red Angel’s Trumpet|flowerFrequency=0.468;flowerScale=1.42;funnel=0.315;tubeLength=2.309|architecture=fountain
shrubProfile|White Angel’s Trumpet|flowerFrequency=0.525;flowerScale=1.51;funnel=0.35;tubeLength=2.176|
shrubProfile|Miconia theaezans|flowerFrequency=0.59;flowerScale=0.877|architecture=vase
shrubProfile|Cavendishia bracteata|bellScale=1.69|architecture=fountain
shrubProfile|Blue Iochroma|flowerFrequency=0.912;flowerScale=1.149;funnel=0.169;tubeLength=2.68|architecture=vase
shrubProfile|Gynoxys buxifolia|flowerFrequency=0.581;flowerScale=1.086|
shrubProfile|Hesperomeles ferruginea|berries=3;nodes=3|
shrubProfile|Brachyotum ledifolium|bellScale=1.804|architecture=vase
shrubProfile|Vaccinium floribundum|berries=3;nodes=4|architecture=cushion
shrubProfile|Vallea stipularis|bellScale=1.583|
shrubProfile|Chuquiraga jussieui|flowerFrequency=1.38;flowerScale=1.43|architecture=vase
shrubProfile|Yellow Cordia|flowerFrequency=0.724;flowerScale=1.179|architecture=cushion
shrubProfile|Scalesia affinis|flowerFrequency=0.49;flowerScale=0.856|
shrubProfile|Miconia robinsoniana|flowerFrequency=0.586;flowerScale=1.136|architecture=vase
shrubProfile|Darwin’s Cotton|flowerFrequency=0.543;flowerScale=1.417|
shrubProfile|Galápagos Tomato|berries=5;nodes=4|architecture=cushion
shrubProfile|Lecocarpus pinnatifidus|flowerFrequency=0.713;flowerScale=1.223|architecture=cushion
shrubProfile|Cryptocarpus pyriformis||architecture=cushion
shrubProfile|Scalesia helleri|flowerFrequency=0.386;flowerScale=0.874|architecture=cushion
shrubProfile|Tiquilia nesiotica||architecture=prostrate
shrubProfile|Haskap|flowerFrequency=0.86;funnel=0.29;tubeLength=0.64|
shrubProfile|Spindle|flowerFrequency=1.8;flowerScale=0.31|architecture=vase
shrubProfile|Alder Buckthorn|flowerFrequency=1.58;flowerScale=0.24|
shrubProfile|Sea Buckthorn|berries=4;nodes=4;fruitScale=0.55|
shrubProfile|Goji|nodes=3;flowerFrequency=1.31;flowerScale=0.47;fruitScale=0.83|architecture=fountain
shrubProfile|Dyer's Greenweed|flowerFrequency=0.76;flowerScale=0.78|
shrubProfile|Spurge Laurel|nodes=2;flowerFrequency=1.89;flowerScale=0.34;fruitScale=0.6|architecture=layered
shrubProfile|Wild Privet|nodes=4;flowerFrequency=1.63;flowerScale=0.67;fruitScale=0.27|
shrubProfile|Goumi|nodes=2;flowerFrequency=1.16;fruitScale=0.42;funnel=0.37;tubeLength=0.53|
shrubProfile|Purging Buckthorn|nodes=3;flowerFrequency=1.46;flowerScale=0.2;fruitScale=0.68|architecture=vase
shrubProfile|Autumn Olive|nodes=4;flowerFrequency=1.69;flowerScale=0.34;fruitScale=0.52|architecture=cushion
shrubProfile|Common Dogwood|nodes=1;flowerFrequency=1.43;flowerScale=0.425;fruitScale=0.53|architecture=vase
shrubProfile|Fly Honeysuckle|nodes=2;flowerFrequency=1.27;fruitScale=0.445;funnel=0.404;tubeLength=0.775|
shrubProfile|Wayfaring Tree|nodes=1;flowerFrequency=1.38;flowerScale=0.46;fruitScale=0.42|
shrubProfile|Common Barberry|nodes=4;bellScale=0.85;fruitScale=0.356|architecture=fountain
shrubProfile|Alpine Currant|nodes=3;flowerFrequency=1.04;flowerScale=0.384;fruitScale=0.415|architecture=cushion
shrubProfile|Common Cotoneaster|nodes=2;flowerFrequency=0.94;fruitScale=0.72;funnel=0.636;tubeLength=0.642|architecture=layered
shrubProfile|Sweet Briar|nodes=1;flowerFrequency=1.24;flowerScale=0.76;fruitScale=0.52|
shrubProfile|Common Alpine Rose|nodes=1;flowerFrequency=0.54;flowerScale=0.473;fruitScale=0.58|architecture=fountain
shrubProfile|Steppe Cherry|nodes=2;flowerFrequency=1.95;flowerScale=1.015;fruitScale=0.54|
shrubProfile|Mezereon|nodes=3;flowerFrequency=2.47;flowerScale=0.491;fruitScale=0.31|architecture=columnar
shrubProfile|Rosemary-Leaved Willow|flowerFrequency=0.56;flowerScale=0.24|
shrubProfile|Purple Willow|flowerFrequency=0.39;flowerScale=0.25|architecture=vase
shrubProfile|Creeping Willow|flowerFrequency=1.69;flowerScale=0.435|architecture=prostrate
shrubProfile|Bridewort|flowerFrequency=1.69;flowerScale=1.19|architecture=columnar
shrubProfile|Black Broom|flowerFrequency=1.43;flowerScale=1.48|architecture=vase
shrubProfile|Common Broom|flowerFrequency=2.62;flowerScale=1.18|architecture=columnar
shrubProfile|German Broom|flowerFrequency=1.89;flowerScale=0.92|architecture=cushion
shrubProfile|French Rose|nodes=1;flowerFrequency=0.215;flowerScale=1.11;fruitScale=0.53|
shrubProfile|European Dewberry|nodes=1;flowerFrequency=2.46;flowerScale=0.72;fruitScale=0.36|architecture=prostrate
shrubProfile|Burnet Rose|nodes=1;flowerFrequency=0.47;flowerScale=0.67;fruitScale=0.46|architecture=cushion
shrubProfile|Horopito|berries=2;nodes=2|
shrubProfile|Rangiora|finish.undersideMix=0.42;finish.transmission=0.8|architecture=vase;finish.underside=#eef2dc
shrubProfile|Kawakawa||architecture=vase
shrubProfile|Karamū|berries=3;nodes=3|
shrubProfile|Taupata|berries=3;nodes=2|
shrubProfile|Inaka||architecture=columnar
shrubProfile|American Beautyberry|berries=10;nodes=4|
shrubProfile|Highbush Blueberry|berries=6;nodes=2|
shrubProfile|Red Osier Dogwood|berries=9;nodes=1|
shrubProfile|Mountain Snowberry|berries=3;nodes=3|
shrubProfile|Blackthorn|berries=2;nodes=2|
shrubProfile|Japanese Beautyberry|berries=7;nodes=3|
shrubProfile|Chilean Guava|berries=1;nodes=2|
shrubProfile|Silky Emu Bush|nodes=1|architecture=vase
shrubProfile|Native Fuchsia|nodes=1|architecture=fountain
shrubProfile|White Correa|nodes=1|architecture=cushion
shrubProfile|Grey Spider Flower|nodes=1|architecture=layered
shrubProfile|Heath Banksia|nodes=1|architecture=columnar
shrubProfile|Spiny Saltbush|nodes=1|architecture=layered
shrubProfile|Showy Honey Myrtle|nodes=1|architecture=vase
shrubProfile|Scarlet Honey Myrtle|nodes=1|architecture=fountain
shrubProfile|Sweet Mock Orange|nodes=1|architecture=fountain
shrubProfile|Cape Jasmine|nodes=1|architecture=cushion
shrubProfile|Japanese Holly|berries=2;nodes=2|architecture=columnar
shrubProfile|Japanese Skimmia|berries=9;nodes=1|architecture=cushion
shrubProfile|Glossy Abelia|nodes=1|architecture=fountain
shrubProfile|Common Lilac|nodes=1|architecture=vase
shrubProfile|Japanese Camellia|nodes=1|architecture=columnar
shrubProfile|Japanese Barberry|berries=2;nodes=3|architecture=fountain
shrubProfile|Common Snowberry|berries=5;nodes=2|architecture=fountain
shrubProfile|Red Elderberry|berries=15;nodes=1|architecture=vase
shrubProfile|Arrowwood Viburnum|nodes=1|architecture=vase
shrubProfile|Northern Spicebush|berries=1;nodes=3|architecture=layered
shrubProfile|Northern Bayberry|berries=6;nodes=3|architecture=cushion
shrubProfile|Red Flowering Currant|nodes=1|architecture=vase
shrubProfile|New Jersey Tea|nodes=1|architecture=cushion
shrubProfile|Arizona Rosewood|nodes=1|architecture=vase
shrubProfile|California Buckwheat|nodes=1|architecture=layered
shrubProfile|Texas Sage|nodes=1|architecture=cushion
shrubProfile|Apache Plume|nodes=1|architecture=fountain
shrubProfile|Rubber Rabbitbrush|nodes=1|architecture=vase
shrubProfile|Black Sage|nodes=1|architecture=fountain
shrubProfile|Coyote Brush|nodes=1|architecture=layered
shrubProfile|California Flannelbush|nodes=1|architecture=vase
shrubProfile|Bearberry|berries=4;nodes=1|architecture=prostrate
shrubProfile|Eastern Wintergreen|berries=1;nodes=2|architecture=prostrate
shrubProfile|Bilberry|berries=1;nodes=2|architecture=cushion
shrubProfile|Dwarf Stone Pine|nodes=1|architecture=layered
shrubProfile|Creeping Juniper|nodes=1|architecture=prostrate
shrubProfile|Winter Heath|nodes=1|architecture=cushion
shrubProfile|Bog Rosemary|nodes=1|architecture=columnar
shrubProfile|Bearberry Cotoneaster|berries=2;nodes=2|architecture=prostrate
)CAT",
    };
    const unsigned kShrubTableChunkCount = 1;

}  // namespace engine::proctree::detail
