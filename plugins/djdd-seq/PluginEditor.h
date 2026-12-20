#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <array>
#include <functional>
#include <memory>

// DJDD-SEQ editor: monochromatic Berlin-techno panel per the approved
// v5 mockup -- equal margins, even spacing, square steps, red
// current-step column, white accent steps with a black dot, grey
// normal steps, track parameters hidden until the down-arrow right
// of M/S expands the chain panel under that track's row, shared
// footer (Licenced | DJDD-SEQ | DJDD) and Acid Flyer splash.

namespace djdd_seq_editor
{

/** Rotary knob with uppercase label and value readout, monochrome.
    The bound parameter can be swapped (expanded-track knobs follow
    the expanded track). */
class SeqKnob final : public juce::Component
{
public:
    SeqKnob (juce::AudioProcessorValueTreeState& apvts,
             const juce::String& paramId, const juce::String& label,
             std::function<juce::String (double)> formatValue,
             bool labelBelow = false);
    void setParameter (const juce::String& paramId, const juce::String& label);
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::AudioProcessorValueTreeState& apvtsRef;
    juce::String name;
    std::function<juce::String (double)> format;
    bool labelBelow;
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    juce::Rectangle<int> labelBounds, valueBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeqKnob)
};

/** Monochrome variant of the suite look-and-feel (no amber). */
class MonoLookAndFeel final : public DjddLookAndFeel
{
public:
    MonoLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float,
                           float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&,
                               const juce::Colour&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int,
                       juce::ComboBox&) override;
};

} // namespace djdd_seq_editor

class DjddSeqEditor final : public DjddEditorBase,
                            public juce::FileDragAndDropTarget
{
public:
    explicit DjddSeqEditor (DjddSeqProcessor& processor);
    ~DjddSeqEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    struct RefreshTimer final : public juce::Timer
    {
        explicit RefreshTimer (DjddSeqEditor& o) : owner (o) {}
        void timerCallback() override { owner.refreshTick(); }
        DjddSeqEditor& owner;
    } refreshTimer { *this };

    void refreshTick();
    void refreshButtons();
    void layoutExpandedPanel();
    void setExpandedTrack (int track);
    void setParam (const char* id, float value);
    float paramValue (const char* id) const;

    // Hit-testing helpers (editor coordinates).
    juce::Rectangle<int> stepBounds (int track, int step) const;
    juce::Rectangle<int> nameBounds (int track) const;
    int trackAtY (int y) const;
    bool cellAt (juce::Point<int> pos, int& track, int& step) const;

    void showPatternsMenu (bool management);
    void showTrackMenu (int track);
    void showStepMenu (int track, int step);
    void promptPatternName (const juce::String& title,
                            const juce::String& initial,
                            std::function<void (juce::String)> done);
    void saveUserPattern (const juce::String& name);
    void loadUserPatternFile (const juce::File& file);
    void chooseSampleFile (int track);
    void chooseMidiExport (int track); // track < 0 = whole pattern
    void chooseMidiImport();

    djdd_seq_editor::MonoLookAndFeel monoLookAndFeel;
    DjddSeqProcessor& proc;
    int expandedTrack = 0; // mockup: Kick expanded

    djdd_seq_editor::SeqKnob swingKnob, masterKnob;
    juce::ComboBox lengthBox, resolutionBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        lengthAttachment, resolutionAttachment;
    juce::TextButton playButton, stopButton;
    std::array<juce::TextButton, DjddSeqProcessor::numPatterns> patternButtons;
    juce::TextButton clearButton { "CLEAR" }, randomButton { "RANDOMIZE" };
    juce::Slider densitySlider, humanizeSlider;
    std::unique_ptr<juce::SliderParameterAttachment> densityAttachment, humanizeAttachment;

    std::array<juce::TextButton, DjddSeqProcessor::numTracks> muteButtons, soloButtons, expandButtons;
    std::array<std::unique_ptr<juce::ButtonParameterAttachment>, DjddSeqProcessor::numTracks>
        muteAttachments, soloAttachments;

    // Expanded-track chain panel (rebound per track).
    juce::TextButton revButton { "OFF" }, chokeButton { "-" };
    std::array<std::unique_ptr<djdd_seq_editor::SeqKnob>, 15> chainKnobs;

    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> headerBounds, patternRowBounds, numbersBounds;
    juce::Rectangle<int> bpmBounds, patternsBounds, expandedBounds;
    std::array<juce::Rectangle<int>, DjddSeqProcessor::numTracks> rowBounds;
    int stepsX = 0, stepSize = 48, stepGap = 6;

    bool draggingSteps = false;
    int dragValue = 0;
    int lastDragTrack = -1, lastDragStep = -1;
    bool draggingBpm = false;
    float bpmDragStart = 128.0f;
    int lastStepShown = -2, lastPatternShown = -1;
    juce::String lastPatternName, lastChainText;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddSeqEditor)
};
