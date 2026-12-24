#!/usr/bin/env node
// Bundle the actual ProcThreeTree generator for the in-engine QuickJS bridge.
// Usage: node tools/treegen-export/build-runtime.mjs /path/to/ProcThreeTree \
//          c-engine/data/pak_0_engine/proctree/runtime.js

import { createRequire } from 'node:module'
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { dirname, join, resolve } from 'node:path'

const [repoArg, outputArg] = process.argv.slice(2)
if (!repoArg || !outputArg) {
  console.error('Usage: node tools/treegen-export/build-runtime.mjs <ProcThreeTree repo> <runtime.js output>')
  process.exit(2)
}
const repo = resolve(repoArg)
const output = resolve(outputArg)
const require = createRequire(join(repo, 'package.json'))
const { build } = require('esbuild')
const entry = readFileSync(new URL('./runtime-entry.js', import.meta.url), 'utf8')
const result = await build({
  absWorkingDir: repo,
  stdin: { contents: entry, resolveDir: repo, sourcefile: 'proc-three-tree-runtime.js' },
  bundle: true,
  write: false,
  format: 'iife',
  platform: 'browser',
  target: 'es2020',
  logLevel: 'warning',
})
mkdirSync(dirname(output), { recursive: true })
writeFileSync(output, result.outputFiles[0].text)
console.log(`Wrote ${output} (${result.outputFiles[0].text.length} bytes)`)
