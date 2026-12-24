#include "MainPanel.h"
#include "StudioLookAndFeel.h"
#include "Studio144Assets.h"

#include <cmath>

namespace studio144
{
using namespace theme;

namespace
{
juce::String formatTimecode (double seconds)
{
    if (seconds < 0.0)
        seconds = 0.0;
    const int totalCs = static_cast<int> (std::floor (seconds * 100.0 + 0.5));
    const int mins = totalCs / 6000;
    const int secs = (totalCs / 100) % 60;
    const int cs = totalCs % 100;
    return juce::String (mins).paddedLeft ('0', 2) + ":" + juce::String (secs).paddedLeft ('0', 2)
         + "." + juce::String (cs).paddedLeft ('0', 2);
}

juce::String formatPeakDb (float linearPeak)
{
    if (linearPeak <= 0.000001f)
        return "-inf";
    const float db = juce::Decibels::gainToDecibels (linearPeak, -80.0f);
    return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
}

juce::String formatGainDb (double gain, bool withUnit = true)
{
    if (gain <= 0.0001)
        return withUnit ? juce::String ("-inf dB") : juce::String ("-inf");
    const double db = juce::Decibels::gainToDecibels (gain, -60.0);
    return (db > 0.0 ? "+" : "") + juce::String (db, 1) + (withUnit ? " dB" : "");
}

juce::String formatDbKnob (double v)
{
    return (v > 0.0001 ? "+" : "") + juce::String (v, 1) + " dB";
}

juce::String formatAuxKnob (double v)
{
    if (v <= 0.0005)
        return "OFF";
    return juce::String (juce::Decibels::gainToDecibels (v, -60.0), 1) + " dB";
}

juce::String formatPanKnob (double v)
{
    if (std::abs (v) < 0.005)
        return "C";
    const int amount = static_cast<int> (std::lround (std::abs (v) * 100.0));
    return (v < 0.0 ? "L " : "R ") + juce::String (amount);
}

juce::String formatBpmKnob (double v)
{
    return (std::abs (v - std::round (v)) < 0.01 ? juce::String (static_cast<int> (std::round (v)))
                                                 : juce::String (v, 1)) + " BPM";
}

void drawInfoWell (juce::Graphics& g, juce::Rectangle<int> r)
{
    drawRecessedWell (g, r.toFloat(), 3.5f);
}

void drawCaption (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r,
                  juce::Colour colour = amber, float h = 15.0f, juce::Justification just = juce::Justification::centredLeft)
{
    g.setFont (theme::font (h, 2, 0.14f));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawText (text, r.translated (0, 1), just, false);
    g.setColour (colour);
    g.drawText (text, r, just, false);
}
} // namespace

//==============================================================================
// TrackStrip
//==============================================================================
TrackStrip::TrackStrip (AudioEngine& engineToUse, int trackIndex)
    : engine (engineToUse),
      track (trackIndex),
      modeSwitch ("AUDIO", "MIDI", theme::trackColour (trackIndex)),
      vu ("TRK " + juce::String (trackIndex + 1))
{
    const auto accent = theme::trackColour (track);

    muteButton = std::make_unique<StudioButton> ("MUTE", StudioButton::Style::ledToggle, amber);
    muteButton->setClickingTogglesState (true);
    muteButton->onClick = [this]
    {
        engine.setTrackMuted (track, muteButton->getToggleState());
        muted = muteButton->getToggleState();
        repaint();
    };
    addAndMakeVisible (*muteButton);

    armButton = std::make_unique<StudioButton> ("ARM", StudioButton::Style::ledToggle, recordRed);
    armButton->setClickingTogglesState (true);
    armButton->onClick = [this]
    {
        engine.setTrackArmed (track, armButton->getToggleState());
        armed = armButton->getToggleState();
        repaint();
    };
    addAndMakeVisible (*armButton);

    modeSwitch.onSelect = [this] (bool rightSelected)
    {
        if (syncing)
            return;
        applyModeToEngine (rightSelected ? TrackMode::midi : TrackMode::audio);
        syncFromEngine (false);
    };
    addAndMakeVisible (modeSwitch);

    routingCombo.setWantsKeyboardFocus (false);
    routingCombo.onChange = [this]
    {
        if (syncing)
            return;
        const int id = routingCombo.getSelectedId();
        if (id <= 0)
            return;

        if (mode == TrackMode::midi)
        {
            engine.setTrackMidiChannel (track, juce::jlimit (0, 16, id - 1));
        }
        else
        {
            const int routingIndex = juce::jlimit (0, 5, id - 1);
            engine.setTrackInputRouting (track, static_cast<InputRouting> (routingIndex));
        }
        syncFromEngine (false);
    };
    addAndMakeVisible (routingCombo);

    // ---- Insert slots ----------------------------------------------------------
    for (int i = 0; i < kInsertSlots; ++i)
    {
        const int slotId = trackSlotId (track, i);
        auto slot = std::make_unique<InsertSlotButton> (slotId, accent);
        slot->setSlotNumber (juce::String (i + 1));
        slot->onClick = [this] (int id) { if (onOpenBrowser) onOpenBrowser (id); };
        slot->onEdit = [this] (int id)
        {
            const auto info = engine.getSlotInfo (id);
            if (info.loaded && onOpenEditor)
                onOpenEditor (id);
            else if (onOpenBrowser)
                onOpenBrowser (id);
        };
        slot->onToggleBypass = [this] (int id)
        {
            engine.toggleBypass (id);
            refreshDynamic();
        };
        slot->onRemove = [this] (int id)
        {
            engine.removePluginAt (id);
            refreshDynamic();
        };
        insertSlots[static_cast<std::size_t> (i)] = std::move (slot);
        addAndMakeVisible (*insertSlots[static_cast<std::size_t> (i)]);
    }

    addAndMakeVisible (vu);
    addAndMakeVisible (meterLadder);

    // ---- Knobs: TRIM, LOW, HIGH, AUX, PAN ----------------------------------------
    auto makeKnob = [this, accent] (int index, const juce::String& caption,
                                    std::function<juce::String (double)> formatter)
    {
        auto k = std::make_unique<VintageKnob> (accent, caption, std::move (formatter));
        k->onValueChanged = [this, index] (double v)
        {
            if (syncing)
                return;
            switch (index)
            {
                case 0: engine.setTrackTrim (track, static_cast<float> (juce::Decibels::decibelsToGain (v))); break;
                case 1: engine.setTrackLowDb (track, static_cast<float> (v)); break;
                case 2: engine.setTrackHighDb (track, static_cast<float> (v)); break;
                case 3: engine.setTrackAuxSend (track, static_cast<float> (v)); break;
                case 4: engine.setTrackPan (track, static_cast<float> (v)); break;
                default: break;
            }
            repaint (plateRect().withTrimmedLeft (100));
        };
        addAndMakeVisible (*k);
        knobs[static_cast<std::size_t> (index)] = std::move (k);
    };

    makeKnob (0, "TRIM", [] (double v) { return formatDbKnob (v); });
    makeKnob (1, "LOW",  [] (double v) { return formatDbKnob (v); });
    makeKnob (2, "HIGH", [] (double v) { return formatDbKnob (v); });
    makeKnob (3, "AUX",  [] (double v) { return formatAuxKnob (v); });
    makeKnob (4, "PAN",  [] (double v) { return formatPanKnob (v); });

    knobs[0]->configure (-20.0, 20.0, 0.0, 0.0, 0.1);
    knobs[1]->configure (-12.0, 12.0, 0.0, 0.0, 0.1);
    knobs[2]->configure (-12.0, 12.0, 0.0, 0.0, 0.1);
    knobs[3]->configure (0.0, 1.0, 0.0, 0.0, 0.005);
    knobs[4]->configure (-1.0, 1.0, 0.0, 0.0, 0.01);

    // ---- Fader -------------------------------------------------------------------
    fader = std::make_unique<VintageFader> (accent, juce::String());
    fader->onValueChanged = [this] (double position)
    {
        if (syncing)
            return;
        engine.setTrackGain (track, theme::faderPositionToGain (static_cast<float> (position)));
        repaint (juce::Rectangle<int> (108, 326, 144, 166));
    };
    addAndMakeVisible (*fader);

    syncFromEngine (true);
}

TrackStrip::~TrackStrip() = default;

juce::Rectangle<int> TrackStrip::knobRect (int i) const
{
    return { 9 + i * 48, 258, 47, 60 };
}

void TrackStrip::applyModeToEngine (TrackMode newMode)
{
    engine.setTrackMode (track, newMode);
    mode = newMode;
    lastRoutingAvailability = -1;
    repaint();
}

int TrackStrip::computeRoutingKey() const
{
    const int inputs = engine.getInputChannelCount();
    if (engine.getTrackMode (track) == TrackMode::midi)
        return 0x10000 | (inputs << 8);
    int bits = 0;
    for (int r = 0; r < 6; ++r)
        if (engine.isRoutingAvailable (track, static_cast<InputRouting> (r)))
            bits |= (1 << r);
    return bits | (inputs << 8);
}

void TrackStrip::rebuildRoutingCombo()
{
    const juce::ScopedValueSetter<bool> sv (syncing, true);
    const auto engineMode = engine.getTrackMode (track);

    routingCombo.clear (juce::dontSendNotification);
    if (engineMode == TrackMode::midi)
    {
        routingCombo.addItem ("MIDI OMNI", 1);
        for (int ch = 1; ch <= 16; ++ch)
            routingCombo.addItem ("MIDI CH " + juce::String (ch), ch + 1);

        const int channel = juce::jlimit (0, 16, engine.getTrackMidiChannel (track));
        routingCombo.setSelectedId (channel + 1, juce::dontSendNotification);
        routingCombo.setTooltip ("MIDI input channel recorded and played on this track (OMNI = all channels)");
    }
    else
    {
        for (int r = 0; r < 6; ++r)
        {
            const auto routingValue = static_cast<InputRouting> (r);
            if (engine.isRoutingAvailable (track, routingValue))
                routingCombo.addItem (routingShortName (routingValue), r + 1);
        }

        int selectedId = static_cast<int> (engine.getTrackInputRouting (track)) + 1;
        if (routingCombo.indexOfItemId (selectedId) < 0)
            selectedId = routingCombo.getItemId (0);
        routingCombo.setSelectedId (selectedId, juce::dontSendNotification);
        routingCombo.setTooltip ("Audio interface input feeding this track. Inputs 3, 4 and 3+4 require a 4-channel interface and can be used by one track at a time.");
    }

    lastRoutingAvailability = computeRoutingKey();
}

void TrackStrip::syncFromEngine (bool force)
{
    const juce::ScopedValueSetter<bool> sv (syncing, true);

    const auto oldMode = mode;
    const auto oldRouteLabel = routeLabel;
    const bool oldArmed = armed;
    const bool oldMuted = muted;
    const double oldPan = knobs[4]->getValue();
    const double oldAux = knobs[3]->getValue();
    const double oldFader = fader->getValue();
    const double oldClipLength = clipLength;

    const auto engineMode = engine.getTrackMode (track);
    const bool modeChanged = engineMode != mode;
    mode = engineMode;
    modeSwitch.setRightSelected (mode == TrackMode::midi);

    // Routing / MIDI channel combo.
    const int key = computeRoutingKey();
    if (force || modeChanged || key != lastRoutingAvailability || routingCombo.getNumItems() == 0)
        rebuildRoutingCombo();
    else if (mode == TrackMode::midi)
    {
        const int wanted = juce::jlimit (0, 16, engine.getTrackMidiChannel (track)) + 1;
        if (routingCombo.getSelectedId() != wanted)
            routingCombo.setSelectedId (wanted, juce::dontSendNotification);
    }
    else
    {
        int wanted = static_cast<int> (engine.getTrackInputRouting (track)) + 1;
        if (routingCombo.indexOfItemId (wanted) < 0)
            wanted = routingCombo.getItemId (0);
        if (routingCombo.getSelectedId() != wanted)
            routingCombo.setSelectedId (wanted, juce::dontSendNotification);
    }

    armed = engine.isTrackArmed (track);
    muted = engine.isTrackMuted (track);
    armButton->setToggleState (armed, juce::dontSendNotification);
    muteButton->setToggleState (muted, juce::dontSendNotification);

    // Knob values.
    const double trimGain = engine.getTrackTrim (track);
    knobs[0]->setValue (trimGain <= 0.0001 ? -20.0 : juce::jlimit (-20.0, 20.0, static_cast<double> (juce::Decibels::gainToDecibels (static_cast<float> (trimGain)))),
                        juce::dontSendNotification);
    knobs[1]->setValue (juce::jlimit (-12.0, 12.0, static_cast<double> (engine.getTrackLowDb (track))), juce::dontSendNotification);
    knobs[2]->setValue (juce::jlimit (-12.0, 12.0, static_cast<double> (engine.getTrackHighDb (track))), juce::dontSendNotification);
    knobs[3]->setValue (juce::jlimit (0.0, 1.0, static_cast<double> (engine.getTrackAuxSend (track))), juce::dontSendNotification);
    knobs[4]->setValue (juce::jlimit (-1.0, 1.0, static_cast<double> (engine.getTrackPan (track))), juce::dontSendNotification);

    fader->setValue (gainToFaderPosition (static_cast<float> (engine.getTrackGain (track))), juce::dontSendNotification);

    routing = engine.getTrackInputRouting (track);
    clipLength = engine.getTrackClipLengthSeconds (track);

    if (mode == TrackMode::midi)
    {
        const int ch = engine.getTrackMidiChannel (track);
        routeLabel = ch == 0 ? juce::String ("MIDI OMNI") : "MIDI CH " + juce::String (ch);
    }
    else
    {
        routeLabel = routingName (routing);
    }

    // This runs at timer rate: only request a strip repaint when something it draws changed.
    const bool visualChanged = force || oldMode != mode || oldRouteLabel != routeLabel
                            || oldArmed != armed || oldMuted != muted
                            || std::abs (oldPan - knobs[4]->getValue()) > 0.0005
                            || std::abs (oldAux - knobs[3]->getValue()) > 0.0005
                            || std::abs (oldFader - fader->getValue()) > 0.0005;
    const bool lengthChanged = std::abs (oldClipLength - clipLength) > 0.005;

    if (visualChanged)
        repaint();
    else if (lengthChanged)
        repaint (plateRect());

    refreshDynamic();
}

void TrackStrip::refreshDynamic()
{
    for (int i = 0; i < kInsertSlots; ++i)
        insertSlots[static_cast<std::size_t> (i)]->setInfo (engine.getSlotInfo (trackSlotId (track, i)));

    const float newPeak = engine.getTrackMeter (track);
    vu.setLevel (newPeak);
    meterLadder.setLevel (newPeak);

    const float shownPeak = newPeak;
    const double newClipLength = engine.getTrackClipLengthSeconds (track);
    const bool peakChanged = std::abs (newPeak - peak) > 0.002f;
    const bool lengthChanged = std::abs (newClipLength - clipLength) > 0.005;
    peak = shownPeak;
    if (lengthChanged)
        clipLength = newClipLength;

    // The plate's peak readout changes at meter rate; repaint only that small region.
    if (peakChanged || lengthChanged)
        repaint (plateRect());

    // Keep fader-region read-outs (gain / pan / route) fresh when they change elsewhere.
    if (engine.isTrackArmed (track) != armed || engine.isTrackMuted (track) != muted)
    {
        armed = engine.isTrackArmed (track);
        muted = engine.isTrackMuted (track);
        armButton->setToggleState (armed, juce::dontSendNotification);
        muteButton->setToggleState (muted, juce::dontSendNotification);
        repaint();
    }
}

void TrackStrip::resized()
{
    muteButton->setBounds (128, 10, 46, 22);
    armButton->setBounds (178, 10, 72, 22);

    modeSwitch.setBounds (modeRect());
    routingCombo.setBounds (routingRect());

    for (int i = 0; i < kInsertSlots; ++i)
        insertSlots[static_cast<std::size_t> (i)]->setBounds (slotRect (i));

    vu.setBounds (vuRect());
    meterLadder.setBounds (ladderRect());

    for (int i = 0; i < 5; ++i)
        knobs[static_cast<std::size_t> (i)]->setBounds (knobRect (i));

    fader->setBounds (faderRect());
}

void TrackStrip::paint (juce::Graphics& g)
{
    const auto accent = theme::trackColour (track);
    const auto bounds = getLocalBounds().toFloat();

    // ---- Strip chassis -------------------------------------------------------------
    drawBrushedPanel (g, bounds.reduced (1.0f), 8.0f, false, accent.withAlpha (0.045f));

    // Top highlight band in the track colour.
    {
        juce::Path band;
        band.addRoundedRectangle (3.0f, 3.0f, bounds.getWidth() - 6.0f, 5.0f, 2.5f);
        juce::ColourGradient bg (accent.withAlpha (0.85f), 0.0f, 0.0f,
                                 accent.withAlpha (0.25f), bounds.getWidth(), 0.0f, false);
        g.setGradientFill (bg);
        g.fillPath (band);
    }

    // ---- Track badge ----------------------------------------------------------------
    {
        const auto r = juce::Rectangle<float> (8.0f, 8.0f, 112.0f, 26.0f);
        drawRecessedWell (g, r, 4.0f);

        // Colour block.
        const juce::Rectangle<float> block (r.getX() + 3.0f, r.getY() + 3.0f, 26.0f, r.getHeight() - 6.0f);
        juce::ColourGradient bg (accent.brighter (0.25f), block.getX(), block.getY(),
                                 accent.darker (0.35f), block.getX(), block.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (block, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawRoundedRectangle (block, 3.0f, 1.0f);

        g.setFont (theme::font (19.0f, 2, 0.0f));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawText (juce::String (track + 1), block.translated (0.0f, 1.0f), juce::Justification::centred, false);
        g.setColour (ink);
        g.drawText (juce::String (track + 1), block, juce::Justification::centred, false);

        g.setFont (theme::font (11.5f, 2, 0.16f));
        g.setColour (muted ? creamFaint : creamBright);
        g.drawText ("TRACK " + juce::String (track + 1),
                    juce::Rectangle<float> (block.getRight() + 7.0f, r.getY(), 70.0f, r.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    // ---- Inserts caption -------------------------------------------------------------
    drawCaption (g, "INSERTS", { 10, 70, 80, 12 }, creamFaint, 9.5f);
    drawCaption (g, juce::String::fromUTF8("4 \xC3\x97 ") + juce::String (routeLabel), { 100, 70, 150, 12 },
                 mode == TrackMode::midi ? blue.withAlpha (0.9f) : accent.withAlpha (0.9f), 9.5f,
                 juce::Justification::centredRight);

    // ---- VU + ladder ----------------------------------------------------------------
    // (VuMeter and LedLadder are child components painted at their bounds.)

    // ---- Level / route plate next to the VU --------------------------------------------
    {
        const auto plate = plateRect();
        drawInfoWell (g, plate);
        auto inner = plate.reduced (7, 4);

        g.setFont (theme::font (9.0f, 2, 0.14f));
        g.setColour (creamFaint);
        g.drawText ("PEAK", inner.removeFromTop (12), juce::Justification::centredLeft, false);

        const auto peakColour = peak > 0.98f ? meterRed.brighter (0.25f)
                             : peak > 0.001f ? vfdMint
                                             : vfdDim;
        g.setFont (theme::font (13.0f, 2, 0.02f));
        g.setColour (peakColour);
        g.drawText (formatPeakDb (peak), inner.removeFromTop (15), juce::Justification::centredLeft, false);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRect (inner.removeFromTop (2).withTrimmedTop (1));

        g.setFont (theme::font (10.0f, 2, 0.04f));
        g.setColour (armed ? recordRed.brighter (0.25f) : (muted ? creamFaint : cream));
        g.drawFittedText (routeLabel, inner.removeFromTop (15), juce::Justification::centredLeft, 1);

        auto takeLine = clipLength > 0.005 ? "TAKE " + juce::String (clipLength, 1) + " s" : juce::String ("NO TAKE");
        g.setFont (theme::font (9.5f, 1, 0.05f));
        g.setColour (clipLength > 0.005 ? amber.withAlpha (0.9f) : creamFaint.withAlpha (0.8f));
        g.drawText (takeLine, inner, juce::Justification::centredLeft, false);
    }

    // ---- Knob row is painted by the knob children ----------------------------------------

    // ---- Lower section: fader + peak ladder + read-out plate ------------------------------
    drawCaption (g, "LEVEL", { 6, 312, 80, 12 }, creamFaint, 9.0f, juce::Justification::centred);

    {
        const juce::Rectangle<float> faderWell (4.0f, 326.0f, 84.0f, 172.0f);
        drawInfoWell (g, faderWell.toNearestInt());
    }
    {
        const juce::Rectangle<float> readout (108.0f, 330.0f, 142.0f, 162.0f);
        drawInfoWell (g, readout.toNearestInt());
        const auto inner = readout.reduced (9.0f, 7.0f);

        g.setFont (theme::font (9.5f, 2, 0.16f));
        g.setColour (amber.withAlpha (0.85f));
        g.drawText ("CHANNEL LEVEL", inner.withHeight (12.0f), juce::Justification::centredLeft, false);

        const double gain = static_cast<double> (theme::faderPositionToGain (static_cast<float> (fader->getValue())));
        g.setFont (theme::font (27.0f, 2, 0.01f));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawText (formatGainDb (gain), inner.withTrimmedTop (14.0f).withHeight (32.0f).translated (0.0f, 1.0f),
                    juce::Justification::centredLeft, false);
        g.setColour (vfdMint);
        g.drawText (formatGainDb (gain), inner.withTrimmedTop (14.0f).withHeight (32.0f),
                    juce::Justification::centredLeft, false);

        float y = inner.getY() + 49.0f;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (inner.getX(), y, inner.getWidth(), 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRect (inner.getX(), y + 1.0f, inner.getWidth(), 1.0f);
        y += 6.0f;

        auto line = [&] (const juce::String& label, const juce::String& value, juce::Colour valueColour)
        {
            g.setFont (theme::font (9.5f, 2, 0.13f));
            g.setColour (creamFaint);
            g.drawText (label, juce::Rectangle<float> (inner.getX(), y, 46.0f, 15.0f), juce::Justification::centredLeft, false);
            g.setFont (theme::font (11.5f, 2, 0.02f));
            g.setColour (valueColour);
            g.drawText (value, juce::Rectangle<float> (inner.getX() + 46.0f, y, inner.getWidth() - 46.0f, 15.0f),
                        juce::Justification::centredLeft, true);
            y += 17.0f;
        };

        line ("PAN", formatPanKnob (knobs[4]->getValue()), creamBright);
        line ("AUX", formatAuxKnob (knobs[3]->getValue()), knobs[3]->getValue() > 0.001 ? amber : creamDim);
        line ("ROUTE", routeLabel, mode == TrackMode::midi ? blue.brighter (0.3f) : creamBright);
        line ("STATE", armed ? "ARMED" : (muted ? "MUTED" : (clipLength > 0.005 ? "TAKE READY" : "IDLE")),
              armed ? recordRed.brighter (0.3f) : (muted ? creamDim : creamBright));

        g.setFont (theme::font (8.5f, 1, 0.06f));
        g.setColour (creamFaint.withAlpha (0.75f));
        g.drawText ("DBL-CLICK KNOBS / FADER TO RESET",
                    readout.withTrimmedLeft (8.0f).withTrimmedRight (8.0f).removeFromBottom (13.0f),
                    juce::Justification::centred, false);
    }
}

//==============================================================================
// MainPanel
//==============================================================================
MainPanel::MainPanel (AudioEngine& engineToUse) : engine (engineToUse)
{
    logoImage = juce::ImageFileFormat::loadFrom (Studio144Assets::onctom_logo_png,
                                                 static_cast<std::size_t> (Studio144Assets::onctom_logo_pngSize));

    // ---- Header buttons ----------------------------------------------------------
    auto makeHeaderButton = [this] (std::unique_ptr<StudioButton>& button, const juce::String& text,
                                    juce::Colour accent, std::function<void()> action)
    {
        button = std::make_unique<StudioButton> (text, StudioButton::Style::flat, accent);
        button->onClick = std::move (action);
        addAndMakeVisible (*button);
    };

    makeHeaderButton (newButton, "NEW", amber, [this] { if (onNewProject) onNewProject(); });
    makeHeaderButton (openButton, "OPEN", amber, [this] { if (onOpenProject) onOpenProject(); });
    makeHeaderButton (saveButton, "SAVE", amber, [this] { if (onSaveProject) onSaveProject(); });
    makeHeaderButton (exportButton, "EXPORT MIX", orange, [this] { if (onExportMix) onExportMix(); });
    makeHeaderButton (pluginsButton, "PLUG-INS", amber, [this] { if (onOpenPluginBrowser) onOpenPluginBrowser (-1); });
    makeHeaderButton (settingsButton, "SETTINGS", amber, [this] { if (onOpenSettings) onOpenSettings(); });

    // ---- Transport keys ----------------------------------------------------------
    auto makeKey = [this] (std::unique_ptr<StudioButton>& button, const juce::String& text,
                           StudioButton::Glyph glyph, juce::Colour accent, std::function<void()> action)
    {
        button = std::make_unique<StudioButton> (text, StudioButton::Style::chunky, accent, glyph);
        button->onClick = std::move (action);
        addAndMakeVisible (*button);
    };

    makeKey (rewButton, "REW", StudioButton::Glyph::rewind, amber, [this] { handleTransportSeekBars (-2); });
    makeKey (ffButton, "FF", StudioButton::Glyph::forward, amber, [this] { handleTransportSeekBars (2); });
    makeKey (stopButton, "STOP", StudioButton::Glyph::stop, cream, [this]
    {
        engine.requestStop();
        setStatusMessage (engine.getTransportMode() == TransportMode::recording ? "Stopping and finalising the take..." : "Stopped.");
    });
    makeKey (playButton, "PLAY", StudioButton::Glyph::play, green, [this]
    {
        const auto mode = engine.getTransportMode();
        if (mode == TransportMode::playing)
        {
            engine.requestStop();
            setStatusMessage ("Stopped.");
        }
        else if (mode == TransportMode::stopped)
        {
            engine.requestPlay();
            setStatusMessage ("Playing.");
        }
        else
        {
            setStatusMessage ("Stop the recording pass before starting playback.", true);
        }
    });
    makeKey (recButton, "REC", StudioButton::Glyph::record, recordRed, [this] { handleRecordButton(); });
    makeKey (rtzButton, "RTZ", StudioButton::Glyph::rtz, amber, [this]
    {
        engine.requestRtz();
        setStatusMessage ("Returned to zero.");
    });

    // ---- Tempo -------------------------------------------------------------------
    tempoKnob = std::make_unique<VintageKnob> (amber, "TEMPO", [] (double v) { return formatBpmKnob (v); });
    tempoKnob->configure (40.0, 240.0, 120.0, 120.0, 0.5, 120.0);
    tempoKnob->onValueChanged = [this] (double v)
    {
        engine.setBpm (v);
        repaint (transportArea());
    };
    addAndMakeVisible (*tempoKnob);

    addAndMakeVisible (display);

    // ---- Track strips --------------------------------------------------------------
    for (int t = 0; t < kNumTracks; ++t)
    {
        auto strip = std::make_unique<TrackStrip> (engine, t);
        strip->onOpenBrowser = [this] (int slotId) { if (onOpenPluginBrowser) onOpenPluginBrowser (slotId); };
        strip->onOpenEditor = [this] (int slotId) { if (onOpenPluginEditor) onOpenPluginEditor (slotId); };
        strips[static_cast<std::size_t> (t)] = std::move (strip);
        addAndMakeVisible (*strips[static_cast<std::size_t> (t)]);
    }

    // ---- Timeline ------------------------------------------------------------------
    timeline.onSeek = [this] (double seconds)
    {
        const double sr = engine.getSampleRate();
        engine.requestSeek (static_cast<juce::int64> (std::llround (seconds * sr)));
        setStatusMessage ("Parked at " + formatTimecode (seconds) + ".");
    };
    timeline.onClearTrack = [this] (int track)
    {
        if (onClearTrack)
            onClearTrack (track);
    };
    timeline.onClearRange = [this] (int track, double startSeconds, double endSeconds)
    {
        if (onClearRange)
            onClearRange (track, startSeconds, endSeconds);
    };
    addAndMakeVisible (timeline);

    // ---- Send / return bus -----------------------------------------------------------
    for (int i = 0; i < kInsertSlots; ++i)
    {
        const int id = sendReturnSlotId (i);
        auto slot = std::make_unique<InsertSlotButton> (id, amber);
        slot->setSlotNumber (juce::String (i + 1));
        slot->onClick = [this] (int slotId) { if (onOpenPluginBrowser) onOpenPluginBrowser (slotId); };
        slot->onEdit = [this] (int slotId)
        {
            const auto info = engine.getSlotInfo (slotId);
            if (info.loaded && onOpenPluginEditor)
                onOpenPluginEditor (slotId);
            else if (onOpenPluginBrowser)
                onOpenPluginBrowser (slotId);
        };
        slot->onToggleBypass = [this] (int slotId) { engine.toggleBypass (slotId); refreshRightColumn(); };
        slot->onRemove = [this] (int slotId) { engine.removePluginAt (slotId); refreshRightColumn(); };
        auxSlots[static_cast<std::size_t> (i)] = std::move (slot);
        addAndMakeVisible (*auxSlots[static_cast<std::size_t> (i)]);
    }

    auxReturnKnob = std::make_unique<VintageKnob> (amber, "AUX RETURN", [] (double v) { return formatAuxKnob (v); });
    auxReturnKnob->configure (0.0, 1.0, 0.8, 0.8, 0.005);
    auxReturnKnob->onValueChanged = [this] (double v)
    {
        engine.setAuxReturnGain (static_cast<float> (v));
        repaint (juce::Rectangle<int> (1120, 294, 340, 74));
    };
    addAndMakeVisible (*auxReturnKnob);

    addAndMakeVisible (auxVu);
    addAndMakeVisible (auxLadder);

    // ---- Master section ---------------------------------------------------------------
    for (int i = 0; i < kInsertSlots; ++i)
    {
        const int id = masterSlotId (i);
        auto slot = std::make_unique<InsertSlotButton> (id, vfdMint);
        slot->setSlotNumber (juce::String (i + 1));
        slot->onClick = [this] (int slotId) { if (onOpenPluginBrowser) onOpenPluginBrowser (slotId); };
        slot->onEdit = [this] (int slotId)
        {
            const auto info = engine.getSlotInfo (slotId);
            if (info.loaded && onOpenPluginEditor)
                onOpenPluginEditor (slotId);
            else if (onOpenPluginBrowser)
                onOpenPluginBrowser (slotId);
        };
        slot->onToggleBypass = [this] (int slotId) { engine.toggleBypass (slotId); refreshRightColumn(); };
        slot->onRemove = [this] (int slotId) { engine.removePluginAt (slotId); refreshRightColumn(); };
        masterSlots[static_cast<std::size_t> (i)] = std::move (slot);
        addAndMakeVisible (*masterSlots[static_cast<std::size_t> (i)]);
    }

    masterKnob = std::make_unique<VintageKnob> (amber, "MASTER", [] (double v) { return formatAuxKnob (v); });
    masterKnob->configure (0.0, 1.2, 0.8, 0.8, 0.005);
    masterKnob->onValueChanged = [this] (double v)
    {
        engine.setMasterGain (v);
        refreshRightColumn();
    };
    addAndMakeVisible (*masterKnob);

    addAndMakeVisible (masterVuL);
    addAndMakeVisible (masterVuR);
    addAndMakeVisible (masterLadderL);
    addAndMakeVisible (masterLadderR);

    setSize (kCanvasWidth, kCanvasHeight);
    syncControlsFromEngine();
}

MainPanel::~MainPanel() = default;

void MainPanel::resized()
{
    // Header buttons.
    {
        const int y = 20, h = 30;
        auto place = [y, h] (juce::Component& c, int x, int w) { c.setBounds (x, y, w, h); };
        place (*newButton, 940, 66);
        place (*openButton, 1012, 66);
        place (*saveButton, 1084, 66);
        place (*exportButton, 1156, 112);
        place (*pluginsButton, 1274, 92);
        place (*settingsButton, 1372, 88);
    }

    // Transport.
    {
        std::unique_ptr<StudioButton>* keys[] { &rewButton, &ffButton, &stopButton, &playButton, &recButton, &rtzButton };
        for (int i = 0; i < 6; ++i)
            keys[i]->get()->setBounds (50 + i * 74, 70, 66, 76);

        display.setBounds (498, 70, 496, 76);
        tempoKnob->setBounds (1002, 67, 86, 82);
    }

    // Track strips.
    for (int t = 0; t < kNumTracks; ++t)
        strips[static_cast<std::size_t> (t)]->setBounds (40 + t * 268, 160, 258, 506);

    timeline.setBounds (timelineArea());

    // Send / return bus.
    for (int i = 0; i < kInsertSlots; ++i)
        auxSlots[static_cast<std::size_t> (i)]->setBounds (1126, 198 + i * 24, 322, 22);
    auxReturnKnob->setBounds (1124, 298, 78, 68);
    auxVu.setBounds (1208, 301, 108, 60);
    auxLadder.setBounds (1322, 304, 16, 54);

    // Master section.
    for (int i = 0; i < kInsertSlots; ++i)
        masterSlots[static_cast<std::size_t> (i)]->setBounds (1126, 434 + i * 24, 322, 22);
    masterVuL.setBounds (1126, 536, 104, 58);
    masterVuR.setBounds (1236, 536, 104, 58);
    masterLadderL.setBounds (1346, 541, 13, 48);
    masterLadderR.setBounds (1362, 541, 13, 48);
    masterKnob->setBounds (1380, 528, 68, 72);
}

//==============================================================================
void MainPanel::handleRecordButton()
{
    const auto mode = engine.getTransportMode();
    if (mode == TransportMode::countIn || mode == TransportMode::recording)
    {
        engine.requestStop();
        setStatusMessage ("Stopping recording and finalising the take...");
        return;
    }

    juce::String error;
    if (! engine.requestRecord (error))
    {
        setAlert (error.toUpperCase(), true, 4500);
        setStatusMessage (error, true);
        return;
    }

    setStatusMessage ("Two-bar count-in started. Recording begins after 8 clicks.");
    setAlert (juce::String::fromUTF8("COUNT-IN  \xC2\xB7  2 BARS  \xC2\xB7  GET READY"), false, 2500);
}

void MainPanel::handleTransportSeekBars (int bars)
{
    const auto mode = engine.getTransportMode();
    if (mode == TransportMode::countIn || mode == TransportMode::recording)
    {
        setStatusMessage ("Stop the recording pass before winding the tape.", true);
        return;
    }

    const double sr = engine.getSampleRate();
    const double barSamples = (60.0 / juce::jmax (20.0, engine.getBpm())) * static_cast<double> (kBeatsPerBar) * sr;
    const auto target = juce::jmax<juce::int64> (0, engine.getTransportSample()
                                                    + static_cast<juce::int64> (std::llround (static_cast<double> (bars) * barSamples)));
    engine.requestSeek (target);
}

void MainPanel::buildTransportData()
{
    SegmentDisplay::Data data;
    const auto mode = engine.getTransportMode();
    const double sr = engine.getSampleRate();
    const double currentBpm = engine.getBpm();

    if (mode == TransportMode::countIn)
    {
        const double remaining = static_cast<double> (engine.getCountInRemainingSamples()) / juce::jmax (1.0, sr);
        data.timeText = "-" + formatTimecode (remaining);
        const int barsLeft = juce::jmax (1, engine.getCountInBarsRemaining());
        data.statusText = juce::String::fromUTF8("COUNT-IN  \xC2\xB7  ") + juce::String (barsLeft) + (barsLeft > 1 ? " BARS LEFT" : " BAR LEFT");
    }
    else
    {
        data.timeText = formatTimecode (engine.getTransportSeconds());
        switch (mode)
        {
            case TransportMode::stopped:   data.statusText = juce::String::fromUTF8("STOPPED  \xC2\xB7  TAPE PARKED"); break;
            case TransportMode::countIn:   data.statusText = juce::String::fromUTF8("COUNT-IN  \xC2\xB7  STAND BY"); break;
            case TransportMode::playing:   data.statusText = juce::String::fromUTF8("PLAYING  \xC2\xB7  TAPE RUNNING"); break;
            case TransportMode::recording: data.statusText = juce::String::fromUTF8("RECORDING  \xC2\xB7  CAPTURING"); break;
        }
    }
    data.mode = mode;

    int armedCount = 0;
    juce::StringArray armedNames;
    for (int t = 0; t < kNumTracks; ++t)
    {
        if (engine.isTrackArmed (t))
        {
            ++armedCount;
            armedNames.add (juce::String (t + 1));
        }
    }

    const auto bpmText = std::abs (currentBpm - std::round (currentBpm)) < 0.01
                             ? juce::String (static_cast<int> (std::round (currentBpm)))
                             : juce::String (currentBpm, 1);
    data.line1 = projectTitle + juce::String::fromUTF8("   \xC2\xB7   ") + bpmText + juce::String::fromUTF8(" BPM   \xC2\xB7   4/4");
    data.line2 = "ARMED " + (armedCount > 0 ? armedNames.joinIntoString ("+") : juce::String ("NONE"))
               + juce::String::fromUTF8("   \xC2\xB7   ") + juce::String (sr / 1000.0, 1) + juce::String::fromUTF8(" kHz   \xC2\xB7   ")
               + juce::String (engine.getInputChannelCount()) + " IN";

    if (alertText.isNotEmpty())
    {
        data.alertText = alertText;
        data.alertActive = alertIsError || mode == TransportMode::countIn;
    }
    else if (mode == TransportMode::countIn)
    {
        data.alertText = juce::String::fromUTF8("CLICK TRACK ON  \xC2\xB7  RECORDING STARTS AFTER THE COUNT-IN");
        data.alertActive = true;
    }
    else if (mode == TransportMode::recording)
    {
        data.alertText = "CAPTURING " + juce::String (armedCount) + " TRACK" + (armedCount == 1 ? "" : "S")
                       + juce::String::fromUTF8("  \xC2\xB7  MAX 3:00 PER PASS");
        data.alertActive = false;
    }
    else if (mode == TransportMode::playing)
    {
        data.alertText = juce::String::fromUTF8("SPACE STOP  \xC2\xB7  R RECORD  \xC2\xB7  HOME RTZ");
        data.alertActive = false;
    }

    display.setData (data);

    // Transport key lamps.
    playButton->setToggleState (mode == TransportMode::playing, juce::dontSendNotification);
    recButton->setToggleState (mode == TransportMode::recording || mode == TransportMode::countIn, juce::dontSendNotification);
    stopButton->setToggleState (mode == TransportMode::stopped, juce::dontSendNotification);
    rewButton->setToggleState (false, juce::dontSendNotification);
    ffButton->setToggleState (false, juce::dontSendNotification);
    rtzButton->setToggleState (false, juce::dontSendNotification);

    // Session info panel lines.
    infoLineA = juce::String::fromUTF8("CLOCK   4/4   \xC2\xB7   COUNT-IN   2 BARS   \xC2\xB7   1320 / 880 Hz CLICK");
    infoLineB = engine.getAudioDeviceDescription().toUpperCase();
    if (infoLineB.isEmpty())
        infoLineB = "NO AUDIO DEVICE";
}

void MainPanel::refreshRightColumn()
{
    for (int i = 0; i < kInsertSlots; ++i)
    {
        auxSlots[static_cast<std::size_t> (i)]->setInfo (engine.getSlotInfo (sendReturnSlotId (i)));
        masterSlots[static_cast<std::size_t> (i)]->setInfo (engine.getSlotInfo (masterSlotId (i)));
    }

    auxPeak = engine.getAuxMeter();
    auxVu.setLevel (auxPeak);
    auxLadder.setLevel (auxPeak);

    masterPeakL = engine.getMasterMeterL();
    masterPeakR = engine.getMasterMeterR();
    masterVuL.setLevel (masterPeakL);
    masterVuR.setLevel (masterPeakR);
    masterLadderL.setLevel (masterPeakL);
    masterLadderR.setLevel (masterPeakR);

    const auto newAuxText = formatPeakDb (auxPeak);
    const auto gainText = formatGainDb (engine.getMasterGain());
    const auto newMasterText = "L " + formatPeakDb (masterPeakL) + "    R " + formatPeakDb (masterPeakR) + "    GAIN " + gainText;

    if (newAuxText != auxInfoText)
    {
        auxInfoText = newAuxText;
        repaint (juce::Rectangle<int> (1340, 296, 112, 72));
    }
    if (newMasterText != masterInfoText)
    {
        masterInfoText = newMasterText;
        repaint (juce::Rectangle<int> (1122, 600, 330, 60));
    }
}

void MainPanel::refreshFromEngine()
{
    // ---- Project header state ---------------------------------------------------------
    const auto& name = engine.getProjectName();
    const auto upperName = name.toUpperCase();
    const bool hasFolder = engine.hasProjectFolder();
    juce::String sub;
    if (hasFolder)
    {
        const auto& folder = engine.getProjectFolder();
        sub = "FOLDER  " + folder.getFileName() + juce::String::fromUTF8("   \xC2\xB7   ") + folder.getParentDirectory().getFullPathName();
    }
    else
    {
        sub = juce::String::fromUTF8("UNSAVED  \xC2\xB7  PRESS SAVE TO CREATE A PROJECT FOLDER");
    }
    const bool dirtyNow = engine.isDirty() || ! hasFolder;

    if (upperName != projectTitle || sub != projectSubtitle || dirtyNow != projectDirty || hasFolder != projectHasFolder)
    {
        projectTitle = upperName;
        projectSubtitle = sub;
        projectDirty = dirtyNow;
        projectHasFolder = hasFolder;
        repaint (juce::Rectangle<int> (428, 12, 500, 48));
    }

    // ---- Alert expiry ---------------------------------------------------------------------
    if (alertText.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() > alertUntilMs)
    {
        alertText.clear();
        alertIsError = false;
    }

    // ---- Plug-in scan state ----------------------------------------------------------------
    const bool scanning = engine.isPluginScanRunning();
    if (scanning && ! lastScanRunning)
    {
        lastScanRunning = true;
        lastScanStatusText.clear();
        setStatusExtra ("SCANNING PLUG-INS");
        setAlert ("SCANNING PLUG-IN LIBRARY...", false, 600000);
    }
    if (scanning)
    {
        const int done = engine.getPluginScanCompletedCount();
        const int total = engine.getPluginScanTotalCount();
        const auto current = engine.getPluginScanCurrentName();
        juce::String status = total > 0
                                  ? "Scanning plug-ins  " + juce::String (done) + " / " + juce::String (total)
                                        + (current.isNotEmpty() ? "  -  " + current : juce::String())
                                  : juce::String ("Scanning standard plug-in folders...");
        if (status != lastScanStatusText)
        {
            lastScanStatusText = status;
            setStatusMessage (status);
        }
    }
    else if (! scanning && lastScanRunning)
    {
        lastScanRunning = false;
        lastScanStatusText.clear();
        setStatusMessage (juce::String::fromUTF8("Plug-in library scan complete  \xC2\xB7  ") + juce::String (engine.getAvailablePlugins().size()) + " plug-in(s) available.");
        setStatusExtra (juce::String());
        setAlert (juce::String::fromUTF8("LIBRARY SCAN COMPLETE  \xC2\xB7  ") + juce::String (engine.getAvailablePlugins().size()) + " PLUG-INS", false, 3500);
        refreshRightColumn();
        for (auto& s : strips)
            s->syncFromEngine (false);
    }

    buildTransportData();

    for (auto& s : strips)
    {
        s->syncFromEngine (false);
        s->refreshDynamic();
    }

    timeline.updateFromEngine (engine);
    refreshRightColumn();

    const int inputsNow = engine.getInputChannelCount();
    if (inputsNow != lastInputChannels)
    {
        lastInputChannels = inputsNow;
        repaint (transportArea());
    }

    const double t = engine.getTransportSeconds();
    const int modeNow = static_cast<int> (engine.getTransportMode());
    if (std::abs (t - lastTransportSeconds) > 0.0005 || modeNow != lastTransportMode)
    {
        lastTransportSeconds = t;
        lastTransportMode = modeNow;
        repaint (transportArea());
    }
}

bool MainPanel::getTimelineSelection (double& startSeconds, double& endSeconds) const
{
    if (! timeline.hasSelection())
        return false;
    startSeconds = timeline.getSelectionStart();
    endSeconds = timeline.getSelectionEnd();
    return true;
}

void MainPanel::triggerClearSelectedRange()
{
    double start = 0.0, end = 0.0;
    if (getTimelineSelection (start, end) && onClearRange)
        onClearRange (-1, start, end);
}

void MainPanel::syncControlsFromEngine()
{
    timeline.clearSelection();
    {
        // Setting slider values without notification keeps this re-entrancy free.
        tempoKnob->setValue (juce::jlimit (40.0, 240.0, engine.getBpm()), juce::dontSendNotification);
        auxReturnKnob->setValue (juce::jlimit (0.0, 1.0, static_cast<double> (engine.getAuxReturnGain())), juce::dontSendNotification);
        masterKnob->setValue (juce::jlimit (0.0, 1.2, engine.getMasterGain()), juce::dontSendNotification);
    }

    for (auto& s : strips)
        s->syncFromEngine (true);

    timeline.updateFromEngine (engine);
    refreshRightColumn();
    refreshFromEngine();
}

void MainPanel::setStatusMessage (const juce::String& message, bool isError)
{
    if (message == statusMessage && isError == statusIsError)
        return;
    statusMessage = message;
    statusIsError = isError;
    repaint (footerArea());
}

void MainPanel::setAlert (const juce::String& message, bool isError, int durationMs)
{
    alertText = message;
    alertIsError = isError;
    alertUntilMs = juce::Time::getMillisecondCounterHiRes() + static_cast<double> (durationMs);
    buildTransportData();
}

//==============================================================================
void MainPanel::paint (juce::Graphics& g)
{
    // The procedural worn-chassis background is expensive to build, so render it
    // once into an image and blit it on every subsequent (clipped) repaint.
    if (! backgroundCache.isValid()
        || backgroundCache.getWidth() != getWidth()
        || backgroundCache.getHeight() != getHeight())
    {
        backgroundCache = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()),
                                       juce::jmax (1, getHeight()), true);
        juce::Graphics bgGraphics (backgroundCache);
        paintStudioBackground (bgGraphics, getWidth(), getHeight());
    }
    g.drawImageAt (backgroundCache, 0, 0);

    paintHeader (g);
    paintTransportPanel (g);
    paintAuxPanel (g);
    paintMasterPanel (g);
    paintFooter (g);
}

int MainPanel::getTrackAtPointForDrop (juce::Point<float> panelPoint) const
{
    const auto timelinePoint = panelPoint - timeline.getPosition().toFloat();
    return timeline.getTrackAtPoint (timelinePoint);
}

void MainPanel::setDropHighlight (bool active, int track, const juce::String& message)
{
    if (dropHighlightActive == active && dropHighlightTrack == track && dropHighlightMessage == message)
        return;

    dropHighlightActive = active;
    dropHighlightTrack = track;
    dropHighlightMessage = message;
    repaint();
}

void MainPanel::paintOverChildren (juce::Graphics& g)
{
    if (! dropHighlightActive)
        return;

    // Highlight the destination lane while files are dragged over the timeline.
    if (dropHighlightTrack >= 0)
    {
        const auto lane = timeline.getTrackArea (dropHighlightTrack)
                              .translated (static_cast<float> (timeline.getX()),
                                           static_cast<float> (timeline.getY()))
                              .reduced (2.0f);
        g.setColour (amber.withAlpha (0.18f));
        g.fillRoundedRectangle (lane, 4.0f);
        g.setColour (amber.withAlpha (0.95f));
        g.drawRoundedRectangle (lane, 4.0f, 2.5f);
    }

    // High-contrast drop banner across the middle of the control surface.
    const int bannerWidth = juce::jlimit (440, 920, dropHighlightMessage.length() * 11 + 90);
    const juce::Rectangle<float> banner (static_cast<float> ((getWidth() - bannerWidth) / 2), 384.0f,
                                         static_cast<float> (bannerWidth), 56.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (banner.translated (0.0f, 3.0f), 8.0f);
    g.setColour (juce::Colour (0xf0181614));
    g.fillRoundedRectangle (banner, 8.0f);
    g.setColour (amber);
    g.drawRoundedRectangle (banner, 8.0f, 2.0f);
    g.setFont (theme::font (17.0f, 2, 0.10f));
    g.setColour (creamBright);
    g.drawText (dropHighlightMessage, banner, juce::Justification::centred, false);
}

void MainPanel::paintHeader (juce::Graphics& g)
{
    // ---- Brand badge with the supplied oncTom logo ----------------------------------
    {
        const juce::Rectangle<float> badge (40.0f, 13.0f, 40.0f, 40.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (badge.translated (0.0f, 1.8f), 7.0f);

        g.saveState();
        juce::Path clip;
        clip.addRoundedRectangle (badge, 7.0f);
        g.reduceClipRegion (clip);

        // Brushed metal plate.
        juce::ColourGradient plate (juce::Colour (0xff6f6a61), badge.getX(), badge.getY(),
                                    juce::Colour (0xff2c2925), badge.getX(), badge.getBottom(), false);
        g.setGradientFill (plate);
        g.fillRect (badge);

        if (logoImage.isValid())
        {
            // Crop to the circular emblem of the supplied artwork and fit it into the badge.
            const int side = juce::jmin (logoImage.getWidth(), logoImage.getHeight());
            const juce::Rectangle<int> emblemSource (static_cast<int> (logoImage.getWidth() * 0.275f),
                                                     static_cast<int> (logoImage.getHeight() * 0.165f),
                                                     static_cast<int> (logoImage.getWidth() * 0.46f),
                                                     static_cast<int> (logoImage.getHeight() * 0.45f));
            juce::ignoreUnused (side);
            const float scale = badge.getWidth() / static_cast<float> (emblemSource.getWidth());
            const float drawW = static_cast<float> (logoImage.getWidth()) * scale;
            const float drawH = static_cast<float> (logoImage.getHeight()) * scale;
            g.drawImage (logoImage,
                         static_cast<int> (badge.getCentreX() - static_cast<float> (emblemSource.getCentreX()) * scale),
                         static_cast<int> (badge.getCentreY() - static_cast<float> (emblemSource.getCentreY()) * scale),
                         static_cast<int> (std::ceil (drawW)), static_cast<int> (std::ceil (drawH)),
                         0, 0, logoImage.getWidth(), logoImage.getHeight());
        }

        // Glass shine over the badge.
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRect (badge.withHeight (14.0f));
        g.restoreState();

        g.setColour (amber.withAlpha (0.75f));
        g.drawRoundedRectangle (badge, 7.0f, 1.4f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (badge.expanded (1.2f), 8.0f, 1.0f);
    }

    // ---- Wordmark ---------------------------------------------------------------------
    {
        const auto titleFont = theme::font (36.0f, 2, 0.035f);
        g.setFont (titleFont);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawText ("STUDIO", 92, 9, 142, 36, juce::Justification::centredLeft, false);
        g.setColour (amber);
        g.drawText ("STUDIO", 92, 7, 142, 36, juce::Justification::centredLeft, false);
        const float studioW = juce::GlyphArrangement::getStringWidth (titleFont, "STUDIO") + 36.0f * 0.035f * 6.0f;
        g.setFont (titleFont);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawText ("144", 92.0f + studioW + 4.0f, 9.0f, 120.0f, 36.0f, juce::Justification::centredLeft, false);
        g.setColour (creamBright);
        g.drawText ("144", 92.0f + studioW + 4.0f, 7.0f, 120.0f, 36.0f, juce::Justification::centredLeft, false);

        g.setFont (theme::font (10.5f, 2, 0.30f));
        g.setColour (creamDim.withAlpha (0.9f));
        g.drawText ("FOUR-TRACK CASSETTE WORKSTATION", 94, 39, 320, 15, juce::Justification::centredLeft, false);
    }

    // ---- Project plaque ---------------------------------------------------------------
    {
        const juce::Rectangle<float> plaque (430.0f, 15.0f, 494.0f, 40.0f);
        drawRecessedWell (g, plaque, 4.0f);

        const juce::Rectangle<int> inner (444, 18, 420, 34);

        g.setFont (theme::font (9.0f, 2, 0.18f));
        g.setColour (amber.withAlpha (0.9f));
        g.drawText ("SESSION", inner.getX(), inner.getY(), 56, 11, juce::Justification::centredLeft, false);

        g.setFont (theme::font (20.0f, 2, 0.025f));
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawText (projectTitle, inner.getX() + 56, inner.getY() - 1, inner.getWidth() - 56, 25, juce::Justification::centredLeft, true);
        g.setColour (creamBright);
        g.drawText (projectTitle, inner.getX() + 56, inner.getY() - 2, inner.getWidth() - 56, 25, juce::Justification::centredLeft, true);

        g.setFont (theme::font (10.5f, 1, 0.04f));
        g.setColour (projectHasFolder ? vfdMint.withAlpha (0.72f) : creamFaint);
        g.drawText (projectSubtitle, inner.withTrimmedTop (23), juce::Justification::centredLeft, true);

        // Dirty / saved lamp.
        const juce::Rectangle<float> lamp (898.0f, 28.0f, 9.0f, 9.0f);
        drawLed (g, lamp, projectDirty ? recordRed : meterGreen, true, 1.0f);
        g.setFont (theme::font (8.5f, 2, 0.14f));
        g.setColour (projectDirty ? recordRed.brighter (0.25f) : creamDim);
        g.drawText (projectDirty ? "MODIFIED" : "SAVED", 872, 39, 46, 12, juce::Justification::centred, false);
    }
}

void MainPanel::paintTransportPanel (juce::Graphics& g)
{
    const auto area = transportArea().toFloat();
    drawBrushedPanel (g, area, 8.0f);

    // Caption above the transport keys is omitted: the chunky keys are self-explanatory.
    // Session clock / info well to the right of the VFD.
    {
        const juce::Rectangle<int> well (1096, 70, 352, 76);
        drawRecessedWell (g, well.toFloat(), 4.0f);
        const auto inner = juce::Rectangle<int> (1108, 75, 330, 66);

        g.setFont (theme::font (9.5f, 2, 0.15f));
        g.setColour (amber.withAlpha (0.9f));
        g.drawText (juce::String::fromUTF8("SESSION CLOCK  \xC2\xB7  TAPE SPEED"), inner.getX(), inner.getY(), inner.getWidth(), 12,
                    juce::Justification::centredLeft, false);

        g.setFont (theme::font (11.0f, 2, 0.05f));
        g.setColour (cream);
        g.drawFittedText (infoLineA, inner.getX(), inner.getY() + 14, inner.getWidth(), 14,
                          juce::Justification::centredLeft, 1);

        g.setFont (theme::font (10.5f, 1, 0.04f));
        g.setColour (vfdMint.withAlpha (0.72f));
        g.drawFittedText (infoLineB, inner.getX(), inner.getY() + 30, inner.getWidth(), 14,
                          juce::Justification::centredLeft, 1);

        g.setFont (theme::font (10.5f, 1, 0.04f));
        g.setColour (creamDim);
        g.drawFittedText (engine.getMidiStatusText().toUpperCase(), inner.getX(), inner.getY() + 46, inner.getWidth(), 14,
                          juce::Justification::centredLeft, 1);
    }
}

void MainPanel::paintAuxPanel (juce::Graphics& g)
{
    const auto area = auxArea().toFloat();
    drawBrushedPanel (g, area, 8.0f);
    theme::drawScrew (g, area.getX() + 14.0f, area.getY() + 16.0f, 3.6f);

    g.setFont (theme::font (17.0f, 2, 0.10f));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawText ("SEND / RETURN BUS", 1142, 169, 240, 20, juce::Justification::centredLeft, false);
    g.setColour (amber);
    g.drawText ("SEND / RETURN BUS", 1142, 168, 240, 20, juce::Justification::centredLeft, false);
    g.setFont (theme::font (9.5f, 2, 0.12f));
    g.setColour (creamFaint);
    g.drawText (juce::String::fromUTF8("POST-FADER  \xC2\xB7  1 BUS"), 1290, 170, 158, 18, juce::Justification::centredRight, false);

    drawCaption (g, "BUS INSERTS", { 1126, 186, 120, 11 }, creamFaint, 9.0f);

    // Info plate next to the AUX meter.
    {
        const juce::Rectangle<int> plate (1344, 300, 104, 64);
        drawRecessedWell (g, plate.toFloat(), 3.5f);
        const auto inner = plate.reduced (7, 4);
        g.setFont (theme::font (9.0f, 2, 0.14f));
        g.setColour (creamFaint);
        g.drawText ("RETURN PEAK", inner.getX(), inner.getY(), inner.getWidth(), 12, juce::Justification::centredLeft, false);
        g.setFont (theme::font (12.5f, 2, 0.02f));
        g.setColour (auxPeak > 0.001f ? vfdMint : vfdDim);
        g.drawText (auxInfoText, inner.getX(), inner.getY() + 15, inner.getWidth(), 16, juce::Justification::centredLeft, false);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRect (inner.getX(), inner.getY() + 34, inner.getWidth(), 1);
        g.setFont (theme::font (9.5f, 1, 0.06f));
        g.setColour (creamDim);
        g.drawText ("TO MASTER SUM", inner.getX(), inner.getY() + 38, inner.getWidth(), 14, juce::Justification::centredLeft, false);
        g.setColour (amber.withAlpha (0.85f));
        g.drawText ("GAIN " + formatGainDb (static_cast<double> (engine.getAuxReturnGain())), inner.getX(), inner.getY() + 50,
                    inner.getWidth(), 12, juce::Justification::centredLeft, false);
    }

    g.setFont (theme::font (9.5f, 1, 0.03f));
    g.setColour (creamFaint.withAlpha (0.85f));
    g.drawFittedText ("Turn AUX up on any track to feed this bus. Insert effects on the bus, then dial AUX RETURN back into the master.",
                      1126, 368, 322, 18, juce::Justification::centredLeft, 2);
}

void MainPanel::paintMasterPanel (juce::Graphics& g)
{
    const auto area = masterArea().toFloat();
    drawBrushedPanel (g, area, 8.0f);
    theme::drawScrew (g, area.getX() + 14.0f, area.getY() + 16.0f, 3.6f);

    g.setFont (theme::font (17.0f, 2, 0.10f));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawText ("MASTER SECTION", 1142, 405, 240, 20, juce::Justification::centredLeft, false);
    g.setColour (creamBright);
    g.drawText ("MASTER SECTION", 1142, 404, 240, 20, juce::Justification::centredLeft, false);
    g.setFont (theme::font (9.5f, 2, 0.12f));
    g.setColour (creamFaint);
    g.drawText ("OUT 1 / 2", 1350, 406, 98, 18, juce::Justification::centredRight, false);

    drawCaption (g, "MASTER INSERTS", { 1126, 422, 140, 11 }, creamFaint, 9.0f);
    drawCaption (g, "L / R", { 1378, 422, 70, 11 }, creamFaint, 9.0f, juce::Justification::centredRight);

    // Master output well under the meters.
    {
        const juce::Rectangle<int> well (1126, 604, 322, 52);
        drawInfoWell (g, well);
        const auto inner = well.reduced (9, 5);
        g.setFont (theme::font (9.0f, 2, 0.15f));
        g.setColour (amber.withAlpha (0.9f));
        g.drawText (juce::String::fromUTF8("MASTER OUTPUT  \xC2\xB7  24-BIT WAV MIXDOWN"), inner.getX(), inner.getY(), inner.getWidth(), 12,
                    juce::Justification::centredLeft, false);
        g.setFont (theme::font (12.0f, 2, 0.03f));
        g.setColour ((masterPeakL > 0.98f || masterPeakR > 0.98f) ? meterRed.brighter (0.2f) : vfdMint);
        g.drawFittedText (masterInfoText, inner.getX(), inner.getY() + 15, inner.getWidth(), 15,
                          juce::Justification::centredLeft, 1);
        g.setFont (theme::font (9.0f, 1, 0.05f));
        g.setColour (creamDim.withAlpha (0.85f));
        g.drawText (juce::String::fromUTF8("POST-INSERT SUM  \xC2\xB7  +2.0 s EXPORT TAIL"), inner.getX(), inner.getY() + 30, inner.getWidth(), 12,
                    juce::Justification::centredLeft, false);
    }
}

void MainPanel::paintFooter (juce::Graphics& g)
{
    const auto area = footerArea();

    g.setColour (creamFaint.withAlpha (0.45f));
    g.drawHorizontalLine (area.getY() - 3, static_cast<float> (area.getX()), static_cast<float> (area.getRight()));

    // Status lamp and message.
    const juce::Rectangle<float> lamp (static_cast<float> (area.getX()) + 2.0f, static_cast<float> (area.getCentreY()) - 4.0f, 8.0f, 8.0f);
    const auto lampColour = statusIsError ? recordRed : (engine.isPluginScanRunning() ? amber : meterGreen);
    drawLed (g, lamp, lampColour, true, 0.9f);

    g.setFont (theme::font (12.5f, 1, 0.03f));
    g.setColour (statusIsError ? recordRed.brighter (0.3f) : cream);
    g.drawFittedText (statusMessage, area.getX() + 18, area.getY(), area.getWidth() - 420, area.getHeight(),
                      juce::Justification::centredLeft, 1);

    // Export progress bar or hint text on the right.
    if (exportProgress >= 0.0f)
    {
        const juce::Rectangle<float> bar (static_cast<float> (area.getRight()) - 300.0f, static_cast<float> (area.getCentreY()) - 5.0f, 170.0f, 10.0f);
        drawRecessedWell (g, bar, 3.0f);
        g.setColour (amber);
        g.fillRoundedRectangle (bar.reduced (2.0f).withWidth (juce::jmax (4.0f, (bar.getWidth() - 4.0f) * juce::jlimit (0.0f, 1.0f, exportProgress))), 2.0f);
        g.setFont (theme::font (11.0f, 2, 0.08f));
        g.setColour (creamBright);
        g.drawText ("EXPORTING  " + juce::String (static_cast<int> (std::round (juce::jlimit (0.0f, 1.0f, exportProgress) * 100.0f))) + "%",
                    area.getRight() - 122, area.getY(), 122, area.getHeight(), juce::Justification::centredRight, false);
    }
    else
    {
        auto rightText = statusExtra.isNotEmpty()
                             ? statusExtra
                             : juce::String (juce::String::fromUTF8("SPACE PLAY/STOP   \xC2\xB7   R RECORD   \xC2\xB7   HOME RTZ   \xC2\xB7   RULER-DRAG: SELECT   \xC2\xB7   DEL: ERASE RANGE"));
        g.setFont (theme::font (10.5f, 2, 0.10f));
        g.setColour (statusExtra.isNotEmpty() ? amber : creamFaint.withAlpha (0.9f));
        g.drawText (rightText, area.getX() + 520, area.getY(), area.getWidth() - 520, area.getHeight(),
                    juce::Justification::centredRight, true);
    }
}
} // namespace studio144
