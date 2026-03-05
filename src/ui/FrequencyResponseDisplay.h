// Frequency response display for Three Sisters plugin
// Computes and draws SVF magnitude response curves for three filter bands
// Updates on parameter change via APVTS Listener (no timer-based polling)
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class FrequencyResponseDisplay : public juce::Component,
                                  public juce::AudioProcessorValueTreeState::Listener
{
public:
    // Band colours
    static constexpr juce::uint32 kBandLow    = 0xff4a9eff;  // soft blue
    static constexpr juce::uint32 kBandCentre  = 0xff4aff9e;  // soft green
    static constexpr juce::uint32 kBandHigh    = 0xffff6b6b;  // warm rose
    static constexpr juce::uint32 kDisplayBg   = 0xff121224;

    // Parameter mapping constants (must match ThreeSistersEngine)
    static constexpr float kMinFreq = 20.0f;
    static constexpr float kNumOctaves = 9.96578f;
    static constexpr float kMaxSpanOctaves = 4.0f;
    static constexpr float kTanhCompensation = 0.008f;

    FrequencyResponseDisplay(juce::AudioProcessorValueTreeState& vts, float sr)
        : apvts(vts), sampleRate(std::max(sr, 1.0f))
    {
        apvts.addParameterListener("FREQ", this);
        apvts.addParameterListener("SPAN", this);
        apvts.addParameterListener("QUALITY", this);
        apvts.addParameterListener("MODE", this);
    }

    ~FrequencyResponseDisplay() override
    {
        apvts.removeParameterListener("FREQ", this);
        apvts.removeParameterListener("SPAN", this);
        apvts.removeParameterListener("QUALITY", this);
        apvts.removeParameterListener("MODE", this);
    }

    void setSampleRate(float sr)
    {
        sampleRate = std::max(sr, 1.0f);
        repaint();
    }

    void parameterChanged(const juce::String& /*parameterID*/, float /*newValue*/) override
    {
        juce::MessageManager::callAsync(
            [safeThis = juce::Component::SafePointer<FrequencyResponseDisplay>(this)]
            {
                if (safeThis != nullptr)
                    safeThis->repaint();
            });
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();

        // Background
        g.setColour(juce::Colour(kDisplayBg));
        g.fillRect(bounds);

        if (bounds.getWidth() < 2.0f || bounds.getHeight() < 2.0f)
            return;

        // Read current parameter values
        float freq01    = apvts.getRawParameterValue("FREQ")->load();
        float span01    = apvts.getRawParameterValue("SPAN")->load();
        float quality01 = apvts.getRawParameterValue("QUALITY")->load();
        float mode01    = apvts.getRawParameterValue("MODE")->load();

        // Compute per-band frequencies
        float centreHz = paramToFreqHz(freq01);
        float spanOctaves = span01 * kMaxSpanOctaves;
        float lowHz  = centreHz / std::pow(2.0f, spanOctaves);
        float highHz = centreHz * std::pow(2.0f, spanOctaves);

        float maxFreq = sampleRate * 0.49f;
        lowHz    = std::max(kMinFreq, std::min(lowHz, maxFreq));
        centreHz = std::max(kMinFreq, std::min(centreHz, maxFreq));
        highHz   = std::max(kMinFreq, std::min(highHz, maxFreq));

        // Compute Q
        float Q;
        if (quality01 >= 0.5f) {
            float t = (quality01 - 0.5f) * 2.0f;
            Q = 0.5f * std::pow(400.0f, t);
        } else {
            Q = 0.707f;
        }

        // Compute SVF coefficients for each band
        float gLow    = std::tan(static_cast<float>(M_PI) * lowHz / sampleRate);
        float gCentre = std::tan(static_cast<float>(M_PI) * centreHz / sampleRate);
        float gHigh   = std::tan(static_cast<float>(M_PI) * highHz / sampleRate);
        float k       = 1.0f / std::max(Q, 0.5f) - kTanhCompensation;

        bool isCrossover = (mode01 < 0.5f);

        // Axis mapping lambdas
        float minLogFreq = std::log2(20.0f);
        float maxLogFreq = std::log2(20000.0f);
        float dbMin = -24.0f;
        float dbMax =  24.0f;

        auto freqToX = [&](float freq) -> float {
            float logF = std::log2(std::max(freq, 1.0f));
            return bounds.getX() + bounds.getWidth() * (logF - minLogFreq) / (maxLogFreq - minLogFreq);
        };

        auto dbToY = [&](float db) -> float {
            float clamped = std::max(dbMin, std::min(db, dbMax));
            return bounds.getY() + bounds.getHeight() * (1.0f - (clamped - dbMin) / (dbMax - dbMin));
        };

        // Draw subtle grid lines
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        // Frequency grid: 100, 1k, 10k
        for (float f : { 100.0f, 1000.0f, 10000.0f }) {
            float xPos = freqToX(f);
            g.drawVerticalLine(static_cast<int>(xPos), bounds.getY(), bounds.getBottom());
        }
        // dB grid: 0dB line
        {
            float yZero = dbToY(0.0f);
            g.drawHorizontalLine(static_cast<int>(yZero), bounds.getX(), bounds.getRight());
        }

        // Generate frequency points (200 log-spaced)
        static constexpr int numPoints = 200;
        float freqs[numPoints];
        for (int i = 0; i < numPoints; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(numPoints - 1);
            freqs[i] = 20.0f * std::pow(1000.0f, t);  // 20Hz to 20kHz
        }

        // Draw curves for each band
        auto drawBand = [&](juce::uint32 colour, auto magnitudeFunc)
        {
            juce::Path path;
            bool started = false;

            for (int i = 0; i < numPoints; ++i) {
                float w = 2.0f * static_cast<float>(M_PI) * freqs[i] / sampleRate;
                float mag = magnitudeFunc(w);
                float db = 20.0f * std::log10(std::max(mag, 1e-10f));
                float xPos = freqToX(freqs[i]);
                float yPos = dbToY(db);

                if (!started) {
                    path.startNewSubPath(xPos, yPos);
                    started = true;
                } else {
                    path.lineTo(xPos, yPos);
                }
            }

            g.setColour(juce::Colour(colour));
            g.strokePath(path, juce::PathStrokeType(1.5f,
                         juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };

        if (isCrossover) {
            // LOW = LP^2 (4-pole lowpass cascade)
            drawBand(kBandLow, [&](float w) -> float {
                float mag = svfMagnitudeLP(gLow, k, w);
                return mag * mag;  // 4-pole = squared
            });

            // CENTRE = BP (2-pole bandpass)
            drawBand(kBandCentre, [&](float w) -> float {
                return svfMagnitudeBP(gCentre, k, w);
            });

            // HIGH = HP^2 (4-pole highpass cascade)
            drawBand(kBandHigh, [&](float w) -> float {
                float mag = svfMagnitudeHP(gHigh, k, w);
                return mag * mag;  // 4-pole = squared
            });
        } else {
            // Formant mode: all three bands = BP (2-pole bandpass)
            drawBand(kBandLow, [&](float w) -> float {
                return svfMagnitudeBP(gLow, k, w);
            });

            drawBand(kBandCentre, [&](float w) -> float {
                return svfMagnitudeBP(gCentre, k, w);
            });

            drawBand(kBandHigh, [&](float w) -> float {
                return svfMagnitudeBP(gHigh, k, w);
            });
        }
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
    float sampleRate;

    // V/Oct mapping: 0..1 -> 20Hz..20kHz
    static float paramToFreqHz(float param01)
    {
        return kMinFreq * std::pow(2.0f, param01 * kNumOctaves);
    }

    // SVF magnitude helpers using bilinear transform variable s = j*tan(w/2)
    // Denominator for all: den = (g^2 - tan^2(w/2))^2 + (k*g*tan(w/2))^2
    // Then |den| = sqrt(den)

    static float svfDenominator(float g, float kCoeff, float w)
    {
        float tanHalf = std::tan(w * 0.5f);
        float tanSq = tanHalf * tanHalf;
        float gSq = g * g;
        float real = gSq - tanSq;
        float imag = kCoeff * g * tanHalf;
        return std::sqrt(real * real + imag * imag);
    }

    // LP magnitude: g^2 / |den|
    static float svfMagnitudeLP(float g, float kCoeff, float w)
    {
        float den = svfDenominator(g, kCoeff, w);
        if (den < 1e-15f) return 1.0f;
        return (g * g) / den;
    }

    // BP magnitude: g * |tan(w/2)| / |den|
    static float svfMagnitudeBP(float g, float kCoeff, float w)
    {
        float tanHalf = std::abs(std::tan(w * 0.5f));
        float den = svfDenominator(g, kCoeff, w);
        if (den < 1e-15f) return 1.0f;
        return (g * tanHalf) / den;
    }

    // HP magnitude: tan^2(w/2) / |den|
    static float svfMagnitudeHP(float g, float kCoeff, float w)
    {
        float tanHalf = std::tan(w * 0.5f);
        float tanSq = tanHalf * tanHalf;
        float den = svfDenominator(g, kCoeff, w);
        if (den < 1e-15f) return 1.0f;
        return tanSq / den;
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FrequencyResponseDisplay)
};
