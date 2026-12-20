#include "PluginEditor.h"

#include <cmath>

namespace
{
// Light grey 909 panel, clean flat style, red/orange accents.
const juce::Colour panelTop     { 0xffd8d8d3 };
const juce::Colour panelBottom  { 0xffbcbcb6 };
const juce::Colour ink          { 0xff1d1d20 };
const juce::Colour inkMuted     { 0xff5c5c60 };
const juce::Colour hairline     { 0x33000000 };
const juce::Colour accentRed    { 0xffd92318 };
const juce::Colour accentOrange { 0xfff26a12 };
const juce::Colour buttonFace   { 0xffe9e9e4 };
const juce::Colour cellOff      { 0xffe4e4de };
const juce::Colour stepColours[4] = {
    juce::Colour (0xffd92318), // steps 1-4   red
    juce::Colour (0xfff26a12), // steps 5-8   orange
    juce::Colour (0xffd92318), // steps 9-12  red
    juce::Colour (0xfff26a12), // steps 13-16 orange
};

juce::Font printedFont (float size, bool bold, float kerning = 0.0f)
{
    auto font = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    font.setExtraKerningFactor (kerning);
    return font;
}

void styleGreyButton (juce::TextButton& button, const juce::String& tooltip)
{
    button.setColour (juce::TextButton::buttonColourId, buttonFace);
    button.setColour (juce::TextButton::buttonOnColourId, accentRed);
    button.setColour (juce::TextButton::textColourOffId, ink);
    button.setColour (juce::TextButton::textColourOnId,
                      juce::Colours::white);
    button.setTooltip (tooltip);
}

juce::String pctText (double v) { return juce::String (juce::roundToInt (v)); }
} // namespace

namespace djdd_909_editor
{

//==============================================================================
GreyKnob::GreyKnob (juce::AudioProcessorValueTreeState& apvts,
                    const juce::String& paramId,
                    const juce::String& label,
                    std::function<juce::String (double)> formatValue)
    : apvtsRef (apvts), format (std::move (formatValue))
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (300);
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    setParameter (paramId, label);
}

void GreyKnob::setParameter (const juce::String& paramId,
                             const juce::String& label)
{
    name = label;
    slider.setName (label);
    slider.setTitle (label);
    slider.setTooltip (label + " - drag vertically, Shift for fine, "
                               "double-click to reset");
    attachment.reset();
    if (auto* parameter = apvtsRef.getParameter (paramId))
    {
        attachment = std::make_unique<juce::SliderParameterAttachment> (
            *parameter, slider);
        slider.setDoubleClickReturnValue (
            true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    }
    repaint();
}

void GreyKnob::resized()
{
    auto area = getLocalBounds();
    labelBounds = area.removeFromTop (16);
    valueBounds = area.removeFromBottom (16);
    const int size = juce::jmin (area.getWidth(), area.getHeight());
    slider.setBounds (juce::Rectangle<int> (size, size)
                          .withCentre (area.getCentre()));
}

void GreyKnob::paint (juce::Graphics& g)
{
    g.setColour (ink);
    const float size = name.length() > 8 ? 9.5f : 11.0f;
    g.setFont (printedFont (size, true, 0.10f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    g.setColour (inkMuted);
    g.setFont (printedFont (11.0f, true, 0.02f));
    g.drawText (format (slider.getValue()), valueBounds,
                juce::Justification::centred, false);
}

//==============================================================================
StepGrid::StepGrid (Djdd909Processor& processor) : proc (processor)
{
    setTooltip ("Click a step to toggle it, drag to paint. Ctrl-click "
                "cycles step velocity. Right-click a row to audition.");
}

juce::Rectangle<int> StepGrid::cellBounds (int row, int step) const
{
    const float colW = (float) getWidth() / (float) Djdd909Processor::numSteps;
    const float rowH = (float) (getHeight() - numberRowH)
                     / (float) Djdd909Processor::numRows;
    const int x = juce::roundToInt (colW * (float) step);
    const int w = juce::roundToInt (colW * (float) (step + 1)) - x;
    const int y = numberRowH + juce::roundToInt (rowH * (float) row);
    const int h = numberRowH + juce::roundToInt (rowH * (float) (row + 1)) - y;
    return { x, y, w, h };
}

StepGrid::Cell StepGrid::cellAt (juce::Point<int> pos) const
{
    if (pos.y < numberRowH || pos.x < 0 || pos.x >= getWidth()
        || pos.y >= getHeight())
        return {};
    const int step = juce::jlimit (0, Djdd909Processor::numSteps - 1,
        pos.x * Djdd909Processor::numSteps / juce::jmax (1, getWidth()));
    const int row = juce::jlimit (0, Djdd909Processor::numRows - 1,
        (pos.y - numberRowH) * Djdd909Processor::numRows
            / juce::jmax (1, getHeight() - numberRowH));
    return { row, step };
}

void StepGrid::paint (juce::Graphics& g)
{
    const int pattern = proc.currentPattern();
    const int playingStep = proc.currentStep();

    for (int s = 0; s < Djdd909Processor::numSteps; ++s)
    {
        const auto col = cellBounds (0, s).withY (0).withHeight (getHeight());
        const bool isPlaying = (s == playingStep);

        if (isPlaying)
        {
            g.setColour (accentOrange.withAlpha (0.20f));
            g.fillRoundedRectangle (col.toFloat().reduced (1.0f, 0.0f), 5.0f);
        }
        else if ((s / 4) % 2 == 1)
        {
            g.setColour (juce::Colours::black.withAlpha (0.045f));
            g.fillRoundedRectangle (col.toFloat().reduced (1.0f, 0.0f), 5.0f);
        }

        auto numberArea = col.withHeight (numberRowH);
        g.setColour (s % 4 == 0 ? ink : inkMuted);
        g.setFont (printedFont (10.5f, true, 0.05f));
        g.drawText (juce::String (s + 1),
                    numberArea.withTrimmedRight (col.getWidth() / 2),
                    juce::Justification::centredRight, false);
        const auto ledCentre = juce::Point<float> (
            (float) numberArea.getCentreX() + 9.0f,
            (float) numberArea.getCentreY());
        g.setColour (isPlaying ? accentRed
                               : juce::Colours::black.withAlpha (0.20f));
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (ledCentre));

        for (int r = 0; r < Djdd909Processor::numRows; ++r)
        {
            const bool isAccent = (r == 0);
            const int procRow = isAccent ? Djdd909Processor::accentRow : r - 1;
            const bool on = proc.getStep (pattern, procRow, s);
            auto cell = cellBounds (r, s).reduced (3, 3).toFloat();
            if (s % 4 == 0 && s > 0)
                cell = cell.withTrimmedLeft (3.0f);

            const auto colour = stepColours[s / 4];
            if (on)
            {
                const int vel = isAccent ? 3
                    : proc.getStepVelocity (pattern, procRow, s);
                const float alpha = 0.45f + 0.55f * (float) vel / 3.0f;
                g.setColour (isAccent ? ink : colour.withAlpha (alpha));
                g.fillRoundedRectangle (cell, 4.0f);
                // Velocity bar along the cell bottom.
                if (! isAccent && vel < 3)
                {
                    auto bar = cell.reduced (4.0f, 0.0f)
                                   .withHeight (3.0f)
                                   .withY (cell.getBottom() - 6.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.85f));
                    g.fillRoundedRectangle (
                        bar.withWidth (bar.getWidth()
                                       * (float) (vel + 1) / 4.0f), 1.5f);
                }
                if (isAccent)
                {
                    g.setColour (accentOrange);
                    g.setFont (printedFont (10.0f, true));
                    g.drawText ("AC", cell, juce::Justification::centred, false);
                }
            }
            else
            {
                g.setColour (cellOff);
                g.fillRoundedRectangle (cell, 4.0f);
                g.setColour (colour.withAlpha (0.45f));
                g.drawRoundedRectangle (cell.reduced (0.5f), 4.0f, 1.0f);
            }
            // Flam marker.
            if (! isAccent && proc.getFlam (pattern, procRow, s))
            {
                g.setColour (on ? juce::Colours::white : accentRed);
                g.setFont (printedFont (10.0f, true));
                g.drawText ("F", cell.reduced (4.0f, 1.0f),
                            juce::Justification::topLeft, false);
            }
            if (flamEdit && ! isAccent
                && Djdd909Processor::voiceCanFlam (procRow))
            {
                g.setColour (accentRed.withAlpha (0.55f));
                g.drawRoundedRectangle (cell.reduced (1.5f), 4.0f, 1.2f);
            }
            if (isPlaying)
            {
                g.setColour (ink.withAlpha (0.75f));
                g.drawRoundedRectangle (cell.reduced (0.5f), 4.0f, 1.4f);
            }
        }
    }
}

void StepGrid::applyCell (Cell cell)
{
    if (cell.row < 0)
        return;
    const int procRow = cell.row == 0 ? Djdd909Processor::accentRow
                                      : cell.row - 1;
    if (flamEdit && cell.row > 0)
        proc.setFlam (proc.currentPattern(), procRow, cell.step, dragValue);
    else
        proc.setStep (proc.currentPattern(), procRow, cell.step, dragValue);
    repaint();
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    const auto cell = cellAt (e.getPosition());
    if (cell.row < 0)
        return;
    if (e.mods.isPopupMenu() || e.mods.isShiftDown())
    {
        if (cell.row > 0)
            proc.previewVoice (cell.row - 1);
        return;
    }
    const int procRow = cell.row == 0 ? Djdd909Processor::accentRow
                                      : cell.row - 1;
    const int pattern = proc.currentPattern();
    if (e.mods.isCtrlDown() || e.mods.isCommandDown())
    {
        // Cycle velocity 3 -> 2 -> 1 -> 0 -> 3 (turns the step on).
        if (cell.row > 0)
        {
            const int vel = proc.getStepVelocity (pattern, procRow, cell.step);
            proc.setStepVelocity (pattern, procRow, cell.step,
                                  (vel + 3) % 4);
            proc.setStep (pattern, procRow, cell.step, true);
            repaint();
        }
        return;
    }
    if (flamEdit && cell.row > 0)
    {
        if (! Djdd909Processor::voiceCanFlam (procRow))
            return;
        dragValue = ! proc.getFlam (pattern, procRow, cell.step);
    }
    else
    {
        dragValue = ! proc.getStep (pattern, procRow, cell.step);
    }
    dragging = true;
    lastCell = cell;
    applyCell (cell);
    if (dragValue && cell.row > 0 && ! proc.sequencerPlaying())
        proc.previewVoice (cell.row - 1);
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;
    const auto cell = cellAt (e.getPosition());
    if (cell.row < 0 || (cell.row == lastCell.row && cell.step == lastCell.step))
        return;
    lastCell = cell;
    applyCell (cell);
}

void StepGrid::mouseUp (const juce::MouseEvent&)
{
    dragging = false;
}

} // namespace djdd_909_editor

//==============================================================================
Djdd909Editor::Djdd909Editor (Djdd909Processor& processor)
    : DjddEditorBase (processor, "DJDD-909",
                      "Rhythm composer - drum synth + 16-step sequencer"),
      proc (processor),
      tempoKnob (processor.apvts, "bpm", "TEMPO",
                 [] (double v) { return juce::String (juce::roundToInt (v)) + " BPM"; }),
      shuffleKnob (processor.apvts, "shuffle", "SHUFFLE",
                   [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; }),
      flamKnob (processor.apvts, "flamMs", "FLAM",
                [] (double v) { return juce::String (juce::roundToInt (v)) + " ms"; }),
      accentKnob (processor.apvts, "accentLevel", "TOTAL ACCENT", pctText),
      masterKnob (processor.apvts, "master", "MASTER", pctText),
      grid (processor)
{
    for (auto* knob : { &tempoKnob, &shuffleKnob, &flamKnob,
                        &accentKnob, &masterKnob })
        addAndMakeVisible (*knob);
    for (auto& knob : voiceKnobs)
    {
        knob = std::make_unique<djdd_909_editor::GreyKnob> (
            processor.apvts, "bdLevel", "LEVEL", pctText);
        addAndMakeVisible (*knob);
    }
    addAndMakeVisible (grid);

    styleGreyButton (seqButton, "Sequencer on/off (off = play it from MIDI)");
    styleGreyButton (playButton, "Internal transport (standalone, or DAW stopped). "
                                 "Host transport takes over when the DAW plays.");
    seqButton.onClick = [this]
    {
        setParam ("seqOn", paramValue ("seqOn") > 0.5f ? 0.0f : 1.0f);
        refreshButtons();
    };
    playButton.onClick = [this]
    {
        setParam ("play", paramValue ("play") > 0.5f ? 0.0f : 1.0f);
        refreshButtons();
    };
    for (auto* b : { &seqButton, &playButton })
    {
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }

    for (int i = 0; i < Djdd909Processor::numPatterns; ++i)
    {
        auto& button = patternButtons[(size_t) i];
        button.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
        styleGreyButton (button, "Pattern " + button.getButtonText());
        button.onClick = [this, i]
        {
            setParam ("pattern", (float) i / (float) (Djdd909Processor::numPatterns - 1));
            refreshButtons();
            grid.repaint();
        };
        addAndMakeVisible (button);
    }

    styleGreyButton (randomButton, "Randomise the current pattern (house/techno-flavoured)");
    styleGreyButton (clearButton, "Clear every row of the current pattern");
    styleGreyButton (flamButton, "Flam edit: click BD/SD/tom steps to toggle flams");
    randomButton.onClick = [this]
    {
        proc.randomisePattern (proc.currentPattern());
        grid.repaint();
    };
    clearButton.onClick = [this]
    {
        proc.clearPattern (proc.currentPattern());
        grid.repaint();
    };
    flamButton.onClick = [this]
    {
        flamEdit = ! flamEdit;
        grid.setFlamEdit (flamEdit);
        refreshButtons();
    };
    addAndMakeVisible (randomButton);
    addAndMakeVisible (clearButton);
    addAndMakeVisible (flamButton);

    for (int v = 0; v < Djdd909Processor::numVoices; ++v)
    {
        const juce::String id (Djdd909Processor::voiceId (v));
        const juce::String longName (Djdd909Processor::voiceLongName (v));

        auto& voiceButton = voiceButtons[(size_t) v];
        voiceButton.setButtonText (Djdd909Processor::voiceShortName (v));
        styleGreyButton (voiceButton, longName + " - select + audition");
        voiceButton.onClick = [this, v] { selectVoice (v, true); };
        addAndMakeVisible (voiceButton);

        auto& mute = muteButtons[(size_t) v];
        mute.setButtonText ("M");
        styleGreyButton (mute, longName + " mute");
        addAndMakeVisible (mute);
        if (auto* p = processor.apvts.getParameter (id + "Mute"))
            muteAttachments[(size_t) v] =
                std::make_unique<juce::ButtonParameterAttachment> (*p, mute);

        auto& solo = soloButtons[(size_t) v];
        solo.setButtonText ("S");
        styleGreyButton (solo, longName + " solo");
        addAndMakeVisible (solo);
        if (auto* p = processor.apvts.getParameter (id + "Solo"))
            soloAttachments[(size_t) v] =
                std::make_unique<juce::ButtonParameterAttachment> (*p, solo);

        auto& slider = levelSliders[(size_t) v];
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour (juce::Slider::trackColourId, accentRed);
        slider.setColour (juce::Slider::thumbColourId, ink);
        slider.setColour (juce::Slider::backgroundColourId,
                          juce::Colour (0xffa9a9a2));
        slider.setTooltip (longName + " level");
        addAndMakeVisible (slider);
        if (auto* p = processor.apvts.getParameter (id + "Level"))
            levelAttachments[(size_t) v] =
                std::make_unique<juce::SliderParameterAttachment> (*p, slider);
    }

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (1080, 640, 1680, 1100);
    setSize (1280, 820);

    selectVoice (selectedVoice, false);
    refreshButtons();
    refreshTimer.startTimerHz (30);
}

Djdd909Editor::~Djdd909Editor()
{
    refreshTimer.stopTimer();
}

float Djdd909Editor::paramValue (const char* paramId) const
{
    if (auto* value = proc.apvts.getRawParameterValue (paramId))
        return value->load();
    return 0.0f;
}

void Djdd909Editor::setParam (const char* paramId, float normalisedValue)
{
    if (auto* parameter = proc.apvts.getParameter (paramId))
        parameter->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalisedValue));
}

void Djdd909Editor::selectVoice (int voice, bool audition)
{
    selectedVoice = juce::jlimit (0, Djdd909Processor::numVoices - 1, voice);
    const juce::String id (Djdd909Processor::voiceId (selectedVoice));

    // LEVEL plus the knobs the hardware gave this voice.
    struct KnobSpec { const char* suffix; const char* label; };
    static const KnobSpec specs[Djdd909Processor::numVoices][3] = {
        { { "Tune", "TUNE" },   { "Attack", "ATTACK" }, { "Decay", "DECAY" } },  // BD
        { { "Tune", "TUNE" },   { "Tone", "TONE" },     { "Snappy", "SNAPPY" } },// SD
        { { "Tune", "TUNE" },   { "Decay", "DECAY" },   { nullptr, nullptr } },  // LT
        { { "Tune", "TUNE" },   { "Decay", "DECAY" },   { nullptr, nullptr } },  // MT
        { { "Tune", "TUNE" },   { "Decay", "DECAY" },   { nullptr, nullptr } },  // HT
        { { nullptr, nullptr },{ nullptr, nullptr },   { nullptr, nullptr } },  // RS
        { { nullptr, nullptr },{ nullptr, nullptr },   { nullptr, nullptr } },  // CP
        { { "Decay", "DECAY" }, { nullptr, nullptr },   { nullptr, nullptr } },  // CH
        { { "Decay", "DECAY" }, { nullptr, nullptr },   { nullptr, nullptr } },  // OH
        { { "Tune", "TUNE" },   { "Decay", "DECAY" },   { nullptr, nullptr } },  // CR
        { { "Tune", "TUNE" },   { "Decay", "DECAY" },   { nullptr, nullptr } },  // RD
    };
    voiceKnobs[0]->setParameter (id + "Level", "LEVEL");
    voiceKnobs[0]->setVisible (true);
    for (int i = 0; i < 3; ++i)
    {
        const auto spec = specs[selectedVoice][i];
        auto& knob = voiceKnobs[(size_t) i + 1];
        if (spec.suffix != nullptr)
        {
            knob->setParameter (id + spec.suffix, spec.label);
            knob->setVisible (true);
        }
        else
        {
            knob->setVisible (false);
        }
    }
    refreshButtons();
    repaint();
    if (audition)
        proc.previewVoice (selectedVoice);
}

void Djdd909Editor::refreshButtons()
{
    seqButton.setToggleState (paramValue ("seqOn") > 0.5f,
                              juce::dontSendNotification);
    const bool playing = paramValue ("play") > 0.5f;
    playButton.setToggleState (playing, juce::dontSendNotification);
    playButton.setButtonText (playing ? "STOP" : "PLAY");
    flamButton.setToggleState (flamEdit, juce::dontSendNotification);
    const int pattern = proc.currentPattern();
    for (int i = 0; i < Djdd909Processor::numPatterns; ++i)
        patternButtons[(size_t) i].setToggleState (i == pattern,
                                                   juce::dontSendNotification);
    for (int v = 0; v < Djdd909Processor::numVoices; ++v)
        voiceButtons[(size_t) v].setToggleState (v == selectedVoice,
                                                 juce::dontSendNotification);
}

void Djdd909Editor::refreshTick()
{
    const int step = proc.currentStep();
    const int pattern = proc.currentPattern();
    if (step != lastStepShown || pattern != lastPatternShown)
    {
        lastStepShown = step;
        lastPatternShown = pattern;
        grid.repaint();
        refreshButtons();
    }
}

bool Djdd909Editor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        setParam ("play", paramValue ("play") > 0.5f ? 0.0f : 1.0f);
        refreshButtons();
        return true;
    }
    return false;
}

void Djdd909Editor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // background + footer

    const auto panel = contentArea().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (panel.translated (0.0f, 3.0f), 10.0f);
    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    auto header = headerBounds.reduced (18, 0);
    g.setColour (ink);
    g.setFont (printedFont (30.0f, true, 0.06f));
    g.drawText ("DJDD-909", header, juce::Justification::centredLeft, false);
    const int titleWidth = juce::GlyphArrangement::getStringWidthInt (
        g.getCurrentFont(), "DJDD-909");
    g.setColour (accentRed);
    g.setFont (printedFont (13.0f, true, 0.34f));
    g.drawText ("RHYTHM COMPOSER", header.withTrimmedLeft (titleWidth + 16),
                juce::Justification::centredLeft, false);

    g.setColour (hairline);
    g.fillRect (panel.getX() + 18.0f, (float) headerBounds.getBottom() + 2.0f,
                panel.getWidth() - 36.0f, 1.2f);
    g.fillRect (panel.getX() + 18.0f, (float) stripBounds.getBottom() + 2.0f,
                panel.getWidth() - 36.0f, 1.2f);

    g.setColour (inkMuted);
    g.setFont (printedFont (10.5f, true, 0.22f));
    g.drawText ("PATTERN", patternCaptionBounds,
                juce::Justification::centredLeft, false);
    g.setFont (printedFont (9.5f, true, 0.08f));
    g.drawText ("CTRL-CLICK: VELOCITY", hintBounds,
                juce::Justification::centredLeft, false);

    auto voiceTitle = voicePanelBounds.withHeight (20);
    const juce::String title =
        juce::String (Djdd909Processor::voiceShortName (selectedVoice))
        + "  -  " + Djdd909Processor::voiceLongName (selectedVoice);
    g.setColour (accentRed);
    g.setFont (printedFont (12.0f, true, 0.18f));
    g.drawText (title.toUpperCase(), voiceTitle,
                juce::Justification::centredLeft, false);

    g.setColour (inkMuted);
    g.setFont (printedFont (11.0f, true, 0.14f));
    g.drawText ("TOTAL ACCENT", accentLabelBounds,
                juce::Justification::centredLeft, false);
}

void Djdd909Editor::resized()
{
    DjddEditorBase::resized();

    auto panel = contentArea();
    headerBounds = panel.removeFromTop (52);
    stripBounds = panel.removeFromTop (126);
    auto gridArea = panel.reduced (14, 8);

    {
        auto row = headerBounds.reduced (18, 11);
        playButton.setBounds (row.removeFromRight (86));
        row.removeFromRight (8);
        seqButton.setBounds (row.removeFromRight (64));
    }

    {
        auto strip = stripBounds.reduced (18, 6);
        auto left = strip.removeFromLeft (312);
        auto globals = strip.removeFromRight (460);
        auto voicePanel = strip.reduced (10, 0);
        voicePanelBounds = voicePanel;

        patternCaptionBounds = left.removeFromTop (20);
        auto patternRow = left.removeFromTop (36).reduced (0, 2);
        for (auto& button : patternButtons)
        {
            button.setBounds (patternRow.removeFromLeft (34));
            patternRow.removeFromLeft (5);
        }
        left.removeFromTop (8);
        auto editRow = left.removeFromTop (32).reduced (0, 2);
        randomButton.setBounds (editRow.removeFromLeft (96));
        editRow.removeFromLeft (7);
        clearButton.setBounds (editRow.removeFromLeft (76));
        editRow.removeFromLeft (7);
        flamButton.setBounds (editRow.removeFromLeft (76));
        hintBounds = left.removeFromTop (16);

        auto knobsArea = voicePanel.withTrimmedTop (20);
        const int cellW = knobsArea.getWidth() / 4;
        for (int i = 0; i < 4; ++i)
            voiceKnobs[(size_t) i]->setBounds (
                knobsArea.withX (knobsArea.getX() + cellW * i)
                         .withWidth (i == 3 ? knobsArea.getWidth() - cellW * 3
                                            : cellW));

        const int gCellW = globals.getWidth() / 5;
        djdd_909_editor::GreyKnob* globalKnobs[5] =
            { &tempoKnob, &shuffleKnob, &flamKnob, &accentKnob, &masterKnob };
        for (int i = 0; i < 5; ++i)
            globalKnobs[i]->setBounds (
                globals.withX (globals.getX() + gCellW * i)
                       .withWidth (i == 4 ? globals.getWidth() - gCellW * 4
                                          : gCellW));
    }

    {
        constexpr int gutterWidth = 196;
        auto gutter = gridArea.removeFromLeft (gutterWidth);
        grid.setBounds (gridArea);

        const float rowH = (float) (gridArea.getHeight()
                                    - djdd_909_editor::StepGrid::numberRowH)
                         / (float) Djdd909Processor::numRows;
        auto rowRect = [&] (int row)
        {
            const int y = gridArea.getY()
                        + djdd_909_editor::StepGrid::numberRowH
                        + juce::roundToInt (rowH * (float) row);
            const int h = juce::roundToInt (rowH * (float) (row + 1))
                        - juce::roundToInt (rowH * (float) row);
            return juce::Rectangle<int> (gutter.getX(), y, gutterWidth, h);
        };

        accentLabelBounds = rowRect (0).reduced (2, 0);

        for (int v = 0; v < Djdd909Processor::numVoices; ++v)
        {
            auto row = rowRect (v + 1).reduced (0, 4);
            voiceButtons[(size_t) v].setBounds (row.removeFromLeft (52));
            row.removeFromLeft (5);
            muteButtons[(size_t) v].setBounds (row.removeFromLeft (26));
            row.removeFromLeft (4);
            soloButtons[(size_t) v].setBounds (row.removeFromLeft (26));
            row.removeFromLeft (7);
            levelSliders[(size_t) v].setBounds (row.withTrimmedRight (8));
        }
    }
}
