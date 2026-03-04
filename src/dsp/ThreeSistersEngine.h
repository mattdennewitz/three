// Three-band filter engine with crossover and formant modes
// Composes 6 SVFs (2 per band) with FREQ/SPAN/QUALITY parameter mapping
// Crossover mode: Input -> LOW(LP cascade) -> residual -> CENTRE(BP) -> residual -> HIGH(HP cascade)
// Formant mode: Three parallel independent 12dB/oct bandpass filters
// QUALITY CW = resonance to self-oscillation, CCW = notch via SVF identity (notch = LP + HP)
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
        modeSmoother.prepare(15.0f, sampleRate);
    }

    void setFreq(float normalised01) { freqSmoother.setTarget(normalised01); }
    void setSpan(float normalised01) { spanSmoother.setTarget(normalised01); }
    void setQuality(float bipolar01) { qualitySmoother.setTarget(bipolar01); }
    void setMode(float mode01) { modeSmoother.setTarget(mode01); }  // 0=crossover, 1=formant

    void snapParameters() {
        freqSmoother.snapToTarget();
        spanSmoother.snapToTarget();
        qualitySmoother.snapToTarget();
        modeSmoother.snapToTarget();
    }

    EngineOutput process(float input) {
        // 1. Smooth parameters in linear domain (before exponentiation)
        float freq01 = freqSmoother.next();
        float span01 = spanSmoother.next();
        float quality01 = qualitySmoother.next();
        float modeBlend = modeSmoother.next();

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

        // 3. Compute Q and notch depth from QUALITY
        // quality01: 0.0 = max CCW (deep notch), 0.5 = neutral, 1.0 = max CW (self-oscillation)
        float Q;
        float notchDepth = 0.0f;
        if (quality01 >= 0.5f) {
            // CW: 0.5 -> Q=0.5, 1.0 -> Q=200 (self-oscillation)
            float t = (quality01 - 0.5f) * 2.0f; // 0..1
            Q = 0.5f * std::pow(400.0f, t);
        } else {
            // CCW: Butterworth Q to avoid phaser artifacts, notch depth increases
            Q = 0.707f;
            float ccwAmount = 1.0f - (quality01 / 0.5f);  // 0 at center, 1 at max CCW
            notchDepth = std::pow(ccwAmount, 0.5f);  // sqrt curve: subtle near center, deep at extreme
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

        // 5. Process based on mode blend
        EngineOutput out;
        if (modeBlend < 1e-5f) {
            // Pure crossover -- skip formant path
            out = processCrossover(input, notchDepth);
        } else if (modeBlend > 1.0f - 1e-5f) {
            // Pure formant -- skip crossover path
            out = processFormant(input, notchDepth);
        } else {
            // Transition: process both paths and blend
            auto co = processCrossover(input, notchDepth);
            auto fm = processFormant(input, notchDepth);
            float a = 1.0f - modeBlend;
            float b = modeBlend;
            out.low    = co.low * a    + fm.low * b;
            out.centre = co.centre * a + fm.centre * b;
            out.high   = co.high * a   + fm.high * b;
        }
        out.all = out.low + out.centre + out.high;
        return out;
    }

    void reset() {
        for (auto& svf : lowSvf) svf.reset();
        for (auto& svf : centreSvf) svf.reset();
        for (auto& svf : highSvf) svf.reset();
    }

private:
    // Apply notch using SVF identity: notch = LP + HP
    // Interpolates between normal output and notch output based on notchDepth
    static float applyNotch(const FilterOutput& svfOut, float normalOutput, float notchDepth) {
        float notchOutput = svfOut.lp + svfOut.hp;
        return normalOutput + notchDepth * (notchOutput - normalOutput);
    }

    // Crossover mode: serial chain topology
    // Input -> LOW(LP cascade) -> residual -> CENTRE(BP) -> residual -> HIGH(HP cascade)
    EngineOutput processCrossover(float input, float notchDepth) {
        // LOW: 24dB/oct LP cascade (stage1.lp -> stage2, take stage2.lp)
        auto low1 = lowSvf[0].process(input);
        auto low2 = lowSvf[1].process(low1.lp);
        float lowOut = low2.lp;

        // Residual after LOW: HP output of first LOW stage (natural SVF residual)
        float residual1 = low1.hp;

        // CENTRE: 12dB/oct BP from single SVF on residual
        auto cen1 = centreSvf[0].process(residual1);
        float centreOut = cen1.bp;

        // Keep centreSvf[1] state warm for mode transitions
        centreSvf[1].process(cen1.bp);

        // Residual after CENTRE: subtract bandpass to leave highs
        float residual2 = residual1 - centreOut;

        // HIGH: 24dB/oct HP cascade (stage1.hp -> stage2, take stage2.hp)
        auto high1 = highSvf[0].process(residual2);
        auto high2 = highSvf[1].process(high1.hp);
        float highOut = high2.hp;

        // Apply notch if QUALITY is CCW
        if (notchDepth > 0.0f) {
            lowOut = applyNotch(low2, lowOut, notchDepth);
            centreOut = applyNotch(cen1, centreOut, notchDepth);
            highOut = applyNotch(high2, highOut, notchDepth);
        }

        return { lowOut, centreOut, highOut, 0.0f };
    }

    // Formant mode: three parallel independent 12dB/oct bandpass filters
    // Each band processes the original input independently
    EngineOutput processFormant(float input, float notchDepth) {
        // LOW: single SVF bandpass (12dB/oct)
        auto low1 = lowSvf[0].process(input);
        float lowOut = low1.bp;
        // Keep stage[1] state warm by feeding stage[0] output
        lowSvf[1].process(low1.lp);

        // CENTRE: single SVF bandpass (12dB/oct)
        auto cen1 = centreSvf[0].process(input);
        float centreOut = cen1.bp;
        centreSvf[1].process(cen1.bp);

        // HIGH: single SVF bandpass (12dB/oct)
        auto high1 = highSvf[0].process(input);
        float highOut = high1.bp;
        // Keep stage[1] state warm
        highSvf[1].process(high1.lp);

        // Apply notch if QUALITY is CCW
        if (notchDepth > 0.0f) {
            lowOut = applyNotch(low1, lowOut, notchDepth);
            centreOut = applyNotch(cen1, centreOut, notchDepth);
            highOut = applyNotch(high1, highOut, notchDepth);
        }

        return { lowOut, centreOut, highOut, 0.0f };
    }

    SVF lowSvf[2];
    SVF centreSvf[2];
    SVF highSvf[2];
    ParameterSmoother freqSmoother;
    ParameterSmoother spanSmoother;
    ParameterSmoother qualitySmoother;
    ParameterSmoother modeSmoother;
    float fs = 44100.0f;
};

} // namespace dsp
