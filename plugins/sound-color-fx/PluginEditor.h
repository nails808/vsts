#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <array>
#include <atomic>
#include <memory>

//==============================================================================
// Sound Color FX editor: a tall, narrow DJM channel strip after Bobby's
// reference image -- "SOUND COLOR FX" header (from the shared shell), one
// big COLOR knob (LOW bottom-left, HI bottom-right, centre = off; no
// "LOCK" marking), then six flat backlit rectangular effect buttons in
// 2 columns x 3 rows, Pioneer style: the selected button glows white,
// the rest sit dim. A small OUTPUT trim knob sits at the bottom.
// Everything is drawn in code; no assets.
//
// Parameters (see PluginProcessor.cpp):
//   "effect"  AudioParameterChoice { Space, Dub Echo, Sweep, Noise,
//             Crush, Filter } -- note the choice order differs from the
//             button layout order; see kButtonChoiceIndex in the .cpp.
//   "color"   -100..+100, centre (0) = off.
//   "output"  -60..+6 dB trim, default 0 dB.

namespace djdd_sound_color_fx_editor
{

/** Pioneer-style knob rendering: flat silver outer ring, black body,
    dark cap, thick white pointer line (as in the reference). */
class PioneerKnobLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;
};

/** Rotary slider with a soft centre detent: releasing a drag within a
    few units of the detent value settles exactly onto it, so COLOR can
    be parked precisely at centre = off. Automation is never snapped. */
class DetentSlider final : public juce::Slider
{
public:
    void setDetent (double detentValueIn, double snapWindowIn)
    {
        detentValue = detentValueIn;
        snapWindow = snapWindowIn;
        detentEnabled = true;
    }

    void mouseUp (const juce::MouseEvent& event) override;

private:
    bool detentEnabled = false;
    double detentValue = 0.0;
    double snapWindow = 0.0;
};

/**
    One strip knob: printed name above, tick ring with a detent marker
    and a value arc around the knob, LOW/HI (or -inf/+6) printed at the
    bottom corners and a small readout centred underneath. Vertical
    drag, Shift for fine drag, double-click resets to the default.
*/
class StripKnob final : public juce::Component
{
public:
    enum class Kind { color, output };

    StripKnob (juce::AudioProcessorValueTreeState& apvts,
               const juce::String& paramId,
               const juce::String& name,
               Kind kind);
    ~StripKnob() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::String readoutText() const;
    float valueProportion(); // Slider::valueToProportionOfLength is non-const

    Kind kind;
    juce::String name;

    PioneerKnobLookAndFeel lookAndFeel;
    DetentSlider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;

    juce::Rectangle<int> knobBounds;
    juce::Rectangle<int> nameBounds;
    juce::Rectangle<int> scaleBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StripKnob)
};

/**
    One flat backlit rectangular effect button, Pioneer DJM style:
    dark bezel, solid white lit face with black print when selected, dim
    dark face with cream print when not. Radio behaviour is handled by
    the editor; this component only reports clicks and paints its state.
*/
class EffectButton final : public juce::Button
{
public:
    EffectButton (const juce::String& label, int choiceIndexIn);

    void setSelected (bool shouldBeSelected);
    bool isSelected() const noexcept { return selected; }
    int getChoiceIndex() const noexcept { return choiceIndex; }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override;

private:
    juce::String label; // may contain '\n' for stacked print (DUB / ECHO)
    int choiceIndex;
    bool selected = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EffectButton)
};

} // namespace djdd_sound_color_fx_editor

//==============================================================================
class DjddSoundColorFxEditor final : public DjddEditorBase,
                                     private juce::AudioProcessorValueTreeState::Listener,
                                     private juce::AsyncUpdater
{
public:
    explicit DjddSoundColorFxEditor (DjddSoundColorFxProcessor& processor);
    ~DjddSoundColorFxEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;

    /** Sets the "effect" choice parameter (host-notifying, one gesture)
        and refreshes the button lights immediately. */
    void selectEffect (int choiceIndex);

    /** Re-reads the "effect" parameter and lights the matching button.
        Runs on the message thread; safe after automation/preset loads. */
    void refreshButtons();

    DjddSoundColorFxProcessor& fxProcessor;
    juce::AudioParameterChoice* effectParameter = nullptr;
    std::atomic<float>* effectValue = nullptr;

    djdd_sound_color_fx_editor::StripKnob colorKnob;
    djdd_sound_color_fx_editor::StripKnob outputKnob;
    std::array<std::unique_ptr<djdd_sound_color_fx_editor::EffectButton>, 6> effectButtons;

    // Section divider heights, set in resized(), drawn in paint().
    int dividerY1 = 0;
    int dividerY2 = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddSoundColorFxEditor)
};
