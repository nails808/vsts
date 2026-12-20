#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
constexpr const char* paramIds[] = { "lo", "loMid", "hiMid", "hi" };

// Knob % (-100..+100, 0 flat) -> band gain in dB, hardware-
// asymmetric: +6 dB at full clockwise on every band; mids cut to
// -30 dB; LO/HI shelves deepen towards -30 dB and morph into the
// 12 dB/oct kill filter over the last quarter of travel (below),
// so the shelf figure at full CCW is never heard on its own.
// The 1.25 power on the cut side keeps fine resolution near the
// centre detent, like the hardware pot taper.
float gainDbForKnob (float percent)
{
    const float u = juce::jlimit (-1.0f, 1.0f, percent * 0.01f);
    if (u >= 0.0f)
        return 6.0f * u;
    return -30.0f * std::pow (-u, 1.25f);
}

// LO/HI kill morph: 0 = pure shelf, 1 = pure 12 dB/oct HP/LP.
// Starts at -75 % travel (shelf already ~-21 dB) and smoothsteps
// to the filter at full anticlockwise, matching the manual's
// "when turned fully anticlockwise the response changes to a
// high/low pass filter (12 dB/Oct)".
float killMorphForKnob (float percent)
{
    const float u = juce::jlimit (-1.0f, 1.0f, percent * 0.01f);
    const float t = juce::jlimit (0.0f, 1.0f, (-u - 0.75f) / 0.25f);
    return t * t * (3.0f - 2.0f * t);
}

// Mid bell Q, asymmetric like the hardware: narrow on boost
// (Q 1.3 at +6 dB) so boosting all four bands does not pile up,
// wide on cut (Q 0.5 at -30 dB) so a cut sucks out a broad
// region. A&H publish the behaviour, not the numbers; these are
// voiced to match the description.
float midQForGainDb (float gainDb)
{
    if (gainDb >= 0.0f)
        return 0.9f + 0.4f * (gainDb / 6.0f);
    return 0.9f - 0.4f * juce::jmin (1.0f, -gainDb / 30.0f);
}
} // namespace

DjddXoneEqProcessor::DjddXoneEqProcessor()
    : DjddProcessor (BusesProperties()
                         .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     "VXe_Qe9cV2ZhV46T6yu5xQ==",
                     "Xone EQ",
                     "DJDD-DEMO-XONEEQ-5R7W")
{
    for (int i = 0; i < numBands; ++i)
        param[i] = apvts.getRawParameterValue (paramIds[i]);
}

DjddProcessor::ParameterLayout DjddXoneEqProcessor::createParameterLayout()
{
    ParameterLayout layout;
    const juce::NormalisableRange<float> range (-100.0f, 100.0f, 0.01f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lo", 1 }, "LO", range, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "loMid", 1 }, "LO MID", range, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "hiMid", 1 }, "HI MID", range, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "hi", 1 }, "HI", range, 0.0f));
    return layout;
}

void DjddXoneEqProcessor::updateTargets (bool snap)
{
    for (int i = 0; i < numBands; ++i)
    {
        if (snap)
            knob[i].setCurrentAndTargetValue (param[i]->load());
        else
            knob[i].setTargetValue (param[i]->load());
    }
}

void DjddXoneEqProcessor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    loKillG = djdd_xone_eq::TptSvf::gFor (bandHz[0], sr);
    hiKillG = djdd_xone_eq::TptSvf::gFor (bandHz[3], sr);
    for (auto& ch : channels)
        ch.reset();
    for (auto& k : knob)
        k.reset (sr, 0.03);
    updateTargets (true);
}

void DjddXoneEqProcessor::processAudio (juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& /*midi*/)
{
    juce::ScopedNoDenormals noDenormals;
    updateTargets (false);

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    constexpr float shelfQ = 0.70710678f;
    constexpr float killK = 1.41421356f; // Q = 1/sqrt(2), 12 dB/oct

    for (int n = 0; n < numSamples; ++n)
    {
        float pct[numBands], gainDb[numBands];
        for (int i = 0; i < numBands; ++i)
        {
            pct[i] = knob[i].getNextValue();
            gainDb[i] = gainDbForKnob (pct[i]);
        }
        const float loMorph = killMorphForKnob (pct[0]);
        const float hiMorph = killMorphForKnob (pct[3]);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& state = channels[(size_t) ch];
            const float in = buffer.getReadPointer (ch)[n];

            // LO shelf, morphing to the kill high-pass. The HP
            // runs every sample so its state is settled when the
            // morph reaches it.
            state.eq[0].setShelf (bandHz[0], gainDb[0], shelfQ, true, sr);
            const float loShelf = state.eq[0].process (in);
            const float loHp = state.loKillHp.process (in, loKillG, killK).hp;
            float x = (1.0f - loMorph) * loShelf + loMorph * loHp;

            // Mid bells, narrow boost / wide cut.
            state.eq[1].setBell (bandHz[1], gainDb[1], midQForGainDb (gainDb[1]), sr);
            x = state.eq[1].process (x);
            state.eq[2].setBell (bandHz[2], gainDb[2], midQForGainDb (gainDb[2]), sr);
            x = state.eq[2].process (x);

            // HI shelf, morphing to the kill low-pass.
            state.eq[3].setShelf (bandHz[3], gainDb[3], shelfQ, false, sr);
            const float hiShelf = state.eq[3].process (x);
            const float hiLp = state.hiKillLp.process (x, hiKillG, killK).lp;
            x = (1.0f - hiMorph) * hiShelf + hiMorph * hiLp;

            buffer.getWritePointer (ch)[n] = djdd_xone_eq::softCeiling (x);
        }
    }
}

juce::AudioProcessorEditor* DjddXoneEqProcessor::createEditor()
{
    return new DjddXoneEqEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddXoneEqProcessor();
}
