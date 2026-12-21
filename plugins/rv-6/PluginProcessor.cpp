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

// Mode character, ported from the M4L voicings (size base/span and
// predelay taken directly; decay/damping re-expressed for the FDN).
struct ModePreset
{
    float sizeBase, sizeSpan;   // M4L comb-size scaling
    float rt60Min, rt60Max;     // seconds across the TIME knob
    double dampHz;              // in-loop damping lowpass
    float predelayMs;
    float diffusionGain;
};

// Boss publishes no decay seconds for the RV-6, so RT60 spans are
// voicing targets: Room/Spring stay short and warm, Plate bright and
// dense, Hall/Modulate/Dynamic large, Shimmer longest. TIME also
// nudges size/predelay (Boss: many internal parameters move together
// as TIME/TONE turn), but decay is its main job.
constexpr ModePreset kPresets[DjddRv6Processor::numModes] = {
    // +Delay    Shimmer   Dynamic   Room
    { 0.8f, 1.6f, 0.9f, 5.5f, 6000.0, 10.0f, 0.55f },
    { 1.0f, 2.2f, 1.2f, 9.0f, 6000.0, 20.0f, 0.55f },
    { 1.1f, 2.4f, 1.0f, 8.0f, 6500.0, 15.0f, 0.55f },
    { 0.35f, 0.7f, 0.35f, 2.4f, 5000.0, 5.0f, 0.45f },
    // Hall      Plate     Spring    Modulate
    { 1.1f, 2.4f, 1.0f, 8.0f, 7000.0, 20.0f, 0.55f },
    { 0.7f, 1.5f, 0.8f, 6.0f, 10000.0, 0.0f, 0.65f },
    { 0.4f, 0.8f, 0.6f, 3.0f, 3000.0, 0.0f, 0.35f },
    { 1.1f, 2.4f, 1.0f, 8.0f, 6500.0, 20.0f, 0.55f },
};

// Transparent below 0.8, asymptotes to 1.0 (loop safety limiter).
float softLimit (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 0.8f)
        return x;
    return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
}

// QoL output safety ceiling only: transparent at/below unity, so
// the direct sound (effect off, or E.LEVEL at zero) passes
// bit-transparent; asymptotes to 1.5.
float softCeiling (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 1.0f)
        return x;
    return std::copysign (1.0f + 0.5f * std::tanh ((a - 1.0f) / 0.5f), x);
}
} // namespace

DjddRv6Processor::ParameterLayout DjddRv6Processor::createLayout()
{
    ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 }, "Mode",
        juce::StringArray { "+Delay", "Shimmer", "Dynamic", "Room",
                            "Hall", "Plate", "Spring", "Modulate" },
        modeHall));
    layout.add (percentParam ("elevel", "E.Level", 35.0f));
    layout.add (percentParam ("tone",   "Tone",    50.0f));
    layout.add (percentParam ("time",   "Time",    50.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "on", 1 }, "On", true));
    return layout;
}

DjddRv6Processor::DjddRv6Processor()
    : DjddProcessor (DjddProcessor::stereoBuses(), createLayout(),
                     "hjeQROMAmaQ4A9jB3hOK_Q==", "RV-6", "DJDD-DEMO-RV6-7M5T")
{
}

void DjddRv6Processor::clearState() noexcept
{
    fdn.clear();
    for (auto& ch : channels)
    {
        ch.predelay.clear();
        for (auto& ap : ch.diffusion) ap.clear();
        ch.echo.clear();
        ch.pitch.clear();
        ch.shimmerLp.reset();
        for (auto& ap : ch.springChain) ap.clear();
        ch.springBp.reset();
        ch.toneLp.reset();
        ch.toneLow.reset();
        ch.env = 0.0f;
        ch.springFb = 0.0f;
    }
}

void DjddRv6Processor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    fdn.prepare (sampleRate);
    const double diffusionMs[2][4] = { { 5.0, 3.1, 1.7, 0.9 },
                                       { 4.3, 2.7, 1.3, 0.7 } };
    const double springMs[2][4] = { { 3.1, 4.7, 6.3, 8.9 },
                                    { 3.7, 5.3, 7.1, 9.7 } };
    for (int c = 0; c < 2; ++c)
    {
        auto& ch = channels[(size_t) c];
        ch.predelay.prepare ((int) (sampleRate * 0.06) + 16);
        ch.echo.prepare ((int) (sampleRate * 0.65) + 16); // +Delay max ~576 ms
        ch.pitch.prepare (sampleRate);
        ch.shimmerLp.setLowpass (7000.0, sampleRate);
        ch.toneLow.setLowpass (250.0, sampleRate);
        for (int i = 0; i < 4; ++i)
        {
            ch.diffusion[(size_t) i].prepare (sampleRate, diffusionMs[c][i], 0.55f);
            ch.springChain[(size_t) i].prepare (sampleRate, springMs[c][i], 0.7f);
        }
        ch.springBp.setBandpass (780.0, 1.3, sampleRate); // boing resonance
    }
    wetGain.reset (sampleRate, 0.02);
    inputGate.reset (sampleRate, 0.005);
    sizeSmooth.reset (sampleRate, 0.08);
    rt60Smooth.reset (sampleRate, 0.08);
    // Initialise from the actual parameters (restored state/preset),
    // not the defaults. Mappings match processAudio.
    currentMode = pendingMode = juce::jlimit (0, (int) numModes - 1,
        (int) apvts.getRawParameterValue ("mode")->load());
    const float elevel0 = apvts.getRawParameterValue ("elevel")->load() * 0.01f;
    const float time0   = apvts.getRawParameterValue ("time")->load() * 0.01f;
    const bool on0      = apvts.getRawParameterValue ("on")->load() > 0.5f;
    const auto& preset0 = kPresets[currentMode];
    wetGain.setCurrentAndTargetValue (1.5f * std::pow (elevel0, 1.2f));
    inputGate.setCurrentAndTargetValue (on0 ? 1.0f : 0.0f);
    sizeSmooth.setCurrentAndTargetValue (
        (preset0.sizeBase + preset0.sizeSpan * (0.25f + 0.5f * time0)) * 0.55f);
    rt60Smooth.setCurrentAndTargetValue (preset0.rt60Min
        * std::pow (preset0.rt60Max / preset0.rt60Min, time0));
    modeFade = 1.0f;
    modeFadingOut = false;
    lfoPhase = 0.0;
    clearState();
}

void DjddRv6Processor::processAudio (juce::AudioBuffer<float>& buffer,
                                     juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numChannels == 0 || currentSampleRate <= 0.0)
        return;

    const int modeParam = juce::jlimit (0, (int) numModes - 1,
        (int) apvts.getRawParameterValue ("mode")->load());
    const float elevel = apvts.getRawParameterValue ("elevel")->load() * 0.01f;
    const float tone   = apvts.getRawParameterValue ("tone")->load() * 0.01f;
    const float time   = apvts.getRawParameterValue ("time")->load() * 0.01f;
    const bool on      = apvts.getRawParameterValue ("on")->load() > 0.5f;

    if (modeParam != currentMode && ! modeFadingOut)
    {
        pendingMode = modeParam;
        modeFadingOut = true;
    }

    const auto& preset = kPresets[currentMode];
    // TIME is mainly decay; size moves only part-way with it so the
    // tank doesn't pitch-sweep or go sparse at the extremes. (0.55:
    // FDN lines are longer than the M4L combs this was ported from.)
    sizeSmooth.setTargetValue (
        (preset.sizeBase + preset.sizeSpan * (0.25f + 0.5f * time)) * 0.55f);
    rt60Smooth.setTargetValue (preset.rt60Min
        * std::pow (preset.rt60Max / preset.rt60Min, time));
    // E.Level taper: present by noon, well above the dry at max
    // (100%-wet is a jack trick on the pedal, not the knob's job).
    wetGain.setTargetValue (1.5f * std::pow (elevel, 1.2f));
    inputGate.setTargetValue (on ? 1.0f : 0.0f);

    const double sr = currentSampleRate;
    fdn.setDamping (preset.dampHz * (1.0 - 0.35 * (double) time));
    // TONE: noon must be near-neutral, not a 6 kHz blanket. Below
    // noon the wet lowpass sweeps 1.2k -> 12k; above noon it opens
    // to 20k while the low shelf (below) thins the bottom — a tilt,
    // like the pedal's tone colour control.
    const double toneHz = tone < 0.5f
        ? 1200.0 * std::pow (10.0, (double) tone * 2.0)
        : 12000.0 * std::pow (1.67, ((double) tone - 0.5) * 2.0);
    const float toneLowGain = (0.5f - tone) * 0.9f; // CCW warm, CW lean
    for (auto& ch : channels)
    {
        ch.toneLp.setLowpass (toneHz, 0.707, sr);
        for (auto& ap : ch.diffusion)
            ap.gain = preset.diffusionGain;
    }

    const float fadeStep = (float) (1.0 / (0.004 * sr));
    const float envAttack  = (float) std::exp (-1.0 / (0.002 * sr));
    const float envRelease = (float) std::exp (-1.0 / (0.280 * sr));
    const float predelaySamples = juce::jmax (1.0f,
        preset.predelayMs * (0.6f + 0.8f * time) * 0.001f * (float) sr);
    // +DELAY: Boss says TIME/TONE move delay and reverb character
    // together; echo time follows TIME (~180-576 ms) and echo
    // feedback follows TONE, on top of TONE's tilt job.
    const float echoSamples = 0.180f * std::pow (3.2f, time) * (float) sr;
    const float echoFb = 0.12f + 0.5f * tone;

    float* data[2] = { buffer.getWritePointer (0),
                       numChannels > 1 ? buffer.getWritePointer (1)
                                       : buffer.getWritePointer (0) };
    float shimmerFeed[2] = { 0.0f, 0.0f }; // previous wet, pitch-shifted

    for (int n = 0; n < numSamples; ++n)
    {
        if (modeFadingOut)
        {
            modeFade -= fadeStep;
            if (modeFade <= 0.0f)
            {
                modeFade = 0.0f;
                currentMode = pendingMode;
                modeFadingOut = false;
                clearState();
            }
        }
        else if (modeFade < 1.0f)
        {
            modeFade = juce::jmin (1.0f, modeFade + fadeStep);
        }

        const float wet = wetGain.getNextValue() * modeFade;
        const float inGate = inputGate.getNextValue();
        const float size = sizeSmooth.getNextValue();
        const float rt60 = rt60Smooth.getNextValue();

        lfoPhase += (currentMode == modeModulate ? 0.55 : 0.3) / sr;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        const float modDepthMs = currentMode == modeModulate ? 0.6f
                               : currentMode == modeSpring   ? 0.0f
                                                             : 0.06f;

        float dry[2], tankIn[2], directWet[2] = { 0.0f, 0.0f };
        for (int c = 0; c < 2; ++c)
        {
            auto& ch = channels[(size_t) c];
            dry[c] = data[c][n];
            float src = dry[c] * inGate;

            if (currentMode == modePlusDelay)
            {
                const float echoOut = ch.echo.read (echoSamples);
                ch.echo.write (src + softLimit (echoOut * echoFb));
                src += echoOut * 0.7f;
                directWet[c] = echoOut * 0.35f;
            }

            ch.predelay.write (src);
            float diffused = ch.predelay.read (predelaySamples);
            for (auto& ap : ch.diffusion)
                diffused = ap.process (diffused);
            tankIn[c] = diffused;

            if (currentMode == modeShimmer)
                tankIn[c] += shimmerFeed[c];
        }

        float wetL = 0.0f, wetR = 0.0f;
        fdn.process (tankIn[0], tankIn[1], wetL, wetR,
                     size, rt60, modDepthMs, lfoPhase);
        float wetSig[2] = { wetL, wetR };

        for (int c = 0; c < 2; ++c)
        {
            auto& ch = channels[(size_t) c];
            float w = wetSig[c] + directWet[c];

            if (currentMode == modeShimmer)
            {
                // +12 regeneration back into the tank (next sample)
                shimmerFeed[c] = ch.shimmerLp.lowpass (ch.pitch.process (w)) * 0.42f;
                w += shimmerFeed[c] * 0.5f;
            }
            if (currentMode == modeSpring)
            {
                float sprung = w + ch.springFb * 0.42f;
                for (auto& ap : ch.springChain)
                    sprung = ap.process (sprung);
                ch.springFb = sprung;
                w = sprung * 0.45f + ch.springBp.process (sprung) * 1.0f;
            }
            if (currentMode == modeDynamic)
            {
                // Envelope follows the gated input: switched off,
                // the tail blooms instead of ducking under dry
                // playing that no longer feeds the tank.
                const float absIn = std::abs (dry[c] * inGate);
                const float coeff = absIn > ch.env ? envAttack : envRelease;
                ch.env = absIn + coeff * (ch.env - absIn);
                const float duck = juce::jlimit (0.15f, 1.0f, 1.12f - 3.0f * ch.env);
                w *= duck;
            }

            w = ch.toneLp.process (w);
            w += toneLowGain * ch.toneLow.lowpass (w); // tilt shelf
            float out = dry[c] + w * wet;
            out = softCeiling (out); // QoL ceiling, dry-transparent
            data[c][n] = out;
        }
    }

    if (numChannels == 1 && buffer.getNumChannels() > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
}

juce::AudioProcessorEditor* DjddRv6Processor::createEditor()
{
    return new DjddRv6Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddRv6Processor();
}
