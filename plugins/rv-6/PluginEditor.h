#pragma once

#include "../../shared/DjddComponents.h"
#include "PluginProcessor.h"

#include <functional>
#include <memory>

//==============================================================================
// RV-6 - black enclosure, silver control panel with
// black print, black knobs with white pointers, white body lettering
// (as the hardware; the pale blue was the older RV-5).
// Code-drawn Boss-style pedal editor: cream/blue/green enclosure, printed
// panel, hardware knobs, mode selector with labels around its detents, red
// CHECK LED and a clickable flat footswitch pad. No image assets - the
// hardware layout is rendered flat and clean in PluginEditor.cpp.
// The shared DjddEditorBase still provides the header, footer, resizable
// window and activation overlay; the pedal fills its contentArea().

namespace rv6pedal
{

/** Colours for one flat hardware knob (body, pointer, print). */
struct KnobColours
{
    juce::Colour body, bodyHi, bodyLo, pointer;
    juce::Colour label, readout, tick, arc, skirt;
};

/** Colours for the flat footswitch pad. */
struct PadColours
{
    juce::Colour padHi, padLo, emboss, embossHi, onText;
};

// Vertical layout inside a PedalKnob's bounds, in unscaled pixels. The
// editor uses the same numbers to find the selector knob's centre so the
// printed mode labels land exactly on the detent angles.
inline constexpr float kKnobLabelHeight     = 18.0f;
inline constexpr float kSelectorLabelHeight = 6.0f;
inline constexpr float kKnobReadoutHeight   = 18.0f;

//==============================================================================
/**
    A hardware pedal knob: a rotary Slider subclass that paints its own
    printed label (above), tick ring / value arc, flat knob body with
    pointer line, and a live value readout (below - percent, or the mode
    name for the selector). Vertical drag, Shift for fine drag (velocity
    mode), mouse wheel, arrow keys when focused, double-click resets to
    the parameter default. Bound to the APVTS with a SliderAttachment, so
    host automation moves it exactly like the old DjddKnob did.
*/
class PedalKnob final : public juce::Slider
{
public:
    enum class Kind { percent, mode };

    PedalKnob (juce::AudioProcessorValueTreeState& apvts,
               const juce::String& paramId,
               const juce::String& label,
               Kind kind,
               juce::StringArray modeNames,
               KnobColours colours,
               bool invertModeOrder = false);

    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent& event) override;
    void mouseExit (const juce::MouseEvent& event) override;

    /** Editor layout scale (1.0 at the default window size). */
    void setScale (float newScale) { scale = newScale; repaint(); }

    /** Target knob body diameter in pixels at the current layout. */
    void setKnobDiameter (float diameter) { knobDiameter = diameter; repaint(); }

    /** Extra callback fired after every value change (editor repaint). */
    std::function<void()> onChange;

private:
    juce::String valueText() const;
    void updateTooltip();

    juce::String labelText;
    Kind kind;
    juce::StringArray modeNames;
    KnobColours colours;
    float scale = 1.0f;
    float knobDiameter = 60.0f;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    // Inverted mode selector (RV-6): the parameter's choice order runs
    // counter-clockwise on the hardware face, so the slider position is
    // the hardware detent (0 = fully counter-clockwise) and this
    // attachment maps it to the reversed parameter index. Dragging up
    // still moves the pointer clockwise, detent by detent.
    bool invertModeOrder = false;
    bool dragging = false;
    std::unique_ptr<juce::ParameterAttachment> invertedAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalKnob)
};

//==============================================================================
/**
    The big flat footswitch pad. A ToggleButton bound to the "on"
    parameter with a ButtonAttachment: click (or Space when focused)
    toggles the effect, the pad paints pressed while held down, the
    printed DJDD wordmark sits where BOSS sits on the hardware, and the
    printed "On" legend glows while the effect is engaged.
*/
class Footswitch final : public juce::ToggleButton
{
public:
    Footswitch (juce::AudioProcessorValueTreeState& apvts,
                const juce::String& paramId,
                PadColours colours);

    void paint (juce::Graphics& g) override;

    void setScale (float newScale) { scale = newScale; repaint(); }

private:
    PadColours colours;
    float scale = 1.0f;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Footswitch)
};

//==============================================================================
/** Tiny timer that forwards ticks to a callback (editor state polling). */
class StatePoller final : public juce::Timer
{
public:
    std::function<void()> onTick;
    void timerCallback() override { if (onTick != nullptr) onTick(); }
};

} // namespace rv6pedal

//==============================================================================
class DjddRv6Editor final : public DjddEditorBase
{
public:
    explicit DjddRv6Editor (DjddRv6Processor& processor);
    ~DjddRv6Editor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:

    rv6pedal::PedalKnob elevelKnob;
    rv6pedal::PedalKnob toneKnob;
    rv6pedal::PedalKnob timeKnob;
    rv6pedal::PedalKnob modeKnob;
    rv6pedal::Footswitch footswitch;

    // Pedal geometry computed in resized(), shared with paint().
    juce::Rectangle<float> contentRect, pedalRect, panelRect;
    juce::Point<float> ledCentre, selectorCentre;
    float pedalScale = 1.0f;
    float selectorRadius = 34.0f;
    bool lastOn = true;
    int lastMode = 0;

    // Polls the on/mode state so the LED and the highlighted mode label
    // follow host automation even if a change notification is missed.
    rv6pedal::StatePoller statePoller;
    juce::TooltipWindow tooltipWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddRv6Editor)
};
