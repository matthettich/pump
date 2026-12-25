# pump on the FM-1

ORBIT, MODAL, WOB, ZIP and COIL as one firmware for the M-VAVE FM-1, on [fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0). PRESET runs through all 88 sounds and changes engine on the way; ALGORITHM goes straight to the next engine.

## Firmware

Install files, newest last. Back up the unit first.

| File | Engines | Tested on |
|---|---|---|
| `firmware/pump-fm1-4-engines.fwsc` | ORBIT, MODAL, WOB, ZIP | fm1-emu |
| `firmware/pump-fm1-5-engines.fwsc` | the same and COIL | fm1-emu and a real FM-1 (2026-12-24): works well apart from now and then a click, on ZIP's Sung Vowels and COIL's SHIMMER CLUSTER with several notes |
| `firmware/pump-fm1-5-engines-r2.fwsc` | the same; the clicks fixed (below) | fm1-emu |

r2: the limiter sees a peak coming and turns down for it (it cut the tops off when loud notes lined up); COIL fades a ringing spring before another note takes it, and is 3 dB lower and lighter; LATE and a count take the place of CPU on the screen if a block was ever not ready in time.

The source is ahead of r2 by a review's fixes: COIL's WOBBLE (it did nothing), a ZIP note that could hang, MODAL chords bent out of tune, and MIDI notes sent with a preset change. The next file has them.

`firmware/SHA256SUMS` has their checksums. Add a file for each release; don't replace one.

## Source

- `app/dsp.c`: the engines, single precision. `app/app.c`: controls and screen.
- `app/presets.h`, `app/orbit_cal.h`: generated from the plugins' own tables by `tools/gen_presets.cpp`; `app/zip_frames.c` by `tools/gen_zip.cpp 4`. Run them again when a plugin's presets change.
- `site/`: the browser version (without the page's optional built-in reading voice, whose files fm1-base doesn't include). Its page and worklet are fm1-base's (MPL-2.0); the fonts are OFL. `app.wasm` is built by `tools/build.py pumpapp --web`.

## Building and checking

- `FM1_BASE=<fm1-base checkout, with its submodule> ./run.sh`: the host simulator and its 39 checks. It replaces `pumpapp` in that checkout with a copy of `app/`.
- The install file: `python3 tools/build.py pumpapp` in fm1-base, with `JIELI_TOOLCHAIN` and `AC79_SDK` set to JieLi's compiler and SDK. It lands in `pumpapp/build/pump.fwsc`.
- `tools/check/ccmp.cpp` plays each COIL preset through the plugin and through this one and compares level, tone and pitch; `cmp.cpp` and `zcmp.cpp` compare level and tone for the others.
- `tools/check/fuzz.c`: COIL with random settings, bends and engine changes, for sanitizers.
- `tools/check/emu_load.sh`: the CPU load in [fm1-emu](https://github.com/joakimeriksson/fm1-emu) with `FM1_STRICT=1` at 360 MHz.

## Load

Worst single block seen: MODAL's BOWED STRING with 6 notes, 86 %; COIL's BELL SPRING with overlapping low notes, 83 %. No late blocks in either. The limits are in `app/dsp.h` (`ORBIT_VOICES`, `MODAL_VOICES`, `COIL_VOICES`, `WOB_PARTIALS`) and `COIL_LOAD` in `dsp.c`. fm1-live's "starved" count is false for a 512-sample ZIP loop (VOWEL BUZZ), which is as long as the DMA buffer.

## COIL here and in the plugin

- 4 notes. Each voice runs its springs at SR / 4, SR / 2 or SR, the lowest rate that holds them, so up to 80 filters a spring still fit.
- Left out: the digital models, TANK, the bow and the modulation matrix. 18 of the 23 presets are here.
- The bright splash above the springs' transition is one loop a voice (mono) instead of one a spring.
- A ringing note keeps the MODEL it was struck with.
