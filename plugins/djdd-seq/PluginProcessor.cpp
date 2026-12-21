#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FactoryPatterns.h"

#include <cmath>

namespace
{
const char* const trackNames[DjddSeqProcessor::numTracks] =
    { "Kick", "Clap", "Closed Hat", "Open Hat", "Ride",
      "Snare", "Perc 1", "Perc 2", "Bass Stab", "Vocal Chop" };
const char* const trackIds[DjddSeqProcessor::numTracks] =
    { "kick", "clap", "closedHat", "openHat", "ride",
      "snare", "perc1", "perc2", "bassStab", "vocalChop" };
// GM drum map: kick 36, clap 39, closed hat 42, open hat 46, ride 51,
// snare 38, perc 37/40, bass stab 45 (low tom), vocal chop 47.
constexpr int trackNotes[DjddSeqProcessor::numTracks] =
    { 36, 39, 42, 46, 51, 38, 37, 40, 45, 47 };
constexpr int lengthChoices[4] = { 4, 8, 12, 16 };
constexpr int resolutionChoices[3] = { 2, 4, 8 }; // steps per quarter

float clamp01 (float x) { return juce::jlimit (0.0f, 1.0f, x); }

float onePoleCoeff (double freqHz, double sampleRate)
{
    const double f = juce::jlimit (10.0, sampleRate * 0.45, freqHz);
    return (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi
                                    * f / sampleRate));
}
} // namespace

const char* DjddSeqProcessor::trackName (int t)
{
    return trackNames[juce::jlimit (0, numTracks - 1, t)];
}
const char* DjddSeqProcessor::trackId (int t)
{
    return trackIds[juce::jlimit (0, numTracks - 1, t)];
}
int DjddSeqProcessor::trackMidiNote (int t)
{
    return trackNotes[juce::jlimit (0, numTracks - 1, t)];
}

//==============================================================================
DjddSeqProcessor::DjddSeqProcessor()
    : DjddProcessor (BusesProperties()
                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                     createParameterLayout(),
                     // Placeholder: no Gumroad listing exists yet (and
                     // none is to be created for this build). Replace
                     // with the real product ID before release; the
                     // demo serial and DJDD_LICENSE_BYPASS still work.
                     "VVZx1Sec4hEaoTFKFa9JVA==",
                     "DJDD-SEQ",
                     "DJDD-DEMO-SEQ-7S3Q")
{
    formatManager.registerBasicFormats();

    pPlay = apvts.getRawParameterValue ("play");
    pBpm = apvts.getRawParameterValue ("bpm");
    pSwing = apvts.getRawParameterValue ("swing");
    pMaster = apvts.getRawParameterValue ("master");
    pLength = apvts.getRawParameterValue ("length");
    pResolution = apvts.getRawParameterValue ("resolution");
    pDensity = apvts.getRawParameterValue ("density");
    pHumanize = apvts.getRawParameterValue ("humanize");

    for (int t = 0; t < numTracks; ++t)
    {
        const juce::String id (trackId (t));
        auto& tp = trackParams[(size_t) t];
        tp.mute = apvts.getRawParameterValue (id + "Mute");
        tp.solo = apvts.getRawParameterValue (id + "Solo");
        tp.rev = apvts.getRawParameterValue (id + "Rev");
        tp.choke = apvts.getRawParameterValue (id + "Choke");
        tp.tone = apvts.getRawParameterValue (id + "Tone");
        tp.decay = apvts.getRawParameterValue (id + "Decay");
        tp.sat = apvts.getRawParameterValue (id + "Sat");
        tp.drive = apvts.getRawParameterValue (id + "Drive");
        tp.crush = apvts.getRawParameterValue (id + "Crush");
        tp.filter = apvts.getRawParameterValue (id + "Filter");
        tp.echo = apvts.getRawParameterValue (id + "Echo");
        tp.delay = apvts.getRawParameterValue (id + "Delay");
        tp.reverb = apvts.getRawParameterValue (id + "Reverb");
        tp.thresh = apvts.getRawParameterValue (id + "Thresh");
        tp.ratio = apvts.getRawParameterValue (id + "Ratio");
        tp.attack = apvts.getRawParameterValue (id + "Attack");
        tp.release = apvts.getRawParameterValue (id + "Release");
        tp.vol = apvts.getRawParameterValue (id + "Vol");
        tp.pan = apvts.getRawParameterValue (id + "Pan");
    }

    for (auto& byTrack : steps)
        for (auto& byStep : byTrack)
            for (auto& s : byStep)
                s.store (100u << 8); // off, probability 100
    for (auto& c : chainOrder)
        c.store (-1);

    // Default state mirrors the approved mockup: chain A + B, editing
    // B, track 1 expanded in the editor. A = Berlin Warehouse 01,
    // B = Warehouse Rumble 01 (both factory techno patterns); tempo
    // and swing are then set to the mockup's 128.0 / 12%.
    int berlin = -1, rumble = -1;
    for (int i = 0; i < djdd_seq_factory::numPatterns; ++i)
    {
        const juce::String n (djdd_seq_factory::patterns[i].name);
        if (n == "Berlin Warehouse 01") berlin = i;
        if (n == "Warehouse Rumble 01") rumble = i;
    }
    if (berlin >= 0) loadFactoryPattern (berlin, 0);
    if (rumble >= 0) loadFactoryPattern (rumble, 1);
    setChain ({ 0, 1 });
    setEditPattern (1);
    patternName = "TECHNO - WAREHOUSE RUMBLE 01";
    setParameterValue ("bpm", 128.0f);
    setParameterValue ("swing", 12.0f);
}

DjddProcessor::ParameterLayout DjddSeqProcessor::createParameterLayout()
{
    ParameterLayout layout;
    auto pct = [] (const juce::String& id, const juce::String& name, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.01f), def);
    };
    auto db = [] (const juce::String& id, const juce::String& name,
                  float lo, float hi, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name,
            juce::NormalisableRange<float> (lo, hi, 0.01f), def,
            juce::AudioParameterFloatAttributes().withLabel ("dB"));
    };
    auto boolean = [] (const juce::String& id, const juce::String& name, bool def)
    {
        return std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { id, 1 }, name, def);
    };

    for (int t = 0; t < numTracks; ++t)
    {
        const juce::String id (trackId (t));
        const juce::String name (trackName (t));
        layout.add (boolean (id + "Mute", name + " Mute", false));
        layout.add (boolean (id + "Solo", name + " Solo", false));
        layout.add (boolean (id + "Rev", name + " Reverse", false));
        // Closed/open hat choke each other by default (group 1),
        // the standard drum-machine law; other tracks start free.
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { id + "Choke", 1 }, name + " Choke Group",
            juce::StringArray { "Off", "1", "2", "3", "4" },
            (t == 2 || t == 3) ? 1 : 0));
        layout.add (pct (id + "Tone", name + " Tone", 55.0f));
        layout.add (pct (id + "Decay", name + " Decay", 70.0f));
        layout.add (pct (id + "Sat", name + " Saturation", 10.0f));
        layout.add (pct (id + "Drive", name + " Drive", 0.0f));
        layout.add (pct (id + "Crush", name + " Crush", 0.0f));
        layout.add (pct (id + "Filter", name + " Filter", 100.0f));
        layout.add (pct (id + "Echo", name + " Echo Send", 0.0f));
        layout.add (pct (id + "Delay", name + " Delay Send", 0.0f));
        layout.add (pct (id + "Reverb", name + " Reverb Send", 0.0f));
        layout.add (db (id + "Thresh", name + " Comp Threshold", -48.0f, 0.0f, -18.0f));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id + "Ratio", 1 }, name + " Comp Ratio",
            juce::NormalisableRange<float> (1.0f, 20.0f, 0.01f), 4.0f));
        layout.add (pct (id + "Attack", name + " Comp Attack", 20.0f));
        layout.add (pct (id + "Release", name + " Comp Release", 40.0f));
        layout.add (db (id + "Vol", name + " Volume", -36.0f, 6.0f, -2.0f));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id + "Pan", 1 }, name + " Pan",
            juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f));
    }

    layout.add (boolean ("play", "Play (internal)", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "bpm", 1 }, "Tempo",
        juce::NormalisableRange<float> (60.0f, 200.0f, 0.1f), 128.0f,
        juce::AudioParameterFloatAttributes().withLabel ("BPM")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "swing", 1 }, "Swing",
        juce::NormalisableRange<float> (0.0f, 50.0f, 0.1f), 12.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (db ("master", "Master Volume", -36.0f, 6.0f, -3.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "length", 1 }, "Pattern Length",
        juce::StringArray { "4 Steps", "8 Steps", "12 Steps", "16 Steps" }, 3));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "resolution", 1 }, "Step Resolution",
        juce::StringArray { "1/8", "1/16", "1/32" }, 1));
    layout.add (pct ("density", "Randomize Density", 55.0f));
    layout.add (pct ("humanize", "Humanize", 25.0f));
    return layout;
}

bool DjddSeqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    return mainOut == juce::AudioChannelSet::mono()
        || mainOut == juce::AudioChannelSet::stereo();
}

void DjddSeqProcessor::setParameterValue (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

//==============================================================================
// Pattern data
int DjddSeqProcessor::getStepValue (int pattern, int track, int step) const
{
    return (int) (steps[(size_t) pattern][(size_t) track][(size_t) step].load() & 0xffu);
}
int DjddSeqProcessor::getStepProbability (int pattern, int track, int step) const
{
    return (int) ((steps[(size_t) pattern][(size_t) track][(size_t) step].load() >> 8) & 0xffu);
}
void DjddSeqProcessor::setStep (int pattern, int track, int step, int value, int probability)
{
    steps[(size_t) pattern][(size_t) track][(size_t) step].store (
        (std::uint32_t) juce::jlimit (0, 2, value)
        | ((std::uint32_t) juce::jlimit (0, 100, probability) << 8));
}
void DjddSeqProcessor::clearPattern (int pattern)
{
    for (int t = 0; t < numTracks; ++t)
        for (int s = 0; s < numSteps; ++s)
            setStep (pattern, t, s, 0, 100);
}
void DjddSeqProcessor::randomizePattern (int pattern, float density01, float humanize01)
{
    juce::Random rng;
    // Kick stays four-on-the-floor-ish at any density; other tracks
    // scale with density, downbeats favoured. Humanize turns some
    // hits into probability steps and scatters accents.
    static const float trackWeight[numTracks] =
        { 0.30f, 0.16f, 0.55f, 0.22f, 0.30f, 0.16f, 0.35f, 0.35f, 0.30f, 0.12f };
    for (int t = 0; t < numTracks; ++t)
    {
        for (int s = 0; s < numSteps; ++s)
        {
            float p = density01 * trackWeight[t] * 1.6f;
            if (s % 4 == 0) p *= 1.5f;
            if (t == 0 && s % 4 == 0) p = juce::jmax (p, 0.9f);
            if ((t == 1 || t == 5) && (s == 4 || s == 12)) p = juce::jmax (p, density01);
            if (rng.nextFloat() < juce::jmin (1.0f, p))
            {
                const bool accent = s % 4 == 0 || rng.nextFloat() < 0.25f * (1.0f - humanize01 * 0.5f);
                const int prob = rng.nextFloat() < humanize01 * 0.5f
                                     ? 50 + rng.nextInt (51) : 100;
                setStep (pattern, t, s, accent ? 2 : 1, prob);
            }
            else
            {
                setStep (pattern, t, s, 0, 100);
            }
        }
    }
}
juce::String DjddSeqProcessor::loadFactoryPattern (int factoryIndex, int slot)
{
    if (factoryIndex < 0 || factoryIndex >= djdd_seq_factory::numPatterns)
        return {};
    const auto& fp = djdd_seq_factory::patterns[factoryIndex];
    for (int t = 0; t < numTracks; ++t)
        for (int s = 0; s < numSteps; ++s)
        {
            const char c = fp.tracks[t][s];
            setStep (slot, t, s, c == 'X' ? 2 : c == 'x' ? 1 : 0, 100);
        }
    patternName = (juce::String (fp.category) + " - " + fp.name).toUpperCase();
    setParameterValue ("bpm", (float) fp.bpm);
    // Factory swing: 50 = straight, 66 = triplet feel. Our swing is
    // the odd-step delay as % of one step: (swing - 50) * 2.
    setParameterValue ("swing", (float) juce::jlimit (0, 50, (fp.swing - 50) * 2));
    return patternName;
}

std::vector<int> DjddSeqProcessor::getChain() const
{
    std::vector<int> out;
    const int n = juce::jlimit (0, numPatterns, chainCount.load());
    for (int i = 0; i < n; ++i)
    {
        const int v = chainOrder[(size_t) i].load();
        if (v >= 0 && v < numPatterns)
            out.push_back (v);
    }
    return out;
}
void DjddSeqProcessor::setChain (const std::vector<int>& chain)
{
    int n = 0;
    for (int v : chain)
    {
        if (v < 0 || v >= numPatterns || n >= numPatterns)
            continue;
        bool dup = false;
        for (int i = 0; i < n; ++i)
            dup = dup || chainOrder[(size_t) i].load() == v;
        if (! dup)
            chainOrder[(size_t) n++].store (v);
    }
    chainCount.store (n);
}

//==============================================================================
// Samples
bool DjddSeqProcessor::loadSampleFile (int track, const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;
    auto data = std::make_shared<SampleData>();
    const int len = (int) juce::jmin<std::int64_t> (reader->lengthInSamples,
                                                    (std::int64_t) reader->sampleRate * 60);
    data->buffer.setSize (juce::jmin (2, (int) reader->numChannels), len);
    reader->read (&data->buffer, 0, len, 0, true, true);
    data->sampleRate = reader->sampleRate;
    data->name = file.getFileName();
    data->path = file.getFullPathName();
    const juce::SpinLock::ScopedLockType lock (sampleLock);
    samples[(size_t) track] = data;
    return true;
}
void DjddSeqProcessor::clearSample (int track)
{
    const juce::SpinLock::ScopedLockType lock (sampleLock);
    samples[(size_t) track].reset();
}
bool DjddSeqProcessor::hasSample (int track) const
{
    const juce::SpinLock::ScopedLockType lock (sampleLock);
    return samples[(size_t) track] != nullptr;
}
juce::String DjddSeqProcessor::sampleDisplayName (int track) const
{
    const juce::SpinLock::ScopedLockType lock (sampleLock);
    if (samples[(size_t) track] != nullptr)
        return samples[(size_t) track]->name;
    return juce::String (trackName (track)) + ".wav";
}
juce::String DjddSeqProcessor::samplePath (int track) const
{
    const juce::SpinLock::ScopedLockType lock (sampleLock);
    return samples[(size_t) track] != nullptr ? samples[(size_t) track]->path
                                              : juce::String();
}
bool DjddSeqProcessor::getWaveformPeaks (int track, int numBins,
                                         std::vector<float>& mins,
                                         std::vector<float>& maxs,
                                         double& lengthSeconds) const
{
    numBins = juce::jmax (1, numBins);
    mins.assign ((size_t) numBins, 0.0f);
    maxs.assign ((size_t) numBins, 0.0f);
    lengthSeconds = 0.0;
    std::shared_ptr<const SampleData> sample;
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        if (track >= 0 && track < numTracks)
            sample = samples[(size_t) track];
    }
    if (sample == nullptr || sample->buffer.getNumSamples() <= 0)
        return false;
    const auto& buffer = sample->buffer;
    const int numSamples = buffer.getNumSamples();
    lengthSeconds = (double) numSamples / juce::jmax (1.0, sample->sampleRate);
    for (int bin = 0; bin < numBins; ++bin)
    {
        const int start = (int) ((std::int64_t) bin * numSamples / numBins);
        const int end = juce::jmax (start + 1,
                                    (int) ((std::int64_t) (bin + 1) * numSamples / numBins));
        float lo = 0.0f, hi = 0.0f;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            const float* data = buffer.getReadPointer (ch);
            for (int i = start; i < juce::jmin (end, numSamples); ++i)
            {
                lo = juce::jmin (lo, data[i]);
                hi = juce::jmax (hi, data[i]);
            }
        }
        mins[(size_t) bin] = juce::jlimit (-1.0f, 1.0f, lo);
        maxs[(size_t) bin] = juce::jlimit (-1.0f, 1.0f, hi);
    }
    return true;
}

//==============================================================================
// State: APVTS + patterns + chain + sample paths.
void DjddSeqProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("DJDDSEQ");
    root.setAttribute ("version", 1);
    root.setAttribute ("patternName", patternName);
    root.setAttribute ("editPattern", getEditPattern());
    juce::String chainStr;
    for (int v : getChain())
        chainStr += juce::String (v);
    root.setAttribute ("chain", chainStr);
    if (auto params = apvts.copyState().createXml())
        root.addChildElement (params.release());
    for (int p = 0; p < numPatterns; ++p)
        root.addChildElement (patternToXml (p, {}).release());
    for (int t = 0; t < numTracks; ++t)
    {
        auto* el = root.createNewChildElement ("Sample");
        el->setAttribute ("track", t);
        el->setAttribute ("path", samplePath (t));
    }
    copyXmlToBinary (root, destData);
}

void DjddSeqProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("DJDDSEQ"))
        return;
    patternName = xml->getStringAttribute ("patternName", patternName);
    setEditPattern (xml->getIntAttribute ("editPattern", getEditPattern()));
    std::vector<int> chain;
    for (auto c : xml->getStringAttribute ("chain"))
        if (c >= '0' && c < '0' + numPatterns)
            chain.push_back (c - '0');
    setChain (chain);
    for (auto* child : xml->getChildIterator())
    {
        if (child->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*child));
        else if (child->hasTagName ("Pattern"))
            patternFromXml (child->getIntAttribute ("slot", 0), *child);
        else if (child->hasTagName ("Sample"))
        {
            const int t = child->getIntAttribute ("track", -1);
            const auto path = child->getStringAttribute ("path");
            if (t >= 0 && t < numTracks && path.isNotEmpty())
                loadSampleFile (t, juce::File (path));
        }
    }
}

//==============================================================================
// User pattern files + MIDI
juce::File DjddSeqProcessor::userPatternsFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("DJDD-SEQ").getChildFile ("Patterns");
    dir.createDirectory();
    return dir;
}

std::unique_ptr<juce::XmlElement> DjddSeqProcessor::patternToXml (
    int pattern, const juce::String& name) const
{
    auto xml = std::make_unique<juce::XmlElement> ("Pattern");
    xml->setAttribute ("slot", pattern);
    xml->setAttribute ("name", name.isNotEmpty() ? name : patternName);
    xml->setAttribute ("bpm", param (pBpm, 128.0f));
    xml->setAttribute ("swing", param (pSwing, 0.0f));
    for (int t = 0; t < numTracks; ++t)
    {
        juce::String row, probs;
        for (int s = 0; s < numSteps; ++s)
        {
            const int v = getStepValue (pattern, t, s);
            row += v == 2 ? "X" : v == 1 ? "x" : ".";
            if (s > 0) probs += ",";
            probs += juce::String (getStepProbability (pattern, t, s));
        }
        auto* el = xml->createNewChildElement ("Track");
        el->setAttribute ("index", t);
        el->setAttribute ("steps", row);
        el->setAttribute ("probability", probs);
    }
    return xml;
}

bool DjddSeqProcessor::patternFromXml (int pattern, const juce::XmlElement& xml)
{
    if (pattern < 0 || pattern >= numPatterns || ! xml.hasTagName ("Pattern"))
        return false;
    for (auto* el : xml.getChildWithTagNameIterator ("Track"))
    {
        const int t = el->getIntAttribute ("index", -1);
        if (t < 0 || t >= numTracks)
            continue;
        const auto row = el->getStringAttribute ("steps");
        auto probs = juce::StringArray::fromTokens (
            el->getStringAttribute ("probability"), ",", "");
        for (int s = 0; s < numSteps && s < row.length(); ++s)
        {
            const auto c = row[s];
            const int prob = s < probs.size() ? probs[s].getIntValue() : 100;
            setStep (pattern, t, s, c == 'X' ? 2 : c == 'x' ? 1 : 0,
                     prob <= 0 ? 100 : prob);
        }
    }
    if (xml.hasAttribute ("name"))
        patternName = xml.getStringAttribute ("name");
    return true;
}

bool DjddSeqProcessor::exportMidi (const juce::File& file, int pattern, int track) const
{
    constexpr int ticksPerQuarter = 480;
    const int spq = stepsPerQuarter();
    const int stepTicks = ticksPerQuarter / spq;
    const int len = patternLength();
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (ticksPerQuarter);

    juce::MidiMessageSequence tempoTrack;
    tempoTrack.addEvent (juce::MidiMessage::tempoMetaEvent (
        (int) std::round (60000000.0 / juce::jmax (20.0f, param (pBpm, 128.0f)))));
    tempoTrack.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4));
    midi.addTrack (tempoTrack);

    const int first = track >= 0 ? track : 0;
    const int last = track >= 0 ? track : numTracks - 1;
    for (int t = first; t <= last; ++t)
    {
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, trackName (t)));
        for (int s = 0; s < len; ++s)
        {
            const int v = getStepValue (pattern, t, s);
            if (v == 0)
                continue;
            const double start = s * stepTicks;
            const auto note = trackMidiNote (t);
            const auto vel = (juce::uint8) (v == 2 ? 127 : 96);
            seq.addEvent (juce::MidiMessage::noteOn (10, note, vel), start);
            seq.addEvent (juce::MidiMessage::noteOff (10, note),
                          start + stepTicks * 0.9);
        }
        seq.updateMatchedPairs();
        midi.addTrack (seq);
    }
    juce::FileOutputStream out (file);
    if (! out.openedOk())
        return false;
    out.setPosition (0);
    out.truncate();
    return midi.writeTo (out);
}

bool DjddSeqProcessor::importMidi (const juce::File& file, int pattern)
{
    juce::FileInputStream in (file);
    if (! in.openedOk())
        return false;
    juce::MidiFile midi;
    if (! midi.readFrom (in))
        return false;
    const double tpq = midi.getTimeFormat() > 0 ? midi.getTimeFormat() : 480;
    const double stepTicks = tpq / stepsPerQuarter();
    clearPattern (pattern);
    bool any = false;
    for (int i = 0; i < midi.getNumTracks(); ++i)
    {
        const auto* seq = midi.getTrack (i);
        for (int e = 0; e < seq->getNumEvents(); ++e)
        {
            const auto& msg = seq->getEventPointer (e)->message;
            if (! msg.isNoteOn())
                continue;
            int track = -1;
            for (int t = 0; t < numTracks; ++t)
                if (trackMidiNote (t) == msg.getNoteNumber())
                    track = t;
            if (track < 0)
                continue;
            const int step = (int) std::llround (msg.getTimeStamp() / stepTicks)
                             % numSteps;
            setStep (pattern, track, step, msg.getVelocity() >= 110 ? 2 : 1, 100);
            any = true;
        }
    }
    if (any)
        patternName = file.getFileNameWithoutExtension().toUpperCase();
    return any;
}

//==============================================================================
// Audio
int DjddSeqProcessor::patternLength() const
{
    return lengthChoices[juce::jlimit (0, 3, (int) param (pLength, 3.0f))];
}
int DjddSeqProcessor::stepsPerQuarter() const
{
    return resolutionChoices[juce::jlimit (0, 2, (int) param (pResolution, 1.0f))];
}
float DjddSeqProcessor::nextRandom01()
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (float) (rngState >> 8) * (1.0f / 16777216.0f);
}
bool DjddSeqProcessor::trackAudible (int track) const
{
    bool anySolo = false;
    for (int t = 0; t < numTracks; ++t)
        anySolo = anySolo || param (trackParams[(size_t) t].solo) > 0.5f;
    if (param (trackParams[(size_t) track].mute) > 0.5f)
        return false;
    return ! anySolo || param (trackParams[(size_t) track].solo) > 0.5f;
}

void DjddSeqProcessor::prepareAudio (double sampleRate, int /*maxBlockSize*/)
{
    const int maxDelay = (int) (sampleRate * 2.0) + 1;
    echoLine.prepare (maxDelay);
    delayLine.prepare (maxDelay);
    static const double combMs[4] = { 29.7, 31.1, 34.5, 36.1 };
    static const double apMs[2] = { 5.0, 1.7 };
    for (int ch = 0; ch < 2; ++ch)
    {
        for (int i = 0; i < 4; ++i)
        {
            auto& c = reverbCombs[(size_t) ch][(size_t) i];
            c.buf.assign ((size_t) juce::jmax (1, (int) (sampleRate
                * (combMs[i] + (ch == 1 ? 0.9 : 0.0)) / 1000.0)), 0.0f);
            c.pos = 0;
            c.lp = 0.0f;
        }
        for (int i = 0; i < 2; ++i)
        {
            auto& a = reverbAllpasses[(size_t) ch][(size_t) i];
            a.buf.assign ((size_t) juce::jmax (1, (int) (sampleRate
                * (apMs[i] + (ch == 1 ? 0.3 : 0.0)) / 1000.0)), 0.0f);
            a.pos = 0;
        }
    }
    for (auto& v : voices)
        v.active = false;
    wasPlaying = false;
    hostResync = true;
}

void DjddSeqProcessor::triggerTrack (int track, float velocity, bool bypassMuteSolo)
{
    if (! bypassMuteSolo && ! trackAudible (track))
        return;
    std::shared_ptr<const SampleData> sample;
    {
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);
        if (lock.isLocked())
            sample = samples[(size_t) track];
    }
    if (sample == nullptr || sample->buffer.getNumSamples() == 0)
        return;

    // Choke: triggering a track silences other tracks in its
    // group, with a ~4 ms fade rather than a click.
    const int group = (int) param (trackParams[(size_t) track].choke);
    if (group > 0)
        for (int t = 0; t < numTracks; ++t)
            if (t != track && (int) param (trackParams[(size_t) t].choke) == group
                && voices[(size_t) t].active)
                voices[(size_t) t].choking = true;

    auto& v = voices[(size_t) track];
    const bool rev = param (trackParams[(size_t) track].rev) > 0.5f;
    const double ratio = sample->sampleRate / juce::jmax (1.0, currentSampleRate);
    v.sample = sample;
    v.active = true;
    v.increment = rev ? -ratio : ratio;
    v.position = rev ? (double) sample->buffer.getNumSamples() - 1.0 : 0.0;
    v.velocity = velocity;
    v.env = 1.0f;
    v.choking = false;
    v.chokeGain = 1.0f;
    v.bypassMuteSolo = bypassMuteSolo;
    const float decay01 = clamp01 (param (trackParams[(size_t) track].decay, 70.0f) * 0.01f);
    // Decay 100 = full sample; lower values shorten exponentially.
    const double tau = decay01 >= 0.999f ? 1.0e9
                       : 0.01 * std::pow (400.0, (double) decay01);
    v.envCoeff = tau > 1.0e8 ? 1.0f
                 : (float) std::exp (-1.0 / (tau * currentSampleRate));
    v.toneStateL = v.toneStateR = 0.0f;
    v.filterStateL = v.filterStateR = 0.0f;
    v.crushCounter = 0;
}

void DjddSeqProcessor::triggerStep (std::int64_t absStep)
{
    const int len = patternLength();
    const auto chain = getChain();
    const int pattern = chain.empty() ? getEditPattern()
                        : chain[(size_t) ((absStep / len) % (std::int64_t) chain.size())];
    const int step = (int) (absStep % len);
    playingPatternAtomic.store (pattern);
    currentStepAtomic.store (step);
    const float humanize = clamp01 (param (pHumanize, 25.0f) * 0.01f);
    for (int t = 0; t < numTracks; ++t)
    {
        const int value = getStepValue (pattern, t, step);
        if (value == 0)
            continue;
        const int prob = getStepProbability (pattern, t, step);
        if (prob < 100 && nextRandom01() * 100.0f >= (float) prob)
            continue;
        float vel = value == 2 ? 1.0f : 0.72f;
        vel *= 1.0f - humanize * 0.25f * nextRandom01();
        triggerTrack (t, vel, false);
    }
}

void DjddSeqProcessor::processAudio (juce::AudioBuffer<float>& buffer,
                                     juce::MidiBuffer& midi)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    buffer.clear();
    if (numSamples == 0 || numChannels == 0)
        return;
    const double sr = juce::jmax (1.0, currentSampleRate);

    // Transport / tempo.
    bool hostPlaying = false, hostHasPpq = false;
    double hostPpq = 0.0, bpm = param (pBpm, 128.0f);
    if (auto* playHead = getPlayHead())
        if (auto pos = playHead->getPosition())
        {
            hostPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm(); b.hasValue() && *b > 0.0)
                bpm = *b;
            if (auto ppq = pos->getPpqPosition(); ppq.hasValue())
            {
                hostHasPpq = true;
                hostPpq = *ppq;
            }
        }
    const bool internalPlay = param (pPlay) > 0.5f;
    const bool playing = hostPlaying || internalPlay;
    hostPlayingAtomic.store (hostPlaying);
    displayBpmAtomic.store (hostPlaying ? bpm : (double) param (pBpm, 128.0f));
    seqPlayingAtomic.store (playing);
    if (playing && ! wasPlaying)
    {
        hostResync = true;
        internalPos = 0;
        internalAbsStep = 0;
        internalNextStepAt = 0.0;
    }
    wasPlaying = playing;

    const int spq = stepsPerQuarter();
    const double swing01 = juce::jlimit (0.0, 0.5, (double) param (pSwing) * 0.01);
    const double humanize = clamp01 (param (pHumanize, 25.0f) * 0.01f);
    auto swingOffsetSteps = [swing01] (std::int64_t step)
    {
        return (step % 2 != 0) ? swing01 : 0.0;
    };

    // MIDI triggers + preview, applied at their sample offsets below
    // via a small fixed list (note-ons only).
    struct Pending { int offset; int track; float vel; };
    Pending pending[64];
    int numPending = 0;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isNoteOn() || numPending >= 64)
            continue;
        for (int t = 0; t < numTracks; ++t)
            if (trackMidiNote (t) == msg.getNoteNumber())
                pending[numPending++] = { meta.samplePosition, t,
                                          msg.getVelocity() / 127.0f };
    }
    if (const int preview = previewAtomic.exchange (-1); preview >= 0)
        triggerTrack (preview, 0.9f, true);

    // Send-FX times follow tempo: Echo = 1/8 slap, Delay = 3/16.
    const double secPerQuarter = 60.0 / juce::jmax (20.0, bpm);
    const int echoSamples = juce::jlimit (1, (int) echoLine.bufL.size() - 1,
                                          (int) (secPerQuarter * 0.5 * sr));
    const int delaySamples = juce::jlimit (1, (int) delayLine.bufL.size() - 1,
                                           (int) (secPerQuarter * 0.75 * sr));
    const float masterDb = param (pMaster, -3.0f);
    const float masterGain = masterDb <= -35.99f ? 0.0f
                             : juce::Decibels::decibelsToGain (masterDb);

    float* outL = buffer.getWritePointer (0);
    float* outR = numChannels > 1 ? buffer.getWritePointer (1) : outL;

    for (int n = 0; n < numSamples; ++n)
    {
        // --- scheduler: trigger any steps landing on this sample
        if (playing && hostPlaying && hostHasPpq)
        {
            const double ppqPerSample = bpm / (60.0 * sr);
            const double ppq = hostPpq + ppqPerSample * n;
            if (hostResync || ppq < lastHostPpq - 0.01 || ppq > lastHostPpq + 1.0)
            {
                auto triggerPpq = [&] (std::int64_t step)
                {
                    return ((double) step + swingOffsetSteps (step)) / spq;
                };
                std::int64_t candidate = (std::int64_t) std::floor (ppq * spq);
                if (triggerPpq (candidate) < ppq - 1.0e-9)
                    ++candidate;
                nextHostStep = candidate;
                hostResync = false;
            }
            lastHostPpq = ppq;
            while (ppq >= ((double) nextHostStep + swingOffsetSteps (nextHostStep)) / spq)
                triggerStep (nextHostStep++);
        }
        else if (playing)
        {
            const double stepSamples = sr * secPerQuarter / spq;
            while ((double) internalPos >= internalNextStepAt)
            {
                triggerStep (internalAbsStep);
                ++internalAbsStep;
                const double jitter = humanize * 0.06 * stepSamples
                                      * (nextRandom01() * 2.0 - 1.0);
                internalNextStepAt = (double) internalAbsStep * stepSamples
                    + swingOffsetSteps (internalAbsStep) * stepSamples + jitter;
            }
            ++internalPos;
        }

        for (int i = 0; i < numPending; ++i)
            if (pending[i].offset == n)
                triggerTrack (pending[i].track, pending[i].vel, false);

        // --- voices -> dry + sends
        float dryL = 0.0f, dryR = 0.0f;
        float echoInL = 0.0f, echoInR = 0.0f;
        float delayInL = 0.0f, delayInR = 0.0f;
        float verbInL = 0.0f, verbInR = 0.0f;

        for (int t = 0; t < numTracks; ++t)
        {
            auto& v = voices[(size_t) t];
            if (! v.active || v.sample == nullptr)
                continue;
            const auto& buf = v.sample->buffer;
            const int len = buf.getNumSamples();
            const int idx = (int) v.position;
            if (idx < 0 || idx >= len)
            {
                v.active = false;
                continue;
            }
            const float frac = (float) (v.position - idx);
            const int idx2 = juce::jlimit (0, len - 1, idx + (v.increment >= 0 ? 1 : -1));
            auto readCh = [&] (int ch)
            {
                const float* d = buf.getReadPointer (juce::jmin (ch, buf.getNumChannels() - 1));
                return d[idx] + (d[idx2] - d[idx]) * frac;
            };
            float l = readCh (0);
            float r = buf.getNumChannels() > 1 ? readCh (1) : l;
            v.position += v.increment;
            v.env *= v.envCoeff;
            if (v.choking)
            {
                v.chokeGain *= (float) std::exp (-1.0 / (0.004 * sr));
                if (v.chokeGain < 0.0004f)
                    v.active = false;
            }
            if (v.env < 0.0004f)
                v.active = false;
            l *= v.env * v.velocity * v.chokeGain;
            r *= v.env * v.velocity * v.chokeGain;

            const auto& tp = trackParams[(size_t) t];
            // Sample: Tone (low-pass) -> Sat (soft clip)
            const float toneCoeff = onePoleCoeff (
                300.0 * std::pow (60.0, (double) clamp01 (param (tp.tone, 55.0f) * 0.01f)), sr);
            v.toneStateL += (l - v.toneStateL) * toneCoeff;
            v.toneStateR += (r - v.toneStateR) * toneCoeff;
            l = v.toneStateL; r = v.toneStateR;
            const float sat = clamp01 (param (tp.sat) * 0.01f);
            if (sat > 0.001f)
            {
                const float g = 1.0f + sat * 3.0f;
                l = std::tanh (l * g) / std::tanh (g) ;
                r = std::tanh (r * g) / std::tanh (g);
            }
            // Destroy: Drive -> Crush -> Filter (low-pass)
            const float drive = clamp01 (param (tp.drive) * 0.01f);
            if (drive > 0.001f)
            {
                const float g = 1.0f + drive * 24.0f;
                l = std::tanh (l * g) * (1.0f - drive * 0.35f);
                r = std::tanh (r * g) * (1.0f - drive * 0.35f);
            }
            const float crush = clamp01 (param (tp.crush) * 0.01f);
            if (crush > 0.001f)
            {
                const int hold = 1 + (int) (crush * crush * 48.0f);
                if (++v.crushCounter >= hold)
                {
                    v.crushCounter = 0;
                    const float levels = std::pow (2.0f, 16.0f - crush * 13.0f);
                    v.crushHoldL = std::round (l * levels) / levels;
                    v.crushHoldR = std::round (r * levels) / levels;
                }
                l = v.crushHoldL; r = v.crushHoldR;
            }
            const float filter01 = clamp01 (param (tp.filter, 100.0f) * 0.01f);
            if (filter01 < 0.999f)
            {
                const float c = onePoleCoeff (
                    80.0 * std::pow (225.0, (double) filter01), sr);
                v.filterStateL += (l - v.filterStateL) * c;
                v.filterStateR += (r - v.filterStateR) * c;
                l = v.filterStateL; r = v.filterStateR;
            }
            // Compressor (feed-forward, linked)
            {
                const float threshDb = param (tp.thresh, -18.0f);
                const float ratio = juce::jmax (1.0f, param (tp.ratio, 4.0f));
                const float attackMs = 0.1f + clamp01 (param (tp.attack, 20.0f) * 0.01f) * 99.9f;
                const float releaseMs = 10.0f + clamp01 (param (tp.release, 40.0f) * 0.01f) * 490.0f;
                const float level = juce::jmax (std::abs (l), std::abs (r));
                const float coeff = (float) std::exp (-1.0 / ((level > v.compEnv
                    ? attackMs : releaseMs) * 0.001 * sr));
                v.compEnv = coeff * v.compEnv + (1.0f - coeff) * level;
                const float envDb = juce::Decibels::gainToDecibels (v.compEnv, -80.0f);
                const float over = envDb - threshDb;
                const float grDb = over > 0.0f ? -over * (1.0f - 1.0f / ratio) : 0.0f;
                const float target = juce::Decibels::decibelsToGain (grDb);
                v.compGain += (target - v.compGain) * 0.01f;
                l *= v.compGain; r *= v.compGain;
            }
            // Level: Vol + Pan (constant power). The bottom of
            // the Vol range is silence, not -36 dB. Mute/solo act
            // on the ringing tail too: the chain still runs (so
            // state advances) but inaudible tracks contribute
            // nothing to dry or sends. Preview bypasses.
            const float volDb = param (tp.vol, -2.0f);
            const float vol = volDb <= -35.99f ? 0.0f
                              : juce::Decibels::decibelsToGain (volDb);
            const float pan = juce::jlimit (-1.0f, 1.0f, param (tp.pan));
            const float panL = std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
            const float panR = std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f);
            l *= vol * panL * 1.4142f;
            r *= vol * panR * 1.4142f;

            if (! v.bypassMuteSolo && ! trackAudible (t))
                l = r = 0.0f;
            dryL += l; dryR += r;
            const float echoSend = clamp01 (param (tp.echo) * 0.01f);
            const float delaySend = clamp01 (param (tp.delay) * 0.01f);
            const float verbSend = clamp01 (param (tp.reverb) * 0.01f);
            echoInL += l * echoSend; echoInR += r * echoSend;
            delayInL += l * delaySend; delayInR += r * delaySend;
            verbInL += l * verbSend; verbInR += r * verbSend;
        }

        // --- send FX returns
        auto runDelay = [] (DelayLine& line, int delaySamp, float feedback,
                            float inL, float inR, float& outL, float& outR)
        {
            const int size = (int) line.bufL.size();
            const int read = (line.writePos - delaySamp + size * 2) % size;
            outL = line.bufL[(size_t) read];
            outR = line.bufR[(size_t) read];
            line.bufL[(size_t) line.writePos] = inL + outL * feedback;
            line.bufR[(size_t) line.writePos] = inR + outR * feedback;
            line.writePos = (line.writePos + 1) % size;
        };
        float echoOutL, echoOutR, delayOutL, delayOutR;
        runDelay (echoLine, echoSamples, 0.25f, echoInL, echoInR, echoOutL, echoOutR);
        runDelay (delayLine, delaySamples, 0.45f, delayInL, delayInR, delayOutL, delayOutR);

        float verbOut[2] = { 0.0f, 0.0f };
        const float verbIn[2] = { verbInL, verbInR };
        for (int ch = 0; ch < 2; ++ch)
        {
            float sum = 0.0f;
            for (int i = 0; i < 4; ++i)
            {
                auto& c = reverbCombs[(size_t) ch][(size_t) i];
                const float delayed = c.buf[(size_t) c.pos];
                c.lp += (delayed - c.lp) * 0.25f; // damping
                c.buf[(size_t) c.pos] = verbIn[ch] * 0.25f + c.lp * 0.78f;
                c.pos = (c.pos + 1) % (int) c.buf.size();
                sum += delayed;
            }
            float x = sum * 0.25f;
            for (int i = 0; i < 2; ++i)
            {
                auto& a = reverbAllpasses[(size_t) ch][(size_t) i];
                const float delayed = a.buf[(size_t) a.pos];
                const float y = -0.5f * x + delayed;
                a.buf[(size_t) a.pos] = x + 0.5f * y;
                a.pos = (a.pos + 1) % (int) a.buf.size();
                x = y;
            }
            verbOut[ch] = x;
        }

        float mixL = dryL + echoOutL * 0.7f + delayOutL * 0.8f + verbOut[0] * 0.9f;
        float mixR = dryR + echoOutR * 0.7f + delayOutR * 0.8f + verbOut[1] * 0.9f;
        // Master gain means what it says (unity below the
        // ceiling); the suite's soft ceiling only catches peaks
        // over 0.95, instead of the old always-on tanh that made
        // even a single track peak ~2.4 dB under its setting.
        auto softCeiling = [] (float x)
        {
            const float a = std::abs (x);
            if (a <= 0.95f)
                return x;
            const float y = 0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f);
            return x < 0.0f ? -y : y;
        };
        mixL = softCeiling (mixL * masterGain);
        mixR = softCeiling (mixR * masterGain);
        if (numChannels > 1)
        {
            outL[n] = mixL;
            outR[n] = mixR;
        }
        else
        {
            // Mono output folds both sides down; a hard-panned
            // track must not vanish.
            outL[n] = 0.5f * (mixL + mixR);
        }
    }
}

juce::AudioProcessorEditor* DjddSeqProcessor::createEditor()
{
    return new DjddSeqEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DjddSeqProcessor();
}
