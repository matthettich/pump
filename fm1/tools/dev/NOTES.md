# Working on the FM-1 firmware

For whoever picks this up. The scripts here are those used so far; their paths (`/tmp`, `/home/claude`) are of the machine they ran on.

- **Setup:** fm1-base at 6701f09b64f5ae2ec0f1a79f69b8b72af5f19bd5 (with its submodule), fm1-emu at 80943d68cb508865701e057a755be468e51d8837 (`cargo build --release`), the JieLi toolchain and SDK from DimmKirr/setup-fm1-toolchain's releases (`env.sh`). `diag.patch` goes on a second copy of fm1-base: its CPU field shows the longest block instead of the average. The web build ran without emscripten, through `emcc_shim.py` as `emcc` on the PATH (zig from pip).
- **Load:** fm1-emu with `FM1_STRICT=1 --mhz 245` is a real FM-1 within a few percent (r18's SPEED table, both). `emu_one.sh "name|preset turns|keys|notes|ms"`. SEL doesn't change the page while a knob is still turning, so leave 300 ms after a long turn.
- **Checks:** `all_checks.sh` (seq, play, fuzz with sanitizers; `run.sh`; the presets page end to end), `shed.c`, and `loud check`. With `-DTHREADS -fsanitize=thread`, seq.c finds only ORBIT's harmless early reads (`orbit_half`).
- **Loudness:** a new preset or engine goes through `tools/check/loud.c` (its engine's trim is in `vol_to = ...`). New VOLUMEs change the fingerprints in `tests/presets.txt`: `sysex_out` after the list request prints the new ones.
- **A release:** RELEASE in `app/user.h`, the same in hex in `tests/presets.txt`, "pump rNN" in `e2e.js`; README's table and notes; `release.sh N`. A released file never changes.
- **Room left (r20):** image 537 of 572 KB; RAM 94.0 of 98.3 KB; the pool some 300 bytes; `PLAT_SPARE` full.
- **Numbers that are saved and may not move:** engines, settings, presets' places, a lock's number (`LOCK_ENG`, `LOCK_FX`). New engine: locks from 368 up; extra effects have 356 to 367.

## Next

1. **OPL**, light and written from scratch: two operators a note (feedback, the chip's waveforms, FM or added), 6 notes over both cores, presets after classic sounds; compare with pump PHASE's or Thunder Plus's OPL engine. An engine 6, `LOCK_ENG` 368 on.
2. **The help page:** one page, easy on a phone, each button and how to do each thing, with search. In `presets/`'s place on GitHub Pages, and an artifact.
3. Perhaps: clearing a single lock; drum locks; more notes for COIL and MODAL with the effects on (`fx_limit`), now that there is room; drums to and from Thunder Plus.
