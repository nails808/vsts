#include "PluginEditor.h"

#include <cmath>

namespace
{
// Xone:92 palette in a clean flat digital style: silver strip,
// near-black print, colour-coded knob caps carry the colour.
const juce::Colour panelTop    { 0xffd8dade };
const juce::Colour panelBottom { 0xffc4c7cc };
const juce::Colour printDark   { 0xff1c1e22 };
const juce::Colour printMuted  { 0xff4c5058 };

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

// Mirrors gainForKnob() in PluginProcessor.cpp so the readout shows
// the dB the band is actually getting. Keep the two in sync.
float decibelsForKnob (float percent, bool kills)
{
    const float u = juce::jlimit (-1.0f, 1.0f, percent * 0.01f);
    if (u >= 0.0f)
        return 6.0f * u;
    if (kills)
    {
        const float t = 1.0f + u;
        return t <= 0.0f ? -1000.0f : 40.0f * std::log10 (t); // (1+u)^2 gain
    }
    return -30.0f * std::pow (-u, 1.35f);
}

juce::String infinityText()
{
    return juce::String::fromUTF8 ("-\xe2\x88\x9e"); // "-inf" symbol
}

// Flat value arc around a knob: faint full-travel track, coloured
// fill from the centre detent (all EQ bands are bipolar).
void drawValueArc (juce::Graphics& g, juce::Point<float> centre, float radius,
                   float startAngle, float endAngle, float proportion,
                   juce::Colour colour)
{
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                         startAngle, endAngle, true);
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    const float valueAngle = startAngle + proportion * (endAngle - startAngle);
    const float centreAngle = (startAngle + endAngle) * 0.5f;
    if (std::abs (valueAngle - centreAngle) > 0.01f)
    {
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                           juce::jmin (centreAngle, valueAngle),
                           juce::jmax (centreAngle, valueAngle), true);
        g.setColour (colour);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }
}

void paintSilverPanel (juce::Graphics& g, juce::Rectangle<float> panel)
{
    // Flat silver panel: subtle vertical gradient, hairline border,
    // one soft shadow. No brushed texture, sheen or screws.
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle (panel.translated (0.0f, 3.0f), 10.0f);

    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);
}
} // namespace

namespace djdd_xone_eq_editor
{

//==============================================================================
void XoneKnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y,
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

    // Value arc (from centre detent) just inside the tick ring.
    drawValueArc (g, centre, radius - 1.5f, rotaryStartAngle, rotaryEndAngle,
                  sliderPosProportional, capColour.darker (0.1f));

    // Flat knob: dark circle, hairline ring, flat colour cap.
    const float bodyR = radius - 7.0f;
    g.setColour (juce::Colours::black.withAlpha (0.16f));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f)
                       .withCentre (centre.translated (0.0f, 2.0f)));
    g.setColour (active ? juce::Colour (0xff2b2d33) : juce::Colour (0xff22242a));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::white.withAlpha (active ? 0.35f : 0.18f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);

    const float capR = bodyR * 0.62f;
    g.setColour (active ? capColour.brighter (0.18f) : capColour);
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    // White pointer line from cap centre to the rim.
    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path pointer;
    pointer.startNewSubPath (polar (centre, capR * 0.14f, angle));
    pointer.lineTo (polar (centre, bodyR - radius * 0.06f, angle));
    g.setColour (juce::Colour (0xfff5f2e8));
    g.strokePath (pointer, juce::PathStrokeType (juce::jmax (3.0f, radius * 0.075f),
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (juce::Rectangle<float> (radius * 0.09f, radius * 0.09f).withCentre (centre));
}

//==============================================================================
BandKnob::BandKnob (juce::AudioProcessorValueTreeState& apvts,
                    const juce::String& paramId,
                    const juce::String& bandName,
                    const juce::String& frequencyPrint,
                    const juce::String& cutPrint,
                    juce::Colour capColour,
                    bool kills)
    : name (bandName),
      frequency (frequencyPrint),
      cut (cutPrint),
      cap (capColour),
      bandKills (kills),
      lookAndFeel (capColour)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (300); // full travel in 300 px; Shift = fine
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

juce::String BandKnob::readoutText() const
{
    const float db = decibelsForKnob ((float) slider.getValue(), bandKills);
    if (db <= -100.0f)
        return infinityText() + " dB";
    if (std::abs (db) < 0.05f)
        return "0.0 dB";
    return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
}

void BandKnob::resized()
{
    auto area = getLocalBounds();
    labelBounds = area.removeFromTop (21);
    scaleBounds = area.removeFromBottom (21);

    const int knobSize = juce::jmin ((int) std::round ((float) area.getWidth() * 0.52f),
                                     area.getHeight() - 4);
    knobBounds = juce::Rectangle<int> (knobSize, knobSize)
                     .withCentre ({ area.getCentreX(), area.getCentreY() });
    slider.setBounds (knobBounds);
}

void BandKnob::paint (juce::Graphics& g)
{
    const auto centre = knobBounds.toFloat().getCentre();
    const float knobR = (float) knobBounds.getWidth() * 0.5f;

    // Band label centred above the knob, turning-point frequency
    // printed small at the right of the same line.
    g.setColour (printDark);
    g.setFont (printedFont (15.0f, true, 0.24f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);
    g.setColour (printMuted);
    g.setFont (printedFont (9.5f, true, 0.14f));
    g.drawText (frequency, labelBounds.reduced (18, 0),
                juce::Justification::centredRight, false);

    // Tick ring: 11 ticks over the 270-degree travel, longer at the
    // ends, the centre detent tick in the band's cap colour.
    constexpr int numTicks = 11;
    for (int i = 0; i < numTicks; ++i)
    {
        const float proportion = (float) i / (float) (numTicks - 1);
        const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
        const bool isCentre = (i == (numTicks - 1) / 2);
        const bool isEnd = (i == 0 || i == numTicks - 1);
        const float inner = knobR + 5.0f;
        const float outer = inner + (isCentre ? 11.0f : (isEnd ? 9.0f : 6.0f));
        g.setColour (isCentre ? cap.darker (0.15f)
                              : printDark.withAlpha (isEnd ? 0.9f : 0.5f));
        g.drawLine ({ polar (centre, inner, angle), polar (centre, outer, angle) },
                    isCentre || isEnd ? 2.2f : 1.4f);
    }

    // Scale print aligned to the knob's edges, like the silkscreen.
    g.setFont (printedFont (12.0f, true, 0.04f));
    g.setColour (printDark);
    auto leftScale = scaleBounds.withX (knobBounds.getX() - 8)
                                .withWidth (knobBounds.getWidth() / 2);
    auto rightScale = scaleBounds.withX (knobBounds.getCentreX())
                                 .withWidth (knobBounds.getWidth() / 2 + 8);
    g.drawText (cut, leftScale, juce::Justification::centredLeft, false);
    g.drawText ("+6", rightScale, juce::Justification::centredRight, false);

    // dB readout pill, dark on the silver, centred under the knob.
    const auto text = readoutText();
    g.setFont (printedFont (11.5f, true, 0.03f));
    const int pillW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 18;
    auto pill = juce::Rectangle<int> (pillW, 19)
                    .withCentre ({ scaleBounds.getCentreX(), scaleBounds.getCentreY() })
                    .toFloat();
    g.setColour (juce::Colour (0xff22242a).withAlpha (0.92f));
    g.fillRoundedRectangle (pill, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (juce::Colour (0xfff5f2e8));
    g.drawText (text, pill.toNearestInt(), juce::Justification::centred, false);
}

} // namespace djdd_xone_eq_editor

//==============================================================================
DjddXoneEqEditor::DjddXoneEqEditor (DjddXoneEqProcessor& processor)
    : DjddEditorBase (processor, "Xone EQ", "4-band channel EQ - +6 dB boost, LO/HI kill"),
      hiKnob    (processor.apvts, "hi",    "HI",     "2.5 kHz", juce::String::fromUTF8 ("-\xe2\x88\x9e"),
                 juce::Colour (0xff2e9fd8), true),
      hiMidKnob (processor.apvts, "hiMid", "HI MID", "2 kHz",   "-30",
                 juce::Colour (0xff3fae5a), false),
      loMidKnob (processor.apvts, "loMid", "LO MID", "350 Hz",  "-30",
                 juce::Colour (0xffe8a13a), false),
      loKnob    (processor.apvts, "lo",    "LO",     "250 Hz",  juce::String::fromUTF8 ("-\xe2\x88\x9e"),
                 juce::Colour (0xffd8402e), true)
{
    addAndMakeVisible (hiKnob);
    addAndMakeVisible (hiMidKnob);
    addAndMakeVisible (loMidKnob);
    addAndMakeVisible (loKnob);

    // Tall narrow channel strip, resizable proportionally. This
    // overrides the shared shell's wide-window limits.
    setResizable (true, true);
    setResizeLimits (250, 560, 450, 1020);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (300.0 / 680.0);
    setSize (300, 680);
}

void DjddXoneEqEditor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // header, footer, background

    const auto panel = contentArea().toFloat();
    paintSilverPanel (g, panel);

    // Section caption, top-centre of the strip.
    if (! captionBounds.isEmpty())
    {
        g.setColour (printDark);
        g.setFont (printedFont (11.0f, true, 0.42f));
        g.drawText ("MUSIC EQ", captionBounds, juce::Justification::centred, false);
        const float y = (float) captionBounds.getBottom() + 2.0f;
        g.setColour (printDark.withAlpha (0.55f));
        g.fillRect (panel.getX() + 26.0f, y, panel.getWidth() - 52.0f, 1.4f);
    }

    // Hairline separators between the bands.
    auto area = contentArea();
    area.removeFromTop (captionBounds.getHeight());
    const float cellH = (float) area.getHeight() / 4.0f;
    for (int i = 1; i < 4; ++i)
    {
        const float y = (float) area.getY() + cellH * (float) i;
        g.setColour (juce::Colours::black.withAlpha (0.14f));
        g.fillRect (panel.getX() + 22.0f, y, panel.getWidth() - 44.0f, 1.0f);
    }
}

void DjddXoneEqEditor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    auto panel = contentArea();
    captionBounds = panel.removeFromTop (26);

    const int cellH = panel.getHeight() / 4;
    hiKnob.setBounds    (panel.withHeight (cellH));
    hiMidKnob.setBounds (panel.withY (panel.getY() + cellH).withHeight (cellH));
    loMidKnob.setBounds (panel.withY (panel.getY() + cellH * 2).withHeight (cellH));
    loKnob.setBounds    (panel.withY (panel.getY() + cellH * 3)
                              .withHeight (panel.getHeight() - cellH * 3));
}
