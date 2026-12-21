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

// Per-mode TIME range (ms, exactly the DD-8 manual's Normal ranges),
// feedback cap, loop low/highpass voicing. Feedback caps reach ~unity
// because the manual warns oscillation may occur at high FEEDBACK;
// a soft limiter in the loop (below) keeps that musical, not runaway.
// GLT is the exception: FEEDBACK there is effect *depth* (manual), so
// its regeneration is fixed and the knob drives the gate depth instead.
struct ModeVoicing
{
    float timeLoMs, timeHiMs;
    float fbCap;
    double loopLpHz;
    double loopHpHz;
    float satDrive;     // 0 = no saturation in loop
};

constexpr ModeVoicing kVoicings[DjddDd8Processor::numModes] = {
    // Standard: clear repeats, near-open loop
    { 20, 800, 1.00f, 18000.0, 35.0, 0.0f },
    // Analog: BBD-dark, companding-ish saturation (mild, per manual)
    { 20, 800, 1.05f,  3200.0, 110.0, 1.5f },
    // Tape: brighter than Analog, wow/flutter added in process
    { 20, 800, 1.05f,  4200.0, 90.0, 1.3f },
    // Warm: between Standard and Analog — gentle softening only
    { 20, 800, 1.00f,  7500.0, 60.0, 0.0f },
    // Reverse
    { 300, 5000, 0.92f, 14000.0, 50.0, 0.0f },
    // +RV
    { 20, 800, 1.00f,  7000.0, 70.0, 0.0f },
    // Shim: pitch-shifted sound *added* to the repeat (manual wording)
    { 200, 800, 0.95f, 9000.0, 80.0, 0.0f },
    // Mod: clear repeats with modulation
    { 20, 800, 1.00f, 14000.0, 45.0, 0.0f },
    // Warp: no feedback floor — swell comes from the envelope below
    { 20, 800, 1.02f, 7000.0, 70.0, 1.4f },
    // GLT: fbCap unused as a knob mapping (fixed regen, see process)
    { 10, 400, 0.62f, 12000.0, 60.0, 0.0f },
};

// Transparent below 0.8, asymptotes to 1.0: lets FEEDBACK reach
// self-oscillation (as on the pedal) without digital runaway.
float softLimit (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 0.8f)
        return x;
    return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
}

// QoL output safety ceiling only: transparent at/below unity, so
// the direct sound (pedal off, or E.LEVEL at zero) passes
// bit-transparent like the hardware dry path; asymptotes to 1.5.
float softCeiling (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 1.0f)
        return x;
    return std::copysign (1.0f + 0.5f * std::tanh ((a - 1.0f) / 0.5f), x);
}
} // namespace

DjddDd8Processor::ParameterLayout DjddDd8Processor::createLayout()
{
    ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 }, "Mode",
        juce::StringArray { "Standard", "Analog", "Tape", "Warm", "Reverse",
                            "+RV", "Shim", "Mod", "Warp", "GLT" },
        modeStandard));
    layout.add (percentParam ("elevel",   "E.Level",  35.0f));
    layout.add (percentParam ("feedback", "Feedback", 40.0f));
    layout.add (percentParam ("time",     "Time",     50.0f));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "on", 1 }, "On", true));
    return layout;
}

DjddDd8Processor::DjddDd8Processor()
    : DjddProcessor (DjddProcessor::stereoBuses(), createLayout(),
                     "iU35wNjV5pZDtY-3r9f82A==", "DD-8", "DJDD-DEMO-DD8-9P2K")
{
}

void DjddDd8Processor::clearState() noexcept
{
    for (auto& ch : channels)
    {
        ch.delay.clear();
        ch.loopLp.reset();
        ch.loopHp.reset();
        ch.sat.reset();
        ch.pitch.clear();
        ch.tail.clear();
        ch.reverse.reset (juce::jmax (256, (int) (delayMs.getCurrentValue()
                                                  * 0.001 * currentSampleRate)));
        ch.env = ch.swell = 0.0f;
        ch.gateGain = 1.0f;
    }
}

void DjddDd8Processor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    const int maxDelay = (int) (sampleRate * 5.2) + 16;
    for (auto& ch : channels)
    {
        ch.delay.prepare (maxDelay);
        ch.loopHp.setLowpass (90.0, sampleRate); // loop rumble guard
        ch.pitch.prepare (sampleRate);
        ch.tail.prepare (sampleRate);
        ch.reverse.prepare (sampleRate);
    }
    wetGain.reset (sampleRate, 0.02);
    feedbackGain.reset (sampleRate, 0.02);
    inputGate.reset (sampleRate, 0.005);
    delayMs.reset (sampleRate, 0.06);
    // Initialise from the actual parameters (restored state/preset),
    // not the defaults, so prepare doesn't glide levels/time from
    // the wrong knob positions. Mappings match processAudio.
    currentMode = pendingMode = juce::jlimit (0, (int) numModes - 1,
        (int) apvts.getRawParameterValue ("mode")->load());
    const float elevel0   = apvts.getRawParameterValue ("elevel")->load() * 0.01f;
    const float feedback0 = apvts.getRawParameterValue ("feedback")->load() * 0.01f;
    const float time0     = apvts.getRawParameterValue ("time")->load() * 0.01f;
    const bool on0        = apvts.getRawParameterValue ("on")->load() > 0.5f;
    const auto& voice0 = kVoicings[currentMode];
    float wet0 = std::pow (elevel0, 1.15f) / std::pow (0.75f, 1.15f);
    if (currentMode == modeReverse)
        wet0 = juce::jmin (wet0, 1.0f);
    wetGain.setCurrentAndTargetValue (wet0);
    feedbackGain.setCurrentAndTargetValue (currentMode == modeGlt
        ? voice0.fbCap
        : voice0.fbCap * std::pow (feedback0, 0.65f));
    inputGate.setCurrentAndTargetValue (on0 ? 1.0f : 0.0f);
    delayMs.setCurrentAndTargetValue (voice0.timeLoMs
        * std::pow (voice0.timeHiMs / voice0.timeLoMs, time0));
    modeFade = 1.0f;
    modeFadingOut = false;
    lfoPhaseWow = lfoPhaseFlutter = lfoPhaseMod = gatePhase = 0.0;
    clearState();
}

void DjddDd8Processor::processAudio (juce::AudioBuffer<float>& buffer,
                                     juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numChannels == 0 || currentSampleRate <= 0.0)
        return;

    const int modeParam = juce::jlimit (0, (int) numModes - 1,
        (int) apvts.getRawParameterValue ("mode")->load());
    const float elevel   = apvts.getRawParameterValue ("elevel")->load() * 0.01f;
    const float feedback = apvts.getRawParameterValue ("feedback")->load() * 0.01f;
    const float timeKnob = apvts.getRawParameterValue ("time")->load() * 0.01f;
    const bool on        = apvts.getRawParameterValue ("on")->load() > 0.5f;

    if (modeParam != currentMode && ! modeFadingOut)
    {
        pendingMode = modeParam;
        modeFadingOut = true; // fade wet out, clear, fade back in
    }

    const auto& voice = kVoicings[currentMode];
    const float targetMs = voice.timeLoMs
        * std::pow (voice.timeHiMs / voice.timeLoMs, timeKnob);
    delayMs.setTargetValue (targetMs);
    // Manual: E.LEVEL at 3 o'clock (~75%) = effect at direct-sound
    // level, so max is above unity. Curve passes through (0.75, 1.0).
    float wetTarget = std::pow (elevel, 1.15f) / std::pow (0.75f, 1.15f);
    if (currentMode == modeReverse)
        wetTarget = juce::jmin (wetTarget, 1.0f); // max = unity, wet only
    wetGain.setTargetValue (wetTarget);
    // Concave taper: a few repeats by 9 o'clock, many by noon,
    // oscillation approaching max (manual). GLT: fixed regen, the
    // knob is gate depth instead (handled per-sample below).
    feedbackGain.setTargetValue (currentMode == modeGlt
        ? voice.fbCap
        : voice.fbCap * std::pow (feedback, 0.65f));
    inputGate.setTargetValue (on ? 1.0f : 0.0f); // off = no new input, tails ring

    for (auto& ch : channels)
    {
        ch.loopLp.set (voice.loopLpHz, 0.707, currentSampleRate);
        ch.loopHp.setLowpass (voice.loopHpHz, currentSampleRate);
    }

    const double sr = currentSampleRate;
    const float fadeStep = (float) (1.0 / (0.004 * sr)); // ~4 ms mode fade
    const float envAttack  = (float) std::exp (-1.0 / (0.003 * sr));
    const float envRelease = (float) std::exp (-1.0 / (0.120 * sr));
    const float swellUp    = (float) std::exp (-1.0 / (0.350 * sr));
    const float swellDown  = (float) std::exp (-1.0 / (1.800 * sr));

    float* data[2] = { buffer.getWritePointer (0),
                       numChannels > 1 ? buffer.getWritePointer (1)
                                       : buffer.getWritePointer (0) };

    for (int n = 0; n < numSamples; ++n)
    {
        // Mode-switch fade state machine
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

        const auto& v = kVoicings[currentMode];
        const float baseMs = delayMs.getNextValue();
        const float wet = wetGain.getNextValue() * modeFade;
        const float fb = feedbackGain.getNextValue();
        const float inGate = inputGate.getNextValue();

        // Modulation (ms offsets, stereo phase-offset where musical)
        lfoPhaseWow     += 0.4 / sr;  if (lfoPhaseWow >= 1.0)     lfoPhaseWow -= 1.0;
        lfoPhaseFlutter += 5.3 / sr;  if (lfoPhaseFlutter >= 1.0) lfoPhaseFlutter -= 1.0;
        lfoPhaseMod     += 0.8 / sr;  if (lfoPhaseMod >= 1.0)     lfoPhaseMod -= 1.0;
        // Wow/flutter as a *proportion* of delay time (tape-speed
        // wobble), ~0.35% wow + 0.12% flutter — a fixed ms depth
        // would be absurd pitch bend at short delay times.
        const float wowMs = baseMs
            * (0.0035f * std::sin (juce::MathConstants<float>::twoPi
                                   * (float) lfoPhaseWow)
               + 0.0012f * std::sin (juce::MathConstants<float>::twoPi
                                     * (float) lfoPhaseFlutter));

        // GLT gate at the delay rate, 50% duty; FEEDBACK = depth, so
        // the closed-gate gain rises toward unity as the knob drops.
        // A fresh transient after a gap re-aligns the stutter, like
        // pressing the pedal on the note.
        float gateTarget = 1.0f;
        if (currentMode == modeGlt)
        {
            if (std::abs (data[0][n]) > 0.2f && channels[0].env < 0.08f)
                gatePhase = 0.0;
            gatePhase += 1.0 / juce::jmax (1.0, (double) baseMs * 0.001 * sr);
            if (gatePhase >= 1.0) gatePhase -= 1.0;
            const float depth = std::pow (feedback, 0.8f);
            gateTarget = gatePhase < 0.5 ? 1.0f : 1.0f - depth;
        }

        for (int c = 0; c < numChannels; ++c)
        {
            auto& ch = channels[(size_t) c];
            const float dry = data[c][n];
            const float input = dry * inGate;

            // Envelope for Analog companding / Warp swell
            const float absIn = std::abs (input);
            const float envCoeff = absIn > ch.env ? envAttack : envRelease;
            ch.env = absIn + envCoeff * (ch.env - absIn);

            float wetOut = 0.0f;

            if (currentMode == modeReverse)
            {
                // Feedback regenerates the reversed playback into capture
                const float fbIn = softLimit (ch.reverse.lastOut * fb);
                const int targetLen = (int) (baseMs * 0.001f * (float) sr);
                wetOut = ch.reverse.process (input + fbIn, targetLen);
                wetOut = ch.loopLp.process (wetOut);
            }
            else
            {
                float modMs = 0.0f;
                if (currentMode == modeTape)
                    modMs = wowMs;
                else if (currentMode == modeMod)
                    // Depth scales with delay time, capped: chorus-like
                    // movement, same phase both channels (the pedal's
                    // default independent stereo mode).
                    modMs = juce::jlimit (0.35f, 4.0f, baseMs * 0.012f)
                        * std::sin (juce::MathConstants<float>::twoPi
                                    * (float) lfoPhaseMod);
                else if (currentMode == modeAnalog)
                    modMs = baseMs * 0.0008f
                        * std::sin (juce::MathConstants<float>::twoPi
                                    * (float) lfoPhaseWow); // BBD clock drift

                const float delaySamples = juce::jmax (2.0f,
                    (baseMs + modMs) * 0.001f * (float) sr);
                float proc = ch.delay.read (delaySamples);

                if (currentMode == modeShim)
                    // Shifted octave added to (not replacing) the
                    // repeat; regeneration still climbs, anchored by
                    // the unshifted component.
                    proc = 0.72f * proc + 0.62f * ch.pitch.process (proc);

                proc = ch.loopLp.process (proc);
                proc = ch.loopHp.highpass (proc);

                if (v.satDrive > 0.0f)
                {
                    if (currentMode == modeAnalog)
                    {
                        // Companding-ish: compress into the BBD, expand out
                        const float compGain = 1.0f / (1.0f + 2.5f * ch.env);
                        proc = ch.sat.process (proc * (0.6f + 0.4f * compGain),
                                               v.satDrive, 0.75f);
                        proc *= 1.0f + 0.8f * ch.env;
                    }
                    else
                    {
                        proc = ch.sat.process (proc, v.satDrive, 0.8f);
                    }
                }

                // GLT rhythmic gate (smoothed ~1 ms edges)
                ch.gateGain += (gateTarget - ch.gateGain)
                               * (float) (1.0 - std::exp (-1.0 / (0.001 * sr)));
                if (currentMode == modeGlt)
                    proc *= ch.gateGain;

                float fbAmount = fb;
                if (currentMode == modeWarp)
                {
                    // Hardware WARP: holding the pedal raises feedback
                    // and level. No hold control here, so the input
                    // envelope stands in: playing blooms feedback
                    // toward oscillation and lifts the wet level.
                    const float target = ch.env > 0.01f ? 1.0f : 0.0f;
                    const float coeff = target > ch.swell ? swellUp : swellDown;
                    ch.swell = target + coeff * (ch.swell - target);
                    fbAmount = juce::jmin (1.02f,
                        fb + ch.swell * 0.35f * (1.0f - juce::jmin (fb, 1.0f)));
                    proc = ch.sat.process (proc, 1.8f, 0.85f);
                }

                ch.delay.write (input + softLimit (proc * fbAmount));
                wetOut = proc;

                if (currentMode == modePlusRv)
                    wetOut += 0.65f * ch.tail.process (proc);
                if (currentMode == modeWarp)
                    wetOut *= 0.55f + 0.75f * ch.swell;
            }

            // REVERSE at E.LEVEL max: effect only, no direct
            // (manual) -- but only while the effect is on. Switching
            // off restores the direct sound (carryover tail rings
            // over it); inGate carries the on/off transition.
            float dryGain = 1.0f;
            if (currentMode == modeReverse)
                dryGain = 1.0f - inGate * juce::jlimit (0.0f, 1.0f,
                                               (elevel - 0.9f) / 0.1f);
            float out = dry * dryGain + wetOut * wet;
            out = softCeiling (out); // QoL ceiling, dry-transparent
            data[c][n] = out;
        }
    }

    if (numChannels == 1 && buffer.getNumChannels() > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
}

juce::AudioProcessorEditor* DjddDd8Processor::createEditor()
{
    return new DjddDd8Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddDd8Processor();
}
