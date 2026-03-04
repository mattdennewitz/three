# Phase 1: Build System and Plugin Shell - Context

**Gathered:** 2026-03-04
**Status:** Ready for planning

<domain>
## Phase Boundary

Working build toolchain that produces a silent pass-through VST3/AU plugin loadable in Ableton Live. Proves the entire compile/bundle/sign/install pipeline before any DSP complexity. No filter processing — just stereo audio pass-through.

</domain>

<decisions>
## Implementation Decisions

### Makefile UX
- `make` (no args) builds AND installs the plugin — one command from code to testable in Ableton
- Auto-install missing tools (Xcode CLT, CMake) via Homebrew if not present
- Quiet output by default — show progress stages and errors, not full compiler output
- Extra targets: `make clean`, `make validate` (auval), `make test` (Catch2)
- Debug build for `make` (fast compile), Release build for `make release` / `make install`

### Plugin Identity
- Display name: "Three Sisters" (in Ableton's plugin list)
- Plugin type: Audio Effect (appears in Audio Effects, not Instruments)
- Manufacturer name: Claude's discretion — pick something reasonable
- AU 4-char ID and VST3 GUID: Claude generates appropriate unique IDs

### Installation
- Install to system plugin folders: ~/Library/Audio/Plug-Ins/VST3/ and ~/Library/Audio/Plug-Ins/Components/
- Use symlinks for development — rebuilds are instant, no copy needed
- Ad-hoc codesigning (sign with `-` identity) for local dev — no Apple Developer account needed
- Include `make uninstall` target to remove symlinks

### JUCE Setup
- JUCE included as git submodule, pinned to version 8.0.12
- `make` handles everything from fresh clone: submodule init, CMake configure, build, install
- First-time experience: clone repo, run `make`, plugin appears in Ableton

### Claude's Discretion
- Manufacturer string and plugin IDs
- CMakeLists.txt structure and JUCE module selection
- Exact Makefile implementation details
- Pass-through audio processing implementation
- Test framework setup details

</decisions>

<specifics>
## Specific Ideas

- User explicitly wants "I don't know how this works" simplicity — `make` must handle everything
- The toolchain setup is as important as the plugin itself — user has no JUCE/CMake experience
- Plugin must work specifically in Ableton Live on macOS

</specifics>

<code_context>
## Existing Code Insights

### Reusable Assets
- None — greenfield project, no existing code

### Established Patterns
- None — first phase establishes all patterns

### Integration Points
- macOS system plugin folders (~/Library/Audio/Plug-Ins/)
- Ableton Live plugin scanner
- auval validation tool (built into macOS)

</code_context>

<deferred>
## Deferred Ideas

None — discussion stayed within phase scope

</deferred>

---

*Phase: 01-build-system-and-plugin-shell*
*Context gathered: 2026-03-04*
