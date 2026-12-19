# Hardware fidelity — DJM Beat FX / Sound Color FX / RMX FX

Audit + tune, 20 Dec 2026. Scope: `PluginProcessor.h/.cpp` of
`plugins/beat-fx`, `plugins/sound-color-fx`, `plugins/rmx-fx` only.
Editors, `shared/` and CMake untouched. Param IDs unchanged.

This is an honest account, not marketing: none of these is a circuit
or DSP clone of Pioneer hardware. Pioneer does not publish its effect
algorithms, filter coefficients, crossover frequencies, feedback
amounts or knob tapers. What can be matched 1:1 is the *control law*
(what each knob does, in which direction, over what range) and the
*effect topology* (what is fed where). That is what this audit fixed.
Voicing numbers (cutoffs, Q, feedback, gains) are informed estimates.

## Sources

- DJM-A9 Instruction Manual — Sound Color FX types pp.40–41, Beat FX
  types pp.52–56: https://anyflip.com/qmhw/yhxz/basic and
  https://anyflip.com/qmhw/yhxz/basic/51-100
- DJM-900NXS2 Operating Instructions — Types of effects p.15 (Sound
  Color FX table incl. PARAMETER column, Beat FX from Delay):
  https://www.manualshelf.com/manual/pioneer-dj/djm900nxs2/user-manual-english/page-15.html
- RMX-1000 Operating Instructions — Types of SCENE FX / ISOLATE FX
  effects: https://manuals.plus/pioneer/rmx-1000-professional-dj-effector-and-sampler-remix-station-manual
- remixbox parameter pages (Isolator gain options, Cut/Add, Trans/Roll,
  Gate/Drive patterns): https://manualstech.ams3.cdn.digitaloceanspaces.com/html/nl/pioneer/rmx-1000-remibox/html/rmx-1000-remibox13.page
- M4L specs these plugins were ported from: `~/workspace/djm800-device/README.md`,
  `~/workspace/rmx1000-device/README.md`. Several M4L laws turned out to
  be invented; where the manual contradicts the M4L README, the manual won.

## Param changes in this audit (read before shipping)

Param IDs are all stable. Two choice lists changed, which shifts
saved automation/preset indices:

1. **beat-fx `beat`**: `3/4` inserted between `1/2` and `1/1`
   (10 choices, default `1/1` now index 5). Indices ≥ old `1/1` move
   up one. `3/4` is printed on the 900NXS2/A9 X-PAD and stepped by the
   BEAT buttons; the dotted echo is core Pioneer behaviour and was missing.
2. **rmx-fx `beat`**: `1/2` and `3/4` inserted (10 choices, default
   `1/1` now index 5). The M4L list jumped `1/4 → 1/1`, which no
   Pioneer echo does.

No ranges or defaults changed otherwise. Editors that read choices from
APVTS (beat-fx editor does) pick the new lists up automatically; any
editor hardcoding beat labels/count needs updating by its owner.

---

## 1. DJM Beat FX (`plugins/beat-fx`)

Reference: DJM-A9 Beat FX (14 types) + DJM-900NXS2 Beat FX (14 types,
different set). This plugin has 12: the A9 set minus Triplet Filter,
Triplet Roll and Mobius, plus Pitch from the 900NXS2 (dropped on the
A9). Slip Roll and Vinyl Brake (900NXS2) are also absent. Adding the
missing types means changing the `effect` choice list — left for a
coordinated editor+processor change, not done here.

### What matches hardware now

- **Beat fractions** 1/16…16/1 including 3/4; period = beat × fraction.
- **TIME caps per effect** (A9 manual): Delay/Echo/Ping Pong/Spiral/
  Helix/Roll ≤ 4000 ms, Trans ≤ 16000 ms, Flanger/Phaser/Filter cycle
  ≤ 32000 ms, minimum 10 ms. Previously everything ran to 16 s.
- **Echo / Ping Pong LEVEL/DEPTH is balance only.** Feedback is fixed
  by the algorithm (0.65 here), so repeats attenuate over several
  beats even at low Amount. Previously feedback scaled with Amount,
  so quiet echoes also died immediately — wrong character.
- **Spiral knob is balance + feedback, and Spiral always rises.**
  There is no spiral-down on a DJM; pitch rises as delay time shortens
  in the loop. Amount sign no longer flips it. Rise ≤ ~+2 st/repeat.
- **Ping Pong has different L/R delay times** (manual), not just
  cross-feedback at equal times. Ratio 1 : 3/4 used; Pioneer does not
  publish the ratio.
- **Reverb: Beat sets reverberation level (decay), Amount sets
  balance** (A9: BEAT/TIME = reverberation level 1–100%, LEVEL/DEPTH =
  balance, X-PAD = wet filter cutoff). Previously Beat set size via
  period and Amount set damping — both wrong knobs.
- **Roll records at engage and repeats that segment unchanged**;
  Amount is dry/roll balance; changing Beat re-slices the same
  captured start. Previously it continuously re-captured (that is
  closer to Slip Roll) and Amount was a crossfade to silence during
  the first segment.
- **Helix is an overlay loop, not a pitch shifter.** Segment recorded
  at engage, Amount = overlay/balance ratio, full Amount freezes the
  loop (manual: fully CW fixes the output, fully CCW returns to
  original). Pitch on hardware changes only when effect time changes.
  The old ±6 st Amount pitch law was invented in the M4L spec.
- **Trans Amount is balance + duty** (manual): deeper = longer and
  fuller cut; max = open half cycle, cut half to silence.
- **Flanger/Phaser Amount is effect level across the whole travel**
  (comb mix 0→50/50). Previously mix saturated at 10% Amount.
- **Pitch ±12 st** matches the 900NXS2 −50%…+100% pitch range
  (octave down to octave up), centre = original, full-wet insert.
- **FX Frequency band assign**: effect hears only selected
  LOW/MID/HI bands, unselected bands stay dry, none selected = no
  effect. Topology matches; crossover frequencies do not (below).
- Switching effect cuts tails (state cleared), as on hardware.

### Approximations

- All voicing: feedback 0.65, damping cutoff 7 kHz (Spiral 9 kHz),
  flanger 0.3–4.8 ms sweep, 6-stage phaser 250 Hz–3.5 kHz, filter
  sweep 80 Hz–16 kHz with Q to ~3.7, reverb is Freeverb (8 combs +
  4 allpasses), pitch shift is dual crossfaded delay taps (~45 ms
  window, warbles on transients). None of this is Pioneer's DSP.
- Spiral rise is a fixed-ratio pitch shifter in the feedback loop;
  hardware pitch change comes from continuously changing delay time,
  which sounds smoother and less steppy per repeat.
- Helix overlay is approximated by continuous re-capture while
  engaged; the hardware attenuation-rate gesture (CCW then CW) is
  not modelled.
- LFO phase re-syncs on host transport start only; no quantize to
  beat grid position, no TAP, no X-PAD, no channel assign.

### Known deviations and why

- **Amount is bipolar centre-off; hardware LEVEL/DEPTH is unipolar**
  MIN (original sound) to MAX with a separate ON/OFF button. Kept
  because there is no ON/OFF param and the editor is built around
  centre-off; |Amount| = LEVEL/DEPTH travel. This is the single
  biggest gesture difference from the hardware.
- **Beat list stops at 16/1**; Flanger/Phaser/Filter go to 64 beats
  on hardware. Extending the list shifts indices again — coordinate
  with the editor owner if wanted.
- **Missing effects**: Triplet Filter, Triplet Roll, Mobius (A9);
  Slip Roll, Vinyl Brake (900NXS2). Pitch is present although the
  A9 dropped it (kept: removing a choice breaks presets worse).
- **Band crossover 250 Hz / 4 kHz is a guess.** Pioneer does not
  publish FX Frequency crossover points. LR4 crossover sums
  magnitude-flat but phase-shifts, so band-assigned additive effects
  (echo on HI only) comb slightly against dry in a way hardware
  may or may not.
- No TIME knob (fine ms), no X-PAD behaviour (tape-style time
  bending on Echo/Ping Pong on the A9), no wet filter on Reverb.
- Output trim −60…+6 dB and ±1.5 ceiling are plugin additions.

---

## 2. DJM Sound Color FX (`plugins/sound-color-fx`)

Reference: DJM-A9 pp.40–41, DJM-900NXS2 p.15. Six effects, COLOR knob
centre-off — this plugin's knob law already matched. The direction
laws inside several effects did not.

### What matches hardware now

- **Space**: CCW = reverb on mid+low ranges, CW = reverb on mid+high
  (feed filter LP 2.8 kHz / HP 350 Hz), depth = wet amount. Previously
  left was "smaller/darker", right "larger/brighter" — invented.
- **Dub Echo**: CCW = echo on mid range only, CW = echo on high only
  (band-selected feed, dry full-range and unducked), **delay time
  fixed** — there is no BPM feed in the Sound Color section and the
  knob does not sweep time. Previously time swept 80 ms→1 s with
  depth and repeats darkened/brightened by side; both invented.
- **Sweep**: CCW = notch bandwidth widening, CW = bandpass bandwidth
  narrowing (A9 wording). Previously centre frequency swept
  180 Hz↔6.5 kHz with fixed-ish Q — that is the PARAMETER knob's job,
  not COLOR's. (900NXS2 manual describes the left side as a gate
  effect; A9 manual says notch. A9 followed; flagged here because
  the two manuals genuinely disagree.)
- **Noise**: CCW noise filter cutoff descends, CW ascends; dry passes
  unducked, noise mixes over the channel. Dry ducking removed.
- **Crush**: CCW = crush + distortion increasing; CW = crushed sound
  through a rising highpass. Previously drive was stronger on the
  right — backwards.
- **Filter**: CCW lowpass closing (18 kHz→60 Hz), CW highpass opening
  (25 Hz→12 kHz), 24 dB/oct, resonance blooming toward extremes.

### Approximations / PARAMETER knob folding

There is **no PARAMETER param** in this plugin (hardware has one
shared PARAMETER knob). Each effect folds it somewhere; this is the
main fidelity gap in this plugin:

| Effect | Hardware PARAMETER | Folded here |
|---|---|---|
| Space | Feedback (tail) | Fixed generous tail (roomSize 0.72) |
| Dub Echo | Feedback | Folded into depth (fb 0.35→0.85) |
| Sweep | Centre frequency | Modest centre drift with depth (700↔2.8 kHz) so the knob still sweeps |
| Noise | Noise volume | Folded into depth |
| Crush | Crush amount | Folded into depth (bits 16→3, rate ÷32) |
| Filter | Resonance | Resonance blooms with depth, Q capped ~2.3 |

Adding a `parameter` param is the obvious next step but needs the
editor owner; param IDs must stay stable and a new knob is a UI change.

Other estimates: Dub Echo fixed time ~360 ms (unpublished; "delayed
slightly" is all the manual says), Space/Dub band edges, Crush
bit/rate curves, Noise level law, Filter taper (pow 1.2/1.4) and
cutoff endpoints. Reverb is Freeverb, not Pioneer's. No Center Lock
(A9 knob detent behaviour — a UI/hardware gesture, not DSP).

---

## 3. RMX FX (`plugins/rmx-fx`)

Reference: RMX-1000 manual, Scene FX (10) + Isolate FX (4). No X-PAD
FX, sampler or Release FX (by design, as in the M4L device). Chain
Input → Scene → Isolate → Output matches hardware order.

### What matches hardware now

The big fix: **the Scene knob is not a generic wet/dry.** Per manual:

| Effect | Scene knob (manual) | Sub 1 | Sub 2 |
|---|---|---|---|
| BPF Echo | BP filter cutoff | echo delay time | modulation |
| Echo | original/echo balance | echo delay time | filter cutoff |
| Noise | noise filter cutoff | noise volume | modulation |
| Spiral Up/Down | spiral delay time | echo delay time | pitch amount |
| Reverb Up/Down | degree of reverb | degree of reverb | HP/LP cutoff |
| HPF Echo | HP filter cutoff | echo delay time | modulation |
| LPF Echo | LP filter cutoff | echo delay time | modulation |
| Crush Echo | degree of crush | echo delay time | modulation |

Implemented as: Scene drives cutoff/balance/degree per effect
(BPF 150 Hz→6 kHz superimposed on dry then echoed; HPF 40 Hz→4 kHz
thinning dry+repeats; LPF 16 kHz→300 Hz darkening; Crush degree on
dry+echo; Noise cutoff 200 Hz→7 kHz over unducked dry; Echo balance;
Reverb degree from Scene+Sub 1 with Sub 2 wet HP/LP cutoff).
Fully CCW = original only. Previously Scene was wet/dry+feedback for
everything and Sub 1 was the cutoff — the two knobs were swapped
relative to hardware.

- **Beat param takes Sub 1's echo-delay-time role**, so Sub 1 is
  reassigned to feedback trim (Noise: volume, Reverb: degree, both
  manual-true). Sub 2 keeps manual roles: modulation (cutoff wobble,
  1 cycle/beat, depth by Sub 2), Echo feedback filter cutoff,
  Spiral pitch amount 0–4 st/repeat, Reverb HP/LP cutoff.
- **Isolator**: full CCW kills band, centre unity, full CW +6 dB,
  dB-law taper. (remixbox offers other boost amounts; +6 dB is the
  DJM isolator convention, RMX default unpublished.)
- **Cut/Add**: ADD = 1/8-beat delay, level per band (manual, was
  already right). CUT reworked to manual topology: LOW = bass-drum
  level, MID = HPF on non-kick material, HI = LPF on non-kick
  material. Previously CUT was a plain per-band level cut.
- **Trans/Roll**: cycle set by knob position in zones
  (1/1, 1/2, 1/4, 1/8 beat) for both sides; Trans = full cut in the
  second half of the cycle; Roll records from the moment the knob
  turns CW and repeats that segment. Previously fixed 1/2-beat gate
  depth and 1/4-beat continuously re-captured roll crossfade.
- **Gate/Drive**: CCW threshold gate per band, CW distortion amount
  per band (was already manual-true; kept).
- **Isolate centre = original**: all knobs centred now bypasses the
  crossover entirely instead of summing LR4 bands.

### Approximations

- Cut/Add CUT kick detection is approximated by the low band itself;
  hardware detects the bass drum and filters the *non-kick* remainder,
  which this 3-band split cannot separate cleanly.
- Spiral Scene knob builds wet/feedback; hardware Scene sets spiral
  delay time itself (Beat param sets echo time here). Pitch shift is
  fixed-ratio per repeat, Sub 2 amount — hardware pitch comes from
  delay-time change.
- Modulation (Sub 2) is cutoff LFO at 1 cycle/beat; what Pioneer
  modulates, at what rate/depth, is unpublished.
- All cutoff ranges, feedback caps (≤0.85), noise level cap, gate
  threshold range (−50…−6 dB), drive curve: estimates.
- Trans/Roll zone boundaries (quartiles of knob travel) are a guess;
  manual shows cycles 1/1, 1/2, 1/4, 1/8 by position without angles.

### Known deviations and why

- **Beat buttons don't exist on hardware** (Sub 1 is a continuous
  delay-time knob). Beat param is a plugin/M4L addition; it steals
  Sub 1's role, hence the Sub 1 reassignment above.
- **Isolate crossover 200 Hz / 2 kHz unpublished** (remixbox exposes
  LOW/MID/HI frequency choices; defaults not documented in sources
  found). LR4 phase behaviour as in Beat FX.
- No QUANTIZE (beat-grid alignment of Trans/Roll/X-PAD), no
  accidental-operation prevention, no remixbox customisation
  (patterns MILD/DEFAULT/WILD etc.), no X-PAD/Release sections.
- Input −24…+24 dB / Output −60…+6 dB trims vs hardware INPUT/OUTPUT
  LEVEL knobs with send/return vs master level switching: plugin
  convenience, not hardware law.
- Scene returning to zero cuts echo/reverb tails immediately
  (engage gate); hardware tail behaviour at full CCW is undocumented.

---

## Verification

- All three processor TUs compile clean:
  `make -f build/CMakeFiles/Djdd{BeatFx,SoundColorFx,RmxFx}.dir/build.make …/PluginProcessor.cpp.o`
  plus `g++ -std=c++17 -fsyntax-only -Wall -Wextra` on beat-fx.
- No audio/host test was run in this audit; knob-law changes (Echo
  balance, Helix/Roll capture, RMX Scene-as-cutoff, Sweep bandwidth)
  need a listening pass in a DAW before release. In particular check
  levels: BPF Echo superposition, Sweep narrow-BP peak, Dub Echo
  band feed, RMX Noise volume at Sub 1 default (50).
