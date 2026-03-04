---
phase: 02-core-dsp-svf-and-filter-pair
plan: 01
subsystem: dsp
tags: [svf, tpt, cytomic, tanh, saturation, parameter-smoother, exponential, filter]

# Dependency graph
requires:
  - phase: 01-build-system
    provides: CMake build system with Catch2 test framework
provides:
  - TPT state-variable filter (SVF) with tanh integrator saturation
  - Exponential one-pole parameter smoother (ParameterSmoother)
  - Brute-force DFT test utilities for frequency response verification
affects: [02-02-FilterPair, 03-three-sisters-engine, 04-juce-processor-integration]

# Tech tracking
tech-stack:
  added: [std::tanh, Cytomic SvfLinearTrapOptimised2 equations]
  patterns: [header-only DSP in src/dsp/, JUCE-free DSP classes, TDD with impulse-response DFT verification]

key-files:
  created:
    - src/dsp/SVF.h
    - src/dsp/ParameterSmoother.h
    - test/dsp/SVFTests.cpp
    - test/dsp/ParameterSmootherTests.cpp
  modified:
    - CMakeLists.txt

key-decisions:
  - "tanh compensation factor (0.008) added to k = 1/Q to enable self-oscillation by modeling OTA integrator gain overshoot"
  - "ParameterSmoother auto-snaps to target at 1e-5 threshold to prevent float-precision stall in isSmoothing()"

patterns-established:
  - "Header-only DSP: all DSP in src/dsp/*.h with no .cpp counterparts, JUCE-free"
  - "DSP test structure: test/dsp/ mirrors src/dsp/, uses Catch2 tags [svf], [smoother] etc."
  - "DSP_TEST_SOURCES CMake variable for organizing DSP test files separately from plugin tests"
  - "Impulse response DFT for frequency response slope verification in tests"

requirements-completed: [DSP-01, DSP-10, DSP-11, DSP-13]

# Metrics
duration: 11min
completed: 2026-03-04
---

# Phase 2 Plan 01: SVF and ParameterSmoother Summary

**Cytomic TPT state-variable filter with tanh saturation at integrator states for self-oscillation, plus exponential one-pole parameter smoother with auto-snap convergence**

## Performance

- **Duration:** 11 min
- **Started:** 2026-03-04T16:17:52Z
- **Completed:** 2026-03-04T16:29:17Z
- **Tasks:** 2
- **Files modified:** 5

## Accomplishments
- TPT SVF produces simultaneous LP/BP/HP outputs with verified 12dB/oct slopes via impulse response DFT
- Self-oscillation works at high Q (200+) with stable amplitude bounded by tanh saturation, correct frequency within 5%
- ParameterSmoother converges within specified time constant at multiple sample rates (44.1kHz, 48kHz)
- All 25 tests pass: 6 plugin tests (Phase 1) + 10 SVF tests + 9 smoother tests

## Task Commits

Each task was committed atomically (TDD: test then feat):

1. **Task 1: SVF with tanh saturation**
   - `85a0c7f` (test) - Failing SVF tests for frequency response, self-oscillation, saturation
   - `ba28383` (feat) - TPT SVF implementation with tanh saturation passing all tests
2. **Task 2: ParameterSmoother**
   - `1f35a00` (test) - Failing ParameterSmoother tests for convergence and behavior
   - `03370b6` (feat) - Exponential one-pole smoother implementation passing all tests

## Files Created/Modified
- `src/dsp/SVF.h` - TPT state-variable filter with Cytomic equations and tanh integrator saturation
- `src/dsp/ParameterSmoother.h` - Exponential one-pole smoother with auto-snap convergence
- `test/dsp/SVFTests.cpp` - 10 test cases: frequency response slopes, self-oscillation, saturation, reset, stability, denormals
- `test/dsp/ParameterSmootherTests.cpp` - 9 test cases: convergence timing, sample-rate independence, isSmoothing, retarget, snap
- `CMakeLists.txt` - DSP_TEST_SOURCES variable, src/ include directory for test target

## Decisions Made
- **tanh compensation (k offset = 0.008):** The tanh saturation at integrator state updates introduces energy loss that prevents self-oscillation even at k=0. A small negative offset to k compensates for this loss, modeling the gain overshoot of OTA integrators in analog hardware. This creates a stable limit cycle at high Q bounded by tanh. Calibrated so Q=200 produces robust self-oscillation at ~0.02 amplitude.
- **Auto-snap convergence threshold (1e-5):** The exponential smoother's asymptotic nature combined with float precision means it can stall just above the isSmoothing threshold. The snap in next() ensures deterministic convergence and prevents isSmoothing() from returning true indefinitely.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Self-oscillation not sustained with standard Cytomic equations + tanh**
- **Found during:** Task 1 (SVF GREEN phase)
- **Issue:** Standard Cytomic SVF with tanh at ic1eq/ic2eq causes energy loss that prevents self-oscillation at any Q, because tanh(x) < x for all x > 0. The digital model lacks the analog OTA gain overshoot.
- **Fix:** Added tanhCompensation constant (0.008) subtracted from k = 1/Q, making k slightly negative at high Q to compensate for tanh energy loss. Creates a stable limit cycle.
- **Files modified:** src/dsp/SVF.h
- **Verification:** Self-oscillation test passes at Q=200 with stable amplitude > 0.01 and < 10.0
- **Committed in:** ba28383

**2. [Rule 1 - Bug] ParameterSmoother isSmoothing() stuck true due to float precision**
- **Found during:** Task 2 (ParameterSmoother GREEN phase)
- **Issue:** Exponential smoother asymptotically approaches target but float32 precision prevents convergence below ~1e-6 for target=1.0, leaving isSmoothing() permanently true.
- **Fix:** Added auto-snap in next(): when |target - current| <= 1e-5, snap currentValue = targetValue. Convergence threshold raised from 1e-6 to 1e-5 for both snap and isSmoothing.
- **Files modified:** src/dsp/ParameterSmoother.h
- **Verification:** isSmoothing correctly returns false after convergence
- **Committed in:** 03370b6

---

**Total deviations:** 2 auto-fixed (2 bugs)
**Impact on plan:** Both auto-fixes necessary for correctness. No scope creep.

## Issues Encountered
None beyond the auto-fixed deviations above.

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- SVF and ParameterSmoother are ready for Plan 02 (FilterPair cascade)
- FilterPair will compose two SVF instances for 24dB/oct response
- The tanh compensation approach is documented for FilterPair Q scaling decisions

## Self-Check: PASSED

All files exist. All commits verified.

---
*Phase: 02-core-dsp-svf-and-filter-pair*
*Completed: 2026-03-04*
