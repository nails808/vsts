#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <memory>

//==============================================================================
// UREI 1620 editor: the classic rotary mixer + Bozak isolator drawn
// in code -- flat black panel with cream/gold print and flat
// dark/gold side bars, one big flat-silver LEVEL knob with a numbered
// 0..10 dial, and BASS / MID / TREBLE isolator knobs in a row
// underneath with centre detents and "-inf"/"+6" scale print.
//
// Parameters (see PluginProcessor.cpp): "level" 0..100 % (squared
// taper, default 75 ~ +1 dB, 100 = +6 dB, 0 = silence), "bass" /
// "mid" / "treble" 0..100 % (default 50 = unity, 100 = +6 dB,
// 0 = full kill). Readouts mirror those mappings.

namespace djdd_urei1620_editor
{

/** Flat silver knob: solid circle, flat inner cap, black
    pointer line, gold value arc (from centre on isolator bands). */
class RotaryKnobLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit RotaryKnobLookAndFeel (bool isBipolarIn)
        : isBipolar (isBipolarIn) {}

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;

private:
    bool isBipolar = false;
};

/**
    One rotary control: printed label above the knob, tick ring
    (numbered 0..10 for LEVEL, centre detent tick for the isolator
    bands), scale print and a dB readout pill below. Vertical drag,
    Shift for fine drag, double-click resets to the parameter
    default (LEVEL 75 %, bands centre).
*/
class RotaryKnob final : public juce::Component
{
public:
    enum class Kind { level, isolatorBand };

    RotaryKnob (juce::AudioProcessorValueTreeState& apvts,
                const juce::String& paramId,
                const juce::String& label,
                Kind kindIn,
                float knobFractionIn);
    ~RotaryKnob() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::String readoutText() const;

    juce::String name;
    Kind kind;
    float knobFraction = 0.7f;

    RotaryKnobLookAndFeel lookAndFeel;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;

    juce::Rectangle<int> knobBounds;
    juce::Rectangle<int> labelBounds;
    juce::Rectangle<int> scaleBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RotaryKnob)
};

} // namespace djdd_urei1620_editor

//==============================================================================
class DjddUrei1620Editor final : public DjddEditorBase
{
public:
    explicit DjddUrei1620Editor (DjddUrei1620Processor& processor);

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    djdd_urei1620_editor::RotaryKnob levelKnob, bassKnob, midKnob, trebleKnob;

    juce::Rectangle<int> captionBounds;
    juce::Rectangle<int> isolatorCaptionBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddUrei1620Editor)
};
