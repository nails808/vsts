#include "PluginProcessor.h"
#include "PluginEditor.h"

NoiseProcessor::NoiseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      licence (std::make_shared<noise::Licence>())
{
}

NoiseProcessor::~NoiseProcessor() = default;

void NoiseProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    audition.prepareToPlay (sampleRate, samplesPerBlock);
}

void NoiseProcessor::releaseResources()
{
    audition.releaseResources();
}

bool NoiseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto in = layouts.getMainInputChannelSet();
    auto out = layouts.getMainOutputChannelSet();
    return in == out
           && (in == juce::AudioChannelSet::stereo()
               || in == juce::AudioChannelSet::mono());
}

void NoiseProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                   juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto* playhead = getPlayHead())
        if (auto position = playhead->getPosition())
            if (auto bpm = position->getBpm())
                hostBpm = *bpm;

    // Input passes through untouched; audition mixes over the top.
    // Unlicensed/trial-expired blocks audition (and drag, in the editor)
    // but never the track audio itself.
    if (licence->canUse())
        audition.mixInto (buffer, hostBpm.load());
}

juce::AudioProcessorEditor* NoiseProcessor::createEditor()
{
    return new NoiseEditor (*this);
}

//==============================================================================
// DAW state: search/filters/selection/size/loop/sync/volume only.
void NoiseProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("noiseState");
    state.setProperty ("search", ui.filters.search, nullptr);
    state.setProperty ("rail", ui.filters.rail, nullptr);
    state.setProperty ("type", ui.filters.type, nullptr);
    state.setProperty ("minRating", ui.filters.minRating, nullptr);
    state.setProperty ("minBpm", ui.filters.minBpm, nullptr);
    state.setProperty ("maxBpm", ui.filters.maxBpm, nullptr);
    state.setProperty ("key", ui.filters.key, nullptr);
    state.setProperty ("tag", ui.filters.tag, nullptr);
    state.setProperty ("favouritesOnly", ui.filters.favouritesOnly, nullptr);
    state.setProperty ("selectedSampleId", ui.selectedSampleId, nullptr);
    state.setProperty ("width", ui.width, nullptr);
    state.setProperty ("height", ui.height, nullptr);
    state.setProperty ("loop", ui.loop, nullptr);
    state.setProperty ("sync", ui.sync, nullptr);
    state.setProperty ("volume", (double) ui.volume, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void NoiseProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("noiseState"))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    ui.filters.search = state.getProperty ("search", "").toString();
    ui.filters.rail = state.getProperty ("rail", "all").toString();
    ui.filters.type = state.getProperty ("type", "all").toString();
    ui.filters.minRating = (int) state.getProperty ("minRating", 0);
    ui.filters.minBpm = (double) state.getProperty ("minBpm", -1.0);
    ui.filters.maxBpm = (double) state.getProperty ("maxBpm", -1.0);
    ui.filters.key = state.getProperty ("key", "").toString();
    ui.filters.tag = state.getProperty ("tag", "").toString();
    ui.filters.favouritesOnly =
        (bool) state.getProperty ("favouritesOnly", false);
    ui.selectedSampleId =
        state.getProperty ("selectedSampleId", "").toString();
    ui.width = juce::jlimit (760, 1400, (int) state.getProperty ("width", 960));
    ui.height = juce::jlimit (480, 900, (int) state.getProperty ("height", 600));
    ui.loop = (bool) state.getProperty ("loop", false);
    ui.sync = (bool) state.getProperty ("sync", false);
    ui.volume = juce::jlimit (0.0f, 1.0f,
                              (float) (double) state.getProperty ("volume", 0.8));

    audition.setLooping (ui.loop);
    audition.setSyncToHost (ui.sync);
    audition.setVolume (ui.volume);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NoiseProcessor();
}
