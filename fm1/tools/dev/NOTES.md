# Working on the FM-1 firmware

For whoever picks this up. The scripts here are those used so far; their paths (`/tmp`, `/home/claude`) are of the machine they ran on.

- **Setup:** fm1-base at 6701f09b64f5ae2ec0f1a79f69b8b72af5f19bd5 (with its submodule), fm1-emu at 80943d68cb508865701e057a755be468e51d8837 (`cargo build --release`), the JieLi toolchain and SDK from DimmKirr/setup-fm1-toolchain's releases (`env.sh`). `diag.patch` goes on a second copy of fm1-base: its CPU field shows the longest block instead of the average. The web build ran without emscripten, through `emcc_shim.py` as `emcc` on the PATH (zig from pip, linked as `/tmp/zig`). fm1-emu needs `libasound2-dev` and `libudev-dev`. To see that it is all in place: main builds the newest released file byte for byte.
- **Load:** fm1-emu with `FM1_STRICT=1 --mhz 245` is a real FM-1 within a few percent (r18's SPEED table, both). `emu_one.sh "name|preset turns|keys|notes|ms"`. SEL doesn't change the page while a knob is still turning, so leave 300 ms after a long turn. `PUNCH="F3 D5" emu_drums.sh` holds punch-ins down (F3 is the lowest key).
- **After adding code**, run `emu_drums.sh` again: code elsewhere moves the hot loops about in the flash's cache, some percent either way. And what is done every chunk (`seq_tick`) counts eight times what is done once a block: a few lines there cost r38 3 % and late blocks, once a block nothing. `punch_half` in RAM was no lighter. The longest block also depends on where a chord falls between the drums' hits, 3 % either way: before looking for a cause in the code, compare two versions with `emu_moments.sh` (r43: seven ways to place the code made no difference).
- **Checks:** `all_checks.sh` (seq, play, punch, fuzz with sanitizers; `run.sh`; the presets page end to end), `shed.c`, and `loud check`. With `-DTHREADS -fsanitize=thread`, seq.c finds only ORBIT's harmless early reads (`orbit_half`).
- **Loudness:** a new preset or engine goes through `tools/check/loud.c` (its engine's trim is in `vol_to = ...`). New VOLUMEs change the fingerprints in `tests/presets.txt`: `sysex_out` after the list request prints the new ones.
- **A release:** RELEASE in `app/user.h`, the same in hex in `tests/presets.txt`, "pump rNN" in `e2e.js`; README's table and notes; `help/index.html`; `release.sh N`. A released file never changes.
- **Room left (r50):** image 579 of 581 KB (579,288 of 581,564 B: 2 KB); `font_pack` would give some more (`APP_BIG_FONT FONT_M` is in, 9 KB; back to FONT_L once the slot is bigger). RAM one budget since r28 (`ram_layout = "packed"`), 1.1 KB free over the 8 KB the build keeps; the pool some 300 bytes (an engine's tables can share `zcmem`, `zre`, `zim`, `chf` and `csec`, as OPL's and GLOSS's do: one engine plays at a time); `PLAT_SPARE` full. A SysEx message to the FM-1 is at most 640 bytes. A step (`step_t`) has a bit unused in each of `n[]`; `pat_t.ramp` has two; `len` needs all of its eight. The store has one free pair of sectors, 0xE5000.
- **The bigger slot (r47, on branch `fm1-r47`, not in main):** `app_end = 0xD0000` in fm1.toml, 250 KB more. It is r46 (not r50) with 240 KB of test data that it looks over at the start ("BIG SLOT OK"). `tools/dev/slot_test.py OLD.fwsc NEW.fwsc` there proves it with the real update loader: saves the same bytes up and back, a power cut half way, the slow protocol. Don't build on it before it has run on a real FM-1. Then: merge that branch, without `SLOT_TEST` and `slot.h`.
- **Saving:** through `store_get` and `store_put`, or a changed object may be taken for saved.
- **The drums' saves** are three objects: `OBJ_DRUM` as r20 to r26 have it, `OBJ_BASS` (r27), `OBJ_DRUMX` (r28: kits, edits, locks). What is new goes into another, or older versions lose what is there. To check: `flash_dump` in one version's simulator script, `flash_load` in another's.
- **Numbers that are saved and may not move:** engines, settings, presets' places, a lock's number (`LOCK_ENG`, `LOCK_FX`). OPL has 368 to 423, GLOSS 424 to 479; a step's punch-ins 480, those that begin there 481; a new engine: locks from 482 up; extra effects have 356 to 367.

## Next

(r30: GLOSS. r27 to r29 did the review of r26, the bass, the drums' sound editing, locks, WHEN and fills, four kits, and beats and kits to and from Thunder Plus.)

(r34 to r42: the punch-ins, all thirteen, and recorded; `punch.h`, README. r40: OPL's screen; r43: MODAL's and ACID's.)

1. The bigger slot, once r47 has been tried (above).
2. A second synth track: measured, planned in GROOVEBOX.md, to be agreed on; it needs the bigger slot.
3. Perhaps: more notes for COIL and MODAL with the effects on (`fx_limit`), now that there is room; M-VAVE's SMK-37 (the same chip, another panel: 16 RGB pads, 8 encoders, 4 faders; needs its board code, and one to test on).
