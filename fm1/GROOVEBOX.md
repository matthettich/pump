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
