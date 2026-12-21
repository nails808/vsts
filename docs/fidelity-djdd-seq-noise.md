# Internal consistency — DJDD-SEQ and noise

Neither has a direct hardware original, so there is no hardware
signal law to mimic. This note records the defaults/output law
they follow instead, and the deliberate voicing choices kept as
QoL. Audit 21 Dec 2026.

## DJDD-SEQ

- Fresh instance: nothing muted or soloed (a mockup artefact
  previously soloed the closed hat, silencing the other nine
  tracks), closed/open hat choke each other by default
  (group 1), other choke groups off. Choke fades in ~4 ms
  instead of clicking off.
- Mute always silences, including a soloed track and its ringing
  tail (dry and sends); solo selects among the unmuted. Same law
  as DJDD-808/909. Editor preview bypasses mute/solo.
- Output law: track Vol and Master mean what they say in dB
  (unity at 0 dB below the ceiling), the bottom of either range
  is silence rather than -36 dB, and the suite soft ceiling only
  catches peaks over 0.95 (previously an always-on tanh made a
  single track peak ~2.4 dB under its setting). Mono output
  folds L+R down so a hard-panned track does not vanish. Pan is
  constant-power with unity at centre.
- Accent step = velocity 1.0, plain step 0.72 (~2.9 dB apart);
  MIDI export writes 127/96 and import accents at >=110.
- Deliberate voicing defaults kept (mockup-approved, not
  neutral): Tone 55, Decay 70, Sat 10, compressor threshold
  -18 dB / ratio 4, track Vol -2 dB, Master -3 dB, swing 12%,
  humanize 25%, chain A+B with factory patterns at 128 BPM.
  A user sample is therefore coloured and shortened by default;
  Tone/Decay at 100 and Sat at 0 are the neutral settings.
- Humanize timing jitter applies to the internal transport
  only; host-synced steps stay on the host grid (velocity
  humanize applies either way). Known inconsistency, kept
  rather than delaying host steps off-grid.

## noise

- Effect slot: input passes through untouched at all times,
  including unlicensed; only audition is gated. No parameters
  are exposed to host automation (UI state only).
- Audition defaults: volume 0.8 linear, loop off, rate sync
  off. Loudness matching targets -14 dB and only ever turns
  samples down (gain capped at unity, floor -26 dB approx.),
  matching the desktop app.
- Rate sync is vinyl-style (pitch follows tempo), clamped
  0.25x-4x, and labelled as such in the UI. No time-stretch.
- Play/pause/volume gain ramp is a fixed ~5 ms at any block
  size/sample rate. Mono output folds the stereo audition down
  instead of dropping the right channel.
