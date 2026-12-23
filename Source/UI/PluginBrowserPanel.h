#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Engine/AudioEngine.h"

#include <functional>

namespace studio144
{
class SlotBayComponent;

/**
    Plug-in patchbay dialog content: a fixed 24-slot bay on the left (4 inserts
    per track, 4 send/return inserts, 4 master inserts) and the scanned plug-in
    library on the right with search, rescan and offline diagnostics.
*/
class PluginBrowserPanel final : public juce::Component,
                                 private juce::ListBoxModel,
                                 private juce::Timer
{
public:
    explicit PluginBrowserPanel (AudioEngine& engineToUse);
    ~PluginBrowserPanel() override;

    void setTargetSlot (int slotId);
    int getTargetSlot() const noexcept { return targetSlot; }

    /** Re-reads slot states and the scanned library. */
    void refresh();

    /** Called when the dialog should close (done button). */
    std::function<void()> onCloseRequested;
    /** Called when the user asks to open the selected slot's editor window. */
    std::function<void (int)> onEditorRequested;
    /** Called whenever a slot was loaded / removed / bypassed. */
    std::function<void()> onSlotStateChanged;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool rowIsSelected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int row) override;

    void timerCallback() override;

    void refreshLibrary();
    void refreshSlotPanel();
    void loadSelectedIntoSlot();
    void removeFromTargetSlot();
    void toggleBypassOnTargetSlot();
    void openEditorOnTargetSlot();
    void setStatus (const juce::String& text, bool isError = false);

    AudioEngine& engine;

    int targetSlot = 0;
    std::unique_ptr<SlotBayComponent> slotBay;
    juce::ListBox pluginList { "plug-in-library", this };
    juce::TextEditor searchBox;
    juce::Array<juce::PluginDescription> filteredPlugins;
    juce::Array<int> filteredSourceIndices;

    // Kept separate from the visible list so an empty search simply shows nothing.
    juce::Array<juce::PluginDescription> allPlugins;

    juce::TextButton loadButton { "LOAD INTO SLOT" };
    juce::TextButton editorButton { "EDITOR" };
    juce::TextButton bypassButton { "BYPASS" };
    juce::TextButton removeButton { "REMOVE" };
    juce::TextButton rescanButton { "RESCAN LIBRARY" };
    juce::TextButton closeButton { "DONE" };

    juce::String statusText;
    bool statusIsError = false;
    bool lastScanRunning = false;
    int libraryRevision = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginBrowserPanel)
};
} // namespace studio144
