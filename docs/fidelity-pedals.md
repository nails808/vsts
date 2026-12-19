# Hardware fidelity — DD-8 / RV-6 / RE-2

Audit of the DJDD VST processors (`plugins/dd-8`, `plugins/rv-6`,
`plugins/re-2`, PluginProcessor only) against Boss's published
manuals/specs and the original Max for Live device READMEs
(`~/workspace/dd8-device`, `rv6-device`, `re2-device`).
Goal: as close to 1:1 hardware sonically as this architecture allows.
Parameter IDs unchanged; editors, `shared/` and CMake untouched.

Sources: DD-8 Reference Manual
(https://static.roland.com/assets/media/pdf/DD-8_Reference_eng01_W.pdf),
Boss DD-8 page (https://www.boss.info/AU/products/dd-8/), Boss RV-6
page (https://www.boss.info/global/products/rv-6/), RE-2 Owner's
Manual (https://lb.manuals.plus/boss/re-2-space-echo-manual), Boss
RE-2 page (https://www.boss.info/uk/products/re-2/), UA's RE-201
manual for original head times
(https://help.uaudio.com/hc/en-us/articles/33538271334164-Roland-RE-201-Space-Echo-Manual).
Boss publishes exact delay ranges for the DD-8, but no decay seconds
for the RV-6 and no knob milliseconds for the RE-2 — those voicings
below are reasoned targets, not measurements. Nobody has A/B'd these
plugins against the real pedals; "matches" means matches the
published behaviour/ranges, not a null test.

## DD-8

### Matches (published behaviour)
- Mode list and order: STANDARD, ANALOG, TAPE, WARM, REVERSE, +RV,
  SHIM, MOD, WARP, GLT (LOOP excluded, as in the M4L device).
- Per-mode TIME ranges are exactly the manual's Normal ranges:
  20–800 ms most modes, REVERSE 300–5000, SHIM 200–800, GLT 10–400.
- E.LEVEL at 3 o'clock ≈ effect at direct-sound level (manual), so
  max is above unity (~1.39×). Was: max = unity.
- REVERSE at E.LEVEL max: effect only, at input level, no direct
  (manual). Dry now fades out over the last 10% of the knob and wet
  caps at unity. Was: dry always present.
- GLT: FEEDBACK adjusts the *depth* of the GLT effect (manual), not
  regeneration. Now: fixed regen (0.62), knob = gate depth.
- FEEDBACK can oscillate at high settings (manual warning): caps now
  reach ~unity (1.0–1.05 by mode) behind a soft limiter, with a
  concave taper (few repeats ~9 o'clock, many by noon). Was: linear
  to a 0.92 cap — could never oscillate.
- SHIM is pitch-shifted sound *added* to the repeat (manual
  wording): now 0.72× repeat + 0.62× octave-up. Was: shifted only,
  so the first repeat was already an octave up with no anchor.
- Independent stereo (the pedal's default output mode): same delay
  both channels; MOD modulation now same-phase both sides.
- Carryover-style tail: ON/OFF gates the input, repeats ring out.

### Approximations (character, not circuit)
- ANALOG: 3.2 kHz loop lowpass + saturation + envelope
  companding-ish gain. No true BBD: no clock noise/aliasing, no
  real compander, repeats darken smoothly rather than grittily.
- TAPE: 4.2 kHz loop + proportional wow/flutter (~0.35% + 0.12% of
  delay time). No tape saturation curve measured from a real unit,
  no hiss/dropouts. Was: fixed ±3 ms wobble — huge pitch bend at
  short times, now proportional like tape speed.
- WARM: 7.5 kHz gentle loop softening, between STANDARD (18 kHz,
  near-clear) and ANALOG, per Boss's positioning. Was 5 kHz.
- MOD: depth scales with delay time (0.35–4 ms cap) at 0.8 Hz;
  Boss doesn't publish rate/depth.
- +RV: small 4-line FDN tail (~0.8 s) on the repeats; amount fixed
  relative to repeats, as the pedal gives no separate reverb knob.
- REVERSE: ping-pong buffered segments with short fades; segment =
  TIME, feedback regenerates into the capture.
- WARP: hardware is hold-the-pedal to raise feedback + level. No
  hold control in the plugin, so the input envelope stands in:
  playing blooms feedback toward oscillation and lifts wet level.
  The old 0.45 feedback floor (repeats even at FEEDBACK 0) is gone.
- GLT stutter re-aligns on a fresh transient after a gap, standing
  in for pressing the pedal on the note.
- TIME taper is log across each mode range; Boss's pot taper isn't
  published, so noon ≈ 126 ms in STANDARD is our choice.

### Deviations (not implemented)
- LOOP mode, tap tempo (67–10000 ms, tap divisions), TWIST,
  expression control, Long delay (doubled ranges via jack
  connection), Direct Mute, panning/wide stereo output modes,
  buffered-bypass colour. All need new parameters/UI or host tempo
  plumbing — out of scope for a processor-only tune.
- Pitch shifter (SHIM) is dual crossfaded delay taps: audible
  warble on sustained material vs Boss's DSP.
- Output safety ceiling is a soft limiter, not the pedal's
  headroom behaviour; nominal -20 dBu staging isn't modelled.

## RV-6

### Matches (published behaviour)
- Mode list and knob order: +DELAY, SHIMMER, DYNAMIC, ROOM, HALL,
  PLATE, SPRING, MODULATE.
- Knob jobs: E.LEVEL = reverb volume, TONE = tone colour, TIME =
  reverb length; tail continues when switched off (input gating).
- Mode characters per Boss: ROOM warm/short, HALL clear/spacious,
  PLATE extended highs, SPRING amp spring, MODULATE = hall +
  modulation, SHIMMER = sparkling octave overtones, DYNAMIC =
  depth follows playing, +DELAY = reverb + delay synergy.
- TIME/TONE move several internal parameters together (Boss):
  TIME drives RT60 mainly, size and predelay part-way; damping
  darkens slightly as TIME rises.

### Approximations
- One stereo 8-line FDN (Hadamard, per-line RT60 gains/damping,
  input diffusion) voiced per mode — not Boss's proprietary
  algorithms. RT60 spans are targets (Boss publishes none):
  ROOM 0.35–2.4 s, SPRING 0.6–3.0, +DELAY 0.9–5.5, PLATE 0.8–6.0,
  HALL/MODULATE/DYNAMIC 1.0–8.0, SHIMMER 1.2–9.0.
- TONE is now a tilt with near-neutral noon (wet lowpass 1.2k→12k
  below noon, opening to 20k above, plus a ± low shelf). Was: a
  plain 2–18 kHz lowpass that sat at 6 kHz at noon — far too dark.
- +DELAY: echo time follows TIME (~180–576 ms) and echo feedback
  follows TONE (0.12–0.62), echo feeding the tank plus a direct
  tap. Inferred from Boss's "parameters move together" description;
  the manual doesn't specify the mapping. Was: fixed 375 ms/0.35.
- SHIMMER: +12 regeneration into the tank (dual-tap shifter —
  warble on sustained notes), lowpassed at 7 kHz.
- DYNAMIC: wet ducking under the input envelope, blooming in gaps
  (floor 0.15, ~280 ms release). Threshold is level-dependent, so
  it behaves differently at synth vs guitar levels.
- SPRING: small/dark tank voicing + dispersive allpass chain +
  780 Hz boing resonance. Still an approximation: no real spring
  drip/chirp physics, and a diffuse tank sits underneath where a
  real spring is mostly discrete reflections.
- MODULATE: tank lengths chorused ±0.6 ms at 0.55 Hz; a faint
  0.06 ms/0.3 Hz chorus also runs in other modes to keep tails
  from ringing metallically (Boss modes are not literally static
  either, but this is our choice).
- E.LEVEL taper: 1.5·knob^1.2 — present by noon, above dry at max.

### Deviations
- No 100%-wet (INPUT-B-only) routing, no expression-pedal E.LEVEL,
  no mono/stereo jack-sensing behaviour.
- No early-reflection pattern per mode; ROOM/HALL differ by size,
  decay, damping and predelay only.
- Decay times, predelays (0–20 ms base, scaled by TIME) and tone
  frequencies are voicing choices, not measured from hardware.

## RE-2

### Matches (published behaviour)
- 11 modes = the manual's head/reverb table exactly (modes 1–4
  echo only, 5–11 with spring reverb); heads at exactly 1×/2×/3×
  head-1 time (manual).
- REPEAT RATE clockwise = shorter intervals, with pitch glide while
  turning (motor-inertia smoothing) and tone darkening at slower
  speeds (manual: "the tone also changes along with the speed").
- INTENSITY full clockwise oscillates (manual): feedback cap 1.02
  with taper knob^1.25, bounded by tape saturation + soft limiter.
  Was: capped 0.95 with a squared taper — tamer than hardware.
- TONE is a tilt (manual): CW emphasises highs/cuts lows, CCW the
  reverse; noon ≈ 5.5 kHz repeat lowpass, lows intact. It now
  shapes the first repeat too, not only the regeneration. Was: a
  plain lowpass in the feedback path only, 3.1 kHz at noon.
- ECHO at zero + reverb modes = reverb only (manual); spring is
  fed by dry + echo and gated by mode, stereo.
- Carryover-style tail: ON/OFF gates input, echoes/reverb ring.

### Approximations
- REPEAT RATE range: head 1 spans 600 ms (CCW) → 20 ms (CW), log
  taper, head 3 to 1.8 s. Boss publishes no knob milliseconds:
  Normal mode is the RE-201's narrower range (original head 1
  ≈ 69–177 ms, head 3 ≈ 189–489 ms), Long doubles the range, and
  tap tempo reaches 1 s (Normal) / 2 s (Long) on head 1. This knob
  covers the expanded/Long territory in one sweep rather than
  restricting to the vintage range — a deliberate, documented
  compromise. Was 600→60 ms.
- Tape path: cubic-interpolated delay line, per-head lowpass
  (9/7/5.5 kHz, speed-scaled; later heads darker and slightly
  quieter), oversampled tanh saturation in the feedback loop.
  No real tape: no hiss, dropouts, head wear, bias or preamp
  colour in the repeats beyond the filters above.
- WOW & FLUTTER: drift (0.17 Hz) + wow (0.6 Hz) + flutter
  (5.3 Hz), tapered depth (~0.5% peak at the 25% default, ~3% at
  max). Frequencies/depths are plausible, not measured.
- Spring: short dispersive allpass chain (8–24 ms) with feedback
  and 3.8 kHz lowpass. Approximation — no true spring drip.
- ECHO/REVERB tapers (knob^1.35 / knob^1.5) are voicing choices.

### Deviations
- No tap tempo, TWIST, expression control, Normal/Long range
  switch, wet-only output, or RE-201 preamp simulation on the dry
  (dry is clean, like the pedal's analog-bypass setting).
- Stereo is two independent tape lines sharing one motor phase;
  the pedal's stereo reverb/echo behaviour is modelled only
  loosely.
- Self-oscillation is bounded and polite compared with a real
  Space Echo runaway; the soft ceiling prevents true blow-up.

## Changes made in this pass (processor files only)

- DD-8: E.LEVEL unity-at-3-o'clock mapping; REVERSE wet-only at
  max; GLT feedback = depth with transient re-alignment; feedback
  caps/taper to reach oscillation behind a soft limiter; SHIM
  blend instead of replace; proportional tape wow and MOD depth;
  loop voicings (STANDARD clearer, WARM gentler, per-mode loop
  highpass); WARP envelope swell without feedback floor; soft
  output ceiling instead of hard clip.
- RV-6: TONE tilt with neutral noon; +DELAY echo time/feedback
  follow TIME/TONE; gentler TIME→size coupling, predelay scales
  with TIME; RT60/damping retune per mode; DYNAMIC ducking more
  sensitive with slower bloom; SPRING chain/resonance voicing;
  SHIMMER feed up; E.LEVEL taper; soft ceiling.
- RE-2: rate range 600→20 ms head 1; INTENSITY to oscillation;
  TONE tilt applied to the echo; per-head darkness/trim with
  speed-scaled brightness; wow drift component + tapered depth;
  shorter spring dispersion; ECHO taper; soft ceiling.

All three PluginProcessor.cpp files syntax-check clean against the
JUCE headers in `build/_deps` (g++ -fsyntax-only with each target's
flags). Not built into plugins, not tested in a DAW, not A/B'd
against hardware — listening checks still needed, especially
feedback-at-max behaviour and the new E.LEVEL/TONE noon points.
