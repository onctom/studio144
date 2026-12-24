#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

#include "Engine/AudioEngine.h"
#include "UI/MainPanel.h"
#include "UI/StudioLookAndFeel.h"

#include <memory>
#include <vector>

namespace studio144
{
/**
    Top-level component: owns the audio engine and the vintage control surface,
    pumps engine housekeeping at 30 Hz, and manages dialogs, file choosers and
    hosted plug-in editor windows.
*/
class MainComponent final : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::Timer,
                            private juce::ChangeListener
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // External file drag-and-drop import (audio + MIDI).
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    struct PluginWindowEntry
    {
        int slotId = -1;
        std::unique_ptr<juce::DocumentWindow> window;
    };

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    void showNewProjectDialog();
    void showOpenProjectDialog();
    void saveProjectInteractive();
    void loadProjectFromFile (const juce::File& file);
    void showExportDialog();
    void exportToFile (const juce::File& destination);
    void showSettingsDialog();
    void showPluginBrowser (int requestedSlot);
    void openPluginEditor (int slotId);
    void closePluginEditor (int slotId);
    void closeAllPluginEditors();
    void confirmDiscardIfDirty (std::function<void()> action);
    void requestClearTrack (int track);
    void requestClearRange (int track, double startSeconds, double endSeconds);
    void updateDropHighlight (const juce::StringArray& files, int x, int y);
    void clearDropHighlight();
    void performFileImport (const std::vector<juce::File>& files, int droppedTrack,
                            const juce::StringArray& rejected);
    juce::File defaultParentFolder() const;
    juce::String suggestedProjectName() const;

    AudioEngine engine;
    StudioLookAndFeel lookAndFeel;
    MainPanel panel;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::Component::SafePointer<juce::DialogWindow> pluginBrowserWindow;

    std::vector<PluginWindowEntry> pluginWindows;

    bool exportInProgress = false;
    float lastShownExportProgress = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
} // namespace studio144
