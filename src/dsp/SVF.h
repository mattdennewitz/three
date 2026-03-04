// Based on Cytomic SvfLinearTrapOptimised2 (Andrew Simper)
// Stub -- to be implemented in GREEN phase
#pragma once

#include <cmath>

namespace dsp {

struct FilterOutput {
    float lp = 0.0f;
    float bp = 0.0f;
    float hp = 0.0f;
};

class SVF {
public:
    void prepare(float sampleRate) {
        (void)sampleRate;
    }

    void setFrequency(float freqHz) {
        (void)freqHz;
    }

    void setResonance(float Q) {
        (void)Q;
    }

    FilterOutput process(float v0) {
        (void)v0;
        return {};
    }

    void reset() {}

private:
    float fs = 44100.0f;
};

} // namespace dsp
