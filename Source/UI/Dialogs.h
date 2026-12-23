#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Engine/AudioEngine.h"
#include "StudioLookAndFeel.h"

#include <functional>

namespace studio144
{
/** Shared vintage look and feel used by dialogs and plug-in windows. */
StudioLookAndFeel& sharedStudioLookAndFeel();

/** Launches a modal dialog with the Studio144 title bar. Deletes itself on dismiss. */
juce::DialogWindow* launchStudioDialog (const juce::String& title,
                                        std::unique_ptr<juce::Component> content,
                                        int width, int height,
                                        juce::Component* associatedComponent,
                                        bool resizable = false,
                                        bool useNativeTitleBar = false);

/** Closes the dialog that hosts the given component. */
void closeHostingDialog (juce::Component* content);

/** Non-blocking information / error alerts. */
void showInfoAlert (const juce::String& title, const juce::String& message, juce::Component* associated);
void showErrorAlert (const juce::String& title, const juce::String& message, juce::Component* associated);
void showConfirmAlert (const juce::String& title, const juce::String& message,
                       const juce::String& confirmText, const juce::String& cancelText,
                       juce::Component* associated, std::function<void (bool)> onResult);

//==============================================================================
/** Name + parent folder chooser used for creating a new project folder. */
class NewProjectDialog final : public juce::Component
{
public:
    NewProjectDialog (const juce::String& suggestedName, const juce::File& suggestedParent);
    ~NewProjectDialog() override;

    /** Switches the wording to "save project" (used when an unsaved session gets its folder). */
    void configureAsSaveDialog();

    /** Returns an empty string on success, or an error message shown inside the dialog. */
    std::function<juce::String (const juce::String& name, const juce::File& parentFolder)> onAccept;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void accept();
    void cancel();
    void updatePreview();

    juce::TextEditor nameEditor;
    juce::TextEditor parentEditor;
    juce::TextButton browseButton { "BROWSE..." };
    juce::TextButton createButton { "CREATE PROJECT" };
    juce::TextButton cancelButton { "CANCEL" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String errorText;
    juce::String previewText;
    juce::String headingText { "NEW PROJECT" };
    juce::String introText { "Studio144 creates a session folder holding the project file and its recorded tapes." };
    juce::String confirmButtonText { "CREATE PROJECT" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NewProjectDialog)
};

//==============================================================================
/** Audio + MIDI device settings panel wrapping JUCE's device selector. */
class SettingsPanel final : public juce::Component,
                            private juce::Timer
{
public:
    explicit SettingsPanel (AudioEngine& engineToUse);
    ~SettingsPanel() override;

    /** Called when the user closes the settings window. */
    std::function<void()> onCloseRequested;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    AudioEngine& engine;
    juce::AudioDeviceSelectorComponent selector;
    juce::TextButton closeButton { "CLOSE" };
    juce::TextButton rescanButton { "RESCAN PLUG-INS" };
    juce::String deviceLine;
    juce::String routingLine;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPanel)
};
} // namespace studio144
