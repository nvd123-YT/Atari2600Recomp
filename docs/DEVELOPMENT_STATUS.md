# Development status and release gates

## Implemented on main

- Cross-platform CMake targets for the GUI, headless CLI, shared core, and tests.
- Raw 2 KiB / 4 KiB linear cartridge loading, reset-vector extraction, and SHA-256 identification.
- CLI commands: help, info, validate, hash, and initial run command with frame and screenshot options.
- GUI cartridge picker, Play/Pause, Reset, Step Frame, CPU register display, controls remapping panel, local control preferences, keyboard input and SDL gamepad button/axis input.
- Keyboard bindings for both joystick ports and four keyboard-adjustable paddles; gamepad button bindings for both joystick ports; configurable gamepad axis selection for four paddles.
- Distinct digital joystick path through RIOT SWCHA and TIA fire inputs; analog paddle path through TIA INPT0-INPT3 charge-time behavior plus paddle fire.
- Documented NMOS 6502 instruction metadata and reference interpreter used for 6507 bring-up, with instruction-relative bus events and cycle counter.
- Static reachable-code analysis, disassembly, basic-block grouping, mnemonic/opcode coverage, indirect/dynamic exit diagnostics and JSON reports.
- First native C++ code generator: emits a dispatcher and compile-time-specialized native instruction calls for every statically discovered block.
- Native-only frame execution API: it dispatches generated native blocks and fails closed on a missing block; it never calls the interpreter instruction stepper.
- CLI `recompile <rom> --output-dir <folder>` emits the native dispatcher source/header, cartridge data source/header, and a game-entry adapter for the standalone launcher.
- CI end-to-end native project check: creates an original synthetic cartridge, invokes the real CLI generator, compiles the five emitted files, instantiates the generated `recomp::Game` and runs native frames.
- Initial 13-bit Atari memory decoder with RIOT 128-byte RAM, port direction/latches, and timer registers.
- Initial TIA beam/raster renderer, player/missile/playfield/ball register model, collision latches, joystick fire input and color output.
- Initial two-channel TIA audio register model, approximate waveform generator, 48 kHz sample queue, and SDL playback stream.
- Synthetic end-to-end tests for full frame rendering, TIA audio samples, joystick SWCHA input and paddle INPT0 charge timing.
- A small standalone SDL3 launcher template and a versioned generated-game adapter API in `templates/launcher/`. The exporter is not yet wired to copy/generate this template.

## Known limitations

- The current paddle capacitor timing/charge model is a starting approximation and has not yet been compared with a real paddle test ROM or Stella traces.
- TIA audio control modes and sample timing are approximate and need reference waveform validation.
- TIA colors are approximate; object copies, HMOVE, blanking, VSYNC, collision timing and other edge cases need reference validation.
- RIOT ports/timer behavior is an initial implementation and needs hardware trace validation.
- No NTSC/PAL auto-detection or PAL timing; current frame scheduler is fixed at 262 lines.
- Undocumented opcodes are reported as unsupported; no bank-switched cartridge mappers.
- No external 6502 functional suite or Stella differential test has been run against this implementation.
- No keypad or real paddle-dial hardware interface has been validated. Paddle input currently accepts gamepad axes and keyboard adjustments.
- Native source folder exporter is implemented in the shared core and wired to GUI and CLI. It assembles generated native sources/data, runtime source/header closure, SDL3 + Dear ImGui launcher, build workflow, manifest, analysis, source map, symbols CSV and compatibility reports. Existing destinations are protected from overwrite.
- Standalone launcher options include integer scaling, smooth/nearest filtering, scanlines, fullscreen, audio mute/volume, keyboard/gamepad remapping and four paddle-axis mappings. Preferences are saved per generated game.
- ZIP packaging, on-demand native compilation for unresolved/dynamic blocks, full launcher configuration/options, advanced debugger, save states, rewind and release packaging are not implemented.
- The new synthetic native-project check does not certify commercial-game compatibility.
- The generated adapter embeds cartridge read-data as a C++ array (not a separate .a26 file); this remains potentially copyrighted material.
- Exported runtime is now separated from the workbench interpreter: it includes `cpu_state.hpp` but excludes `cpu6507.hpp` and `cpu6507.cpp`. The reference stepping path is in a separate `machine_reference.cpp` compiled only into the main workbench.
- The first code generator only covers statically discovered documented opcodes; generated Oink! code has not yet passed a host compiler or gameplay test.
- The reference interpreter is a development test oracle only and is not the intended exported game execution model.

## Game targets

Oink!, Barnstorming, Pitfall!, and Yars' Revenge are test targets, not certified compatible. Oink! is a 4,096-byte user-supplied image and its SHA-256 is recorded in GAME_COMPATIBILITY.md. It has not yet passed an actual sustained game session in this repository.

## Next validation sequence

1. Run Oink! and record startup, unsupported opcode, raster, sound and input behavior.
2. Compare CPU, RIOT and TIA timing against known-good reference tests and Stella.
3. Test one joystick game and one paddle game with their exact ROM hashes; validate all four paddle channels and fire inputs.
4. Add undocumented instructions and mapper support as demanded by the actual four ROMs.
5. Improve NTSC/PAL timing, TIA object priority and playfield edge cases.
6. Wire native basic-block recompilation to the standalone game API and copy the launcher template into real folder/ZIP exports.
7. Verify generated launcher builds and runs independently on Windows, macOS and Linux, then package the main application.

No game should be marked playable or verified solely because it loads, advances one frame, or produces a screenshot.
