#!/usr/bin/env node
// Bake ProcThreeTree recipes to the GLB files consumed by AzgaarProps.
// Usage: node tools/treegen-export/export.mjs /path/to/ProcThreeTree \
//          c-game/data/pak_1/models/props/treegen [--only conifer]
// Requires Node 22+, Chromium, and `npm ci` in the ProcThreeTree checkout.

import { createRequire } from 'node:module'
import { mkdirSync, writeFileSync } from 'node:fs'
import { join, resolve } from 'node:path'
import { pathToFileURL } from 'node:url'
import { assetGroups } from './manifest.mjs'

const [repoArg, outputArg, ...args] = process.argv.slice(2)
if (!repoArg || !outputArg) {
  console.error('Usage: node tools/treegen-export/export.mjs <ProcThreeTree repo> <output dir> [--only <group>]')
  process.exit(2)
}
const repo = resolve(repoArg)
const output = resolve(outputArg)
const only = args.includes('--only') ? args[args.indexOf('--only') + 1] : null
const require = createRequire(join(repo, 'package.json'))
const { build } = require('esbuild')
const { chromium } = require('playwright-core')

const browserEntry = String.raw`
import * as T from 'three'
import { GLTFExporter } from 'three/addons/exporters/GLTFExporter.js'
import { createTree, createRock, createMeshLOD } from './src/index.js'
import { standaloneGroup } from './editor/export.js'

function bytesToBase64(bytes) {
  let text = ''
  for (let i = 0; i < bytes.length; i += 32768)
    text += String.fromCharCode(...bytes.subarray(i, i + 32768))
  return btoa(text)
}

window.exportTreegenModel = async (spec) => {
  const input = {
    species: spec.species,
    seed: spec.seed,
    resolution: 128,
    barkResolution: 0, // follow the 128px leaf/atlas resolution
  }
  const source = spec.rock ? createRock(input) : createTree(input)
  try {
    const factor = spec.factor
    if (!(Number.isFinite(factor) && factor > 0 && factor < 1)) throw RangeError('Invalid LOD factor')
    const model = createMeshLOD(source, factor)
    try {
      if (spec.dead && model.children[1]) {
        model.children[1].geometry.setIndex(new T.BufferAttribute(new Uint32Array(0), 1))
      }
      const group = standaloneGroup(model)
      let triangles = 0
      const materials = new Set()
      group.traverse((mesh) => {
        if (!mesh.isMesh) return
        triangles += mesh.geometry.index.count / 3
        for (const material of Array.isArray(mesh.material) ? mesh.material : [mesh.material])
          materials.add(material)
      })
      for (const material of materials) {
        // AzgaarProps currently samples base colour only. Do not embed the
        // normal/ORM maps that its matte vegetation shader never reads.
        material.normalMap = null
        material.roughnessMap = null
        material.metalnessMap = null
        material.aoMap = null
      }
      const data = await new GLTFExporter().parseAsync(group, {
        binary: true,
        includeCustomExtensions: true,
      })
      for (const material of materials) {
        for (const value of Object.values(material)) if (value?.isTexture) value.dispose()
        material.dispose()
      }
      return { base64: bytesToBase64(new Uint8Array(data)), triangles }
    } finally {
      model.dispose()
    }
  } finally {
    source.dispose()
  }
}
`

const bundle = await build({
  absWorkingDir: repo,
  stdin: { contents: browserEntry, resolveDir: repo, sourcefile: 'treegen-export-entry.js' },
  bundle: true,
  write: false,
  format: 'iife',
  platform: 'browser',
  logLevel: 'warning',
}).then((result) => result.outputFiles[0].text)

const browser = await chromium.launch({
  executablePath: process.env.CHROME || '/usr/bin/chromium',
  headless: true,
  args: [
    '--no-sandbox',
    '--disable-dev-shm-usage',
    '--enable-unsafe-swiftshader',
    '--use-angle=swiftshader',
  ],
})

try {
  const page = await browser.newPage()
  page.setDefaultTimeout(0)
  await page.setContent('<!doctype html><html><body></body></html>')
  await page.addScriptTag({ content: bundle })
  mkdirSync(output, { recursive: true })

  let exported = 0
  for (const group of assetGroups) {
    if (only && group.key !== only) continue
    for (let variant = 0; variant < group.variants.length; variant++) {
      for (let lod = 0; lod < group.lods.length; lod++) {
        const spec = { ...group.variants[variant], factor: group.lods[lod] }
        const filename = `${group.key}_${variant}_${lod}.glb`
        process.stdout.write(`Exporting ${filename} (${spec.species})… `)
        const result = await page.evaluate((value) => window.exportTreegenModel(value), spec)
        writeFileSync(join(output, filename), Buffer.from(result.base64, 'base64'))
        console.log(`${result.triangles} triangles`)
        exported++
      }
    }
  }
  console.log(`Exported ${exported} GLB files to ${output}`)
} finally {
  await browser.close()
}
