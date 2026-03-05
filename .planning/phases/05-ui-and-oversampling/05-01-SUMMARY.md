---
phase: 05-ui-and-oversampling
plan: 01
subsystem: dsp
tags: [oversampling, juce-dsp, iir-polyphase, apvts, latency-compensation]

# Dependency graph
requires:
  - phase: 04-juce-processor-integration
    provides: "APVTS parameter layout, processBlock per-sample engine loop, state persistence"
provides:
  - "OVERSAMPLE APVTS parameter (Off/2x/4x) for UI binding"
  - "Pre-allocated juce::dsp::Oversampling array for runtime switching"
  - "Oversampled processBlock path with correct engine sample rate"
  - "Host latency reporting via setLatencySamples"
  - "juce_dsp linked to both plugin and test targets"
affects: [05-02-ui-editor, future-dsp-quality]

# Tech tracking
tech-stack:
  added: [juce_dsp, "juce::dsp::Oversampling<float>", "juce::dsp::AudioBlock<float>"]
  patterns: ["Pre-allocated oversampler array indexed by APVTS choice parameter", "Effective sample rate = base rate * (1 << osIndex)"]

key-files:
  created: []
  modified:
    - CMakeLists.txt
    - src/PluginProcessor.h
    - src/PluginProcessor.cpp
    - test/PluginTests.cpp

key-decisions:
  - "IIR polyphase oversampling via juce::dsp::Oversampling with filterHalfBandPolyphaseIIR"
  - "Output gain smoothers run at base sample rate (not oversampled) -- acceptable since crossfade alpha still produces smooth interpolation"
  - "Skip one buffer on oversampling switch (processBlock returns early during reconfiguration)"

patterns-established:
  - "Oversampler array pattern: std::array<Oversampling, 3> with indices 0=off/1=2x/2=4x"
  - "Effective sample rate computation: sampleRate * (1 << osIndex)"

requirements-completed: [INT-05, UI-04]

# Metrics
duration: 6min
completed: 2026-03-05
---

# Phase 5 Plan 1: Oversampling Summary

**Configurable IIR polyphase oversampling (Off/2x/4x) with OVERSAMPLE APVTS parameter, pre-allocated juce::dsp::Oversampling instances, and host latency reporting**

## Performance

- **Duration:** 6 min
- **Started:** 2026-03-05T14:27:22Z
- **Completed:** 2026-03-05T14:33:49Z
- **Tasks:** 2 (RED + GREEN; REFACTOR not needed)
- **Files modified:** 4

## Accomplishments
- OVERSAMPLE AudioParameterChoice with Off/2x/4x selection, default Off
- Pre-allocated array of 3 juce::dsp::Oversampling<float> instances (factor 0/1/2 = passthrough/2x/4x)
- Engine sample rate correctly scaled to effective rate (base * factor) to prevent cutoff frequency mismatch
- Oversampling latency reported to host via setLatencySamples for delay compensation
- State persistence automatic via APVTS XML serialization (no additional code needed)
- 8 new tests covering parameter existence, frequency consistency, state round-trip, latency, and crash safety

## Task Commits

Each task was committed atomically:

1. **RED: Failing oversampling tests** - `4b9d9d8` (test)
2. **GREEN: Oversampling implementation** - `74e79f7` (feat)

_REFACTOR phase evaluated -- no cleanup needed, code is clean._

## Files Created/Modified
- `CMakeLists.txt` - Added juce::juce_dsp to both plugin and test target_link_libraries
- `src/PluginProcessor.h` - Added juce_dsp include, Oversampling array, oversampleParam pointer, currentOversamplingIndex
- `src/PluginProcessor.cpp` - OVERSAMPLE parameter, oversampler init list, prepareToPlay with effective rate, oversampled processBlock path, latency reporting
- `test/PluginTests.cpp` - 8 new oversampling test cases (parameter, frequency consistency at 3 factors, state round-trip, latency, crash safety)

## Decisions Made
- IIR polyphase oversampling via juce::dsp::Oversampling with filterHalfBandPolyphaseIIR (minimum phase, low latency)
- Output gain smoothers remain at base sample rate (not oversampled) -- the alpha coefficient still produces smooth interpolation at slightly different time constant, which is acceptable
- Buffer is skipped (early return) when oversampling factor changes mid-stream, allowing prepareToPlay to reinitialize everything safely

## Deviations from Plan

None - plan executed exactly as written.

## Issues Encountered
None

## User Setup Required
None - no external service configuration required.

## Next Phase Readiness
- OVERSAMPLE parameter exists in APVTS, ready for UI binding in Plan 05-02
- juce_dsp linked, enabling AudioBlock and other DSP utilities for future use
- All 84 tests pass (76 existing + 8 new)

---
*Phase: 05-ui-and-oversampling*
*Completed: 2026-03-05*
