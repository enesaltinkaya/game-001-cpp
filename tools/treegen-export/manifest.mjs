// ProcThreeTree v2.24.0 asset selection for the Azgaar props pass.
// LOD entries are mesh-detail factors from createMeshLOD() (lower = fewer
// triangles).  File names must match the PropGlbGroup table in
// c-game/game/azgaar/AzgaarProps.cpp and the kRuntimeSpecies table there.
//
// Budget per tree (avg triangles, near / far / far2): the generator's own
// `game` profile starts at factor 0.12, which yields 27-39k triangles per tree
// - an order of magnitude over the previous ez-tree meshes (~3-4k) and far too
// expensive when thousands of trees are instanced in colour, depth and shadow
// passes.  ProcThreeTree's LOD writer thins leaf cards with coverage
// compensation, so these lower factors keep the crown coverage while cutting
// the geometry: conifer 4.2k / 3.5k / 3.1k, deciduous 4.4k / 3.2k / 2.4k (near stays denser at factor 0.06 for close crowns: ~20k tris, ~63% of the old leaf cards).
export const assetGroups = [
  {
    key: 'conifer',
    lods: [0.06, 0.0025, 0.001],
    variants: [
      { species: 'Norway Spruce', seed: 101 },
      { species: 'Douglas Fir', seed: 202 },
      { species: 'Scots Pine', seed: 303 },
      { species: 'Blue Spruce', seed: 404 },
    ],
  },
  {
    key: 'deciduous',
    lods: [0.06, 0.0025, 0.001],
    variants: [
      { species: 'English Oak', seed: 413 },
      { species: 'Sugar Maple', seed: 731 },
      { species: 'European Beech', seed: 1907 },
      { species: 'American Tulip Tree', seed: 2903 },
    ],
  },
  {
    key: 'shrub',
    lods: [0.004, 0.0015],
    variants: [
      { species: 'Common Box', seed: 511 },
      { species: 'Bigleaf Hydrangea', seed: 622 },
      { species: 'Common Hazel', seed: 733 },
      { species: 'Mountain Laurel', seed: 844 },
      { species: 'Common Heather', seed: 855 },
      { species: 'Rosemary', seed: 866 },
      { species: 'Big Sagebrush', seed: 877 },
      { species: 'Autumn Fern', seed: 888 },
    ],
  },
  {
    key: 'acacia',
    lods: [0.006],
    variants: [
      { species: 'Flat-top Acacia', seed: 915 },
      { species: 'Golden Wattle', seed: 926 },
      { species: 'Fever Tree', seed: 937 },
      { species: 'Marula', seed: 948 },
    ],
  },
  {
    key: 'palm',
    lods: [0.006],
    variants: [
      { species: 'Coconut Palm', seed: 1016 },
      { species: 'Date Palm', seed: 1027 },
      { species: 'California Fan Palm', seed: 1038 },
      { species: 'Bismarck Palm', seed: 1049 },
    ],
  },
  {
    key: 'cactus',
    lods: [0.006],
    variants: [
      { species: 'Golden Barrel Cactus', seed: 1117 },
      { species: 'Prickly Pear', seed: 1128 },
      { species: 'Bunny Ears Cactus', seed: 1139 },
      { species: 'Blue Column Cactus', seed: 1150 },
    ],
  },
  {
    key: 'dead_tree',
    lods: [0.006],
    dead: true,
    variants: [
      { species: 'Great Basin Bristlecone Pine', seed: 1218 },
      { species: 'Rocky Mountain Bristlecone Pine', seed: 1229 },
      { species: 'Monterey Cypress', seed: 1240 },
      { species: 'Quaking Aspen', seed: 1251 },
    ],
  },
  {
    key: 'flower',
    lods: [0.028],
    variants: [
      { species: 'English Bluebell', seed: 1319 },
      { species: 'Wild Daffodil', seed: 1330 },
      { species: 'Crown Anemone', seed: 1341 },
      { species: 'Desert Five-spot', seed: 1352 },
    ],
  },
  {
    key: 'rock',
    lods: [0.028],
    rock: true,
    variants: [
      { species: 'Granite Boulder', seed: 1420 },
      { species: 'Red Sandstone', seed: 1431 },
      { species: 'Volcanic Scoria', seed: 1442 },
      { species: 'River Basalt', seed: 1453 },
    ],
  },
]
