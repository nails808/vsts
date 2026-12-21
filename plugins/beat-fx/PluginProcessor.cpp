#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace djdd::dsp;

namespace
{
    // Beat divisions as fractions of one beat. Includes 3/4, printed on
    // the DJM-900NXS2/A9 X-PAD and stepped by the BEAT buttons (the
    // iconic dotted echo); the M4L-derived list omitted it.
    // NOTE: adding 3/4 shifts choice indices >= 1/1 by one vs earlier
    // builds -- saved automation/presets for those values move a step.
    constexpr float beatValues[10] = { 1.0f/16, 1.0f/8, 1.0f/4, 1.0f/2, 3.0f/4,
                                       1.0f, 2.0f, 4.0f, 8.0f, 16.0f };
    // Hardware TIME ranges (A9 manual pp.52-56): delay-family and
    // Roll/Helix 10..4000 ms, Trans 10..16000 ms, Flanger/Phaser/
    // Filter cycle 10..32000 ms (beat fraction to 64 beats there;
    // this plugin's Beat list stops at 16/1, see fidelity doc).
    constexpr double maxPeriodSeconds = 16.0;
}

DjddBeatFxProcessor::ParameterLayout DjddBeatFxProcessor::createParameterLayout()
{
    using namespace juce;
    ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "effect", 1 }, "Beat FX",
        StringArray { "Delay", "Echo", "Ping Pong", "Reverb", "Pitch", "Spiral",
                      "Helix", "Flanger", "Phaser", "Filter", "Trans", "Roll" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "beat", 1 }, "Beat",
        StringArray { "1/16", "1/8", "1/4", "1/2", "3/4", "1/1", "2/1", "4/1", "8/1", "16/1" }, 5));
    // Amount (LEVEL/DEPTH): stored -100..+100 so existing automation
    // and presets keep working, but presented/mapped per effect:
    // Delay/Echo/Ping Pong/Reverb/Flanger/Phaser/Filter/Trans/Roll
    // use 0..100% (0 = off, anything above = on); Pitch/Spiral/Helix
    // use -50..+50% (0 = off, sign sets direction). Values outside an
    // effect's range are clamped in the DSP mapping below.
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "amount", 1 }, "Amount",
        NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "high", 1 }, "High Band", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "mid", 1 },  "Mid Band",  true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "low", 1 },  "Low Band",  true));
    // Output trim: -60 dB stands in for -inf (silence) at the bottom.
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f));
    return layout;
}

DjddBeatFxProcessor::DjddBeatFxProcessor()
    : DjddProcessor (BusesProperties()
                         .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     "bRqfCIVFlBwJobYE5AIzlQ==", "DJM Beat FX", "DJDD-DEMO-BEATFX-7K2P")
{
    pEffect = apvts.getRawParameterValue ("effect");
    pBeat   = apvts.getRawParameterValue ("beat");
    pAmount = apvts.getRawParameterValue ("amount");
    pHigh   = apvts.getRawParameterValue ("high");
    pMid    = apvts.getRawParameterValue ("mid");
    pLow    = apvts.getRawParameterValue ("low");
    pOutput = apvts.getRawParameterValue ("output");
}

juce::AudioProcessorEditor* DjddBeatFxProcessor::createEditor()
{
    return new DjddBeatFxEditor (*this);
}

void DjddBeatFxProcessor::prepareAudio (double sampleRate, int /*samplesPerBlock*/)
{
    for (auto& c : crossover) c.prepare (sampleRate, 250.0f, 4000.0f);
    for (auto& d : delayLine) d.prepare (sampleRate, maxPeriodSeconds + 0.1);
    for (auto& d : fbDamp)    d.reset();
    for (auto& p : pitch)       p.prepare (sampleRate, 0.045f);
    for (auto& p : spiralPitch) p.prepare (sampleRate, 0.045f);
    for (auto& p : helixPitch)  p.prepare (sampleRate, 0.35f); // unused since Helix rework; kept for state compat
    for (auto& r : rollLoop)    r.prepare (sampleRate, 4.0);   // Roll/Helix segment cap 4 s
    reverb.prepare (sampleRate);
    for (auto& f : filterSvf) f.prepare (sampleRate);
    for (auto& d : flangerDelay) d.prepare (sampleRate, 0.05);
    for (auto& ch : phaserStages) for (auto& s : ch) s.reset();
    flangerFb[0] = flangerFb[1] = 0.0f;
    phaserFb[0] = phaserFb[1] = 0.0f;
    lfoPhase = 0.0f;
    gateGain = 1.0f;
    lastEffect = -1;

    amountSmooth.reset (sampleRate, 0.03);
    outputSmooth.reset (sampleRate, 0.03);
    delaySamplesSmooth.reset (sampleRate, 0.05); // glide = tape-style pitch bend on Beat change
    amountSmooth.setCurrentAndTargetValue (mappedAmount());
    outputSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load(), -60.0f));
    delaySamplesSmooth.setCurrentAndTargetValue ((float) (sampleRate * 0.5));
}

float DjddBeatFxProcessor::mappedAmount (int effect) const
{
    const float raw = pAmount->load(); // percent, stored -100..+100
    const bool bipolar = (effect == fxPitch || effect == fxSpiral
                          || effect == fxHelix);
    return bipolar ? juce::jlimit (-50.0f, 50.0f, raw) / 50.0f   // -1..+1
                   : juce::jlimit (0.0f, 100.0f, raw) / 100.0f;  // 0..1, 0 = off
}

float DjddBeatFxProcessor::mappedAmount() const
{
    return mappedAmount (juce::jlimit (0, 11, (int) std::round (pEffect->load())));
}

void DjddBeatFxProcessor::clearEffectState()
{
    // Hardware cuts tails when you switch effect; clearing also stops a
    // stale feedback loop from blasting into a newly selected effect.
    for (auto& d : delayLine) d.clear();
    for (auto& d : fbDamp) d.reset();
    for (auto& p : pitch) p.clear();
    for (auto& p : spiralPitch) p.clear();
    for (auto& p : helixPitch) p.clear();
    for (auto& r : rollLoop) r.clear();
    reverb.clear();
    for (auto& f : filterSvf) f.reset();
    for (auto& d : flangerDelay) d.clear();
    for (auto& ch : phaserStages) for (auto& s : ch) s.reset();
    flangerFb[0] = flangerFb[1] = 0.0f;
    phaserFb[0] = phaserFb[1] = 0.0f;
}

void DjddBeatFxProcessor::processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numChannels == 0 || numSamples == 0) return;
    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;

    const int effect = juce::jlimit (0, 11, (int) std::round (pEffect->load()));
    const int beatIdx = juce::jlimit (0, 9, (int) std::round (pBeat->load()));
    const bool bandHigh = pHigh->load() > 0.5f;
    const bool bandMid  = pMid->load()  > 0.5f;
    const bool bandLow  = pLow->load()  > 0.5f;

    if (effect != lastEffect) { clearEffectState(); lastEffect = effect; rollEngaged = false; }

    // Tempo: host BPM, sane fallback when transport gives nothing.
    double bpm = hostBpm();
    if (! (bpm > 20.0 && bpm < 400.0)) bpm = 120.0;
    const double beatSeconds = 60.0 / bpm;
    // Per-effect hardware time cap (see beatValues comment).
    const double periodCap = (effect == fxTrans) ? 16.0
                           : (effect == fxFlanger || effect == fxPhaser || effect == fxFilter)
                                 ? 32.0 : 4.0;
    const double periodSeconds = juce::jlimit (0.010, periodCap,
                                               beatSeconds * (double) beatValues[beatIdx]);
    delaySamplesSmooth.setTargetValue ((float) (periodSeconds * sr));

    // Phase-lock tempo LFO/gate to the DAW grid: phase is derived
    // from host PPQ position, not free-running from transport start,
    // so Trans/Flanger/Phaser/Filter cycles land on the beat even
    // after loop jumps, seeks or starting mid-bar. Previously the
    // phase only reset on play and drifted relative to the grid.
    const bool playing = hostIsPlaying();
    const double ppq = hostPpq();
    if (playing && ppq >= 0.0)
    {
        const double cycles = ppq * beatSeconds / periodSeconds;
        lfoPhase = (float) (cycles - std::floor (cycles));
    }
    else if (playing && ! wasPlaying)
        lfoPhase = 0.0f;
    wasPlaying = playing;

    amountSmooth.setTargetValue (mappedAmount (effect));
    outputSmooth.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load(), -60.0f));

    // Per-block effect constants derived from (unsmoothed) depth; the
    // audible gains below use the smoothed amount per sample.
    const float amountTarget = mappedAmount (effect);
    const float depthTarget = std::abs (amountTarget);

    // Reverb: on hardware BEAT/TIME sets reverberation level 1..100%
    // (decay), LEVEL/DEPTH only the dry/wet balance, X-PAD the wet
    // filter cutoff. Map the Beat step to decay level; damping fixed
    // (no X-PAD equivalent in this plugin).
    reverb.roomSize = clampf (0.15f + 0.83f * ((float) beatIdx / 9.0f), 0.15f, 0.98f);
    reverb.damping = 0.35f;
    for (auto& r : rollLoop) r.setSegmentSamples ((int) (juce::jlimit (0.01, 4.0, periodSeconds) * sr));
    // Echo-family repeats stay fairly bright on the DJM (gentle
    // darkening only); Spiral a touch brighter so the rise reads.
    for (auto& d : fbDamp)
        d.setCutoff (sr, effect == fxSpiral ? 9000.0f : 7000.0f);

    // Roll/Helix record at the engage moment (hardware ON press), not
    // continuously. Amount leaving centre is this plugin's ON edge.
    const bool rollFx = (effect == fxRoll || effect == fxHelix);
    if (rollFx && depthTarget > 0.02f && ! rollEngaged)
        for (auto& r : rollLoop) r.restartCapture();
    rollEngaged = rollFx && depthTarget > 0.02f;

    const float lfoRateHz = clampf ((float) (1.0 / periodSeconds), 1.0f / 32.0f, 100.0f);
    const float lfoInc = lfoRateHz / (float) sr;
    // Trans gate edge smoothing (~2 ms one-pole).
    const float gateCoeff = std::exp (-1.0f / (0.002f * (float) sr));

    float* data[2] = { buffer.getWritePointer (0),
                       numChannels > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0) };

    for (int n = 0; n < numSamples; ++n)
    {
        const float amount = amountSmooth.getNextValue();
        const float depth = std::abs (amount);
        const float sign = amount < 0.0f ? -1.0f : 1.0f;
        const float outGain = outputSmooth.getNextValue();
        const float delaySamples = delaySamplesSmooth.getNextValue();

        // Fully off: bit-transparent dry (plus trim), no crossover colour.
        if (depth < 0.0005f)
        {
            for (int ch = 0; ch < numChannels; ++ch)
                data[ch][n] *= outGain;
            lfoPhase += lfoInc; if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
            continue;
        }

        // Split into bands; effect hears only selected bands.
        float dry[2], sel[2], unsel[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            const float x = data[juce::jmin (ch, numChannels - 1)][n];
            float lo, mid, hi;
            crossover[(size_t) ch].process (x, lo, mid, hi);
            dry[ch] = lo + mid + hi;
            sel[ch] = (bandLow ? lo : 0.0f) + (bandMid ? mid : 0.0f) + (bandHigh ? hi : 0.0f);
            unsel[ch] = dry[ch] - sel[ch];
        }

        float wet[2] = { 0.0f, 0.0f };
        // Hardware 1:1 (Bobby, 21 Dec 2026): engaged effect is wet
        // on SELECTED bands only; unselected bands pass dry
        // untouched (added back at output below), exactly like the
        // DJM FX FREQUENCY switches. All bands selected = 100% wet.
        // Level/Depth sets effect amount as on hardware.
        // A short engage ramp (depth 0..5%) avoids a click when
        // turning the knob off centre; beyond it, fully engaged.
        const float engage = smoothstep (0.0f, 0.05f, depth);

        switch (effect)
        {
            case fxDelay:
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    delayLine[(size_t) ch].write (sel[ch]);
                    wet[ch] = delayLine[(size_t) ch].read (delaySamples) * depth * 0.9f;
                }
                break;
            }
            case fxEcho:
            case fxPingPong:
            case fxSpiral:
            {
                const bool pingPong = (effect == fxPingPong);
                // LEVEL/DEPTH law (A9 manual): Echo/Ping Pong knob is
                // dry/wet balance ONLY -- feedback (repeat count) is
                // fixed by the algorithm, so repeats attenuate over
                // several beats even at low balance. Spiral's knob is
                // balance AND feedback.
                float fb, wetGain;
                if (effect == fxSpiral)
                {
                    fb = 0.30f + 0.55f * depth;              // cap 0.85
                    wetGain = 0.25f + 0.70f * depth;
                }
                else
                {
                    fb = 0.65f;
                    wetGain = depth;                          // balance
                }
                // Spiral always spirals UP (pitch rises as the delay
                // time shortens in the loop); there is no down mode
                // on a DJM. Depth sets rise per repeat, ~+2 st max.
                const float semis = depth * 2.0f;
                const float ratio = std::pow (2.0f, semis / 12.0f);
                float tap[2];
                // Ping Pong uses different L/R delay times on hardware
                // (ratio unpublished); 1 : 3/4 gives the alternating
                // bounce instead of a plain cross-fed equal delay.
                tap[0] = delayLine[0].read (delaySamples);
                tap[1] = delayLine[1].read (pingPong ? delaySamples * 0.75f
                                                     : delaySamples);
                for (int ch = 0; ch < 2; ++ch)
                {
                    float fbSignal = pingPong ? tap[1 - ch] : tap[ch];
                    if (effect == fxSpiral)
                        fbSignal = spiralPitch[(size_t) ch].process (fbSignal, ratio);
                    fbSignal = fbDamp[(size_t) ch].process (fbSignal);
                    // Soft-clip the loop so extreme settings saturate, never explode.
                    delayLine[(size_t) ch].write (sel[ch] + softClip (fbSignal * fb * 1.2f) / 1.2f);
                    wet[ch] = tap[ch] * wetGain;
                }
                break;
            }
            case fxReverb:
            {
                float rl, rr;
                reverb.process (sel[0], sel[1], rl, rr);
                const float wetGain = depth;   // balance; decay is on Beat
                wet[0] = rl * wetGain;
                wet[1] = rr * wetGain;
                break;
            }
            case fxPitch:
            {
                const float ratio = std::pow (2.0f, sign * depth * 12.0f / 12.0f); // +/-12 st
                for (int ch = 0; ch < 2; ++ch)
                    wet[ch] = pitch[(size_t) ch].process (sel[ch], ratio);
                break;
            }
            case fxHelix:
            {
                // Hardware Helix: segment recorded at ON, repeated;
                // LEVEL/DEPTH = ratio of sound overlay (how much new
                // input is recorded over the loop), fully CW fixes
                // (freezes) the output, fully CCW returns to original.
                // Pitch changes only when the effect time changes --
                // Amount does not pitch-shift. Approximated here:
                // capture keeps overlaying while engaged, freezes at
                // full depth, balance follows depth.
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto& loop = rollLoop[(size_t) ch];
                    loop.frozen = depth > 0.98f && loop.primed;
                    const bool wasPrimed = loop.primed;
                    const float looped = loop.process (sel[ch]);
                    wet[ch] = wasPrimed ? looped : sel[ch]; // first pass = dry
                }
                break;
            }
            case fxRoll:
            {
                // Hardware Roll: segment recorded at ON press repeats
                // unchanged; LEVEL/DEPTH = dry/roll balance. Changing
                // Beat re-slices the same captured start.
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto& loop = rollLoop[(size_t) ch];
                    if (loop.primed) loop.frozen = true;
                    const bool wasPrimed = loop.primed;
                    const float looped = loop.process (sel[ch]);
                    wet[ch] = wasPrimed ? looped : sel[ch];
                }
                break;
            }
            case fxFlanger:
            {
                // LEVEL/DEPTH = effect level: comb mix follows depth
                // across the whole travel (50/50 at max = deepest comb).
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float phase = lfoPhase + (ch == 1 ? 0.25f : 0.0f); // stereo offset
                    const float lfo = 0.5f - 0.5f * std::cos (6.28318530718f * phase);
                    const float dSamples = (float) sr * (0.0003f + lfo * 0.0045f * (0.3f + 0.7f * depth));
                    flangerDelay[(size_t) ch].write (sel[ch] + softClip (flangerFb[ch] * 0.75f * depth));
                    const float delayed = flangerDelay[(size_t) ch].read (dSamples);
                    flangerFb[ch] = delayed;
                    wet[ch] = 0.5f * sel[ch] + 0.5f * delayed; // full comb, wet-only out
                }
                break;
            }
            case fxPhaser:
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float phase = lfoPhase + (ch == 1 ? 0.25f : 0.0f);
                    const float lfo = 0.5f - 0.5f * std::cos (6.28318530718f * phase);
                    const float freq = expMap (250.0f, 3500.0f, lfo * (0.3f + 0.7f * depth));
                    const float t = std::tan (3.14159265359f * freq / (float) sr);
                    const float coeff = (t - 1.0f) / (t + 1.0f);
                    float x = sel[ch] + phaserFb[ch] * 0.65f * depth;
                    for (auto& stage : phaserStages[(size_t) ch])
                        x = stage.process (x, coeff);
                    phaserFb[ch] = x;
                    wet[ch] = 0.5f * sel[ch] + 0.5f * x; // full phaser mix, wet-only out
                }
                break;
            }
            case fxFilter:
            {
                const float lfo = 0.5f - 0.5f * std::cos (6.28318530718f * lfoPhase);
                // One sweep per beat period; depth widens the sweep and adds resonance.
                const float cutoff = expMap (expMap (4000.0f, 80.0f, depth),
                                             expMap (6000.0f, 16000.0f, depth), lfo);
                const float q = 0.7071f + depth * 3.0f;
                for (int ch = 0; ch < 2; ++ch)
                {
                    filterSvf[(size_t) ch].set (cutoff, q);
                    wet[ch] = filterSvf[(size_t) ch].process (sel[ch]).lp / (1.0f + depth * 0.5f);
                }
                break;
            }
            case fxTrans:
            {
                // LEVEL/DEPTH = balance AND duty: deeper = longer and
                // fuller cut. At max, open half the cycle, cut the
                // other half to silence; at half depth the cut is
                // a quarter cycle down to half level.
                const float openFrac = 1.0f - 0.5f * depth;
                const float target = (lfoPhase < openFrac) ? 1.0f : (1.0f - depth);
                gateGain = target + gateCoeff * (gateGain - target);
                wet[0] = sel[0] * gateGain;
                wet[1] = sel[1] * gateGain;
                break;
            }
            default: break;
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            // Engaged: wet selected bands + dry unselected bands
            // (hardware law). Full dry only during the 0..5%
            // engage ramp / amount 0 (handled above).
            const float out = (1.0f - engage) * dry[ch]
                            + engage * (unsel[ch] + wet[ch]);
            data[ch][n] = clampf (out, -1.5f, 1.5f) * outGain; // last-resort ceiling, trim after
        }

        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddBeatFxProcessor();
}
