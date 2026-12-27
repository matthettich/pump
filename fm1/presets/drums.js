/* pump on the FM-1: its beats and drum sounds, to and from Thunder Plus. Copyright (c) 2026 wake. For index.html; the bytes are described in app/user.h. */
"use strict";
const DR = (() => {
const LANES = ["KICK", "SNARE", "HAT", "PERC", "BASS"], RATE = [1, 2, 3, 4, 6, 8];
const K = { TUNE: 0, DECAY: 1, TONE: 2, LEVEL: 3, SWEEP: 4, FALL: 5, FM: 6, RATIO: 7, MIX: 8, CUT: 9, RES: 10, TYPE: 11, DRIVE: 12, CRUSH: 13, BURST: 14, PAN: 15, KIT: 16, WHEN: 17 };
const WHEN = [null, [2, 1], [2, 2], [3, 1], [3, 2], [3, 3], [4, 1], [4, 2], [4, 3], [4, 4], [8, 1], [8, 8]];       // then FIRST, NOT 1ST, FILL, NO FILL
const CMD = { CHA: 2, NTH: 10, RET: 11, PIT: 22, CND: 62, MUL: 93 };                                             // Thunder Plus's, by their place in its list
const RATIOS = [0.25, 0.5, 0.75, 1, 1.25, 1.5, 1.75, 2, 2.5, 3, 3.5, 4, 4.5, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 16];
const C2 = 65.40639, clamp = (x, a, b) => Math.min(b, Math.max(a, x)), i8 = x => x > 127 ? x - 256 : x, u8 = x => x & 255, num = (x, d) => Number.isFinite(x) ? x : d;

/* ---- bytes in sevens */
function pack(b) { const o = []; for (let i = 0; i < b.length; i += 7) { const s = b.slice(i, i + 7); o.push(s.reduce((h, x, k) => h | (x >> 7) << k, 0), ...s.map(x => x & 127)); } return o; }
function unpack(q) { const b = []; for (let i = 0; i < q.length; i += 8) for (let k = 1; k < 8 && i + k < q.length; k++) b.push(q[i + k] | (q[i] >> (k - 1) & 1) << 7); return b; }
/* a beat: { len, rate, swing, lanes: [[step or null] x 5] }, a step { hard 1..3, hits, chance 1..8, note, locks: { which: value } } */
function beatFrom(q, locks) {
  const b = unpack(q), t = { len: b[0], rate: b[1], swing: b[2], lanes: [] };
  if (b.length !== 387 || !t.len) throw new Error("The FM-1 sent a beat this page doesn’t know. Reload the page, or update the FM-1.");
  for (let n = 0; n < 5; n++) t.lanes.push([...Array(64)].map((_, i) => { const s = b[3 + 64 * n + i]; return s & 3 ? { hard: s & 3, hits: (s >> 2 & 7) + 1, chance: 8 - (s >> 5 & 7), note: n === 4 ? b[323 + i] : 0, locks: {} } : null; }));
  const w = unpack(locks);
  for (let i = 0; i + 3 < w.length; i += 4) if (w[i + 3] & 128) { const which = w[i + 1] >> 6 | (w[i + 2] & 7) << 2, lane = w[i + 2] >> 3 & 7, s = t.lanes[lane] && t.lanes[lane][w[i + 1] & 63]; if (s) s.locks[which] = i8(w[i]); }
  return t;
}
function beatTo(t) {
  const b = [t.len, t.rate, t.swing], w = []; let lost = 0;
  for (const l of t.lanes) for (let i = 0; i < 64; i++) { const s = l[i]; b.push(s ? s.hard | (s.hits - 1) << 2 | (8 - s.chance) << 5 : 0); }
  for (let i = 0; i < 64; i++) b.push(t.lanes[4][i] ? t.lanes[4][i].note : 0);
  t.lanes.forEach((l, n) => l.forEach((s, i) => { if (s) for (const [k, v] of Object.entries(s.locks)) if (w.length < 384) w.push(u8(v), i | (k & 3) << 6, k >> 2 | n << 3, 128); else lost++; }));
  while (w.length < 384) w.push(0);
  return { steps: pack(b), locks: pack(w), lost };
}
function soundsFrom(q) {
  const b = unpack(q); if (b.length < 79) throw new Error("The FM-1 sent drums this page doesn’t know. Reload the page, or update the FM-1.");
  const k = [0, 1, 2, 3].map(n => ({ kit: b[n], knob: b.slice(7 + 16 * n, 23 + 16 * n).map(i8) }));
  return { drums: k, pump: b[4], level: b[5], mute: b[6], bass: { pitch: b[71], drive: b[72], hold: b[73], punch: b[74], fall: b[75], decay: i8(b[76]), level: i8(b[77]) }, tempo: b[78] };
}
function soundsTo(s) { const a = s.bass; return pack([...s.drums.map(d => d.kit), s.pump, s.level, s.mute, ...s.drums.flatMap(d => d.knob.map(u8)), a.pitch, a.drive, a.hold, a.punch, a.fall, u8(a.decay), u8(a.level), 0]); }

/* ---- a drum's knobs over its kit, as drum_hit in app/drums.h works them out */
function voice(kit, lane, knob) {
  const d = KITS[kit].lanes[lane], k = knob.map(x => x / 100), v = { ...d }, up = d.sweep - 1, s = k[K.SWEEP];
  v.f = Math.min(9000, d.f * 2 ** k[K.TUNE]);
  v.sweep = 1 + (s <= 0 ? up * (1 + s) : up < 0 ? up - (up + 0.92) * s : up * 2 ** (2 * s) + 4 * s * s);
  v.fall = d.fall * 2 ** (3 * k[K.FALL]); v.ratio = d.ratio * 2 ** (1.5 * k[K.RATIO]);
  v.fm = (k[K.FM] <= 0 ? d.fm * (1 + k[K.FM]) : d.fm * 2 ** (2 * k[K.FM]) + 2 * k[K.FM] ** 2) * 2 ** (2 * k[K.TONE]);
  v.bodyt = d.bodyt * 2 ** (2 * k[K.DECAY]); v.airt = d.airt * 2 ** (2 * k[K.DECAY]);
  v.cut = clamp(d.cut * 2 ** (1.5 * k[K.TONE] + 3 * k[K.CUT]), 60, 12000); v.res = clamp(d.res + 0.9 * k[K.RES], 0, 1); v.high = clamp(d.high + k[K.TYPE], 0, 1);
  if (k[K.MIX] < 0) { v.body = d.body * (1 + k[K.MIX]); v.air = d.air - k[K.MIX] * Math.max(0, 0.8 - d.air); } else { v.air = d.air * (1 - k[K.MIX]); v.body = d.body + k[K.MIX] * Math.max(0, 0.9 - d.body); }
  v.drive = d.drive * 2 ** (3 * k[K.DRIVE]); v.hold = Math.max(1, d.hold * 2 ** (4 * k[K.CRUSH])); v.burst = clamp(d.burst + Math.round(7 * k[K.BURST]), 1, 8); v.gap = d.gap || 0.018;
  v.level = d.level * (knob[K.LEVEL] <= -99 ? 0 : 2 ** (2 * k[K.LEVEL])); v.pan = clamp(d.pan + k[K.PAN], -1, 1);
  return v;
}
/* the nearest the FM-1 comes to a sound: each kit's drum, a knob after the other. Of the kits it has: before r45 the first eight */
let kits = KITS.length;
function kitsOf(release) { kits = release >= 45 ? KITS.length : 8; }
function fit(want, lane) {
  const lg = (a, b) => Math.abs(Math.log2(Math.max(1e-4, a) / Math.max(1e-4, b))), tone = want.body > 0.05, noise = want.air > 0.05;
  const off = {
    [K.TUNE]: v => tone ? lg(v.f, want.f) : 0, [K.MIX]: v => Math.abs(v.body - want.body) + Math.abs(v.air - want.air), [K.DECAY]: v => (tone ? want.body * lg(v.bodyt, want.bodyt) : 0) + (noise ? want.air * lg(v.airt, want.airt) : 0),
    [K.SWEEP]: v => tone ? lg(v.sweep, want.sweep) : 0, [K.FALL]: v => tone && want.sweep > 1.05 ? 0.5 * lg(v.fall, want.fall) : 0, [K.FM]: v => tone ? 0.5 * Math.abs(v.fm - want.fm) : 0, [K.RATIO]: v => tone && want.fm > 0.1 ? lg(v.ratio, want.ratio) : 0,
    [K.CUT]: v => noise ? 0.7 * lg(v.cut, want.cut) : 0, [K.RES]: v => noise ? 0.5 * Math.abs(v.res - want.res) : 0, [K.TYPE]: v => noise ? 0.7 * Math.abs(v.high - want.high) : 0,
    [K.DRIVE]: v => 0.4 * lg(v.drive, want.drive), [K.CRUSH]: v => 0.4 * lg(v.hold, want.hold), [K.BURST]: v => 0.3 * Math.abs(v.burst - want.burst), [K.LEVEL]: v => 0.5 * lg(v.level, want.level), [K.PAN]: v => 0.3 * Math.abs(v.pan - want.pan) };
  let best = null;
  KITS.slice(0, kits).forEach((_, kit) => {
    const knob = Array(16).fill(0), d = KITS[kit].lanes[lane];
    let sum = (noise ? Math.abs(d.metal - want.metal) : 0) + 1.5 * d.wild;                              // (what no knob changes)
    for (const [i, f] of Object.entries(off).map(([i, f]) => [+i, f])) {
      let at = 0, least = f(voice(kit, lane, knob)) - 1e-3;                                             // (0 where it makes no difference)
      for (let x = -100; x <= 100; x++) { knob[i] = x; const e = f(voice(kit, lane, knob)); if (e < least - 1e-9) { least = e; at = x; } }
      knob[i] = at; sum += Math.max(0, least);
    }
    if (!best || sum < best.sum) best = { kit, knob, sum };
  });
  return best;
}

/* ---- to Thunder Plus: pads of layers */
const level = g => Math.sqrt(clamp(g, 0, 1)), db = x => 20 * Math.log10(Math.max(1e-4, x));
function pad(v, name) {
  const layers = [], burst = { burst: v.burst - 1, spacing: +(1000 * v.gap).toFixed(2) };
  const pitch = f => { const st = 12 * Math.log2(f / C2), t = Math.round(st); return { tune: t, fine: Math.round(100 * (st - t)) }; };
  if (v.body > 0.01) {
    const fm = v.fm > 0.03, ra = RATIOS.reduce((a, r, i) => Math.abs(Math.log(r / v.ratio)) < Math.abs(Math.log(RATIOS[a] / v.ratio)) ? i : a, 0);
    layers.push({ on: true, type: fm ? "fm2" : "sine", a: fm ? ra / (RATIOS.length - 1) : 0, b: fm ? +Math.sqrt(Math.min(1, v.fm / 12)).toFixed(3) : 0, level: +level(v.body).toFixed(3), ...pitch(v.f),
      pAmt: +(12 * Math.log2(Math.max(0.05, v.sweep))).toFixed(2), pDec: +(4000 * 0.8 * 6 * v.fall / 6.9).toFixed(1), mode: "AHD", atk: 0.05, hold: 0, dec: Math.round(1000 * v.bodyt), ...burst });
  }
  if (v.air > 0.01) {
    const metal = v.metal > 0.5, res = +clamp(0.2 + 0.675 * v.res, 0, 0.98).toFixed(3), cut = Math.round(v.cut);
    layers.push({ on: true, type: metal ? "metal" : "white", a: metal ? 0.25 : 0, b: 0, level: +level(v.air).toFixed(3), ...(metal ? pitch(C2 * 4.1) : { tune: 0, fine: 0 }), mode: "AHD", atk: 0.05, hold: 0, dec: Math.max(1, Math.round(1000 * v.airt)),
      hpCut: cut, hpRes: v.high >= 0.5 ? res : res / 2, lpCut: v.high >= 0.5 ? 20000 : cut, lpRes: v.high >= 0.5 ? 0 : res / 2, ...burst });
  }
  return { name, engine: "layers", level: +db(v.level * Math.max(1, v.air)).toFixed(1), drive: +Math.sqrt(clamp((v.drive - 1) / 24, 0, 1)).toFixed(3), choke: name === "HAT" ? 1 : 0, layers,
    fx: v.hold >= 1.5 ? [{ type: "crush", on: true, down: +Math.sqrt(clamp(v.hold / 96, 0, 1)).toFixed(3), bits: 16, smooth: false, mix: 1 }] : [] };
}
function bassPad(b, stepMs) {
  const drv = 0.2 * 2 ** (0.05 * b.drive);
  return { name: "BASS", engine: "layers", level: +db(b.level <= -99 ? 0 : 0.62 * 2 ** (0.02 * b.level)).toFixed(1), drive: +Math.sqrt(clamp((drv - 1) / 24, 0, 1)).toFixed(3), choke: 0, fx: [],
    layers: [{ on: true, type: "sine", a: 0, b: 0, level: 1, tune: b.pitch - 36, fine: 0, pAmt: +(12 * Math.log2(1 + 0.045 * b.punch)).toFixed(2), pDec: +(4000 * 0.8 * 0.03 * 2 ** (0.04 * b.fall) / 6.9).toFixed(1), mode: "AHD", atk: 0.7, hold: Math.round(0.25 * b.hold * stepMs), dec: Math.round(900 * 2 ** (0.02 * b.decay)) }] };
}
function kitTo(s, name, stepMs) { return { name, voices: [...s.drums.map((d, n) => pad(voice(d.kit, n, d.knob), LANES[n])), bassPad(s.bass, stepMs)] }; }
const VEL = [0, 171, 225, 255];                                       // (its gain is the square)
function row(s, n, sounds) {
  const c = [], bass = n === 4; let note = bass && s.note ? 48 + s.note - sounds.bass.pitch : 48;
  if (note < 0) { note += 12; c.push([CMD.PIT, u8(-12)]); }            // (below its lowest note)
  if (s.hits > 1) c.push([CMD.MUL, s.hits]);
  const w = s.locks[K.WHEN] || 0;
  if (w && WHEN[w]) c.push([CMD.NTH, WHEN[w][0] << 4 | WHEN[w][1]]); else if (w >= 12) c.push([CMD.CND, [6, 7, 0, 1][w - 12]]); else if (s.chance < 8) c.push([CMD.CHA, Math.round(255 * s.chance / 8)]);
  if (!bass && K.TUNE in s.locks) { const st = Math.round(0.12 * (s.locks[K.TUNE] - sounds.drums[n].knob[K.TUNE])); if (st) c.push([CMD.PIT, u8(st)]); }
  let v = VEL[s.hard];
  if (K.LEVEL in s.locks) v = s.locks[K.LEVEL] <= -99 ? 0 : clamp(Math.round(v * 2 ** (0.01 * (s.locks[K.LEVEL] - (bass ? sounds.bass.level : sounds.drums[n].knob[K.LEVEL])))), 1, 255);
  return [note, -1, -1, -1, v, n, ...c.slice(0, 3).flat()];
}
function project(beats, sounds) {                                     // beats: by pattern, null for an empty one
  const S = { app: "thunder-song", v: 6, flx256: true, gat00: true, sc2: 1, name: "FM-1 beats", bpm: clamp(sounds.tempo || 120, 40, 300), swing: 50, swingB: 1, lpb: 4, dlen: 16, ticks: 6, phrases: [], plen: [], plpb: [], chains: [], song: [], insts: [], mix: [] };
  let left = 0, late = beats.some(t => t && t.swing > 50) || new Set(beats.filter(Boolean).map(t => t.swing)).size > 1;       // (one SWING a song there, up to 75 %)
  LANES.forEach((nm, n) => { S.insts.push({ pad: n, name: nm, pan: n < 4 ? Math.round(128 + 127 * voice(sounds.drums[n].kit, n, sounds.drums[n].knob).pan) : 128 }); S.mix.push({ nm }); });
  const first = beats.find(Boolean);
  if (first) S.swing = clamp(Math.round(50 + first.swing / 2), 50, 75);
  beats.forEach(t => {
    if (!t) return;
    const line = [];
    t.lanes.forEach((l, n) => {
      if (!l.slice(0, t.len).some(Boolean)) { line.push(-1); return; }
      const chain = [];
      for (let at = 0; at < t.len; at += 32) {
        const len = Math.min(32, t.len - at);
        S.phrases.push(l.slice(at, at + len).map(s => { if (!s) return []; left += Object.keys(s.locks).some(k => ![K.TUNE, K.LEVEL, K.WHEN].includes(+k)) ? 1 : 0; return row(s, n, sounds); })); { const ph = S.phrases[S.phrases.length - 1]; if (!ph.some(r => r.length)) ph[len - 1] = [-1, -1, -1, -1, 255]; }       // (an empty phrase would lose its length there)
        S.plen.push(len); S.plpb.push(RATE[t.rate]);
        chain.push([S.phrases.length - 1, 0]);
      }
      S.chains.push(chain); line.push(S.chains.length - 1);
    });
    S.song.push(line);
  });
  const stepMs = 60000 / S.bpm / RATE[first ? first.rate : 3];
  return { left, late, file: { app: "thunder-project", v: 1, song: S, kit: { app: "thunder", v: 1, slots: 16, ...kitTo(sounds, "FM-1 kit", stepMs) } } };
}

/* ---- from Thunder Plus: a song's beats, by pad */
const TONAL = { sine: 1, tri: 1, saw: 1, square: 1, fm2: 1, fmfb: 1, fmcross: 1, membrane: 1 }, NOISE = { white: 0, pink: 0, click: 0, metal: 1, fmmetal: 1, dust: 0, grit: 0, lfsr: 0 };
function heard(v) {                                                   // a pad as the FM-1's voice would have it, or null if it is nothing like one
  if (!v || typeof v !== "object") return null;
  const w = { f: 100, sweep: 1, fall: 0.02, ratio: 1, fm: 0, body: 0, bodyt: 0.2, air: 0, airt: 0.05, metal: 0, cut: 3000, res: 0.1, high: 0.5, burst: 1, drive: 1, hold: 1, level: 1, pan: 0 }, e = v.engine || "layers", p = v[e] || {}, vt = 2 ** (num(v.tune, 0) / 12), gain = 10 ** (num(v.level, 0) / 20);
  const bend = (st, tau) => { w.sweep = 2 ** (st / 12); w.fall = clamp(tau * 6.9 / 6 / 0.8, 0.0005, 0.5); };
  w.drive = 1 + 24 * num(v.drive, 0) ** 2; w.level = gain < 1e-3 ? 0 : clamp(gain, 0.05, 2);
  if (e === "layers") {
    const on = (v.layers || []).filter(l => l && l.on && num(l.level, 0.8) > 0.02), size = l => num(l.level, 0.8) ** 2 * Math.sqrt(num(l.dec, 300)), top = f => on.filter(l => l.type in f).sort((a, b) => size(b) - size(a))[0], t = top(TONAL), a = top(NOISE);
    if (!t && !a) return null;
    if (t) { w.body = num(t.level, 0.8) ** 2; w.f = C2 * vt * 2 ** ((num(t.tune, 0) + num(t.fine, 0) / 100) / 12); w.bodyt = (num(t.dec, 300) + num(t.hold, 0)) / 1000; bend(num(t.pAmt, 0), num(t.pDec, 60) / 4000); if (t.type === "fm2") { w.ratio = RATIOS[Math.round(clamp(num(t.a, 0), 0, 1) * 23)]; w.fm = 12 * num(t.b, 0) ** 2; } w.burst = 1 + (t.burst | 0); }
    if (a) { const hp = num(a.hpCut, 20), lp = num(a.lpCut, 20000); w.air = num(a.level, 0.8) ** 2; w.airt = num(a.dec, 300) / 1000; w.metal = NOISE[a.type]; w.high = hp > 60 ? lp < 15000 ? 0.3 : 1 : 0; w.cut = w.high ? hp : lp < 19000 ? lp : 4000; w.res = clamp((Math.max(num(a.hpRes, 0), num(a.lpRes, 0)) - 0.2) / 0.675, 0, 1); w.burst = Math.max(w.burst, 1 + (a.burst | 0)); }
    const c = (v.fx || []).find(x => x && x.on && x.type === "crush"); if (c) w.hold = Math.max(1, 96 * num(c.down, 0) ** 2);
  } else if (e === "tone") {
    w.f = num(p.pitch, 160) * vt; bend(num(p.bend, 14), num(p.bendT, 45) / 1000); w.body = num(p.tLev, 0.85); w.bodyt = 6.9 * num(p.tdec, 320) / 1000; w.air = num(p.nLev, 0.35); w.airt = 6.9 * num(p.nDec, 160) / 1000; w.cut = num(p.nFreq, 2400); w.res = num(p.nRes, 0.25); w.high = [0, 0, 1, 0][num(p.nType, 1)] || 0; w.drive = Math.max(w.drive, 1 + 12 * num(p.dist, 0));
  } else if (e === "fmdrum") {
    w.f = num(p.pitch, 110) * vt; bend(num(p.bend, 18), num(p.bendT, 60) / 1000); w.body = 0.9; w.bodyt = 6.9 * num(p.dec, 400) / 1000 * 0.6; w.ratio = num(p.r1, 1); w.fm = 14 * num(p.i1, 0.4) ** 2; w.air = num(p.noise, 0); w.airt = 6.9 * num(p.ndec, 120) / 1000; w.cut = num(p.ncut, 6000); w.high = 0;
  } else if (e === "blip") {
    w.f = num(p.pitch, 180) * vt; w.sweep = 2 ** (5 * num(p.kick, 0.4)); w.fall = clamp(num(p.kickT, 35) / 1000 * 1.2, 0.0005, 0.5); w.body = 0.9; w.bodyt = num(p.decay, 220) / 1000; w.ratio = num(p.fmR, 1.5); w.fm = 4 * num(p.fm, 0); w.air = num(p.noise, 0); w.airt = w.bodyt; w.drive = Math.max(w.drive, 1 + 8 * num(p.drive, 0));
  } else return null;
  return w;
}
function guess(name) {
  const n = String(name || "").toLowerCase();
  return /kick|\bbd\b|bass ?drum/.test(n) ? 0 : /snare|\bsd\b|clap|rim/.test(n) ? 1 : /hat|\bhh\b|\bch\b|\boh\b|cym|ride|shak/.test(n) ? 2 : /bass|sub|acid|303/.test(n) ? 4 : /tom|perc|cow|conga|bell|block|zap|blip|click|clave/.test(n) ? 3 : -1;
}
function songOf(j) {                                                  // { name, bpm, pads: [{name, voice}], parts: [{label, hits by pad}] }, or null: no song in it
  const s = j && (j.song && !Array.isArray(j.song) ? j.song : j.app === "thunder-song" || (Array.isArray(j.phrases) && Array.isArray(j.song)) ? j : null), kit = j && (j.kit || (Array.isArray(j.voices) && j.app === "thunder" ? j : Array.isArray(j.kits) && j.kits[0] ? j.kits[0].kit : null));
  const pads = kit && Array.isArray(kit.voices) ? kit.voices.map((v, i) => ({ name: v && v.name || "Pad " + (i + 1), voice: v })) : [];
  if (!s || !Array.isArray(s.song)) return pads.length ? { name: kit.name || "Kit", bpm: 0, pads, parts: [] } : null;
  const parts = [], lpb = num(s.lpb, 4), slots = Math.max(16, pads.length), len = p => clamp(num(s.plen && s.plen[p], num(s.dlen, 16)), 1, 32), padOf = i => { const x = s.insts && s.insts[i]; return x && Number.isFinite(x.pad) ? x.pad : i % slots; };
  s.song.forEach((line, y) => {
    if (!Array.isArray(line)) return;
    const part = { y, len: 0, rate: 3, swing: clamp(Math.round(2 * (num(s.swing, 50) - 50)), 0, 60), hits: {} };
    line.slice(0, line.length > 16 ? line.length - 1 : line.length).forEach((c, t) => {
      const chain = c >= 0 && s.chains && s.chains[c]; if (!Array.isArray(chain)) return;
      let at = 0, inst = t;
      for (const link of chain) {
        const [p, tr] = Array.isArray(link) ? link : [link, 0], ph = p >= 0 && s.phrases && s.phrases[p]; if (!(p >= 0)) continue;
        const L = len(p), r = num(s.plpb && s.plpb[p], 0) || lpb;
        part.rate = RATE.reduce((a, x, i) => Math.abs(x - r) < Math.abs(RATE[a] - r) ? i : a, 0);
        for (let i = 0; i < L && at + i < 64; i++) {
          const q = Array.isArray(ph) && ph[i]; if (!Array.isArray(q)) continue;
          if (q[5] >= 0) inst = q[5];
          if (!(q[0] >= 0 && q[0] < 120)) continue;
          const g = q[4] >= 0 ? (q[4] / 255) ** 2 : 0.78, h = { hard: g < 0.6 ? 1 : g < 0.9 ? 2 : 3, hits: 1, chance: 8, note: q[0] - 48 + num(tr, 0), locks: {} };
          if (g <= 0) continue;
          for (let c = 6; c + 1 < q.length; c += 2) {
            const v = num(q[c + 1], 0);
            if (q[c] === CMD.MUL && (v & 15) >= 2) h.hits = clamp(v & 15, 1, 8); else if (q[c] === CMD.RET && v & 15) h.hits = clamp(Math.round(num(s.ticks, 6) / (v & 15)), 1, 8);
            else if (q[c] === CMD.CHA) h.chance = clamp(Math.round(8 * v / 255), 1, 8); else if (q[c] === CMD.CND) { const w = [14, 15, 0, 0, 0, 0, 12, 13][v & 15]; if (w) h.locks[K.WHEN] = w; }
            else if (q[c] === CMD.NTH) { const X = v >> 4 || 1, Y = ((v & 15 || 1) - 1) % X + 1, w = WHEN.findIndex(a => a && a[0] === X && a[1] === Y); if (w > 0) h.locks[K.WHEN] = w; }
            else if (q[c] === CMD.PIT) h.pit = i8(v);
          }
          const pd = padOf(inst); (part.hits[pd] = part.hits[pd] || {})[at + i] = h;
        }
        at += L; if (at >= 64) break;
      }
      part.len = Math.max(part.len, Math.min(64, at));
    });
    const key = JSON.stringify([part.len, part.rate, part.hits]), used = Object.keys(part.hits).length;
    if (used && !parts.some(x => x.key === key)) parts.push({ ...part, key });
  });
  return { name: s.name || "Song", bpm: num(s.bpm, 120), pads, parts };
}
function beatOf(part, take, pads, sounds) {                                    // take: a pad for each lane, -1 none
  const t = { len: part.len, rate: part.rate, swing: part.swing, lanes: LANES.map(() => Array(64).fill(null)) };
  take.forEach((pd, n) => { const h = part.hits[pd]; if (!h) return;
    const w = pads[pd] && heard(pads[pd].voice), root = n === 4 ? Math.round(69 + 12 * Math.log2((w && w.body > 0.05 ? w.f : C2) / 440)) : 0;
    for (const [i, s] of Object.entries(h)) {
      const o = { hard: s.hard, hits: s.hits, chance: s.chance, note: 0, locks: { ...s.locks } }, st = s.note + (s.pit || 0);
      if (n === 4) { let m = root + st; while (m < 17) m += 12; while (m > 67) m -= 12; o.note = m; } else if (st) o.locks[K.TUNE] = clamp(sounds.drums[n].knob[K.TUNE] + Math.round(st / 0.12), -100, 100);
      t.lanes[n][i] = o;
    } });
  return t;
}
function soundsOf(take, pads, now) {                                   // the FM-1's drums as they are, but for the lanes that have a pad they can play
  const s = structuredClone(now), done = [], not = [];
  take.forEach((pd, n) => { if (pd < 0 || !pads[pd]) return;
    const w = heard(pads[pd].voice); if (!w) { not.push(LANES[n]); return; }
    done.push(LANES[n]);
    if (n < 4) { const b = fit(w, n); s.drums[n] = { kit: b.kit, knob: b.knob }; return; }
    s.bass.punch = clamp(Math.round((w.sweep - 1) / 0.045), 0, 100); s.bass.decay = clamp(Math.round(50 * Math.log2(w.bodyt / 0.9)), -100, 100); s.bass.drive = clamp(Math.round(20 * Math.log2(Math.max(0.2, w.drive > 1.01 ? w.drive : 0.9) / 0.2)), 0, 100); s.bass.level = clamp(Math.round(50 * Math.log2(w.level / 0.62)), -100, 100);
    s.bass.pitch = clamp(Math.round(69 + 12 * Math.log2(w.f / 440)), 17, 67); });
  return { sounds: s, done, not };
}
return { kitsOf, LANES, K, beatFrom, beatTo, soundsFrom, soundsTo, project, kitTo, songOf, beatOf, soundsOf, guess, voice, fit, heard, pack, unpack };
})();
if (typeof module !== "undefined") module.exports = DR;
