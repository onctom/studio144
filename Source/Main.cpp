#include <juce_gui_extra/juce_gui_extra.h>

#include "MainComponent.h"

namespace
{
class Studio144MainWindow final : public juce::DocumentWindow
{
public:
    Studio144MainWindow()
        : juce::DocumentWindow (juce::String::fromUTF8("Studio144  \xC2\xB7  Four-Track Cassette Workstation"),
                                juce::Colour (0xff141312),
                                juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);

        auto* content = new studio144::MainComponent();
        content->setSize (studio144::MainPanel::kCanvasWidth, studio144::MainPanel::kCanvasHeight);
        setContentOwned (content, true);

        setResizable (true, true);
        setResizeLimits (750, 450, 2700, 1620);
        if (auto* ratioConstrainer = getConstrainer())
            ratioConstrainer->setFixedAspectRatio (static_cast<double> (studio144::MainPanel::kCanvasWidth)
                                              / static_cast<double> (studio144::MainPanel::kCanvasHeight));

        // Fit comfortably on the primary display.
        int width = studio144::MainPanel::kCanvasWidth;
        int height = studio144::MainPanel::kCanvasHeight;

        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto userArea = display->userBounds.toNearestInt();
            const double fitW = static_cast<double> (userArea.getWidth() - 60) / static_cast<double> (width);
            const double fitH = static_cast<double> (userArea.getHeight() - 90) / static_cast<double> (height);
            const double fit = juce::jmin (1.0, juce::jmin (fitW, fitH));
            if (fit < 1.0)
            {
                width = juce::jmax (750, static_cast<int> (std::floor (static_cast<double> (width) * fit)));
                height = juce::jmax (450, static_cast<int> (std::floor (static_cast<double> (height) * fit)));
            }
        }

        centreWithSize (width, height);
        setVisible (true);

        juce::Component::SafePointer<studio144::MainComponent> safeContent (content);
        juce::MessageManager::callAsync ([safeContent]
                                         {
                                             if (safeContent != nullptr)
                                                 safeContent->grabKeyboardFocus();
                                         });
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Studio144MainWindow)
};
} // namespace

//==============================================================================
class Studio144Application final : public juce::JUCEApplication
{
public:
    Studio144Application() = default;

    const juce::String getApplicationName() override    { return "Studio144"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String&) override
    {
        mainWindow = std::make_unique<Studio144MainWindow>();
    }

    void shutdown() override
    {
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted (const juce::String&) override
    {
    }

private:
    std::unique_ptr<Studio144MainWindow> mainWindow;
};

START_JUCE_APPLICATION (Studio144Application)
