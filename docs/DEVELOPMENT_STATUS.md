# Development status and release gates

## Implemented on main

- Cross-platform CMake targets for the GUI, headless CLI, shared core, and tests.
- Raw 2 KiB / 4 KiB linear cartridge loading, reset-vector extraction, and SHA-256 identification.
- CLI commands: help, info, validate, hash, and initial run command with frame and screenshot options.
- GUI cartridge picker, Play/Pause, Reset, Step Frame, CPU register display, keyboard joystick input, and SDL gamepad D-pad/fire input.
- Documented NMOS 6502 instruction interpreter used for the 6507, with instruction-relative bus events and cycle counter.
- Initial 13-bit Atari memory decoder with RIOT 128-byte RAM, port direction/latches, and timer registers.
- Initial TIA beam/raster renderer, player/missile/playfield/ball register model, collision latches, joystick fire input and color output.
- Initial two-channel TIA audio register model, approximate waveform generator, 48 kHz sample queue, and SDL playback stream.
- Fixed-rate GUI frame pacing to avoid running the emulated game faster than the intended 60 Hz presentation rate.
- Synthetic end-to-end cartridge test that executes a full frame, verifies the framebuffer changes, and checks generated audio samples.
- SHA-256 and selected CPU instruction tests.

## Known limitations

- TIA audio control modes are approximate and need reference waveform validation.
- TIA colors are approximate; object copies, HMOVE, blanking, VSYNC, collision timing and other edge cases need reference validation.
- RIOT ports/timer behavior is an initial implementation and needs hardware trace validation.
- No NTSC/PAL auto-detection or PAL timing; current frame scheduler is fixed at 262 lines.
- Undocumented opcodes are reported as unsupported; no bank-switched cartridge mappers.
- No external 6502 functional suite or Stella differential test has been run against this implementation.
- No analog paddle/keypad implementation; keyboard and SDL gamepad joystick input are supported.
- Native code generation, standalone generated-game exporter, advanced debugger, save states, rewind and release packaging are not implemented.

## Game targets

Oink!, Barnstorming, Pitfall!, and Yars' Revenge are test targets, not certified compatible. Oink! is a 4,096-byte user-supplied image and its SHA-256 is recorded in GAME_COMPATIBILITY.md. It has not yet passed an actual game session in this repository.

## Next validation sequence

1. Compile all platforms and pass synthetic CPU, system bus, frame and audio tests.
2. Run the supplied Oink ROM and record first unsupported opcode, reset behavior, frame output, controller and audio limitations.
3. Add undocumented instructions as demanded by the actual game ROMs and verify timing.
4. Compare CPU traces, TIA frame output, audio samples and register timing against Stella.
5. Validate Barnstorming, Pitfall!, and Yars' Revenge against their exact user-supplied ROM hashes and mapper types.
6. Improve NTSC/PAL timing, object priority and playfield edge cases.
7. Add native basic-block recompilation and a self-contained game project exporter once the interpreter/runtime behavior is stable.

No game should be marked playable or verified solely because it loads, advances one frame, or produces a screenshot.
