#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <cmath>
#include <vector>

// RV-6 — Boss RV-6 style reverb (8 modes). Ported from the RV-6 Max for
// Live device, upgraded from its Schroeder combs to a proper stereo
// 8-line feedback delay network (Hadamard mixing, per-line RT60 decay
// gains and damping, input diffusion allpasses, decorrelated output
// taps). Modes are decay/damping/predelay/diffusion presets over the
// FDN, plus: +Delay (375 ms echo feed + direct tap), Shimmer (+12
// pitch regeneration into the tank), Dynamic (sidechain ducking),
// Spring (dispersive allpass chain + band resonance), Modulate
// (chorused tank lengths). Tone is a tilt: wet lowpass sweep
// (1.2k-20k, near-neutral at noon) plus a low shelf.
// ON/OFF gates the input so tails ring out.

namespace rv6dsp
{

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

struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
    void setLowpass (double freq, double q, double sr) noexcept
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
    void setBandpass (double freq, double q, double sr) noexcept
    {
        const double w = juce::MathConstants<double>::twoPi
                         * juce::jlimit (20.0, sr * 0.45, freq) / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cw = std::cos (w), a0 = 1.0 + alpha;
        b0 = (float) (alpha / a0);
        b1 = 0.0f;
        b2 = (float) (-alpha / a0);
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

struct Allpass
{
    DelayLine line;
    float delaySamples = 100.0f;
    float gain = 0.5f;
    void prepare (double sr, double delayMs, float g)
    {
        line.prepare ((int) (sr * 0.08) + 8);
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

// +12 semitone pitch shifter: dual crossfaded shrinking delay taps.
struct PitchUp
{
    DelayLine line;
    float phase = 0.0f;
    float windowSamples = 2880.0f;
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

// Stereo 8-line FDN. One shared tank: L input feeds even lines, R odd
// lines (alternating signs); L/R outputs use different sign patterns
// over the line outputs for decorrelation.
struct Fdn
{
    static constexpr int kLines = 8;
    std::array<DelayLine, kLines> lines;
    std::array<float, kLines> baseLengths {};   // samples at size = 1
    std::array<OnePole, kLines> damp;
    std::array<OnePole, kLines> lowCut;
    double sampleRate = 48000.0;

    void prepare (double sr)
    {
        sampleRate = sr;
        // Mutually prime-ish lengths (ms), spread for a dense tail
        const double ms[kLines] = { 23.9, 29.7, 34.1, 39.7, 45.3, 52.1, 61.7, 71.3 };
        for (int i = 0; i < kLines; ++i)
        {
            lines[(size_t) i].prepare ((int) (sr * 0.35) + 16);
            baseLengths[(size_t) i] = (float) (ms[i] * 0.001 * sr);
            damp[(size_t) i].reset();
            lowCut[(size_t) i].setLowpass (120.0, sr);
            lowCut[(size_t) i].reset();
        }
    }
    void clear() noexcept
    {
        for (auto& l : lines) l.clear();
        for (auto& d : damp) d.reset();
        for (auto& d : lowCut) d.reset();
    }
    void setDamping (double dampHz) noexcept
    {
        for (auto& d : damp)
            d.setLowpass (dampHz, sampleRate);
    }
    // size scales line lengths; rt60 sets per-line decay gains;
    // modDepthMs choruses line lengths.
    void process (float inL, float inR, float& outL, float& outR,
                  float size, float rt60,
                  float modDepthMs, double lfoPhase) noexcept
    {
        float y[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            const float mod = modDepthMs * 0.001f * (float) sampleRate
                * std::sin (juce::MathConstants<float>::twoPi
                            * (float) lfoPhase + (float) i * 0.785f);
            const float len = juce::jmax (16.0f,
                baseLengths[(size_t) i] * size + mod);
            float s = lines[(size_t) i].read (len);
            s = damp[(size_t) i].lowpass (s);
            s = lowCut[(size_t) i].highpass (s);
            // Per-line gain for the target RT60 at this line's period
            const float periodSec = len / (float) sampleRate;
            const float g = std::pow (10.0f, -3.0f * periodSec
                                             / juce::jmax (0.05f, rt60));
            y[i] = s * juce::jmin (g, 0.985f);
        }
        // 8x8 Hadamard mixing (FWHT), normalised
        float m[kLines];
        for (int i = 0; i < kLines; ++i) m[i] = y[i];
        for (int step = 1; step < kLines; step <<= 1)
            for (int i = 0; i < kLines; i += step << 1)
                for (int j = 0; j < step; ++j)
                {
                    const float a = m[i + j], b = m[i + j + step];
                    m[i + j] = a + b;
                    m[i + j + step] = a - b;
                }
        const float norm = 0.35355f; // 1/sqrt(8)
        static constexpr float inSign[kLines] = { 1, -1, 1, -1, -1, 1, -1, 1 };
        for (int i = 0; i < kLines; ++i)
        {
            const float input = (i % 2 == 0 ? inL : inR) * inSign[i] * 0.5f;
            lines[(size_t) i].write (input + m[i] * norm);
        }
        static constexpr float tapL[kLines] = { 1, 1, -1, 1, -1, -1, 1, -1 };
        static constexpr float tapR[kLines] = { -1, 1, 1, -1, 1, -1, -1, 1 };
        outL = outR = 0.0f;
        for (int i = 0; i < kLines; ++i)
        {
            outL += tapL[i] * y[i];
            outR += tapR[i] * y[i];
        }
        outL *= 0.35f;
        outR *= 0.35f;
    }
};

} // namespace rv6dsp

class DjddRv6Processor final : public DjddProcessor
{
public:
    DjddRv6Processor();

    juce::AudioProcessorEditor* createEditor() override;

    enum Mode
    {
        modePlusDelay = 0, modeShimmer, modeDynamic, modeRoom,
        modeHall, modePlate, modeSpring, modeModulate, numModes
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
        rv6dsp::DelayLine predelay;
        std::array<rv6dsp::Allpass, 4> diffusion;
        rv6dsp::DelayLine echo;          // +Delay mode
        rv6dsp::PitchUp pitch;           // Shimmer
        rv6dsp::OnePole shimmerLp;
        std::array<rv6dsp::Allpass, 4> springChain;
        rv6dsp::Biquad springBp;
        rv6dsp::Biquad toneLp;
        rv6dsp::OnePole toneLow;   // TONE tilt low shelf
        float env = 0.0f;                // Dynamic ducking
        float springFb = 0.0f;
    };
    std::array<Channel, 2> channels;
    rv6dsp::Fdn fdn;

    juce::SmoothedValue<float> wetGain, inputGate, sizeSmooth, rt60Smooth;
    double lfoPhase = 0.0;
    int currentMode = modeHall;
    int pendingMode = modeHall;
    float modeFade = 1.0f;
    bool modeFadingOut = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddRv6Processor)
};
