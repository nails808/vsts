#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

DjddModel1Processor::DjddModel1Processor()
    : DjddProcessor (BusesProperties()
                         .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     "fJ1AEtmYPTRBeZ60b2OiSQ==",
                     "MODEL 1",
                     "DJDD-DEMO-MODEL1-6T4X")
{
    driveParam = apvts.getRawParameterValue ("drive");
    hpfParam = apvts.getRawParameterValue ("hpf");
    lpfParam = apvts.getRawParameterValue ("lpf");
    freqParam = apvts.getRawParameterValue ("freq");
    gainParam = apvts.getRawParameterValue ("gain");
}

DjddProcessor::ParameterLayout DjddModel1Processor::createParameterLayout()
{
    ParameterLayout layout;
    const juce::NormalisableRange<float> percent (0.0f, 100.0f, 0.01f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "drive", 1 }, "DRIVE", percent, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "hpf", 1 }, "HPF", percent, 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "lpf", 1 }, "LPF", percent, 100.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "freq", 1 }, "FREQ", percent, 50.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "gain", 1 }, "CUT/BOOST",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 0.01f), 0.0f));
    return layout;
}

void DjddModel1Processor::updateTargets (bool snap)
{
    auto set = [snap] (juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>& s,
                       float target)
    {
        if (snap)
            s.setCurrentAndTargetValue (target);
        else
            s.setTargetValue (target);
    };
    set (drivePct, driveParam->load());
    set (hpfPct, hpfParam->load());
    set (lpfPct, lpfParam->load());
    set (freqPct, freqParam->load());
    set (gainPct, gainParam->load());
}

void DjddModel1Processor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    oversampler.prepare (4);
    // Oversampler group delay, measured from its impulse response;
    // the dry path is delayed by the same amount (below), so this
    // is truthful at every DRIVE setting, including DRIVE 0.
    setLatencySamples (15);
    for (auto& ch : channels)
        ch.reset();
    drivePct.reset (sr, 0.03);
    hpfPct.reset (sr, 0.03);
    lpfPct.reset (sr, 0.03);
    freqPct.reset (sr, 0.03);
    gainPct.reset (sr, 0.03);
    updateTargets (true);
}

void DjddModel1Processor::processAudio (juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& /*midi*/)
{
    juce::ScopedNoDenormals noDenormals;
    updateTargets (false);

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    const int numSamples = buffer.getNumSamples();
    constexpr float contourK = 2.0f; // Q = 0.5, colourless, no peak

    for (int n = 0; n < numSamples; ++n)
    {
        // --- Drive: clip-threshold model, like the hardware ---
        // The MODEL 1 DRIVE knob does not add preamp gain; it
        // lowers the level at which the channel preamp clips
        // (fully CCW > +20 dBu stays clean, fully CW clipping
        // starts around -4 dBu -- manual), with make-up gain
        // linked in only at extreme settings. So small-signal
        // gain stays unity at every setting and only peaks above
        // the falling threshold saturate (soft knee, tanh),
        // instead of the whole signal getting louder and fuzzier
        // as a gain-into-tanh stage would. Threshold maps from
        // 3.0 (above 0 dBFS: clean) to 0.28 at full travel,
        // assuming hot DJ peaks near 0 dBFS; make-up reaches
        // +4.5 dB over the last 40 % of travel.
        const float d = juce::jlimit (0.0f, 1.0f, drivePct.getNextValue() * 0.01f);
        const float clipThreshold = 3.0f * std::pow (0.28f / 3.0f,
                                                     std::pow (d, 1.2f));
        const float makeupT = juce::jlimit (0.0f, 1.0f, (d - 0.6f) / 0.4f);
        const float driveMakeup = juce::Decibels::decibelsToGain (
            4.5f * makeupT * makeupT);
        // Blend the saturated path in so DRIVE 0 is truly clean.
        const float satMix = juce::jmin (1.0f, d * 8.0f);

        // --- Sculpt bell coefficients (RBJ peaking, wide Q) ---
        const float sculptHz = 60.0f * std::pow (7700.0f / 60.0f,
                                                 freqPct.getNextValue() * 0.01f);
        const float gainKnob = gainPct.getNextValue();
        const float gainDb = gainKnob >= 0.0f ? gainKnob * 0.08f   // +8 dB
                                              : gainKnob * 0.2f;   // -20 dB
        const float q = gainDb >= 0.0f ? 0.65f : 0.55f; // wide Q, wider on cut
        const float a = std::pow (10.0f, gainDb / 40.0f);
        const float w = juce::MathConstants<float>::twoPi
                        * juce::jlimit (10.0f, (float) (sr * 0.49), sculptHz)
                        / (float) sr;
        const float alpha = std::sin (w) / (2.0f * q);
        const float cosW = std::cos (w);
        const float a0 = 1.0f + alpha / a;
        const float b0 = (1.0f + alpha * a) / a0;
        const float b1 = (-2.0f * cosW) / a0;
        const float b2 = (1.0f - alpha * a) / a0;
        const float a1 = (-2.0f * cosW) / a0;
        const float a2 = (1.0f - alpha / a) / a0;

        // --- Contour filter cutoffs (log, M4L ranges) ---
        // Closed ends 1.5 kHz / 200 Hz as in the M4L
        // (PLAYdifferently do not publish the channel contour
        // ranges). The open ends (12 Hz / 22 kHz) are NOT flat on
        // their own: at Q = 0.5 the shoulder is so gradual that
        // the open LPF alone is -1.6 dB at 10 kHz and -3.7 dB at
        // 16 kHz, and the open HPF -2.7 dB at 20 Hz, where the
        // hardware is flat with the contours open. So each
        // contour blends to dry over the last 10 % of travel
        // towards open: fully open is exactly flat, and the
        // blend region is the knob's gentle entry into the band.
        const float hpPct = hpfPct.getNextValue();
        const float lpPct = lpfPct.getNextValue();
        const float hpHz = 12.0f * std::pow (125.0f, hpPct * 0.01f);
        const float lpHz = 200.0f * std::pow (110.0f, lpPct * 0.01f);
        auto smoothstep01 = [] (float t)
        {
            t = juce::jlimit (0.0f, 1.0f, t);
            return t * t * (3.0f - 2.0f * t);
        };
        const float hpBlend = smoothstep01 (hpPct / 10.0f);
        const float lpBlend = smoothstep01 ((100.0f - lpPct) / 10.0f);
        const float gHp = std::tan (juce::MathConstants<float>::pi
                                    * juce::jlimit (5.0f, (float) (sr * 0.49), hpHz)
                                    / (float) sr);
        const float gLp = std::tan (juce::MathConstants<float>::pi
                                    * juce::jlimit (5.0f, (float) (sr * 0.49), lpHz)
                                    / (float) sr);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& state = channels[(size_t) ch];
            const float in = buffer.getReadPointer (ch)[n];

            // 1. Drive, 4x oversampled tanh. The blend is against
            // a dry copy delayed by the oversampler's 15-sample
            // group delay, not against the oversampled clean
            // signal: DRIVE 0 is therefore exactly dry (no
            // resampler HF roll-off -- the kernel is -0.9 dB at
            // 16 kHz / -3.8 dB at 18 kHz at 44.1 kHz) and turning
            // DRIVE up crossfades without a latency jump. The
            // oversampler runs every sample so its state is
            // settled when the blend reaches it.
            const float dryDelayed = state.dryDelay[(size_t) state.dryPos];
            state.dryDelay[(size_t) state.dryPos] = in;
            state.dryPos = (state.dryPos + 1) % 15;
            const float saturated = oversampler.process (ch, in, [&] (float s)
            {
                return driveMakeup * clipThreshold
                       * std::tanh (s / clipThreshold);
            });
            float x = (1.0f - satMix) * dryDelayed + satMix * saturated;

            // 2. Sculpt bell.
            const float bell = b0 * x + state.s1;
            state.s1 = b1 * x - a1 * bell + state.s2;
            state.s2 = b2 * x - a2 * bell;
            x = bell;

            // 3. Contour HPF then LPF, each blended to dry at its
            // open end (see hpBlend/lpBlend above). Both filters
            // run every sample so their state is settled.
            const float hpOut = state.contourHp.process (x, gHp, contourK).hp;
            x = (1.0f - hpBlend) * x + hpBlend * hpOut;
            const float lpOut = state.contourLp.process (x, gLp, contourK).lp;
            x = (1.0f - lpBlend) * x + lpBlend * lpOut;

            buffer.getWritePointer (ch)[n] = djdd_model1::softCeiling (x);
        }
    }
}

juce::AudioProcessorEditor* DjddModel1Processor::createEditor()
{
    return new DjddModel1Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddModel1Processor();
}
