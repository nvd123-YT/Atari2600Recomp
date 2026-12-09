# Development status and release gates

This file separates implemented code from the intended feature roadmap.

## Implemented in the current main branch

- GUI and headless CLI application targets share the same C++ core.
- Raw 2 KiB and 4 KiB cartridge loading, size validation, reset-vector extraction, and SHA-256 identification.
- CLI cartridge commands: help, info, validate, and hash.
- GUI cartridge inspection, SHA-256 display, and copy-to-clipboard.
- NMOS 6507 interpreter for the 151 documented 6502 instruction opcodes.
- Decimal ADC/SBC, branch timing penalties, indexed page-cross handling, JMP-indirect page wrap, stack/control instructions, and a 13-bit external bus.
- Instruction-relative bus read/write timestamps and begin/end instruction hooks.
- Unit tests for SHA-256, cartridge loading, and selected CPU instruction/timing paths.

## Not implemented yet

- Atari memory decoder / system bus.
- TIA rendering, collisions, audio, and video timing.
- RIOT 6532 RAM/timer/ports.
- Joystick and console input integration.
- An executable game loop in the GUI or CLI.
- Undocumented 6502 opcode coverage.
- Full external CPU functional suite and hardware-level trace validation.
- Static code analysis, control-flow recovery, native recompilation, and runtime fallback.
- Standalone game project export (directory/ZIP).
- Debugger, breakpoints, watchpoints, save states, rewind, and other advanced UI features.

## Compatibility targets

Oink!, Barnstorming, Pitfall!, and Yars' Revenge remain targets only. The Oink! ROM is identified by its recorded size and SHA-256 but has not been executed. No title may be marked playable until it passes actual boot, input, graphics, audio, and sustained-gameplay testing.

## Next implementation sequence

1. Finish the 6507 execution contract and validate it against external functional tests.
2. Add the 13-bit Atari address decoder, RIOT and TIA, with timestamped bus operations.
3. Implement a deterministic NTSC video/audio frame loop and connect it to SDL.
4. Run an original test cartridge end-to-end; then inspect the four target ROMs for mapper and undocumented-opcode requirements.
5. Build static analysis and a native basic-block code generator that can safely fall back for dynamic or unsupported code.
6. Export native game projects with all required runtime sources, CMake files, tests, manifest, notices, and user-owned GitHub Actions workflows.
7. Expand the GUI/CLI around these working core capabilities, then package self-contained platform releases.

No entry in the "not implemented yet" section should be exposed as a working control or marketed as complete.
