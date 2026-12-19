#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <memory>

//==============================================================================
// Xone EQ editor: a tall, narrow Xone:92-style channel EQ strip drawn
// entirely in code -- flat silver panel, dark print, HI / HI MID /
// LO MID / LO stacked top to bottom, flat black knobs with
// colour-coded caps (cyan / green / amber / red, high to low),
// centre detents, "-inf"/"-30" cut print bottom-left and "+6"
// bottom-right, exactly the hardware's asymmetric scale.
//
// Parameters (see PluginProcessor.cpp): "hi" / "hiMid" / "loMid" /
// "lo" are -100..+100 % with 0 (centre) flat. HI and LO kill fully
// (square-law to -inf), the mids cut to -30 dB, everything boosts
// +6 dB. The dB readout mirrors that mapping.

namespace djdd_xone_eq_editor
{

/** Xone-style flat knob: dark circle, colour-coded cap,
    white pointer line, value arc from the centre detent. */
class XoneKnobLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit XoneKnobLookAndFeel (juce::Colour capColourIn)
        : capColour (capColourIn) {}

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;

private:
    juce::Colour capColour;
};

/**
    One EQ band: printed band label + frequency above the knob, tick
    ring with a coloured centre-detent marker, cut/boost scale print
    and a dB readout pill below. Vertical drag, Shift for fine drag,
    double-click resets to centre flat.
*/
class BandKnob final : public juce::Component
{
public:
    BandKnob (juce::AudioProcessorValueTreeState& apvts,
              const juce::String& paramId,
              const juce::String& bandName,
              const juce::String& frequencyPrint,
              const juce::String& cutPrint,
              juce::Colour capColour,
              bool kills);
    ~BandKnob() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::String readoutText() const;

    juce::String name;
    juce::String frequency;
    juce::String cut;
    juce::Colour cap;
    bool bandKills = false;

    XoneKnobLookAndFeel lookAndFeel;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;

    juce::Rectangle<int> knobBounds;
    juce::Rectangle<int> labelBounds;
    juce::Rectangle<int> scaleBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandKnob)
};

} // namespace djdd_xone_eq_editor

//==============================================================================
class DjddXoneEqEditor final : public DjddEditorBase
{
public:
    explicit DjddXoneEqEditor (DjddXoneEqProcessor& processor);

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    djdd_xone_eq_editor::BandKnob hiKnob, hiMidKnob, loMidKnob, loKnob;

    juce::Rectangle<int> captionBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddXoneEqEditor)
};
