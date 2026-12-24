#include "TapeTimeline.h"
#include "Theme.h"

namespace studio144
{
using namespace theme;

namespace
{
constexpr float kLabelColumn = 104.0f;
constexpr float kRulerHeight = 21.0f;
constexpr float kLaneGap = 3.0f;

juce::String formatRulerSeconds (double t)
{
    const int total = static_cast<int> (t);
    const int mins = total / 60;
    const int secs = total % 60;
    return juce::String (mins) + ":" + juce::String (secs).paddedLeft ('0', 2);
}

juce::String formatRangeSeconds (double t)
{
    t = juce::jmax (0.0, t);
    const int mins = static_cast<int> (t / 60.0);
    const double secs = t - static_cast<double> (mins) * 60.0;
    return juce::String (mins) + ":" + juce::String (secs, 1).paddedLeft ('0', 4);
}
} // namespace

TapeTimeline::TapeTimeline()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);

    for (int t = 0; t < kNumTracks; ++t)
    {
        auto button = std::make_unique<StudioButton> ("CLR", StudioButton::Style::flat, recordRed);
        button->setTooltip ("Erase the recorded take on Track " + juce::String (t + 1));
        button->onClick = [this, t]
        {
            if (onClearTrack)
                onClearTrack (t);
        };
        button->setEnabled (false);
        addAndMakeVisible (*button);
        laneClearButtons[static_cast<std::size_t> (t)] = std::move (button);
    }

    clearRangeButton = std::make_unique<StudioButton> ("CLEAR RANGE", StudioButton::Style::flat, recordRed);
    clearRangeButton->setTooltip ("Erase the selected time range from all tracks");
    clearRangeButton->onClick = [this]
    {
        if (hasSelection() && onClearRange)
            onClearRange (-1, selectionStart, selectionEnd);
    };
    addAndMakeVisible (*clearRangeButton);
    clearRangeButton->setVisible (false);

    cancelRangeButton = std::make_unique<StudioButton> ("DESELECT", StudioButton::Style::flat, amber);
    cancelRangeButton->setTooltip ("Deselect the time range");
    cancelRangeButton->onClick = [this] { clearSelection(); };
    addAndMakeVisible (*cancelRangeButton);
    cancelRangeButton->setVisible (false);
}

void TapeTimeline::resized()
{
    for (int t = 0; t < kNumTracks; ++t)
    {
        const auto lane = getLaneArea (t);
        const auto badge = juce::Rectangle<float> (6.0f, lane.getY() + 2.0f, kLabelColumn - 12.0f, lane.getHeight() - 4.0f);
        if (auto* button = laneClearButtons[static_cast<std::size_t> (t)].get())
            button->setBounds (static_cast<int> (std::round (badge.getRight() - 35.0f)),
                               static_cast<int> (std::round (badge.getCentreY() - 10.0f)), 31, 20);
    }

    const auto grid = getGridArea();
    const int y = static_cast<int> (std::round (grid.getY() + 5.0f));
    if (clearRangeButton != nullptr)
        clearRangeButton->setBounds (static_cast<int> (std::round (grid.getRight() - 217.0f)), y, 132, 20);
    if (cancelRangeButton != nullptr)
        cancelRangeButton->setBounds (static_cast<int> (std::round (grid.getRight() - 79.0f)), y, 72, 20);
}

void TapeTimeline::clearSelection()
{
    if (! selectionActive && dragMode != DragMode::rangePending)
        return;
    selectionActive = false;
    selectionStart = 0.0;
    selectionEnd = 0.0;
    if (dragMode == DragMode::rangePending)
        dragMode = DragMode::none;
    updateSelectionButtons();
    repaint();
}

void TapeTimeline::updateSelectionButtons()
{
    const bool selected = hasSelection();
    if (clearRangeButton != nullptr)
    {
        clearRangeButton->setVisible (selected);
        if (selected)
        {
            bool anyClip = false;
            for (int t = 0; t < kNumTracks; ++t)
                anyClip = anyClip || audioClips[static_cast<std::size_t> (t)] != nullptr
                                   || midiClips[static_cast<std::size_t> (t)] != nullptr;
            clearRangeButton->setEnabled (anyClip);
        }
    }
    if (cancelRangeButton != nullptr)
        cancelRangeButton->setVisible (selected);
}

void TapeTimeline::updateFromEngine (const AudioEngine& engine)
{
    bool needsRepaint = false;

    for (int t = 0; t < kNumTracks; ++t)
    {
        auto ac = engine.getAudioClip (t);
        auto mc = engine.getMidiClip (t);
        const auto mode = engine.getTrackMode (t);
        const bool armed = engine.isTrackArmed (t);
        const bool muted = engine.isTrackMuted (t);

        if (ac != audioClips[static_cast<std::size_t> (t)])
        {
            audioClips[static_cast<std::size_t> (t)] = ac;
            needsRepaint = true;
        }
        if (mc != midiClips[static_cast<std::size_t> (t)])
        {
            midiClips[static_cast<std::size_t> (t)] = mc;
            needsRepaint = true;
        }
        if (mode != trackModes[static_cast<std::size_t> (t)] || armed != trackArmed[static_cast<std::size_t> (t)]
            || muted != trackMuted[static_cast<std::size_t> (t)])
        {
            trackModes[static_cast<std::size_t> (t)] = mode;
            trackArmed[static_cast<std::size_t> (t)] = armed;
            trackMuted[static_cast<std::size_t> (t)] = muted;
            needsRepaint = true;
        }

        if (auto* clearButton = laneClearButtons[static_cast<std::size_t> (t)].get())
        {
            const bool hasTake = ac != nullptr || mc != nullptr;
            if (clearButton->isEnabled() != hasTake)
                clearButton->setEnabled (hasTake);
        }
    }

    if (hasSelection())
        updateSelectionButtons();

    const double newBpm = engine.getBpm();
    const double newPos = engine.getTransportSeconds();
    const TransportMode newMode = engine.getTransportMode();
    const double newRecordingSecs = newMode == TransportMode::recording ? newPos : 0.0;
    const double newCountInBeats = engine.getCountInBeatsRemaining();
    const int newCountInBars = engine.getCountInBarsRemaining();

    double newContent = 0.0;
    for (int t = 0; t < kNumTracks; ++t)
        newContent = juce::jmax (newContent, engine.getTrackClipLengthSeconds (t));

    const auto& folder = engine.getProjectFolder();
    const bool newHasFolder = engine.hasProjectFolder();
    const juce::String newFolderName = newHasFolder ? folder.getFileName() : juce::String();

    if (std::abs (newBpm - bpm) > 1.0e-6)            { bpm = newBpm; needsRepaint = true; }
    if (std::abs (newPos - playheadSeconds) > 1.0e-9) { playheadSeconds = newPos; needsRepaint = true; }
    if (newMode != transportMode)                    { transportMode = newMode; needsRepaint = true; }
    if (newMode == TransportMode::recording && std::abs (newRecordingSecs - recordingSeconds) > 0.005)
    {
        recordingSeconds = newRecordingSecs;
        needsRepaint = true;
    }
    if (newMode == TransportMode::countIn
        && (std::abs (newCountInBeats - countInRemainingBeats) > 0.02 || newCountInBars != countInBarsRemaining))
    {
        countInRemainingBeats = newCountInBeats;
        countInBarsRemaining = newCountInBars;
        needsRepaint = true;
    }
    if (std::abs (newContent - contentSeconds) > 0.001) { contentSeconds = newContent; needsRepaint = true; }
    if (newHasFolder != hasProjectFolder || newFolderName != projectFolderName)
    {
        hasProjectFolder = newHasFolder;
        projectFolderName = newFolderName;
        needsRepaint = true;
    }

    // Auto-fit the bar count: at least 16 bars, rounded up to a multiple of 4 bars
    // with a little breathing room after the last clip.
    const double barSecs = getBarSeconds();
    const double wantedBars = (juce::jmax (contentSeconds, recordingSeconds) + 4.0) / barSecs;
    const double newVisible = juce::jlimit (16.0, 400.0, std::ceil (wantedBars / 4.0) * 4.0);
    if (std::abs (newVisible - visibleBars) > 0.001)
    {
        visibleBars = newVisible;
        needsRepaint = true;
    }

    if (needsRepaint)
        repaint();
}

juce::Rectangle<float> TapeTimeline::getRulerArea() const
{
    auto b = getLocalBounds().toFloat();
    return b.withHeight (kRulerHeight).withTrimmedLeft (kLabelColumn);
}

juce::Rectangle<float> TapeTimeline::getGridArea() const
{
    auto b = getLocalBounds().toFloat();
    return b.withTrimmedTop (kRulerHeight).withTrimmedLeft (kLabelColumn).reduced (0.0f, 1.0f);
}

juce::Rectangle<float> TapeTimeline::getLaneArea (int lane) const
{
    auto grid = getGridArea();
    const float laneH = (grid.getHeight() - kLaneGap * static_cast<float> (kNumTracks - 1)) / static_cast<float> (kNumTracks);
    return juce::Rectangle<float> (grid.getX(), grid.getY() + static_cast<float> (lane) * (laneH + kLaneGap),
                                   grid.getWidth(), laneH);
}

int TapeTimeline::getTrackAtPoint (juce::Point<float> localPoint) const
{
    for (int t = 0; t < kNumTracks; ++t)
        if (getTrackArea (t).contains (localPoint))
            return t;
    return -1;
}

juce::Rectangle<float> TapeTimeline::getTrackArea (int track) const
{
    if (! juce::isPositiveAndBelow (track, kNumTracks))
        return {};
    return getLaneArea (track).withLeft (0.0f);
}

float TapeTimeline::timeToX (double seconds) const
{
    const auto grid = getGridArea();
    return grid.getX() + static_cast<float> (juce::jlimit (0.0, 1.0, seconds / getViewSeconds()) * grid.getWidth());
}

double TapeTimeline::xToTime (float x) const
{
    const auto grid = getGridArea();
    if (grid.getWidth() <= 1.0f)
        return 0.0;
    const double norm = juce::jlimit (0.0, 1.0, static_cast<double> ((x - grid.getX()) / grid.getWidth()));
    return norm * getViewSeconds();
}

void TapeTimeline::rebuildEnvelope (int track, int resolution) const
{
    auto& env = envelopes[static_cast<std::size_t> (track)];
    const auto& clip = audioClips[static_cast<std::size_t> (track)];

    if (clip == nullptr || clip->audio.getNumSamples() <= 0 || resolution <= 0)
    {
        env.source = nullptr;
        env.resolution = 0;
        env.mins.clear();
        env.maxs.clear();
        return;
    }

    if (env.source == clip.get() && env.resolution == resolution)
        return;

    env.source = clip.get();
    env.resolution = resolution;
    env.mins.assign (static_cast<std::size_t> (resolution), 0.0f);
    env.maxs.assign (static_cast<std::size_t> (resolution), 0.0f);

    const int numSamples = clip->audio.getNumSamples();
    const int numCh = clip->audio.getNumChannels();
    if (numCh <= 0)
        return;

    for (int px = 0; px < resolution; ++px)
    {
        const int start = static_cast<int> (static_cast<juce::int64> (px) * numSamples / resolution);
        const int end = juce::jmax (start + 1, static_cast<int> (static_cast<juce::int64> (px + 1) * numSamples / resolution));
        const int step = juce::jmax (1, (end - start) / 48);

        float lo = 0.0f, hi = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* data = clip->audio.getReadPointer (ch);
            for (int s = start; s < juce::jmin (end, numSamples); s += step)
            {
                lo = juce::jmin (lo, data[s]);
                hi = juce::jmax (hi, data[s]);
            }
        }
        env.mins[static_cast<std::size_t> (px)] = lo;
        env.maxs[static_cast<std::size_t> (px)] = hi;
    }
}

void TapeTimeline::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 80.0f || bounds.getHeight() < 40.0f)
        return;

    // ---- Recessed tape deck well ------------------------------------------------
    drawRecessedWell (g, bounds, 5.0f);

    const auto ruler = getRulerArea();
    const auto grid = getGridArea();
    const double viewSecs = getViewSeconds();
    const double barSecs = getBarSeconds();
    const double beatSecs = barSecs / static_cast<double> (kBeatsPerBar);
    const int bars = static_cast<int> (std::ceil (viewSecs / barSecs));
    const float pxPerBar = static_cast<float> (grid.getWidth()) / static_cast<float> (juce::jmax (1, bars));
    const bool showBeats = pxPerBar > 34.0f;

    // ---- Ruler background --------------------------------------------------------
    {
        juce::Rectangle<float> rulerBg (0.0f, 0.0f, bounds.getWidth(), kRulerHeight);
        juce::ColourGradient rg (juce::Colour (0xff34312d), 0.0f, 0.0f, juce::Colour (0xff1b1917), 0.0f, kRulerHeight, false);
        g.setGradientFill (rg);
        g.fillRoundedRectangle (rulerBg, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.drawHorizontalLine (static_cast<int> (kRulerHeight), 0.0f, bounds.getWidth());

        g.setFont (theme::font (10.0f, 2, 0.14f));
        g.setColour (creamDim);
        g.drawText ("TAPE  /  BARS", juce::Rectangle<float> (8.0f, 0.0f, kLabelColumn - 12.0f, kRulerHeight),
                    juce::Justification::centredLeft, false);
    }

    // ---- Bar / beat grid and ruler labels -------------------------------------------
    {
        g.saveState();
        juce::Path gridClip;
        gridClip.addRoundedRectangle (bounds.reduced (1.0f, 1.0f), 4.0f);
        g.reduceClipRegion (gridClip);

        for (int bar = 0; bar <= bars; ++bar)
        {
            const double t = static_cast<double> (bar) * barSecs;
            if (t > viewSecs + 1.0e-6)
                break;
            const float x = timeToX (t);

            // Bar line through lanes.
            g.setColour (juce::Colour (0xff5e564a).withAlpha (bar % 4 == 0 ? 0.55f : 0.28f));
            g.drawVerticalLine (static_cast<int> (x), kRulerHeight, bounds.getBottom() - 3.0f);

            // Ruler tick.
            g.setColour (creamDim.withAlpha (bar % 4 == 0 ? 0.9f : 0.5f));
            g.drawVerticalLine (static_cast<int> (x), kRulerHeight - 7.0f, kRulerHeight - 1.0f);

            if (bar < bars)
            {
                const bool labelThis = pxPerBar >= 18.0f || bar % 4 == 0;
                if (labelThis && pxPerBar >= 13.0f)
                {
                    g.setFont (theme::font (10.0f, 2, 0.04f));
                    g.setColour ((bar % 4 == 0 ? creamBright : creamDim).withAlpha (0.92f));
                    g.drawText (juce::String (bar + 1),
                                juce::Rectangle<float> (x + 3.0f, 1.0f, juce::jmax (18.0f, pxPerBar - 4.0f), kRulerHeight - 3.0f),
                                juce::Justification::centredLeft, false);
                }

                if (showBeats)
                {
                    for (int beat = 1; beat < kBeatsPerBar; ++beat)
                    {
                        const float bx = timeToX (t + static_cast<double> (beat) * beatSecs);
                        g.setColour (juce::Colour (0xff5e564a).withAlpha (0.16f));
                        g.drawVerticalLine (static_cast<int> (bx), kRulerHeight, bounds.getBottom() - 3.0f);
                        g.setColour (creamDim.withAlpha (0.35f));
                        g.drawVerticalLine (static_cast<int> (bx), kRulerHeight - 4.0f, kRulerHeight - 1.0f);
                    }
                }
            }
        }
        g.restoreState();
    }

    // ---- Track lanes ---------------------------------------------------------------
    for (int t = 0; t < kNumTracks; ++t)
    {
        const auto lane = getLaneArea (t);
        const auto laneColour = trackColour (t);
        const auto mode = trackModes[static_cast<std::size_t> (t)];
        const bool armed = trackArmed[static_cast<std::size_t> (t)];
        const bool muted = trackMuted[static_cast<std::size_t> (t)];
        const auto labelArea = juce::Rectangle<float> (0.0f, lane.getY(), kLabelColumn, lane.getHeight());

        // Lane label badge.
        {
            const auto badge = juce::Rectangle<float> (6.0f, lane.getY() + 2.0f, kLabelColumn - 11.0f, lane.getHeight() - 4.0f);
                juce::ColourGradient bg (juce::Colour (0xff2b2824), badge.getX(), badge.getY(),
                                     juce::Colour (0xff171614), badge.getX(), badge.getBottom(), false);
            g.setGradientFill (bg);
            g.fillRoundedRectangle (badge, 3.5f);
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawRoundedRectangle (badge, 3.5f, 1.0f);

            // Colour tab on the left edge.
            g.setColour (muted ? laneColour.withMultipliedBrightness (0.5f) : laneColour);
            g.fillRoundedRectangle (badge.getX() + 2.0f, badge.getY() + 3.0f, 4.0f, badge.getHeight() - 6.0f, 2.0f);

            g.setFont (theme::font (18.0f, 2, 0.02f));
            g.setColour (muted ? creamFaint : creamBright);
            g.drawText ("TRK " + juce::String (t + 1),
                        juce::Rectangle<float> (badge.getX() + 8.0f, badge.getY() + 2.0f, 48.0f, 22.0f),
                        juce::Justification::centredLeft, false);

            g.setFont (theme::font (9.5f, 2, 0.10f));
            g.setColour (armed ? recordRed.brighter (0.25f) : creamDim.withAlpha (0.85f));
            auto sub = juce::String (mode == TrackMode::midi ? "MIDI" : "AUDIO");
            if (armed)
                sub = "ARMED";
            else if (muted)
                sub = "MUTED";
            g.drawText (sub,
                        juce::Rectangle<float> (badge.getX() + 8.0f, badge.getBottom() - 17.0f, 48.0f, 14.0f),
                        juce::Justification::centredLeft, false);
        }

        // Lane bed.
        {
            juce::ColourGradient bed (juce::Colour (0xff1b1917), lane.getX(), lane.getY(),
                                      juce::Colour (0xff121110), lane.getX(), lane.getBottom(), false);
            g.setGradientFill (bed);
            g.fillRoundedRectangle (lane, 3.5f);
            g.setColour (laneColour.withAlpha (0.16f));
            g.drawRoundedRectangle (lane.reduced (0.5f), 3.5f, 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (lane, 3.5f, 1.0f);

            // Subtle tape strip tint.
            g.setColour (laneColour.withAlpha (muted ? 0.025f : 0.05f));
            g.fillRoundedRectangle (lane.reduced (1.5f), 3.0f);
        }

        // ---- Audio clip ------------------------------------------------------------
        if (auto* clip = audioClips[static_cast<std::size_t> (t)].get())
        {
            if (clip->audio.getNumSamples() > 0)
            {
                const double clipLen = clip->lengthSeconds();
                const float x1 = timeToX (0.0);
                const float x2 = timeToX (clipLen);
                const auto clipRect = juce::Rectangle<float> (x1, lane.getY() + 2.0f, juce::jmax (2.0f, x2 - x1), lane.getHeight() - 4.0f);

                // Clip body.
                {
                    const auto base = laneColour.withMultipliedBrightness (0.62f).withMultipliedSaturation (0.92f);
                    juce::ColourGradient body (base.brighter (0.12f), clipRect.getX(), clipRect.getY(),
                                               base.darker (0.45f), clipRect.getX(), clipRect.getBottom(), false);
                    g.setGradientFill (body);
                    g.fillRoundedRectangle (clipRect, 3.0f);

                    // Tape label header line.
                    g.setColour (juce::Colours::black.withAlpha (0.35f));
                    g.fillRect (clipRect.getX() + 1.0f, clipRect.getY() + 1.5f, clipRect.getWidth() - 2.0f, 9.0f);
                    g.setFont (theme::font (8.0f, 2, 0.08f));
                    g.setColour (creamBright.withAlpha (0.85f));
                    g.drawText ("AUDIO  " + juce::String (clipLen, 1) + "s",
                                clipRect.withHeight (12.0f).withTrimmedLeft (4.0f), juce::Justification::centredLeft, false);

                    g.setColour (juce::Colours::black.withAlpha (0.7f));
                    g.drawRoundedRectangle (clipRect, 3.0f, 1.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.14f));
                    g.drawLine (clipRect.getX() + 3.0f, clipRect.getY() + 1.0f, clipRect.getRight() - 3.0f, clipRect.getY() + 1.0f, 0.8f);
                }

                // Waveform envelope.
                const auto waveArea = clipRect.withTrimmedTop (12.0f).withTrimmedBottom (3.0f).reduced (1.5f, 0.0f);
                const int resolution = juce::jmax (1, static_cast<int> (std::ceil (waveArea.getWidth())));
                if (waveArea.getWidth() > 3.0f && waveArea.getHeight() > 4.0f)
                {
                    rebuildEnvelope (t, resolution);
                    const auto& env = envelopes[static_cast<std::size_t> (t)];
                    if (env.source == clip && static_cast<int> (env.maxs.size()) == resolution)
                    {
                        const float midY = waveArea.getCentreY();
                        const float halfH = waveArea.getHeight() * 0.5f;
                        const float gain = 1.7f;

                        // Symmetric filled waveform.
                        juce::Path wave;
                        wave.startNewSubPath (waveArea.getX(), midY);
                        for (int px = 0; px < resolution; ++px)
                        {
                            const float x = waveArea.getX() + static_cast<float> (px) + 0.5f;
                            const float hi = juce::jlimit (0.0f, 1.0f, env.maxs[static_cast<std::size_t> (px)] * gain);
                            wave.lineTo (x, midY - hi * halfH);
                        }
                        for (int px = resolution - 1; px >= 0; --px)
                        {
                            const float x = waveArea.getX() + static_cast<float> (px) + 0.5f;
                            const float lo = juce::jlimit (-1.0f, 0.0f, env.mins[static_cast<std::size_t> (px)] * gain);
                            wave.lineTo (x, midY - lo * halfH);
                        }
                        wave.closeSubPath();

                        g.setColour (juce::Colour (0xff1a1713).withAlpha (0.82f));
                        g.fillPath (wave);
                        g.setColour (creamBright.withAlpha (0.20f));
                        g.strokePath (wave, juce::PathStrokeType (0.6f));
                    }
                }

                if (muted)
                {
                    g.setColour (juce::Colour (0xaa0c0b0a));
                    g.fillRoundedRectangle (clipRect, 3.0f);
                }
            }
        }

        // ---- MIDI clip -------------------------------------------------------------
        if (auto* clip = midiClips[static_cast<std::size_t> (t)].get())
        {
            const double clipLen = clip->lengthSeconds;
            if (clipLen > 0.0)
            {
                const float x1 = timeToX (0.0);
                const float x2 = timeToX (clipLen);
                const auto clipRect = juce::Rectangle<float> (x1, lane.getY() + 2.0f, juce::jmax (2.0f, x2 - x1), lane.getHeight() - 4.0f);

                const auto base = laneColour.withMultipliedBrightness (0.55f).withMultipliedSaturation (0.75f).interpolatedWith (juce::Colour (0xff3a4a52), 0.35f);
                juce::ColourGradient body (base.brighter (0.12f), clipRect.getX(), clipRect.getY(),
                                           base.darker (0.45f), clipRect.getX(), clipRect.getBottom(), false);
                g.setGradientFill (body);
                g.fillRoundedRectangle (clipRect, 3.0f);

                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.fillRect (clipRect.getX() + 1.0f, clipRect.getY() + 1.5f, clipRect.getWidth() - 2.0f, 9.0f);
                g.setFont (theme::font (8.0f, 2, 0.08f));
                g.setColour (creamBright.withAlpha (0.85f));
                g.drawText ("MIDI  " + juce::String (static_cast<int> (clip->events.size())) + " EV  " + juce::String (clipLen, 1) + "s",
                            clipRect.withHeight (12.0f).withTrimmedLeft (4.0f), juce::Justification::centredLeft, true);

                // Note blocks: map note number 36..96 onto the available height.
                const auto noteArea = clipRect.withTrimmedTop (13.0f).withTrimmedBottom (3.0f).reduced (1.5f, 1.0f);
                if (noteArea.getHeight() > 4.0f)
                {
                    g.saveState();
                    juce::Path clipPath;
                    clipPath.addRoundedRectangle (clipRect, 3.0f);
                    g.reduceClipRegion (clipPath);

                    const float pixelsPerSecond = pxPerBar / static_cast<float> (barSecs);
                    g.setColour (creamBright.withAlpha (0.78f));
                    for (const auto& ev : clip->events)
                    {
                        const bool isNoteOn = (ev.status & 0xf0) == 0x90 && ev.data2 > 0;
                        if (! isNoteOn)
                            continue;
                        const double ts = clip->sampleRate > 0.0 ? static_cast<double> (ev.timeSamples) / clip->sampleRate : 0.0;
                        const float nx = clipRect.getX() + static_cast<float> (ts) * pixelsPerSecond;
                        const float normPitch = juce::jlimit (0.0f, 1.0f, (static_cast<float> (ev.data1) - 36.0f) / 60.0f);
                        const float ny = noteArea.getBottom() - 2.0f - normPitch * (noteArea.getHeight() - 3.0f);
                        const float nw = juce::jmax (3.0f, 0.14f * pixelsPerSecond);
                        g.fillRoundedRectangle (nx, ny, nw, 2.4f, 1.0f);
                    }
                    g.restoreState();
                }

                g.setColour (juce::Colours::black.withAlpha (0.7f));
                g.drawRoundedRectangle (clipRect, 3.0f, 1.0f);
                if (muted)
                {
                    g.setColour (juce::Colour (0xaa0c0b0a));
                    g.fillRoundedRectangle (clipRect, 3.0f);
                }
            }
        }

        // ---- Live recording ghost ----------------------------------------------------
        if (transportMode == TransportMode::recording && armed && recordingSeconds > 0.01)
        {
            const float x1 = timeToX (0.0);
            const float x2 = timeToX (recordingSeconds);
            const auto recRect = juce::Rectangle<float> (x1, lane.getY() + 2.0f, juce::jmax (2.0f, x2 - x1), lane.getHeight() - 4.0f);
            const float pulse = 0.5f + 0.5f * std::sin (static_cast<float> (juce::Time::getMillisecondCounterHiRes() * 0.006));

            g.setColour (recordRed.withAlpha (0.18f + 0.08f * pulse));
            g.fillRoundedRectangle (recRect, 3.0f);
            g.setColour (recordRed.withAlpha (0.85f));
            g.drawRoundedRectangle (recRect, 3.0f, 1.2f);

            g.setFont (theme::font (9.0f, 2, 0.10f));
            g.setColour (juce::Colour (0xffffd9d2));
            g.drawText (mode == TrackMode::midi ? "RECORDING MIDI..." : "RECORDING AUDIO...",
                        recRect.withTrimmedLeft (5.0f), juce::Justification::centredLeft, recRect.getWidth() > 110.0f);
        }

        // ---- Armed marker on empty lane ------------------------------------------------
        if (armed && audioClips[static_cast<std::size_t> (t)] == nullptr && midiClips[static_cast<std::size_t> (t)] == nullptr
            && transportMode != TransportMode::recording)
        {
            g.setFont (theme::font (9.5f, 2, 0.12f));
            g.setColour (recordRed.withAlpha (0.72f));
            g.drawText (mode == TrackMode::midi ? juce::String ("ARMED  -  MIDI INPUT READY") : juce::String ("ARMED  -  WAITING FOR TAKE"),
                        lane.withTrimmedLeft (10.0f), juce::Justification::centredLeft, true);
        }
    }

    // ---- Range selection overlay ------------------------------------------------------
    if (hasSelection())
    {
        const float x1 = timeToX (selectionStart);
        const float x2 = timeToX (selectionEnd);
        const auto selRect = juce::Rectangle<float> (x1, kRulerHeight, juce::jmax (2.0f, x2 - x1), grid.getHeight());

        if (x2 >= grid.getX() && x1 <= grid.getRight())
        {
            g.saveState();
            juce::Path gridClip;
            gridClip.addRoundedRectangle (grid, 3.0f);
            g.reduceClipRegion (gridClip);

            // Warm erase tint over the chosen stretch of tape.
            g.setColour (recordRed.withAlpha (0.13f));
            g.fillRect (selRect);
            g.setColour (amber.withAlpha (0.08f));
            g.fillRect (selRect.withWidth (juce::jmin (3.0f, selRect.getWidth())));

            // Boundary lines and handles.
            g.setColour (amber.withAlpha (0.92f));
            g.fillRect (x1 - 1.0f, kRulerHeight, 2.0f, grid.getHeight());
            g.fillRect (x2 - 1.0f, kRulerHeight, 2.0f, grid.getHeight());
            g.setColour (amber.brighter (0.15f));
            g.fillRoundedRectangle (x1 - 3.5f, kRulerHeight - 3.0f, 7.0f, 8.0f, 1.6f);
            g.fillRoundedRectangle (x2 - 3.5f, kRulerHeight - 3.0f, 7.0f, 8.0f, 1.6f);

            g.restoreState();

            // Range readout chip along the bottom of the selection.
            const float chipW = 176.0f;
            const float chipX = juce::jlimit (grid.getX() + 4.0f, grid.getRight() - chipW - 4.0f, x1 + 4.0f);
            const juce::Rectangle<float> chip (chipX, grid.getBottom() - 22.0f, chipW, 17.0f);
            g.setColour (juce::Colour (0xe6151311));
            g.fillRoundedRectangle (chip, 3.0f);
            g.setColour (amber.withAlpha (0.8f));
            g.drawRoundedRectangle (chip, 3.0f, 0.9f);
            g.setFont (theme::font (9.5f, 2, 0.08f));
            g.setColour (creamBright);
            g.drawText (juce::String::fromUTF8("RANGE  ") + formatRangeSeconds (selectionStart)
                            + juce::String::fromUTF8("  \xE2\x80\x93  ") + formatRangeSeconds (selectionEnd)
                            + "  (" + juce::String (selectionEnd - selectionStart, 1) + " s)",
                        chip, juce::Justification::centred, false);
        }
    }

    // ---- Count-in overlay ------------------------------------------------------------
    if (transportMode == TransportMode::countIn)
    {
        const float progress = 1.0f - juce::jlimit (0.0f, 1.0f,
            static_cast<float> (countInRemainingBeats / static_cast<double> (kCountInBars * kBeatsPerBar)));
        const float sweepX = timeToX (static_cast<double> (progress) * barSecs * static_cast<double> (kCountInBars) * 0.5);

        // Shade everything after the count-in sweep.
        g.setColour (juce::Colour (0x66100e0c));
        g.fillRect (juce::Rectangle<float> (sweepX, kRulerHeight, grid.getRight() - sweepX, grid.getHeight()));

        g.setColour (amber.withAlpha (0.95f));
        g.drawVerticalLine (static_cast<int> (sweepX), kRulerHeight, grid.getBottom());

        const auto msg = juce::String::fromUTF8("COUNT-IN   \xC2\xB7   ") + juce::String (juce::jmax (1, countInBarsRemaining))
                       + (countInBarsRemaining > 1 ? " BARS" : " BAR") + juce::String::fromUTF8("  \xC2\xB7  ") + juce::String (countInRemainingBeats, 1) + " BEATS";
        const auto msgRect = juce::Rectangle<float> (0.0f, grid.getCentreY() - 17.0f, bounds.getWidth(), 34.0f);
        g.setColour (juce::Colour (0xdd12100e));
        g.fillRect (msgRect);
        g.setColour (amber.withAlpha (0.75f));
        g.drawHorizontalLine (static_cast<int> (msgRect.getY()), 20.0f, bounds.getWidth() - 20.0f);
        g.drawHorizontalLine (static_cast<int> (msgRect.getBottom()), 20.0f, bounds.getWidth() - 20.0f);

        g.setFont (theme::font (20.0f, 2, 0.14f));
        g.setColour (amber.withAlpha (0.22f));
        g.drawText (msg, msgRect.translated (0.0f, 0.0f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xffffd58a));
        g.drawText (msg, msgRect, juce::Justification::centred, false);
    }

    // ---- Playhead ----------------------------------------------------------------------
    if (transportMode != TransportMode::countIn)
    {
        const float px = timeToX (playheadSeconds);
        if (px >= grid.getX() - 0.5f && px <= grid.getRight() + 0.5f)
        {
            const auto phColour = transportMode == TransportMode::recording ? recordRed.brighter (0.25f)
                                                                            : amber;
            g.setColour (phColour.withAlpha (0.25f));
            g.fillRect (px - 2.5f, kRulerHeight, 5.0f, grid.getHeight());
            g.setColour (phColour);
            g.fillRect (px - 0.9f, kRulerHeight - 3.0f, 1.8f, grid.getHeight() + 3.0f);

            // Playhead cap.
            juce::Path cap;
            cap.startNewSubPath (px - 5.5f, kRulerHeight - 6.0f);
            cap.lineTo (px + 5.5f, kRulerHeight - 6.0f);
            cap.lineTo (px, kRulerHeight + 2.0f);
            cap.closeSubPath();
            g.setColour (phColour);
            g.fillPath (cap);
        }
    }

    // ---- Hover time cursor --------------------------------------------------------------
    if (hovering && ! draggingSeek && hoverX >= grid.getX() && hoverX <= grid.getRight())
    {
        g.setColour (creamBright.withAlpha (0.22f));
        g.drawVerticalLine (static_cast<int> (hoverX), kRulerHeight, grid.getBottom());
        if (transportMode == TransportMode::stopped || transportMode == TransportMode::playing)
        {
            const auto t = xToTime (hoverX);
            const auto label = formatRulerSeconds (t);
            const float tipW = 40.0f;
            const float tipX = juce::jlimit (grid.getX(), grid.getRight() - tipW, hoverX - tipW * 0.5f);
            g.setColour (juce::Colour (0xee1b1917));
            g.fillRoundedRectangle (tipX, grid.getY() + 3.0f, tipW, 15.0f, 3.0f);
            g.setColour (amber.withAlpha (0.7f));
            g.drawRoundedRectangle (tipX, grid.getY() + 3.0f, tipW, 15.0f, 3.0f, 0.8f);
            g.setFont (theme::font (10.0f, 2, 0.04f));
            g.setColour (creamBright);
            g.drawText (label, juce::Rectangle<float> (tipX, grid.getY() + 3.0f, tipW, 15.0f), juce::Justification::centred, false);
        }
    }

    // ---- Corner hint --------------------------------------------------------------------
    {
        const juce::Rectangle<float> hint (grid.getRight() - 304.0f, grid.getBottom() - 17.0f, 296.0f, 13.0f);
        g.setColour (juce::Colour (0xaa100e0c));
        g.fillRoundedRectangle (hint, 3.0f);
        g.setFont (theme::font (8.5f, 1, 0.08f));
        g.setColour (creamFaint.withAlpha (0.85f));
        g.drawText ("CLICK: PARK  /  DRAG RULER OR SHIFT-DRAG: SELECT RANGE  /  DEL: ERASE",
                    hint, juce::Justification::centred, false);
    }
}

void TapeTimeline::seekToMouse (float x)
{
    const auto grid = getGridArea();
    if (grid.getWidth() <= 1.0f)
        return;
    const double target = juce::jlimit (0.0, getViewSeconds() - 0.05, xToTime (juce::jlimit (grid.getX(), grid.getRight(), x)));
    playheadSeconds = juce::jmax (0.0, target);
    repaint();
    if (onSeek)
        onSeek (playheadSeconds);
}

void TapeTimeline::showContextMenu (const juce::MouseEvent& e)
{
    const auto grid = getGridArea();
    int lane = -1;
    if (e.position.y >= grid.getY() && e.position.y <= grid.getBottom())
    {
        for (int t = 0; t < kNumTracks; ++t)
        {
            if (getLaneArea (t).contains (e.position))
            {
                lane = t;
                break;
            }
        }
    }

    bool anyClip = false;
    for (int t = 0; t < kNumTracks; ++t)
        anyClip = anyClip || audioClips[static_cast<std::size_t> (t)] != nullptr
                           || midiClips[static_cast<std::size_t> (t)] != nullptr;

    const bool laneHasClip = lane >= 0
        && (audioClips[static_cast<std::size_t> (lane)] != nullptr
            || midiClips[static_cast<std::size_t> (lane)] != nullptr);
    const bool selected = hasSelection();

    juce::PopupMenu menu;
    menu.addSectionHeader ("TAPE EDIT");

    if (selected)
    {
        menu.addSectionHeader ("RANGE  " + formatRangeSeconds (selectionStart)
                               + juce::String::fromUTF8(" \xE2\x80\x93 ") + formatRangeSeconds (selectionEnd));
        if (lane >= 0)
            menu.addItem (10, "Clear range on Track " + juce::String (lane + 1), laneHasClip);
        menu.addItem (11, "Clear range on all tracks", anyClip);
        menu.addItem (12, "Deselect range");
        menu.addSeparator();
    }

    if (lane >= 0)
    {
        const auto mode = trackModes[static_cast<std::size_t> (lane)];
        menu.addItem (20, "Clear Track " + juce::String (lane + 1) + " take ("
                               + (mode == TrackMode::midi ? "MIDI" : "AUDIO") + ")",
                      laneHasClip);
    }
    menu.addItem (21, "Clear all tracks", anyClip);

    const double capturedStart = selectionStart;
    const double capturedEnd = selectionEnd;
    juce::Component::SafePointer<TapeTimeline> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (
                            juce::Rectangle<int> (e.getScreenX(), e.getScreenY(), 1, 1)),
                        [safe, lane, capturedStart, capturedEnd] (int result)
                        {
                            if (safe == nullptr || result == 0)
                                return;
                            if (result == 10 && safe->onClearRange)
                                safe->onClearRange (lane, capturedStart, capturedEnd);
                            else if (result == 11 && safe->onClearRange)
                                safe->onClearRange (-1, capturedStart, capturedEnd);
                            else if (result == 12)
                                safe->clearSelection();
                            else if (result == 20 && safe->onClearTrack)
                                safe->onClearTrack (lane);
                            else if (result == 21 && safe->onClearTrack)
                                safe->onClearTrack (-1);
                        });
}

void TapeTimeline::mouseDown (const juce::MouseEvent& e)
{
    if (e.x < static_cast<int> (kLabelColumn))
        return;

    if (e.mods.isPopupMenu())
    {
        showContextMenu (e);
        return;
    }

    if (transportMode == TransportMode::countIn || transportMode == TransportMode::recording)
        return;

    const auto grid = getGridArea();
    const auto ruler = getRulerArea();
    const bool clickOnRuler = ruler.contains (e.position);

    dragAnchorX = juce::jlimit (grid.getX(), grid.getRight(), e.position.x);
    dragAnchorSeconds = xToTime (dragAnchorX);
    dragStartedOnRuler = clickOnRuler;

    if (clickOnRuler || e.mods.isShiftDown())
    {
        dragMode = DragMode::rangePending;
        if (selectionActive)
        {
            selectionActive = false;
            selectionStart = 0.0;
            selectionEnd = 0.0;
            updateSelectionButtons();
            repaint();
        }
        return;
    }

    dragMode = DragMode::seek;
    draggingSeek = true;
    if (selectionActive)
        clearSelection();
    seekToMouse (e.position.x);
}

void TapeTimeline::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMode == DragMode::none)
        return;

    const auto grid = getGridArea();
    const float x = juce::jlimit (grid.getX(), grid.getRight(), e.position.x);

    if (dragMode == DragMode::seek)
    {
        seekToMouse (x);
        return;
    }

    if (dragMode == DragMode::rangePending && std::abs (x - dragAnchorX) > 2.5f)
    {
        const double t = xToTime (x);
        const double a = juce::jmax (0.0, juce::jmin (dragAnchorSeconds, t));
        const double b = juce::jmin (getViewSeconds(), juce::jmax (dragAnchorSeconds, t));
        if (b - a > 0.005)
        {
            selectionStart = a;
            selectionEnd = b;
            selectionActive = true;
            updateSelectionButtons();
            repaint();
        }
    }
}

void TapeTimeline::mouseUp (const juce::MouseEvent&)
{
    if (dragMode == DragMode::rangePending && ! selectionActive && dragStartedOnRuler)
    {
        // A plain ruler click parks the playhead at the clicked bar position.
        seekToMouse (dragAnchorX);
    }

    dragMode = DragMode::none;
    draggingSeek = false;
    dragStartedOnRuler = false;
    updateSelectionButtons();

    if (hasSelection())
        repaint();
}

void TapeTimeline::mouseMove (const juce::MouseEvent& e)
{
    hovering = true;
    hoverX = static_cast<float> (e.position.x);
    repaint();
}

void TapeTimeline::mouseExit (const juce::MouseEvent&)
{
    hovering = false;
    repaint();
}
} // namespace studio144
