#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "DjddLookAndFeel.h"
#include "DjddProcessor.h"

#include <memory>

//==============================================================================
/**
    A labelled rotary knob bound to an APVTS parameter: uppercase label on
    top, knob in the middle, live value readout underneath. Fine drag is
    enabled (hold Shift for extra-fine), double-click resets to the
    parameter's default value.
*/
class DjddKnob : public juce::Component
{
public:
    DjddKnob (juce::AudioProcessorValueTreeState& apvts,
              const juce::String& paramId,
              const juce::String& label,
              const juce::String& suffix = "");

    void paint (juce::Graphics& g) override;
    void resized() override;


    juce::Slider slider;

private:
    void updateValueLabel();

    juce::String suffix;
    juce::Label nameLabel;
    juce::Label valueLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddKnob)
};

//==============================================================================
/** A pill toggle bound to an APVTS bool parameter. */
class DjddToggle : public juce::Component
{
public:
    DjddToggle (juce::AudioProcessorValueTreeState& apvts,
                const juce::String& paramId,
                const juce::String& label);

    void resized() override;

    juce::ToggleButton button;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddToggle)
};

//==============================================================================
/**
    A labelled combo box bound to an APVTS parameter. If the parameter is
    an AudioParameterChoice its choices are loaded automatically.
*/
class DjddCombo : public juce::Component
{
public:
    DjddCombo (juce::AudioProcessorValueTreeState& apvts,
               const juce::String& paramId,
               const juce::String& label);

    void paint (juce::Graphics& g) override;
    void resized() override;

    juce::ComboBox comboBox;

private:
    juce::Label nameLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddCombo)
};

//==============================================================================
/**
    Shared editor shell for every DJDD plugin: no top bar; a footer
    (licence status, centred plugin name, DJDD), resizable window, and the
    Acid Flyer activation splash (serial entry, Activate, Buy link; no demo mode).

    Subclasses add their controls as children and position them inside
    contentArea() from their own resized(). Calling
    DjddEditorBase::resized() first is recommended but not required - the
    overlay keeps itself sized to the window either way. Subclasses set
    the default window size with setSize() after the base constructor.
*/
class DjddEditorBase : public juce::AudioProcessorEditor,
                       private juce::Timer
{
public:
    DjddEditorBase (DjddProcessor& processor,
                    const juce::String& title,
                    const juce::String& subtitle);

    ~DjddEditorBase() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    /** Every DJDD editor renders at 60% of its design size (Bobby,
        21 Dec 2026): the host scale is multiplied by 0.6, so layout,
        aspect ratio and resize limits stay in design coordinates while
        the window the host/standalone shows is 60% in each dimension.
        Resizing still works — it just operates on the scaled window. */
    static constexpr float uiScale = 0.6f;
    void setScaleFactor (float newScale) override;

protected:
    /** The area above the footer for plugin controls. */
    juce::Rectangle<int> contentArea();

    DjddProcessor& djddProcessor;

private:
    class ActivationOverlay;

    void timerCallback() override;
    void refreshOverlayVisibility();

    juce::String title;
    juce::String subtitle;
    DjddLookAndFeel lookAndFeel;
    std::unique_ptr<ActivationOverlay> overlay;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddEditorBase)
};
