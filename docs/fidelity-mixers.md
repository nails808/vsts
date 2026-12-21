# Mixer fidelity audit — xone-eq, djm-eq, xone-fx, model-1, urei-1620

Hardware-fidelity DSP audit and tune, 20 Dec 2026. Goal: as close to
1:1 hardware sonically as the published specs allow. Parameter IDs,
ranges and defaults are unchanged; editors, `shared/` and CMake were
not touched.

**Method / honesty note.** Manufacturers publish band frequencies,
gain ranges and (sometimes) slopes, but almost never Q values, knob
tapers, crossover frequencies of isolators, or saturation curves.
Where a number is published, the plugin now matches it exactly.
Where it is not, the value below is *voiced* to the manufacturer's
description and flagged as an approximation — it is not a measurement
of the hardware. No circuit modelling, component colour, noise,
crosstalk or headroom behaviour is emulated anywhere; these are
clean digital models of the published response shapes.

Common to all five: a soft safety ceiling above 0.95 (≈ −0.45 dBFS,
asymptote 1.0) that the hardware does not have (the mixers below
have +20 dB or more of analogue headroom). It only bites on peaks
that would clip the DAW anyway, but it is a deviation. Knobs are
percentages, not the hardware's dB/rotation markings; centre detents
are at the parameter defaults.

---

## xone-eq — Allen & Heath Xone:92 music EQ

Sources: Xone:92 User Guide AP5345 (EQ description p.21, specs);
A&H feature list ("4-band EQ – total kill on HF and LF, wide Q for
cut, narrow Q for boost").

### Matches (published spec)
- Band frequencies: LO shelf turning point 250 Hz, LO MID bell
  350 Hz, HI MID bell 2 kHz, HI shelf turning point 2.5 kHz.
- +6 dB maximum boost on every band; mids cut to −30 dB; LO/HI cut
  to total kill.
- Topology: shelving LO/HI + bell mids (manual), **not** a crossover
  isolator. This was the big fix: the plugin previously split the
  signal into four LR4 crossover bands, so e.g. HI boost lifted
  everything above 2.2 kHz by the full amount and LO MID cut removed
  a whole 296–837 Hz band. It is now an RBJ biquad cascade
  (shelf/bell/bell/shelf).
- LO/HI full anticlockwise becomes a 12 dB/oct high-pass/low-pass
  filter at the turning point (manual, verbatim behaviour). Modelled
  as a smoothstep morph from the deepening shelf to a TPT
  state-variable HP/LP over the last quarter of travel. Verified:
  LO fully CCW is −12.3 dB at 125 Hz, −3.0 dB at 250 Hz, −0.3 dB at
  500 Hz; HI fully CCW mirrors this around 2.5 kHz.
- Asymmetric mid Q behaviour: narrow on boost, wide on cut (A&H
  publish the behaviour, not numbers — see Approximations).
- Centre is exact identity (0 dB biquads are sample-identical to
  dry), as on the hardware.

### Approximations (voiced, unpublished)
- Mid Q: 1.3 at +6 dB boost, 0.5 at −30 dB cut, interpolated.
  Verified shape: LO MID +6 dB gives +1.3 dB one octave out;
  −30 dB gives ≈ −17 dB one octave out, ≈ −10 dB two octaves out.
- Shelf Q 0.707; shelf gain is half the knob dB at the turning
  point (standard shelf definition; A&H don't publish the curve).
- Knob taper: boost dB-linear, cut −30 dB with a 1.25 power
  (finer near centre). The morph into the kill filter starts at
  −75 % travel; the hardware transition point is unpublished.
- Note the Xone:96 / 92 Mk2 use slightly different frequencies
  (220 / 320 / 1.8k / 2.4k Hz). This plugin targets the original
  92, as its faceplate states.

### Deviations
- No analogue saturation/headroom (channel is clean to the safety
  ceiling); no per-channel trim, fader or filter assign — EQ only.
- The M4L README titles the device "Xone:96 style" while using 92
  frequencies; the VST faceplate says 250/350/2k/2.5k, consistent
  with this model. Worth aligning the M4L title separately.

## djm-eq — Pioneer DJ DJM-A9 channel EQ / isolator

Sources: DJM-A9 manual (EQ/ISO knobs −26…+6 dB; channel equalizer
characteristic HI −26/+6 dB at 20 kHz, MID at 1 kHz, LOW at 20 Hz);
DJM family band frequencies 70 Hz / 1 kHz / 13 kHz; Pioneer
marketing ("frequency response of the isolators has been optimised"
on the A9 vs DJM-900NXS2, no figures given).

### Matches (published spec)
- +6 dB boost both curves; EQ curve cut −26 dB; ISO curve cut to
  full kill (−∞); EQ CURVE switch changes only the cut side.
- The two curves are now different topologies, as on the hardware:
  EQ = LOW shelf / MID bell / HI shelf biquad cascade (centre exact
  identity); ISO = LR4 (24 dB/oct) crossover isolator with allpass
  phase compensation, bands summing magnitude-flat at unity, true
  kills. Previously both curves were the crossover with different
  cut depths, which made EQ mode far broader than the hardware
  (MID boost lifted the whole 265 Hz–3.6 kHz band; LOW boost lifted
  everything under 265 Hz instead of shelving at 70 Hz).
- Switching EQ CURVE crossfades the two paths over ~20 ms (both run
  continuously), so switching with knobs down glides, no click.

### Approximations (voiced, unpublished)
- EQ band frequencies 70 / 1k / 13k Hz are the documented DJM-family
  figures. The A9 manual quotes full gain at 20 Hz / 20 kHz, which
  suggests the shelves reach full gain only at the extremes; shelf
  Q 0.5 (broad) and MID bell Q 0.85 are voiced so LOW reaches into
  the low-mids and HI into the presence range. Pioneer publish
  neither corners nor Q.
- ISO crossover splits 265 / 3606 Hz (geometric means of the band
  frequencies, inherited from the M4L). The real A9 isolator
  crossovers are unpublished and were deliberately changed from the
  900NXS2, so these are plausible, not verified.
- Knob tapers: boost dB-linear; EQ cut −26 dB with 1.25 power;
  ISO cut square-law to zero.

### Deviations
- No trim/fader/Sound Color FX (separate plugin); digital-clean —
  the A9 is itself digital, so this is closer than the analogue
  mixers, but Pioneer's exact DSP coefficients are not replicated.
- ISO centre is magnitude-flat but phase-rotated (true of any
  crossover isolator, hardware included); EQ centre is exact.

## xone-fx — Allen & Heath Xone:92 VCF filter

Sources: Xone:92 User Guide AP5345 (state-variable VCF, sweep
30 Hz–20 kHz, combinable HPF/BPF/LPF, resonance "mild" to "wild",
jumper option to limit maximum resonance).

### Matches (published spec)
- State-variable filter, 12 dB/oct, all three responses available
  simultaneously and summed: HPF+LPF = notch, HPF+BPF+LPF =
  all-pass (verified by construction — normalised bandpass).
- FREQ log sweep 30 Hz–20 kHz. No type toggled = exact dry
  passthrough (the hardware ON switch equivalent).
- Resonance does not self-oscillate: Q capped at ~14 (was ~22),
  with input saturation and state-dependent damping capping the
  peak, matching a DJ performance filter rather than a synth VCF.
  Saturation drive/compensation softened accordingly.

### Approximations (voiced, unpublished)
- Q range 0.71 (mild) to ~14 (wild), 1.4-power taper. A&H publish
  no Q figures; the manual's response graphs are qualitative.
- Analogue loop saturation (tanh input drive rising with RES,
  2× oversampled) is a character approximation, not a circuit model.
- FREQ taper is pure log; the hardware pot taper is unpublished.

### Deviations
- One filter section, not the hardware's two; no LFO, no VCF link,
  no crossfader assign, no channel assign — no parameters exist for
  them. Toggling a type on is the on switch.
- The M4L reset FREQ/RES to per-type defaults on toggle-on; the VST
  deliberately does not (would fight automation/presets).

## model-1 — PLAYdifferently MODEL 1 channel strip

Sources: MODEL 1 User Guide Issue 1 (2016) — Contour/Sculpt p.6,
Drive p.9, Master Filter p.4; PLAYdifferently product page.

### Matches (published spec)
- Sculpt: semi-parametric swept bell, +8 dB boost / −20 dB cut
  asymmetric, wide Q, "almost seven octaves" — FREQ 60 Hz–7.7 kHz
  is 7.0 octaves. Centre detent flat.
- Contour: low-Q, cut-only high-pass and low-pass filters that
  "do not add colour" — Q 0.5, 12 dB/oct, no peak. Open ends moved
  out of band (12 Hz / 22 kHz, was 15 Hz / 20 kHz) so fully open is
  flat like the hardware.
- Drive mechanism: the knob **lowers the preamp clip threshold**
  (fully CCW > +20 dBu stays clean; fully CW clips from ≈ −4 dBu),
  with make-up gain linked in at extreme settings — it does not add
  preamp gain. Re-modelled accordingly: soft-knee tanh clipper
  (4× oversampled) whose threshold falls 3.0 → 0.28 over the
  travel, small-signal gain unity at every setting, make-up to
  +4.5 dB over the last 40 % of travel, DRIVE 0 exactly clean.
  Previously it was gain-into-tanh (1–9× with 1/√ compensation),
  which made the whole signal up to ~+9 dB louder as it saturated —
  the opposite level behaviour to the hardware.
- Signal order Drive → Sculpt → contour HPF → contour LPF.

### Approximations (voiced, unpublished)
- Sculpt Q 0.65 boost / 0.55 cut ("wide Q" is all PLAYdifferently
  publish); exact FREQ endpoints unpublished.
- Contour closed ends (HPF 1.5 kHz, LPF 200 Hz) and slope are
  unpublished for the channel contours — the manual only shows
  "gentle roll-off, high out-of-band attenuation" graphs. (The
  separate Master Filter is published: HPF flat to 30 Hz → 1 kHz,
  LPF 20 kHz → 500 Hz; the channel contours are at least as wide.)
  M4L ranges kept.
- Drive threshold mapping assumes hot peaks near 0 dBFS; with
  quieter input the same knob position clips less, which is also
  true of the hardware (it depends on TRIM + input level).

### Deviations
- No TRIM (so Drive's interaction with input gain is fixed), no
  master filter, master EQ, aux sends or fader — channel strip
  EQ/drive section only.
- Saturation is a symmetric tanh; the real preamp's harmonic
  spectrum and the illuminated clip indication are not modelled.

## urei-1620 — Urei 1620 rotary channel + Bozak ISO-X isolator

Sources: Bozak ISO-X specification (18 dB/oct crossovers, Bass/Mid
400 Hz, Mid/Treble 4 kHz, Sub/Bass 80 or 100 Hz in 4-band mode;
gain +6 dB / unity centre / infinity cut; ALPS RK27 pots);
Urei 1620LE specifications (rotary faders, no channel EQ or trim,
master bass/treble ±10 dB, THD < 0.1 % at +20 dBu).

### Matches (published spec)
- Isolator crossovers 400 Hz / 4 kHz with **18 dB/oct** slopes —
  changed from LR4 24 dB/oct to 3rd-order Butterworth pairs
  (Q = 1 SVF section + one-pole section). Verified: LP+HP sums
  magnitude-flat (0.00 dB across the band), −3 dB per output at
  crossover, −18.1 dB one octave out, −36.1 dB two octaves out.
  Allpass phase compensation on the BASS band as before; kills total.
- Isolator gain range: centre unity, +6 dB full clockwise (now
  dB-linear, +3 dB at 75 %), full kill anticlockwise.
- The 1620 itself has no channel EQ — the isolator is the separate
  Bozak unit it was paired with; the plugin is that pairing, as
  labelled.

### Approximations (voiced, unpublished)
- LEVEL taper: audio/log-style rotary taper, unity at the 75 %
  working position (rotary DJs mix around 2 o'clock because there
  is no trim; unity-at-top would make the default position quiet),
  cubic below (50 % ≈ −11 dB, 25 % ≈ −29 dB — was −6/−18 dB with
  the old squared taper, far too hot mid-travel for rotary blends),
  dB-linear to +6 dB at 100 %. The exact 1620 pot taper is
  unpublished.
- Warmth: gentler tanh (a = 0.4, was 0.65) at 2× oversampling,
  near-inaudible at working level per the 1620's clean THD spec,
  rounding peaks only when LEVEL pushes past unity.
- Isolator cut taper square-law below centre.

### Deviations
- ISO-X 4-band mode (extra SUB band, 80/100 Hz split) not modelled
  — no parameter for it; plugin is the 3-band mode.
- No balance control, master bass/treble, house/booth outputs or
  phono stage; LEVEL +6 dB of push past unity is a plugin
  convenience (the hardware fader itself only attenuates; the push
  emulates running the channel hot into the master).
- Discrete-component colour of the Bozak/Urei path is approximated
  by the warmth stage only.

---

## Verification

- All five `PluginProcessor.cpp` translation units compile clean
  (`g++ -std=c++17 -fsyntax-only -Wall -Wextra` with each target's
  real JUCE defines/includes from `build/CMakeFiles/*.dir/flags.make`).
  A full plugin build on this VM still fails inside JUCE itself
  (missing `X11/extensions/Xrandr.h`), unrelated to these changes;
  the processor objects themselves compile.
- Response curves verified numerically (RBJ coefficients, SVF and
  Butterworth-3 prototypes): centre identity for xone-eq and djm-eq
  EQ mode, Xone kill-filter −3 dB points and 12 dB/oct slopes,
  mid-bell boost/cut widths, DJM shelf/bell gains, ISO-X
  18 dB/oct slope and flat summing, LR4 flat summing.
- Not verified: anything requiring the actual hardware, a DAW host,
  or listening tests. Q values, tapers and unpublished crossovers
  remain voiced approximations as flagged above.

---

## Signal-law audit addendum — 21 Dec 2026

Re-audit against Bobby's rule (all VSTs mimic hardware 1:1:
wet/dry/insert behaviour, defaults, ranges/tapers/boost-cut
limits, kill behaviour, bypass/off states). Ranges, tapers and
kill depths above were re-checked against the code and stand.
Three deviations the first audit missed were fixed; two of its
claims were wrong.

### Fixed

- **model-1 contours were not flat when open.** The claim above
  ("fully open is flat like the hardware") was wrong: at Q = 0.5
  the open LPF (22 kHz) alone is −1.6 dB at 10 kHz, −3.7 dB at
  16 kHz, −5.2 dB at 20 kHz, and the open HPF (12 Hz) −2.7 dB at
  20 Hz, so the default state was audibly dull and thin. Each
  contour now blends to dry over the last 10 % of travel towards
  open; fully open is exactly flat. The blend region is the
  knob's entry into the band (taper approximation, as before).
- **model-1 DRIVE 0 was not dry, and xone-fx off was not
  time-aligned.** Both ran the signal through the oversampler
  even when clean/off (kernel −0.9 dB at 16 kHz, −3.8 dB at
  18 kHz at 44.1 kHz; 15-sample group delay, not the ~8 the
  headers claimed, and unreported to the host). DRIVE now blends
  against a dry copy delayed 15 samples, so DRIVE 0 is exact dry
  and engaging it has no latency jump; xone-fx's dry path is
  delayed the same way, so off is exact dry at the reported
  latency and the soft-switch crossfade (the hardware switches
  are soft-switched against clicks) is comb-free. model-1,
  xone-fx and urei-1620 now report `setLatencySamples(15)`
  (measured impulse-response group delay). xone-eq and djm-eq
  are zero-latency.
- **xone-fx on/off dipped.** Wet gain and type gains faded
  simultaneously, so switching dipped through
  (1−t)·dry + t²·filtered. Now one crossfade only: type gains
  snap when switching on from settled-off, smooth when changing
  type while on, and freeze while switching off.
- **urei-1620 centre was not unity.** The warmth stage carried a
  0.99 factor (−0.09 dB small-signal, −0.53 dB at 0 dBFS) at the
  LEVEL-75 %/isolator-centre working position, where the ISO-X
  spec says unity. Small-signal gain is now exactly 1; peak
  rounding when pushed remains (−0.45 dB at 0 dBFS, voiced).

Default states after the fix: xone-eq centre = exact identity,
djm-eq centre (EQ curve) = exact identity, xone-fx all-off =
exact dry, model-1 (DRIVE 0, contours open, Sculpt flat) = exact
dry — each apart from the safety ceiling below — and urei-1620
at LEVEL 75 %/bands centred = magnitude-flat unity, phase-rotated
by the isolator crossover as the hardware unit is.

### Deliberate QoL additions (kept, not hardware)

- Soft safety ceiling above 0.95 in all five (xone-fx: wet path
  only, so off is untouched at any level). The hardware has
  +20 dB-plus headroom; this only bites on peaks that would clip
  the DAW. It does mean centre/default is not identity above
  −0.45 dBFS in the other four.
- xone-fx: no separate ON switch / channel assign / LFO —
  toggling a type is the on switch (hardware power-up state is
  LPF selected, filter off, i.e. dry; the plugin default is the
  same audible state). No FREQ/RES reset on toggle (automation).
- djm-eq EQ CURVE switch crossfades ~20 ms between the EQ and
  ISO paths (comb dip mid-switch at crossover frequencies);
  hardware switching behaviour is unpublished. Default curve EQ;
  hardware power-up curve unverified.
- urei-1620 LEVEL pushes +6 dB past unity (hardware fader only
  attenuates; emulates running the channel hot). ISO-X 4-band
  mode not modelled.
- Knobs are percentages, not hardware dB/rotation markings;
  parameter smoothing (15–30 ms) on all controls.
- Oversampler HF roll-off applies whenever model-1 DRIVE or
  xone-fx is engaged, and always in urei-1620 (anti-aliasing
  trade-off; analogue hardware is flat past 20 kHz).

### Still unverifiable

Q values, pot tapers, DJM isolator crossovers, model-1 contour
ranges/slope, xone-fx BPF peak level and resonance compensation,
drive/warmth saturation spectra — as flagged per plugin above.
No hardware, DAW-host or listening verification; compile-checked
syntax-only with each target's real JUCE flags (all five clean,
21 Dec 2026).
