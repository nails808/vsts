#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <cmath>
#include <vector>

// RE-2 — Boss RE-2 Space Echo homage (Roland RE-201): three playback
// heads at 1x/2x/3x the base delay, 11 head/reverb mode combinations,
// spring reverb on +RV modes. Ported from the RE-2 Max for Live device,
// upgraded: cubic-interpolated tape line, motor-style smoothed rate
// changes (pitch glide is authentic), wow & flutter LFOs (0.6 + 5.3 Hz,
// up to ~4%), oversampled tape saturation + tone lowpass in the
// feedback loop (Intensity reaches self-oscillation at max,
// bounded by saturation), dispersive allpass spring with boing.
// ON/OFF gates the input so echoes/reverb tails ring out.

namespace re2dsp
{

inline float softSat (float x) noexcept { return std::tanh (x); }

// 2x oversampled tanh saturation for the tape feedback loop.
struct OversampledSat
{
    float prevIn = 0.0f;
    void reset() noexcept { prevIn = 0.0f; }
    float process (float x, float drive, float makeup) noexcept
    {
        const float mid = 0.5f * (prevIn + x);
        prevIn = x;
        return makeup * 0.5f * (softSat (drive * mid) + softSat (drive * x));
    }
};

struct DelayLine
{
    std::vector<float> buf;
    int writePos = 0;
    void prepare (int maxSamples)
    {
        buf.assign ((size_t) juce::jmax (16, maxSamples), 0.0f);
        writePos = 0;
    }
    void clear() noexcept
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        writePos = 0;
    }
    void write (float x) noexcept
    {
        buf[(size_t) writePos] = x;
        if (++writePos >= (int) buf.size())
            writePos = 0;
    }
    float read (float delaySamples) const noexcept
    {
        const int size = (int) buf.size();
        const float d = juce::jlimit (1.0f, (float) size - 4.0f, delaySamples);
        float pos = (float) writePos - d;
        while (pos < 0.0f)
            pos += (float) size;
        const int i1 = (int) pos;
        const float frac = pos - (float) i1;
        auto at = [&] (int i) noexcept
        {
            i %= size;
            if (i < 0) i += size;
            return buf[(size_t) i];
        };
        const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * frac + c2) * frac + c1) * frac + y1;
    }
};

struct OnePole
{
    float z = 0.0f, coeff = 0.0f;
    void setLowpass (double freq, double sr) noexcept
    {
        coeff = (float) std::exp (-juce::MathConstants<double>::twoPi
                                  * juce::jlimit (10.0, sr * 0.45, freq) / sr);
    }
    void reset() noexcept { z = 0.0f; }
    float lowpass (float x) noexcept
    {
        z = x + coeff * (z - x);
        return z;
    }
    float highpass (float x) noexcept { return x - lowpass (x); }
};

struct BiquadLP
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
    void set (double freq, double q, double sr) noexcept
    {
        const double w = juce::MathConstants<double>::twoPi
                         * juce::jlimit (20.0, sr * 0.45, freq) / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cw = std::cos (w), a0 = 1.0 + alpha;
        b0 = (float) ((1.0 - cw) * 0.5 / a0);
        b1 = (float) ((1.0 - cw) / a0);
        b2 = b0;
        a1 = (float) (-2.0 * cw / a0);
        a2 = (float) ((1.0 - alpha) / a0);
    }
    void reset() noexcept { x1 = x2 = y1 = y2 = 0.0f; }
    float process (float x) noexcept
    {
        const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};

// Schroeder allpass (spring dispersion).
struct Allpass
{
    DelayLine line;
    float delaySamples = 100.0f;
    float gain = 0.62f;
    void prepare (double sr, double delayMs, float g)
    {
        line.prepare ((int) (sr * 0.09) + 8);
        delaySamples = (float) (delayMs * 0.001 * sr);
        gain = g;
    }
    void clear() noexcept { line.clear(); }
    float process (float x) noexcept
    {
        const float d = line.read (delaySamples);
        line.write (x + gain * d);
        return d - gain * x;
    }
};

} // namespace re2dsp

class DjddRe2Processor final : public DjddProcessor
{
public:
    DjddRe2Processor();

    juce::AudioProcessorEditor* createEditor() override;

    static constexpr int numModes = 11;

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer,
                       juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createLayout();
    void clearState() noexcept;

    struct Channel
    {
        re2dsp::DelayLine tape;
        re2dsp::BiquadLP toneLp;
        re2dsp::OnePole loopHp;
        re2dsp::OversampledSat sat;
        std::array<re2dsp::BiquadLP, 3> headLp;  // per-head HF rolloff
        std::array<re2dsp::Allpass, 4> spring;
        re2dsp::OnePole springLp;
        float springFb = 0.0f;
    };
    std::array<Channel, 2> channels;

    juce::SmoothedValue<float> echoGain, reverbGain, feedbackGain, inputGate;
    juce::SmoothedValue<float> headGain[3], springGate;
    // Motor inertia: multiplicative (log-domain) glide of the base delay
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> baseMs;
    double wowPhase = 0.0, flutterPhase = 0.0, driftPhase = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddRe2Processor)
};
