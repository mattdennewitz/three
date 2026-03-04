// Based on Cytomic SvfLinearTrapOptimised2 (Andrew Simper)
// See cytomic.com/technical-papers/ for reference
// TPT state-variable filter with tanh saturation at integrator outputs
#pragma once

#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace dsp {

struct FilterOutput {
    float lp = 0.0f;
    float bp = 0.0f;
    float hp = 0.0f;
};

class SVF {
public:
    void prepare(float sampleRate) {
        fs = std::max(sampleRate, 1.0f);
        reset();
    }

    void setFrequency(float freqHz) {
        // Clamp to safe range: [20Hz, 0.49 * sampleRate]
        freq = std::max(20.0f, std::min(freqHz, fs * 0.49f));
        g = std::tan(static_cast<float>(M_PI) * freq / fs);
        updateCoefficients();
    }

    void setResonance(float Q) {
        // k = 1/Q is the linear damping coefficient.
        // tanh saturation at integrator states adds energy loss that prevents
        // self-oscillation even at k=0. To model the OTA integrator gain
        // overshoot in the analog hardware (which pushes the loop gain past
        // unity), we subtract a small compensation factor. This makes k
        // slightly negative at high Q, creating a limit cycle bounded by tanh.
        // Empirically calibrated: Q=200 produces stable self-oscillation at ~0.02 amplitude
        static constexpr float tanhCompensation = 0.008f;
        k = 1.0f / std::max(Q, 0.5f) - tanhCompensation;
        updateCoefficients();
    }

    FilterOutput process(float v0) {
        float v3 = v0 - ic2eq;
        float v1 = a1 * ic1eq + a2 * v3;
        float v2 = ic2eq + a2 * ic1eq + a3 * v3;

        // Integrator state update with tanh saturation (OTA modeling)
        ic1eq = std::tanh(2.0f * v1 - ic1eq);
        ic2eq = std::tanh(2.0f * v2 - ic2eq);

        return {
            .lp = v2,
            .bp = v1,
            .hp = v0 - k * v1 - v2
        };
    }

    void reset() {
        ic1eq = 0.0f;
        ic2eq = 0.0f;
    }

private:
    void updateCoefficients() {
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    float fs = 44100.0f;
    float freq = 1000.0f;
    float g = 0.0f;
    float k = 1.0f;
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1eq = 0.0f, ic2eq = 0.0f;
};

} // namespace dsp
