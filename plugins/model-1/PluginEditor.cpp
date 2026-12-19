#include "PluginEditor.h"

#include <cmath>

namespace
{
// MODEL 1, clean flat digital style: black panel, white print,
// nothing else. The only colour is the DRIVE value arc in red and
// a whisper of DJDD amber on the CUT/BOOST centre detent / arc.
const juce::Colour panelTop    { 0xff17181b };
const juce::Colour panelBottom { 0xff101114 };
const juce::Colour printWhite  { 0xfff4f2ec };
const juce::Colour printMuted  { 0xff8b8d90 };
const juce::Colour driveRed    { 0xffff3524 };
const juce::Colour amber       { 0xfff5a84a };

constexpr float rotaryStart = juce::MathConstants<float>::pi * 1.25f;
constexpr float rotaryEnd   = juce::MathConstants<float>::pi * 2.75f;

juce::Point<float> polar (juce::Point<float> centre, float radius, float angle)
{
    return { centre.x + radius * std::sin (angle),
             centre.y - radius * std::cos (angle) };
}

juce::Font printedFont (float size, bool bold, float kerning = 0.0f)
{
    auto font = juce::Font (juce::FontOptions (size).withStyle (bold ? "Bold" : "Regular"));
    font.setExtraKerningFactor (kerning);
    return font;
}

// Readout mappings, mirroring PluginProcessor.cpp. Keep in sync.
juce::String formatHz (float hz)
{
    if (hz >= 10000.0f)
        return juce::String (hz / 1000.0f, 1) + " kHz";
    if (hz >= 1000.0f)
        return juce::String (hz / 1000.0f, 2) + " kHz";
    return juce::String ((int) std::round (hz)) + " Hz";
}

// Flat value arc around a knob: faint full-travel track, coloured
// fill from the minimum, or from the centre detent when bipolar.
void drawValueArc (juce::Graphics& g, juce::Point<float> centre, float radius,
                   float startAngle, float endAngle, float proportion,
                   juce::Colour colour, bool bipolar)
{
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                         startAngle, endAngle, true);
    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    const float valueAngle = startAngle + proportion * (endAngle - startAngle);
    const float fromAngle = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (valueAngle - fromAngle) > 0.01f)
    {
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                           juce::jmin (fromAngle, valueAngle),
                           juce::jmax (fromAngle, valueAngle), true);
        g.setColour (colour);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }
}
} // namespace

namespace djdd_model1_editor
{

//==============================================================================
void Model1KnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y,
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

    // Value arc: DRIVE red (brightening with drive, like the
    // hardware's illuminated shaft), CUT/BOOST amber from centre,
    // the rest plain white.
    const auto arcColour = isDrive ? driveRed.withAlpha (0.45f + 0.55f * sliderPosProportional)
                                   : (isBipolar ? amber : printWhite.withAlpha (0.85f));
    drawValueArc (g, centre, radius - 1.5f, rotaryStartAngle, rotaryEndAngle,
                  sliderPosProportional, arcColour, isBipolar);

    // Flat knob: near-black circle, hairline ring, flat inner cap.
    const float bodyR = radius - 7.0f;
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f)
                       .withCentre (centre.translated (0.0f, 2.0f)));
    g.setColour (active ? juce::Colour (0xff26272c) : juce::Colour (0xff1e1f23));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (active ? 0.30f : 0.16f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);

    const float capR = bodyR * 0.72f;
    g.setColour (juce::Colour (0xff17181b));
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    // Thin white pointer line, centre to rim.
    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path pointer;
    pointer.startNewSubPath (polar (centre, capR * 0.18f, angle));
    pointer.lineTo (polar (centre, bodyR - radius * 0.05f, angle));
    g.setColour (printWhite);
    g.strokePath (pointer, juce::PathStrokeType (juce::jmax (2.4f, radius * 0.055f),
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (juce::Rectangle<float> (radius * 0.08f, radius * 0.08f).withCentre (centre));
}

//==============================================================================
StripKnob::StripKnob (juce::AudioProcessorValueTreeState& apvts,
                      const juce::String& paramId,
                      const juce::String& label,
                      const juce::String& leftPrint,
                      const juce::String& rightPrint,
                      Kind kindIn)
    : name (label),
      leftText (leftPrint),
      rightText (rightPrint),
      kind (kindIn),
      lookAndFeel (kindIn == Kind::drive, kindIn == Kind::cutBoost)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (300);
    slider.setVelocityModeParameters (0.6, 1, 0.0, false);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setName (label);
    slider.setTitle (label);
    slider.setTooltip (label + " - drag vertically, Shift for fine, double-click to reset");
    slider.setLookAndFeel (&lookAndFeel);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);

    if (auto* parameter = apvts.getParameter (paramId))
    {
        const auto defaultValue = parameter->convertFrom0to1 (parameter->getDefaultValue());
        slider.setDoubleClickReturnValue (true, defaultValue);
        attachment = std::make_unique<juce::SliderParameterAttachment> (*parameter, slider);
    }
}

StripKnob::~StripKnob()
{
    slider.setLookAndFeel (nullptr);
}

juce::String StripKnob::readoutText() const
{
    const float value = (float) slider.getValue();
    switch (kind)
    {
        case Kind::drive:
        {
            // Processor: driveGain 1..9, readout as gain dB.
            const float d = juce::jlimit (0.0f, 1.0f, value * 0.01f);
            const float db = juce::Decibels::gainToDecibels (1.0f + 8.0f * std::pow (d, 1.5f));
            return "+" + juce::String (db, 1) + " dB";
        }
        case Kind::lowPassContour:
            return value >= 99.5f ? juce::String ("FLAT")
                                  : formatHz (200.0f * std::pow (100.0f, value * 0.01f));
        case Kind::sculptFreq:
            return formatHz (60.0f * std::pow (7700.0f / 60.0f, value * 0.01f));
        case Kind::cutBoost:
        {
            const float db = value >= 0.0f ? value * 0.08f : value * 0.2f;
            if (std::abs (db) < 0.05f)
                return "0.0 dB";
            return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
        }
        case Kind::highPassContour:
            return value <= 0.5f ? juce::String ("FLAT")
                                 : formatHz (15.0f * std::pow (100.0f, value * 0.01f));
    }
    return {};
}

void StripKnob::resized()
{
    auto area = getLocalBounds();
    labelBounds = area.removeFromTop (20);
    scaleBounds = area.removeFromBottom (20);

    const int knobSize = juce::jmin ((int) std::round ((float) area.getWidth() * 0.50f),
                                     area.getHeight() - 4);
    knobBounds = juce::Rectangle<int> (knobSize, knobSize)
                     .withCentre ({ area.getCentreX(), area.getCentreY() });
    slider.setBounds (knobBounds);
}

void StripKnob::paint (juce::Graphics& g)
{
    const auto centre = knobBounds.toFloat().getCentre();
    const float knobR = (float) knobBounds.getWidth() * 0.5f;
    const bool centreDetent = (kind == Kind::cutBoost);

    g.setColour (printWhite);
    g.setFont (printedFont (14.0f, true, 0.28f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    // Fine tick ring; the CUT/BOOST centre detent tick is amber,
    // the flat ends of the contour controls get a longer tick.
    constexpr int numTicks = 11;
    for (int i = 0; i < numTicks; ++i)
    {
        const float proportion = (float) i / (float) (numTicks - 1);
        const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
        const bool isCentre = (i == (numTicks - 1) / 2);
        const bool isEnd = (i == 0 || i == numTicks - 1);
        const bool isFlatEnd = (kind == Kind::lowPassContour && i == numTicks - 1)
                            || (kind == Kind::highPassContour && i == 0)
                            || (kind == Kind::drive && i == 0);
        const float inner = knobR + 5.0f;
        const float outer = inner + ((centreDetent && isCentre) || isFlatEnd ? 11.0f
                                                                             : (isEnd ? 9.0f : 5.5f));
        g.setColour (centreDetent && isCentre ? amber
                                              : printWhite.withAlpha (isEnd || isFlatEnd ? 0.9f : 0.42f));
        g.drawLine ({ polar (centre, inner, angle), polar (centre, outer, angle) },
                    (centreDetent && isCentre) || isEnd ? 2.0f : 1.2f);
    }

    // Contour direction arrows: LPF cuts as it turns anticlockwise,
    // HPF cuts clockwise -- printed chevrons at the cutting end.
    if (kind == Kind::lowPassContour || kind == Kind::highPassContour)
    {
        const bool lowPass = (kind == Kind::lowPassContour);
        const float angle = lowPass ? rotaryStart : rotaryEnd;
        const auto tip = polar (centre, knobR + 22.0f, angle);
        const auto back1 = polar (centre, knobR + 15.0f, angle + (lowPass ? 0.16f : -0.16f));
        const auto back2 = polar (centre, knobR + 15.0f, angle + (lowPass ? -0.16f : 0.16f));
        juce::Path chevron;
        chevron.startNewSubPath (back1);
        chevron.lineTo (tip);
        chevron.lineTo (back2);
        g.setColour (printWhite.withAlpha (0.75f));
        g.strokePath (chevron, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
    }

    g.setFont (printedFont (11.0f, true, 0.05f));
    g.setColour (printWhite);
    auto leftScale = scaleBounds.withX (knobBounds.getX() - 10)
                                .withWidth (knobBounds.getWidth() / 2);
    auto rightScale = scaleBounds.withX (knobBounds.getCentreX())
                                 .withWidth (knobBounds.getWidth() / 2 + 10);
    g.drawText (leftText, leftScale, juce::Justification::centredLeft, false);
    g.drawText (rightText, rightScale, juce::Justification::centredRight, false);

    const auto text = readoutText();
    g.setFont (printedFont (11.5f, true, 0.03f));
    const int pillW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 18;
    auto pill = juce::Rectangle<int> (pillW, 19)
                    .withCentre ({ scaleBounds.getCentreX(), scaleBounds.getCentreY() })
                    .toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (pill, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (kind == Kind::drive && slider.getValue() > 1.0 ? driveRed.brighter (0.25f)
                                                                : printWhite);
    g.drawText (text, pill.toNearestInt(), juce::Justification::centred, false);
}

} // namespace djdd_model1_editor

//==============================================================================
DjddModel1Editor::DjddModel1Editor (DjddModel1Processor& processor)
    : DjddEditorBase (processor, "MODEL 1", "Drive - Sculpt EQ - contour filters"),
      driveKnob (processor.apvts, "drive", "DRIVE",     "0",    "MAX",
                 djdd_model1_editor::StripKnob::Kind::drive),
      lpfKnob   (processor.apvts, "lpf",   "LPF",       "200",  "FLAT",
                 djdd_model1_editor::StripKnob::Kind::lowPassContour),
      freqKnob  (processor.apvts, "freq",  "FREQ",      "60",   "7.7k",
                 djdd_model1_editor::StripKnob::Kind::sculptFreq),
      gainKnob  (processor.apvts, "gain",  "CUT/BOOST", "-20",  "+8",
                 djdd_model1_editor::StripKnob::Kind::cutBoost),
      hpfKnob   (processor.apvts, "hpf",   "HPF",       "FLAT", "1.5k",
                 djdd_model1_editor::StripKnob::Kind::highPassContour)
{
    addAndMakeVisible (driveKnob);
    addAndMakeVisible (lpfKnob);
    addAndMakeVisible (freqKnob);
    addAndMakeVisible (gainKnob);
    addAndMakeVisible (hpfKnob);

    setResizable (true, true);
    setResizeLimits (265, 600, 480, 1080);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (320.0 / 720.0);
    setSize (320, 720);
}

void DjddModel1Editor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // header, footer, background

    const auto panel = contentArea().toFloat();

    // Flat black panel: subtle vertical gradient, hairline border,
    // one soft shadow. No matte speckle, sheen or screws.
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (panel.translated (0.0f, 3.0f), 10.0f);
    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    // Section captions with hairline rules, hardware grouping:
    // CONTOUR over the LPF, SCULPT over FREQ / CUT-BOOST.
    auto drawCaption = [&g, &panel] (juce::Rectangle<int> bounds, const juce::String& text)
    {
        if (bounds.isEmpty())
            return;
        g.setColour (printMuted);
        g.setFont (printedFont (10.0f, true, 0.46f));
        g.drawText (text, bounds, juce::Justification::centred, false);
        const float y = (float) bounds.getCentreY();
        const float textHalf = 52.0f;
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.fillRect (panel.getX() + 24.0f, y,
                    panel.getCentreX() - textHalf - panel.getX() - 24.0f, 1.0f);
        g.fillRect (panel.getCentreX() + textHalf, y,
                    panel.getRight() - 24.0f - panel.getCentreX() - textHalf, 1.0f);
    };
    drawCaption (contourCaptionBounds, "CONTOUR");
    drawCaption (sculptCaptionBounds, "SCULPT");

}

void DjddModel1Editor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    auto panel = contentArea();
    // DRIVE, then CONTOUR caption + LPF, SCULPT caption + FREQ +
    // CUT/BOOST, then the HPF contour closing the section.
    const int captionH = 20;
    const int cellH = (panel.getHeight() - captionH * 2) / 5;

    driveKnob.setBounds (panel.withHeight (cellH));
    contourCaptionBounds = panel.withY (panel.getY() + cellH).withHeight (captionH);
    lpfKnob.setBounds (panel.withY (panel.getY() + cellH + captionH).withHeight (cellH));
    sculptCaptionBounds = panel.withY (panel.getY() + cellH * 2 + captionH).withHeight (captionH);
    freqKnob.setBounds (panel.withY (panel.getY() + cellH * 2 + captionH * 2).withHeight (cellH));
    gainKnob.setBounds (panel.withY (panel.getY() + cellH * 3 + captionH * 2).withHeight (cellH));
    hpfKnob.setBounds (panel.withY (panel.getY() + cellH * 4 + captionH * 2)
                            .withHeight (panel.getHeight() - cellH * 4 - captionH * 2));
}
