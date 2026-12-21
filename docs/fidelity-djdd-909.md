# Hardware fidelity — DJDD-909

Audit of `plugins/djdd-909` against the Roland TR-909 Rhythm
Composer (1983). Sources: Roland's TR-909 software product page
(https://www.roland.com/us/products/rc_tr-909), the original
owner's manual / published spec summaries (11 voices; BD
level/tune/attack/decay, SD level/tune/tone/snappy, tom
level/tune/decay each, rim shot and hand clap level, shared
hi-hat level with CH decay and OH decay, crash and ride
level/tune, Total Accent, shuffle, flam on BD/SD/toms, per-voice
accent writable for BD/SD/toms/CH plus Total Accent for all
voices, tempo 37–290 BPM), and published circuit summaries
(seven analogue voices; CH/OH/crash/ride played from 6-bit
sampled cymbals; snare/clap sharing a noise source). Nobody has
A/B'd this plugin against a real TR-909; "matches" below means
matches the published behaviour, not a null test, and several
constants are voiced approximations where Roland publishes no
numbers. **No samples are used anywhere** — in particular no
Roland samples.

## Matches (published behaviour)

- Voice set: the 11 hardware voices — BD, SD, LT, MT, HT, RS,
  CP, CH, OH, Crash, Ride — each with its own row.
- Panel controls are the hardware set: per-voice LEVEL, BD
  TUNE/ATTACK/DECAY, SD TUNE/TONE/SNAPPY, tom TUNE/DECAY, CH
  DECAY, OH DECAY, crash/ride TUNE, TOTAL ACCENT, master
  volume, tempo. RS and CP have level only, as on the hardware.
- Bass drum is a pitched decaying ring with a fast, deep pitch
  drop for the attack punch, an ATTACK click, TUNE setting the
  fundamental and DECAY the ring length — voiced punchier and
  more saturated than DJDD-808's kick.
- Snare is two shell resonators plus high-passed noise; TUNE
  sets shell pitch, TONE the noise brightness, SNAPPY the
  wire-noise level and length.
- Toms are pitched decaying rings with TUNE and DECAY each.
- Hand clap is band-passed noise under the three-burst envelope
  (~10 ms bursts) with a longer tail; rim shot is a short
  metallic ping.
- The hats share one channel and cut each other: closed hat
  chokes open hat, and an open hit takes the channel over from
  a ringing closed hat.
- Control ranges follow the hardware: TEMPO 37–290 BPM,
  shuffle delay at most ~50% of a 16th (the S7 setting), flam
  interval 20–48 ms in 4 ms steps (the eight flam types).
- Total Accent is a track of its own: steps on the accent row
  hit every voice harder (and slightly longer), TOTAL ACCENT
  sets how much harder.
- Shuffle delays odd 16ths; flam can be written to BD/SD/tom
  steps, with the grace hit landing before the step and the
  main hit on the (shuffled) grid.

## Approximations (character, not circuit)

- **Analogue voices.** The hardware BD/SD/toms/RS/CP are
  discrete analogue circuits (bridged-T-style resonators, VCAs,
  shared noise source). DJDD-909 voices each as a sine (plus a
  decaying harmonic) with exponential pitch drop and amplitude
  decay, plus filtered xorshift noise — the same gesture, not
  the circuit. Fundamental pitches (BD tune ~38–76 Hz, snare
  shells ~170–272 Hz + 1.83×, toms ~118/152/198 Hz, rim
  ~840/1667 Hz), decay spans and click/burst shapes are voiced
  from published descriptions and recordings, not measured from
  a unit.
- **Hats / crash / ride.** The hardware plays 6-bit recordings
  of real cymbals. DJDD-909 synthesises them instead: an
  inharmonic six-square-oscillator cluster (1244–5873 Hz) plus
  noise through high-pass/band-pass voicings, with free-running
  cluster phases so repeated hits vary slightly. This gives the
  bright, metallic, slightly gritty character but is not the
  sampled cymbals: no sample start transient, no 6-bit
  quantisation artefacts, and crash/ride TUNE shifts the whole
  cluster rather than resampling a recording. Ride adds a tonal
  ping partial (~843 Hz × tune) over the wash.
- **Accent.** One Total Accent row plus per-step velocity
  stands in for the hardware's per-voice accent data (BD/SD/
  toms/CH) + Total Accent; accent raises level and stretches
  decay slightly, approximating the hardware VCA behaviour, but
  there is no per-voice accent track.
- **Shuffle.** Continuous 0–50% of a 16th (hardware: 7 discrete
  settings up to the same ~50% maximum; the in-between values
  are the QoL). Flam interval is stepped to the hardware's
  20–48 ms / 4 ms types.
  Flam grace hits are softer and less accented than the main
  hit. When a pattern contains flams, steps are scheduled one
  flam-interval early so mains stay on the grid; the very first
  step after transport start can land up to one flam interval
  late, since its grace hit cannot precede the transport.
- **Knob tapers and ranges** (decay spans, tune ranges, accent
  depth, relative voice levels) are voiced so the useful range
  sits mid-knob — Roland does not publish tapers.
- No circuit noise, individual outputs, DIN sync, trigger out,
  pattern groups/banks, track (song) mode, scale/last-step
  modes, or tape sync.

## Deliberate additions / deviations

- **Crash/ride DECAY** knobs (hardware: tune only) and
  **separate CH/OH levels** (hardware: one shared hi-hat
  level).
- **Per-step velocity** (4 levels, Ctrl-click to cycle, shown
  as cell brightness + velocity bar) — the hardware has accent
  or nothing.
- **Host sync**: the sequencer follows DAW transport (PPQ +
  tempo, 16th notes) when the host plays; an internal transport
  (PLAY, TEMPO 37–290 BPM) runs it standalone or with the DAW
  stopped. Host tempo outside the hardware range is still
  followed.
- **Per-voice mute/solo** (mute always silences, including a
  soloed voice and its ringing tail; solo selects among the
  unmuted — suite-wide law, shared with DJDD-808/SEQ),
  per-voice level sliders in the grid
  gutter, drag-to-paint step editing, right-click audition,
  randomise and clear.
- **8 pattern slots (A–H)** with preset house/techno patterns
  instead of the hardware's 96 patterns / track mode. Track
  mode is not implemented.
- **MIDI triggering** (GM-ish, following the hardware's own
  note assignments): BD 35/36, RS 37, SD 38/40, CP 39,
  LT 41/43, CH 42/44, MT 45/47, OH 46, HT 48/50, Crash 49/57,
  Ride 51/59. Velocity maps to level and accent strength. The
  sequencer can be switched off (SEQ) for MIDI-only use.
- Editor voice audition, space-bar play/stop, resizable window,
  full parameter automation, and pattern/flam/velocity data
  saved in plugin state.
- Licence gate as per the suite: unlicensed = silence + Acid
  Flyer splash. The Gumroad product ID is a placeholder
  (`DJDD909-PENDING`) until the listing exists; demo serial
  `DJDD-DEMO-909-9C0C` (see README).
