#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{

std::unique_ptr<juce::AudioParameterFloat> floatParam (
    const char* id, const char* name, float lo, float hi, float def,
    const char* label = "", float skew = 1.0f)
{
    juce::NormalisableRange<float> range (lo, hi, 0.01f);
    if (skew != 1.0f)
        range.setSkewForCentre (def);
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, range, def,
        juce::AudioParameterFloatAttributes().withLabel (label));
}

std::unique_ptr<juce::AudioParameterBool> boolParam (const char* id,
                                                     const char* name, bool def)
{
    return std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { id, 1 }, name, def);
}

std::unique_ptr<juce::AudioParameterChoice> choiceParam (
    const char* id, const char* name, juce::StringArray choices, int def)
{
    return std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { id, 1 }, name, choices, def);
}

float softClip (float x) noexcept { return std::tanh (x); }

// Asymmetric soft clip: positive half driven harder (even harmonics).
float asymClip (float x, float asym) noexcept
{
    return x >= 0.0f ? std::tanh (x * (1.0f + asym))
                     : std::tanh (x * (1.0f - asym * 0.6f));
}

// Harder knee for crunch/distortion circuits.
float hardishClip (float x) noexcept
{
    const float a = std::abs (x);
    if (a < 0.6f)
        return x - x * x * x * 0.22f;
    return std::copysign (0.6f + 0.4f * std::tanh ((a - 0.6f) * 2.2f), x);
}

} // namespace

DjddAnalogHeatProcessor::ParameterLayout DjddAnalogHeatProcessor::createLayout()
{
    ParameterLayout layout;
    // Global
    layout.add (boolParam ("active", "Active", true));
    layout.add (floatParam ("volume", "Main Volume", 0, 100, 80, "%"));
    // Heat block
    layout.add (boolParam ("heatOn", "Heat On", true));
    layout.add (choiceParam ("circuit", "Circuit",
        { "Clean Boost", "Saturation", "Enhancement", "Mid Drive",
          "Rough Crunch", "Classic Dist", "Round Fuzz", "High Gain" }, saturation));
    layout.add (floatParam ("drive", "Drive", 0, 127, 32));
    layout.add (floatParam ("level", "Level", 0, 127, 96));
    layout.add (floatParam ("mix", "Mix", 0, 100, 100, "%"));
    layout.add (floatParam ("eqLow", "EQ Low", -100, 100, 0));
    layout.add (floatParam ("eqHigh", "EQ High", -100, 100, 0));
    layout.add (choiceParam ("filterType", "Filter Type",
        { "Low Pass 2", "Low Pass 1", "Band Pass", "High Pass 1",
          "High Pass 2", "Band Stop", "Peak" }, 0));
    layout.add (boolParam ("filterOn", "Filter On", true));
    layout.add (floatParam ("freq", "Frequency", 20, 20000, 16000, "Hz", 0.25f));
    layout.add (floatParam ("reso", "Resonance", 0, 100, 10, "%"));
    layout.add (floatParam ("dirt", "Dirt", 0, 100, 0, "%"));
    // Gate
    layout.add (boolParam ("gateOn", "Gate On", false));
    layout.add (floatParam ("gateThresh", "Gate Threshold", -60, 0, -40, "dB"));
    layout.add (floatParam ("gateRelease", "Gate Release", 0, 100, 30, "%"));
    // Flow
    layout.add (choiceParam ("flowOrder", "Flow Order",
        { "Heat > FX", "FX > Heat", "Comp > Heat > FX", "Heat > Comp > FX" }, 0));
    // Delay
    layout.add (boolParam ("delayOn", "Delay On", false));
    layout.add (floatParam ("delayTime", "Delay Time", 10, 2000, 375, "ms", 0.3f));
    layout.add (floatParam ("delayFb", "Delay Feedback", 0, 100, 35, "%"));
    layout.add (floatParam ("delayMix", "Delay Mix", 0, 100, 25, "%"));
    // Reverb
    layout.add (boolParam ("reverbOn", "Reverb On", false));
    layout.add (floatParam ("revSize", "Reverb Size", 0, 100, 60, "%"));
    layout.add (floatParam ("revPredelay", "Reverb Pre-delay", 0, 200, 10, "ms"));
    layout.add (floatParam ("revMix", "Reverb Mix", 0, 100, 25, "%"));
    // Chorus
    layout.add (boolParam ("chorusOn", "Chorus On", false));
    layout.add (floatParam ("choDepth", "Chorus Depth", 0, 100, 50, "%"));
    layout.add (floatParam ("choRate", "Chorus Rate", 0.05f, 5, 0.6f, "Hz", 0.3f));
    layout.add (floatParam ("choMix", "Chorus Mix", 0, 100, 35, "%"));
    // Warble
    layout.add (boolParam ("warbleOn", "Warble On", false));
    layout.add (floatParam ("warDepth", "Warble Depth", 0, 100, 50, "%"));
    layout.add (floatParam ("warMix", "Warble Mix", 0, 100, 60, "%"));
    // Bits
    layout.add (boolParam ("bitsOn", "Bits On", false));
    layout.add (floatParam ("bitDepth", "Bit Reduction", 0, 100, 30, "%"));
    layout.add (floatParam ("srr", "Sample Rate Reduction", 0, 100, 20, "%"));
    layout.add (floatParam ("bitsMix", "Bits Mix", 0, 100, 100, "%"));
    // Compressor
    layout.add (boolParam ("compOn", "Compressor On", false));
    layout.add (floatParam ("compThresh", "Comp Threshold", -48, 0, -18, "dB"));
    layout.add (floatParam ("compRatio", "Comp Ratio", 1, 20, 4, ":1"));
    layout.add (floatParam ("compMix", "Comp Mix", 0, 100, 100, "%"));
    // Bass Focus
    layout.add (boolParam ("bassOn", "Bass Focus On", false));
    layout.add (floatParam ("bassFreq", "Bass Focus XFreq", 40, 400, 120, "Hz", 0.4f));
    layout.add (floatParam ("bassHp", "Bass Focus HP Level", 0, 100, 100, "%"));
    layout.add (floatParam ("bassLp", "Bass Focus LP Level", 0, 100, 100, "%"));
    // Modulation
    layout.add (floatParam ("envFilter", "Env to Filter", -100, 100, 0));
    layout.add (floatParam ("envDrive", "Env to Drive", -100, 100, 0));
    const juce::StringArray dests { "Filter Freq", "Drive", "Mix", "Bits", "Delay Mix" };
    for (int i = 1; i <= 3; ++i)
    {
        const auto n = juce::String (i);
        layout.add (floatParam (("lfo" + n + "Rate").toRawUTF8(),
                                ("LFO" + n + " Rate").toRawUTF8(),
                                0.01f, 30, 0.5f * (float) i, "Hz", 0.25f));
        layout.add (floatParam (("lfo" + n + "Depth").toRawUTF8(),
                                ("LFO" + n + " Depth").toRawUTF8(), -100, 100, 0));
        layout.add (choiceParam (("lfo" + n + "Dest").toRawUTF8(),
                                 ("LFO" + n + " Destination").toRawUTF8(), dests, 0));
    }
    return layout;
}

DjddAnalogHeatProcessor::DjddAnalogHeatProcessor()
    : DjddProcessor (DjddProcessor::stereoBuses(), createLayout(),
                     // TODO: swap in the Analog Heat +FX Gumroad product ID
                     // once its listing is created (licence wiring).
                     "ANALOG-HEAT-FX-PRODUCT-ID-TBD",
                     "ANALOG HEAT +FX", "DJDD-DEMO-HEATFX-4H7K")
{
}

void DjddAnalogHeatProcessor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    for (auto& ch : channels)
    {
        ch.preHp.setLowpass (60.0, sampleRate);
        ch.preLp.setLowpass (9000.0, sampleRate);
        ch.postLp.setLowpass (12000.0, sampleRate);
        ch.exciterHp.setLowpass (3500.0, sampleRate);
        ch.delay.prepare ((int) (sampleRate * 2.1) + 16);
        ch.chorus.prepare ((int) (sampleRate * 0.06) + 16);
        ch.warble.prepare ((int) (sampleRate * 0.08) + 16);
        ch.predelay.prepare ((int) (sampleRate * 0.25) + 16);
        ch.delayLp.setLowpass (4500.0, sampleRate);
        ch.delayHp.setLowpass (180.0, sampleRate);
        ch.reverb.prepare (sampleRate);
        ch.bassLp.setLowpass (120.0, sampleRate);
        ch.svf.reset(); ch.svfLp1.reset();
        ch.eqLowBq.reset(); ch.eqHighBq.reset(); ch.midBq.reset();
        ch.satPrev = 0.0f; ch.bitsHold = 0.0f; ch.bitsCounter = 0; ch.gateGain = 1.0f;
    }
    envFollow = 0.0f;
    compGain = 1.0f;
    lfoPhase[0] = lfoPhase[1] = lfoPhase[2] = 0.0;
    chorusPhase = warblePhase = warbleRand = warbleTarget = 0.0;
}

void DjddAnalogHeatProcessor::processAudio (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numChannels == 0 || currentSampleRate <= 0.0)
        return;
    const double sr = currentSampleRate;

    if (param ("active") < 0.5f)
        return; // bypassed: dry through

    // ---- read parameters once per block ----------------------------------
    const int circuit = (int) param ("circuit");
    const int filterType = (int) param ("filterType");
    const bool heatOn = param ("heatOn") > 0.5f;
    const bool filterOn = param ("filterOn") > 0.5f;
    const float mix01 = param ("mix") / 100.0f;
    const float wetLevel = std::pow (param ("level") / 127.0f, 1.4f) * 1.6f;
    const float eqLowDb = param ("eqLow") / 100.0f * 15.0f;
    const float eqHighDb = param ("eqHigh") / 100.0f * 15.0f;
    const double baseFreq = param ("freq");
    const double reso01 = param ("reso") / 100.0;
    const float dirt01 = param ("dirt") / 100.0f;
    const bool gateOn = param ("gateOn") > 0.5f;
    const float gateThresh = std::pow (10.0f, param ("gateThresh") / 20.0f);
    const float gateRelCoeff = (float) std::exp (-1.0 / (sr * (0.01 + param ("gateRelease") / 100.0 * 0.49)));
    const int flow = (int) param ("flowOrder");

    const bool delayOn = param ("delayOn") > 0.5f;
    const float delaySamples = (float) (param ("delayTime") * 0.001 * sr);
    const float delayFb = param ("delayFb") / 100.0f * 0.92f;
    const float delayMixBase = param ("delayMix") / 100.0f;
    const bool reverbOn = param ("reverbOn") > 0.5f;
    const float revFb = 0.45f + param ("revSize") / 100.0f * 0.48f;
    const float revPreSamples = (float) (param ("revPredelay") * 0.001 * sr);
    const float revMix = param ("revMix") / 100.0f;
    const bool chorusOn = param ("chorusOn") > 0.5f;
    const float choDepthMs = param ("choDepth") / 100.0f * 6.0f;
    const double choRate = param ("choRate");
    const float choMix = param ("choMix") / 100.0f;
    const bool warbleOn = param ("warbleOn") > 0.5f;
    const float warDepthMs = param ("warDepth") / 100.0f * 9.0f;
    const float warMix = param ("warMix") / 100.0f;
    const bool bitsOn = param ("bitsOn") > 0.5f;
    const float bitsAmtBase = param ("bitDepth") / 100.0f;
    const float srr01 = param ("srr") / 100.0f;
    const float bitsMix = param ("bitsMix") / 100.0f;
    const bool compOn = param ("compOn") > 0.5f;
    const float compThresh = std::pow (10.0f, param ("compThresh") / 20.0f);
    const float compRatio = param ("compRatio");
    const float compMix = param ("compMix") / 100.0f;
    const bool bassOn = param ("bassOn") > 0.5f;
    const float bassHpLvl = param ("bassHp") / 100.0f;
    const float bassLpLvl = param ("bassLp") / 100.0f;
    const float volume = std::pow (param ("volume") / 100.0f, 1.5f) * 1.25f;

    const float envToFilter = param ("envFilter") / 100.0f;
    const float envToDrive = param ("envDrive") / 100.0f;
    double lfoRate[3]; float lfoDepth[3]; int lfoDest[3];
    for (int i = 0; i < 3; ++i)
    {
        const auto n = juce::String (i + 1);
        lfoRate[i] = param (("lfo" + n + "Rate").toRawUTF8());
        lfoDepth[i] = param (("lfo" + n + "Depth").toRawUTF8()) / 100.0f;
        lfoDest[i] = (int) param (("lfo" + n + "Dest").toRawUTF8());
    }

    // Per-block filter/EQ coefficients
    for (auto& ch : channels)
    {
        ch.eqLowBq.setLowShelf (120.0, eqLowDb, sr);
        ch.eqHighBq.setHighShelf (6000.0, eqHighDb, sr);
        ch.midBq.setPeaking (900.0, 0.8, 5.0, sr);
        ch.bassLp.setLowpass (param ("bassFreq"), sr);
    }

    const float envAttack = (float) std::exp (-1.0 / (sr * 0.002));
    const float envRelease = (float) std::exp (-1.0 / (sr * 0.12));
    const float compAttack = (float) std::exp (-1.0 / (sr * 0.005));
    const float compRelease = (float) std::exp (-1.0 / (sr * 0.15));

    auto* dataL = buffer.getWritePointer (0);
    auto* dataR = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int n = 0; n < numSamples; ++n)
    {
        float in[2] = { dataL[n], dataR != nullptr ? dataR[n] : dataL[n] };

        // Envelope follower (from input, stereo-linked)
        const float peak = juce::jmax (std::abs (in[0]), std::abs (in[1]));
        envFollow = peak > envFollow
            ? peak + envAttack * (envFollow - peak)
            : peak + envRelease * (envFollow - peak);
        const float env01 = juce::jlimit (0.0f, 1.0f, envFollow * 1.4f);

        // LFOs
        float modFilter = envToFilter * env01 * 3.0f;   // octaves
        float modDrive = envToDrive * env01 * 64.0f;    // drive units
        float modMix = 0.0f, modBits = 0.0f, modDelayMix = 0.0f;
        for (int i = 0; i < 3; ++i)
        {
            lfoPhase[i] += lfoRate[i] / sr;
            if (lfoPhase[i] >= 1.0) lfoPhase[i] -= 1.0;
            const float lfo = std::sin (juce::MathConstants<float>::twoPi * (float) lfoPhase[i])
                              * lfoDepth[i];
            switch (lfoDest[i])
            {
                case 0: modFilter += lfo * 3.0f; break;
                case 1: modDrive += lfo * 64.0f; break;
                case 2: modMix += lfo * 0.5f; break;
                case 3: modBits += lfo * 0.5f; break;
                case 4: modDelayMix += lfo * 0.5f; break;
                default: break;
            }
        }

        const float drive127 = juce::jlimit (0.0f, 127.0f, param ("drive") + modDrive);
        const float drive01 = drive127 / 127.0f;
        const double freq = juce::jlimit (20.0, 20000.0,
                                          baseFreq * std::pow (2.0, (double) modFilter));
        const float mixNow = juce::jlimit (0.0f, 1.0f, mix01 + modMix);
        const float bitsAmt = juce::jlimit (0.0f, 1.0f, bitsAmtBase + modBits);
        const float delayMix = juce::jlimit (0.0f, 1.0f, delayMixBase + modDelayMix);

        chorusPhase += choRate / sr;
        if (chorusPhase >= 1.0) chorusPhase -= 1.0;
        warblePhase += 0.55 / sr;
        if (warblePhase >= 1.0)
        {
            warblePhase -= 1.0;
            warbleTarget = (random.nextFloat() * 2.0f - 1.0f);
        }
        warbleRand += 0.0006 * (warbleTarget - warbleRand);

        // ---- block lambdas (stereo pair in/out) ---------------------------
        auto heatBlock = [&] (float x, int c) -> float
        {
            auto& ch = channels[(size_t) c];
            const float dry = x;
            float v = x;
            // Circuit voicing + waveshaping (2x oversampled by midpoint)
            const float mid = 0.5f * (ch.satPrev + v);
            ch.satPrev = v;
            auto shape = [&] (float s) -> float
            {
                switch (circuit)
                {
                    case cleanBoost:
                    {
                        const float g = 1.0f + drive01 * 3.0f;
                        return softClip (s * g * 0.7f) / 0.7f * 0.8f;
                    }
                    case saturation:
                    {
                        const float g = 1.0f + drive01 * 5.0f;
                        return asymClip (s * g, 0.25f) * (0.85f / (1.0f + drive01 * 0.6f)) * 1.15f;
                    }
                    case enhancement:
                    {
                        const float g = 1.0f + drive01 * 4.0f;
                        float y = asymClip (s * g, 0.35f);
                        y += 0.18f * drive01 * ch.exciterHp.highpass (s * s * std::copysign (1.0f, s));
                        return y * 0.9f;
                    }
                    case midDrive:
                    {
                        const float g = 1.0f + drive01 * 9.0f;
                        return softClip (ch.midBq.process (s) * g * 0.55f) * 1.05f;
                    }
                    case roughCrunch:
                    {
                        const float g = 1.0f + drive01 * 14.0f;
                        return hardishClip (asymClip (s * g, 0.3f) * 1.3f) * 0.95f;
                    }
                    case classicDist:
                    {
                        const float g = 1.0f + drive01 * 18.0f;
                        float y = hardishClip (ch.preHp.highpass (s) * g);
                        return ch.postLp.lowpass (y) * 1.1f;
                    }
                    case roundFuzz:
                    {
                        const float g = 1.0f + drive01 * 22.0f;
                        float y = softClip (asymClip (s * g, 0.45f) * 1.6f);
                        return ch.postLp.lowpass (y) * 1.05f;
                    }
                    case highGain:
                    default:
                    {
                        const float g = 1.0f + drive01 * 30.0f;
                        float y = hardishClip (s * g);
                        y = hardishClip (y * (1.5f + drive01 * 2.5f));
                        return ch.postLp.lowpass (y) * 1.0f;
                    }
                }
            };
            v = 0.5f * (shape (mid) + shape (v));

            // 2-band EQ (inside Heat block, after circuit)
            v = ch.eqHighBq.process (ch.eqLowBq.process (v));

            // Multimode filter (+ Dirt: saturation in the filter path)
            if (filterOn)
            {
                if (dirt01 > 0.001f)
                    v = softClip (v * (1.0f + dirt01 * 4.0f)) * (1.0f - dirt01 * 0.25f);
                v = ch.svf.process (v, filterType, freq, reso01, sr, ch.svfLp1);
            }

            // Noise gate on the wet path
            if (gateOn)
            {
                const float target = envFollow > gateThresh ? 1.0f : 0.0f;
                const float coeff = target > ch.gateGain ? 0.5f : gateRelCoeff;
                ch.gateGain = target + coeff * (ch.gateGain - target);
                v *= ch.gateGain;
            }

            return dry * (1.0f - mixNow) + v * wetLevel * mixNow;
        };

        auto fxBlocks = [&] (float x, int c, bool includeComp) -> float
        {
            auto& ch = channels[(size_t) c];
            float v = x;
            if (bitsOn)
            {
                const float bits = 16.0f - bitsAmt * 14.0f; // 16..2 bits
                const float steps = std::pow (2.0f, bits - 1.0f);
                const int hold = 1 + (int) (srr01 * srr01 * 63.0f);
                if (++ch.bitsCounter >= hold)
                {
                    ch.bitsCounter = 0;
                    ch.bitsHold = std::round (v * steps) / steps;
                }
                v = v * (1.0f - bitsMix) + ch.bitsHold * bitsMix;
            }
            if (warbleOn)
            {
                ch.warble.write (v);
                const float wow = (float) (std::sin (juce::MathConstants<double>::twoPi * warblePhase)
                                           * 0.6 + warbleRand * 0.4);
                const float d = (float) (sr * 0.012) + wow * warDepthMs * 0.001f * (float) sr;
                const float wet = ch.warble.read (juce::jmax (2.0f, d));
                v = v * (1.0f - warMix) + wet * warMix;
            }
            if (chorusOn)
            {
                ch.chorus.write (v);
                const float lfo = std::sin (juce::MathConstants<float>::twoPi
                                            * (float) chorusPhase + (c == 1 ? 1.57f : 0.0f));
                const float d = (float) (sr * 0.014)
                              + lfo * choDepthMs * 0.001f * (float) sr;
                const float wet = ch.chorus.read (juce::jmax (2.0f, d));
                v = v * (1.0f - choMix) + wet * choMix;
            }
            if (delayOn)
            {
                const float echo = ch.delay.read (delaySamples);
                const float fb = ch.delayLp.lowpass (ch.delayHp.highpass (echo));
                ch.delay.write (v + fb * delayFb);
                v = v + echo * delayMix;
            }
            if (reverbOn)
            {
                ch.predelay.write (v);
                const float pre = ch.predelay.read (juce::jmax (1.0f, revPreSamples));
                const float wet = ch.reverb.process (pre, revFb);
                v = v * (1.0f - revMix * 0.6f) + wet * revMix;
            }
            if (includeComp && compOn)
            {
                // gain computed once per sample below via compGain (linked)
                v = v * (1.0f - compMix) + v * compGain * compMix;
            }
            return v;
        };

        // Compressor detector (stereo-linked, from block input)
        if (compOn)
        {
            float target = 1.0f;
            if (peak > compThresh && peak > 1.0e-6f)
            {
                const float overDb = 20.0f * std::log10 (peak / compThresh);
                const float grDb = overDb * (1.0f - 1.0f / compRatio);
                target = std::pow (10.0f, -grDb / 20.0f)
                       * std::pow (10.0f, (param ("compThresh") * -0.25f) / 20.0f); // makeup
            }
            const float coeff = target < compGain ? compAttack : compRelease;
            compGain = target + coeff * (compGain - target);
        }

        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            float v = in[c];
            switch (flow)
            {
                case 1: // FX > Heat
                    v = fxBlocks (v, c, true);
                    if (heatOn) v = heatBlock (v, c);
                    break;
                case 2: // Comp > Heat > FX (comp first, rest after)
                    if (compOn) v = v * (1.0f - compMix) + v * compGain * compMix;
                    if (heatOn) v = heatBlock (v, c);
                    v = fxBlocks (v, c, false);
                    break;
                case 3: // Heat > Comp > FX
                    if (heatOn) v = heatBlock (v, c);
                    if (compOn) v = v * (1.0f - compMix) + v * compGain * compMix;
                    v = fxBlocks (v, c, false);
                    break;
                case 0:
                default: // Heat > FX
                    if (heatOn) v = heatBlock (v, c);
                    v = fxBlocks (v, c, true);
                    break;
            }
            out[c] = v;
        }

        // Bass Focus last: mono the low end below crossover
        if (bassOn && numChannels > 1)
        {
            const float lpL = channels[0].bassLp.lowpass (out[0]);
            const float lpR = channels[1].bassLp.lowpass (out[1]);
            const float mono = 0.5f * (lpL + lpR);
            out[0] = (out[0] - lpL) * bassHpLvl + mono * bassLpLvl;
            out[1] = (out[1] - lpR) * bassHpLvl + mono * bassLpLvl;
        }

        dataL[n] = out[0] * volume;
        if (dataR != nullptr)
            dataR[n] = out[1] * volume;
    }
}

juce::AudioProcessorEditor* DjddAnalogHeatProcessor::createEditor()
{
    return new DjddAnalogHeatEditor (*this);
}

// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddAnalogHeatProcessor();
}
