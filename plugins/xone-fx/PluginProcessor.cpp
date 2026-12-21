#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

DjddXoneFxProcessor::DjddXoneFxProcessor()
    : DjddProcessor (BusesProperties()
                         .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     "fFn9lGbPSXIpZFmKZgQtsw==",
                     "XONE FX",
                     "DJDD-DEMO-XONEFX-2K9P")
{
    freqParam = apvts.getRawParameterValue ("freq");
    resParam = apvts.getRawParameterValue ("res");
    toggleParam[0] = apvts.getRawParameterValue ("hpf");
    toggleParam[1] = apvts.getRawParameterValue ("bpf");
    toggleParam[2] = apvts.getRawParameterValue ("lpf");
}

DjddProcessor::ParameterLayout DjddXoneFxProcessor::createParameterLayout()
{
    ParameterLayout layout;
    const juce::NormalisableRange<float> percent (0.0f, 100.0f, 0.01f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "freq", 1 }, "FREQ", percent, 50.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "res", 1 }, "RES", percent, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "hpf", 1 }, "HPF", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bpf", 1 }, "BPF", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "lpf", 1 }, "LPF", false));
    return layout;
}

void DjddXoneFxProcessor::updateTargets (bool snap)
{
    auto set = [snap] (juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& s,
                       float target)
    {
        if (snap)
            s.setCurrentAndTargetValue (target);
        else
            s.setTargetValue (target);
    };

    set (freqPct, freqParam->load());
    set (resPct, resParam->load());
    bool anyOn = false;
    bool typeOn[3];
    for (int i = 0; i < 3; ++i)
    {
        typeOn[i] = toggleParam[i]->load() > 0.5f;
        anyOn = anyOn || typeOn[i];
    }
    // One crossfade only. The wet gain fades dry <-> filtered
    // (the hardware switches are soft-switched to prevent
    // clicks); the type gains must not fade at the same time or
    // the output dips through (1-t)*dry + t*t*filtered. So:
    // switching on from settled-off snaps the type gains (the
    // wet fade does the work), switching type while on smooths
    // them (response crossfade at full wet), and switching off
    // freezes them so the filtered signal stays whole while the
    // wet fade returns to dry.
    const bool wasOn = wetGain.getTargetValue() > 0.5f;
    if (snap)
    {
        for (int i = 0; i < 3; ++i)
            typeGain[i].setCurrentAndTargetValue (typeOn[i] ? 1.0f : 0.0f);
        wetGain.setCurrentAndTargetValue (anyOn ? 1.0f : 0.0f);
    }
    else if (anyOn)
    {
        const bool snapTypes = ! wasOn && wetGain.getCurrentValue() < 0.05f;
        for (int i = 0; i < 3; ++i)
        {
            if (snapTypes)
                typeGain[i].setCurrentAndTargetValue (typeOn[i] ? 1.0f : 0.0f);
            else
                typeGain[i].setTargetValue (typeOn[i] ? 1.0f : 0.0f);
        }
        wetGain.setTargetValue (1.0f);
    }
    else
    {
        wetGain.setTargetValue (0.0f); // type gains frozen, see above
    }
}

void DjddXoneFxProcessor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    oversampler.prepare (2);
    // Oversampler group delay, measured from its impulse
    // response; the dry path is delayed by the same amount
    // (below), so this is truthful on and off.
    setLatencySamples (15);
    for (auto& f : svf)
        f.reset();
    for (auto& row : dryDelay)
        for (auto& d : row) d = 0.0f;
    dryPos[0] = dryPos[1] = 0;
    freqPct.reset (sr, 0.03);
    resPct.reset (sr, 0.03);
    for (auto& g : typeGain)
        g.reset (sr, 0.015);
    wetGain.reset (sr, 0.02);
    updateTargets (true);
}

void DjddXoneFxProcessor::processAudio (juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& /*midi*/)
{
    juce::ScopedNoDenormals noDenormals;
    updateTargets (false);

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    const double oversampledSr = sr * 2.0;
    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();

    for (int n = 0; n < numSamples; ++n)
    {
        // FREQ % -> Hz, log sweep 30 Hz..20 kHz (hardware range).
        const float freqHz = 30.0f * std::pow (20000.0f / 30.0f,
                                               freqPct.getNextValue() * 0.01f);
        const float r = juce::jlimit (0.0f, 1.0f, resPct.getNextValue() * 0.01f);
        const float wet = wetGain.getNextValue();
        const float gHp = typeGain[0].getNextValue();
        const float gBp = typeGain[1].getNextValue();
        const float gLp = typeGain[2].getNextValue();

        // RES -> damping k: Q 0.71 (mild, gentle knee) at 0 %
        // rising to Q ~14 at 100 % (wild). The hardware resonance
        // is dramatic but is a DJ performance filter, not a
        // self-oscillating synth VCF -- A&H even fit jumpers to
        // limit maximum resonance -- so the top end is capped
        // short of oscillation and further tamed by the loop
        // saturation and state-dependent damping below.
        const float k = 1.41421356f * std::pow (0.0714f / 1.41421356f,
                                                std::pow (r, 1.4f));
        const float f = juce::jlimit (10.0f, (float) (oversampledSr * 0.45), freqHz);
        const float g = std::tan (juce::MathConstants<float>::pi * f
                                  / (float) oversampledSr);

        // Analogue loop behaviour, fading in with resonance so low
        // RES stays clean: input tanh drive + level compensation.
        const float satMix = juce::jmin (1.0f, r * 1.5f);
        const float drive = 1.0f + 1.4f * r * r;
        const float comp = 1.0f / (1.0f + 0.8f * r * r);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float dry = buffer.getReadPointer (ch)[n];
            auto& filter = svf[(size_t) ch];

            const float filtered = oversampler.process (ch, dry,
                [&] (float x)
                {
                    const float saturated = std::tanh (drive * x) / std::sqrt (drive);
                    const float in = (1.0f - satMix) * x + satMix * saturated;
                    // Extra damping as the bandpass state grows caps
                    // the resonance peak like analogue saturation does.
                    const float kEff = k + 0.18f * r
                                       * std::tanh (filter.ic1 * filter.ic1);
                    const auto out = filter.process (in, g, kEff);
                    return comp * (gHp * out.hp + gBp * out.bp + gLp * out.lp);
                });

            // None toggled (wet == 0) is exact dry, delayed by
            // the oversampler's 15 samples so the on/off
            // crossfade is time-aligned (no comb) and the
            // reported latency holds in both states.
            const float dryDelayed = dryDelay[(size_t) ch][(size_t) dryPos[ch]];
            dryDelay[(size_t) ch][(size_t) dryPos[ch]] = dry;
            dryPos[ch] = (dryPos[ch] + 1) % 15;
            buffer.getWritePointer (ch)[n] =
                (1.0f - wet) * dryDelayed
                + wet * djdd_xone_fx::softCeiling (filtered);
        }
    }
}

juce::AudioProcessorEditor* DjddXoneFxProcessor::createEditor()
{
    return new DjddXoneFxEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddXoneFxProcessor();
}
