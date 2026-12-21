# pump: handover

The pick-up doc: where things stand, what is verified and what is not, and what is open. Conventions and the layout
are in [DEVELOPING.md](DEVELOPING.md) and the plan is in [ROADMAP.md](ROADMAP.md); this file does not repeat them.
Last updated 2026-12-21 (pump VINTAGE; before it 2026-12-18: pump SUB; before it 2026-12-17: pump CHIP; before it 2026-12-10: pump MIST; pump VAULT; pump BLUR; before them 2026-11-08: pump STRETCH; before it 2026-11-02: pump STRIP; pump MASTER; pump ROOM PHONE MIC; before it: ACID, X0X, GLOSS; pump ROOM, GUI pass, COIL modulation, LIFE sound, AU crash fix).

## State

- 58 plugins (effects, mastering, instruments, and ROOM room correction), VST3 + CLAP everywhere, AU on macOS. All build on macOS with
  `make -C plugins/<name> MACOS=true` (serial per plugin, see "Build gotchas").
- CI (`.github/workflows/build.yml`) builds Windows x64 (MinGW cross-compile), macOS universal, Linux, runs the DSP
  tests and the licence-boundary check, and refreshes the `latest` pre-release on every push to `main`.
- Windows and macOS builds for testing come from that `latest` release, not from this machine.

## Licences (do not blur these)

- pump's own code is (c) wake, all rights reserved ([LICENSE](../LICENSE)). `PumpPlugin::getLicense()` returns
  "All rights reserved (c) wake".
- **MACHINE is GPL-3.0-only**, together with the pump code compiled into it, because it is built on GPL drum machine
  firmware ([plugins/machine/NOTICE.md](../plugins/machine/NOTICE.md)). It overrides `getLicense()`. The grant covers
  MACHINE only.
- `tools/check-licence-boundary.sh` (CI step and `make licence-check`, also run by `make tests`) fails if anything in
  `common/` or another plugin includes, links or builds MACHINE code, or if another plugin overrides `getLicense()`.
  It ignores comments that merely mention MACHINE. Negative-tested against six injected violations.
- DPF prints `Unknown license string 'All rights reserved (c) wake'` while generating the AU plist. Harmless: DPF only
  knows SPDX names, "Proprietary" hit the same warning, and the string is not written into the plist.

## pump VINTAGE, vintage sampler (2026-12-21)

**What.** `plugins/vintage` (id `pmVS`, CLAP `com.wake.pump.vintage`, manila accent with a teal blue complement, 900x400 window, no latency): a
port of Thunder Plus's `vsamp` effect (VSMP, id 103) with the same DSP and neutral model names (this repo names no third-party
products). Per channel: DRIVE into the converter -> the model's 2-pole anti-alias low-pass (or none) -> clip (hard, or tanh for `12-BIT 40K SOFT`)
-> sample and hold at model rate x RATE with quantising (linear, or the 8-bit companded curve) -> FILTER (0 raw, else 24 dB/oct) -> hiss and 60 Hz
hum -> DC block -> MIX, then the plugin's own OUTPUT. 8 parameters, 14 presets (Default, Thunder Plus's nine renamed, four new ones).

**Where.** `VintageEngine.hpp`: `Core::process(L, R, n, CoreParams)` is the port, in Thunder Plus's units (drive and filter 0-255, rate 0.25-1,
noise and mix 0-1); `Engine` is the plugin's side (blocks of at most 128, DRIVE / MIX / OUTPUT ramped over 20 ms a block at a time).
`VintageParams.hpp` has the models and the mapping from the parameters (dB and %) to the core's values: the defaults and the ported presets give
the original's numbers exactly. Web build: type 28 (`wasm/fx/vintage.cpp`). `tests/test_vintage.cpp`; registered in `tests/test_presets.cpp`,
`tests/wasm_wrapper.cpp`, `Makefile` (`SAN_TESTS`).

**Kept from the original, though they look odd.** One noise generator runs the left block, then the right. The hum's phase advances on the left
only, so the right channel's "hum" is a step per block, a coarse 60 Hz staircase at 128 samples. Negative DRIVE is not compensated (it lowers the
level by up to 12 dB). DRIVE's top step is 255, +11.9 dB. Changing MODEL, FILTER or RATE redesigns the filters without clearing them and is not
crossfaded. Changing any of these would change the sound against Thunder Plus: ask the owner first.

**Thunder Plus.** It already has this effect natively as VSMP, so when its pump wasm bundle is next updated the pump `vintage` type should stay
hidden in its effect list, like FLEX.

**Verified (Linux).** `make -C plugins/vintage jack vst3 clap` builds with the UI; screenshots of the window in both themes (`tools/shot.sh`, the
test mix playing); `test_vintage`, `test_presets` and `wasm_wrapper` pass. Against the original JavaScript run in node on 4 s of the test mix (all 8 models,
five settings each, 44.1 / 48 / 96 kHz, blocks of 128 / 512 / 4096): bit-identical at -O2; with the plugin's fast-math flags 10 of 15.4 million
samples differ, by 7e-9.

**Not verified / open.** Not heard, and not tried in a DAW. The models' filters, drive and noise are Thunder Plus's, set by ear there, not measured.
macOS and Windows builds and AU not run; the wasm build itself not run (no wasi-sdk). The four presets under MORE are set by reasoning, not by ear.

## pump SUB, subharmonic synth (2026-12-18)

**What.** `plugins/sub` (id `pmSB`, CLAP `com.wake.pump.sub`, butter accent with a violet complement in `common/ui/Theme.hpp`, 820x440 window, no
latency): a stereo effect that adds a mono synthesized sub under the input. Detector: L+R summed, high-passed at RANGE LOW (12 dB/oct) and
low-passed at RANGE HIGH (24 dB/oct), 30-300 Hz; an ATTACK / RELEASE peak follower; a GATE (hysteresis 3 dB, the gain follows in 4 / 30 ms; OFF at
-80 dB). Three generators always run and are crossfaded by MODE (8 ms), so a mode or octave switch never clicks: **DIVIDE** (a Schmitt trigger on the
band, its hysteresis 15 % of a fast envelope, clocks a flip-flop: a square at 1/2 the pitch, a second flip-flop at 1/4; SHAPE is a 4-pole low-pass
that follows the sub's own measured pitch, 0 = the raw square, 100 = nearly a sine), **TRACK** (`pitch::Tracker` on the band at a 4 kHz analysis
rate, 28-400 Hz; sines at 1/2 and 1/4 of the pitch, glided in the log domain, last pitch held 250 ms through unvoiced bits then a 10 ms fade; SHAPE
100 = sine, 0 = triangle) and **HIT** (an onset: a 0.4 ms envelope over 2.2 x a 40 ms one, above GATE, 30 ms refractory; a sine at NOTE (A0-C4)
starting PUNCH x 2.5 octaves higher and falling over PUNCH TIME, exponential DECAY to -60 dB; the level is the band's peak over the next 4 ms, mapped so
that anything over the gate sounds at -12 dB or more and -24 dBFS up is full; a retrigger on a sounding voice keeps the phase and ramps the level,
from silence it starts at phase 0). OCTAVE -1, -2 or BOTH is a pair of smoothed gains. DRIVE is `satCurve(Warm)` on each generator's unit-size wave
(before its level, so the sound is the same at any input level), with a gain that keeps a unit sine's RMS; then DC block, TONE (2-pole low-pass,
40-400 Hz), SUB level; DRY level (OFF at -60 dB) and DRY LOW CUT (24 dB/oct, OFF at 20 Hz, faded in and out). 12 presets, 19 parameters
(append-only, `tests/data/param_ids.txt` updated). The "Sub Synth" kind label is short so the shared header fits 820 px.

**Where.** `plugins/sub/` (`SubEngine.hpp`, `SubParams.hpp`, `PluginSub.hpp/.cpp`, `UISub.cpp`, `DistrhoPluginInfo.h`); `tests/test_sub.cpp`; registered in
`tests/test_presets.cpp`, `tests/wasm_wrapper.cpp`, `Makefile` (`SAN_TESTS`), `README.md`, `docs/ROADMAP.md`, `docs/INSTALL-windows.txt`. Web build: type 27
(appended after WARBLE; `wasm/fx/sub.cpp`, `wasm/pump_wasm.cpp`, `wasm/pump_meta.cpp`, `wasm/build.sh`), run through `PluginSub.hpp` itself, so there
is no `SubDsp.hpp` (like WARBLE). No parity test: tests/parity.cpp covers only the nine mastering engines.

**Decisions.** SHAPE means "roundness" in both modes (100 = sine). NOTE is a choice parameter (names A0-C4 in hosts too). DIVIDE is level-trimmed
by 0.75 so it lands about -2 dB under a sine of the same size. The detector's HIT level is not the input's level (a clicky input gives a quiet
band): see the mapping above. The generator dials in the window are four slots that rebind to the mode's parameters.

**Verified (Linux).** `make -C plugins/sub jack vst3 clap` build with the UI; `build/tests/test_sub` passes (parameter table, presets, silence, DIVIDE and
TRACK at -1 / -2 / BOTH on a 100 Hz sine, SHAPE, glide, a gap, HIT on a click train and a kick burst, retriggers, the gate, no clicks on mode / octave
switches, DRY LOW CUT, mono sub, DRIVE level, SUB level, random fuzz, 40 s of silence, bypass), also under ASan + UBSan; `test_presets` and
`wasm_wrapper` pass; screenshots of the window in both themes (`tools/shot.sh`, the test mix playing). CPU at 48 kHz, one core: 0.7-0.8 % (all three
generators always run).

**Not verified / open.** Not heard through speakers or on real bass material (the tests use sines, click trains and the test mix); TRACK's tracker lags
about 36 ms behind a note's start (its window holds two periods of 28 Hz) and may octave-slip on a bass with strong harmonics under 300 Hz; HIT's
threshold behaviour on real kicks (gate default -55 dB) needs listening. macOS and Windows builds not run; the wasm build itself not run (no wasi-sdk
here: the effect compiles natively through the wrapper test only); AU not built. The preset values are set by reasoning, not by ear.

## pump CHIP, FM chip synth (2026-12-17)

**What.** `plugins/chip` (id `pmCI`, CLAP `com.wake.pump.chip`, jade accent in `common/ui/Theme.hpp`, 1000x620 window): ONE chip per instance,
polyphonic over its real channels (free channel, then the one releasing longest, then the oldest held note is stolen; same note again
reuses its channel; chip LFO shared). Chips: Nuked OPL3 / OPN2 / OPM and ymfm OPL, OPL2, OPL3, OPLL, OPN, OPNA, OPNB, OPN2, YM3438, OPM, OPZ.
Chain: chip at its native rate -> DAC model (YAC512 / YM3012 / YM3016, float DAC with floor-truncating shift 0..6, Nuked OPN2's YM2612 /
YM3438 ladder, or Clean) -> 96-tap Kaiser sinc resampler (port of Thunder Plus's chip_resample.h) -> gain, soft limit, SafetyLimiter.
Pages: OPL operators, OPN 4-op, OPM, OPLL instrument picker. 37 presets (OPL 8, OPLL 8, OPN 8, OPM 9, NUKED 3 + Default). Params
are append-only (169; `tests/data/param_ids.txt` updated). Written over the Thunder Plus chip engine (`ChipLive`) read from branch beta-chip-live.

**Where.** `plugins/chip/` (`ChipEngine.hpp` voices/registers/resampler, `ChipYmfm.cpp` + `Ymfm_*.cpp` ymfm backends, `ChipNuked.hpp` library
loader, `nuked/` the three wrappers, `ChipParams.hpp`, `ChipDsp.hpp` shared with the web build, `UIChip.cpp`); sources in `third_party/`
(`PINS.md` has the pins and sha256 of every file; `tests/test_chip.cpp` checks them); `tests/test_chip.cpp`; web: `wasm/pump_synth.cpp`
(`SynthChip`), `wasm/pump_meta.cpp`, `wasm/build.sh`, parity test `build/tests/parity_chip` (all 38 settings identical).

**Licensing.** ymfm (BSD-3) is compiled into the plugin. The Nuked cores (LGPL-2.1+) are NOT linked in: each is its own shared library
(`libpump_nuked_{opl3,opn2,opm}` .so / .dylib / .dll) loaded at start (env `PUMP_CHIP_NUKED_DIR` if absolute, then beside the binary, mac `Contents/Frameworks`; absolute paths only, no parent folders; OPN2 interface version 2, OPL3 / OPM 1).
A missing library = silent chip + a message in the window. Placement: VST3 on every OS (and the mac .clap / .component) carries them inside the
bundle; Windows / Linux CLAP is a single file, so the libraries sit BESIDE it in `bin/` (CI copies them into the zips). Notices in
THIRD_PARTY_NOTICES.md; `tools/check-licence-boundary.sh` rule 3 keeps Nuked sources out of everything but `plugins/chip/nuked/`. The Thunder Plus
wasm has ymfm only (`PUMP_CHIP_NO_NUKED`): a Nuked chip plays as its ymfm twin there.

**Review fixes (2026-12-17, PR #22).** CI: every synth parity binary links the ymfm objects (wasm/pump_synth.cpp builds SynthChip). Resampler phase clamp; OPZ key-off selects the channel (0x08) and live edits keep the key bit; each ymfm backend owns its interface (built before its chip) and is reset in place on reset; OPL3 operator map refreshed when 0x104/0x105 are written; Nuked libraries load under `std::call_once`, from the documented folders only (no system search path), wide paths on Windows; standalone gets the libraries too (`nuked-jack`); OPL2 wave display; pin test fails on an unhashable file; release folders carry the LGPL text and the Nuked source (`tools/package-nuked-source.sh`). **Second review round (17 Dec):** `pump-macos.pkg` and `pump-install.ps1` carry the LGPL text and the Nuked source too; Nuked OPN2's chip type is per instance (`ym3438_t::chip_type`, local patch, no globals) and ymfm_opz.cpp's negative left shifts are multiplications (both marked in the files, recorded in `third_party/PINS.md`); `Backend::reset()` of the ymfm chips allocates nothing (`powerOn()` in ChipYmfm.cpp restores the registers from a copy taken after construction + the engine's constructor state; test_chip checks reset == fresh chip and zero allocations); `plugins/chip/nuked/Makefile.libs` builds the three Nuked libraries with make and a C compiler only, and the packaged source uses it.

**Verified (Linux).** `make -C plugins/chip vst3 clap jack` build with the UI; `build/tests/test_chip` (14 chips: sound, pitch, release,
stealing, DAC modes, 37 presets, state round trip, random fuzz, level -19..-20 dBFS RMS chord, pins) and `test_presets`, `parity_chip` pass. CPU at 48 kHz,
one voice, ms per second of audio: Nuked OPL3 36, OPN2 80, OPM 273 (heavy); ymfm 9-24. Screenshots from `tools/shot.sh`.

**Not verified / open.**
- macOS and Windows builds not run (Makefile rules for .dylib / .dll written, not built); wasm not built (no wasi-sdk here; compiled natively only).
- Windows installer (`installer/windows/pump-install.ps1`): now also copies `pump_nuked_*.dll` beside the CLAP and puts the LGPL text + Nuked source in `Common Files\pump-CHIP-nuked` (17 Dec); not yet run on Windows. The macOS .pkg's new `pump-lgpl.pkg` (installs to /Library/Application Support/pump) is not run either (CI only).
- Multi-timbral not done. Shared modulation matrix not used (only COIL has one; TABLE its own).
- Nuked OPN2 / OPM writes cost chip time (frames flushed): a faint tick is possible. Nuked OPM is heavy.
- Preset patches are hand-written from datasheet values, not auditioned by ear. OPZ waves partly guessed by ymfm. Output is mono (L = R).
- No latency reported for the resampler (96 taps, ~1 ms). Audio-thread paths: `ChipEngine.hpp` (`process`, `advance`, `mix`, voice / register writes), `ChipYmfm.cpp`, `ChipNuked.hpp` backends, `nuked/*.c`.

## ORBIT note-on click (2026-12-10)

With the cutoff fully open ORBIT clicked on notes. Cause: a key struck again on a sounding voice (a retrigger, a stolen voice, a mono / legato-off note) reset the chaotic state to the calibration's start point while the amp envelope was still up, a step of up to 27 times the normal sample-to-sample movement that a low cutoff hides; a fresh voice with a very fast attack also opened on the orbit's first value, and a new velocity stepped the voice gain.

- Fix in `plugins/orbit/OrbitEngine.hpp`: a voice that still sounds (amp level above 0.001) keeps its orbit and only retunes; a voice that starts from silence fades in over 2 ms (smoothstep); the velocity gain glides over 2 ms.
- Test: `tests/test_orbit.cpp` "note-on clicks (cutoff fully open)": fresh, retrigger, steal and mono retrigger across all six systems, three CHAOS values, attacks of 0.5 and 4 ms; fails before the fix (4x, 27x, 12x, 27x), passes after (at most 1.4x the sustained sound's own jump).
- The other synths (POLY, MONO, GLOSS, FREEZE, TABLE, ZIP, PHASE, PRISM, TRACT, VECTOR, WOB, ACID) only reset oscillator state when the voice was silent, so they do not share this bug. A hard `Kill` (all-sound-off) still cuts instantly in all of them.

## pump TUNE, stereo harmonizer (2026-12-10)

TUNE summed L+R to mono for tracking and PSOLA and played the re-pitched mono lead dead centre, so a stereo track
collapsed to mono. Two parameters, appended at the end (indices 33 and 34; `tests/data/param_ids.txt` updated, no session
version bump: the defaults reproduce the old sound bit for bit, so an old session loads as it was):
- `lead_mode` (LEAD SOURCE: Corrected | Dry stereo, default Corrected). Dry stereo plays the input's own L and R, each
  delayed by exactly `Engine::latency()` (the latency reported to the host; a per-channel ring in `TuneEngine.hpp`,
  resized with the range), in place of the corrected mono lead. LEAD level still scales it; the lead is not pitch
  corrected in this mode (the harmonies still follow the tracked, corrected pitch). The harmonies are PSOLA grains, so
  their phase against the dry lead is within a pitch period (the marks sit on waveform peaks), the same as the corrected
  lead's: the dry lead is aligned to the reported latency, not to a grain.
- `harm_width` (WIDTH 0-200 %, default 100): scales every harmony's pan before the clamp (0 = all centred).
UI: a CORR / DRY switch on the OUTPUT panel's caption line and a WIDTH dial in the free corner (OUTPUT moved right);
the window is the same size. Presets: "Stereo thirds", "Wide octaves" (HARMONY group). Tests: `test_tune` "Stereo lead
and harmony width" (dry stereo = the input delayed by the latency with zero error per channel, L and R kept apart, lead
level, corrected lead still mono and centred, width 0 / 100 / 200 and the clamp, finite).

## pump BLUR, spectral delay (2026-12-10)

`plugins/blur`: an STFT (sqrt-Hann, 75 % overlap, hop N/4, latency N, five sizes 512 .. 8192 at 44.1 / 48 kHz, doubled from 88.2 kHz
and quadrupled from 176.4 kHz as in HUSH) with a delay line of complex frames for every bin. `BlurEngine.hpp` (DSP, framework-free),
`BlurParams.hpp` (23 parameters, 13 presets), `PluginBlur.*`, `UIBlur.cpp` (888 x 404, indigo with saffron curves: Accent `blur`).

How it works: bin k of the output frame is bin k of the frame written d_k hops ago. A frame of the delayed signal is exactly the STFT
of that signal, so whole-hop delays are coherent (the first repeat is the input delayed by whole hops, sample for sample). d_k = TIME x
the SHAPE curve (`curveAt`: Flat, Tilt, Scatter from a seeded hash of the bin's frequency so the same seed gives the same delays at every
size, Steps, Zigzag) x the WIDTH factor, at least one hop; each bin's d slews towards its target frame by frame and a change of the
rounded index crossfades two reads, so TIME / SHAPE / WIDTH changes glide (a glide is a Doppler, like a tape delay). The loop: the read
value x (FEEDBACK x FB TILT x DAMP; FREEZE takes it to 1 and fades the input out over 50 ms), then SHIFT (a phase vocoder: each bin's true
frequency from its frame-to-frame phase, moved to the bin nearest k x ratio, the output phase accumulated; peak wins when bins collide),
BLUR (one-pole on the magnitudes), PHASE (Keep; Drift: a random walk of 0.35 rad a frame; Random: a new phase every pass, with 1.6x to make
up what the overlap-add of unrelated phases takes), a soft limit per bin (knee 0.4 N, ceiling 0.9 N) and a limit on the loop's whole energy
(its rms stays under 0.3 full scale): 110 % self-oscillates but is bounded. The wet is soft-clipped past +-2 towards +-4. Everything is
allocated in `prepare()`; the five sizes share one delay-line store sized for 4 s at the longest. A size switch fades out, switches,
fades back in, and fades the input in over 30 ms (the lines start empty).

Design decisions: (1) BLUR, PHASE and SHIFT act on the repeats (the loop), as asked; with FEEDBACK 0 they do nothing. (2) The shortest
delay is one hop, so at FFT 8192 the shortest TIME is 43 ms (the window shows the effective delay). (3) MIX is a plain crossfade of the
latency-aligned dry and the wet (like HUSH); the wet has no direct sound, only the delayed one, and outside LOW..HIGH the wet carries the
input (PASS) so the part outside the range is unchanged at any MIX. (4) The scatter seed is the "seed" state, never a host parameter. (5)
Not in the wasm build.

Verified: `tests/test_blur.cpp` (the table; the latency is where the dry comes out at every size and at 44.1 / 48 / 96 / 192 kHz; MIX 0 is the
aligned input exactly, any block size; an impulse returns at TIME in whole hops in every size and rate, level 1.0000; the shortest
and longest times; each shape puts a frequency at the delay its curve says, tilt both ways, steps, zigzag, scatter spread and seeds;
FEEDBACK 50 % is -6.0 dB a repeat and 100 % keeps its level; FB TILT and DAMP; 110 % with SHIFT +-12, every PHASE, BLUR, shape and size is
finite and under +4; FREEZE holds a texture for 10 s and lets go, with no click; SHIFT +-12 is an octave; PHASE Random washes; LOW / HIGH
with PASS and MUTE; WIDTH; blocks of 1 to 4096 render the same samples; silence in is silence out; sweeps of TIME, SYNC, SHAPE, FEEDBACK,
SHIFT, WIDTH / LOW / HIGH, FREEZE / BLUR / PHASE and FFT size switches are finite and click-free; 20 s of random settings; every preset on
the test mix; ASan + UBSan clean (`blur` is in `SAN_TESTS`). About 4 ms of CPU per 100 ms of audio at 48 kHz with everything on.

**Not yet:** heard in a host (the owner should try "Scattered Shimmer", "Frozen Pad", "Stepped Rhythm" and "Runaway" and say what to
change); the macOS and Windows builds come from CI.
## pump MIST, chorus haze (2026-12-10)

`plugins/mist`: an immersive chorus layer. A bank of eight chorus voices (9 .. 29 ms times the scale factor, swept by a
slow sine plus a smooth random drift each, at its own rate and phase, read from the left or right input line and placed
across the stereo field) feeds a phaser and dispersion chain (six swept first-order all-passes, whose sum with the input
gives the notches, and four Schroeder all-passes of 1.7 .. 6.1 ms whose delays drift) and, from there, two diffusing
all-passes and an eight-line feedback delay network (a Hadamard matrix, lines of 23 .. 84 ms times the scale factor,
each modulated by its own sine and drift). RESONANCE feeds the chain back to the chorus lines. `MistEngine.hpp` (DSP),
`MistParams.hpp` (15 parameters, 19 presets), `PluginMist.*`, `UIMist.cpp` (900 x 448). Not in the wasm build.

Decisions: DECAY is the time to -60 dB (50 ms .. 60 s, INF = 10 minutes: a lossless loop would grow for ever under a
sustained input, so INF keeps a tiny loss); the network's input is scaled by the loop's loss (sqrt(1 - g^2)), so the
level is the same at any DECAY, and the network's share of the wash rises with DECAY (nothing at 50 ms: the chorus alone).
SCALE (0..100 %) is a factor of 0.15 .. 3 on the network and its 0.6th power on the voices, and glides over 0.25 s so a
moved SCALE slides like tape. DENSITY fades the voices in from two (a wide pair) to eight and raises the diffusers.
SPREAD is the voices' pan, the L/R mixing of the network's lines (even / odd lines in, M +- S out) and the offsets of the
phaser LFO and the dispersive delays: at 0 a mono source gives identical channels. MOTION sets the rate (0.03 .. 2.4 Hz)
and the depth together; with SYNC the rate is the division of the host tempo (all LFOs at one rate, phase-locked to the
song position while the host plays) and MOTION is the depth only. FREEZE closes the input, sets every loop gain to 1,
opens the damping and mutes the live chorus (the wash held is the network's alone). LOW CUT is a 12 dB/oct high-pass on the
wet path; at 20 Hz it is a DC blocker, still running. MIX is SPRING's (dry full up to 50 %, wet full from 50 %; 0 passes
the dry exactly at OUTPUT 0 dB). Bounded by a soft limit (slope 1 to the knee, asymptote 2) in the chorus feedback and in every network
line, and by a limiter on the wet path (clean below 2, at most 4); non-finite state resets. The loop damping (1.8 .. 18 kHz
by TONE) makes the measured -60 dB time about 0.83 of DECAY (the test accepts 0.6 .. 1.5).

Verified: `tests/test_mist.cpp` (table and 19 presets; silence in, silence out at the extremes; MIX 0 with OUTPUT at 0 dB is the input exactly,
also with every other setting turned up; no latency; full-scale noise at the maximum, with FREEZE and with INF on 40 s of
noise: bounded, finite, no denormals, the level settling; 60 s of random settings changed every 512 samples and NaN /
infinity input; mono and stereo input, SPREAD 0 gives identical channels, SPREAD 100 a correlation of about 0; the
correlation falls with each step of SPREAD; the time to -60 dB (Schroeder, from 60 ms) follows DECAY 0.5 .. 8 s and holds at
SCALE 10 / 80 and at 44.1 / 96 / 192 kHz; the level stays within about -5 .. 0 dB of the input over DECAY, DENSITY, SCALE and
DISPERSE; SCALE lengthens the build-up and a SCALE sweep has no jump; DISPERSE smears an impulse (peak-to-energy 0.51 to
0.04); MOTION moves a held tone; the SYNC rate is the division at the host tempo and two synced runs 4 bars apart match;
FREEZE holds and closes the input; LOW CUT; TONE; blocks of 1 .. 4096 render the same samples; 22.05 .. 192 kHz and a
sample-rate change on a running engine; every preset finite and 0 dB to +2 dB of a noise input; about 2.8 % of one core at
48 kHz with the dense settings); ASan + UBSan clean (`mist` is in `SAN_TESTS`). The window was screenshotted in both themes
with `tools/shot.sh`.

**Known limit:** a frozen wash slowly loses its highest frequencies: the modulated lines are read through a cubic interpolator, a mild low-pass at fractional delays, which each recirculation repeats (the loop gain and damping are at unity).

**Not yet:** heard in a host (nobody has listened to it here: the owner should try "Silk Chorus", "Dusk Plate", "Endless
Mist" and "Slow Swirl" on a pad, a guitar and a full mix, and say what to change: the level trims, the DENSITY range, how
far RESONANCE can go); the VST3 / CLAP / AU builds were made on Linux only (the standalone was run); macOS and Windows
builds come from CI.

## pump VAULT, convolution reverb (2026-12-10)

`plugins/vault`: a convolution reverb with no latency. `VaultConv.hpp` is the convolver: a 128-tap direct FIR head, then five
FFT stages (blocks 64, 256, 1024, 4096, 16384; each starts at lag 2B, so a stage has a whole block to compute and its work is
spread over 64-sample ticks: no single call does a big FFT), true stereo (2 x 2), up to 20 s (at most 2^21 taps: 11 s at
192 kHz). A response change crossfades per stage (each stage swaps at its own block edge and fades over max(B, 2048)
samples; the input history is shared, so the new response sounds as if it had always been loaded). `VaultIr.hpp` reads WAV
and AIFF / AIFF-C (1, 2 or 4 channels; 4 = L>L, L>R, R>L, R>R), resamples, and shapes (STRETCH by resampling, START,
LENGTH, REVERSE, ATTACK, DECAY, cuts, TILT, then a fixed energy), and makes the window's pictures. `VaultLibrary.hpp` renders
the 32 built-in spaces deterministically at the host rate (banded noise with per-band decay, early reflections, modes, combs,
a dispersive spring loop, a tone swarm): no recordings anywhere. `VaultEngine.hpp`: the effect (PRE-DELAY, FREEZE, MOD, GATE,
DUCK, WIDTH, MIX) and `IrManager`, the response thread (polls the shaping parameters' atomics, waits for them to settle,
builds, hands over; the audio thread takes no lock). The file is the state `ir`; a missing or damaged file leaves the
LIBRARY space in use and the window says why. 24 parameters, 19 presets, 900 x 524. Accent: fern (0x74E85F), the response in raspberry.

Decisions: width, pre-delay, mod, freeze, gate and duck run on the output rather than in the response (same result, instant);
the cuts and tilt are in the response so the pictures show them. Drag-and-drop of files is not offered (no other pump plugin
has it: DPF here has no drop event); LOAD and < > do it.
Verified: `tests/test_vault.cpp` (direct form reference for mono / stereo / true stereo up to 40000 taps; unit arrivals at every
stage edge up to lag 150000 land exactly; no discontinuity across response changes in every stage; MIX 0 bit exact; shapes;
WAV / AIFF; fallbacks; any block size gives the same samples; GATE, DUCK, FREEZE, MOD, PRE-DELAY and sync; sweeps with NaN
input and the response thread; in `SAN_TESTS`). About 2-3 % of one core for a 10 s stereo response at 48 kHz.
Not yet: heard in a host; macOS / Windows builds come from CI; not in the wasm build.

## pump STRETCH, extreme time stretch (2026-11-08)

`plugins/stretch`: the last 12 s recorded and read back 1.5 .. 50 times slower, phase-randomised (every bin keeps its
loudness and gets a random phase, Hann in and out, hop N/4, overlap-add), a port of Thunder Plus's Extreme stretch
(`chains/chains-worklet.js`, `XStretch`) with the same decisions: window 2048 .. 32768 samples, Tone tilt table, Freeze
(held copy, read point wandering +-N/16, 0.4 s crossfades), 1 s jump crossfade, waiting at the newest sound while it
reads silence (the same -90 dB test) and catching up at normal speed when sound comes, a jump when about 10 s behind,
the fixed xorshift seed, input sanitising (NaN / inf / |x| >= 8 are 0), wet-path guard, gliding Mix. Latency 0. Not in the
wasm build (Thunder Plus has its own). `StretchEngine.hpp` (DSP), `StretchParams.hpp` (7 parameters, 10 presets),
`PluginStretch.*`, `UIStretch.cpp` (900 x 470).

Differences from the web build, all on purpose: (1) pffft instead of the radix-2 `FFTR`. pffft cannot be split by pass,
so each work unit is one whole transform, a grab, a phase randomisation, an overlap-add or an 8192-bin slice of the
Tone table, and the units of a frame are spread over its hop (the web build's per-pass units are what `want =
ceil(left / blocks)` already did); no frame finishes late at any buffer size tested (32 to 2048). (2) From 88.2 kHz the
window sizes are doubled and from 176.4 kHz quadrupled, so times and the 12 s stay the same (44.1 / 48 kHz unchanged);
Mix's glide coefficient scales the same way. (3) Output gain; Tone is shown -100 .. 100 % and Mix 0 .. 100 % like the
other plugins (the engine takes -1 .. 1 and 0 .. 1); Stretch is the 0 .. 1 parameter, shown as x1.5 .. x50 in the window
(typing a number there means x; hosts show 0.00 .. 1.00). (4) A song start (stopped to playing, or the position jumping
back more than 0.05 quarter notes) and the JUMP key / J request a jump to the newest sound; with no host transport nothing
is requested. (5) A frame whose output would play a non-finite or |x| >= 64 value is dropped (that channel starts afresh).
(6) The window's recording picture is one peak per 20 ms column kept by the engine (atomics); no audio crosses to the UI
but that and the output ring for the Tone screen.

**Against the web build's code** (a scratch script extracts `XStretch`, `FFTR`, `hannWin`, `fxSafe` and `sinT` from the
worklet and renders the same 29 s input, music, a 5 s silence, a burst; the native engine renders the same file with the
same settings schedule; the comparison is of float output): five settings schedules (x10 window 2; x3 window 0; x50
window 4 with Tone; Freeze on and off with a restart; settings changed every 8 s) at 48 kHz, blocks of 128: the difference
is -127 .. -133 dB re the signal (rms; sample peak 1e-7), the 100 ms RMS envelope and the long-term spectrum (8192-point,
50 Hz .. 16 kHz) agree to 0.0000 dB (to 0.0008 / 0.002 dB before the parameters were rounded to float32 the way a plugin
parameter is: that rounding moves a read-head position across a half sample now and then). The same at 44.1 kHz with
64-sample blocks, 48 kHz with 1024-sample blocks, and 96 kHz against the web code with its sizes doubled: -133 dB. So the
level of the wash is the web build's (also checked directly: noise and tone washes within 0.5 dB of the input, every
window, 44.1 / 48 / 96 / 192 kHz).

Verified: `tests/test_stretch.cpp` (Mix 0 and bypass exact at 44.1 / 48 / 96 kHz; wash level on noise within 0.1 dB and on
a tone within 0.5 dB of the input in every window; a tone's pitch in every window at 44.1 / 48 / 96 kHz; a 0.4 s burst at
x4.3 and x12.3 lasts 1.8 and 5.0 s (x4.3 and x12.3 times 0.4 s = 1.7 and 4.9 s); Freeze holds a 500 Hz moment for 10 s
while the input is 2 kHz, un-freezing returns to the live tone; blocks of 64, 999 and 4096 render the same samples;
x50 jumps about every 10 s with no click at 44.1 / 48 / 96 kHz; after 20 s of silence the wash starts within 0.9 s even
in the longest window; the song-start / loop / JUMP requests; Tone +-100 % is +-18.4 dB between 4 kHz and 250 Hz (formula
18.1); 80 s of random settings, odd blocks, hot and NaN input finite at 44.1 / 48 / 96 kHz and the wash still right
afterwards; at most one unit of work in a block with a 64-sample buffer and window 32768 (largest single unit: one
transform, 184 us at 48 kHz, 344 us at 96 kHz with 65536; the buffer is 1333 / 667 us); ASan + UBSan clean (`stretch` is in
`SAN_TESTS`); the CLAP smoke test (`tools/clap_check.cpp`) passes at 44.1 / 48 / 96 kHz. About 4.6 ms of CPU per second of
audio at 48 kHz in the costliest window (2048), 20 ms with ASan.) The window was screenshotted in both themes (and frozen,
and with the short window) with `tools/shot.sh` and `tools/xdo.cpp` (keys F, J, 1, a drag on the recording).

**Not yet:** heard in a host (nobody has listened to it here; the owner should try "Slow wash", "Glass pad" and "Drone freeze"
on a pad, a vocal and a full mix, and say what to change); the VST3 / CLAP / AU builds were made on Linux only (CLAP
loaded by the smoke test; no VST3 validator here; macOS and Windows builds come from CI); `make tests` could not be run
as a whole here: the NAM core's Eigen submodule cannot be cloned (gitlab is blocked), so `test_amp` does not build; every
other test, the licence check and the parity tests were run one by one. 192 kHz is tested only briefly. At 96 kHz with a
64-sample buffer and the longest window one transform (65536 points) takes about half a buffer: pffft cannot split it.

## pump STRIP, channel strip (2026-11-02)

`plugins/strip`: one channel strip, eight consoles (MODEL): Clean, Class A '73, Console '79, Console '87, Discrete '70,
Valve '60, Studio '68, Broadcast '55 (generic names: no products are named anywhere). A model is a `Profile` in
`StripEngine.hpp`: preamp shaper (tanh / algebraic / op-amp rail / triode) with drive and bias, a transformer (low-end
flux saturation), HPF/LPF slopes, an EQ family (constant Q, proportional Q with shelf overshoot, inductor, passive
with the automatic boost-and-cut dip above a low boost, wide 6 dB/oct shelves), a compressor topology (clean FF, VCA,
hard VCA, feedback with thrust, diode bridge, opto with memory, variable-mu, limiter with linear-domain release) and a
fixed voicing (three small analog bands). COLOUR scales the preamp, transformer, voicing and the compressors'
distortion, never the user's own curves. The whole strip runs oversampled (1x/2x/4x, default 2x); model, order,
oversampling and the BELL switches fade out, switch and fade in (5 ms); EQ/gate/comp on-off cross-fade; filter values
glide (25 ms, `redesignFast` while moving, full matched design when settled). `buildBands`, `compStatic` and
`gateStatic` are shared with the window (curve, transfer graph).

Window (1140 x 600): model row + order + oversampling; EQ screen with the channel curve, the voicing alone (faint, in
the second colour), the output spectrum and draggable handles (bands: freq/gain, wheel = Q; HP/LP squares, off past
the edge); dynamics screen (transfer curve with the live detector level, IN / GATE / COMP / OUT meters); panels
input, filters, EQ, gate, compressor, output. Screenshotted light and dark here (Xvfb, GL headers made from the
Khronos registry as described below).

Verified: `tests/test_strip.cpp` (Clean flat nulls at 1x and on a passband tone at 2x/4x; every model's bands match
their analog curves within 0.11 dB; valve low boost dips above; proportional Q narrows with gain; Class A 2nd over
3rd, Console clean until pushed, COLOUR 0 clean; every compressor within 3 dB of its curve on a steady tone; gate and
expander range; auto gain holds; model/order switches don't click; random settings and hot input stay finite;
44.1/48/96 kHz; about 13-22 ms CPU per second of audio at 2x with everything on). Not yet: heard in a host, the wasm
build for Thunder Plus (the owner wants it in pump first).

## pump VOX: ENGINE Voice FX (2026-10-30)

The owner wanted gravelly, low electro vocals and robot voices without a vocoder or pitch correction, inside VOX.
New parameters (appended): `engine` (Vocoder / Voice FX; not automatable, a 10 ms fade-out, switch, fade-in in
PluginVox) and the `fx_*` set. `plugins/vox/VoxFx.hpp`: pitch::Tracker + TUNE's PSOLA (`tune::Psola`, included from
TuneEngine.hpp) for PITCH / FORMANT / SUB and ROBOT's MONO (shift = pitch + mono x (note - sung note), the note from
the last MIDI key held or NOTE, glided); GRIT (fry = the octave-down PSOLA voice with a peak-weighted blend, rasp =
band-passed noise times the voice's rectified high-passed waveform, rattle = smoothed-random AM, tube drive, tilt);
ROBOT ring / pitch-tuned comb / crush; CHARACTER filters (four presets: band limits, a peak, clip drive), stack
(octave voices from the same PSOLA), doubler (12 / 19 ms modulated), slap. Latency is always the PSOLA's (1155 samples
at 48 kHz) in Voice FX, so section switches never move time; with every section off it is the input delayed exactly.
The voice comes from the routing (input, sidechain, or right channel for Split). 12 factory presets in a VOICE FX
section. `tests/test_vox_fx.cpp`: null with sections off, pitch -5/-12/+7 within 0.25 st, formant moves the
centroid not the pitch, monotone holds a gliding voice on the note and on a MIDI note, fry puts energy at f0/2,
ring makes sidebands, random settings finite (ASan clean). Window screenshotted (both engines, both themes). Not
yet heard on a real voice: the owner should try "Electro gravel" and "Deep monster" and say what to change.

## pump CONVERT, the mastering converter (2026-10-30)

`convert/`: an Electron app (Mac universal, Windows x64) in MASTER's rainbow look. `engine.js` does everything that
matters (probe by parsing ffmpeg's own description, plan the jobs, build each ffmpeg command, write ID3 chunks into
WAV/AIFF by patching the file in place, run, verify by decoding again); `main.js` is the app (IPC, a few jobs at once,
cancel); `preload.js` the bridge; `app/` the window (opens with demo data in a plain browser: that is how it was
screenshotted). ffmpeg is not ours: `build.sh` fetches static builds (ffmpeg-static 5.2.0) per architecture into
`convert/ffmpeg/`, runs `test.mjs` against the one it ships, then packages. CI jobs `convert-app-mac/-windows`
(continue-on-error while new).

Verified here (Linux, the system ffmpeg 6.1 with soxr): `node convert/test.mjs`: every format and its tags read back
(UTF-16 in ID3, artwork in FLAC/MP3/AAC), 96->48 kHz level 0.001 dB and residue -141 dBFS (no aliasing of a 30 kHz
tone), 48->44.1 kHz flat at 20 kHz, 16-bit TPDF at its theoretical floor (-93.3 dB under a full-scale sine), a -90 dBFS
tone dithered without harmonics (undithered: the 3rd harmonic 20 dB up). The ffmpeg-static builds have no SoX
resampler: then ffmpeg's own with a 256-tap Kaiser filter (beta 16) is used, which measures the same (residue -152 /
-155 dBFS, flat to 0.0001 dB at 20 kHz; `PUMP_NO_SOXR=1 node convert/test.mjs` tests it here). Windows ffmpeg prints
CRLF: parseProbe strips it (the first CI run read no tags there). **Not yet run as an app** (no Electron here).

Known limit: AAC with artwork gets the iTunes tags only (ffmpeg's MP4 writer drops the cover when it writes freeform
tags, so ISRC and your own tags are left out of the .m4a when there is a cover). Writing the freeform atoms ourselves
would fix it.

## pump MASTER, auto mastering (2026-10-30)

`plugins/master`: LEARN measures the song (BS.1770 loudness, LRA, true peak; 1/3-octave mid and side spectra; level
quantiles of the detector and of short-term loudness; crest; a model limiter's loudness loss at 49 drives), the
analysis is a state ("analysis", text), and the plan is a pure function of it and the parameters
(`computePlan` in `MasterEngine.hpp`). Stages: TONE (9 broad filters, least-squares fit of a soft-limited share of
target minus the smoothed spectrum), DYNAMICS (slow K-weighted leveler lifting quiet sections; glue compressor only
in Punch/Warm), STEREO (low-end side fold when wide, width pull in Open/Punch), LOUDNESS (Gentle = at most 2 dB of
peak limiting at medium; Target = solve the makeup through the loss curve; LIMIT's engine in its Dynamic style).
INTENSITY 50 % = medium.

**Calibration.** The owner likes a commercial online mastering service's subtle style at 50 %. First calibrated on
one pair (a song already near -14.5 LUFS, which made the service look gentle), then re-fitted on six pairs
(2026-10-31). What the six show: the output always lands at about -13.5 LUFS integrated (-13.35 .. -13.67; a song
already at -13.4 still got +0.5 LU), sample peaks at -0.1 dBFS (true peaks up to +1.2 dBTP: no true-peak limiting),
peak-only limiting of 1-3 dB on the loudest hits, quiet sections ~1 dB up, no downward compression, the side
~0.3 dB up, and a zero-phase EQ toward one fixed target that corrects about half of a song's difference from it
above 400 Hz (less in the lows), with cuts and boosts up to ~5-6 dB on songs far from it. So: the target is now a
31-point table (`baseTargetTable`, styles shape it with tilt/body/air/sub), Balanced uses strength 0.50 with
`lowStr` 0.44 and no soft limit below ~10 dB, `widen` +0.3 dB, and the default is TARGET mode at -13.5 LUFS with
a +0.5 LU nudge for songs already about at the target (fading out 2.5 LU over it). Tone-shape error against the
service, rendered through the engine (`tools/master_render.cpp`): 0.97 -> 0.70 dB rms over the six songs
(leave-one-out fit 1.16 -> 0.84); loudness within 0.4 LU of the service on all six. `tools/master_calibrate.cpp`
redoes the fit from pairs (raw float in + measured mid transfer per third octave). The darkest song (needs
+6 dB at 12 kHz) is still the worst fit (~1 dB). The default -1 dBTP ceiling gives a little less punch than the
service (which lets true peaks over 0); the reference EQ is linear phase, ours is minimum phase.

Boosts are no longer halved under 50 Hz and over 12 kHz (cuts still are): the darkest reference song got +7 dB of
air from the service and we stopped at +3.8 (its error 1.05 -> 0.85 dB; six-song rms 0.66 dB).

**DESTINATION** (loudness panel, a menu over the TARGET dial; UI only, no new parameter): Streaming -14, Standard
-13.5 (the reference's level, the default), Vinyl -12 (also BASS MONO 100 % below 150 Hz; leaving vinyl puts those
back only if they are still vinyl's), Club -9. Choosing one sets TARGET, TARGET mode and LOUDNESS on in one undo
step; any other TARGET reads CUSTOM. Matching presets: Streaming -14, Vinyl -12, Club -9. Only syntax-checked here
(no GL headers in this container): check the layout in a host (normal and ADVANCED view).

Verified: `tests/test_master.cpp` (null before LEARN and with every stage off, target loudness within 1 LU, true
peak under the ceiling, gentle limits, the analysis text round trip, LEARN through process(), random setting jumps,
44.1/96 kHz; ASan clean). Window screenshotted (light/dark) with `PUMP_TEST_LEARN=<seconds>` (standalone builds
only). Not yet: in a host. Not in the wasm build (Thunder Plus) yet.

**Rainbow look.** `Control::tint` (a hue) makes PumpUI draw that control with `Theme::tint` (OKLCH colours, as in
Thunder Plus's Simple rainbow skin: hue = (column + row) x 30 + 10 degrees); MASTER is the first plugin using it.

**ADVANCED view** (A key / ADVANCED; remembered in the "ui" state): every value is an offset on top of the auto plan
(`Plan::auto*` keeps auto's own values for the window): nine tone trims (squares on the curve, dragged), leveler lift
and where it starts, glue ratio/threshold/attack/release, low-mono crossover and amount, width, gain into the limiter
(its threshold, in effect), limiter release and style; plus eight free EQ bands (bell, shelves, 24 dB/oct cuts:
click the curve to add, drag, wheel = Q, right-click = shape, double-click = remove) after the tone stage, working
even before LEARN. Tested in test_master (trims add exactly; a +6 dB band gives +6.00 dB; off = null). The
advanced dials show (and take typed) the values they produce, not the offsets: threshold in dB, ratio as n:1, width
and bass mono in %, limiter input gain, leveler amount and the short-term LUFS it starts below (PumpUI's new
`shownValue` / `fromShown` hooks); a dial's centre is auto's value. A compressor-style meter bridge replaces the info
column there: IN (glue threshold marked), COMP GR, LEVEL (lift), LIMIT GR, OUT (ceiling marked).

**Next:** pump METER's LUFS readout looks fuzzy on the owner's Windows PC (high-DPI gaming screen). Later: a
linear-phase TONE (the reference is linear phase).

## pump CONVERT window and icon (2026-10-31)

The window never grows past its size any more (the owner's long playlist pushed it taller, and after a run the
log pushed the CONVERT bar over the outputs): `body` is the window's height, the grid's columns and rows can shrink
(`minmax(0, 1fr)`; outputs `fit-content(44%)`), every table scrolls inside its panel, the playlist has fixed columns
(long titles and file names end in …) and tighter rows past 8 files, and the LOG opens over the panels (with CLOSE),
paths shown from the output folder. Checked headless at 1360 × 900 and 980 × 640 with 30 files × 6 versions.
New icon: one waveform cut by a diagonal slash, pink left of it, green right (since replaced: see "App icons in the
IDM skin" below).

## Installer quits a running System EQ (2026-10-31)

The owner updated with System EQ running and kept using the old copy (it looked like a bug in the new one).
`installer/macos/pump-system-eq.sh`: the pkg's first package runs it as `preinstall` (`stop`: quits System EQ the
normal way as the logged-in user, so it removes its tap and writes its clean-exit marker and the guardian leaves it
closed; after 10 s the guardian, then the app, are killed by exact executable, wherever the app lives; notes it was
running in /private/tmp) and its last package as `postinstall` (`start`: opens /Applications/System EQ.app again
if it was running). Processes are matched by their executable, never by text in their command lines. Simulated
here with a stand-in binary (app + guardian stopped, marker, reopen, nothing running); **not yet run by a real
Installer**.

## System EQ and pump ROOM after sleep (2026-10-30)

The owner's Mac: after waking, apps were silent with System EQ on until each app was quit and reopened (the tap kept
reading the apps' old streams). System EQ now pauses the device at will-sleep (the tap stays, so nothing plays
unprocessed or above the level hold), and 2 s after did-wake or screens-did-wake builds tap + device fresh
(`restartAfter:`); a watchdog in `idleCheck` restarts a running device whose IO count (`Engine::ioCalls`) hasn't moved
for 3 s; a stale-tap check there rebuilds when apps are playing (`otherProcessPlaying`) but `silentFrames` passed 4 s
(at most 3 rebuilds, 30 s then 2 min apart, reset when sound flows, on wake and on Restart Audio — a real tap gone stale
after a wake left the Mac silent until Restart Audio); a `resume()` that fails rebuilds too; Restart Audio in the menu; a wake that went unannounced is assumed after 15 idle ticks. **Not tried on a
Mac yet** (built by CI only): the owner should sleep and wake with music playing. pump ROOM's page resumes a
suspended context and restarts audio whose track ended or whose clock stood still for 2 checks (`watchAudio`;
tested in room_e2e.mjs).

## pump ROOM PHONE MIC (2026-10-30)

A phone (Android Chrome, USB measurement mic) as the mic while the computer plays the sweeps: [ROOM.md](ROOM.md)
stage 5 has how it works. Built as a separate mode on the owner's request: `room/remote.js` + `remote.css`, two script
slots in `app.html` and the USE A PHONE AS THE MIC button; app.js is untouched, and the runs are ordinary runs.

| What | Where | Verified by |
|---|---|---|
| Pairing relay (rooms per code, ICE servers from `ICE_SERVERS`) | `relay/core.mjs`, `worker.mjs` + `wrangler.toml` (hosted), `local.mjs` (tests) | the phone test pairs through `local.mjs` |
| The link (WebRTC data channel, blobs with backpressure), the computer's dialog and playback, the phone page and its recorder worklet, `analysePhoneRun` (two pings, resampling, cuts), test mode | `room/remote.js` | `tools/room_phone_e2e.mjs`: clocks to the ppm at +150 / -400, L/R timing to 0.001 ms, one speaker, calibration from the phone, MEASURE unchanged, correction alignment, reconnect |
| QR codes | `room/third_party/qrcode.js` (MIT, unmodified; notice in THIRD_PARTY_NOTICES.md) | the test checks the drawing |

**Live:** the owner deployed `relay/` on 2026-10-30 (`wss://pump-room-relay.matthettich.workers.dev`, in `RELAY_URL`).
Redeploy from `relay/` with the host's command-line tool after changing it.
`tools/room_e2e.mjs` was stale (the export items moved into the EXPORT menu; the Pi export has 14 files): fixed, and
it passes on this build. Neither page test runs in CI.

## NEXT: pump ROOM, the owner's first real measurement (2026-10-29 or later)

Room correction ([ROOM.md](ROOM.md) has the plan, how every part works and the file formats). Everything below was
built on 2026-10-28 and has **only ever run against simulated rooms**: the owner measures real speakers for the first
time and sends the results. The next session's job is to look at that data, fix what the real world breaks, and tune
the correction rules on it. Later the same day the owner asked for the **handheld mode** and **phase correction**
early: both are built too (rows below), equally untried on real hardware.

### What exists

| Part | Where | Ships as (CI, `latest` release) | Verified |
|---|---|---|---|
| Measurement DSP: log sweeps, deconvolution, arrival between samples, windowed spectra, smoothing, mic calibration files | `common/dsp/Room.hpp` | inside everything below | `tests/test_room.cpp` (known rooms within 0.1 dB, arrivals to 0.01 sample, 14 cal-file formats; ASan) |
| Correction design: power average per speaker, target (tilt, bass, treble), cuts on detail / boosts only on the 1/3-octave deficit, no boost below the roll-off, limits, band, amount, time alignment, preamp; min/linear-phase FIR design; `.pumproom` profiles | `common/dsp/RoomCorrect.hpp` | inside everything below | `tests/test_room.cpp` (rules against known rooms, FIRs within 0.07 dB of the design, profile round trip) |
| The app: measure (devices, level check, cal file, L/R sweeps), RESPONSE / IMPULSE / CORRECTION views, session save/open, SAVE PROFILE, EXPORT FOR WINDOWS, EXPORT FOR PI | `room/` (`app.html`, `app.css`, `app.js`, `worklet.js`), `wasm/room_wasm.cpp`, `room/build.sh` (`make room-page`) | `pump-room.html` (Chrome / Edge) | `tools/room_e2e.mjs` (headless Chromium on the page's `#sim` room: timing, cal, correction, every export, save/reopen) |
| Desktop app (Electron around the page) | `room/electron/` | `pump-room-macos.zip`, `pump-room-windows-setup.exe`, `pump-room-windows.zip` | CI packages both and runs each once with `PUMP_ROOM_SMOKE=1` (measures the sim room, checks the timing) |
| pump ROOM plugin: loads a profile (kept in the session), amount, minimum / linear phase, time align, output | `plugins/room` (engine: `RoomEngine.hpp`) | in `pump-macos.pkg` / `pump-macos.zip` / `pump-windows.zip` / linux | engine in `tests/test_room.cpp` (impulse = design, alignment, amount, linear latency; TSan); builds on all three in CI. **The window has never been opened** (no GL in the session that made it: syntax-checked against stub GL headers only) |
| Room Correction in System EQ (Mac): ROOM's AU after the EQ, menu toggle, its own window, state per output | `system/main.mm`, `system/build.sh` | `pump-macos.pkg`, `system-eq-macos.zip` | compiles in CI. **Never run** |
| Windows export: stereo min-phase filters at 44.1-192 kHz + a config (`If: sampleRate == ...` / `Convolution:`) for the free system-wide equalizer the owner uses | `exportWindows()` in `room/app.js` | (made by the app) | zip contents checked; the config syntax is from that equalizer's documentation, **never tried in it** |
| Phase correction: each speaker's group delay (frequency-dependent window, octave smoothing), lined up 60 Hz..3 kHz with linear-phase filters; profile 5th column; ARRIVAL BY FREQUENCY graph | `groupDelayMs`, `designPhaseCorrection`, `designFir(..., groupDelayMs)` in `RoomCorrect.hpp`; ALIGN PHASE / NO LATENCY-LINEAR PHASE in the app; the plugin in linear phase | everything above | `tests/test_room.cpp` (a 50 Hz 4th-order roll-off + crossover allpass: 2.5 ms spread -> 0.4 ms; with reflections 4.4 dB down within 0.35 ms 300 Hz..3 kHz), e2e |
| Handheld measurement: FIND SPEAKERS (latency + spacing with the mic at the left speaker), SET CENTER, tracked by pings, auto-capture on each dot, map + close-up with direction | HANDHELD view, `H` / `HAND` in `room/app.js`; `simMic` in `worklet.js` | the app | e2e moves the simulated mic through 5 points (positions within 6 cm, guidance shown). **Never held by a person**: body reflections, handling noise and the tolerances (`HAND`) are the open questions |
| Pi export: mono filters per speaker and rate, a CamillaDSP v4 config, `install.sh` (filters to /etc/pump-room, CamillaDSP from GitHub if missing, a boot service) | `exportPi()` in `room/app.js` | (made by the app) | YAML parses, script parses, its device-keeping re-install merge works; **never run on a Pi or in CamillaDSP** |

### The owner's setup and what they'll send

- Mic: a MEMS measurement mic from a commercial room-correction kit; they hoped to get its calibration file, else
  they'll buy a USB measurement mic. Main computer Windows (Renoise, VST3, plug-in sandboxing on, 150 %+ display
  scaling); also Macs (Ableton Live; System EQ). They want this for their studio and for several rooms in the house
  (turntable, streamer, phone; one cheap Pi box per room: Pi Zero 2 W + a 16-bit USB line in/out interface named
  "CODEC" under ALSA, which is what the Pi export's defaults assume).
- Expect: one or more **session files** (`pump-room-*.json`: every speaker's impulse response from 20 ms before the
  direct sound to 1 s after, arrivals, levels, the calibration file's text, the correction settings), maybe a
  `.pumproom`, screenshots, and notes on what they heard. Ask which app (page / desktop), browser, OS and audio
  interface, the speakers, and roughly where they sat if it isn't in the notes.

### How to look at a session

```
make room-page                     # needs WASI_SDK (wasi-sdk 25; download from its GitHub releases)
node tools/room_session.mjs path/to/session.json build/room-session    # Playwright
```

`tools/room_session.mjs` opens the session in the built page with the app's own code and writes `summary.txt` (per
run and speaker: arrival, SNR, sweep level at the mic, peak, polarity; L/R timing and level; the correction with the
session's own settings: preamp, delays, low-end limit, largest cut and boost), `responses.csv` (every speaker,
1/12 octave), `correction.csv` (averaged measurement, target, correction, predicted result per speaker) and screenshots
of the three views. Plot the CSVs (matplotlib) and send the owner images when discussing curves.

Where Playwright lives: in the session that built this it was `/opt/npm-tools/node_modules` (link it as
`node_modules` in the repo root for the run, then remove the link). npm's registry was blocked there.

### What to check first, and the likely failures

1. **Levels.** SNR under ~30 dB or peaks over -1 dBFS make everything else noise: tell the owner to change the volume /
   sweep level, not the code. Sweep at the mic around -30..-12 dBFS is the aim.
2. **Was the direct sound found?** Arrival = system latency + distance (a few ms to a few tens of ms). The search
   window is the first 1 s after the sweep starts (`SEARCH_S` in `app.js`): Bluetooth or a big buffer could exceed it.
   L/R difference should match the geometry (343 m/s: 1 ms = 34.3 cm). Polarity should agree between speakers.
3. **Calibration sign.** Files list the mic's own deviation; the code subtracts it. If corrected responses get worse
   (e.g. a rising top end gets steeper), the file may be the other convention. Check a known-flat region. MEMS mic
   files often come as 0° and 90° versions: ask which way the mic pointed.
4. **Browser audio.** Echo cancellation / noise suppression / AGC are requested off; if the response has odd
   pumping or a missing low end, suspect the browser or OS still processing the mic (Windows "enhancements", a
   communications device). Different input and output devices can drift (sweep lengths are short enough that this
   should only smear the top octave).
5. **Handheld on a real mic** (if they tried it): did FIND SPEAKERS get a plausible spacing (tape-measure it)? Does
   the tracked position jitter more than 4 cm when still (then nothing is ever captured: raise `HAND.still`)? Are
   points rejected as "moved" (the measurement's own arrivals disagree with the pings)? Compare the handheld runs'
   responses with a tripod measurement at the center.
6. **Phase correction on real speakers**: the measured group delay (CORRECTION view, ARRIVAL BY FREQUENCY) should
   rise smoothly toward the bass and step at the crossover; ragged curves mean the room dominates (fewer cycles,
   more smoothing, a narrower band). It's only applied with linear-phase filters.
7. **The correction rules on a real room** (`designCorrection` in `RoomCorrect.hpp`): the low-end guard (first point
   under 150 Hz that stays 6 dB under the target) can be fooled by a room null; the null rule (boost only the 1/3-oct
   deficit) and the 1/12..1/3-oct smoothing were chosen on simulations. Tune against the owner's ears, keep the tests'
   intent, add a test from the real data (anonymised responses are fine to commit as test data).
8. **Plugin window and System EQ first run.** The owner will be the first to open both. Renoise's crash log is
   `~/Library/Logs/Renoise.log` on Mac; look for the AU idle-timer patch class of problem
   (`patches/dpf/0009-...`). The profile is a ~28 KB state string with newlines: check hosts keep it (save, reopen).
   In System EQ: the menu items appear only when `pump-room.component` is inside the app.

### Owner's preferences that apply here

- No third-party product or company names anywhere in the repo, git history included (call the Windows equalizer
  "the free system-wide equalizer", the room-correction kit "a commercial room-correction kit"). Chat is fine.
- Commit and push after each finished piece so they can test from the `latest` release; say what to test.
- Wants it simple like the commercial tools (hold the mic, get a correction); **handheld measurement is the
  long-term goal** (ROOM.md stage 4) and comes after the real data has shaped the rules.
- Lowest-cost hardware for the per-room Pi boxes; existing open-source DSP on the Pi is fine (no need to write our own).

### Session gotchas (from the 2026-10-28 session)

- CI logs: the log download host may be blocked; the failing steps report errors as annotations instead
  (`gh api repos/matthettich/pump/check-runs/<job id>/annotations`). `gh release view` (GraphQL) is blocked; use
  `gh api repos/matthettich/pump/releases/tags/latest`.
- A push cancels the running CI (the `concurrency` group): don't push while waiting on a result you need.
- `make room` builds the plugin; the page is `make room-page`.

## What changed in the 2026-10-29 session: ACID, X0X, GLOSS

The owner asked for an acid bass synth with a pattern sequencer and a random pattern generator (gray, colourful
display and sequencer), an x0x-style drum machine with kits of the classic acid drum machines, and a hyperpop synth
built on the voices of a classic machine-based mono synth (pink). The voicings are named generically in the repo
(the owner's rule); in chat: ACID's models recall the bass line with the diode ladder, a saw/pulse/sub mono, a pocket
three-oscillator bass, a two-oscillator bass station and a screaming two-pole; X0X's EIGHT / NINE / SIX / TEN / SEVEN are
the classic analog boxes and the first eight-bit sample box; GLOSS's machines recall the machine-based synth's FM,
chip, vocal, ensemble saw, wave and physical voices.

| Plugin | Where | Verified by |
|---|---|---|
| **ACID**: five models (Acid: band-limited saw / transistor square into a coupled four-stage diode ladder whose stage coefficient comes from a table built from the ladder's own response, so the resonance sits at the cutoff; decaying filter envelope, slow amp decay, an accent capacitor that charges over consecutive accents; Solo, Pocket, Station, Scream), 2x oversampled; a 16-step sequencer (note -12..+24, gate note / tie / rest, accent, slide; length, rate 1/32..1/8 with triplets, swing as GATE's, gate length, transpose; OFF / SONG / KEYS / FREE, and PLAY from the window); MIDI legato slides, velocity >= ACC VEL accents; RANDOM / MUTATE over chosen lanes with acid-line rules (`randomizeSteps` in AcidParams.hpp) | `plugins/acid` | `tests/test_acid.cpp` (pitch per model, slides, the diode table's phase at the cutoff, resonance near the cutoff, the grid timing, swing, tie, slide without a new attack, KEYS transposition, SONG stopping with the host, loudness of every model's line, 3600 random patterns against the rules, MUTATE, random settings); screenshots light and dark |
| **X0X**: eleven drums (BD SD CP CH OH LT MT HT RS CB CY on C-4 up the white keys, GM below), each on any of five machine circuits (tables at the top of X0xEngine.hpp), tune / decay / tone / a fourth control / level / pan; accent row; step masks as one integer parameter per row (`bd_steps` .. `ac_steps`, bit k = step k + 1, not automatable); OFF / SONG / FREE, PLAY; a PATTERNS menu in the window (`patternLibrary()`) that writes the steps only | `plugins/x0x` | `tests/test_x0x.cpp` (55 instrument x machine hits sound, end and stay finite; notes and GM map; bass drum tuning; grid timing, swing, accent, choke; SONG / FREE; loudness; random kits); screenshots |
| **GLOSS**: seven machines with four controls each (`kMachineControls`), pitch envelope, glide, poly 8 / mono / legato, SVF with its own envelope, ADSR, drive soft / hard / fold at 2x, crush, width, LFO; a blob display drawn from the output | `plugins/gloss` | `tests/test_gloss.cpp` (every machine in tune at A2 and C4, the string to the cent; loudness; pitch envelope; poly / mono / legato; release; chip sync; bubbles chirp; random settings; CPU per machine); screenshots |

| **BREAK** (asked for later the same day): a break chopper. Built-in breaks are scores in `BreakParams.hpp` (`kBreaks`: sixteenths for kick, snare with ghosts, hats, ride, toms; swing, room, tape, brightness, tightness) rendered by `BreakSounds.hpp` (an acoustic-style kit, a small Schroeder room, tape; three bars rendered with the same feel, the second kept and its first 3 ms crossfaded from the third's start, so it loops seamlessly; about 1.5 s for all fourteen, on a worker thread like PRISM's built-ins, retained / released by the plugins). Files: state "file" (stereo, 30 s, FILE LENGTH bars sets their tempo). 16 slices; per step slice / pitch / bend / level / decay / reverse; eight momentary effects (`fxN_hold` parameters are momentary, kPNoUndo; the window's pads and keys 1-8 go through an atomic; MIDI white keys from C-2); slices on MIDI white keys from C-4 | `plugins/break` | `tests/test_break.cpp` (lengths, seamless loops, levels; the straight chop reproduces the break; pitch, bend, decay, reverse, FIT; every effect; MIDI; SONG stop; random settings); screenshots |

All four are at about -20 dBFS RMS at VOLUME 0 dB (X0X's default kit and pattern about -18), have parameter ids
recorded in tests/data/param_ids.txt, run in `make tests-asan` (added to SAN_TESTS), and build as VST3 / CLAP here.
Not tried in a DAW yet: the sequencers' song lock in Live and Renoise (the same `transport()` as GATE and LIFE), and the
CLAP / VST3 / AU builds on Mac and Windows (CI builds them).

**pump ROOM, phones and Bluetooth (same session):** LINK WIRED / BLUETOOTH in the setup panel (`S.bt`, stored as
`link`; each run keeps `bt`, saved in sessions). Bluetooth widens the capture (lead-in 1.5 s, search 2.4 s, tail 2.6 s,
a -80 dBFS keep-alive noise in the silence) and any used Bluetooth run makes the correction EQ only (no delay, no phase,
UP TO capped at 16 kHz; `btRuns()` / `showBtLocks()` in app.js); the verdict says timing isn't measured and HANDHELD is
off. Phones: a screen wake lock while audio runs (`keepAwake`), a note when the output can't be picked. tools/room_e2e.mjs
measures once over the Bluetooth link too. Not tried on a real phone or Bluetooth receiver yet: on Android Chrome the
mic must be a USB one (the phone's own mic is tuned for voice and isn't flat).

**GL headers for screenshots in a session without them:** the package registries were blocked, so the GL headers were
generated from the Khronos XML registry (git clone of KhronosGroup/OpenGL-Registry and EGL-Registry works): a small
script wrote `GL/gl.h` (1.0-1.3 prototypes and enums) and `GL/glx.h` (GLX 1.0-1.4) from gl.xml / glx.xml, next to the
registry's glext.h, glxext.h and KHR/khrplatform.h, in /home/claude/sysroot/include, with gl.pc / x11.pc in
/home/claude/sysroot/pkgconfig pointing at the system's libGL.so.1 (a symlink to libGL.so). The DPF submodule's own pugl
submodule must be initialised (`git -C dpf submodule update --init`). Then `make -C plugins/<x> jack` and Xvfb render
the real windows.

## Also open: LIFE's sound against its reference (in progress, 2026-10-27)

LIFE is modelled on a groovebox the owner knows well (the reference; it is named in the owner's own notes, not here:
this repo names no third-party products). The goal is to sound closer to it. The owner will send a **recording of the
reference** (ideally: its default set for about 10 s, the same with its FX mix at zero, and a few voices alone).

Done so far:
- **The noise** (the clear difference): every voice was FM'd by its neighbour's *already modulated* sound and the
  eight formed a ring, i.e. feedback FM, chaotic at the kit's FM amounts. Measured on the default set by spectral
  flatness: 0.133, and 0 with FM off (ring, drive, FX and the kick sweep add none). Now each voice is modulated (and
  ring-modulated) by its neighbour's own clean oscillator: 0.0012, loudness unchanged. The old sound is the
  **FM LOOP** switch (appended parameter `fm_loop`, off). Commit "LIFE: clean FM by default".
- **What the reference has that LIFE lacked** (from a published description of it): a send into the FX per voice
  (now the FX bar row, `t1_fx`..`t8_fx`, 100 % by default), and feedback that builds into a saturated wash at the top
  (now: FEEDBACK as before up to 80 %, loop gain rising past unity to 1.3 at 100 %, held by the soft clip). The same
  description: parabolic-wave tones with pitch, kick (a short pitch envelope), FM, ring, decay and amplitude; global
  FM, drive and decay; an LFO with depth, rate and phase; FX = pitch shifter, grain and delay as one unit, a bipolar
  filter, feedback, and an amplitude/decay envelope into the FX. LIFE has all of these except the LFO phase control
  and an FX-envelope amplitude (the per-voice sends stand in for it).

When the recording arrives, compare against LIFE's default set rendered offline and match, in this order:
1. each voice's **pitch envelope** (KICK: depth, and its 12 ms time constant in `LifeEngine::control`, `kickK`),
2. the **decay curve** (LIFE: exponential to -60 dB over DECAY) and the attack (1 ms linear),
3. **brightness**: the parabolic shape, FM index scaling (`fmAmt = fm * fmAll * 1.5`), DRIVE (`tanh`, gain 1 + 7 x),
4. the **FX**: delay -> two-grain pitch shifter (sin^2 windows, linear interpolation) -> filter -> soft clip, fed back,
5. levels and panning (`width` spreads the voices alternately left and right).

Analysis harness: render the engine directly (see `tests/test_life.cpp`'s setup, or build Settings from the
parameter defaults as `PluginLife::sync` does) and measure spectral flatness, energy above 6 kHz, envelopes per voice.
Send the owner before/after WAVs (old for a few seconds, a gap, then new) to judge by ear.

## What changed in the 2026-10-27 session

| Change | Where | Verified by |
|---|---|---|
| **AU crash on removing/swapping a plugin** (Renoise: SIGSEGV in a run-loop timer after "Uninitialize"; seen with FOLD, SING, WOB, ORBIT): DPF's AU view kept its idle timer until deallocation | `patches/dpf/0009-au-stop-idle-timer-when-view-leaves-window.patch` | the owner's Renoise log (`~/Library/Logs/Renoise.log`, "CrashLog" lines); compiles on macOS in CI; **not yet confirmed in Renoise by the owner** |
| Windows remember their size (corner grip) per plugin, and open about 600 points tall until a size is chosen | `common/ui/PumpUI.hpp` (`readZoom`, `rememberZoom`, `defaultZoom`); the settings file keeps the theme on line 1 so older builds still read it | headless: saved size reopens; bad values and the old one-line file fall back |
| GUI tightening: 15 plugins shorter (COIL, TWANG, BOING, STRIKE, MACHINE, SING, PHASE, ORBIT, TRACT, FREEZE, PRISM, CHOP, KIT, STUTTER, AMP); STUTTER and VECTOR got pages; TUNE tighter | each `UI<Name>.cpp`, `DistrhoPluginInfo.h` | screenshots light and dark (`tools/shot.sh`) |
| COIL / TWANG / BOING springs drawn as SPRING's tank: one spring per sounding voice, a colour each, turns and look per tank model (digital: chips, stepped coils) | `plugins/coil/CoilView.hpp` | screenshots per model |
| COIL VOICES (1-16, default 8) and **modulation**: 3 LFOs (the third added later: its source number and settings are appended), velocity, note, wheel, aftertouch, random per note; 32 connection slots (appended params); drag a source's grip onto a dial; MOD page lists connections | `common/dsp/Mod.hpp`, `plugins/coil/CoilDsp.hpp`, `UICoil.cpp` | `tests/test_coil_mod.cpp` (no connection = identical output, removal leaves no trace, sync, CPU), `parity_coil` (plugin = web build), UI driven with `tools/xdo.cpp` |
| COIL **drawn LFO shapes** (2026-10-28): any LFO's DRAW plays a drawn curve (up to 32 points, each line bent, a loop between two points, LOOP off = once through). Saved as the `shapes` state (text, ':' between numbers since the parser reads ',' as a decimal point), handed to the audio thread by a sequence-locked copy; with RETRIG each voice runs its own copy | `common/dsp/ModShape.hpp`, `CoilDsp.hpp`, `UICoil.cpp` (`drawShapeEditor`, `shapeMouse*`) | `test_coil_mod` "drawn shapes"; UI driven with `tools/xdo.cpp` |
| COIL **BOWED** (2026-10-28): instead of the kick, a bow (the bowed-string friction junction: stick and slip) on each spring's loop, every sample. The bow feels the loop's wave low-passed at 3 x the note with its drift taken out (otherwise the dispersive springs' corners pull the stick-slip off the note, or it just pushes a DC offset round), and its push has its drift taken out too; a soft kick (0.35) starts each note so low notes speak at once; PRESSURE = friction slope 5.5 .. 2.5, SPEED = bow velocity, velocity scales it; output x 0.5. Pitch: tanks within about 25 cents to C5 (small per-range correction in `design`, `bowTune`); above C5 and on the lo-fi model's low notes it can jump to a neighbouring mode at high pressure (heard as a crack into another pitch, as real bows do) | `CoilEngine.hpp` (`bowAt`, `bowForce`), `UICoil.cpp` (VOICE panel: STRUCK/BOWED, PRESSURE, SPEED; the springs view is 40 px narrower) | `test_coil` "== bowed" (in tune within 40 cents C2..C5 on four models, sustains while held, silent after, loudness near struck, extremes finite); listen: the analysis harness renders melodies per model |
| Drum synths' pads on the white keys up from C4 (kick C4, snare D4, clap E4, hat F4...), note shown on each pad; old GM notes still play (STRIKE's old 61 and 63 too) | BOING, KIT, STRIKE, MACHINE | `== notes` sections in their tests |
| Pads moved down an octave (2026-10-28) to Renoise's C-4 = MIDI 48 (Renoise numbers octaves from 0 at MIDI 0; the owner plays them from Renoise's keyboard, where C-4 sent 48 and hit the old GM tom). `kPadBaseNote`, `whiteKeyNote`, `padNoteName` (labels "C-4" + the number). GM notes only below 48 now; black keys between the pads silent; STRIKE's legacy 61/63 dropped. LIFE's voices and CHOP's default pad notes on the same keys | `common/dsp/Util.hpp`, BOING, KIT, STRIKE, MACHINE, LIFE, CHOP | `== notes` in their tests; test_life "E-4 (52) plays tone 3" |
| SING text entry in Renoise: the Windows hook no longer lets keys through when `GetFocus()` says the editor has them (it answers for this thread's queue only, so after `takeFocus` it said yes while the keys went to Renoise); every key goes through the hook while the box is open. Fallbacks that need no keyboard: PASTE (clipboard) and OPEN TXT (a text file, state `lyrics_file`, re-read when it is saved again while the UI is open) | `common/ui/WinKeyGrab.cpp`, `plugins/sing/UISing.cpp`, `PluginSing.hpp` | **not yet confirmed in Renoise by the owner** (no Windows here); macOS path unchanged |
| SING / preset names on macOS: a real NSTextField in a non-activating NSPanel (a child window over the drawn box) takes the typing. Why: a sandboxed plugin's process can't activate itself on macOS 14+ (`[NSApp activate]` is cooperative, Renoise doesn't yield), so the old grab never got keys there. The panel class is made at run time per bundle (`PumpTextPanel_<addr>`); Enter = commit, Esc = cancel (local monitor), text mirrored into `fEdit`. Control value entry still uses the drawn box + grab | `common/ui/MacKeyGrab.mm` (`textFieldOpen/Close`), `PumpUI::takeKeyboardFocus`, `textFromField` | compiled in macOS CI only; **not yet tried in Renoise** |
| Waveform overlays (TRACT, PRISM, MODAL, FREEZE): one 1.25 px line in the plugin's complementary colour (`theme.second`), no glow | `PumpUI::drawWaveOverlay` | syntax-checked; no GL here for screenshots |
| STRIKE pads: each engine drawn like ORBIT's attractor, a 3-D path turning slowly with a comet trail and a head, faint path when quiet | `UIStrike.cpp` `drawMotion` | syntax-checked; no screenshot (no GL in that session) |
| CHOP: the bar coming in drawn live over the captured region (pink outline, green write head) | `ChopEngine.hpp` (`liveOverview`), `UIChop.cpp` | screenshots |
| CI: a newer push cancels a running build; tests get 60 min (seven concurrent builds had timed the tests out) | `.github/workflows/build.yml` | |

Ideas the owner liked but not built: the modulation system for TWANG and BOING (and later other plugins: `Mod.hpp` is
shared; COIL's `CoilDsp` + `UICoil` modulation code is the template). More source types are planned (drawn
multistage envelopes, macros with an XY pad, per-note envelopes).

## What changed in the 2026-10-25 session

| Change | Where | Verified by |
|---|---|---|
| Licence default, root LICENSE, README section, boundary guard | `common/PumpPlugin.hpp`, `LICENSE`, `tools/check-licence-boundary.sh` | guard run on the clean tree and 6 injected violations |
| WAV reader rejects more than 2 channels and rates outside 1 kHz to 768 kHz; accurate errors for directories and unreadable files | `common/dsp/Wav.hpp` | `tests/test_wav.cpp` (40+ cases incl. hostile headers) under ASan+UBSan; TABLE's user-wavetable test |
| Preset files: bounded read (256 KB, 512-char lines, 4096 values); saving writes a `.tmp` and renames over the old file | `common/ui/PumpUI.hpp` | compiles (all 28 plugins built); reader logic tested in a standalone harness under ASan+UBSan |
| Sanitizer targets | `Makefile`: `make tests-asan`, `make tests-tsan` | both clean on wav, biquad, dsp, presets, table, eq, band, wide, heat, gate |
| AMP model pre-check and crash marker | `plugins/amp/ModelGuard.hpp`, `AmpEngine.hpp`, `PluginAmp.hpp` | `tests/test_modelguard.cpp`; restore simulation (below) |
| NAM fuzz harness | `tests/fuzz_nam.cpp` | found the crash described below |

Not verified: the atomic preset save was not exercised end to end (it needs a running plugin UI); only `rename`'s
replace behaviour and the reader were tested. Rename-over-existing on Windows was not tested.

## FIXED (2026-10-26): NAM could corrupt memory on a damaged .nam model

The one real security/stability finding of the earlier session, in upstream NAM, not pump.

- **What it was:** a `.nam` file that is valid JSON but whose weights don't match its architecture made NAM read past
  the end of its weights array (heap-buffer-overflow in `set_weights_` of `Conv1D`, `Conv1x1`, `LSTMCell`) while
  `nam::get_dsp` built the network. A second class aborted on a missing JSON key (an `assert` in nlohmann's
  `operator[]`; in release builds an out-of-range read). A third: an architecture size of 2^32 wrapped to a negative
  matrix size. 11 of 300 fuzz cases crashed.
- **The fix, in three parts:**
  1. `patches/nam/0001-bounds-checked-weights-iterator.patch` (applied by `make`, see `patches/nam/README.md`): the
     weights cursor knows its end and throws on a read past it, so a short weights list is "Weight mismatch", not an
     overflow. A long one was already caught (and the LSTM's check, an assert, now throws too).
  2. `plugins/amp/NamJson.hpp`: AMP's copy of the JSON library turns its asserts into exceptions.
  3. `ModelGuard.hpp`: numbers in the architecture (not the weights or the metadata) must be under 2^24.
- **Verified:** `tests/fuzz_nam.cpp` under ASan+UBSan, one seed per process, seeds 1-600: 600 pass (257 rejected
  cleanly, 343 loaded and ran), 0 sanitizer reports. `test_amp` now checks four example models with 9 or 1 weights
  missing and 3 extra: all refused with a message.
- **Still there:** the crash marker (below) stays as a backstop for anything the fuzzer hasn't found. Report the
  overflow upstream (https://github.com/sdatkinson/NeuralAmpModelerCore) with the patch.

### What pump also does (the backstop)

- `ModelGuard.hpp` rejects files that are plainly not a model (not JSON, wrong types, missing keys, absurd size).
- The **crash marker**: `loadModel` writes a marker (temp folder, keyed on path + file size + mtime) before calling NAM
  and removes it after. If the host dies inside NAM the marker stays, and later loads of that unchanged file are
  refused with a message instead of crashing again. CLEAR removes the marker.

### Fuzzing it

```
# one-time: submodules, then build NAM and the harness with ASan+UBSan (macOS: see "Build gotchas" for SDKROOT)
git submodule update --init --recursive
make tests-asan                                  # does not cover amp; amp needs the NAM objects:
NAM=third_party/NeuralAmpModelerCore
c++ -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -std=c++17 -DNAM_SAMPLE_FLOAT -Iplugins/amp \
    -I$NAM -I$NAM/Dependencies/eigen -I$NAM/Dependencies/nlohmann -c plugins/amp/nam_unity.cpp -o build/asan/nam.o
c++ -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -std=c++17 -DNAM_SAMPLE_FLOAT -Icommon \
    -I$NAM -I$NAM/Dependencies/eigen -I$NAM/Dependencies/nlohmann -Iplugins/amp \
    tests/fuzz_nam.cpp build/asan/pffft.o build/asan/nam.o -lpthread -o build/asan/fuzz_nam
./build/asan/fuzz_nam 150 1       # cases, seed; stops at the first crash and keeps it in build/fuzz/crash.nam
```

`fuzz_nam` stops at the first crash. To count distinct crashes, run one case per process (a seed per process) and
group the sanitizer reports; that is how the 11-in-300 figure was obtained. Note `test_amp` itself passes under
ASan+UBSan: the crash only appears with damaged input.

## Build gotchas

- **`make -j` across plugins can fail** with `usage: mkdir ...` and a missing `bin/pump-<x>.vst3/Contents/Info.plist`.
  It is a race in DPF's bundle steps under `-j6`, not a code problem: the same plugin built alone succeeds. Build
  plugins one at a time (`make -C plugins/<name> -j4` inside is fine). CI has not shown this; do not assume it never will.
- **macOS SDK:** on the machine used for this session the default SDK (MacOSX27.0) could not link anything (a `.tbd`
  lists an architecture the installed linker does not know). Setting
  `SDKROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk` per command fixed it. No system config was changed.
- `pkg-config: command not found` appears in the macOS build log and is harmless.
- zsh does not word-split unquoted variables: use arrays for flag lists in scripts run under zsh.
- Submodules (`dpf`, `third_party/NeuralAmpModelerCore` with eigen) must be initialised; a fresh clone has them empty.

## Findings from the review that turned out to be wrong (so nobody redoes them)

- "The WAV reader can allocate gigabytes": false. It was memory-safe; the real defects were silent acceptance of bad headers.
- "The preset code swallows errors": mostly false. Every failure path already calls `setStatus` with a specific message.
  The real issues were the unbounded read and truncate-before-write.
- "AMP's IR response curve is expensive": false. Worst case (16384 taps x 160 points) measured 15 to 22 ms, once per IR load.
- "No NaN or threading protection": false. Engines have per-block `isfinite` guards with state reset, lock-free atomic
  feeds, and the EQ worker thread is clean under ThreadSanitizer.
- `fonts.cpp` per plugin is an 85-byte stub including the shared file, not duplication.

## Still open (lower priority, no bug behind them)

- `common/ui/PumpUI.hpp` is 1,848 lines holding widgets, preset I/O, A/B, theme and config. Worth splitting; large; needs a
  screenshot regression check (`tools/shot.sh`).
- The per-block `chk` / `isfinite` / `clearState()` guard is hand-copied in about 20 engines. A shared helper would
  remove the duplication; each engine's tests already cover its behaviour.
- `common/ui/PumpUI.hpp` `writeGlobalTheme` ignores write failures (low stakes).
- No `.clang-format`; adding one project-wide would wreck `git blame`, so only apply it to new files.
- AMP and MACHINE are not in `SAN_TESTS` (they need NAM objects and the C firmware); extend the sanitizer targets if wanted.
  The MACHINE firmware (C, from the machine's repo) has had no sanitizer pass and is the likeliest place for another
  memory-safety bug.
- TSan was run on 10 tests, not the whole suite.

### Level hold floor (Nov 2026)

`kHoldFloorDb` (−24 dB) in `system/main.mm` and `system/windows/room-profiles.cpp`: profiles whose preamp is below it
(or unreadable: `parsePreamp` gives NAN) are left out of the hold and shown "re-measure" in the Mac menu; a stored
`heldLevelDb` below it is raised to it (`storedHold`). With correction on, the trim is `min(0, held − own)`, so a
too-low active profile plays at its own level and never gets added gain.

## App icons in the IDM skin (2026-11-04)

The owner wanted pump CONVERT's and System EQ's icons more professional, in Thunder Plus's IDM skin (paper #f2f1ec /
#e9e8e3, ink #141414, orange #ff4d00, blue #2a6cff, JetBrains Mono caps). `tools/make_app_icons.js` (Playwright)
draws both on the macOS grid (824 px rounded tile with shadow, transparent corners), each with its name after an
orange block and a ruler along the bottom:
- `convert/icon.png`: one wave cut by the slash as if converted live: smooth (blue) going in, sampled and quantised
  (orange steps) coming out. The slash strikes the top of the crest (owner's ask), where the wave is flat, so the
  two halves split straight down the middle under it. The slash runs the tile's full height (through the ruler too).
- `system/icon.png`: a 14-band segmented spectrum, ink bars with an orange peak-hold block one above each.
System EQ had no app icon before: `system/build.sh` now makes `AppIcon.icns` from the PNG (sips + iconutil) and
Info.plist names it. Its menu-bar glyph is now the same spectrum drawn in code (six bars with peak caps, template
image) instead of the `slider.vertical.3` symbol. The Windows Room Profiles tray icon is unchanged.

