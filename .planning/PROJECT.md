# Three Sisters Plugin

## What This Is

A JUCE audio plugin that recreates the Whimsical Raps / Mannequins Three Sisters Eurorack module as a VST3/AU plugin for use in Ableton Live on macOS. Three Sisters is a triple filter module with crossover and formant modes, self-oscillation, and filter pinging — this plugin brings that sound into the DAW.

## Core Value

Faithful recreation of the Three Sisters filter topology and sound character, so the plugin can be used alongside or in place of the hardware module in production.

## Requirements

### Validated

(None yet — ship to validate)

### Active

- [ ] Triple state-variable filter architecture (LOW, CENTRE, HIGH) with two cascaded SVFs per band
- [ ] Crossover mode — LOW as 24dB/oct lowpass, HIGH as 24dB/oct highpass, CENTRE as bandpass between
- [ ] Formant mode — all three filters as 12dB/oct bandpass
- [ ] FREQ knob — shifts all cutoff frequencies in parallel, volt-per-octave style tracking
- [ ] SPAN knob — pushes LOW and HIGH cutoffs in opposite directions around FREQ center
- [ ] QUALITY knob — resonance up to self-oscillation (clockwise), complementary/notch behavior (counterclockwise)
- [ ] Self-oscillation — filters produce sine waves at cutoff frequencies when QUALITY is high enough
- [ ] Filter pinging — transient inputs excite resonant filters for percussive tones
- [ ] Mode toggle — switch between crossover and formant modes
- [ ] Output selector — switch between LOW, CENTRE, HIGH individual outputs or ALL (combined mix)
- [ ] Stereo insert — standard stereo in/out for Ableton
- [ ] Minimal UI — clean, functional controls without hardware skeuomorphism
- [ ] VST3 and AU plugin formats
- [ ] Makefile-based build system that handles full toolchain setup
- [ ] macOS compatible (Ableton Live target)

### Out of Scope

- Multi-output routing — stereo insert only, no separate bus outputs
- Built-in modulation sources (LFOs, envelopes) — just knobs, use DAW automation
- DAW automation parameter exposure — v1 is static knobs only
- Windows/Linux support — macOS only for now
- Hardware-replica UI — no skeuomorphic panel design
- FM self-patching (CENTRE→SPAN) — a modular patching trick, not needed in plugin context

## Context

- User owns the Three Sisters hardware and wants DAW integration for production in Ableton Live
- Can A/B test the plugin against real hardware for accuracy
- macOS development environment (Darwin 25.2.0)
- JUCE is the framework — open-source C++ framework for audio plugin development
- Three Sisters uses cascaded state-variable filters (SVFs), each second-order/two-pole
- The QUALITY knob has dual behavior: clockwise = resonance/self-osc, counterclockwise = complementary/notch
- SPAN creates spectral gating in crossover mode when narrowing CENTRE's passband

## Constraints

- **Framework**: JUCE — required for cross-format plugin builds (VST3 + AU)
- **Platform**: macOS only — user's development and target platform
- **Build system**: Makefile-based — user wants simple `make` to build, no manual IDE steps
- **Host**: Must work in Ableton Live
- **Language**: C++ — JUCE's native language

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| JUCE framework | Industry standard for audio plugins, handles VST3/AU format differences | — Pending |
| Makefile build (not Projucer/CMake GUI) | User wants `make` simplicity, no IDE dependency | — Pending |
| Stereo insert routing | Simplest Ableton integration, avoids multi-bus complexity | — Pending |
| Minimal UI over hardware replica | Faster to build, focuses effort on DSP accuracy | — Pending |
| Static knobs only (no internal modulation) | Keeps scope tight, DAW automation available if needed later | — Pending |

---
*Last updated: 2026-03-03 after initialization*
