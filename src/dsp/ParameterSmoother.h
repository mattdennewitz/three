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
        // alpha determines how quickly we approach the target per sample.
        // After timeMs milliseconds, the smoother converges to within ~1% of target.
        alpha = 1.0f - std::exp(-2.0f * static_cast<float>(M_PI) / (timeMs * 0.001f * sampleRate));
    }

    void setTarget(float newTarget) {
        targetValue = newTarget;
    }

    float next() {
        currentValue += alpha * (targetValue - currentValue);
        // Snap to target when close enough that float precision prevents
        // further convergence. Uses the same threshold as isSmoothing()
        // to ensure consistent behavior.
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
