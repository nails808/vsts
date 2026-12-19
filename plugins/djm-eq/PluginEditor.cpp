#include "PluginEditor.h"

#include <cmath>

namespace
{
// Printed-panel palette, matched to the reference image: near-black
// panel, white/cream print, silver knob ring, white pointer. The only
// colour is a whisper of DJDD amber on the centre detent tick and the
// EQ/ISO lever, tying the strip to the header branding.
const juce::Colour panelTop    { 0xff1b1b1d };
const juce::Colour panelBottom { 0xff0b0b0c };
const juce::Colour printWhite  { 0xfff2efe6 };
const juce::Colour printMuted  { 0xff8f8c84 };
const juce::Colour amber       { 0xfff5a84a };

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

// Mirrors gainForKnob() in PluginProcessor.cpp so the readout shows the
// dB the band is actually getting. Keep the two in sync.
float decibelsForKnob (float percent, bool iso)
{
    const float u = juce::jlimit (-1.0f, 1.0f, percent * 0.01f);
    if (u >= 0.0f)
        return 6.0f * u;
    if (iso)
    {
        const float t = 1.0f + u;
        return t <= 0.0f ? -1000.0f : 40.0f * std::log10 (t); // (1+u)^2 gain
    }
    return -26.0f * std::pow (-u, 1.35f);
}

juce::String infinityText()
{
    return juce::String::fromUTF8 ("-\xe2\x88\x9e"); // "-inf" symbol
}

} // namespace

namespace djdd_djm_eq_editor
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

    // One soft shadow under the knob.
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillEllipse (juce::Rectangle<float> ((radius + 2.0f) * 2.0f, (radius + 2.0f) * 2.0f)
                       .withCentre (centre.translated (0.0f, 2.0f)));

    // Flat silver outer ring, as printed on the hardware knob.
    g.setColour (active ? juce::Colour (0xffe8e8ec) : juce::Colour (0xffcfcfd4));
    g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));

    // Flat black body inside the ring, gentle vertical gradient only.
    const float bodyR = radius - juce::jmax (2.5f, radius * 0.055f);
    juce::ColourGradient body (juce::Colour (0xff2e2e32), centre.x, centre.y - bodyR,
                               juce::Colour (0xff1a1a1c), centre.x, centre.y + bodyR, false);
    g.setGradientFill (body);
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));

    // Flat inner cap, a shade lighter, with a thin ring.
    const float capR = bodyR * 0.68f;
    g.setColour (juce::Colour (0xff26262a));
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    // Thick white pointer line, centre to rim, like the reference.
    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path pointer;
    pointer.startNewSubPath (polar (centre, capR * 0.16f, angle));
    pointer.lineTo (polar (centre, bodyR - radius * 0.10f, angle));
    g.setColour (printWhite);
    g.strokePath (pointer,
                  juce::PathStrokeType (juce::jmax (3.0f, radius * 0.075f),
                                        juce::PathStrokeType::curved,
                                        juce::PathStrokeType::rounded));

    // Flat centre dot.
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (juce::Rectangle<float> (radius * 0.09f, radius * 0.09f).withCentre (centre));
}

//==============================================================================
BandKnob::BandKnob (juce::AudioProcessorValueTreeState& apvts,
                    const juce::String& paramId,
                    const juce::String& bandName)
    : name (bandName)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (280); // full travel in 280 px; Shift = fine
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setDoubleClickReturnValue (true, 0.0); // centre flat
    slider.setName (bandName);
    slider.setTitle (bandName);
    slider.setTooltip (bandName + " - drag vertically, Shift for fine, double-click for flat");
    slider.setLookAndFeel (&lookAndFeel);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);

    if (auto* parameter = apvts.getParameter (paramId))
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
}

BandKnob::~BandKnob()
{
    slider.setLookAndFeel (nullptr);
}

void BandKnob::setIso (bool shouldBeIso)
{
    if (iso != shouldBeIso)
    {
        iso = shouldBeIso;
        repaint();
    }
}

juce::String BandKnob::readoutText() const
{
    const float db = decibelsForKnob ((float) slider.getValue(), iso);
    if (db <= -100.0f)
        return infinityText() + " dB";
    if (std::abs (db) < 0.05f)
        return "0.0 dB";
    return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
}

void BandKnob::resized()
{
    auto area = getLocalBounds();
    const int labelH = juce::jlimit (20, 30, area.getHeight() / 7);
    const int scaleH = 22;
    labelBounds = area.removeFromTop (labelH);
    scaleBounds = area.removeFromBottom (scaleH);

    const int knobSize = juce::jmin (juce::jmin ((int) std::round ((float) area.getWidth() * 0.54f),
                                                 area.getHeight() - 4),
                                     area.getWidth() - 44);
    knobBounds = juce::Rectangle<int> (knobSize, knobSize)
                     .withCentre ({ area.getCentreX(), area.getY() + area.getHeight() / 2 });
    slider.setBounds (knobBounds);
}

void BandKnob::paint (juce::Graphics& g)
{
    const auto centre = knobBounds.toFloat().getCentre();
    const float knobR = (float) knobBounds.getWidth() * 0.5f;

    // Band label, printed above the knob.
    g.setColour (printWhite);
    g.setFont (printedFont (juce::jlimit (14.0f, 18.0f, knobR * 0.30f), true, 0.22f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    // Tick ring: 11 ticks over the 270-degree travel, longer at the
    // ends, amber centre detent marker at flat.
    constexpr int numTicks = 11;
    for (int i = 0; i < numTicks; ++i)
    {
        const float proportion = (float) i / (float) (numTicks - 1);
        const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
        const bool isCentre = (i == (numTicks - 1) / 2);
        const bool isEnd = (i == 0 || i == numTicks - 1);
        const float inner = knobR + 5.0f;
        const float outer = inner + (isCentre ? 11.0f : (isEnd ? 9.0f : 6.0f));
        g.setColour (isCentre ? amber : printWhite.withAlpha (isEnd ? 0.95f : 0.55f));
        g.drawLine ({ polar (centre, inner, angle), polar (centre, outer, angle) },
                    isCentre || isEnd ? 2.2f : 1.4f);
    }

    // Scale print: cut depth bottom-left, boost bottom-right, aligned
    // to the knob's edges like the hardware silkscreen.
    const float scaleFontSize = juce::jlimit (11.0f, 14.0f, knobR * 0.24f);
    g.setFont (printedFont (scaleFontSize, true, 0.04f));
    g.setColour (printWhite);
    auto leftScale = scaleBounds.withX (knobBounds.getX() - 6)
                                .withWidth (knobBounds.getWidth() / 2);
    auto rightScale = scaleBounds.withX (knobBounds.getCentreX())
                                 .withWidth (knobBounds.getWidth() / 2 + 6);
    g.drawText (iso ? infinityText() : "-26", leftScale,
                juce::Justification::centredLeft, false);
    g.drawText ("+6", rightScale, juce::Justification::centredRight, false);

    // dB readout pill, centred between the scale prints.
    const auto text = readoutText();
    g.setFont (printedFont (11.5f, true, 0.03f));
    const int pillW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 18;
    auto pill = juce::Rectangle<int> (pillW, 19)
                    .withCentre ({ scaleBounds.getCentreX(), scaleBounds.getCentreY() })
                    .toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (pill, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (printWhite);
    g.drawText (text, pill.toNearestInt(), juce::Justification::centred, false);
}

//==============================================================================
CurveSwitch::CurveSwitch (juce::AudioProcessorValueTreeState& apvts)
{
    setClickingTogglesState (true);
    setName ("EQ CURVE");
    setTitle ("EQ CURVE");
    setTooltip ("EQ CURVE - EQ: -26 dB cut. ISO: full kill. Boost is +6 dB either way.");

    if (auto* parameter = apvts.getParameter ("curve"))
    {
        attachment = std::make_unique<juce::ButtonParameterAttachment> (*parameter, *this);
        attachment->sendInitialUpdate();
    }
}

void CurveSwitch::paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown)
{
    const bool iso = getToggleState();
    auto area = getLocalBounds().toFloat();

    // EQ above, ISO below, right-aligned against the lever track --
    // the stacked print in the top-left of the reference.
    auto labelArea = area.removeFromLeft (32.0f);
    g.setFont (printedFont (12.5f, true, 0.10f));
    g.setColour (iso ? printMuted : printWhite);
    g.drawText ("EQ", labelArea.removeFromTop (labelArea.getHeight() * 0.5f).toNearestInt(),
                juce::Justification::centredRight, false);
    g.setColour (iso ? printWhite : printMuted);
    g.drawText ("ISO", labelArea.toNearestInt(), juce::Justification::centredRight, false);

    // Flat vertical slot.
    auto slot = juce::Rectangle<float> (15.0f, area.getHeight() - 6.0f)
                    .withCentre ({ area.getX() + 13.0f, area.getCentreY() });
    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.fillRoundedRectangle (slot, 7.0f);
    g.setColour (juce::Colours::white.withAlpha (shouldDrawButtonAsHighlighted ? 0.30f : 0.16f));
    g.drawRoundedRectangle (slot.reduced (0.5f), 7.0f, 1.0f);

    // Lever: up for EQ, down for ISO, like a hardware toggle bat.
    const float leverH = 17.0f;
    const float leverY = iso ? slot.getBottom() - leverH - 2.0f
                             : slot.getY() + 2.0f;
    auto lever = juce::Rectangle<float> (23.0f, leverH)
                     .withCentre ({ slot.getCentreX(), leverY + leverH * 0.5f });
    if (shouldDrawButtonAsDown)
        lever.translate (0.0f, iso ? -1.0f : 1.0f);

    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.fillRoundedRectangle (lever.translated (0.0f, 1.5f), 4.0f);
    g.setColour (juce::Colour (0xffc9c9cf));
    g.fillRoundedRectangle (lever, 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawRoundedRectangle (lever.reduced (0.5f), 4.0f, 1.0f);

    // Amber index line across the lever.
    g.setColour (amber);
    g.fillRect (juce::Rectangle<float> (lever.getWidth() - 8.0f, 2.2f)
                    .withCentre (lever.getCentre()));
}

} // namespace djdd_djm_eq_editor

//==============================================================================
DjddDjmEqEditor::DjddDjmEqEditor (DjddDjmEqProcessor& processor)
    : DjddEditorBase (processor, "DJM EQ", "3-band EQ / isolator"),
      eqProcessor (processor),
      curveValue (processor.apvts.getRawParameterValue ("curve")),
      hiKnob (processor.apvts, "hi", "HI"),
      midKnob (processor.apvts, "mid", "MID"),
      lowKnob (processor.apvts, "low", "LOW"),
      curveSwitch (processor.apvts)
{
    addAndMakeVisible (hiKnob);
    addAndMakeVisible (midKnob);
    addAndMakeVisible (lowKnob);
    addAndMakeVisible (curveSwitch);

    eqProcessor.apvts.addParameterListener ("curve", this);
    refreshCurveMode();

    // Tall narrow channel strip, resizable proportionally. This
    // overrides the shared shell's wide-window limits.
    setResizable (true, true);
    setResizeLimits (260, 520, 460, 980);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (300.0 / 640.0);
    setSize (300, 640);
}

DjddDjmEqEditor::~DjddDjmEqEditor()
{
    eqProcessor.apvts.removeParameterListener ("curve", this);
    cancelPendingUpdate();
}

void DjddDjmEqEditor::parameterChanged (const juce::String& parameterID, float)
{
    // May arrive off the message thread (host automation); the
    // AsyncUpdater hops back before touching components.
    if (parameterID == "curve")
        triggerAsyncUpdate();
}

void DjddDjmEqEditor::handleAsyncUpdate()
{
    refreshCurveMode();
}

void DjddDjmEqEditor::refreshCurveMode()
{
    const bool iso = curveValue != nullptr && curveValue->load() > 0.5f;
    hiKnob.setIso (iso);
    midKnob.setIso (iso);
    lowKnob.setIso (iso);
    curveSwitch.repaint();
}

void DjddDjmEqEditor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // header, footer, background

    // The channel-strip panel fills the content area.
    const auto panel = contentArea().toFloat();
    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);

    // One thin flat border around the strip.
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    // Printed separators between the three bands.
    const float cellH = panel.getHeight() / 3.0f;
    for (int i = 1; i < 3; ++i)
    {
        const float y = panel.getY() + cellH * (float) i;
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRect (panel.getX() + 20.0f, y, panel.getWidth() - 40.0f, 1.0f);
    }
}

void DjddDjmEqEditor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    auto panel = contentArea();
    const int cellH = panel.getHeight() / 3;
    hiKnob.setBounds (panel.withHeight (cellH));
    midKnob.setBounds (panel.withY (panel.getY() + cellH).withHeight (cellH));
    lowKnob.setBounds (panel.withY (panel.getY() + cellH * 2)
                            .withHeight (panel.getHeight() - cellH * 2));

    // EQ/ISO lever top-left of the strip, beside the HI label.
    curveSwitch.setBounds (panel.getX() + 22, panel.getY() + 6, 62, 46);
    curveSwitch.toFront (false);
}
