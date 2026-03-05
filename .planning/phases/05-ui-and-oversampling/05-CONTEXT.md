# Phase 5: UI and Oversampling - Context

**Gathered:** 2026-03-05
**Status:** Ready for planning

<domain>
## Phase Boundary

A minimal, functional plugin editor with knobs for FREQ/SPAN/QUALITY, mode toggle (crossover/formant), output selector (LOW/CENTRE/HIGH/ALL), and configurable oversampling (off/2x/4x). The editor replaces the current GenericAudioProcessorEditor with a custom ThreeSistersEditor.

</domain>

<decisions>
## Implementation Decisions

### Visual style
- Dark background (charcoal/near-black, e.g., #1a1a2e) with light text and colored accents
- Flat arc knobs: colored arc indicator around a circular knob face, thin pointer line from center
- Warm orange/amber accent color for knob arcs and active button states
- Window size: 400x350 pixels (expanded from 250 to fit frequency response display)
- Minimal title text at the top ("Three Sisters"), not too prominent

### Knob layout
- Three knobs (FREQ, SPAN, QUALITY) in a horizontal row, evenly spaced
- No numeric value readouts on knobs — users rely on ears, not numbers
- Labels below each knob

### Secondary controls
- Mode, Output, and Oversampling controls in a horizontal row below the knobs
- Clear visual hierarchy: knobs = primary row, buttons = secondary row

### Mode control
- Two labeled buttons side by side, active one highlighted with accent color
- Labels: CROSSOVER and FORMANT (or abbreviated to fit — Claude's discretion)

### Output selector
- Four labeled buttons in a row: LOW, CENTRE, HIGH, ALL
- Active button highlighted with warm orange/amber accent fill
- Inactive buttons stay dark/muted

### Frequency response display
- Computed frequency response visualization showing the actual magnitude response from SVF coefficients
- Positioned above the knobs, below the title — the visual centerpiece of the editor
- Three filter bands (LOW, CENTRE, HIGH) drawn in three distinct colors so individual curves are identifiable when overlapping
- Log-frequency horizontal axis (20Hz-20kHz), dB vertical axis
- Updates on parameter change (FREQ, SPAN, QUALITY, MODE), not continuous timer — avoids idle CPU burn
- Shows true resonance peaks and filter shape from actual filter coefficients

### Oversampling selector
- Three labeled buttons in a row: OFF, 2x, 4x
- Consistent button style with Mode and Output controls
- Accent color highlight on active selection

### Oversampling behavior
- Brief audio discontinuity when switching is acceptable (standard approach)
- Oversampling selection saved/restored with plugin state (part of presets)
- Latency reporting to host: Claude's discretion based on IIR polyphase standard practice

### Claude's Discretion
- Exact label abbreviations for Mode buttons to fit compact layout
- Exact dark background color value and text color
- Knob dimensions and spacing within 400x350 constraint
- Exact colors for the three filter band curves (should complement the warm amber accent on dark background)
- Font choice and sizes
- Whether to report oversampling latency to host
- IIR polyphase filter implementation details (order, transition band)

</decisions>

<specifics>
## Specific Ideas

- Button style is consistent across all three selectors (Mode, Output, Oversampling) — same height, same visual treatment, same accent color behavior
- The overall look should be clean and modern, not skeuomorphic (explicitly out of scope per requirements)
- Knobs use the Vital/Surge XT flat-arc style: arc track shows value position, pointer line from center

</specifics>

<code_context>
## Existing Code Insights

### Reusable Assets
- `ThreeSistersEditor` class: Empty shell exists in PluginEditor.h/cpp with paint() and resized() stubs
- `ThreeSistersProcessor::apvts`: Public APVTS with all 5 parameters already defined and working
- `PluginProcessor::createEditor()`: Currently returns GenericAudioProcessorEditor — needs to return ThreeSistersEditor instead

### Established Patterns
- APVTS parameters use ParameterID with version 1: FREQ, SPAN, QUALITY (float 0-1), MODE (choice: Crossover/Formant), OUTPUT (choice: LOW/CENTRE/HIGH/ALL)
- State persistence already handles XML serialization with pluginVersion attribute
- Oversampling will need a new APVTS parameter (OVERSAMPLE choice: OFF/2x/4x) added to createParameterLayout()

### Integration Points
- `createEditor()` in PluginProcessor.cpp — switch from GenericAudioProcessorEditor to custom editor
- APVTS attachment: SliderAttachment for knobs, ButtonAttachment or ComboBoxAttachment for discrete controls
- New OVERSAMPLE parameter needs to be added to APVTS, read in processBlock, and included in state save/restore
- Oversampling DSP: process at 2x/4x internal rate, upsample input, downsample output around existing engine processing

</code_context>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 05-ui-and-oversampling*
*Context gathered: 2026-03-05*
