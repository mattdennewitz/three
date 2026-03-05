# Requirements: Three Sisters Plugin

**Defined:** 2026-03-03
**Core Value:** Faithful recreation of the Three Sisters filter topology and sound character

## v1 Requirements

Requirements for initial release. Each maps to roadmap phases.

### Build System

- [x] **BUILD-01**: Makefile wraps CMake so `make` builds the plugin with no manual steps
- [x] **BUILD-02**: JUCE 8 included as git submodule, fetched automatically on first build
- [x] **BUILD-03**: Build produces VST3 plugin that loads in Ableton Live
- [x] **BUILD-04**: Build produces AU plugin that passes auval validation
- [x] **BUILD-05**: Makefile handles toolchain setup (checks for Xcode CLT, CMake, creates build dir)

### Core DSP

- [x] **DSP-01**: Custom TPT (Cytomic) state-variable filter with simultaneous LP/BP/HP outputs
- [x] **DSP-02**: Two SVFs cascaded per filter band (LOW, CENTRE, HIGH) for 4-pole response
- [x] **DSP-03**: Crossover mode — LOW as 24dB/oct lowpass, HIGH as 24dB/oct highpass, CENTRE as bandpass
- [x] **DSP-04**: Formant mode — all three filters operate as 12dB/oct bandpass
- [x] **DSP-05**: Click-free crossfade when switching between crossover and formant modes
- [x] **DSP-06**: FREQ knob shifts all three cutoff frequencies in parallel with exponential (V/Oct-style) mapping
- [x] **DSP-07**: SPAN knob pushes LOW and HIGH cutoffs in opposite directions around FREQ center
- [x] **DSP-08**: QUALITY knob clockwise half — resonance from zero up to self-oscillation
- [x] **DSP-09**: QUALITY knob counterclockwise half — complementary/notch filter behavior
- [x] **DSP-10**: Self-oscillation produces clean sine waves at cutoff frequencies (tanh saturation in feedback path)
- [x] **DSP-11**: Per-sample exponential parameter smoothing on all knob parameters (~5-10ms time constant)
- [x] **DSP-12**: Denormal protection via ScopedNoDenormals in processBlock
- [x] **DSP-13**: Soft saturation (tanh) at SVF integrator outputs for analog-style gain staging
- [x] **DSP-14**: Stable output at all parameter extremes — no NaN, inf, silence, or explosion
- [x] **DSP-15**: Consistent sound across sample rates (44.1k, 48k, 88.2k, 96k, 192k)

### Audio Integration

- [x] **INT-01**: Stereo in/stereo out plugin (standard insert)
- [x] **INT-02**: Reports zero samples latency to host
- [x] **INT-03**: Output selector switches between LOW, CENTRE, HIGH, or ALL (combined) output
- [x] **INT-04**: Preset save/restore via JUCE getStateInformation/setStateInformation
- [x] **INT-05**: Configurable oversampling (off/2x/4x) using minimum-phase IIR polyphase

### User Interface

- [x] **UI-01**: Minimal, functional UI with knobs for FREQ, SPAN, QUALITY
- [x] **UI-02**: Mode toggle control (crossover/formant)
- [x] **UI-03**: Output selector control (LOW/CENTRE/HIGH/ALL)
- [x] **UI-04**: Oversampling selector control (off/2x/4x)

## v2 Requirements

Deferred to future release. Tracked but not in current roadmap.

### DSP Enhancements

- **DSP-V2-01**: Filter pinging — transients excite resonant filters for percussive tones
- **DSP-V2-02**: Vactrol simulation — nonlinear response curves on parameter changes
- **DSP-V2-03**: Analog-matched OTA nonlinearity for hardware-accurate saturation character

### UX Enhancements

- **UX-V2-01**: DAW automation parameter exposure for all knobs
- **UX-V2-02**: Frequency display (Hz readout) showing actual cutoff frequencies
- **UX-V2-03**: Tuning reference showing note name during self-oscillation
- **UX-V2-04**: Resizable UI
- **UX-V2-05**: A/B comparison state toggle

## Out of Scope

| Feature | Reason |
|---------|--------|
| Built-in LFO/envelope modulation | DAW provides automation; modulation UI is massive scope |
| Multi-output routing | Ableton doesn't support multi-out effects well; output selector covers the use case |
| Hardware-skeuomorphic UI | Slow to build, no sonic value, dated quickly |
| FM/cross-modulation patching | Internal routing complexity with limited plugin benefit |
| MPE/polyphonic support | Three Sisters is monophonic; filter effect, not a synth |
| MIDI note input for filter freq | FREQ knob + DAW MIDI mapping covers this |
| Windows/Linux support | macOS only for now; JUCE makes cross-platform easy later |
| Linear-phase oversampling | Unacceptable latency for real-time filter effect |

## Traceability

| Requirement | Phase | Status |
|-------------|-------|--------|
| BUILD-01 | Phase 1 | Complete |
| BUILD-02 | Phase 1 | Complete |
| BUILD-03 | Phase 1 | Complete |
| BUILD-04 | Phase 1 | Complete |
| BUILD-05 | Phase 1 | Complete |
| DSP-01 | Phase 2 | Complete |
| DSP-02 | Phase 2 | Complete |
| DSP-03 | Phase 3 | Complete |
| DSP-04 | Phase 3 | Complete |
| DSP-05 | Phase 3 | Complete |
| DSP-06 | Phase 3 | Complete |
| DSP-07 | Phase 3 | Complete |
| DSP-08 | Phase 3 | Complete |
| DSP-09 | Phase 3 | Complete |
| DSP-10 | Phase 2 | Complete |
| DSP-11 | Phase 2 | Complete |
| DSP-12 | Phase 2 | Complete |
| DSP-13 | Phase 2 | Complete |
| DSP-14 | Phase 3 | Complete |
| DSP-15 | Phase 4 | Complete |
| INT-01 | Phase 1 | Complete |
| INT-02 | Phase 1 | Complete |
| INT-03 | Phase 4 | Complete |
| INT-04 | Phase 4 | Complete |
| INT-05 | Phase 5 | Complete |
| UI-01 | Phase 5 | Complete |
| UI-02 | Phase 5 | Complete |
| UI-03 | Phase 5 | Complete |
| UI-04 | Phase 5 | Complete |

**Coverage:**
- v1 requirements: 29 total
- Mapped to phases: 29
- Unmapped: 0

---
*Requirements defined: 2026-03-03*
*Last updated: 2026-03-03 after roadmap creation*
