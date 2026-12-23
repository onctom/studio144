#include "Dialogs.h"
#include "Theme.h"

namespace studio144
{
using namespace theme;

//==============================================================================
StudioLookAndFeel& sharedStudioLookAndFeel()
{
    static StudioLookAndFeel laf;
    return laf;
}

namespace
{
class StudioDialogWindow final : public juce::DialogWindow
{
public:
    StudioDialogWindow (const juce::String& title, std::unique_ptr<juce::Component> content,
                        int width, int height, juce::Component* associatedComponent,
                        bool resizable, bool useNativeTitleBar)
        : juce::DialogWindow (title, juce::Colour (0xff262421), true, true)
    {
        setLookAndFeel (&sharedStudioLookAndFeel());
        setUsingNativeTitleBar (useNativeTitleBar);

        // Listen to the LookAndFeel at the window level so the title bar uses the
        // vintage skin, while content components paint themselves.
        setContentOwned (content.release(), true);
        setResizable (resizable, false);
        centreAroundComponent (associatedComponent, width, height);
        setAlwaysOnTop (true);
    }

    ~StudioDialogWindow() override
    {
        setLookAndFeel (nullptr);
    }

    void closeButtonPressed() override
    {
        exitModalState (0);
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioDialogWindow)
};

juce::File defaultProjectsParent()
{
    auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    if (docs.isDirectory())
        return docs.getChildFile ("Studio144 Projects");
    auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    return home.getChildFile ("Studio144 Projects");
}
} // namespace

juce::DialogWindow* launchStudioDialog (const juce::String& title,
                                        std::unique_ptr<juce::Component> content,
                                        int width, int height,
                                        juce::Component* associatedComponent,
                                        bool resizable,
                                        bool useNativeTitleBar)
{
    auto* window = new StudioDialogWindow (title, std::move (content), width, height,
                                           associatedComponent, resizable, useNativeTitleBar);
    // DialogWindow sizes itself around its content; enforce the requested outer size.
    window->setSize (width, height + window->getTitleBarHeight());
    window->centreAroundComponent (associatedComponent, width, height + window->getTitleBarHeight());
    window->enterModalState (true, nullptr, true);
    return window;
}

void closeHostingDialog (juce::Component* content)
{
    if (content == nullptr)
        return;
    if (auto* dw = content->findParentComponentOfClass<juce::DialogWindow>())
        dw->exitModalState (0);
}

void showInfoAlert (const juce::String& title, const juce::String& message, juce::Component* associated)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle (title)
                                      .withMessage (message)
                                      .withButton ("OK", 1)
                                      .withAssociatedComponent (associated),
                                  nullptr);
}

void showErrorAlert (const juce::String& title, const juce::String& message, juce::Component* associated)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle (title)
                                      .withMessage (message)
                                      .withButton ("OK", 1)
                                      .withAssociatedComponent (associated),
                                  nullptr);
}

void showConfirmAlert (const juce::String& title, const juce::String& message,
                       const juce::String& confirmText, const juce::String& cancelText,
                       juce::Component* associated, std::function<void (bool)> onResult)
{
    auto callback = std::make_shared<std::function<void (bool)>> (std::move (onResult));
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle (title)
                                      .withMessage (message)
                                      .withButton (confirmText, 1)
                                      .withButton (cancelText, 0)
                                      .withAssociatedComponent (associated),
                                  [callback] (int result) mutable
                                  {
                                      if (callback != nullptr && *callback != nullptr)
                                          (*callback) (result == 1);
                                  });
}

//==============================================================================
NewProjectDialog::NewProjectDialog (const juce::String& suggestedName, const juce::File& suggestedParent)
{
    setLookAndFeel (&sharedStudioLookAndFeel());

    nameEditor.setText (suggestedName, false);
    nameEditor.setFont (theme::font (18.0f, 1, 0.01f));
    nameEditor.setSelectAllWhenFocused (true);
    nameEditor.onTextChange = [this] { errorText.clear(); updatePreview(); };
    nameEditor.onReturnKey = [this] { accept(); };
    addAndMakeVisible (nameEditor);

    parentEditor.setText (suggestedParent.getFullPathName(), false);
    parentEditor.setFont (theme::font (14.0f, 0, 0.01f));
    parentEditor.onTextChange = [this] { errorText.clear(); updatePreview(); };
    parentEditor.onReturnKey = [this] { accept(); };
    addAndMakeVisible (parentEditor);

    for (auto* b : { &browseButton, &createButton, &cancelButton })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3c3832));
        b->setColour (juce::TextButton::textColourOffId, creamBright);
        addAndMakeVisible (*b);
    }
    createButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff7a5a22));

    browseButton.onClick = [this]
    {
        juce::File start (parentEditor.getText().trim());
        if (! start.isDirectory())
            start = defaultProjectsParent();
        chooser = std::make_unique<juce::FileChooser> ("Choose where the project folder will be created", start);
        juce::Component::SafePointer<NewProjectDialog> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr)
                                      return;
                                  const auto result = fc.getResult();
                                  if (result.isDirectory())
                                  {
                                      safe->parentEditor.setText (result.getFullPathName(), false);
                                      safe->updatePreview();
                                  }
                              });
    };

    createButton.onClick = [this] { accept(); };
    cancelButton.onClick = [this] { cancel(); };

    updatePreview();
    setSize (560, 268);
}

NewProjectDialog::~NewProjectDialog()
{
    setLookAndFeel (nullptr);
}

void NewProjectDialog::configureAsSaveDialog()
{
    headingText = "SAVE PROJECT";
    introText = "Choose a name and parent folder. Studio144 creates the session folder and writes the project inside it.";
    confirmButtonText = "SAVE PROJECT";
    if (createButton.getButtonText() != confirmButtonText)
        createButton.setButtonText (confirmButtonText);
    repaint();
}

void NewProjectDialog::updatePreview()
{
    const auto name = nameEditor.getText().trim();
    const auto parent = juce::File (parentEditor.getText().trim());
    if (name.isEmpty())
        previewText = "Enter a session name to see the project folder.";
    else if (parentEditor.getText().trim().isEmpty())
        previewText = "Choose a parent folder.";
    else
        previewText = "Folder:  " + parent.getChildFile (AudioEngine::sanitiseFileName (name)).getFullPathName();

    // Show whether an existing folder will be reused or refused.
    if (name.isNotEmpty() && parent.isDirectory())
    {
        const auto folder = parent.getChildFile (AudioEngine::sanitiseFileName (name));
        if (folder.exists() && folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0
            && ! folder.getChildFile (AudioEngine::sanitiseFileName (name) + AudioEngine::projectFileExtension).exists())
            previewText = "That folder already exists and is not a Studio144 project. Pick another name.";
    }
    repaint();
}

void NewProjectDialog::accept()
{
    const auto name = nameEditor.getText().trim();
    const auto parentPath = parentEditor.getText().trim();

    if (name.isEmpty())
    {
        errorText = "Please enter a project name.";
        repaint();
        return;
    }
    if (parentPath.isEmpty())
    {
        errorText = "Please choose a parent folder.";
        repaint();
        return;
    }

    juce::File parent (parentPath);
    if (! parent.isDirectory())
    {
        if (! parent.createDirectory())
        {
            errorText = "The parent folder could not be created: " + parentPath;
            repaint();
            return;
        }
    }

    if (onAccept)
    {
        const auto error = onAccept (name, parent);
        if (error.isNotEmpty())
        {
            errorText = error;
            repaint();
            return;
        }
    }

    closeHostingDialog (this);
}

void NewProjectDialog::cancel()
{
    closeHostingDialog (this);
}

void NewProjectDialog::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff201e1b));

    g.setFont (theme::font (22.0f, 2, 0.05f));
    g.setColour (creamBright);
    g.drawText (headingText, 24, 16, 400, 28, juce::Justification::centredLeft, false);

    g.setFont (theme::font (12.5f, 1, 0.03f));
    g.setColour (creamDim);
    g.drawText (introText, 24, 44, getWidth() - 48, 30, juce::Justification::centredLeft, true);

    g.setFont (theme::font (11.0f, 2, 0.14f));
    g.setColour (amber);
    g.drawText ("SESSION NAME", 24, 74, 200, 14, juce::Justification::centredLeft, false);
    g.drawText ("PARENT FOLDER", 24, 132, 200, 14, juce::Justification::centredLeft, false);

    // Preview strip.
    const juce::Rectangle<float> strip (24.0f, 196.0f, static_cast<float> (getWidth() - 48), 24.0f);
    drawRecessedWell (g, strip, 3.0f);
    g.setFont (theme::font (12.0f, 1, 0.02f));
    g.setColour (previewText.startsWith ("That folder") || previewText.startsWith ("Enter") || previewText.startsWith ("Choose")
                     ? amber : vfdMint.withAlpha (0.85f));
    g.drawText (previewText, strip.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, true);

    if (errorText.isNotEmpty())
    {
        g.setFont (theme::font (12.5f, 2, 0.02f));
        g.setColour (recordRed.brighter (0.25f));
        g.drawText (errorText, 24, 196, getWidth() - 48, 24, juce::Justification::centredLeft, true);
    }
}

void NewProjectDialog::resized()
{
    nameEditor.setBounds (24, 92, getWidth() - 48, 32);
    parentEditor.setBounds (24, 150, getWidth() - 48 - 112, 30);
    browseButton.setBounds (getWidth() - 24 - 104, 150, 104, 30);

    cancelButton.setBounds (getWidth() - 24 - 130, 228, 130, 30);
    createButton.setBounds (getWidth() - 24 - 130 - 10 - 156, 228, 156, 30);
}

//==============================================================================
SettingsPanel::SettingsPanel (AudioEngine& engineToUse)
    : engine (engineToUse),
      selector (engineToUse.getDeviceManager(), 0, 4, 0, 2, true, false, true, false)
{
    setLookAndFeel (&sharedStudioLookAndFeel());

    selector.setColour (juce::Label::textColourId, cream);
    selector.setColour (juce::ToggleButton::textColourId, cream);
    addAndMakeVisible (selector);

    for (auto* b : { &rescanButton, &closeButton })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3c3832));
        b->setColour (juce::TextButton::textColourOffId, creamBright);
        addAndMakeVisible (*b);
    }
    rescanButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff5a4520));

    rescanButton.onClick = [this]
    {
        engine.startPluginScan();
        rescanButton.setEnabled (false);
    };
    closeButton.onClick = [this]
    {
        if (onCloseRequested)
            onCloseRequested();
        else
            closeHostingDialog (this);
    };

    deviceLine = engine.getAudioDeviceDescription();
    timerCallback();
    startTimerHz (2);
    setSize (720, 640);
}

void SettingsPanel::timerCallback()
{
    juce::String newDevice = engine.getAudioDeviceDescription();
    const bool scanning = engine.isPluginScanRunning();
    juce::String newRouting;

    if (scanning)
    {
        const int done = engine.getPluginScanCompletedCount();
        const int total = engine.getPluginScanTotalCount();
        const auto current = engine.getPluginScanCurrentName();
        newRouting = total > 0
                         ? "Scanning plug-ins  " + juce::String (done) + " / " + juce::String (total)
                               + (current.isNotEmpty() ? "  -  " + current : juce::String())
                         : juce::String ("Scanning standard plug-in folders...");
    }
    else
    {
        const int inputs = engine.getInputChannelCount();
        if (inputs >= 4)
            newRouting = "4 input channels detected: IN 3, IN 4 and IN 3+4 are available, but only one track at a time may use them.";
        else
            newRouting = "Inputs 3, 4 and 3+4 appear on the mixer automatically when the selected interface exposes 4 active input channels.";
    }

    rescanButton.setEnabled (! scanning);

    if (newDevice != deviceLine || newRouting != routingLine)
    {
        deviceLine = newDevice;
        routingLine = newRouting;
        repaint();
    }
}

void SettingsPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff201e1b));

    g.setFont (theme::font (22.0f, 2, 0.05f));
    g.setColour (creamBright);
    g.drawText ("AUDIO & MIDI SETTINGS", 20, 12, 420, 28, juce::Justification::centredLeft, false);

    g.setFont (theme::font (11.5f, 1, 0.03f));
    g.setColour (vfdMint.withAlpha (0.85f));
    g.drawText (deviceLine, 20, 42, getWidth() - 40, 18, juce::Justification::centredLeft, true);

    const int footerY = getHeight() - 64;
    const juce::Rectangle<float> info (16.0f, static_cast<float> (footerY), static_cast<float> (getWidth() - 32), 22.0f);
    drawRecessedWell (g, info, 3.0f);
    g.setFont (theme::font (11.0f, 1, 0.02f));
    g.setColour (creamDim);
    g.drawFittedText (routingLine, info.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1);
}

void SettingsPanel::resized()
{
    selector.setBounds (14, 66, getWidth() - 28, getHeight() - 66 - 72);
    closeButton.setBounds (getWidth() - 20 - 110, getHeight() - 36, 110, 28);
    rescanButton.setBounds (20, getHeight() - 36, 150, 28);
}

SettingsPanel::~SettingsPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
    engine.saveAudioSettings();
}
} // namespace studio144
