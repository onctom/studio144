/*
    Off-screen renderer for the Studio144 interface. It builds a realistic session
    in a headless engine (synthetic takes, scanned VST3 plug-ins when available)
    and writes a PNG of the full 1500 x 900 control surface.

    Usage: Studio144Preview [--out <file.png>] [--scale <1|2>] [--no-plugins]
*/

#include <juce_gui_extra/juce_gui_extra.h>

#include "Engine/AudioEngine.h"
#include "UI/MainPanel.h"
#include "UI/Theme.h"

using namespace studio144;

namespace
{
bool loadFirstMatchingPlugin (AudioEngine& engine, int slotId, const juce::String& name)
{
    const auto types = engine.getAvailablePlugins();
    for (const auto& description : types)
    {
        if (description.name.equalsIgnoreCase (name) || description.name.containsIgnoreCase (name))
        {
            juce::String error;
            if (engine.loadPluginAt (slotId, description, error))
                return true;
        }
    }
    return false;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    juce::String outPath = "Docs/screenshot.png";
    double scale = 2.0;
    bool loadPlugins = true;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        if (arg == "--out" && i + 1 < argc)
            outPath = argv[++i];
        else if (arg == "--scale" && i + 1 < argc)
            scale = juce::jlimit (0.5, 4.0, juce::String (argv[++i]).getDoubleValue());
        else if (arg == "--no-plugins")
            loadPlugins = false;
    }

    const auto outFile = juce::File::isAbsolutePath (outPath)
                             ? juce::File (outPath)
                             : juce::File::getCurrentWorkingDirectory().getChildFile (outPath);

    const auto tempRoot = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("studio144-preview-" + juce::String (juce::Time::currentTimeMillis()));
    tempRoot.createDirectory();

    bool rendered = false;
    {
        AudioEngine engine (false, false);

        if (loadPlugins)
            engine.scanPluginsBlocking();

        juce::String error;
        if (! engine.createProjectInFolder ("Night Drive Demos", tempRoot, error))
            std::fprintf (stderr, "Preview: could not create demo project: %s\n", error.toRawUTF8());

        engine.prepareDsp (48000.0, 256, 4, 2);
        engine.setBpm (104.0);

        // Arrangement: three recorded tape takes and one MIDI arrangement.
        engine.installSyntheticAudioClip (0, 26.0, 98.0, 0.56);
        engine.installSyntheticAudioClip (1, 22.5, 146.83, 0.46);
        engine.installSyntheticAudioClip (2, 17.5, 196.0, 0.50);
        engine.installSyntheticMidiClip (3, 19.0);

        engine.setTrackInputRouting (0, InputRouting::input1);
        engine.setTrackInputRouting (1, InputRouting::input2);
        engine.setTrackInputRouting (2, InputRouting::stereo34);
        engine.setTrackMode (3, TrackMode::midi);
        engine.setTrackMidiChannel (3, 1);

        engine.setTrackGain (0, 0.82);
        engine.setTrackGain (1, 0.72);
        engine.setTrackGain (2, 0.68);
        engine.setTrackGain (3, 0.78);

        engine.setTrackPan (0, -0.28f);
        engine.setTrackPan (1, 0.22f);
        engine.setTrackPan (2, 0.38f);
        engine.setTrackPan (3, -0.18f);

        engine.setTrackTrim (0, 1.00f);
        engine.setTrackTrim (1, 1.12f);
        engine.setTrackTrim (2, 0.92f);
        engine.setTrackTrim (3, 1.05f);

        engine.setTrackLowDb (0, 2.5f);
        engine.setTrackLowDb (1, -1.5f);
        engine.setTrackLowDb (2, 1.5f);
        engine.setTrackLowDb (3, 0.0f);

        engine.setTrackHighDb (0, 1.5f);
        engine.setTrackHighDb (1, 2.5f);
        engine.setTrackHighDb (2, -2.0f);
        engine.setTrackHighDb (3, 3.0f);

        engine.setTrackAuxSend (0, 0.12f);
        engine.setTrackAuxSend (1, 0.0f);
        engine.setTrackAuxSend (2, 0.45f);
        engine.setTrackAuxSend (3, 0.22f);

        engine.setTrackArmed (0, true);
        engine.setTrackArmed (1, false);
        engine.setTrackArmed (2, false);
        engine.setTrackArmed (3, true);

        engine.setAuxReturnGain (0.76f);
        engine.setMasterGain (0.82);

        // Host real plug-ins when the machine has them installed.
        const bool loadedSmallStone = loadFirstMatchingPlugin (engine, trackSlotId (0, 0), "SmallStone");
        const bool loadedTremolo = loadFirstMatchingPlugin (engine, trackSlotId (1, 0), "Tremolo");
        loadFirstMatchingPlugin (engine, trackSlotId (2, 0), "SmallStone");
        loadFirstMatchingPlugin (engine, trackSlotId (3, 0), "BeatIt");
        loadFirstMatchingPlugin (engine, sendReturnSlotId (0), "Tremolo");
        const bool loadedMaster = loadFirstMatchingPlugin (engine, masterSlotId (0), "SmallStone");
        if (loadedSmallStone && loadedTremolo && loadedMaster)
            engine.toggleBypass (trackSlotId (2, 0));

        if (! engine.saveProject (error))
            std::fprintf (stderr, "Preview: could not save demo project: %s\n", error.toRawUTF8());

        engine.setPreviewMeters (0.64f, 0.50f, 0.56f, 0.40f, 0.34f, 0.84f, 0.78f);
        engine.setPreviewTransport (18.42, TransportMode::playing);

        MainPanel panel (engine);
        panel.setSize (MainPanel::kCanvasWidth, MainPanel::kCanvasHeight);

        for (int i = 0; i < 16; ++i)
            panel.refreshFromEngine();
        panel.syncControlsFromEngine();

        panel.setStatusMessage (juce::String::fromUTF8("Session saved  \xC2\xB7  ") + engine.getProjectFile().getFullPathName()
                                + juce::String::fromUTF8("  \xC2\xB7  4 tracks, 3 tape takes and 1 MIDI arrangement."));
        panel.setAlert (juce::String::fromUTF8("READY  \xC2\xB7  PRESS SPACE TO PLAY"), false, 600000);

        const int pixelW = static_cast<int> (std::lround (MainPanel::kCanvasWidth * scale));
        const int pixelH = static_cast<int> (std::lround (MainPanel::kCanvasHeight * scale));
        juce::Image image (juce::Image::ARGB, pixelW, pixelH, true);

        {
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (static_cast<float> (scale)));
            panel.paintEntireComponent (g, true);
        }

        outFile.getParentDirectory().createDirectory();
        outFile.deleteFile();
        juce::FileOutputStream stream (outFile);
        if (stream.openedOk())
        {
            juce::PNGImageFormat png;
            rendered = png.writeImageToStream (image, stream);
        }

        if (rendered)
            std::printf ("Preview rendered: %s (%d x %d), %d plug-in(s) loaded\n",
                         outFile.getFullPathName().toRawUTF8(), pixelW, pixelH,
                         loadedSmallStone ? (loadedTremolo ? (loadedMaster ? 6 : 5) : 2) : 0);
        else
            std::fprintf (stderr, "Preview: failed to write %s\n", outFile.getFullPathName().toRawUTF8());
    }

    tempRoot.deleteRecursively();
    return rendered ? 0 : 1;
}
