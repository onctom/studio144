#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Engine/AudioEngine.h"
#include "Widgets.h"

#include <array>
#include <memory>
#include <vector>

namespace studio144
{
/**
    Four-lane tape timeline: bar ruler, coloured lanes, audio waveforms, MIDI
    note blocks, live recording ghost, count-in banner and playhead seeking.

    Dragging the ruler (or Shift-dragging a lane) selects a time range that can
    be erased across all tracks or on one track via the lane context menu. Each
    lane badge carries a small CLR key for erasing that track's take.
*/
class TapeTimeline final : public juce::Component
{
public:
    TapeTimeline();

    /** Cheap snapshot copy of clip pointers and transport state; call at timer rate. */
    void updateFromEngine (const AudioEngine& engine);
    /** Directly set the playhead for previews. */
    void setPlayheadSeconds (double seconds) { playheadSeconds = seconds; repaint(); }

    bool hasSelection() const noexcept { return selectionActive && selectionEnd > selectionStart; }
    double getSelectionStart() const noexcept { return selectionStart; }
    double getSelectionEnd() const noexcept { return selectionEnd; }
    /** Drops the current range selection (used after loading / creating a project). */
    void clearSelection();

    /** Returns the track index (0..3) whose lane contains a timeline-local point, or -1. */
    int getTrackAtPoint (juce::Point<float> localPoint) const;
    /** Lane rectangle (including its left label badge) in timeline-local coordinates. */
    juce::Rectangle<float> getTrackArea (int track) const;

    std::function<void (double)> onSeek;
    /** track is 0..3, or -1 to clear every track. */
    std::function<void (int)> onClearTrack;
    /** track is 0..3, or -1 to clear the range on every track. */
    std::function<void (int, double, double)> onClearRange;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    struct LaneEnvelope
    {
        const AudioClip* source = nullptr;
        int resolution = 0;
        std::vector<float> mins, maxs;
    };

    enum class DragMode { none, seek, rangePending };

    juce::Rectangle<float> getGridArea() const;
    juce::Rectangle<float> getLaneArea (int lane) const;
    juce::Rectangle<float> getRulerArea() const;
    double getBarSeconds() const noexcept { return 60.0 / juce::jmax (20.0, bpm) * static_cast<double> (kBeatsPerBar); }
    double getViewSeconds() const noexcept { return juce::jmax (1.0, visibleBars * getBarSeconds()); }
    float timeToX (double seconds) const;
    double xToTime (float x) const;
    void rebuildEnvelope (int track, int resolution) const;
    void seekToMouse (float x);
    void updateSelectionButtons();
    void showContextMenu (const juce::MouseEvent& e);

    // Snapshot state
    std::array<std::shared_ptr<const AudioClip>, kNumTracks> audioClips;
    std::array<std::shared_ptr<const MidiClip>, kNumTracks> midiClips;
    std::array<TrackMode, kNumTracks> trackModes { TrackMode::audio, TrackMode::audio, TrackMode::audio, TrackMode::audio };
    std::array<bool, kNumTracks> trackArmed { false, false, false, false };
    std::array<bool, kNumTracks> trackMuted { false, false, false, false };
    double bpm = 120.0;
    double playheadSeconds = 0.0;
    double recordingSeconds = 0.0;
    TransportMode transportMode = TransportMode::stopped;
    double countInRemainingBeats = 0.0;
    int countInBarsRemaining = 0;
    double contentSeconds = 0.0;
    bool hasProjectFolder = false;
    juce::String projectFolderName;

    double visibleBars = 16.0;

    mutable std::array<LaneEnvelope, kNumTracks> envelopes;

    // Per-track erase keys and selection-range action keys.
    std::array<std::unique_ptr<StudioButton>, kNumTracks> laneClearButtons;
    std::unique_ptr<StudioButton> clearRangeButton, cancelRangeButton;

    bool hovering = false;
    float hoverX = 0.0f;
    DragMode dragMode = DragMode::none;
    bool draggingSeek = false;
    bool dragStartedOnRuler = false;
    float dragAnchorX = 0.0f;
    double dragAnchorSeconds = 0.0;

    bool selectionActive = false;
    double selectionStart = 0.0;
    double selectionEnd = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeTimeline)
};
} // namespace studio144
