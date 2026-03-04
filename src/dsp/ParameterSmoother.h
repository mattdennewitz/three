// Exponential one-pole parameter smoother
// Prevents zipper artifacts on parameter changes from UI/automation
#pragma once

#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace dsp {

class ParameterSmoother {
public:
    void prepare(float timeMs, float sampleRate) {
        // Compute smoothing coefficient from time constant and sample rate.
        // Uses 2*pi as the decay rate (not the standard 1/tau form), so the
        // smoother reaches ~99.8% of the target after timeMs milliseconds.
        float safeTime = std::max(timeMs, 0.1f);
        float safeRate = std::max(sampleRate, 1.0f);
        alpha = 1.0f - std::exp(-2.0f * static_cast<float>(M_PI) / (safeTime * 0.001f * safeRate));
    }

    void setTarget(float newTarget) {
        targetValue = newTarget;
    }

    float next() {
        currentValue += alpha * (targetValue - currentValue);
        // Snap to target when the remaining difference is inaudible.
        // Uses the same threshold as isSmoothing() for consistency.
        if (std::abs(targetValue - currentValue) <= convergenceThreshold)
            currentValue = targetValue;
        return currentValue;
    }

    bool isSmoothing() const {
        return std::abs(targetValue - currentValue) > convergenceThreshold;
    }

    float getCurrentValue() const {
        return currentValue;
    }

    void snapToTarget() {
        currentValue = targetValue;
    }

private:
    static constexpr float convergenceThreshold = 1e-5f;
    float currentValue = 0.0f;
    float targetValue = 0.0f;
    float alpha = 0.0f;
};

} // namespace dsp
