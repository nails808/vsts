# Hardware fidelity — DJDD-808

Audit of `plugins/djdd-808` against the Roland TR-808 Rhythm
Composer (1980). Sources: Roland's TR-808 software product page
(https://www.roland.com/us/products/rc_tr-808), published
manual/spec summaries of the original panel (16 analog sounds on
11 tracks; BD level/tone/decay, SD level/tone/snappy, tom/conga
level/tuning with selector switches, claves/rim-shot and
maracas/hand-clap selector switches, cowbell level, cymbal
level/tone/decay, open-hat level/decay, accent level), and
published circuit analyses of the voice circuits (Werner, Abel &
Smith's TR-808 papers and service-note summaries: bridged-T
resonators, the six Schmitt-trigger square oscillators at
205.3 / 304.4 / 369.6 / 522.7 / 540 / 800 Hz, cymbal band-passes
near 3.44 and 7.1 kHz with a ~10.5 kHz high-pass top band, the
540/800 Hz cowbell tap, clap bursts). Nobody has A/B'd this
plugin against a real TR-808; "matches" below means matches the
published behaviour, not a null test, and several constants are
voiced approximations where Roland publishes no numbers. No
samples are used anywhere.

## Matches (published behaviour)

- Voice architecture: all 16 sounds are synthesised. Claves and
  maracas get their own rows (13 voice rows + accent row instead
  of the hardware's 11 tracks); the tom/conga selector switches
  are kept, so LC/MC/HC are the LT/MT/HT rows switched over.
- Panel controls are the hardware set: per-voice LEVEL, BD
  TONE/DECAY, SD TONE/SNAPPY, tom TUNING + tom/conga switch,
  CY TONE/DECAY, OH DECAY, ACCENT LEVEL, master volume, tempo.
  Voices the hardware gave only a level knob (RS, CL, CP, MA, CB,
  CH) have only a level here too.
- Bass drum is a pitched decaying ring with the attack punch
  (pitch over an octave up for the first ~6 ms) and the slow
  pitch "sigh" settling to the fundamental; TONE is a low-pass
  over body + click, DECAY sets the ring length.
- Snare is two shell resonators plus high-passed noise; SNAPPY
  raises the noise level and lengthens it, TONE shifts the shell
  pitch and noise brightness together.
- Hand clap is band-passed noise under the three-burst envelope
  (~10 ms bursts) with a longer reverb-like tail; maracas are a
  short bright noise burst.
- Cowbell, cymbal and hats share the six-square-oscillator
  metallic cluster; cowbell taps the 540/800 Hz pair through a
  band-pass voicing with a two-slope decay, cymbal splits the
  cluster into the two published band-pass voicings plus a top
  high-pass band (TONE balances low vs high), hats take the high
  band. Closed hat chokes the open hat.
- Accent is a track of its own: steps on the accent row hit
  harder, ACCENT LEVEL sets how much harder — 0 dB at knob
  minimum, and at maximum each voice answers by its service-note
  amount (drums/toms/cowbell ~9–11 dB, clap/cymbal/hats ~6 dB,
  maracas ~4.4 dB), not one flat gain for all voices.
- Shared circuits choke: closed hat cuts open hat and vice
  versa; rim shot/claves and hand clap/maracas (selector pairs
  on one circuit each) cut each other off with a ~4 ms fade,
  even though they have separate rows here.
- Control/decay ranges follow the service chart: TEMPO
  40–300 BPM; tom tuning LT 80–100 / MT 120–160 / HT 165–220 Hz;
  bass-drum decay ~72 ms–2.36 s, cymbal 350–1200 ms, open hat
  90–600 ms, closed hat fixed ~50 ms (decay times to −40 dB).
- Step buttons are coloured in the hardware's groups of four:
  red, orange, yellow, white.

## Approximations (character, not circuit)

- **Resonators.** The hardware voices are bridged-T networks
  pinged by a trigger pulse, with regeneration, component
  tolerances and amplitude-dependent pitch behaviour. DJDD-808
  voices each as a sine (plus a decaying harmonic) with an
  exponential pitch drop and amplitude decay — the same gesture,
  not the circuit. Fundamental pitches (BD ~52 Hz, toms
  ~92/122/162 Hz, congas ~148/196/262 Hz, snare shells
  ~180/330 Hz, rim ~455/1667 Hz, claves ~2500 Hz) and decay
  ranges are voiced from published analyses and recordings, not
  measured from a unit; real 808s vary unit to unit (the metallic
  oscillator frequencies alone are reported up to ~20% off
  nominal on some units).
- **Metallic cluster.** Naive (non-band-limited) squares at the
  published frequencies, like the hardware's Schmitt triggers,
  but the band-pass/high-pass voicings are textbook RBJ biquads
  at the published corners, not the bridged-T/swing-VCA network;
  envelope shapes are single exponentials per band. Oscillator
  phases are not free-running between hits in the way the
  hardware's are, so repeated cymbal/hat hits are more identical
  than on a real unit.
- **Noise.** One shared xorshift white-noise source stands in for
  the hardware's single transistor noise generator; its spectrum
  is whiter than the real (band-limited, slightly coloured)
  source, tamed per voice by the voicing filters.
- **Clap/maracas/rim/claves** envelopes and filter corners are
  the published approximations (clap band-pass ~1.3 kHz, bursts
  at 0/10/20 ms + tail); exact Qs and levels are choices.
- **Knob tapers** between the chart endpoints, and relative
  voice levels, are voiced so the useful range sits mid-knob —
  Roland does not publish tapers. Decay-time definitions in the
  chart are read as time to −40 dB; if Roland meant a different
  endpoint the spans shift together, the ratios stand.
- No circuit noise, hum, trigger bleed, individual outputs,
  DIN sync, or the hardware's pattern-write/song modes.

## Deliberate additions / deviations

- **Host sync**: the sequencer follows DAW transport (PPQ +
  tempo, 16th notes) when the host plays; an internal transport
  (PLAY, TEMPO 40–300 BPM) runs it standalone or with the DAW
  stopped. The hardware syncs via DIN sync and its own tempo
  knob.
- **Swing** (0–60%, odd 16ths late), **per-voice mute/solo**
  (mute always silences, including a soloed voice and its
  ringing tail; solo selects among the unmuted — suite-wide
  law, shared with DJDD-909/SEQ),
  per-voice level sliders in the grid gutter, drag-to-paint step
  editing, right-click audition, randomise and clear — not on
  the hardware, standard modern sequencer expectations.
- **8 pattern slots (A–H)** with preset patterns instead of the
  hardware's 64 patterns / rhythm-track (song) mode. Song mode
  is not implemented.
- **MIDI triggering** (the original has no MIDI): GM-ish map —
  BD 35/36, RS 37, SD 38/40, CP 39, LT 41/43/45, CH 42/44,
  OH 46, MT 47/48, CY 49/51/52/55/57, HT 50, CB 56, MA 70,
  CL 75, and congas LC 64 / MC 63 / HC 62 (force the conga
  sound regardless of the row switch). Velocity maps to level
  and accent strength. The sequencer can be switched off (SEQ)
  for MIDI-only use.
- Editor voice audition, space-bar play/stop, resizable window,
  full parameter automation and pattern data saved in plugin
  state.
- Licence gate as per the suite: unlicensed = silence + Acid
  Flyer splash. The Gumroad product ID is a placeholder
  (`DJDD808-PENDING`) until the listing exists; demo serial
  `DJDD-DEMO-808-8B0B` (see README).
