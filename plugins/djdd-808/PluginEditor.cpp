#include "PluginEditor.h"

#include <cmath>

namespace
{
// Flat black panel palette (clean digital style), 808 step colours.
const juce::Colour panelTop    { 0xff1d1d21 };
const juce::Colour panelBottom { 0xff101013 };
const juce::Colour printWhite  { 0xfff2f2f0 };
const juce::Colour printMuted  { 0xff9a9aa2 };
const juce::Colour hairline    { 0x2affffff };
const juce::Colour accentOrange{ 0xffff7a1a };
const juce::Colour buttonFace  { 0xff26262c };
const juce::Colour stepColours[4] = {
    juce::Colour (0xffe5322d), // steps 1-4   red
    juce::Colour (0xffff7a1a), // steps 5-8   orange
    juce::Colour (0xfff5c518), // steps 9-12  yellow
    juce::Colour (0xfff2f2f0), // steps 13-16 white
};

juce::Font printedFont (float size, bool bold, float kerning = 0.0f)
{
    auto font = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    font.setExtraKerningFactor (kerning);
    return font;
}

void styleDarkButton (juce::TextButton& button, const juce::String& tooltip)
{
    button.setColour (juce::TextButton::buttonColourId, buttonFace);
    button.setColour (juce::TextButton::buttonOnColourId, accentOrange);
    button.setColour (juce::TextButton::textColourOffId, printWhite);
    button.setColour (juce::TextButton::textColourOnId,
                      juce::Colour (0xff16100a));
    button.setTooltip (tooltip);
}

juce::String pctText (double v) { return juce::String (juce::roundToInt (v)); }
} // namespace

namespace djdd_808_editor
{

//==============================================================================
DarkKnob::DarkKnob (juce::AudioProcessorValueTreeState& apvts,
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

void DarkKnob::setParameter (const juce::String& paramId,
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

void DarkKnob::resized()
{
    auto area = getLocalBounds();
    labelBounds = area.removeFromTop (16);
    valueBounds = area.removeFromBottom (16);
    const int size = juce::jmin (area.getWidth(), area.getHeight());
    slider.setBounds (juce::Rectangle<int> (size, size)
                          .withCentre (area.getCentre()));
}

void DarkKnob::paint (juce::Graphics& g)
{
    g.setColour (printWhite);
    g.setFont (printedFont (11.0f, true, 0.14f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    g.setColour (printMuted);
    g.setFont (printedFont (11.0f, true, 0.02f));
    g.drawText (format (slider.getValue()), valueBounds,
                juce::Justification::centred, false);
}

//==============================================================================
StepGrid::StepGrid (Djdd808Processor& processor) : proc (processor)
{
    setTooltip ("Click a step to toggle it, drag to paint. "
                "Right-click a row to audition that voice.");
}

juce::Rectangle<int> StepGrid::cellBounds (int row, int step) const
{
    const float colW = (float) getWidth() / (float) Djdd808Processor::numSteps;
    const float rowH = (float) (getHeight() - numberRowH)
                     / (float) Djdd808Processor::numRows;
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
    const int step = juce::jlimit (0, Djdd808Processor::numSteps - 1,
        pos.x * Djdd808Processor::numSteps / juce::jmax (1, getWidth()));
    const int row = juce::jlimit (0, Djdd808Processor::numRows - 1,
        (pos.y - numberRowH) * Djdd808Processor::numRows
            / juce::jmax (1, getHeight() - numberRowH));
    return { row, step };
}

void StepGrid::paint (juce::Graphics& g)
{
    const int pattern = proc.currentPattern();
    const int playingStep = proc.currentStep();

    for (int s = 0; s < Djdd808Processor::numSteps; ++s)
    {
        const auto col = cellBounds (0, s).withY (0).withHeight (getHeight());
        const bool isPlaying = (s == playingStep);

        if (isPlaying)
        {
            g.setColour (accentOrange.withAlpha (0.16f));
            g.fillRoundedRectangle (col.toFloat().reduced (1.0f, 0.0f), 5.0f);
        }
        else if ((s / 4) % 2 == 1)
        {
            g.setColour (juce::Colours::white.withAlpha (0.03f));
            g.fillRoundedRectangle (col.toFloat().reduced (1.0f, 0.0f), 5.0f);
        }

        // Step number + LED.
        auto numberArea = col.withHeight (numberRowH);
        g.setColour (s % 4 == 0 ? printWhite : printMuted);
        g.setFont (printedFont (10.5f, true, 0.05f));
        g.drawText (juce::String (s + 1),
                    numberArea.withTrimmedRight (col.getWidth() / 2),
                    juce::Justification::centredRight, false);
        const auto ledCentre = juce::Point<float> (
            (float) numberArea.getCentreX() + 9.0f,
            (float) numberArea.getCentreY());
        g.setColour (isPlaying ? stepColours[s / 4]
                               : juce::Colours::white.withAlpha (0.18f));
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (ledCentre));

        // Step buttons: accent row first, then the voices.
        for (int r = 0; r < Djdd808Processor::numRows; ++r)
        {
            const bool isAccent = (r == 0);
            const int procRow = isAccent ? Djdd808Processor::accentRow : r - 1;
            const bool on = proc.getStep (pattern, procRow, s);
            auto cell = cellBounds (r, s).reduced (3, 3).toFloat();
            // Extra gap between the groups of four.
            if (s % 4 == 0 && s > 0)
                cell = cell.withTrimmedLeft (3.0f);

            const auto colour = stepColours[s / 4];
            if (on)
            {
                g.setColour (colour);
                g.fillRoundedRectangle (cell, 4.0f);
                if (isAccent)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.55f));
                    g.setFont (printedFont (10.0f, true));
                    g.drawText ("AC", cell, juce::Justification::centred, false);
                }
            }
            else
            {
                g.setColour (colour.withAlpha (isAccent ? 0.10f : 0.16f));
                g.fillRoundedRectangle (cell, 4.0f);
                g.setColour (colour.withAlpha (0.35f));
                g.drawRoundedRectangle (cell.reduced (0.5f), 4.0f, 1.0f);
            }
            if (isPlaying)
            {
                g.setColour (juce::Colours::white.withAlpha (0.65f));
                g.drawRoundedRectangle (cell.reduced (0.5f), 4.0f, 1.4f);
            }
        }
    }
}

void StepGrid::applyCell (Cell cell)
{
    if (cell.row < 0)
        return;
    const int procRow = cell.row == 0 ? Djdd808Processor::accentRow
                                      : cell.row - 1;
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
    const int procRow = cell.row == 0 ? Djdd808Processor::accentRow
                                      : cell.row - 1;
    dragValue = ! proc.getStep (proc.currentPattern(), procRow, cell.step);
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

} // namespace djdd_808_editor

//==============================================================================
Djdd808Editor::Djdd808Editor (Djdd808Processor& processor)
    : DjddEditorBase (processor, "DJDD-808",
                      "Rhythm composer - drum synth + 16-step sequencer"),
      proc (processor),
      tempoKnob (processor.apvts, "bpm", "TEMPO",
                 [] (double v) { return juce::String (juce::roundToInt (v)) + " BPM"; }),
      swingKnob (processor.apvts, "swing", "SWING",
                 [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; }),
      accentKnob (processor.apvts, "accentLevel", "ACCENT", pctText),
      masterKnob (processor.apvts, "master", "MASTER", pctText),
      grid (processor)
{
    for (auto* knob : { &tempoKnob, &swingKnob, &accentKnob, &masterKnob })
        addAndMakeVisible (*knob);
    for (auto& knob : voiceKnobs)
    {
        knob = std::make_unique<djdd_808_editor::DarkKnob> (
            processor.apvts, "bdLevel", "LEVEL", pctText);
        addAndMakeVisible (*knob);
    }
    addAndMakeVisible (grid);

    styleDarkButton (seqButton, "Sequencer on/off (off = play it from MIDI)");
    styleDarkButton (playButton, "Internal transport (standalone, or DAW stopped). "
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

    for (int i = 0; i < Djdd808Processor::numPatterns; ++i)
    {
        auto& button = patternButtons[(size_t) i];
        button.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
        styleDarkButton (button, "Pattern " + button.getButtonText());
        button.onClick = [this, i]
        {
            setParam ("pattern", (float) i / (float) (Djdd808Processor::numPatterns - 1));
            refreshButtons();
            grid.repaint();
        };
        addAndMakeVisible (button);
    }

    styleDarkButton (randomButton, "Randomise the current pattern (groove-flavoured)");
    styleDarkButton (clearButton, "Clear every row of the current pattern");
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
    addAndMakeVisible (randomButton);
    addAndMakeVisible (clearButton);

    styleDarkButton (modeButton, "Tom / conga selector switch (as on the hardware)");
    modeButton.onClick = [this]
    {
        const juce::String id = juce::String (Djdd808Processor::voiceId (selectedVoice))
                              + "Mode";
        setParam (id.toRawUTF8(), paramValue (id.toRawUTF8()) > 0.5f ? 0.0f : 1.0f);
        refreshButtons();
        repaint();
    };
    addAndMakeVisible (modeButton);

    // Row gutter: voice select/audition, mute, solo, level.
    for (int v = 0; v < Djdd808Processor::numVoices; ++v)
    {
        const juce::String id (Djdd808Processor::voiceId (v));
        const juce::String longName (Djdd808Processor::voiceLongName (v));

        auto& voiceButton = voiceButtons[(size_t) v];
        voiceButton.setButtonText (Djdd808Processor::voiceShortName (v));
        styleDarkButton (voiceButton, longName + " - select + audition");
        voiceButton.onClick = [this, v] { selectVoice (v, true); };
        addAndMakeVisible (voiceButton);

        auto& mute = muteButtons[(size_t) v];
        mute.setButtonText ("M");
        styleDarkButton (mute, longName + " mute");
        addAndMakeVisible (mute);
        if (auto* p = processor.apvts.getParameter (id + "Mute"))
            muteAttachments[(size_t) v] =
                std::make_unique<juce::ButtonParameterAttachment> (*p, mute);

        auto& solo = soloButtons[(size_t) v];
        solo.setButtonText ("S");
        styleDarkButton (solo, longName + " solo");
        addAndMakeVisible (solo);
        if (auto* p = processor.apvts.getParameter (id + "Solo"))
            soloAttachments[(size_t) v] =
                std::make_unique<juce::ButtonParameterAttachment> (*p, solo);

        auto& slider = levelSliders[(size_t) v];
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour (juce::Slider::trackColourId, accentOrange);
        slider.setColour (juce::Slider::thumbColourId, printWhite);
        slider.setColour (juce::Slider::backgroundColourId,
                          juce::Colour (0xff33333a));
        slider.setTooltip (longName + " level");
        addAndMakeVisible (slider);
        if (auto* p = processor.apvts.getParameter (id + "Level"))
            levelAttachments[(size_t) v] =
                std::make_unique<juce::SliderParameterAttachment> (*p, slider);
    }

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (980, 640, 1650, 1080);
    setSize (1240, 820);

    selectVoice (selectedVoice, false);
    refreshButtons();
    refreshTimer.startTimerHz (30);
}

Djdd808Editor::~Djdd808Editor()
{
    refreshTimer.stopTimer();
}

float Djdd808Editor::paramValue (const char* paramId) const
{
    if (auto* value = proc.apvts.getRawParameterValue (paramId))
        return value->load();
    return 0.0f;
}

void Djdd808Editor::setParam (const char* paramId, float normalisedValue)
{
    if (auto* parameter = proc.apvts.getParameter (paramId))
        parameter->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalisedValue));
}

void Djdd808Editor::selectVoice (int voice, bool audition)
{
    selectedVoice = juce::jlimit (0, Djdd808Processor::numVoices - 1, voice);
    const juce::String id (Djdd808Processor::voiceId (selectedVoice));

    // Selected-voice knobs: LEVEL plus the knobs the hardware gave
    // this voice (BD tone/decay, SD tone/snappy, tom tuning,
    // CY tone/decay, OH decay; level-only voices show just LEVEL).
    struct KnobSpec { const char* suffix; const char* label; };
    static const KnobSpec specs[Djdd808Processor::numVoices][2] = {
        { { "Tone", "TONE" },     { "Decay", "DECAY" } },   // BD
        { { "Tone", "TONE" },     { "Snappy", "SNAPPY" } }, // SD
        { { "Tuning", "TUNING" }, { nullptr, nullptr } },   // LT
        { { "Tuning", "TUNING" }, { nullptr, nullptr } },   // MT
        { { "Tuning", "TUNING" }, { nullptr, nullptr } },   // HT
        { { nullptr, nullptr },   { nullptr, nullptr } },   // RS
        { { nullptr, nullptr },   { nullptr, nullptr } },   // CL
        { { nullptr, nullptr },   { nullptr, nullptr } },   // CP
        { { nullptr, nullptr },   { nullptr, nullptr } },   // MA
        { { nullptr, nullptr },   { nullptr, nullptr } },   // CB
        { { "Tone", "TONE" },     { "Decay", "DECAY" } },   // CY
        { { "Decay", "DECAY" },   { nullptr, nullptr } },   // OH
        { { nullptr, nullptr },   { nullptr, nullptr } },   // CH
    };
    voiceKnobs[0]->setParameter (id + "Level", "LEVEL");
    voiceKnobs[0]->setVisible (true);
    for (int i = 0; i < 2; ++i)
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
    modeButton.setVisible (selectedVoice >= Djdd808Processor::lt
                           && selectedVoice <= Djdd808Processor::ht);
    refreshButtons();
    repaint();
    if (audition)
        proc.previewVoice (selectedVoice);
}

void Djdd808Editor::refreshButtons()
{
    seqButton.setToggleState (paramValue ("seqOn") > 0.5f,
                              juce::dontSendNotification);
    const bool playing = paramValue ("play") > 0.5f;
    playButton.setToggleState (playing, juce::dontSendNotification);
    playButton.setButtonText (playing ? "STOP" : "PLAY");
    const int pattern = proc.currentPattern();
    for (int i = 0; i < Djdd808Processor::numPatterns; ++i)
        patternButtons[(size_t) i].setToggleState (i == pattern,
                                                   juce::dontSendNotification);
    for (int v = 0; v < Djdd808Processor::numVoices; ++v)
    {
        auto& button = voiceButtons[(size_t) v];
        button.setToggleState (v == selectedVoice, juce::dontSendNotification);
        // Tom rows show their conga name when switched.
        juce::String label (Djdd808Processor::voiceShortName (v));
        if (proc.tomIsConga (v))
            label = v == Djdd808Processor::lt ? "LC"
                  : v == Djdd808Processor::mt ? "MC" : "HC";
        if (button.getButtonText() != label)
            button.setButtonText (label);
    }
    if (modeButton.isVisible())
    {
        const bool conga = proc.tomIsConga (selectedVoice);
        modeButton.setButtonText (conga ? "CONGA" : "TOM");
        modeButton.setToggleState (conga, juce::dontSendNotification);
    }
}

void Djdd808Editor::refreshTick()
{
    const int step = proc.currentStep();
    const int pattern = proc.currentPattern();
    juce::String modeLabel;
    for (int v = Djdd808Processor::lt; v <= Djdd808Processor::ht; ++v)
        modeLabel += proc.tomIsConga (v) ? "C" : "T";
    if (step != lastStepShown || pattern != lastPatternShown
        || modeLabel != lastModeLabel)
    {
        lastStepShown = step;
        lastPatternShown = pattern;
        lastModeLabel = modeLabel;
        grid.repaint();
        refreshButtons();
        repaint();
    }
}

bool Djdd808Editor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        setParam ("play", paramValue ("play") > 0.5f ? 0.0f : 1.0f);
        refreshButtons();
        return true;
    }
    return false;
}

void Djdd808Editor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // background + footer

    const auto panel = contentArea().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (panel.translated (0.0f, 3.0f), 10.0f);
    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    // Header print.
    auto header = headerBounds.reduced (18, 0);
    g.setColour (printWhite);
    g.setFont (printedFont (30.0f, true, 0.06f));
    g.drawText ("DJDD-808", header, juce::Justification::centredLeft, false);
    const int titleWidth = juce::GlyphArrangement::getStringWidthInt (
        g.getCurrentFont(), "DJDD-808");
    g.setColour (accentOrange);
    g.setFont (printedFont (13.0f, true, 0.34f));
    g.drawText ("RHYTHM COMPOSER", header.withTrimmedLeft (titleWidth + 16),
                juce::Justification::centredLeft, false);

    // Hairlines under the header and control strip.
    g.setColour (hairline);
    g.fillRect (panel.getX() + 18.0f, (float) headerBounds.getBottom() + 2.0f,
                panel.getWidth() - 36.0f, 1.2f);
    g.fillRect (panel.getX() + 18.0f, (float) stripBounds.getBottom() + 2.0f,
                panel.getWidth() - 36.0f, 1.2f);

    // Section captions.
    g.setColour (printMuted);
    g.setFont (printedFont (10.5f, true, 0.22f));
    g.drawText ("PATTERN", patternCaptionBounds,
                juce::Justification::centredLeft, false);

    // Selected voice name over its knobs.
    auto voiceTitle = voicePanelBounds.withHeight (20);
    juce::String title = juce::String (Djdd808Processor::voiceShortName (selectedVoice))
                       + "  -  " + Djdd808Processor::voiceLongName (selectedVoice);
    if (proc.tomIsConga (selectedVoice))
        title = (selectedVoice == Djdd808Processor::lt ? "LC  -  Low Conga"
               : selectedVoice == Djdd808Processor::mt ? "MC  -  Mid Conga"
                                                       : "HC  -  Hi Conga");
    g.setColour (accentOrange);
    g.setFont (printedFont (12.0f, true, 0.18f));
    g.drawText (title.toUpperCase(), voiceTitle,
                juce::Justification::centredLeft, false);

    // Accent row label in the gutter.
    g.setColour (printMuted);
    g.setFont (printedFont (11.0f, true, 0.14f));
    g.drawText ("ACCENT", accentLabelBounds,
                juce::Justification::centredLeft, false);
}

void Djdd808Editor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    auto panel = contentArea();
    headerBounds = panel.removeFromTop (52);
    stripBounds = panel.removeFromTop (126);
    auto gridArea = panel.reduced (14, 8);

    // Header buttons, right-aligned: SEQ | PLAY
    {
        auto row = headerBounds.reduced (18, 11);
        playButton.setBounds (row.removeFromRight (86));
        row.removeFromRight (8);
        seqButton.setBounds (row.removeFromRight (64));
    }

    // Control strip: pattern + random/clear | selected voice | globals.
    {
        auto strip = stripBounds.reduced (18, 6);
        auto left = strip.removeFromLeft (352);
        auto globals = strip.removeFromRight (368);
        auto voicePanel = strip.reduced (10, 0);
        voicePanelBounds = voicePanel;

        patternCaptionBounds = left.removeFromTop (20);
        auto patternRow = left.removeFromTop (36).reduced (0, 2);
        for (auto& button : patternButtons)
        {
            button.setBounds (patternRow.removeFromLeft (38));
            patternRow.removeFromLeft (5);
        }
        left.removeFromTop (10);
        auto editRow = left.removeFromTop (36).reduced (0, 2);
        randomButton.setBounds (editRow.removeFromLeft (110));
        editRow.removeFromLeft (8);
        clearButton.setBounds (editRow.removeFromLeft (90));

        // Selected-voice knobs (+ tom/conga switch when shown).
        auto knobsArea = voicePanel.withTrimmedTop (20);
        if (modeButton.isVisible())
        {
            auto modeArea = knobsArea.removeFromRight (84);
            modeButton.setBounds (modeArea.withHeight (34)
                                      .withY (modeArea.getCentreY() - 17));
            knobsArea.removeFromRight (6);
        }
        const int cellW = knobsArea.getWidth() / 3;
        for (int i = 0; i < 3; ++i)
            voiceKnobs[(size_t) i]->setBounds (
                knobsArea.withX (knobsArea.getX() + cellW * i)
                         .withWidth (i == 2 ? knobsArea.getWidth() - cellW * 2
                                            : cellW));

        const int gCellW = globals.getWidth() / 4;
        djdd_808_editor::DarkKnob* globalKnobs[4] =
            { &tempoKnob, &swingKnob, &accentKnob, &masterKnob };
        for (int i = 0; i < 4; ++i)
            globalKnobs[i]->setBounds (
                globals.withX (globals.getX() + gCellW * i)
                       .withWidth (i == 3 ? globals.getWidth() - gCellW * 3
                                          : gCellW));
    }

    // Grid + row gutter, aligned row for row.
    {
        constexpr int gutterWidth = 196;
        auto gutter = gridArea.removeFromLeft (gutterWidth);
        grid.setBounds (gridArea);

        const float rowH = (float) (gridArea.getHeight()
                                    - djdd_808_editor::StepGrid::numberRowH)
                         / (float) Djdd808Processor::numRows;
        auto rowRect = [&] (int row)
        {
            const int y = gridArea.getY()
                        + djdd_808_editor::StepGrid::numberRowH
                        + juce::roundToInt (rowH * (float) row);
            const int h = juce::roundToInt (rowH * (float) (row + 1))
                        - juce::roundToInt (rowH * (float) row);
            return juce::Rectangle<int> (gutter.getX(), y, gutterWidth, h);
        };

        accentLabelBounds = rowRect (0).reduced (2, 0);

        for (int v = 0; v < Djdd808Processor::numVoices; ++v)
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
