#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <cstring>

namespace
{
//==============================================================================
// Small DSP helpers (audio thread, no allocation).

float clamp01 (float x) { return juce::jlimit (0.0f, 1.0f, x); }

// Per-sample multiplier for an exponential decay with time constant
// tauSeconds (env *= decayCoeff(tau, sr) each sample).
float decayCoeff (double tauSeconds, double sampleRate)
{
    return (float) std::exp (-1.0 / juce::jmax (1.0, tauSeconds * sampleRate));
}

// One-pole low-pass coefficient for a corner frequency.
float lpCoeff (double freqHz, double sampleRate)
{
    const double f = juce::jlimit (10.0, sampleRate * 0.45, freqHz);
    return (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi
                                    * f / sampleRate));
}

float softCeiling (float x)
{
    const float a = std::abs (x);
    if (a <= 0.95f)
        return x;
    const float y = 0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f);
    return x < 0.0f ? -y : y;
}

float sineAt (double phase)
{
    return (float) std::sin (2.0 * juce::MathConstants<double>::pi * phase);
}

// Naive square (the hardware's Schmitt-trigger oscillators are not
// band-limited either; the hash above the fundamental is part of
// the metallic cluster's character).
float squareAt (double phase)
{
    return phase < 0.48 ? 1.0f : -1.0f;
}

void advancePhase (double& phase, double freqHz, double sampleRate)
{
    phase += freqHz / sampleRate;
    if (phase >= 1.0)
        phase -= std::floor (phase);
}

// RBJ biquad designs, written into a VoiceState filter at trigger.
void setBandPass (Djdd808Processor::Biquad& f, double freqHz, double q,
                  double sampleRate)
{
    const double w = 2.0 * juce::MathConstants<double>::pi
                   * juce::jlimit (20.0, sampleRate * 0.45, freqHz) / sampleRate;
    const double alpha = std::sin (w) / (2.0 * juce::jmax (0.1, q));
    const double a0 = 1.0 + alpha;
    f.b0 = (float) (alpha / a0);            // constant 0 dB peak gain
    f.b1 = 0.0f;
    f.b2 = (float) (-alpha / a0);
    f.a1 = (float) (-2.0 * std::cos (w) / a0);
    f.a2 = (float) ((1.0 - alpha) / a0);
}

void setHighPass (Djdd808Processor::Biquad& f, double freqHz, double q,
                  double sampleRate)
{
    const double w = 2.0 * juce::MathConstants<double>::pi
                   * juce::jlimit (20.0, sampleRate * 0.45, freqHz) / sampleRate;
    const double alpha = std::sin (w) / (2.0 * juce::jmax (0.1, q));
    const double c = std::cos (w);
    const double a0 = 1.0 + alpha;
    f.b0 = (float) (((1.0 + c) * 0.5) / a0);
    f.b1 = (float) (-(1.0 + c) / a0);
    f.b2 = f.b0;
    f.a1 = (float) (-2.0 * c / a0);
    f.a2 = (float) ((1.0 - alpha) / a0);
}

// The six free-running square oscillators behind the cowbell,
// cymbal and hats (published service-note / Werner-Abel-Smith
// frequencies; the 540/800 pair is the cowbell tap).
constexpr double metalFreqs[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };

const char* const shortNames[Djdd808Processor::numVoices] =
    { "BD", "SD", "LT", "MT", "HT", "RS", "CL", "CP", "MA", "CB", "CY", "OH", "CH" };
const char* const longNames[Djdd808Processor::numVoices] =
    { "Bass Drum", "Snare Drum", "Low Tom", "Mid Tom", "Hi Tom",
      "Rim Shot", "Claves", "Hand Clap", "Maracas", "Cow Bell",
      "Cymbal", "Open Hi-Hat", "Closed Hi-Hat" };
const char* const voiceIds[Djdd808Processor::numVoices] =
    { "bd", "sd", "lt", "mt", "ht", "rs", "cl", "cp", "ma", "cb", "cy", "oh", "ch" };
} // namespace

const char* Djdd808Processor::voiceShortName (int voice)
{
    return shortNames[juce::jlimit (0, numVoices - 1, voice)];
}
const char* Djdd808Processor::voiceLongName (int voice)
{
    return longNames[juce::jlimit (0, numVoices - 1, voice)];
}
const char* Djdd808Processor::voiceId (int voice)
{
    return voiceIds[juce::jlimit (0, numVoices - 1, voice)];
}

//==============================================================================
Djdd808Processor::Djdd808Processor()
    : DjddProcessor (BusesProperties()
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     // TODO(parent): placeholder -- the DJDD-808 Gumroad
                     // listing does not exist yet. Replace with the real
                     // Gumroad product ID before release; licence
                     // verification will fail until then (demo serial and
                     // DJDD_LICENSE_BYPASS still work).
                     "TwW-V7RxR6j86Kvacoaq9g==",
                     "DJDD-808",
                     "DJDD-DEMO-808-8B0B")
{
    pSeqOn = apvts.getRawParameterValue ("seqOn");
    pPlay = apvts.getRawParameterValue ("play");
    pBpm = apvts.getRawParameterValue ("bpm");
    pSwing = apvts.getRawParameterValue ("swing");
    pPattern = apvts.getRawParameterValue ("pattern");
    pAccentLevel = apvts.getRawParameterValue ("accentLevel");
    pMaster = apvts.getRawParameterValue ("master");

    for (int v = 0; v < numVoices; ++v)
    {
        const juce::String id (voiceId (v));
        auto& vp = voiceParams[(size_t) v];
        vp.level = apvts.getRawParameterValue (id + "Level");
        vp.mute = apvts.getRawParameterValue (id + "Mute");
        vp.solo = apvts.getRawParameterValue (id + "Solo");
    }
    voiceParams[bd].knobA = apvts.getRawParameterValue ("bdTone");
    voiceParams[bd].knobB = apvts.getRawParameterValue ("bdDecay");
    voiceParams[sd].knobA = apvts.getRawParameterValue ("sdTone");
    voiceParams[sd].knobB = apvts.getRawParameterValue ("sdSnappy");
    for (int v : { lt, mt, ht })
    {
        const juce::String id (voiceId (v));
        voiceParams[(size_t) v].knobA = apvts.getRawParameterValue (id + "Tuning");
        voiceParams[(size_t) v].mode = apvts.getRawParameterValue (id + "Mode");
    }
    voiceParams[cy].knobA = apvts.getRawParameterValue ("cyTone");
    voiceParams[cy].knobB = apvts.getRawParameterValue ("cyDecay");
    voiceParams[oh].knobA = apvts.getRawParameterValue ("ohDecay");

    loadPresetPatterns();
}

DjddProcessor::ParameterLayout Djdd808Processor::createParameterLayout()
{
    ParameterLayout layout;
    auto pct = [] (const juce::String& id, const juce::String& name, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), def);
    };
    auto boolean = [] (const juce::String& id, const juce::String& name, bool def)
    {
        return std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { id, 1 }, name, def);
    };

    // Per-voice level / mute / solo (the hardware has a level knob
    // per track; mute/solo are the modern addition).
    static const float defaultLevels[numVoices] =
        { 85.0f, 80.0f, 75.0f, 75.0f, 75.0f, 70.0f, 65.0f,
          80.0f, 60.0f, 70.0f, 75.0f, 75.0f, 70.0f };
    for (int v = 0; v < numVoices; ++v)
    {
        const juce::String id (voiceId (v));
        const juce::String name (voiceLongName (v));
        layout.add (pct (id + "Level", name + " Level", defaultLevels[v]));
        layout.add (boolean (id + "Mute", name + " Mute", false));
        layout.add (boolean (id + "Solo", name + " Solo", false));
    }

    // The hardware's voice knobs, where it had them.
    layout.add (pct ("bdTone", "Bass Drum Tone", 55.0f));
    layout.add (pct ("bdDecay", "Bass Drum Decay", 65.0f));
    layout.add (pct ("sdTone", "Snare Tone", 55.0f));
    layout.add (pct ("sdSnappy", "Snare Snappy", 60.0f));
    for (int v : { lt, mt, ht })
    {
        const juce::String id (voiceId (v));
        const juce::String name (voiceLongName (v));
        layout.add (pct (id + "Tuning", name + " Tuning", 50.0f));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { id + "Mode", 1 }, name + " / Conga",
            juce::StringArray { "Tom", "Conga" }, 0));
    }
    layout.add (pct ("cyTone", "Cymbal Tone", 55.0f));
    layout.add (pct ("cyDecay", "Cymbal Decay", 60.0f));
    layout.add (pct ("ohDecay", "Open Hi-Hat Decay", 55.0f));

    // Sequencer / master.
    layout.add (pct ("accentLevel", "Accent Level", 70.0f));
    layout.add (pct ("master", "Master Volume", 80.0f));
    layout.add (boolean ("seqOn", "Sequencer", true));
    layout.add (boolean ("play", "Play (internal)", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "bpm", 1 }, "Tempo",
        juce::NormalisableRange<float> (40.0f, 300.0f, 0.1f), 112.0f, // service spec tempo range
        juce::AudioParameterFloatAttributes().withLabel ("BPM")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "swing", 1 }, "Swing",
        juce::NormalisableRange<float> (0.0f, 60.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "pattern", 1 }, "Pattern",
        juce::StringArray { "A", "B", "C", "D", "E", "F", "G", "H" }, 0));
    return layout;
}

bool Djdd808Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Synth: no audio input bus, mono or stereo output.
    const auto mainOut = layouts.getMainOutputChannelSet();
    return mainOut == juce::AudioChannelSet::mono()
        || mainOut == juce::AudioChannelSet::stereo();
}

//==============================================================================
// Preset patterns. Rows: BD SD LT MT HT RS CL CP MA CB CY OH CH AC,
// 'x' = hit on that 16th.
void Djdd808Processor::loadPresetPatterns()
{
    static const char* const presets[numPatterns][numRows] = {
        { // A -- classic electro
            "x.....x...x.....", "....x.......x...", "................",
            "..............x.", "................", "..x.......x.....",
            "................", "............x...", "................",
            ".......x........", "x...............", "..............x.",
            "x.x.x.x.x.x.x.x.", "x...x...x...x..." },
        { // B -- hip hop
            "x......x..x.....", "....x.......x...", "..............x.",
            "................", "................", "..x.............",
            ".....x......x...", "................", "..x...x...x...x.",
            "................", "................", "..............x.",
            "x.xxx.x.x.xxx.x.", "x.......x......." },
        { // C -- house
            "x...x...x...x...", "....x.......x...", "................",
            "................", "...............x", "..x...x...x...x.",
            "................", "....x.......x...", "................",
            "......x.........", "................", "..x...x...x...x.",
            "x.x.x.x.x.x.x.x.", "x...x...x...x..." },
        { // D -- techno, sparse
            "x...x...x...x..x", "............x...", "..x.......x.....",
            "............x...", "................", "....x.......x...",
            "................", "................", "................",
            "................", "x...............", "..............x.",
            "..x...x...x...x.", "x.......x......." },
        { // E -- funk
            "x..x....x..x....", "....x..x....x..x", "..........x.....",
            "............x...", "..............x.", "..x....x..x.....",
            "....x.......x...", "................", "x.x.x.x.x.x.x.x.",
            ".......x........", "................", "............x...",
            "x.xx.xx.x.xx.xx.", "x...x...x...x..." },
        { // F -- breakbeat
            "x.....x...x.....", "....x......x....", "................",
            "..............x.", "................", "..x.......x.....",
            ".....x..........", "................", "................",
            "............x...", "................", "..............x.",
            "x.x.xxx.x.x.xxx.", "x.......x......." },
        { // G -- minimal
            "x.......x.......", "............x...", "................",
            "................", "................", "....x...........",
            "......x.........", "................", "................",
            "..........x.....", "................", "..............x.",
            "..x...x...x...x.", "x..............." },
        { // H -- percussive (claves / maracas / cowbell up front)
            "x.....x...x.....", "....x.......x...", "..x.......x.....",
            "....x.......x...", "......x.......x.", "..x...x...x...x.",
            "x...x...x...x...", "............x...", "x.x.x.x.x.x.x.x.",
            "..x...x...x...x..", "x...............", "..............x.",
            "x.x.x.x.x.x.x.x.", "x...x...x...x..." },
    };

    for (int p = 0; p < numPatterns; ++p)
        for (int r = 0; r < numRows; ++r)
        {
            std::uint32_t mask = 0;
            const char* row = presets[p][r];
            for (int s = 0; s < numSteps && row[s] != '\0'; ++s)
                if (row[s] == 'x')
                    mask |= 1u << s;
            patterns[(size_t) p][(size_t) r].store (mask, std::memory_order_relaxed);
        }
}

//==============================================================================
bool Djdd808Processor::getStep (int pattern, int row, int step) const
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    row = juce::jlimit (0, numRows - 1, row);
    step = juce::jlimit (0, numSteps - 1, step);
    const auto mask = patterns[(size_t) pattern][(size_t) row]
                          .load (std::memory_order_relaxed);
    return (mask & (1u << step)) != 0;
}

void Djdd808Processor::setStep (int pattern, int row, int step, bool on)
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    row = juce::jlimit (0, numRows - 1, row);
    step = juce::jlimit (0, numSteps - 1, step);
    auto& cell = patterns[(size_t) pattern][(size_t) row];
    std::uint32_t expected = cell.load (std::memory_order_relaxed);
    std::uint32_t desired;
    do
    {
        desired = on ? (expected | (1u << step))
                     : (expected & ~(1u << step));
    } while (! cell.compare_exchange_weak (expected, desired,
                                           std::memory_order_relaxed));
}

int Djdd808Processor::currentPattern() const
{
    return juce::jlimit (0, numPatterns - 1,
                         juce::roundToInt (pPattern->load (std::memory_order_relaxed)));
}

bool Djdd808Processor::tomIsConga (int voice) const
{
    if (voice < lt || voice > ht)
        return false;
    const auto* mode = voiceParams[(size_t) voice].mode;
    return mode != nullptr && mode->load (std::memory_order_relaxed) > 0.5f;
}

void Djdd808Processor::randomisePattern (int pattern)
{
    // Groove-flavoured random pattern: kick/snare/hats anchored,
    // percussion sparse, accents on some downbeats.
    juce::Random rng;
    static const float density[numRows] =
        { 0.28f, 0.16f, 0.08f, 0.08f, 0.08f, 0.14f, 0.10f,
          0.08f, 0.30f, 0.08f, 0.05f, 0.10f, 0.45f, 0.22f };
    for (int r = 0; r < numRows; ++r)
        for (int s = 0; s < numSteps; ++s)
        {
            bool on;
            if (r == bd)
                on = (s == 0) || rng.nextFloat() < density[r];
            else if (r == sd || r == cp)
                on = (s == 4 || s == 12) ? rng.nextFloat() < 0.85f
                                         : rng.nextFloat() < 0.05f;
            else if (r == ch)
                on = (s % 2 == 0) ? rng.nextFloat() < 0.85f
                                  : rng.nextFloat() < 0.25f;
            else
                on = rng.nextFloat() < density[r]
                     * (s % 4 == 0 ? 1.3f : 1.0f);
            setStep (pattern, r, s, on);
        }
}

void Djdd808Processor::clearPattern (int pattern)
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    for (int r = 0; r < numRows; ++r)
        patterns[(size_t) pattern][(size_t) r].store (0, std::memory_order_relaxed);
}

//==============================================================================
// State: APVTS tree with a PATTERNS child appended (one comma list
// of row masks per pattern). On load the child is lifted out before
// the APVTS replaces its state.
void Djdd808Processor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::ValueTree patternTree ("PATTERNS");
    for (int p = 0; p < numPatterns; ++p)
    {
        juce::String encoded;
        for (int r = 0; r < numRows; ++r)
        {
            if (r > 0)
                encoded << ",";
            encoded << (int) patterns[(size_t) p][(size_t) r]
                           .load (std::memory_order_relaxed);
        }
        patternTree.setProperty ("pattern" + juce::String (p), encoded, nullptr);
    }
    state.appendChild (patternTree, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void Djdd808Processor::setStateInformation (const void* data, int sizeInBytes)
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
            auto rows = juce::StringArray::fromTokens (encoded, ",", "");
            for (int r = 0; r < juce::jmin (numRows, rows.size()); ++r)
                patterns[(size_t) p][(size_t) r].store (
                    (std::uint32_t) rows[r].getIntValue()
                        & ((1u << numSteps) - 1u),
                    std::memory_order_relaxed);
        }
        state.removeChild (patternTree, nullptr);
    }
    apvts.replaceState (state);
}

//==============================================================================
void Djdd808Processor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    for (auto& v : voices)
        v.reset();
    noiseState = 0x808808u;
    seqMode = SeqMode::none;
    hostResync = true;
    currentStepAtomic.store (-1, std::memory_order_relaxed);
    seqPlayingAtomic.store (false, std::memory_order_relaxed);

    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    smMaster.reset (sr, 0.02);
    smMaster.setCurrentAndTargetValue (pMaster->load() * 0.01f);
}

float Djdd808Processor::nextNoise()
{
    // xorshift32 white noise (the hardware has one shared noise
    // source feeding snare/clap/maracas; so does this).
    std::uint32_t x = noiseState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    noiseState = x;
    return (float) ((double) x / 2147483648.0 - 1.0);
}

bool Djdd808Processor::voiceAudible (int voice) const
{
    bool anySolo = false;
    for (int v = 0; v < numVoices; ++v)
        if (voiceParams[(size_t) v].solo->load (std::memory_order_relaxed) > 0.5f)
            anySolo = true;
    const auto& vp = voiceParams[(size_t) voice];
    // Mute always silences, even a soloed voice (suite-wide law,
    // as in DJDD-SEQ); solo then selects among the unmuted.
    if (vp.mute->load (std::memory_order_relaxed) > 0.5f)
        return false;
    return ! anySolo
        || vp.solo->load (std::memory_order_relaxed) > 0.5f;
}

//==============================================================================
void Djdd808Processor::triggerVoice (int voice, float accent01,
                                     float velocity01, int forceConga,
                                     bool bypassMuteSolo)
{
    if (voice < 0 || voice >= numVoices)
        return;
    if (! bypassMuteSolo && ! voiceAudible (voice))
        return;

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    const auto& vp = voiceParams[(size_t) voice];
    auto& st = voices[(size_t) voice];

    const float level01 = clamp01 (vp.level->load (std::memory_order_relaxed) * 0.01f);
    const float accentAmt = clamp01 (accent01)
                          * clamp01 (pAccentLevel->load (std::memory_order_relaxed) * 0.01f);
    // Accent law from the service notes: ACCENT LEVEL spans
    // 0..10 dB and each voice answers the hotter trigger by its
    // own amount (output volts, unaccented -> full accent):
    // drums/toms/cowbell ~9-11 dB, clap/cymbal/hats ~6 dB,
    // maracas ~4.4 dB. Base 0.42 leaves headroom so a full
    // accent lands near the old peak instead of clipping.
    static const float accentDb[numVoices] =
        { 9.1f, 10.5f, 10.7f, 10.5f, 10.7f, 10.5f, 10.1f,
          6.0f, 4.4f, 10.7f, 6.0f, 6.0f, 6.0f };
    st.gain = std::pow (level01, 1.4f) * 0.42f
            * std::pow (10.0f, accentAmt * accentDb[voice] / 20.0f)
            * (0.35f + 0.65f * clamp01 (velocity01));
    st.bypassMuteSolo = bypassMuteSolo;
    st.chokeGain = 1.0f;
    st.knobA = vp.knobA != nullptr
        ? clamp01 (vp.knobA->load (std::memory_order_relaxed) * 0.01f) : 0.5f;
    st.knobB = vp.knobB != nullptr
        ? clamp01 (vp.knobB->load (std::memory_order_relaxed) * 0.01f) : 0.5f;
    st.conga = forceConga >= 0 ? forceConga != 0 : tomIsConga (voice);
    st.active = true;
    st.choked = false;
    st.age = 0;
    st.env = 1.0f;
    st.env2 = 1.0f;
    st.pitchEnv = 1.0f;
    st.pitchEnv2 = 1.0f;

    switch (voice)
    {
        case bd:
        case lt: case mt: case ht:
        case rs: case cl:
            st.phase[0] = 0.0;
            st.phase[1] = 0.0;
            break;
        case sd:
            st.phase[0] = 0.0;
            st.phase[1] = 0.0;
            setHighPass (st.filterA, 2800.0, 0.7, sr);
            break;
        case cp:
            setBandPass (st.filterA, 1300.0, 1.4, sr);
            setHighPass (st.filterB, 700.0, 0.7, sr);
            break;
        case ma:
            setHighPass (st.filterA, 6500.0, 0.7, sr);
            break;
        case cb:
            setBandPass (st.filterA, 1050.0, 1.1, sr);
            break;
        case cy:
            setBandPass (st.filterA, 3440.0, 1.0, sr);
            setBandPass (st.filterB, 7100.0, 1.0, sr);
            break;
        case oh:
        case ch:
            setBandPass (st.filterA, 7100.0, 1.0, sr);
            break;
        default:
            break;
    }

    // Shared circuits choke, as on the hardware: closed hat
    // chokes open hat (and an open-hat hit takes the shared hat
    // circuit over from a ringing closed hat); rim shot/claves
    // and hand clap/maracas are selector pairs on one circuit
    // each, so either member cuts the other off. (The rows are
    // separate here for reachability; the signal law is not.)
    auto choke = [this] (int v)
    {
        if (voices[(size_t) v].active)
            voices[(size_t) v].choked = true;
    };
    if (voice == ch) choke (oh);
    if (voice == oh) choke (ch);
    if (voice == rs) choke (cl);
    if (voice == cl) choke (rs);
    if (voice == cp) choke (ma);
    if (voice == ma) choke (cp);
}

//==============================================================================
float Djdd808Processor::renderVoice (int voice)
{
    auto& st = voices[(size_t) voice];
    if (! st.active)
        return 0.0f;

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    ++st.age;
    float out = 0.0f;

    auto metalCluster = [&st, sr]
    {
        float sum = 0.0f;
        for (int i = 0; i < 6; ++i)
        {
            sum += squareAt (st.phase[i]);
            advancePhase (st.phase[i], metalFreqs[i], sr);
        }
        return sum * (1.0f / 6.0f);
    };

    switch (voice)
    {
        case bd:
        {
            // Bridged-T ring voiced as a pitched sine: the first
            // ~6 ms sit over an octave up (attack punch), then a
            // slow pitch "sigh" settles to the ~52 Hz fundamental.
            const double freq = 52.0 * (1.0 + 1.9 * (double) st.pitchEnv
                                             + 0.30 * (double) st.pitchEnv2);
            advancePhase (st.phase[0], freq, sr);
            const float body = sineAt (st.phase[0])
                             + 0.12f * st.pitchEnv
                                   * sineAt (std::fmod (st.phase[0] * 2.0, 1.0));
            st.pitchEnv *= decayCoeff (0.006, sr);
            st.pitchEnv2 *= decayCoeff (0.09, sr);

            const double tau = 0.016 * std::pow (0.51 / 0.016, (double) st.knobB); // ~72 ms..2.36 s to -40 dB
            st.env *= decayCoeff (tau, sr);
            st.env2 *= decayCoeff (0.0018, sr); // click
            const float click = nextNoise() * st.env2
                              * (0.12f + 0.85f * st.knobA);

            // TONE is a low-pass over body + click on the hardware.
            const float cutoff = 250.0f * std::pow (28.0f, st.knobA);
            const float x = body * st.env + click * 0.55f;
            st.lpState += (x - st.lpState) * lpCoeff (cutoff, sr);
            out = std::tanh (st.lpState * 1.25f) * 0.95f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case sd:
        {
            // Two shell resonators (~180/330 Hz, TONE shifts both)
            // plus high-passed noise; SNAPPY sets noise level/decay.
            const double f1 = 165.0 + 70.0 * (double) st.knobA;
            const double f2 = 310.0 + 130.0 * (double) st.knobA;
            advancePhase (st.phase[0], f1, sr);
            advancePhase (st.phase[1], f2, sr);
            const float body = (sineAt (st.phase[0]) * 0.70f
                              + sineAt (st.phase[1]) * 0.45f) * st.env;
            st.env *= decayCoeff (0.032, sr);

            const double noiseTau = 0.03 * std::pow (0.14 / 0.03, (double) st.knobB);
            st.env2 *= decayCoeff (noiseTau, sr);
            float noise = st.filterA.process (nextNoise());
            const float bright = 4000.0f + 8000.0f * st.knobA;
            st.lpState += (noise - st.lpState) * lpCoeff (bright, sr);
            noise = st.lpState;
            const float noiseGain = 0.25f + 1.10f * st.knobB;
            out = (body + noise * st.env2 * noiseGain * 0.55f) * 0.80f;
            if (st.env < 0.0004f && st.env2 < 0.0004f)
                st.active = false;
            break;
        }
        case lt: case mt: case ht:
        {
            // Service tuning chart: LT 80-100 Hz (centre 90),
            // MT 120-160 (135), HT 165-220 (185) -- a few
            // semitones of travel, not the old +/-6. Congas keep
            // their voiced centres and share the same relative
            // travel, as they share the knob on the hardware.
            static const double tomLo[3] = { 80.0, 120.0, 165.0 };
            static const double tomHi[3] = { 100.0, 160.0, 220.0 };
            static const double congaBase[3] = { 148.0, 196.0, 262.0 };
            const int idx = voice - lt;
            const double tomFreq = tomLo[idx]
                * std::pow (tomHi[idx] / tomLo[idx], (double) st.knobA);
            const double centre = std::sqrt (tomLo[idx] * tomHi[idx]);
            const double base = st.conga
                ? congaBase[idx] * tomFreq / centre : tomFreq;
            const double freq = base * (1.0 + (st.conga ? 0.18 : 0.35)
                                              * (double) st.pitchEnv);
            advancePhase (st.phase[0], freq, sr);
            float body = sineAt (st.phase[0])
                       + 0.18f * st.pitchEnv
                             * sineAt (std::fmod (st.phase[0] * 2.0, 1.0));
            if (st.conga)
                body += 0.10f * sineAt (std::fmod (st.phase[0] * 3.0, 1.0))
                      * st.env;
            st.pitchEnv *= decayCoeff (0.02, sr);

            const double tau = (st.conga ? 0.075 : 0.11)
                             * (idx == 0 ? 1.25 : idx == 2 ? 0.8 : 1.0);
            st.env *= decayCoeff (tau, sr);
            st.env2 *= decayCoeff (0.008, sr); // stick noise (toms)
            const float stick = st.conga ? 0.0f
                                         : nextNoise() * st.env2 * 0.10f;
            out = (body * st.env + stick) * 0.85f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case rs:
        {
            // ~455 Hz body + ~1667 Hz crack, very short.
            advancePhase (st.phase[0], 455.0, sr);
            advancePhase (st.phase[1], 1667.0, sr);
            st.env *= decayCoeff (0.020, sr);
            st.env2 *= decayCoeff (0.005, sr);
            out = ((sineAt (st.phase[0]) * 0.35f
                  + sineAt (st.phase[1]) * 0.65f) * st.env
                 + nextNoise() * st.env2 * 0.35f) * 0.75f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case cl:
        {
            // Near-pure ~2500 Hz tick.
            advancePhase (st.phase[0], 2500.0, sr);
            st.env *= decayCoeff (0.011, sr);
            st.env2 *= decayCoeff (0.002, sr);
            out = (sineAt (st.phase[0]) * st.env
                 + nextNoise() * st.env2 * 0.25f) * 0.70f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case cp:
        {
            // Band-passed noise under the clap envelope: three
            // ~10 ms bursts, then a longer reverb-like tail.
            const double t = (double) st.age / sr;
            float env;
            if (t < 0.030)
                env = (float) std::exp (-std::fmod (t, 0.010) / 0.004);
            else
                env = 0.0f;
            if (t >= 0.020)
                env = juce::jmax (env,
                                  (float) (0.80 * std::exp (-(t - 0.020) / 0.075)));
            float noise = st.filterA.process (nextNoise());
            noise = st.filterB.process (noise);
            out = noise * env * 1.90f;
            if (t > 0.60)
                st.active = false;
            break;
        }
        case ma:
        {
            // Short bright noise burst, slight attack ramp.
            st.env *= decayCoeff (0.028, sr);
            const float attack = juce::jmin (1.0f,
                (float) ((double) st.age / (0.002 * sr)));
            out = st.filterA.process (nextNoise()) * st.env * attack * 0.85f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case cb:
        {
            // The 540/800 Hz pair from the metallic bank through a
            // band-pass voicing, two-slope decay.
            float sum = squareAt (st.phase[4]) + squareAt (st.phase[5]);
            advancePhase (st.phase[4], metalFreqs[4], sr);
            advancePhase (st.phase[5], metalFreqs[5], sr);
            st.env *= decayCoeff (0.045, sr);
            st.env2 *= decayCoeff (0.28, sr);
            const float amp = 0.65f * st.env + 0.35f * st.env2;
            out = st.filterA.process (sum * 0.5f) * amp * 1.50f;
            if (st.env2 < 0.0004f)
                st.active = false;
            break;
        }
        case cy:
        {
            // Six-square cluster split into the hardware's two
            // band-pass voicings (~3.44 / ~7.1 kHz) plus a top
            // high-pass band; TONE balances low vs high, DECAY
            // sets the ring (high band decays faster).
            const float cluster = metalCluster();
            const double tau = 0.076 * std::pow (0.26 / 0.076, (double) st.knobB); // chart: 350..1200 ms
            st.env *= decayCoeff (tau, sr);
            st.env2 *= decayCoeff (tau * 0.55, sr);
            const float lowBand = st.filterA.process (cluster);
            const float highBand = st.filterB.process (cluster);
            st.lpState += (cluster - st.lpState) * lpCoeff (10500.0, sr);
            const float topBand = cluster - st.lpState;
            const float lowGain = 1.10f - 0.60f * st.knobA;
            const float highGain = 0.50f + 0.90f * st.knobA;
            out = (lowBand * lowGain * st.env
                 + highBand * highGain * st.env2
                 + topBand * 0.45f * st.env2) * 1.60f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case oh:
        case ch:
        {
            // Same cluster, high band + high-pass only. Closed hat
            // is the short envelope and chokes the open hat.
            const float cluster = metalCluster();
            double tau;
            if (st.choked)
                tau = 0.004;
            else if (voice == ch)
                tau = 0.011; // chart: fixed ~50 ms
            else
                tau = 0.020 * std::pow (0.13 / 0.020, (double) st.knobA); // chart: 90..600 ms
            st.env *= decayCoeff (tau, sr);
            const float band = st.filterA.process (cluster);
            st.lpState += (cluster - st.lpState) * lpCoeff (8000.0, sr);
            const float top = cluster - st.lpState;
            out = (band * 0.90f + top * 0.55f) * st.env * 1.35f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        default:
            st.active = false;
            break;
    }

    // Choked shared-circuit voices fade in ~4 ms rather than
    // clicking off (the open hat already shortens its own tau;
    // this covers rim/claves and clap/maracas, whose envelopes
    // are not a single exponential).
    if (st.choked)
    {
        st.chokeGain *= decayCoeff (0.004, sr);
        if (st.chokeGain < 0.0004f)
            st.active = false;
    }
    return out * st.gain * st.chokeGain;
}

//==============================================================================
void Djdd808Processor::triggerStep (int stepIndex)
{
    const int pattern = currentPattern();
    currentStepAtomic.store (stepIndex, std::memory_order_relaxed);
    const float accent01 = getStep (pattern, accentRow, stepIndex) ? 1.0f : 0.0f;
    for (int v = 0; v < numVoices; ++v)
        if (getStep (pattern, v, stepIndex))
            triggerVoice (v, accent01, 1.0f);
}

namespace
{
// GM-ish MIDI trigger map (documented in docs/fidelity-djdd-808.md).
// Returns a Voice index or -1; forceConga set for conga notes.
int voiceForNote (int note, int& forceConga)
{
    using V = Djdd808Processor;
    forceConga = -1;
    switch (note)
    {
        case 35: case 36: return V::bd;
        case 38: case 40: return V::sd;
        case 41: case 43: case 45: return V::lt;
        case 47: case 48: return V::mt;
        case 50: return V::ht;
        case 37: return V::rs;
        case 75: return V::cl;
        case 39: return V::cp;
        case 70: return V::ma;
        case 56: return V::cb;
        case 49: case 51: case 52: case 55: case 57: return V::cy;
        case 46: return V::oh;
        case 42: case 44: return V::ch;
        case 64: forceConga = 1; return V::lt; // low conga
        case 63: forceConga = 1; return V::mt; // open hi conga
        case 62: forceConga = 1; return V::ht; // mute hi conga
        default: return -1;
    }
}
} // namespace

//==============================================================================
void Djdd808Processor::processAudio (juce::AudioBuffer<float>& buffer,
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
        hostResync = true;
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
            auto triggerPpq = [swing01] (std::int64_t step)
            {
                return (double) step * 0.25
                     + ((step & 1) != 0 ? (double) swing01 * 0.25 : 0.0);
            };
            std::int64_t candidate = (std::int64_t) std::floor (hostPpq * 4.0);
            if (triggerPpq (candidate) < hostPpq - 1.0e-9)
                ++candidate;
            nextHostStep = candidate;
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

    // Editor audition (any time; bypasses mute/solo).
    const int preview = previewAtomic.exchange (-1, std::memory_order_relaxed);
    if (preview >= 0)
        triggerVoice (preview, 0.35f, 1.0f, -1, true);

    smMaster.setTargetValue (pMaster->load() * 0.01f);

    auto midiIt = midi.begin();
    const auto midiEnd = midi.end();
    const double internalStepSamples = sr * 60.0 / bpm / 4.0;

    for (int n = 0; n < numSamples; ++n)
    {
        // --- sequencer events due at this sample -------------------
        if (mode == SeqMode::host)
        {
            const double ppq = hostPpq + ppqPerSample * (double) n;
            auto triggerPpq = [swing01] (std::int64_t step)
            {
                return (double) step * 0.25
                     + ((step & 1) != 0 ? (double) swing01 * 0.25 : 0.0);
            };
            while (ppq >= triggerPpq (nextHostStep))
            {
                const int stepIndex = (int) ((nextHostStep % numSteps + numSteps)
                                             % numSteps);
                triggerStep (stepIndex);
                ++nextHostStep;
            }
        }
        else if (mode == SeqMode::internal)
        {
            while ((double) internalPos >= nextInternalStepAt)
            {
                triggerStep (internalStep);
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
                int forceConga = -1;
                const int voice = voiceForNote (message.getNoteNumber(),
                                                forceConga);
                if (voice >= 0)
                {
                    const float velocity = message.getFloatVelocity();
                    // Velocity -> level and accent: soft playing is
                    // quiet and unaccented, hard playing accents.
                    const float accent01 =
                        clamp01 ((velocity - 0.45f) / 0.55f);
                    triggerVoice (voice, accent01, velocity, forceConga);
                }
            }
            else if (message.isController())
            {
                const int cc = message.getControllerNumber();
                if (cc == 120 || cc == 123) // all sound / notes off
                    for (auto& v : voices)
                        v.active = false;
            }
        }

        // --- render one mono mix to every output channel -----------
        float mix = 0.0f;
        for (int v = 0; v < numVoices; ++v)
        {
            // Mute/solo act on the ringing tail too, not just at
            // the trigger: render (envelopes advance) but discard
            // inaudible voices. Editor preview bypasses.
            const float out = renderVoice (v);
            if (voices[(size_t) v].bypassMuteSolo || voiceAudible (v))
                mix += out;
        }
        const float master = std::pow (smMaster.getNextValue(), 1.5f) * 0.9f;
        const float sample = softCeiling (mix * master);
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.getWritePointer (ch)[n] = sample;
    }
}

juce::AudioProcessorEditor* Djdd808Processor::createEditor()
{
    return new Djdd808Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Djdd808Processor();
}
