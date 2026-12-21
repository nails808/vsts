# Tempo sync / wet-dry debug — 21 Dec 2026

Bobby reported: DJM Beat FX not tempo synced with DAW, and not 100% wet.

## Root causes found

1. **Dry bleed by design (Beat FX).** Delay/Echo/Ping Pong/Spiral/Reverb were
   additive (`out = dry + wet`); insert effects crossfaded dry→wet by depth;
   unselected bands passed dry. Fixed: engaged Beat FX is a 100% wet insert —
   output is processed signal only, unselected bands muted, Level/Depth sets
   effect level/intensity internally. Short 0–5% engage ramp avoids clicks;
   Amount 0 remains bit-transparent dry (off).
2. **Tempo LFO/gate phase free-running (Beat FX + RMX FX).** Delay period did
   derive from host BPM, but Trans/Flanger/Phaser/Filter (Beat FX) and
   Trans/modulation (RMX) phase only reset on transport start and drifted
   off-grid after seeks/loops/mid-bar starts. Fixed: phase derived from host
   PPQ position every block.
3. **BPM display stuck at 120 in some hosts.** Editors polled
   `getPlayHead()` from the message thread, where some hosts provide no valid
   play head, so the LCD fell back to 120 regardless of DAW tempo. Fixed:
   host position cached on the audio thread in `DjddProcessor::processBlock`;
   editors read `displayBpm()`.

## Audit of the rest

- RMX FX: same phase fix; Scene dry/wet balance retained (hardware law).
- Sound Color FX: no BPM on hardware section (fixed times, by design);
  centre = off, engage fade OK.
- DD-8/RV-6/RE-2 pedals: E.Level dry+wet is hardware law, retained;
  footswitch off gates input, tails decay. No tempo features to sync.
- Xone EQ / DJM EQ / MODEL 1 / UREI 1620 / XONE FX: insert processors,
  defaults neutral/off verified in parameter layouts; no tempo, no dry bleed
  beyond designed saturation/filter blends.
- DJDD-303/808/909/SEQ: sequencers already PPQ-locked to host position
  with internal-clock fallback; no change.
- noise: host BPM read in processBlock, rate-sync audition; no change.

## Tests

`tools/test_beatfx.cpp` (DJDD_TEST_TOOLS=ON, DJDD_LICENSE_BYPASS=1):
- Delay 1/1 repeat time at 120 vs 140 BPM host tempo scales correctly.
- No dry impulse at input time when engaged (100% wet null check).
- Trans gate shut/open halves align to host PPQ position.

## Update later 21 Dec 2026 — hardware 1:1 band law

Bobby: mimic hardware 1:1 across ALL VSTs. Beat FX engaged law is
now hardware-true: wet on SELECTED FX FREQUENCY bands, unselected
bands pass dry untouched (reverts the mute-unselected behaviour
shipped earlier that day). All bands selected = 100% wet. Amount 0
= dry/off. Tempo PPQ-lock and BPM display fixes retained. Test
added: 60 Hz sine, Low deselected => dry low passes immediately;
all selected => early RMS ~0 (wet only).
