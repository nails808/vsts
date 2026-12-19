#include "PluginEditor.h"

#include <cmath>

namespace
{
// Panel palette, after the RMX-1000 layout: flat dark panel, printed
// white labels, blue SCENE FX backlight, red ISOLATE FX accents.
const juce::Colour panelTop    { 0xff212127 };
const juce::Colour panelBottom { 0xff16161b };
const juce::Colour printWhite  { 0xfff4f4f6 };
const juce::Colour printMuted  { 0xff9a9aa3 };
const juce::Colour amber       { 0xfff5a84a };
const juce::Colour pioneerBlue { 0xff2e9bff };
const juce::Colour isolateRed  { 0xffe83a30 };
const juce::Colour silver      { 0xffd4d4da };

constexpr float rotaryStart = juce::MathConstants<float>::pi * 1.25f; // bottom-left
constexpr float rotaryEnd   = juce::MathConstants<float>::pi * 2.75f; // bottom-right

juce::Point<float> polar (juce::Point<float> centre, float radius, float angle)
{
    // JUCE rotary convention: angle 0 (2*pi here) is straight up.
    return { centre.x + radius * std::sin (angle),
             centre.y - radius * std::cos (angle) };
}

juce::Font printedFont (float size, bool bold, float kerning = 0.0f)
{
    auto font = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    font.setExtraKerningFactor (kerning);
    return font;
}

// Flat panel: subtle vertical gradient, hairline border, soft shadow.
// No texture, screws or sheen -- a clean digital rendering of the
// hardware layout, Serum-style.
void paintFaceplate (juce::Graphics& g, juce::Rectangle<int> panelInt)
{
    const auto panel = panelInt.toFloat();

    for (int i = 3; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.10f));
        g.fillRoundedRectangle (panel.expanded ((float) i * 1.5f)
                                      .translated (0.0f, (float) i), 12.0f);
    }

    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);
}

juce::StringArray choiceNames (juce::AudioProcessorValueTreeState& apvts,
                               const juce::String& paramId)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (paramId)))
        return choice->choices;
    return {};
}

juce::String signedPercent (double value)
{
    const int rounded = juce::roundToInt (value);
    return (rounded > 0 ? "+" : "") + juce::String (rounded) + "%";
}

juce::String percent (double value)
{
    return juce::String (juce::roundToInt (value)) + "%";
}

juce::String decibels (double value)
{
    if (value <= -59.95)
        return juce::String::fromUTF8 ("-\xe2\x88\x9e dB");
    return (value > 0.05 ? "+" : "") + juce::String (value, 1) + " dB";
}
} // namespace

namespace djdd_rmx_fx_editor
{

//==============================================================================
void PioneerKnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y,
                                               int width, int height,
                                               float sliderPosProportional,
                                               float rotaryStartAngle,
                                               float rotaryEndAngle,
                                               juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centre = bounds.getCentre();
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
    const bool active = slider.isMouseOverOrDragging();

    // Value arc just outside the knob body.
    const int arcMode = (int) slider.getProperties().getWithDefault ("arcMode", 0);
    if (arcMode != 0)
    {
        const auto arcColour = juce::Colour ((juce::uint32) (int)
            slider.getProperties().getWithDefault ("arcColour", (int) amber.getARGB()));
        const float arcR = radius + 1.5f;
        auto arcPath = [&] (float from, float to)
        {
            juce::Path path;
            path.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, from, to, true);
            return path;
        };
        // Track.
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.strokePath (arcPath (rotaryStartAngle, rotaryEndAngle),
                      juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
        const float valueAngle = rotaryStartAngle
            + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        const float fromAngle = arcMode == 1
            ? (rotaryStartAngle + rotaryEndAngle) * 0.5f   // bipolar: from centre
            : rotaryStartAngle;                            // unipolar: from min
        if (std::abs (valueAngle - fromAngle) > 0.01f)
        {
            g.setColour (arcColour);
            g.strokePath (arcPath (juce::jmin (fromAngle, valueAngle),
                                   juce::jmax (fromAngle, valueAngle)),
                          juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
        }
    }

    // Flat knob: soft shadow, solid body, flat face, hairline borders.
    // No metal ring, knurling or recessed cap.
    const float bodyR = radius - juce::jmax (3.0f, radius * 0.06f);
    for (int i = 2; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.14f));
        const float r = bodyR + (float) i * 1.5f;
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f)
                           .withCentre (centre.translated (0.0f, 2.0f + (float) i)));
    }
    g.setColour (juce::Colour (active ? 0xff2e2e36 : 0xff26262e));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (active ? 0.22f : 0.13f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);

    const float capR = bodyR * 0.74f;
    g.setColour (juce::Colour (active ? 0xff34343e : 0xff2d2d35));
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    // Flat pointer line, face to rim.
    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path pointer;
    pointer.startNewSubPath (polar (centre, capR * 0.30f, angle));
    pointer.lineTo (polar (centre, bodyR - radius * 0.14f, angle));
    g.setColour (printWhite);
    g.strokePath (pointer,
                  juce::PathStrokeType (juce::jmax (2.5f, radius * 0.06f),
                                        juce::PathStrokeType::curved,
                                        juce::PathStrokeType::rounded));
}

//==============================================================================
HardwareKnob::HardwareKnob (juce::AudioProcessorValueTreeState& apvts,
                            const juce::String& paramId,
                            const juce::String& label,
                            Options optionsIn)
    : options (std::move (optionsIn)), name (label)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (280); // full travel in 280 px; Shift = fine
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setName (label);
    slider.setTitle (label);
    slider.setTooltip (label + " - drag vertically, Shift for fine, double-click to reset");
    slider.setLookAndFeel (&lookAndFeel);
    slider.getProperties().set ("arcMode", options.arcMode);
    slider.getProperties().set ("arcColour", (int) options.arcColour.getARGB());

    if (auto* parameter = apvts.getParameter (paramId))
    {
        slider.setDoubleClickReturnValue (true,
            parameter->convertFrom0to1 (parameter->getDefaultValue()));
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
        attachment->sendInitialUpdate();
    }

    slider.onValueChange = [this]
    {
        // Centre detent: gentle snap while the user is dragging.
        if (options.centreDetent && slider.isMouseButtonDown())
        {
            const double value = slider.getValue();
            if (value != options.detentValue
                && std::abs (value - options.detentValue) < options.detentWidth)
                slider.setValue (options.detentValue, juce::sendNotificationSync);
        }
        repaint();
    };

    addAndMakeVisible (slider);
}

HardwareKnob::~HardwareKnob()
{
    slider.setLookAndFeel (nullptr);
}

void HardwareKnob::resized()
{
    auto area = getLocalBounds();
    const int labelH = juce::jlimit (16, 24, area.getHeight() / 8);
    const int scaleH = 20;
    labelBounds = area.removeFromTop (labelH);
    scaleBounds = area.removeFromBottom (scaleH);

    const int knobSize = juce::jmin (area.getWidth() - 28, area.getHeight() - 2);
    knobBounds = juce::Rectangle<int> (knobSize, knobSize)
                     .withCentre ({ area.getCentreX(), area.getCentreY() });
    slider.setBounds (knobBounds);
}

void HardwareKnob::paint (juce::Graphics& g)
{
    const auto centre = knobBounds.toFloat().getCentre();
    const float knobR = (float) knobBounds.getWidth() * 0.5f;

    g.setColour (printWhite);
    g.setFont (printedFont (juce::jlimit (11.0f, 16.0f, knobR * 0.24f), true, 0.16f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    // Tick ring over the 270-degree travel; longer at the ends, accent
    // marker at the detent position.
    constexpr int numTicks = 11;
    const double range = slider.getMaximum() - slider.getMinimum();
    const float detentProp = range > 0.0
        ? (float) ((options.detentValue - slider.getMinimum()) / range) : 0.5f;
    for (int i = 0; i < numTicks; ++i)
    {
        const float proportion = (float) i / (float) (numTicks - 1);
        const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
        const bool isDetent = options.centreDetent
                              && std::abs (proportion - detentProp) < 0.01f;
        const bool isEnd = (i == 0 || i == numTicks - 1);
        const float inner = knobR + 4.0f;
        const float outer = inner + (isDetent ? 8.0f : (isEnd ? 7.0f : 4.5f));
        g.setColour (isDetent ? options.arcColour
                              : printWhite.withAlpha (isEnd ? 0.80f : 0.32f));
        g.drawLine ({ polar (centre, inner, angle), polar (centre, outer, angle) },
                    isDetent || isEnd ? 1.8f : 1.1f);
    }

    // MIN / MAX print at the bottom corners of the knob.
    const float scaleFontSize = juce::jlimit (9.5f, 12.5f, knobR * 0.20f);
    g.setFont (printedFont (scaleFontSize, true, 0.06f));
    g.setColour (printMuted);
    auto leftScale = scaleBounds.withX (knobBounds.getX() - 8)
                                .withWidth (knobBounds.getWidth() / 2);
    auto rightScale = scaleBounds.withX (knobBounds.getCentreX())
                                 .withWidth (knobBounds.getWidth() / 2 + 8);
    g.drawText (options.minLabel, leftScale, juce::Justification::centredLeft, false);
    g.drawText (options.maxLabel, rightScale, juce::Justification::centredRight, false);

    // Value readout pill, centred between the scale prints.
    if (options.formatValue != nullptr)
    {
        const auto text = options.formatValue (slider.getValue());
        g.setFont (printedFont (11.5f, true, 0.03f));
        const int pillW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 18;
        auto pill = juce::Rectangle<int> (pillW, 19)
                        .withCentre ({ scaleBounds.getCentreX(), scaleBounds.getCentreY() })
                        .toFloat();
        g.setColour (juce::Colour (0xff141419));
        g.fillRoundedRectangle (pill, 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (options.arcColour);
        g.drawText (text, pill.toNearestInt(), juce::Justification::centred, false);
    }
}

//==============================================================================
BacklitButton::BacklitButton (const juce::String& text, juce::Colour litColourIn,
                              Glyph glyphIn)
    : juce::Button (text), litColour (litColourIn), glyph (glyphIn)
{
    setButtonText (text);
    setName (text);
    setTitle (text);
}

void BacklitButton::setLit (bool shouldBeLit)
{
    if (lit != shouldBeLit)
    {
        lit = shouldBeLit;
        repaint();
    }
}

void BacklitButton::setGlowPulse (float pulse01)
{
    if (std::abs (glowPulse - pulse01) > 0.01f)
    {
        glowPulse = pulse01;
        repaint();
    }
}

void BacklitButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const bool isLit = lit || getToggleState();
    auto area = getLocalBounds().toFloat().reduced (1.5f);
    if (down)
        area.translate (0.0f, 1.0f);
    const float corner = juce::jmin (7.0f, area.getHeight() * 0.22f);

    // Subtle glow when lit (two flat layers, no halo stack).
    if (isLit)
    {
        g.setColour (litColour.withAlpha (0.07f * glowPulse));
        g.fillRoundedRectangle (area.expanded (5.0f), corner + 5.0f);
        g.setColour (litColour.withAlpha (0.10f * glowPulse));
        g.fillRoundedRectangle (area.expanded (2.5f), corner + 2.5f);
    }

    // Flat key: solid lit colour, solid dim grey when off, hairline
    // border. No bevel, gradient cap or moulded plastic.
    const auto fillColour = isLit ? (down ? litColour.darker (0.15f) : litColour)
                                  : juce::Colour (highlighted ? 0xff2c2c33 : 0xff24242a);
    g.setColour (fillColour);
    g.fillRoundedRectangle (area, corner);
    g.setColour (juce::Colours::white.withAlpha (isLit ? 0.28f
                                                         : (highlighted ? 0.16f : 0.09f)));
    g.drawRoundedRectangle (area.reduced (0.5f), corner, 1.0f);

    // Flat LED dot near the top edge.
    const auto ledCentre = juce::Point<float> (area.getCentreX(), area.getY() + 7.0f);
    g.setColour (isLit ? juce::Colours::white
                       : litColour.withAlpha (0.40f));
    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (ledCentre));

    // Legend.
    const auto legendColour = isLit ? juce::Colours::white
                                    : printWhite.withAlpha (highlighted ? 1.0f : 0.82f);
    if (glyph != Glyph::none)
    {
        const float cx = area.getCentreX();
        const float cy = area.getCentreY() + 4.0f;
        const float w = 6.0f, h = 9.0f;
        juce::Path triangle;
        if (glyph == Glyph::left)
        {
            triangle.startNewSubPath (cx + w * 0.5f, cy - h * 0.5f);
            triangle.lineTo (cx - w * 0.5f, cy);
            triangle.lineTo (cx + w * 0.5f, cy + h * 0.5f);
        }
        else
        {
            triangle.startNewSubPath (cx - w * 0.5f, cy - h * 0.5f);
            triangle.lineTo (cx + w * 0.5f, cy);
            triangle.lineTo (cx - w * 0.5f, cy + h * 0.5f);
        }
        triangle.closeSubPath();
        g.setColour (legendColour);
        g.fillPath (triangle);
    }
    else
    {
        g.setColour (legendColour);
        g.setFont (printedFont (fontSize, true, 0.05f));
        g.drawText (getButtonText(),
                    area.withTrimmedTop (9.0f).toNearestInt(),
                    juce::Justification::centred, false);
    }
}

} // namespace djdd_rmx_fx_editor

//==============================================================================
DjddRmxFxEditor::DjddRmxFxEditor (DjddRmxFxProcessor& processor)
    : DjddEditorBase (processor, "RMX FX", "Scene FX into Isolate FX"),
      rmxProcessor (processor),
      inputKnob (processor.apvts, "input", "INPUT LEVEL",
                 { "-24", "+24", silver, 2, true, 0.0, 0.4, decibels }),
      outputKnob (processor.apvts, "output", "OUTPUT LEVEL",
                  { "-inf", "+6", silver, 2, false, 0.0, 0.0, decibels }),
      sceneKnob (processor.apvts, "scene", "SCENE",
                 { "MIN", "MAX", pioneerBlue, 2, false, 0.0, 0.0, percent }),
      sub1Knob (processor.apvts, "sub1", "SUB PARAMETER 1",
                { "MIN", "MAX", pioneerBlue, 2, true, 50.0, 1.5, percent }),
      sub2Knob (processor.apvts, "sub2", "SUB PARAMETER 2",
                { "MIN", "MAX", pioneerBlue, 2, true, 50.0, 1.5, percent }),
      isoLowKnob (processor.apvts, "isoLow", "LOW",
                  { "MIN", "MAX", isolateRed, 1, true, 0.0, 2.0, signedPercent }),
      isoMidKnob (processor.apvts, "isoMid", "MID",
                  { "MIN", "MAX", isolateRed, 1, true, 0.0, 2.0, signedPercent }),
      isoHiKnob (processor.apvts, "isoHi", "HI",
                 { "MIN", "MAX", isolateRed, 1, true, 0.0, 2.0, signedPercent }),
      sceneNames (choiceNames (processor.apvts, "sceneFx")),
      beatNames (choiceNames (processor.apvts, "beat")),
      modeNames (choiceNames (processor.apvts, "isolateMode"))
{
    for (auto* knob : { &inputKnob, &outputKnob, &sceneKnob, &sub1Knob, &sub2Knob,
                        &isoLowKnob, &isoMidKnob, &isoHiKnob })
        addAndMakeVisible (knob);

    // SCENE FX selector buttons, blue backlit like the hardware ring.
    for (int i = 0; i < (int) sceneButtons.size(); ++i)
    {
        const auto label = i < sceneNames.size() ? sceneNames[i].toUpperCase()
                                                 : juce::String (i);
        sceneButtons[(size_t) i] = std::make_unique<BacklitButton> (label, pioneerBlue);
        sceneButtons[(size_t) i]->setFontSize (11.0f);
        sceneButtons[(size_t) i]->setTooltip (
            "SCENE FX " + label + (i < 5 ? " (BUILD UP)" : " (BREAK DOWN)"));
        sceneButtons[(size_t) i]->onClick = [this, i] { setChoiceIndex ("sceneFx", i); };
        addAndMakeVisible (*sceneButtons[(size_t) i]);
    }

    // BEAT fraction buttons with steppers.
    beatPrevButton = std::make_unique<BacklitButton> ("BEAT -", pioneerBlue,
                                                      BacklitButton::Glyph::left);
    beatNextButton = std::make_unique<BacklitButton> ("BEAT +", pioneerBlue,
                                                      BacklitButton::Glyph::right);
    beatPrevButton->setTooltip ("Previous beat fraction");
    beatNextButton->setTooltip ("Next beat fraction");
    beatPrevButton->onClick = [this] { setChoiceIndex ("beat", choiceIndex ("beat") - 1); };
    beatNextButton->onClick = [this] { setChoiceIndex ("beat", choiceIndex ("beat") + 1); };
    addAndMakeVisible (*beatPrevButton);
    addAndMakeVisible (*beatNextButton);

    for (int i = 0; i < (int) beatButtons.size(); ++i)
    {
        const auto label = i < beatNames.size() ? beatNames[i] : juce::String (i);
        beatButtons[(size_t) i] = std::make_unique<BacklitButton> (label, pioneerBlue);
        beatButtons[(size_t) i]->setFontSize (11.5f);
        beatButtons[(size_t) i]->setTooltip ("Beat fraction " + label);
        beatButtons[(size_t) i]->onClick = [this, i] { setChoiceIndex ("beat", i); };
        addAndMakeVisible (*beatButtons[(size_t) i]);
    }

    // ISOLATE FX mode selector buttons, red backlit. "None" is the
    // hardware's all-buttons-off state, given its own key here.
    for (int i = 0; i < (int) modeButtons.size(); ++i)
    {
        const auto label = i < modeNames.size() ? modeNames[i].toUpperCase()
                                                : juce::String (i);
        modeButtons[(size_t) i] = std::make_unique<BacklitButton> (label, isolateRed);
        modeButtons[(size_t) i]->setFontSize (9.5f);
        modeButtons[(size_t) i]->setTooltip ("ISOLATE FX " + label);
        modeButtons[(size_t) i]->onClick = [this, i] { setChoiceIndex ("isolateMode", i); };
        addAndMakeVisible (*modeButtons[(size_t) i]);
    }

    for (const char* id : { "sceneFx", "scene", "sub1", "sub2", "beat",
                            "isolateMode", "isoLow", "isoMid", "isoHi",
                            "input", "output" })
        rmxProcessor.apvts.addParameterListener (id, this);
    refreshFromParameters();

    // Wide Remix Station panel.
    setResizable (true, true);
    setResizeLimits (820, 435, 1280, 680);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (980.0 / 520.0);
    setSize (980, 520);

    pollTimer.onTick = [this] { onTimerTick(); };
    pollTimer.startTimerHz (4); // BPM display + automation safety poll
}

DjddRmxFxEditor::~DjddRmxFxEditor()
{
    pollTimer.stopTimer();
    cancelPendingUpdate();
    for (const char* id : { "sceneFx", "scene", "sub1", "sub2", "beat",
                            "isolateMode", "isoLow", "isoMid", "isoHi",
                            "input", "output" })
        rmxProcessor.apvts.removeParameterListener (id, this);
}

int DjddRmxFxEditor::choiceIndex (const juce::String& paramId) const
{
    if (auto* value = rmxProcessor.apvts.getRawParameterValue (paramId))
        return juce::roundToInt (value->load());
    return 0;
}

float DjddRmxFxEditor::floatValue (const juce::String& paramId) const
{
    if (auto* value = rmxProcessor.apvts.getRawParameterValue (paramId))
        return value->load();
    return 0.0f;
}

void DjddRmxFxEditor::setChoiceIndex (const juce::String& paramId, int index)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (
            rmxProcessor.apvts.getParameter (paramId)))
    {
        const int clamped = juce::jlimit (0, choice->choices.size() - 1, index);
        choice->beginChangeGesture();
        choice->setValueNotifyingHost (choice->convertTo0to1 ((float) clamped));
        choice->endChangeGesture();
    }
}

void DjddRmxFxEditor::parameterChanged (const juce::String&, float)
{
    // May arrive off the message thread (host automation).
    triggerAsyncUpdate();
}

void DjddRmxFxEditor::handleAsyncUpdate()
{
    refreshFromParameters();
}

void DjddRmxFxEditor::onTimerTick()
{
    cachedBpm = (float) rmxProcessor.hostBpm();
    refreshFromParameters();
}

void DjddRmxFxEditor::refreshFromParameters()
{
    const int sceneFx = choiceIndex ("sceneFx");
    for (int i = 0; i < (int) sceneButtons.size(); ++i)
        sceneButtons[(size_t) i]->setLit (i == sceneFx);

    const int beat = choiceIndex ("beat");
    for (int i = 0; i < (int) beatButtons.size(); ++i)
        beatButtons[(size_t) i]->setLit (i == beat);

    const int mode = choiceIndex ("isolateMode");
    for (int i = 0; i < (int) modeButtons.size(); ++i)
        modeButtons[(size_t) i]->setLit (i == mode);

    repaint(); // LCD + mode description follow the parameters
}

void DjddRmxFxEditor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    panelBounds = contentArea();
    auto inner = panelBounds.reduced (16, 12);

    // ---- Top strip: INPUT LEVEL | title + LCD | OUTPUT LEVEL ----
    auto topRow = inner.removeFromTop (84);
    inputKnob.setBounds (topRow.removeFromLeft (150));
    outputKnob.setBounds (topRow.removeFromRight (150));
    titleBounds = topRow.removeFromTop (24);
    lcdBounds = topRow.withSizeKeepingCentre (juce::jmin (400, topRow.getWidth()),
                                              topRow.getHeight() - 4);
    inner.removeFromTop (8);

    // ---- Main sections: SCENE FX left, ISOLATE FX right ----
    scenePanelBounds = inner.removeFromLeft (inner.getWidth() * 56 / 100);
    inner.removeFromLeft (10);
    isolatePanelBounds = inner;

    {
        auto scene = scenePanelBounds.reduced (12, 8);
        scene.removeFromTop (26); // SCENE FX header print
        buildUpLabelBounds = scene.removeFromTop (16);
        breakDownLabelBounds = buildUpLabelBounds; // split in paint by column x

        // Effect buttons in two columns around the big SCENE knob:
        // BUILD UP (0-4) left, BREAK DOWN (5-9) right.
        auto ringRow = scene.removeFromTop (scene.getHeight() * 62 / 100);
        const int columnW = 124;
        auto buildColumn = ringRow.removeFromLeft (columnW);
        auto breakColumn = ringRow.removeFromRight (columnW);
        buildUpLabelBounds.setWidth (columnW);
        breakDownLabelBounds = breakDownLabelBounds
                                   .withX (breakColumn.getX())
                                   .withWidth (columnW);
        sceneKnob.setBounds (ringRow);

        auto placeColumn = [] (juce::Rectangle<int> column,
                               std::array<std::unique_ptr<BacklitButton>, 10>& buttons,
                               int firstIndex)
        {
            const int gap = 5;
            const int buttonH = (column.getHeight() - gap * 4) / 5;
            for (int row = 0; row < 5; ++row)
            {
                buttons[(size_t) (firstIndex + row)]->setBounds (
                    column.removeFromTop (buttonH));
                column.removeFromTop (gap);
            }
        };
        placeColumn (buildColumn, sceneButtons, 0);
        placeColumn (breakColumn, sceneButtons, 5);

        scene.removeFromTop (6);
        // Bottom row: SUB PARAMETER knobs left, BEAT buttons right.
        auto bottomRow = scene;
        sub1Knob.setBounds (bottomRow.removeFromLeft (118));
        sub2Knob.setBounds (bottomRow.removeFromLeft (118));
        bottomRow.removeFromLeft (8);
        beatLabelBounds = bottomRow.removeFromTop (16);
        // 10 keys (prev + 8 fractions + next) in two rows of five.
        const int gap = 4;
        const int keyW = (bottomRow.getWidth() - gap * 4) / 5;
        const int keyH = (bottomRow.getHeight() - gap) / 2;
        std::array<BacklitButton*, 10> keys {};
        keys[0] = beatPrevButton.get();
        for (int i = 0; i < 8; ++i)
            keys[(size_t) (i + 1)] = beatButtons[(size_t) i].get();
        keys[9] = beatNextButton.get();
        for (int i = 0; i < 10; ++i)
        {
            const int col = i % 5, row = i / 5;
            keys[(size_t) i]->setBounds (bottomRow.getX() + col * (keyW + gap),
                                         bottomRow.getY() + row * (keyH + gap),
                                         keyW, keyH);
        }
    }

    {
        auto isolate = isolatePanelBounds.reduced (12, 8);
        isolate.removeFromTop (26); // ISOLATE FX header print

        // Mode selector row.
        auto modeRow = isolate.removeFromTop (44);
        {
            const int gap = 5;
            const int buttonW = (modeRow.getWidth() - gap * 4) / 5;
            for (auto& button : modeButtons)
            {
                button->setBounds (modeRow.removeFromLeft (buttonW));
                modeRow.removeFromLeft (gap);
            }
        }
        isolate.removeFromTop (8);

        // Three big isolator knobs.
        auto knobRow = isolate.removeFromTop (isolate.getHeight() * 68 / 100);
        const int knobW = knobRow.getWidth() / 3;
        isoLowKnob.setBounds (knobRow.removeFromLeft (knobW));
        isoMidKnob.setBounds (knobRow.removeFromLeft (knobW));
        isoHiKnob.setBounds (knobRow);

        isolate.removeFromTop (6);
        modeInfoBounds = isolate;
    }
}

void DjddRmxFxEditor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // header, footer, background
    paintFaceplate (g, panelBounds);

    // Flat section panels: subtle gradient, hairline border, accent
    // rule under the header (blue Scene, red Isolate).
    auto paintSectionPlate = [&g] (juce::Rectangle<int> bounds, juce::Colour accent)
    {
        auto plate = bounds.toFloat();
        juce::ColourGradient face (juce::Colour (0xff23232a), plate.getX(), plate.getY(),
                                   juce::Colour (0xff1b1b21), plate.getX(), plate.getBottom(),
                                   false);
        g.setGradientFill (face);
        g.fillRoundedRectangle (plate, 9.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (plate.reduced (0.5f), 9.0f, 1.0f);
        g.setColour (accent.withAlpha (0.90f));
        g.fillRect (plate.getX() + 14.0f, plate.getY() + 32.0f,
                    plate.getWidth() - 28.0f, 2.0f);
    };
    paintSectionPlate (scenePanelBounds, pioneerBlue);
    paintSectionPlate (isolatePanelBounds, isolateRed);

    // ---- Title print ----
    g.setColour (silver);
    g.setFont (printedFont (15.0f, true, 0.30f));
    g.drawText ("REMIX STATION", titleBounds, juce::Justification::centred, false);

    // ---- LCD: scene effect, beat fraction, BPM ----
    {
        auto lcd = lcdBounds.toFloat();
        // Flat display: solid dark screen, hairline border, crisp text.
        // No bezel gradient or glass reflection.
        g.setColour (juce::Colour (0xff121216));
        g.fillRoundedRectangle (lcd, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (lcd.reduced (0.5f), 8.0f, 1.0f);

        auto screen = lcd.reduced (5.0f);
        g.setColour (juce::Colour (0xff071018));
        g.fillRoundedRectangle (screen, 5.0f);
        g.setColour (pioneerBlue.withAlpha (0.35f));
        g.drawRoundedRectangle (screen.reduced (0.5f), 5.0f, 1.0f);

        const int sceneFx = juce::jlimit (0, sceneNames.size() - 1, choiceIndex ("sceneFx"));
        const int beat = juce::jlimit (0, beatNames.size() - 1, choiceIndex ("beat"));
        const float scene = floatValue ("scene");

        auto text = screen.toNearestInt().reduced (12, 4);
        auto topLine = text.removeFromTop (text.getHeight() / 2);
        g.setColour (pioneerBlue.brighter (0.4f));
        g.setFont (printedFont (16.0f, true, 0.08f));
        g.drawText (sceneNames.isEmpty() ? "-" : sceneNames[sceneFx].toUpperCase(),
                    topLine, juce::Justification::centredLeft, false);
        g.setColour (printWhite);
        g.drawText (juce::String (cachedBpm, 1) + " BPM", topLine,
                    juce::Justification::centredRight, false);

        g.setFont (printedFont (12.5f, true, 0.06f));
        g.setColour (printWhite.withAlpha (0.9f));
        const auto beatText = beatNames.isEmpty() ? "-" : beatNames[beat];
        g.drawText ("BEAT " + beatText, text, juce::Justification::centredLeft, false);
        g.setColour (scene > 0.05f ? pioneerBlue.brighter (0.4f) : printMuted);
        g.drawText (scene > 0.05f ? "SCENE " + percent (scene) : "SCENE OFF",
                    text, juce::Justification::centredRight, false);
    }

    // ---- Section headers ----
    g.setColour (printWhite);
    g.setFont (printedFont (16.0f, true, 0.22f));
    g.drawText ("SCENE FX",
                scenePanelBounds.withHeight (34).withTrimmedLeft (14),
                juce::Justification::centredLeft, false);
    g.drawText ("ISOLATE FX",
                isolatePanelBounds.withHeight (34).withTrimmedLeft (14),
                juce::Justification::centredLeft, false);
    g.setColour (printMuted);
    g.setFont (printedFont (10.0f, true, 0.16f));
    g.drawText ("BUILD UP / BREAK DOWN",
                scenePanelBounds.withHeight (34).withTrimmedRight (14),
                juce::Justification::centredRight, false);

    g.setFont (printedFont (10.5f, true, 0.20f));
    g.setColour (pioneerBlue.brighter (0.3f));
    g.drawText ("BUILD UP", buildUpLabelBounds, juce::Justification::centred, false);
    g.setColour (isolateRed.brighter (0.25f));
    g.drawText ("BREAK DOWN", breakDownLabelBounds, juce::Justification::centred, false);

    g.setColour (printWhite);
    g.setFont (printedFont (11.0f, true, 0.20f));
    g.drawText ("BEAT", beatLabelBounds, juce::Justification::centredLeft, false);

    // ---- Isolate mode description strip ----
    {
        static const char* descriptions[5] = {
            "ISOLATE FX OFF - LOW / MID / HI bypassed",
            "ISOLATOR - CCW kills the band, centre unity, CW +6 dB",
            "CUT/ADD - CCW cuts the band, CW adds a 1/8-beat echo",
            "TRANS/ROLL - CCW transform gate, CW rolls the band",
            "GATE/DRIVE - CCW noise gate, CW drive per band"
        };
        const int mode = juce::jlimit (0, 4, choiceIndex ("isolateMode"));
        auto strip = modeInfoBounds.toFloat();
        g.setColour (juce::Colour (0xff141419));
        g.fillRoundedRectangle (strip, 7.0f);
        g.setColour (isolateRed.withAlpha (mode == 0 ? 0.25f : 0.55f));
        g.drawRoundedRectangle (strip.reduced (0.5f), 7.0f, 1.0f);
        g.setColour (mode == 0 ? printMuted : printWhite);
        g.setFont (printedFont (11.5f, true, 0.05f));
        g.drawText (descriptions[mode], modeInfoBounds.reduced (10, 0),
                    juce::Justification::centred, false);
    }
}
