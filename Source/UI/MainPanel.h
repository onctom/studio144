#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Engine/AudioEngine.h"
#include "Theme.h"
#include "Widgets.h"
#include "TapeTimeline.h"

#include <array>
#include <memory>

namespace studio144
{
class TrackStrip;

/**
    The complete Studio144 control surface at a fixed 1500 x 900 logical size.

    MainComponent scales this panel to fit the window. All controls talk to the
    AudioEngine directly; refreshFromEngine() is cheap enough to run at 30 Hz.
*/
class MainPanel final : public juce::Component
{
public:
    static constexpr int kCanvasWidth  = 1500;
    static constexpr int kCanvasHeight = 900;

    explicit MainPanel (AudioEngine& engineToUse);
    ~MainPanel() override;

    // Actions that need windows or file choosers are routed to MainComponent.
    std::function<void()> onNewProject;
    std::function<void()> onOpenProject;
    std::function<void()> onSaveProject;
    std::function<void()> onExportMix;
    std::function<void()> onOpenSettings;
    std::function<void (int)> onOpenPluginBrowser;
    std::function<void (int)> onOpenPluginEditor;
    /** Track edit actions routed to MainComponent for confirmation. track == -1 means all tracks. */
    std::function<void (int)> onClearTrack;
    std::function<void (int, double, double)> onClearRange;

    /** Timeline range-selection helpers used by MainComponent's keyboard shortcuts. */
    bool getTimelineSelection (double& startSeconds, double& endSeconds) const;
    void clearTimelineSelection() { timeline.clearSelection(); }
    void triggerClearSelectedRange();

    /** Drag-and-drop import helpers: which timeline lane is under a panel-space point, and overlay feedback. */
    int getTrackAtPointForDrop (juce::Point<float> panelPoint) const;
    void setDropHighlight (bool active, int track, const juce::String& message);

    /** Called at timer rate: meters, read-outs, slot states, timeline. */
    void refreshFromEngine();
    /** Called after project loads / resets: pulls every control from the engine. */
    void syncControlsFromEngine();

    void setStatusMessage (const juce::String& message, bool isError = false);
    void setAlert (const juce::String& message, bool isError = false, int durationMs = 3500);
    void setStatusExtra (const juce::String& message) { statusExtra = message; repaint (footerArea()); }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    /** For the preview renderer: choose which transport lamp is lit without running the engine. */
    void setExportProgress (float progress) { exportProgress = progress; repaint (footerArea()); }

    /** Keyboard shortcut entry point for the REC key. */
    void triggerRecord() { handleRecordButton(); }

private:
    friend class TrackStrip;

    juce::Rectangle<int> headerArea() const    { return { 40, 12, 1420, 46 }; }
    juce::Rectangle<int> transportArea() const { return { 40, 64, 1420, 88 }; }
    juce::Rectangle<int> stripsArea() const    { return { 40, 160, 1062, 506 }; }
    juce::Rectangle<int> auxArea() const       { return { 1114, 160, 346, 228 }; }
    juce::Rectangle<int> masterArea() const    { return { 1114, 396, 346, 270 }; }
    juce::Rectangle<int> timelineArea() const  { return { 40, 674, 1420, 180 }; }
    juce::Rectangle<int> footerArea() const    { return { 40, 858, 1420, 30 }; }

    void buildTransportData();
    void handleRecordButton();
    void handleTransportSeekBars (int bars);
    void refreshRightColumn();
    void paintHeader (juce::Graphics&);
    void paintTransportPanel (juce::Graphics&);
    void paintAuxPanel (juce::Graphics&);
    void paintMasterPanel (juce::Graphics&);
    void paintFooter (juce::Graphics&);

    AudioEngine& engine;

    // Header
    juce::Image backgroundCache;
    juce::Image logoImage;
    std::unique_ptr<StudioButton> newButton, openButton, saveButton, exportButton, pluginsButton, settingsButton;
    juce::String projectTitle;
    juce::String projectSubtitle;
    bool projectDirty = false;
    bool projectHasFolder = false;

    // Transport
    std::unique_ptr<StudioButton> rewButton, ffButton, stopButton, playButton, recButton, rtzButton;
    std::unique_ptr<VintageKnob> tempoKnob;
    SegmentDisplay display;
    juce::String infoLineA, infoLineB;
    juce::String alertText;
    bool alertIsError = false;
    double alertUntilMs = 0.0;

    // Track strips
    std::array<std::unique_ptr<TrackStrip>, kNumTracks> strips;
    TapeTimeline timeline;

    // Right column: aux + master
    std::array<std::unique_ptr<InsertSlotButton>, kInsertSlots> auxSlots;
    std::array<std::unique_ptr<InsertSlotButton>, kInsertSlots> masterSlots;
    std::unique_ptr<VintageKnob> auxReturnKnob;
    std::unique_ptr<VintageKnob> masterKnob;
    VuMeter auxVu { "RETURN" };
    VuMeter masterVuL { "L" };
    VuMeter masterVuR { "R" };
    LedLadder auxLadder { 10 };
    LedLadder masterLadderL { 12 };
    LedLadder masterLadderR { 12 };
    juce::String auxInfoText, masterInfoText;
    float auxPeak = 0.0f, masterPeakL = 0.0f, masterPeakR = 0.0f;

    // Footer / status
    juce::String statusMessage { "Ready. Scan plug-ins from SETTINGS or the plug-in browser." };
    bool statusIsError = false;
    juce::String statusExtra;
    juce::String lastScanStatusText;
    float exportProgress = -1.0f;

    // Drag-and-drop import overlay
    bool dropHighlightActive = false;
    int dropHighlightTrack = -1;
    juce::String dropHighlightMessage;

    // Cached state to avoid needless repaints
    bool lastScanRunning = false;
    double lastTransportSeconds = -1.0;
    int lastInputChannels = -1;
    int lastTransportMode = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainPanel)
};

//==============================================================================
/** One of the four mixer track strips. */
class TrackStrip final : public juce::Component
{
public:
    TrackStrip (AudioEngine& engineToUse, int trackIndex);
    ~TrackStrip() override;

    std::function<void (int)> onOpenBrowser;
    std::function<void (int)> onOpenEditor;

    /** Pulls every control from the engine. When force is false only changed widgets are touched. */
    void syncFromEngine (bool force);
    /** Timer-rate update: slots, meters and the info plate. */
    void refreshDynamic();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void rebuildRoutingCombo();
    void applyModeToEngine (TrackMode mode);
    int computeRoutingKey() const;
    bool isSyncing() const noexcept { return syncing; }

    AudioEngine& engine;
    int track;
    bool syncing = false;
    int lastInputCount = -1;
    int lastRoutingAvailability = -1;

    juce::Rectangle<int> headerRect() const    { return { 8, 8, 242, 26 }; }
    juce::Rectangle<int> modeRect() const      { return { 8, 40, 112, 26 }; }
    juce::Rectangle<int> routingRect() const   { return { 126, 40, 124, 26 }; }
    juce::Rectangle<int> slotRect (int i) const { return { 8, 84 + i * 24, 242, 22 }; }
    juce::Rectangle<int> vuRect() const        { return { 8, 186, 112, 66 }; }
    juce::Rectangle<int> ladderRect() const    { return { 124, 186, 18, 66 }; }
    juce::Rectangle<int> plateRect() const     { return { 148, 186, 102, 66 }; }
    juce::Rectangle<int> knobRect (int i) const;
    juce::Rectangle<int> faderRect() const     { return { 6, 322, 82, 176 }; }
    juce::Rectangle<int> faderLadderRect() const { return { 90, 334, 18, 140 }; }

    std::unique_ptr<StudioButton> muteButton;
    std::unique_ptr<StudioButton> armButton;
    SegmentSwitch modeSwitch;
    juce::ComboBox routingCombo;
    std::array<std::unique_ptr<InsertSlotButton>, kInsertSlots> insertSlots;

    VuMeter vu;
    LedLadder meterLadder { 12 };
    std::array<std::unique_ptr<VintageKnob>, 5> knobs;
    std::unique_ptr<VintageFader> fader;

    // Snapshot values for painting
    TrackMode mode = TrackMode::audio;
    InputRouting routing = InputRouting::stereo12;
    bool armed = false;
    bool muted = false;
    float peak = 0.0f;
    double clipLength = 0.0;
    juce::String routeLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackStrip)
};
} // namespace studio144
