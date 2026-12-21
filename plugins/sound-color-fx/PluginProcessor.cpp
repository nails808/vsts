#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace djdd::dsp;

namespace
{
// QoL safety ceiling only: transparent at/below unity (centre/off
// dry passes bit-transparent), asymptotes to +/-1.5 above it.
float softCeiling (float x)
{
    const float a = std::abs (x);
    if (a <= 1.0f) return x;
    return std::copysign (1.0f + 0.5f * std::tanh ((a - 1.0f) / 0.5f), x);
}
} // namespace

DjddSoundColorFxProcessor::ParameterLayout DjddSoundColorFxProcessor::createParameterLayout()
{
    using namespace juce;
    ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "effect", 1 }, "Color FX",
        StringArray { "Space", "Dub Echo", "Sweep", "Noise", "Crush", "Filter" }, 5)); // default Filter
    // Color: -100..+100, centre (0) = off, hardware law.
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "color", 1 }, "Color",
        NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-60.0f, 6.0f, 0.1f), 0.0f));
    return layout;
}

DjddSoundColorFxProcessor::DjddSoundColorFxProcessor()
    : DjddProcessor (BusesProperties()
                         .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     "T86lRo-eFSWKoo63XYYa5Q==", "DJM Sound Color FX", "DJDD-DEMO-COLORFX-9QX4")
{
    pEffect = apvts.getRawParameterValue ("effect");
    pColor  = apvts.getRawParameterValue ("color");
    pOutput = apvts.getRawParameterValue ("output");
}

juce::AudioProcessorEditor* DjddSoundColorFxProcessor::createEditor()
{
    return new DjddSoundColorFxEditor (*this);
}

void DjddSoundColorFxProcessor::prepareAudio (double sampleRate, int /*samplesPerBlock*/)
{
    for (auto& f : svf)  f.prepare (sampleRate);
    for (auto& f : svf2) f.prepare (sampleRate);
    reverb.prepare (sampleRate);
    for (auto& d : echoDelay) d.prepare (sampleRate, 1.2);
    for (auto& d : echoDamp) d.reset();
    for (auto& s : shaper) s.prepare();
    noise[0].state = 0x1234567u;
    noise[1].state = 0x89ABCDEFu;
    crushHold[0] = crushHold[1] = 0.0f;
    crushPhase[0] = crushPhase[1] = 0.0f;
    lastEffect = -1;

    colorSmooth.reset (sampleRate, 0.02);
    outputSmooth.reset (sampleRate, 0.03);
    echoSamplesSmooth.reset (sampleRate, 0.08); // slow glide = dub pitch bend
    colorSmooth.setCurrentAndTargetValue (pColor->load() * 0.01f);
    outputSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load(), -60.0f));
    echoSamplesSmooth.setCurrentAndTargetValue ((float) (sampleRate * 0.3));
}

void DjddSoundColorFxProcessor::clearEffectState()
{
    for (auto& f : svf) f.reset();
    for (auto& f : svf2) f.reset();
    reverb.clear();
    for (auto& d : echoDelay) d.clear();
    for (auto& d : echoDamp) d.reset();
    for (auto& s : shaper) s.reset();
}

void DjddSoundColorFxProcessor::processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numChannels == 0 || numSamples == 0) return;
    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;

    const int effect = juce::jlimit (0, 5, (int) std::round (pEffect->load()));
    if (effect != lastEffect) { clearEffectState(); lastEffect = effect; }

    colorSmooth.setTargetValue (pColor->load() * 0.01f);
    outputSmooth.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load(), -60.0f));

    // Dub Echo delay time is fixed on hardware ("delayed slightly",
    // no BPM feed in the Sound Color section; exact ms unpublished,
    // ~360 ms chosen). It does NOT sweep with the knob -- the old
    // 80 ms -> 1 s law was invented. PARAMETER (feedback) is folded
    // into depth in the Dub Echo case below.
    echoSamplesSmooth.setTargetValue ((float) (sr * 0.36));
    // Space: COLOR selects which ranges get reverb (left mid+low,
    // right mid+high, applied as a feed filter in the case below);
    // PARAMETER is feedback/tail, folded to a fixed generous tail.
    reverb.roomSize = 0.72f;
    reverb.damping  = 0.35f;
    // Dub repeats darken gently as they feed back, both sides.
    for (auto& d : echoDamp)
        d.setCutoff (sr, 4500.0f);

    float* data[2] = { buffer.getWritePointer (0),
                       numChannels > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0) };

    for (int n = 0; n < numSamples; ++n)
    {
        const float color = colorSmooth.getNextValue();
        const float depth = std::abs (color);
        const bool right = color >= 0.0f;
        const float outGain = outputSmooth.getNextValue();
        const float echoSamples = echoSamplesSmooth.getNextValue();

        float in[2] = { data[0][n], data[juce::jmin (1, numChannels - 1)][n] };
        float out[2] = { in[0], in[1] };

        // The effect path always runs, even at centre: centre is off
        // (output = dry, wet gains and Space/Dub feeds are gated by
        // engage/depth below), but reverb/echo tails decay in the
        // background instead of freezing and resurrecting stale audio
        // when the knob is turned again.
        {
            // Engage fade so crossing centre never clicks.
            const float engage = smoothstep (0.0f, 0.04f, depth);
            switch (effect)
            {
                case fxFilter:
                {
                    // Left: LP closing 18 kHz -> 70 Hz. Right: HP opening 25 Hz -> 9 kHz.
                    // Two cascaded TPT SVFs = 24 dB/oct, resonance blooms at extremes.
                    const float cutoff = right ? expMap (25.0f, 12000.0f, std::pow (depth, 1.4f))
                                               : expMap (18000.0f, 60.0f, std::pow (depth, 1.2f));
                    // PARAMETER = resonance, folded: blooms toward the
                    // extremes as with PARAMETER set high, capped sane.
                    const float q = 0.7071f + depth * depth * 1.6f;
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        svf[(size_t) ch].set (cutoff, q);
                        svf2[(size_t) ch].set (cutoff * 1.15f, q); // staggered stages tame the resonance peak
                        const auto o1 = svf[(size_t) ch].process (in[ch]);
                        const auto o2 = svf2[(size_t) ch].process (right ? o1.hp : o1.lp);
                        const float wet = right ? o2.hp : o2.lp;
                        out[ch] = lerpf (in[ch], wet, engage);
                    }
                    break;
                }
                case fxSweep:
                {
                    // A9 law: CCW gradually widens a notch, CW gradually
                    // narrows a bandpass; centre frequency is the
                    // PARAMETER knob (absent here, folded into a modest
                    // centre drift with depth so the knob still sweeps).
                    const float freq = right ? expMap (700.0f, 2800.0f, depth)
                                             : expMap (2800.0f, 700.0f, depth);
                    const float q = right ? expMap (0.7f, 9.0f, depth)    // narrowing
                                          : expMap (9.0f, 0.7f, depth);   // widening
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        svf[(size_t) ch].set (freq, q);
                        const auto o = svf[(size_t) ch].process (in[ch]);
                        // BP output of this SVF peaks ~Q; compensate so
                        // narrowing thins rather than just getting louder.
                        const float wet = right ? o.bp * (1.4f / (1.0f + q))
                                                : o.notch;
                        out[ch] = lerpf (in[ch], wet, engage);
                    }
                    break;
                }
                case fxNoise:
                {
                    // Filtered noise swell over the dry signal.
                    const float cutoff = right ? expMap (120.0f, 7000.0f, depth)   // HP opening
                                               : expMap (12000.0f, 250.0f, depth); // LP closing
                    // PARAMETER = noise volume, folded into depth.
                    // Dry channel passes unducked; noise mixes over it.
                    const float level = std::pow (depth, 1.5f) * 0.45f * engage;
                    const float dryGain = 1.0f;
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        svf[(size_t) ch].set (cutoff, 1.4f);
                        const auto o = svf[(size_t) ch].process (noise[(size_t) ch].next());
                        out[ch] = in[ch] * dryGain + (right ? o.hp : o.lp) * level;
                    }
                    break;
                }
                case fxCrush:
                {
                    // CCW: crush + distortion increases (900NXS2 table).
                    // CW: crushed sound through a highpass, stressed
                    // further the more you turn. PARAMETER = crush
                    // amount, folded into depth (bits/rate both sides).
                    const float bits = lerpf (16.0f, 3.0f, depth);
                    const float levels = std::pow (2.0f, bits - 1.0f);
                    const float rateDivide = expMap (1.0f, 32.0f, depth);
                    const float drive = right ? expMap (1.0f, 3.0f, depth)
                                              : expMap (1.0f, 12.0f, depth);
                    const float postCutoff = right ? expMap (80.0f, 4500.0f, depth)   // HP rising
                                                   : expMap (16000.0f, 3500.0f, depth); // LP tame
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        crushPhase[ch] += 1.0f;
                        if (crushPhase[ch] >= rateDivide)
                        {
                            crushPhase[ch] = 0.0f;
                            crushHold[ch] = in[ch];
                        }
                        float x = std::round (crushHold[ch] * levels) / levels;
                        x = shaper[(size_t) ch].process (x, drive);
                        svf[(size_t) ch].set (postCutoff, 0.7071f);
                        const auto o = svf[(size_t) ch].process (x);
                        x = right ? o.hp : o.lp;
                        // Insert law (manual: "outputs a crushed
                        // version of the original sound"): once
                        // engaged the whole channel is crushed, no
                        // uncrushed dry bleed under it.
                        out[ch] = lerpf (in[ch], x, engage);
                    }
                    break;
                }
                case fxDubEcho:
                {
                    // CCW echo on mid range only, CW on high only: the
                    // band selection is on the echo feed, dry is full
                    // range and unducked. Depth = wet amount with
                    // PARAMETER feedback folded in.
                    const float fb = 0.35f + 0.50f * depth;            // cap 0.85
                    const float wetGain = depth * engage;
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        // Feed filter: left bandpass (mid), right highpass.
                        svf[(size_t) ch].set (right ? 1800.0f : 900.0f, right ? 0.7071f : 0.9f);
                        const auto fo = svf[(size_t) ch].process (in[ch]);
                        // Feed gated by engage: centre = off, no new
                        // input enters the echo; repeats decay out.
                        const float feed = (right ? fo.hp : fo.bp * 1.4f) * engage;
                        const float tap = echoDelay[(size_t) ch].read (echoSamples);
                        const float damped = echoDamp[(size_t) ch].process (tap);
                        echoDelay[(size_t) ch].write (feed + softClip (damped * fb * 1.2f) / 1.2f);
                        out[ch] = in[ch] + tap * wetGain;
                    }
                    break;
                }
                case fxSpace:
                {
                    // CCW reverb on mid+low, CW on mid+high: feed
                    // filter selects the range, depth = wet amount.
                    // Manual: reverberation is *added to* the
                    // original sound, so dry stays unducked.
                    float feed[2];
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        svf[(size_t) ch].set (right ? 350.0f : 2800.0f, 0.7071f);
                        const auto fo = svf[(size_t) ch].process (in[ch]);
                        // Feed gated by engage: centre = off, tail
                        // decays instead of freezing (see above).
                        feed[ch] = (right ? fo.hp : fo.lp) * engage;
                    }
                    float rl, rr;
                    reverb.process (feed[0], feed[1], rl, rr);
                    const float wetGain = depth * (0.30f + 0.55f * depth) * engage;
                    out[0] = in[0] + rl * wetGain;
                    out[1] = in[1] + rr * wetGain;
                    break;
                }
                default: break;
            }
        }

        for (int ch = 0; ch < numChannels; ++ch)
            data[ch][n] = softCeiling (out[ch]) * outGain;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddSoundColorFxProcessor();
}
