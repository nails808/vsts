#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{

std::unique_ptr<juce::AudioParameterFloat> percentParam (const char* id,
                                                         const char* name,
                                                         float defaultValue)
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name,
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        defaultValue,
        juce::AudioParameterFloatAttributes().withLabel ("%"));
}

// (head1, head2, head3, reverb) per mode, RE-201 style — as the M4L.
constexpr int kModeHeads[DjddRe2Processor::numModes][4] = {
    { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 1, 1, 0 },
    { 1, 0, 0, 1 }, { 0, 1, 0, 1 }, { 0, 0, 1, 1 }, { 1, 1, 0, 1 },
    { 0, 1, 1, 1 }, { 1, 0, 1, 1 }, { 1, 1, 1, 1 },
};
// Transparent below 0.8, asymptotes to 1.0: INTENSITY at max
// oscillates (manual) without digital runaway.
float softLimit (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 0.8f)
        return x;
    return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
}

// QoL output safety ceiling only: transparent at/below unity, so
// the direct sound (effect off, or ECHO/REVERB at zero) passes
// bit-transparent; asymptotes to 1.5.
float softCeiling (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 1.0f)
        return x;
    return std::copysign (1.0f + 0.5f * std::tanh ((a - 1.0f) / 0.5f), x);
}
} // namespace

DjddRe2Processor::ParameterLayout DjddRe2Processor::createLayout()
{
    ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 }, "Mode",
        juce::StringArray { "1 H1", "2 H2", "3 H3", "4 H2+H3",
                            "5 H1+RV", "6 H2+RV", "7 H3+RV", "8 H1+H2+RV",
                            "9 H2+H3+RV", "10 H1+H3+RV", "11 H1+H2+H3+RV" },
        7)); // default: 8 H1+H2+RV
    layout.add (percentParam ("echo",      "Echo",      40.0f));
    layout.add (percentParam ("reverb",    "Reverb",    25.0f));
    layout.add (percentParam ("intensity", "Intensity", 40.0f));
    layout.add (percentParam ("tone",      "Tone",      50.0f));
    layout.add (percentParam ("rate",      "Rate",      50.0f));
    layout.add (percentParam ("wow",       "Wow",       25.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "on", 1 }, "On", true));
    return layout;
}

DjddRe2Processor::DjddRe2Processor()
    : DjddProcessor (DjddProcessor::stereoBuses(), createLayout(),
                     "eXcLOqXRW-kQONVjz7j35A==", "RE-2", "DJDD-DEMO-RE2-3X8R")
{
}

void DjddRe2Processor::clearState() noexcept
{
    for (auto& ch : channels)
    {
        ch.tape.clear();
        ch.toneLp.reset();
        ch.loopHp.reset();
        ch.sat.reset();
        for (auto& lp : ch.headLp) lp.reset();
        for (auto& ap : ch.spring) ap.clear();
        ch.springLp.reset();
        ch.springFb = 0.0f;
    }
}

void DjddRe2Processor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    // Short, dense dispersive lengths: a spring tank, not a hall.
    const double springMs[2][4] = { { 7.9, 11.3, 15.7, 21.1 },
                                    { 8.7, 12.7, 17.3, 23.9 } };
    for (int c = 0; c < 2; ++c)
    {
        auto& ch = channels[(size_t) c];
        ch.tape.prepare ((int) (sampleRate * 2.0) + 16); // head 3 max 1.8 s
        ch.loopHp.setLowpass (90.0, sampleRate);
        // Later heads are darker (more tape path past the record
        // head); exact frequencies are re-set per block with speed.
        const double headHz[3] = { 9000.0, 7000.0, 5500.0 };
        for (int h = 0; h < 3; ++h)
            ch.headLp[(size_t) h].set (headHz[h], 0.707, sampleRate);
        for (int i = 0; i < 4; ++i)
            ch.spring[(size_t) i].prepare (sampleRate, springMs[c][i], 0.62f);
        ch.springLp.setLowpass (3800.0, sampleRate);
    }
    echoGain.reset (sampleRate, 0.02);
    reverbGain.reset (sampleRate, 0.02);
    feedbackGain.reset (sampleRate, 0.02);
    inputGate.reset (sampleRate, 0.005);
    for (auto& g : headGain) g.reset (sampleRate, 0.03);
    springGate.reset (sampleRate, 0.03);
    baseMs.reset (sampleRate, 0.35); // motor inertia glide
    // Initialise from the actual parameters (restored state/preset),
    // not the defaults, so prepare doesn't glide levels/rate from
    // the wrong knob positions. Mappings match processAudio.
    const float echo0      = apvts.getRawParameterValue ("echo")->load() * 0.01f;
    const float reverb0    = apvts.getRawParameterValue ("reverb")->load() * 0.01f;
    const float intensity0 = apvts.getRawParameterValue ("intensity")->load() * 0.01f;
    const float rate0      = apvts.getRawParameterValue ("rate")->load() * 0.01f;
    const bool on0         = apvts.getRawParameterValue ("on")->load() > 0.5f;
    echoGain.setCurrentAndTargetValue (1.35f * std::pow (echo0, 1.35f));
    reverbGain.setCurrentAndTargetValue (std::pow (reverb0, 1.5f));
    feedbackGain.setCurrentAndTargetValue (1.02f * std::pow (intensity0, 1.25f));
    inputGate.setCurrentAndTargetValue (on0 ? 1.0f : 0.0f);
    baseMs.setCurrentAndTargetValue (
        600.0f * std::pow (20.0f / 600.0f, std::pow (rate0, 1.25f)));
    const int mode = juce::jlimit (0, numModes - 1,
        (int) apvts.getRawParameterValue ("mode")->load());
    for (int h = 0; h < 3; ++h)
        headGain[h].setCurrentAndTargetValue ((float) kModeHeads[mode][h]);
    springGate.setCurrentAndTargetValue ((float) kModeHeads[mode][3]);
    wowPhase = flutterPhase = driftPhase = 0.0;
    clearState();
}

void DjddRe2Processor::processAudio (juce::AudioBuffer<float>& buffer,
                                     juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numChannels == 0 || currentSampleRate <= 0.0)
        return;

    const int mode = juce::jlimit (0, numModes - 1,
        (int) apvts.getRawParameterValue ("mode")->load());
    const float echo      = apvts.getRawParameterValue ("echo")->load() * 0.01f;
    const float reverb    = apvts.getRawParameterValue ("reverb")->load() * 0.01f;
    const float intensity = apvts.getRawParameterValue ("intensity")->load() * 0.01f;
    const float tone      = apvts.getRawParameterValue ("tone")->load() * 0.01f;
    const float rate      = apvts.getRawParameterValue ("rate")->load() * 0.01f;
    const float wow       = apvts.getRawParameterValue ("wow")->load() * 0.01f;
    const bool on         = apvts.getRawParameterValue ("on")->load() > 0.5f;

    echoGain.setTargetValue (1.35f * std::pow (echo, 1.35f));
    reverbGain.setTargetValue (std::pow (reverb, 1.5f));
    // INTENSITY full clockwise oscillates (manual): cap just over
    // unity, tape saturation + soft limiter bound the build-up.
    feedbackGain.setTargetValue (1.02f * std::pow (intensity, 1.25f));
    inputGate.setTargetValue (on ? 1.0f : 0.0f);
    // REPEAT RATE: head 1 spans 600 ms (CCW) to 20 ms (CW), log
    // taper with a little extra travel at the slow end; heads 2/3
    // are exactly 2x/3x (manual), so head 3 reaches 1.8 s. Boss
    // publishes no knob ms: Normal mode is the narrower RE-201
    // range, Long doubles it and tap reaches 1 s/2 s on head 1 —
    // this knob covers that expanded territory in one sweep.
    const float targetBaseMs = 600.0f
        * std::pow (20.0f / 600.0f, std::pow (rate, 1.25f));
    baseMs.setTargetValue (targetBaseMs);
    for (int h = 0; h < 3; ++h)
        headGain[h].setTargetValue ((float) kModeHeads[mode][h]);
    springGate.setTargetValue ((float) kModeHeads[mode][3]);

    const double sr = currentSampleRate;
    // TONE is a tilt (manual): CW emphasises highs and cuts lows,
    // CCW the reverse. Noon is near-neutral for a tape echo
    // (~5.5 kHz repeat lowpass, lows intact).
    const double toneHz = tone < 0.5f
        ? 900.0 * std::pow (6.1, (double) tone * 2.0)
        : 5500.0 * std::pow (2.4, ((double) tone - 0.5) * 2.0);
    const double toneHpHz = 60.0 + 340.0 * (double) tone * (double) tone;
    // Tone also changes with tape speed (manual): slower = darker.
    const double speedScale = juce::jlimit (0.45, 1.35,
        std::pow (150.0 / (double) targetBaseMs, 0.35));
    const double headHz[3] = { 9000.0, 7000.0, 5500.0 };
    for (auto& ch : channels)
    {
        ch.toneLp.set (toneHz, 0.707, sr);
        ch.loopHp.setLowpass (toneHpHz, sr);
        for (int h = 0; h < 3; ++h)
            ch.headLp[(size_t) h].set (headHz[h] * speedScale, 0.707, sr);
    }

    float* data[2] = { buffer.getWritePointer (0),
                       numChannels > 1 ? buffer.getWritePointer (1)
                                       : buffer.getWritePointer (0) };

    for (int n = 0; n < numSamples; ++n)
    {
        const float base = baseMs.getNextValue();
        const float echoLvl = echoGain.getNextValue();
        const float reverbLvl = reverbGain.getNextValue();
        const float fb = feedbackGain.getNextValue();
        const float inGate = inputGate.getNextValue();
        const float hg[3] = { headGain[0].getNextValue(),
                              headGain[1].getNextValue(),
                              headGain[2].getNextValue() };
        const float rvGate = springGate.getNextValue();

        // Wow & flutter: one motor, same phase both channels
        wowPhase += 0.6 / sr;     if (wowPhase >= 1.0)     wowPhase -= 1.0;
        flutterPhase += 5.3 / sr; if (flutterPhase >= 1.0) flutterPhase -= 1.0;
        driftPhase += 0.17 / sr;  if (driftPhase >= 1.0)   driftPhase -= 1.0;
        // Friction/slippage waver: slow drift + wow + flutter.
        // Tapered depth: default 25% is ~0.5% peak, max ~3% seasick.
        const float wowMod = 1.0f + std::pow (wow, 1.3f) * 0.03f
            * (0.55f * std::sin (juce::MathConstants<float>::twoPi * (float) wowPhase)
             + 0.25f * std::sin (juce::MathConstants<float>::twoPi
                                 * (float) flutterPhase)
             + 0.20f * std::sin (juce::MathConstants<float>::twoPi
                                 * (float) driftPhase));

        for (int c = 0; c < numChannels; ++c)
        {
            auto& ch = channels[(size_t) c];
            const float dry = data[c][n];
            const float input = dry * inGate;

            // Each head: own darkness, later heads a touch quieter.
            static constexpr float headTrim[3] = { 1.0f, 0.92f, 0.85f };
            float echoSum = 0.0f;
            for (int h = 0; h < 3; ++h)
            {
                // Filters run even for muted heads so their state
                // never goes stale and clicks on mode change.
                const float headMs = base * (float) (h + 1) * wowMod;
                const float headSig = ch.headLp[(size_t) h].process (
                    ch.tape.read (headMs * 0.001f * (float) sr));
                echoSum += hg[h] * headTrim[h] * headSig;
            }
            // TONE shapes the echo itself (first repeat included),
            // then the same signal regenerates through saturation.
            echoSum = ch.toneLp.process (echoSum);
            float fbSig = ch.loopHp.highpass (echoSum);
            fbSig = softLimit (ch.sat.process (fbSig, 1.4f, 0.85f) * fb);
            ch.tape.write (input + fbSig);

            // Spring reverb fed by dry + echo, gated by +RV modes
            float springOut = 0.0f;
            if (rvGate > 0.0001f || std::abs (ch.springFb) > 1.0e-6f)
            {
                float sig = input * 0.7f + echoSum * 0.5f + ch.springFb * 0.38f;
                for (auto& ap : ch.spring)
                    sig = ap.process (sig);
                sig = ch.springLp.lowpass (sig);
                ch.springFb = sig;
                springOut = sig * rvGate * reverbLvl;
            }

            float out = dry + echoSum * echoLvl + springOut;
            out = softCeiling (out); // QoL ceiling, dry-transparent
            data[c][n] = out;
        }
    }

    if (numChannels == 1 && buffer.getNumChannels() > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
}

juce::AudioProcessorEditor* DjddRe2Processor::createEditor()
{
    return new DjddRe2Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddRe2Processor();
}
