#include "AuditionPlayer.h"

#include <cmath>

namespace noise
{

AuditionPlayer::AuditionPlayer()
{
    // WAV / AIFF / FLAC / Ogg, plus MP3 (JUCE_USE_MP3AUDIOFORMAT=1).
    formatManager.registerBasicFormats();
    bufferingThread.startThread();
}

AuditionPlayer::~AuditionPlayer()
{
    stop();
    const juce::ScopedLock sl (lock);
    resampler.reset();
    readerSource.reset();
    bufferingThread.stopThread (1000);
}

void AuditionPlayer::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const juce::ScopedLock sl (lock);
    hostSampleRate = sampleRate;
    scratch.setSize (2, juce::jmax (1, samplesPerBlock));
    if (resampler != nullptr)
        resampler->prepareToPlay (samplesPerBlock, sampleRate);
}

void AuditionPlayer::releaseResources()
{
    const juce::ScopedLock sl (lock);
    if (resampler != nullptr)
        resampler->releaseResources();
}

AuditionPlayer::LoadResult AuditionPlayer::load (const juce::File& file,
                                                 double bpm,
                                                 double loudnessDb)
{
    auto ext = file.getFileExtension().toLowerCase();
    if (ext == ".m4a" || ext == ".aac")
    {
        stop();
        const juce::ScopedLock sl (lock);
        resampler.reset();
        readerSource.reset();
        loaded = false;
        durationSec = 0.0;
        return LoadResult::previewUnavailable;
    }

    std::unique_ptr<juce::AudioFormatReader> reader (
        formatManager.createReaderFor (file));
    if (reader == nullptr)
        return LoadResult::failed;

    auto newSource = std::make_unique<juce::AudioFormatReaderSource> (
        reader.release(), true);
    newSource->setLooping (looping.load());

    const juce::ScopedLock sl (lock);
    playing = false;
    readerSource = std::move (newSource);
    resampler = std::make_unique<juce::ResamplingAudioSource> (
        readerSource.get(), false, 2);
    resampler->setResamplingRatio (1.0);
    resampler->prepareToPlay (juce::jmax (1, scratch.getNumSamples()),
                              hostSampleRate);

    fileSampleRate = readerSource->getAudioFormatReader()->sampleRate;
    totalLength = readerSource->getTotalLength();
    sampleBpm = bpm;
    // Match the desktop app's loudness gain (target -14 dB, capped so
    // it only ever turns loud samples down, never boosts past unity).
    auto gainDb = juce::jlimit (-12.0, 12.0, -14.0 - loudnessDb);
    loudnessGain = juce::jlimit (
        0.05f, 1.0f, (float) std::pow (10.0, gainDb / 20.0));
    durationSec = fileSampleRate > 0
                      ? (double) totalLength / fileSampleRate : 0.0;
    readPosition = 0;
    loaded = true;
    return LoadResult::ok;
}

void AuditionPlayer::play()
{
    if (loaded.load())
        playing = true;
}

void AuditionPlayer::pause() { playing = false; }

void AuditionPlayer::stop()
{
    playing = false;
    const juce::ScopedLock sl (lock);
    if (readerSource != nullptr)
        readerSource->setNextReadPosition (0);
    readPosition = 0;
}

void AuditionPlayer::seekFraction (double fraction)
{
    const juce::ScopedLock sl (lock);
    if (readerSource != nullptr && totalLength > 0)
    {
        auto pos = (juce::int64) (juce::jlimit (0.0, 1.0, fraction)
                                  * (double) totalLength);
        readerSource->setNextReadPosition (pos);
        readPosition = pos;
    }
}

double AuditionPlayer::positionFraction() const
{
    if (totalLength <= 0)
        return 0.0;
    return juce::jlimit (0.0, 1.0,
                         (double) readPosition.load() / (double) totalLength);
}

void AuditionPlayer::setLooping (bool shouldLoop)
{
    looping = shouldLoop;
    const juce::ScopedLock sl (lock);
    if (readerSource != nullptr)
        readerSource->setLooping (shouldLoop);
}

void AuditionPlayer::mixInto (juce::AudioBuffer<float>& buffer,
                              double hostBpm)
{
    const juce::ScopedTryLock tryLock (lock);
    if (! tryLock.isLocked() || resampler == nullptr
        || readerSource == nullptr)
        return;

    auto targetGain = playing.load() ? volume.load() * loudnessGain : 0.0f;

    if (! playing.load() && smoothedGain < 0.0001f)
    {
        smoothedGain = 0.0f;
        return;
    }

    // Rate-based tempo sync: playback rate follows host BPM / sample
    // BPM, pitch included (vinyl-style). Clamped like the desktop app.
    double rate = 1.0;
    if (syncToHost.load() && sampleBpm > 0 && hostBpm > 0)
        rate = juce::jlimit (0.25, 4.0, hostBpm / sampleBpm);
    resampler->setResamplingRatio (
        (fileSampleRate / hostSampleRate) * rate);

    auto numSamples = buffer.getNumSamples();
    if (scratch.getNumSamples() < numSamples)
        scratch.setSize (2, numSamples, false, false, true);
    scratch.clear();

    juce::AudioSourceChannelInfo info (&scratch, 0, numSamples);
    resampler->getNextAudioBlock (info);

    auto pos = readerSource->getNextReadPosition();
    readPosition = pos;
    if (! looping.load() && totalLength > 0 && pos >= totalLength)
        playing = false;

    // Fixed ~5 ms gain ramp avoids clicks on play/pause/volume
    // changes at any block size or sample rate (the old ramp
    // spanned exactly one block, so it clicked at small buffers
    // and dragged at large ones). Mono output folds the stereo
    // audition down instead of dropping the right channel.
    const float coeff = (float) (1.0 - std::exp (
        -1.0 / juce::jmax (1.0, 0.005 * hostSampleRate)));
    const int numChannels = buffer.getNumChannels();
    for (int i = 0; i < numSamples; ++i)
    {
        smoothedGain += (targetGain - smoothedGain) * coeff;
        if (std::abs (targetGain - smoothedGain) < 0.0001f)
            smoothedGain = targetGain;
        const float l = scratch.getReadPointer (0)[i] * smoothedGain;
        const float r = scratch.getReadPointer (1)[i] * smoothedGain;
        if (numChannels > 1)
        {
            buffer.getWritePointer (0)[i] += l;
            buffer.getWritePointer (1)[i] += r;
        }
        else if (numChannels == 1)
        {
            buffer.getWritePointer (0)[i] += 0.5f * (l + r);
        }
    }
}

} // namespace noise
