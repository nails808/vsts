# DJDD VSTs

Fifteen DJ-hardware-inspired effects and instruments from [DJDD](https://djdd.online), built
with [JUCE 8](https://juce.com) (C++17, CMake). Each ships as **VST3**
(macOS + Windows) and **AU** (macOS); **DJDD-303, DJDD-808, DJDD-909 and
DJDD-SEQ also ship a Standalone app** — every other plugin (noise
included) is plugin-only. macOS builds are universal (Apple Silicon +
Intel).

## Products

| Product | Slug | Price (US$) | Formats | Inspired by |
|---|---|---|---|---|
| DJM Beat FX | `beat-fx` | 20 | VST3 / AU | Pioneer DJM beat-synced FX section |
| DJM Sound Color FX | `sound-color-fx` | 20 | VST3 / AU | Pioneer DJM Sound Color FX |
| RMX FX | `rmx-fx` | 20 | VST3 / AU | Pioneer RMX-1000 performance FX |
| Xone EQ | `xone-eq` | 20 | VST3 / AU | Allen & Heath Xone 4-band EQ |
| DJM EQ | `djm-eq` | 20 | VST3 / AU | Pioneer DJM 3-band EQ |
| XONE FX | `xone-fx` | 20 | VST3 / AU | Allen & Heath Xone filter/FX |
| MODEL 1 | `model-1` | 20 | VST3 / AU | PLAYdifferently MODEL 1 channel strip |
| UREI 1620 | `urei-1620` | 20 | VST3 / AU | UREI 1620 rotary mixer channel |
| DD-8 | `dd-8` | 20 | VST3 / AU | Boss DD-8 digital delay |
| RV-6 | `rv-6` | 20 | VST3 / AU | Boss RV-6 reverb |
| RE-2 | `re-2` | 20 | VST3 / AU | Boss RE-2 Space Echo |
| DJDD-303 | `djdd-303` | 20 | VST3 / AU / Standalone | Roland TB-303 Bass Line (synth + sequencer) |
| DJDD-808 | `djdd-808` | 20 | VST3 / AU / Standalone | Roland TR-808 Rhythm Composer (drum synth + sequencer) |
| DJDD-909 | `djdd-909` | 20 | VST3 / AU / Standalone | Roland TR-909 Rhythm Composer (drum synth + sequencer) |
| DJDD-SEQ | `djdd-seq` | 20 | VST3 / AU / Standalone | 16-step sample sequencer (10 user-loaded tracks, 66 factory patterns) |

All plugins are stereo/mono-in, same-channel-count-out effects (no MIDI),
except DJDD-303, DJDD-808, DJDD-909 and DJDD-SEQ, instruments (no audio input, stereo out,
MIDI in). Their Gumroad product IDs are still placeholders
(`DJDD303-PENDING`, `DJDD808-PENDING`, `DJDD909-PENDING`, `DJDDSEQ-PENDING`) until the listings exist.

**noise** (`plugins/noise/`, product name "noise") also builds from this
repo but is **not** part of the US$20 FX suite: it is the sample-browser
plugin for the noise desktop app, shipped as `noise-vst-mac.zip` /
`noise-vst-windows.zip` CI artefacts with the US$29 noise bundle, and
excluded from the suite .pkg / Inno installers and suite release assets.
It reads the desktop library read-only, shares the desktop serial/trial
via the noise licence worker (not the shared Gumroad `License` class),
and is versioned with the noise desktop app.

Pricing: all VSTs US$20 (mixers, effects and guitar pedals alike). These are sold as separate Gumroad VST
products (not the Max for Live listings). Licence verification currently
compiles in the Max for Live Gumroad product IDs; swap each plugin's
product ID to its new VST Gumroad product ID once those products are
created, then rebuild/re-release.

## Licensing (paid only, no demo mode)

Unlicensed plugins output **silence** (no processing) and show the Acid
Flyer splash until a serial is entered. There is no demo mode and no
way to dismiss the splash without activating.

Activation accepts two kinds of key, entered on the splash:

1. **Gumroad licence key** — verified online against
   `https://api.gumroad.com/v2/licenses/verify` (the purchase must not be
   refunded or chargebacked). On success the activation is cached in
   `<user app data>/DJDD/<Product>-license.txt` (serial + SHA-256 hash of
   serial + product ID + salt), so the plugin stays licensed offline
   afterwards.
2. **Bobby's demo serial** — a per-product serial accepted offline as a
   valid licence, exact match, case-insensitive (for Bobby's testing).

For CI / headless testing, setting the environment variable
`DJDD_LICENSE_BYPASS=1` activates every plugin without a key.

### Demo serials

Demo serials are compiled into each plugin (private repo — do not publish).

| Product | Demo serial |
|---|---|
| DJM Beat FX | `DJDD-DEMO-BEATFX-7K2P` |
| DJM Sound Color FX | `DJDD-DEMO-COLORFX-9QX4` |
| RMX FX | `DJDD-DEMO-RMXFX-3M8T` |
| Xone EQ | `DJDD-DEMO-XONEEQ-5R7W` |
| DJM EQ | `DJDD-DEMO-DJMEQ-8H3N` |
| XONE FX | `DJDD-DEMO-XONEFX-2K9P` |
| MODEL 1 | `DJDD-DEMO-MODEL1-6T4X` |
| UREI 1620 | `DJDD-DEMO-UREI-4W8M` |
| DD-8 | `DJDD-DEMO-DD8-9P2K` |
| RV-6 | `DJDD-DEMO-RV6-7M5T` |
| RE-2 | `DJDD-DEMO-RE2-3X8R` |
| DJDD-303 | `DJDD-DEMO-303-7A3C` |
| DJDD-808 | `DJDD-DEMO-808-8B0B` |
| DJDD-909 | `DJDD-DEMO-909-9C0C` |
| DJDD-SEQ | `DJDD-DEMO-SEQ-7S3Q` |

## Gumroad setup (selling these)

For each product on Gumroad:

1. Create the product and attach the installer downloads (the macOS
   `.pkg`, the Windows setup `.exe`, and/or the per-plugin zips from the
   GitHub release) as the product's files.
2. In the product's settings, enable **"Generate a unique license key per
   sale"**. Buyers then receive a licence key they paste into the
   plugin's activation panel.
3. Copy the product's **product ID** (Gumroad dashboard → product →
   the ID in the licence-key / API settings) into that plugin's
   processor source as the `gumroadProductId` passed to `DjddProcessor`.
   Verification will fail until the real ID is in place.
4. Refunds and chargebacks automatically invalidate the key at the next
   verification (already-cached activations are not re-checked).

## Building

Requirements: CMake 3.22+, a C++17 compiler. JUCE 8.0.4 is fetched
automatically via CMake FetchContent (pinned tag).

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

On macOS this produces a universal (arm64 + x86_64) build by default.
Artefacts land in `build/<Target>_artefacts/Release/{VST3,AU}/` (plus
`Standalone/` for DJDD-303/808/909/SEQ only, with icons from
`assets/icons/<slug>-{1024,256}.png`).

Packaging (macOS):

```sh
packaging/make-pkg.sh build dist
# -> dist/DJDD-VSTs-macOS.pkg   suite installer: VST3 ->
#    /Library/Audio/Plug-Ins/VST3, AU -> .../Components, standalone
#    apps (303/808/909/SEQ) -> /Applications
# -> dist/macos/<Product>-macOS.zip   per-plugin zip containing only
#    <Product>-Installer.pkg + README.txt (no bare .vst3/.component)
```

Packaging (Windows): stage the `.vst3` bundles into `dist\windows\VST3`
and the four standalone exes into `dist\windows\Standalone\<Product>\`,
install [Inno Setup 6](https://jrsoftware.org/isinfo.php), then compile
`installer\djdd.iss` for the suite installer, or with
`/DPerPlugin=1 /DProductName=... /DProductId=...` (plus
`/DStandaloneExe=...` for 303/808/909/SEQ) for a per-plugin
`<Product>-Setup.exe`, zipped with a README.txt as
`<Product>-Windows.zip`. CI does all of this and verifies the zip
contents and installer payloads.

### CI / releases

`.github/workflows/release.yml` runs on every push to `main` (and on
manual dispatch): it builds all fifteen suite plugins (plus noise) on macOS (universal) and
Windows (x64), builds the `.pkg` and Inno Setup installers plus
per-plugin zips, and publishes them as a GitHub release tagged
`v1.0.<run number>`, marked latest.

## Unsigned builds: Gatekeeper and SmartScreen

The installers are **not code-signed or notarised** yet.

- **macOS:** Gatekeeper may refuse the `.pkg`. Right-click it and choose
  **Open**, or allow it under System Settings → Privacy & Security. Some
  DAWs may also need the quarantine attribute cleared on the installed
  plugins: `xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3" "/Library/Audio/Plug-Ins/Components"`.
- **Windows:** SmartScreen may warn about the setup `.exe`. Choose
  **More info → Run anyway**.

Signing/notarisation (Apple Developer ID + a Windows code-signing
certificate) is the fix when these go on sale properly.

## JUCE licence tier — check before selling

JUCE is dual-licensed (GPLv3 or a commercial JUCE licence). The free
**JUCE Starter** tier has conditions that matter here: an annual revenue
cap from JUCE-built products, and splash-screen / attribution
requirements for closed-source apps. **Bobby: confirm which JUCE tier
applies and whether the splash/attribution requirement and revenue cap
are acceptable before selling these plugins** — if not, a paid JUCE
licence (or GPL release) is needed. See <https://juce.com/get-juce/>.

## Hardware fidelity

Each plugin aims for a 1:1 match to its hardware section, visually
(layout, controls, markings drawn in code) and sonically (filter curves/Q,
saturation character, effect algorithms, parameter ranges/tapers checked
against manufacturer manuals/specs). Where manufacturers don't publish
values (Q, tapers, crossover points, feedback amounts), the model is
voiced to their descriptions — an approximation, not a measurement, and
nothing here has been A/B'd against the physical hardware yet.

Per-plugin detail — what matches, what approximates, known deviations:

- [DJM Beat FX, Sound Color FX, RMX FX](docs/fidelity-djm-rmx.md)
- [Xone EQ, DJM EQ, XONE FX, MODEL 1, UREI 1620](docs/fidelity-mixers.md)
- [DD-8, RV-6, RE-2](docs/fidelity-pedals.md)
- [DJDD-303](docs/fidelity-djdd-303.md)
- [DJDD-808](docs/fidelity-djdd-808.md)
- [DJDD-909](docs/fidelity-djdd-909.md)

Headline deviations: Beat FX LEVEL/DEPTH is 0..100% (0% = off, no
ON/OFF button) except Pitch/Spiral/Helix at -50..+50% (sign sets
direction); the stored `amount` parameter remains -100..+100 for
automation/preset compatibility, clamped/mapped per effect in the
DSP, and clamped into range in the editor on effect switch. Beat FX
and Sound Color FX output trims are hidden parameters (default
0.0 dB, still automatable). No Triplet/Mobius/Slip Roll; pedal
LOOP/tap/Twist/expression features omitted; pitch shifting is dual-tap
granular (some warble); spring reverbs are allpass approximations; no
circuit noise/headroom modelling.

## Layout

```
CMakeLists.txt            build definition + djdd_add_plugin() helper
shared/                   framework shared by all plugins
  DjddProcessor.h/.cpp    base processor (APVTS, state, licensing gate)
  License.h/.cpp          Gumroad verification, demo serials, cache
  DjddLookAndFeel.h/.cpp  dark amber house look and feel
  DjddComponents.h/.cpp   knob/toggle/combo wrappers + editor shell
plugins/<slug>/           one directory per plugin (processor + editor)
docs/                     hardware-fidelity notes per plugin group
packaging/make-pkg.sh     macOS .pkg + per-plugin zips
installer/djdd.iss        Windows Inno Setup script
.github/workflows/        CI build + release
```
