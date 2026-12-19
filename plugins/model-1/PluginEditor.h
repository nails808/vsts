#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <memory>

//==============================================================================
// MODEL 1 editor: a tall, narrow PLAYdifferently MODEL 1 channel
// strip drawn in code -- flat black panel, white print,
// plain flat knobs with a thin pointer line and value arc,
// DRIVE at the top (its arc is red, brightening as drive rises,
// like the hardware's illuminated shaft), then the CONTOUR / SCULPT section in hardware
// order: LPF contour, Sculpt FREQ, Sculpt CUT/BOOST, HPF contour --
// the contour pair flanking the sculpt pair.
//
// Parameters (see PluginProcessor.cpp): "drive" 0..100 % (default
// 0), "lpf" 0..100 % contour (200 Hz..20 kHz, default 100 = flat),
// "freq" 0..100 % sculpt centre (60 Hz..7.7 kHz, default 50),
// "gain" -100..+100 % CUT/BOOST (+8 / -20 dB, default 0, centre
// detent), "hpf" 0..100 % contour (15 Hz..1.5 kHz, default 0 =
// flat). Readouts mirror those mappings.

namespace djdd_model1_editor
{

/** MODEL 1 flat knob: near-black circle, flat inner cap, thin
    white pointer, value arc (red for DRIVE, amber from centre
    for the bipolar CUT/BOOST, white otherwise). */
class Model1KnobLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    Model1KnobLookAndFeel (bool isDriveIn, bool isBipolarIn)
        : isDrive (isDriveIn), isBipolar (isBipolarIn) {}

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;

private:
    bool isDrive = false;
    bool isBipolar = false;
};

/**
    One strip control: printed label above the knob, fine tick ring
    (centre detent tick on CUT/BOOST), scale print and a readout
    pill below. Vertical drag, Shift for fine drag, double-click
    resets to the parameter default.
*/
class StripKnob final : public juce::Component
{
public:
    enum class Kind { drive, lowPassContour, sculptFreq, cutBoost, highPassContour };

    StripKnob (juce::AudioProcessorValueTreeState& apvts,
               const juce::String& paramId,
               const juce::String& label,
               const juce::String& leftPrint,
               const juce::String& rightPrint,
               Kind kindIn);
    ~StripKnob() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::String readoutText() const;

    juce::String name;
    juce::String leftText;
    juce::String rightText;
    Kind kind;

    Model1KnobLookAndFeel lookAndFeel;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;

    juce::Rectangle<int> knobBounds;
    juce::Rectangle<int> labelBounds;
    juce::Rectangle<int> scaleBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StripKnob)
};

} // namespace djdd_model1_editor

//==============================================================================
class DjddModel1Editor final : public DjddEditorBase
{
public:
    explicit DjddModel1Editor (DjddModel1Processor& processor);

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    // Hardware strip order, top to bottom.
    djdd_model1_editor::StripKnob driveKnob, lpfKnob, freqKnob, gainKnob, hpfKnob;

    juce::Rectangle<int> contourCaptionBounds;
    juce::Rectangle<int> sculptCaptionBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddModel1Editor)
};
