#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>
#include <cstring>

namespace
{
float clamp01 (float x) { return juce::jlimit (0.0f, 1.0f, x); }

float decayCoeff (double tauSeconds, double sampleRate)
{
    return (float) std::exp (-1.0 / juce::jmax (1.0, tauSeconds * sampleRate));
}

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

void setBandPass (Djdd909Processor::Biquad& f, double freqHz, double q,
                  double sampleRate)
{
    const double w = 2.0 * juce::MathConstants<double>::pi
                   * juce::jlimit (20.0, sampleRate * 0.45, freqHz) / sampleRate;
    const double alpha = std::sin (w) / (2.0 * juce::jmax (0.1, q));
    const double a0 = 1.0 + alpha;
    f.b0 = (float) (alpha / a0);
    f.b1 = 0.0f;
    f.b2 = (float) (-alpha / a0);
    f.a1 = (float) (-2.0 * std::cos (w) / a0);
    f.a2 = (float) ((1.0 - alpha) / a0);
}

void setHighPass (Djdd909Processor::Biquad& f, double freqHz, double q,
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

// Inharmonic square cluster standing in for the hardware's 6-bit
// sampled hats/crash/ride (synthesised -- no Roland samples).
// Higher and denser than the 808's metallic bank: sampled-cymbal
// territory rather than bridged-T ring.
constexpr double metalFreqs[6] = { 1244.0, 1875.0, 2637.0,
                                   3413.0, 4520.0, 5873.0 };

const char* const shortNames[Djdd909Processor::numVoices] =
    { "BD", "SD", "LT", "MT", "HT", "RS", "CP", "CH", "OH", "CR", "RD" };
const char* const longNames[Djdd909Processor::numVoices] =
    { "Bass Drum", "Snare Drum", "Low Tom", "Mid Tom", "Hi Tom",
      "Rim Shot", "Hand Clap", "Closed Hi-Hat", "Open Hi-Hat",
      "Crash", "Ride" };
const char* const voiceIds[Djdd909Processor::numVoices] =
    { "bd", "sd", "lt", "mt", "ht", "rs", "cp", "ch", "oh", "cr", "rd" };
} // namespace

const char* Djdd909Processor::voiceShortName (int voice)
{
    return shortNames[juce::jlimit (0, numVoices - 1, voice)];
}
const char* Djdd909Processor::voiceLongName (int voice)
{
    return longNames[juce::jlimit (0, numVoices - 1, voice)];
}
const char* Djdd909Processor::voiceId (int voice)
{
    return voiceIds[juce::jlimit (0, numVoices - 1, voice)];
}

//==============================================================================
Djdd909Processor::Djdd909Processor()
    : DjddProcessor (BusesProperties()
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     // TODO(parent): placeholder -- the DJDD-909 Gumroad
                     // listing does not exist yet. Replace with the real
                     // Gumroad product ID before release; licence
                     // verification will fail until then (demo serial and
                     // DJDD_LICENSE_BYPASS still work).
                     "b_x9Go39iNQpRZTJD8jTpA==",
                     "DJDD-909",
                     "DJDD-DEMO-909-9C0C")
{
    pSeqOn = apvts.getRawParameterValue ("seqOn");
    pPlay = apvts.getRawParameterValue ("play");
    pBpm = apvts.getRawParameterValue ("bpm");
    pShuffle = apvts.getRawParameterValue ("shuffle");
    pFlamMs = apvts.getRawParameterValue ("flamMs");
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
    voiceParams[bd].knobA = apvts.getRawParameterValue ("bdTune");
    voiceParams[bd].knobB = apvts.getRawParameterValue ("bdAttack");
    voiceParams[bd].knobC = apvts.getRawParameterValue ("bdDecay");
    voiceParams[sd].knobA = apvts.getRawParameterValue ("sdTune");
    voiceParams[sd].knobB = apvts.getRawParameterValue ("sdTone");
    voiceParams[sd].knobC = apvts.getRawParameterValue ("sdSnappy");
    for (int v : { lt, mt, ht })
    {
        const juce::String id (voiceId (v));
        voiceParams[(size_t) v].knobA = apvts.getRawParameterValue (id + "Tune");
        voiceParams[(size_t) v].knobB = apvts.getRawParameterValue (id + "Decay");
    }
    voiceParams[ch].knobA = apvts.getRawParameterValue ("chDecay");
    voiceParams[oh].knobA = apvts.getRawParameterValue ("ohDecay");
    voiceParams[crash].knobA = apvts.getRawParameterValue ("crTune");
    voiceParams[crash].knobB = apvts.getRawParameterValue ("crDecay");
    voiceParams[ride].knobA = apvts.getRawParameterValue ("rdTune");
    voiceParams[ride].knobB = apvts.getRawParameterValue ("rdDecay");

    for (auto& perPattern : velocities)
        for (auto& cell : perPattern)
            cell.store (0xFFFFFFFFu, std::memory_order_relaxed);
    loadPresetPatterns();
}

DjddProcessor::ParameterLayout Djdd909Processor::createParameterLayout()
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

    static const float defaultLevels[numVoices] =
        { 88.0f, 82.0f, 75.0f, 75.0f, 75.0f, 68.0f,
          80.0f, 72.0f, 76.0f, 74.0f, 72.0f };
    for (int v = 0; v < numVoices; ++v)
    {
        const juce::String id (voiceId (v));
        const juce::String name (voiceLongName (v));
        layout.add (pct (id + "Level", name + " Level", defaultLevels[v]));
        layout.add (boolean (id + "Mute", name + " Mute", false));
        layout.add (boolean (id + "Solo", name + " Solo", false));
    }

    // The hardware's voice knobs, where it had them. Crash/ride
    // DECAY is a deliberate addition (hardware: tune only); CH and
    // OH get separate levels (hardware: one shared hi-hat level).
    layout.add (pct ("bdTune", "Bass Drum Tune", 45.0f));
    layout.add (pct ("bdAttack", "Bass Drum Attack", 55.0f));
    layout.add (pct ("bdDecay", "Bass Drum Decay", 55.0f));
    layout.add (pct ("sdTune", "Snare Tune", 50.0f));
    layout.add (pct ("sdTone", "Snare Tone", 55.0f));
    layout.add (pct ("sdSnappy", "Snare Snappy", 60.0f));
    for (int v : { lt, mt, ht })
    {
        const juce::String id (voiceId (v));
        const juce::String name (voiceLongName (v));
        layout.add (pct (id + "Tune", name + " Tune", 50.0f));
        layout.add (pct (id + "Decay", name + " Decay", 50.0f));
    }
    layout.add (pct ("chDecay", "Closed Hi-Hat Decay", 45.0f));
    layout.add (pct ("ohDecay", "Open Hi-Hat Decay", 50.0f));
    layout.add (pct ("crTune", "Crash Tune", 50.0f));
    layout.add (pct ("crDecay", "Crash Decay", 60.0f));
    layout.add (pct ("rdTune", "Ride Tune", 50.0f));
    layout.add (pct ("rdDecay", "Ride Decay", 55.0f));

    layout.add (pct ("accentLevel", "Total Accent", 65.0f));
    layout.add (pct ("master", "Master Volume", 80.0f));
    layout.add (boolean ("seqOn", "Sequencer", true));
    layout.add (boolean ("play", "Play (internal)", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "bpm", 1 }, "Tempo",
        juce::NormalisableRange<float> (37.0f, 290.0f, 0.1f), 124.0f, // hardware tempo range
        juce::AudioParameterFloatAttributes().withLabel ("BPM")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "shuffle", 1 }, "Shuffle",
        juce::NormalisableRange<float> (0.0f, 50.0f, 0.1f), 0.0f, // S7 max ~50% of a 16th
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "flamMs", 1 }, "Flam Interval",
        juce::NormalisableRange<float> (20.0f, 48.0f, 4.0f), 24.0f, // flam types: 20..48 ms in 4 ms steps
        juce::AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "pattern", 1 }, "Pattern",
        juce::StringArray { "A", "B", "C", "D", "E", "F", "G", "H" }, 0));
    return layout;
}

bool Djdd909Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    return mainOut == juce::AudioChannelSet::mono()
        || mainOut == juce::AudioChannelSet::stereo();
}

//==============================================================================
// Preset patterns (house/techno). Rows: BD SD LT MT HT RS CP CH OH
// CR RD AC. 'x' full velocity, 'o' medium, 'g' ghost.
void Djdd909Processor::loadPresetPatterns()
{
    static const char* const presets[numPatterns][numRows] = {
        { // A -- classic house
            "x...x...x...x...", "....x.......x...", "................",
            "................", "...............o", "..o...o...o...o.",
            "....x.......x...", "x.x.x.x.x.x.x.x.", "..x...x...x...x.",
            "x...............", "................", "x...x...x...x..." },
        { // B -- tech house
            "x...x...x...x..o", "....x.......x..g", "..............o.",
            "................", "..........o.....", "..o...o...o...o.",
            "....x.......x...", "x.xxx.x.x.xxx.x.", "..x...x...x...x.",
            "................", "x.x.x.x.x.x.x.x.", "x.......x......." },
        { // C -- driving techno
            "x...x...x...x...", "............x...", "..o.......o.....",
            "............o...", "................", "....o.......o...",
            "....x.......x...", "..x...x...x...x.", "..............x.",
            "x...............", "x.x.x.x.x.x.x.x.", "x...x...x...x..." },
        { // D -- acid house
            "x...x...x...x...", "....x..g....x..g", "..........o.....",
            "............o...", "..............o.", "..o....o..o.....",
            "....x.......x...", "x.xx.xx.x.xx.xx.", "..x...x...x...x.",
            "................", "................", "..x...x...x...x." },
        { // E -- deep house (shuffle it)
            "x......x..x.....", "....x.......x...", "..............o.",
            "..........o.....", "................", "..o...o...o...o.",
            "....x.......x...", "x.x.x.x.x.x.x.x.", "......x.......x.",
            "................", "..o...o...o...o.", "x.......x......." },
        { // F -- hard techno
            "x...x...x...x..x", "....x.......x...", "..x.......x.....",
            "......x.......x.", "..........x.....", "....x.......x...",
            "....x.......x...", "x.x.x.x.x.x.x.x.", "..x...x...x...x.",
            "x...............", "x...x...x...x...", "x.x.x.x.x.x.x.x." },
        { // G -- minimal techno
            "x.......x.......", "............x...", "..o.............",
            "................", "..........o.....", "....o...........",
            "................", "..x...x...x...x.", "..............x.",
            "................", "x.......x.......", "x..............." },
        { // H -- garage / breakbeat house
            "x.....x...x.....", "....x.......x..g", "..............o.",
            "................", "..........o.....", "..o...o...o...o.",
            "....x.......x...", "x.xxx.x.x.xxx.x.", "......x.......x.",
            "................", "..o...o...o...o.", "x...x...x...x..." },
    };
    // Flam rows per pattern (BD SD LT MT HT only; 'f' = flam).
    static const char* const flamPresets[numPatterns][5] = {
        { "................", "................", "................",
          "................", "................" },
        { "................", "............f...", "................",
          "................", "................" },
        { "................", "................", "................",
          "................", "................" },
        { "................", "....f.......f...", "................",
          "................", "................" },
        { "................", "....f.......f...", "..............f.",
          "................", "................" },
        { "x...............", "................", "................",
          "................", "................" },
        { "................", "............f...", "................",
          "................", "................" },
        { "................", "....f.......f...", "................",
          "................", "..........f....." },
    };

    for (int p = 0; p < numPatterns; ++p)
    {
        for (int r = 0; r < numRows; ++r)
        {
            std::uint32_t mask = 0;
            std::uint32_t vel = 0xFFFFFFFFu;
            const char* row = presets[p][r];
            for (int s = 0; s < numSteps && row[s] != '\0'; ++s)
            {
                if (row[s] == 'x' || row[s] == 'o' || row[s] == 'g')
                    mask |= 1u << s;
                const int idx = row[s] == 'o' ? 1 : row[s] == 'g' ? 0 : 3;
                vel = (vel & ~(3u << (2 * s)))
                    | ((std::uint32_t) idx << (2 * s));
            }
            patterns[(size_t) p][(size_t) r].store (mask, std::memory_order_relaxed);
            velocities[(size_t) p][(size_t) r].store (vel, std::memory_order_relaxed);
        }
        for (int v = 0; v < numVoices; ++v)
        {
            std::uint32_t mask = 0;
            if (v < 5)
            {
                const char* row = flamPresets[p][v];
                for (int s = 0; s < numSteps && row[s] != '\0'; ++s)
                    if (row[s] == 'f')
                        mask |= 1u << s;
            }
            flamPatterns[(size_t) p][(size_t) v].store (mask, std::memory_order_relaxed);
        }
    }
}

//==============================================================================
bool Djdd909Processor::getStep (int pattern, int row, int step) const
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    row = juce::jlimit (0, numRows - 1, row);
    step = juce::jlimit (0, numSteps - 1, step);
    return (patterns[(size_t) pattern][(size_t) row]
                .load (std::memory_order_relaxed) & (1u << step)) != 0;
}

void Djdd909Processor::setStep (int pattern, int row, int step, bool on)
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

bool Djdd909Processor::getFlam (int pattern, int voice, int step) const
{
    if (! voiceCanFlam (voice))
        return false;
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    step = juce::jlimit (0, numSteps - 1, step);
    return (flamPatterns[(size_t) pattern][(size_t) voice]
                .load (std::memory_order_relaxed) & (1u << step)) != 0;
}

void Djdd909Processor::setFlam (int pattern, int voice, int step, bool on)
{
    if (! voiceCanFlam (voice))
        return;
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    step = juce::jlimit (0, numSteps - 1, step);
    auto& cell = flamPatterns[(size_t) pattern][(size_t) voice];
    std::uint32_t expected = cell.load (std::memory_order_relaxed);
    std::uint32_t desired;
    do
    {
        desired = on ? (expected | (1u << step))
                     : (expected & ~(1u << step));
    } while (! cell.compare_exchange_weak (expected, desired,
                                           std::memory_order_relaxed));
    if (on)
        setStep (pattern, voice, step, true);
}

int Djdd909Processor::getStepVelocity (int pattern, int row, int step) const
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    row = juce::jlimit (0, numRows - 1, row);
    step = juce::jlimit (0, numSteps - 1, step);
    const auto packed = velocities[(size_t) pattern][(size_t) row]
                            .load (std::memory_order_relaxed);
    return (int) ((packed >> (2 * step)) & 3u);
}

void Djdd909Processor::setStepVelocity (int pattern, int row, int step, int index)
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    row = juce::jlimit (0, numRows - 1, row);
    step = juce::jlimit (0, numSteps - 1, step);
    index = juce::jlimit (0, 3, index);
    auto& cell = velocities[(size_t) pattern][(size_t) row];
    std::uint32_t expected = cell.load (std::memory_order_relaxed);
    std::uint32_t desired;
    do
    {
        desired = (expected & ~(3u << (2 * step)))
                | ((std::uint32_t) index << (2 * step));
    } while (! cell.compare_exchange_weak (expected, desired,
                                           std::memory_order_relaxed));
}

int Djdd909Processor::currentPattern() const
{
    return juce::jlimit (0, numPatterns - 1,
                         juce::roundToInt (pPattern->load (std::memory_order_relaxed)));
}

void Djdd909Processor::randomisePattern (int pattern)
{
    juce::Random rng;
    static const float density[numRows] =
        { 0.30f, 0.14f, 0.07f, 0.07f, 0.07f, 0.16f,
          0.10f, 0.45f, 0.12f, 0.04f, 0.20f, 0.22f };
    for (int r = 0; r < numRows; ++r)
        for (int s = 0; s < numSteps; ++s)
        {
            bool on;
            if (r == bd)
                on = (s % 4 == 0) ? rng.nextFloat() < 0.92f
                                  : rng.nextFloat() < 0.08f;
            else if (r == sd || r == cp)
                on = (s == 4 || s == 12) ? rng.nextFloat() < 0.85f
                                         : rng.nextFloat() < 0.05f;
            else if (r == ch)
                on = (s % 2 == 0) ? rng.nextFloat() < 0.85f
                                  : rng.nextFloat() < 0.30f;
            else if (r == oh)
                on = (s % 4 == 2) ? rng.nextFloat() < 0.80f
                                  : rng.nextFloat() < 0.05f;
            else
                on = rng.nextFloat() < density[r]
                     * (s % 4 == 0 ? 1.3f : 1.0f);
            setStep (pattern, r, s, on);
            setStepVelocity (pattern, r, s,
                             rng.nextFloat() < 0.18f ? 1 : 3);
            if (voiceCanFlam (r))
                setFlam (pattern, r, s, on && rng.nextFloat() < 0.06f);
        }
}

void Djdd909Processor::clearPattern (int pattern)
{
    pattern = juce::jlimit (0, numPatterns - 1, pattern);
    for (int r = 0; r < numRows; ++r)
    {
        patterns[(size_t) pattern][(size_t) r].store (0, std::memory_order_relaxed);
        velocities[(size_t) pattern][(size_t) r].store (0xFFFFFFFFu,
                                                       std::memory_order_relaxed);
    }
    for (int v = 0; v < numVoices; ++v)
        flamPatterns[(size_t) pattern][(size_t) v].store (0, std::memory_order_relaxed);
}

//==============================================================================
void Djdd909Processor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::ValueTree patternTree ("PATTERNS");
    for (int p = 0; p < numPatterns; ++p)
    {
        auto encode = [] (const std::uint32_t* values, int count, bool asSigned)
        {
            juce::String encoded;
            for (int i = 0; i < count; ++i)
            {
                if (i > 0)
                    encoded << ",";
                encoded << (asSigned ? juce::String ((std::int32_t) values[i])
                                     : juce::String ((std::int64_t) values[i]));
            }
            return encoded;
        };
        std::uint32_t rows[numRows], flams[numVoices], vels[numRows];
        for (int r = 0; r < numRows; ++r)
        {
            rows[r] = patterns[(size_t) p][(size_t) r].load (std::memory_order_relaxed);
            vels[r] = velocities[(size_t) p][(size_t) r].load (std::memory_order_relaxed);
        }
        for (int v = 0; v < numVoices; ++v)
            flams[v] = flamPatterns[(size_t) p][(size_t) v].load (std::memory_order_relaxed);
        patternTree.setProperty ("pattern" + juce::String (p),
                                 encode (rows, numRows, false), nullptr);
        patternTree.setProperty ("flam" + juce::String (p),
                                 encode (flams, numVoices, false), nullptr);
        patternTree.setProperty ("vel" + juce::String (p),
                                 encode (vels, numRows, true), nullptr);
    }
    state.appendChild (patternTree, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void Djdd909Processor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml (*xml);
    auto patternTree = state.getChildWithName ("PATTERNS");
    if (patternTree.isValid())
    {
        constexpr std::uint32_t stepMask = (1u << numSteps) - 1u;
        for (int p = 0; p < numPatterns; ++p)
        {
            auto load = [&] (const juce::String& key, int count,
                             std::uint32_t mask, auto& target)
            {
                const auto encoded = patternTree.getProperty (key).toString();
                if (encoded.isEmpty())
                    return;
                auto parts = juce::StringArray::fromTokens (encoded, ",", "");
                for (int i = 0; i < juce::jmin (count, parts.size()); ++i)
                    target[(size_t) p][(size_t) i].store (
                        (std::uint32_t) parts[i].getLargeIntValue() & mask,
                        std::memory_order_relaxed);
            };
            load ("pattern" + juce::String (p), numRows, stepMask, patterns);
            load ("flam" + juce::String (p), numVoices, stepMask, flamPatterns);
            load ("vel" + juce::String (p), numRows, 0xFFFFFFFFu, velocities);
        }
        state.removeChild (patternTree, nullptr);
    }
    apvts.replaceState (state);
}

//==============================================================================
void Djdd909Processor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    for (auto& v : voices)
        v.reset();
    clearPending();
    sampleClock = 0;
    noiseState = 0x909909u;
    seqMode = SeqMode::none;
    hostResync = true;
    currentStepAtomic.store (-1, std::memory_order_relaxed);
    seqPlayingAtomic.store (false, std::memory_order_relaxed);
    const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    smMaster.reset (sr, 0.02);
    smMaster.setCurrentAndTargetValue (pMaster->load() * 0.01f);
}

float Djdd909Processor::nextNoise()
{
    std::uint32_t x = noiseState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    noiseState = x;
    return (float) ((double) x / 2147483648.0 - 1.0);
}

bool Djdd909Processor::voiceAudible (int voice) const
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
void Djdd909Processor::triggerVoice (int voice, float accent01,
                                     float velocity01, bool bypassMuteSolo)
{
    if (voice < 0 || voice >= numVoices)
        return;
    if (! bypassMuteSolo && ! voiceAudible (voice))
        return;

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    const auto& vp = voiceParams[(size_t) voice];
    auto& st = voices[(size_t) voice];

    const float level01 = clamp01 (vp.level->load (std::memory_order_relaxed) * 0.01f);
    st.accentAmt = clamp01 (accent01)
                 * clamp01 (pAccentLevel->load (std::memory_order_relaxed) * 0.01f);
    st.gain = std::pow (level01, 1.4f)
            * (0.70f + 0.55f * st.accentAmt)
            * (0.30f + 0.70f * clamp01 (velocity01));
    st.bypassMuteSolo = bypassMuteSolo;
    auto knob = [] (std::atomic<float>* p)
    {
        return p != nullptr ? clamp01 (p->load (std::memory_order_relaxed) * 0.01f)
                            : 0.5f;
    };
    st.knobA = knob (vp.knobA);
    st.knobB = knob (vp.knobB);
    st.knobC = knob (vp.knobC);
    st.active = true;
    st.choked = false;
    st.age = 0;
    st.env = 1.0f;
    st.env2 = 1.0f;
    st.pitchEnv = 1.0f;
    st.pitchEnv2 = 1.0f;

    switch (voice)
    {
        case bd: case lt: case mt: case ht: case rs:
            st.phase[0] = 0.0;
            st.phase[1] = 0.0;
            break;
        case sd:
            st.phase[0] = 0.0;
            st.phase[1] = 0.0;
            // TONE moves the noise high-pass corner.
            setHighPass (st.filterA, 1600.0 + 3200.0 * (double) st.knobB,
                         0.7, sr);
            break;
        case cp:
            setBandPass (st.filterA, 1250.0, 1.2, sr);
            setHighPass (st.filterB, 800.0, 0.7, sr);
            break;
        case ch: case oh:
            setHighPass (st.filterA, 7200.0, 0.7, sr);
            setBandPass (st.filterB, 9800.0, 0.9, sr);
            break;
        case crash:
            setHighPass (st.filterA, 5600.0, 0.7, sr);
            setBandPass (st.filterB, 8200.0, 0.8, sr);
            break;
        case ride:
            setHighPass (st.filterA, 6200.0, 0.7, sr);
            setBandPass (st.filterB, 7400.0, 1.1, sr);
            break;
        default:
            break;
    }
    // Metallic voices keep free-running cluster phases (variation
    // between hits). The hats share one channel on the hardware
    // and cut each other: closed chokes open, and an open hit
    // takes the channel over from a ringing closed hat.
    if (voice == ch && voices[oh].active)
        voices[oh].choked = true;
    if (voice == oh && voices[ch].active)
        voices[ch].choked = true;
}

//==============================================================================
float Djdd909Processor::renderVoice (int voice)
{
    auto& st = voices[(size_t) voice];
    if (! st.active)
        return 0.0f;

    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    ++st.age;
    float out = 0.0f;
    const float accentStretch = 1.0f + 0.35f * st.accentAmt;

    auto metalCluster = [&st, sr] (double tuneScale)
    {
        float sum = 0.0f;
        for (int i = 0; i < 6; ++i)
        {
            sum += squareAt (st.phase[i]);
            advancePhase (st.phase[i], metalFreqs[i] * tuneScale, sr);
        }
        return sum * (1.0f / 6.0f);
    };

    switch (voice)
    {
        case bd:
        {
            // Punchier than the 808: higher tune range, faster and
            // deeper pitch drop, ATTACK click, saturated body.
            const double base = 38.0 * std::pow (2.0, (double) st.knobA);
            const double freq = base * (1.0 + 2.4 * (double) st.pitchEnv
                                             + 0.35 * (double) st.pitchEnv2);
            advancePhase (st.phase[0], freq, sr);
            const float body = sineAt (st.phase[0])
                             + 0.28f * st.pitchEnv
                                   * sineAt (std::fmod (st.phase[0] * 2.0, 1.0));
            st.pitchEnv *= decayCoeff (0.0045, sr);
            st.pitchEnv2 *= decayCoeff (0.055, sr);
            const double tau = 0.035 * std::pow (14.0, (double) st.knobC)
                             * (double) accentStretch;
            st.env *= decayCoeff (tau, sr);
            st.env2 *= decayCoeff (0.0028, sr); // attack click
            const float noise = nextNoise();
            st.lpState += (noise - st.lpState) * lpCoeff (1800.0, sr);
            const float click = (noise - st.lpState) * st.env2
                              * (0.08f + 1.15f * st.knobB);
            out = std::tanh ((body * st.env + click * 0.6f) * 1.45f) * 0.92f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case sd:
        {
            // TUNE: shell pitch. TONE: noise brightness. SNAPPY:
            // wire-noise level and length. Brighter, noisier and
            // shorter-bodied than the 808 snare.
            const double f1 = 170.0 * std::pow (1.6, (double) st.knobA);
            advancePhase (st.phase[0], f1, sr);
            advancePhase (st.phase[1], f1 * 1.83, sr);
            const float body = (sineAt (st.phase[0]) * 0.72f
                              + sineAt (st.phase[1]) * 0.42f) * st.env;
            st.env *= decayCoeff (0.040 * (double) accentStretch, sr);
            const double noiseTau = 0.028 * std::pow (6.5, (double) st.knobC);
            st.env2 *= decayCoeff (noiseTau, sr);
            float noise = st.filterA.process (nextNoise());
            const float bright = 3600.0f + 9000.0f * st.knobB;
            st.lpState += (noise - st.lpState) * lpCoeff (bright, sr);
            const float noiseGain = 0.18f + 1.25f * st.knobC;
            out = (body + st.lpState * st.env2 * noiseGain * 0.62f) * 0.82f;
            if (st.env < 0.0004f && st.env2 < 0.0004f)
                st.active = false;
            break;
        }
        case lt: case mt: case ht:
        {
            static const double tomBase[3] = { 118.0, 152.0, 198.0 };
            const int idx = voice - lt;
            const double semis = ((double) st.knobA - 0.5) * 14.0;
            const double base = tomBase[idx] * std::pow (2.0, semis / 12.0);
            const double freq = base * (1.0 + 0.55 * (double) st.pitchEnv);
            advancePhase (st.phase[0], freq, sr);
            const float body = sineAt (st.phase[0])
                             + 0.22f * st.pitchEnv
                                   * sineAt (std::fmod (st.phase[0] * 2.0, 1.0));
            st.pitchEnv *= decayCoeff (0.014, sr);
            const double tau = 0.045 * std::pow (9.0, (double) st.knobB)
                             * (idx == 0 ? 1.2 : idx == 2 ? 0.85 : 1.0)
                             * (double) accentStretch;
            st.env *= decayCoeff (tau, sr);
            st.env2 *= decayCoeff (0.006, sr);
            out = (body * st.env + nextNoise() * st.env2 * 0.14f) * 0.88f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case rs:
        {
            advancePhase (st.phase[0], 840.0, sr);
            advancePhase (st.phase[1], 1667.0, sr);
            st.env *= decayCoeff (0.016, sr);
            st.env2 *= decayCoeff (0.004, sr);
            out = ((sineAt (st.phase[0]) * 0.30f
                  + sineAt (st.phase[1]) * 0.70f) * st.env
                 + nextNoise() * st.env2 * 0.40f) * 0.78f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case cp:
        {
            const double t = (double) st.age / sr;
            float env;
            if (t < 0.030)
                env = (float) std::exp (-std::fmod (t, 0.010) / 0.0035);
            else
                env = 0.0f;
            if (t >= 0.020)
                env = juce::jmax (env,
                                  (float) (0.85 * std::exp (-(t - 0.020) / 0.11)));
            float noise = st.filterA.process (nextNoise());
            noise = st.filterB.process (noise);
            out = noise * env * 2.0f;
            if (t > 0.80)
                st.active = false;
            break;
        }
        case ch:
        case oh:
        {
            const float cluster = metalCluster (1.0);
            double tau;
            if (st.choked)
                tau = 0.004;
            else if (voice == ch)
                tau = 0.006 * std::pow (10.0, (double) st.knobA);
            else
                tau = 0.040 * std::pow (12.0, (double) st.knobA)
                    * (double) accentStretch;
            st.env *= decayCoeff (tau, sr);
            st.env2 *= decayCoeff (tau * 0.45, sr);
            const float hp = st.filterA.process (cluster);
            const float band = st.filterB.process (cluster);
            const float noise = st.filterA.process (nextNoise() * 0.35f);
            out = (hp * 0.85f * st.env + band * 0.55f * st.env2
                 + noise * 0.30f * st.env2) * 1.25f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case crash:
        {
            const double tuneScale = 0.80 * std::pow (1.55, (double) st.knobA);
            const float cluster = metalCluster (tuneScale);
            const double tau = 0.25 * std::pow (10.0, (double) st.knobB)
                             * (double) accentStretch;
            st.env *= decayCoeff (tau, sr);
            st.env2 *= decayCoeff (tau * 0.35, sr);
            const float hp = st.filterA.process (cluster);
            const float band = st.filterB.process (cluster);
            const float noise = st.filterA.process (nextNoise() * 0.5f);
            out = (hp * 0.80f * st.env + band * 0.60f * st.env2
                 + noise * 0.45f * st.env) * 1.15f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        case ride:
        {
            // Tonal ping partial over a quieter metallic wash.
            const double tuneScale = 0.80 * std::pow (1.55, (double) st.knobA);
            const float cluster = metalCluster (tuneScale);
            advancePhase (st.phase[0], 843.0 * tuneScale, sr);
            const double tau = 0.18 * std::pow (9.0, (double) st.knobB)
                             * (double) accentStretch;
            st.env *= decayCoeff (tau, sr);
            st.env2 *= decayCoeff (tau * 0.30, sr);
            const float hp = st.filterA.process (cluster);
            const float band = st.filterB.process (cluster);
            const float ping = sineAt (st.phase[0]) * st.env2 * 0.35f;
            out = (hp * 0.55f * st.env + band * 0.70f * st.env2
                 + ping) * 1.10f;
            if (st.env < 0.0004f)
                st.active = false;
            break;
        }
        default:
            st.active = false;
            break;
    }
    return out * st.gain;
}

//==============================================================================
void Djdd909Processor::enqueue (std::int64_t due, int voice, float accent,
                                float velocity, int stepMarker)
{
    for (auto& e : pending)
        if (! e.active)
        {
            e.due = due;
            e.voice = voice;
            e.accent = accent;
            e.velocity = velocity;
            e.stepMarker = stepMarker;
            e.active = true;
            return;
        }
    // Ring full (should not happen): drop rather than allocate.
}

void Djdd909Processor::processPending()
{
    for (auto& e : pending)
        if (e.active && e.due <= sampleClock)
        {
            e.active = false;
            if (e.stepMarker >= 0)
                currentStepAtomic.store (e.stepMarker,
                                         std::memory_order_relaxed);
            else if (e.voice >= 0)
                triggerVoice (e.voice, e.accent, e.velocity);
        }
}

void Djdd909Processor::clearPending()
{
    for (auto& e : pending)
        e.active = false;
}

bool Djdd909Processor::patternHasFlam (int pattern) const
{
    for (int v = 0; v < numVoices; ++v)
        if (flamPatterns[(size_t) pattern][(size_t) v]
                .load (std::memory_order_relaxed) != 0)
            return true;
    return false;
}

void Djdd909Processor::scheduleStep (int stepIndex,
                                     std::int64_t mainDelaySamples,
                                     std::int64_t flamSamples)
{
    const int pattern = currentPattern();
    const float accent01 = getStep (pattern, accentRow, stepIndex) ? 1.0f : 0.0f;
    enqueue (sampleClock + mainDelaySamples, -1, 0.0f, 1.0f, stepIndex);
    for (int v = 0; v < numVoices; ++v)
    {
        if (! getStep (pattern, v, stepIndex))
            continue;
        const float velocity = stepVelocityLevel (
            getStepVelocity (pattern, v, stepIndex));
        if (getFlam (pattern, v, stepIndex))
        {
            // Grace hit before the grid, main hit on it.
            const auto graceDue = juce::jmax (
                sampleClock,
                sampleClock + mainDelaySamples - flamSamples);
            enqueue (graceDue, v, accent01 * 0.4f, velocity * 0.45f);
        }
        enqueue (sampleClock + mainDelaySamples, v, accent01, velocity);
    }
}

namespace
{
// GM-ish MIDI trigger map (the hardware's own note assignments,
// documented in docs/fidelity-djdd-909.md).
int voiceForNote (int note)
{
    using V = Djdd909Processor;
    switch (note)
    {
        case 35: case 36: return V::bd;
        case 37: return V::rs;
        case 38: case 40: return V::sd;
        case 39: return V::cp;
        case 41: case 43: return V::lt;
        case 42: case 44: return V::ch;
        case 45: case 47: return V::mt;
        case 46: return V::oh;
        case 48: case 50: return V::ht;
        case 49: case 57: return V::crash;
        case 51: case 59: return V::ride;
        default: return -1;
    }
}
} // namespace

//==============================================================================
void Djdd909Processor::processAudio (juce::AudioBuffer<float>& buffer,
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
    const float shuffle01 = juce::jlimit (0.0f, 0.5f, pShuffle->load() * 0.01f);
    const std::int64_t flamSamples = (std::int64_t) std::llround (
        juce::jlimit (20.0f, 48.0f, pFlamMs->load()) * 0.001 * sr);
    const bool flamLookahead = patternHasFlam (currentPattern());
    const std::int64_t lookaheadSamples = flamLookahead ? flamSamples : 0;

    bool hostPlaying = false;
    bool hostHasPpq = false;
    double hostPpq = 0.0;
    double bpm = juce::jlimit (37.0, 290.0, (double) pBpm->load());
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
        clearPending();
        if (mode == SeqMode::none)
            currentStepAtomic.store (-1, std::memory_order_relaxed);
        seqMode = mode;
    }
    seqPlayingAtomic.store (mode != SeqMode::none, std::memory_order_relaxed);

    const double ppqPerSample = bpm / (60.0 * sr);
    const double lookaheadPpq = (double) lookaheadSamples * ppqPerSample;
    if (mode == SeqMode::host && hostHasPpq)
    {
        if (hostResync || hostPpq < lastHostPpq - 0.01
            || hostPpq > lastHostPpq + 1.0)
        {
            auto triggerPpq = [shuffle01] (std::int64_t step)
            {
                return (double) step * 0.25
                     + ((step & 1) != 0 ? (double) shuffle01 * 0.25 : 0.0);
            };
            std::int64_t candidate = (std::int64_t) std::floor (hostPpq * 4.0);
            if (triggerPpq (candidate) < hostPpq - 1.0e-9)
                ++candidate;
            nextHostStep = candidate;
            hostResync = false;
            clearPending();
        }
    }
    else if (mode == SeqMode::host && ! hostHasPpq)
    {
        mode = SeqMode::internal;
        if (seqMode != SeqMode::internal)
        {
            internalPos = 0;
            nextInternalStepAt = 0.0;
            internalStep = 0;
            clearPending();
            seqMode = SeqMode::internal;
        }
    }
    if (mode == SeqMode::host)
        lastHostPpq = hostPpq + ppqPerSample * (double) numSamples;

    const int preview = previewAtomic.exchange (-1, std::memory_order_relaxed);
    if (preview >= 0)
        triggerVoice (preview, 0.35f, 1.0f, true);

    smMaster.setTargetValue (pMaster->load() * 0.01f);

    auto midiIt = midi.begin();
    const auto midiEnd = midi.end();
    const double internalStepSamples = sr * 60.0 / bpm / 4.0;

    for (int n = 0; n < numSamples; ++n)
    {
        if (mode == SeqMode::host)
        {
            const double ppq = hostPpq + ppqPerSample * (double) n;
            auto triggerPpq = [shuffle01] (std::int64_t step)
            {
                return (double) step * 0.25
                     + ((step & 1) != 0 ? (double) shuffle01 * 0.25 : 0.0);
            };
            while (ppq >= triggerPpq (nextHostStep) - lookaheadPpq)
            {
                const int stepIndex = (int) ((nextHostStep % numSteps + numSteps)
                                             % numSteps);
                // Main hits land on the grid: delay by however far
                // ahead of the grid we are scheduling (the flam
                // lookahead, less any sub-sample overshoot).
                const double aheadPpq = triggerPpq (nextHostStep) - ppq;
                const auto mainDelay = (std::int64_t) std::llround (
                    juce::jmax (0.0, aheadPpq / ppqPerSample));
                scheduleStep (stepIndex, mainDelay, flamSamples);
                ++nextHostStep;
            }
        }
        else if (mode == SeqMode::internal)
        {
            while ((double) internalPos
                   >= nextInternalStepAt - (double) lookaheadSamples)
            {
                const auto mainDelay = (std::int64_t) std::llround (
                    juce::jmax (0.0, nextInternalStepAt - (double) internalPos));
                scheduleStep (internalStep, mainDelay, flamSamples);
                const double interval = internalStepSamples
                    * ((internalStep & 1) == 0 ? 1.0 + (double) shuffle01
                                               : 1.0 - (double) shuffle01);
                nextInternalStepAt += interval;
                internalStep = (internalStep + 1) % numSteps;
            }
            ++internalPos;
        }

        while (midiIt != midiEnd && (*midiIt).samplePosition <= n)
        {
            const auto message = (*midiIt).getMessage();
            ++midiIt;
            if (message.isNoteOn())
            {
                const int voice = voiceForNote (message.getNoteNumber());
                if (voice >= 0)
                {
                    const float velocity = message.getFloatVelocity();
                    const float accent01 =
                        clamp01 ((velocity - 0.45f) / 0.55f);
                    triggerVoice (voice, accent01, velocity);
                }
            }
            else if (message.isController())
            {
                const int cc = message.getControllerNumber();
                if (cc == 120 || cc == 123)
                {
                    for (auto& v : voices)
                        v.active = false;
                    clearPending();
                }
            }
        }

        processPending();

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
        ++sampleClock;
    }
}

juce::AudioProcessorEditor* Djdd909Processor::createEditor()
{
    return new Djdd909Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Djdd909Processor();
}
