# Hardware fidelity — DJDD-303

Audit of `plugins/djdd-303` against the Roland TB-303 Bass Line
(1981). Sources: Roland's TB-303 product page
(https://www.roland.com/us/products/rc_tb-303) and published
manual/spec summaries of the original: monophonic, single VCO
switchable sawtooth/square, TUNING plus CUT OFF FREQ, RESONANCE,
ENV MOD, DECAY and ACCENT knobs, a diode-ladder resonant low-pass,
decay-only envelopes, per-step accent and slide in a 16-step
sequencer (64 patterns / 7 songs on the hardware). Nobody has A/B'd
this plugin against a real TB-303; "matches" below means matches
the published behaviour, not a null test, and several constants are
voiced approximations where Roland publishes no numbers.

## Matches (published behaviour)

- Voice architecture: one oscillator (saw or square), resonant
  low-pass, amp envelope, filter envelope. No second oscillator,
  sub, noise, chorus or effects — the 303 signal path only.
- Panel controls are the hardware set: TUNING, CUTOFF, RESONANCE,
  ENV MOD, DECAY, ACCENT, VOLUME, waveform switch.
- Accent emphasises filter and amp together (cutoff/env depth up,
  level up), and the ACCENT knob sets how strong programmed
  accents are. On an accented note the main-envelope decay is
  shorted to its fixed shortest time (~200 ms) whatever the DECAY
  knob says, and the VCA decay/release shorten likewise
  (~200 ms / ~50 ms against the fixed ~1.23 s / near-instant
  unaccented VCA envelope, which has no sustain: a held gate
  fades out, as on the hardware).
- Slide is a fixed-time RC pitch glide (tau ~60 ms, whatever the
  interval) with the gate held across the step boundary and no
  envelope retrigger. An accented slide still receives the accent
  pulse at the start of the slide.
- Control ranges follow the published hardware law: TUNING
  ±7 semitones (service spec approx. ±700 cents), TEMPO
  40–300 BPM, DECAY ~200 ms–2 s, cutoff knob travel
  ~302–2394 Hz before envelope modulation, and ENV MOD does not
  reach zero (a small sweep floor remains at knob minimum).
- Sequencer steps carry pitch, gate, accent and slide; rests are
  steps with the gate off. Patterns are 16 steps.
- The filter does not self-oscillate at maximum resonance, like a
  stock 303.

## Approximations (character, not circuit)

- **Filter.** The real 303 filter is a four-pole diode ladder whose
  stages load each other, so the slope near cutoff behaves closer
  to the famous "18 dB/oct" than to a clean 24 dB/oct, and the
  resonance feedback is high-passed so resonance thins at low
  cutoff. DJDD-303 approximates this with four one-pole stages,
  tanh saturation in the loop, feedback capped below
  self-oscillation, a ~150 Hz high-pass in the resonance path and
  bass-loss compensation. It is not a circuit model (no diode
  loading interaction, no component tolerances, no calibration
  drift), so the exact squelch curve differs from any given unit.
- **Accent memory.** Repeated accents on the hardware bloom
  because charge accumulates in the accent circuit. Modelled as a
  slow-decaying accent-memory term that lifts cutoff and resonance
  a little across runs of accents — the effect, not the circuit.
- **Square wave.** On the hardware the square is derived from the
  saw by a single-transistor waveshaper and is not a clean 50%
  pulse. Modelled as a 46% polyBLEP pulse with a trace of saw
  bleed. The saw is polyBLEP band-limited; the hardware VCO is not
  band-limited and aliases/drifts in ways this does not.
- **Envelopes.** Decay-only RC-style exponentials with the
  hardware's fixed interrelations (above); decay times are to
  ~5% (tau = time/3). Knob tapers between the measured endpoints
  (cutoff, resonance and env-mod depths) are voiced — Roland does
  not publish tapers, so these are choices, not measurements.
- **Tuning** is ±7 semitones of clean digital transposition; the
  hardware TUNING knob is the same span as an analogue offset
  with drift.

## Deliberate additions / deviations

- **Host sync**: the sequencer follows DAW transport (PPQ + tempo,
  16th notes) when the host plays; an internal transport (PLAY,
  TEMPO 40–300 BPM) runs it standalone or with the DAW stopped.
  Host tempo outside the hardware range is still followed
  (host sync is the QoL; the internal knob is not).
  The hardware syncs via DIN sync and its own tempo knob.
- **Swing** (0–60%, odd 16ths late) and **gate length** — not on
  the hardware, standard modern sequencer expectations.
- **8 pattern slots (A–H)** with preset acid lines, click-drag
  pitch editing with note names, randomise and clear, instead of
  the hardware's 64 patterns, track/song mode and pitch/time entry
  modes. Song mode is not implemented.
- **MIDI playing**: notes play the voice directly, legato notes
  slide, velocity maps to accent strength, pitch bend ±2 st, mod
  wheel adds cutoff. The original has no MIDI and no velocity.
  The sequencer can be switched off (SEQ) for MIDI-only use.
- Editor note audition, space-bar play/stop, resizable window,
  full parameter automation and pattern data saved in plugin state.
- Licence gate as per the suite: unlicensed = silence + Acid Flyer
  splash. The Gumroad product ID is a placeholder
  (`DJDD303-PENDING`) until the listing exists; demo serial
  `DJDD-DEMO-303-7A3C` (see README).
