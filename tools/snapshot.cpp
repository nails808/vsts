// Headless editor snapshot: renders one plugin's editor to a PNG.
// Usage: DjddSnapshot<Plugin> <output.png> [scale]
// Built only with -DDJDD_SNAPSHOT_TOOLS=ON (see CMakeLists.txt).
#include <cstdio>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char* argv[])
{
    if (argc < 2)
        return 2;

    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> processor (createPluginFilter());
    processor->prepareToPlay (48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor->createEditor());
    if (editor == nullptr)
        return 3;

    editor->setVisible (true);
    {
        const auto t = editor->getTransform();
        printf ("editor design %dx%d transform scale %.3f window %dx%d\n",
                editor->getWidth(), editor->getHeight(),
                t.getScaleFactor(),
                juce::roundToInt (editor->getWidth() * t.getScaleFactor()),
                juce::roundToInt (editor->getHeight() * t.getScaleFactor()));
    }
    // Let timers/layout settle, then paint at 2x for crisp mockups.
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

    const float scale = argc > 2 ? (float) atof (argv[2]) : 2.0f;
    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);

    juce::File out = juce::File (juce::String (argv[1]));
    out.deleteFile();
    juce::FileOutputStream stream (out);
    if (! stream.openedOk())
        return 4;
    juce::PNGImageFormat png;
    return png.writeImageToStream (image, stream) ? 0 : 5;
}
