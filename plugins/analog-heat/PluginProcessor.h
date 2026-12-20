#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <cmath>
#include <vector>

// ANALOG HEAT +FX — Elektron Analog Heat +FX style stereo sound
// processor: eight distortion circuits (Clean Boost, Saturation,
// Enhancement, Mid Drive, Rough Crunch, Classic Dist, Round Fuzz,
// High Gain), resonant multimode filter (LP2/LP1/BP/HP1/HP2/BS/PK),
// 2-band EQ, noise gate, seven digital FX blocks (Delay, Reverb,
// Chorus, Warble, Bits, Compressor, Bass Focus) with Flow ordering,
// envelope follower + 3 LFOs. Analog circuits are voiced digital
// approximations — see docs/fidelity-analog-heat.md.

namespace heatdsp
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
    void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); writePos = 0; }
    void write (float x) noexcept
    {
        buf[(size_t) writePos] = x;
        if (++writePos >= (int) buf.size()) writePos = 0;
    }
    float read (float delaySamples) const noexcept
    {
        const int size = (int) buf.size();
        const float d = juce::jlimit (1.0f, (float) size - 2.0f, delaySamples);
        float pos = (float) writePos - d;
        while (pos < 0.0f) pos += (float) size;
        const int i0 = (int) pos;
        const float frac = pos - (float) i0;
        const float a = buf[(size_t) i0];
        const float b = buf[(size_t) ((i0 + 1) % size)];
        return a + frac * (b - a);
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
    float lowpass (float x) noexcept { z = x + coeff * (z - x); return z; }
    float highpass (float x) noexcept { return x - lowpass (x); }
};

// RBJ biquad, coefficients set per block.
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void reset() noexcept { x1 = x2 = y1 = y2 = 0; }
    void setCoeffs (double B0, double B1, double B2, double A0, double A1, double A2) noexcept
    {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    void setLowShelf (double freq, double gainDb, double sr) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * juce::jlimit (20.0, sr * 0.45, freq) / sr;
        const double alpha = std::sin (w) / 2.0 * std::sqrt (2.0);
        const double cw = std::cos (w), sq = 2.0 * std::sqrt (A) * alpha;
        setCoeffs (A * ((A + 1) - (A - 1) * cw + sq), 2 * A * ((A - 1) - (A + 1) * cw),
                   A * ((A + 1) - (A - 1) * cw - sq),
                   (A + 1) + (A - 1) * cw + sq, -2 * ((A - 1) + (A + 1) * cw),
                   (A + 1) + (A - 1) * cw - sq);
    }
    void setHighShelf (double freq, double gainDb, double sr) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * juce::jlimit (20.0, sr * 0.45, freq) / sr;
        const double alpha = std::sin (w) / 2.0 * std::sqrt (2.0);
        const double cw = std::cos (w), sq = 2.0 * std::sqrt (A) * alpha;
        setCoeffs (A * ((A + 1) + (A - 1) * cw + sq), -2 * A * ((A - 1) + (A + 1) * cw),
                   A * ((A + 1) + (A - 1) * cw - sq),
                   (A + 1) - (A - 1) * cw + sq, 2 * ((A - 1) - (A + 1) * cw),
                   (A + 1) - (A - 1) * cw - sq);
    }
    void setPeaking (double freq, double q, double gainDb, double sr) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * juce::jlimit (20.0, sr * 0.45, freq) / sr;
        const double alpha = std::sin (w) / (2.0 * q);
        const double cw = std::cos (w);
        setCoeffs (1 + alpha * A, -2 * cw, 1 - alpha * A,
                   1 + alpha / A, -2 * cw, 1 - alpha / A);
    }
    float process (float x) noexcept
    {
        const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};

// State-variable filter giving LP/BP/HP/notch/peak from one core.
struct Svf
{
    float ic1 = 0, ic2 = 0;
    void reset() noexcept { ic1 = ic2 = 0; }
    // type: 0 LP2, 1 LP1, 2 BP, 3 HP1, 4 HP2, 5 BS, 6 PK
    float process (float x, int type, double freq, double reso01, double sr,
                   OnePole& lp1) noexcept
    {
        const double f = juce::jlimit (20.0, sr * 0.45, freq);
        if (type == 1) { lp1.setLowpass (f, sr); return lp1.lowpass (x); }
        if (type == 3) { lp1.setLowpass (f, sr); return lp1.highpass (x); }
        const double g = std::tan (juce::MathConstants<double>::pi * f / sr);
        const double k = 2.0 - 1.96 * juce::jlimit (0.0, 1.0, reso01); // near self-osc at max
        const double a1 = 1.0 / (1.0 + g * (g + k));
        const double a2 = g * a1;
        const double a3 = g * a2;
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = (float) (2.0 * v1 - ic1);
        ic2 = (float) (2.0 * v2 - ic2);
        const double hp = x - k * v1 - v2;
        switch (type)
        {
            case 0: return (float) v2;                    // LP2
            case 2: return (float) (k * v1);              // BP (unity-ish)
            case 4: return (float) hp;                    // HP2
            case 5: return (float) (x - k * v1);          // BS notch
            case 6: return (float) (x + (1.0 + 3.0 * reso01) * k * v1); // PK
            default: return (float) v2;
        }
    }
};

struct FdnReverb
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
            damp[(size_t) i].setLowpass (5200.0, sr);
            damp[(size_t) i].reset();
        }
    }
    void clear() noexcept { for (auto& l : lines) l.clear(); for (auto& d : damp) d.reset(); }
    float process (float x, float feedback) noexcept
    {
        float y[kLines];
        for (int i = 0; i < kLines; ++i)
            y[i] = damp[(size_t) i].lowpass (lines[(size_t) i].read (lengths[(size_t) i]));
        const float s = feedback * 0.5f;
        const float m[kLines] = { s * ( y[0] + y[1] + y[2] + y[3]),
                                  s * ( y[0] - y[1] + y[2] - y[3]),
                                  s * ( y[0] + y[1] - y[2] - y[3]),
                                  s * ( y[0] - y[1] - y[2] + y[3]) };
        for (int i = 0; i < kLines; ++i)
            lines[(size_t) i].write (x * 0.5f + m[i]);
        return 0.5f * (y[0] - y[1] + y[2] - y[3]);
    }
};

} // namespace heatdsp

class DjddAnalogHeatProcessor final : public DjddProcessor
{
public:
    DjddAnalogHeatProcessor();
    juce::AudioProcessorEditor* createEditor() override;

    enum Circuit { cleanBoost = 0, saturation, enhancement, midDrive,
                   roughCrunch, classicDist, roundFuzz, highGain, numCircuits };

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createLayout();
    float param (const char* id) const
    {
        return apvts.getRawParameterValue (id)->load();
    }

    struct Channel
    {
        // Heat voicing filters
        heatdsp::OnePole preHp, preLp, postLp, exciterHp;
        heatdsp::Biquad eqLowBq, eqHighBq, midBq;
        heatdsp::Svf svf;
        heatdsp::OnePole svfLp1;
        float satPrev = 0.0f;
        // FX
        heatdsp::DelayLine delay, chorus, warble, predelay;
        heatdsp::OnePole delayLp, delayHp;
        heatdsp::FdnReverb reverb;
        float bitsHold = 0.0f;
        int bitsCounter = 0;
        float gateGain = 1.0f;
        heatdsp::OnePole bassLp;
    };
    std::array<Channel, 2> channels;

    float envFollow = 0.0f;
    float compGain = 1.0f;
    double lfoPhase[3] = { 0, 0, 0 };
    double chorusPhase = 0.0, warblePhase = 0.0, warbleRand = 0.0, warbleTarget = 0.0;
    juce::Random random;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddAnalogHeatProcessor)
};
