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
    samplesRendered = 0;
    noiseFilterState = { 0.0f, 0.0f };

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

float DjddProcessor::nextNoiseSample()
{
    // xorshift32 white noise in [-1, 1). Audio-thread safe, no allocation.
    auto x = noiseRandomState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    noiseRandomState = x;

    return static_cast<float> (x) / 2147483648.0f - 1.0f;
}

void DjddProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                  juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    // Clear any output channels that have no matching input.
    for (auto channel = getTotalNumInputChannels();
         channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear (channel, 0, buffer.getNumSamples());

    processAudio (buffer, midiMessages);

    const auto numSamples = buffer.getNumSamples();

    if (license.isActivated())
    {
        samplesRendered += numSamples;
        return;
    }

    //==========================================================================
    // Unlicensed: audio has already processed normally above. Every
    // 20 seconds, mix a 0.5 s burst of soft one-pole-filtered noise at
    // roughly -18 dBFS over the signal, with a raised-cosine fade in/out
    // so it swells gently rather than clicking. The first burst lands
    // 20 seconds after prepareToPlay().
    constexpr double burstIntervalSeconds = 20.0;
    constexpr double burstLengthSeconds = 0.5;
    constexpr float burstGain = 0.1259f; // -18 dBFS
    constexpr float filterCoefficient = 0.22f;
    constexpr float filterMakeup = 2.4f; // restores level lost to filtering

    const auto cycleSamples = static_cast<std::int64_t> (burstIntervalSeconds * currentSampleRate);
    const auto burstSamples = static_cast<std::int64_t> (burstLengthSeconds * currentSampleRate);
    const auto numChannels = juce::jmin (buffer.getNumChannels(), 2);

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const auto position = samplesRendered + sample;
        const auto phase = cycleSamples > 0 ? position % cycleSamples : cycleSamples;

        if (position < cycleSamples || phase >= burstSamples)
            continue;

        const auto fade = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                  * static_cast<float> (phase)
                                                  / static_cast<float> (burstSamples));

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto& filterState = noiseFilterState[static_cast<size_t> (channel)];
            filterState += filterCoefficient * (nextNoiseSample() - filterState);

            const auto noise = juce::jlimit (-1.0f, 1.0f, filterState * filterMakeup);
            buffer.addSample (channel, sample, noise * burstGain * fade);
        }
    }

    samplesRendered += numSamples;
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
