# …pump roadmap

Planned work that isn't scheduled yet. Newest decisions at the top of each item.

## Room correction (pump ROOM) — built (2026-10-28); waiting for the first real measurements

Measure the room with any calibrated measurement mic and correct it system-wide (Mac: System EQ; Windows: a free
system-wide equalizer for now, maybe an app of its own later) and as a plugin for the master bus. Detail in [ROOM.md](ROOM.md).
1. Measurement app — done (2026-10-28): `room/`, one page for Chrome / Edge on Mac and Windows.
2. Averaging several positions and designing the correction (targets, limits, delays) — done (2026-10-28).
3. pump ROOM plugin + System EQ + export for the Windows system-wide equalizer — done (2026-10-28).
4. Handheld measurement (the owner's goal) — done (2026-10-28), and speaker phase correction with it.
5. Next: tune both on the owner's real measurements; maybe height (a third reference: a ping from a phone, or the
   mic's tilt), a native Windows system-wide app, notarized Mac builds.

## More creative effects and instruments — planned (2026-10-24)

Everything joins the suite: same look, same repo, "pump" + one word. Each one is committed and pushed when it is
finished. Voicings that recall classic hardware get names of their own (no product names anywhere in the repo).

Effects, in this order:
- **CRUSH** lo-fi degrader — done (2026-10-24).
- **SWIRL** chorus / flanger / phaser — done (2026-10-24).
- **STUTTER** beat repeat — done (2026-10-24).
- **AMP** neural amp models and cabinet IRs — done (2026-10-24).
- **STRETCH** extreme time stretch (plugins/stretch, tests/test_stretch.cpp) — done (2026-11-08): the last 12 s read back 1.5-50x slower, phase-randomised, five windows, freeze, tone, jump to the newest sound; a port of Thunder Plus's Extreme stretch (not in the wasm build).
- **VAULT** convolution reverb (plugins/vault, tests/test_vault.cpp) — done (2026-12-10): zero-latency partitioned convolution up to 20 s, 32 built-in spaces rendered by pump, WAV / AIFF files, shaping (start, length, stretch, reverse, attack, decay, cuts, tilt), pre-delay, mod, freeze, duck, gate. Later, maybe: drag-and-drop, the library in the wasm build.
- **GRUMBLE** creature voice (plugins/grumble, tests/test_grumble.cpp) — four layers (BEAST, SPLIT, GROWL, SWARM) on a morph pad, gate, drive, tone, cave — done (2026-11-06).
- **BLUR** spectral delay (plugins/blur, tests/test_blur.cpp) — done (2026-12-10): a delay line of complex frames per FFT bin (TIME or a note division, spread across frequency by flat / tilt / scatter / steps / zigzag), feedback to 110 % with per-bin and whole-loop limits, FB TILT, DAMP, FREEZE, SHIFT (a phase vocoder in the loop), BLUR, PHASE, LOW / HIGH range, WIDTH, FFT size 512-8192 with reported latency. Not in the wasm build.
- **MIST** chorus haze (plugins/mist, tests/test_mist.cpp) — done (2026-12-10): eight drifting chorus voices and a swept phaser / dispersion chain into a modulated eight-line reverb network; DECAY (chorus only .. INF), DENSITY, SPREAD, SCALE, MOTION (SYNC), DISPERSE, RESONANCE, TONE, LOW CUT, FREEZE (not in the wasm build).
- **SUB** subharmonic synth (plugins/sub, tests/test_sub.cpp) — done (2026-12-18): DIVIDE (flip-flop divider), TRACK (pitch-tracked sine) and HIT (kick-triggered thump) from a detector band, octave -1 / -2 / both, drive and tone on the sub, dry level and dry low cut; in the web build as type 27.
- **VINTAGE** vintage sampler (plugins/vintage, tests/test_vintage.cpp) — done (2026-12-21): Thunder Plus's `vsamp` effect as a plugin, same DSP, eight models under neutral names; in the web build as type 28.

Instruments (MIDI in, stereo out):
- **TABLE** wavetable synth — done (2026-10-24).
- **MACHINE** drum machine firmware voices — done (2026-10-24); GPL-3.0 with the pump code built into it
  (plugins/machine/NOTICE.md). Later, maybe: the FX bus's own page (delay, reverb,
  compressor types), the machine's separate stereo outputs, a step sequencer.
- **WOB** additive bass — done (2026-10-24).
- **KIT** drum synth — done (2026-10-24).
- **MONO** analog mono / bass synth — done (2026-10-24).
- **POLY** vintage polysynth — done (2026-10-24).
- **SING** singing synth — done (2026-10-26).
- **Spring synth** (COIL) — done (2026-10-26): SPRING's tanks (two-, three-spring, short, long, and the two digital
  ones as tuned combs) played chromatically: each spring's loop tuned to the note (its allpass delay compensated),
  excited by SPRING's kick (velocity = strength); TANK puts SPRING's own tank of the same model around them; HARMONIC pulls the dispersion and the springs' detune toward a clean string-like pluck. Polyphonic.
- **Spring resonator** (TWANG) — done (2026-10-26): audio in excites the tuned springs, notes or a fixed pitch set the
  tuning (MIDI, or a key / chord with a ROOT knob), with the same HARMONIC and TANK controls and a dry / wet mix.

- **PHASE** FM synth — done (2026-10-26): console and arcade 4-op chips, the PC card chip (2- and 4-op, eight
  waveforms), a studio engine of 2 to 6 operators, phase distortion; CHIP emulates each chip's integer maths, rate
  and DAC.
- **LIFE** groovebox — done (2026-10-26): eight tone voices (a parabolic sine with pitch, kick (a pitch drop), FM, ring
  modulation, decay, level), global FM / drive / decay, an LFO, a multi-FX (pitch shifter with grain and delay, a
  bipolar low/high-pass, feedback), and a Game of Life grid as the sequencer: cells trigger the voice of their colour,
  loop / evolve / free-run modes, cycle length and offset, sensitivity, draw / randomise / load patterns, host sync.
- **Volume pass** — done (2026-10-26): every instrument at 0 dB by default, trimmed to about -20 dBFS RMS on its
  factory voices (tools/render_presets.cpp measures them), with a safety limiter above -1 dBFS. Re-run it for every new
  instrument.
- **BOING** drum machine — done (2026-10-26): COIL's springs as drum voices (kick: a long tank with the analog layer's pitch drop under it; snare: a short
  tank with noise; toms; hats and cymbals from the digital tanks, spread and grit, with a choke; claps as bursts of
  kicks), next to a second engine of resonant analog-style drum voices (a tone with pitch bend, a filtered noise
  source, a click, a resonator); per pad model, tune, decay, harmonic, spread, drip, pitch drop, noise, level, pan,
  velocity to strength and brightness; a shared spring tank as a send.
- **WOB upgrade** — done (2026-10-26): up to 256 partials, an inharmonic / stretched mode, per-partial drift and spray, a morph between two
  spectra.
- **PRISM** spectral resynthesis — done (2026-10-26): a sample rebuilt as partials and noise: stretch, freeze, morph two
  sounds, keep formants.
- **MODAL** physical synth — done (2026-10-26): up to 48 modes in the ratios of eight objects, wood-to-metal
  material, strike position, mallet / pluck / bow / breath exciters.
- **ORBIT** strange-attractor synth — done (2026-10-26): six chaotic systems as pitched oscillators, chaos sweep with
  period doubling, sync to the note, a 3D view of the orbit, a slow chaotic drift as modulation.
- **FOLD** west-coast synth — done (2026-10-26, asked for that evening): complex oscillator, multi-stage wavefolder,
  low-pass gate with a light-dependent-resistor response, function generator, random source.
- **VECTOR** vector / wave-sequencing synth — done (2026-10-26): four sources on a joystick square with a vector
  envelope path; waves from a bank of 32, wave sequences, and scanned strings (asked for that evening: scanned
  synthesis, put here as a source type).
- **FREEZE** granular spectral-freeze synth — done (2026-10-26): spectra of a sound (built in or loaded) played as
  frozen or moving clouds of spectral grains, random or phase-vocoder phases.
- **TRACT** vocal-tract pad — done (2026-10-26): a glottis into a 44-section Kelly-Lochbaum tract, vowels fitted to
  their formants, up to four singers a note.
- Asked for on 2026-10-26 (after those):
  - **A multi-engine drum synth** — done (2026-10-26) as **STRIKE**, the engines pump's drum machines lacked: modal,
    waveguide, analog bridged-T circuit, three-operator FM, west-coast fold and gate, additive cymbals, chaos.
  - **STUTTER pattern editor** — done (2026-10-26): PATTERN mode, a step grid of moves with lengths, per-step slice and
    transposition, twelve factory patterns plus a user one saved with the session.
  - **A live-stream chopper** — done (2026-10-27) as **CHOP**: the last bar of the input in 8 / 16 slices on 8 momentary
    pads, two-pad loops, per-pad pitch, reverse, effect and level, MIDI-note and computer-key mapping with learn; each
    pad also a host parameter (Pad N Trigger) for the DAW's own MIDI mapping, with PADS ON MIDI NOTES to turn the notes off.
  - **SING voicebanks** — done (2026-10-27): ENGINE: VOICEBANK reads oto.ini voicebanks (oto.ini in Shift-JIS or UTF-8,
    subfolders), finds each syllable's alias (kana / romaji, VCV / CV, then the vowel) and sings it by PSOLA (formants
    kept, GENDER shifts them); the formant voice sings what the bank lacks.

- Asked for on 2026-10-29:
  - **ACID** acid bass synth — done (2026-10-29): five bass voices (a diode-ladder acid voice with the accent
    capacitor and slides, and four other classic mono basses), a sixteen-step pattern sequencer (note, accent, slide,
    tie / rest; song, keys, free) and a random pattern generator with acid-line rules, lanes and mutate. Gray, the notes
    in colour. Later, maybe: pattern banks and chaining, the pattern as MIDI out, its engines in Thunder Plus.
  - **X0X** rhythm machine — done (2026-10-29): eleven drums, each modelled on any of five classic rhythm machines'
    circuits, a sixteen-step grid with an accent row, a pattern library. Later, maybe: A/B patterns (32 steps), flams,
    per-step velocity, separate outputs.
  - **GLOSS** hyperpop synth — done (2026-10-29): seven machines (FM, sound chip, formant voice, supersaw, digital
    waves, plucked string, water drops), pitch envelope, drive / crush / width. Pink, a glossy blob. Later, maybe:
    COIL's modulation matrix, a second machine layered.
  - **BREAK** break chopper — done (2026-10-29): fourteen built-in soul and funk breaks rendered by its own kit, or a
    .wav; sixteen slices, a sixteen-step sequencer with a pitch and a volume envelope per step, eight momentary
    effects. Later, maybe: transient-detected slices for files, 32 steps, per-step effects, time-stretch instead of
    repitch.

## Instance List — planned, nice to have

One window that shows every pump EQ in the session. Decided 2026-10-23: build it in tiers, after the EQ bug audit;
tier 1 first, tier 2 only once tier 1 is in use.

All instances a host loads into one process share memory, so a process-wide registry can see them all. That covers
Ableton Live and Logic (AUv2) in their normal setup. Hosts that run plugins out of process (Bitwig's sandbox modes,
Reaper's bridging/firewalling, Logic running AUs out of process) only see the instances in the same process; the list
should say so rather than look empty or wrong.

### Tier 1 — list, curves, spectra, collisions (≈ one focused session, mostly new files)

- `common/InstanceRegistry.hpp`: process-wide, mutex-guarded list of live instances. Each plugin registers in its
  constructor and unregisters in its destructor. Entries hand out `std::shared_ptr` to a small "feed" object owned
  jointly by the plugin and any viewer, so a window that is drawing another instance can never touch freed memory when
  that instance is removed (viewers hold `weak_ptr` and `lock()` per frame).
- Feed contents, all written by the owning plugin and read lock-free by any UI:
  - the post-EQ analyzer ring (`pump::ScopeRing` is already multi-reader: `readLatest()` doesn't consume);
  - a snapshot of the band specs for drawing the curve (double buffer + sequence counter, published when params change);
  - an output level for the row (not `pump::MeterValue`, which resets when read and so only works with one reader);
  - a display name and a stable id (creation order).
- UI: an INSTANCES button opens a panel listing each instance with a mini curve and spectrum; the current instance
  is marked. Selecting another instance overlays its spectrum on the main display ("external spectrum").
- Collision view: shade frequencies where this instance's spectrum and the selected one are both loud and close in
  level, so masking between tracks is visible.
- Names: DPF gives plugins no track name, so rows are "EQ 1", "EQ 2"… in creation order; a user label can be stored in
  the instance's own `ui` state (round-trips with the session).
- Risks: thread lifetime (handled by the shared feed), CPU when many instances are open (analyse at the UI frame rate
  only for visible rows), and no ordering by track until tier 3.

### Tier 2 — edit other instances from the list (harder)

- Each feed gets a lock-free queue of remote edits (band add/move/delete, bypass). The owning plugin applies them at
  block start and must tell its host, or automation, saving and the host's view of the parameters drift.
- DPF's `requestParameterValueChange()` (DISTRHO_PLUGIN_WANT_PARAMETER_VALUE_CHANGE_REQUEST) reports such changes for
  VST3 (as output parameter changes during processing) and AU (parameter-change event); in DPF's CLAP wrapper it is a
  stub that does nothing, so CLAP needs a DPF patch (flush output param events) or no remote editing.
- Hosts won't record these as undoable gestures; the list should keep its own undo for remote edits.
- A plugin can't open another instance's editor window, so "open" isn't possible; editing happens in the list itself.

### Tier 3 — track names, colours and order (needs DPF changes)

- DPF exposes none of this. Needed per format: VST3 `IInfoListener::setChannelContextInfos` (name, colour, index),
  AU `kAudioUnitProperty_ContextName` (name only; AU gives no colour or order), CLAP `track-info`
  extension (host-dependent).
- Carry it as a patch on DPF: either a fork of DPF as the submodule, or a patch file applied in CI before building.
  Upstreaming to DPF would remove the maintenance cost.

### When other pump plugins exist

Make the registry generic (plugin type + feed interface) so the compressor, limiter etc. can join the same list, as
one list across the whole suite.

## Known issues deferred from the EQ audit (2026-10-23)

The audit's confirmed bugs were fixed (see the commit "EQ: fixes from a full audit"). These were found too but need
more design or DPF work; listed roughly by impact.

### DSP
- **Matched design near Nyquist / infeasible matches** (`common/dsp/Biquad.hpp` `matchedDesign`, `bestDesign`):
  clamping `B2` keeps DC/Nyquist exact (fixes low cuts at very low Q leaking up to +7 dB at DC), but on its own it
  makes some +30 dB high shelves at 17–20 kHz much worse (8 → 60+ dB error in a 92k-design sweep), because
  `sectionError` ignores every point where the analog response is below -30 dB. Needs the clamp *and* a selection
  metric that penalises output above the floor where the analog is below it, verified with the full sweep.
- **Bands set above Nyquist** (Frequency goes to 30 kHz at any rate): pole mapping wraps; resonant band pass/high cut
  at 30 kHz at 48k can boost +16…+50 dB around 14–18 kHz. Fix: a candidate design with the pole frequency clamped
  below Nyquist (or clamp the design frequency, as `designDetector` does), picked with the improved metric above.
- **Band order between modes** with mixed L/R and M/S bands differs (linear phase applies all L/R bands, then M/S).
- **Auto gain ignores stereo placement** (side-only bands change the mono estimate; +1.5 dB with "Wide air").
- **Solo of a Left/Right/Mid/Side band** plays that band's region of both channels: decide whether it should solo
  only the band's own channel.
- The dynamic detector in zero latency listens to the band's input in the serial chain (after earlier bands), in
  linear phase to the plugin input; identical unless other bands overlap the detector region.

### Host integration (mostly DPF)
- **AU latency changes** are now announced by patch 0006 (from the render thread, like DPF's output parameter
  notifications); a main-thread notification would be cleaner. Untested in Logic.
- **AU host automation reaches the UI on the render thread** (DPF notifies the UI synchronously from
  `auSetParameter`); ramped AU parameter events are dropped.
- **CLAP: UI edits aren't delivered while the host isn't processing** (DPF only drains its UI queue in `process()`;
  `flush` doesn't, and it never calls `request_flush`).
- **Sample-accurate automation:** DPF applies VST3 changes at block start/end only, CLAP all at block start, AU
  ignores offsets. Would need DPF to split `run()` at event offsets.
- **Hosts ignore the logarithmic hint**, so Frequency and Q automation lanes are linear in VST3/CLAP/AU.
- **The UI's 300 ms echo filter** can override a legitimate host change made within 300 ms of a UI edit (host undo,
  touch automation); a history of the values the UI itself sent would let it reject only stale echoes.
- **UI undo history isn't cleared** when the host recalls a state (plugin UNDO can re-apply the pre-recall settings);
  state-only changes (A/B COPY, display range) don't mark the host project dirty.
- **VST3 parameter ids shifted by one** when host programs were removed (2026-10-23): Live sets saved with an earlier
  build have automation/mappings on the neighbouring parameter (values still restore, by symbol). Decide whether to
  reserve the old id slot (which would then break sets saved since). From now on parameters are append-only.

### UI
- Precise trackpad scrolling counts every small event as a full wheel step (accumulate fractional deltas).
- Ctrl/Cmd-clicking the only selected node doesn't deselect it; the preset name stays in the header after undoing a
  preset load.
- `dynOffset`/`latencyNow` are plain reads of audio-thread data (formally a race; display only).

## Known issues from the review of the other plugins (2026-10-23)

Found by independent reviews of COMP, LIMIT, METER, CALM, TONE, BAND, WIDE and HEAT. The confirmed bugs were fixed
(NaN recovery everywhere, LIMIT reconfiguration clicks, METER history after 53 minutes, CALM stereo-mode switching,
BAND detection switching, momentary listen states moved off host parameters, latency at activation, AU latency
notifications, bypass crossfade on latency changes). Deferred:

- **CPU spikes at small buffers.** CALM runs a whole STFT frame inside one host block (about 1 ms at 96 kHz / FFT 8192
  in M/S, 1.8 ms at 192 kHz, against a 0.67 / 0.33 ms budget at 64-sample buffers, although the average load is only
  2-7 %). The multiband plugins' linear-phase convolution does all its work every 512 samples. Spreading the work over
  hops (or alternating channels per hop) would smooth both.
- **Offline renders with automated crossovers in Linear mode** aren't sample-reproducible: kernels are designed on a
  worker thread and arrive on wall-clock time. Needs DPF to pass the offline flag (VST3 `setupProcessing` TODO) and a
  synchronous design path while rendering.
- **LIMIT input metering** computes input true peak and LRA that the UI never shows (about 1.5 % of a core at 48 kHz).
- **VST3 single-component mode** (DPF with direct UI access): a value the host sets on the controller reads back the
  old value until the next process call (Steinberg's validator logs this for bypass; it doesn't fail).
