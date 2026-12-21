#!/usr/bin/env node
// Reference renders for pump VINTAGE's parity check.
//   node vintage-ref.mjs <thunder-plus index.html> <mix.f32 (interleaved stereo float32, 48 kHz)> [out dir]
// Cuts `class VSampCore` out of the page and runs it over the first 4 s of the test mix, in blocks of 128, for a list of
// cases (core values: model, drive 0-255, filter 0-255, rate 0.25-1, noise 0-1, mix 0-1). Writes input.f32, ref_<n>.f32
// (interleaved stereo float32) and cases.txt (one case per line: n model drive filter rate noise mix sr block).
import fs from 'node:fs';
const [src, mixPath, out = '/tmp/vintage-ref'] = process.argv.slice(2);
if (!src || !mixPath) { console.error('usage: node vintage-ref.mjs <index.html> <mix.f32> [out dir]'); process.exit(2); }
fs.mkdirSync(out, { recursive: true });
const html = fs.readFileSync(src, 'utf8');
const m = html.match(/class VSampCore \{[\s\S]*?\n\}\n/);
if (!m) { console.error('class VSampCore not found'); process.exit(1); }
const VSampCore = new Function(m[0] + '\nreturn VSampCore;')();
const buf = fs.readFileSync(mixPath), all = new Float32Array(buf.buffer, buf.byteOffset, buf.length >> 2);
const NS = Math.min(48000 * 4, all.length >> 1);
fs.writeFileSync(out + '/input.f32', Buffer.from(all.buffer, all.byteOffset, NS * 8));
const cases = [];
for (let model = 0; model < 8; model++) cases.push([model, 128, 120, 1, 70 / 255, 1, 48000, 128]);          // defaults, each model
for (let model = 0; model < 8; model++) cases.push([model, 200, 0, 0.25 + (90 / 255) * 0.75, 0, 1, 48000, 128]);   // driven, raw, slowed, no noise
cases.push([0, 60, 255, 1, 1, 0.5, 48000, 128], [2, 255, 40, 0.5, 0.3, 0.8, 48000, 512], [7, 128, 200, 0.25, 1, 1, 48000, 64],
           [0, 128, 120, 1, 70 / 255, 1, 44100, 128], [3, 128, 120, 1, 0, 1, 96000, 256], [6, 170, 1, 1, 0.1, 0.3, 48000, 480]);
const lines = [];
cases.forEach((c, n) => {
  const [model, drive, filter, rate, noise, mix, sr, block] = c, core = new VSampCore(sr), o = new Float32Array(NS * 2);
  const L = new Float32Array(block), R = new Float32Array(block);
  for (let i = 0; i < NS; i += block) {
    const k = Math.min(block, NS - i);
    for (let j = 0; j < k; j++) { L[j] = all[(i + j) * 2]; R[j] = all[(i + j) * 2 + 1]; }
    core.process(L, R, k, { model, drive, filter, rate, noise, mix });
    for (let j = 0; j < k; j++) { o[(i + j) * 2] = L[j]; o[(i + j) * 2 + 1] = R[j]; }
  }
  fs.writeFileSync(out + '/ref_' + n + '.f32', Buffer.from(o.buffer));
  lines.push([n, model, drive, filter, rate.toPrecision(17), noise.toPrecision(17), mix, sr, block].join(' '));
});
fs.writeFileSync(out + '/cases.txt', lines.join('\n') + '\n');
console.log(cases.length + ' cases, ' + NS + ' frames each -> ' + out);
