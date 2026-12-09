# Product features and roadmap

Atari 2600 Recomp is intended to be a useful **recompilation and game-development workbench**, not a GUI wrapper around an emulator. The GUI, CLI, generated projects, and test tools must all use the same versioned core.

## Product principles

- **A real native recompilation:** the main output is readable, buildable host source code and a standalone game project. An emulator-only launch is not the end goal.
- **Own your output:** export to a normal folder or ZIP, inspect every file, create a GitHub repository, and push it yourself. No account connection, cloud build service, or telemetry is required.
- **Portable results:** exported projects build without the desktop app or CLI installed.
- **Honest compatibility:** each title has a tested status, test ROM hash, hardware requirements, and known limitations. File-size recognition is never enough to call a game playable.
- **Accuracy before speed:** cycle-sensitive TIA effects must work before aggressive optimization is enabled by default.
- **ROM ownership stays with the user:** no commercial ROMs are bundled in the app, examples, CI, or releases.

## The two frontends

### Desktop GUI

The GUI should have a workspace layout, not a single ROM picker.

| Workspace | User-facing capabilities |
|---|---|
| Library | Import folders and individual ROMs, search/filter, favorites, duplicate detection, hashes, metadata, per-game profiles, recently played/recompiled history |
| Game inspector | Cartridge format and mapper detection, size/hash/vector, region hints, ROM map, confidence-rated analysis and compatibility report |
| Recompile | Guided project setup, target platforms, optimization profile, accuracy mode, debug symbols, generated-source preview, progress, warnings, and export |
| Debugger | Pause/resume, instruction/scanline/frame stepping, PC/A/X/Y/SP/P, cycle counter, disassembly, breakpoints, conditional breakpoints, memory and TIA/RIOT register views, watchpoints, execution trace |
| Graphics | NTSC/PAL selection, aspect ratio, integer scaling, overscan, palette selection/import, CRT shader presets, scanline and phosphor options, screenshot capture |
| Audio | Separate TIA channel controls, mute, latency/buffer settings, volume, and audio diagnostics |
| Input | Keyboard/gamepad mapping, per-game controller profile, joystick/paddles/keypad support as implemented, hot-plug detection |
| Testing | Built-in compatibility checks, CPU test vectors, deterministic replay, reference trace comparisons, regression results, and performance profile |
| Project export | Choose output folder or ZIP, inspect the generated repository manifest, and get copy-ready Git commands / push instructions |

A workspace only becomes interactive when its advertised action is implemented. Planned features must not appear as working controls.

### Command-line interface

The CLI is headless and scriptable. Its eventual command surface should include:

- `info`, `validate`, `hash`, and `inspect` for cartridge metadata and preflight.
- `analyze`, `disassemble`, `symbols`, and `report` for static analysis.
- `recompile` and `export-project` for native source generation and project packaging.
- `run`, `test`, `trace`, and `benchmark` for runtime verification and automation.
- `--json` output for build systems, scripts, and other tooling.
- Batch mode for processing a folder of user-supplied ROMs.

The GUI must call the same library operations as the CLI; it must not maintain a second implementation.

## Recompiler and runtime capabilities

### Analysis and native code generation

- 6507 disassembly with undocumented-opcode identification.
- Control-flow graph and function/basic-block discovery.
- ROM and address-space map, reset/interrupt vector analysis, and memory-mapped I/O classification.
- Dynamic jump, indirect jump, code-in-data, overlapping code, and self-modifying-code detection.
- Native translation of stable basic blocks, with a correctness-preserving runtime fallback for unresolved or dynamically modified code.
- Per-block source maps back to original ROM addresses.
- Optimization profiles: debug/traceable, balanced, and performance-oriented.
- Reproducible output, deterministic symbol names, compiler version, source hash, and build configuration recorded in the manifest.
- Recompilation diagnostics that explain unsupported opcodes or uncertain control flow instead of silently generating incorrect code.

### Hardware runtime

- 6507/6502-compatible execution, cycle accounting, decimal mode and undocumented instructions as required by validated titles.
- TIA video generated at color-clock resolution; writes must take effect at the correct beam position.
- TIA two-channel audio and collision latches.
- RIOT 6532 RAM, timer, I/O, and console switches.
- Joystick, paddle, keypad, and other controller support as each interface is implemented.
- NTSC and PAL timing profiles.
- Cartridge mapper abstraction, beginning with 2 KiB and 4 KiB linear ROMs and adding bank-switching schemes only with tests.
- Save states, deterministic input recording/playback, frame advance, rewind, and reset.
- Optional compatibility fallback for execution paths that cannot safely be statically translated.

### Testing and diagnostics

- Unit tests for CPU instructions, addressing modes, flags, bus mapping, RIOT, TIA registers, and timing.
- CPU validation vectors and hand-authored hardware test ROMs.
- Deterministic trace comparison against a trusted reference such as Stella.
- Per-game smoke tests and recorded known-good test sessions.
- Regression snapshots for frame output, audio, register traces, and timing.
- Performance reports: native blocks generated, fallback frequency, hot blocks, frame time, and CPU budget.
- Compatibility labels must distinguish **file recognized**, **analysis complete**, **boots**, **playable**, and **verified**.

## Game development extras

- Import assembly source and symbols when users have them.
- Integrated 6502/6507 assembly editor and external assembler integration (with license notices and pinned versions).
- Source-to-ROM and generated-native-code navigation.
- Memory labels, symbol files, breakpoints by symbol, and annotated disassembly.
- Optional project metadata for title, publisher, year, region, controller type, and notes.
- IPS/BPS patch application as a separate, opt-in workflow with original/modified hashes.
- Per-game configuration profiles and local save-data management.

## Delivery and packaging

- Windows x64, macOS arm64/x64, and Linux x64 app packages where CI runners/toolchains support them.
- GUI and CLI included in the desktop distribution; CLI also offered separately.
- macOS app bundle and DMG, Windows executable/archive, and Linux AppImage or equivalent portable package.
- Dependencies needed at runtime bundled or statically linked; no separate SDL/ImGui install.
- Release notes, checksums, versioned third-party notices, and CI build/test provenance.
- User-generated game repositories remain separate from the tool's own source repository.

## Honest current status

The current branch adds SHA-256 cartridge identification to the existing 2 KiB/4 KiB loader. The CLI's `hash` command outputs a lowercase digest, and the GUI displays it with a copy button. The CPU, TIA, RIOT, playable game runtime, native code generator, debugger, save states, and generated-project exporter are still **not implemented**. Oink! is the only supplied test image so far; its file size and SHA-256 are recorded in `GAME_COMPATIBILITY.md`, but it has not been run.

The first required milestone is not a polished mock UI. It is an end-to-end, original test cartridge that executes, draws a frame, responds to input, and can be tested automatically. The native recompiler and generated project export follow on top of a verified hardware runtime.
