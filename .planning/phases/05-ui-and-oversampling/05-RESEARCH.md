# Phase 5: UI and Oversampling - Research

**Researched:** 2026-03-05
**Domain:** JUCE custom plugin editor, GUI components, frequency response visualization, IIR polyphase oversampling
**Confidence:** HIGH

## Summary

Phase 5 builds a custom plugin editor (replacing `GenericAudioProcessorEditor`) with flat-arc rotary knobs, radio-style button selectors, a computed frequency response display, and runtime-switchable IIR polyphase oversampling. The implementation uses JUCE 8's built-in GUI components (`juce::Slider`, `juce::TextButton`, `juce::Path`) with a custom `LookAndFeel` subclass for the flat-arc knob style. Oversampling uses `juce::dsp::Oversampling<float>` with `filterHalfBandPolyphaseIIR`, requiring the addition of `juce_dsp` to the CMake link libraries.

The frequency response display computes analytical magnitude responses from the SVF's `g` and `k` coefficients (bypassing the nonlinear tanh), evaluating the z-domain transfer function at logarithmically spaced frequencies. This runs on the message thread triggered by APVTS parameter change callbacks -- no timer, no audio-thread work.

**Primary recommendation:** Use JUCE's built-in `Slider` (RotaryHorizontalVerticalDrag style) + custom `LookAndFeel::drawRotarySlider()` for knobs, `TextButton` radio groups for selectors synced manually to APVTS choice parameters, `juce::dsp::Oversampling` for oversampling, and direct z-domain SVF transfer function evaluation for the frequency response display.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- Dark background (charcoal/near-black, e.g., #1a1a2e) with light text and colored accents
- Flat arc knobs: colored arc indicator around a circular knob face, thin pointer line from center
- Warm orange/amber accent color for knob arcs and active button states
- Window size: 400x350 pixels (expanded from 250 to fit frequency response display)
- Minimal title text at the top ("Three Sisters"), not too prominent
- Three knobs (FREQ, SPAN, QUALITY) in a horizontal row, evenly spaced
- No numeric value readouts on knobs -- users rely on ears, not numbers
- Labels below each knob
- Mode, Output, and Oversampling controls in a horizontal row below the knobs
- Clear visual hierarchy: knobs = primary row, buttons = secondary row
- Mode control: Two labeled buttons side by side, active one highlighted with accent color (CROSSOVER and FORMANT labels)
- Output selector: Four labeled buttons in a row: LOW, CENTRE, HIGH, ALL -- active button highlighted with warm orange/amber accent fill, inactive buttons stay dark/muted
- Frequency response display: Computed from SVF coefficients, positioned above knobs/below title, three filter bands in three distinct colors, log-frequency horizontal axis (20Hz-20kHz), dB vertical axis, updates on parameter change only
- Oversampling selector: Three labeled buttons in a row: OFF, 2x, 4x -- consistent button style with Mode and Output controls
- Brief audio discontinuity when switching oversampling is acceptable
- Oversampling selection saved/restored with plugin state (part of presets)
- Button style consistent across all three selectors (Mode, Output, Oversampling)
- Clean and modern look, not skeuomorphic
- Knobs use Vital/Surge XT flat-arc style

### Claude's Discretion
- Exact label abbreviations for Mode buttons to fit compact layout
- Exact dark background color value and text color
- Knob dimensions and spacing within 400x350 constraint
- Exact colors for the three filter band curves (should complement the warm amber accent on dark background)
- Font choice and sizes
- Whether to report oversampling latency to host
- IIR polyphase filter implementation details (order, transition band)

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| UI-01 | Minimal, functional UI with knobs for FREQ, SPAN, QUALITY | Custom LookAndFeel with drawRotarySlider for flat-arc style; SliderAttachment for APVTS binding; RotaryHorizontalVerticalDrag slider style |
| UI-02 | Mode toggle control (crossover/formant) | TextButton radio group (radioGroupId) synced to APVTS MODE choice parameter via Listener callback |
| UI-03 | Output selector control (LOW/CENTRE/HIGH/ALL) | TextButton radio group synced to APVTS OUTPUT choice parameter via Listener callback |
| UI-04 | Oversampling selector control (off/2x/4x) | TextButton radio group synced to new APVTS OVERSAMPLE choice parameter; triggers prepareToPlay on change |
| INT-05 | Configurable oversampling (off/2x/4x) using minimum-phase IIR polyphase | juce::dsp::Oversampling with filterHalfBandPolyphaseIIR; pre-allocated array of 3 oversamplers (dummy, 2x, 4x); engine sample rate set to N*fs |
</phase_requirements>

## Standard Stack

### Core
| Library | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| juce::gui_basics | 8.0.12 | Slider, TextButton, LookAndFeel, Component, Path, Graphics | Already linked; all UI widgets needed |
| juce::dsp | 8.0.12 | Oversampling<float>, AudioBlock | JUCE's built-in oversampling with IIR polyphase support; must add to CMake |
| juce::audio_processors | 8.0.12 | APVTS, SliderAttachment, Listener | Already linked; parameter binding |

### Supporting
| Library | Version | Purpose | When to Use |
|---------|---------|---------|-------------|
| juce::audio_formats | 8.0.12 | Transitive dependency of juce_dsp | Must link when adding juce_dsp |

### CMake Changes Required
```cmake
# Add juce_dsp to both plugin and test targets
target_link_libraries(ThreeSisters PRIVATE
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_dsp              # NEW: for Oversampling
    ...
)
```

`juce_dsp` depends on `juce_audio_formats` (declared in `juce_dsp.h` module declaration), but CMake handles transitive dependencies automatically when using `juce::juce_dsp`.

## Architecture Patterns

### Recommended Project Structure
```
src/
├── PluginProcessor.h/cpp      # Add OVERSAMPLE param, oversampling array, modified processBlock
├── PluginEditor.h/cpp          # Custom editor with all UI components
├── ui/
│   ├── ThreeSistersLookAndFeel.h  # Custom LookAndFeel for flat-arc knobs and button styling
│   └── FrequencyResponseDisplay.h # Component that computes and draws frequency response
└── dsp/
    ├── SVF.h                   # Add static method for frequency response computation
    ├── ThreeSistersEngine.h    # Existing (unchanged)
    ├── ParameterSmoother.h     # Existing (unchanged)
    └── FilterPair.h            # Existing (unchanged)
```

### Pattern 1: Custom LookAndFeel for Flat-Arc Knobs
**What:** Subclass `juce::LookAndFeel_V4` and override `drawRotarySlider()` to render the Vital/Surge-style flat arc knob.
**When to use:** For all three knobs (FREQ, SPAN, QUALITY).
**Example:**
```cpp
// Source: JUCE LookAndFeel_V4 API (juce_LookAndFeel_V4.h line 215)
class ThreeSistersLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(4.0f);
        auto radius = std::min(bounds.getWidth(), bounds.getHeight()) / 2.0f;
        auto centreX = bounds.getCentreX();
        auto centreY = bounds.getCentreY();
        auto angle = rotaryStartAngle + sliderPosProportional
                     * (rotaryEndAngle - rotaryStartAngle);

        // 1. Dark circular knob face
        g.setColour(juce::Colour(0xff2a2a3e));
        g.fillEllipse(centreX - radius, centreY - radius,
                      radius * 2.0f, radius * 2.0f);

        // 2. Background arc track (dim)
        juce::Path bgArc;
        bgArc.addCentredArc(centreX, centreY, radius, radius,
                            0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(juce::Colours::grey.withAlpha(0.3f));
        g.strokePath(bgArc, juce::PathStrokeType(3.0f));

        // 3. Value arc (amber accent)
        juce::Path valueArc;
        valueArc.addCentredArc(centreX, centreY, radius, radius,
                               0.0f, rotaryStartAngle, angle, true);
        g.setColour(juce::Colour(0xffe8a030));  // warm amber
        g.strokePath(valueArc, juce::PathStrokeType(3.0f));

        // 4. Pointer line from center
        auto pointerLength = radius * 0.7f;
        auto pointerThickness = 2.0f;
        juce::Path pointer;
        pointer.addRectangle(-pointerThickness * 0.5f, -radius + 4.0f,
                             pointerThickness, pointerLength);
        g.setColour(juce::Colours::white);
        g.fillPath(pointer, juce::AffineTransform::rotation(angle)
                                .translated(centreX, centreY));
    }
};
```

### Pattern 2: Radio-Style Button Group for Choice Parameters
**What:** Use `juce::TextButton` with `setRadioGroupId()` and `setClickingTogglesState(true)` to create mutually exclusive button groups. Sync with APVTS choice parameters via `AudioProcessorValueTreeState::Listener`.
**When to use:** MODE (2 buttons), OUTPUT (4 buttons), OVERSAMPLE (3 buttons).
**Why not ComboBoxAttachment:** User wants visible button rows, not dropdown menus.
**Why not ButtonAttachment:** `ButtonAttachment` only works with boolean parameters, not choice parameters.
**Example:**
```cpp
// In editor constructor:
for (int i = 0; i < 4; ++i) {
    outputButtons[i].setRadioGroupId(1001);
    outputButtons[i].setClickingTogglesState(true);
    outputButtons[i].onClick = [this, i] {
        // Normalise choice index to 0..1 for setValueNotifyingHost
        processorRef.apvts.getParameter("OUTPUT")
            ->setValueNotifyingHost(static_cast<float>(i) / 3.0f);
    };
    addAndMakeVisible(outputButtons[i]);
}

// Implement APVTS::Listener to update button states when param changes
// (e.g., from host automation or preset load):
void parameterChanged(const juce::String& parameterID, float newValue) override {
    if (parameterID == "OUTPUT") {
        int index = static_cast<int>(newValue);
        juce::MessageManager::callAsync([this, index] {
            for (int i = 0; i < 4; ++i)
                outputButtons[i].setToggleState(i == index,
                    juce::dontSendNotification);
        });
    }
}
```

### Pattern 3: APVTS SliderAttachment for Continuous Parameters
**What:** Use `AudioProcessorValueTreeState::SliderAttachment` to bind `juce::Slider` to APVTS float parameters.
**When to use:** FREQ, SPAN, QUALITY knobs.
**Example:**
```cpp
// Member variables:
juce::Slider freqSlider;
std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> freqAttachment;

// In constructor:
freqSlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
freqSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
addAndMakeVisible(freqSlider);
freqAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
    processorRef.apvts, "FREQ", freqSlider);
```

### Pattern 4: Computed Frequency Response Display
**What:** A custom `juce::Component` that computes and draws the SVF magnitude response from current parameter values. Uses APVTS::Listener to trigger repaints on parameter change.
**When to use:** Frequency response visualization area above knobs.
**Key approach:**
1. Listen to FREQ, SPAN, QUALITY, MODE parameter changes
2. On change, recompute magnitude response for each of the 3 bands at ~200 log-spaced frequencies
3. Call `repaint()` to redraw the path
4. Draw using `juce::Path` with `startNewSubPath()` and `lineTo()`

**SVF frequency response math (analytical, ignoring tanh nonlinearity):**
```cpp
// For each SVF with coefficients g and k:
// Evaluate H(z) at z = e^(jw) where w = 2*pi*f/fs
//
// The Cytomic TPT SVF transfer functions are:
//   LP(z) = g^2 / D(z)
//   BP(z) = g*(z-1)/(z+1) / D(z)  -- after substitution
//   HP(z) = ((z-1)/(z+1))^2 / D(z)
//
// Where D(z) = ((z-1)/(z+1))^2 + k*g*(z-1)/(z+1) + g^2
//
// Equivalently, multiply through by (z+1)^2:
//   D'(z) = (z-1)^2 + k*g*(z-1)*(z+1) + g^2*(z+1)^2
//
// At z = e^(jw):
//   z - 1 = e^(jw) - 1 = 2j*sin(w/2)*e^(jw/2)
//   z + 1 = e^(jw) + 1 = 2*cos(w/2)*e^(jw/2)
//
// So (z-1)/(z+1) = j*tan(w/2)
//
// Substituting s = j*tan(w/2):
//   LP = g^2 / (s^2 + k*g*s + g^2) = g^2 / (-tan^2(w/2) + j*k*g*tan(w/2) + g^2)
//   BP = g*s / (s^2 + k*g*s + g^2)
//   HP = s^2 / (s^2 + k*g*s + g^2)
//
// magnitude = |numerator| / |denominator|

static float svfMagnitudeLP(float g, float k, float w) {
    float t = std::tan(w * 0.5f);
    float realDen = g * g - t * t;
    float imagDen = k * g * t;
    float denMag = std::sqrt(realDen * realDen + imagDen * imagDen);
    return (g * g) / std::max(denMag, 1e-10f);
}

static float svfMagnitudeBP(float g, float k, float w) {
    float t = std::tan(w * 0.5f);
    float realDen = g * g - t * t;
    float imagDen = k * g * t;
    float denMag = std::sqrt(realDen * realDen + imagDen * imagDen);
    float numMag = g * std::abs(t);
    return numMag / std::max(denMag, 1e-10f);
}

static float svfMagnitudeHP(float g, float k, float w) {
    float t = std::tan(w * 0.5f);
    float realDen = g * g - t * t;
    float imagDen = k * g * t;
    float denMag = std::sqrt(realDen * realDen + imagDen * imagDen);
    return (t * t) / std::max(denMag, 1e-10f);
}
```

For cascaded (4-pole) SVFs, the magnitude is simply the product of the individual SVF magnitudes (since both stages share the same g and k). For the crossover serial chain topology, the full response requires composing the stages as the engine does (including the residual routing), which is more complex -- but for visualization, computing each band's individual response (LP cascade for LOW, BP for CENTRE, HP cascade for HIGH) is sufficient and matches what users expect to see.

### Pattern 5: Oversampling with Pre-Allocated Array
**What:** Pre-allocate oversampling instances for each supported factor. Select at runtime using an index from the APVTS OVERSAMPLE parameter.
**When to use:** Runtime-switchable oversampling.
**Example (from JUCE DSPModulePluginDemo):**
```cpp
// Source: JUCE 8.0.12 examples/Plugins/DSPModulePluginDemo.h lines 1079-1088
// Three oversamplers: off (dummy), 2x, 4x
// Using IIR polyphase as required
std::array<juce::dsp::Oversampling<float>, 3> oversamplers {{
    { 2, 0, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false },  // off (1x)
    { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false },  // 2x
    { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false },  // 4x
}};
int currentOversamplingIndex = 0;  // 0=off, 1=2x, 2=4x
```

Note: Factor 0 creates a dummy stage (1x, passthrough). Factor 1 = 2^1 = 2x. Factor 2 = 2^2 = 4x.

### Anti-Patterns to Avoid
- **Allocating Oversampling objects on audio thread:** Never construct or call `initProcessing()` in `processBlock()`. Pre-allocate all instances in the constructor. When switching, call `prepareToPlay()` which runs on the message thread.
- **Using Timer for frequency response updates:** The CONTEXT.md explicitly says "updates on parameter change, not continuous timer." Use APVTS::Listener callbacks instead.
- **ButtonAttachment for choice parameters:** `ButtonAttachment` only works with boolean toggle parameters. For choice parameters (MODE, OUTPUT, OVERSAMPLE), manually sync via Listener callbacks.
- **Processing at the wrong sample rate after oversampling:** When oversampling is active, the engine's SVFs must use `N * sampleRate` (not the original rate). The engine must be re-prepared with the oversampled rate whenever the oversampling factor changes.
- **Drawing frequency response from audio-thread state:** The visualization should compute response analytically from parameter values, not read SVF state from the audio thread. This avoids thread safety issues.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| IIR polyphase oversampling | Custom half-band IIR filters, polyphase decomposition | `juce::dsp::Oversampling<float>` with `filterHalfBandPolyphaseIIR` | Complex filter design; JUCE's implementation is battle-tested with proper anti-aliasing |
| Parameter-to-slider binding | Manual value change listeners + slider updates | `juce::AudioProcessorValueTreeState::SliderAttachment` | Handles two-way sync, automation, undo, thread safety |
| Rotary knob rendering | Custom Component with mouse handling | `juce::Slider` with `RotaryHorizontalVerticalDrag` + custom `LookAndFeel::drawRotarySlider()` | Slider handles drag, double-click reset, keyboard, accessibility; LookAndFeel controls appearance only |
| AudioBlock / buffer conversion | Manual sample copying for oversampling | `juce::dsp::AudioBlock<float>(buffer)` constructor | Direct pointer-based, zero-copy wrapping |

**Key insight:** JUCE's `Slider` provides all interaction logic (drag sensitivity, keyboard control, host automation). Only the visual rendering needs to be customized via `LookAndFeel`. Building a custom knob component from scratch would require reimplementing accessibility, automation, and input handling.

## Common Pitfalls

### Pitfall 1: Oversampling Engine Sample Rate Mismatch
**What goes wrong:** When oversampling is enabled, processing runs at N*fs, but if the engine SVFs still use the original sample rate for their frequency prewarping (`g = tan(pi*f/fs)`), cutoff frequencies shift dramatically.
**Why it happens:** `prepareToPlay()` passes the DAW's sample rate to the engine, but the oversampled processing runs at a higher rate.
**How to avoid:** In `prepareToPlay()`, compute the effective sample rate as `sampleRate * oversamplingFactor` and pass that to `engine.prepare(effectiveRate)`. When the oversampling factor changes, call `prepareToPlay()` again.
**Warning signs:** Filter sounds different with oversampling on vs off at low frequencies where aliasing is not an issue.

### Pitfall 2: Choice Parameter Normalisation
**What goes wrong:** When setting APVTS choice parameters from button clicks, using the raw index (0, 1, 2, 3) instead of the normalised 0..1 range causes wrong selections.
**Why it happens:** `setValueNotifyingHost()` expects a normalised float (0..1), not the choice index. For a 4-choice parameter, the normalised values are 0/3, 1/3, 2/3, 3/3.
**How to avoid:** Use `param->convertTo0to1(choiceIndex)` or compute `index / (numChoices - 1)`. Alternatively, use `param->setValueNotifyingHost(param->convertTo0to1(index))`.
**Warning signs:** Button clicks select the wrong option; preset restore shows wrong button highlighted.

### Pitfall 3: APVTS Listener Thread Safety
**What goes wrong:** `parameterChanged()` is called on the message thread (usually), but when values change from the audio thread (e.g., smoothed parameter updates), the callback may fire on the audio thread.
**Why it happens:** APVTS listener callbacks can be invoked from any thread.
**How to avoid:** Always use `juce::MessageManager::callAsync()` to marshal UI updates to the message thread. Never directly modify Component state from `parameterChanged()`.
**Warning signs:** Sporadic UI glitches, assertion failures about "not on message thread."

### Pitfall 4: Oversampling Latency Reporting
**What goes wrong:** Forgetting to call `setLatencySamples()` when the oversampling factor changes causes the DAW's delay compensation to be wrong, resulting in timing misalignment with other tracks.
**Why it happens:** The IIR polyphase filters introduce latency (small but non-zero). With factor 0 (off), latency is 0. With factor 1 (2x), latency is ~0.5 samples. With factor 2 (4x), latency is ~1.5 samples.
**How to avoid:** After changing oversampling, call `setLatencySamples(static_cast<int>(oversamplers[index].getLatencyInSamples()))`. Note: IIR latency is typically fractional; rounding to integer is standard practice.
**Warning signs:** Phase alignment issues when A/B testing oversampling on/off in a mix.

### Pitfall 5: Forgetting to Add juce_dsp to CMake
**What goes wrong:** Code using `juce::dsp::Oversampling` or `juce::dsp::AudioBlock` fails to compile with "no member named 'dsp' in namespace 'juce'" errors.
**Why it happens:** `juce_dsp` is not in the current `CMakeLists.txt` link libraries.
**How to avoid:** Add `juce::juce_dsp` to both the plugin and test target `target_link_libraries`. The `juce_dsp` module transitively depends on `juce_audio_formats`, which CMake resolves automatically.
**Warning signs:** Compile error on the first file that includes any juce_dsp header.

### Pitfall 6: Editor Size vs Layout Mismatch
**What goes wrong:** Components overlap or get clipped because the window size (400x350) doesn't accommodate all UI elements with proper spacing.
**Why it happens:** Not accounting for the frequency response display area, title, knob row, button row, and margins.
**How to avoid:** Plan the layout carefully in `resized()`. Approximate layout:
- Title: 0-25px (25px)
- Frequency response: 25-145px (120px)
- Knobs: 145-265px (120px including labels)
- Buttons: 265-330px (65px)
- Bottom margin: 330-350px (20px)
**Warning signs:** UI looks cramped; buttons or knobs partially hidden.

## Code Examples

### Editor Layout (resized)
```cpp
// Source: JUCE Component API
void ThreeSistersEditor::resized()
{
    auto area = getLocalBounds();

    // Title strip
    auto titleArea = area.removeFromTop(25);

    // Frequency response display
    auto responseArea = area.removeFromTop(120);
    frequencyResponse.setBounds(responseArea.reduced(8, 0));

    // Knob row
    auto knobArea = area.removeFromTop(120);
    int knobWidth = knobArea.getWidth() / 3;
    freqSlider.setBounds(knobArea.removeFromLeft(knobWidth));
    spanSlider.setBounds(knobArea.removeFromLeft(knobWidth));
    qualitySlider.setBounds(knobArea);

    // Button row
    auto buttonArea = area.removeFromTop(65);
    // Divide horizontally for Mode | Output | Oversample groups
    // ...
}
```

### Oversampling Integration in processBlock
```cpp
// Source: JUCE DSPModulePluginDemo.h pattern
void ThreeSistersProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    // Check if oversampling changed
    int osIndex = static_cast<int>(oversampleParam->load());
    if (osIndex != currentOversamplingIndex) {
        currentOversamplingIndex = osIndex;
        prepareToPlay(getSampleRate(), getBlockSize());
        return;  // Skip this buffer during reconfiguration
    }

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0) return;

    // Read parameters...
    // Set engine targets...

    if (currentOversamplingIndex == 0) {
        // No oversampling -- process directly (existing code)
        processEngineBlock(buffer);
    } else {
        // Oversampling path
        juce::dsp::AudioBlock<float> block(buffer);
        auto osBlock = oversamplers[currentOversamplingIndex]
                           .processSamplesUp(block);

        // Process oversampled block through engines
        // osBlock.getNumSamples() is N * original numSamples
        processEngineBlock(osBlock);

        oversamplers[currentOversamplingIndex]
            .processSamplesDown(block);
    }
}
```

### New OVERSAMPLE Parameter
```cpp
// Add to createParameterLayout():
layout.add(std::make_unique<juce::AudioParameterChoice>(
    juce::ParameterID{"OVERSAMPLE", 1},
    "Oversampling",
    juce::StringArray{"Off", "2x", "4x"},
    0));  // default: Off
```

### Custom Button Styling via LookAndFeel
```cpp
void ThreeSistersLookAndFeel::drawButtonBackground(
    juce::Graphics& g, juce::Button& button,
    const juce::Colour& backgroundColour,
    bool shouldDrawButtonAsHighlighted,
    bool shouldDrawButtonAsDown) override
{
    auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    auto cornerSize = 3.0f;

    if (button.getToggleState()) {
        // Active: amber accent fill
        g.setColour(juce::Colour(0xffe8a030));
    } else if (shouldDrawButtonAsHighlighted) {
        // Hover: slightly lighter
        g.setColour(juce::Colour(0xff3a3a4e));
    } else {
        // Inactive: dark/muted
        g.setColour(juce::Colour(0xff2a2a3e));
    }
    g.fillRoundedRectangle(bounds, cornerSize);
}
```

### Frequency Response Path Drawing
```cpp
void FrequencyResponseDisplay::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Background
    g.setColour(juce::Colour(0xff121224));
    g.fillRect(bounds);

    // Draw grid lines (optional)
    // ...

    // Draw each band's response curve
    const float minFreq = 20.0f;
    const float maxFreq = 20000.0f;
    const float minDb = -24.0f;
    const float maxDb = 24.0f;
    const int numPoints = 200;

    auto freqToX = [&](float freq) {
        return bounds.getX() + bounds.getWidth()
               * std::log2(freq / minFreq) / std::log2(maxFreq / minFreq);
    };
    auto dbToY = [&](float db) {
        return bounds.getBottom() - bounds.getHeight()
               * (db - minDb) / (maxDb - minDb);
    };

    // For each band (LOW=blue-ish, CENTRE=green-ish, HIGH=red-ish):
    juce::Colour bandColours[3] = { /* chosen colors */ };
    for (int band = 0; band < 3; ++band) {
        juce::Path path;
        for (int i = 0; i < numPoints; ++i) {
            float freq = minFreq * std::pow(maxFreq / minFreq,
                                            static_cast<float>(i) / (numPoints - 1));
            float w = 2.0f * juce::MathConstants<float>::pi * freq / sampleRate;
            float mag = computeBandMagnitude(band, w);  // product of cascaded SVF stages
            float db = 20.0f * std::log10(std::max(mag, 1e-10f));
            float x = freqToX(freq);
            float y = dbToY(db);
            if (i == 0)
                path.startNewSubPath(x, y);
            else
                path.lineTo(x, y);
        }
        g.setColour(bandColours[band]);
        g.strokePath(path, juce::PathStrokeType(1.5f));
    }
}
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| GenericAudioProcessorEditor | Custom editor with LookAndFeel | Always preferred for production | Professional appearance, user experience |
| FIR oversampling | IIR polyphase (minimum phase) | Concurrent; IIR preferred for low-latency | Minimal latency vs. linear phase; decision locked in requirements |
| Timer-driven UI updates | APVTS Listener callbacks + async repaint | JUCE best practice | CPU-efficient; only redraws when parameters change |
| ComboBox for discrete parameters | Radio-style TextButton groups | UI design preference | More visual, better for small number of options |

**Deprecated/outdated:**
- `Slider::setLookAndFeel()` instance method is still valid but `setDefaultLookAndFeel()` should be avoided (can leak). Set LookAndFeel in the editor constructor and clear in destructor.

## Open Questions

1. **IIR polyphase latency magnitude for reporting**
   - What we know: `juce::dsp::Oversampling::getLatencyInSamples()` returns the actual latency. For IIR polyphase, this is typically fractional (e.g., ~0.5 samples for 2x, ~1.5 for 4x). Rounding to integer is standard for `setLatencySamples()`.
   - What's unclear: Whether the latency is significant enough to bother reporting for a filter effect. Some filter plugins skip this.
   - Recommendation: Report it. The cost is one line of code and it improves mix accuracy. Use `static_cast<int>(std::round(latency))`.

2. **Frequency response for crossover mode serial chain**
   - What we know: In crossover mode, the topology is serial (LP cascade -> residual -> BP -> residual -> HP cascade). The individual band responses computed analytically are approximate because the serial chain means each band receives a filtered version of the input (residual), not the original.
   - What's unclear: Whether users expect to see the "ideal" individual filter shapes or the true composite response.
   - Recommendation: Show individual band responses (LP, BP, HP) computed as if each band were independent. This is standard for crossover plugins (e.g., FabFilter Pro-Q, Vital). The response curves show "what each band does" rather than "what comes out of each band given the serial routing." This is simpler to implement and more intuitive for users. Document this as "idealized" if needed.

3. **Per-sample vs per-block processing in oversampled path**
   - What we know: The current processBlock iterates per-sample through the engine. With oversampling, the number of samples increases by 2x or 4x.
   - What's unclear: Whether processing the oversampled block should go through the same per-sample loop (simple, correct) or be refactored.
   - Recommendation: Use the same per-sample loop with the oversampled block. The Oversampling class's `processSamplesUp()` returns an `AudioBlock` with `getNumSamples()` returning the oversampled count. Iterate over that count. This is the simplest and most correct approach.

## Sources

### Primary (HIGH confidence)
- JUCE 8.0.12 source code (`lib/JUCE/`) -- `juce_Slider.h`, `juce_LookAndFeel_V4.h`, `juce_Oversampling.h`, `juce_AudioProcessorValueTreeState.h`, `juce_TextButton.h`, `juce_Button.h`, `juce_Path.h`
- JUCE DSPModulePluginDemo (`lib/JUCE/examples/Plugins/DSPModulePluginDemo.h`) -- official oversampling usage pattern with pre-allocated array and runtime switching
- Cytomic SVF transfer function math -- derived from `SVF.h` implementation and standard TPT SVF theory (Andrew Simper, cytomic.com/technical-papers)

### Secondary (MEDIUM confidence)
- [JUCE Forum: Switchable Oversampling Factor](https://forum.juce.com/t/switchable-dsp-oversampling-factor/50734) -- pattern for runtime oversampling switching
- [JUCE Forum: Dynamic Oversampling Factor](https://forum.juce.com/t/advice-needed-on-when-and-where-to-dynamically-change-the-oversampling-factor-is-this-code-ok/58162) -- suspendProcessing/timer approach (alternative to prepareToPlay pattern)
- [JUCE Forum: Help with Oversampling](https://forum.juce.com/t/help-with-dsp-oversampling/50163) -- basic usage pattern verified against official example

### Tertiary (LOW confidence)
- SVF frequency response analytical computation -- derived from first principles (bilinear transform substitution `z = e^(jw)` -> `s = j*tan(w/2)`). The math is standard but the specific code examples should be validated against numerical ground truth (e.g., impulse response FFT). Flag for validation during implementation.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH -- all components verified in JUCE 8.0.12 source code and official examples
- Architecture: HIGH -- patterns verified against DSPModulePluginDemo and JUCE API documentation
- Pitfalls: HIGH -- identified from JUCE forum discussions and verified against API contracts
- Frequency response math: MEDIUM -- derived analytically from SVF theory; code needs validation against known responses

**Research date:** 2026-03-05
**Valid until:** 2026-04-05 (stable; JUCE 8 API unlikely to change within 30 days)
