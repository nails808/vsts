#include "PluginEditor.h"

#include <cmath>

namespace
{
// Flat silver panel palette (clean digital style, like Xone EQ):
// silver face, near-black print, 303 red for LEDs/accents, house
// amber for active toggles via the shared look and feel.
const juce::Colour panelTop    { 0xffdbdcde };
const juce::Colour panelBottom { 0xffc6c8cc };
const juce::Colour printDark   { 0xff1c1e22 };
const juce::Colour printMuted  { 0xff53565e };
const juce::Colour acidRed     { 0xffd8232a };
const juce::Colour cellLight   { 0xffe9eaec };
const juce::Colour cellDark    { 0xff2a2c31 };

juce::Font printedFont (float size, bool bold, float kerning = 0.0f)
{
    auto font = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    font.setExtraKerningFactor (kerning);
    return font;
}

void styleSilverButton (juce::TextButton& button, const juce::String& tooltip)
{
    button.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffe4e5e7));
    button.setColour (juce::TextButton::textColourOffId, printDark);
    button.setColour (juce::TextButton::textColourOnId, printDark);
    button.setTooltip (tooltip);
}

juce::String noteName (int midiNote)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F",
                                   "F#", "G", "G#", "A", "A#", "B" };
    const int pc = ((midiNote % 12) + 12) % 12;
    return juce::String (names[pc]) + juce::String (midiNote / 12 - 1);
}

bool isBlackKey (int midiNote)
{
    const int pc = ((midiNote % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}
} // namespace

namespace djdd_303_editor
{

//==============================================================================
SilverKnob::SilverKnob (juce::AudioProcessorValueTreeState& apvts,
                        const juce::String& paramId,
                        const juce::String& label,
                        std::function<juce::String (double)> formatValue)
    : name (label), format (std::move (formatValue))
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (300);
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setName (label);
    slider.setTitle (label);
    slider.setTooltip (label + " - drag vertically, Shift for fine, double-click to reset");
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);

    if (auto* parameter = apvts.getParameter (paramId))
    {
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
        slider.setDoubleClickReturnValue (
            true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    }
}

void SilverKnob::resized()
{
    auto area = getLocalBounds();
    labelBounds = area.removeFromTop (17);
    valueBounds = area.removeFromBottom (17);
    const int size = juce::jmin (area.getWidth(), area.getHeight());
    slider.setBounds (juce::Rectangle<int> (size, size)
                          .withCentre (area.getCentre()));
}

void SilverKnob::paint (juce::Graphics& g)
{
    g.setColour (printDark);
    g.setFont (printedFont (11.5f, true, 0.16f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    g.setColour (printMuted);
    g.setFont (printedFont (11.0f, true, 0.02f));
    g.drawText (format (slider.getValue()), valueBounds,
                juce::Justification::centred, false);
}

//==============================================================================
// Grid geometry: a label gutter on the left, then 16 columns grouped
// in fours. Rows: step numbers, NOTE, GATE, ACCENT, SLIDE.
namespace
{
constexpr int gutterWidth = 66;
constexpr int numberRowH = 18;
} // namespace

StepGrid::StepGrid (Djdd303Processor& processor) : proc (processor)
{
    setTooltip ("Drag a note cell up/down to change pitch (wheel works too). "
                "Click GATE / ACCENT / SLIDE to toggle.");
}

juce::Rectangle<int> StepGrid::columnBounds (int step) const
{
    const auto area = getLocalBounds().withTrimmedLeft (gutterWidth);
    const float colW = (float) area.getWidth() / (float) Djdd303Processor::numSteps;
    const int x = area.getX() + juce::roundToInt (colW * (float) step);
    const int w = area.getX() + juce::roundToInt (colW * (float) (step + 1)) - x;
    return { x, 0, w, getHeight() };
}

juce::Rectangle<int> StepGrid::rowBounds (int row) const
{
    auto area = getLocalBounds().withTrimmedTop (numberRowH);
    // Note row is taller than the three toggle rows.
    const float unit = (float) area.getHeight() / 5.2f;
    const float heights[4] = { unit * 2.2f, unit, unit, unit };
    float y = (float) area.getY();
    for (int i = 0; i < row; ++i)
        y += heights[i];
    return { 0, juce::roundToInt (y), getWidth(),
             juce::roundToInt (heights[row]) };
}

StepGrid::Cell StepGrid::cellAt (juce::Point<int> pos) const
{
    if (pos.x < gutterWidth || pos.y < numberRowH)
        return {};
    const auto area = getLocalBounds().withTrimmedLeft (gutterWidth);
    const int step = juce::jlimit (0, Djdd303Processor::numSteps - 1,
        (pos.x - area.getX()) * Djdd303Processor::numSteps
            / juce::jmax (1, area.getWidth()));
    for (int row = 0; row < 4; ++row)
        if (rowBounds (row).contains (pos))
            return { step, row };
    return {};
}

void StepGrid::paint (juce::Graphics& g)
{
    const int pattern = proc.currentPattern();
    const int playingStep = proc.currentStep();

    // Row labels in the gutter.
    static const char* rowLabels[4] = { "NOTE", "GATE", "ACCENT", "SLIDE" };
    g.setFont (printedFont (10.0f, true, 0.08f));
    for (int row = 0; row < 4; ++row)
    {
        g.setColour (row == 2 ? acidRed : printMuted);
        auto label = rowBounds (row).withWidth (gutterWidth - 8);
        g.drawText (rowLabels[row], label, juce::Justification::centredRight, false);
    }

    for (int s = 0; s < Djdd303Processor::numSteps; ++s)
    {
        const auto step = proc.getStep (pattern, s);
        const auto col = columnBounds (s);
        const bool isPlaying = (s == playingStep);
        const bool beatStart = (s % 4 == 0);

        // Column backdrop: beat groups alternate very slightly; the
        // playing column gets a warm wash.
        if (isPlaying)
        {
            g.setColour (juce::Colour (0xfff5a84a).withAlpha (0.30f));
            g.fillRoundedRectangle (col.toFloat().reduced (1.0f, 0.0f), 5.0f);
        }
        else if ((s / 4) % 2 == 1)
        {
            g.setColour (juce::Colours::black.withAlpha (0.045f));
            g.fillRoundedRectangle (col.toFloat().reduced (1.0f, 0.0f), 5.0f);
        }

        // Step number + LED.
        auto numberArea = col.withHeight (numberRowH);
        g.setColour (beatStart ? printDark : printMuted);
        g.setFont (printedFont (10.5f, true, 0.05f));
        g.drawText (juce::String (s + 1),
                    numberArea.withTrimmedRight (col.getWidth() / 2),
                    juce::Justification::centredRight, false);
        const auto ledCentre = juce::Point<float> (
            (float) numberArea.getCentreX() + 9.0f,
            (float) numberArea.getCentreY());
        g.setColour (isPlaying ? acidRed
                               : juce::Colours::black.withAlpha (0.20f));
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (ledCentre));

        // NOTE cell: piano shading, note name, pitch position bar.
        auto noteCell = rowBounds (0).withX (col.getX()).withWidth (col.getWidth())
                                     .reduced (2, 2);
        const bool black = isBlackKey (step.note);
        g.setColour (! step.gate ? juce::Colour (0xffd2d4d7)
                                 : black ? cellDark : cellLight);
        g.fillRoundedRectangle (noteCell.toFloat(), 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawRoundedRectangle (noteCell.toFloat().reduced (0.5f), 4.0f, 1.0f);

        // Pitch bar: height maps C1..C4 across the cell.
        const float pitch01 = juce::jlimit (0.0f, 1.0f,
                                            (float) (step.note - 24) / 36.0f);
        const float barY = (float) noteCell.getBottom() - 6.0f
                           - pitch01 * (float) (noteCell.getHeight() - 26);
        g.setColour (step.gate ? acidRed : printMuted.withAlpha (0.6f));
        g.fillRoundedRectangle (
            juce::Rectangle<float> ((float) noteCell.getX() + 5.0f, barY,
                                    (float) noteCell.getWidth() - 10.0f, 3.5f),
            1.75f);

        g.setColour (! step.gate ? printMuted
                                 : black ? juce::Colour (0xfff2f0e9) : printDark);
        g.setFont (printedFont (12.0f, true, 0.02f));
        g.drawText (noteName (step.note),
                    noteCell.withTrimmedBottom (noteCell.getHeight() / 2),
                    juce::Justification::centred, false);

        // GATE / ACCENT / SLIDE toggle cells.
        const bool states[3] = { step.gate, step.accent, step.slide };
        const char* glyphs[3] = { "ON", "A", "~" };
        for (int row = 1; row <= 3; ++row)
        {
            auto cell = rowBounds (row - 1 + 1).withX (col.getX())
                                               .withWidth (col.getWidth())
                                               .reduced (2, 2);
            const bool on = states[row - 1];
            g.setColour (on ? (row == 2 ? acidRed : cellDark)
                            : juce::Colours::white.withAlpha (0.35f));
            g.fillRoundedRectangle (cell.toFloat(), 4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.drawRoundedRectangle (cell.toFloat().reduced (0.5f), 4.0f, 1.0f);
            g.setColour (on ? juce::Colour (0xfff5f2e8) : printMuted);
            g.setFont (printedFont (row == 3 ? 15.0f : 10.5f, true, 0.08f));
            g.drawText (glyphs[row - 1], cell, juce::Justification::centred, false);
        }
    }
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    const auto cell = cellAt (e.getPosition());
    if (cell.step < 0)
        return;
    const int pattern = proc.currentPattern();
    auto step = proc.getStep (pattern, cell.step);

    if (cell.row == 0)
    {
        dragStep = cell.step;
        dragStartNote = step.note;
        dragStartY = e.y;
        dragMoved = false;
        if (! proc.sequencerPlaying())
            proc.previewNote (step.note);
        return;
    }

    if (cell.row == 1)
    {
        step.gate = ! step.gate;
        if (! step.gate)
            step.accent = step.slide = false;
        else if (! proc.sequencerPlaying())
            proc.previewNote (step.note);
    }
    else if (cell.row == 2)
    {
        step.accent = ! step.accent;
        if (step.accent)
            step.gate = true;
    }
    else if (cell.row == 3)
    {
        step.slide = ! step.slide;
        if (step.slide)
            step.gate = true;
    }
    proc.setStep (pattern, cell.step, step);
    repaint();
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStep < 0)
        return;
    const int pattern = proc.currentPattern();
    auto step = proc.getStep (pattern, dragStep);
    const int semis = juce::roundToInt ((float) (dragStartY - e.y) / 6.0f);
    const int newNote = juce::jlimit (24, 60, dragStartNote + semis);
    if (newNote != step.note)
    {
        dragMoved = true;
        step.note = newNote;
        step.gate = true; // dragging a pitch arms the step
        proc.setStep (pattern, dragStep, step);
        if (! proc.sequencerPlaying())
            proc.previewNote (newNote);
        repaint();
    }
}

void StepGrid::mouseUp (const juce::MouseEvent&)
{
    if (dragStep >= 0 && ! proc.sequencerPlaying())
        proc.previewNoteOff();
    dragStep = -1;
    dragMoved = false;
}

void StepGrid::mouseWheelMove (const juce::MouseEvent& e,
                               const juce::MouseWheelDetails& wheel)
{
    const auto cell = cellAt (e.getPosition());
    if (cell.step < 0 || cell.row != 0)
        return;
    const int pattern = proc.currentPattern();
    auto step = proc.getStep (pattern, cell.step);
    step.note = juce::jlimit (24, 60,
                              step.note + (wheel.deltaY > 0.0f ? 1 : -1));
    step.gate = true;
    proc.setStep (pattern, cell.step, step);
    if (! proc.sequencerPlaying())
        proc.previewNote (step.note);
    repaint();
}

} // namespace djdd_303_editor

//==============================================================================
Djdd303Editor::Djdd303Editor (Djdd303Processor& processor)
    : DjddEditorBase (processor, "DJDD-303", "Acid bass line - synth + 16-step sequencer"),
      proc (processor),
      tuningKnob    (processor.apvts, "tuning",    "TUNING",
                     [] (double v) { return (v > 0.0 ? "+" : "")
                                            + juce::String (v, 1) + " st"; }),
      cutoffKnob    (processor.apvts, "cutoff",    "CUTOFF",
                     [] (double v) { return juce::String (juce::roundToInt (v)); }),
      resonanceKnob (processor.apvts, "resonance", "RESONANCE",
                     [] (double v) { return juce::String (juce::roundToInt (v)); }),
      envModKnob    (processor.apvts, "envMod",    "ENV MOD",
                     [] (double v) { return juce::String (juce::roundToInt (v)); }),
      decayKnob     (processor.apvts, "decay",     "DECAY",
                     [] (double v) { return juce::String (juce::roundToInt (v)); }),
      accentKnob    (processor.apvts, "accent",    "ACCENT",
                     [] (double v) { return juce::String (juce::roundToInt (v)); }),
      volumeKnob    (processor.apvts, "volume",    "VOLUME",
                     [] (double v) { return juce::String (juce::roundToInt (v)); }),
      bpmKnob       (processor.apvts, "bpm",       "TEMPO",
                     [] (double v) { return juce::String (juce::roundToInt (v)) + " BPM"; }),
      swingKnob     (processor.apvts, "swing",     "SWING",
                     [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; }),
      gateKnob      (processor.apvts, "gateLength", "GATE",
                     [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; }),
      grid (processor)
{
    for (auto* knob : { &tuningKnob, &cutoffKnob, &resonanceKnob, &envModKnob,
                        &decayKnob, &accentKnob, &volumeKnob,
                        &bpmKnob, &swingKnob, &gateKnob })
        addAndMakeVisible (*knob);
    addAndMakeVisible (grid);

    styleSilverButton (sawButton, "Sawtooth wave");
    styleSilverButton (squareButton, "Square wave (derived, like the hardware)");
    styleSilverButton (seqButton, "Sequencer on/off (off = play it from MIDI)");
    styleSilverButton (playButton, "Internal transport (standalone, or DAW stopped). "
                                   "Host transport takes over when the DAW plays.");
    sawButton.onClick    = [this] { setParam ("waveform", 0.0f); refreshButtons(); };
    squareButton.onClick = [this] { setParam ("waveform", 1.0f); refreshButtons(); };
    seqButton.onClick    = [this] { setParam ("seqOn", paramValue ("seqOn") > 0.5f ? 0.0f : 1.0f);
                                    refreshButtons(); };
    playButton.onClick   = [this] { setParam ("play", paramValue ("play") > 0.5f ? 0.0f : 1.0f);
                                    refreshButtons(); };
    for (auto* b : { &sawButton, &squareButton, &seqButton, &playButton })
    {
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }

    for (int i = 0; i < Djdd303Processor::numPatterns; ++i)
    {
        auto& button = patternButtons[(size_t) i];
        button.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
        styleSilverButton (button, "Pattern " + button.getButtonText());
        button.onClick = [this, i]
        {
            setParam ("pattern", (float) i / (float) (Djdd303Processor::numPatterns - 1));
            refreshButtons();
            grid.repaint();
        };
        addAndMakeVisible (button);
    }

    styleSilverButton (randomButton, "Randomise the current pattern (acid-flavoured)");
    styleSilverButton (clearButton, "Clear gates/accents/slides in the current pattern");
    randomButton.onClick = [this] { proc.randomisePattern (proc.currentPattern());
                                    grid.repaint(); };
    clearButton.onClick  = [this] { proc.clearPattern (proc.currentPattern());
                                    grid.repaint(); };
    addAndMakeVisible (randomButton);
    addAndMakeVisible (clearButton);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (780, 470, 1500, 950);
    setSize (940, 580);

    refreshButtons();
    refreshTimer.startTimerHz (30);
}

Djdd303Editor::~Djdd303Editor()
{
    refreshTimer.stopTimer();
}

float Djdd303Editor::paramValue (const char* paramId) const
{
    if (auto* value = proc.apvts.getRawParameterValue (paramId))
        return value->load();
    return 0.0f;
}

void Djdd303Editor::setParam (const char* paramId, float normalisedValue)
{
    if (auto* parameter = proc.apvts.getParameter (paramId))
        parameter->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalisedValue));
}

void Djdd303Editor::refreshButtons()
{
    const bool square = paramValue ("waveform") > 0.5f;
    sawButton.setToggleState (! square, juce::dontSendNotification);
    squareButton.setToggleState (square, juce::dontSendNotification);
    seqButton.setToggleState (paramValue ("seqOn") > 0.5f, juce::dontSendNotification);
    const bool playing = paramValue ("play") > 0.5f;
    playButton.setToggleState (playing, juce::dontSendNotification);
    playButton.setButtonText (playing ? "STOP" : "PLAY");
    const int pattern = proc.currentPattern();
    for (int i = 0; i < Djdd303Processor::numPatterns; ++i)
        patternButtons[(size_t) i].setToggleState (i == pattern,
                                                   juce::dontSendNotification);
}

void Djdd303Editor::refreshTick()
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

bool Djdd303Editor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        setParam ("play", paramValue ("play") > 0.5f ? 0.0f : 1.0f);
        refreshButtons();
        return true;
    }
    return false;
}

void Djdd303Editor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // background + footer

    const auto panel = contentArea().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle (panel.translated (0.0f, 3.0f), 10.0f);
    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    // Header print.
    auto header = headerBounds.reduced (18, 0);
    g.setColour (printDark);
    g.setFont (printedFont (30.0f, true, 0.06f));
    g.drawText ("DJDD-303", header, juce::Justification::centredLeft, false);
    const int titleWidth = juce::GlyphArrangement::getStringWidthInt (
        g.getCurrentFont(), "DJDD-303");
    g.setColour (acidRed);
    g.setFont (printedFont (13.0f, true, 0.34f));
    g.drawText ("BASS LINE", header.withTrimmedLeft (titleWidth + 16),
                juce::Justification::centredLeft, false);

    // Hairlines under the header and knob row.
    g.setColour (juce::Colours::black.withAlpha (0.16f));
    g.fillRect (panel.getX() + 18.0f, (float) headerBounds.getBottom() + 2.0f,
                panel.getWidth() - 36.0f, 1.2f);
    g.fillRect (panel.getX() + 18.0f, (float) knobRowBounds.getBottom() + 2.0f,
                panel.getWidth() - 36.0f, 1.2f);

    // Transport row caption.
    g.setColour (printMuted);
    g.setFont (printedFont (10.5f, true, 0.22f));
    g.drawText ("PATTERN", transportBounds.reduced (18, 0).withWidth (70),
                juce::Justification::centredLeft, false);
}

void Djdd303Editor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    auto panel = contentArea();
    headerBounds = panel.removeFromTop (52);
    knobRowBounds = panel.removeFromTop (138);
    transportBounds = panel.removeFromTop (86);
    auto gridArea = panel.reduced (14, 8);

    // Header buttons, right-aligned: SAW | SQUARE   SEQ | PLAY
    {
        auto row = headerBounds.reduced (18, 11);
        playButton.setBounds (row.removeFromRight (86));
        row.removeFromRight (8);
        seqButton.setBounds (row.removeFromRight (64));
        row.removeFromRight (22);
        squareButton.setBounds (row.removeFromRight (86));
        row.removeFromRight (6);
        sawButton.setBounds (row.removeFromRight (64));
    }

    // Seven 303 knobs across.
    {
        auto row = knobRowBounds.reduced (18, 6);
        djdd_303_editor::SilverKnob* knobs[7] = {
            &tuningKnob, &cutoffKnob, &resonanceKnob, &envModKnob,
            &decayKnob, &accentKnob, &volumeKnob };
        const int cellW = row.getWidth() / 7;
        for (int i = 0; i < 7; ++i)
            knobs[i]->setBounds (row.withX (row.getX() + cellW * i)
                                    .withWidth (i == 6 ? row.getWidth() - cellW * 6
                                                       : cellW));
    }

    // Transport row: PATTERN A-H, RANDOM, CLEAR, then TEMPO/SWING/GATE.
    {
        auto row = transportBounds.reduced (18, 4);
        row.removeFromLeft (74); // "PATTERN" caption
        auto buttons = row.withHeight (34).withY (row.getCentreY() - 17);
        for (auto& button : patternButtons)
        {
            button.setBounds (buttons.removeFromLeft (38));
            buttons.removeFromLeft (5);
        }
        buttons.removeFromLeft (10);
        randomButton.setBounds (buttons.removeFromLeft (84));
        buttons.removeFromLeft (6);
        clearButton.setBounds (buttons.removeFromLeft (70));

        auto knobsArea = row.removeFromRight (270);
        const int cellW = knobsArea.getWidth() / 3;
        bpmKnob.setBounds (knobsArea.withWidth (cellW));
        swingKnob.setBounds (knobsArea.withX (knobsArea.getX() + cellW)
                                     .withWidth (cellW));
        gateKnob.setBounds (knobsArea.withX (knobsArea.getX() + cellW * 2)
                                    .withWidth (knobsArea.getWidth() - cellW * 2));
    }

    grid.setBounds (gridArea);
}
