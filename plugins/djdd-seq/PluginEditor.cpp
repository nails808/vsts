#include "PluginEditor.h"
#include "FactoryPatterns.h"

#include <cmath>

namespace
{
// Monochromatic Berlin-techno palette (approved v5 mockup).
const juce::Colour bg        { 0xff0a0a0a };
const juce::Colour panel     { 0xff141414 };
const juce::Colour rowFace   { 0xff191919 };
const juce::Colour boxFace   { 0xff1f1f1f };
const juce::Colour stepOff   { 0xff232323 };
const juce::Colour stepOn    { 0xffc9c9c9 };
const juce::Colour stepAccent{ 0xfff4f4f4 };
const juce::Colour red       { 0xffff1e1e };
const juce::Colour redDark   { 0xff450b0b };
const juce::Colour printWhite{ 0xfff2f2f2 };
const juce::Colour printMuted{ 0xff8f8f8f };
const juce::Colour hairline  { 0xff333333 };

juce::Font font (float size, bool bold = false, float kerning = 0.0f)
{
    auto f = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    f.setExtraKerningFactor (kerning);
    return f;
}

void styleButton (juce::TextButton& b, const juce::String& tooltip = {})
{
    b.setColour (juce::TextButton::buttonColourId, boxFace);
    b.setColour (juce::TextButton::buttonOnColourId, printWhite);
    b.setColour (juce::TextButton::textColourOffId, printMuted);
    b.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff0a0a0a));
    if (tooltip.isNotEmpty())
        b.setTooltip (tooltip);
}

juce::String pct (double v) { return juce::String (juce::roundToInt (v)) + "%"; }
juce::String db (double v)
{
    return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + "dB";
}
juce::String plain (double v) { return juce::String (juce::roundToInt (v)); }
juce::String ratioText (double v) { return juce::String (juce::roundToInt (v)) + ":1"; }
juce::String panText (double v)
{
    if (std::abs (v) < 0.02) return "C";
    return (v < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (v) * 100));
}
juce::String noValue (double) { return {}; }
} // namespace

namespace djdd_seq_editor
{

SeqKnob::SeqKnob (juce::AudioProcessorValueTreeState& apvts,
                  const juce::String& paramId, const juce::String& label,
                  std::function<juce::String (double)> formatValue,
                  bool labelBelowIn)
    : apvtsRef (apvts), format (std::move (formatValue)), labelBelow (labelBelowIn)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (300);
    slider.setColour (juce::Slider::rotarySliderFillColourId, printWhite);
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, hairline);
    slider.setColour (juce::Slider::thumbColourId, printWhite);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    setParameter (paramId, label);
}

void SeqKnob::setParameter (const juce::String& paramId, const juce::String& label)
{
    name = label;
    slider.setTooltip (label + " - drag vertically, double-click to reset");
    attachment.reset();
    if (auto* parameter = apvtsRef.getParameter (paramId))
    {
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
        slider.setDoubleClickReturnValue (
            true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    }
    repaint();
}

void SeqKnob::resized()
{
    auto area = getLocalBounds();
    if (labelBelow)
    {
        valueBounds = area.removeFromBottom (14);
        labelBounds = area.removeFromBottom (14);
    }
    else
    {
        labelBounds = area.removeFromTop (15);
        valueBounds = area.removeFromBottom (14);
    }
    const int size = juce::jmin (area.getWidth(), area.getHeight());
    slider.setBounds (juce::Rectangle<int> (size, size).withCentre (area.getCentre()));
}

void SeqKnob::paint (juce::Graphics& g)
{
    // Auto-fit so long labels (RELEASE, THRESH) stay readable in the
    // narrow Tab 2 chain cells as well as the wide header cells.
    auto fitted = [] (const juce::String& text, int width, float kerning)
    {
        const float perChar = 0.72f + kerning;
        const float size = text.isEmpty() ? 10.5f
            : juce::jmin (10.5f, (float) width / (perChar * (float) text.length()));
        return font (juce::jmax (7.5f, size), true, kerning);
    };
    g.setColour (printMuted);
    g.setFont (fitted (name, labelBounds.getWidth(), 0.12f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);
    const auto value = format (slider.getValue());
    g.setColour (printWhite);
    g.setFont (fitted (value, valueBounds.getWidth(), 0.0f));
    g.drawText (value, valueBounds, juce::Justification::centred, false);
}

} // namespace djdd_seq_editor


namespace djdd_seq_editor
{

MonoLookAndFeel::MonoLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, printWhite);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, printWhite);
    setColour (juce::PopupMenu::highlightedTextColourId, bg);
    setColour (juce::PopupMenu::headerTextColourId, printMuted);
    setColour (juce::ComboBox::textColourId, printWhite);
    setColour (juce::Label::textColourId, printWhite);
}

void MonoLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y,
                                        int width, int height,
                                        float pos, float startAngle,
                                        float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const auto radius = diameter * 0.5f;
    const auto angle = startAngle + pos * (endAngle - startAngle);
    const auto arcRadius = radius * 0.86f;
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                         startAngle, endAngle, true);
    g.setColour (hairline);
    g.strokePath (track, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
    if (pos > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             startAngle, angle, true);
        g.setColour (printWhite.withAlpha (0.85f));
        g.strokePath (value, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }
    const auto bodyRadius = radius * 0.66f;
    const auto body = juce::Rectangle<float> (bodyRadius * 2.0f, bodyRadius * 2.0f)
                          .withCentre (centre);
    g.setColour (juce::Colour (0xff1c1c1c));
    g.fillEllipse (body);
    g.setColour (hairline.brighter (0.2f));
    g.drawEllipse (body.reduced (0.5f), 1.0f);
    g.setColour (printWhite);
    g.drawLine ({ centre.getPointOnCircumference (bodyRadius * 0.3f, angle),
                  centre.getPointOnCircumference (bodyRadius * 0.88f, angle) },
                juce::jmax (2.0f, radius * 0.07f));
}

void MonoLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                            const juce::Colour& backgroundColour,
                                            bool highlighted, bool down)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    auto colour = button.getToggleState() ? printWhite : backgroundColour;
    if (! button.getToggleState() && down)
        colour = colour.brighter (0.18f);
    else if (! button.getToggleState() && highlighted)
        colour = colour.brighter (0.09f);
    if (! button.isEnabled())
        colour = colour.withAlpha (0.45f);
    g.setColour (colour);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (button.getToggleState() ? printWhite : hairline);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
}

void MonoLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height,
                                    bool isDown, int, int, int buttonW, int,
                                    juce::ComboBox& comboBox)
{
    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    auto colour = comboBox.findColour (juce::ComboBox::backgroundColourId);
    if (isDown)
        colour = colour.brighter (0.15f);
    g.setColour (colour);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (hairline);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
    const float cx = (float) (width - buttonW / 2);
    const float cy = (float) height * 0.5f;
    const float s = juce::jmin (7.0f, (float) height * 0.28f);
    juce::Path chevron;
    chevron.startNewSubPath (cx - s * 0.7f, cy - s * 0.35f);
    chevron.lineTo (cx, cy + s * 0.45f);
    chevron.lineTo (cx + s * 0.7f, cy - s * 0.35f);
    g.setColour (printMuted);
    g.strokePath (chevron, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

} // namespace djdd_seq_editor

//==============================================================================
DjddSeqEditor::DjddSeqEditor (DjddSeqProcessor& processor)
    : DjddEditorBase (processor, "DJDD-SEQ", "16-step sample sequencer"),
      proc (processor),
      swingKnob (processor.apvts, "swing", "SWING", pct, true),
      masterKnob (processor.apvts, "master", "MASTER", db, true)
{
    setLookAndFeel (&monoLookAndFeel);
    playButton.setButtonText (juce::String::charToString (0x25b6)); // play triangle
    stopButton.setButtonText (juce::String::charToString (0x25a0)); // stop square
    styleButton (playButton, "Play (internal transport; host transport also runs the sequencer)");
    styleButton (stopButton, "Stop");
    playButton.onClick = [this] { setParam ("play", 1.0f); refreshButtons(); };
    stopButton.onClick = [this] { setParam ("play", 0.0f); refreshButtons(); };
    addAndMakeVisible (playButton);
    addAndMakeVisible (stopButton);
    addAndMakeVisible (swingKnob);
    addAndMakeVisible (masterKnob);

    for (auto* box : { &lengthBox, &resolutionBox })
    {
        box->setColour (juce::ComboBox::backgroundColourId, boxFace);
        box->setColour (juce::ComboBox::textColourId, printWhite);
        box->setColour (juce::ComboBox::outlineColourId, hairline);
        box->setColour (juce::ComboBox::buttonColourId, boxFace);
        box->setColour (juce::ComboBox::arrowColourId, printMuted);
        box->setJustificationType (juce::Justification::centred);
        addAndMakeVisible (*box);
    }
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter ("length")))
        lengthBox.addItemList (choice->choices, 1);
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter ("resolution")))
        resolutionBox.addItemList (choice->choices, 1);
    lengthBox.setTooltip ("Pattern length in steps");
    resolutionBox.setTooltip ("Step resolution");
    lengthAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc.apvts, "length", lengthBox);
    resolutionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc.apvts, "resolution", resolutionBox);

    for (int p = 0; p < DjddSeqProcessor::numPatterns; ++p)
    {
        auto& b = patternButtons[(size_t) p];
        b.setButtonText (juce::String::charToString ('A' + p));
        styleButton (b, "Click: edit + add to chain in click order. "
                        "Shift-click: remove from chain. Double-click: loop this pattern only.");
        b.onClick = [this, p]
        {
            const auto mods = juce::ModifierKeys::getCurrentModifiers();
            auto chain = proc.getChain();
            const bool inChain = std::find (chain.begin(), chain.end(), p) != chain.end();
            if (mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown())
            {
                if (inChain)
                    chain.erase (std::remove (chain.begin(), chain.end(), p), chain.end());
                else
                    chain.push_back (p);
                proc.setChain (chain);
            }
            else
            {
                proc.setEditPattern (p);
                if (! inChain)
                {
                    chain.push_back (p);
                    proc.setChain (chain);
                }
            }
            refreshButtons();
            repaint();
        };
        addAndMakeVisible (b);
    }
    styleButton (clearButton, "Clear the editing pattern");
    styleButton (randomButton, "Randomize the editing pattern (density + humanize)");
    clearButton.onClick = [this] { proc.clearPattern (proc.getEditPattern()); repaint(); };
    randomButton.onClick = [this]
    {
        proc.randomizePattern (proc.getEditPattern(),
                               paramValue ("density") * 0.01f,
                               paramValue ("humanize") * 0.01f);
        repaint();
    };
    addAndMakeVisible (clearButton);
    addAndMakeVisible (randomButton);

    for (auto* s : { &densitySlider, &humanizeSlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setColour (juce::Slider::backgroundColourId, hairline);
        s->setColour (juce::Slider::trackColourId, printMuted);
        s->setColour (juce::Slider::thumbColourId, printWhite);
        s->onValueChange = [this] { repaint (patternRowBounds); };
        addAndMakeVisible (*s);
    }
    densitySlider.setTooltip ("Randomize density");
    humanizeSlider.setTooltip ("Humanize: timing/velocity scatter and probability steps");
    if (auto* p = proc.apvts.getParameter ("density"))
        densityAttachment = std::make_unique<juce::SliderParameterAttachment> (*p, densitySlider);
    if (auto* p = proc.apvts.getParameter ("humanize"))
        humanizeAttachment = std::make_unique<juce::SliderParameterAttachment> (*p, humanizeSlider);

    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
    {
        const juce::String id (DjddSeqProcessor::trackId (t));
        auto& mute = muteButtons[(size_t) t];
        auto& solo = soloButtons[(size_t) t];
        mute.setButtonText ("M");
        solo.setButtonText ("S");
        styleButton (mute, "Mute " + juce::String (DjddSeqProcessor::trackName (t)));
        styleButton (solo, "Solo " + juce::String (DjddSeqProcessor::trackName (t)));
        mute.setClickingTogglesState (true);
        solo.setClickingTogglesState (true);
        if (auto* p = proc.apvts.getParameter (id + "Mute"))
            muteAttachments[(size_t) t] =
                std::make_unique<juce::ButtonParameterAttachment> (*p, mute);
        if (auto* p = proc.apvts.getParameter (id + "Solo"))
            soloAttachments[(size_t) t] =
                std::make_unique<juce::ButtonParameterAttachment> (*p, solo);
        addAndMakeVisible (mute);
        addAndMakeVisible (solo);
    }

    // Chain knobs per track: Sample(3) Destroy(3) FX(3) Comp(4) Level(2).
    static const struct { const char* suffix; const char* label;
                          std::function<juce::String (double)> fmt; } knobDefs[15] = {
        { "Tone", "TONE", noValue }, { "Decay", "DECAY", noValue },
        { "Sat", "SAT", noValue },
        { "Drive", "DRIVE", noValue }, { "Crush", "CRUSH", noValue },
        { "Filter", "FILTER", noValue },
        { "Echo", "ECHO", noValue },
        { "Delay", "DELAY", [] (double) { return juce::String ("3/16"); } },
        { "Reverb", "REVERB", noValue },
        { "Thresh", "THRESH", db }, { "Ratio", "RATIO", ratioText },
        { "Attack", "ATTACK", noValue }, { "Release", "RELEASE", noValue },
        { "Vol", "VOL", db }, { "Pan", "PAN", panText },
    };
    // Tab 2 chain controls: every track bound once, in chain order.
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
    {
        const juce::String id (DjddSeqProcessor::trackId (t));
        for (int i = 0; i < 15; ++i)
        {
            chainKnobs[(size_t) t][(size_t) i] =
                std::make_unique<djdd_seq_editor::SeqKnob> (
                    proc.apvts, id + knobDefs[i].suffix,
                    knobDefs[i].label, knobDefs[i].fmt);
            addChildComponent (*chainKnobs[(size_t) t][(size_t) i]);
        }
        auto& rev = revButtons[(size_t) t];
        auto& choke = chokeButtons[(size_t) t];
        rev.setButtonText ("OFF");
        choke.setButtonText ("-");
        styleButton (rev, "Reverse playback ("                          + juce::String (DjddSeqProcessor::trackName (t)) + ")");
        styleButton (choke, "Choke group: tracks in the same group cut each other off. Click to cycle.");
        rev.onClick = [this, t]
        {
            const juce::String pid = juce::String (DjddSeqProcessor::trackId (t)) + "Rev";
            setParam (pid.toRawUTF8(), paramValue (pid.toRawUTF8()) > 0.5f ? 0.0f : 1.0f);
            refreshButtons();
        };
        choke.onClick = [this, t]
        {
            const juce::String pid = juce::String (DjddSeqProcessor::trackId (t)) + "Choke";
            const int next = ((int) paramValue (pid.toRawUTF8()) + 1) % 5;
            setParam (pid.toRawUTF8(), (float) next);
            refreshButtons();
        };
        addChildComponent (rev);
        addChildComponent (choke);
    }

    // Tab menu, very bottom-left above the footer.
    tabButtons[0].setButtonText ("1  SEQUENCER");
    tabButtons[1].setButtonText ("2  TRACKS");
    styleButton (tabButtons[0], "Tab 1: tracks + step sequencer");
    styleButton (tabButtons[1], "Tab 2: waveforms + track parameters/effects");
    for (int tab = 0; tab < 2; ++tab)
    {
        tabButtons[(size_t) tab].onClick = [this, tab] { setTab (tab); };
        addAndMakeVisible (tabButtons[(size_t) tab]);
    }
    // Headless snapshot/mockup aid: DJDD_SEQ_TAB=2 opens on Tab 2.
    if (juce::SystemStats::getEnvironmentVariable ("DJDD_SEQ_TAB", {}) == "2")
        currentTab = 1;

    setSize (1400, 1150);
    setResizeLimits (1100, 860, 1600, 1200);
    setTab (currentTab);
    refreshButtons();
    refreshTimer.startTimer (33);
}

DjddSeqEditor::~DjddSeqEditor()
{
    refreshTimer.stopTimer();
    setLookAndFeel (nullptr);
}

void DjddSeqEditor::setParam (const char* id, float value)
{
    proc.setParameterValue (id, value);
}
float DjddSeqEditor::paramValue (const char* id) const
{
    if (auto* p = proc.apvts.getRawParameterValue (id))
        return p->load();
    return 0.0f;
}

void DjddSeqEditor::setTab (int tab)
{
    currentTab = juce::jlimit (0, 1, tab);
    const bool tracks = currentTab == 1;
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
    {
        revButtons[(size_t) t].setVisible (tracks);
        chokeButtons[(size_t) t].setVisible (tracks);
        for (auto& k : chainKnobs[(size_t) t])
            k->setVisible (tracks);
    }
    refreshButtons();
    resized();
    repaint();
}

//==============================================================================
void DjddSeqEditor::resized()
{
    DjddEditorBase::resized();
    auto area = contentArea().reduced (12, 4); // equal margins all round

    // Tab menu strip: very bottom-left, above the shared footer.
    tabBarBounds = area.removeFromBottom (48);
    {
        auto tabs = tabBarBounds.withHeight (40)
                        .withY (tabBarBounds.getBottom() - 40);
        tabButtons[0].setBounds (tabs.removeFromLeft (168));
        tabs.removeFromLeft (8);
        tabButtons[1].setBounds (tabs.removeFromLeft (140));
    }
    area.removeFromBottom (10);

    // Header
    headerBounds = area.removeFromTop (88);
    {
        auto h = headerBounds;
        h.removeFromLeft (300);                       // title block (painted)
        playButton.setBounds (h.removeFromLeft (58).withSizeKeepingCentre (58, 58));
        h.removeFromLeft (10);
        stopButton.setBounds (h.removeFromLeft (58).withSizeKeepingCentre (58, 58));
        h.removeFromLeft (16);
        bpmBounds = h.removeFromLeft (168).withSizeKeepingCentre (168, 62);
        h.removeFromLeft (14);
        swingKnob.setBounds (h.removeFromLeft (72));
        masterKnob.setBounds (h.removeFromLeft (72));
        h.removeFromLeft (10);
        auto lengthCol = h.removeFromLeft (128);
        lengthBox.setBounds (lengthCol.withTrimmedTop (26).withHeight (40));
        h.removeFromLeft (12);
        auto resCol = h.removeFromLeft (112);
        resolutionBox.setBounds (resCol.withTrimmedTop (26).withHeight (40));
        h.removeFromLeft (12);
        patternsBounds = h.withTrimmedTop (26).withHeight (40);
    }
    area.removeFromTop (12);

    // Pattern / chain row
    patternRowBounds = area.removeFromTop (72);
    {
        auto r = patternRowBounds.reduced (14, 10);
        r.removeFromLeft (118);                       // PATTERN / CHAIN label
        for (int p = 0; p < DjddSeqProcessor::numPatterns; ++p)
        {
            patternButtons[(size_t) p].setBounds (r.removeFromLeft (52));
            r.removeFromLeft (8);
        }
        r.removeFromLeft (6);
        clearButton.setBounds (r.removeFromLeft (104));
        r.removeFromLeft (10);
        randomButton.setBounds (r.removeFromLeft (136));
        r.removeFromLeft (20);
        auto densityCol = r.removeFromLeft (196);
        densitySlider.setBounds (densityCol.withTrimmedTop (22));
        r.removeFromLeft (18);
        humanizeSlider.setBounds (r.withTrimmedTop (22));
    }
    area.removeFromTop (8);
    numbersBounds = area.removeFromTop (18);

    // Track rows: all 10, same rows on both tabs.
    const int rowGap = 8;
    const int rowH = (area.getHeight()
                      - rowGap * (DjddSeqProcessor::numTracks - 1))
                     / DjddSeqProcessor::numTracks;
    int y = area.getY();
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
    {
        rowBounds[(size_t) t] = { area.getX(), y, area.getWidth(), rowH };
        y += rowH + rowGap;
    }

    // Tab 1 steps: square, even spacing, right of name + M/S.
    const int leftBlock = 216 + 12 + 42 + 8 + 42;
    stepsX = area.getX() + leftBlock + 14;
    const int stepsW = area.getRight() - stepsX;
    stepGap = 6;
    stepSize = juce::jmin (rowH - 8, (stepsW - stepGap * 15) / 16);

    // Tab 2 columns: name 168 | M/S stacked 34 | waveform | 17 chain
    // cells filling the rest, so the chain ends flush with the rows.
    chainCellW = juce::jlimit (34, 52,
                               (area.getWidth() - 230 - 240) / 17);
    const int waveformW = area.getWidth() - 230 - chainCellW * 17;
    chainX = area.getX() + 168 + 8 + 34 + 8 + waveformW + 12;

    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
    {
        const auto row = rowBounds[(size_t) t];
        if (currentTab == 0)
        {
            auto r = row;
            r.removeFromLeft (216 + 12);
            const int btnH = juce::jmin (42, rowH - 12);
            muteButtons[(size_t) t].setBounds (
                r.removeFromLeft (42).withSizeKeepingCentre (42, btnH));
            r.removeFromLeft (8);
            soloButtons[(size_t) t].setBounds (
                r.removeFromLeft (42).withSizeKeepingCentre (42, btnH));
        }
        else
        {
            const int msX = row.getX() + 168 + 8;
            const int msH = (rowH - 6) / 2;
            muteButtons[(size_t) t].setBounds (msX, row.getY(), 34, msH);
            soloButtons[(size_t) t].setBounds (msX, row.getY() + msH + 6, 34, msH);
        }
        waveformBounds[(size_t) t] = { row.getX() + 168 + 8 + 34 + 8,
                                       row.getY() + 6, waveformW, rowH - 12 };
    }
    layoutTrackChains();
}

void DjddSeqEditor::layoutTrackChains()
{
    // 17 equal cells per track: Playback(2) Sample(3) Destroy(3)
    // FX(3) Compressor(4) Level(2), in chain order.
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
    {
        const auto row = rowBounds[(size_t) t];
        auto cell = [&] (int i)
        {
            return juce::Rectangle<int> (chainX + i * chainCellW, row.getY(),
                                         chainCellW, row.getHeight());
        };
        revButtons[(size_t) t].setBounds (cell (0).reduced (5, 0)
                                              .withTrimmedTop (10).withHeight (36));
        chokeButtons[(size_t) t].setBounds (cell (1).reduced (5, 0)
                                                .withTrimmedTop (10).withHeight (36));
        for (int i = 0; i < 15; ++i)
            chainKnobs[(size_t) t][(size_t) i]->setBounds (cell (i + 2));
    }
}

juce::Rectangle<int> DjddSeqEditor::stepBounds (int track, int step) const
{
    const auto row = rowBounds[(size_t) track];
    return { stepsX + step * (stepSize + stepGap),
             row.getCentreY() - stepSize / 2, stepSize, stepSize };
}
juce::Rectangle<int> DjddSeqEditor::nameBounds (int track) const
{
    const auto row = rowBounds[(size_t) track];
    const int h = juce::jmin (48, row.getHeight() - 10);
    const int w = currentTab == 0 ? 216 : 168;
    return { row.getX() + (currentTab == 0 ? 8 : 0),
             row.getCentreY() - h / 2, w, h };
}
int DjddSeqEditor::trackAtY (int y) const
{
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
        if (rowBounds[(size_t) t].contains (rowBounds[(size_t) t].getCentreX(), y))
            return t;
    return -1;
}
bool DjddSeqEditor::cellAt (juce::Point<int> pos, int& track, int& step) const
{
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
        for (int s = 0; s < DjddSeqProcessor::numSteps; ++s)
            if (stepBounds (t, s).contains (pos))
            {
                track = t; step = s;
                return true;
            }
    return false;
}

//==============================================================================
void DjddSeqEditor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // footer
    auto content = contentArea();
    g.setColour (bg);
    g.fillRect (content);

    // Header frame + title
    g.setColour (panel);
    g.fillRect (headerBounds);
    g.setColour (hairline);
    g.drawRect (headerBounds, 1);
    {
        auto title = headerBounds.reduced (18, 12).removeFromLeft (282);
        g.setColour (printWhite);
        g.setFont (font (40.0f, true, 0.01f));
        g.drawText ("DJDD-SEQ", title.removeFromTop (46),
                    juce::Justification::centredLeft, false);
        g.setColour (printMuted);
        g.setFont (font (12.5f, true, 0.18f));
        g.drawText ("16-STEP SAMPLE SEQUENCER", title,
                    juce::Justification::centredLeft, false);
    }
    // BPM box
    g.setColour (juce::Colour (0xff050505));
    g.fillRect (bpmBounds);
    g.setColour (hairline);
    g.drawRect (bpmBounds, 1);
    {
        auto b = bpmBounds.reduced (12, 6);
        g.setColour (printWhite);
        g.setFont (font (34.0f, true));
        g.drawText (juce::String (proc.displayBpm(), 1),
                    b.removeFromLeft (104), juce::Justification::centredLeft, false);
        g.setFont (font (11.0f, true, 0.1f));
        g.setColour (printMuted);
        g.drawText ("BPM", b.removeFromTop (22), juce::Justification::centredLeft, false);
        g.drawText (proc.hostTransportPlaying() ? "HOST" : "INT",
                    b, juce::Justification::centredLeft, false);
    }
    // Header column labels
    g.setColour (printMuted);
    g.setFont (font (11.0f, true, 0.16f));
    auto labelAbove = [&] (juce::Rectangle<int> box, const char* text)
    {
        g.drawText (text, box.withY (headerBounds.getY() + 8).withHeight (16),
                    juce::Justification::centredLeft, false);
    };
    labelAbove (lengthBox.getBounds(), "LENGTH");
    labelAbove (resolutionBox.getBounds(), "RESOLUTION");
    labelAbove (patternsBounds, "PATTERNS");
    // Patterns dropdown box
    g.setColour (boxFace);
    g.fillRect (patternsBounds);
    g.setColour (hairline);
    g.drawRect (patternsBounds, 1);
    g.setColour (printWhite);
    g.setFont (font (14.0f, true, 0.04f));
    g.drawText (proc.currentPatternName(),
                patternsBounds.reduced (12, 0).withTrimmedRight (28),
                juce::Justification::centredLeft, false);
    g.setColour (printMuted);
    g.setFont (font (13.0f, true));
    auto patternsArrow = patternsBounds;
    g.drawText (juce::String::charToString (0x25bc),
                patternsArrow.removeFromRight (30),
                juce::Justification::centred, false);
    g.setFont (font (9.5f, true, 0.1f));
    g.drawText ("R-CLICK: NEW - SAVE - DUPE - DELETE - EDIT - MIDI",
                patternsBounds.withY (patternsBounds.getBottom() + 3).withHeight (13),
                juce::Justification::centredLeft, false);

    // Pattern row frame + labels
    g.setColour (panel);
    g.fillRect (patternRowBounds);
    g.setColour (hairline);
    g.drawRect (patternRowBounds, 1);
    {
        auto label = patternRowBounds.reduced (14, 10).removeFromLeft (110);
        g.setColour (printMuted);
        g.setFont (font (11.0f, true, 0.16f));
        g.drawText ("PATTERN", label.removeFromTop (20),
                    juce::Justification::centredLeft, false);
        g.setColour (printWhite);
        g.setFont (font (11.5f, true, 0.08f));
        juce::String chainText = "CHAIN ";
        const auto chain = proc.getChain();
        if (chain.empty())
            chainText += juce::String::charToString ('A' + proc.getEditPattern());
        else
            for (size_t i = 0; i < chain.size(); ++i)
                chainText += (i > 0 ? " + " : "")
                           + juce::String::charToString ('A' + chain[i]);
        g.drawText (chainText, label, juce::Justification::centredLeft, false);

        auto densityLabel = densitySlider.getBounds()
                                .withY (patternRowBounds.getY() + 10).withHeight (16);
        g.setColour (printMuted);
        g.setFont (font (11.0f, true, 0.16f));
        g.drawText ("DENSITY", densityLabel, juce::Justification::centredLeft, false);
        g.setColour (printWhite);
        g.drawText (pct (paramValue ("density")), densityLabel,
                    juce::Justification::centredRight, false);
        auto humanLabel = humanizeSlider.getBounds()
                              .withY (patternRowBounds.getY() + 10).withHeight (16);
        g.setColour (printMuted);
        g.drawText ("HUMANIZE", humanLabel, juce::Justification::centredLeft, false);
        g.setColour (printWhite);
        g.drawText (pct (paramValue ("humanize")), humanLabel,
                    juce::Justification::centredRight, false);
    }

    const int current = proc.currentStep();
    const int edit = proc.getEditPattern();
    if (currentTab == 0)
    {
        // Step numbers + SAMPLE caption; red current step, Tab 1 only.
        g.setColour (printMuted);
        g.setFont (font (10.5f, true, 0.14f));
        g.drawText ("SAMPLE", numbersBounds.withWidth (120),
                    juce::Justification::centredLeft, false);
        for (int s = 0; s < DjddSeqProcessor::numSteps; ++s)
        {
            g.setColour (s == current ? red : printMuted);
            g.setFont (font (11.0f, true));
            g.drawText (juce::String (s + 1),
                        numbersBounds.withX (stepsX + s * (stepSize + stepGap))
                                     .withWidth (stepSize),
                        juce::Justification::centred, false);
        }
    }
    else
    {
        // Tab 2 column captions: chain groups in chain order.
        g.setColour (printMuted);
        g.setFont (font (10.5f, true, 0.14f));
        g.drawText ("TRACK", numbersBounds.withWidth (168),
                    juce::Justification::centredLeft, false);
        if (! waveformBounds[0].isEmpty())
            g.drawText ("WAVEFORM",
                        numbersBounds.withX (waveformBounds[0].getX())
                                     .withWidth (waveformBounds[0].getWidth()),
                        juce::Justification::centredLeft, false);
        static const struct { const char* name; int first; int count; } groups[6] = {
            { "PLAYBACK", 0, 2 }, { "SAMPLE", 2, 3 }, { "DESTROY", 5, 3 },
            { "FX", 8, 3 }, { "COMPRESSOR", 11, 4 }, { "LEVEL", 15, 2 },
        };
        g.setFont (font (10.5f, true, 0.18f));
        for (const auto& gr : groups)
            g.drawText (gr.name,
                        juce::Rectangle<int> (chainX + gr.first * chainCellW,
                                              numbersBounds.getY(),
                                              gr.count * chainCellW,
                                              numbersBounds.getHeight()),
                        juce::Justification::centred, false);
    }

    // Track rows
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
    {
        const auto row = rowBounds[(size_t) t];
        g.setColour (rowFace);
        g.fillRect (row);
        // Sample name box
        const auto name = nameBounds (t);
        g.setColour (juce::Colour (0xff050505));
        g.fillRect (name);
        g.setColour (hairline);
        g.drawRect (name, 1);
        if (currentTab == 0)
        {
            // Track name with loaded indicator: red dot = sample
            // loaded on this track, grey dot = none loaded.
            const bool loaded = proc.hasSample (t);
            const float dotR = 5.0f;
            const juce::Point<float> dotCentre { (float) name.getX() + 17.0f,
                                                 (float) name.getCentreY() };
            g.setColour (loaded ? red : printMuted.withAlpha (0.45f));
            g.fillEllipse (juce::Rectangle<float> (dotR * 2.0f, dotR * 2.0f)
                               .withCentre (dotCentre));
            auto text = name.reduced (8, 4).withTrimmedLeft (24);
            g.setColour (printWhite);
            g.setFont (font (15.5f, true));
            g.drawText (DjddSeqProcessor::trackName (t),
                        text.removeFromTop (22),
                        juce::Justification::centredLeft, true);
            g.setColour (loaded ? printMuted
                                : printMuted.withAlpha (0.65f));
            g.setFont (font (10.5f, true));
            g.drawText (loaded ? proc.sampleDisplayName (t)
                               : juce::String ("NO SAMPLE"),
                        text, juce::Justification::centredLeft, true);
        }
        else
        {
            g.setColour (printMuted);
            g.setFont (font (12.0f, true));
            g.drawText (juce::String (t + 1), name.reduced (8, 0).withWidth (24),
                        juce::Justification::centredLeft, false);
            auto text = name.reduced (8, 4).withTrimmedLeft (26);
            g.setColour (printWhite);
            g.setFont (font (14.0f, true, 0.06f));
            g.drawText (juce::String (DjddSeqProcessor::trackName (t)).toUpperCase(),
                        text.removeFromTop (20),
                        juce::Justification::centredLeft, true);
            g.setColour (proc.hasSample (t) ? printMuted
                                            : printMuted.withAlpha (0.7f));
            g.setFont (font (11.0f, true));
            g.drawText (proc.sampleDisplayName (t), text,
                        juce::Justification::centredLeft, true);
            paintWaveform (g, t);
            // Chain group separators + Rev/Choke captions
            g.setColour (hairline);
            for (int first : { 2, 5, 8, 11, 15 })
            {
                const int x = chainX + first * chainCellW;
                g.drawVerticalLine (x, (float) row.getY() + 6.0f,
                                    (float) row.getBottom() - 6.0f);
            }
            g.setColour (printMuted);
            g.setFont (font (10.0f, true, 0.1f));
            g.drawText ("REV",
                        revButtons[(size_t) t].getBounds()
                            .withY (revButtons[(size_t) t].getBottom() + 3)
                            .withHeight (14),
                        juce::Justification::centred, false);
            g.drawText ("CHOKE",
                        chokeButtons[(size_t) t].getBounds()
                            .withY (chokeButtons[(size_t) t].getBottom() + 3)
                            .withHeight (14),
                        juce::Justification::centred, false);
            continue; // no steps / no red playhead on Tab 2
        }

        // Steps (Tab 1 only, red current-step column)
        for (int s = 0; s < DjddSeqProcessor::numSteps; ++s)
        {
            const auto cell = stepBounds (t, s);
            const int value = proc.getStepValue (edit, t, s);
            const int prob = proc.getStepProbability (edit, t, s);
            const bool isCurrent = s == current;
            juce::Colour fill = stepOff;
            if (value == 1) fill = stepOn;
            if (value == 2) fill = stepAccent;
            if (isCurrent)
                fill = value > 0 ? red : redDark;
            g.setColour (fill);
            g.fillRoundedRectangle (cell.toFloat(), 3.0f);
            if (isCurrent && value == 0)
            {
                g.setColour (red.withAlpha (0.85f));
                g.drawRoundedRectangle (cell.toFloat().reduced (0.5f), 3.0f, 1.2f);
            }
            if (value == 2)
            {
                g.setColour (juce::Colour (0xff0a0a0a));
                const float d = 9.0f;
                g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (
                    { (float) cell.getCentreX(), (float) cell.getY() + 11.0f }));
            }
            if (value > 0 && prob < 100)
            {
                g.setColour (juce::Colour (0xff0a0a0a).withAlpha (0.75f));
                g.setFont (font (9.0f, true));
                g.drawText (juce::String (prob),
                            cell.reduced (2).removeFromBottom (13),
                            juce::Justification::centred, false);
            }
        }
    }

    // Hint beside the tab menu (bottom-left, above the footer).
    g.setColour (printMuted);
    g.setFont (font (10.5f, true, 0.12f));
    g.drawText (currentTab == 0
                    ? "TRACKS + STEPS - PARAMETERS / EFFECTS ON TAB 2"
                    : "DRAG A SAMPLE ONTO A WAVEFORM - CLICK WAVEFORM TO BROWSE",
                tabBarBounds.withTrimmedLeft (168 + 8 + 140 + 20)
                            .withHeight (40)
                            .withY (tabBarBounds.getBottom() - 40),
                juce::Justification::centredLeft, false);
}

//==============================================================================
const DjddSeqEditor::WaveCache& DjddSeqEditor::waveformFor (int track)
{
    auto& cache = waveCaches[(size_t) track];
    const auto key = proc.samplePath (track) + "|"
                   + proc.sampleDisplayName (track);
    if (key != cache.key)
    {
        cache.key = key;
        cache.hasSample = proc.getWaveformPeaks (track, 240, cache.mins,
                                                 cache.maxs,
                                                 cache.lengthSeconds);
    }
    return cache;
}

void DjddSeqEditor::paintWaveform (juce::Graphics& g, int track)
{
    const auto box = waveformBounds[(size_t) track];
    g.setColour (juce::Colour (0xff050505));
    g.fillRect (box);
    g.setColour (hairline);
    g.drawRect (box, 1);
    const auto& wave = waveformFor (track);
    const float midY = (float) box.getCentreY();
    const float halfH = (float) box.getHeight() * 0.5f - 5.0f;
    if (! wave.hasSample || wave.mins.empty())
    {
        g.setColour (hairline.brighter (0.25f));
        g.drawHorizontalLine (box.getCentreY(), (float) box.getX() + 6.0f,
                              (float) box.getRight() - 6.0f);
        g.setColour (printMuted.withAlpha (0.75f));
        g.setFont (font (10.0f, true, 0.14f));
        g.drawText ("DROP SAMPLE / CLICK TO LOAD",
                    box.withHeight (16).withY (box.getCentreY() + 4),
                    juce::Justification::centred, false);
        return;
    }
    g.setColour (hairline);
    g.drawHorizontalLine (box.getCentreY(), (float) box.getX() + 2.0f,
                          (float) box.getRight() - 2.0f);
    const int bins = (int) wave.mins.size();
    const float innerW = (float) box.getWidth() - 8.0f;
    g.setColour (printWhite.withAlpha (0.88f));
    for (int i = 0; i < bins; ++i)
    {
        const float x = (float) box.getX() + 4.0f
                      + innerW * (float) i / (float) bins;
        const float top = midY - wave.maxs[(size_t) i] * halfH;
        const float bottom = midY - wave.mins[(size_t) i] * halfH;
        g.drawVerticalLine (juce::roundToInt (x), top,
                            juce::jmax (bottom, top + 1.0f));
    }
    g.setColour (printMuted);
    g.setFont (font (9.5f, true));
    g.drawText (juce::String (wave.lengthSeconds, 2) + "s",
                box.reduced (6, 3).removeFromBottom (13),
                juce::Justification::centredRight, false);
}

//==============================================================================
void DjddSeqEditor::refreshButtons()
{
    const bool playing = paramValue ("play") > 0.5f;
    playButton.setToggleState (playing, juce::dontSendNotification);
    playButton.setColour (juce::TextButton::buttonColourId, printWhite);
    playButton.setColour (juce::TextButton::textColourOffId,
                          playing ? red : juce::Colour (0xff0a0a0a));
    const auto chain = proc.getChain();
    const int edit = proc.getEditPattern();
    // Red = pattern currently playing (chain-aware, from the audio
    // thread); white = editing pattern; bright text = in the chain.
    const int playingPattern = proc.sequencerPlaying()
                                   ? proc.playingPattern() : -1;
    for (int p = 0; p < DjddSeqProcessor::numPatterns; ++p)
    {
        auto& b = patternButtons[(size_t) p];
        const bool inChain = std::find (chain.begin(), chain.end(), p) != chain.end();
        const bool isPlaying = p == playingPattern;
        b.setToggleState (false, juce::dontSendNotification);
        b.setColour (juce::TextButton::buttonColourId,
                     isPlaying ? red : p == edit ? printWhite : boxFace);
        b.setColour (juce::TextButton::buttonOnColourId,
                     isPlaying ? red : printWhite);
        b.setColour (juce::TextButton::textColourOffId,
                     isPlaying ? printWhite
                               : p == edit ? juce::Colour (0xff0a0a0a)
                                           : inChain ? printWhite : printMuted);
        b.setColour (juce::TextButton::textColourOnId,
                     isPlaying ? printWhite : juce::Colour (0xff0a0a0a));
        b.repaint();
    }
    for (int tab = 0; tab < 2; ++tab)
    {
        auto& b = tabButtons[(size_t) tab];
        const bool active = tab == currentTab;
        b.setToggleState (false, juce::dontSendNotification);
        b.setColour (juce::TextButton::buttonColourId,
                     active ? printWhite : boxFace);
        b.setColour (juce::TextButton::buttonOnColourId, printWhite);
        b.setColour (juce::TextButton::textColourOffId,
                     active ? juce::Colour (0xff0a0a0a) : printMuted);
        b.setColour (juce::TextButton::textColourOnId,
                     juce::Colour (0xff0a0a0a));
        b.repaint();
    }
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
    {
        const juce::String id (DjddSeqProcessor::trackId (t));
        const bool rev = paramValue ((id + "Rev").toRawUTF8()) > 0.5f;
        auto& revB = revButtons[(size_t) t];
        revB.setButtonText (rev ? "ON" : "OFF");
        revB.setColour (juce::TextButton::buttonColourId,
                        rev ? printWhite : boxFace);
        revB.setColour (juce::TextButton::textColourOffId,
                        rev ? juce::Colour (0xff0a0a0a) : printMuted);
        const int choke = (int) paramValue ((id + "Choke").toRawUTF8());
        chokeButtons[(size_t) t].setButtonText (choke == 0 ? "-"
                                                           : juce::String (choke));
    }
}

void DjddSeqEditor::refreshTick()
{
    const int step = proc.currentStep();
    const int pattern = proc.playingPattern();
    const bool playing = proc.sequencerPlaying();
    const bool patternChanged = pattern != lastPatternShown
                             || playing != lastPlayingShown
                             || proc.currentPatternName() != lastPatternName;
    // Loaded-sample dots / waveforms update live on load or clear,
    // however the sample changed (drop, browse, menu, state recall).
    juce::String sampleKey;
    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
        sampleKey += (proc.hasSample (t) ? "1" : "0")
                   + proc.sampleDisplayName (t) + ";";
    const bool samplesChanged = sampleKey != lastSampleKey;
    if (samplesChanged)
        lastSampleKey = sampleKey;
    if (patternChanged || samplesChanged
        || (currentTab == 0 && step != lastStepShown))
    {
        lastStepShown = step;
        lastPatternShown = pattern;
        lastPlayingShown = playing;
        lastPatternName = proc.currentPatternName();
        if (patternChanged)
            refreshButtons(); // red playing-pattern button
        repaint();
    }
    else
    {
        repaint (bpmBounds);
    }
}

//==============================================================================
void DjddSeqEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    if (patternsBounds.contains (pos))
    {
        showPatternsMenu (e.mods.isPopupMenu());
        return;
    }
    if (bpmBounds.contains (pos))
    {
        draggingBpm = true;
        bpmDragStart = paramValue ("bpm");
        return;
    }
    int track = -1, step = -1;
    if (currentTab == 0 && cellAt (pos, track, step))
    {
        if (e.mods.isPopupMenu())
        {
            showStepMenu (track, step);
            return;
        }
        const int edit = proc.getEditPattern();
        const int value = proc.getStepValue (edit, track, step);
        dragValue = (value + 1) % 3; // off -> on -> accent -> off
        proc.setStep (edit, track, step, dragValue,
                      proc.getStepProbability (edit, track, step));
        draggingSteps = true;
        lastDragTrack = track;
        lastDragStep = step;
        repaint();
        return;
    }
    const int t = trackAtY (pos.y);
    if (t >= 0 && (nameBounds (t).contains (pos)
                   || (currentTab == 1
                       && waveformBounds[(size_t) t].contains (pos))))
    {
        if (e.mods.isPopupMenu())
            showTrackMenu (t);
        else
            chooseSampleFile (t);
    }
}

void DjddSeqEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingBpm)
    {
        const float delta = (float) (e.getMouseDownY() - e.y) * 0.25f;
        setParam ("bpm", juce::jlimit (60.0f, 200.0f, bpmDragStart + delta));
        repaint (bpmBounds);
        return;
    }
    if (! draggingSteps)
        return;
    int track = -1, step = -1;
    if (cellAt (e.getPosition(), track, step)
        && (track != lastDragTrack || step != lastDragStep))
    {
        const int edit = proc.getEditPattern();
        proc.setStep (edit, track, step, dragValue,
                      proc.getStepProbability (edit, track, step));
        lastDragTrack = track;
        lastDragStep = step;
        repaint();
    }
}

void DjddSeqEditor::mouseUp (const juce::MouseEvent&)
{
    draggingSteps = false;
    draggingBpm = false;
}

void DjddSeqEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    if (bpmBounds.contains (pos))
    {
        setParam ("bpm", 128.0f);
        repaint (bpmBounds);
        return;
    }
    // Double-click a pattern button: loop it alone. (The button also
    // receives the clicks; this fires on the editor for the gaps.)
    for (int p = 0; p < DjddSeqProcessor::numPatterns; ++p)
        if (patternButtons[(size_t) p].getBounds().contains (pos))
        {
            proc.setEditPattern (p);
            proc.setChain ({ p });
            refreshButtons();
            repaint();
        }
    const int t = trackAtY (pos.y);
    if (t >= 0 && (nameBounds (t).contains (pos)
                   || (currentTab == 1
                       && waveformBounds[(size_t) t].contains (pos))))
        proc.previewTrack (t);
}

bool DjddSeqEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".aif")
            || f.endsWithIgnoreCase (".aiff") || f.endsWithIgnoreCase (".flac")
            || f.endsWithIgnoreCase (".mp3") || f.endsWithIgnoreCase (".ogg"))
            return true;
    return false;
}

void DjddSeqEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    juce::ignoreUnused (x);
    int t = trackAtY (y);
    if (t < 0)
        t = 0;
    // Multiple files fill consecutive tracks from the drop row.
    for (const auto& f : files)
    {
        if (t >= DjddSeqProcessor::numTracks)
            break;
        if (proc.loadSampleFile (t, juce::File (f)))
            ++t;
    }
    repaint();
}

//==============================================================================
void DjddSeqEditor::chooseSampleFile (int track)
{
    chooser = std::make_unique<juce::FileChooser> (
        "Load sample for " + juce::String (DjddSeqProcessor::trackName (track)),
        juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
        [this, track] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile() && proc.loadSampleFile (track, file))
                repaint();
        });
}

void DjddSeqEditor::chooseMidiExport (int track)
{
    const auto suggested = proc.currentPatternName().toLowerCase()
                               .replaceCharacter (' ', '-') + ".mid";
    chooser = std::make_unique<juce::FileChooser> (
        track >= 0 ? "Export track sequence as MIDI" : "Export pattern as MIDI",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
            .getChildFile (suggested),
        "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, track] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file != juce::File())
                proc.exportMidi (file.withFileExtension ("mid"),
                                 proc.getEditPattern(), track);
        });
}

void DjddSeqEditor::chooseMidiImport()
{
    chooser = std::make_unique<juce::FileChooser> (
        "Import MIDI pattern", juce::File(), "*.mid;*.midi");
    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (file.existsAsFile()
                && proc.importMidi (file, proc.getEditPattern()))
                repaint();
        });
}

void DjddSeqEditor::promptPatternName (const juce::String& title,
                                       const juce::String& initial,
                                       std::function<void (juce::String)> done)
{
    auto* window = new juce::AlertWindow (title, "Pattern name:",
                                          juce::MessageBoxIconType::NoIcon);
    window->addTextEditor ("name", initial);
    window->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true,
        juce::ModalCallbackFunction::create ([window, done] (int result)
        {
            if (result == 1)
                done (window->getTextEditorContents ("name").trim());
            delete window;
        }), false);
}

void DjddSeqEditor::saveUserPattern (const juce::String& name)
{
    if (name.isEmpty())
        return;
    proc.setPatternName (name.toUpperCase());
    auto xml = proc.patternToXml (proc.getEditPattern(), proc.currentPatternName());
    const auto safe = name.replaceCharacters ("\\/:*?\"<>|", "---------");
    const auto file = DjddSeqProcessor::userPatternsFolder()
                          .getChildFile (safe + ".djddseqpattern");
    xml->writeTo (file);
    repaint();
}

void DjddSeqEditor::loadUserPatternFile (const juce::File& file)
{
    if (auto xml = juce::XmlDocument::parse (file))
        if (proc.patternFromXml (proc.getEditPattern(), *xml))
        {
            if (xml->hasAttribute ("bpm"))
                setParam ("bpm", (float) xml->getDoubleAttribute ("bpm"));
            if (xml->hasAttribute ("swing"))
                setParam ("swing", (float) xml->getDoubleAttribute ("swing"));
            repaint();
        }
}

void DjddSeqEditor::showPatternsMenu (bool management)
{
    juce::PopupMenu menu;
    if (management)
    {
        menu.addItem (1, "Create new pattern");
        menu.addItem (2, "Save pattern...");
        menu.addItem (3, "Duplicate pattern");
        menu.addItem (4, "Delete pattern");
        menu.addItem (5, "Edit pattern name...");
        menu.addSeparator();
        menu.addItem (6, "Import pattern from MIDI...");
        menu.addItem (7, "Export pattern as MIDI...");
        menu.addSeparator();
    }
    // Factory library grouped House / Garage / Techno.
    for (const char* category : { "House", "Garage", "Techno" })
    {
        juce::PopupMenu sub;
        juce::String lastStyle;
        for (int i = 0; i < djdd_seq_factory::numPatterns; ++i)
        {
            const auto& fp = djdd_seq_factory::patterns[i];
            if (juce::String (fp.category) != category)
                continue;
            if (lastStyle.isNotEmpty() && lastStyle != fp.style)
                sub.addSeparator();
            lastStyle = fp.style;
            sub.addItem (1000 + i,
                         juce::String (fp.style) + " - " + fp.name
                             + " (" + juce::String (fp.bpm) + " BPM)");
        }
        menu.addSubMenu (juce::String (category) + " (factory)", sub);
    }
    // User patterns from the user folder.
    const auto userFiles = DjddSeqProcessor::userPatternsFolder()
                               .findChildFiles (juce::File::findFiles, false,
                                                "*.djddseqpattern");
    if (! userFiles.isEmpty())
    {
        juce::PopupMenu sub;
        for (int i = 0; i < userFiles.size(); ++i)
            sub.addItem (2000 + i, userFiles[i].getFileNameWithoutExtension());
        menu.addSubMenu ("User patterns", sub);
    }

    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (this)
                            .withTargetScreenArea (localAreaToGlobal (patternsBounds)),
        [this, userFiles] (int result)
        {
            const int edit = proc.getEditPattern();
            if (result >= 1000 && result < 1000 + djdd_seq_factory::numPatterns)
            {
                proc.loadFactoryPattern (result - 1000, edit);
            }
            else if (result >= 2000 && result < 2000 + userFiles.size())
            {
                loadUserPatternFile (userFiles[result - 2000]);
            }
            else switch (result)
            {
                case 1: // create new
                    proc.clearPattern (edit);
                    proc.setPatternName ("UNTITLED");
                    break;
                case 2: // save
                    promptPatternName ("Save pattern", proc.currentPatternName(),
                                       [this] (juce::String n) { saveUserPattern (n); });
                    break;
                case 3: // duplicate into the next slot
                {
                    const int dest = (edit + 1) % DjddSeqProcessor::numPatterns;
                    for (int t = 0; t < DjddSeqProcessor::numTracks; ++t)
                        for (int s = 0; s < DjddSeqProcessor::numSteps; ++s)
                            proc.setStep (dest, t, s,
                                          proc.getStepValue (edit, t, s),
                                          proc.getStepProbability (edit, t, s));
                    proc.setEditPattern (dest);
                    proc.setPatternName (proc.currentPatternName() + " COPY");
                    refreshButtons();
                    break;
                }
                case 4: // delete (user file if it exists, then clear slot)
                {
                    const auto file = DjddSeqProcessor::userPatternsFolder()
                        .getChildFile (proc.currentPatternName()
                                           .replaceCharacters ("\\/:*?\"<>|", "---------")
                                       + ".djddseqpattern");
                    if (file.existsAsFile())
                        file.deleteFile();
                    proc.clearPattern (edit);
                    proc.setPatternName ("UNTITLED");
                    break;
                }
                case 5: // edit name
                    promptPatternName ("Edit pattern", proc.currentPatternName(),
                        [this] (juce::String n)
                        {
                            if (n.isNotEmpty())
                                proc.setPatternName (n.toUpperCase());
                            repaint();
                        });
                    break;
                case 6: chooseMidiImport(); break;
                case 7: chooseMidiExport (-1); break;
                default: break;
            }
            repaint();
        });
}

void DjddSeqEditor::showTrackMenu (int track)
{
    juce::PopupMenu menu;
    menu.addItem (1, "Load sample...");
    menu.addItem (2, "Clear sample", proc.hasSample (track));
    menu.addItem (3, "Preview", proc.hasSample (track));
    menu.addSeparator();
    menu.addItem (4, "Export sequence as MIDI...");
    menu.addItem (5, "Clear track steps");
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (this)
                            .withTargetScreenArea (localAreaToGlobal (nameBounds (track))),
        [this, track] (int result)
        {
            const int edit = proc.getEditPattern();
            switch (result)
            {
                case 1: chooseSampleFile (track); break;
                case 2: proc.clearSample (track); break;
                case 3: proc.previewTrack (track); break;
                case 4: chooseMidiExport (track); break;
                case 5:
                    for (int s = 0; s < DjddSeqProcessor::numSteps; ++s)
                        proc.setStep (edit, track, s, 0, 100);
                    break;
                default: break;
            }
            repaint();
        });
}

void DjddSeqEditor::showStepMenu (int track, int step)
{
    const int edit = proc.getEditPattern();
    const int value = proc.getStepValue (edit, track, step);
    const int prob = proc.getStepProbability (edit, track, step);
    juce::PopupMenu menu;
    menu.addItem (1, "Off", true, value == 0);
    menu.addItem (2, "On", true, value == 1);
    menu.addItem (3, "Accent", true, value == 2);
    menu.addSeparator();
    juce::PopupMenu probMenu;
    for (int p : { 25, 50, 75, 90, 100 })
        probMenu.addItem (100 + p, juce::String (p) + "%", true, prob == p);
    menu.addSubMenu ("Probability", probMenu);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (this)
                            .withTargetScreenArea (localAreaToGlobal (stepBounds (track, step))),
        [this, track, step, edit, value, prob] (int result)
        {
            if (result >= 1 && result <= 3)
                proc.setStep (edit, track, step, result - 1, prob);
            else if (result >= 125 && result <= 200)
                proc.setStep (edit, track, step, value == 0 ? 1 : value, result - 100);
            repaint();
        });
}
