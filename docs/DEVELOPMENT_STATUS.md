# Development status and validation gates

This file describes the current repository implementation. It separates features that are implemented and tested synthetically from claims that require real-game validation.

## Implemented on main

- Cross-platform CMake build for the shared core, GUI, headless CLI, and test targets.
- Raw 2 KiB/4 KiB linear plus 8 KiB F8 and 16 KiB F6 cartridge loading, reset-vector extraction from the reset bank, metadata inspection, SHA-256 identification, and hotspot-driven bank switching.
- CLI commands for help, info, validate, hash, static analyze/JSON report, disassemble, native recompile, standalone project export, and the reference run harness.
- GUI cartridge picker, reference preview, Play/Pause, Reset, Step Frame, CPU state, remappable keyboard/gamepad controls, paddle mapping, and locally saved control preferences.
- Joystick and paddle input paths in the reference machine, including RIOT SWCHA, TIA INPT0-INPT5, and synthetic tests for joystick and paddle reads.
- Documented 6507/NMOS 6502 instruction metadata and a reference interpreter with instruction-relative bus events and cycle counter.
- Static reachable-code analysis, disassembly, basic-block grouping, mnemonic/opcode coverage, dynamic-exit diagnostics, and JSON reports. The analyzer tracks conservative N/Z flag facts across control-flow joins so provably impossible branch edges containing inline data are not misreported as reachable code.
- Native C++ generator: bank-and-PC-addressed block dispatcher, generated native instruction calls, cartridge identity metadata, and a game-entry adapter that loads the matching user-supplied ROM.
- Hybrid generated frame execution. Generated native blocks are the fast path; dynamic returns, indirect targets, and RAM-resident routines use a one-instruction reference-CPU fallback before native dispatch is retried.
- Shared GUI/CLI project exporter. It creates a complete game source folder with generated sources (no raw ROM bytes), required runtime sources/headers, standalone launcher with a mandatory matching-ROM picker, CMake build definition, startup test, manifest, notices, analysis/compatibility reports, source map, symbols CSV, and GitHub Actions build workflow.
- Export destination protection: an existing project folder is not overwritten.
- Exported launcher options for integer scaling, nearest/smooth filtering, brightness/contrast/saturation, palette presets, scanline strength, phosphor persistence, fullscreen, audio mute/volume, keyboard/gamepad remapping, four paddle axes, reset, pause, frame stepping, turbo fire, and per-player difficulty switches.
- Per-game save states (three disk slots with ROM identity and checksum validation) and in-memory frame rewind with a configurable history window capped at 64 MiB.
- CMake install resources for both the GUI application and headless CLI so the exporter templates/runtime files are available in installed packages.
- Automated synthetic native-project tests that invoke the real generator and exporter, compile the emitted game/launcher project, and run its startup test.
- CI builds and tests on Ubuntu 24.04, macOS 26 Apple Silicon, and Windows 2022.

- Exported-game session features: deterministic per-frame input recording/replay, BMP screenshot capture, 0.25x–4x speed control, FPS and RIOT input diagnostics, live controller tester, adjustable joystick deadzone, per-paddle inversion, focus-loss pause, and persistent playtime.
- Unit tests for the input-replay format and BMP screenshot writer are compiled into every generated game project and run by its startup/test workflow.

## Release workflow

The main repository has a separate GUI/CLI release workflow. It calculates semantic versions from existing vMAJOR.MINOR.PATCH tags, builds GUI and CLI downloads for Linux x86_64, Apple Silicon macOS, and Windows x64, generates SHA-256 checksums, and publishes only after all platform packaging jobs succeed. See [Release and versioning workflow](RELEASING.md).

## Known limitations

- The loader supports raw 2 KiB/4 KiB linear, 8 KiB F8, and 16 KiB F6 images. Other mapper families (3F, E0, FA, etc.) are unsupported.
- The native generator covers statically discovered documented opcodes. Reachable undocumented opcodes or incomplete static analysis still cause generation to be rejected; the bundled interpreter fallback does not currently implement undocumented NMOS opcodes.
- Program counters without generated blocks use the reference-CPU instruction fallback; on-demand native compilation is not implemented. These fallback paths are slower and need per-title validation.
- Static analysis may miss computed, overlapping, return, or data-dependent control-flow paths.
- The current machine profile is NTSC-only, with a fixed 262-line frame schedule. PAL auto-detection/timing is not implemented.
- TIA colors, object copies/priority, HMOVE, blanking, VSYNC edge cases, collision timing, audio control modes, and RIOT timer/port details still need validation against trusted traces and Stella.
- Paddle capacitor timing is an approximation; physical paddle hardware and keypad input have not been validated.
- Synthetic tests do not certify any specific commercial game as playable.
- Advanced debugger/profiler functionality, ZIP export, and dynamic block compilation are not implemented.

## Game targets

Oink!, Barnstorming, Pitfall!, and Yars' Revenge are the initial test targets. Their inclusion in this list is not a compatibility guarantee. See [GAME_COMPATIBILITY.md](GAME_COMPATIBILITY.md) for the current title-by-title status and test ROM record.

## Next validation sequence

1. Test each exact ROM image and record its hash, startup result, and any unsupported opcodes or native exits.
2. Compare CPU, RIOT, and TIA timing against trusted reference tests and Stella.
3. Validate joystick and paddle controls using representative titles and their expected controller types.
4. Add mapper and opcode support based on real title analysis.
5. Improve NTSC/PAL support, TIA object behavior, audio fidelity, and hardware timing.
6. Test exported executables independently on Windows, macOS, and Linux, including sustained gameplay, reset, video, audio, and controls.

Do not mark a game playable solely because it loads, analyzes, compiles, starts, advances one frame, or passes a synthetic test.