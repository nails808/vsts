#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>

//==============================================================================
/**
    Sample audition, mixed into the plugin output over the pass-through
    input. Streams from disk (buffering thread), resamples to the host
    rate, and implements tempo sync the v1 way: rate-based, so pitch
    follows tempo like vinyl (labelled honestly in the UI; proper
    time-stretch is a later version).

    Formats: WAV/AIFF/FLAC/Ogg via registerBasicFormats, MP3 via
    JUCE_USE_MP3AUDIOFORMAT=1. M4A/AAC cannot be decoded by JUCE:
    load() reports previewUnavailable and drag-out still works.
*/
namespace noise
{

class AuditionPlayer
{
public:
    AuditionPlayer();
    ~AuditionPlayer();

    void prepareToPlay (double sampleRate, int samplesPerBlock);
    void releaseResources();

    enum class LoadResult { ok, previewUnavailable, failed };

    /** Load (but do not start) a file. Message thread. */
    LoadResult load (const juce::File& file, double sampleBpm,
                     double loudnessDb);
    void play();
    void pause();
    void stop();
    void seekFraction (double fraction);

    bool isPlaying() const { return playing.load(); }
    bool hasFile() const { return loaded.load(); }
    double positionFraction() const;
    double durationSeconds() const { return durationSec.load(); }

    void setLooping (bool shouldLoop);
    bool isLooping() const { return looping.load(); }
    void setSyncToHost (bool shouldSync) { syncToHost = shouldSync; }
    bool isSyncToHost() const { return syncToHost.load(); }
    void setVolume (float v) { volume = juce::jlimit (0.0f, 1.0f, v); }
    float getVolume() const { return volume.load(); }

    /** Audio thread: add audition into buffer (input already present). */
    void mixInto (juce::AudioBuffer<float>& buffer, double hostBpm);

private:
    juce::AudioFormatManager formatManager;
    juce::TimeSliceThread bufferingThread { "noise audition buffering" };

    juce::CriticalSection lock;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    std::unique_ptr<juce::ResamplingAudioSource> resampler;
    juce::AudioBuffer<float> scratch;

    double hostSampleRate = 44100.0;
    double fileSampleRate = 44100.0;
    double sampleBpm = -1.0;
    float loudnessGain = 1.0f;
    juce::int64 totalLength = 0;

    std::atomic<bool> playing { false };
    std::atomic<bool> loaded { false };
    std::atomic<bool> looping { false };
    std::atomic<bool> syncToHost { false };
    std::atomic<float> volume { 0.8f };
    std::atomic<double> durationSec { 0.0 };
    std::atomic<juce::int64> readPosition { 0 };
    float smoothedGain = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AuditionPlayer)
};

} // namespace noise
