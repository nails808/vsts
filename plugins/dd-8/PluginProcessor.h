#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <cmath>
#include <vector>

// DD-8 — Boss DD-8 style digital delay (10 modes, LOOP excluded).
// Ported from the DD-8 Max for Live device, upgraded: cubic-interpolated
// delay lines, smoothed parameters, analogue-style feedback voicing per
// mode (BBD darkening + companding-ish saturation, tape wow/flutter),
// buffered ping-pong reverse playback, pitch-up regeneration for SHIM,
// swelling feedback for WARP, gated stutter for GLT and a small FDN
// reverb tail for +RV. ON/OFF gates the input so tails ring out.

namespace dd8dsp
{

inline float softSat (float x) noexcept { return std::tanh (x); }

// 2x oversampled tanh saturation (linear-interp upsample, averaged
// downsample) — keeps feedback-loop saturation from aliasing harshly.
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

// Circular delay line with Catmull-Rom cubic interpolation.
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

// One-pole lowpass / highpass pair with per-block coefficient updates.
struct OnePole
{
    float z = 0.0f, coeff = 0.0f; // coeff = exp(-2pi f / sr)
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

// RBJ biquad lowpass (used for the steeper analogue/tape loop voicing).
struct BiquadLP
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
    void set (double freq, double q, double sr) noexcept
    {
        const double w = juce::MathConstants<double>::twoPi
                         * juce::jlimit (20.0, sr * 0.45, freq) / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cw = std::cos (w);
        const double a0 = 1.0 + alpha;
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

// Schroeder allpass diffuser.
struct Allpass
{
    DelayLine line;
    float delaySamples = 100.0f;
    float gain = 0.5f;
    void prepare (double sr, double delayMs, float g)
    {
        line.prepare ((int) (sr * 0.05) + 8);
        delaySamples = (float) (delayMs * 0.001 * sr);
        gain = g;
    }
    void clear() noexcept { line.clear(); }
    float process (float x) noexcept
    {
        const float d = line.read (delaySamples);
        const float v = x + gain * d;
        line.write (v);
        return d - gain * x;
    }
};

// +12 semitone pitch shifter: dual crossfaded shrinking delay taps,
// Hann windows (sin^2 pair sums to unity).
struct PitchUp
{
    DelayLine line;
    float phase = 0.0f;
    float windowSamples = 2880.0f; // 60 ms @ 48k
    void prepare (double sr)
    {
        line.prepare ((int) (sr * 0.15) + 8);
        windowSamples = (float) (0.060 * sr);
        phase = 0.0f;
    }
    void clear() noexcept { line.clear(); phase = 0.0f; }
    float process (float x) noexcept
    {
        line.write (x);
        phase += 1.0f / windowSamples;
        if (phase >= 1.0f)
            phase -= 1.0f;
        const float phase2 = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
        const float g1 = std::sin (juce::MathConstants<float>::pi * phase);
        const float g2 = std::sin (juce::MathConstants<float>::pi * phase2);
        return g1 * g1 * line.read ((1.0f - phase) * windowSamples + 2.0f)
             + g2 * g2 * line.read ((1.0f - phase2) * windowSamples + 2.0f);
    }
};

// Small 4-line FDN reverb tail for +RV mode.
struct FdnTail
{
    static constexpr int kLines = 4;
    std::array<DelayLine, kLines> lines;
    std::array<float, kLines> lengths {};
    std::array<OnePole, kLines> damp;
    void prepare (double sr)
    {
        const double ms[kLines] = { 29.7, 37.1, 43.7, 51.3 };
        for (int i = 0; i < kLines; ++i)
        {
            lines[(size_t) i].prepare ((int) (sr * 0.12) + 8);
            lengths[(size_t) i] = (float) (ms[i] * 0.001 * sr);
            damp[(size_t) i].setLowpass (4500.0, sr);
            damp[(size_t) i].reset();
        }
    }
    void clear() noexcept
    {
        for (auto& l : lines) l.clear();
        for (auto& d : damp) d.reset();
    }
    float process (float x) noexcept
    {
        float y[kLines];
        for (int i = 0; i < kLines; ++i)
            y[i] = damp[(size_t) i].lowpass (lines[(size_t) i].read (lengths[(size_t) i]));
        // 4x4 Hadamard mix, feedback gain 0.72 baked in
        const float s = 0.72f * 0.5f;
        const float m[kLines] = { s * ( y[0] + y[1] + y[2] + y[3]),
                                  s * ( y[0] - y[1] + y[2] - y[3]),
                                  s * ( y[0] + y[1] - y[2] - y[3]),
                                  s * ( y[0] - y[1] - y[2] + y[3]) };
        for (int i = 0; i < kLines; ++i)
            lines[(size_t) i].write (x * 0.5f + m[i]);
        return 0.5f * (y[0] - y[1] + y[2] - y[3]);
    }
};

// Buffered reverse playback: capture one segment while the previous
// segment plays backwards (ping-pong), short raised-cosine fades at the
// segment joins. Segment length latches at each segment start.
struct ReverseEngine
{
    std::array<std::vector<float>, 2> seg;
    int writeBuf = 0;
    int pos = 0;            // position within current segment
    int segLen = 48000;     // latched segment length (samples)
    int maxLen = 48000;
    float lastOut = 0.0f;

    void prepare (double sr)
    {
        maxLen = (int) (sr * 5.1) + 16;
        for (auto& s : seg)
            s.assign ((size_t) maxLen, 0.0f);
        reset ((int) sr);
    }
    void reset (int initialLen) noexcept
    {
        for (auto& s : seg)
            std::fill (s.begin(), s.end(), 0.0f);
        writeBuf = 0;
        pos = 0;
        segLen = juce::jlimit (256, maxLen, initialLen);
        lastOut = 0.0f;
    }
    // Returns reversed wet sample; input already includes feedback.
    float process (float input, int targetLen) noexcept
    {
        seg[(size_t) writeBuf][(size_t) pos] = input;
        const auto& play = seg[(size_t) (1 - writeBuf)];
        float out = play[(size_t) (segLen - 1 - pos)];
        // fade joins: 2% of segment, max 12 ms worth handled by caller sr
        const int fade = juce::jmax (16, segLen / 50);
        if (pos < fade)
        {
            const float t = (float) pos / (float) fade;
            out *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
        }
        else if (pos >= segLen - fade)
        {
            const float t = (float) (segLen - pos) / (float) fade;
            out *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
        }
        if (++pos >= segLen)
        {
            pos = 0;
            writeBuf = 1 - writeBuf;
            segLen = juce::jlimit (256, maxLen, targetLen);
        }
        lastOut = out;
        return out;
    }
};

} // namespace dd8dsp

class DjddDd8Processor final : public DjddProcessor
{
public:
    DjddDd8Processor();

    juce::AudioProcessorEditor* createEditor() override;

    enum Mode
    {
        modeStandard = 0, modeAnalog, modeTape, modeWarm, modeReverse,
        modePlusRv, modeShim, modeMod, modeWarp, modeGlt, numModes
    };

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer,
                       juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createLayout();
    void clearState() noexcept;

    struct Channel
    {
        dd8dsp::DelayLine delay;
        dd8dsp::BiquadLP loopLp;
        dd8dsp::OnePole loopHp;
        dd8dsp::OversampledSat sat;
        dd8dsp::PitchUp pitch;
        dd8dsp::FdnTail tail;
        dd8dsp::ReverseEngine reverse;
        float env = 0.0f;       // compander / warp envelope
        float swell = 0.0f;
        float gateGain = 1.0f;  // GLT gate smoothing
    };
    std::array<Channel, 2> channels;

    juce::SmoothedValue<float> wetGain, feedbackGain, inputGate;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> delayMs;
    double lfoPhaseWow = 0.0, lfoPhaseFlutter = 0.0, lfoPhaseMod = 0.0;
    double gatePhase = 0.0;
    int currentMode = modeStandard;
    int pendingMode = modeStandard;
    float modeFade = 1.0f;      // 1 = fully in, ramps down/up on switch
    bool modeFadingOut = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddDd8Processor)
};
