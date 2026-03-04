// Exponential one-pole parameter smoother
// Stub -- to be implemented in GREEN phase
#pragma once

#include <cmath>

namespace dsp {

class ParameterSmoother {
public:
    void prepare(float timeMs, float sampleRate) {
        (void)timeMs;
        (void)sampleRate;
    }

    void setTarget(float newTarget) {
        (void)newTarget;
    }

    float next() {
        return 0.0f;
    }

    bool isSmoothing() const {
        return false;
    }

    float getCurrentValue() const {
        return 0.0f;
    }

    void snapToTarget() {}

private:
    float currentValue = 0.0f;
    float targetValue = 0.0f;
    float alpha = 0.0f;
};

} // namespace dsp
