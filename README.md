# Atari 2600 Recomp

A cross-platform Atari 2600 **recompilation and development suite** with separate GUI and CLI frontends sharing one core. The goal is to turn user-supplied 6507 cartridge code into native host source and a standalone game project that users can download, inspect, build, and publish in their own GitHub repositories.

> **Current status:** the first integrated interpreter-based test runtime is now in the repository: documented 6507 instructions, 13-bit Atari bus decoding, RIOT RAM/timer/ports, and an initial cycle-driven TIA raster renderer. The GUI can load a ROM, play/pause, reset, step frames, display CPU registers, and accept keyboard joystick input. The CLI can run frames headlessly and save PPM screenshots. This is an early compatibility test runtime, not yet a validated emulator or native recompilation. TIA/audio fidelity is incomplete, and undocumented opcodes/bank switching are not supported.

## Start testing a ROM

Build the application as described below, then run:

    atari2600-cli info "Oink! (USA).a26"
    atari2600-cli run "Oink! (USA).a26" --frames 120 --screenshot oink.ppm

The CLI prints frame count, cycle count, final CPU registers and reports unsupported opcodes or frame timeouts. The screenshot is a 160x262 PPM image. The GUI also supports opening a local ROM, Play/Pause, Reset, Step Frame, arrow-key joystick input, and Space/Z fire.

Use legally obtained ROM images. The initial loader accepts raw 2 KiB and 4 KiB linear cartridges only. The four initial compatibility targets are Oink!, Barnstorming, Pitfall!, and Yars' Revenge. A ROM being recognized or reaching a frame is not a compatibility certification; each title must be tested for boot stability, input, graphics, audio, and sustained gameplay.

## GUI and CLI

The GUI and CLI share a single C++ core. The GUI uses SDL3 and Dear ImGui. The CLI is headless and does not require SDL3:

    atari2600-cli help
    atari2600-cli validate game.a26
    atari2600-cli hash game.a26
    atari2600-cli run game.a26 --frames 600 --screenshot frame.ppm

## Development suite roadmap

- **Game library:** import folders, search, favorites, hashes, metadata and per-game settings.
- **Recompiler:** disassembly, control-flow analysis, native block translation, safe fallback for dynamic code, and generated source maps.
- **Project exporter:** create a normal folder or ZIP containing native game source, a standalone runtime, CMake projects, tests, notices, compatibility reports, and GitHub Actions. You create/push the repository yourself; no GitHub sign-in is required.
- **Debugger:** instruction stepping, breakpoints, registers, memory/TIA/RIOT inspection, watchpoints and traces.
- **Player features:** save states, rewind, frame advance, keyboard/gamepad mapping, screenshot capture, palettes and CRT filters.
- **Validation:** CPU test suites, timing regression tests, deterministic replay, and Stella differential traces.

Feature states are in [docs/FEATURES.md](docs/FEATURES.md), CPU and runtime limits in [docs/DEVELOPMENT_STATUS.md](docs/DEVELOPMENT_STATUS.md), and export requirements in [docs/PROJECT_EXPORT.md](docs/PROJECT_EXPORT.md).

## Build from source

Requirements: CMake 3.24+, a C++20 compiler, Git, and internet access for the first GUI configure. CMake fetches pinned SDL3 and Dear ImGui sources for the GUI build.

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release --parallel
    ctest --test-dir build -C Release --output-on-failure
    cmake --install build --prefix dist

Build only the CLI without SDL3/ImGui:

    cmake -S . -B build-cli -DATARI2600_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
    cmake --build build-cli --config Release --parallel

## Technical direction

The Atari 2600 is timing-sensitive. TIA writes affect the picture at the moving beam position, so a frame-at-a-time approximation is inadequate. CPU bus accesses carry instruction-relative timestamps; the first TIA renderer advances at color-clock granularity. The current palette and object behavior are approximations, and audio generation is not implemented yet. The next accuracy gates are comparison against CPU functional tests and Stella reference traces, then per-game validation.

References: [Stella](https://stella-emu.github.io/) · [Stella documentation](https://stella-emu.github.io/docs/).

## ROM handling

No commercial ROM files are distributed by this repository or its releases. Generated native code and extracted game assets may themselves be copyrighted; users need distribution rights before publishing exported projects.

## License

Project license and third-party dependency notices will be finalized before the first public binary release.
