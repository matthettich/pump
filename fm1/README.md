# pump on the FM-1

ORBIT, MODAL, WOB, ZIP, COIL, ACID, OPL and GLOSS as one firmware for the M-VAVE FM-1, on [fm1-base](https://github.com/charlesvestal/fm1-base) (MPL-2.0). PRESET runs through all 151 sounds and changes engine on the way; ALGORITHM goes straight to the next engine.

## Firmware

Install files, newest last. Back up the unit first.

| File | Engines | Tested on |
|---|---|---|
| `firmware/pump-fm1-4-engines.fwsc` | ORBIT, MODAL, WOB, ZIP | fm1-emu |
| `firmware/pump-fm1-5-engines.fwsc` | the same and COIL | fm1-emu and a real FM-1 (2026-12-24): works well apart from now and then a click, on ZIP's Sung Vowels and COIL's SHIMMER CLUSTER with several notes |
| `firmware/pump-fm1-5-engines-r2.fwsc` | the same; the clicks fixed (below) | fm1-emu |
| `firmware/pump-fm1-5-engines-r3.fwsc` | the same, with SEL, EDIT, LFO and ARP | fm1-emu |
| `firmware/pump-fm1-5-engines-r4.fwsc` | the same, with a sequencer (SEQ, PLAY, REC), effects (FX) and GLO. **Use r7: tapping REC can empty the pattern** | fm1-emu |
| `firmware/pump-fm1-5-engines-r5.fwsc` | the same, with parameter locks. **Use r7: tapping REC can empty the pattern** | fm1-emu |
| `firmware/pump-fm1-5-engines-r6.fwsc` | the same, with a review's fixes. **Use r7: changing to COIL can crash it** | fm1-emu |
| `firmware/pump-fm1-5-engines-r7.fwsc` | the same, with a second review's fixes | fm1-emu |
| `firmware/pump-fm1-5-engines-r8.fwsc` | the same, with a third review's fixes: small ones, for recording | fm1-emu |
| `firmware/pump-fm1-5-engines-r9.fwsc` | the same, with a fourth review's: smaller still | fm1-emu |
| `firmware/pump-fm1-5-engines-r10.fwsc` | the same, with a fifth review's: for recording from MIDI | fm1-emu |
| `firmware/pump-fm1-5-engines-r11.fwsc` | the same, with presets of your own, to and from Thunder Plus | fm1-emu |
| `firmware/pump-fm1-5-engines-r12.fwsc` | the same, with a song mode, patterns with a sound of their own, copy and paste, an acid line and even rhythms, MIDI clock out | fm1-emu |
| `firmware/pump-fm1-5-engines-r13.fwsc` | the same, with a review's fixes for the song and the presets. **Use r14: HOME held while a song changes presets can delete the wrong one** | fm1-emu |
| `firmware/pump-fm1-5-engines-r14.fwsc` | the same, with that fixed | fm1-emu |
| `firmware/pump-fm1-5-engines-r15.fwsc` | the same; storing a preset just as a pattern begins no longer holds up that pattern's sound | fm1-emu |
| `firmware/pump-fm1-5-engines-r16.fwsc` | a speed test, a guard against too many notes, lighter high notes in ORBIT, fewer clicks in ZIP, SEL + K1 for the step, USB recording at full level. **Use r17: this one's guard takes notes away far too early, from 29 % on** | fm1-emu |
| `firmware/pump-fm1-5-engines-r17.fwsc` | WOB a good deal lighter, steps with locks flash, a speed test that can't hold the FM-1 up | fm1-emu |
| `firmware/pump-fm1-5-engines-r18.fwsc` | both of the FM-1's cores: the heavy sounds take a little over half the time | fm1-emu, at the speed measured on a real FM-1 |
| `firmware/pump-fm1-r19.fwsc` | and ACID, a ring modulator and a flanger | the same |
| `firmware/pump-fm1-r20.fwsc` | and drums beside the synth | the same |
| `firmware/pump-fm1-r21.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r22.fwsc` | and OPL, and all sounds about equally loud | the same |
| `firmware/pump-fm1-r23.fwsc` | the same; a little lighter, and OPL's sustain can be turned under a held note | the same |
| `firmware/pump-fm1-r24.fwsc` | the same; steps can slide, play only some times round, and ramp their hits | the same |
| `firmware/pump-fm1-r25.fwsc` | the same, with a review's fixes to those | the same |
| `firmware/pump-fm1-r26.fwsc` | and a kit for each drum, and the sequencer in four colours | the same |
| `firmware/pump-fm1-r27.fwsc` | and a bass beside the drums, each step with a note of its own | the same |
| `firmware/pump-fm1-r28.fwsc` | and all of a drum's sound to edit, locks, fills and WHEN for the drums, four more kits | the same |
| `firmware/pump-fm1-r29.fwsc` | the same, with a review's fixes, and beats and drum sounds to and from Thunder Plus | the same |
| `firmware/pump-fm1-r30.fwsc` | and GLOSS | the same |
| `firmware/pump-fm1-r31.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r32.fwsc` | the same, with another's | the same |
| `firmware/pump-fm1-r33.fwsc` | the same, with one fix more | the same |
| `firmware/pump-fm1-r34.fwsc` | and punch-in effects: FX held, a white key each | the same |
| `firmware/pump-fm1-r35.fwsc` | and stutters, reverse, tape stop and half speed among them | the same |
| `firmware/pump-fm1-r36.fwsc` | the same, with a review's fixes to those | the same |
| `firmware/pump-fm1-r37.fwsc` | the same, with one fix more | the same |
| `firmware/pump-fm1-r38.fwsc` | and punch-ins recorded into patterns | the same |
| `firmware/pump-fm1-r39.fwsc` | the same, with a review's fixes to that | the same |
| `firmware/pump-fm1-r40.fwsc` | and OPL's algorithm on its screen, at work; recorded punch-ins begin anew each time round | the same |
| `firmware/pump-fm1-r41.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r42.fwsc` | the same, with the rest of them | the same |
| `firmware/pump-fm1-r43.fwsc` | and new screens for MODAL and ACID | the same |
| `firmware/pump-fm1-r44.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r45.fwsc` | and eight more drum kits | the same |
| `firmware/pump-fm1-r46.fwsc` | and a lighter SAVE, EDIT held to go back to what was saved, and one lock cleared alone | the same |
| `firmware/pump-fm1-r48.fwsc` | the same, with a review's fixes (r47 is a test of a bigger app slot, on branch `fm1-r47`) | the same |
| `firmware/pump-fm1-r49.fwsc` | and more of them | the same |
| `firmware/pump-fm1-r50.fwsc` | two rare cases with HOME and EDIT held | the same |
| `firmware/pump-fm1-r51.fwsc` | nothing to hear: ready inside for a second track | the same |
| `firmware/pump-fm1-r52.fwsc` | r50's first case also while a song plays | the same |
| `firmware/pump-fm1-r53.fwsc` | nothing to hear: 125 KB of room in the slot there is, and the big start-up name again | the same |
| `firmware/pump-fm1-r54.fwsc` | and a second track, ACID or OPL beside the synth, over MIDI | the same |
| `firmware/pump-fm1-r55.fwsc` | and its own pages, played from the keys; a new look for the sequencer | the same |
| `firmware/pump-fm1-r56.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r57.fwsc` | three rare cases with notes held or recorded over MIDI | the same |
| `firmware/pump-fm1-r58.fwsc` | the drums' screen drawn as the sequencer's | the same |
| `firmware/pump-fm1-r59.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r60.fwsc` | fewer clicks: BELL SPRING, SOFT ZIPPER PAD and others keep within their time | the same |
| `firmware/pump-fm1-r61.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r62.fwsc` | the same, with another's | the same |
| `firmware/pump-fm1-r63.fwsc` | GLOSS's screen: a lipstick that shows the sound | the same |
| `firmware/pump-fm1-r64.fwsc` | COIL's screen: slinkies that show the sound | the same |
| `firmware/pump-fm1-r65.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r66.fwsc` | the drums play the synth: four connections an engine | the same |
| `firmware/pump-fm1-r67.fwsc` | the same, with a calmer screen for COIL and OPL's in amber and green | the same |
| `firmware/pump-fm1-r68.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r69.fwsc` | GROW: a pattern that changes a little each time round | the same |
| `firmware/pump-fm1-r70.fwsc` | the same, with a clearer screen: the page in the header, PLAY and REC at the bottom | the same |
| `firmware/pump-fm1-r71.fwsc` | the same, with a review's fixes | the same |
| `firmware/pump-fm1-r72.fwsc` | GROW on the second track too | the same |
| `firmware/pump-fm1-r73.fwsc` | the same, with 6 KB of memory won back for what comes next | the same |
| `firmware/pump-fm1-r74.fwsc` | the same, with 10 KB more memory won back (16 KB spare) | the same |
| `firmware/pump-fm1-r75.fwsc` | and GLOSS, one note, as the second track beside ORBIT, WOB, ACID and OPL | the same |
| `firmware/pump-fm1-r76.fwsc` | the same, with a tighter low end | the same |

r2: the limiter sees a peak coming and turns down for it (it cut the tops off when loud notes lined up); COIL fades a ringing spring before another note takes it, and is 3 dB lower and lighter; LATE and a count take the place of CPU on the screen if a block was ever not ready in time.

r3: SEL, EDIT, LFO and ARP work (below), and a review's fixes: COIL's WOBBLE (it did nothing), a ZIP note that could hang, MODAL chords bent out of tune, and MIDI notes sent with a preset change.

r4: SEQ, PLAY, REC, FX and GLO work (below). A COIL chord's springs are set up over two blocks: all four at once took 97 % of one. What r3 saved still loads; r3 doesn't read what r4 saves.

r5: parameter locks (below). DELAY and REVERB are now how much goes into them, so echoes ring on when they are turned down. MIDI's continue goes on from where it stopped. What r4 saved still loads.

r6: a tap of REC, ARP or SEQ could count as a hold, every other millisecond: REC emptied the pattern (r4, r5), ARP opened its page (r3 on). Also: a note held by the keys no longer ends when the sequencer lets go of the same pitch, or the other way round; keys still down play on when ARP goes off; a recorded note keeps its length over the change to another pattern; changing MIDI CH ends the old channel's notes; and if the power goes during SAVE, locks that don't belong to the pattern saved are dropped. What r5 saved still loads.

r7: changing to COIL with several notes held and the delay or the reverb on wrote outside its voices (r6 only) and could crash. A note recorded over the change to a pattern at another RATE gets its length in its own steps, and SHIFT or DICE meanwhile leaves the steps alone; changing MIDI CH ends only the notes that came in by MIDI; a lock on a step past the pattern's end no longer limits the voices. (r5's locks were saved without the check r6 added: if the power went during an r5 SAVE, or during the first SAVE after it, look over that pattern's locks.)

r8: stopping while a recorded key is down keeps the length it had by then; a chord entered by hand stays in its step if another pattern is chosen meanwhile; SHIFT and DICE in one pattern don't touch what is being recorded into another. The web page says so when the browser won't keep a save.

r9: recording the arpeggiator at a full GATE keeps each step's length when a pitch repeats; more than eight keys held are recorded at their lengths; a chord half entered when its pattern is moved or emptied starts anew.

r10: notes that arrive together with a MIDI start are recorded into the take they belong to (one could land on the step being edited); a note recorded just before the change to another pattern no longer mutes that pattern's first step.

r11: 56 places for presets of your own, and SysEx to move them (below). A step's LENGTH turned while its key is still down stands; a MIDI start keeps its place when 64 messages wait before it. What r10 saved still loads.

r12: SEQ has two more pages, SONG and SEQ MAKE, and GLO a second with CLK OUT. What r11 saved still loads; r11 doesn't read the sound or the patterns r12 saves (the presets of your own it does). r10 and before don't know presets of your own: go back to one with such a preset saved as the sound, and it starts from its default. Every preset has a fingerprint now, so a delete from the computer, a pattern's sound and the sound at the start only ever mean that one.

r13: MIDI's start brings the first pattern's sound with its first note (it could begin with that of the entry chosen); a pattern's sound comes also if a knob is turned at that moment; a preset deleted while a pattern waits with it isn't played any more; and the computer can't write over a place that has a preset in it. It reads what r12 saved and the other way round.

r14: HOME held deletes only the preset it was pressed on; if the song goes on to another meanwhile, nothing is deleted. (r12 and r13 deleted the one it had come to.) A deleted preset is taken back at once from a pattern waiting with it.

r16: ZIP's new loop comes in over 4 ms where XFADE is 0 (the plugin cuts, a click each time), and its filter moves without steps. The computer records over USB at full level, wherever MASTER is. LATE is shown beside the load, not instead of it.

r17: WOB's partials turn round a circle instead of being looked up (the sound is the same to -99 dB): WALL OF PARTIALS overloaded a real FM-1. If a block still runs too long, WOB leaves out its highest partials.

r18: each engine's voices are shared between the FM-1's two cores (`both` in `dsp.c`; ZIP's new loops too, and WOB's partials). The samples are the same as from one core. If the second one fails it is left out until power-off (`cpu2_fallback`); the SPEED table says 2 CORES, or 1 CORE and why.

r19: ACID (pump ACID's voice, all five models; the tone within half a dB of the plugin's in most octaves, 6 dB lower to sit with the others; `tools/check/acmp.cpp`). FX has a fourth page, MOTION: RING and its FREQ (from 0.5 Hz, so a tremolo too), FLANGE and its RATE. What earlier versions saved loads, locks included (`LOCK_ENG`, `LOCK_FX`: a lock's number never moves).

r20: the drums (below, `drums.h`): four lanes, four kits, their own steps in every pattern. SEQ goes from the notes to the drums and then back to the sound. MIDI channel 10 plays them, so with MIDI CH at ALL the synth no longer hears that channel. They are an object of their own in the flash: older versions leave it alone.

r21: a step of several HITS plays all of them with SWING on, the synth's and the drums' (every other step lost some); a drum muted within such a step stops at once, and so does all of it at all sound off. Aftertouch from a keyboard no longer strikes drums (r20). ACID doesn't sound again when MODEL is turned to ACID just after a note; the flanger starts clean; SEL and K1 show the step picked while another bar plays.

r22: OPL (`opl.h`), two-operator FM as on the PC's sound cards, 8 notes, 24 presets, written from scratch. Its settings are pump PHASE's for its PC CARD 2-OP and it sounds as that does (within some 0.2 dB in most octaves; `tools/check/ocmp.cpp`), so its presets go to and from PHASE in Thunder Plus. Eight notes take 16 % of a block at most, 25 % with the delay and the reverb.

Every preset plays about as loud as every other. They were up to 25 dB apart (WOB's BAND SWEEP and ACID's RUBBER LOW against COIL's MUSIC BOX); now 98 of the 102 are within 0.6 dB, by ear-weighted level over notes and chords (`tools/check/loud.c`). The others are 1 to 4 dB lower: WOB's BAND SWEEP, whose VOLUME goes no higher, and three with sharp attacks. Each engine has a trim and each preset its VOLUME (`tools/loudness.inc`), so a preset's VOLUME is not the plugin's; nothing else of its sound has changed. Presets of your own keep the VOLUME they were saved with and get only the engine's trim: ORBIT +1 dB, MODAL +1.5, WOB +4.5, COIL -3.5, ACID +3.5. A sound kept with SAVE before r22 has its old VOLUME too: HOME brings the preset back with the new one.

r23: a held OPL note follows its operators' sustain when a knob, a lock or the LFO moves it; it kept the old one. SEL + K1 no longer lights K1's own setting. COIL's springs, the delay and reverb, the drums and ZIP's transform run from RAM (`HOT` in `dsp.c`), out of the way of the flash's cache: r22's new code had made the heaviest sounds a few percent slower, enough for a late block now and then with everything on. Longest block at 245 MHz with a new beat on DEEP: BELL SPRING 91 % (4 notes), BOWED STRING 81 (6); with the delay and reverb too, SHIMMER CLUSTER 94 (3), SOFT ZIPPER PAD 87 (6).

r24: SLIDE, WHEN, RAMP and fills in the sequencer (below), on a new page, SEQ WHEN. A step keeps them in bits that were free, so what earlier versions saved loads as it was; a lock or a song keeps its place.

r25: SLIDE ties two notes of the same pitch too, and after a step's last hit; it looks past steps that won't be played; a held key that comes back after a slide is in tune at once; RAMP is heard on WOB and ACID, which don't play by velocity.

r26: each drum can come from a kit of its own: SOUND, on K4 of DR KIT. KIT still changes all four. LENGTH has moved to K4 of DR MAKE. The sequencer, the drums and the song are drawn in teal, pink, purple and mustard: a colour a beat, a note, a drum, a pattern in the song.

r27: BASS, a fifth lane (below). The mutes have moved: they are the sixth to the tenth black key. The bass is an object of its own in the flash (`OBJ_BASS`), the drums are saved as r26 saves them. A note that comes back in WOB or ACID when another ends is as soft as RAMP made it; a slide ties also if a fill was pressed after the note before it had begun.

r28: EDIT on the drums' page, their locks, CHANCE past 100 %, and the kits NINE, TINY, LIQUID and RUST (below). BASS TONE is behind EDIT too. SEQ held on the drums' page sets the chosen drum's locks, no longer the synth's. What is new is saved in another object (`OBJ_DRUMX`), with a sum of each pattern's steps: locks whose steps an older version has changed are dropped. The RAM is one budget now (`ram_layout = "packed"`).

r29: the presets page moves the beats and the drums' sounds to and from Thunder Plus (messages 06 and 07, `app/user.h`; `presets/drums.js`). Fixed: PITCH goes on from its own value once REC is off; another step picked while a step's key is held keeps its own hit; a bass note ringing while nothing plays stops when muted; a slide past a FILL step that isn't played ties. Every engine's presets are as wide as its settings, which gives 12 KB of flash back.

r30: GLOSS (`gloss.h`), pump GLOSS's hyperpop engine: seven machines (RUBBER, CHIP, VOICE, SUPER, DIGI, PLUCK, BUBBLE), each with four controls of its own on the page MAIN, 6 notes, 25 presets, all of the plugin's settings. It sounds as the plugin does, within some 0.3 dB in most octaves (`tools/check/gcmp.cpp`; what starts at a random phase differs more down low), 4 dB lower before the presets' VOLUMEs. DIGI's waves are worked out in the first tenths of a second after the engine is chosen, the ones needed first. With a new beat and bass line, longest block at 245 MHz: HYPER CHORD 67 % (6 notes), 74 with the delay and the reverb; FIZZY DROPS 79. The screen's fonts are stored trimmed (`font_trim`): the same pixels, 25 KB less.

r31: a soft hit whose key is held to give it a lock keeps those it has, and several settings turned in one hold all stay; a lock from the computer with a value there isn't is left out. The presets page keeps the bass's PITCH in the kit, opens its own kit files, and tells parts of a song apart that differ only in length.

r32: with all 96 of a pattern's drum locks taken, a further one no longer leaves a hit behind; SAVE while a step's key is down saves the step whole; a beat from the computer ends what a held key was doing, and its locks go only with the steps they came with. r33: a step being tapped empty in one beat still loses its locks while another beat comes from the computer.

r34: punch-ins (`punch.h`). FX held, a white key is an effect over the synth and the drums for as long as it is down, whatever FX does meanwhile; several at once: F a low-pass that closes over a bar, G a high-pass that rises as slowly, A crush, B and C a gate in eighths and sixteenths (on the sequencer's beat, or from the key when nothing plays), D ring. FX opens its page when it is let go, not when it is pressed. Each side on a core of its own: one adds up to some 3 % to the longest block, five at once some 6 % (96 % on the heaviest sounds, none late).

r35: seven more, on the keys after those: E, F, G and A stutters of 1/4 to 1/32, B reverse (each eighth backwards during the next), C tape stop (two beats), D half speed (the first of every two beats, twice as long). They take what comes in from the key on, and keep it in the delay's line: 0.35 s in stereo, up to 0.7 s in mono (a beat at 120 is mono, half a beat stereo), longer is halved. So the echoes stop meanwhile, the line is emptied after, and the newest of these keys is the one that counts; from one stutter to a shorter one it is the same sound. A stutter adds some 1 % to the longest block, half speed up to 3 %; with five of the others 97 %, none late.

r36: a shorter stutter added before its slice is all in still begins at the first key, and when the newest of several held keys goes up, the one pressed before it takes over. Longest block now: one or two punch-ins add up to 5 %, 95 % at most on the heaviest sounds; six at once 99 %; none late. r37: all sound off (MIDI's CC 120) under a held stutter no longer leaves it silent until the key goes up.

r38: with REC on while PLAY runs, punch-ins go on the steps they are held over, from the nearest beginning of a step to the nearest, one step at least. A step's are one lock for all of them (number 480, a bit each), hold for that step alone, go by its WHEN and CHANCE, and don't end the knobs' locks before them. FX held, a red dot marks those the pattern has; HOME then deletes them all, or only those whose keys are down (DICE to the left undoes it); SEQ held on a step (from the sound's page), with FX: only that step's. Copy, SHIFT, songs and SAVE bring them along; r37 and before leave them out, and once one of those saves they are gone. The load is as in r37.

r39: punch-ins are recorded in the pattern that plays, whichever is on the screen, so none is lost where a song goes from one to the next; a MIDI start while one is held adds none to steps that weren't played; SHIFT takes effect on them at once; a key pressed on what a step is playing counts as the newest.

r40: OPL's screen is its algorithm (`view_opl`): a box an operator, with its WAVE in it as tall as the operator is loud and as fast as its RATIO, the feedback round the first, and what they send on running along the wires to the sound itself; a key makes them swell and sends a burst. Turned to ADD, the second slides under the first. A recorded punch-in begins anew on the step it was pressed on, each time round (another lock on that step, number 481, a bit each): a sweep held over the whole pattern stayed closed from the second time on. A key held as PLAY or REC goes on is pressed there. The sequencer's page shows them as a band under the steps, in their colours, with a gap where one begins. r38 and r39 play what r40 records but for that beginning. Longest block: 97 % with two punch-ins on the heaviest sounds, 98 with six, none late.

r41: a punch-in's key held goes before those recorded, though one of these begins meanwhile; recording over an earlier take ends that one's beginnings under the longer hold, and SHIFT meanwhile takes the new one's along; OPL's screen shows the operators with a step's locks on them, and counts its own notes, not COIL's. The sweeps' filters are lighter: 97 % again with two punch-ins, 98 with six. r42: a punch-in is recorded with its beginning or, the pattern's locks full, not at all; OPL's screen moves with legato and slid notes too. (r38 and r39 drop the beginnings of what is recorded here, and once one of them saves patterns, they are gone.)

r43: MODAL's screen is the object that MODEL names (`view_modal`): a bar, a marimba's, strings, a drum's skin, a plate, a bell, a tube or a glass, as a net of lines that turns slowly and bends with its first six modes, over all of the modes as before. ACID's is a vat (`view_acid`): the surface is the wave and stands as high as the filter is open, RESO makes bubbles, a key splashes, accents heat it. The screen is drawn as often as before (27 times a second under six bowed notes); its code is compiled small, 3 KB less. Longest block: 99 % with two punch-ins. With six at once on BELL SPRING's four notes and the drums, one block may be late now and then, by where the chord falls: r42 has 96 to 99 % there, this 96 to 101. r44: ACID's splash goes by the note's own accent; MODAL's lowest bar is on the screen; DICE undone while a punch-in is being recorded leaves its beginning.

r45: eight more kits, sixteen in all: EIGHT, SIX, CRATE, HEX, MODEM, FAULT, DUST and TEMPLE (below), each drum about as loud as the others of its lane (`tools/check/kitlev.c`). Older versions play them as one of the first four and leave out locks to them; once one of those saves, that is how they stay. They take no more time than RUST: 96 % at most under BELL SPRING with a new beat, RUST 97.

r46: SAVE writes only the objects that changed (`store_put`: a sum of each as it was read or last written), and the flash is erased in windows of a millisecond with the sound on between them (`FM1B_ERASE_SLICED`; on a flash chip that can't pause an erase it is as before). Up to r45 every SAVE silenced the sound once for each of six objects, 8 to 17 ms by fm1-base's figure. The emulator's flash erases at once, so how it sounds now is for a real FM-1 to say. EDIT held: `snap_back`. SEQ and HOME held, a knob turned: that lock alone; so HOME with SEQ clears the step's when it is let go. The start-up screen's name is smaller, which gives 9 KB of flash. What is saved is as in r45, both ways. Longest block with two punch-ins and a new beat: 96 %. r48: punch-ins held while EDIT goes back aren't recorded into what came back; EDIT does nothing after a SAVE that failed, until one succeeds; HOME held with SEQ clears nothing if another step is picked before it is let go. r49: EDIT also finds out by itself, after a restart too, that a SAVE failed between a pattern and its locks (their sums don't agree), and leaves all as it is; a paste while HOME is down keeps its locks; no note is recorded while the two patterns change places. r50: a beat that comes over USB while HOME is down (SEQ held, the drums' page) keeps the locks it brings; EDIT that finds a SAVE failed half way leaves DICE's undo as it was. That is now found out once, when the FM-1 starts, and SAVE is lit then: it mends it.

r51: nothing to hear. An engine's settings, notes and allocator are a struct (`trk_t` in `dsp.c`), and ACID and OPL work on the one `tk` points at, so that a second can play beside the synth: `tools/check/tracks.c` plays one beside every engine, and each sounds to the last bit as it does alone. All presets' samples are r50's. COIL's output runs from RAM now, which takes some 1 % off its longest block. r52: a beat over USB while HOME is down counts for the beat HOME went down on, not the one the song has come to.

r53: nothing to hear. ZIP's seven sounds take half the flash (`ZIP_AT`, `ZIP_BITS`: 32 bins at a time, their least and as many bits each as the rest needs), and nothing of them is lost: all presets' samples are r52's to the bit. So there are some 100 KB for what comes next without the bigger slot that r47 tries, and the start-up screen's name is big again. A ZIP loop being made misses the flash's cache less often; no sound is heavier than in r52.

r54: a second track (`two.h`; below): ACID or OPL beside whatever the synth plays, with notes and locks of its own in every pattern. OPL's tables lie where the synth's engine leaves room, and move when it changes. The delay's line gives up memory for the patterns: the longest echo is 0.54 s instead of 0.69 (a quarter note from 111 BPM up; longer ones are halved as before), a held stutter's or tape stop's 0.55 s in mono. Two more objects in the flash, 0xE5000 and 0xCE000: older versions leave them alone, and going back and forth keeps them. With the second track off everything sounds as r53 does. Longest block with a new beat and bass line at 245 MHz (`emu_two.sh`): ACID adds some 19 %, OPL's four notes 7 to 10 (measured again with r57: until then `emu_two.sh` had OPL on a sound of one note); with the voices as below 95 % at most, but for BELL SPRING beside OPL's chords, which comes to 99, and with the delay and the reverb SOFT ZIPPER PAD and FIZZY DROPS to 99: a block late now and then (r53 alone comes to 100 there); two punch-ins on COIL beside OPL can make one block late now and then.

r55: the second track's pages. SEQ goes from the notes to it, then to the drums (**one tap further than before**) and back to the sound; GLO's third page is gone. There the keys play it, REC enters its steps or records it, EDIT has all of its sound, SEQ held its locks, PRESETS and ALGORITHM choose its sound. The pages are the synth's own, pointed at the other track (`trk` in `app.c`). The sequencer's screen is drawn anew (`view_seq`): a lit floor, a beam that runs over it and leaves a trail, notes that flare up as they are struck, thick as they are loud and thinning out along their length, slides as lines from note to note, the other track's notes dim behind. It takes no time from the sound. What r54 saved loads, and the other way round.

r56: DICE to the left on the synth's pages undoes the second track too only after a paste or EDIT held, not a change made to it alone; EDIT held brings the second track back to OFF where that is what was saved; SAVE keeps its settings (T2 CH too) while it is off; T2 CH 10 takes that channel from the drums; what the synth holds over MIDI ends when the second track takes its channel over; a key held while T2 CH is turned ends on the channel it began on; a chord half entered when the sound is turned to OFF begins anew. The browser version saves the second track's notes and locks together.

r57: when the second track takes a channel over from the synth on ALL, only what is held on that channel ends, its pedal too, and what other channels hold plays on (a pitch two channels hold counts as the last one's); T2 CH turned with the same note held by a key and over MIDI leaves the key's; All Sound Off, on any channel that is heard, and All Notes Off on the second track's own end what it is recording, as long as it was held till then, and a step half entered. Everything else is r56's, saves and load included.

r58: the drums' screen (`view_drums`) is drawn as the sequencer's: a lit floor for each drum and the bass, the chosen one's brightest, the beam across them all, a hit bright on top and fading to the floor, flaring when it is really heard (one that CHANCE leaves out doesn't), and corners at the step the knobs are at. It adds some half a percent to the longest blocks while it is open; SOFT ZIPPER PAD with the delay, the reverb and a beat is late now and then as before, also beside ACID now. Nothing else changes.

r59: All Sound Off, All Notes Off or a panic while a step is being entered by hand moves on to the next step, on both tracks, so the next note no longer takes the place of what was just entered (the synth's always did that, the second track's since r57); a drum's flare is on the step that struck it (`dsp_view.dat`), and what was heard before the page was opened doesn't flare.

r60: work that can wait does so when a block is behind its time (`behind()` in `dsp.c`, by the chip's clock): ZIP's next loop takes fewer slices a chunk (one every other chunk at least), so a new note's first loop may be some milliseconds later in the fullest blocks; COIL sets one spring up at once and a second in the same block only if there is time, beside the second track the first too, a block (6 ms) later at most. Longest block with a new beat and bass line at 245 MHz, every row of `emu_two.sh` with and without the delay and the reverb: 98 %, so none late (r58: 101, and over 97 in four of the 48 rows). That one is FIZZY DROPS beside OPL's chords with both effects; BELL SPRING with both comes to 96 (100), SOFT ZIPPER PAD to 94 (98 to 103). With two punch-ins on the four heaviest 95. ZIP makes as many loops as before. In the simulator and the browser nothing waits, but a chord's second spring starts a chunk (0.7 ms) later.

r61: while a step is entered by hand, one pitch from a key and over MIDI at once counts as one note, so letting go of it goes on to the next step, on both tracks; a drum played by hand flares on the step it is recorded into, and on none if it isn't recorded.

r62: COIL's springs that wait for time start in the order they were played, one a block at least; a drum's flare knows its pattern, and shows while stopped too, on the step tapped or written into; a panic with a step half entered on both tracks moves on once, by the synth's length. Timed again: 99 % at most (FIZZY DROPS beside OPL's chords with both effects), all else 96.

r63: GLOSS's screen (`view_gloss`) is a lipstick of wire that spins with the beat. The rings round the stick are the wave that sounds, in steps by BITS and in corners by CRU RATE; CUTOFF winds it out, P.ENV twists it, WIDTH draws it apart in two colours, DRIVE makes it glow, its shade is the MACHINE's, and each note sends off a squiggle, the wave again, live. It costs what the ribbon before it did (`SOUND=1 emu_two.sh` times a sound with its own screen open) and 0.4 KB of RAM less. A panic with a step half entered on both tracks moves on once also where the synth's pattern is one step long. Beside a busy second track COIL starts one spring a block when time is short, so the second note of a chord may be two blocks (12 ms) late.

r64: COIL's screen (`view_coil`) is its tank with a slinky a voice, big for a low note and small for a high one (`dsp_view.cnote`). A kick sends it over, end over end, and rings in it as before; HARMONIC draws the wire out to a string, TENSION winds it tighter, MODEL is how many wires it has and SPREAD how far apart, WOBBLE sways it, TONE brightens it, DRIP drips off it, TANK lights the tank; the kick drum or the beat makes them hop. The sound is r63's, sample for sample, and so is its load; the screen is drawn some 40 times a second instead of 48 with four notes.

r65: two drums played in at once while stopped each flare on their own step; COIL's springs that wait start in the order they were played whichever voices they have; GLOSS's lipstick glints for notes with a slow ATTACK too; a panic moves on from a step being entered once, by whichever track can. All presets sound as in r64, but for that order in a COIL chord. `PORTING.md` says what another device would take.

r66: modulation (`mod.h`; LFO, then SEL): a drum, the bass, the second track, velocity, the key, drift, chaos or a second LFO moves the pitch, the level or a setting, four connections an engine. Presets sound as in r65. Three connections cost some 5 to 10 % of the time. The longest blocks with them stay under 98 %, but for FIZZY DROPS beside OPL's chords with both effects: 101 %, twice in five seconds. They are saved in an object of their own, which older versions leave alone. Also: a panic while the synth and the second track are each entering a step of their own moves on from both.

r67: COIL's screen is four springs across again, as before r64: the slinkies were too busy. A low note's spring is wide, a high one's narrow. OPL is amber now, and the operator that bends the other green, as the screens of its time: its blue and pink were GLOSS's too. The sound is r66's. A review's fixes: a lock of the LFO's DEPTH counts at once where it moves a setting (in r66 a block, 6 ms, late); EDIT held brings back this engine's connections alone; connections all taken out after a SAVE that failed are saved so; the small dial keeps to its range with AMOUNT over 100 %.

r68: SAVE writes the patterns before the connections, so that a connection that can't be written doesn't keep them from being saved; a panic also takes back what a drum has thrown. EDIT held brings back AMOUNT as saved, which is one for all engines. The sound is r67's.

r69: GROW (`grow.h`), SEQ's eighth page: each time round the pattern changes a note or two and keeps the change; HOME pulls the changes back, KEEP writes them into the pattern. The synth's track only, for now. GROW, HOME and WAY are saved in an object of their own, which older versions leave alone; what has grown is not saved until KEEP. Presets sound as in r68. Also: a drum strike in the same block as a panic still moves what it is connected to.

r70: the screen, after a design review. The header names the page (DRUMS 1 and the lane, PATTERN 1 and the engine, SONG) instead of the synth's sound; the bottom line shows PLAY or REC and the pattern, CPU only above 85 % and OCT only when not 0; knob values are bigger and white, a locked knob's name is on a white tag; SEQ's notes are in the engine's colour, the four colours mark only the beats; LOCKS is a white tag, REC red with a dot; the drums' lanes have their letters, K S H P B; the pages are always dots. The sound is r69's.

r71: a page alone (BASS TONE) shows its dot too. The sound is r70's.

r72: GROW on the second track: T2 GROW, its seventh page, with GROW, HOME, WAY and KEEP of its own for each pattern. It goes round its own length (STEPS), so a 7-step part grows more often than the synth's 16. Its settings are saved in GROW's object after the synth's: r69 to r71 read the synth's part and leave the rest. Presets sound as in r71.

r73: nothing to hear or see. 6.3 KB of RAM back (6.6 KB spare, from 340 B): the store works through one 256-byte page instead of a whole object (`APP_STORE_BOUNCE`; the same bytes in the flash, so saves go both ways between r72 and r73), and MODAL keeps its partials for the MODEL that plays, not all eight (`modal_tables`: the same numbers, worked out when MODEL changes). Presets sound as in r72 (`same.c`).

r74: 9.6 KB of RAM more (16.3 KB spare): MODAL's voices lie in the memory ZIP, COIL, OPL and GLOSS already share (`zcmem`), which MODAL used none of. One thing changes: coming to MODAL from another engine, its voices start as after power-on, every time; until r73 a bowed preset took up its bow where the last MODAL preset had left it, however long ago, and its first chord could be up to 2 dB louder or softer for it. From one MODAL preset to the next nothing changes, and `same.c` reads as in r73. `share.c` now proves each engine sounds the same after MODAL as after ORBIT, and MODAL the same after each of them.

r75: GLOSS as the second track, with one note, beside the synth's ORBIT, WOB, ACID and OPL (`two_fits`). It takes no memory: there is one GLOSS (`gloss.h`, now under `(*tk)` like ACID and OPL), and the second track borrows it while the synth plays none of what works in GLOSS's memory. Beside ZIP, COIL and the synth's own GLOSS it waits, silent (`tw.asleep`; its page says WAITS FOR ORBIT WOB ACID OPL), with its notes, locks and sound kept, and comes back as a fresh sound when the synth returns; if it sounds as the synth leaves, both go down to silence in one block first. Its string is the last of GLOSS's six, clear of OPL's tables and MODAL's voices, and DIGI's waves now stay when the synth changes between the four engines. MODAL is left out for the time: beside BOWED STRING with three notes no block was late (90 %), but with two punch-ins one was, and with the delay and reverb one came to 98 %. SOUND goes OFF, ACID's presets, OPL's, GLOSS's 25; ALGORITHM goes ACID, OPL, GLOSS. The synth's presets sound as in r74 (`same.c`). **r74 and before don't know it:** they start with the second track OFF, at level 80 and channel 2; its notes and locks stay, and so does the choice of GLOSS until that version saves.

r76: a tighter low end. Before the ceiling, the lows fall away below 28 Hz (3 dB down there, 12 dB an octave from there on), and below 100 Hz what differs between the two sides falls away the same way, so the lows draw towards the middle (`low_run`). The ceiling, having turned down, stays there 17 ms before it comes back up, so a loud low note is turned down once and not bent wave by wave. The bass makes way for the kick, to under half its level under a full one, and comes back as the kick's body falls. The reverb's input loses its lows (180 Hz) and the delay's loop is cut at 120 Hz instead of 80. Every preset's sound changes with this; only MODAL's TOM MEMBRANE lost enough to need a higher VOLUME (a sound kept with SAVE keeps the old one: HOME brings the preset back with the new). Longest block with a new beat at 245 MHz: 97 % (`emu_drums.sh`), 96 beside the second track (`emu_two.sh`; 93 in r75), none late. What r75 saved loads, and the other way round.

**Going back to an older version:** save your own presets to a file with the presets page first. Before r19 the firmware doesn't know ACID, RING or FLANGE, before r22 not OPL, before r24 not SLIDE, WHEN and RAMP (it empties the steps with SLIDE or WHEN, notes and all, and a pattern with RAMP loses its sound and its locks; the presets page doesn't save patterns, so set these to OFF and ALWAYS, and SAVE, before going back), before r26 only one kit for all drums (with several, it starts from DEEP and the drums' knobs at 0; the beats stay), before r30 not GLOSS, before r27 not the bass, before r28 not the drums' locks, edits and new kits (it leaves these alone, plays the new kits as one of the old ones, and they are there again after an update, except the locks of beats changed meanwhile). It leaves out presets, patterns' sounds and locks that use what it doesn't know, and once it saves, they are gone, the mixed kits, the drums' knobs and their mutes too. r15's paste leaves the drums behind. r26 and before paste and empty beats without the bass, r27 without the locks: the bass that was there is back after an update. (SAVE writes the drums, the bass and the locks one after the other: if the power goes in between, look that pattern's bass over.) It also starts from its default sound.

`firmware/SHA256SUMS` has their checksums. Add a file for each release; don't replace one.

Help, one page with search, easy on a phone: https://matthettich.github.io/pump/fm1/help/ (`help/index.html`).

## Buttons

| Button | Does |
|---|---|
| SEL | the next page of knobs, round and round (the SELECT knob steps both ways). Held while K1 turns: K1 picks the sequencer's step, on any page |
| EDIT | every setting of the engine, four at a time; again to leave. Held (0.7 s): back to what was saved, the pattern on the page with its locks and drums, the kit and its mutes, the sound, the LFO, the arpeggiator and the effects. TEMPO, GLO, the octave and the song stay. DICE to the left brings the pattern and the drums back |
| LFO | its page: RATE, DEPTH (negative turns it over), MOVES, SHAPE. MOVES is pitch, level or any smooth setting of the engine. The light blinks with it. SEL goes on to MOD 1 to MOD 4 and MOD MAKE (below) |
| ARP | tap: on or off. Hold: its two pages, PATTERN, RATE, OCTAVES, GATE and TEMPO, SWING, HOLD, ACCENT |
| ENV | the last of the sound's pages, and back |
| HOME | from another page: back to the sound's. There: the preset as it came, the LFO and the engine's connections off (MOD MAKE's DICE to the left brings those back). Held two seconds on a preset of your own: deletes it |
| SEQ | tap: the sequencer's page, again: the second track's, again: the drums', again: back. Hold: parameter locks (both below) |
| PLAY | starts and stops the pattern, on any page |
| REC | tap: record. Hold a second: empty the pattern (DICE to the left brings it back) |
| FX | three pages: delay (TIME, FEEDBACK, TONE, DELAY), reverb (SIZE, DECAY, DAMP, REVERB), dirt (DRIVE, CRUSH, WARBLE and PING, the delay's ping-pong). Lit while any is on |
| GLO | a second page has T2 CH, the second track's MIDI channel, and CLK OUT: MIDI clock, start and stop over USB, unless it follows another's clock. The first: TEMPO, MIDI CH (ALL or one), TOUCH (how hard the keys must be hit), TUNE in cents |
| SAVE | keeps the sound, the LFO, the arpeggiator, the effects, GLO and all eight patterns. Held a second: also a new preset of your own |

TEMPO also times WOB's wobble and ZIP's SYNC; a MIDI clock takes over from it.

## Presets of your own, and Thunder Plus

Hold SAVE for a second: the sound becomes a new preset ("COIL 1"), 56 in all. The PRESET knob goes through them after the engine's own. Hold HOME for two seconds on one to delete it. A preset is the engine's settings; the LFO, the arpeggiator and the effects stay as they are.

`presets/index.html` moves them between the FM-1 (USB, Web MIDI: Chrome or Edge, on a computer or Android) and Thunder Plus's presets files and songs; it is published at https://matthettich.github.io/pump/fm1/ with every push to main. All eight engines are in Thunder Plus (OPL as part of PHASE) with the same settings (`presets/spec.js` is generated from the plugins' tables), so the values go across as they are. COIL has more there: its digital models, bowing and modulation are left out on the FM-1. The messages are described in `app/user.h`.

## The sequencer

Eight patterns of up to 64 steps, up to 4 notes a step.

- **Step by step:** stopped, tap REC and play: each note or chord fills a step and moves on. K1 to the right skips one (a rest).
- **Live:** with PLAY running, tap REC and play over it. Notes land on the nearest step and keep the length they were held. The arpeggiator is recorded too.
- SEL goes through its eight pages: STEP, NOTE, LENGTH (0 is a rest), VELOCITY; STEP, CHANCE, HITS (up to 8 in the step), SHIFT; STEP, SLIDE, WHEN, RAMP; PATTERN, STEPS, RATE, SWING; TEMPO, TRANSP, MUTATE, DICE; and the three below.
- **SLIDE:** the step's notes glide from the ones before, in every engine, in some 80 ms (or by the engine's own GLIDE or SLIDE where tied notes have one). The note before lasts until then. One-voice sounds tie the two, the others strike the new note at the old pitch.
- **WHEN**, in CHANCE's place: 1 OF 2 to 8 OF 8 (that one of so many times round), FIRST, NOT 1ST, FILL, NO FILL. A fill: while it plays, hold SEQ first, then PLAY too, as long as it is to last (PLAY first would stop it). The times round are counted from PLAY or from the change to the pattern.
- **RAMP:** a step's several hits get louder (RISE) or softer (FALL); one setting a pattern.
- **SONG:** POS picks a place, PATTERN what plays there (on the +, it adds one; below 1 it takes it out), TIMES how often. PLAY set to SONG makes the PLAY button go through it, from POS on, round and round. Up to 31 places.
- **SEQ MAKE:** SOUND to the right ties the preset now playing to the pattern, engine and all: it changes with the pattern, on the beat. To the left: the pattern plays whatever is on. A tweaked sound has to be kept as a preset first (hold SAVE). ACID writes a bass line from ROOT up, with slides and accents; to the left the old pattern comes back. EUCLID spreads so many hits evenly, with the notes that were there.
- **SEQ GROW** (r69): GROW is how much the pattern changes each time round: up to half way, sometimes a note; at the top, one or two every time. A change stays until HOME takes it back; HOME at the top takes most back within a few rounds, at 0 it wanders on (up to 12 notes at once). WAY: NOTES moves a note to another of the pattern's own notes, nearby, so it stays in its key; OCTAVES an octave up or down; BOTH either. KEEP to the right writes where it has grown to into the pattern (DICE or ACID to the left takes that back), to the left it is all back home at once. Moved notes are bright green dashes on the screen, and the top right says GROWN and how many. Each pattern has its own GROW, HOME and WAY, saved with SAVE; what has grown is kept only by KEEP. A SHIFT, DICE or anything that moves steps forgets it. The second track has the same on T2 GROW (r72), its own settings, going round its own length.
- **Copy and paste:** hold SEQ; OCT- copies the pattern, OCT+ puts it in the one chosen now. Its locks and its sound go along.
- MUTATE is the chance that a step borrows another's notes or jumps an octave, that once; the pattern stays. DICE to the right makes a new pattern of the notes already in it, to the left brings the old one back.
- **Modulation** (r66), four connections an engine, each a page after LFO's own: FROM, DEPTH, MOVES, TIME. FROM a drum, BASS or TRACK 2: every strike throws the setting, as far as it is hard, and it falls back in TIME. The same with a "?": every strike picks another place, reached in TIME. VELOCITY and KEY: the newest note's. DRIFT, CHAOS and LFO 2 move by themselves, TIME long. Depth right of zero opens the level, left of it ducks. Several on one setting add up. A drum with LEVEL all the way down is silent and still moves things, with its CHANCE, WHEN, HITS and fills; a muted one's steps don't. MOD MAKE: DICE makes three new ones (left: back), AMOUNT scales them all, DRUMS is the drums' VOLUME. Not lockable yet.
- **Parameter locks**, a step's own settings: hold SEQ, tap one of the 16 white keys to pick a step (the first black keys pick the bar), and turn K1 to K4. Steps with locks flash, and so do EDIT, FX and LFO where the step picked has locks of theirs. SEL, EDIT, LFO and FX change what they turn, still holding SEQ. A locked value is white and underlined, a step with locks has a white mark. HOME, still holding SEQ, clears the step's; held while a knob is turned, only that one.
- With REC on while it plays, turning a knob records locks as it goes; the sound itself stays as it was.
- Locks last until the next step that plays or has locks. They are for everything that sounds, as the engine is one sound. A step can have locks and no notes. DELAY locked on one step throws just that step into the echo.
- 116 locks a pattern, of any engine's settings (another engine's wait), the effects' and the LFO's. Not: VOICES, the voice modes, LEGATO, and the LFO's MOVES.
- Another PATTERN starts when the one playing ends. MIDI start, continue and stop work, and it stays in step with the MIDI clock.

### The second track

ACID (one note), OPL (four) or GLOSS (one note, r75), beside the drums and the bass. ACID and OPL play beside any engine. GLOSS plays beside ORBIT, WOB, ACID and OPL, and waits, silent, while the synth plays MODAL, ZIP, COIL or GLOSS (its page says WAITS FOR ORBIT WOB ACID OPL; its notes, locks and sound are kept).

- Tap SEQ twice. There the keys play it; PRESETS and ALGORITHM choose its sound (SOUND goes ACID's, OPL's, then GLOSS's presets). SEL goes through TRACK 2 (SOUND, LEVEL, MUTE, EFFECTS: through the synth's effects, or dry), T2 STEP, T2 PLAY and T2 WHEN (as the synth's), T2 PATT (PATTERN, STEPS, TRANSP, MUTATE), T2 MAKE (DICE, ACID, EUCLID, ROOT) and T2 GROW (GROW, HOME, WAY, KEEP; r72). PUMP and the punch-ins work on it with EFFECTS off too.
- REC, stopped, enters its steps; with PLAY running it is recorded. Held a second, it empties the track in this pattern (DICE to the left brings it back).
- EDIT: all of its sound, and back. SEQ held: a step's locks, 116 a pattern of its own, for its sound alone.
- MIDI: T2 CH on GLO's second page, 2 to begin with. While it is on, the synth doesn't hear that channel. Its keys go out on it too.
- Its steps go with the pattern's RATE and SWING, but it goes round by itself, as the drums do.
- Copy and paste, songs, SAVE and EDIT held bring it along.
- While it has notes in the pattern or one sounds, COIL plays 3 notes beside OPL (2 with the delay or the reverb) and 2 beside ACID, MODAL and ZIP 4, GLOSS beside ACID 4.

### Drums

KICK, SNARE, HAT, PERC and BASS, synthesised, beside whatever the synth plays and dry past its effects. Tap SEQ three times.

- The 16 white keys are the bar's steps, for the drum chosen: a tap is a hit, another an accent, another a soft one, another none. OCT- and OCT+ go to the bar before or after.
- The first five black keys choose a drum and play it, the next five mute it. With REC on and PLAY running they are recorded over the pattern; with it stopped each fills a step and moves on. REC held empties the drums alone.
- EDIT: the rest of the drum's sound, SWEEP, FALL, FM, RATIO; MIX (noise to tone), CUT, RES, TYPE (the noise's filter, band-pass to high-pass); DRIVE, CRUSH, BURST (strikes a hit), PAN. All from the kit's own value, 0. EDIT again: back.
- **Locks:** SEQ held, a white key picks a step of the chosen drum and the knobs set its own values: anything of its sound, and SOUND, another kit for that step. HOME clears them, or held with a knob turned only that one. Shorter: hold the step's key and turn. Or turned with REC on and PLAY running. They hold for that step's hits alone. 96 a pattern, for the drums and the bass together.
- CHANCE goes on past 100 %: the synth's WHEN, 1 OF 2 to 8 OF 8, FIRST, NOT 1ST, FILL and NO FILL, by the times the drums have gone round. (It takes a lock's place.)
- **BASS:** the kick's sine in tune, lightly distorted, one note at a time. PITCH, in semitones from F0 to G4, is the note of all steps that have none of their own. A step gets one when its white key is held and PITCH turned, or with SEQ held (tap the step, turn K1; HOME takes it away), or as NOTE on its STEP page, or when PITCH is turned with REC on and PLAY running. With REC on, all 27 keys play it, OCT- and OCT+ an octave lower and higher: stopped, a step at a time, and recorded over the pattern while it plays. Its pages: PITCH, DECAY, DRIVE, LEVEL; STEP, NOTE, HITS, CHANCE; the kit's with SHIFT for SOUND; DICE (a new line around PITCH, the drums stay), EUCLID, MUTE, LENGTH; behind EDIT, HOLD (steps at full level before it decays), PUNCH (how far the pitch falls at the start), FALL (how slowly). REC held on it empties it alone.
- SEL: the drum's TUNE, DECAY, TONE, LEVEL; STEP, HITS, CHANCE, SHIFT; KIT, for all four drums (DEEP; SHARP, clicks but for its kick; SPLINTER; STATIC; NINE, for the floor; TINY, a small old box; LIQUID, drops; RUST, sheet metal; EIGHT, a kick that booms on and a cowbell; SIX, thin and silver; CRATE, twelve dusty bits; HEX, pads that dive; MODEM, data down a line; FAULT, skips and trips; DUST, hardly there; TEMPLE, wood and bronze), PUMP (how far the kick pushes the synth down), VOLUME, SOUND (the chosen drum's own kit); DICE (right: a new beat, left: undone), EUCLID, MUTE, LENGTH.
- They step with the pattern's RATE and SWING but have a LENGTH of their own and go round by themselves: 12 steps of drums under 16 of notes shift against each other. A change of pattern starts them again.
- Copy and paste, songs and SAVE bring them along. The kits and their knobs are one for all patterns. MIDI: channel 10, by General MIDI's notes, whatever MIDI CH says (unless it is 10 itself); with REC on and PLAY running those are recorded too.
- With a new beat on DEEP and a new bass line, longest block at 245 MHz (r28): SHIMMER CLUSTER 91 % (4 notes), BELL SPRING 92 (4), BOWED STRING 82 (6), SOFT ZIPPER PAD 82 (6); with the delay and reverb too, SHIMMER CLUSTER 95 (3), SOFT ZIPPER PAD 89 (6).

## Source

- `app/dsp.c`: the engines, single precision. `app/play.h`: the LFO and the arpeggiator. `app/seq.h`: the sequencer. `app/locks.h`: parameter locks. `app/fx.h`: the effects. `app/punch.h`: the punch-ins. `app/two.h`: the second track. `app/user.h`: presets of one's own; `app/usb.h`: over USB. `app/app.c`: controls and screen.
- `app/presets.h`, `app/orbit_cal.h`, `presets/spec.js`: generated from the plugins' own tables by `tools/gen_presets.cpp`; `app/zip_frames.c` by `tools/gen_zip.cpp 4` (how: its first lines). Run them again when a plugin's presets change.
- `site/`: the browser version (without the page's optional built-in reading voice, whose files fm1-base doesn't include). Its page and worklet are fm1-base's (MPL-2.0); the fonts are OFL. `app.wasm` is built by `tools/build.py pumpapp --web`.

## Building and checking

- `FM1_BASE=<fm1-base checkout, with its submodule> ./run.sh`: the host simulator and its checks. It replaces `pumpapp` in that checkout with a copy of `app/`.
- The install file: `python3 tools/build.py pumpapp` in fm1-base, with `JIELI_TOOLCHAIN` and `AC79_SDK` set to JieLi's compiler and SDK. It lands in `pumpapp/build/pump.fwsc`.
- `tools/check/ccmp.cpp` plays each COIL preset through the plugin and through this one and compares level, tone and pitch; `cmp.cpp` and `zcmp.cpp` compare level and tone for the others.
- `tools/check/fuzz.c`: COIL with random settings, bends and engine changes, for sanitizers.
- `tools/check/play.c`: the LFO on everything it can move, and the arpeggiator, in all engines, for sanitizers.
- `help/`: the help page. Keep it in step with the buttons and pages here. It installs as an app and works without a connection (`sw.js`: the page from the network when there is one; a file added to it goes into FILES there).
- `presets/`: the page that moves presets, beats and drum sounds to and from Thunder Plus. `drums.js` is what turns one's drums into the other's, `kits.js` comes from `tools/gen_kits.c`: run it again when a kit changes.
- `tools/check/cores.h`: the second core for the checks, as a thread with `-DTHREADS` (for the race detector).
- `tools/check/bass.c`: the bass in tune on every note, without a click from one to the next.
- `tools/check/punch.c`: what each punch-in does to the sound, that it comes and goes without a click, and wild ones for sanitizers.
- `tools/check/kitlev.c`: every drum of every kit alone, its level beside the others of its lane; `kits.c` writes each kit as a WAV to listen to.
- `tools/check/two.c`: the second track's steps in time, ties, locks and recording, no note left standing, the same sound whatever engine the synth goes to, GLOSS as the second track (one voice, asleep and awake, no step in the sound as it goes, nothing of it on the screen or in the synth's own GLOSS), and wild ones for sanitizers. `tools/check/same.c`: a sum of every preset's sound, to compare two versions.
- `tools/check/share.c`: GLOSS works in the memory of ZIP and COIL: they play after it exactly what they play without it.
- `tools/check/shed.c`: a note taken away for want of time, in every engine, without a click.
- `tools/check/ocmp.cpp`, `gcmp.cpp`: each OPL preset through pump PHASE and through this one; each GLOSS preset through the plugin and through this one.
- `tools/check/loud.c`: how loud each preset plays; `loud check` fails if one is over 2 dB from where it should be. After a change to presets: `loud fit > tools/loudness.inc`, then `gen_presets`.
- `tools/check/seq.c`: the sequencer's timing, wild patterns and locks in all engines, the MIDI clock, recording, and the effects at their limits, for sanitizers.
- `tools/check/emu_load.sh`: the CPU load in [fm1-emu](https://github.com/joakimeriksson/fm1-emu) with `FM1_STRICT=1` at 245 MHz, which is as fast as a real one.

## Load

**SPEED**, on GLO's second page (K4), measures the FM-1 itself: it plays its heaviest sounds for some 20 s, then shows the average and the longest block of each in %, how many came late, the time of five small loops in µs (`app/speed.h`), and whether both cores run.

fm1-emu's costs are in cycles of 240 MHz, so `--mhz 245` is a real FM-1; at 360, as everything up to r17 was measured, it is half as fast again as one. A real one (r17, 2026-12-25), and the emulator at 245 MHz with r18:

| | r17, real: average, longest | r18, emulator | r18 on, real |
|---|---|---|---|
| SHIMMER CLUSTER, 4 notes | 113, 119 | 64, 76 | 60, 71 |
| the same, 3 notes | 100, 120 | 62, 81 | 59, 76 |
| BELL SPRING, 4 | 121, 125 | 67, 78 | 62, 74 |
| BOWED STRING, 6 | 114, 121 | 67, 74 | 61, 68 |
| ORBIT, 6 | 79, 81 | 41, 43 | 41, 43 |
| SOFT ZIPPER PAD, 6 | 61, 112 | 37, 71 | 35, 69 |
| REFRESH STUTTER, 6 | 48, 112 | 25, 57 | 25, 56 |
| LIVING REESE | 71, 73 | 37, 38 | 38, 39 |
| the loops, µs | 1281 1162 1066 554 1378 | 1243 1210 1099 581 1367 | 1279 1228 1065 579 1361 |

With every effect on (r18, longest): SHIMMER CLUSTER 97 (3 notes), BOWED STRING 82 (5), THOMAS PAD above C5 80 (6), SOFT ZIPPER PAD 83 (6).

A block over 97 % takes the oldest note away in some 4 ms (`dsp_took`), and the sound keeps to one note less until it has had five easy seconds. (r16 did so from 29 % on: its limit passed 32 bits.) THOMAS, HALVORSEN and DUFFING take half as many steps for high notes as the plugin (level within 0.7 dB, pitch the same).

The figures below are the older ones, at 360 MHz: half as much again on a real FM-1.

Worst single block seen, with chords changing five times a second:

| | dry | all effects on |
|---|---|---|
| COIL, BELL SPRING | 90 % (4 notes) | 80 % (3) |
| MODAL, BOWED STRING | 89 % (6 notes) | 84 % (5) |
| ZIP, SOFT ZIPPER PAD | | 80 % (6) |
| WOB, LIVING REESE | | 67 % (1) |
| ORBIT, DEFAULT | 53 % (6 notes) | 61 % (6) |

With the sequencer changing chords eight times a second and five locks on every step: BELL SPRING 94 % dry and 84 % with effects, BOWED STRING 91 % and 85 %.

No late blocks in any. The delay or the reverb limits COIL to 3 notes and MODAL to 5 (`fx_limit` in `fx.h`); and they count until the tails are gone, and through a pattern with either locked on any step; the delay's line is 0.55 s (0.69 before r54), and a longer TIME is halved until it fits. (r2's and r3's notes said 83 % for BELL SPRING: with all four notes in one block it was 97 %.) The LFO adds up to 4 %. The limits are in `app/dsp.h` (`ORBIT_VOICES`, `MODAL_VOICES`, `COIL_VOICES`, `WOB_PARTIALS`) and `COIL_LOAD` in `dsp.c`. fm1-live's "starved" count is false for a 512-sample ZIP loop (VOWEL BUZZ), which is as long as the DMA buffer.

## COIL here and in the plugin

- 4 notes. Each voice runs its springs at SR / 4, SR / 2 or SR, the lowest rate that holds them, so up to 80 filters a spring still fit.
- Left out: the digital models, TANK, the bow and the modulation matrix. 18 of the 23 presets are here.
- The bright splash above the springs' transition is one loop a voice (mono) instead of one a spring.
- A ringing note keeps the MODEL it was struck with.
