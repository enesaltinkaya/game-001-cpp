// Generated file - do not edit by hand.
//
// Source: ProcThreeTree v2.27.0 (commit 1f01a078431417b9f16c0e23292354a81f133fa9),
// https://github.com/SamG-Coder/ProcThreeTree, MIT license, (c) 2026 SamG-Coder.
//
// Fruit tree specs dumped from plants/tree-fruit.js (rows) and
// plants/countries/new-zealand/forest-models.js (forestFruit).
// One record per line: table|name|numbers|strings, k=v pairs separated by ';'.
// Decoded by ProcThreeTreePlantTable.cpp.

#include "procedural/tree/ProcThreeTreeInternal.h"

namespace engine::proctree::detail {

    const char* const kFruitTableChunks[] = {
        R"CAT(fruit|African Baobab|count=26;size=0.24;group=1;presetHeight=11|form=pod;site=tip;colour=#8f8a55;second=#6f6b3f
fruit|African Holly|count=150;size=0.014;group=7;presetHeight=20|form=axil;site=tip;colour=#b91c1c;second=#a01717
fruit|African Wild Fig|count=60;size=0.05;group=15;presetHeight=18|form=figs;site=trunk;colour=#d08a3e;second=#a3ab54
fruit|American Holly|count=185;size=0.014;group=6;presetHeight=12|form=axil;site=tip;colour=#c9191c;second=#ad1119
fruit|American Mountain Ash|count=95;size=0.015;group=26;presetHeight=7.96|form=corymb;site=tip;colour=#e0401c;second=#e8641f
fruit|Black Maire|count=120;size=0.013;group=5;presetHeight=15|form=axil;site=tip;colour=#b5342a;second=#cf8a2c
fruit|Black Monkey Orange|count=34;size=0.11;group=1;presetHeight=6.6|form=round;site=tip;colour=#87a05c;second=#cf9330
fruit|Black Sapote|count=48;size=0.09;group=1;presetHeight=13|form=round;site=tip;colour=#6e8a3b;second=#4c662c
fruit|Breadfruit|count=34;size=0.21;group=1;presetHeight=16|form=round;site=tip;colour=#9dae48;second=#74883a
fruit|Broom Cluster Fig|count=46;size=0.052;group=18;presetHeight=17|form=figs;site=trunk;colour=#a83c2c;second=#a3ab4c
fruit|Bushveld Red Balloon|count=48;size=0.062;group=3;presetHeight=4|form=balloon;site=tip;colour=#c4322b;second=#de6a4c
fruit|Carob|count=60;size=0.17;group=4;presetHeight=8.2|form=bean;site=tip;colour=#4d2f24;second=#36211b
fruit|Cashew|count=110;size=0.095;group=1;presetHeight=8|form=cashew;site=tip;colour=#d8402b;second=#e6a838
fruit|Chempedak|count=28;size=0.4;group=2;presetHeight=19|form=knobbly;site=trunk;colour=#c59a34;second=#8f7a2a
fruit|Cherimoya|count=44;size=0.14;group=1;presetHeight=7|form=scaled;site=tip;colour=#93ad62;second=#66833f
fruit|Chinese Quince|count=30;size=0.15;group=1;presetHeight=7.451|form=egg;site=tip;colour=#e0c03a;second=#b8ac3a
fruit|Cupuaçu|count=26;size=0.24;group=1;presetHeight=7.92|form=pod;site=tip;colour=#8a5a34;second=#6d4527
fruit|Durian|count=44;size=0.3;group=1;presetHeight=23|form=spiny;site=bough;colour=#96983f;second=#59682a
fruit|English Holly|count=210;size=0.0135;group=9;presetHeight=7.6|form=axil;site=tip;colour=#c5131b;second=#a90e18
fruit|European Rowan|count=95;size=0.015;group=26;presetHeight=10.4|form=corymb;site=tip;colour=#dd3b12;second=#e85a1a
fruit|Forest Bushwillow|count=120;size=0.028;group=5;presetHeight=16|form=fourwing;site=tip;colour=#b06a46;second=#c99a62
fruit|Guava|count=60;size=0.075;group=1;presetHeight=6|form=round;site=tip;colour=#b9c654;second=#8fa83e
fruit|Jackfruit|count=26;size=0.52;group=2;presetHeight=14|form=knobbly;site=trunk;colour=#a9a03c;second=#6f7f2c
fruit|Kiaat|count=150;size=0.125;group=3;presetHeight=14|form=disc;site=tip;colour=#c9b27a;second=#7c5c34
fruit|Large-fruited Bushwillow|count=150;size=0.085;group=2;presetHeight=11.5|form=fourwing;site=tip;colour=#b9954f;second=#9c7f3a
fruit|Leadwood|count=110;size=0.022;group=6;presetHeight=13|form=fourwing;site=tip;colour=#c0b06a;second=#a39452
fruit|Lilly Pilly|count=90;size=0.018;group=11;presetHeight=12|form=corymb;site=tip;colour=#c58fc4;second=#e3c6e0
fruit|Long-tail Cassia|count=34;size=0.5;group=1;presetHeight=9|form=bean;site=tip;colour=#5a4231;second=#3f2d22
fruit|Longan|count=64;size=0.034;group=17;presetHeight=13|form=bunch;site=tip;colour=#b08a4d;second=#cdaa68
fruit|Longstalk Holly|count=170;size=0.013;group=3;presetHeight=6.38|form=stalked;site=tip;colour=#d8161d;second=#c0131a
fruit|Lychee|count=80;size=0.045;group=13;presetHeight=10|form=bunch;site=tip;colour=#c8323a;second=#d9775a
fruit|Mangosteen|count=60;size=0.068;group=1;presetHeight=12|form=round;site=tip;colour=#4d1730;second=#7a3446
fruit|Māhoe|count=140;size=0.0105;group=9;presetHeight=7.5|form=axil;site=twig;colour=#5644b4;second=#8b80d8
fruit|Peruvian Pepper Tree|count=100;size=0.011;group=20;presetHeight=8.36|form=string;site=twig;colour=#d8465c;second=#e88890
fruit|Pukatea|count=60;size=0.012;group=3;presetHeight=25|form=axil;site=tip;colour=#7c8a48;second=#a59b5a
fruit|Purple-pod Cluster-leaf|count=240;size=0.046;group=5;presetHeight=6|form=wings;site=twig;colour=#8c2850;second=#ad4366
fruit|Rambutan|count=64;size=0.07;group=7;presetHeight=13|form=hairy;site=tip;colour=#bd1c26;second=#c98a44
fruit|Red Bushwillow|count=115;size=0.034;group=5;presetHeight=8|form=fourwing;site=tip;colour=#9c4c30;second=#7a3a25
fruit|River Bushwillow|count=115;size=0.026;group=6;presetHeight=13|form=fourwing;site=tip;colour=#b08d4e;second=#8a6c3a
fruit|Rose Apple|count=60;size=0.05;group=1;presetHeight=10|form=round;site=tip;colour=#e4d58c;second=#d9a77c
fruit|Round-leaved Bloodwood|count=95;size=0.06;group=4;presetHeight=11|form=disc;site=tip;colour=#a88d50;second=#75582f
fruit|Sapodilla|count=60;size=0.075;group=1;presetHeight=14|form=round;site=tip;colour=#8a6440;second=#6e4e32
fruit|Sausage Tree|count=34;size=0.56;group=1;presetHeight=15|form=sausage;site=bough;colour=#ada07f;second=#8a7c5e
fruit|Soursop|count=17;size=0.21;group=1;presetHeight=7|form=soursop;site=trunk;colour=#86ad4f;second=#4c7433
fruit|Spine-leaved Monkey Orange|count=34;size=0.125;group=1;presetHeight=6.4|form=round;site=tip;colour=#a9b04c;second=#d39a33
fruit|Strawberry Guava|count=90;size=0.036;group=1;presetHeight=6|form=round;site=tip;colour=#a32232;second=#c2603f
fruit|Sugar Apple|count=54;size=0.07;group=1;presetHeight=5|form=scaled;site=twig;colour=#b5c983;second=#71904a
fruit|Tamarind|count=80;size=0.13;group=3;presetHeight=16|form=bean;site=tip;colour=#8b6242;second=#6e4b32
fruit|Tītoki|count=120;size=0.023;group=4;presetHeight=9.5|form=aril;site=tip;colour=#d32218;second=#7a5a34
fruit|Velvet Bushwillow|count=120;size=0.03;group=5;presetHeight=9|form=fourwing;site=tip;colour=#a5713f;second=#8a5a32
fruit|Wax Apple|count=75;size=0.075;group=4;presetHeight=9|form=bell;site=tip;colour=#c62f4a;second=#eaa3a0
fruit|Whau|count=24;size=0.034;group=7;presetHeight=4.6|form=burr;site=tip;colour=#6b4f2e;second=#9a7a48
)CAT",
    };
    const unsigned kFruitTableChunkCount =
        sizeof(kFruitTableChunks) / sizeof(kFruitTableChunks[0]);

}  // namespace engine::proctree::detail
