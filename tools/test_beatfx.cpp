// Headless regression tests for DJM Beat FX tempo sync + hardware
// band law: wet on selected bands, dry passes on unselected bands
// (all selected = 100% wet).
// Run with DJDD_LICENSE_BYPASS=1. Exit 0 = pass.
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (true);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

static void setParam (juce::AudioProcessor& proc, const char* name, float value)
{
    for (auto* p : proc.getParameters())
        if (p->getName (64) == name)
        {
            // value is in the parameter's plain range; convert via range
            auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p);
            p->setValueNotifyingHost (rp != nullptr ? rp->convertTo0to1 (value) : value);
            return;
        }
    std::printf ("FAIL param not found: %s\n", name);
}

// Render `seconds` of audio; impulse at impulseAtSec (or -1). Returns buffer ch0.
static std::vector<float> render (double bpm, double startPpq, int effect,
                                  float amount, double seconds, double impulseAtSec,
                                  float dc = 0.0f, bool low = true, bool mid = true,
                                  bool high = true, double sineHz = 0.0)
{
    const double sr = 48000.0;
    const int block = 512;
    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    FakePlayHead head; head.bpm = bpm; head.ppq = startPpq;
    proc->setPlayHead (&head);
    proc->prepareToPlay (sr, block);
    setParam (*proc, "Beat FX", (float) effect);
    setParam (*proc, "Beat", 5.0f);        // 1/1
    setParam (*proc, "Amount", amount);
    setParam (*proc, "Low Band", low ? 1.0f : 0.0f);
    setParam (*proc, "Mid Band", mid ? 1.0f : 0.0f);
    setParam (*proc, "High Band", high ? 1.0f : 0.0f);
    const int total = (int) (seconds * sr);
    std::vector<float> out;
    out.reserve ((size_t) total);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    int done = 0;
    while (done < total)
    {
        buf.clear();
        for (int n = 0; n < block; ++n)
        {
            const int idx = done + n;
            float v = dc;
            if (sineHz > 0.0)
                v = 0.5f * (float) std::sin (6.28318530718 * sineHz * idx / sr);
            if (impulseAtSec >= 0 && idx == (int) (impulseAtSec * sr)) v = 1.0f;
            buf.setSample (0, n, v);
            buf.setSample (1, n, v);
        }
        head.ppq = startPpq + (double) done / sr * bpm / 60.0;
        proc->processBlock (buf, midi);
        for (int n = 0; n < block; ++n) out.push_back (buf.getSample (0, n));
        done += block;
    }
    return out;
}

static int peakIndex (const std::vector<float>& v, int from, int to)
{
    int best = from; float bv = 0;
    for (int i = from; i < juce::jmin (to, (int) v.size()); ++i)
        if (std::abs (v[(size_t) i]) > bv) { bv = std::abs (v[(size_t) i]); best = i; }
    return best;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    int fails = 0;
    const double sr = 48000.0;

    // 1) Tempo sync: Delay 1/1 repeat time scales with host BPM.
    for (double bpm : { 120.0, 140.0 })
    {
        auto out = render (bpm, 0.0, 0, 100.0f, 2.0, 0.25);
        const int impulse = (int) (0.25 * sr);
        const int pk = peakIndex (out, impulse + 4800, (int) out.size());
        const double repeatSec = (pk - impulse) / sr;
        const double expected = 60.0 / bpm;
        const bool ok = std::abs (repeatSec - expected) < 0.02;
        std::printf ("%s tempo %.0f BPM: repeat %.4fs expected %.4fs\n",
                     ok ? "PASS" : "FAIL", bpm, repeatSec, expected);
        if (! ok) ++fails;

        // 2) 100% wet: no dry impulse at input time.
        float dryPeak = 0;
        for (int i = impulse; i < impulse + 240; ++i)
            dryPeak = juce::jmax (dryPeak, std::abs (out[(size_t) i]));
        const float wetPeak = std::abs (out[(size_t) pk]);
        const bool wetOk = dryPeak < 0.05f && wetPeak > 0.2f;
        std::printf ("%s 100%% wet %.0f BPM: dryPeak %.4f wetPeak %.4f\n",
                     wetOk ? "PASS" : "FAIL", bpm, dryPeak, wetPeak);
        if (! wetOk) ++fails;
    }

    // 3) Trans gate phase-locked to PPQ: start at ppq 0.75 (second
    //    half of 1/1 cycle, depth 100% => gate shut), DC input.
    {
        auto out = render (120.0, 0.75, 10, 100.0f, 1.0, -1.0, 0.5f);
        float early = 0; // 50..115 ms: still in shut half until ppq 1.0 (125 ms)
        for (int i = 2400; i < 5500; ++i) early = juce::jmax (early, std::abs (out[(size_t) i]));
        float later = 0; // ppq 1.0..1.5 open half: 125..375 ms
        for (int i = 14400; i < 16800; ++i) later = juce::jmax (later, std::abs (out[(size_t) i]));
        const bool ok = early < 0.05f && later > 0.2f;
        std::printf ("%s trans PPQ phase: shut %.4f open %.4f\n",
                     ok ? "PASS" : "FAIL", early, later);
        if (! ok) ++fails;
    }

    // 4) Hardware band law: 60 Hz sine lives in the Low band.
    //    Delay 1/1 @120 BPM: nothing wet until the 0.5 s repeat.
    //    Low deselected => dry low passes immediately (early RMS
    //    high); all selected => 100% wet (early RMS ~0).
    {
        auto rmsEarly = [] (const std::vector<float>& v)
        {
            double acc = 0; int n = 0;
            for (int i = 4800; i < 14400 && i < (int) v.size(); ++i)
            { acc += (double) v[(size_t) i] * v[(size_t) i]; ++n; }
            return std::sqrt (acc / juce::jmax (1, n));
        };
        auto allSel = render (120.0, 0.0, 0, 100.0f, 1.0, -1.0, 0.0f,
                              true, true, true, 60.0);
        auto lowOff = render (120.0, 0.0, 0, 100.0f, 1.0, -1.0, 0.0f,
                              false, true, true, 60.0);
        const double rmsAll = rmsEarly (allSel);
        const double rmsLow = rmsEarly (lowOff);
        const bool ok = rmsAll < 0.02 && rmsLow > 0.15;
        std::printf ("%s band law: all-selected earlyRMS %.4f (wet), "
                     "low-deselected earlyRMS %.4f (dry passes)\n",
                     ok ? "PASS" : "FAIL", rmsAll, rmsLow);
        if (! ok) ++fails;
    }

    std::printf (fails ? "RESULT FAIL (%d)\n" : "RESULT PASS\n", fails);
    return fails ? 1 : 0;
}
