// ParameterSmoother unit tests -- convergence, sample rate, isSmoothing, retargeting
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "dsp/ParameterSmoother.h"
#include <cmath>

// --- Convergence Tests ---

TEST_CASE("Smoother converges within 5ms at 44100Hz", "[smoother][convergence]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(5.0f, 44100.0f);
    smoother.setTarget(1.0f);

    // ~5ms at 44100Hz = ~220 samples
    float value = 0.0f;
    for (int i = 0; i < 220; ++i) {
        value = smoother.next();
    }

    // Should be within 1% of target
    REQUIRE(value > 0.99f);
    REQUIRE(value < 1.01f);
}

TEST_CASE("Smoother converges within 10ms at 44100Hz", "[smoother][convergence]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(10.0f, 44100.0f);
    smoother.setTarget(1.0f);

    // ~10ms at 44100Hz = ~441 samples
    float value = 0.0f;
    for (int i = 0; i < 441; ++i) {
        value = smoother.next();
    }

    // Should be within 1% of target
    REQUIRE(value > 0.99f);
    REQUIRE(value < 1.01f);
}

// --- Sample Rate Tests ---

TEST_CASE("Different sample rates produce different convergence", "[smoother][sample-rate]") {
    // At 44100Hz, 5ms = 220 samples
    dsp::ParameterSmoother smoother44;
    smoother44.prepare(5.0f, 44100.0f);
    smoother44.setTarget(1.0f);

    // At 48000Hz, 5ms = 240 samples
    dsp::ParameterSmoother smoother48;
    smoother48.prepare(5.0f, 48000.0f);
    smoother48.setTarget(1.0f);

    // After same number of SAMPLES (220), the 48kHz smoother should be
    // further from target because it has a different alpha
    float val44 = 0.0f, val48 = 0.0f;
    for (int i = 0; i < 220; ++i) {
        val44 = smoother44.next();
        val48 = smoother48.next();
    }

    // 44.1kHz should be closer to target (220 samples = exactly 5ms at 44.1k)
    // 48kHz with 220 samples is only ~4.58ms, so it should be slightly behind
    REQUIRE(val44 > val48);
}

TEST_CASE("Smoother converges at 48000Hz proportionally", "[smoother][sample-rate]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(5.0f, 48000.0f);
    smoother.setTarget(1.0f);

    // 5ms at 48000Hz = 240 samples
    float value = 0.0f;
    for (int i = 0; i < 240; ++i) {
        value = smoother.next();
    }

    // Should be within 1% of target
    REQUIRE(value > 0.99f);
    REQUIRE(value < 1.01f);
}

// --- isSmoothing Tests ---

TEST_CASE("isSmoothing returns true during transition", "[smoother][is-smoothing]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(5.0f, 44100.0f);

    // Initially both at 0, should not be smoothing
    REQUIRE_FALSE(smoother.isSmoothing());

    // Set target, should now be smoothing
    smoother.setTarget(1.0f);
    REQUIRE(smoother.isSmoothing());

    // After a few samples, still smoothing
    for (int i = 0; i < 100; ++i)
        smoother.next();
    REQUIRE(smoother.isSmoothing());

    // After many more samples (well past convergence), should stop smoothing
    for (int i = 0; i < 5000; ++i)
        smoother.next();
    REQUIRE_FALSE(smoother.isSmoothing());
}

// --- Stability Tests ---

TEST_CASE("Converged smoother returns target value with no drift", "[smoother][stability]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(5.0f, 44100.0f);
    smoother.setTarget(0.75f);

    // Converge fully (many time constants worth of samples)
    for (int i = 0; i < 5000; ++i)
        smoother.next();

    // Now calling next() should return very close to the target
    float value = smoother.next();
    REQUIRE_THAT(static_cast<double>(value),
                 Catch::Matchers::WithinAbs(0.75, 1e-5));

    // Call again -- still the same (no drift)
    float value2 = smoother.next();
    REQUIRE_THAT(static_cast<double>(value2),
                 Catch::Matchers::WithinAbs(0.75, 1e-5));
}

// --- Retarget Tests ---

TEST_CASE("Retargeting mid-smoothing redirects toward new target", "[smoother][retarget]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(5.0f, 44100.0f);
    smoother.setTarget(1.0f);

    // Smooth partway (about 50 samples -- well before 5ms=220 sample convergence)
    float midValue = 0.0f;
    for (int i = 0; i < 50; ++i)
        midValue = smoother.next();

    // Should have moved significantly toward target but not converged
    // (at 50 samples of 220 total: ~1-0.972^50 ~= 0.76)
    REQUIRE(midValue > 0.3f);
    REQUIRE(midValue < 0.95f);

    // Retarget to 0.5
    smoother.setTarget(0.5f);

    // After convergence, should be at 0.5
    for (int i = 0; i < 1000; ++i)
        smoother.next();

    float finalValue = smoother.next();
    REQUIRE_THAT(static_cast<double>(finalValue),
                 Catch::Matchers::WithinAbs(0.5, 0.01));
}

// --- Snap Tests ---

TEST_CASE("snapToTarget immediately converges", "[smoother][snap]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(5.0f, 44100.0f);
    smoother.setTarget(0.8f);

    // Snap should immediately set current to target
    smoother.snapToTarget();

    REQUIRE_THAT(static_cast<double>(smoother.getCurrentValue()),
                 Catch::Matchers::WithinAbs(0.8, 1e-6));
    REQUIRE_FALSE(smoother.isSmoothing());

    // next() should return the target immediately
    float value = smoother.next();
    REQUIRE_THAT(static_cast<double>(value),
                 Catch::Matchers::WithinAbs(0.8, 1e-6));
}

// --- Instantaneous Movement Test ---

TEST_CASE("First next() after setTarget moves toward target", "[smoother][convergence]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(5.0f, 44100.0f);
    smoother.setTarget(1.0f);

    float value = smoother.next();

    // Value should have moved from 0 toward 1 (not still at 0)
    REQUIRE(value > 0.0f);
    REQUIRE(value < 1.0f);
}

TEST_CASE("Smoother handles zero and negative timeMs safely", "[smoother][stability]") {
    // Zero timeMs should be clamped to 0.1ms minimum, not produce NaN
    {
        dsp::ParameterSmoother smoother;
        smoother.prepare(0.0f, 44100.0f);
        smoother.setTarget(1.0f);
        float value = smoother.next();
        REQUIRE_FALSE(std::isnan(value));
        REQUIRE_FALSE(std::isinf(value));
        REQUIRE(value > 0.0f);
    }

    // Negative timeMs should be clamped, not produce divergent alpha
    {
        dsp::ParameterSmoother smoother;
        smoother.prepare(-5.0f, 44100.0f);
        smoother.setTarget(1.0f);
        for (int i = 0; i < 1000; ++i) {
            float value = smoother.next();
            REQUIRE_FALSE(std::isnan(value));
            REQUIRE_FALSE(std::isinf(value));
        }
    }
}

TEST_CASE("Smoother converges downward from high to low", "[smoother][convergence]") {
    dsp::ParameterSmoother smoother;
    smoother.prepare(5.0f, 44100.0f);
    smoother.setTarget(1.0f);
    smoother.snapToTarget();

    // Now smooth downward to 0
    smoother.setTarget(0.0f);
    REQUIRE(smoother.isSmoothing());

    for (int i = 0; i < 5000; ++i)
        smoother.next();

    REQUIRE_FALSE(smoother.isSmoothing());
    REQUIRE_THAT(static_cast<double>(smoother.getCurrentValue()),
                 Catch::Matchers::WithinAbs(0.0, 1e-5));
}
