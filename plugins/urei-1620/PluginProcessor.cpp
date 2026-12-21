#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
constexpr const char* bandIds[] = { "bass", "mid", "treble" };

// Rotary LEVEL taper: audio/log-style like the hardware pot.
// Unity at the 75 % working position (the 1620 has no trim, so
// unity lives part-way round the knob), cubic below it for long
// smooth blends (50 % ~ -11 dB, 25 % ~ -29 dB), then dB-linear
// to +6 dB at 100 % into the warmth stage. 0 % = silence.
float levelGainFor (float percent)
{
    const float x = juce::jlimit (0.0f, 1.0f, percent * 0.01f);
    if (x <= 0.75f)
    {
        const float t = x / 0.75f;
        return t * t * t;
    }
    return juce::Decibels::decibelsToGain (6.0f * (x - 0.75f) / 0.25f);
}

// Isolator band gain: centre 50 % unity, dB-linear to +6 dB at
// 100 % (75 % = +3 dB), square-law to full kill at 0 %.
float bandGainFor (float percent)
{
    const float p = juce::jlimit (0.0f, 100.0f, percent);
    if (p < 50.0f)
    {
        const float t = p / 50.0f;
        return t * t;
    }
    return juce::Decibels::decibelsToGain (6.0f * (p - 50.0f) / 50.0f);
}

// Gentle warmth: the 1620/Bozak path is clean (THD < 0.1 % at
// +20 dBu), so this is exactly unity at small signal (LEVEL at
// its 75 % working position + isolator centred = unity, as the
// ISO-X spec states) and only rounds peaks when LEVEL pushes
// past it. Oversampled (2x).
float warmth (float x)
{
    constexpr float a = 0.4f;
    return std::tanh (a * x) / a;
}
} // namespace

DjddUrei1620Processor::DjddUrei1620Processor()
    : DjddProcessor (BusesProperties()
                         .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     "0NJnjZyESIn5BewqB5VTog==",
                     "UREI 1620",
                     "DJDD-DEMO-UREI-4W8M")
{
    levelParam = apvts.getRawParameterValue ("level");
    for (int i = 0; i < numBands; ++i)
        bandParam[i] = apvts.getRawParameterValue (bandIds[i]);
}

DjddProcessor::ParameterLayout DjddUrei1620Processor::createParameterLayout()
{
    ParameterLayout layout;
    const juce::NormalisableRange<float> percent (0.0f, 100.0f, 0.01f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "level", 1 }, "LEVEL", percent, 75.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "bass", 1 }, "BASS", percent, 50.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "mid", 1 }, "MID", percent, 50.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "treble", 1 }, "TREBLE", percent, 50.0f));
    return layout;
}

void DjddUrei1620Processor::updateTargets (bool snap)
{
    auto set = [snap] (juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& s,
                       float target)
    {
        if (snap)
            s.setCurrentAndTargetValue (target);
        else
            s.setTargetValue (target);
    };
    set (levelGain, levelGainFor (levelParam->load()));
    for (int i = 0; i < numBands; ++i)
        set (bandGain[i], bandGainFor (bandParam[i]->load()));
}

void DjddUrei1620Processor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    oversampler.prepare (2);
    // Oversampler group delay, measured from its impulse
    // response; the signal always passes through it.
    setLatencySamples (15);
    for (int i = 0; i < numSplits; ++i)
    {
        const float f = juce::jlimit (10.0f, (float) (sr * 0.49), splitHz[i]);
        splitG[i] = std::tan (juce::MathConstants<float>::pi * f / (float) sr);
    }
    for (auto& ch : channels)
        ch.reset();
    levelGain.reset (sr, 0.03);
    for (auto& g : bandGain)
        g.reset (sr, 0.03);
    updateTargets (true);
}

void DjddUrei1620Processor::processAudio (juce::AudioBuffer<float>& buffer,
                                         juce::MidiBuffer& /*midi*/)
{
    juce::ScopedNoDenormals noDenormals;
    updateTargets (false);

    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();

    for (int n = 0; n < numSamples; ++n)
    {
        const float level = levelGain.getNextValue();
        float g[numBands];
        for (int i = 0; i < numBands; ++i)
            g[i] = bandGain[i].getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& state = channels[(size_t) ch];
            const float in = buffer.getReadPointer (ch)[n] * level;

            const float warmed = oversampler.process (ch, in,
                                                      [] (float s) { return warmth (s); });

            // Butterworth-3 (18 dB/oct) crossover tree: each
            // split's lowpass is a band,
            // its highpass feeds the next split. Earlier bands pass
            // through allpass compensation at each later split so
            // all bands arrive phase-aligned (sum magnitude-flat at
            // unity, like a hardware isolator; centre is not
            // sample-identical to dry, it is phase-rotated).
            float remainder = warmed;
            float bands[numBands];
            for (int s = 0; s < numSplits; ++s)
            {
                float lp, hp;
                state.xover[s].process (remainder, splitG[s], lp, hp);
                bands[s] = lp;
                remainder = hp;
            }
            bands[numBands - 1] = remainder;

            float out = 0.0f;
            for (int b = 0; b < numBands; ++b)
            {
                float band = bands[b];
                for (int s = b + 1; s < numSplits; ++s)
                    band = state.comp[b][s].processAllpass (band, splitG[s]);
                out += g[b] * band;
            }

            buffer.getWritePointer (ch)[n] = djdd_urei1620::softCeiling (out);
        }
    }
}

juce::AudioProcessorEditor* DjddUrei1620Processor::createEditor()
{
    return new DjddUrei1620Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddUrei1620Processor();
}
