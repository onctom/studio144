#include "Widgets.h"

namespace studio144
{
using namespace theme;

namespace
{
constexpr float kKnobStartAngle = 0.75f * juce::MathConstants<float>::pi; // bottom-left
constexpr float kKnobEndAngle   = 2.25f * juce::MathConstants<float>::pi; // bottom-right

juce::String defaultFormatter (double v)
{
    return juce::String (v, 2);
}
} // namespace

//==============================================================================
VintageKnob::VintageKnob (juce::Colour accentColour, juce::String captionText,
                          std::function<juce::String (double)> valueFormatter)
    : accent (accentColour), caption (std::move (captionText)), formatter (std::move (valueFormatter))
{
    setSliderStyle (juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setWantsKeyboardFocus (false);
    setRotaryParameters (kKnobStartAngle, kKnobEndAngle, true);

    onValueChange = [this]
    {
        repaint();
        if (onValueChanged)
            onValueChanged (getValue());
    };
}

void VintageKnob::configure (double minimum, double maximum, double defaultValue, double initialValue,
                             double interval, double skewMidPoint)
{
    setRange (minimum, maximum, interval);
    if (skewMidPoint > minimum && skewMidPoint < maximum)
        setSkewFactorFromMidPoint (skewMidPoint);
    setDoubleClickReturnValue (true, defaultValue);
    setValue (initialValue, juce::dontSendNotification);
    repaint();
}

void VintageKnob::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 8.0f || bounds.getHeight() < 8.0f)
        return;

    const float captionH = 13.0f;
    const float valueH = 13.0f;
    const float knobAreaH = bounds.getHeight() - captionH - valueH - 2.0f;
    const float radius = juce::jmax (6.0f, juce::jmin (knobAreaH * 0.5f, bounds.getWidth() * 0.5f) - 5.5f);
    const float cx = bounds.getCentreX();
    const float cy = bounds.getY() + 2.0f + knobAreaH * 0.5f;

    const float norm = static_cast<float> (valueToProportionOfLength (getValue()));
    const float angle = kKnobStartAngle + juce::jlimit (0.0f, 1.0f, norm) * (kKnobEndAngle - kKnobStartAngle);

    // ---- Tick ring ------------------------------------------------------------
    for (int i = 0; i <= 10; ++i)
    {
        const float t = static_cast<float> (i) / 10.0f;
        const float a = kKnobStartAngle + t * (kKnobEndAngle - kKnobStartAngle);
        const float inner = radius + 3.2f;
        const float outer = radius + (i % 5 == 0 ? 6.6f : 5.2f);
        const float x1 = cx + std::cos (a) * inner, y1 = cy + std::sin (a) * inner;
        const float x2 = cx + std::cos (a) * outer, y2 = cy + std::sin (a) * outer;
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawLine (x1, y1 + 1.0f, x2, y2 + 1.0f, i % 5 == 0 ? 1.6f : 1.2f);
        g.setColour (creamDim.withAlpha (i % 5 == 0 ? 0.75f : 0.42f));
        g.drawLine (x1, y1, x2, y2, i % 5 == 0 ? 1.5f : 1.1f);
    }

    // ---- Drop shadow ----------------------------------------------------------
    g.setColour (juce::Colours::black.withAlpha (0.42f));
    g.fillEllipse (cx - radius * 0.98f, cy - radius * 0.86f + 3.4f, radius * 1.96f, radius * 1.96f);

    // ---- Outer skirt ----------------------------------------------------------
    const juce::Rectangle<float> skirt (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    {
        juce::ColourGradient skirtGrad (juce::Colour (0xff8a8272), cx - radius * 0.5f, cy - radius * 0.6f,
                                        juce::Colour (0xff1b1815), cx + radius * 0.55f, cy + radius * 0.62f, false);
        skirtGrad.addColour (0.45, juce::Colour (0xff4e4940));
        g.setGradientFill (skirtGrad);
        g.fillEllipse (skirt);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawEllipse (skirt.reduced (0.4f), 1.1f);
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.drawEllipse (skirt.reduced (1.6f), 0.8f);
    }

    // Knurled ring between skirt and cap.
    const float knurlOuter = radius * 0.86f;
    for (int i = 0; i < 36; ++i)
    {
        const float a = static_cast<float> (i) * juce::MathConstants<float>::twoPi / 36.0f;
        const float x1 = cx + std::cos (a) * radius * 0.74f, y1 = cy + std::sin (a) * radius * 0.74f;
        const float x2 = cx + std::cos (a) * knurlOuter, y2 = cy + std::sin (a) * knurlOuter;
        g.setColour (juce::Colours::black.withAlpha (0.38f));
        g.drawLine (x1, y1, x2, y2, 1.1f);
    }

    // ---- Coloured bakelite cap -------------------------------------------------
    const float capR = radius * 0.76f;
    {
        const juce::Rectangle<float> cap (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
        juce::ColourGradient capGrad (accent.brighter (0.55f), cx - capR * 0.35f, cy - capR * 0.45f,
                                      accent.darker (0.78f), cx + capR * 0.45f, cy + capR * 0.55f, false);
        capGrad.addColour (0.42, accent);
        capGrad.addColour (0.82, accent.darker (0.42f));
        g.setGradientFill (capGrad);
        g.fillEllipse (cap);

        // Moulded radial grip lines on the cap.
        g.saveState();
        juce::Path capClip;
        capClip.addEllipse (cap);
        g.reduceClipRegion (capClip);
        for (int i = 0; i < 24; ++i)
        {
            const float a = static_cast<float> (i) * juce::MathConstants<float>::twoPi / 24.0f + 0.13f;
            const float x1 = cx + std::cos (a) * capR * 0.72f, y1 = cy + std::sin (a) * capR * 0.72f;
            const float x2 = cx + std::cos (a) * capR * 1.02f, y2 = cy + std::sin (a) * capR * 1.02f;
            g.setColour (juce::Colours::black.withAlpha (0.20f));
            g.drawLine (x1, y1, x2, y2, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawLine (x1 + 1.0f, y1 + 0.6f, x2 + 1.0f, y2 + 0.6f, 0.7f);
        }
        // Worn top gloss.
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.fillEllipse (cx - capR * 0.62f, cy - capR * 0.86f, capR * 1.1f, capR * 0.62f);
        // Edge wear: faint warm line on lower rim.
        g.setColour (accent.brighter (0.4f).withAlpha (0.25f));
        g.drawEllipse (cap.reduced (1.0f), 0.9f);
        g.restoreState();

        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.drawEllipse (cap, 1.2f);
    }

    // ---- Pointer ----------------------------------------------------------------
    {
        const float inner = radius * 0.20f;
        const float outer = radius * 0.70f;
        const float x1 = cx + std::cos (angle) * inner, y1 = cy + std::sin (angle) * inner;
        const float x2 = cx + std::cos (angle) * outer, y2 = cy + std::sin (angle) * outer;
        const float w = juce::jmax (2.2f, radius * 0.125f);

        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawLine (x1 + 0.9f, y1 + 1.2f, x2 + 0.9f, y2 + 1.2f, w + 1.2f);
        g.setColour (creamBright);
        g.drawLine (x1, y1, x2, y2, w);
    }

    // ---- Centre hub ---------------------------------------------------------------
    {
        const float hubR = radius * 0.21f;
        juce::ColourGradient hubGrad (juce::Colour (0xffd8d1c0), cx - hubR * 0.5f, cy - hubR * 0.6f,
                                      juce::Colour (0xff4a453d), cx + hubR * 0.6f, cy + hubR * 0.6f, false);
        g.setGradientFill (hubGrad);
        g.fillEllipse (cx - hubR, cy - hubR, hubR * 2.0f, hubR * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawEllipse (cx - hubR, cy - hubR, hubR * 2.0f, hubR * 2.0f, 1.0f);
    }

    // ---- Caption and value read-out ------------------------------------------------
    auto textArea = bounds.withTop (bounds.getY() + knobAreaH + 2.0f);

    g.setFont (theme::font (10.0f, 2, 0.12f));
    g.setColour (creamDim);
    g.drawText (caption, textArea.removeFromTop (captionH), juce::Justification::centred, false);

    const auto valueString = formatter ? formatter (getValue()) : defaultFormatter (getValue());
    g.setFont (theme::font (10.5f, 1, 0.04f));
    g.setColour (isMouseOverOrDragging() ? creamBright : cream.withAlpha (0.82f));
    g.drawText (valueString, textArea, juce::Justification::centred, false);
}

//==============================================================================
VintageFader::VintageFader (juce::Colour accentColour, juce::String captionText)
    : accent (accentColour), caption (std::move (captionText))
{
    setSliderStyle (juce::Slider::LinearVertical);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setRange (0.0, 1.0, 0.001);
    setDoubleClickReturnValue (true, 0.932);
    setWantsKeyboardFocus (false);
    setVelocityBasedMode (false);

    onValueChange = [this]
    {
        repaint();
        if (onValueChanged)
            onValueChanged (getValue());
    };
}

void VintageFader::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 12.0f || bounds.getHeight() < 30.0f)
        return;

    const float captionH = caption.isNotEmpty() ? 14.0f : 0.0f;
    const float top = bounds.getY() + 10.0f;
    const float bottom = bounds.getBottom() - captionH - 8.0f;
    const float usable = juce::jmax (10.0f, bottom - top);
    const float cx = bounds.getCentreX();

    // ---- Recessed slot ----------------------------------------------------------
    {
        juce::Rectangle<float> slot (cx - 4.5f, top - 2.0f, 9.0f, usable + 4.0f);
        juce::ColourGradient slotGrad (juce::Colour (0xff080807), 0.0f, slot.getY(),
                                       juce::Colour (0xff33302b), 0.0f, slot.getBottom(), false);
        g.setGradientFill (slotGrad);
        g.fillRoundedRectangle (slot, 4.5f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (slot, 4.5f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine (static_cast<int> (slot.getRight() + 1.5f), slot.getY() + 4.0f, slot.getBottom() - 4.0f);

        // Centre guide line.
        g.setColour (juce::Colour (0xff4d473e).withAlpha (0.55f));
        g.drawLine (cx, top, cx, bottom, 1.0f);
    }

    // ---- dB scale ---------------------------------------------------------------
    {
        const float marks[] { 6.0f, 0.0f, -6.0f, -12.0f, -24.0f, -48.0f };
        for (float db : marks)
        {
            const float pos = gainToFaderPosition (juce::Decibels::decibelsToGain (db));
            const float y = top + (1.0f - pos) * usable;
            g.setColour (creamDim.withAlpha (db == 0.0f ? 0.85f : 0.5f));
            g.drawLine (cx + 9.0f, y, cx + 14.0f, y, db == 0.0f ? 1.4f : 1.0f);
            g.drawLine (cx - 14.0f, y, cx - 9.0f, y, 1.0f);

            if (bounds.getWidth() >= 58.0f)
            {
                const juce::String label = db > 6.5f ? juce::String ("+") + juce::String (static_cast<int> (db))
                                                     : juce::String (static_cast<int> (db));
                g.setFont (theme::font (8.5f, 1, 0.02f));
                g.setColour (creamDim.withAlpha (db == 0.0f ? 0.9f : 0.62f));
                g.drawText (label, juce::Rectangle<float> (cx + 15.0f, y - 5.0f, 22.0f, 10.0f),
                            juce::Justification::centredLeft, false);
            }
        }
    }

    // ---- Fader cap -----------------------------------------------------------------
    const float norm = static_cast<float> (juce::jlimit (0.0, 1.0, getValue()));
    const float capW = juce::jmin (bounds.getWidth() - 22.0f, 40.0f);
    const float capH = 23.0f;
    const float capCy = juce::jlimit (top + capH * 0.35f, bottom - capH * 0.35f, top + (1.0f - norm) * usable);
    const juce::Rectangle<float> cap (cx - capW * 0.5f, capCy - capH * 0.5f, capW, capH);

    // Shadow underneath the cap.
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (cap.translated (1.8f, 3.2f).expanded (0.6f), 5.0f);

    juce::ColourGradient capGrad (juce::Colour (0xff39352f), cap.getX(), cap.getY(),
                                  juce::Colour (0xff39352f), cap.getRight(), cap.getY(), false);
    capGrad.addColour (0.10, juce::Colour (0xff8f8879));
    capGrad.addColour (0.30, juce::Colour (0xffd6cebc));
    capGrad.addColour (0.52, juce::Colour (0xff9d9585));
    capGrad.addColour (0.80, juce::Colour (0xff57524a));
    capGrad.addColour (0.92, juce::Colour (0xff9c9485));
    g.setGradientFill (capGrad);
    g.fillRoundedRectangle (cap, 4.5f);

    // Dark top and bottom bevels for a moulded plastic feel.
    {
        juce::Path capPath;
        capPath.addRoundedRectangle (cap, 4.5f);
        g.saveState();
        g.reduceClipRegion (capPath);
        juce::ColourGradient vbev (juce::Colours::white.withAlpha (0.26f), 0.0f, cap.getY(),
                                   juce::Colours::transparentBlack, 0.0f, cap.getY() + capH * 0.42f, false);
        g.setGradientFill (vbev);
        g.fillRect (cap);
        juce::ColourGradient vbev2 (juce::Colours::transparentBlack, 0.0f, cap.getBottom() - capH * 0.42f,
                                    juce::Colours::black.withAlpha (0.42f), 0.0f, cap.getBottom(), false);
        g.setGradientFill (vbev2);
        g.fillRect (cap);
        g.restoreState();
    }

    // Track-coloured centre stripe.
    {
        const juce::Rectangle<float> stripe (cap.getX() + 1.5f, capCy - 3.0f, cap.getWidth() - 3.0f, 6.0f);
        juce::ColourGradient stripeGrad (accent.darker (0.35f), stripe.getX(), 0.0f,
                                         accent.brighter (0.35f), stripe.getX() + stripe.getWidth() * 0.35f, 0.0f, false);
        stripeGrad.addColour (0.65, accent);
        stripeGrad.addColour (1.0, accent.darker (0.5f));
        g.setGradientFill (stripeGrad);
        g.fillRect (stripe);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawLine (stripe.getX(), capCy, stripe.getRight(), capCy, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawHorizontalLine (static_cast<int> (stripe.getY()) - 1, stripe.getX(), stripe.getRight());
        g.drawHorizontalLine (static_cast<int> (stripe.getBottom()), stripe.getX(), stripe.getRight());
    }

    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.drawRoundedRectangle (cap, 4.5f, 1.2f);

    if (caption.isNotEmpty())
    {
        const auto valueString = valueTextProvider ? valueTextProvider (getValue())
                                                   : gainToDbText (faderPositionToGain (norm));
        g.setFont (theme::font (10.0f, 2, 0.08f));
        g.setColour (creamDim);
        g.drawText (caption, bounds.removeFromBottom (captionH), juce::Justification::centred, false);
        g.setFont (theme::font (10.0f, 1, 0.02f));
        g.setColour (isMouseOverOrDragging() ? creamBright : cream.withAlpha (0.85f));
        g.drawText (valueString + "  " + gainToDbText (faderPositionToGain (norm), false),
                    juce::Rectangle<float> (bounds.getX(), bounds.getBottom() - captionH - 13.0f, bounds.getWidth(), 12.0f),
                    juce::Justification::centred, false);
    }
}

//==============================================================================
VuMeter::VuMeter (juce::String tagText) : tag (std::move (tagText)) {}

void VuMeter::setLevel (float linearPeak, bool snap)
{
    const float previousNorm = currentNorm;
    targetNorm = peakToVuNorm (linearPeak);
    if (snap)
        currentNorm = targetNorm;
    else if (targetNorm > currentNorm)
        currentNorm += (targetNorm - currentNorm) * 0.55f;
    else
        currentNorm += (targetNorm - currentNorm) * 0.11f;

    if (currentNorm < 0.002f && targetNorm <= 0.0f)
        currentNorm = 0.0f;

    if (std::abs (currentNorm - previousNorm) > 0.0002f)
        repaint();
}

void VuMeter::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 20.0f || bounds.getHeight() < 20.0f)
        return;
    const float radius = juce::jmin (6.0f, bounds.getHeight() * 0.16f);

    // Bezel.
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (bounds.translated (0.0f, 1.6f), radius);
    {
        juce::ColourGradient bezel (juce::Colour (0xff59534a), 0.0f, bounds.getY(),
                                    juce::Colour (0xff161412), 0.0f, bounds.getBottom(), false);
        g.setGradientFill (bezel);
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), radius, 1.0f);
    }

    const auto face = bounds.reduced (4.0f, 3.5f);
    if (face.getWidth() < 12.0f || face.getHeight() < 12.0f)
        return;
    const float faceRadius = juce::jmax (2.0f, radius - 1.5f);

    // Warm cream face.
    {
        juce::ColourGradient fg (vuFaceLight, face.getX(), face.getY(), vuFaceDark, face.getX(), face.getBottom(), false);
        fg.addColour (0.42, vuFaceMid);
        fg.addColour (0.80, juce::Colour (0xffd3b97f));
        g.setGradientFill (fg);
        g.fillRoundedRectangle (face, faceRadius);

        // Back-light bulb glow.
        juce::ColourGradient glow (juce::Colour (0x55fff6d8), face.getCentreX(), face.getY() + face.getHeight() * 0.22f,
                                   juce::Colour (0x00fff6d8), face.getCentreX(), face.getBottom(), true);
        g.setGradientFill (glow);
        g.fillRoundedRectangle (face, faceRadius);
    }

    // Geometry.
    const float cx = face.getCentreX();
    const float pivotY = face.getBottom() - juce::jmax (2.0f, face.getHeight() * 0.045f);
    const float needleR = face.getHeight() * 0.86f;
    const float arcR = face.getHeight() * 0.70f;
    const float maxAngle = 1.02f; // radians either side of 12 o'clock

    auto normForDb = [] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 20.0f) / 23.0f); };
    auto angleForNorm = [maxAngle] (float n) { return juce::jmap (n, 0.0f, 1.0f, -maxAngle, maxAngle); };

    g.saveState();
    juce::Path faceClip;
    faceClip.addRoundedRectangle (face, faceRadius);
    g.reduceClipRegion (faceClip);

    // Printed scale arc.
    {
        juce::Path arc;
        arc.addCentredArc (cx, pivotY, arcR, arcR, 0.0f, -maxAngle, maxAngle, true);
        g.setColour (juce::Colour (0xff2a2218).withAlpha (0.9f));
        g.strokePath (arc, juce::PathStrokeType (juce::jmax (1.0f, face.getHeight() * 0.016f)));

        const float redStart = angleForNorm (normForDb (0.0f));
        juce::Path redArc;
        redArc.addCentredArc (cx, pivotY, arcR, arcR, 0.0f, redStart, maxAngle, true);
        g.setColour (vuRed);
        g.strokePath (redArc, juce::PathStrokeType (juce::jmax (2.0f, face.getHeight() * 0.045f)));

        // Ticks and numerals.
        struct Mark { float db; bool major; int label; };
        const Mark marks[] { { -20.0f, true, -20 }, { -10.0f, true, -10 }, { -7.0f, false, -7 }, { -5.0f, false, -5 },
                             { -3.0f, false, -3 }, { -1.0f, false, -1 }, { 0.0f, true, 0 }, { 1.0f, false, 1 },
                             { 2.0f, false, 2 }, { 3.0f, true, 3 } };

        const float tickLen = juce::jmax (4.0f, face.getHeight() * 0.085f);
        const float labelFontSize = juce::jlimit (7.5f, 11.0f, face.getHeight() * 0.135f);
        const float tickW = juce::jmax (1.0f, face.getHeight() * 0.02f);

        for (const auto& m : marks)
        {
            const float a = angleForNorm (normForDb (m.db));
            const float sa = std::sin (a), ca = std::cos (a);
            const float r1 = arcR;
            const float r2 = arcR + (m.major ? tickLen : tickLen * 0.55f);
            g.setColour (m.db >= 0.0f ? vuRed : juce::Colour (0xff241c13));
            g.drawLine (cx + sa * r1, pivotY - ca * r1, cx + sa * r2, pivotY - ca * r2,
                        m.major ? tickW * 1.35f : tickW);

            const float labelR = arcR - labelFontSize * 0.95f;
            const float lx = cx + sa * labelR;
            const float ly = pivotY - ca * labelR;
            g.setFont (theme::font (labelFontSize, 2, 0.0f));
            g.setColour (m.db >= 0.0f ? vuRed : juce::Colour (0xff241c13));
            g.drawText (juce::String (m.label),
                        juce::Rectangle<float> (lx - 11.0f, ly - labelFontSize * 0.62f, 22.0f, labelFontSize * 1.25f),
                        juce::Justification::centred, false);
        }
    }

    // "VU" legend and channel tag.
    g.setFont (theme::font (juce::jmax (9.0f, face.getHeight() * 0.2f), 2, 0.04f));
    g.setColour (juce::Colour (0xff2b2117));
    g.drawText ("VU", face.withTrimmedLeft (6.0f).withTrimmedTop (3.0f).withHeight (face.getHeight() * 0.3f),
                juce::Justification::topLeft, false);
    if (tag.isNotEmpty())
    {
        g.setFont (theme::font (juce::jmax (8.0f, face.getHeight() * 0.17f), 2, 0.08f));
        g.setColour (juce::Colour (0xff4a3a28));
        g.drawText (tag, face.withTrimmedRight (6.0f).withTrimmedTop (3.0f).withHeight (face.getHeight() * 0.3f),
                    juce::Justification::topRight, false);
    }
    g.setFont (theme::font (juce::jmax (6.0f, face.getHeight() * 0.10f), 1, 0.12f));
    g.setColour (juce::Colour (0xff2b2117).withAlpha (0.7f));
    g.drawText ("STUDIO144", juce::Rectangle<float> (face.getX(), face.getY(), face.getWidth(), 13.0f)
                                  .withTrimmedTop (face.getHeight() - 13.0f),
                juce::Justification::centredBottom, false);

    // Needle.
    {
        const float angle = angleForNorm (juce::jlimit (0.0f, 1.0f, currentNorm));
        const float sa = std::sin (angle), ca = std::cos (angle);
        const float innerR = needleR * 0.10f;
        const float outerR = needleR - 1.0f;

        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawLine (cx + sa * innerR + 1.6f, pivotY - ca * innerR + 1.2f,
                    cx + sa * outerR + 1.6f, pivotY - ca * outerR + 1.2f, 2.0f);
        g.setColour (juce::Colour (0xff16120e));
        g.drawLine (cx + sa * innerR, pivotY - ca * innerR, cx + sa * outerR, pivotY - ca * outerR,
                    juce::jmax (1.5f, face.getHeight() * 0.028f));
        g.setColour (juce::Colour (0xff6e5c44).withAlpha (0.4f));
        g.drawLine (cx + sa * innerR, pivotY - ca * innerR - 0.8f, cx + sa * outerR, pivotY - ca * outerR - 0.8f, 0.7f);

        // Pivot boss.
        const float bossR = juce::jmax (3.0f, face.getHeight() * 0.07f);
        juce::ColourGradient boss (juce::Colour (0xff5e5547), cx - bossR * 0.4f, pivotY - bossR * 0.4f,
                                   juce::Colour (0xff120f0c), cx + bossR * 0.5f, pivotY + bossR * 0.5f, false);
        g.setGradientFill (boss);
        g.fillEllipse (cx - bossR, pivotY - bossR, bossR * 2.0f, bossR * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.drawEllipse (cx - bossR, pivotY - bossR, bossR * 2.0f, bossR * 2.0f, 0.9f);
    }

    // Glass glare and inner shadow.
    {
        juce::Path glare;
        glare.startNewSubPath (face.getX(), face.getY());
        glare.lineTo (face.getRight() - face.getWidth() * 0.22f, face.getY());
        glare.lineTo (face.getX(), face.getY() + face.getHeight() * 0.62f);
        glare.closeSubPath();
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillPath (glare);
    }
    g.restoreState();

    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawRoundedRectangle (face, faceRadius, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (face.reduced (1.2f), faceRadius, 0.8f);
}

//==============================================================================
LedLadder::LedLadder (int numSegments) : segments (juce::jmax (4, numSegments)) {}

void LedLadder::setLevel (float linearPeak, bool snap)
{
    const float previousNorm = currentNorm;
    const float target = peakToMeterNorm (linearPeak);
    if (snap)
        currentNorm = target;
    else if (target > currentNorm)
        currentNorm += (target - currentNorm) * 0.62f;
    else
        currentNorm = juce::jmax (target, currentNorm - 0.035f);

    if (currentNorm < 0.001f && target <= 0.0f)
        currentNorm = 0.0f;

    if (std::abs (currentNorm - previousNorm) > 0.0002f)
        repaint();
}

void LedLadder::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 4.0f || bounds.getHeight() < 8.0f)
        return;

    // Moulded bezel behind the LEDs.
    g.setColour (juce::Colour (0xff12100f));
    g.fillRoundedRectangle (bounds, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.0f);

    const auto inner = bounds.reduced (3.0f, 3.5f);
    const float gap = juce::jmax (1.4f, inner.getHeight() * 0.018f);
    const float segH = (inner.getHeight() - gap * static_cast<float> (segments - 1)) / static_cast<float> (segments);
    if (segH <= 0.5f)
        return;

    const int greenCount = segments - 4;
    const int amberCount = segments - 2;
    const float litLevel = currentNorm * static_cast<float> (segments);

    for (int i = 0; i < segments; ++i)
    {
        const float y = inner.getBottom() - static_cast<float> (i + 1) * segH - static_cast<float> (i) * gap;
        const juce::Rectangle<float> led (inner.getX(), y, inner.getWidth(), segH);

        juce::Colour colour = i < greenCount ? meterGreen : (i < amberCount ? meterAmber : meterRed);
        const float threshold = static_cast<float> (i) + 0.35f;
        const float glowAmount = juce::jlimit (0.0f, 1.0f, litLevel - static_cast<float> (i));
        const bool lit = litLevel > threshold;

        if (lit)
        {
            g.setColour (colour.withAlpha (0.20f * glowAmount));
            g.fillRoundedRectangle (led.expanded (1.8f), 2.5f);
            juce::ColourGradient lg (colour.brighter (0.65f), 0.0f, led.getY(),
                                     colour.darker (0.15f), 0.0f, led.getBottom(), false);
            g.setGradientFill (lg);
            g.fillRoundedRectangle (led, 1.6f);
            g.setColour (juce::Colours::white.withAlpha (0.38f));
            g.fillRoundedRectangle (led.withHeight (segH * 0.32f).reduced (1.0f, 0.6f), 1.0f);
        }
        else
        {
            g.setColour (colour.withMultipliedBrightness (0.20f).withMultipliedSaturation (0.7f).withAlpha (0.9f));
            g.fillRoundedRectangle (led, 1.6f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.drawRoundedRectangle (led, 1.6f, 0.8f);
        }
    }
}

//==============================================================================
SegmentDisplay::SegmentDisplay()
{
    setInterceptsMouseClicks (false, false);
}

void SegmentDisplay::setData (const Data& newData)
{
    if (newData != data)
    {
        data = newData;
        repaint();
    }
}

void SegmentDisplay::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 40.0f || bounds.getHeight() < 30.0f)
        return;

    // Outer bezel.
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (bounds.translated (0.0f, 2.0f), 8.0f);
    {
        juce::ColourGradient bezel (juce::Colour (0xff44403a), 0.0f, bounds.getY(),
                                    juce::Colour (0xff0e0d0c), 0.0f, bounds.getBottom(), false);
        g.setGradientFill (bezel);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.2f);
    }

    const auto glass = bounds.reduced (4.0f, 4.0f);
    const float glassRadius = 5.0f;

    // VFD glass.
    {
        juce::ColourGradient glassGrad (juce::Colour (0xff0d2420), glass.getX(), glass.getY(),
                                        vfdGlass, glass.getX(), glass.getBottom(), false);
        g.setGradientFill (glassGrad);
        g.fillRoundedRectangle (glass, glassRadius);

        juce::ColourGradient innerGlow (juce::Colour (0x222ad8bd), glass.getCentreX(), glass.getY(),
                                        juce::Colour (0x002ad8bd), glass.getCentreX(), glass.getBottom(), true);
        g.setGradientFill (innerGlow);
        g.fillRoundedRectangle (glass, glassRadius);
    }

    const juce::Colour statusColour = data.mode == TransportMode::recording ? juce::Colour (0xffff6a52)
                                     : data.mode == TransportMode::countIn  ? amber
                                     : data.mode == TransportMode::playing  ? vfdMint
                                                                            : vfdMint.withAlpha (0.7f);

    {
        juce::Path glassClip;
        glassClip.addRoundedRectangle (glass, glassRadius);
        g.saveState();
        g.reduceClipRegion (glassClip);

        // Faint diagonal reflection on the glass.
        {
            juce::Path shine;
            shine.startNewSubPath (glass.getX() + glass.getWidth() * 0.05f, glass.getY());
            shine.lineTo (glass.getX() + glass.getWidth() * 0.38f, glass.getY());
            shine.lineTo (glass.getX() + glass.getWidth() * 0.18f, glass.getBottom());
            shine.lineTo (glass.getX(), glass.getBottom());
            shine.closeSubPath();
            g.setColour (juce::Colours::white.withAlpha (0.035f));
            g.fillPath (shine);
        }

        // ---- Left: status and large time counter ---------------------------------
        const float leftX = glass.getX() + 12.0f;

        // Status pill.
        {
            const auto dot = juce::Rectangle<float> (leftX, glass.getY() + 9.0f, 7.0f, 7.0f);
            g.setColour (statusColour.withAlpha (0.25f));
            g.fillEllipse (dot.expanded (3.0f));
            g.setColour (statusColour);
            g.fillEllipse (dot);

            g.setFont (theme::font (13.0f, 2, 0.16f));
            g.setColour (statusColour.withAlpha (0.22f));
            g.drawText (data.statusText, juce::Rectangle<float> (leftX + 13.0f, glass.getY() + 5.0f, 210.0f, 16.0f)
                                             .translated (0.0f, 0.0f),
                        juce::Justification::centredLeft, false);
            g.setColour (statusColour);
            g.drawText (data.statusText, juce::Rectangle<float> (leftX + 13.0f, glass.getY() + 5.0f, 210.0f, 16.0f),
                        juce::Justification::centredLeft, false);
        }

        // Time counter.
        {
            const auto timeFont = theme::font (39.0f, 2, 0.045f);
            const juce::Rectangle<float> timeArea (leftX - 1.0f, glass.getY() + 21.0f, 232.0f, glass.getHeight() - 24.0f);
            g.setFont (timeFont);
            g.setColour (vfdMint.withAlpha (0.16f));
            g.drawText (data.timeText, timeArea.translated (-1.0f, 0.0f), juce::Justification::centredLeft, false);
            g.drawText (data.timeText, timeArea.translated (1.0f, 0.0f), juce::Justification::centredLeft, false);
            g.setColour (vfdMint.withAlpha (0.9f));
            g.drawText (data.timeText, timeArea.translated (0.0f, -0.8f), juce::Justification::centredLeft, false);
            g.setColour (juce::Colour (0xffd6fff6));
            g.drawText (data.timeText, timeArea, juce::Justification::centredLeft, false);

            // Small "MIN SEC 1/100" caption under the read-out is omitted for clarity.
        }

        // Divider.
        const float divX = glass.getX() + juce::jmin (248.0f, glass.getWidth() * 0.62f);
        g.setColour (vfdDim.withAlpha (0.7f));
        g.drawVerticalLine (static_cast<int> (divX), glass.getY() + 8.0f, glass.getBottom() - 8.0f);

        // ---- Right: session lines -------------------------------------------------
        const float rightX = divX + 10.0f;
        const float rightW = glass.getRight() - rightX - 8.0f;

        {
            g.setFont (theme::font (13.5f, 2, 0.07f));
            g.setColour (vfdMint.withAlpha (0.92f));
            g.drawText (data.line1, juce::Rectangle<float> (rightX, glass.getY() + 7.0f, rightW, 17.0f),
                        juce::Justification::centredLeft, false);

            g.setFont (theme::font (11.5f, 1, 0.06f));
            g.setColour (vfdMint.withAlpha (0.62f));
            g.drawText (data.line2, juce::Rectangle<float> (rightX, glass.getY() + 24.0f, rightW, 15.0f),
                        juce::Justification::centredLeft, false);

            if (data.alertText.isNotEmpty())
            {
                const auto ac = data.alertActive ? amber : vfdMint.withAlpha (0.80f);
                g.setFont (theme::font (14.0f, 2, 0.06f));
                g.setColour (ac.withAlpha (0.22f));
                g.drawText (data.alertText, juce::Rectangle<float> (rightX, glass.getY() + 40.0f, rightW, 18.0f),
                            juce::Justification::centredLeft, false);
                g.setColour (ac);
                g.drawText (data.alertText, juce::Rectangle<float> (rightX, glass.getY() + 40.0f, rightW, 18.0f),
                            juce::Justification::centredLeft, false);
            }
        }

        // Scan lines over the whole glass.
        for (float y = glass.getY(); y < glass.getBottom(); y += 3.0f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.10f));
            g.drawHorizontalLine (static_cast<int> (y), glass.getX(), glass.getRight());
        }
        g.restoreState();
    }

    // Glass inner shadow.
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (glass, glassRadius, 1.2f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawLine (glass.getX() + 8.0f, glass.getY() + 1.0f, glass.getRight() - 8.0f, glass.getY() + 1.0f, 0.9f);
}

//==============================================================================
StudioButton::StudioButton (const juce::String& buttonText, Style buttonStyle, juce::Colour accentColour,
                            Glyph buttonGlyph)
    : juce::Button (buttonText), style (buttonStyle), glyph (buttonGlyph), accent (accentColour)
{
    setWantsKeyboardFocus (false);
}

void StudioButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.getWidth() < 4.0f || bounds.getHeight() < 4.0f)
        return;

    const bool on = getToggleState();
    const bool enabled = isEnabled();

    auto paintGlyph = [&] (juce::Rectangle<float> area, juce::Colour colour)
    {
        if (glyph == Glyph::none)
            return;

        const float s = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
        const float cx = area.getCentreX(), cy = area.getCentreY();
        juce::Path path;

        auto triangle = [&] (float x, float y, float size, bool pointRight)
        {
            juce::Path t;
            if (pointRight)
            {
                t.startNewSubPath (x - size * 0.45f, y - size * 0.55f);
                t.lineTo (x + size * 0.5f, y);
                t.lineTo (x - size * 0.45f, y + size * 0.55f);
            }
            else
            {
                t.startNewSubPath (x + size * 0.45f, y - size * 0.55f);
                t.lineTo (x - size * 0.5f, y);
                t.lineTo (x + size * 0.45f, y + size * 0.55f);
            }
            t.closeSubPath();
            return t;
        };

        switch (glyph)
        {
            case Glyph::play:
                path = triangle (cx + s * 0.1f, cy, s * 1.05f, true);
                break;
            case Glyph::stop:
                path.addRoundedRectangle (cx - s * 0.45f, cy - s * 0.45f, s * 0.9f, s * 0.9f, 1.5f);
                break;
            case Glyph::record:
                path.addEllipse (cx - s * 0.5f, cy - s * 0.5f, s, s);
                break;
            case Glyph::arm:
                path.addEllipse (cx - s * 0.42f, cy - s * 0.42f, s * 0.84f, s * 0.84f);
                break;
            case Glyph::rewind:
                path.addPath (triangle (cx - s * 0.28f, cy, s * 0.88f, false));
                path.addPath (triangle (cx + s * 0.34f, cy, s * 0.88f, false));
                break;
            case Glyph::forward:
                path.addPath (triangle (cx - s * 0.34f, cy, s * 0.88f, true));
                path.addPath (triangle (cx + s * 0.28f, cy, s * 0.88f, true));
                break;
            case Glyph::rtz:
                path.addPath (triangle (cx - s * 0.32f, cy, s * 0.82f, false));
                path.addRoundedRectangle (cx - s * 0.60f, cy - s * 0.48f, s * 0.18f, s * 0.96f, 1.0f);
                break;
            case Glyph::none:
                break;
        }

        if (glyph == Glyph::arm)
        {
            g.setColour (colour);
            g.strokePath (path, juce::PathStrokeType (juce::jmax (1.6f, s * 0.2f)));
            return;
        }

        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillPath (path, juce::AffineTransform::translation (0.0f, 1.4f));
        g.setColour (colour);
        g.fillPath (path);
    };

    //==========================================================================
    if (style == Style::chunky)
    {
        const auto r = bounds.reduced (1.5f, 1.5f);
        const float radius = 7.0f;

        // Base plinth and shadow.
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (r.translated (0.0f, 4.0f), radius);
        g.setColour (juce::Colour (0xff0d0c0b));
        g.fillRoundedRectangle (r.translated (0.0f, 3.0f), radius);

        const float sink = down ? 2.4f : 0.0f;
        const auto face = r.withTrimmedBottom (4.0f).translated (0.0f, sink);

        juce::Colour topColour = juce::Colour (0xff5c564d).interpolatedWith (accent, on ? 0.30f : 0.0f);
        juce::Colour bottomColour = juce::Colour (0xff272421).interpolatedWith (accent.darker (0.72f), on ? 0.38f : 0.0f);
        if (highlighted)
        {
            topColour = topColour.brighter (0.12f);
            bottomColour = bottomColour.brighter (0.08f);
        }

        juce::ColourGradient faceGrad (topColour, 0.0f, face.getY(), bottomColour, 0.0f, face.getBottom(), false);
        faceGrad.addColour (0.5, topColour.interpolatedWith (bottomColour, 0.62f));
        g.setGradientFill (faceGrad);
        g.fillRoundedRectangle (face, radius);

        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawRoundedRectangle (face, radius, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.20f));
        g.drawLine (face.getX() + radius * 0.8f, face.getY() + 1.3f, face.getRight() - radius * 0.8f, face.getY() + 1.3f, 1.0f);

        // LED bar at the top of the key.
        const juce::Rectangle<float> ledSlot (face.getCentreX() - 10.0f, face.getY() + 6.0f, 20.0f, 5.0f);
        g.setColour (juce::Colour (0xff0b0a09));
        g.fillRoundedRectangle (ledSlot.expanded (1.2f), 3.0f);
        const bool lit = on || down;
        if (lit)
        {
            g.setColour (accent.withAlpha (0.35f));
            g.fillRoundedRectangle (ledSlot.expanded (3.2f), 4.0f);
        }
        g.setColour (lit ? accent.brighter (0.45f) : accent.withMultipliedBrightness (0.32f).withMultipliedSaturation (0.6f));
        g.fillRoundedRectangle (ledSlot, 2.5f);

        // Glyph and caption.
        const auto glyphArea = juce::Rectangle<float> (face.getX() + 4.0f, face.getY() + 15.0f,
                                                       face.getWidth() - 8.0f, face.getHeight() - 32.0f);
        const auto glyphColour = ! enabled ? creamFaint
                                : on       ? accent.brighter (0.55f)
                                           : creamBright;
        paintGlyph (glyphArea, glyphColour);

        auto caption = getButtonText();
        g.setFont (theme::font (10.5f, 2, 0.12f));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawText (caption, juce::Rectangle<float> (face.getX(), face.getBottom() - 18.0f, face.getWidth(), 14.0f)
                                 .translated (0.0f, 1.0f), juce::Justification::centred, false);
        g.setColour (on ? creamBright : creamDim);
        g.drawText (caption, juce::Rectangle<float> (face.getX(), face.getBottom() - 18.0f, face.getWidth(), 14.0f),
                    juce::Justification::centred, false);
        return;
    }

    //==========================================================================
    if (style == Style::flat)
    {
        const auto r = bounds.reduced (1.0f, 1.0f);
        const float radius = 4.0f;
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.5f), radius);

        auto top = panelRaised.brighter (highlighted ? 0.16f : 0.0f);
        auto bottom = panelDark.brighter (highlighted ? 0.10f : 0.0f);
        if (down)
        {
            top = panelDark;
            bottom = panelRaised;
        }
        if (! enabled)
        {
            top = top.withMultipliedSaturation (0.4f).withMultipliedBrightness (0.8f);
            bottom = bottom.withMultipliedBrightness (0.8f);
        }

        juce::ColourGradient grad (on ? accent.darker (0.35f) : top, 0.0f, r.getY(),
                                   on ? accent.darker (0.65f) : bottom, 0.0f, r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, radius);

        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawRoundedRectangle (r, radius, 1.1f);

        if (accent.getAlpha() > 0 && accent != juce::Colours::transparentBlack)
        {
            g.setColour (on ? accent.brighter (0.4f) : accent.withAlpha (highlighted ? 0.85f : 0.55f));
            g.fillRoundedRectangle (r.getX() + 5.0f, r.getBottom() - 3.2f, r.getWidth() - 10.0f, 1.8f, 1.0f);
        }

        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawLine (r.getX() + radius, r.getY() + 1.2f, r.getRight() - radius, r.getY() + 1.2f, 0.9f);

        g.setFont (theme::font (juce::jlimit (11.5f, 15.0f, r.getHeight() * 0.46f), 2, 0.10f));
        const auto textColour = ! enabled ? creamFaint : (on ? ink : cream);
        g.setColour (juce::Colours::black.withAlpha (on ? 0.0f : 0.55f));
        g.drawText (getButtonText(), r.translated (0.0f, down ? 1.0f : 0.0f), juce::Justification::centred, false);
        g.setColour (textColour);
        g.drawText (getButtonText(), r.translated (0.0f, down ? 1.0f : 0.0f), juce::Justification::centred, false);
        return;
    }

    //==========================================================================
    // ledToggle
    {
        const auto r = bounds.reduced (0.5f, 0.5f);
        const float radius = 5.0f;

        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.5f), radius);

        const auto base = on ? accent.withMultipliedBrightness (0.42f).withAlpha (0.9f) : juce::Colour (0xff1b1917);
        juce::ColourGradient grad (down ? base.darker (0.2f) : base.brighter (highlighted ? 0.15f : 0.05f),
                                   0.0f, r.getY(), base.darker (0.35f), 0.0f, r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, radius);

        g.setColour (on ? accent.withAlpha (0.85f) : juce::Colour (0xff4a443c));
        g.drawRoundedRectangle (r, radius, 1.2f);

        if (! down)
        {
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawLine (r.getX() + radius, r.getY() + 1.2f, r.getRight() - radius, r.getY() + 1.2f, 0.9f);
        }

        // LED dot on the left.
        const float ledSize = juce::jmin (r.getHeight() * 0.42f, 11.0f);
        const juce::Rectangle<float> led (r.getX() + juce::jmax (6.0f, r.getWidth() * 0.11f),
                                          r.getCentreY() - ledSize * 0.5f, ledSize, ledSize);
        drawLed (g, led, accent, on, 1.0f);

        // Label.
        const auto area = r.withTrimmedLeft (led.getRight() - r.getX() + 4.0f).withTrimmedRight (4.0f);
        g.setFont (theme::font (juce::jlimit (11.0f, 14.0f, r.getHeight() * 0.42f), 2, 0.11f));
        g.setColour (on ? creamBright : (highlighted ? cream : creamDim));
        g.drawText (getButtonText(), area, juce::Justification::centredLeft, false);
    }
}

//==============================================================================
SegmentSwitch::SegmentSwitch (juce::String leftText, juce::String rightText, juce::Colour accentColour)
    : leftLabel (std::move (leftText)), rightLabel (std::move (rightText)), accent (accentColour)
{
}

void SegmentSwitch::setRightSelected (bool shouldBeRight, bool notify)
{
    if (rightSelected == shouldBeRight)
        return;
    rightSelected = shouldBeRight;
    repaint();
    if (notify && onSelect)
        onSelect (rightSelected);
}

void SegmentSwitch::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    if (bounds.getWidth() < 8.0f || bounds.getHeight() < 6.0f)
        return;

    const float radius = 4.0f;
    drawRecessedWell (g, bounds, radius);

    const float mid = bounds.getCentreX();
    const auto leftRect = bounds.reduced (2.0f, 2.0f).withRight (mid - 1.0f);
    const auto rightRect = bounds.reduced (2.0f, 2.0f).withLeft (mid + 1.0f);

    auto paintHalf = [&] (juce::Rectangle<float> r, bool active, const juce::String& text)
    {
        if (active)
        {
            juce::ColourGradient fill (accent.brighter (0.12f), 0.0f, r.getY(),
                                       accent.darker (0.35f), 0.0f, r.getBottom(), false);
            g.setGradientFill (fill);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (accent.brighter (0.5f).withAlpha (0.8f));
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.2f));
            g.drawLine (r.getX() + 3.0f, r.getY() + 1.0f, r.getRight() - 3.0f, r.getY() + 1.0f, 0.8f);
        }
        else if (hover)
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (r, 3.0f);
        }

        g.setFont (theme::font (juce::jlimit (10.5f, 13.0f, r.getHeight() * 0.6f), 2, 0.10f));
        g.setColour (active ? ink : creamDim);
        g.drawText (text, r, juce::Justification::centred, false);
    };

    paintHalf (leftRect, ! rightSelected, leftLabel);
    paintHalf (rightRect, rightSelected, rightLabel);

    // Divider notch.
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawVerticalLine (static_cast<int> (mid), bounds.getY() + 4.0f, bounds.getBottom() - 4.0f);
}

void SegmentSwitch::mouseDown (const juce::MouseEvent& e)
{
    const bool wantRight = e.position.x > static_cast<float> (getWidth()) * 0.5f;
    if (wantRight != rightSelected)
    {
        rightSelected = wantRight;
        repaint();
        if (onSelect)
            onSelect (rightSelected);
    }
}

//==============================================================================
InsertSlotButton::InsertSlotButton (int id, juce::Colour accentColour) : slotId (id), accent (accentColour)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void InsertSlotButton::setInfo (const SlotInfo& newInfo)
{
    const bool changed = newInfo.hasPlugin != info.hasPlugin || newInfo.loaded != info.loaded
                      || newInfo.bypassed != info.bypassed || newInfo.name != info.name
                      || newInfo.error != info.error || newInfo.isInstrument != info.isInstrument;
    if (changed)
    {
        info = newInfo;
        repaint();
    }
}

void InsertSlotButton::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    if (bounds.getWidth() < 10.0f || bounds.getHeight() < 6.0f)
        return;

    const float radius = 3.0f;
    const float cy = bounds.getCentreY();

    // Row background.
    {
        juce::Colour top = hovering ? juce::Colour (0xff2c2925) : juce::Colour (0xff1a1816);
        juce::Colour bottom = hovering ? juce::Colour (0xff1d1b18) : juce::Colour (0xff121110);
        if (info.hasPlugin)
        {
            top = top.interpolatedWith (accent.withMultipliedBrightness (0.45f), 0.22f);
            bottom = bottom.interpolatedWith (accent.withMultipliedBrightness (0.35f), 0.14f);
        }
        juce::ColourGradient grad (top, 0.0f, bounds.getY(), bottom, 0.0f, bounds.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (hovering ? accent.withAlpha (0.65f) : juce::Colours::black.withAlpha (0.75f));
        g.drawRoundedRectangle (bounds, radius, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawLine (bounds.getX() + 3.0f, bounds.getY() + 1.0f, bounds.getRight() - 3.0f, bounds.getY() + 1.0f, 0.8f);
    }

    // Slot index.
    g.setFont (theme::font (juce::jmax (8.0f, bounds.getHeight() * 0.52f), 2, 0.02f));
    g.setColour (creamFaint.withAlpha (0.75f));
    g.drawText (numberLabel, juce::Rectangle<float> (bounds.getX() + 2.0f, bounds.getY(), 11.0f, bounds.getHeight()),
                juce::Justification::centred, false);

    // Status LED.
    const float ledSize = juce::jlimit (4.5f, 6.5f, bounds.getHeight() * 0.34f);
    const juce::Rectangle<float> led (bounds.getX() + 15.0f, cy - ledSize * 0.5f, ledSize, ledSize);
    if (! info.hasPlugin)
        drawLed (g, led, juce::Colour (0xff8a8274), false, 0.0f);
    else if (! info.loaded)
        drawLed (g, led, recordRed, true, 0.9f);
    else if (info.bypassed)
        drawLed (g, led, amber, true, 0.9f);
    else
        drawLed (g, led, accent, true, 0.85f);

    // Name / hint.
    const auto textArea = juce::Rectangle<float> (led.getRight() + 5.0f, bounds.getY(),
                                                  bounds.getRight() - led.getRight() - 8.0f, bounds.getHeight());
    if (! info.hasPlugin)
    {
        g.setFont (theme::font (juce::jlimit (9.0f, 11.0f, bounds.getHeight() * 0.56f), 1, 0.08f));
        g.setColour (creamFaint.withAlpha (hovering ? 0.95f : 0.65f));
        g.drawText (hovering ? "+ LOAD PLUG-IN" : juce::String ("- EMPTY -"), textArea, juce::Justification::centredLeft, true);
    }
    else
    {
        const auto textColour = ! info.loaded ? creamDim.withAlpha (0.75f)
                              : info.bypassed  ? amber
                                               : (hovering ? creamBright : cream);
        g.setFont (theme::font (juce::jlimit (10.0f, 12.5f, bounds.getHeight() * 0.62f), 2, 0.03f));
        auto nameText = info.name.isNotEmpty() ? info.name : juce::String ("Plug-in");
        if (info.isInstrument)
            nameText += juce::String::fromUTF8("  \xC2\xB7 INST");

        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawText (nameText, textArea.translated (0.0f, 1.0f), juce::Justification::centredLeft, true);
        g.setColour (textColour);
        g.drawText (nameText, textArea, juce::Justification::centredLeft, true);

        if (info.bypassed)
        {
            g.setFont (theme::font (juce::jlimit (8.0f, 9.5f, bounds.getHeight() * 0.48f), 2, 0.08f));
            g.setColour (amber.withAlpha (0.8f));
            g.drawText ("BYP", juce::Rectangle<float> (textArea.getRight() - 24.0f, bounds.getY(), 24.0f, bounds.getHeight()),
                        juce::Justification::centredRight, false);
        }
        else if (! info.loaded)
        {
            g.setFont (theme::font (juce::jlimit (8.0f, 9.5f, bounds.getHeight() * 0.48f), 2, 0.08f));
            g.setColour (recordRed.withAlpha (0.9f));
            g.drawText ("OFFLINE", juce::Rectangle<float> (textArea.getRight() - 44.0f, bounds.getY(), 44.0f, bounds.getHeight()),
                        juce::Justification::centredRight, false);
        }
    }
}

void InsertSlotButton::showContextMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader (numberLabel + "  " + (info.name.isNotEmpty() ? info.name : juce::String ("Insert")));
    menu.addItem (1, "+  Choose / replace plug-in...");
    menu.addItem (2, "Open editor", info.loaded);
    menu.addItem (3, info.bypassed ? "Enable plug-in" : "Bypass plug-in", info.hasPlugin);
    menu.addSeparator();
    menu.addItem (4, "Remove plug-in", info.hasPlugin);

    juce::Component::SafePointer<InsertSlotButton> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [safe] (int result)
                        {
                            if (safe == nullptr || result == 0)
                                return;
                            if (result == 1 && safe->onClick)        safe->onClick (safe->slotId);
                            else if (result == 2 && safe->onEdit)    safe->onEdit (safe->slotId);
                            else if (result == 3 && safe->onToggleBypass) safe->onToggleBypass (safe->slotId);
                            else if (result == 4 && safe->onRemove)  safe->onRemove (safe->slotId);
                        });
}

void InsertSlotButton::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showContextMenu();
        return;
    }

    if (info.loaded)
    {
        if (onEdit)
            onEdit (slotId);
    }
    else if (onClick)
    {
        onClick (slotId);
    }
}
} // namespace studio144
