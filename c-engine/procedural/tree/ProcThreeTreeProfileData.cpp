// Generated file - do not edit by hand.
// ProcThreeTree v2.27.0 (commit 1f01a078431417b9f16c0e23292354a81f133fa9).
// Complete foliageProfile() extras for every tree and shrub. Nested objects
// are flattened with a dot prefix; object presence is stored as key=1.

#include "procedural/tree/ProcThreeTreeInternal.h"

namespace engine::proctree::detail {

    const char* const kProfileTableChunks[] = {
        R"CAT(profileExtra|Silver Birch|twigs=2.6|
profileExtra|Cherry Bloom|bloom=0.72|
profileExtra|River Red Gum|adultLength=0.19;presetLeafSize=0.226|
profileExtra|Jacaranda|divided=1;bloom=0.65|
profileExtra|African Baobab|fingerWidth=0.84;petiolule=0.045|
profileExtra|Golden Chain Tree|fingerWidth=0.87|
profileExtra|Kapok|petiolule=0.093;fingerWidth=0.83|
profileExtra|Northern Red Oak|pointed=1|
profileExtra|Golden Trumpet Tree|bloom=0.72;petiolule=0.104|
profileExtra|Silk Floss Tree|fingerWidth=0.82;petiolule=0.058|
profileExtra|Grandidier’s Baobab|petiolule=0.042;fingerWidth=0.72|
profileExtra|Snow Gum|adultLength=0.15;gumBlade=1;gumWax=0.045;gumJuvenile=0;presetLeafSize=0.257|
profileExtra|Guanacaste|divided=1|
profileExtra|Desert Ironwood|stagger=0.084|
profileExtra|Tualang|stagger=0.095|
profileExtra|Andean Polylepis|petiolule=0.062;slender=0.338;terminalWidth=0.229|
profileExtra|Ghaf Tree|divided=1;twigs=2.8|
profileExtra|Black Walnut|stagger=0.21|
profileExtra|Neem|leafletWidth=0.225;stagger=0.23|
profileExtra|African Mahogany|stagger=0.07|
profileExtra|Jarrah|adultLength=0.13;gumBlade=1;gumWax=0.045;presetLeafSize=0.265|
profileExtra|Rubber Tree|fingerWidth=0.72|
profileExtra|Cape Honeysuckle|compound=1;slender=0.42;petiolule=0.03|
profileExtra|Bur Oak|waist=1|
profileExtra|Leadplant|compound=1;slender=0.33;petiolule=0.02|
profileExtra|Mopane|bifoliate=1;butterfly=1|
profileExtra|Sickle Bush|compound=1;divided=1;finePinnules=1|
profileExtra|Red Sesbania|compound=1;slender=0.3;petiolule=0.02|
profileExtra|Western Hemlock|blunt=1|
profileExtra|Shagbark Hickory|slender=0.22;largeUpperPair=1;firstPair=0.19;lastPair=0.546;petiolule=0.093;terminalWidth=0.215|
profileExtra|European Silver Fir|blunt=1|
profileExtra|Holm Oak|twigs=4.6|
profileExtra|Yellow Box|adultLength=0.11;gumBlade=1;gumWax=0.045;presetLeafSize=0.245|
profileExtra|Blakely’s Red Gum|adultLength=0.15;gumBlade=1;gumWax=0.045;presetLeafSize=0.274|
profileExtra|Sweet Thorn|divided=1|
profileExtra|White Karee|slender=0.121;terminalWidth=0.151|
profileExtra|Yellow Ipê|fingerWidth=0.82;petiolule=0.15|
profileExtra|Cerrado Powder Puff|compound=1;divided=1;finePinnules=1|
profileExtra|Valley Oak|waist=1|
profileExtra|Longleaf Pine|tipSpray=1|
profileExtra|Water Oak|twigs=2.6|
profileExtra|Flowering Dogwood|bloom=0.39;bracts=4;arcuate=1|
profileExtra|Eastern Hemlock|blunt=1|
profileExtra|American Basswood|pointedHeart=1|
profileExtra|Kentucky Coffeetree|divided=1|
profileExtra|Subalpine Fir|blunt=1|
profileExtra|Boxelder|slender=0.22;firstPair=0.185;lastPair=0.596;petiolule=0.103;terminalWidth=0.208|
profileExtra|European Rowan|slender=0.4|
profileExtra|Common Hawthorn|bloom=0.35|
profileExtra|Dog Rose|compound=1;slender=0.44;petiolule=0.03|
profileExtra|Carob|slender=0.4;lastPair=0.8;petiolule=0.05;twigs=2|
profileExtra|Katsura|pointedHeart=1|
profileExtra|Kousa Dogwood|bloom=0.31;bracts=4;arcuate=1|
profileExtra|Himalayan Horse Chestnut|fingerWidth=0.84;petiolule=0.066|
profileExtra|Indian Rosewood|slender=0.232;terminalWidth=0.196;firstPair=0.21;lastPair=0.569;stagger=0.255;petiolule=0.14|
profileExtra|Sydney Red Gum|adultLength=0.15;gumBlade=1;gumWax=0.045;presetLeafSize=0.25|
profileExtra|Mountain Ash Eucalypt|adultLength=0.17;gumBlade=1;gumWax=0.045;presetLeafSize=0.215|
profileExtra|Illawarra Flame Tree|bloom=0.83|
profileExtra|Cape Chestnut|bloom=0.45|
profileExtra|Wild Plum|slender=0.336;curve=0.5|
profileExtra|Camel Thorn|divided=1;twigs=3.2|
profileExtra|Coihue|twigs=5.5|
profileExtra|Ghost Gum|adultLength=0.12;gumBlade=1;gumWax=0.23;presetLeafSize=0.232|
profileExtra|Desert Oak|jointed=1;joints=6|
profileExtra|Red Mallee|adultLength=0.1;gumBlade=1;gumWax=0.045;gumJuvenile=0;presetLeafSize=0.246|
profileExtra|Apricot Tree|pointedHeart=1|
profileExtra|Australian Boab|fingerWidth=0.89;petiolule=0.05|
profileExtra|Tasmanian Blue Gum|adultLength=0.24;gumBlade=1;gumWax=0.23;gumJuvenile=0;presetLeafSize=0.237|
profileExtra|Horse Chestnut|fingerWidth=1.02;petiolule=0.04;obovate=1|
profileExtra|Mugga Ironbark|adultLength=0.12;gumBlade=1;gumWax=0.23;presetLeafSize=0.266|
profileExtra|Red Stringybark|adultLength=0.13;gumBlade=1;gumWax=0.045;presetLeafSize=0.229|
profileExtra|Scribbly Gum|adultLength=0.15;gumBlade=1;gumWax=0.045;presetLeafSize=0.291|
profileExtra|Spotted Gum|adultLength=0.17;gumBlade=1;gumWax=0.045;presetLeafSize=0.25|
profileExtra|Manna Gum|adultLength=0.17;gumBlade=1;gumWax=0.045;presetLeafSize=0.269|
profileExtra|Paperbark Maple|petiolule=0.142;slender=0.309;terminalWidth=0.212|
profileExtra|Radiata Pine|tipSpray=1|
profileExtra|Lancewood|juvenile=1;youth=0.14|
profileExtra|Alpine Ash|adultLength=0.17;gumBlade=1;gumWax=0.045;presetLeafSize=0.28|
profileExtra|Karri|adultLength=0.13;gumBlade=1;gumWax=0.045;presetLeafSize=0.29|
profileExtra|Messmate|adultLength=0.16;gumBlade=1;gumWax=0.045;presetLeafSize=0.25|
profileExtra|Blackbutt|adultLength=0.15;gumBlade=1;gumWax=0.045;presetLeafSize=0.27|
profileExtra|Tallowwood|adultLength=0.12;gumBlade=1;gumWax=0.045;presetLeafSize=0.24|
profileExtra|Sydney Blue Gum|adultLength=0.16;gumBlade=1;gumWax=0.045;presetLeafSize=0.255|
profileExtra|Grey Ironbark|adultLength=0.13;gumBlade=1;gumWax=0.045;presetLeafSize=0.24|
profileExtra|Broad-leaved Ironbark|adultLength=0.13;gumBlade=1;gumWax=0.045;presetLeafSize=0.28|
profileExtra|Yellow Gum|adultLength=0.15;gumBlade=1;gumWax=0.045;presetLeafSize=0.28|
profileExtra|Candlebark|adultLength=0.13;gumBlade=1;gumWax=0.045;presetLeafSize=0.26|
profileExtra|Mountain Grey Gum|adultLength=0.16;gumBlade=1;gumWax=0.045;presetLeafSize=0.256|
profileExtra|Swamp Gum|adultLength=0.12;gumBlade=1;gumWax=0.045;presetLeafSize=0.23|
profileExtra|Black Box|adultLength=0.14;gumBlade=1;gumWax=0.045;presetLeafSize=0.27|
profileExtra|White Box|adultLength=0.14;gumBlade=1;gumWax=0.045;presetLeafSize=0.26|
profileExtra|Grey Box|adultLength=0.12;gumBlade=1;gumWax=0.045;presetLeafSize=0.26|
profileExtra|Forest Red Gum|adultLength=0.17;gumBlade=1;gumWax=0.045;presetLeafSize=0.27|
profileExtra|Rose Gum|adultLength=0.17;gumBlade=1;gumWax=0.045;presetLeafSize=0.241|
profileExtra|Mountain Gum|adultLength=0.15;gumBlade=1;gumWax=0.045;presetLeafSize=0.24|
profileExtra|Brown Stringybark|adultLength=0.13;gumBlade=1;gumWax=0.045;presetLeafSize=0.25|
profileExtra|Narrow-leaved Peppermint|adultLength=0.12;gumBlade=1;gumWax=0.045;presetLeafSize=0.28|
profileExtra|Broad-leaved Peppermint|adultLength=0.14;gumBlade=1;gumWax=0.045;presetLeafSize=0.27|
profileExtra|Red Tingle|adultLength=0.11;gumBlade=1;gumWax=0.045;presetLeafSize=0.27|
profileExtra|Wandoo|adultLength=0.12;gumBlade=1;gumWax=0.045;presetLeafSize=0.27|
profileExtra|Coral Gum|adultLength=0.12;gumBlade=1;gumWax=0.045;presetLeafSize=0.28|
profileExtra|Salmon Gum|adultLength=0.1;gumBlade=1;gumWax=0.045;presetLeafSize=0.24|
profileExtra|Sugar Gum|adultLength=0.12;gumBlade=1;gumWax=0.045;presetLeafSize=0.24|
profileExtra|Red Flowering Gum|adultLength=0.15;gumBlade=1;gumWax=0.045;presetLeafSize=0.336|
profileExtra|Lemon-scented Gum|adultLength=0.17;gumBlade=1;gumWax=0.045;presetLeafSize=0.285|
profileExtra|Red Bloodwood|adultLength=0.14;gumBlade=1;gumWax=0.045;presetLeafSize=0.26|
profileExtra|Marri|adultLength=0.15;gumBlade=1;gumWax=0.045;presetLeafSize=0.28|
profileExtra|Dwarf Apple|adultLength=0.1;gumBlade=1;gumWax=0.045;gumJuvenile=0.95;presetLeafSize=0.28|
profileExtra|Rough-barked Apple|adultLength=0.14;gumBlade=1;gumWax=0.045;presetLeafSize=0.24|
profileExtra|Coastal Tea Tree|twigs=5.5|
profileExtra|Swamp Paperbark|brush=1;twigs=3.6|
profileExtra|Narrow-leaved Paperbark|brush=1;twigs=3.4|
profileExtra|Sessile Oak|pointed=0|
profileExtra|Turkey Oak|pointed=1|
profileExtra|Downy Oak|pointed=0|
profileExtra|Hungarian Oak|pointed=0;lobed=1;secondary=0.055|
profileExtra|Pyrenean Oak|pointed=0;lobed=1;secondary=0.082|
profileExtra|Portuguese Oak|twigs=3|
profileExtra|Kermes Oak|twigs=5|
profileExtra|Japanese Emperor Oak|pointed=0;lobed=1;secondary=0.024|
profileExtra|Mongolian Oak|pointed=0|
profileExtra|Southern Live Oak|twigs=4.6|
profileExtra|Swamp White Oak|pointed=0|
profileExtra|Post Oak|pointed=0|
profileExtra|Overcup Oak|pointed=0|
profileExtra|Pin Oak|pointed=1;deepSinus=1;sweep=0.084|
profileExtra|Scarlet Oak|pointed=1;deepSinus=1;sweep=0.12|
profileExtra|Black Oak|pointed=1|
profileExtra|Shumard Oak|pointed=1;deepSinus=1;sweep=0.13|
profileExtra|Cherrybark Oak|pointed=1|
profileExtra|Southern Red Oak|pointed=1;deepSinus=1;sweep=0.193|
profileExtra|Coast Live Oak|twigs=5|
profileExtra|Blue Oak|pointed=0;twigs=3|
profileExtra|California Black Oak|pointed=1;deepSinus=1;sweep=0.142|
profileExtra|Garry Oak|pointed=0|
profileExtra|Canyon Live Oak|twigs=4.6|
profileExtra|Gambel Oak|pointed=0|
profileExtra|Korean Maple|twigs=2.2|
profileExtra|Trident Maple|twigs=2.6|
profileExtra|Montpellier Maple|twigs=3|
profileExtra|Gray Birch|twigs=3.4|
profileExtra|Water Birch|twigs=3.2|
profileExtra|Erman’s Birch|twigs=2.6|
profileExtra|Heart-leaved Paper Birch|pointedHeart=1|
profileExtra|Dahurian Birch|twigs=2.6|
profileExtra|Monarch Birch|pointedHeart=1|
profileExtra|Japanese Cherry Birch|pointedHeart=1|
profileExtra|Manchurian Birch|twigs=2.6|
profileExtra|Balsam Fir|blunt=1|
profileExtra|Grand Fir|blunt=1|
profileExtra|Noble Fir|blunt=1|
profileExtra|White Fir|blunt=1|
profileExtra|Nordmann Fir|blunt=1|
profileExtra|Korean Fir|blunt=1|
profileExtra|White Ash|slender=0.277|
profileExtra|Green Ash|slender=0.322|
profileExtra|Black Ash|slender=0.327|
profileExtra|Pumpkin Ash|slender=0.32|
profileExtra|Butternut|slender=0.354;stagger=0.035|
profileExtra|Pecan|slender=0.364;curve=0.86|
profileExtra|Bitternut Hickory|slender=0.311|
profileExtra|Shellbark Hickory|slender=0.299;terminalWidth=0.215|
profileExtra|Mockernut Hickory|slender=0.282;terminalWidth=0.218|
profileExtra|Honey Locust|twigs=2.2|
profileExtra|Northern Catalpa|pointedHeart=1|
profileExtra|Turkish Hazel|pointedHeart=1|
profileExtra|Service Tree|slender=0.351|
profileExtra|Field Elm|acuminate=0.16;twigs=2.6|
profileExtra|Large-leaved Lime|pointedHeart=1|
profileExtra|Silver Lime|pointedHeart=1|
profileExtra|Oriental Hackberry|twigs=2.8|
profileExtra|Manna Ash|slender=0.297|
profileExtra|Narrow-leaved Ash|slender=0.265;terminalWidth=0.134|
profileExtra|Chinese Elm|twigs=3|
profileExtra|Siberian Elm|acuminate=0.21;twigs=2.8|
profileExtra|Japanese Linden|pointedHeart=1|
profileExtra|Japanese Pagoda Tree|slender=0.309;stagger=0.064|
profileExtra|Golden Rain Tree|slender=0.379;stagger=0.105|
profileExtra|Empress Tree|pointedHeart=1|
profileExtra|Dove Tree|pointedHeart=1|
profileExtra|Chinese Sweetgum|spread=1.49|
profileExtra|Camphor Tree|arcuate=1|
profileExtra|Chinese Toon|slender=0.315;stagger=0.04|
profileExtra|Indian Laburnum|slender=0.369;stagger=0.038|
profileExtra|Indian Beech|slender=0.303;terminalWidth=0.188|
profileExtra|Durian|acuminate=0.42|
profileExtra|Rambutan|slender=0.283;stagger=0.089|
profileExtra|Lychee|slender=0.33;stagger=0.14;curve=0.32|
profileExtra|Longan|slender=0.277;stagger=0.096;curve=0.19|
profileExtra|Java Plum|acuminate=0.18|
profileExtra|Malay Apple|acuminate=0.25|
profileExtra|Starfruit|slender=0.331;stagger=0.27;terminalWidth=0.211|
profileExtra|Tamarind|twigs=2.6|
profileExtra|White Sapote|fingerWidth=0.81;petiolule=0.125|
profileExtra|Sausage Tree|slender=0.363|
profileExtra|Natal Mahogany|slender=0.35;terminalWidth=0.236|
profileExtra|African Locust Bean|divided=1|
profileExtra|Kiaat|slender=0.334;stagger=0.221|
profileExtra|Pūriri|fingerWidth=0.94;petiolule=0.111|
profileExtra|Kōwhai|divided=1;equalPairs=1|
profileExtra|Silver Beech|twigs=5.5|
profileExtra|Antarctic Beech|twigs=4|
profileExtra|Roble Beech|twigs=3|
profileExtra|Chilean Myrtle|twigs=3.4|
profileExtra|Chilean Hazelnut|stagger=0.062;terminalTeeth=8|
profileExtra|Brazilian Rosewood|slender=0.37;stagger=0.314|
profileExtra|Silky Oak|divided=1;stagger=0.48;lobedPinnae=1;curve=0.75|
profileExtra|Red Elderberry|compound=1;slender=0.4;petiolule=0.03|
profileExtra|Babul|divided=1;curve=0.41|
profileExtra|Hingot|bifoliate=1;twigs=3.4|
profileExtra|Polylepis|slender=0.34;terminalWidth=0.192|
profileExtra|Pacific Dogwood|arcuate=1|
profileExtra|Salmonberry|compound=1;leafletWidth=0.255|
profileExtra|California Buckeye|fingerWidth=0.811;petiolule=0.12;serrated=1|
profileExtra|Velvet Mesquite|divided=1;finePinnules=1;firstPair=0.228;lastPair=0.589;curve=0.38;twigs=2.8|
profileExtra|Fairy Duster|compound=1;divided=1;finePinnules=1|
profileExtra|Gumbo Limbo|slender=0.298;terminalWidth=0.197|
profileExtra|American Mountain Ash|slender=0.308|
profileExtra|White Arctic Heather|upright=2.4|
profileExtra|Yellow Tingle|adultLength=0.11;gumBlade=1;gumWax=0.045;presetLeafSize=0.24|
profileExtra|Sheoak|jointed=1|
profileExtra|Sunshine Wattle|compound=1;divided=1;finePinnules=1|
profileExtra|Japanese Cherry|bloom=0.765|
profileExtra|Japanese Rose|compound=1;leafletWidth=0.178|
profileExtra|Chinese Wingnut|compound=1;slender=0.348;stagger=0.041|
profileExtra|Andean Walnut|slender=0.329;stagger=0.06|
profileExtra|Pink Trumpet Tree|fingerWidth=0.889;petiolule=0.134;bloom=0.724|
profileExtra|Flame of the Forest|fingerWidth=1.054;petiolule=0.092;bloom=0.622|
profileExtra|Indian Gooseberry|compound=1;stagger=0.48;slender=0.369|
profileExtra|Indian Indigo|compound=1;leafletWidth=0.171;slender=0.38;petiolule=0.03|
profileExtra|Blushing Bride|compound=1|
profileExtra|Tree Wisteria|compound=1;slender=0.312;stagger=0.08|
profileExtra|Red Angelim|divided=1;stagger=0.33;alternatePinnules=1|
profileExtra|Tonka Bean Tree|slender=0.321;stagger=0.317|
profileExtra|West Indian Locust|bifoliate=1|
profileExtra|Crabwood|slender=0.334|
profileExtra|Bigleaf Mahogany|slender=0.344;curve=0.223|
profileExtra|Spanish Cedar|slender=0.334;curve=0.145;stagger=0.083|
profileExtra|Hanging Pod Tree|divided=1|
profileExtra|Guiana Chestnut|fingerWidth=0.89;petiolule=0.12;bloom=0.36|
profileExtra|Sandbox Tree|pointedHeart=1|
profileExtra|Pseudobombax munguba|fingerWidth=0.84;petiolule=0.13|
profileExtra|Ice Cream Bean|slender=0.376;compound=1;bloom=0.412|
profileExtra|Brazilwood|divided=1;stagger=0.21;compound=1;bloom=0.26|
profileExtra|Brazilian Pepper Tree|slender=0.33;compound=1|
profileExtra|Purple Glory Tree|basalRibs=1;bloom=0.68|
profileExtra|Pleroma mutabile|basalRibs=1;bloom=0.617|
profileExtra|Brazilian Coral Tree|fingerWidth=1.04;petiolule=0.13|
profileExtra|Brunfelsia uniflora|bloom=0.422|
profileExtra|Pequi|fingerWidth=1.055;petiolule=0.096;serrated=1|
profileExtra|Kielmeyera coriacea|bloom=0.34|
profileExtra|Hancornia speciosa|bloom=0.195|
profileExtra|Stryphnodendron adstringens|divided=1;alternatePinnules=1|
profileExtra|Bowdichia virgilioides|slender=0.33;terminalWidth=0.165;compound=1;bloom=0.734|
profileExtra|Baru Tree|slender=0.349;stagger=0.26|
profileExtra|Qualea parviflora|bloom=0.197|
profileExtra|Hymenaea stigonocarpa|bifoliate=1|
profileExtra|Wolf Apple|bloom=0.237|
profileExtra|Cochlospermum regium|bloom=0.746|
profileExtra|Lychnophora ericoides|tipSpray=1|
profileExtra|Umbu Tree|slender=0.337;compound=1;petiolule=0.083|
profileExtra|Myracrodruon urundeuva|slender=0.34|
profileExtra|Amburana cearensis|slender=0.309;stagger=0.096|
profileExtra|Commiphora leptophloeos|slender=0.211;terminalWidth=0.166;firstPair=0.177;lastPair=0.629;petiolule=0.086|
profileExtra|Cenostigma pyramidale|divided=1;compound=1;bloom=0.327|
profileExtra|Leopard Tree|divided=1;compound=1;bloom=0.272|
profileExtra|Erythrina velutina|fingerWidth=1.02;petiolule=0.13;bloom=0.782|
profileExtra|Pink Lapacho|fingerWidth=0.86;petiolule=0.13;bloom=0.961|
profileExtra|Mimosa tenuiflora|compound=1;divided=1;finePinnules=1|
profileExtra|Jatropha mollissima|bloom=0.194|
profileExtra|Silver Trumpet Tree|fingerWidth=0.812;petiolule=0.265;bloom=0.724|
profileExtra|Pacara Earpod Tree|divided=1|
profileExtra|Pseudobombax longiflorum|fingerWidth=0.83;petiolule=0.13|
profileExtra|Candle Bush|compound=1;slender=0.36;petiolule=0.03|
profileExtra|Cockspur Coral Tree|fingerWidth=0.948;petiolule=0.13|
profileExtra|Peruvian Pepper Tree|slender=0.302;curve=0.254;terminalWidth=0.122|
profileExtra|Vachellia caven|divided=1|
profileExtra|Parapiptadenia rigida|divided=1|
profileExtra|Brazilian Ragwort|compound=1;slender=0.26;petiolule=0.03|
profileExtra|Fony Baobab|fingerWidth=0.728;petiolule=0.02|
profileExtra|Madagascar Baobab|fingerWidth=0.734;petiolule=0.13|
profileExtra|Perrier’s Baobab|fingerWidth=0.74;petiolule=0.13|
profileExtra|Suarez Baobab|fingerWidth=0.679;petiolule=0.13|
profileExtra|Za Baobab|fingerWidth=0.844;petiolule=0.13|
profileExtra|Madagascar Bottle Tree|divided=1;terminalWidth=0.081|
profileExtra|Hildebrandt’s Moringa|divided=1;terminalWidth=0.081|
profileExtra|Decary’s Delonix|divided=1;compound=1|
profileExtra|Yellow Delonix|divided=1;compound=1;leafletWidth=0.118|
profileExtra|Dwarf Delonix|compound=1;divided=1;finePinnules=1|
profileExtra|Colville’s Glory|divided=1;compound=1;leafletWidth=0.144|
profileExtra|Madagascar Elephant Tree|slender=0.391;terminalWidth=0.218|
profileExtra|Operculicarya pachypus|slender=0.391;terminalWidth=0.218|
profileExtra|Strawberry Snowball Tree|threeLobed=1;pointedHeart=1|
profileExtra|Baron’s Rosewood|slender=0.38;stagger=0.29;terminalWidth=0.163|
profileExtra|Tahina Palm|circular=1|
profileExtra|Balsa|pointedHeart=1;angled=1|
profileExtra|South American Cedar|slender=0.329;curve=0.32;stagger=0.09|
profileExtra|Cecropia sciadophylla|fingerWidth=0.765;petiolule=0.13|
profileExtra|Mountain Immortelle|compound=1;slender=0.38;terminalWidth=0.286;petiolule=0.15;bloom=0.68|
profileExtra|Ant Tree|acuminate=0.214|
profileExtra|Dipteryx micrantha|slender=0.349;stagger=0.368|
profileExtra|Swamp Immortelle|compound=1;slender=0.355;terminalWidth=0.277;petiolule=0.15;bloom=0.225|
profileExtra|Jacaranda copaia|divided=1;compound=1;leafletWidth=0.19;bloom=0.54|
profileExtra|Yellow Mombin|slender=0.325;stagger=0.099;curve=0.144|
profileExtra|Balsam of Peru|slender=0.35;stagger=0.342|
profileExtra|South American Sapote|pointedHeart=1|
profileExtra|Quinine Tree|acuminate=0.193|
profileExtra|Red Cinchona|bloom=0.204|
profileExtra|Andean Cedar|slender=0.325;curve=0.17|
profileExtra|Andean Coral Tree|compound=1;slender=0.35;terminalWidth=0.295;petiolule=0.15;bloom=0.284|
profileExtra|Andesanthus lepidotus|basalRibs=1;bloom=0.447|
profileExtra|Polylepis reticulata|slender=0.263;terminalWidth=0.162|
profileExtra|Polylepis incana|slender=0.191;terminalWidth=0.18;petiolule=0.12|
profileExtra|Polylepis pauta|slender=0.341|
profileExtra|Ceiba trischistandra|fingerWidth=0.898;petiolule=0.13;obovate=1|
profileExtra|Ceiba insignis|fingerWidth=0.812;petiolule=0.13;bloom=0.219|
profileExtra|Handroanthus chrysanthus|fingerWidth=0.929;petiolule=0.13;serrated=1;bloom=0.92|
profileExtra|Palo Santo|slender=0.335;terminalWidth=0.265|
profileExtra|Vachellia macracantha|divided=1;compound=1;leafletWidth=0.228;bloom=0.227|
profileExtra|Buttercup Tree|bloom=0.856|
profileExtra|Loxopterygium huasango|slender=0.318;terminalWidth=0.209;petiolule=0.1|
profileExtra|Golden Wonder Tree|slender=0.345;compound=1;leafletWidth=0.259;bloom=0.519|
profileExtra|Sea Hibiscus|pointedHeart=1;bloom=0.128|
profileExtra|Iriartea deltoidea|wedge=1|
profileExtra|Galápagos Tomato|compound=1;leafletWidth=0.341|
profileExtra|Lecocarpus pinnatifidus|compound=1;slender=0.4;petiolule=0|
profileExtra|Scalesia helleri|compound=1;leafletWidth=0.19;divided=1;lobedPinnae=1|
profileExtra|Coigüe|flush=1;flush.0=0.62;flush.1=0.254;flush.2=0.172|
profileExtra|Ulmo||axillary=ulmo
profileExtra|Serviceberry|bloom=0.54|
profileExtra|American Elderberry|compound=1|
profileExtra|Staghorn Sumac|compound=1|
profileExtra|Pagoda Dogwood|bloom=0.13|
profileExtra|Fuji Cherry|acuminate=0.19;bloom=0.91;bloomScale=0.613;flush=1;flush.0=0.69;flush.1=0.49;flush.2=0.24;youth=0.26|
profileExtra|Longstalk Holly|acuminate=0.212|axillary=longstalk
profileExtra|Spindle|bracts=4|
profileExtra|Alder Buckthorn|arcuate=1|
profileExtra|Goji|bracts=5|
profileExtra|Dyer's Greenweed|bracts=3|
profileExtra|Spurge Laurel|bracts=4|
profileExtra|Wild Privet|bracts=4|
profileExtra|Goumi|gumWax=0.15|
profileExtra|Purging Buckthorn|arcuate=1;bracts=4|
profileExtra|Autumn Olive|gumWax=0.29;bracts=4|
profileExtra|Mulberry 'Illinois Everbearing'|pointedHeart=1|
profileExtra|Quince 'Vranja'|bloom=0.158;bloomScale=0.58|
profileExtra|Shipova|bloom=0.24;bloomScale=0.32|
profileExtra|Bohemian Whitebeam||axillary=bloom
profileExtra|Danube Whitebeam||axillary=bloom
profileExtra|Midland Hawthorn|spread=2.95|axillary=bloom
profileExtra|Saw-Toothed Hawthorn|spread=1.46|axillary=bloom
profileExtra|Almond Willow|acuminate=0.289|
profileExtra|Cornelian Cherry|arcuate=1;acuminate=0.223;bracts=4|axillary=bloom
profileExtra|Black Elder|compound=1;firstPair=0.179;lastPair=0.56;slender=0.218;petiolule=0.051;terminalWidth=0.207|axillary=bloom
profileExtra|Common Dogwood|arcuate=1;bracts=4|
profileExtra|Alpine Currant|spread=1.34;bracts=5|
profileExtra|Sweet Briar|compound=1;firstPair=0.124;lastPair=0.651;slender=0.45;petiolule=0.035;terminalWidth=0.32|
profileExtra|Common Alpine Rose|compound=1;firstPair=0.102;lastPair=0.716;slender=0.392;petiolule=0.026;terminalWidth=0.249|
profileExtra|Mezereon|tipSpray=1;bracts=4|
profileExtra|Rosemary-Leaved Willow|gumWax=0.23;bracts=1|
profileExtra|Purple Willow|acuminate=0.19;gumWax=0.21;bracts=1|
profileExtra|Creeping Willow|gumWax=0.46;bracts=1|
profileExtra|Bridewort|acuminate=0.24;bracts=5|
profileExtra|Black Broom|compound=1;slender=0.263;terminalWidth=0.284;petiolule=0.084;bracts=3|
profileExtra|Common Broom|compound=1;slender=0.222;terminalWidth=0.253;bracts=3|
profileExtra|German Broom|acuminate=0.22;bracts=3|
profileExtra|French Rose|compound=1;slender=0.407;terminalWidth=0.332;firstPair=0.195;lastPair=0.525;petiolule=0.037|
profileExtra|European Dewberry|compound=1;slender=0.362;terminalWidth=0.451;petiolule=0.053|
profileExtra|Burnet Rose|compound=1;slender=0.444;terminalWidth=0.254;firstPair=0.14;lastPair=0.733;petiolule=0.027|
profileExtra|Zulu False-thorn|slender=0.394|
profileExtra|Wild Laburnum|slender=0.394|
profileExtra|Spiked Cabbage Tree|fingerWidth=1.08;petiolule=0.089|
profileExtra|Forest Millettia|slender=0.394|
profileExtra|Red Currant Tree|slender=0.33;terminalWidth=0.295;petiolule=0.073|
profileExtra|Cape Mahogany|slender=0.394|
profileExtra|Forest Cabbage Tree|fingerWidth=1.08;petiolule=0.089|
profileExtra|Cussonia paniculata|fingerWidth=0.6;petiolule=0.15;serrated=1|
profileExtra|Oldwood|slender=0.394|
profileExtra|Monkey Thorn|divided=1;twigs=4.4|
profileExtra|Ankle Thorn|divided=1;twigs=3.4|
profileExtra|Cape Ash|slender=0.394|
profileExtra|Winter Thorn|slender=0.394|
profileExtra|Common Parsley Tree|slender=0.293;firstPair=0.22;lastPair=0.58;terminalWidth=0.241|
profileExtra|Nyala Tree|slender=0.394|
profileExtra|Wild Mango|slender=0.394|
profileExtra|Dune Thorn|divided=1;twigs=3.4|
profileExtra|Flat-crown Albizia|divided=1;twigs=3|
profileExtra|Kei White Bauhinia|cleft=0.64|
profileExtra|Sneezewood|slender=0.394|
profileExtra|White Ironwood|slender=0.205;terminalWidth=0.16;petiolule=0.073|
profileExtra|Coastal Corkwood|slender=0.394|
profileExtra|Blue Thorn|divided=1;twigs=3.4|
profileExtra|Candle Thorn|divided=1;twigs=3.4|
profileExtra|Black Thorn|slender=0.394|
profileExtra|Three-hook Thorn|divided=1;twigs=3.4|
profileExtra|Torchwood|slender=0.394;bifoliate=1|
profileExtra|Grey Cabbage Tree|fingerWidth=1.08;petiolule=0.089|
profileExtra|Wing-leaved Wooden Pear|slender=0.394|
profileExtra|Karoo Kuni-bush|slender=0.33;terminalWidth=0.295;petiolule=0.073;twigs=3|
profileExtra|Karee|slender=0.205;terminalWidth=0.16;petiolule=0.073|
profileExtra|Velvet Corkwood|slender=0.293;firstPair=0.22;lastPair=0.58;terminalWidth=0.241|
profileExtra|Tall Corkwood|slender=0.33;terminalWidth=0.295;petiolule=0.073|
profileExtra|Glossy-leaved Corkwood|slender=0.33;terminalWidth=0.295;petiolule=0.073|
profileExtra|Satin-bark Corkwood|slender=0.33;terminalWidth=0.295;petiolule=0.073|
profileExtra|Common False-thorn|slender=0.394|
profileExtra|White Raisin|twigs=2.6|
profileExtra|Drooping White Ironwood|slender=0.205;terminalWidth=0.16;petiolule=0.073|
profileExtra|Lebombo Krantz Ash|slender=0.394|
profileExtra|Copper-stem Corkwood|slender=0.394|
profileExtra|Bushveld Red Balloon|slender=0.205|
profileExtra|Wild Pride of India|twigs=2.6|
profileExtra|Donkey Berry|twigs=2.6|
profileExtra|Mountain Kirkia|slender=0.3;terminalWidth=0.08|
profileExtra|Tarwood|slender=0.205|
profileExtra|Mountain Karee|slender=0.205;terminalWidth=0.16;petiolule=0.073|
profileExtra|Lowveld Star-chestnut|fingerWidth=1.08;petiolule=0.089|
profileExtra|Small Knobwood|slender=0.394|
profileExtra|Rock Ash|slender=0.293;firstPair=0.22;lastPair=0.58;terminalWidth=0.241|
profileExtra|White Kirkia|slender=0.394|
profileExtra|African Myrrh|slender=0.33;terminalWidth=0.295;petiolule=0.073|
profileExtra|Small Lavender Croton|twigs=2.8|
profileExtra|Paperbark Albizia|slender=0.394|
profileExtra|Black Monkey Thorn|slender=0.394|
profileExtra|Knob Thorn|slender=0.394|
profileExtra|Sacred Coral Tree|slender=0.4;terminalWidth=0.38;petiolule=0.073;compound=1|
profileExtra|Live-long|slender=0.394|
profileExtra|Cork Bush|slender=0.394|
profileExtra|Caterpillar Bush|slender=0.394|
profileExtra|African Wattle|slender=0.394|
profileExtra|Round-leaved Bloodwood|slender=0.42;butterfly=1;firstPair=0.22;lastPair=0.58;terminalWidth=0.31|
profileExtra|Rehmann's Fingerleaf|fingerWidth=0.77;petiolule=0.089|
profileExtra|Paperbark Thorn|divided=1;twigs=4|
profileExtra|Apple-leaf|slender=0.293;firstPair=0.22;lastPair=0.58;terminalWidth=0.241|
profileExtra|Flame Thorn|divided=1;twigs=3.8|
profileExtra|Large-leaved Albizia|slender=0.394|
profileExtra|Wild Seringa|slender=0.394|
profileExtra|Long-tail Cassia|slender=0.394|
profileExtra|Camel's Foot|cleft=0.25|
profileExtra|Thin-veined Currant|slender=0.33;terminalWidth=0.295;petiolule=0.073|
profileExtra|Green Corkwood|slender=0.33;terminalWidth=0.295;petiolule=0.073|
profileExtra|Pod Mahogany|slender=0.394|
profileExtra|Common Sourberry|twigs=3|
profileExtra|Puzzle Bush|twigs=3|
profileExtra|Common Wild Currant|slender=0.33;terminalWidth=0.295;petiolule=0.073|
profileExtra|Red Beech|twigs=12;sprig=1;sprig.span=7.6;sprig.forks=9;sprig.angle=0.98;sprig.gap=0.66;sprig.turn=0.92;flush=1;flush.0=0.6;flush.1=0.24;flush.2=0.17|sprig.style=ranks;sprig.twig=#7a4632
profileExtra|Hard Beech|twigs=12;sprig=1;sprig.span=7.4;sprig.forks=9;sprig.angle=0.9;sprig.gap=0.72;sprig.turn=0.86|sprig.style=ranks;sprig.twig=#6b4d35
profileExtra|Mountain Beech|twigs=15;sprig=1;sprig.span=10;sprig.forks=12;sprig.angle=1.05;sprig.gap=0.62;sprig.turn=0.98|sprig.style=ranks;sprig.twig=#5a3d30
profileExtra|Black Beech|twigs=15;sprig=1;sprig.span=9;sprig.forks=12;sprig.angle=0.86;sprig.gap=0.6;sprig.turn=0.9|sprig.style=ranks;sprig.twig=#4a352b
profileExtra|Tānekaha|twigs=10;sprig=1;sprig.span=6.8;sprig.forks=9;sprig.angle=0.84;sprig.gap=0.56;sprig.turn=0.8|sprig.style=ranks;sprig.twig=#6f8440
profileExtra|Mountain Toatoa|twigs=4.6;sprig=1;sprig.forks=6;sprig.thick=1.1;upright=0.9|sprig.style=whorl;sprig.twig=#8a8f5c
profileExtra|Rewarewa|upright=0.3|
profileExtra|Taraire|twigs=3;sprig=1;sprig.forks=2;sprig.thick=1.2|sprig.style=whorl;sprig.twig=#8a5638
profileExtra|Hīnau|twigs=3.3;sprig=1;sprig.forks=5;sprig.thick=1.1|sprig.style=whorl;sprig.twig=#7d705c
profileExtra|Northern Rātā|twigs=8;sprig=1;sprig.span=5.6;sprig.opposite=1;sprig.forks=5;sprig.angle=0.82;sprig.gap=0.74;sprig.turn=0.84|sprig.style=ranks;sprig.twig=#6b4a38
profileExtra|Southern Rātā|twigs=5;sprig=1;sprig.opposite=1;sprig.forks=4;sprig.angle=0.78;sprig.gap=0.62;sprig.turn=0.76|sprig.style=ranks;sprig.twig=#7a4c3a
profileExtra|Kāmahi|twigs=4.2;sprig=1;sprig.opposite=1;sprig.forks=3;sprig.angle=0.85;sprig.gap=0.62;sprig.turn=0.85;sprig.thick=1.1|sprig.style=ranks;sprig.twig=#8a5a40
profileExtra|Pukatea|refine=54000|
profileExtra|Kohekohe|slender=0.45;leafSpray=1;leafSpray.width=0.44;leafSpray.pairs=3;leafSpray.first=0.24;leafSpray.last=0.62;leafSpray.length=0.3;leafSpray.half=0.083;leafSpray.angle=1.12;leafSpray.belly=1.12;leafSpray.round=0.72;leafSpray.stalk=0.05;leafSpray.ribs=10;leafSpray.twigEnd=0.64;leafSpray.twigWidth=0.007;leafSpray.curl=0.12;leafSpray.coarse=5|leafSpray.form=pinnate
profileExtra|Tītoki|refine=18000;slender=0.25;leafletWidth=0.34;terminalWidth=0.13;stagger=0.4|
profileExtra|Black Maire|refine=36000|
profileExtra|Whau|acuminate=0.24|
profileExtra|Māhoe|refine=20000;acuminate=0.15|
profileExtra|Houhere|refine=24000;acuminate=0.14|
profileExtra|Ribbonwood|refine=17000;acuminate=0.24|
profileExtra|Marbleleaf|refine=14000;marble=0.75|
profileExtra|Wineberry|refine=32000;acuminate=0.2|
profileExtra|Kōtukutuku|refine=26000;acuminate=0.2|
profileExtra|Five Finger|fingerWidth=0.7;petiolule=0.2;obovate=1;serrated=1|
profileExtra|Patē|fingerWidth=0.8;leafSpray=1;leafSpray.width=0.6;leafSpray.count=8;leafSpray.hub=0.36;leafSpray.length=0.62;leafSpray.half=0.082;leafSpray.angle=2.25;leafSpray.belly=1.3;leafSpray.round=0.75;leafSpray.stalk=0.12;leafSpray.ribs=9;leafSpray.teeth=32;leafSpray.tooth=0.09;leafSpray.twigEnd=0.37;leafSpray.twigWidth=0.009;leafSpray.curl=0.2;leafSpray.arch=0.1;leafSpray.rows=9;leafSpray.coarse=5|leafSpray.form=palmate
profileExtra|Kāpuka|leafSpray=1;leafSpray.width=0.4;leafSpray.count=7;leafSpray.first=0.12;leafSpray.last=0.62;leafSpray.length=0.36;leafSpray.half=0.112;leafSpray.angle=1.05;leafSpray.belly=1;leafSpray.round=0.6;leafSpray.stalk=0.14;leafSpray.ribs=6;leafSpray.veins=0.35;leafSpray.twigEnd=0.66;leafSpray.twigWidth=0.011;leafSpray.curl=0.06;leafSpray.fold=0.22;refine=50000|leafSpray.form=twig
profileExtra|Puka|leafSpray=1;leafSpray.width=0.25;leafSpray.length=0.985;leafSpray.half=0.235;leafSpray.belly=1.25;leafSpray.round=0.62;leafSpray.stalk=0.2;leafSpray.ribs=11;leafSpray.midrib=1.6;leafSpray.wave=0.3;leafSpray.waves=3;leafSpray.rows=20;leafSpray.coarse=13;leafSpray.curl=0.14|leafSpray.form=single
profileExtra|Tarata|leafSpray=1;leafSpray.width=0.52;leafSpray.count=7;leafSpray.first=0.08;leafSpray.last=0.36;leafSpray.length=0.62;leafSpray.half=0.082;leafSpray.angle=1.45;leafSpray.belly=1.08;leafSpray.round=0.8;leafSpray.stalk=0.12;leafSpray.ribs=12;leafSpray.midrib=2.2;leafSpray.veins=0.5;leafSpray.wave=0.75;leafSpray.waves=4;leafSpray.whorl=0.5;leafSpray.twigEnd=0.38;leafSpray.twigWidth=0.009;leafSpray.curl=0.12|leafSpray.form=tuft;leafSpray.twig=#5a4a34
profileExtra|Kōhūhū|leafSpray=1;leafSpray.width=0.34;leafSpray.count=9;leafSpray.first=0.1;leafSpray.last=0.7;leafSpray.length=0.3;leafSpray.half=0.066;leafSpray.angle=1.1;leafSpray.belly=1.06;leafSpray.round=0.72;leafSpray.stalk=0.1;leafSpray.ribs=7;leafSpray.veins=0.7;leafSpray.midrib=1.1;leafSpray.wave=0.42;leafSpray.waves=2;leafSpray.twigEnd=0.72;leafSpray.twigWidth=0.0085;leafSpray.curl=0.08|leafSpray.form=twig;leafSpray.twig=#251d1b
profileExtra|Kānuka|keepGrid=1|marks=kanuka
profileExtra|Ngaio|twigs=3.2;refine=50000|
profileExtra|Karo|upright=0.35;twigs=3|
profileExtra|Toro|upright=0.85;refine=52000|marks=slim
profileExtra|Māpou|twigs=3.4;refine=48000|
profileExtra|Horopito|sunTile=1.22|marks=horopito
profileExtra|Rangiora|turned=19|marks=rangiora
profileExtra|Kawakawa||marks=kawakawa
profileExtra|Kaikōmako|twigs=3;refine=26000|marks=kaikomako
profileExtra|Houpara|fingerWidth=0.92;petiolule=0.1;obovate=1|
profileExtra|Toothed Lancewood|keepGrid=1|marks=ferox
profileExtra|Large-leaved Kōwhai|slender=0.5;leafletWidth=0.25;refine=22000|marks=kowhai
profileExtra|Akiraho|twigs=3;wave=0.55;refine=44000|marks=akiraho
profileExtra|Mountain Holly|twigs=2.6;wave=0.35;refine=16000|marks=holly
profileExtra|Mountain Neinei|keepGrid=1|marks=neinei
profileExtra|Inaka|tipSpray=1;upright=0.9|marks=slim
profileExtra|Mamaku|pinnule=1;pinnule.half=0.4;pinnule.depth=0.1;pinnule.lobes=74;pinnule.tip=2.4;pinnule.round=0.42|
profileExtra|Whekī|pinnule=1;pinnule.half=0.42;pinnule.depth=0.2;pinnule.lobes=58;pinnule.tip=1.7;pinnule.round=0.5|dry=#9c7654
profileExtra|Whekī-ponga|pinnule=1;pinnule.half=0.43;pinnule.depth=0.22;pinnule.lobes=66;pinnule.tip=1.9;pinnule.round=0.5|dry=#a88564
profileExtra|Kātote|pinnule=1;pinnule.half=0.45;pinnule.depth=0.13;pinnule.lobes=62;pinnule.tip=2.8;pinnule.round=0.45|
)CAT",
    };
    const unsigned kProfileTableChunkCount =
        sizeof(kProfileTableChunks) / sizeof(kProfileTableChunks[0]);

}  // namespace engine::proctree::detail
