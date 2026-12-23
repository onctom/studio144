#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>

namespace studio144
{
/** Small, allocation-free two-band shelving equaliser used on every mixer strip. */
class TwoBandEq
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        reset();
        updateCoefficients (lastLowDb, lastHighDb);
    }

    void reset() noexcept
    {
        low.reset();
        high.reset();
    }

    void setGains (float lowDb, float highDb) noexcept
    {
        if (std::abs (lowDb - lastLowDb) > 0.001f || std::abs (highDb - lastHighDb) > 0.001f)
            updateCoefficients (lowDb, highDb);
    }

    void process (juce::AudioBuffer<float>& buffer, int numSamples) noexcept
    {
        const int channels = juce::jmin (2, buffer.getNumChannels());
        numSamples = juce::jmin (numSamples, buffer.getNumSamples());

        for (int ch = 0; ch < channels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                float x = data[i];
                x = low.processSample (ch, x);
                x = high.processSample (ch, x);
                data[i] = x;
            }
        }
    }

private:
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1[2] { 0.0f, 0.0f };
        float z2[2] { 0.0f, 0.0f };

        void reset() noexcept
        {
            z1[0] = z1[1] = z2[0] = z2[1] = 0.0f;
        }

        void setCoefficients (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
        {
            b0 = static_cast<float> (nb0 / na0);
            b1 = static_cast<float> (nb1 / na0);
            b2 = static_cast<float> (nb2 / na0);
            a1 = static_cast<float> (na1 / na0);
            a2 = static_cast<float> (na2 / na0);
        }

        // RBJ cookbook low shelf, slope S = 1.
        void setLowShelf (double sr, double freq, double gainDb) noexcept
        {
            const double A = std::pow (10.0, gainDb / 40.0);
            const double w0 = 2.0 * juce::MathConstants<double>::pi * freq / sr;
            const double cw = std::cos (w0);
            const double sw = std::sin (w0);
            const double alpha = sw * 0.5 * std::sqrt (2.0);
            const double twoSqrtAAlpha = 2.0 * std::sqrt (A) * alpha;

            setCoefficients (A * ((A + 1.0) - (A - 1.0) * cw + twoSqrtAAlpha),
                            2.0 * A * ((A - 1.0) - (A + 1.0) * cw),
                             A * ((A + 1.0) - (A - 1.0) * cw - twoSqrtAAlpha),
                             (A + 1.0) + (A - 1.0) * cw + twoSqrtAAlpha,
                            -2.0 * ((A - 1.0) + (A + 1.0) * cw),
                             (A + 1.0) + (A - 1.0) * cw - twoSqrtAAlpha);
        }

        // RBJ cookbook high shelf, slope S = 1.
        void setHighShelf (double sr, double freq, double gainDb) noexcept
        {
            const double A = std::pow (10.0, gainDb / 40.0);
            const double w0 = 2.0 * juce::MathConstants<double>::pi * freq / sr;
            const double cw = std::cos (w0);
            const double sw = std::sin (w0);
            const double alpha = sw * 0.5 * std::sqrt (2.0);
            const double twoSqrtAAlpha = 2.0 * std::sqrt (A) * alpha;

            setCoefficients (A * ((A + 1.0) + (A - 1.0) * cw + twoSqrtAAlpha),
                            -2.0 * A * ((A - 1.0) + (A + 1.0) * cw),
                             A * ((A + 1.0) + (A - 1.0) * cw - twoSqrtAAlpha),
                             (A + 1.0) - (A - 1.0) * cw + twoSqrtAAlpha,
                             2.0 * ((A - 1.0) - (A + 1.0) * cw),
                             (A + 1.0) - (A - 1.0) * cw - twoSqrtAAlpha);
        }

        float processSample (int ch, float x) noexcept
        {
            // Transposed direct form II.
            const float y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return y;
        }
    };

    void updateCoefficients (float lowDb, float highDb) noexcept
    {
        lastLowDb = lowDb;
        lastHighDb = highDb;
        low.setLowShelf (sampleRate, 120.0, static_cast<double> (lowDb));
        high.setHighShelf (sampleRate, 8000.0, static_cast<double> (highDb));
    }

    double sampleRate = 48000.0;
    float lastLowDb = 0.0f, lastHighDb = 0.0f;
    Biquad low, high;
};
} // namespace studio144
