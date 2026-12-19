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
    Shared editor shell for every DJDD plugin: header with the DJDD logo,
    product title and subtitle, a footer, resizable window, and the
    activation overlay (serial entry, Activate, Buy link, Continue demo).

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

protected:
    /** The area below the header and above the footer for plugin controls. */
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
    bool overlayDismissed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddEditorBase)
};
