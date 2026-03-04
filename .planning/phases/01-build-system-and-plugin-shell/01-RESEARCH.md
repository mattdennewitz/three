# Phase 1: Build System and Plugin Shell - Research

**Researched:** 2026-03-04
**Domain:** JUCE audio plugin build system (CMake + Makefile wrapper), macOS plugin installation, AU/VST3 validation
**Confidence:** HIGH

## Summary

Phase 1 builds the entire compile/bundle/sign/install pipeline that every subsequent phase depends on. The core technology is JUCE 8.0.12 with CMake as the build system, wrapped in a Makefile for one-command UX. The plugin itself is a minimal stereo pass-through AudioProcessor that does zero DSP -- it exists solely to prove the toolchain works end-to-end.

The build pipeline is: `make` -> Makefile checks prerequisites -> CMake configure (Ninja generator) -> CMake build -> ad-hoc codesign -> copy to system plugin folders -> kill AudioComponentRegistrar to force rescan. JUCE's `COPY_PLUGIN_AFTER_BUILD` handles copying the built plugin bundles to `~/Library/Audio/Plug-Ins/VST3/` and `~/Library/Audio/Plug-Ins/Components/` automatically. JUCE also performs automatic ad-hoc codesigning of VST3 bundles during the build process; AU plugins need explicit ad-hoc signing as a post-build step.

**Primary recommendation:** Use JUCE 8.0.12 as a git submodule, CMake with Ninja generator (faster than Unix Makefiles, parallel by default), and `COPY_PLUGIN_AFTER_BUILD TRUE` for automatic installation. Do NOT use symlinks for AU plugins -- macOS AudioComponentRegistrar does not reliably detect symlinked `.component` bundles. Use actual copies via JUCE's built-in copy step instead.

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions
- `make` (no args) builds AND installs the plugin -- one command from code to testable in Ableton
- Auto-install missing tools (Xcode CLT, CMake) via Homebrew if not present
- Quiet output by default -- show progress stages and errors, not full compiler output
- Extra targets: `make clean`, `make validate` (auval), `make test` (Catch2)
- Debug build for `make` (fast compile), Release build for `make release` / `make install`
- Display name: "Three Sisters" (in Ableton's plugin list)
- Plugin type: Audio Effect (appears in Audio Effects, not Instruments)
- Manufacturer name: Claude's discretion -- pick something reasonable
- AU 4-char ID and VST3 GUID: Claude generates appropriate unique IDs
- Install to system plugin folders: ~/Library/Audio/Plug-Ins/VST3/ and ~/Library/Audio/Plug-Ins/Components/
- Use symlinks for development -- rebuilds are instant, no copy needed
- Ad-hoc codesigning (sign with `-` identity) for local dev -- no Apple Developer account needed
- Include `make uninstall` target to remove symlinks
- JUCE included as git submodule, pinned to version 8.0.12
- `make` handles everything from fresh clone: submodule init, CMake configure, build, install
- First-time experience: clone repo, run `make`, plugin appears in Ableton

### Symlink Constraint -- RESEARCH FINDING (CONFLICT)
The user requested symlinks for development install. **Research found that symlinked AU `.component` bundles are NOT reliably detected by macOS AudioComponentRegistrar** (broken since macOS High Sierra/APFS). Logic Pro confirmed broken; Ableton Live behavior unverified but likely same underlying scanner. **VST3 symlinks DO work.**

**Recommendation:** Use `COPY_PLUGIN_AFTER_BUILD TRUE` (actual copy) instead of symlinks for both formats. Rebuilds with JUCE's copy step are near-instant anyway (rsync-style delta copy of the bundle). This is the safest approach to guarantee AU detection. If the user insists on symlinks, use symlinks for VST3 only and copies for AU.

### Claude's Discretion
- Manufacturer string and plugin IDs
- CMakeLists.txt structure and JUCE module selection
- Exact Makefile implementation details
- Pass-through audio processing implementation
- Test framework setup details

### Deferred Ideas (OUT OF SCOPE)
None -- discussion stayed within phase scope
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|-----------------|
| BUILD-01 | Makefile wraps CMake so `make` builds the plugin with no manual steps | Makefile wrapper pattern documented below; CMake with Ninja generator; auto-submodule init |
| BUILD-02 | JUCE 8 included as git submodule, fetched automatically on first build | `git submodule add` to `lib/JUCE`, `git checkout 8.0.12`; Makefile runs `git submodule update --init` |
| BUILD-03 | Build produces VST3 plugin that loads in Ableton Live | `juce_add_plugin()` with `FORMATS VST3 AU`; `COPY_PLUGIN_AFTER_BUILD TRUE` copies to ~/Library/Audio/Plug-Ins/VST3/ |
| BUILD-04 | Build produces AU plugin that passes auval validation | AU format in FORMATS list; ad-hoc codesign post-build; `auval -v aufx SUBT MANU` validation; killall AudioComponentRegistrar for detection |
| BUILD-05 | Makefile handles toolchain setup (checks for Xcode CLT, CMake, creates build dir) | Makefile prerequisite checks with `xcode-select -p`, `which cmake`, auto-install via `brew install cmake` |
| INT-01 | Stereo in/stereo out plugin (standard insert) | BusesProperties with stereo input + stereo output in AudioProcessor constructor |
| INT-02 | Reports zero samples latency to host | Default `getLatencySamples()` returns 0; no `setLatencySamples()` call needed for pass-through |
</phase_requirements>

## Standard Stack

### Core
| Library | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| JUCE | 8.0.12 | Audio plugin framework (VST3 + AU) | Industry standard. Latest stable release (Dec 16, 2024). CMake-native build system. Handles plugin format wrappers, bundle structure, codesigning. |
| CMake | >= 3.22 | Build system generator | JUCE 8's official and only supported build system. `juce_add_plugin()` generates all format-specific targets. |
| Ninja | >= 1.11 | Build tool (CMake generator) | Parallel by default, faster incremental builds than Unix Makefiles. Installed via Homebrew. |
| Apple Clang | 17.0.0 (installed) | C++ compiler | Ships with Xcode CLT 26.2 (installed on this machine). C++17 support required by JUCE 8. |

### Supporting
| Library | Version | Purpose | When to Use |
|---------|---------|---------|-------------|
| Catch2 | v3.7+ | Unit test framework | `make test` target. FetchContent in CMake. Header-only, lightweight. Phase 1 sets up the test target; actual DSP tests come in Phase 2+. |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Ninja generator | Unix Makefiles | Makefiles work but no auto-parallel. Ninja is faster for incremental builds. |
| Ninja generator | Xcode generator | Xcode generator gives IDE features (Instruments, debugger) but requires Xcode IDE. Not needed for CLI-only workflow. |
| COPY_PLUGIN_AFTER_BUILD | Manual symlinks | Symlinks fail for AU on modern macOS. COPY is reliable and fast. |
| Catch2 v3 | GoogleTest | Both work. Catch2 is more common in JUCE/audio community, lighter weight. |

**Installation:**
```bash
# Prerequisites (Makefile auto-installs these)
brew install cmake ninja

# JUCE submodule (Makefile handles this)
git submodule add https://github.com/juce-framework/JUCE.git lib/JUCE
cd lib/JUCE && git checkout 8.0.12 && cd ../..
```

## Architecture Patterns

### Recommended Project Structure
```
three-sisters/
  Makefile                    # User-facing build wrapper
  CMakeLists.txt              # JUCE plugin target definition
  lib/
    JUCE/                     # Git submodule pinned to 8.0.12
  src/
    PluginProcessor.h         # AudioProcessor subclass
    PluginProcessor.cpp        # Pass-through processBlock, zero latency
    PluginEditor.h             # Minimal editor (empty window)
    PluginEditor.cpp           # Just sets size, no controls yet
  test/
    CMakeLists.txt            # Catch2 test target (or inline in root CMakeLists.txt)
    PluginTests.cpp           # Smoke test: instantiate processor, verify stereo I/O
```

### Pattern 1: Makefile-Wraps-CMake
**What:** The Makefile is a thin convenience layer. It handles prerequisites, invokes CMake configure + build, and provides user-friendly targets. It does NOT replace CMake.
**When to use:** Always for this project (locked user decision).
**Key behaviors:**
- `make` = ensure submodules initialized + ensure CMake configured + build debug + install
- Makefile tracks whether configure has been done via build directory sentinel
- Quiet output: pipe build output to /dev/null, show only stage markers and errors
- Auto-install: check for tools, install via Homebrew if missing

```makefile
# Simplified structure (not complete implementation)
BUILD_DIR := build
BUILD_TYPE := Debug

.PHONY: all release clean validate test install uninstall

all: install

$(BUILD_DIR)/build.ninja: CMakeLists.txt lib/JUCE/CMakeLists.txt
	@echo "== Configuring ($(BUILD_TYPE)) =="
	@cmake -B $(BUILD_DIR) -G Ninja -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) 2>&1 | tail -1

build: $(BUILD_DIR)/build.ninja
	@echo "== Building =="
	@cmake --build $(BUILD_DIR) 2>&1 | grep -E "error:|warning:|Built target" || true

install: build
	@echo "== Installed =="

release:
	@$(MAKE) BUILD_TYPE=Release all

clean:
	@rm -rf $(BUILD_DIR)

validate:
	@auval -v aufx Ts3s TsSt

test: build
	@cd $(BUILD_DIR) && ctest --output-on-failure
```

### Pattern 2: JUCE AudioProcessor Pass-Through
**What:** Minimal AudioProcessor that copies input to output with no processing.
**When to use:** Phase 1 only -- replaced with actual DSP in Phase 2+.
**Key implementation details:**
- Constructor declares stereo buses via BusesProperties
- `processBlock()` is empty (JUCE passes input buffer as output by default)
- `getLatencySamples()` returns 0 (AudioProcessor default)
- `getTailLengthSeconds()` returns 0.0 (no tail)
- `isBusesLayoutSupported()` accepts stereo only

```cpp
// Source: JUCE AudioProcessor documentation + Pamplejuce template pattern
ThreeSistersProcessor::ThreeSistersProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

void ThreeSistersProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    // Pass-through: input buffer IS the output buffer in JUCE.
    // No processing needed -- audio passes through unmodified.

    // Clear any extra output channels beyond what we have input for
    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear(i, 0, buffer.getNumSamples());
}

bool ThreeSistersProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    // Only support stereo
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return true;
}
```

### Pattern 3: CMake Plugin Target Configuration
**What:** `juce_add_plugin()` with correct parameters for an audio effect.
**When to use:** The single CMakeLists.txt at project root.

```cmake
cmake_minimum_required(VERSION 3.22)
project(ThreeSisters VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(lib/JUCE)

juce_add_plugin(ThreeSisters
    COMPANY_NAME "Manifold Audio"
    PLUGIN_MANUFACTURER_CODE MnAu          # 4 chars, at least one uppercase
    PLUGIN_CODE Ts3s                        # 4 chars, exactly one uppercase for AU
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Three Sisters"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Filter
)

target_sources(ThreeSisters PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
)

target_compile_definitions(ThreeSisters PUBLIC
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(ThreeSisters
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
```

### Anti-Patterns to Avoid
- **Using Projucer:** Legacy tool. CMake is JUCE 8's official build system. Projucer generates IDE-specific projects, not portable build files.
- **Building JUCE from installed copy:** Always use git submodule. System-installed JUCE can change version unexpectedly and break builds.
- **Using `juce_dsp` module in Phase 1:** Not needed yet. Only link modules you actually use. Reduces compile time. Add `juce_dsp` in Phase 2 when DSP work begins.
- **Setting `JucePlugin_PreferredChannelConfigurations`:** Deprecated. Conflicts with Ninja/Makefiles generator due to curly braces. Use `isBusesLayoutSupported()` instead.
- **Allocating in `processBlock()`:** Even for pass-through, establish the pattern of `ScopedNoDenormals` at the top from day one.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Plugin format wrappers (VST3/AU) | Custom VST3/AU wrapper code | JUCE `juce_add_plugin()` | Hundreds of pages of format specs. JUCE handles all of it. |
| Plugin bundle structure | Manual .vst3/.component directory layout | CMake + JUCE | macOS bundle structure is precise (Info.plist, PkgInfo, code signature). JUCE builds it correctly. |
| Plugin copy/install | Custom install scripts | `COPY_PLUGIN_AFTER_BUILD TRUE` | JUCE's built-in copy step handles paths, permissions, and delta copies. |
| AU type registration | Manual Info.plist editing | JUCE CMake parameters | `AU_MAIN_TYPE`, `PLUGIN_CODE`, `PLUGIN_MANUFACTURER_CODE` generate correct plist entries. |
| Build parallelism | Manual parallel build flags | Ninja generator | Ninja automatically parallelizes based on available CPUs. |
| Prerequisite checking | Complex shell scripts | Simple Makefile `which`/`command -v` checks | Only 2 prerequisites to check (Xcode CLT, CMake). Keep it simple. |

**Key insight:** The entire Phase 1 is about leveraging JUCE's build infrastructure correctly, not building anything novel. Every piece of this pipeline exists and is well-tested. The value is in getting the configuration exactly right.

## Common Pitfalls

### Pitfall 1: AU Plugin Not Detected After Build
**What goes wrong:** The AU plugin builds successfully but doesn't appear in Ableton Live's plugin list or `auval -a` output.
**Why it happens:** macOS caches the Audio Unit registry (AudioComponentRegistrar). Since macOS High Sierra + APFS, newly installed AU plugins are not detected without manual intervention.
**How to avoid:**
1. After build/install, run `killall -9 AudioComponentRegistrar` to force a rescan
2. In Ableton Live, hold Option and click "Rescan" in the plugin browser
3. Include the `killall` command in the Makefile's install target
4. Ensure the `.component` bundle is in `~/Library/Audio/Plug-Ins/Components/` (not symlinked -- see below)
**Warning signs:** `auval -a | grep -i sisters` returns nothing. Ableton shows no "Three Sisters" in Audio Effects.

### Pitfall 2: Symlinked AU Bundles Not Detected
**What goes wrong:** Using `ln -s` to symlink the built `.component` bundle to `~/Library/Audio/Plug-Ins/Components/` -- the AU scanner does not detect it.
**Why it happens:** macOS AudioComponentRegistrar (since High Sierra) does not reliably traverse symlinks when scanning for Audio Unit components. This is a known issue documented on Apple Community forums and JUCE forums.
**How to avoid:** Use `COPY_PLUGIN_AFTER_BUILD TRUE` in JUCE CMake. This performs an actual copy (fast, rsync-style) to the system plugin directory. VST3 symlinks DO work, but for consistency and reliability, use copies for both formats.
**Warning signs:** VST3 appears in Ableton but AU does not. `auval -a` doesn't list the plugin.

### Pitfall 3: AU 4-Character Code Requirements
**What goes wrong:** `auval` fails with "Error 4099" or the AU doesn't register properly.
**Why it happens:** AU 4-character codes have strict requirements:
- `PLUGIN_MANUFACTURER_CODE`: Must be exactly 4 characters. Must have at least one uppercase letter.
- `PLUGIN_CODE`: Must be exactly 4 characters. Must have exactly one uppercase letter (for AU compatibility).
- Both codes must be unique across all installed plugins.
- The AU type for an audio effect is `aufx` (set via `AU_MAIN_TYPE kAudioUnitType_Effect`).
**How to avoid:** Choose unique codes, verify with `auval -a` that no collision exists. Test with `auval -v aufx Ts3s MnAu` (or whatever codes are chosen).
**Warning signs:** auval reports "no matching Audio Unit found" or "Error 4099".

### Pitfall 4: CMake Configure Not Re-Run After CMakeLists.txt Changes
**What goes wrong:** Developer edits CMakeLists.txt (e.g., adds a source file or changes a compile definition) but `make` doesn't pick up the change.
**Why it happens:** The Makefile only re-runs CMake configure if the build directory doesn't exist or if CMakeLists.txt is newer. Some changes (like adding a new source file to `target_sources`) require a full reconfigure.
**How to avoid:** Make the CMakeLists.txt a prerequisite of the build sentinel file. Ninja handles this well -- it automatically re-runs CMake if CMakeLists.txt changes. The Makefile should trigger configure when CMakeLists.txt is newer than the build directory sentinel.
**Warning signs:** Build succeeds but new code isn't compiled. Linker errors about missing symbols for newly added files.

### Pitfall 5: Missing `ScopedNoDenormals` From Day One
**What goes wrong:** Not critical in Phase 1 (pass-through has no filter state), but establishing the pattern now prevents forgetting it later when DSP is added.
**Why it happens:** It's one line of code that's easy to omit when there's no actual processing.
**How to avoid:** Add `juce::ScopedNoDenormals noDenormals;` as the first line of every `processBlock()` from the very beginning.
**Warning signs:** None in Phase 1. CPU spikes on silent audio in later phases if omitted.

### Pitfall 6: Homebrew CMake vs System CMake Conflicts
**What goes wrong:** Multiple CMake installations (Homebrew, system, Xcode) cause confusion about which CMake is used and which compiler/SDK it finds.
**Why it happens:** Homebrew installs to `/opt/homebrew/bin/cmake`, system may have `/usr/local/bin/cmake`, and Xcode bundles its own.
**How to avoid:** The Makefile should use `$(shell which cmake)` and not assume a specific path. The Melatonin blog notes that Homebrew CMake + Xcode generator can cause compiler detection failures, but this doesn't affect Ninja generator.
**Warning signs:** CMake configure fails with "cannot find compiler" or uses wrong SDK.

## Code Examples

### Complete Minimal PluginProcessor.h
```cpp
// Source: JUCE AudioPlugin example + JUCE docs AudioProcessor class reference
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class ThreeSistersProcessor : public juce::AudioProcessor
{
public:
    ThreeSistersProcessor();
    ~ThreeSistersProcessor() override;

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
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThreeSistersProcessor)
};
```

### Complete Minimal PluginProcessor.cpp
```cpp
#include "PluginProcessor.h"
#include "PluginEditor.h"

ThreeSistersProcessor::ThreeSistersProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

ThreeSistersProcessor::~ThreeSistersProcessor() {}

const juce::String ThreeSistersProcessor::getName() const { return JucePlugin_Name; }
bool ThreeSistersProcessor::acceptsMidi() const { return false; }
bool ThreeSistersProcessor::producesMidi() const { return false; }
bool ThreeSistersProcessor::isMidiEffect() const { return false; }
double ThreeSistersProcessor::getTailLengthSeconds() const { return 0.0; }
int ThreeSistersProcessor::getNumPrograms() { return 1; }
int ThreeSistersProcessor::getCurrentProgram() { return 0; }
void ThreeSistersProcessor::setCurrentProgram(int) {}
const juce::String ThreeSistersProcessor::getProgramName(int) { return {}; }
void ThreeSistersProcessor::changeProgramName(int, const juce::String&) {}

void ThreeSistersProcessor::prepareToPlay(double, int)
{
    // Nothing to prepare for pass-through
}

void ThreeSistersProcessor::releaseResources() {}

bool ThreeSistersProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return true;
}

void ThreeSistersProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    // Pass-through: JUCE provides input in the same buffer as output.
    // Clear any extra output channels.
    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear(i, 0, buffer.getNumSamples());
}

bool ThreeSistersProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* ThreeSistersProcessor::createEditor()
{
    return new ThreeSistersEditor(*this);
}

void ThreeSistersProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    // No parameters to save in Phase 1
    juce::ignoreUnused(destData);
}

void ThreeSistersProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    // No parameters to restore in Phase 1
    juce::ignoreUnused(data, sizeInBytes);
}

// Plugin instantiation
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThreeSistersProcessor();
}
```

### Complete Minimal PluginEditor
```cpp
// PluginEditor.h
#pragma once
#include "PluginProcessor.h"

class ThreeSistersEditor : public juce::AudioProcessorEditor
{
public:
    explicit ThreeSistersEditor(ThreeSistersProcessor&);
    ~ThreeSistersEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    ThreeSistersProcessor& processorRef;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThreeSistersEditor)
};

// PluginEditor.cpp
#include "PluginEditor.h"

ThreeSistersEditor::ThreeSistersEditor(ThreeSistersProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p)
{
    setSize(400, 300);
}

ThreeSistersEditor::~ThreeSistersEditor() {}

void ThreeSistersEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::darkgrey);
    g.setColour(juce::Colours::white);
    g.setFont(20.0f);
    g.drawFittedText("Three Sisters", getLocalBounds(), juce::Justification::centred, 1);
}

void ThreeSistersEditor::resized() {}
```

### auval Validation Command
```bash
# List all installed audio units (verify Three Sisters appears)
auval -a | grep -i sisters

# Validate the specific plugin
# aufx = audio effect type
# Ts3s = PLUGIN_CODE
# MnAu = PLUGIN_MANUFACTURER_CODE
auval -v aufx Ts3s MnAu

# Strict validation (what pluginval runs internally)
auval -strict -v aufx Ts3s MnAu
```

### Makefile Auto-Prerequisite Pattern
```bash
# Check and install prerequisites
check-tools:
	@command -v cmake >/dev/null 2>&1 || { echo "Installing CMake..."; brew install cmake; }
	@command -v ninja >/dev/null 2>&1 || { echo "Installing Ninja..."; brew install ninja; }
	@xcode-select -p >/dev/null 2>&1 || { echo "Installing Xcode CLT..."; xcode-select --install; }

# Ensure JUCE submodule is initialized
lib/JUCE/CMakeLists.txt:
	@echo "== Initializing JUCE submodule =="
	@git submodule update --init --recursive
```

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| Projucer for project generation | CMake with `juce_add_plugin()` | JUCE 6 (2020), mature by JUCE 7 | No IDE dependency; portable build files; CI-friendly |
| `auval` standalone command | `auval` is symlink to `auvaltool` (macOS 15+) | macOS 15 | Same CLI interface, both names work |
| AU plugins auto-detected on install | Must run `killall -9 AudioComponentRegistrar` | macOS High Sierra (2017) | Required step in every install workflow |
| `JucePlugin_PreferredChannelConfigurations` | `isBusesLayoutSupported()` override | JUCE 5+ | Old macro breaks with Ninja/Makefiles generators |
| Apple `altool` for notarization | `notarytool` for notarization | macOS 13+ | Not needed for Phase 1 (local dev only) but noted for future |

**Deprecated/outdated:**
- **Projucer:** Still ships with JUCE but is legacy. CMake is the recommended path for new projects.
- **`JucePlugin_PreferredChannelConfigurations`:** Breaks with Ninja generator. Use buses API instead.
- **`altool`:** Replaced by `notarytool` for notarization workflows.

## Open Questions

1. **JUCE `PRODUCT_NAME` with spaces and AU validation**
   - What we know: JUCE's official example uses `"Audio Plugin Example"` (with spaces). The Melatonin pluginval article mentioned "No types found" errors related to plugin names, but this appears to be a JUCE scanner bug, not an auval issue.
   - What's unclear: Whether "Three Sisters" (with space) causes any issues with auval or Ableton's scanner specifically.
   - Recommendation: Proceed with "Three Sisters" as the PRODUCT_NAME. If auval fails, try without space as a debugging step. LOW risk.

2. **Ad-hoc codesigning and AU detection on current macOS**
   - What we know: JUCE automatically ad-hoc signs VST3 bundles during build. Clang auto-signs compiled binaries with ad-hoc signature. macOS requires executable code to be signed (at minimum ad-hoc).
   - What's unclear: Whether JUCE's CMake auto-signs AU bundles too, or if explicit post-build `codesign --force --sign - path/to/plugin.component` is needed. Forum discussions focus on VST3 auto-signing.
   - Recommendation: Add explicit `codesign --force --sign -` for the AU bundle in the Makefile as a post-build step. Belt and suspenders -- if JUCE already signed it, `--force` overwrites cleanly.

3. **Ninja generator + JUCE AU on macOS**
   - What we know: Ninja works for VST3. The Xcode generator is "officially recommended" by some JUCE developers. Unix Makefiles are the default. JUCE forums show developers using all three successfully.
   - What's unclear: Whether Ninja has any AU-specific issues on macOS. No explicit reports of failure found.
   - Recommendation: Use Ninja (faster, auto-parallel). If AU build fails, fall back to Unix Makefiles as the generator. The Makefile wrapper makes this a one-line change.

## Sources

### Primary (HIGH confidence)
- [JUCE CMake API documentation](https://github.com/juce-framework/JUCE/blob/master/docs/CMake%20API.md) - `juce_add_plugin()` parameters, `COPY_PLUGIN_AFTER_BUILD`, format options, CMake 3.22 minimum
- [JUCE AudioPlugin CMake example](https://github.com/juce-framework/JUCE/blob/master/examples/CMake/AudioPlugin/CMakeLists.txt) - Official minimal plugin CMakeLists.txt structure
- [JUCE 8.0.12 release](https://github.com/juce-framework/JUCE/releases/tag/8.0.12) - Confirmed latest stable release (Dec 16, 2024)
- [Pamplejuce template](https://github.com/sudara/pamplejuce) - JUCE 8 + Catch2 + CMake reference implementation with CI
- Local machine verification: Xcode CLT 26.2, Apple Clang 17.0.0, CMake 4.1.2, arm64-apple-darwin25.2.0

### Secondary (MEDIUM confidence)
- [Melatonin: How to use CMake with JUCE](https://melatonin.dev/blog/how-to-use-cmake-with-juce/) - Ninja recommendation, generator comparison, best practices
- [Melatonin: pluginval guide](https://melatonin.dev/blog/pluginval-is-a-plugin-devs-best-friend/) - auval integration, validation strictness levels, common failures
- [Moonbase: Debugging AU with auvaltool](https://moonbase.sh/articles/debugging-your-audio-unit-plugin-with-auval-aka-auvaltool/) - auval command syntax, Error 4099, AudioComponentRegistrar behavior
- [JUCE Forum: COPY_PLUGIN_AFTER_BUILD](https://forum.juce.com/t/how-to-properly-disable-juce-copy-plugin-after-build/65266) - Copy paths, per-format customization
- [JUCE Forum: Automatic ad-hoc signing](https://forum.juce.com/t/solved-plugins-automatically-signed-incorrectly-during-build-on-macos/52690) - JUCE auto-signs VST3 during build
- [Plugin Dev Notes (Oli Larkin)](https://gist.github.com/olilarkin/8f378d212b0a59944d84f9f47061d70f) - macOS plugin paths, AudioComponentRegistrar, development workflow
- [JUCE Forum: CMake generator on macOS](https://forum.juce.com/t/cmake-generator-on-macos/68199) - Generator comparison (Ninja vs Xcode vs Makefiles)

### Tertiary (LOW confidence)
- [Apple Community: AU symlink detection](https://discussions.apple.com/thread/8325279) - Symlinks broken for AU since High Sierra. Unresolved thread, no official Apple response. Confidence in the finding is MEDIUM (multiple corroborating sources) but the underlying Apple behavior is undocumented.
- [JUCE Forum: Symlinks in Mac build folders](https://forum.juce.com/t/symbolic-links-in-mac-build-folders/27883) - Projucer/Xcode symlink behavior. Relates to build folder structure, not install path.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - JUCE 8.0.12 confirmed via GitHub releases. CMake API documented in official docs. Ninja verified as working generator.
- Architecture: HIGH - Pass-through plugin is the simplest possible JUCE plugin. Pattern is well-documented in official examples, Pamplejuce, and multiple tutorials.
- Pitfalls: HIGH - AU detection issues (AudioComponentRegistrar, symlinks) verified across multiple independent sources (Apple forums, JUCE forums, Oli Larkin's dev notes). Codesigning requirements documented in JUCE forums and Apple docs.
- Build system: MEDIUM - Makefile wrapper is a standard pattern but exact implementation details (quiet output, auto-install, symlink vs copy) require testing on this specific machine.

**Research date:** 2026-03-04
**Valid until:** 2026-04-04 (stable domain -- JUCE 8 API, CMake, macOS plugin infrastructure change slowly)
