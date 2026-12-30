# A groovebox: drums beside the synth

Built in r20 (README, Drums); this was the plan, with what was measured before the FM-1's second core was used. The FM-1 plays one engine at a time; this adds a drum section that plays along with it, on its own lanes of the same patterns.

## What it is

- Four drum lanes: **kick, snare, hat, perc**. Each is synthesised: no samples, so nearly no memory. Snare covers clap, hat has closed and open, perc goes from tom to blip.
- Four kits (DEEP; SHARP, clicks but for its kick; SPLINTER; STATIC), and four knobs a lane: TUNE, DECAY, TONE, LEVEL.
- Every pattern gets its own drums, so song mode, copy and paste, SWING and RATE work on both. Steps have three levels (soft, normal, accent), a chance and up to 4 hits.
- **Pump:** the kick ducks the synth by a set amount. It costs next to nothing and does a lot.

## What fits (measured)

A prototype with all four voices sounding on every step, in fm1-emu at 360 MHz, worst single block:

| | r12 | with drums |
|---|---|---|
| COIL, BELL SPRING, 4 notes | 93 % | over: one block late |
| COIL, with the delay and reverb, 3 notes | 85 % | 91 % |
| MODAL, BOWED STRING, 6 notes | 91 % | 96 % |
| MODAL, with the delay and reverb, 5 notes | 85 % | 90 % |
| ZIP, with the effects, 6 notes | 81 % | 87 % |
| ORBIT, with the effects, 6 notes | 64 % | 69 % |

So drums cost about 6 %. While they run, COIL plays 3 notes (2 with the delay or reverb) and MODAL 5 (4). ORBIT, WOB and ZIP lose nothing.

Memory is the tighter limit. 1.9 KB of RAM is left after r12. The undo, copy and save buffers (5.6 KB) can move to the sound memory if the delay line gets shorter: 0.69 s becomes 0.60 s, so a quarter note fits down to 100 BPM rather than 87, and longer times are halved as they are now.

## Playing it

- **SEQ** on the sequencer's page switches between SYNTH and DRUMS.
- On DRUMS the 16 white keys are the 16 steps: tap one to put a hit there, again for an accent, again for a soft one, again to clear it. The first four black keys pick the lane (and play it), the next four mute them.
- K1 to K4 are the lane's sound. SEL: the lane's sound, its steps (CHANCE, HITS, EUCLID, SHIFT), the kit (KIT, PUMP, DRUM LEVEL, DICE).
- With REC on, the black keys record drums as they are played, over the synth.
- MIDI notes on channel 10 play the drums.

## Order of work

1. **Try r12 on the real FM-1 first**: the CPU field with COIL chords and MODAL BOWED STRING. If it shows more than the emulator does, the voice limits above come down before anything is added.
2. Memory: the buffers moved, the delay shortened.
3. The four voices and kits, and the voice limits; timed again.
4. Lanes in the patterns: 64 bytes a pattern, in a store object of their own (0xD4000 is free), so what is saved now still loads.
5. The DRUMS page, keys and recording.
6. Checks as for the synth: timing, stuck states, saving, every combination of engine, drums and effects under strict timing.

Later, each on its own: parameter locks for drums; drum patterns to and from Thunder Plus; pump ACID as a sixth engine (one voice, light); USB audio into the computer (it needs buffers: to be tried once the memory is sorted).

## To decide

- The kits' character: closer to analog drum machines, or to the glitchier end of the engines here.
- Whether losing a COIL and a MODAL note while drums run is fine, or drums should drop out first.

## A second synth track (measured with r46, built from r54 on)

Longest block in fm1-emu at 245 MHz, above an engine at rest: OPL 8 % for 4 notes, ACID 19 % (it has one), GLOSS 26 % for a note, 39 for three. With a new beat and bass line beside them, the engines take: ORBIT 32 % (6 notes), WOB 38, MODAL's BOWED STRING 58 (4) and 86 with two punch-ins (6), ZIP's SOFT ZIPPER PAD 74 (4), COIL's BELL SPRING 59 (2), 78 (3), 96 with two punch-ins (4).

| Second track | Beside ORBIT, WOB, ACID, OPL | Beside ZIP, MODAL | Beside COIL |
|---|---|---|---|
| OPL, 4 notes | as they are | 4 notes | 3 notes |
| ACID | as they are | 4 notes | 2 notes |
| GLOSS, 1 note | as they are | 3 notes, at the limit | no |

Memory: 1.1 KB is free. A second track's steps take 3.6 KB for the eight patterns, its locks another 3.7, OPL's tables 5 (they are in ZIP's and COIL's memory now), its voices and settings about 1. GLOSS would need 12 KB a note more. All of it can only come from the delay's line (60 KB, 0.69 s): some 10 KB without locks of its own makes it 0.57 s, 14 KB with them 0.53.

Plan, in steps of a release each:

1. The engines' settings, voices and allocator as a struct each, so that two can play; nothing to hear, every check the same. **Done in r51.**
2. The second track with OPL and ACID: its own notes in every pattern, a level, a mute, and MIDI. Locks of its own (agreed 27 December: 3.7 KB, so the delay's line gets some 0.53 s), dry or through the same effects. Its saves in the free pair at 0xE5000, so older versions leave them alone. **Done in r54**, in the slot there is (r53 made the room); its locks are at 0xCE000, the delay's line kept 0.55 s, since OPL's tables found room elsewhere.
3. Its page: SEQ goes notes, second track, drums, sound. **Done in r55.**
4. Then, if wanted: GLOSS with one note beside the light engines. **Done in r75** (30 December), as designed below, without MODAL. Measured in fm1-emu at 245 MHz, a beat and bass line under six notes of the synth's (OPL's ORGAN four, ACID one) and track 2's note: longest block beside ORBIT 71 %, WOB 81 (HYPER CHORD; 76 with HARP PLUCK and GLASS KEYS), OPL 61, ACID 67; none late. Beside MODAL's BOWED STRING (three notes): 90, 88 and 83 %, none late; with two punch-ins one block late, with the delay and reverb 98 %: left out.

### Step 4 as it was built (r75)

It takes no memory of its own. GLOSS has one set of voices and settings (`gv`, `gs`, `gx`, `gd` in gloss.h), and the second track borrows it whenever the synth is not GLOSS: the two never play GLOSS together. (The 12 KB above were for a string of its own, so that it could play beside ZIP: not in this step. r74's 16 KB stay free.)

- **Beside which engines.** ORBIT, WOB, ACID and OPL: `two_fits(e)`. Beside ZIP, COIL and GLOSS its memory is theirs (the strings and six waves in `zcmem`, the other waves in `chf` and `csec`, WIDTH's delay in `zim`); beside MODAL only the time is short (58 % and 26 %: tried last, with `two_cap` at 3, and left out, since a block was late with two punch-ins). Where it does not fit the track is silent and its page says so (WAITS FOR and the engines' names); its notes, locks and sound stay.
- **gloss.h under `(*tk)`.** Move its `#include` in dsp.c between acid.h and opl.h's `#define TK (*tk)`, so `P`, `vm`, `newest`, `vol_to`, `drop` are the playing track's. Then, for the track that is not seen: one voice (`vm_setup(seen() ? GLOSS_VOICES : 1, ...)`); its string in `zcmem.gloss.line[GLOSS_VOICES - 1]` (`gline`; line 0 is under OPL's tables when the synth is OPL, lines 0 and 1 under MODAL's voices); every write to `dsp_view` (`voices`, `clev`, `zw`, `zgrab`, `gnotes`) and `gs.seeing` only `if (seen())`, as opl.h does; `gloss_render` for it calls `gloss_half(0)` itself with `half[0]` its one voice and `half[1]` 0 (no second core: `two_run` comes after the synth's halves are back). `static int tail` and `w1`, `w2` in `gloss_render` are fine shared, since only one plays.
- **The waves.** `apply()` forgets DIGI's waves (`gd`) whenever the synth takes an engine other than GLOSS. With GLOSS on the second track that must happen only when the synth takes ZIP or COIL (which write there); else a DIGI note on track 2 would fall silent at every preset of the synth's.
- **Coming and going (two.h).** In `two_block`: when `tw.en == ENG_GLOSS` and the synth's engine no longer fits, `TWO(two_kill()); two_ended(); tw.en = -1; tw.asleep = 1` (the settings stay in `set2`, `want2_eng` stays GLOSS). When `tw.asleep` and it fits again, take the sound as a fresh one (`fresh = 1`: `gloss_quiet`, since the synth's GLOSS or ZIP has been in it). While asleep nothing of the track may reach gloss.h: not `two_set` (it would overwrite the synth's `gs`), not a note. `tw.en < 0` already keeps all of that out. Order: `two_block` must see the synth's new engine before anything of track 2 renders in that block, and the synth's `apply(1)` for ZIP, COIL or GLOSS comes at a block's start, so check `two_fits(tr1.eng)` again in `two_run`.
- **The click.** The synth's sound changes after one block faded to silence (`fading` in dsp_block). If the sound on its way does not fit beside GLOSS and track 2 sounds, track 2 has to fade in that same block (`tw.fading = 1` from there), or its note is cut at full level.
- **Time.** GLOSS 26 % for its note; `two_cap`: 8 beside the four light engines. `emu_two.sh` gets a third row of runs (track 2 GLOSS: PLUCK, SUPER and DIGI presets, the heaviest) and `speed.h`'s shedding has to know it.
- **The app (app.c).** `two_read` (line 291) and the SOUND knob (1501): OFF, ACID's presets, OPL's, then GLOSS's 25 (`TW_SPEC[TW_SOUND].hi`); the engine key (1652) goes ACID, OPL, GLOSS; `two_ok` at load (584) takes `ENG_GLOSS + 1`; a change of GS_MODE is a fresh one (1590, as OL_VOICES is). The pages, locks (`LOCK_ENG` has GLOSS at 424) and presets follow `cur_eng()` already. Its picture on the track's page: look at it in the simulator, it reads the synth's `dsp_view`.
- **Older versions.** r74 and before refuse a saved second track whose engine is GLOSS (the check at 584) and start with the track off, level and channel at their defaults; its notes and locks are kept. Say so in the README; `emu_store.sh` both ways.
- **Checks.** tools/check/two.c and tracks.c with GLOSS as the second track; share.c: the synth's OPL and MODAL sound the same with a GLOSS PLUCK note on track 2 as without (the string is not under their memory), and track 2's GLOSS the same after the synth went to ZIP and back as before; `same.c` unchanged for the synth's GLOSS (the include moved: time the synth's GLOSS again, `emu_drums.sh` g_hyper, l_hyper_fx).
- **Guide.** help/index.html's second-track part: GLOSS, one note, which engines it plays beside.
