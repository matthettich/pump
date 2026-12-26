# Working on the FM-1 firmware

For whoever picks this up. The scripts here are those used so far; their paths (`/tmp`, `/home/claude`) are of the machine they ran on.

- **Setup:** fm1-base at 6701f09b64f5ae2ec0f1a79f69b8b72af5f19bd5 (with its submodule), fm1-emu at 80943d68cb508865701e057a755be468e51d8837 (`cargo build --release`), the JieLi toolchain and SDK from DimmKirr/setup-fm1-toolchain's releases (`env.sh`). `diag.patch` goes on a second copy of fm1-base: its CPU field shows the longest block instead of the average. The web build ran without emscripten, through `emcc_shim.py` as `emcc` on the PATH (zig from pip).
- **Load:** fm1-emu with `FM1_STRICT=1 --mhz 245` is a real FM-1 within a few percent (r18's SPEED table, both). `emu_one.sh "name|preset turns|keys|notes|ms"`. SEL doesn't change the page while a knob is still turning, so leave 300 ms after a long turn.
- **After adding code**, run `emu_drums.sh` again: code elsewhere moves the hot loops about in the flash's cache, some percent either way.
- **Checks:** `all_checks.sh` (seq, play, fuzz with sanitizers; `run.sh`; the presets page end to end), `shed.c`, and `loud check`. With `-DTHREADS -fsanitize=thread`, seq.c finds only ORBIT's harmless early reads (`orbit_half`).
- **Loudness:** a new preset or engine goes through `tools/check/loud.c` (its engine's trim is in `vol_to = ...`). New VOLUMEs change the fingerprints in `tests/presets.txt`: `sysex_out` after the list request prints the new ones.
- **A release:** RELEASE in `app/user.h`, the same in hex in `tests/presets.txt`, "pump rNN" in `e2e.js`; README's table and notes; `help/index.html`; `release.sh N`. A released file never changes.
- **Room left (r30):** image 562 of 581 KB (581,564 B); `APP_BIG_FONT FONT_M` in app.h would give another 9 KB or so, `font_pack` more; RAM one budget since r28 (`ram_layout = "packed"`), some 4.5 KB free over the 8 KB the build keeps; the pool some 300 bytes (an engine's tables can share `zcmem`, `zre`, `zim`, `chf` and `csec`, as OPL's and GLOSS's do: one engine plays at a time); `PLAT_SPARE` full. Flash can grow by some 240 KB more: `app_end` in fm1.toml up to 0xD0000, the lowest of the saves in `APP_STORE_MAP` (untried: read fm1-base's "A bigger app slot" first). A SysEx message to the FM-1 is at most 640 bytes. A step (`step_t`) has a bit unused in each of `n[]`; `pat_t.ramp` has two; `len` needs all of its eight.
- **The drums' saves** are three objects: `OBJ_DRUM` as r20 to r26 have it, `OBJ_BASS` (r27), `OBJ_DRUMX` (r28: kits, edits, locks). What is new goes into another, or older versions lose what is there. To check: `flash_dump` in one version's simulator script, `flash_load` in another's.
- **Numbers that are saved and may not move:** engines, settings, presets' places, a lock's number (`LOCK_ENG`, `LOCK_FX`). OPL has 368 to 423, GLOSS 424 to 479; a new engine: locks from 480 up; extra effects have 356 to 367.

## Next

(r30: GLOSS. r27 to r29 did the review of r26, the bass, the drums' sound editing, locks, WHEN and fills, four kits, and beats and kits to and from Thunder Plus.)

0. **Punch-in effects: asked on 26 Dec 2026, build them only once the user has said yes, and which.** On a page to perform on: FX held (as SEQ is for locks), each white key an effect for as long as it is down, as Thunder Plus's FLX.
   - Without a buffer: low-pass and high-pass sweeps, crush, gate at 1/8 and 1/16, ring.
   - From the last beat's sound: stutter at 1/4 to 1/32, reverse, tape stop, half speed. The pool has no room, so they borrow the delay's line (`fxd`, 61,440 bytes: 0.35 s in stereo, 0.7 s in mono, a beat from 86 BPM up); the echoes stop meanwhile and the line is cleared after.
   - Over the synth and the drums together (after `drums_run`, before `limit`). Perhaps recorded into the pattern as locks (numbers from 480 up).
   - Room (r31): flash 19 KB, some 9 more with `APP_BIG_FONT FONT_M`; RAM 4.5 KB over the reserve; the heaviest sounds are at 92 to 95 %, so an effect has to stay under some 3 % or stand in for the delay and the reverb. Guess: 4 to 6 KB of flash, under 1 KB of RAM.
1. Perhaps: clearing a single lock; more notes for COIL and MODAL with the effects on (`fx_limit`), now that there is room; M-VAVE's SMK-37 (the same chip, another panel: 16 RGB pads, 8 encoders, 4 faders; needs its board code, and one to test on).
