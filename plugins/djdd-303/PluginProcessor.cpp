#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
//==============================================================================
// Small DSP helpers (audio thread, no allocation).

float clamp01 (float x) { return juce::jlimit (0.0f, 1.0f, x); }

// Polynomial band-limited step correction for a discontinuity at
// phase 0 (Valimaki / polyBLEP). dt is the phase increment.
float polyBlep (double phase, double dt)
{
    if (dt <= 0.0)
        return 0.0f;
    if (phase < dt)
    {
        const double t = phase / dt;
        return (float) (2.0 * t - t * t - 1.0);
    }
    if (phase > 1.0 - dt)
    {
        const double t = (phase - 1.0) / dt;
        return (float) (t * t + 2.0 * t + 1.0);
    }
    return 0.0f;
}

// One-pole coefficient for a time constant in seconds.
float tauCoeff (double tauSeconds, double sampleRate)
{
    return (float) (1.0 - std::exp (-1.0 / juce::jmax (1.0, tauSeconds * sampleRate)));
}

float softCeiling (float x)
{
    const float a = std::abs (x);
    if (a <= 0.95f)
        return x;
    const float y = 0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f);
    return x < 0.0f ? -y : y;
}

// Knob tapers. Roland does not publish tapers/curves for the 303
// panel; these are voiced so the useful acid range sits around the
// middle of each knob (see docs/fidelity-djdd-303.md).
// Measured stock knob travel (Open303 calibrations): cutoff
// ~302 Hz .. ~2394 Hz before envelope modulation. Taper between the
// endpoints is not published; exponential is the voiced choice.
float cutoffHzForKnob (float u)
{
    return 302.0f * std::pow (2394.0f / 302.0f, clamp01 (u));
}

// Main (filter) envelope decay: ~200 ms .. ~2 s, exponential.
float decaySecondsForKnob (float u)
{
    return 0.20f * std::pow (10.0f, clamp01 (u));
}
} // namespace

//==============================================================================
Djdd303Processor::Djdd303Processor()
    : DjddProcessor (BusesProperties()
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     // TODO(parent): placeholder -- the DJDD-303 Gumroad
                     // listing does not exist yet. Replace with the real
                     // Gumroad product ID before release; licence
                     // verification will fail until then (demo serial and
                     // DJDD_LICENSE_BYPASS still work).
                     "yIuNq5h6N4AzZ5RiyVzPtA==",
                     "DJDD-303",
                     "DJDD-DEMO-303-7A3C")
{
    pTuning    = apvts.getRawParameterValue ("tuning");
    pCutoff    = apvts.getRawParameterValue ("cutoff");
    pResonance = apvts.getRawParameterValue ("resonance");
    pEnvMod    = apvts.getRawParameterValue ("envMod");
    pDecay     = apvts.getRawParameterValue ("decay");
    pAccent    = apvts.getRawParameterValue ("accent");
    pVolume    = apvts.getRawParameterValue ("volume");
    pWaveform  = apvts.getRawParameterValue ("waveform");
    pSeqOn     = apvts.getRawParameterValue ("seqOn");
    pPlay      = apvts.getRawParameterValue ("play");
    pBpm       = apvts.getRawParameterValue ("bpm");
    pSwing     = apvts.getRawParameterValue ("swing");
    pGate      = apvts.getRawParameterValue ("gateLength");
    pPattern   = apvts.getRawParameterValue ("pattern");

    loadPresetPatterns();
}

DjddProcessor::ParameterLayout Djdd303Processor::createParameterLayout()
{
    ParameterLayout layout;
    auto pct = [] (const char* id, const char* name, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), def);
    };

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tuning", 1 }, "Tuning",
        juce::NormalisableRange<float> (-7.0f, 7.0f, 0.01f), 0.0f, // service spec: approx. +/-700 cents
        juce::AudioParameterFloatAttributes().withLabel ("st")));
    layout.add (pct ("cutoff",    "Cutoff",    62.0f));
    layout.add (pct ("resonance", "Resonance", 72.0f));
    layout.add (pct ("envMod",    "Env Mod",   58.0f));
    layout.add (pct ("decay",     "Decay",     20.0f));
    layout.add (pct ("accent",    "Accent",    70.0f));
    layout.add (pct ("volume",    "Volume",    78.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "waveform", 1 }, "Waveform",
        juce::StringArray { "Saw", "Square" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "seqOn", 1 }, "Sequencer", true));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "play", 1 }, "Play (internal)", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "bpm", 1 }, "Tempo",
        juce::NormalisableRange<float> (40.0f, 300.0f, 0.1f), 132.0f, // hardware tempo range
        juce::AudioParameterFloatAttributes().withLabel ("BPM")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "swing", 1 }, "Swing",
        juce::NormalisableRange<float> (0.0f, 60.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (pct ("gateLength", "Gate Length", 55.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "pattern", 1 }, "Pattern",
        juce::StringArray { "A", "B", "C", "D", "E", "F", "G", "H" }, 0));
    return layout;
}

bool Djdd303Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Synth: no audio input bus, mono or stereo output.
    const auto mainOut = layouts.getMainOutputChannelSet();
    return mainOut == juce::AudioChannelSet::mono()
        || mainOut == juce::AudioChannelSet::stereo();
}

//==============================================================================
// Preset acid patterns. Notes are MIDI (36 = C2). Each row:
// { note, gate, accent, slide } x 16.
void Djdd303Processor::loadPresetPatterns()
{
    static const Step presets[numPatterns][numSteps] = {
        // A -- classic minor acid line
        { {36,1,1,0},{36,1,0,0},{48,1,0,1},{36,1,0,0},
          {39,1,1,0},{36,1,0,0},{34,1,0,1},{36,1,0,0},
          {36,1,1,0},{36,1,0,0},{48,1,0,1},{46,1,1,0},
          {43,1,0,1},{39,1,0,0},{36,1,1,0},{34,1,0,0} },
        // B -- sparse, slides into the octave
        { {33,1,1,0},{0,0,0,0},{33,1,0,0},{45,1,0,1},
          {0,0,0,0},{36,1,1,0},{33,1,0,1},{0,0,0,0},
          {33,1,1,0},{0,0,0,0},{33,1,0,0},{45,1,1,1},
          {43,1,0,1},{40,1,0,0},{36,1,0,1},{33,1,0,0} },
        // C -- driving 16ths, phrygian colour
        { {38,1,1,0},{38,1,0,0},{38,1,0,0},{50,1,0,1},
          {38,1,0,0},{39,1,1,0},{38,1,0,1},{36,1,0,0},
          {38,1,1,0},{38,1,0,0},{38,1,0,0},{50,1,1,1},
          {48,1,0,1},{46,1,0,0},{43,1,1,0},{39,1,0,1} },
        // D -- call and response with rests
        { {41,1,1,0},{41,1,0,0},{0,0,0,0},{44,1,0,1},
          {41,1,0,0},{0,0,0,0},{39,1,1,0},{41,1,0,1},
          {41,1,1,0},{41,1,0,0},{0,0,0,0},{53,1,1,1},
          {51,1,0,1},{48,1,0,0},{44,1,1,0},{41,1,0,0} },
        // E -- octave bounce
        { {36,1,1,0},{48,1,0,0},{36,1,0,0},{48,1,1,0},
          {36,1,0,0},{48,1,0,1},{51,1,0,0},{48,1,0,1},
          {36,1,1,0},{48,1,0,0},{36,1,0,0},{48,1,1,0},
          {46,1,0,1},{43,1,0,0},{39,1,1,1},{36,1,0,0} },
        // F -- low and rolling
        { {31,1,1,0},{31,1,0,0},{31,1,0,1},{34,1,0,0},
          {31,1,0,0},{31,1,1,0},{38,1,0,1},{36,1,0,0},
          {31,1,1,0},{31,1,0,0},{31,1,0,1},{34,1,1,0},
          {36,1,0,1},{34,1,0,0},{31,1,1,0},{29,1,0,1} },
        // G -- syncopated, accent-heavy
        { {0,0,0,0},{43,1,1,0},{43,1,0,1},{46,1,0,0},
          {0,0,0,0},{43,1,1,0},{41,1,0,1},{39,1,0,0},
          {0,0,0,0},{43,1,1,0},{55,1,0,1},{53,1,1,0},
          {51,1,0,1},{48,1,0,0},{46,1,1,1},{43,1,0,0} },
        // H -- minimal two-note squelch
        { {36,1,1,0},{0,0,0,0},{36,1,0,0},{0,0,0,0},
          {39,1,1,1},{0,0,0,0},{36,1,0,0},{0,0,0,0},
          {36,1,1,0},{0,0,0,0},{36,1,0,0},{48,1,0,1},
          {0,0,0,0},{39,1,1,0},{36,1,0,1},{0,0,0,0} },
    };

    for (int p = 0; p < numPatterns; ++p)
        for (int s = 0; s < numSteps; ++s)
            patterns[(size_t) p][(size_t) s].store (packStep (presets[p][s]),
                                                    std::memory_order_relaxed);
}

//==============================================================================
Djdd303Processor::Step Djdd303Processor::getStep (int pattern, int step) const
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    step = juce::jlimit (0, numSteps - 1, step);
    return unpackStep (patterns[(size_t) pattern][(size_t) step]
                           .load (std::memory_order_relaxed));
}

void Djdd303Processor::setStep (int pattern, int step, Step value)
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    step = juce::jlimit (0, numSteps - 1, step);
    value.note = juce::jlimit (12, 84, value.note);
    patterns[(size_t) pattern][(size_t) step].store (packStep (value),
                                                     std::memory_order_relaxed);
}

int Djdd303Processor::currentPattern() const
{
    return juce::jlimit (0, numPatterns - 1,
                         juce::roundToInt (pPattern->load (std::memory_order_relaxed)));
}

void Djdd303Processor::randomisePattern (int pattern)
{
    // Acid-flavoured random line: minor/phrygian pool around C2,
    // mostly gated, accents on some downbeats, slides only into
    // gated steps that follow a gated step.
    juce::Random rng;
    static const int pool[] = { 0, 0, 0, 3, 5, 7, 10, 12, 12, 15, -2, 8 };
    const int root = 33 + rng.nextInt (6); // A1..F2
    bool prevGate = false;

    for (int s = 0; s < numSteps; ++s)
    {
        Step step;
        step.note = root + pool[rng.nextInt ((int) std::size (pool))];
        step.gate = rng.nextFloat() < (s % 4 == 0 ? 0.92f : 0.72f);
        step.accent = step.gate && rng.nextFloat() < (s % 4 == 0 ? 0.55f : 0.28f);
        step.slide = step.gate && prevGate && rng.nextFloat() < 0.30f;
        setStep (pattern, s, step);
        prevGate = step.gate;
    }
}

void Djdd303Processor::clearPattern (int pattern)
{
    for (int s = 0; s < numSteps; ++s)
    {
        auto step = getStep (pattern, s);
        step.gate = step.accent = step.slide = false;
        setStep (pattern, s, step);
    }
}

//==============================================================================
// State: APVTS tree with a PATTERNS child appended. On load the child
// is lifted out before the APVTS replaces its state, so parameter
// restore behaves exactly like the rest of the suite.
void Djdd303Processor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::ValueTree patternTree ("PATTERNS");
    for (int p = 0; p < numPatterns; ++p)
    {
        juce::String encoded;
        for (int s = 0; s < numSteps; ++s)
        {
            const auto step = getStep (p, s);
            encoded << step.note << "," << (step.gate ? 1 : 0) << ","
                    << (step.accent ? 1 : 0) << "," << (step.slide ? 1 : 0) << ";";
        }
        patternTree.setProperty ("pattern" + juce::String (p), encoded, nullptr);
    }
    state.appendChild (patternTree, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void Djdd303Processor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    auto patternTree = state.getChildWithName ("PATTERNS");
    if (patternTree.isValid())
    {
        for (int p = 0; p < numPatterns; ++p)
        {
            const auto encoded = patternTree.getProperty (
                "pattern" + juce::String (p)).toString();
            if (encoded.isEmpty())
                continue;
            auto steps = juce::StringArray::fromTokens (encoded, ";", "");
            for (int s = 0; s < juce::jmin (numSteps, steps.size()); ++s)
            {
                auto fields = juce::StringArray::fromTokens (steps[s], ",", "");
                if (fields.size() < 4)
                    continue;
                setStep (p, s, { fields[0].getIntValue(),
                                 fields[1].getIntValue() != 0,
                                 fields[2].getIntValue() != 0,
                                 fields[3].getIntValue() != 0 });
            }
        }
        state.removeChild (patternTree, nullptr);
    }
    apvts.replaceState (state);
}

//==============================================================================
void Djdd303Processor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    voice.reset();
    numHeld = 0;
    pitchBendSemis = 0.0f;
    modWheel01 = 0.0f;
    seqMode = SeqMode::none;
    hostResync = true;
    hostGateOffPending = internalGateOffPending = false;
    currentStepAtomic.store (-1, std::memory_order_relaxed);
    seqPlayingAtomic.store (false, std::memory_order_relaxed);

    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (auto* sm : { &smCutoff, &smResonance, &smEnvMod,
                      &smAccent, &smVolume, &smTuning })
        sm->reset (sr, 0.02);
    smCutoff.setCurrentAndTargetValue (pCutoff->load() * 0.01f);
    smResonance.setCurrentAndTargetValue (pResonance->load() * 0.01f);
    smEnvMod.setCurrentAndTargetValue (pEnvMod->load() * 0.01f);
    smAccent.setCurrentAndTargetValue (pAccent->load() * 0.01f);
    smVolume.setCurrentAndTargetValue (pVolume->load() * 0.01f);
    smTuning.setCurrentAndTargetValue (pTuning->load());
}

//==============================================================================
void Djdd303Processor::noteOn (int midiNote, float accent01, bool slide)
{
    voice.targetNote = (float) midiNote;
    voice.soundingNote = midiNote;

    if (slide && voice.gateOn)
    {
        // Slide: gate stays open, pitch glides (renderSample), the
        // envelopes do not retrigger. An accented slide still gets
        // the accent pulse, as on the hardware.
        if (accent01 > 0.0f)
        {
            voice.accentLatch = juce::jmax (voice.accentLatch, accent01);
            voice.accentEnv = juce::jmax (voice.accentEnv, accent01);
            voice.accentMemory = juce::jmin (1.5f, voice.accentMemory + accent01 * 0.6f);
            voice.filterEnv = juce::jmax (voice.filterEnv, accent01 * 0.85f);
        }
        return;
    }

    voice.currentNote = (float) midiNote; // no glide on a fresh note
    voice.gateOn = true;
    voice.attacking = true;
    voice.filterEnv = 1.0f;
    voice.accentEnv = accent01;
    voice.accentLatch = accent01;
    if (accent01 > 0.0f)
        voice.accentMemory = juce::jmin (1.5f, voice.accentMemory + accent01 * 0.6f);
}

void Djdd303Processor::gateOff()
{
    voice.gateOn = false;
    voice.attacking = false;
    voice.soundingNote = -1;
}

// Trigger one sequencer step. Sets gateOffNeeded if this step's gate
// should close before the next step (i.e. the next step is not a
// gated slide, which would hold the gate across the boundary).
void Djdd303Processor::triggerStep (int stepIndex, bool& gateOffNeeded)
{
    const int pattern = currentPattern();
    const auto step = getStep (pattern, stepIndex);
    const auto next = getStep (pattern, (stepIndex + 1) % numSteps);
    currentStepAtomic.store (stepIndex, std::memory_order_relaxed);

    gateOffNeeded = false;
    if (! step.gate)
    {
        if (numHeld == 0)
            gateOff();
        return;
    }

    noteOn (step.note, step.accent ? 1.0f : 0.0f, step.slide);
    gateOffNeeded = ! (next.gate && next.slide);
}

//==============================================================================
float Djdd303Processor::renderSample (const RenderParams& rp)
{
    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;

    // Pitch glide: fixed-time RC slide, tau ~60 ms (the stock
    // slide circuit's time constant), the same whatever the
    // interval -- wide slides sweep, narrow ones barely move.
    const float glideCoeff = tauCoeff (0.060, sr);
    voice.currentNote += (voice.targetNote - voice.currentNote) * glideCoeff;
    if (std::abs (voice.targetNote - voice.currentNote) < 0.001f)
        voice.currentNote = voice.targetNote;

    const float note = voice.currentNote + rp.tuningSemis + pitchBendSemis;
    const double freq = 440.0 * std::pow (2.0, ((double) note - 69.0) / 12.0);
    const double dt = juce::jlimit (0.0, 0.45, freq / sr);

    // Oscillator: polyBLEP saw, or the 303's derived square -- a
    // slightly asymmetric pulse with a trace of saw bleed, standing
    // in for the single-transistor waveshaper.
    double phase = voice.phase;
    float osc;
    if (rp.square)
    {
        constexpr double width = 0.46;
        osc = phase < width ? 0.82f : -0.82f;
        osc += polyBlep (phase, dt) * 0.82f;
        double shifted = phase - width;
        if (shifted < 0.0) shifted += 1.0;
        osc -= polyBlep (shifted, dt) * 0.82f;
        osc += (float) (2.0 * phase - 1.0) * 0.07f; // waveshaper bleed
    }
    else
    {
        osc = (float) (2.0 * phase - 1.0) - polyBlep (phase, dt);
        osc *= 0.85f;
    }
    phase += dt;
    if (phase >= 1.0) phase -= std::floor (phase);
    voice.phase = phase;

    // Envelopes. Filter (main) env: fast attack (set to 1 on
    // trigger), exponential decay from the DECAY knob -- except on
    // accented notes, where the hardware shorts the decay to its
    // fixed shortest time (~200 ms) whatever the knob says. The
    // accent strength latched at the trigger (voice.accentLatch)
    // blends the decay time in the log domain, so a full sequencer
    // accent is exactly the fixed time and a soft MIDI accent is
    // part-way there. Decay times here are to ~5% (tau = time/3).
    const float accent01 = rp.accent01;
    const float accentAmount = voice.accentEnv * accent01;
    const double effectiveDecay = std::exp (
        std::log ((double) rp.decaySeconds)
        + (std::log (0.20) - std::log ((double) rp.decaySeconds))
              * (double) clamp01 (voice.accentLatch));
    const double filterTau = juce::jmax (0.008, effectiveDecay / 3.0);
    voice.filterEnv *= (float) std::exp (-1.0 / (filterTau * sr));
    voice.accentEnv *= (float) std::exp (-1.0 / (0.12 * sr));
    voice.accentMemory *= (float) std::exp (-1.0 / (0.15 * sr));

    // Amp (VCA) env: fixed on the hardware, no knob and no
    // sustain -- ~3 ms attack, ~1.23 s decay chopped at gate-off
    // with a near-instant release; accented notes decay in
    // ~200 ms and release in ~50 ms. A held MIDI note therefore
    // fades out under the finger, as a held 303 gate does.
    if (voice.gateOn)
    {
        if (voice.attacking)
        {
            voice.ampEnv += (1.0f - voice.ampEnv) * tauCoeff (0.003, sr);
            if (voice.ampEnv > 0.99f)
                voice.attacking = false;
        }
        else
        {
            const double ampDecay = std::exp (
                std::log (1.23)
                + (std::log (0.20) - std::log (1.23))
                      * (double) clamp01 (voice.accentLatch));
            voice.ampEnv *= (float) std::exp (-3.0 / (ampDecay * sr));
        }
    }
    else
    {
        const double releaseTau = 0.002
            + 0.048 * (double) clamp01 (voice.accentLatch);
        voice.ampEnv += (0.0f - voice.ampEnv) * tauCoeff (releaseTau, sr);
        if (voice.ampEnv < 0.0001f)
            voice.ampEnv = 0.0f;
    }

    // Cutoff: knob + env mod (octaves) + accent emphasis + the slow
    // accent-memory bloom + mod wheel.
    // ENV MOD cannot reach zero on the hardware; a small floor
    // of envelope sweep remains with the knob fully down.
    const float envMod01 = 0.12f + 0.88f * rp.envMod01;
    const float envOctaves = voice.filterEnv * envMod01 * 4.2f
                             * (1.0f + accentAmount * 0.9f);
    const float accentOctaves = accentAmount * 0.7f
                                + voice.accentMemory * accent01 * 0.55f;
    float cutoffHz = cutoffHzForKnob (rp.cutoff01)
                     * std::pow (2.0f, envOctaves + accentOctaves
                                           + modWheel01 * 1.5f);
    cutoffHz = juce::jlimit (35.0f, (float) (sr * 0.42), cutoffHz);

    // Diode-ladder approximation: four one-pole stages with tanh
    // saturation in the loop and feedback capped below
    // self-oscillation (a stock 303 never quite sings). The
    // resonance path is high-passed ~150 Hz so resonance thins at
    // low cutoff, like the real circuit. Stage loading in the real
    // ladder makes the slope shallower than 24 dB/oct near cutoff
    // (the famous "18 dB" character); four gentle stages with
    // saturation approximate that region honestly, not exactly.
    const float resonance = std::pow (rp.resonance01, 1.4f);
    const float k = resonance * 3.55f
                    + voice.accentMemory * accent01 * 0.25f;
    const float g = std::tan (juce::MathConstants<float>::pi * cutoffHz / (float) sr);

    const float feedback = voice.ladderOut - voice.feedbackHp;
    voice.feedbackHp += (voice.ladderOut - voice.feedbackHp)
                        * tauCoeff (1.0 / (2.0 * juce::MathConstants<double>::pi * 150.0), sr);

    // TPT one-pole stages (bilinear, exact cutoff) with saturation
    // at each stage input.
    float x = std::tanh (osc - k * feedback);
    for (int i = 0; i < 4; ++i)
    {
        const float in = std::tanh (x);
        const float v = (in - voice.ladder[i]) * g / (1.0f + g);
        const float y = v + voice.ladder[i];
        voice.ladder[i] = y + v;
        x = y;
    }
    voice.ladderOut = x;

    // Resonance bass-loss compensation + accent amp emphasis.
    const float comp = 1.0f + resonance * 0.55f;
    const float amp = voice.ampEnv * (1.0f + accentAmount * 0.65f);
    const float volume = std::pow (rp.volume01, 1.5f) * 0.9f;
    return softCeiling (x * comp * amp * volume * 1.35f);
}

//==============================================================================
void Djdd303Processor::processAudio (juce::AudioBuffer<float>& buffer,
                                     juce::MidiBuffer& midi)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    buffer.clear();
    if (numSamples == 0 || numChannels == 0)
        return;

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    const bool seqOn = pSeqOn->load() > 0.5f;
    const bool playParam = pPlay->load() > 0.5f;
    const float swing01 = juce::jlimit (0.0f, 0.6f, pSwing->load() * 0.01f);
    const float gateFraction = juce::jlimit (0.05f, 0.95f, pGate->load() * 0.01f);

    // Host transport.
    bool hostPlaying = false;
    bool hostHasPpq = false;
    double hostPpq = 0.0;
    double bpm = juce::jlimit (40.0, 300.0, (double) pBpm->load());
    if (auto* playHead = getPlayHead())
    {
        if (auto position = playHead->getPosition())
        {
            hostPlaying = position->getIsPlaying();
            if (auto hostBpmValue = position->getBpm())
                if (*hostBpmValue > 0.0)
                    bpm = *hostBpmValue;
            if (auto ppq = position->getPpqPosition())
            {
                hostHasPpq = true;
                hostPpq = *ppq;
            }
        }
    }

    // Sequencer mode: host transport wins when playing; otherwise
    // the internal transport runs if Play is on (standalone / DAW
    // stopped). Sequencer toggle off = MIDI-only instrument.
    SeqMode mode = SeqMode::none;
    if (seqOn && hostPlaying)
        mode = SeqMode::host;
    else if (seqOn && playParam)
        mode = SeqMode::internal;

    if (mode != seqMode)
    {
        if (numHeld == 0)
            gateOff();
        hostResync = true;
        hostGateOffPending = internalGateOffPending = false;
        internalPos = 0;
        nextInternalStepAt = 0.0;
        internalStep = 0;
        if (mode == SeqMode::none)
            currentStepAtomic.store (-1, std::memory_order_relaxed);
        seqMode = mode;
    }
    seqPlayingAtomic.store (mode != SeqMode::none, std::memory_order_relaxed);

    // Host resync: first block, transport start, loop jump or seek.
    const double ppqPerSample = bpm / (60.0 * sr);
    if (mode == SeqMode::host && hostHasPpq)
    {
        if (hostResync || hostPpq < lastHostPpq - 0.01
            || hostPpq > lastHostPpq + 1.0)
        {
            // First step whose (swung) trigger time is at/after now.
            auto triggerPpq = [swing01] (std::int64_t step)
            {
                return (double) step * 0.25
                     + ((step & 1) != 0 ? (double) swing01 * 0.25 : 0.0);
            };
            std::int64_t candidate = (std::int64_t) std::floor (hostPpq * 4.0);
            if (triggerPpq (candidate) < hostPpq - 1.0e-9)
                ++candidate;
            nextHostStep = candidate;
            hostGateOffPending = false;
            hostResync = false;
        }
    }
    else if (mode == SeqMode::host && ! hostHasPpq)
    {
        // Host playing but reporting no position: free-run at host
        // tempo on the internal clock.
        mode = SeqMode::internal;
        if (seqMode != SeqMode::internal)
        {
            internalPos = 0;
            nextInternalStepAt = 0.0;
            internalStep = 0;
            seqMode = SeqMode::internal;
        }
    }
    if (mode == SeqMode::host)
        lastHostPpq = hostPpq + ppqPerSample * (double) numSamples;

    // Editor audition (only while the sequencer is stopped).
    const int preview = previewAtomic.exchange (-1, std::memory_order_relaxed);
    if (preview >= 0 && mode == SeqMode::none && numHeld == 0)
        noteOn (preview, 0.35f, false);
    else if (preview == -2 && mode == SeqMode::none && numHeld == 0)
        gateOff();

    // Smoothed knob targets.
    smCutoff.setTargetValue (pCutoff->load() * 0.01f);
    smResonance.setTargetValue (pResonance->load() * 0.01f);
    smEnvMod.setTargetValue (pEnvMod->load() * 0.01f);
    smAccent.setTargetValue (pAccent->load() * 0.01f);
    smVolume.setTargetValue (pVolume->load() * 0.01f);
    smTuning.setTargetValue (pTuning->load());

    RenderParams rp;
    rp.decaySeconds = decaySecondsForKnob (pDecay->load() * 0.01f);
    rp.square = pWaveform->load() > 0.5f;

    auto midiIt = midi.begin();
    const auto midiEnd = midi.end();

    const double internalStepSamples = sr * 60.0 / bpm / 4.0;

    for (int n = 0; n < numSamples; ++n)
    {
        // --- sequencer events due at this sample -------------------
        if (mode == SeqMode::host)
        {
            const double ppq = hostPpq + ppqPerSample * (double) n;
            if (hostGateOffPending && ppq >= hostGateOffPpq)
            {
                hostGateOffPending = false;
                if (numHeld == 0)
                    gateOff();
            }
            auto triggerPpq = [swing01] (std::int64_t step)
            {
                return (double) step * 0.25
                     + ((step & 1) != 0 ? (double) swing01 * 0.25 : 0.0);
            };
            while (ppq >= triggerPpq (nextHostStep))
            {
                const int stepIndex = (int) ((nextHostStep % numSteps + numSteps) % numSteps);
                bool gateOffNeeded = false;
                triggerStep (stepIndex, gateOffNeeded);
                if (gateOffNeeded)
                {
                    hostGateOffPpq = triggerPpq (nextHostStep)
                                     + (double) gateFraction * 0.25;
                    hostGateOffPending = true;
                }
                ++nextHostStep;
            }
        }
        else if (mode == SeqMode::internal)
        {
            if (internalGateOffPending && (double) internalPos >= internalGateOffAt)
            {
                internalGateOffPending = false;
                if (numHeld == 0)
                    gateOff();
            }
            while ((double) internalPos >= nextInternalStepAt)
            {
                bool gateOffNeeded = false;
                triggerStep (internalStep, gateOffNeeded);
                if (gateOffNeeded)
                {
                    internalGateOffAt = nextInternalStepAt
                                        + internalStepSamples * (double) gateFraction;
                    internalGateOffPending = true;
                }
                // Swing: odd 16ths land late; the pair still sums
                // to two straight 16ths.
                const double interval = internalStepSamples
                    * ((internalStep & 1) == 0 ? 1.0 + (double) swing01
                                               : 1.0 - (double) swing01);
                nextInternalStepAt += interval;
                internalStep = (internalStep + 1) % numSteps;
            }
            ++internalPos;
        }

        // --- MIDI events due at this sample ------------------------
        while (midiIt != midiEnd && (*midiIt).samplePosition <= n)
        {
            const auto message = (*midiIt).getMessage();
            ++midiIt;

            if (message.isNoteOn())
            {
                const int note = message.getNoteNumber();
                const float velocity = message.getFloatVelocity();
                // Velocity -> accent: soft playing is unaccented,
                // hard playing accents (the 303 itself has no
                // velocity; this is the MIDI-era translation).
                const float accent01 = clamp01 ((velocity - 0.45f) / 0.55f);
                const bool legato = numHeld > 0;
                if (numHeld < (int) heldNotes.size())
                    heldNotes[(size_t) numHeld++] = note;
                noteOn (note, accent01, legato);
            }
            else if (message.isNoteOff())
            {
                const int note = message.getNoteNumber();
                for (int i = 0; i < numHeld; ++i)
                {
                    if (heldNotes[(size_t) i] == note)
                    {
                        for (int j = i + 1; j < numHeld; ++j)
                            heldNotes[(size_t) j - 1] = heldNotes[(size_t) j];
                        --numHeld;
                        break;
                    }
                }
                if (numHeld > 0)
                {
                    // Legato fall-back to the last held note, sliding.
                    if (voice.soundingNote == note)
                        noteOn (heldNotes[(size_t) numHeld - 1], 0.0f, true);
                }
                else if (mode == SeqMode::none)
                {
                    gateOff();
                }
            }
            else if (message.isPitchWheel())
            {
                pitchBendSemis = (float) (message.getPitchWheelValue() - 8192)
                                 / 8192.0f * 2.0f;
            }
            else if (message.isController())
            {
                const int cc = message.getControllerNumber();
                if (cc == 1) // mod wheel -> extra cutoff
                    modWheel01 = (float) message.getControllerValue() / 127.0f;
                else if (cc == 120 || cc == 123) // all sound / notes off
                {
                    numHeld = 0;
                    if (mode == SeqMode::none)
                        gateOff();
                }
            }
        }

        // --- render one mono sample to every output channel --------
        rp.cutoff01 = smCutoff.getNextValue();
        rp.resonance01 = smResonance.getNextValue();
        rp.envMod01 = smEnvMod.getNextValue();
        rp.accent01 = smAccent.getNextValue();
        rp.volume01 = smVolume.getNextValue();
        rp.tuningSemis = smTuning.getNextValue();

        const float sample = renderSample (rp);
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.getWritePointer (ch)[n] = sample;
    }
}

juce::AudioProcessorEditor* Djdd303Processor::createEditor()
{
    return new Djdd303Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Djdd303Processor();
}
