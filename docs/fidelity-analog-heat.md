# ANALOG HEAT +FX — fidelity notes

Reference: Elektron Analog Heat +FX (manual + product page, researched
20 Dec 2026). Clean flat digital GUI in the DJDD suite style, panel
layout after the hardware: FLOW/HEAT/FX/MOD page keys, OLED screen,
circuit selector, DRIVE/LEVEL/MIX, LOW/HIGH EQ, filter
FREQUENCY/RESONANCE with type keys, ACTIVE, MAIN VOLUME.

## Matched to spec

- 8 stereo distortion circuits in manual order: Clean Boost,
  Saturation, Enhancement, Mid Drive, Rough Crunch, Classic Dist,
  Round Fuzz, High Gain. DRIVE/LEVEL 0–127 as on hardware.
- Resonant multimode filter, 7 types in manual order: Low Pass 2
  (12 dB/oct), Low Pass 1 (6 dB/oct), Band Pass, High Pass 1,
  High Pass 2, Band Stop (notch), Peak; filter on/off, Dirt.
- 2-band adaptable EQ (LOW/HIGH shelves) inside the Heat block.
- Noise gate in the Heat block.
- Digital FX blocks: Delay, Reverb (pre-delay), Chorus, Warble,
  Bit & Sample Rate Reduction, Compressor, Bass Focus (crossover
  XFreq, HP/LP levels, low end mono'd below crossover).
- Flow page: block order presets (Heat/FX/Comp permutations), Heat
  block enable; each FX block has its own on/off and mix.
- Modulation: envelope follower (to filter frequency and drive) and
  3 LFOs, each assignable to Filter Freq / Drive / Mix / Bits /
  Delay Mix.
- ACTIVE bypass, MAIN VOLUME, dry/wet MIX with LEVEL before the mix
  (parallel distortion as the manual describes).

## Approximations (honest list)

- The eight analog circuits are voiced digital waveshapers
  (asymmetric/hard-knee tanh variants with per-circuit pre/post
  voicing filters and 2x midpoint oversampling), not circuit models.
  Elektron does not publish schematics, component values, EQ
  frequencies/gain ranges, filter Q behaviour or drive gain staging;
  all are estimates voiced to the manual's circuit descriptions.
- Filter is a digital state-variable core, not the analog filter;
  resonance approaches but does not exactly self-oscillate like the
  hardware.
- Digital FX algorithms (FDN reverb, modulated-delay chorus/warble,
  feedforward compressor) are generic quality implementations, not
  Elektron's DSP. Delay is free-running ms (no tempo sync/BPM page),
  reverb has Size/Pre-delay/Mix only.
- Flow offers 4 order presets, not free per-block reordering with
  per-block dry/wet as on hardware.
- Modulation destinations are a subset (5) of the hardware mod
  matrix; no CV/expression inputs, no preset slots (host presets
  instead), no Overbridge/USB audio.
- Not bench-measured against a real unit; no DAW/hardware A/B yet.
