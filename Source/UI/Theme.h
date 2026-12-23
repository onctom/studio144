#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include "Studio144Assets.h"

namespace studio144
{
namespace theme
{
//==============================================================================
// Palette: charcoal chassis, walnut cheeks, warm cream silkscreen and the four
// faded track colours of a well-used vintage four-track cassette workstation.
inline const juce::Colour bgDeep        { 0xff0e0d0c };
inline const juce::Colour chassis       { 0xff232120 };
inline const juce::Colour chassisLight  { 0xff35322e };
inline const juce::Colour chassisDark   { 0xff161514 };
inline const juce::Colour panel         { 0xff2a2825 };
inline const juce::Colour panelRaised   { 0xff3a3732 };
inline const juce::Colour panelDark     { 0xff171614 };
inline const juce::Colour panelRecess   { 0xff111110 };
inline const juce::Colour ink           { 0xff0c0b0a };
inline const juce::Colour cream         { 0xffe8dcc0 };
inline const juce::Colour creamDim      { 0xffab9f88 };
inline const juce::Colour creamFaint    { 0xff766e5f };
inline const juce::Colour creamBright   { 0xfffff3d6 };

inline const juce::Colour wood         { 0xff5a3319 };
inline const juce::Colour woodDark     { 0xff2d180b };
inline const juce::Colour woodLight    { 0xff8a552d };

inline const juce::Colour orange       { 0xffe58b2f };
inline const juce::Colour red          { 0xffd24a3b };
inline const juce::Colour green        { 0xff72a64a };
inline const juce::Colour blue         { 0xff3d87b8 };
inline const juce::Colour amber        { 0xffffb64a };
inline const juce::Colour recordRed    { 0xffe8432e };
inline const juce::Colour vfdMint      { 0xff8ff5e0 };
inline const juce::Colour vfdDim       { 0xff2b6f63 };
inline const juce::Colour vfdGlass     { 0xff07110f };

inline const juce::Colour vuFaceLight  { 0xfff2e3b6 };
inline const juce::Colour vuFaceMid    { 0xffe3cd93 };
inline const juce::Colour vuFaceDark   { 0xffbfa066 };
inline const juce::Colour vuRed        { 0xffb93424 };

inline const juce::Colour meterGreen   { 0xff5fd05a };
inline const juce::Colour meterAmber   { 0xffffb43c };
inline const juce::Colour meterRed     { 0xffff4938 };

inline juce::Colour trackColour (int track)
{
    switch (track & 3)
    {
        case 0: return orange;
        case 1: return red;
        case 2: return green;
        default: return blue;
    }
}

inline juce::Colour trackColourDim (int track)
{
    return trackColour (track).withMultipliedBrightness (0.55f).withMultipliedSaturation (0.8f);
}

//==============================================================================
// Typography: Barlow Condensed embedded in the binary data target.
inline juce::Typeface::Ptr barlowTypeface (int weight)
{
    static juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (
        Studio144Assets::BarlowCondensedRegular_ttf, Studio144Assets::BarlowCondensedRegular_ttfSize);
    static juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (
        Studio144Assets::BarlowCondensedMedium_ttf, Studio144Assets::BarlowCondensedMedium_ttfSize);
    static juce::Typeface::Ptr semibold = juce::Typeface::createSystemTypefaceFor (
        Studio144Assets::BarlowCondensedSemiBold_ttf, Studio144Assets::BarlowCondensedSemiBold_ttfSize);

    if (weight >= 2)
        return semibold;
    if (weight == 1)
        return medium;
    return regular;
}

inline juce::Font font (float height, int weight = 1, float extraKerning = 0.0f)
{
    auto f = juce::Font (juce::FontOptions (barlowTypeface (weight)).withHeight (height));
    if (extraKerning != 0.0f)
        f = f.withExtraKerningFactor (extraKerning);
    return f;
}

//==============================================================================
// Fader / gain helpers. Faders work in a 0..1 position mapped to -60..+6 dB with a
// gentle audio taper so the useful region around unity is comfortable to hit.
inline constexpr float faderMinDb = -60.0f;
inline constexpr float faderMaxDb = 6.0f;
inline constexpr float faderTaper = 0.7385f;

inline float faderPositionToGain (float position)
{
    const float p = juce::jlimit (0.0f, 1.0f, position);
    if (p <= 0.0005f)
        return 0.0f;
    const float norm = std::pow (p, 1.0f / faderTaper);
    const float db = faderMinDb + (faderMaxDb - faderMinDb) * norm;
    return juce::Decibels::decibelsToGain (db, faderMinDb);
}

inline float gainToFaderPosition (float gain)
{
    if (gain <= 0.00001f)
        return 0.0f;
    const float db = juce::Decibels::gainToDecibels (gain, faderMinDb);
    const float norm = juce::jlimit (0.0f, 1.0f, (db - faderMinDb) / (faderMaxDb - faderMinDb));
    return std::pow (norm, faderTaper);
}

inline juce::String gainToDbText (double gain, bool withUnit = true)
{
    if (gain <= 0.0001)
        return withUnit ? juce::String ("-inf dB") : juce::String ("-inf");
    const double db = juce::Decibels::gainToDecibels (gain, static_cast<double> (faderMinDb));
    const juce::String num = (db > 0.0 ? "+" : "") + juce::String (db, 1);
    return withUnit ? num + " dB" : num;
}

inline juce::String dbValueText (float db, int decimals = 1)
{
    return (db > 0.0001f ? "+" : "") + juce::String (db, decimals);
}

inline float peakToVuNorm (float peak)
{
    if (peak <= 0.000001f)
        return 0.0f;
    const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
    return juce::jlimit (0.0f, 1.0f, (db + 20.0f) / 23.0f);
}

inline float peakToMeterNorm (float peak)
{
    if (peak <= 0.000001f)
        return 0.0f;
    const float db = juce::Decibels::gainToDecibels (peak, -80.0f);
    return juce::jlimit (0.0f, 1.0f, (db + 36.0f) / 39.0f);
}

//==============================================================================
// Shared vintage drawing primitives.
inline void addGlowText (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
                         const juce::Font& f, juce::Colour colour, juce::Justification justification,
                         float glowRadius = 5.0f)
{
    g.setFont (f);
    g.setColour (colour.withAlpha (0.22f));
    for (int dx = -1; dx <= 1; ++dx)
        g.drawText (text, area.translated (dx, 0), justification, false);
    g.setColour (colour);
    g.drawText (text, area, justification, false);

    if (glowRadius > 0.0f)
    {
        g.setColour (colour.withAlpha (0.08f));
        g.drawText (text, area.translated (0, -1), justification, false);
        g.drawText (text, area.translated (0, 1), justification, false);
    }
}

inline void drawScrew (juce::Graphics& g, float cx, float cy, float radius)
{
    juce::Rectangle<float> r (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (r.translated (0.8f, 1.0f));

    juce::ColourGradient grad (juce::Colour (0xff8d877a), r.getX() + radius * 0.3f, r.getY(),
                               juce::Colour (0xff2c2a26), r.getRight(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillEllipse (r);

    g.setColour (juce::Colour (0xffc9c0ac).withAlpha (0.35f));
    g.drawEllipse (r.reduced (0.6f), 0.9f);

    // Cross slot.
    g.setColour (juce::Colours::black.withAlpha (0.62f));
    const float arm = radius * 0.62f;
    const float thick = juce::jmax (1.1f, radius * 0.22f);
    g.saveState();
    g.addTransform (juce::AffineTransform::rotation (0.55f, cx, cy));
    g.fillRoundedRectangle (cx - arm, cy - thick * 0.5f, arm * 2.0f, thick, thick * 0.4f);
    g.fillRoundedRectangle (cx - thick * 0.5f, cy - arm, thick, arm * 2.0f, thick * 0.4f);
    g.restoreState();
}

inline void drawBrushedPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 6.0f,
                              bool recessed = false, juce::Colour tint = juce::Colour (0x00000000))
{
    juce::Path path;
    path.addRoundedRectangle (r, radius);

    // Shadow below the panel edge.
    if (! recessed)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f).expanded (0.5f), radius + 0.5f);
    }

    const auto top = recessed ? juce::Colour (0xff121110) : juce::Colour (0xff3b3833);
    const auto bottom = recessed ? juce::Colour (0xff24221f) : juce::Colour (0xff211f1c);

    juce::ColourGradient grad (top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillPath (path);

    if (tint.getAlpha() > 0)
    {
        g.setColour (tint);
        g.fillPath (path);
    }

    // Fine horizontal brushing.
    g.saveState();
    g.reduceClipRegion (path);
    juce::Random rng (static_cast<juce::int64> (r.getX() * 13 + r.getY() * 7 + r.getWidth()));
    const int lines = juce::jlimit (4, 46, static_cast<int> (r.getHeight() / 2.0f));
    for (int i = 0; i < lines; ++i)
    {
        const float y = r.getY() + rng.nextFloat() * r.getHeight();
        g.setColour (rng.nextBool() ? juce::Colours::white.withAlpha (0.022f) : juce::Colours::black.withAlpha (0.05f));
        g.drawHorizontalLine (static_cast<int> (y), r.getX(), r.getRight());
    }
    g.restoreState();

    // Bevel.
    if (recessed)
    {
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.055f));
        g.drawRoundedRectangle (r.reduced (1.6f), radius - 1.0f, 0.8f);
    }
    else
    {
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (r, radius, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawLine (r.getX() + radius, r.getY() + 1.0f, r.getRight() - radius, r.getY() + 1.0f, 1.0f);
    }
}

inline void drawRecessedWell (juce::Graphics& g, juce::Rectangle<float> r, float radius = 4.0f)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.0f), radius);
    juce::ColourGradient grad (juce::Colour (0xff0c0b0a), r.getX(), r.getY(),
                               juce::Colour (0xff252320), r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (r, radius, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawLine (r.getX() + radius, r.getBottom() - 0.5f, r.getRight() - radius, r.getBottom() - 0.5f, 1.0f);
}

inline void drawLed (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour colour, bool lit, float glow = 1.0f)
{
    if (lit)
    {
        g.setColour (colour.withAlpha (0.25f * glow));
        g.fillEllipse (r.expanded (3.0f));
        g.setColour (colour.withAlpha (0.4f * glow));
        g.fillEllipse (r.expanded (1.4f));
    }

    const auto base = lit ? colour.brighter (0.45f) : colour.withMultipliedBrightness (0.28f).withMultipliedSaturation (0.6f);
    juce::ColourGradient grad (base.brighter (0.25f), r.getCentreX() - r.getWidth() * 0.2f, r.getY(),
                               base.darker (0.5f), r.getCentreX() + r.getWidth() * 0.2f, r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillEllipse (r);

    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (r, 0.8f);

    if (lit)
    {
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.fillEllipse (r.getX() + r.getWidth() * 0.22f, r.getY() + r.getHeight() * 0.16f,
                       r.getWidth() * 0.28f, r.getHeight() * 0.24f);
    }
}

inline void drawEngravedLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
                               juce::Justification just = juce::Justification::centredLeft,
                               float height = 12.0f, juce::Colour colour = creamDim, float kerning = 0.12f)
{
    g.setFont (font (height, 2, kerning));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawText (text, area.translated (0, 1), just, false);
    g.setColour (colour);
    g.drawText (text, area, just, false);
}

//==============================================================================
// Procedural worn chassis + walnut cheeks background (cached once by MainPanel).
inline void paintStudioBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (bgDeep);

    juce::Random rng (144144);

    // ---- Chassis -----------------------------------------------------------------
    const int cheek = 26;
    const juce::Rectangle<float> body (static_cast<float> (cheek), 0.0f,
                                       static_cast<float> (w - cheek * 2), static_cast<float> (h));

    juce::ColourGradient bodyGrad (juce::Colour (0xff34312d), 0.0f, 0.0f,
                                   juce::Colour (0xff191816), 0.0f, static_cast<float> (h), false);
    g.setGradientFill (bodyGrad);
    g.fillRect (body);

    // Soft vignette and overhead warm light.
    {
        juce::ColourGradient light (juce::Colour (0x18ffe2b0), static_cast<float> (w) * 0.45f, -120.0f,
                                    juce::Colour (0x00ffe2b0), static_cast<float> (w) * 0.45f, static_cast<float> (h) * 0.75f, true);
        g.setGradientFill (light);
        g.fillRect (body);
    }

    // Brushed horizontal metal grain.
    for (int y = 0; y < h; y += 2)
    {
        const float alpha = 0.012f + rng.nextFloat() * 0.03f;
        g.setColour (rng.nextBool() ? juce::Colours::white.withAlpha (alpha) : juce::Colours::black.withAlpha (alpha * 1.5f));
        g.drawHorizontalLine (y, body.getX(), body.getRight());
    }

    // Worn patches: lighter rubbed areas and darker smudges.
    for (int i = 0; i < 26; ++i)
    {
        const float x = body.getX() + rng.nextFloat() * body.getWidth();
        const float y = rng.nextFloat() * static_cast<float> (h);
        const float rw = 60.0f + rng.nextFloat() * 220.0f;
        const float rh = 20.0f + rng.nextFloat() * 80.0f;
        g.setColour (rng.nextBool() ? juce::Colour (0xfffff1d0).withAlpha (0.018f)
                                    : juce::Colours::black.withAlpha (0.07f));
        g.fillEllipse (x - rw * 0.5f, y - rh * 0.5f, rw, rh);
    }

    // Hairline scratches and scuffs.
    for (int i = 0; i < 170; ++i)
    {
        const float x = body.getX() + rng.nextFloat() * body.getWidth();
        const float y = rng.nextFloat() * static_cast<float> (h);
        const float len = 6.0f + rng.nextFloat() * 55.0f;
        const float angle = (rng.nextFloat() - 0.5f) * 0.9f + (rng.nextBool() ? 0.0f : juce::MathConstants<float>::halfPi * 0.25f);
        g.setColour (rng.nextBool() ? juce::Colour (0xfff4e6c8).withAlpha (0.02f + rng.nextFloat() * 0.05f)
                                    : juce::Colours::black.withAlpha (0.05f + rng.nextFloat() * 0.08f));
        g.drawLine (x, y, x + std::cos (angle) * len, y + std::sin (angle) * len, 0.7f);
    }

    // Edge wear along the side seams and top/bottom.
    for (int i = 0; i < 24; ++i)
    {
        const bool leftSide = rng.nextBool();
        const float x = leftSide ? body.getX() : body.getRight();
        const float y = rng.nextFloat() * static_cast<float> (h);
        g.setColour (juce::Colour (0xffffe9c0).withAlpha (0.05f + rng.nextFloat() * 0.05f));
        g.fillEllipse (x - 18.0f + rng.nextFloat() * 10.0f, y, 24.0f + rng.nextFloat() * 22.0f, 3.0f + rng.nextFloat() * 4.0f);
    }

    // ---- Walnut side cheeks ------------------------------------------------------
    auto drawWood = [&] (float x, float width)
    {
        juce::ColourGradient woodGrad (juce::Colour (0xff2a160a), x, 0.0f,
                                       juce::Colour (0xff6c3f1f), x + width * 0.45f, 0.0f, false);
        woodGrad.addColour (0.72, juce::Colour (0xff4a2913));
        woodGrad.addColour (1.0, juce::Colour (0xff22110a));
        g.setGradientFill (woodGrad);
        g.fillRect (x, 0.0f, width, static_cast<float> (h));

        // Long wavy grain lines.
        for (int i = 0; i < 74; ++i)
        {
            const float baseX = x + rng.nextFloat() * width;
            const float amp = 1.0f + rng.nextFloat() * 3.0f;
            const float freq = 0.006f + rng.nextFloat() * 0.012f;
            const float phase = rng.nextFloat() * 6.28f;
            juce::Path grain;
            for (int y = 0; y <= h; y += 6)
            {
                const float gx = baseX + std::sin (static_cast<float> (y) * freq + phase) * amp;
                if (y == 0)
                    grain.startNewSubPath (gx, static_cast<float> (y));
                else
                    grain.lineTo (gx, static_cast<float> (y));
            }
            g.setColour (rng.nextBool() ? juce::Colour (0xff120803).withAlpha (0.16f + rng.nextFloat() * 0.16f)
                                        : juce::Colour (0xffb07a45).withAlpha (0.05f + rng.nextFloat() * 0.08f));
            g.strokePath (grain, juce::PathStrokeType (0.6f + rng.nextFloat() * 1.1f));
        }

        // A few dark knot marks.
        for (int i = 0; i < 4; ++i)
        {
            const float kx = x + 6.0f + rng.nextFloat() * (width - 12.0f);
            const float ky = 60.0f + rng.nextFloat() * (static_cast<float> (h) - 120.0f);
            for (int ring = 4; ring >= 1; --ring)
            {
                g.setColour (juce::Colour (0xff1a0c05).withAlpha (0.14f));
                g.drawEllipse (kx - ring * 2.6f, ky - ring * 5.0f, ring * 5.2f, ring * 10.0f, 1.0f);
            }
        }

        // Polished edge highlights.
        g.setColour (juce::Colour (0xffffd9a8).withAlpha (0.10f));
        g.drawVerticalLine (static_cast<int> (x + 1.0f), 0.0f, static_cast<float> (h));
        g.drawVerticalLine (static_cast<int> (x + width - 2.0f), 0.0f, static_cast<float> (h));
    };

    drawWood (0.0f, static_cast<float> (cheek));
    drawWood (static_cast<float> (w - cheek), static_cast<float> (cheek));

    // Shadow cast by the cheeks onto the chassis.
    {
        juce::ColourGradient s1 (juce::Colours::black.withAlpha (0.55f), static_cast<float> (cheek), 0.0f,
                                 juce::Colour (0x00000000), static_cast<float> (cheek + 14), 0.0f, false);
        g.setGradientFill (s1);
        g.fillRect (static_cast<float> (cheek), 0.0f, 14.0f, static_cast<float> (h));

        juce::ColourGradient s2 (juce::Colours::black.withAlpha (0.55f), static_cast<float> (w - cheek), 0.0f,
                                 juce::Colour (0x00000000), static_cast<float> (w - cheek - 14), 0.0f, false);
        g.setGradientFill (s2);
        g.fillRect (static_cast<float> (w - cheek - 14), 0.0f, 14.0f, static_cast<float> (h));
    }

    // Seam line between wood and chassis.
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawVerticalLine (cheek - 1, 0.0f, static_cast<float> (h));
    g.drawVerticalLine (w - cheek, 0.0f, static_cast<float> (h));

    // Corner screws on the chassis face.
    for (const auto& pt : { juce::Point<float> (40.0f, 14.0f), juce::Point<float> (w - 40.0f, 14.0f),
                            juce::Point<float> (40.0f, h - 14.0f), juce::Point<float> (w - 40.0f, h - 14.0f) })
        drawScrew (g, pt.x, pt.y, 4.2f);

    // Subtle outer frame line.
    g.setColour (juce::Colours::black.withAlpha (0.85f));
    g.drawRect (0, 0, w, h, 1);
}
} // namespace theme
} // namespace studio144
