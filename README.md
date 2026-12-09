# Atari 2600 Recomp

A cross-platform Atari 2600 development suite with separate **GUI** and **CLI** frontends sharing one core library. The long-term goal is static recompilation of 6507 game code into native host code, with a cycle-accurate Atari hardware runtime.

> **Development status:** the current build provides cartridge loading, validation, and inspection. It does not run games yet. CPU execution, TIA video/audio, RIOT timing, and native code generation remain active implementation work.

## Frontends

### GUI
Launch `atari2600-gui` (macOS installs a native `.app` bundle). The GUI provides a ROM picker, cartridge details, and the planned game library.

### CLI
```sh
atari2600-cli help
atari2600-cli validate "Oink! (USA).a26"
atari2600-cli info "Oink! (USA).a26"
```

The CLI is headless and does not require SDL. Its current commands inspect and validate cartridge images; a game execution command will be added when the CPU/TIA runtime is ready.

## Build from source

Requirements: CMake 3.24+, a C++20 compiler, Git, and internet access on the first configure. CMake fetches pinned SDL3 and Dear ImGui sources for the GUI build.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
cmake --install build --prefix dist
```

Build only the CLI (no SDL3 or GUI dependencies):
```sh
cmake -S . -B build-cli -DATARI2600_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-cli --config Release --parallel
```

Linux source builds need the SDL3 development dependencies for X11/Wayland, audio, and graphics. The GitHub Actions workflows install these automatically.

## Bundled releases

Tagged releases are intended to publish self-contained packages for Windows, macOS, and Linux. SDL3 is statically linked in the GUI build; Dear ImGui is compiled into the GUI. The CLI has no SDL dependency. No separate emulator or developer tool installation should be required to run a release package.

## Initial game targets

The first compatibility targets are:
- Oink!
- Barnstorming
- Pitfall!
- Yars' Revenge

The uploaded Oink! image was inspected as a 4,096-byte raw cartridge. The other titles will be validated against their actual user-supplied ROM images before being marked compatible. No commercial ROM images are stored in this repository or included in releases.

## Architecture and accuracy

1. **Cartridge loader** — validates raw 2 KiB and 4 KiB images and maps the 13-bit 6507 address bus.
2. **Analyzer** — disassembles instructions, discovers control flow, and identifies memory-mapped I/O.
3. **Recompiler** — translates reachable 6507 basic blocks to native host code, with safe handling for dynamic control flow.
4. **Runtime** — cycle-accounted 6507 CPU, TIA video/audio, RIOT RAM/timer/I/O, controllers, and console switches.
5. **Frontends** — GUI and CLI use the same core and generated-game format.

The Atari 2600 is unusually timing-sensitive: TIA writes happen while the television image is being drawn. A frame-at-a-time approximation is not sufficient for games that use mid-scanline effects. Stella is a behavioral reference and differential-testing oracle, not the intended product runtime.

References: [Stella](https://stella-emu.github.io/) · [Stella documentation](https://stella-emu.github.io/docs/) · [Atari 2600 hardware overview](https://en.wikipedia.org/wiki/Atari_2600_hardware).

## ROM handling

Use only ROM images you are legally entitled to use. Supported initial raw image sizes are exactly 2,048 and 4,096 bytes. Bank-switched cartridges and cartridge coprocessors are not supported by the current loader/runtime.

## License

A project license and third-party dependency notices will be finalized before the first public binary release.
