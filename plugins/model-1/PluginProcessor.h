#pragma once

#include "../../shared/DjddProcessor.h"

#include <array>
#include <atomic>
#include <cmath>
#include <vector>

// MODEL 1 -- PLAYdifferently MODEL 1 channel strip, ported from the
// DJDD Max for Live device: DRIVE, Sculpt semi-parametric bell
// (FREQ + CUT/BOOST), and contour HPF/LPF.
//
// Signal order follows the M4L build script: Drive -> Sculpt ->
// contour HPF -> contour LPF -> safety ceiling.
//
// Controls (M4L ranges/defaults): DRIVE 0-100 % (0 = clean), HPF
// contour 0-100 % (0 = open 12 Hz, 100 = 1.5 kHz, default 0), LPF
// contour 0-100 % (100 = open 22 kHz, 0 = 200 Hz, default 100),
// Sculpt FREQ 0-100 % log 60 Hz-7.7 kHz (default 50; 7.0 octaves,
// matching the published "almost seven octaves"), CUT/BOOST
// -100..+100 % centre flat, +8 dB boost / -20 dB cut, wide Q.
//
// Drive follows the hardware mechanism (manual): the knob lowers
// the preamp clip threshold (> +20 dBu clean fully CCW, clipping
// from about -4 dBu fully CW) rather than adding gain, with
// make-up gain linked in at extreme settings only. Modelled as a
// soft-knee tanh clipper at 4x oversampling (windowed-sinc
// polyphase) whose threshold falls 3.0 -> 0.28 over the travel,
// small-signal gain unity throughout, blended in over the first
// part of the travel against a dry copy delayed by the
// oversampler's 15-sample group delay (reported as plugin
// latency), so DRIVE 0 is exactly dry. Sculpt is a
// true peaking biquad (wide Q 0.65 boost / 0.55 cut) instead of
// the M4L's summed bandpass. Contours are low-Q (Q = 0.5, no
// peak, cut-only) 12 dB/oct TPT state-variable filters; their
// exact hardware ranges/slope are unpublished (the manual shows
// gentle roll-off with high out-of-band attenuation), so the M4L
// ranges are kept, with each contour blended to dry over the
// last 10 % of travel towards open -- at Q = 0.5 the open ends
// alone are audibly not flat (-3.7 dB at 16 kHz for the LPF),
// and the hardware is flat with the contours open, so the
// default state (DRIVE 0, contours open, Sculpt flat) is exact
// dry apart from the safety ceiling above 0.95.
// See ~/workspace/vsts/docs/fidelity-mixers.md.

namespace djdd_model1
{
struct TptSvf
{
    float ic1 = 0.0f, ic2 = 0.0f;

    void reset() { ic1 = ic2 = 0.0f; }

    // bp is normalised to unity peak gain (k * v1), so hp+bp+lp sums
    // to the input (all-pass) and hp+lp is a true notch at cutoff.
    struct Out { float lp, bp, hp; };

    Out process (float in, float g, float k)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = in - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return { v2, k * v1, in - k * v1 - v2 };
    }
};

// Minimal polyphase windowed-sinc oversampler (no juce_dsp
// dependency). Buffers are allocated in prepare(); process() does
// no allocation. Group delay is 15 input samples (measured
// from the impulse response), reported via setLatencySamples.
struct Oversampler
{
    static constexpr int tapsPerPhase = 16;

    int factor = 2;
    std::vector<float> coeff; // length tapsPerPhase * factor, DC gain 1
    std::array<std::vector<float>, 2> upHist, downHist;
    std::array<int, 2> upPos { 0, 0 }, downPos { 0, 0 };

    void prepare (int newFactor)
    {
        factor = newFactor;
        const int length = tapsPerPhase * factor;
        coeff.assign ((size_t) length, 0.0f);
        const double pi = 3.141592653589793;
        double sum = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const double t = ((double) i - (length - 1) / 2.0) / (double) factor;
            const double x = 0.92 * t; // cutoff just below input Nyquist
            const double sinc = (x == 0.0) ? 1.0 : std::sin (pi * x) / (pi * x);
            const double w = 0.42 - 0.5 * std::cos (2.0 * pi * i / (length - 1))
                           + 0.08 * std::cos (4.0 * pi * i / (length - 1)); // Blackman
            coeff[(size_t) i] = (float) (sinc * w);
            sum += coeff[(size_t) i];
        }
        for (auto& c : coeff)
            c = (float) (c / sum);
        for (int ch = 0; ch < 2; ++ch)
        {
            upHist[(size_t) ch].assign (tapsPerPhase, 0.0f);
            downHist[(size_t) ch].assign ((size_t) length, 0.0f);
            upPos[(size_t) ch] = 0;
            downPos[(size_t) ch] = 0;
        }
    }

    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            std::fill (upHist[(size_t) ch].begin(), upHist[(size_t) ch].end(), 0.0f);
            std::fill (downHist[(size_t) ch].begin(), downHist[(size_t) ch].end(), 0.0f);
            upPos[(size_t) ch] = 0;
            downPos[(size_t) ch] = 0;
        }
    }

    // fn is called once per oversampled sample.
    template <typename Fn>
    float process (int channel, float in, Fn&& fn)
    {
        if (coeff.empty())
            return fn (in);

        const int length = tapsPerPhase * factor;
        auto& uh = upHist[(size_t) channel];
        auto& dh = downHist[(size_t) channel];
        int& up = upPos[(size_t) channel];
        int& down = downPos[(size_t) channel];

        uh[(size_t) up] = in;
        for (int m = 0; m < factor; ++m)
        {
            float upSample = 0.0f;
            for (int k = 0; k < tapsPerPhase; ++k)
            {
                const int idx = (up - k + tapsPerPhase) % tapsPerPhase;
                upSample += uh[(size_t) idx] * coeff[(size_t) (m + k * factor)];
            }
            dh[(size_t) down] = fn (upSample * (float) factor);
            down = (down + 1) % length;
        }
        up = (up + 1) % tapsPerPhase;

        float out = 0.0f;
        for (int j = 0; j < length; ++j)
        {
            const int idx = (down - 1 - j + length) % length;
            out += dh[(size_t) idx] * coeff[(size_t) j];
        }
        return out;
    }
};

inline float softCeiling (float x)
{
    const float a = std::abs (x);
    if (a <= 0.95f)
        return x;
    const float y = 0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f);
    return x < 0.0f ? -y : y;
}
} // namespace djdd_model1

class DjddModel1Processor final : public DjddProcessor
{
public:
    DjddModel1Processor();

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

protected:
    void prepareAudio (double sampleRate, int maxBlockSize) override;
    void processAudio (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

private:
    static ParameterLayout createParameterLayout();
    void updateTargets (bool snap);

    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* hpfParam = nullptr;
    std::atomic<float>* lpfParam = nullptr;
    std::atomic<float>* freqParam = nullptr;
    std::atomic<float>* gainParam = nullptr;

    // All smoothed in knob %; log/dB mappings applied per sample.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>
        drivePct, hpfPct, lpfPct, freqPct, gainPct;

    djdd_model1::Oversampler oversampler; // 4x, for Drive

    struct ChannelState
    {
        // Sculpt peaking biquad, transposed direct-form II.
        float s1 = 0.0f, s2 = 0.0f;
        djdd_model1::TptSvf contourHp, contourLp;
        // Dry copy delayed by the oversampler's 15-sample group
        // delay, for the DRIVE 0 = exactly-dry blend.
        float dryDelay[15] {};
        int dryPos = 0;
        void reset()
        {
            s1 = s2 = 0.0f;
            contourHp.reset();
            contourLp.reset();
            for (auto& d : dryDelay) d = 0.0f;
            dryPos = 0;
        }
    };
    std::array<ChannelState, 2> channels;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddModel1Processor)
};
