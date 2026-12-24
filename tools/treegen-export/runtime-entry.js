// Executed inside QuickJS by c-engine's ProcThreeTreeRuntime bridge.
// Keep this file free of browser-only APIs; the game supplies no DOM.
import * as TreeGen from './src/index.js'
import { zlibSync } from 'fflate'

globalThis.TreeGen = TreeGen
globalThis.deflateSync = zlibSync

// Mesh-detail factors from createMeshLOD() (lower = fewer triangles), kept in
// sync with the exported GLBs and tools/treegen-export/manifest.mjs.  The old
// generator profiles (game level 0 = factor 0.12) produced 27-39k triangles
// per tree; these budgets keep the crown coverage while staying game-scale.
const lodPlans = {
  tree: [0.06, 0.0025, 0.001],
  shrub: [0.004, 0.0015],
  dead: [0.006],
  single: [0.006],
  flower: [0.028],
  rock: [0.028],
}

function attributeBuffer(geometry, name) {
  const attribute = geometry.attributes[name]
  return attribute ? attribute.array.slice().buffer : null
}

function extractGeometry(mesh) {
  const geometry = mesh.geometry
  const position = geometry.attributes.position
  if (!position || !geometry.index || geometry.index.count === 0) return null
  return {
    position: position.array.slice().buffer,
    normal: attributeBuffer(geometry, 'normal'),
    uv: attributeBuffer(geometry, 'uv'),
    index: new Uint32Array(geometry.index.array).buffer,
  }
}

function extractModel(model) {
  const result = { bark: null, leaf: null }
  for (const mesh of model.children) {
    if (!mesh.isMesh) continue
    const target = mesh.name === 'leaf' ? 'leaf' : 'bark'
    if (!result[target]) result[target] = extractGeometry(mesh)
  }
  return result
}

const crcTable = (() => {
  const table = new Uint32Array(256)
  for (let n = 0; n < 256; n++) {
    let c = n
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1
    table[n] = c >>> 0
  }
  return table
})()

function crc32(bytes) {
  let c = 0xffffffff
  for (const byte of bytes) c = crcTable[(c ^ byte) & 255] ^ (c >>> 8)
  return (c ^ 0xffffffff) >>> 0
}

function u32(bytes, offset, value) {
  bytes[offset] = value >>> 24
  bytes[offset + 1] = value >>> 16
  bytes[offset + 2] = value >>> 8
  bytes[offset + 3] = value
}

function chunk(type, data) {
  const name = Array.from(type, (character) => character.charCodeAt(0))
  const out = new Uint8Array(data.length + 12)
  u32(out, 0, data.length)
  out.set(name, 4)
  out.set(data, 8)
  u32(out, data.length + 8, crc32(out.subarray(4, data.length + 8)))
  return out
}

function join(chunks) {
  const length = chunks.reduce((sum, part) => sum + part.length, 0)
  const out = new Uint8Array(length)
  let offset = 0
  for (const part of chunks) {
    out.set(part, offset)
    offset += part.length
  }
  return out
}

function encodePng(texture) {
  const { data, width, height } = texture.image
  const source = new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
  const stride = width * 4
  const raw = new Uint8Array((stride + 1) * height)
  for (let y = 0; y < height; y++) {
    const row = y * (stride + 1)
    raw[row] = 0 // PNG filter: None
    raw.set(source.subarray(y * stride, (y + 1) * stride), row + 1)
  }
  const ihdr = new Uint8Array(13)
  u32(ihdr, 0, width)
  u32(ihdr, 4, height)
  ihdr[8] = 8 // bit depth
  ihdr[9] = 6 // RGBA
  return join([
    new Uint8Array([137, 80, 78, 71, 13, 10, 26, 10]),
    chunk('IHDR', ihdr),
    chunk('IDAT', zlibSync(raw, { level: 6 })),
    chunk('IEND', new Uint8Array(0)),
  ])
}

globalThis.generateProcTreeSet = function (species, seed, kind = 'tree', resolution = 128) {
  const plans = lodPlans[kind] || lodPlans.tree
  const input = { species, seed, resolution, barkResolution: 0 }
  const source = kind === 'rock' ? TreeGen.createRock(input) : TreeGen.createTree(input)
  try {
    const lods = []
    let barkPng = null
    let leafPng = null
    for (const factor of plans) {
      const model = TreeGen.createMeshLOD(source, factor)
      try {
        if (kind === 'dead' && model.children[1]) {
          model.children[1].geometry.setIndex([])
        }
        lods.push(extractModel(model))
        if (!barkPng && source.maps.bark?.albedo) barkPng = encodePng(source.maps.bark.albedo)
        if (!leafPng && source.maps.leaf?.albedo) leafPng = encodePng(source.maps.leaf.albedo)
      } finally {
        model.dispose()
      }
    }
    return {
      lods,
      barkPng: barkPng ? barkPng.slice().buffer : null,
      leafPng: leafPng ? leafPng.slice().buffer : null,
    }
  } finally {
    source.dispose()
  }
}
