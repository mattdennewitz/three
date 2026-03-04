---
phase: 03-three-sisters-engine
plan: 02
subsystem: dsp
tags: [three-sisters, engine, formant, crossfade, notch, svf-identity, mode-switching, stability]

# Dependency graph
requires:
  - phase: 03-three-sisters-engine
    plan: 01
    provides: ThreeSistersEngine with crossover serial chain, FREQ/SPAN/QUALITY mapping, 6 raw SVFs
provides:
  - Formant mode with three parallel independent 12dB/oct bandpass filters
  - Click-free mode crossfade via ParameterSmoother (15ms, dual-path during transition)
  - QUALITY CCW notch behavior via SVF identity (notch = LP + HP)
  - setMode() API for crossover/formant switching
  - Brute-force verified stability across 90 parameter combinations
  - Complete ThreeSistersEngine with both modes, all macro parameters, and full stability
affects: [04-juce-processor-integration]

# Tech tracking
tech-stack:
  added: []
  patterns: [SVF identity for notch (LP + HP), dual-path mode crossfade with blend optimization, sqrt notch depth curve for exponential CCW behavior]

key-files:
  created: []
  modified:
    - src/dsp/ThreeSistersEngine.h
    - test/dsp/ThreeSistersEngineTests.cpp

key-decisions:
  - "SVF identity for notch (notch = LP + HP) -- zero additional DSP primitives, mathematically exact for Cytomic SVF"
  - "Butterworth Q=0.707 during CCW range to avoid phaser artifacts -- notch depth controls effect, not Q"
  - "Sqrt (pow 0.5) notch depth curve: subtle near center, dramatic at extreme, achieves >20dB at max CCW"
  - "Shared 6 SVFs between modes with stage[1] kept warm -- no click artifacts during crossfade"
  - "Mode crossfade processes both paths only during transition; single-path when settled (optimization)"

patterns-established:
  - "processCrossover/processFormant private methods for clean mode dispatch in process()"
  - "applyNotch static helper using SVF identity for per-band notch behavior"
  - "90-combination brute-force stability sweep as regression guard"

requirements-completed: [DSP-04, DSP-05, DSP-09, DSP-14]

# Metrics
duration: 4min
completed: 2026-03-04
---

# Phase 3 Plan 02: Formant Mode, Mode Crossfade, and QUALITY CCW Notch Summary

**Formant mode (three parallel 12dB/oct BP filters), click-free mode crossfade (15ms ParameterSmoother blend), QUALITY CCW notch via SVF identity (LP+HP), and 90-combination brute-force stability verification**

## Performance

- **Duration:** 4 min
- **Started:** 2026-03-04T18:07:47Z
- **Completed:** 2026-03-04T18:12:08Z
- **Tasks:** 2 (both TDD)
- **Files modified:** 2

## Accomplishments
- Formant mode: three parallel independent 12dB/oct bandpass filters verified by DFT, with SPAN convergence and parallel independence tests
- QUALITY CCW notch: -20dB+ depth at max CCW, exponential (sqrt) curve verified, clean neutral response at QUALITY=0.5
- Click-free mode crossfade: max sample-to-sample delta < 0.1 during transition, settles to match pure formant within 0.05
- 90-combination parameter extreme sweep: all produce stable output (no NaN, no inf, max < 50.0)
- Denormal safety: clean decay to zero after 1s silence with FTZ/DAZ active
- All 57 tests pass: 11 new engine tests + 46 existing

## Task Commits

Each task was committed atomically (TDD: test then feat):

1. **Task 1: Formant mode and QUALITY CCW notch behavior**
   - `d9b451f` (test) - 6 failing tests for formant BP, SPAN convergence, parallel bands, notch depth/curve/neutral
   - `974328d` (feat) - processFormant, processCrossover, applyNotch, setMode/modeSmoother, QUALITY CCW mapping

2. **Task 2: Mode crossfade and parameter extreme stability**
   - `467f100` (test) - 5 tests for crossfade click-free/settle, 90-combo stability, freq sweep, denormal safety
   - No GREEN commit needed -- Task 1 implementation already passed all Task 2 tests

## Files Created/Modified
- `src/dsp/ThreeSistersEngine.h` - Added formant mode (processFormant), mode crossfade (modeSmoother), QUALITY CCW notch (applyNotch), extracted processCrossover
- `test/dsp/ThreeSistersEngineTests.cpp` - 11 new test cases: 3 formant, 3 notch, 2 crossfade, 2 stability, 1 denormal

## Decisions Made
- **SVF identity for notch:** Using `notch = LP + HP` from the existing SVF outputs requires zero new DSP primitives. This is mathematically equivalent to `m0=1, m1=-k, m2=0` in the Cytomic SVF, verified across multiple sources.
- **Butterworth Q during CCW:** Keeping Q at 0.707 during the CCW range avoids phaser-like artifacts from narrow high-Q notches. The notch depth alone controls the effect intensity, keeping CCW and CW halves perceptually distinct.
- **Sqrt notch depth curve:** `pow(ccwAmount, 0.5)` provides the exponential behavior specified in requirements -- subtle near center (0.5), dramatic deepening toward max CCW (0.0). Achieves >20dB notch at max CCW.
- **Shared 6 SVFs with warm stage[1]:** During formant mode, stage[1] SVFs process stage[0] output to maintain continuous state. This prevents clicks when switching back to crossover mode without needing 12 SVFs. Validated by crossfade click test.

## Deviations from Plan

None -- plan executed exactly as written.

## Issues Encountered
None -- all tests passed on first implementation attempt. The Task 1 implementation was comprehensive enough that Task 2's crossfade and stability tests passed immediately without additional code changes.

## User Setup Required
None -- no external service configuration required.

## Next Phase Readiness
- ThreeSistersEngine is complete with both modes, all three macro parameters, and full stability verification
- Phase 3 requirements fully satisfied: DSP-03 (crossover, from 03-01), DSP-04 (formant), DSP-05 (crossfade), DSP-06 (FREQ V/Oct, from 03-01), DSP-07 (SPAN, from 03-01), DSP-08 (QUALITY CW, from 03-01), DSP-09 (QUALITY CCW notch), DSP-14 (stability)
- Phase 4 (JUCE Processor Integration) can now wrap ThreeSistersEngine with JUCE parameters
- The engine's public API (setFreq, setSpan, setQuality, setMode, process, prepare, reset) is the integration surface for Phase 4

## Self-Check: PASSED

All files exist. All commits verified.

---
*Phase: 03-three-sisters-engine*
*Completed: 2026-03-04*
