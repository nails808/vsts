#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <map>

//==============================================================================
// Material Design 3, deep-purple seed (same scheme as the desktop app
// and the approved mockups).
struct NoiseEditor::Theme
{
    bool dark = true;
    juce::Colour bg, surface, container, containerHigh, primary, onPrimary,
        primaryContainer, onPrimaryContainer, secondaryContainer,
        onSecondaryContainer, onSurface, onSurfaceVariant, outline,
        outlineVariant, error;

    static Theme make (bool darkMode)
    {
        Theme t;
        t.dark = darkMode;
        if (darkMode)
        {
            t.bg = juce::Colour (0xff141218);
            t.surface = juce::Colour (0xff1d1b20);
            t.container = juce::Colour (0xff211f26);
            t.containerHigh = juce::Colour (0xff2b2930);
            t.primary = juce::Colour (0xffd0bcff);
            t.onPrimary = juce::Colour (0xff381e72);
            t.primaryContainer = juce::Colour (0xff4f378b);
            t.onPrimaryContainer = juce::Colour (0xffeaddff);
            t.secondaryContainer = juce::Colour (0xff4a4458);
            t.onSecondaryContainer = juce::Colour (0xffe8def8);
            t.onSurface = juce::Colour (0xffe6e0e9);
            t.onSurfaceVariant = juce::Colour (0xffcac4d0);
            t.outline = juce::Colour (0xff938f99);
            t.outlineVariant = juce::Colour (0xff49454f);
            t.error = juce::Colour (0xfff2b8b5);
        }
        else
        {
            t.bg = juce::Colour (0xfffef7ff);
            t.surface = juce::Colour (0xfffef7ff);
            t.container = juce::Colour (0xfff3edf7);
            t.containerHigh = juce::Colour (0xffece6f0);
            t.primary = juce::Colour (0xff6750a4);
            t.onPrimary = juce::Colour (0xffffffff);
            t.primaryContainer = juce::Colour (0xffeaddff);
            t.onPrimaryContainer = juce::Colour (0xff21005d);
            t.secondaryContainer = juce::Colour (0xffe8def8);
            t.onSecondaryContainer = juce::Colour (0xff1d192b);
            t.onSurface = juce::Colour (0xff1d1b20);
            t.onSurfaceVariant = juce::Colour (0xff49454f);
            t.outline = juce::Colour (0xff79747e);
            t.outlineVariant = juce::Colour (0xffcac4d0);
            t.error = juce::Colour (0xffb3261e);
        }
        return t;
    }
};

namespace
{
using Theme = NoiseEditor::Theme;

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size,
                                          bold ? juce::Font::bold
                                               : juce::Font::plain));
}

void drawLogoBars (juce::Graphics& g, juce::Rectangle<float> area,
                   juce::Colour colour)
{
    // Five white/purple waveform bars forming an "n" (noise icon).
    const float heights[] = { 0.45f, 0.8f, 1.0f, 0.65f, 0.9f };
    auto barW = area.getWidth() / 9.0f;
    g.setColour (colour);
    for (int i = 0; i < 5; ++i)
    {
        auto h = area.getHeight() * heights[i];
        auto x = area.getX() + barW * (0.5f + (float) i * 1.8f);
        g.fillRoundedRectangle (x, area.getCentreY() - h * 0.5f,
                                barW, h, barW * 0.5f);
    }
}

juce::String formatDuration (double seconds)
{
    if (seconds <= 0)
        return {};
    auto total = juce::roundToInt (seconds);
    return juce::String (total / 60) + ":"
           + juce::String (total % 60).paddedLeft ('0', 2);
}

//==============================================================================
/** MD3 chip / pill button. Toggle state = filled secondary container. */
class ChipButton final : public juce::Button
{
public:
    explicit ChipButton (const juce::String& text) : juce::Button (text)
    {
        setButtonText (text);
    }

    const Theme* theme = nullptr;
    bool filled = false;        // primary filled (Buy / Activate)
    std::function<void()> onClick;

    void clicked() override { if (onClick) onClick(); }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        if (theme == nullptr)
            return;
        auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        auto radius = bounds.getHeight() * 0.5f;

        juce::Colour bg, fg;
        if (filled)
        {
            bg = theme->primaryContainer;
            fg = theme->onPrimaryContainer;
        }
        else if (getToggleState())
        {
            bg = theme->secondaryContainer;
            fg = theme->onSecondaryContainer;
        }
        else
        {
            bg = juce::Colours::transparentBlack;
            fg = theme->onSurfaceVariant;
        }
        if (down)
            bg = bg.brighter (0.12f);
        else if (highlighted && ! filled && ! getToggleState())
            bg = theme->containerHigh;

        g.setColour (bg);
        g.fillRoundedRectangle (bounds, radius);
        if (! filled && ! getToggleState())
        {
            g.setColour (theme->outlineVariant);
            g.drawRoundedRectangle (bounds, radius, 1.0f);
        }

        g.setColour (isEnabled() ? fg : fg.withAlpha (0.4f));
        g.setFont (font (13.0f, filled || getToggleState()));
        auto text = getButtonText();
        if (getToggleState() && ! filled)
        {
            auto tick = juce::Rectangle<float> (
                bounds.getCentreX()
                    - juce::GlyphArrangement::getStringWidth (font (13.0f, true), text) * 0.5f
                    - 16.0f,
                bounds.getCentreY() - 5.0f, 10.0f, 10.0f);
            juce::Path path;
            path.startNewSubPath (tick.getX(), tick.getCentreY());
            path.lineTo (tick.getCentreX() - 1.0f, tick.getBottom());
            path.lineTo (tick.getRight(), tick.getY());
            g.setColour (isEnabled() ? fg : fg.withAlpha (0.4f));
            g.strokePath (path, juce::PathStrokeType (2.0f));
        }
        g.drawText (text, bounds.reduced (10.0f, 0.0f),
                    juce::Justification::centred, true);
    }
};

//==============================================================================
/** Left rail: Library / Collections / Packs. */
class RailComponent final : public juce::Component
{
public:
    struct Item
    {
        juce::String railId;    // empty = section header
        juce::String label;
        int count = -1;
        bool smart = false;
    };

    const Theme* theme = nullptr;
    std::vector<Item> items;
    juce::String selectedRail = "all";
    std::function<void (const juce::String&)> onSelect;

    static constexpr int rowHeight = 36;
    static constexpr int headerHeight = 30;

    int totalHeight() const
    {
        int h = 8;
        for (auto& item : items)
            h += item.railId.isEmpty() ? headerHeight : rowHeight;
        return h + 8;
    }

    void paint (juce::Graphics& g) override
    {
        if (theme == nullptr)
            return;
        g.fillAll (theme->bg);
        int y = 8;
        for (auto& item : items)
        {
            if (item.railId.isEmpty())
            {
                g.setColour (theme->onSurfaceVariant);
                g.setFont (font (11.0f, true));
                g.drawText (item.label.toUpperCase(),
                            juce::Rectangle<int> (16, y, getWidth() - 24,
                                                  headerHeight)
                                .withTrimmedTop (8),
                            juce::Justification::centredLeft, true);
                y += headerHeight;
                continue;
            }

            auto row = juce::Rectangle<int> (8, y, getWidth() - 16, rowHeight);
            bool selected = item.railId == selectedRail;
            if (selected)
            {
                g.setColour (theme->secondaryContainer);
                g.fillRoundedRectangle (row.toFloat(),
                                        rowHeight * 0.5f);
            }
            g.setColour (selected ? theme->onSecondaryContainer
                                  : theme->onSurface);
            g.setFont (font (13.5f, selected));
            auto label = item.label + (item.smart ? "  (smart)" : "");
            g.drawText (label, row.reduced (14, 0).withTrimmedRight (44),
                        juce::Justification::centredLeft, true);
            if (item.count >= 0)
            {
                g.setColour (theme->onSurfaceVariant);
                g.setFont (font (12.0f));
                g.drawText (juce::String (item.count),
                            row.reduced (10, 0),
                            juce::Justification::centredRight, true);
            }
            y += rowHeight;
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        int y = 8;
        for (auto& item : items)
        {
            int h = item.railId.isEmpty() ? headerHeight : rowHeight;
            if (item.railId.isNotEmpty() && e.y >= y && e.y < y + h)
            {
                if (onSelect)
                    onSelect (item.railId);
                return;
            }
            y += h;
        }
    }
};

//==============================================================================
/** One sample row in the virtualised list. */
class SampleRow final : public juce::Component
{
public:
    NoiseEditor* editor = nullptr;
    int row = -1;
    bool selected = false;
    const noise::Sample* sample = nullptr;
    juce::String packName;
    bool canUse = true;

    void paint (juce::Graphics& g) override
    {
        if (editor == nullptr || sample == nullptr)
            return;
        const auto& t = editor->theme();
        auto bounds = getLocalBounds().toFloat().reduced (6.0f, 3.0f);
        bool playing = editor->isRowPlaying (row);
        bool missing = sample->missing;

        if (selected)
        {
            g.setColour (t.containerHigh);
            g.fillRoundedRectangle (bounds, 16.0f);
        }

        auto alpha = missing ? 0.45f : 1.0f;

        // Play / pause button.
        auto playCircle = juce::Rectangle<float> (bounds.getX() + 12.0f,
                                                  bounds.getY() + 10.0f,
                                                  40.0f, 40.0f);
        g.setColour ((playing ? t.primary : t.secondaryContainer)
                         .withAlpha (alpha));
        g.fillEllipse (playCircle);
        g.setColour ((playing ? t.onPrimary : t.onSecondaryContainer)
                         .withAlpha (alpha));
        auto c = playCircle.getCentre();
        if (playing)
        {
            g.fillRect (juce::Rectangle<float> (c.x - 6.0f, c.y - 7.0f, 4.0f, 14.0f));
            g.fillRect (juce::Rectangle<float> (c.x + 2.0f, c.y - 7.0f, 4.0f, 14.0f));
        }
        else
        {
            juce::Path tri;
            tri.addTriangle (c.x - 4.0f, c.y - 7.0f, c.x - 4.0f, c.y + 7.0f,
                             c.x + 7.0f, c.y);
            g.fillPath (tri);
        }

        auto textX = playCircle.getRight() + 14.0f;
        auto textW = bounds.getRight() - textX - 64.0f;

        g.setColour ((playing ? t.primary : t.onSurface).withAlpha (alpha));
        g.setFont (font (14.5f, true));
        g.drawText (sample->name,
                    juce::Rectangle<float> (textX, bounds.getY() + 8.0f,
                                            textW, 20.0f),
                    juce::Justification::centredLeft, true);

        juce::StringArray meta;
        if (sample->bpm > 0)
            meta.add (juce::String (juce::roundToInt (sample->bpm)) + " BPM");
        if (sample->musicalKey.isNotEmpty())
            meta.add (sample->musicalKey);
        meta.add (sample->type == "loop" ? "Loop"
                  : sample->type == "one-shot" ? "One-shot" : "Unknown type");
        auto dur = formatDuration (sample->durationSec);
        if (dur.isNotEmpty())
            meta.add (dur);
        if (packName.isNotEmpty())
            meta.add (packName);
        if (sample->rating > 0)
            meta.add (juce::String::repeatedString ("★", sample->rating));
        if (missing)
            meta.add ("Missing file");
        else if (sample->path.endsWithIgnoreCase (".m4a")
                 || sample->path.endsWithIgnoreCase (".aac"))
            meta.add ("Preview unavailable - drag still works");

        g.setColour (t.onSurfaceVariant.withAlpha (alpha));
        g.setFont (font (12.5f));
        g.drawText (meta.joinIntoString ("  ·  "),
                    juce::Rectangle<float> (textX, bounds.getY() + 28.0f,
                                            textW, 18.0f),
                    juce::Justification::centredLeft, true);

        // Tags.
        if (! sample->tags.isEmpty())
        {
            g.setFont (font (11.5f));
            float x = textX;
            for (auto& tag : sample->tags)
            {
                auto w = juce::GlyphArrangement::getStringWidth (font (11.5f), tag) + 18.0f;
                if (x + w > bounds.getRight() - 70.0f)
                    break;
                auto chip = juce::Rectangle<float> (x, bounds.getY() + 46.0f, w, 17.0f);
                g.setColour (t.outlineVariant.withAlpha (alpha));
                g.drawRoundedRectangle (chip, 6.0f, 1.0f);
                g.setColour (t.onSurfaceVariant.withAlpha (alpha));
                g.drawText (tag, chip, juce::Justification::centred, true);
                x += w + 6.0f;
            }
        }

        // Heart (display only in v1 — the plugin never writes the library).
        auto heart = juce::Rectangle<float> (bounds.getRight() - 58.0f,
                                             bounds.getY() + 10.0f, 22.0f, 20.0f);
        {
            juce::Path heartPath;
            auto hx = heart.getCentreX(), hy = heart.getCentreY();
            heartPath.startNewSubPath (hx, hy + 7.0f);
            heartPath.cubicTo (hx - 11.0f, hy - 1.0f, hx - 7.0f, hy - 9.0f,
                               hx, hy - 3.5f);
            heartPath.cubicTo (hx + 7.0f, hy - 9.0f, hx + 11.0f, hy - 1.0f,
                               hx, hy + 7.0f);
            heartPath.closeSubPath();
            if (sample->favourite)
            {
                g.setColour (t.primary.withAlpha (alpha));
                g.fillPath (heartPath);
            }
            else
            {
                g.setColour (t.outline.withAlpha (alpha));
                g.strokePath (heartPath, juce::PathStrokeType (1.6f));
            }
        }

        // Drag grip.
        g.setColour (t.outline.withAlpha (alpha * (canUse && ! missing ? 1.0f : 0.4f)));
        for (int col = 0; col < 2; ++col)
            for (int r = 0; r < 3; ++r)
                g.fillEllipse (bounds.getRight() - 26.0f + (float) col * 8.0f,
                               bounds.getY() + 14.0f + (float) r * 8.0f,
                               3.5f, 3.5f);

        // Peaks waveform strip.
        auto wave = juce::Rectangle<float> (textX, bounds.getBottom() - 15.0f,
                                            bounds.getRight() - textX - 16.0f,
                                            13.0f);
        if (! sample->peaks.empty() && wave.getWidth() > 40.0f)
        {
            auto bars = juce::jmin ((int) sample->peaks.size(),
                                    (int) (wave.getWidth() / 5.0f));
            auto barW = wave.getWidth() / (float) juce::jmax (1, bars);
            auto progress = playing ? editor->playingFraction() : 0.0;
            for (int i = 0; i < bars; ++i)
            {
                auto peakIdx = (size_t) ((double) i / (double) bars
                                         * (double) sample->peaks.size());
                auto peak = sample->peaks[juce::jmin (
                    peakIdx, sample->peaks.size() - 1)];
                auto h = juce::jmax (2.0f, peak * wave.getHeight());
                bool played = playing
                              && (double) i / (double) bars <= progress;
                g.setColour ((played || selected ? t.primary
                                                 : t.outlineVariant)
                                 .withAlpha (alpha * (played || selected
                                                          ? 1.0f : 0.8f)));
                g.fillRoundedRectangle (
                    wave.getX() + (float) i * barW,
                    wave.getCentreY() - h * 0.5f,
                    juce::jmax (1.5f, barW - 2.0f), h, 1.0f);
            }
            if (selected && canUse && ! missing)
            {
                g.setColour (t.onSurfaceVariant);
                g.setFont (font (11.0f));
                g.drawText ("drag onto a track in your DAW",
                            wave.withTrimmedLeft (wave.getWidth() * 0.55f),
                            juce::Justification::centredRight, true);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (editor == nullptr)
            return;
        bool onPlay = e.x < 70 && e.y < 58;
        editor->rowMouseDown (row, e, onPlay);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (editor != nullptr)
            editor->rowMouseDrag (row, e);
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (editor != nullptr)
            editor->rowDoubleClicked (row);
    }
};

//==============================================================================
/** Footer progress bar with click-to-seek. */
class ProgressBar final : public juce::Component
{
public:
    const Theme* theme = nullptr;
    double fraction = 0.0;
    std::function<void (double)> onSeek;

    void paint (juce::Graphics& g) override
    {
        if (theme == nullptr)
            return;
        auto bounds = getLocalBounds().toFloat();
        auto track = juce::Rectangle<float> (bounds.getX(),
                                             bounds.getCentreY() - 2.0f,
                                             bounds.getWidth(), 4.0f);
        g.setColour (theme->outlineVariant);
        g.fillRoundedRectangle (track, 2.0f);
        g.setColour (theme->primary);
        g.fillRoundedRectangle (
            track.withWidth (track.getWidth()
                             * (float) juce::jlimit (0.0, 1.0, fraction)),
            2.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (onSeek && getWidth() > 0)
            onSeek (juce::jlimit (0.0, 1.0, (double) e.x / (double) getWidth()));
    }
    void mouseDrag (const juce::MouseEvent& e) override { mouseDown (e); }
};

} // namespace

//==============================================================================
struct NoiseEditor::Impl
{
    Theme theme = Theme::make (true);
    bool manualTheme = false;

    std::shared_ptr<const noise::LibraryData> data;
    std::vector<int> visible;           // indices into data->samples
    juce::String playingSampleId;
    juce::String currentSampleId;       // loaded in audition player
    juce::String message;               // transient status line
    bool dragStarted = false;
    juce::Point<int> dragStart;
    int tick = 0;

    // Header
    ChipButton tempoChip { "Host tempo -- BPM" };
    ChipButton licenceChip { "Trial" };
    ChipButton buyButton { "Buy noise" };
    ChipButton themeButton { "Light" };

    // Rail
    juce::Viewport railViewport;
    RailComponent rail;

    // Main
    juce::TextEditor search;
    ChipButton typeAll { "All" }, typeLoops { "Loops" },
        typeOneShots { "One-shots" };
    ChipButton ratingChip { "Any rating" };
    ChipButton bpmChip { "BPM" };
    ChipButton keyChip { "Key" };
    ChipButton tagChip { "Tag" };
    ChipButton favouritesChip { "Favourites" };
    juce::ListBox list { "samples", nullptr };
    juce::Label resultCount;

    // Footer
    ChipButton footerPlay { "Play" };
    juce::Label footerName;
    ProgressBar progress;
    ChipButton loopChip { "Loop" };
    ChipButton syncChip { "Rate sync" };
    juce::Slider volume { juce::Slider::LinearHorizontal,
                          juce::Slider::NoTextBox };

    // Empty state / licence
    juce::TextEditor serialField;
    ChipButton activateButton { "Activate" };
    juce::Label licenceMessage;
    bool licencePanelOpen = false;
    juce::TextEditor panelSerialField;
    ChipButton panelActivate { "Activate" };
    ChipButton panelDeactivate { "Deactivate" };
    ChipButton panelBuy { "Buy noise - US$29" };
    ChipButton panelClose { "Close" };
    juce::Label panelStatus;
    juce::Label panelMessage;

    // Expired banner
    ChipButton bannerSerial { "Enter serial" };
    ChipButton bannerBuy { "Buy noise" };
};

const NoiseEditor::Theme& NoiseEditor::theme() const { return impl->theme; }

namespace
{
void styleTextEditor (juce::TextEditor& editor, const Theme& t,
                      const juce::String& placeholder)
{
    editor.setFont (font (14.0f));
    editor.setColour (juce::TextEditor::backgroundColourId, t.containerHigh);
    editor.setColour (juce::TextEditor::textColourId, t.onSurface);
    editor.setColour (juce::TextEditor::outlineColourId,
                      juce::Colours::transparentBlack);
    editor.setColour (juce::TextEditor::focusedOutlineColourId, t.primary);
    editor.setColour (juce::TextEditor::highlightColourId,
                      t.primaryContainer);
    editor.setColour (juce::TextEditor::highlightedTextColourId,
                      t.onPrimaryContainer);
    editor.setTextToShowWhenEmpty (placeholder, t.onSurfaceVariant);
    editor.setBorder (juce::BorderSize<int> (4, 14, 4, 14));
}

void styleLabel (juce::Label& label, const Theme& t, float size,
                 bool bold = false)
{
    label.setFont (font (size, bold));
    label.setColour (juce::Label::textColourId, t.onSurface);
    label.setColour (juce::Label::backgroundColourId,
                     juce::Colours::transparentBlack);
}
} // namespace

//==============================================================================
NoiseEditor::NoiseEditor (NoiseProcessor& processor)
    : AudioProcessorEditor (&processor), impl (std::make_unique<Impl>()),
      proc (processor)
{
    // setResizeLimits() resizes the editor to the minimum during
    // construction, and resized() would record that over the restored
    // DAW-state size; capture it first.
    const int initialWidth = proc.ui.width;
    const int initialHeight = proc.ui.height;

    impl->theme = Theme::make (
        juce::Desktop::getInstance().isDarkModeActive());
    juce::Desktop::getInstance().addDarkModeSettingListener (this);

    setResizable (true, true);
    setResizeLimits (760, 480, 1400, 900);
    setWantsKeyboardFocus (true);

    auto& im = *impl;

    // Header ------------------------------------------------------------
    im.tempoChip.setInterceptsMouseClicks (false, false);
    im.licenceChip.onClick = [this] {
        impl->licencePanelOpen = true;
        refreshLicencePanel();
        resized();
        repaint();
    };
    im.buyButton.filled = true;
    im.buyButton.onClick = [] {
        juce::URL (noise::Licence::buyUrl).launchInDefaultBrowser();
    };
    im.themeButton.onClick = [this] {
        impl->manualTheme = true;
        applyTheme (! impl->theme.dark);
    };
    for (auto* c : { &im.tempoChip, &im.licenceChip, &im.buyButton,
                     &im.themeButton })
        addAndMakeVisible (c);

    // Rail --------------------------------------------------------------
    im.rail.onSelect = [this] (const juce::String& railId) {
        proc.ui.filters.rail = railId;
        impl->rail.selectedRail = railId;
        applyFilters (true);
        repaint();
    };
    im.railViewport.setViewedComponent (&im.rail, false);
    im.railViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (im.railViewport);

    // Search + filters ----------------------------------------------------
    im.search.setText (proc.ui.filters.search, false);
    im.search.addListener (this);
    im.search.setReturnKeyStartsNewLine (false);
    addAndMakeVisible (im.search);

    auto setType = [this] (const juce::String& type) {
        proc.ui.filters.type = type;
        refreshFilterChips();
        applyFilters (true);
    };
    im.typeAll.onClick = [setType] { setType ("all"); };
    im.typeLoops.onClick = [setType] { setType ("loop"); };
    im.typeOneShots.onClick = [setType] { setType ("one-shot"); };

    im.ratingChip.onClick = [this] {
        auto& r = proc.ui.filters.minRating;
        r = r >= 5 ? 0 : (r == 0 ? 3 : r + 1);   // Any -> 3+ -> 4+ -> 5
        refreshFilterChips();
        applyFilters (true);
    };
    im.bpmChip.onClick = [this] { showBpmMenu(); };
    im.keyChip.onClick = [this] { showKeyMenu(); };
    im.tagChip.onClick = [this] { showTagMenu(); };
    im.favouritesChip.setClickingTogglesState (true);
    im.favouritesChip.onClick = [this] {
        proc.ui.filters.favouritesOnly =
            impl->favouritesChip.getToggleState();
        applyFilters (true);
    };
    for (auto* c : { &im.typeAll, &im.typeLoops, &im.typeOneShots,
                     &im.ratingChip, &im.bpmChip, &im.keyChip, &im.tagChip,
                     &im.favouritesChip })
        addAndMakeVisible (c);

    im.list.setModel (this);
    im.list.setRowHeight (84);
    im.list.setMultipleSelectionEnabled (true);
    im.list.setColour (juce::ListBox::backgroundColourId,
                       juce::Colours::transparentBlack);
    im.list.setColour (juce::ListBox::outlineColourId,
                       juce::Colours::transparentBlack);
    addAndMakeVisible (im.list);
    addAndMakeVisible (im.resultCount);

    // Footer --------------------------------------------------------------
    im.footerPlay.onClick = [this] { toggleAudition(); };
    im.footerName.setText ("Nothing playing", juce::dontSendNotification);
    im.progress.onSeek = [this] (double fraction) {
        if (proc.licence->canUse())
            proc.audition.seekFraction (fraction);
    };
    im.loopChip.setClickingTogglesState (true);
    im.loopChip.setToggleState (proc.ui.loop, juce::dontSendNotification);
    im.loopChip.onClick = [this] {
        proc.ui.loop = impl->loopChip.getToggleState();
        proc.audition.setLooping (proc.ui.loop);
    };
    im.syncChip.setClickingTogglesState (true);
    im.syncChip.setToggleState (proc.ui.sync, juce::dontSendNotification);
    im.syncChip.setTooltip (
        "Rate-based tempo sync: playback speed follows the host BPM and "
        "pitch follows with it, like vinyl. Not time-stretch.");
    im.syncChip.onClick = [this] {
        proc.ui.sync = impl->syncChip.getToggleState();
        proc.audition.setSyncToHost (proc.ui.sync);
    };
    im.volume.setRange (0.0, 1.0, 0.01);
    im.volume.setValue (proc.ui.volume, juce::dontSendNotification);
    im.volume.addListener (this);
    im.volume.setTooltip ("Audition volume");
    addAndMakeVisible (im.footerPlay);
    addAndMakeVisible (im.footerName);
    addAndMakeVisible (im.progress);
    addAndMakeVisible (im.loopChip);
    addAndMakeVisible (im.syncChip);
    addAndMakeVisible (im.volume);

    // Empty-state serial entry ---------------------------------------------
    im.serialField.setTextToShowWhenEmpty ("Enter serial key...", {});
    addAndMakeVisible (im.serialField);
    im.activateButton.filled = true;
    im.activateButton.onClick = [this] {
        activateSerial (impl->serialField.getText(), impl->licenceMessage);
    };
    addAndMakeVisible (im.activateButton);
    addAndMakeVisible (im.licenceMessage);

    // Licence panel ---------------------------------------------------------
    im.panelActivate.filled = true;
    im.panelActivate.onClick = [this] {
        activateSerial (impl->panelSerialField.getText(),
                        impl->panelMessage);
    };
    im.panelDeactivate.onClick = [this] { deactivateLicence(); };
    im.panelBuy.filled = true;
    im.panelBuy.onClick = [] {
        juce::URL (noise::Licence::buyUrl).launchInDefaultBrowser();
    };
    im.panelClose.onClick = [this] {
        impl->licencePanelOpen = false;
        resized();
        repaint();
    };
    for (auto* c : { &im.panelActivate, &im.panelDeactivate, &im.panelBuy,
                     &im.panelClose })
        addAndMakeVisible (c);
    addAndMakeVisible (im.panelSerialField);
    addAndMakeVisible (im.panelStatus);
    addAndMakeVisible (im.panelMessage);

    // Expired banner ---------------------------------------------------------
    im.bannerSerial.onClick = [this] {
        impl->licencePanelOpen = true;
        refreshLicencePanel();
        resized();
        repaint();
    };
    im.bannerBuy.filled = true;
    im.bannerBuy.onClick = [] {
        juce::URL (noise::Licence::buyUrl).launchInDefaultBrowser();
    };
    addAndMakeVisible (im.bannerSerial);
    addAndMakeVisible (im.bannerBuy);

    proc.library.addChangeListener (this);
    proc.licence->addChangeListener (this);
    proc.library.reloadIfChanged();

    applyTheme (impl->theme.dark);
    refreshLibrary();
    refreshFilterChips();
    refreshLicenceUi();

    setSize (initialWidth, initialHeight);
    startTimer (120);
}

NoiseEditor::~NoiseEditor()
{
    stopTimer();
    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    proc.library.removeChangeListener (this);
    proc.licence->removeChangeListener (this);
}

//==============================================================================
void NoiseEditor::applyTheme (bool dark)
{
    impl->theme = Theme::make (dark);
    auto& t = impl->theme;
    auto& im = *impl;

    for (auto* chip : { &im.tempoChip, &im.licenceChip, &im.buyButton,
                        &im.themeButton, &im.typeAll, &im.typeLoops,
                        &im.typeOneShots, &im.ratingChip, &im.bpmChip,
                        &im.keyChip, &im.tagChip, &im.favouritesChip,
                        &im.footerPlay, &im.loopChip, &im.syncChip,
                        &im.activateButton, &im.panelActivate,
                        &im.panelDeactivate, &im.panelBuy, &im.panelClose,
                        &im.bannerSerial, &im.bannerBuy })
        chip->theme = &t;
    im.rail.theme = &t;
    im.progress.theme = &t;
    im.themeButton.setButtonText (dark ? "Light" : "Dark");

    styleTextEditor (im.search, t, "Search samples, tags, packs...");
    styleTextEditor (im.serialField, t, "Enter serial key...");
    styleTextEditor (im.panelSerialField, t, "Enter serial key...");
    styleLabel (im.footerName, t, 13.5f, true);
    styleLabel (im.resultCount, t, 12.0f);
    im.resultCount.setColour (juce::Label::textColourId,
                              t.onSurfaceVariant);
    styleLabel (im.licenceMessage, t, 12.5f);
    styleLabel (im.panelStatus, t, 14.0f, true);
    styleLabel (im.panelMessage, t, 12.5f);
    im.volume.setColour (juce::Slider::trackColourId, t.primary);
    im.volume.setColour (juce::Slider::backgroundColourId,
                         t.outlineVariant);
    im.volume.setColour (juce::Slider::thumbColourId, t.primary);

    auto& lf = getLookAndFeel();
    lf.setColour (juce::PopupMenu::backgroundColourId, t.container);
    lf.setColour (juce::PopupMenu::textColourId, t.onSurface);
    lf.setColour (juce::PopupMenu::highlightedBackgroundColourId,
                  t.secondaryContainer);
    lf.setColour (juce::PopupMenu::highlightedTextColourId,
                  t.onSecondaryContainer);
    lf.setColour (juce::ScrollBar::thumbColourId, t.outlineVariant);
    lf.setColour (juce::TooltipWindow::backgroundColourId, t.containerHigh);
    lf.setColour (juce::TooltipWindow::textColourId, t.onSurface);

    repaint();
}

void NoiseEditor::darkModeSettingChanged()
{
    if (! impl->manualTheme)
        applyTheme (juce::Desktop::getInstance().isDarkModeActive());
}

//==============================================================================
void NoiseEditor::paint (juce::Graphics& g)
{
    auto& t = impl->theme;
    auto& im = *impl;
    g.fillAll (t.bg);

    // Header.
    auto header = getLocalBounds().removeFromTop (56);
    drawLogoBars (g, juce::Rectangle<float> (16.0f, 14.0f, 34.0f, 28.0f),
                  t.primary);
    g.setColour (t.onSurface);
    g.setFont (font (21.0f, true));
    g.drawText ("noise", juce::Rectangle<int> (58, 0, 80, 56),
                juce::Justification::centredLeft, false);
    g.setColour (t.onSurfaceVariant);
    g.setFont (font (13.0f));
   #if JucePlugin_Build_AU
    auto formatName = juce::String ("sample browser");
   #else
    auto formatName = juce::String ("sample browser");
   #endif
    g.drawText (formatName, juce::Rectangle<int> (132, 2, 180, 56),
                juce::Justification::centredLeft, false);
    g.setColour (t.outlineVariant);
    g.drawHorizontalLine (56, 0.0f, (float) getWidth());

    bool hasLibrary = proc.library.hasLibrary();
    bool expired = proc.licence->status()
                   == noise::Licence::Status::expired;

    if (! hasLibrary)
    {
        // Empty state (mockup 3): no desktop library on this computer.
        auto area = getLocalBounds().withTrimmedTop (56);
        auto centreX = area.getCentreX();
        drawLogoBars (g, juce::Rectangle<float> ((float) centreX - 34.0f,
                                                (float) area.getY() + 56.0f,
                                                68.0f, 54.0f),
                      t.primary);
        g.setColour (t.onSurface);
        g.setFont (font (24.0f, true));
        g.drawText ("No noise library found on this computer",
                    juce::Rectangle<int> (40, area.getY() + 126,
                                          getWidth() - 80, 34),
                    juce::Justification::centred, true);
        g.setColour (t.onSurfaceVariant);
        g.setFont (font (14.5f));
        g.drawFittedText (
            "The plugin browses the same library as the noise desktop app - "
            "same samples, tags, ratings and collections, right inside your "
            "DAW. Set the desktop app up once and everything appears here.",
            juce::Rectangle<int> (centreX - 320, area.getY() + 166, 640, 52),
            juce::Justification::centred, 3);
        g.setColour (t.onSurface);
        g.setFont (font (14.5f));
        const char* steps[] = {
            "1.  Open noise on your desktop and add your sample folders",
            "2.  Come back here - your library loads automatically",
            "3.  Search, audition, then drag samples straight onto a track",
        };
        for (int i = 0; i < 3; ++i)
            g.drawText (steps[i],
                        juce::Rectangle<int> (centreX - 320,
                                              area.getY() + 232 + i * 28,
                                              640, 24),
                        juce::Justification::centred, true);
        g.setColour (t.onSurfaceVariant);
        g.setFont (font (12.5f));
        g.drawText ("Same serial as the desktop app  ·  7-day free trial  ·  "
                    "US$29 at djdd.gumroad.com",
                    juce::Rectangle<int> (40, im.serialField.getBottom() + 44,
                                          getWidth() - 80, 20),
                    juce::Justification::centred, true);
    }
    else
    {
        // Rail divider + footer divider.
        g.setColour (t.outlineVariant);
        g.drawVerticalLine (200, 57.0f, (float) getHeight() - 56.0f);
        g.drawHorizontalLine (getHeight() - 56, 0.0f, (float) getWidth());

        if (im.visible.empty())
        {
            g.setColour (t.onSurfaceVariant);
            g.setFont (font (15.0f));
            g.drawText ("No samples match - try clearing the search or filters",
                        im.list.getBounds(),
                        juce::Justification::centred, true);
        }

        if (expired)
        {
            auto banner = juce::Rectangle<int> (0, getHeight() - 56 - 44,
                                                getWidth(), 44);
            g.setColour (t.primaryContainer);
            g.fillRect (banner);
            g.setColour (t.onPrimaryContainer);
            g.setFont (font (13.5f, true));
            g.drawText ("Trial expired - browsing still works, audition and "
                        "drag are paused until you activate.",
                        banner.reduced (16, 0).withTrimmedRight (260),
                        juce::Justification::centredLeft, true);
        }

        if (im.message.isNotEmpty())
        {
            g.setColour (t.onSurfaceVariant);
            g.setFont (font (12.5f));
            g.drawText (im.message,
                        juce::Rectangle<int> (216, getHeight() - 56 - 24,
                                              getWidth() - 240, 20),
                        juce::Justification::centredLeft, true);
        }
    }

    // Licence panel overlay.
    if (im.licencePanelOpen)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillAll();
        auto panel = juce::Rectangle<int> (440, 300)
                         .withCentre (getLocalBounds().getCentre());
        g.setColour (t.container);
        g.fillRoundedRectangle (panel.toFloat(), 24.0f);
        g.setColour (t.onSurface);
        g.setFont (font (19.0f, true));
        g.drawText ("noise licence",
                    panel.reduced (28, 20).removeFromTop (28),
                    juce::Justification::centredLeft, false);
    }
}

void NoiseEditor::resized()
{
    // resized() fires during construction before setSize(); only record
    // real sizes so the restored 960x600 (or DAW state) is not clobbered.
    if (getWidth() >= 760 && getHeight() >= 480)
    {
        proc.ui.width = getWidth();
        proc.ui.height = getHeight();
    }

    auto& im = *impl;
    bool hasLibrary = proc.library.hasLibrary();
    bool expired = proc.licence->status()
                   == noise::Licence::Status::expired;

    // Header buttons, right-aligned.
    int x = getWidth() - 16;
    auto placeHeader = [&x] (juce::Component& c, int w) {
        x -= w;
        c.setBounds (x, 11, w, 34);
        x -= 10;
    };
    bool showBuy = proc.licence->status() != noise::Licence::Status::licensed
                   && proc.licence->status()
                          != noise::Licence::Status::checking;
    im.buyButton.setVisible (showBuy);
    if (showBuy)
        placeHeader (im.buyButton, 104);
    placeHeader (im.licenceChip, 150);
    placeHeader (im.themeButton, 72);
    placeHeader (im.tempoChip, 168);

    auto body = getLocalBounds().withTrimmedTop (57);

    // Empty state vs browser.
    im.railViewport.setVisible (hasLibrary);
    im.search.setVisible (hasLibrary);
    im.list.setVisible (hasLibrary);
    im.resultCount.setVisible (hasLibrary);
    for (auto* c : { &im.typeAll, &im.typeLoops, &im.typeOneShots,
                     &im.ratingChip, &im.bpmChip, &im.keyChip, &im.tagChip,
                     &im.favouritesChip, &im.footerPlay, &im.loopChip,
                     &im.syncChip })
        c->setVisible (hasLibrary);
    im.footerName.setVisible (hasLibrary);
    im.progress.setVisible (hasLibrary);
    im.volume.setVisible (hasLibrary);
    im.serialField.setVisible (! hasLibrary);
    im.activateButton.setVisible (! hasLibrary);
    im.licenceMessage.setVisible (! hasLibrary);
    im.bannerSerial.setVisible (hasLibrary && expired);
    im.bannerBuy.setVisible (hasLibrary && expired);

    if (! hasLibrary)
    {
        auto centreX = getWidth() / 2;
        auto serialY = body.getY() + 336;
        im.serialField.setBounds (centreX - 230, serialY, 340, 44);
        im.activateButton.setBounds (centreX + 122, serialY, 108, 44);
        im.licenceMessage.setBounds (centreX - 320, serialY + 52, 640, 22);
        im.licenceMessage.setJustificationType (
            juce::Justification::centred);
    }
    else
    {
        auto footer = body.removeFromBottom (56);
        if (expired)
        {
            auto banner = body.removeFromBottom (44);
            im.bannerBuy.setBounds (banner.getRight() - 128,
                                    banner.getY() + 6, 112, 32);
            im.bannerSerial.setBounds (banner.getRight() - 252,
                                       banner.getY() + 6, 112, 32);
        }

        im.railViewport.setBounds (body.removeFromLeft (200));
        im.rail.setSize (200, juce::jmax (body.getHeight(),
                                          im.rail.totalHeight()));

        auto main = body.reduced (16, 12);
        im.search.setBounds (main.removeFromTop (44));
        main.removeFromTop (10);
        // Filter chips wrap to a second row at narrow window widths.
        const bool wrap = main.getWidth() < 720;
        auto filterArea = main.removeFromTop (wrap ? 80 : 36);
        int fx = filterArea.getX();
        int fy = filterArea.getY();
        auto placeChip = [&] (juce::Component& c, int w) {
            if (fx + w > filterArea.getRight() && fx > filterArea.getX())
            {
                fx = filterArea.getX();
                fy += 44;
            }
            c.setBounds (fx, fy, w, 36);
            fx += w + 8;
        };
        placeChip (im.typeAll, 56);
        placeChip (im.typeLoops, 84);
        placeChip (im.typeOneShots, 96);
        placeChip (im.ratingChip, 96);
        placeChip (im.favouritesChip, 104);
        placeChip (im.tagChip, 76);
        placeChip (im.bpmChip, 76);
        placeChip (im.keyChip, 64);
        main.removeFromTop (8);
        im.resultCount.setBounds (main.removeFromBottom (20));
        im.list.setBounds (main);

        // Footer: play, name, progress, loop, sync, volume.
        auto f = footer.reduced (16, 10);
        im.footerPlay.setBounds (f.removeFromLeft (64).withHeight (36));
        f.removeFromLeft (12);
        im.footerName.setBounds (f.removeFromLeft (190));
        f.removeFromLeft (8);
        im.volume.setBounds (f.removeFromRight (110));
        f.removeFromRight (12);
        im.syncChip.setBounds (f.removeFromRight (104).withHeight (36));
        f.removeFromRight (8);
        im.loopChip.setBounds (f.removeFromRight (76).withHeight (36));
        f.removeFromRight (16);
        im.progress.setBounds (f);
    }

    // Licence panel.
    bool panel = im.licencePanelOpen;
    for (auto* c : { &im.panelActivate, &im.panelDeactivate, &im.panelBuy,
                     &im.panelClose })
        c->setVisible (panel);
    im.panelSerialField.setVisible (panel);
    im.panelStatus.setVisible (panel);
    im.panelMessage.setVisible (panel);
    if (panel)
    {
        auto p = juce::Rectangle<int> (440, 300)
                     .withCentre (getLocalBounds().getCentre())
                     .reduced (28, 20);
        p.removeFromTop (40);
        im.panelStatus.setBounds (p.removeFromTop (24));
        p.removeFromTop (14);
        auto serialRow = p.removeFromTop (44);
        im.panelActivate.setBounds (serialRow.removeFromRight (108));
        serialRow.removeFromRight (10);
        im.panelSerialField.setBounds (serialRow);
        p.removeFromTop (10);
        im.panelMessage.setBounds (p.removeFromTop (22));
        auto buttons = p.removeFromBottom (38);
        im.panelClose.setBounds (buttons.removeFromRight (84));
        buttons.removeFromRight (10);
        im.panelBuy.setBounds (buttons.removeFromRight (150));
        buttons.removeFromRight (10);
        im.panelDeactivate.setBounds (buttons.removeFromLeft (116));
    }
}

//==============================================================================
void NoiseEditor::refreshLibrary()
{
    impl->data = proc.library.data();
    rebuildRail();
    applyFilters (true);
    resized();
    repaint();
}

void NoiseEditor::rebuildRail()
{
    auto& im = *impl;
    im.rail.items.clear();
    if (im.data == nullptr)
        return;

    int favourites = 0;
    for (auto& s : im.data->samples)
        if (s.favourite)
            ++favourites;

    im.rail.items.push_back ({ "", "Library", -1, false });
    im.rail.items.push_back ({ "all", "All samples",
                               (int) im.data->samples.size(), false });
    im.rail.items.push_back ({ "favourites", "Favourites", favourites, false });
    im.rail.items.push_back ({ "recent", "Recently added", -1, false });

    if (! im.data->collections.empty())
    {
        im.rail.items.push_back ({ "", "Collections", -1, false });
        for (auto& c : im.data->collections)
            im.rail.items.push_back ({ "collection:" + c.id, c.name,
                                       c.isSmart() ? -1
                                                   : c.sampleIds.size(),
                                       c.isSmart() });
    }
    if (! im.data->packs.empty())
    {
        im.rail.items.push_back ({ "", "Packs", -1, false });
        std::map<juce::String, int> counts;
        for (auto& s : im.data->samples)
            if (s.packId.isNotEmpty())
                counts[s.packId]++;
        for (auto& p : im.data->packs)
            im.rail.items.push_back ({ "pack:" + p.id, p.name,
                                       counts[p.id], false });
    }
    im.rail.selectedRail = proc.ui.filters.rail;
    im.rail.setSize (200, juce::jmax (im.railViewport.getHeight(),
                                      im.rail.totalHeight()));
    im.rail.repaint();
}

void NoiseEditor::applyFilters (bool keepSelection)
{
    auto& im = *impl;
    if (im.data == nullptr)
        return;
    im.visible = noise::Library::applyFilters (*im.data, proc.ui.filters);
    im.list.updateContent();

    im.resultCount.setText (
        juce::String ((int) im.visible.size()) + " of "
            + juce::String ((int) im.data->samples.size()) + " samples",
        juce::dontSendNotification);

    if (keepSelection && proc.ui.selectedSampleId.isNotEmpty())
    {
        for (int row = 0; row < (int) im.visible.size(); ++row)
            if (im.data->samples[(size_t) im.visible[(size_t) row]].id
                == proc.ui.selectedSampleId)
            {
                im.list.selectRow (row, true, true);
                break;
            }
    }
    im.list.repaint();
    repaint();
}

void NoiseEditor::refreshFilterChips()
{
    auto& im = *impl;
    auto& f = proc.ui.filters;
    im.typeAll.setToggleState (f.type == "all", juce::dontSendNotification);
    im.typeLoops.setToggleState (f.type == "loop",
                                 juce::dontSendNotification);
    im.typeOneShots.setToggleState (f.type == "one-shot",
                                    juce::dontSendNotification);
    im.ratingChip.setButtonText (f.minRating == 0 ? "Any rating"
                                 : f.minRating >= 5 ? "5 stars"
                                 : juce::String (f.minRating) + " stars +");
    im.ratingChip.setToggleState (f.minRating > 0,
                                  juce::dontSendNotification);
    im.favouritesChip.setToggleState (f.favouritesOnly,
                                      juce::dontSendNotification);

    if (f.minBpm < 0 && f.maxBpm < 0)
        im.bpmChip.setButtonText ("BPM");
    else if (f.maxBpm < 0)
        im.bpmChip.setButtonText (juce::String ((int) f.minBpm) + "+ BPM");
    else if (f.minBpm < 0)
        im.bpmChip.setButtonText ("< " + juce::String ((int) f.maxBpm)
                                  + " BPM");
    else
        im.bpmChip.setButtonText (juce::String ((int) f.minBpm) + "-"
                                  + juce::String ((int) f.maxBpm) + " BPM");
    im.bpmChip.setToggleState (f.minBpm >= 0 || f.maxBpm >= 0,
                               juce::dontSendNotification);

    im.keyChip.setButtonText (f.key.isEmpty() ? "Key" : f.key);
    im.keyChip.setToggleState (f.key.isNotEmpty(),
                               juce::dontSendNotification);
    im.tagChip.setButtonText (f.tag.isEmpty() ? "Tag" : f.tag);
    im.tagChip.setToggleState (f.tag.isNotEmpty(),
                               juce::dontSendNotification);
    repaint();
}

namespace
{
juce::PopupMenu makeMenu (NoiseEditor& editor)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&editor.getLookAndFeel());
    return menu;
}
} // namespace

void NoiseEditor::showBpmMenu()
{
    struct Range { const char* label; double lo, hi; };
    static const Range ranges[] = {
        { "Any BPM", -1, -1 },   { "Under 100", -1, 99 },
        { "100 - 119", 100, 119 }, { "120 - 129", 120, 129 },
        { "130 - 139", 130, 139 }, { "140+", 140, -1 },
    };
    auto menu = makeMenu (*this);
    for (int i = 0; i < 6; ++i)
        menu.addItem (i + 1, ranges[i].label, true,
                      proc.ui.filters.minBpm == ranges[i].lo
                          && proc.ui.filters.maxBpm == ranges[i].hi);
    juce::Component::SafePointer<NoiseEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (&impl->bpmChip),
                        [safe] (int result) {
        if (safe == nullptr || result <= 0)
            return;
        safe->proc.ui.filters.minBpm = ranges[result - 1].lo;
        safe->proc.ui.filters.maxBpm = ranges[result - 1].hi;
        safe->refreshFilterChips();
        safe->applyFilters (true);
    });
}

void NoiseEditor::showKeyMenu()
{
    std::map<juce::String, int> counts;
    if (impl->data != nullptr)
        for (auto& s : impl->data->samples)
            if (s.musicalKey.isNotEmpty())
                counts[s.musicalKey]++;

    auto menu = makeMenu (*this);
    menu.addItem (1, "Any key", true, proc.ui.filters.key.isEmpty());
    juce::StringArray keys;
    int id = 2;
    for (auto& [key, count] : counts)
    {
        keys.add (key);
        menu.addItem (id++, key + "  (" + juce::String (count) + ")", true,
                      proc.ui.filters.key == key);
    }
    juce::Component::SafePointer<NoiseEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (&impl->keyChip),
                        [safe, keys] (int result) {
        if (safe == nullptr || result <= 0)
            return;
        safe->proc.ui.filters.key =
            result == 1 ? juce::String() : keys[result - 2];
        safe->refreshFilterChips();
        safe->applyFilters (true);
    });
}

void NoiseEditor::showTagMenu()
{
    std::map<juce::String, int> counts;
    if (impl->data != nullptr)
        for (auto& s : impl->data->samples)
            for (auto& tag : s.tags)
                counts[tag]++;

    std::vector<std::pair<juce::String, int>> sorted (counts.begin(),
                                                      counts.end());
    std::sort (sorted.begin(), sorted.end(),
               [] (auto& a, auto& b) { return a.second > b.second; });
    if (sorted.size() > 40)
        sorted.resize (40);
    std::sort (sorted.begin(), sorted.end(),
               [] (auto& a, auto& b) { return a.first < b.first; });

    auto menu = makeMenu (*this);
    menu.addItem (1, "Any tag", true, proc.ui.filters.tag.isEmpty());
    juce::StringArray tags;
    int id = 2;
    for (auto& [tag, count] : sorted)
    {
        tags.add (tag);
        menu.addItem (id++, tag + "  (" + juce::String (count) + ")", true,
                      proc.ui.filters.tag == tag);
    }
    juce::Component::SafePointer<NoiseEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (&impl->tagChip),
                        [safe, tags] (int result) {
        if (safe == nullptr || result <= 0)
            return;
        safe->proc.ui.filters.tag =
            result == 1 ? juce::String() : tags[result - 2];
        safe->refreshFilterChips();
        safe->applyFilters (true);
    });
}

//==============================================================================
const noise::Sample* NoiseEditor::sampleForRow (int row) const
{
    if (impl->data == nullptr || row < 0
        || row >= (int) impl->visible.size())
        return nullptr;
    return &impl->data->samples[(size_t) impl->visible[(size_t) row]];
}

int NoiseEditor::getNumRows()
{
    return (int) impl->visible.size();
}

void NoiseEditor::paintListBoxItem (int, juce::Graphics&, int, int, bool)
{
    // Rows are custom components (refreshComponentForRow).
}

juce::Component* NoiseEditor::refreshComponentForRow (int row, bool selected,
                                                      juce::Component* existing)
{
    auto* rowComp = dynamic_cast<SampleRow*> (existing);
    if (rowComp == nullptr)
        rowComp = new SampleRow();
    rowComp->editor = this;
    rowComp->row = row;
    rowComp->selected = selected;
    rowComp->sample = sampleForRow (row);
    rowComp->packName = (impl->data != nullptr && rowComp->sample != nullptr)
                            ? impl->data->packName (*rowComp->sample)
                            : juce::String();
    rowComp->canUse = proc.licence->canUse();
    rowComp->repaint();
    return rowComp;
}

void NoiseEditor::selectedRowsChanged (int lastRowSelected)
{
    if (auto* s = sampleForRow (lastRowSelected))
        proc.ui.selectedSampleId = s->id;
    impl->list.repaint();
}

void NoiseEditor::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    auditionRow (row);
}

bool NoiseEditor::isRowPlaying (int row) const
{
    auto* s = sampleForRow (row);
    return s != nullptr && proc.audition.isPlaying()
           && impl->playingSampleId == s->id;
}

double NoiseEditor::playingFraction() const
{
    return proc.audition.positionFraction();
}

void NoiseEditor::setMessage (const juce::String& text)
{
    impl->message = text;
    repaint();
}

//==============================================================================
void NoiseEditor::auditionRow (int row)
{
    auto* s = sampleForRow (row);
    if (s == nullptr)
        return;

    if (! proc.licence->canUse())
    {
        setMessage ("Trial expired - activate to audition and drag samples.");
        return;
    }
    if (s->missing)
    {
        setMessage ("That file is missing from disk - reconnect the drive "
                    "or rescan in the noise desktop app.");
        return;
    }

    if (impl->currentSampleId == s->id && proc.audition.hasFile())
    {
        if (proc.audition.isPlaying())
            proc.audition.pause();
        else
            proc.audition.play();
    }
    else
    {
        auto result = proc.audition.load (juce::File (s->path), s->bpm,
                                          s->loudnessDb);
        if (result == noise::AuditionPlayer::LoadResult::previewUnavailable)
        {
            impl->currentSampleId = s->id;
            impl->playingSampleId = {};
            impl->footerName.setText (s->name, juce::dontSendNotification);
            setMessage ("Preview unavailable for M4A/AAC in the plugin - "
                        "dragging the file into your DAW still works.");
            impl->list.repaint();
            return;
        }
        if (result == noise::AuditionPlayer::LoadResult::failed)
        {
            setMessage ("Could not preview " + s->name + ".");
            return;
        }
        impl->currentSampleId = s->id;
        proc.audition.setLooping (proc.ui.loop);
        proc.audition.setSyncToHost (proc.ui.sync);
        proc.audition.setVolume (proc.ui.volume);
        proc.audition.play();
        setMessage ({});
    }

    impl->playingSampleId = s->id;
    impl->footerName.setText (s->name, juce::dontSendNotification);
    impl->list.repaint();
}

void NoiseEditor::toggleAudition()
{
    if (proc.audition.isPlaying())
    {
        proc.audition.pause();
        impl->list.repaint();
        return;
    }
    if (impl->currentSampleId.isNotEmpty() && proc.audition.hasFile()
        && proc.licence->canUse())
    {
        proc.audition.play();
        impl->list.repaint();
        return;
    }
    auto selected = impl->list.getSelectedRow();
    if (selected >= 0)
        auditionRow (selected);
    else if (! impl->visible.empty())
        auditionRow (0);
}

void NoiseEditor::rowMouseDown (int row, const juce::MouseEvent& e,
                                bool onPlayButton)
{
    impl->dragStarted = false;
    impl->dragStart = e.getScreenPosition();

    if (onPlayButton)
    {
        impl->list.selectRow (row, true, false);
        auditionRow (row);
        return;
    }

    // Keep an existing multi-selection intact when grabbing one of its
    // rows to drag; otherwise apply normal modifier-key selection.
    if (! impl->list.isRowSelected (row)
        || e.mods.isCommandDown() || e.mods.isCtrlDown()
        || e.mods.isShiftDown())
        impl->list.selectRowsBasedOnModifierKeys (row, e.mods, true);
    if (auto* s = sampleForRow (row))
        proc.ui.selectedSampleId = s->id;
    impl->list.repaint();
}

void NoiseEditor::rowMouseDrag (int row, const juce::MouseEvent& e)
{
    if (impl->dragStarted)
        return;
    if (e.getScreenPosition().getDistanceFrom (impl->dragStart) < 6)
        return;   // below threshold: still a click, audition stays usable
    impl->dragStarted = true;

    if (! proc.licence->canUse())
    {
        setMessage ("Trial expired - activate to audition and drag samples.");
        return;
    }

    juce::StringArray files;
    auto selectedRows = impl->list.getSelectedRows();
    if (selectedRows.isEmpty())
        selectedRows.addRange ({ row, row + 1 });
    for (int i = 0; i < selectedRows.getNumRanges(); ++i)
        for (int r = selectedRows.getRange (i).getStart();
             r < selectedRows.getRange (i).getEnd(); ++r)
            if (auto* s = sampleForRow (r))
                if (! s->missing)
                    files.add (s->path);

    if (files.isEmpty())
    {
        setMessage ("Missing files cannot be dragged - reconnect the drive "
                    "or rescan in the noise desktop app.");
        return;
    }

    // Drag the original files; the DAW copies/references them as usual.
    performExternalDragDropOfFiles (files, false, this);
}

void NoiseEditor::rowDoubleClicked (int row)
{
    auditionRow (row);
}

//==============================================================================
void NoiseEditor::refreshLicenceUi()
{
    impl->licenceChip.setButtonText (proc.licence->statusText());
    resized();
    repaint();
}

void NoiseEditor::refreshLicencePanel()
{
    auto& im = *impl;
    if (proc.licence->hasSerial())
        im.panelStatus.setText (
            proc.licence->statusText() + "  ·  serial "
                + proc.licence->maskedSerial(),
            juce::dontSendNotification);
    else
        im.panelStatus.setText (proc.licence->statusText()
                                    + "  ·  same serial as the desktop app",
                                juce::dontSendNotification);
    im.panelDeactivate.setVisible (im.licencePanelOpen
                                   && proc.licence->hasSerial());
}

void NoiseEditor::activateSerial (const juce::String& serial,
                                  juce::Label& message)
{
    if (serial.trim().isEmpty())
    {
        message.setText ("Enter your serial key first.",
                         juce::dontSendNotification);
        return;
    }
    message.setText ("Activating...", juce::dontSendNotification);
    juce::Component::SafePointer<NoiseEditor> safe (this);
    juce::Component::SafePointer<juce::Label> safeMessage (&message);
    proc.licence->activate (serial,
                            [safe, safeMessage] (bool ok,
                                                 juce::String text) {
        if (safe == nullptr)
            return;
        if (safeMessage != nullptr)
            safeMessage->setText (ok ? "Activated - enjoy noise."
                                     : text,
                                  juce::dontSendNotification);
        safe->refreshLicenceUi();
        safe->refreshLicencePanel();
        safe->impl->list.repaint();
    });
}

void NoiseEditor::deactivateLicence()
{
    impl->panelMessage.setText ("Deactivating...",
                                juce::dontSendNotification);
    juce::Component::SafePointer<NoiseEditor> safe (this);
    proc.licence->deactivate ([safe] (bool ok, juce::String text) {
        if (safe == nullptr)
            return;
        safe->impl->panelMessage.setText (
            ok ? "Deactivated on this computer." : text,
            juce::dontSendNotification);
        safe->refreshLicenceUi();
        safe->refreshLicencePanel();
    });
}

//==============================================================================
void NoiseEditor::textEditorTextChanged (juce::TextEditor& editor)
{
    if (&editor == &impl->search)
    {
        proc.ui.filters.search = editor.getText();
        applyFilters (false);
    }
}

void NoiseEditor::sliderValueChanged (juce::Slider* slider)
{
    if (slider == &impl->volume)
    {
        proc.ui.volume = (float) slider->getValue();
        proc.audition.setVolume (proc.ui.volume);
    }
}

bool NoiseEditor::keyPressed (const juce::KeyPress& key)
{
    if (impl->licencePanelOpen && key == juce::KeyPress::escapeKey)
    {
        impl->licencePanelOpen = false;
        resized();
        repaint();
        return true;
    }
    if (! proc.library.hasLibrary())
        return false;

    if (key == juce::KeyPress::spaceKey
        && ! impl->search.hasKeyboardFocus (true)
        && ! impl->serialField.hasKeyboardFocus (true)
        && ! impl->panelSerialField.hasKeyboardFocus (true))
    {
        toggleAudition();
        return true;
    }

    if (key == juce::KeyPress::downKey || key == juce::KeyPress::upKey)
    {
        auto current = impl->list.getSelectedRow();
        auto next = juce::jlimit (0, juce::jmax (0, getNumRows() - 1),
                                  current
                                      + (key == juce::KeyPress::downKey
                                             ? 1 : -1));
        if (getNumRows() > 0)
        {
            impl->list.selectRow (next, true, true);
            if (auto* s = sampleForRow (next))
                proc.ui.selectedSampleId = s->id;
        }
        return true;
    }

    // Type-to-search.
    auto character = key.getTextCharacter();
    if (character >= ' ' && character != 127
        && ! impl->search.hasKeyboardFocus (true)
        && ! key.getModifiers().isCommandDown()
        && ! key.getModifiers().isCtrlDown())
    {
        impl->search.grabKeyboardFocus();
        impl->search.insertTextAtCaret (juce::String::charToString (character));
        return true;
    }
    return false;
}

void NoiseEditor::focusGained (juce::Component::FocusChangeType)
{
    proc.library.reloadIfChanged();
}

void NoiseEditor::mouseDown (const juce::MouseEvent& e)
{
    if (impl->licencePanelOpen)
    {
        auto panel = juce::Rectangle<int> (440, 300)
                         .withCentre (getLocalBounds().getCentre());
        if (! panel.contains (e.getPosition()))
        {
            impl->licencePanelOpen = false;
            resized();
            repaint();
        }
    }
}

void NoiseEditor::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &proc.library)
        refreshLibrary();
    else if (source == proc.licence.get())
    {
        refreshLicenceUi();
        refreshLicencePanel();
        impl->list.repaint();
    }
}

void NoiseEditor::timerCallback()
{
    auto& im = *impl;
    ++im.tick;

    auto bpm = proc.hostBpm.load();
    im.tempoChip.setButtonText (bpm > 0
                                    ? "Host tempo "
                                          + juce::String (
                                                juce::roundToInt (bpm))
                                          + " BPM"
                                    : "Host tempo -- BPM");

    im.footerPlay.setButtonText (proc.audition.isPlaying() ? "Pause" : "Play");
    im.footerPlay.setToggleState (proc.audition.isPlaying(),
                                  juce::dontSendNotification);
    im.progress.fraction = proc.audition.positionFraction();
    im.progress.repaint();
    if (proc.audition.isPlaying())
        im.list.repaint();

    // Reload on mtime change (~1s) and pick up a library that appears
    // after the desktop app is set up; licence status can tick over
    // (trial day boundary) while the editor is open.
    if (im.tick % 8 == 0)
    {
        proc.library.reloadIfChanged();
        refreshLicenceUi();
    }
}
