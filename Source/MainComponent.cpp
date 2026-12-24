#include "MainComponent.h"
#include "UI/Dialogs.h"
#include "UI/PluginBrowserPanel.h"

namespace studio144
{
namespace
{
juce::String slotLocationName (int slotId)
{
    if (slotId >= 0 && slotId < kSendReturnBase)
        return "TRACK " + juce::String (slotId / kInsertSlots + 1) + juce::String::fromUTF8("  \xC2\xB7  INSERT ") + juce::String (slotId % kInsertSlots + 1);
    if (slotId >= kSendReturnBase && slotId < kMasterBase)
        return juce::String::fromUTF8("SEND / RETURN  \xC2\xB7  INSERT ") + juce::String (slotId - kSendReturnBase + 1);
    if (slotId >= kMasterBase && slotId < kTotalSlots)
        return juce::String::fromUTF8("MASTER  \xC2\xB7  INSERT ") + juce::String (slotId - kMasterBase + 1);
    return "INSERT";
}

/** DocumentWindow hosting one plug-in editor using the vintage title bar. */
class PluginEditorWindow final : public juce::DocumentWindow
{
public:
    PluginEditorWindow (const juce::String& title, juce::AudioProcessorEditor* editor,
                        StudioLookAndFeel& laf, int slot, std::function<void (int)> onClose)
        : juce::DocumentWindow (title, juce::Colour (0xff1b1917), juce::DocumentWindow::closeButton, true),
          slotId (slot), closeCallback (std::move (onClose))
    {
        setLookAndFeel (&laf);
        setUsingNativeTitleBar (false);
        setContentOwned (editor, true);
        setResizable (true, true);
        setResizeLimits (160, 100, 4096, 3072);
        setAlwaysOnTop (false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    ~PluginEditorWindow() override
    {
        setLookAndFeel (nullptr);
    }

    void closeButtonPressed() override
    {
        // The callback removes this window from its owner's list (deleting this).
        if (closeCallback != nullptr)
            closeCallback (slotId);
    }

    int getSlotId() const noexcept { return slotId; }

private:
    int slotId;
    std::function<void (int)> closeCallback;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditorWindow)
};

juce::File defaultProjectsParentFolder()
{
    auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    if (docs.isDirectory())
        return docs.getChildFile ("Studio144 Projects");
    auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    return home.getChildFile ("Studio144 Projects");
}

juce::String formatEditTime (double seconds)
{
    seconds = juce::jmax (0.0, seconds);
    const int mins = static_cast<int> (seconds / 60.0);
    const double secs = seconds - static_cast<double> (mins) * 60.0;
    return juce::String (mins) + ":" + juce::String (secs, 1).paddedLeft ('0', 4);
}
} // namespace

//==============================================================================
MainComponent::MainComponent()
    : engine (true, true),
      panel (engine)
{
    setLookAndFeel (&lookAndFeel);
    setWantsKeyboardFocus (true);

    engine.setSlotChangeCallback ([this] (int slotId) { closePluginEditor (slotId); });
    engine.addChangeListener (this);

    addAndMakeVisible (panel);

    panel.onNewProject = [this] { confirmDiscardIfDirty ([this] { showNewProjectDialog(); }); };
    panel.onOpenProject = [this] { confirmDiscardIfDirty ([this] { showOpenProjectDialog(); }); };
    panel.onSaveProject = [this] { saveProjectInteractive(); };
    panel.onExportMix = [this] { showExportDialog(); };
    panel.onOpenSettings = [this] { showSettingsDialog(); };
    panel.onOpenPluginBrowser = [this] (int slotId) { showPluginBrowser (slotId); };
    panel.onOpenPluginEditor = [this] (int slotId) { openPluginEditor (slotId); };
    panel.onClearTrack = [this] (int track) { requestClearTrack (track); };
    panel.onClearRange = [this] (int track, double startSeconds, double endSeconds)
    {
        requestClearRange (track, startSeconds, endSeconds);
    };

    tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 650);

    setSize (MainPanel::kCanvasWidth, MainPanel::kCanvasHeight);

    if (engine.getAvailablePlugins().isEmpty() && ! engine.isPluginScanRunning())
        engine.startPluginScan();

    panel.syncControlsFromEngine();
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    exportInProgress = false;
    engine.removeChangeListener (this);
    engine.setSlotChangeCallback (nullptr);
    closeAllPluginEditors();
    engine.saveAudioSettings();
    engine.savePluginListToSettings();
    setLookAndFeel (nullptr);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
}

void MainComponent::resized()
{
    // Scale the fixed 1500 x 900 control surface uniformly inside the window.
    const float scale = juce::jmin (static_cast<float> (getWidth()) / static_cast<float> (MainPanel::kCanvasWidth),
                                    static_cast<float> (getHeight()) / static_cast<float> (MainPanel::kCanvasHeight));
    panel.setTransform (juce::AffineTransform::scale (scale));
    panel.setBounds (0, 0, MainPanel::kCanvasWidth, MainPanel::kCanvasHeight);
}

void MainComponent::timerCallback()
{
    engine.finalizeIfNeeded();
    engine.pollPluginScanResults();

    const float progress = exportInProgress ? engine.getExportProgress() : -1.0f;
    if (std::abs (progress - lastShownExportProgress) > 0.002f || (progress < 0.0f && lastShownExportProgress >= 0.0f))
    {
        lastShownExportProgress = progress;
        panel.setExportProgress (progress);
    }

    panel.refreshFromEngine();
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source != &engine)
        return;

    // A project was loaded/saved or a plug-in scan merged new types.
    panel.refreshFromEngine();
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const bool command = mods.isCommandDown() || mods.isCtrlDown();

    if (command && key.getKeyCode() == 'S')
    {
        saveProjectInteractive();
        return true;
    }
    if (command && key.getKeyCode() == 'O')
    {
        confirmDiscardIfDirty ([this] { showOpenProjectDialog(); });
        return true;
    }
    if (command && key.getKeyCode() == 'N')
    {
        confirmDiscardIfDirty ([this] { showNewProjectDialog(); });
        return true;
    }
    if (command && key.getKeyCode() == 'E')
    {
        showExportDialog();
        return true;
    }

    if (mods.isAnyModifierKeyDown())
        return false;

    if (key == juce::KeyPress::escapeKey)
    {
        double start = 0.0, end = 0.0;
        if (panel.getTimelineSelection (start, end))
        {
            panel.clearTimelineSelection();
            panel.setStatusMessage ("Range selection cleared.");
            return true;
        }
        return false;
    }
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        double start = 0.0, end = 0.0;
        if (panel.getTimelineSelection (start, end))
        {
            panel.triggerClearSelectedRange();
            return true;
        }
        return false;
    }
    if (key == juce::KeyPress::spaceKey)
    {
        const auto mode = engine.getTransportMode();
        if (mode == TransportMode::stopped)
            engine.requestPlay();
        else
            engine.requestStop();
        return true;
    }
    if (key.getKeyCode() == 'R' || key.getKeyCode() == 'r')
    {
        panel.triggerRecord();
        return true;
    }
    if (key == juce::KeyPress::homeKey)
    {
        engine.requestRtz();
        return true;
    }
    return false;
}

//==============================================================================
// Drag-and-drop audio / MIDI import
bool MainComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& path : files)
        if (AudioEngine::isSupportedImportFile (juce::File (path)))
            return true;
    return false;
}

void MainComponent::updateDropHighlight (const juce::StringArray& files, int x, int y)
{
    int supportedCount = 0;
    for (const auto& path : files)
        if (AudioEngine::isSupportedImportFile (juce::File (path)))
            ++supportedCount;

    if (supportedCount == 0)
    {
        clearDropHighlight();
        return;
    }

    const auto panelPoint = panel.getLocalPoint (this, juce::Point<int> (x, y)).toFloat();
    const int track = panel.getTrackAtPointForDrop (panelPoint);
    const auto dot = juce::String::fromUTF8 ("  \xC2\xB7  ");
    const auto countText = juce::String (supportedCount) + (supportedCount == 1 ? " FILE" : " FILES");

    juce::String message;
    if (track >= 0)
    {
        const bool occupied = engine.getAudioClip (track) != nullptr || engine.getMidiClip (track) != nullptr;
        message = "DROP TO IMPORT " + countText + dot + "TRACK " + juce::String (track + 1)
                + (occupied ? dot + "REPLACE TAKE" : juce::String());
    }
    else
    {
        message = "DROP TO IMPORT " + countText + dot + "AUTO-ASSIGN TO AN EMPTY TRACK";
    }

    panel.setDropHighlight (true, track, message);
}

void MainComponent::clearDropHighlight()
{
    panel.setDropHighlight (false, -1, {});
}

void MainComponent::fileDragEnter (const juce::StringArray& files, int x, int y)
{
    updateDropHighlight (files, x, y);
}

void MainComponent::fileDragMove (const juce::StringArray& files, int x, int y)
{
    updateDropHighlight (files, x, y);
}

void MainComponent::fileDragExit (const juce::StringArray&)
{
    clearDropHighlight();
}

void MainComponent::performFileImport (const std::vector<juce::File>& files, int droppedTrack,
                                       const juce::StringArray& rejected)
{
    int imported = 0;
    int failed = rejected.size();
    juce::StringArray importedText;
    juce::StringArray errors;

    for (const auto& name : rejected)
        errors.add (name + ": unsupported file type");

    for (std::size_t i = 0; i < files.size(); ++i)
    {
        const auto& file = files[i];
        const bool isMidi = AudioEngine::isSupportedMidiFile (file);

        const int target = (i == 0 && juce::isPositiveAndBelow (droppedTrack, kNumTracks))
                               ? droppedTrack
                               : engine.findImportTargetTrack (isMidi, -1);

        if (target < 0)
        {
            ++failed;
            errors.add (file.getFileName() + ": all four tracks already have takes");
            continue;
        }

        juce::String error;
        if (engine.importFileToTrack (target, file, error))
        {
            ++imported;
            importedText.add ("TRK " + juce::String (target + 1) + " <- " + file.getFileName());
        }
        else
        {
            ++failed;
            errors.add (file.getFileName() + ": "
                        + (error.isNotEmpty() ? error : juce::String ("import failed")));
        }
    }

    panel.refreshFromEngine();

    if (imported > 0)
    {
        auto message = "Imported " + juce::String (imported)
                     + (imported == 1 ? " file: " : " files: ")
                     + importedText.joinIntoString (", ");
        if (failed > 0)
            message += "; " + juce::String (failed) + " skipped (" + errors.joinIntoString ("; ") + ")";

        panel.setStatusMessage (message, failed > 0);
        panel.setAlert (juce::String::fromUTF8 ("IMPORTED  \xC2\xB7  ") + juce::String (imported)
                            + (imported == 1 ? " FILE" : " FILES"), false, 3000);
    }
    else
    {
        const auto message = errors.isEmpty() ? juce::String ("No files were imported.")
                                              : errors.joinIntoString ("; ");
        panel.setStatusMessage (message, true);
        panel.setAlert ("IMPORT FAILED", true, 4500);
        showErrorAlert ("IMPORT FILES", message, this);
    }
}

void MainComponent::filesDropped (const juce::StringArray& files, int x, int y)
{
    clearDropHighlight();
    engine.finalizeIfNeeded();

    const auto mode = engine.getTransportMode();
    if (mode == TransportMode::countIn || mode == TransportMode::recording)
    {
        panel.setStatusMessage ("Stop the recording pass before importing files.", true);
        panel.setAlert ("RECORDING IN PROGRESS", true, 3000);
        return;
    }

    std::vector<juce::File> supported;
    juce::StringArray rejected;
    for (const auto& path : files)
    {
        const juce::File file (path);
        if (file.existsAsFile() && AudioEngine::isSupportedImportFile (file))
            supported.push_back (file);
        else
            rejected.add (file.getFileName());
    }

    if (supported.empty())
    {
        const auto message = "Unsupported file type. Drop WAV, AIFF, FLAC, OGG or MIDI files.";
        panel.setStatusMessage (message, true);
        panel.setAlert ("UNSUPPORTED FILE", true, 3500);
        return;
    }

    const auto panelPoint = panel.getLocalPoint (this, juce::Point<int> (x, y)).toFloat();
    const int droppedTrack = panel.getTrackAtPointForDrop (panelPoint);

    if (juce::isPositiveAndBelow (droppedTrack, kNumTracks)
        && (engine.getAudioClip (droppedTrack) != nullptr || engine.getMidiClip (droppedTrack) != nullptr))
    {
        auto filesPtr = std::make_shared<std::vector<juce::File>> (supported);
        auto rejectedPtr = std::make_shared<juce::StringArray> (rejected);
        const auto message = "Track " + juce::String (droppedTrack + 1)
                           + " already has a take. Replace it with the dropped file"
                           + (supported.size() > 1 ? juce::String (" (remaining files go to empty tracks)") : juce::String())
                           + "? This cannot be undone.";
        showConfirmAlert ("REPLACE TAKE ON TRACK " + juce::String (droppedTrack + 1), message,
                          "REPLACE TAKE", "CANCEL", this,
                          [this, filesPtr, rejectedPtr, droppedTrack] (bool confirmed)
                          {
                              if (confirmed && filesPtr != nullptr && rejectedPtr != nullptr)
                                  performFileImport (*filesPtr, droppedTrack, *rejectedPtr);
                          });
        return;
    }

    performFileImport (supported, droppedTrack, rejected);
}

//==============================================================================
juce::File MainComponent::defaultParentFolder() const
{
    if (engine.hasProjectFolder())
        return engine.getProjectFolder().getParentDirectory();
    return defaultProjectsParentFolder();
}

juce::String MainComponent::suggestedProjectName() const
{
    const auto current = engine.getProjectName();
    if (current.isNotEmpty() && current != "Untitled Session")
        return current;
    return "My Session";
}

void MainComponent::confirmDiscardIfDirty (std::function<void()> action)
{
    engine.finalizeIfNeeded();
    const bool hasUnsavedWork = engine.isDirty() || ! engine.hasProjectFolder();

    if (! hasUnsavedWork || ! engine.hasAnyContent())
    {
        action();
        return;
    }

    auto actionPtr = std::make_shared<std::function<void()>> (std::move (action));
    showConfirmAlert ("UNSAVED CHANGES",
                      "The current session has unsaved changes. Discard them and continue?",
                      "DISCARD & CONTINUE", "CANCEL", this,
                      [actionPtr] (bool confirmed)
                      {
                          if (confirmed && actionPtr != nullptr && *actionPtr != nullptr)
                              (*actionPtr)();
                      });
}

void MainComponent::requestClearTrack (int track)
{
    engine.finalizeIfNeeded();
    const auto mode = engine.getTransportMode();
    if (mode == TransportMode::countIn || mode == TransportMode::recording)
    {
        panel.setStatusMessage ("Stop the recording pass before erasing the tape.", true);
        panel.setAlert ("RECORDING IN PROGRESS", true, 3000);
        return;
    }

    const bool allTracks = track < 0;
    if (! allTracks && ! juce::isPositiveAndBelow (track, kNumTracks))
        return;

    bool anyTake = false;
    if (allTracks)
    {
        for (int t = 0; t < kNumTracks; ++t)
            anyTake = anyTake || engine.getAudioClip (t) != nullptr || engine.getMidiClip (t) != nullptr;
    }
    else
    {
        anyTake = engine.getAudioClip (track) != nullptr || engine.getMidiClip (track) != nullptr;
    }

    if (! anyTake)
    {
        panel.setStatusMessage (allTracks ? "All tracks are already empty."
                                          : "Track " + juce::String (track + 1) + " is already empty.");
        return;
    }

    const auto title = allTracks ? juce::String ("CLEAR ALL TRACKS")
                                 : "CLEAR TRACK " + juce::String (track + 1);
    const auto message = allTracks
        ? juce::String ("Erase the recorded takes on all four tracks? This cannot be undone.")
        : "Erase the recorded take on Track " + juce::String (track + 1) + "? This cannot be undone.";

    auto action = std::make_shared<std::function<void()>> ([this, track, allTracks]
    {
        bool cleared = false;
        if (allTracks)
        {
            for (int t = 0; t < kNumTracks; ++t)
                cleared = engine.clearTrack (t) || cleared;
        }
        else
        {
            cleared = engine.clearTrack (track);
        }

        panel.refreshFromEngine();
        if (! cleared)
            return;

        if (allTracks)
        {
            panel.setStatusMessage ("Cleared the recorded takes on all four tracks.");
            panel.setAlert ("ALL TRACKS CLEARED", false, 2500);
        }
        else
        {
            panel.setStatusMessage ("Cleared the recorded take on Track " + juce::String (track + 1) + ".");
            panel.setAlert ("TRACK " + juce::String (track + 1) + " CLEARED", false, 2500);
        }
    });

    showConfirmAlert (title, message, allTracks ? "ERASE ALL" : "ERASE TRACK", "CANCEL", this,
                      [action] (bool confirmed)
                      {
                          if (confirmed && action != nullptr && *action != nullptr)
                              (*action)();
                      });
}

void MainComponent::requestClearRange (int track, double startSeconds, double endSeconds)
{
    engine.finalizeIfNeeded();
    const auto mode = engine.getTransportMode();
    if (mode == TransportMode::countIn || mode == TransportMode::recording)
    {
        panel.setStatusMessage ("Stop the recording pass before erasing the tape.", true);
        panel.setAlert ("RECORDING IN PROGRESS", true, 3000);
        return;
    }

    if (track < -1 || track >= kNumTracks)
        return;

    const double rangeStart = juce::jmax (0.0, juce::jmin (startSeconds, endSeconds));
    const double rangeEnd = juce::jmax (rangeStart, juce::jmax (startSeconds, endSeconds));
    if (rangeEnd - rangeStart <= 1.0e-9)
        return;

    const bool allTracks = track < 0;
    bool anyTake = false;
    if (allTracks)
    {
        for (int t = 0; t < kNumTracks; ++t)
            anyTake = anyTake || engine.getAudioClip (t) != nullptr || engine.getMidiClip (t) != nullptr;
    }
    else
    {
        anyTake = engine.getAudioClip (track) != nullptr || engine.getMidiClip (track) != nullptr;
    }

    if (! anyTake)
    {
        panel.setStatusMessage ("There are no recorded takes to erase in that range.");
        return;
    }

    const auto rangeText = formatEditTime (rangeStart) + juce::String::fromUTF8(" \xE2\x80\x93 ") + formatEditTime (rangeEnd);
    const auto title = allTracks ? juce::String ("CLEAR RANGE - ALL TRACKS")
                                 : "CLEAR RANGE - TRACK " + juce::String (track + 1);
    const auto message = allTracks
        ? "Erase every track between " + rangeText + "? This cannot be undone."
        : "Erase Track " + juce::String (track + 1) + " between " + rangeText + "? This cannot be undone.";

    auto action = std::make_shared<std::function<void()>> ([this, track, rangeStart, rangeEnd, allTracks, rangeText]
    {
        bool changed = false;
        if (allTracks)
        {
            for (int t = 0; t < kNumTracks; ++t)
                changed = engine.clearTrackRange (t, rangeStart, rangeEnd) || changed;
        }
        else
        {
            changed = engine.clearTrackRange (track, rangeStart, rangeEnd);
        }

        panel.refreshFromEngine();
        if (! changed)
        {
            panel.setStatusMessage ("No recorded takes overlapped " + rangeText + ".");
            return;
        }

        panel.setStatusMessage (allTracks
                                    ? "Erased all tracks between " + rangeText + "."
                                    : "Erased Track " + juce::String (track + 1) + " between " + rangeText + ".");
        panel.setAlert ("RANGE ERASED", false, 2500);
    });

    showConfirmAlert (title, message, "ERASE RANGE", "CANCEL", this,
                      [action] (bool confirmed)
                      {
                          if (confirmed && action != nullptr && *action != nullptr)
                              (*action)();
                      });
}

//==============================================================================
void MainComponent::showNewProjectDialog()
{
    auto dialog = std::make_unique<NewProjectDialog> (suggestedProjectName(), defaultParentFolder());
    dialog->onAccept = [this] (const juce::String& name, const juce::File& parentFolder) -> juce::String
    {
        engine.finalizeIfNeeded();
        closeAllPluginEditors();

        juce::String error;
        if (! engine.createProjectInFolder (name, parentFolder, error, true))
            return error.isNotEmpty() ? error : juce::String ("The project folder could not be created.");

        panel.syncControlsFromEngine();
        panel.setStatusMessage ("Created project \"" + engine.getProjectName() + "\" in " + engine.getProjectFolder().getFullPathName() + ".");
        panel.setAlert (juce::String::fromUTF8("NEW PROJECT CREATED  \xC2\xB7  PRESS SAVE TO WRITE CHANGES"), false, 3500);
        return {};
    };

    launchStudioDialog ("NEW PROJECT", std::move (dialog), 560, 268, this, false, false);
}

void MainComponent::showOpenProjectDialog()
{
    juce::File startDir = engine.hasProjectFolder() ? engine.getProjectFolder().getParentDirectory()
                                                    : defaultProjectsParentFolder();
    if (! startDir.isDirectory())
        startDir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

    fileChooser = std::make_unique<juce::FileChooser> ("Open a Studio144 project", startDir, "*.s144");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto result = fc.getResult();
                                  if (result.existsAsFile())
                                      loadProjectFromFile (result);
                              });
}

void MainComponent::loadProjectFromFile (const juce::File& file)
{
    engine.finalizeIfNeeded();
    closeAllPluginEditors();

    juce::String error;
    const bool ok = engine.loadProject (file, error);
    // The load may have created new plug-in instances; make sure no stale editor remains.
    closeAllPluginEditors();

    panel.syncControlsFromEngine();

    if (! ok)
    {
        panel.setStatusMessage (error.isNotEmpty() ? error : juce::String ("The project could not be loaded."), true);
        panel.setAlert ("PROJECT LOAD FAILED", true, 4000);
        if (error.isNotEmpty())
            showErrorAlert ("OPEN PROJECT", error, this);
        return;
    }

    if (error.isNotEmpty())
    {
        panel.setStatusMessage ("Loaded \"" + engine.getProjectName() + juce::String::fromUTF8("\" \xE2\x80\x94 ") + error, true);
        panel.setAlert (juce::String::fromUTF8("PROJECT LOADED  \xC2\xB7  SOME PLUG-INS OFFLINE"), true, 5000);
        showInfoAlert ("OPEN PROJECT", "The project loaded, but " + error, this);
    }
    else
    {
        panel.setStatusMessage ("Loaded project \"" + engine.getProjectName() + "\" from " + file.getFullPathName() + ".");
        panel.setAlert (juce::String::fromUTF8("PROJECT LOADED  \xC2\xB7  ") + engine.getProjectName().toUpperCase(), false, 3000);
    }
}

void MainComponent::saveProjectInteractive()
{
    engine.finalizeIfNeeded();

    if (engine.hasProjectFolder())
    {
        juce::String error;
        if (! engine.saveProject (error))
        {
            panel.setStatusMessage (error, true);
            showErrorAlert ("SAVE PROJECT", error, this);
            return;
        }
        panel.syncControlsFromEngine();
        panel.setStatusMessage ("Saved \"" + engine.getProjectName() + "\" to " + engine.getProjectFile().getFullPathName() + ".");
        panel.setAlert ("PROJECT SAVED", false, 2500);
        return;
    }

    // Unsaved session: choose a name and parent folder first.
    auto dialog = std::make_unique<NewProjectDialog> (suggestedProjectName(), defaultParentFolder());
    dialog->configureAsSaveDialog();
    dialog->onAccept = [this] (const juce::String& name, const juce::File& parentFolder) -> juce::String
    {
        juce::String error;
        if (! engine.createProjectInFolder (name, parentFolder, error))
            return error.isNotEmpty() ? error : juce::String ("The project folder could not be created.");

        if (! engine.saveProject (error))
            return error.isNotEmpty() ? error : juce::String ("The project file could not be written.");

        panel.syncControlsFromEngine();
        panel.setStatusMessage ("Saved \"" + engine.getProjectName() + "\" to " + engine.getProjectFile().getFullPathName() + ".");
        panel.setAlert ("PROJECT SAVED", false, 2500);
        return {};
    };

    launchStudioDialog ("SAVE PROJECT", std::move (dialog), 560, 268, this, false, false);
}

//==============================================================================
void MainComponent::showExportDialog()
{
    if (exportInProgress)
    {
        panel.setStatusMessage ("A mixdown export is already running. Please wait for it to finish.");
        return;
    }

    engine.finalizeIfNeeded();
    if (! engine.hasAnyContent())
    {
        const auto message = "There is nothing to export yet. Record a track or load a project first.";
        panel.setStatusMessage (message, true);
        panel.setAlert ("NOTHING TO EXPORT", true, 3500);
        showErrorAlert ("EXPORT MIX", message, this);
        return;
    }

    juce::File startDir = engine.hasProjectFolder()
                              ? engine.getProjectFolder()
                              : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    if (! startDir.isDirectory())
        startDir = juce::File::getSpecialLocation (juce::File::userHomeDirectory);

    const auto suggested = startDir.getChildFile (AudioEngine::sanitiseFileName (engine.getProjectName()) + ".wav");

    fileChooser = std::make_unique<juce::FileChooser> ("Export 24-bit WAV mixdown", suggested, "*.wav");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto result = fc.getResult();
                                  if (result == juce::File())
                                      return;
                                  if (! result.hasFileExtension ("wav"))
                                      result = result.withFileExtension ("wav");
                                  exportToFile (result);
                              });
}

void MainComponent::exportToFile (const juce::File& destination)
{
    if (exportInProgress)
        return;

    exportInProgress = true;
    lastShownExportProgress = -1.0f;
    panel.setStatusMessage ("Exporting 24-bit WAV mixdown to " + destination.getFullPathName() + "...");
    panel.setAlert (juce::String::fromUTF8("RENDERING MIXDOWN  \xC2\xB7  PLEASE WAIT"), false, 600000);

    juce::Component::SafePointer<MainComponent> safe (this);
    engine.startMixdown (destination, [safe] (const MixdownResult& result)
    {
        if (safe == nullptr)
            return;

        safe->exportInProgress = false;
        safe->lastShownExportProgress = -1.0f;
        safe->panel.setExportProgress (-1.0f);

        if (result.success)
        {
            safe->panel.setStatusMessage ("Mixdown exported: " + result.file.getFullPathName()
                                          + "  (" + juce::String (result.seconds, 1) + " s, 24-bit stereo WAV).");
            safe->panel.setAlert (juce::String::fromUTF8("EXPORT COMPLETE  \xC2\xB7  ") + result.file.getFileName().toUpperCase(), false, 4000);
        }
        else
        {
            const auto message = result.message.isNotEmpty() ? result.message : juce::String ("The mixdown could not be exported.");
            safe->panel.setStatusMessage (message, true);
            safe->panel.setAlert ("EXPORT FAILED", true, 4500);
            showErrorAlert ("EXPORT MIX", message, safe.getComponent());
        }
    });
}

//==============================================================================
void MainComponent::showSettingsDialog()
{
    auto settings = std::make_unique<SettingsPanel> (engine);
    settings->onCloseRequested = [raw = settings.get()]
    {
        closeHostingDialog (raw);
    };

    launchStudioDialog ("AUDIO & MIDI SETTINGS", std::move (settings), 720, 640, this, false, false);
}

//==============================================================================
void MainComponent::showPluginBrowser (int requestedSlot)
{
    if (pluginBrowserWindow != nullptr)
    {
        if (auto* browser = dynamic_cast<PluginBrowserPanel*> (pluginBrowserWindow->getContentComponent()))
        {
            if (requestedSlot >= 0)
                browser->setTargetSlot (requestedSlot);
            browser->refresh();
        }
        pluginBrowserWindow->toFront (true);
        return;
    }

    auto browser = std::make_unique<PluginBrowserPanel> (engine);
    if (requestedSlot >= 0)
        browser->setTargetSlot (requestedSlot);
    else
        browser->setTargetSlot (0);

    browser->onCloseRequested = [raw = browser.get()]
    {
        closeHostingDialog (raw);
    };
    browser->onEditorRequested = [this] (int slotId) { openPluginEditor (slotId); };
    browser->onSlotStateChanged = [this]
    {
        panel.refreshFromEngine();
    };

    pluginBrowserWindow = launchStudioDialog (juce::String::fromUTF8("PLUG-IN PATCHBAY  \xC2\xB7  STUDIO144"), std::move (browser), 880, 610, this, false, false);
}

void MainComponent::openPluginEditor (int slotId)
{
    if (! juce::isPositiveAndBelow (slotId, kTotalSlots))
        return;

    for (auto& entry : pluginWindows)
    {
        if (entry.slotId == slotId && entry.window != nullptr)
        {
            entry.window->toFront (true);
            return;
        }
    }

    juce::String error;
    auto editor = engine.createEditorForSlot (slotId, error);
    if (editor == nullptr)
    {
        if (error.isNotEmpty())
        {
            panel.setStatusMessage (error, true);
            panel.setAlert (error.toUpperCase(), true, 3500);
        }
        return;
    }

    const auto info = engine.getSlotInfo (slotId);
    const auto title = juce::String::fromUTF8("Studio144  \xC2\xB7  ") + slotLocationName (slotId) + juce::String::fromUTF8("  \xC2\xB7  ")
                     + (info.name.isNotEmpty() ? info.name : juce::String ("Plug-in"))
                     + (info.formatName.isNotEmpty() ? "  [" + info.formatName + "]" : juce::String());

    auto window = std::make_unique<PluginEditorWindow> (title, editor.release(), lookAndFeel, slotId,
                                                        [this] (int id) { closePluginEditor (id); });
    if (auto* top = getTopLevelComponent())
    {
        const auto centre = top->getScreenBounds().getCentre();
        const auto bounds = window->getBounds();
        window->setTopLeftPosition (centre.x - bounds.getWidth() / 2, centre.y - bounds.getHeight() / 2);
    }

    PluginWindowEntry entry;
    entry.slotId = slotId;
    entry.window = std::move (window);
    pluginWindows.push_back (std::move (entry));
}

void MainComponent::closePluginEditor (int slotId)
{
    for (auto it = pluginWindows.begin(); it != pluginWindows.end();)
    {
        const bool matches = slotId < 0 || it->slotId == slotId;
        if (matches)
        {
            // Take ownership first: resetting the window destroys the editor and
            // releases the plug-in's active editor before the entry disappears.
            auto window = std::move (it->window);
            it = pluginWindows.erase (it);
            window.reset();
        }
        else
        {
            ++it;
        }
    }
}

void MainComponent::closeAllPluginEditors()
{
    auto windows = std::move (pluginWindows);
    pluginWindows.clear();
    for (auto& entry : windows)
    {
        entry.window.reset();
        entry.window = nullptr;
    }
    windows.clear();
}
} // namespace studio144
