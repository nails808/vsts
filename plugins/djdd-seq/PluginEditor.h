#pragma once

#include "PluginProcessor.h"
#include "../../shared/DjddComponents.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

// DJDD-SEQ editor: monochromatic Berlin-techno panel, two tabs with
// the tab menu at the very bottom-left (above the shared footer
// Licenced | DJDD-SEQ | DJDD). Tab 1 SEQUENCER: all 10 tracks +
// step sequencer only (track name, M/S, square steps, red current-
// step column, red button for the pattern currently playing).
// Tab 2 TRACKS: every track's sample waveform (drag a sample file
// onto it, or click to browse) plus that track's full parameter /
// effects chain in chain order Playback -> Sample -> Destroy -> FX
// -> Compressor -> Level, all 10 tracks editable at once, no red
// playhead. Header (transport, BPM, swing/master, length/resolution,
// factory patterns) and the pattern/chain row stay common to both
// tabs. Acid Flyer splash via the shared base.

namespace djdd_seq_editor
{

/** Rotary knob with uppercase label and value readout, monochrome. */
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
    void layoutTrackChains();
    void setTab (int tab);
    void setParam (const char* id, float value);
    float paramValue (const char* id) const;

    // Hit-testing helpers (editor coordinates).
    juce::Rectangle<int> stepBounds (int track, int step) const;
    juce::Rectangle<int> nameBounds (int track) const;
    int trackAtY (int y) const;
    bool cellAt (juce::Point<int> pos, int& track, int& step) const;

    // Tab 2 waveform peaks, cached per track and rebuilt when the
    // loaded sample (path + name) changes.
    struct WaveCache
    {
        juce::String key;
        std::vector<float> mins, maxs;
        double lengthSeconds = 0.0;
        bool hasSample = false;
    };
    const WaveCache& waveformFor (int track);
    void paintWaveform (juce::Graphics& g, int track);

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
    int currentTab = 0; // 0 = SEQUENCER, 1 = TRACKS

    djdd_seq_editor::SeqKnob swingKnob, masterKnob;
    juce::ComboBox lengthBox, resolutionBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        lengthAttachment, resolutionAttachment;
    juce::TextButton playButton, stopButton;
    std::array<juce::TextButton, DjddSeqProcessor::numPatterns> patternButtons;
    juce::TextButton clearButton { "CLEAR" }, randomButton { "RANDOMIZE" };
    juce::Slider densitySlider, humanizeSlider;
    std::unique_ptr<juce::SliderParameterAttachment> densityAttachment, humanizeAttachment;

    std::array<juce::TextButton, 2> tabButtons;
    std::array<juce::TextButton, DjddSeqProcessor::numTracks> muteButtons, soloButtons;
    std::array<std::unique_ptr<juce::ButtonParameterAttachment>, DjddSeqProcessor::numTracks>
        muteAttachments, soloAttachments;

    // Tab 2: every track's full chain, bound once per track.
    // 17 cells per track: Playback(Rev, Choke) Sample(3) Destroy(3)
    // FX(3) Compressor(4) Level(2).
    std::array<juce::TextButton, DjddSeqProcessor::numTracks> revButtons, chokeButtons;
    std::array<std::array<std::unique_ptr<djdd_seq_editor::SeqKnob>, 15>,
               DjddSeqProcessor::numTracks> chainKnobs;
    std::array<WaveCache, DjddSeqProcessor::numTracks> waveCaches;

    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> headerBounds, patternRowBounds, numbersBounds;
    juce::Rectangle<int> bpmBounds, patternsBounds, tabBarBounds;
    std::array<juce::Rectangle<int>, DjddSeqProcessor::numTracks> rowBounds;
    std::array<juce::Rectangle<int>, DjddSeqProcessor::numTracks> waveformBounds;
    int stepsX = 0, stepSize = 48, stepGap = 6;
    int chainX = 0, chainCellW = 50; // Tab 2 chain columns

    bool draggingSteps = false;
    int dragValue = 0;
    int lastDragTrack = -1, lastDragStep = -1;
    bool draggingBpm = false;
    float bpmDragStart = 128.0f;
    int lastStepShown = -2, lastPatternShown = -1;
    bool lastPlayingShown = false;
    juce::String lastPatternName, lastChainText, lastSampleKey;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjddSeqEditor)
};
