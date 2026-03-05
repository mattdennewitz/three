# JUCE Plugin Development Guide for Claude Code

A practical guide for building JUCE audio plugins with Claude Code on macOS, based on building the Number 3 filter plugin from scratch.

## Prerequisites

macOS with Xcode Command Line Tools, CMake, and Ninja. The Makefile can auto-install CMake and Ninja via Homebrew:

```makefile
check-tools:
	@xcode-select -p >/dev/null 2>&1 || { xcode-select --install; exit 1; }
	@command -v cmake >/dev/null 2>&1 || brew install cmake
	@command -v ninja >/dev/null 2>&1 || brew install ninja
```

## Project Bootstrap

### 1. JUCE as a Git Submodule

```bash
mkdir my-plugin && cd my-plugin
git init
git submodule add https://github.com/juce-framework/JUCE.git lib/JUCE
```

Pin to a specific version if needed:
```bash
cd lib/JUCE && git checkout 8.0.12 && cd ../..
```

### 2. CMakeLists.txt

This is the canonical JUCE 8 CMake structure. Key things Claude Code needs to know:

```cmake
cmake_minimum_required(VERSION 3.22)
project(MyPlugin VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(lib/JUCE)

juce_add_plugin(MyPlugin
    COMPANY_NAME "Your Company"
    PLUGIN_MANUFACTURER_CODE YrCo       # 4-char, must be unique
    PLUGIN_CODE MyPl                     # 4-char, must be unique
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "My Plugin"
    IS_SYNTH FALSE                       # TRUE for instruments
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE         # Auto-install to ~/Library/Audio/Plug-Ins/
    AU_MAIN_TYPE kAudioUnitType_Effect   # kAudioUnitType_MusicDevice for synths
    VST3_CATEGORIES Fx Filter            # See VST3 spec for categories
)

target_sources(MyPlugin PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
)

target_compile_definitions(MyPlugin PUBLIC
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    DONT_SET_USING_JUCE_NAMESPACE=1      # Forces explicit juce:: prefix
)

target_link_libraries(MyPlugin
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
        # juce::juce_dsp                 # Add if using juce::dsp:: classes
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
```

**Critical:** `DONT_SET_USING_JUCE_NAMESPACE=1` is strongly recommended. Without it, the entire `juce` namespace is dumped into global scope, causing ambiguous symbol errors and hiding dependencies. Every JUCE type must be prefixed with `juce::`.

### 3. Makefile

Wrap CMake for ergonomic development:

```makefile
BUILD_TYPE := Debug
BUILD_DIR := build/$(shell echo $(BUILD_TYPE) | tr A-Z a-z)

.PHONY: all release clean test validate install uninstall

all: build-plugin

lib/JUCE/CMakeLists.txt:
	git submodule update --init --recursive

$(BUILD_DIR)/build.ninja: CMakeLists.txt lib/JUCE/CMakeLists.txt
	cmake -B $(BUILD_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE)

build-plugin: $(BUILD_DIR)/build.ninja
	cmake --build $(BUILD_DIR)

release:
	$(MAKE) BUILD_TYPE=Release build-plugin

test: build-plugin
	cd $(BUILD_DIR) && ctest --output-on-failure

clean:
	rm -rf build

validate: build-plugin
	killall -9 AudioComponentRegistrar 2>/dev/null; true
	sleep 1
	auval -v aufx $(PLUGIN_AU_CODE) $(PLUGIN_MFR_CODE)

uninstall:
	rm -rf "$(HOME)/Library/Audio/Plug-Ins/VST3/My Plugin.vst3"
	rm -rf "$(HOME)/Library/Audio/Plug-Ins/Components/My Plugin.component"
	killall -9 AudioComponentRegistrar 2>/dev/null; true
```

### 4. Minimal Plugin Shell

**src/PluginProcessor.h:**
```cpp
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class MyPluginProcessor : public juce::AudioProcessor
{
public:
    MyPluginProcessor();
    ~MyPluginProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override;
    void changeProgramName(int, const juce::String&) override;

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    bool isBusesLayoutSupported(const BusesLayout&) const override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MyPluginProcessor)
};
```

The boilerplate methods (`getName`, `acceptsMidi`, `getNumPrograms`, etc.) all have trivial one-liner implementations. The real work happens in `prepareToPlay`, `processBlock`, `getStateInformation`, and `setStateInformation`.

**src/PluginProcessor.cpp** must end with:
```cpp
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MyPluginProcessor();
}
```

This is the plugin entry point. Without it, the build succeeds but the plugin won't load.

## APVTS (AudioProcessorValueTreeState)

The parameter system. Every automatable parameter goes through APVTS.

### Declaring Parameters

```cpp
juce::AudioProcessorValueTreeState::ParameterLayout
MyPluginProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Continuous parameter (knob/slider)
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"FREQ", 1},      // ID string, version
        "Frequency",                         // Display name
        juce::NormalisableRange<float>(0.0f, 1.0f),
        0.5f));                              // Default

    // Discrete choice parameter (buttons/combobox)
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"MODE", 1},
        "Mode",
        juce::StringArray{"Crossover", "Formant"},
        0));                                 // Default index

    return layout;
}
```

**ParameterID version number:** The second argument to `ParameterID` is a version integer. Always use `1` for new parameters. Increment when changing a parameter's meaning (not just its name) to enable state migration.

### Reading Parameters in processBlock

Cache atomic pointers in the constructor — don't look them up per block:

```cpp
// In constructor:
freqParam = apvts.getRawParameterValue("FREQ");

// In processBlock:
float freq = freqParam->load();  // lock-free, realtime-safe
```

**Never** call `apvts.getParameter("FREQ")->getValue()` in `processBlock`. It's not realtime-safe.

### Binding UI Controls

For continuous parameters (sliders/knobs), use `SliderAttachment`:
```cpp
attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
    processorRef.apvts, "FREQ", freqSlider);
```

For discrete parameters (buttons), use `setValueNotifyingHost`:
```cpp
button.onClick = [this, index]() {
    auto* param = processorRef.apvts.getParameter("MODE");
    param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(index)));
};
```

`setValueNotifyingHost` is mandatory for DAW automation recording. Direct `setValue` bypasses the host.

## processBlock Patterns

### Basic Structure

```cpp
void MyPluginProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                      juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;  // FTZ+DAZ on x86, always include
    juce::ignoreUnused(midiMessages);

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0) return;

    const int numChannels = std::min(buffer.getNumChannels(), 2);

    // Read parameters once per block (they're atomic)
    float freq = freqParam->load();

    // Process per-channel, per-sample
    for (int ch = 0; ch < numChannels; ++ch) {
        auto* channelData = buffer.getWritePointer(ch);
        for (int i = 0; i < numSamples; ++i) {
            channelData[i] = processOneSample(channelData[i], freq);
        }
    }

    // Clear extra output channels (prevents garbage output)
    for (int ch = numChannels; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear(ch, 0, numSamples);
}
```

### Dual Mono

For stereo effects that process channels independently, use separate DSP instances per channel:

```cpp
MyDSP engines[2];  // one per channel

// In processBlock:
for (int ch = 0; ch < numChannels; ++ch) {
    auto* data = buffer.getWritePointer(ch);
    for (int i = 0; i < numSamples; ++i)
        data[i] = engines[ch].process(data[i]);
}
```

### Oversampling

```cpp
#include <juce_dsp/juce_dsp.h>

// Pre-allocate (don't allocate in processBlock):
// Args: numChannels, factor (0=1x, 1=2x, 2=4x), filterType, maxBlock, useIntegerLatency
juce::dsp::Oversampling<float> oversampler{
    2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false
};

// In prepareToPlay:
oversampler.initProcessing(static_cast<size_t>(samplesPerBlock));
setLatencySamples(static_cast<int>(std::round(oversampler.getLatencyInSamples())));

// Prepare DSP at effective sample rate:
float effectiveRate = sampleRate * (1 << oversamplingFactor);
myDSP.prepare(effectiveRate);

// In processBlock:
juce::dsp::AudioBlock<float> block(buffer);
auto osBlock = oversampler.processSamplesUp(block);

// Process at higher rate
for (int ch = 0; ch < numChannels; ++ch) {
    auto* data = osBlock.getChannelPointer(static_cast<size_t>(ch));
    for (int i = 0; i < static_cast<int>(osBlock.getNumSamples()); ++i)
        data[i] = myDSP.process(data[i]);
}

oversampler.processSamplesDown(block);
```

**Important:** When oversampling factor changes at runtime, call `prepareToPlay` again to reallocate buffers and re-prepare DSP at the new effective rate. Skip the current buffer during reconfiguration.

## State Persistence

The pattern that survives DAW save/load, preset recall, and forward compatibility:

```cpp
void MyPluginProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml == nullptr) { jassertfalse; return; }
    xml->setAttribute("pluginVersion", 1);
    copyXmlToBinary(*xml, destData);
}

void MyPluginProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0) return;

    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr) { jassertfalse; return; }
    if (!xml->hasTagName(apvts.state.getType())) { jassertfalse; return; }

    int version = xml->getIntAttribute("pluginVersion", 1);
    juce::ignoreUnused(version);  // Use for migration in future versions

    auto newState = juce::ValueTree::fromXml(*xml);
    if (!newState.isValid()) { jassertfalse; return; }
    apvts.replaceState(newState);
}
```

Guard every failure case. Corrupt state data from older plugin versions or damaged DAW projects should never crash `setStateInformation`.

## Custom Editor

### Replacing GenericAudioProcessorEditor

```cpp
bool MyPluginProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* MyPluginProcessor::createEditor()
{
    // During development, use generic editor:
    // return new juce::GenericAudioProcessorEditor(*this);

    // For production:
    return new MyPluginEditor(*this);
}
```

`GenericAudioProcessorEditor` gives you working sliders for all parameters immediately — useful during DSP development before building custom UI.

### Custom LookAndFeel

Subclass `juce::LookAndFeel_V4` and override specific draw methods:

```cpp
class MyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPos,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider&) override
    {
        // sliderPos is 0..1, angles are in radians
        float currentAngle = rotaryStartAngle
            + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        // Draw your knob...
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour&,
                              bool isHighlighted,
                              bool isDown) override
    {
        // button.getToggleState() for active state
    }
};
```

**Lifecycle:** Set in constructor, clear in destructor:
```cpp
MyEditor::MyEditor(MyProcessor& p) : AudioProcessorEditor(&p) {
    setLookAndFeel(&lookAndFeel);
}

MyEditor::~MyEditor() {
    setLookAndFeel(nullptr);  // Must clear before LookAndFeel is destroyed
}
```

### Radio Button Groups

JUCE has built-in radio group support:

```cpp
for (int i = 0; i < 3; ++i) {
    buttons[i].setRadioGroupId(1001);         // Same ID = exclusive group
    buttons[i].setClickingTogglesState(true);
    buttons[i].onClick = [this, i]() {
        auto* param = apvts.getParameter("MY_PARAM");
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
    };
    addAndMakeVisible(buttons[i]);
}
```

### Thread-Safe Parameter Sync (Buttons)

APVTS parameter changes from the audio thread must be forwarded to the UI thread safely:

```cpp
class MyEditor : public juce::AudioProcessorEditor,
                  public juce::AudioProcessorValueTreeState::Listener
{
    // In constructor:
    apvts.addParameterListener("MODE", this);

    // In destructor:
    apvts.removeParameterListener("MODE", this);

    void parameterChanged(const juce::String& paramID, float newValue) override
    {
        // Called from audio thread — don't touch UI directly
        juce::MessageManager::callAsync(
            [safeThis = juce::Component::SafePointer<MyEditor>(this),
             paramID, newValue]()
            {
                if (safeThis == nullptr) return;  // Editor may be deleted
                // Now safe to update UI
            });
    }
};
```

`SafePointer` prevents use-after-free when the editor is closed while an async callback is pending.

## Testing with Catch2

### CMakeLists.txt Setup

```cmake
include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.7.1
)
FetchContent_MakeAvailable(Catch2)

add_executable(MyPluginTests test/PluginTests.cpp ${PLUGIN_SOURCES})
target_include_directories(MyPluginTests PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(MyPluginTests PRIVATE
    Catch2::Catch2WithMain
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_basics
)
target_compile_definitions(MyPluginTests PRIVATE
    $<TARGET_PROPERTY:MyPlugin,COMPILE_DEFINITIONS>
    JUCE_STANDALONE_APPLICATION=0
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=0
)

include(CTest)
add_test(NAME MyPluginTests COMMAND MyPluginTests)
```

**Key:** The test target links the same JUCE modules and shares plugin compile definitions via `$<TARGET_PROPERTY:MyPlugin,COMPILE_DEFINITIONS>`. The two standalone flags prevent the test binary from trying to create an application window.

### Test Patterns

**Processor lifecycle:**
```cpp
TEST_CASE("Processor basics") {
    MyPluginProcessor proc;
    proc.prepareToPlay(44100.0, 512);

    juce::AudioBuffer<float> buffer(2, 512);
    // Fill with test signal...

    juce::MidiBuffer midi;
    proc.processBlock(buffer, midi);

    // Check output...
}
```

**Frequency response verification:**
```cpp
// Generate a sine wave at frequency f, process through filter,
// measure output amplitude. Compare against expected dB.
// Use a burst of ~8192 samples to let the filter settle.
```

**State persistence round-trip:**
```cpp
juce::MemoryBlock stateData;
proc.getStateInformation(stateData);

MyPluginProcessor proc2;
proc2.setStateInformation(stateData.getData(), static_cast<int>(stateData.getSize()));
// Verify parameters match
```

**Denormal safety:**
```cpp
// Process silence, then verify the output buffer contains
// exact zeros (not denormalized floats that spike CPU).
// Use the FTZ/DAZ fixture in Catch2.
```

## Common Pitfalls

### Build Issues

**"Cannot find module juce_xxx"** — Missing `target_link_libraries` entry. Every `#include <juce_xxx/juce_xxx.h>` requires the corresponding `juce::juce_xxx` in CMakeLists.txt.

**AU not appearing in DAW** — Kill the AU cache: `killall -9 AudioComponentRegistrar`. The DAW caches AU metadata aggressively. Also check that `PLUGIN_CODE` and `PLUGIN_MANUFACTURER_CODE` are exactly 4 characters.

**AU validation failure** — Run `auval -v aufx CODE MFRC` where CODE and MFRC are your 4-char codes. Common failures: missing `isBusesLayoutSupported`, not clearing extra output channels in `processBlock`.

**Linking errors with test target** — The test executable needs the same JUCE modules and compile definitions as the plugin. Use the `$<TARGET_PROPERTY>` generator expression to share them.

### Audio Thread Safety

**Never in processBlock:**
- Allocate memory (`new`, `std::vector::push_back`, `juce::String` construction)
- Lock mutexes
- Call `getParameter()` (use cached `getRawParameterValue` pointers)
- Log or print
- Touch UI components

**Always in processBlock:**
- `juce::ScopedNoDenormals` at the top
- Clear unused output channels at the bottom
- Use atomic loads for parameters
- Smooth parameter changes (zipper noise is audible at ~100Hz rate)

### Parameter Smoothing

Unsmoothed parameter changes produce audible zipper noise. A one-pole exponential smoother is the standard fix:

```
alpha = 1 - exp(-2*pi / (timeMs * 0.001 * sampleRate))
current += alpha * (target - current)
```

7-15ms is typical for filter frequency. 5ms for gain crossfades. Must be computed per-sample.

### State Persistence Gotchas

- `apvts.copyState()` returns a deep copy — safe for XML serialization
- `apvts.replaceState()` triggers parameter change callbacks — DSP state may need re-initialization
- Always store a version number for forward compatibility
- Guard against null XML, wrong tag names, invalid ValueTrees
- Don't assume parameter IDs exist in restored state (future versions may add/remove parameters)

### UI Thread Safety

- APVTS listener callbacks come from the audio thread — use `MessageManager::callAsync` for UI updates
- Always use `SafePointer` in async callbacks — the editor can be destroyed at any time
- `SliderAttachment` handles thread safety automatically for continuous parameters
- For discrete parameters (buttons), manual listener + async dispatch is required

## Project Structure Convention

```
my-plugin/
├── CMakeLists.txt
├── Makefile
├── lib/JUCE/                  # Git submodule
├── src/
│   ├── PluginProcessor.h/cpp  # AudioProcessor + APVTS
│   ├── PluginEditor.h/cpp     # UI
│   ├── dsp/                   # DSP classes (JUCE-free if possible)
│   └── ui/                    # LookAndFeel, custom components
└── test/
    ├── PluginTests.cpp        # Integration tests (processor, state)
    └── dsp/                   # Unit tests for DSP classes
```

Keep DSP code JUCE-free when possible. This makes it testable without instantiating a full AudioProcessor and portable to other frameworks.

## Build Commands Reference

```bash
make                    # Debug build + install to ~/Library/Audio/Plug-Ins/
make release            # Release build with LTO
make test               # Run Catch2 tests via ctest
make validate           # AU validation via auval
make clean              # Remove build directory
make uninstall          # Remove installed plugins

# Direct CMake (if not using Makefile):
cmake -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
cd build/debug && ctest --output-on-failure
```

## Plugin Formats

| Format | macOS Location | Notes |
|--------|---------------|-------|
| VST3 | `~/Library/Audio/Plug-Ins/VST3/` | Works unsigned |
| AU | `~/Library/Audio/Plug-Ins/Components/` | Needs ad-hoc codesign (JUCE handles this) |
| Standalone | Build directory | Good for quick testing without a DAW |

`COPY_PLUGIN_AFTER_BUILD=TRUE` in CMakeLists.txt handles copying to these locations automatically.
