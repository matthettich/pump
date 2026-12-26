# Working on the FM-1 firmware

For whoever picks this up. The scripts here are those used so far; their paths (`/tmp`, `/home/claude`) are of the machine they ran on.

- **Setup:** fm1-base at 6701f09b64f5ae2ec0f1a79f69b8b72af5f19bd5 (with its submodule), fm1-emu at 80943d68cb508865701e057a755be468e51d8837 (`cargo build --release`), the JieLi toolchain and SDK from DimmKirr/setup-fm1-toolchain's releases (`env.sh`). `diag.patch` goes on a second copy of fm1-base: its CPU field shows the longest block instead of the average. The web build ran without emscripten, through `emcc_shim.py` as `emcc` on the PATH (zig from pip).
- **Load:** fm1-emu with `FM1_STRICT=1 --mhz 245` is a real FM-1 within a few percent (r18's SPEED table, both). `emu_one.sh "name|preset turns|keys|notes|ms"`. SEL doesn't change the page while a knob is still turning, so leave 300 ms after a long turn.
- **After adding code**, run `emu_drums.sh` again: code elsewhere moves the hot loops about in the flash's cache, some percent either way.
- **Checks:** `all_checks.sh` (seq, play, fuzz with sanitizers; `run.sh`; the presets page end to end), `shed.c`, and `loud check`. With `-DTHREADS -fsanitize=thread`, seq.c finds only ORBIT's harmless early reads (`orbit_half`).
- **Loudness:** a new preset or engine goes through `tools/check/loud.c` (its engine's trim is in `vol_to = ...`). New VOLUMEs change the fingerprints in `tests/presets.txt`: `sysex_out` after the list request prints the new ones.
- **A release:** RELEASE in `app/user.h`, the same in hex in `tests/presets.txt`, "pump rNN" in `e2e.js`; README's table and notes; `help/index.html`; `release.sh N`. A released file never changes.
- **Room left (r29):** image 560 of 581 KB (581,564 B); RAM one budget since r28 (`ram_layout = "packed"`), some 10 KB free over the 8 KB the build keeps; the pool some 300 bytes (an engine's tables can share `zcmem`, as OPL's do: one engine plays at a time); `PLAT_SPARE` full. Flash can grow by some 240 KB more: `app_end` in fm1.toml up to 0xD0000, the lowest of the saves in `APP_STORE_MAP` (untried: read fm1-base's "A bigger app slot" first). A SysEx message to the FM-1 is at most 640 bytes. A step (`step_t`) has a bit unused in each of `n[]`; `pat_t.ramp` has two; `len` needs all of its eight.
- **The drums' saves** are three objects: `OBJ_DRUM` as r20 to r26 have it, `OBJ_BASS` (r27), `OBJ_DRUMX` (r28: kits, edits, locks). What is new goes into another, or older versions lose what is there. To check: `flash_dump` in one version's simulator script, `flash_load` in another's.
- **Numbers that are saved and may not move:** engines, settings, presets' places, a lock's number (`LOCK_ENG`, `LOCK_FX`). OPL has 368 to 423; a new engine: locks from 424 up; extra effects have 356 to 367.

## Next

(r27 to r29 did the review of r26, the bass, the drums' sound editing, locks, WHEN and fills, four kits, and beats and kits to and from Thunder Plus.)

0c. **Perhaps, not decided (the user is interested, 25 Dec 2026): punch-in effects** on a page to perform on, held on the keys, as Thunder Plus's FLX. The ones without a buffer (filter sweeps, crush, gate) are small; stutter, reverse, tape stop and half speed need the last beat's sound, and the pool has some 8 KB left: they would borrow the delay's line (`fxd`), so the echoes stop meanwhile. The user decides after GLOSS is out: then say what room is left, show a plan and ask.
1. **GLOSS** (pump GLOSS, hyperpop), engine 7, as r27. Chosen over VECTOR, whose wave bank is too big. What was worked out:
   - Settings and presets: all 32 of `GlossParams.hpp`'s, by the same names (Thunder Plus has it as `pgloss`); locks from 424 on, `LOCK_IDS` 480. How OPL was wired in (commit "FM-1 r22") is the pattern: `dsp.h`, `play.h`, `dsp.c`, `app.c`, `gen_presets.cpp`, `presets/index.html`, `site/index.html`, `help/index.html`, the tables in `tools/check/*.c`, `own_glide`.
   - **Flash first:** 555 of 572 KB. `preset_t` keeps MAXP (56) floats for every engine: tables as wide as each engine's settings save some 11 KB (`dsp_set` copies MAXP: copy `NPS[e]` and zero the rest).
   - Voices at twice the rate, as the plugin, down through ACID's half-band (`AHB`); 6 voices over both cores. SUPER: PolyBLEP saws (`ac_saw`) for the plugin's tables.
   - PLUCK's strings and DIGI's tables in the pool that ZIP and COIL use (`zcmem`, `chf`, `csec`: one engine plays at a time). PLUCK at the plain rate from some 30 Hz up. DIGI: 16 waves of 512 samples at 5 band limits, made with `zip_fft` some 8 a block after the engine is chosen (all of them take some 11 ms, too long for one block).
   - K1 to K4 on MAIN: the machine's four, under its own names (`kMachineControls`): the names on the screen depend on MACHINE.
   - Then `loud.c`, a comparison with the plugin as `ocmp.cpp`, `shed.c`, `emu_drums.sh`.
2. Perhaps: clearing a single lock; more notes for COIL and MODAL with the effects on (`fx_limit`), now that there is room; M-VAVE's SMK-37 (the same chip, another panel: 16 RGB pads, 8 encoders, 4 faders; needs its board code, and one to test on).
