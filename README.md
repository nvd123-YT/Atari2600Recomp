# Atari 2600 Recomp

A cross-platform static recompilation framework for Atari 2600 (VCS) cartridges.

The project goal is to translate 6507 machine code into native host code while preserving the observable behavior and cycle timing of the Atari 2600 hardware. It is **not** intended to be a wrapper around an existing emulator.

## Current status

Early development. The repository is being established around a testable end-to-end vertical slice.

### Initial compatibility target
- Standard 2 KiB and 4 KiB cartridges (no bank switching)
- Atari 6507 / 6502 instruction set, including undocumented opcodes encountered by real software
- TIA video and audio, 6532 RIOT RAM/timer/I/O
- NTSC first; PAL follows
- Windows x64, macOS ARM64 and Linux x64

### Architecture
1. **Cartridge loader** — validates raw ROM images and maps the 13-bit 6507 address bus.
2. **Analyzer** — disassembles instructions, discovers control flow and identifies memory-mapped I/O.
3. **Recompiler** — emits native host code for discovered basic blocks, with a correctness-preserving fallback for dynamic or unresolved control flow.
4. **Runtime** — supplies cycle-accounted CPU state, TIA, RIOT, input, audio and video presentation.
5. **Game host** — launches generated game builds without requiring the original ROM at runtime.

## Build

The project uses CMake and C++20. SDL3 is used for cross-platform presentation and input.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

SDL3 is fetched by CMake when it is not provided by the build environment.

## ROMs

No commercial ROM images are included. Supply a ROM image that you are legally entitled to use. The first supported cartridge sizes are exactly 2048 and 4096 bytes.

## Accuracy requirements

The Atari 2600 is unusually timing-sensitive. The CPU runs at approximately 1.19 MHz and a scanline is 76 CPU cycles / 228 color clocks. TIA register writes must be timestamped against CPU execution; rendering an entire frame from a final register snapshot is not sufficient for general compatibility.

Stella is used as a behavioral reference and differential-testing oracle, not as the product runtime. See the [Stella documentation](https://stella-emu.github.io/docs/) and the [Stella Programmer's Guide](https://www.atariage.com/2600/programming/2600_101/docs/stella.html).

## License

License terms will be added before publishing distributable binaries. No third-party emulator code is copied into this repository at this stage.
