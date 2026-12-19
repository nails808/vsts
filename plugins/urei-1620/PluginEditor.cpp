#include "PluginEditor.h"

#include <cmath>

namespace
{
// Urei 1620 + Bozak isolator, clean flat digital style: black
// panel, cream print with gold accents, flat silver knobs, flat
// dark side bars with a gold edge where the wood cheeks were.
const juce::Colour panelTop    { 0xff1e1c1a };
const juce::Colour panelBottom { 0xff161514 };
const juce::Colour printCream  { 0xfff0e6d2 };
const juce::Colour gold        { 0xffc9a45c };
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

juce::String infinityText()
{
    return juce::String::fromUTF8 ("-\xe2\x88\x9e");
}

// Readout mappings, mirroring PluginProcessor.cpp. Keep in sync.
float levelDecibels (float percent)
{
    const float x = juce::jlimit (0.0f, 1.0f, percent * 0.01f);
    const float gain = 2.0f * x * x;
    return gain <= 0.0f ? -1000.0f : juce::Decibels::gainToDecibels (gain);
}

float bandDecibels (float percent)
{
    const float p = juce::jlimit (0.0f, 100.0f, percent);
    if (p < 50.0f)
    {
        const float t = p / 50.0f;
        return t <= 0.0f ? -1000.0f : 40.0f * std::log10 (t); // square-law kill
    }
    return juce::Decibels::gainToDecibels (1.0f + (p - 50.0f) / 50.0f);
}

// Flat value arc around a knob: faint full-travel track, gold
// fill from the minimum (LEVEL) or centre detent (isolator bands).
void drawValueArc (juce::Graphics& g, juce::Point<float> centre, float radius,
                   float startAngle, float endAngle, float proportion,
                   bool bipolar)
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
        g.setColour (gold);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }
}

void paintSideBar (juce::Graphics& g, juce::Rectangle<float> bar, bool leftSide)
{
    // Flat dark side bar with a hairline gold inner edge, in place
    // of the wooden end cheek (same width, layout unchanged).
    g.setColour (juce::Colour (0xff211d18));
    g.fillRect (bar);
    g.setColour (gold.withAlpha (0.55f));
    g.fillRect (leftSide ? bar.getRight() - 1.0f : bar.getX(),
                bar.getY(), 1.0f, bar.getHeight());
}
} // namespace

namespace djdd_urei1620_editor
{

//==============================================================================
void RotaryKnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y,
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

    drawValueArc (g, centre, radius - 1.5f, rotaryStartAngle, rotaryEndAngle,
                  sliderPosProportional, isBipolar);

    // Flat silver knob: solid circle, hairline ring, flat inner
    // cap. No flutes, turned tiers, grooves or dome highlight.
    const float bodyR = radius - 7.0f;
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f)
                       .withCentre (centre.translated (0.0f, 2.0f)));
    g.setColour (active ? juce::Colour (0xffe2e3e6) : juce::Colour (0xffd4d5d9));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);

    const float capR = bodyR * 0.62f;
    g.setColour (juce::Colour (0xffc6c7cc));
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::black.withAlpha (0.20f));
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    // Black pointer line from cap to rim, gold index dot at the rim.
    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path pointer;
    pointer.startNewSubPath (polar (centre, capR * 0.16f, angle));
    pointer.lineTo (polar (centre, bodyR - radius * 0.05f, angle));
    g.setColour (juce::Colour (0xff17181a));
    g.strokePath (pointer, juce::PathStrokeType (juce::jmax (3.0f, radius * 0.065f),
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    const auto dot = polar (centre, bodyR - radius * 0.16f, angle);
    g.setColour (gold);
    g.fillEllipse (juce::Rectangle<float> (radius * 0.11f, radius * 0.11f).withCentre (dot));
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawEllipse (juce::Rectangle<float> (radius * 0.11f, radius * 0.11f).withCentre (dot), 1.0f);

    g.setColour (juce::Colours::black.withAlpha (0.40f));
    g.fillEllipse (juce::Rectangle<float> (radius * 0.08f, radius * 0.08f).withCentre (centre));
}

//==============================================================================
RotaryKnob::RotaryKnob (juce::AudioProcessorValueTreeState& apvts,
                        const juce::String& paramId,
                        const juce::String& label,
                        Kind kindIn,
                        float knobFractionIn)
    : name (label),
      kind (kindIn),
      knobFraction (knobFractionIn),
      lookAndFeel (kindIn == Kind::isolatorBand)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setRotaryParameters (rotaryStart, rotaryEnd, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (340); // big knob, unhurried travel; Shift = fine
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

RotaryKnob::~RotaryKnob()
{
    slider.setLookAndFeel (nullptr);
}

juce::String RotaryKnob::readoutText() const
{
    const float db = (kind == Kind::level) ? levelDecibels ((float) slider.getValue())
                                           : bandDecibels ((float) slider.getValue());
    if (db <= -100.0f)
        return infinityText() + " dB";
    if (std::abs (db) < 0.05f)
        return "0.0 dB";
    return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
}

void RotaryKnob::resized()
{
    auto area = getLocalBounds();
    labelBounds = area.removeFromTop (24);
    scaleBounds = area.removeFromBottom (24);

    const int knobSize = juce::jmin ((int) std::round ((float) area.getWidth() * knobFraction),
                                     area.getHeight() - 10);
    knobBounds = juce::Rectangle<int> (knobSize, knobSize)
                     .withCentre ({ area.getCentreX(), area.getCentreY() });
    slider.setBounds (knobBounds);
}

void RotaryKnob::paint (juce::Graphics& g)
{
    const auto centre = knobBounds.toFloat().getCentre();
    const float knobR = (float) knobBounds.getWidth() * 0.5f;
    const bool isLevel = (kind == Kind::level);

    g.setColour (printCream);
    g.setFont (printedFont (isLevel ? 16.0f : 13.5f, true, 0.34f));
    g.drawText (name, labelBounds, juce::Justification::centred, false);

    // Dial: 11 major ticks. LEVEL is numbered 0..10 like the
    // hardware rotary faders; isolator bands get an amber centre
    // detent tick at unity.
    constexpr int numTicks = 11;
    for (int i = 0; i < numTicks; ++i)
    {
        const float proportion = (float) i / (float) (numTicks - 1);
        const float angle = rotaryStart + proportion * (rotaryEnd - rotaryStart);
        const bool isCentre = (i == (numTicks - 1) / 2);
        const bool isEnd = (i == 0 || i == numTicks - 1);
        const float inner = knobR + 6.0f;
        const float outer = inner + (isEnd || (! isLevel && isCentre) ? 11.0f : 7.0f);
        g.setColour (! isLevel && isCentre ? amber
                                           : printCream.withAlpha (isEnd ? 0.95f : 0.55f));
        g.drawLine ({ polar (centre, inner, angle), polar (centre, outer, angle) },
                    isEnd || (! isLevel && isCentre) ? 2.4f : 1.5f);

        // Minor ticks between majors on the big dial.
        if (isLevel && i < numTicks - 1)
        {
            const float minorAngle = rotaryStart
                                     + (proportion + 0.5f / (float) (numTicks - 1))
                                           * (rotaryEnd - rotaryStart);
            g.setColour (printCream.withAlpha (0.35f));
            g.drawLine ({ polar (centre, inner, minorAngle),
                          polar (centre, inner + 4.5f, minorAngle) }, 1.1f);
        }

        if (isLevel)
        {
            const auto numberCentre = polar (centre, knobR + 26.0f, angle);
            g.setColour (printCream);
            g.setFont (printedFont (13.0f, true, 0.0f));
            g.drawText (juce::String (i),
                        juce::Rectangle<float> (26.0f, 18.0f).withCentre (numberCentre).toNearestInt(),
                        juce::Justification::centred, false);
        }
    }

    if (! isLevel)
    {
        g.setFont (printedFont (11.5f, true, 0.05f));
        g.setColour (printCream);
        auto leftScale = scaleBounds.withX (knobBounds.getX() - 8)
                                    .withWidth (knobBounds.getWidth() / 2);
        auto rightScale = scaleBounds.withX (knobBounds.getCentreX())
                                     .withWidth (knobBounds.getWidth() / 2 + 8);
        g.drawText (infinityText(), leftScale, juce::Justification::centredLeft, false);
        g.drawText ("+6", rightScale, juce::Justification::centredRight, false);
    }

    const auto text = readoutText();
    g.setFont (printedFont (12.0f, true, 0.03f));
    const int pillW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 18;
    auto pill = juce::Rectangle<int> (pillW, 20)
                    .withCentre ({ scaleBounds.getCentreX(), scaleBounds.getCentreY() })
                    .toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (pill, 5.0f);
    g.setColour (gold.withAlpha (0.55f));
    g.drawRoundedRectangle (pill.reduced (0.5f), 5.0f, 1.0f);
    g.setColour (printCream);
    g.drawText (text, pill.toNearestInt(), juce::Justification::centred, false);
}

} // namespace djdd_urei1620_editor

//==============================================================================
DjddUrei1620Editor::DjddUrei1620Editor (DjddUrei1620Processor& processor)
    : DjddEditorBase (processor, "UREI 1620",
                      "Rotary level + Bozak-style isolator"),
      levelKnob  (processor.apvts, "level",  "LEVEL",
                  djdd_urei1620_editor::RotaryKnob::Kind::level, 0.62f),
      bassKnob   (processor.apvts, "bass",   "BASS",
                  djdd_urei1620_editor::RotaryKnob::Kind::isolatorBand, 0.74f),
      midKnob    (processor.apvts, "mid",    "MID",
                  djdd_urei1620_editor::RotaryKnob::Kind::isolatorBand, 0.74f),
      trebleKnob (processor.apvts, "treble", "TREBLE",
                  djdd_urei1620_editor::RotaryKnob::Kind::isolatorBand, 0.74f)
{
    addAndMakeVisible (levelKnob);
    addAndMakeVisible (bassKnob);
    addAndMakeVisible (midKnob);
    addAndMakeVisible (trebleKnob);

    setResizable (true, true);
    setResizeLimits (370, 480, 690, 900);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio (460.0 / 600.0);
    setSize (460, 600);
}

void DjddUrei1620Editor::paint (juce::Graphics& g)
{
    DjddEditorBase::paint (g); // header, footer, background

    const auto panel = contentArea().toFloat();

    // Flat black panel: subtle vertical gradient, hairline
    // border, one soft shadow. No speckle or warm sheen.
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (panel.translated (0.0f, 3.0f), 10.0f);
    juce::ColourGradient face (panelTop, panel.getX(), panel.getY(),
                               panelBottom, panel.getX(), panel.getBottom(), false);
    g.setGradientFill (face);
    g.fillRoundedRectangle (panel, 10.0f);

    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (panel, 10.0f);
        g.reduceClipRegion (clip);

        // Flat dark/gold side bars inside the panel edges.
        const float barW = 16.0f;
        paintSideBar (g, { panel.getX(), panel.getY(), barW, panel.getHeight() }, true);
        paintSideBar (g, { panel.getRight() - barW, panel.getY(), barW, panel.getHeight() },
                      false);
    }

    g.setColour (gold.withAlpha (0.30f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    // Faceplate print: model line up top, isolator caption over the
    // band row, both in cream with gold rules.
    if (! captionBounds.isEmpty())
    {
        g.setColour (printCream);
        g.setFont (printedFont (11.5f, true, 0.40f));
        g.drawText ("STEREO MIXER PREAMPLIFIER", captionBounds,
                    juce::Justification::centred, false);
    }
    if (! isolatorCaptionBounds.isEmpty())
    {
        const float y = (float) isolatorCaptionBounds.getCentreY();
        g.setColour (gold.withAlpha (0.6f));
        g.fillRect (panel.getX() + 34.0f, y, panel.getCentreX() - 96.0f - panel.getX() - 34.0f, 1.2f);
        g.fillRect (panel.getCentreX() + 96.0f, y,
                    panel.getRight() - 34.0f - panel.getCentreX() - 96.0f, 1.2f);
        g.setColour (printCream);
        g.setFont (printedFont (11.0f, true, 0.40f));
        g.drawText ("ISOLATOR", isolatorCaptionBounds, juce::Justification::centred, false);
    }

}

void DjddUrei1620Editor::resized()
{
    DjddEditorBase::resized(); // activation overlay first

    auto panel = contentArea();
    captionBounds = panel.removeFromTop (26);
    panel = panel.reduced (20, 0); // clear of the side bars

    const int isolatorCaptionH = 24;
    const int levelH = (int) std::round ((float) (panel.getHeight() - isolatorCaptionH) * 0.56f);
    levelKnob.setBounds (panel.withHeight (levelH));

    isolatorCaptionBounds = panel.withY (panel.getY() + levelH).withHeight (isolatorCaptionH);

    auto bandRow = panel.withY (panel.getY() + levelH + isolatorCaptionH)
                        .withHeight (panel.getHeight() - levelH - isolatorCaptionH);
    const int cellW = bandRow.getWidth() / 3;
    bassKnob.setBounds (bandRow.withWidth (cellW));
    midKnob.setBounds (bandRow.withX (bandRow.getX() + cellW).withWidth (cellW));
    trebleKnob.setBounds (bandRow.withX (bandRow.getX() + cellW * 2)
                                 .withWidth (bandRow.getWidth() - cellW * 2));
}
