#include "DjddProcessor.h"

#include <cmath>

//==============================================================================
DjddProcessor::DjddProcessor (BusesProperties buses, ParameterLayout layout,
                              const char* gumroadProductId, const char* productName,
                              const char* demoSerial)
    : juce::AudioProcessor (buses),
      productName (productName),
      apvts (*this, nullptr, "PARAMETERS", std::move (layout)),
      license (gumroadProductId, productName, demoSerial)
{
}

DjddProcessor::~DjddProcessor() = default;

//==============================================================================
void DjddProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    prepareAudio (currentSampleRate, samplesPerBlock);
}

bool DjddProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainIn = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();

    // Mono or stereo, with the same channel count in and out.
    if (mainIn != mainOut)
        return false;

    return mainIn == juce::AudioChannelSet::mono()
        || mainIn == juce::AudioChannelSet::stereo();
}

void DjddProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                  juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    // Paid licence only: unlicensed plugins pass no audio at all
    // (silence) and the splash stays up. Bobby's per-product demo
    // serials count as valid licences for testing.
    if (! license.isActivated())
    {
        buffer.clear();
        return;
    }

    // Clear any output channels that have no matching input.
    for (auto channel = getTotalNumInputChannels();
         channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear (channel, 0, buffer.getNumSamples());

    // Cache host position on the audio thread for the editor and for
    // phase-locking tempo LFOs/gates to the DAW grid.
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
        {
            if (auto bpm = position->getBpm(); bpm && *bpm > 0.0)
                cachedHostBpm.store (*bpm);
            if (auto ppq = position->getPpqPosition())
                cachedHostPpq.store (*ppq);
            cachedHostPlaying.store (position->getIsPlaying());
        }

    processAudio (buffer, midiMessages);
}

//==============================================================================
double DjddProcessor::hostBpm()
{
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
            if (auto bpm = position->getBpm())
                if (*bpm > 0.0)
                    return *bpm;

    return 120.0;
}

double DjddProcessor::hostPpq()
{
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
            if (auto ppq = position->getPpqPosition())
                return *ppq;
    return -1.0;
}

bool DjddProcessor::hostIsPlaying()
{
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
            return position->getIsPlaying();

    return false;
}

//==============================================================================
void DjddProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void DjddProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
