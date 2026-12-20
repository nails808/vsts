#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
constexpr const char* paramIds[] = { "low", "mid", "hi" };

// Knob % (-100..+100, 0 flat) -> EQ-mode band gain in dB:
// +6 dB clockwise, -26 dB anticlockwise, finer resolution near
// the centre detent on the cut side (1.25 power).
float eqGainDbForKnob (float percent)
{
    const float u = juce::jlimit (-1.0f, 1.0f, percent * 0.01f);
    if (u >= 0.0f)
        return 6.0f * u;
    return -26.0f * std::pow (-u, 1.25f);
}

// Knob % -> ISO-mode linear band gain: +6 dB clockwise, square-
// law taper to exactly 0 (true isolator kill) anticlockwise.
float isoGainForKnob (float percent)
{
    const float u = juce::jlimit (-1.0f, 1.0f, percent * 0.01f);
    if (u >= 0.0f)
        return juce::Decibels::decibelsToGain (6.0f * u);
    const float t = 1.0f + u;
    return t * t;
}
} // namespace

DjddDjmEqProcessor::DjddDjmEqProcessor()
    : DjddProcessor (BusesProperties()
                         .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     "Lk3YVPM91EPe3eWOmq7dtw==",
                     "DJM EQ",
                     "DJDD-DEMO-DJMEQ-8H3N")
{
    for (int i = 0; i < numBands; ++i)
        param[i] = apvts.getRawParameterValue (paramIds[i]);
    curveParam = apvts.getRawParameterValue ("curve");
}

DjddProcessor::ParameterLayout DjddDjmEqProcessor::createParameterLayout()
{
    ParameterLayout layout;
    const juce::NormalisableRange<float> range (-100.0f, 100.0f, 0.01f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "low", 1 }, "LOW", range, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "mid", 1 }, "MID", range, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "hi", 1 }, "HI", range, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "curve", 1 }, "EQ CURVE",
        juce::StringArray { "EQ", "ISO" }, 0));
    return layout;
}

void DjddDjmEqProcessor::updateTargets (bool snap)
{
    for (int i = 0; i < numBands; ++i)
    {
        if (snap)
            knob[i].setCurrentAndTargetValue (param[i]->load());
        else
            knob[i].setTargetValue (param[i]->load());
    }
    const float iso = curveParam->load() > 0.5f ? 1.0f : 0.0f;
    if (snap)
        isoMix.setCurrentAndTargetValue (iso);
    else
        isoMix.setTargetValue (iso);
}

void DjddDjmEqProcessor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (int i = 0; i < numSplits; ++i)
        splitG[i] = djdd_djm_eq::TptSvf::gFor (splitHz[i], sr);
    for (auto& ch : channels)
        ch.reset();
    for (auto& k : knob)
        k.reset (sr, 0.03);
    isoMix.reset (sr, 0.02);
    updateTargets (true);
}

void DjddDjmEqProcessor::processAudio (juce::AudioBuffer<float>& buffer,
                                       juce::MidiBuffer& /*midi*/)
{
    juce::ScopedNoDenormals noDenormals;
    updateTargets (false);

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    constexpr float k = 1.41421356f; // Q = 1/sqrt(2) per SVF -> LR4 split
    constexpr float shelfQ = 0.5f; // broad shelves (unpublished; voiced
    // so LOW still reaches into the low-mids and HI into the
    // presence range, as on the hardware)
    constexpr float midQ = 0.85f; // wide DJM mid bell (unpublished; voiced)

    for (int n = 0; n < numSamples; ++n)
    {
        float eqDb[numBands], isoGain[numBands];
        for (int i = 0; i < numBands; ++i)
        {
            const float pct = knob[i].getNextValue();
            eqDb[i] = eqGainDbForKnob (pct);
            isoGain[i] = isoGainForKnob (pct);
        }
        const float mix = isoMix.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& state = channels[(size_t) ch];
            const float in = buffer.getReadPointer (ch)[n];

            // EQ path: LOW shelf -> MID bell -> HI shelf.
            state.eq[0].setShelf (bandHz[0], eqDb[0], shelfQ, true, sr);
            state.eq[1].setBell (bandHz[1], eqDb[1], midQ, sr);
            state.eq[2].setShelf (bandHz[2], eqDb[2], shelfQ, false, sr);
            float eqOut = state.eq[0].process (in);
            eqOut = state.eq[1].process (eqOut);
            eqOut = state.eq[2].process (eqOut);

            // ISO path: LR4 crossover tree with allpass phase
            // compensation, bands summed at their knob gains.
            float remainder = in;
            float bands[numBands];
            for (int s = 0; s < numSplits; ++s)
            {
                float lp, hp;
                state.xover[s].process (remainder, splitG[s], k, lp, hp);
                bands[s] = lp;
                remainder = hp;
            }
            bands[numBands - 1] = remainder;

            float isoOut = 0.0f;
            for (int b = 0; b < numBands; ++b)
            {
                float band = bands[b];
                for (int s = b + 1; s < numSplits; ++s)
                    band = state.comp[b][s].processAllpass (band, splitG[s], k);
                isoOut += isoGain[b] * band;
            }

            const float out = (1.0f - mix) * eqOut + mix * isoOut;
            buffer.getWritePointer (ch)[n] = djdd_djm_eq::softCeiling (out);
        }
    }
}

juce::AudioProcessorEditor* DjddDjmEqProcessor::createEditor()
{
    return new DjddDjmEqEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddDjmEqProcessor();
}
