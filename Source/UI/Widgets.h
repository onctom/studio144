#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Engine/StudioTypes.h"
#include "Theme.h"

#include <functional>

namespace studio144
{
//==============================================================================
/** Vintage bakelite-style rotary knob with metal skirt, tick marks and pointer. */
class VintageKnob final : public juce::Slider
{
public:
    VintageKnob (juce::Colour accentColour, juce::String captionText,
                 std::function<juce::String (double)> valueFormatter = {});

    void configure (double minimum, double maximum, double defaultValue, double initialValue,
                    double interval = 0.001, double skewMidPoint = 0.0);

    std::function<void (double)> onValueChanged;

    void paint (juce::Graphics&) override;

private:
    juce::Colour accent;
    juce::String caption;
    std::function<juce::String (double)> formatter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VintageKnob)
};

//==============================================================================
/** Vintage channel fader. The slider value is a 0..1 position mapped to dB by theme helpers. */
class VintageFader final : public juce::Slider
{
public:
    VintageFader (juce::Colour accentColour, juce::String captionText = {});

    std::function<void (double)> onValueChanged;
    std::function<juce::String (double)> valueTextProvider;

    void paint (juce::Graphics&) override;

private:
    juce::Colour accent;
    juce::String caption;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VintageFader)
};

//==============================================================================
/** Warmly backlit moving-coil VU meter. */
class VuMeter final : public juce::Component
{
public:
    explicit VuMeter (juce::String tagText = {});

    void setLevel (float linearPeak, bool snap = false);
    void setTag (juce::String newTag) { tag = std::move (newTag); repaint(); }

    void paint (juce::Graphics&) override;

private:
    juce::String tag;
    float currentNorm = 0.0f;
    float targetNorm = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VuMeter)
};

//==============================================================================
/** Vertical LED peak ladder. */
class LedLadder final : public juce::Component
{
public:
    explicit LedLadder (int numSegments = 12);

    void setLevel (float linearPeak, bool snap = false);
    void setSegments (int newCount) { segments = juce::jmax (4, newCount); repaint(); }

    void paint (juce::Graphics&) override;

private:
    int segments = 12;
    float currentNorm = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LedLadder)
};

//==============================================================================
/** Mint-on-black vacuum fluorescent display used for the transport read-out. */
class SegmentDisplay final : public juce::Component
{
public:
    struct Data
    {
        juce::String timeText { "00:00.00" };
        juce::String statusText { "STOP" };
        juce::String line1;
        juce::String line2;
        juce::String alertText;
        TransportMode mode = TransportMode::stopped;
        bool alertActive = false;

        bool operator== (const Data& o) const
        {
            return timeText == o.timeText && statusText == o.statusText && line1 == o.line1
                && line2 == o.line2 && alertText == o.alertText && mode == o.mode
                && alertActive == o.alertActive;
        }
        bool operator!= (const Data& o) const { return ! (*this == o); }
    };

    SegmentDisplay();

    void setData (const Data& newData);
    const Data& getData() const noexcept { return data; }

    void paint (juce::Graphics&) override;

private:
    Data data;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SegmentDisplay)
};

//==============================================================================
/** Chunky hardware-style push key used for transport and header buttons. */
class StudioButton final : public juce::Button
{
public:
    enum class Style { chunky, flat, ledToggle };
    enum class Glyph { none, rewind, forward, stop, play, record, rtz, arm };

    StudioButton (const juce::String& buttonText, Style buttonStyle, juce::Colour accentColour,
                  Glyph buttonGlyph = Glyph::none);

    void setAccent (juce::Colour c) { accent = c; repaint(); }
    void setGlyph (Glyph g) { glyph = g; repaint(); }

    void paintButton (juce::Graphics&, bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override;

private:
    Style style;
    Glyph glyph;
    juce::Colour accent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioButton)
};

//==============================================================================
/** Two-position segmented switch (AUDIO | MIDI). */
class SegmentSwitch final : public juce::Component
{
public:
    SegmentSwitch (juce::String leftText, juce::String rightText, juce::Colour accentColour);

    void setRightSelected (bool shouldBeRight, bool notify = false);
    bool isRightSelected() const noexcept { return rightSelected; }
    void setAccent (juce::Colour c) { accent = c; repaint(); }

    std::function<void (bool rightSelected)> onSelect;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    juce::String leftLabel, rightLabel;
    juce::Colour accent;
    bool rightSelected = false;
    bool hover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SegmentSwitch)
};

//==============================================================================
/** One insert slot row: shows status and routes clicks to the plug-in browser. */
class InsertSlotButton final : public juce::Component
{
public:
    InsertSlotButton (int slotId, juce::Colour accentColour);

    void setInfo (const SlotInfo& newInfo);
    void setSlotNumber (const juce::String& text) { numberLabel = text; repaint(); }

    int getSlotId() const noexcept { return slotId; }

    std::function<void (int)> onClick;
    std::function<void (int)> onEdit;
    std::function<void (int)> onRemove;
    std::function<void (int)> onToggleBypass;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hovering = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hovering = false; repaint(); }

private:
    void showContextMenu();

    int slotId;
    juce::Colour accent;
    SlotInfo info;
    juce::String numberLabel;
    bool hovering = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InsertSlotButton)
};
} // namespace studio144
