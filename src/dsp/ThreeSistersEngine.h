// Three-band filter engine with crossover serial chain topology
// Composes 6 SVFs (2 per band) with FREQ/SPAN/QUALITY parameter mapping
// Crossover mode: Input -> LOW(LP cascade) -> residual -> CENTRE(BP) -> residual -> HIGH(HP cascade)
#pragma once

#include "SVF.h"
#include "ParameterSmoother.h"
#include <cmath>
#include <algorithm>

namespace dsp {

struct EngineOutput {
    float low = 0.0f;
    float centre = 0.0f;
    float high = 0.0f;
    float all = 0.0f;  // low + centre + high
};

class ThreeSistersEngine {
public:
    // V/Oct exponential mapping: 0..1 -> 20Hz..20kHz
    static constexpr float kMinFreq = 20.0f;
    static constexpr float kNumOctaves = 9.96578f;       // log2(20000/20)
    static constexpr float kMaxSpanOctaves = 4.0f;       // max SPAN spread per side

    static float paramToFreqHz(float param01) {
        return kMinFreq * std::pow(2.0f, param01 * kNumOctaves);
    }

    static float freqHzToParam(float freqHz) {
        return std::log2(std::max(freqHz, kMinFreq) / kMinFreq) / kNumOctaves;
    }

    void prepare(float sampleRate) {
        fs = std::max(sampleRate, 1.0f);
        for (auto& svf : lowSvf) svf.prepare(sampleRate);
        for (auto& svf : centreSvf) svf.prepare(sampleRate);
        for (auto& svf : highSvf) svf.prepare(sampleRate);
        freqSmoother.prepare(7.0f, sampleRate);
        spanSmoother.prepare(7.0f, sampleRate);
        qualitySmoother.prepare(7.0f, sampleRate);
    }

    void setFreq(float normalised01) { freqSmoother.setTarget(normalised01); }
    void setSpan(float normalised01) { spanSmoother.setTarget(normalised01); }
    void setQuality(float bipolar01) { qualitySmoother.setTarget(bipolar01); }

    void snapParameters() {
        freqSmoother.snapToTarget();
        spanSmoother.snapToTarget();
        qualitySmoother.snapToTarget();
    }

    EngineOutput process(float input) {
        // 1. Smooth parameters in linear domain (before exponentiation)
        float freq01 = freqSmoother.next();
        float span01 = spanSmoother.next();
        float quality01 = qualitySmoother.next();

        // 2. Compute per-band frequencies
        float centreHz = paramToFreqHz(freq01);
        float spanOctaves = span01 * kMaxSpanOctaves;
        float lowHz = centreHz / std::pow(2.0f, spanOctaves);
        float highHz = centreHz * std::pow(2.0f, spanOctaves);

        // Clamp frequencies at engine level before passing to SVFs
        float maxFreq = fs * 0.49f;
        lowHz = std::max(kMinFreq, std::min(lowHz, maxFreq));
        centreHz = std::max(kMinFreq, std::min(centreHz, maxFreq));
        highHz = std::max(kMinFreq, std::min(highHz, maxFreq));

        // 3. Compute Q from QUALITY CW half
        // quality01: 0.0 = max CCW, 0.5 = neutral (Butterworth), 1.0 = max CW (self-oscillation)
        float Q;
        if (quality01 >= 0.5f) {
            // CW: 0.5 -> Q=0.5 (Butterworth-ish), 1.0 -> Q=200 (self-oscillation)
            float t = (quality01 - 0.5f) * 2.0f; // 0..1
            Q = 0.5f * std::pow(400.0f, t);
        } else {
            // CCW: Butterworth neutral (notch behavior added in Plan 03-02)
            Q = 0.707f;
        }

        // 4. Set frequency and resonance on all 6 SVFs
        for (auto& svf : lowSvf) {
            svf.setFrequency(lowHz);
            svf.setResonance(Q);
        }
        for (auto& svf : centreSvf) {
            svf.setFrequency(centreHz);
            svf.setResonance(Q);
        }
        for (auto& svf : highSvf) {
            svf.setFrequency(highHz);
            svf.setResonance(Q);
        }

        // 5. Process crossover serial chain
        // LOW: 24dB/oct LP cascade (stage1.lp -> stage2, take stage2.lp)
        auto low1 = lowSvf[0].process(input);
        auto low2 = lowSvf[1].process(low1.lp);
        float lowOut = low2.lp;

        // Residual after LOW: HP output of first LOW stage (natural SVF residual)
        float residual1 = low1.hp;

        // CENTRE: 12dB/oct BP from single SVF on residual
        auto cen1 = centreSvf[0].process(residual1);
        float centreOut = cen1.bp;

        // Residual after CENTRE: subtract bandpass to leave highs
        float residual2 = residual1 - centreOut;

        // HIGH: 24dB/oct HP cascade (stage1.hp -> stage2, take stage2.hp)
        auto high1 = highSvf[0].process(residual2);
        auto high2 = highSvf[1].process(high1.hp);
        float highOut = high2.hp;

        return { lowOut, centreOut, highOut, lowOut + centreOut + highOut };
    }

    void reset() {
        for (auto& svf : lowSvf) svf.reset();
        for (auto& svf : centreSvf) svf.reset();
        for (auto& svf : highSvf) svf.reset();
    }

private:
    SVF lowSvf[2];
    SVF centreSvf[2];
    SVF highSvf[2];
    ParameterSmoother freqSmoother;
    ParameterSmoother spanSmoother;
    ParameterSmoother qualitySmoother;
    float fs = 44100.0f;
};

} // namespace dsp
