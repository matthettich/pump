# pump on other hardware

What of this firmware is the instrument, what is the FM-1, and what another device takes. Written 27 December 2026, at r64.

## What is what

| Part | Files | On another device |
|---|---|---|
| Engines, effects, drums, sequencer, second track, locks, punch-ins | `app/dsp.c` and what it includes (`gloss.h`, `opl.h`, `acid.h`, `drums.h`, `seq.h`, `two.h`, `locks.h`, `fx.h`, `punch.h`), `presets.h`, `zip_frames.c` | As it is. Plain C, single precision, no libraries. It renders blocks of 256 at 44.1 kHz and builds for the PC, the browser, the FM-1 and a Cortex-M7 already |
| The screen's pictures | `view_*` in `app/app.c`, on `cv_*` and `add_*` | The ideas and most of the arithmetic; they are drawn for 240 x 144 |
| Pages, knobs, buttons, keys | the rest of `app/app.c` | New: four knobs, 27 piano keys and 14 buttons are all through it |
| Saving, presets over SysEx | `play.h`, `user.h`, `usb.h` | The formats stay, the storage under them is the device's |
| The device | fm1-base (`plat.h`) | New: audio, second core, storage, MIDI, screen, controls |

The app asks little of `plat.h`: the time (`plat_ms`, `plat_ticks24`), controls (`plat_buttons`, `plat_keys`, `plat_enc`), lights, MIDI in and out, storage (`plat_store_load`, `plat_store_save`), the load, and a second core (`plat_cpu2_*`, optional: without it `both()` does the two halves in turn).

## The load on a Cortex-M7

`tools/dev/m7/run.sh`: instructions counted in qemu, 4 notes (WOB and ACID 1), at 550 MHz and **one instruction a cycle**. A real chip does some 0.7 to 1, so divide by that. Without the effects and the screen. An estimate, until it is timed on a board.

| Engine | Typical | Heaviest | Longest block |
|---|---|---|---|
| ORBIT | 14 % | 21 % | 21 % |
| MODAL | 9 % | 22 % | 23 % |
| WOB | 7 % | 13 % | 13 % |
| ZIP | 11 % | 25 % | 37 % |
| COIL | 27 % | 32 % | 33 % |
| ACID | 4 % | 6 % | 6 % |
| OPL | 4 % | 4 % | 4 % |
| GLOSS | 10 % | 16 % | 18 % |

So about four synth tracks of typical sounds beside the drums, or two if one is COIL. The FM-1 has two cores at some 245 MHz and plays one engine and a light second one.

## What has to change for more than two tracks

- `trk_t` already holds an engine's settings, notes and allocator, but only ACID and OPL keep their sound's state in it (GLOSS's code serves either track since r75, but there is one set of its voices, lent to the second track). ORBIT, MODAL, WOB, ZIP, COIL and GLOSS are still one of each: their voices are statics and have to move into the track.
- Memory: ZIP, COIL and GLOSS share 96 KB (`zcmem`), so only one of them can sound. A track of either needs its own.
- The second track (`two.h`) is a sequencer of its own beside `seq.h`. With more tracks both should be one, used once a track.

## Devices

| | For | Against |
|---|---|---|
| Drumboy Pro ($295, a kit without soldering) | Cortex-M7 at 550 MHz, 16 MB more memory, 540 x 960 colour, 8 knobs, 42 keys; MIT; firmware from the SD card | No USB MIDI or audio, one core, no piano keys |
| Behringer KICK (target $150) | Linux, 7-inch touch screen, 16 pads, 4 knobs; its code is out | Not on sale, chip not named; AGPL for what is built on its code |
| Akai Sample Key | 25 keys, speaker, screen, meant to be changed | No price, date or chip yet |
| MPC One and Force | Several instruments at once | A plugin inside the MPC: its sequencer, not this one |

News is expected at NAMM, 28 to 30 January 2027.

## In which order

1. The other engines' state into `trk_t`, one engine a release, on the FM-1. `same.c` proves that nothing sounds different. It helps every device; time each one, since the FM-1's cache has minded such moves before (COIL, r51).
2. `app.c` in two: the pictures and the settings' logic, and the FM-1's pages.
3. The new device's `plat.h`: sound first, with one engine and MIDI. Time it there before going on.
4. Its pages.
