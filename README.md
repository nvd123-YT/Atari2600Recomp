# Atari 2600 Recomp

A cross-platform Atari 2600 **recompilation and development suite** with separate GUI and CLI frontends sharing one core. The goal is to turn user-supplied 6507 cartridge code into native host source and a standalone game project that users can download, inspect, build, and publish in their own GitHub repositories.

> **Current status:** the tool can inspect and SHA-256-hash raw 2 KiB / 4 KiB cartridges. The shared core now contains a first NMOS 6507 interpreter for all documented 6502 opcodes, including decimal arithmetic, indexed-page penalties, branches, stack operations, and timestamped bus accesses. The CPU is not yet connected to TIA/RIOT hardware, so no game is playable. The native code generator and project exporter are also not implemented. See the [feature roadmap](docs/FEATURES.md), [CPU implementation notes](docs/CPU6507.md), and [compatibility tracker](docs/GAME_COMPATIBILITY.md).

## GUI and CLI

### Desktop GUI

The GUI is planned as a full development workspace: game library, cartridge inspector, static analysis, native recompiler, debugger, graphics/audio/input configuration, testing and diagnostics, and project export. The export workflow will create a local folder or ZIP containing generated C++ source, standalone runtime code, CMake files, tests, reports, license notices, and GitHub Actions workflows. You will create and push the GitHub repository yourself; no GitHub sign-in is required.

### Headless CLI

The CLI is scriptable and will expose the same core capabilities for validation, analysis, recompilation, project export, reports, testing, and benchmarking. Current commands:

    atari2600-cli help
    atari2600-cli validate "Oink! (USA).a26"
    atari2600-cli info "Oink! (USA).a26"
    atari2600-cli hash "Oink! (USA).a26"

The hash command prints only the lowercase SHA-256 digest, making it easy to use in scripts and compatibility reports. Native recompilation and play commands are not available yet.

## Product features

The feature set is designed to make this useful beyond launching old games:

- **Native game projects:** readable generated C++ with a standalone runtime, build scripts, CI, reports, and source maps.
- **Developer tools:** disassembly, control-flow graphs, symbols, instruction stepping, breakpoints, memory/register inspection, traces, and profiling.
- **Player features:** save states, rewind, frame advance, controller profiles, per-game settings, screenshots, palette options, and CRT filters.
- **Accuracy and testing:** color-clock-aware TIA, cycle-counted CPU, deterministic input replay, test ROMs, regression tests, and reference trace comparison.
- **Workflow:** batch CLI operations, JSON output, local project export, and no mandatory account/cloud connection.

Feature states are tracked in [docs/FEATURES.md](docs/FEATURES.md); project export requirements are specified in [docs/PROJECT_EXPORT.md](docs/PROJECT_EXPORT.md).

## Initial compatibility targets

- Oink!
- Barnstorming
- Pitfall!
- Yars' Revenge

The uploaded Oink! image is a 4,096-byte raw cartridge. The other games still need user-supplied images and independent validation. No commercial ROM images are committed or included in release packages.

## Build from source

Requirements: CMake 3.24+, a C++20 compiler, Git, and internet access for the first GUI configure. CMake fetches pinned SDL3 and Dear ImGui sources for the GUI build.

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release --parallel
    ctest --test-dir build -C Release --output-on-failure
    cmake --install build --prefix dist

Build only the CLI without SDL3/ImGui:

    cmake -S . -B build-cli -DATARI2600_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
    cmake --build build-cli --config Release --parallel

Tagged releases are intended to provide portable Windows, macOS, and Linux packages with runtime dependencies bundled. Package formats and release assets must be verified by CI before being described as available.

## Technical direction

The Atari 2600 is timing-sensitive: TIA register writes affect the picture as the beam moves, so a frame-at-a-time approximation is not sufficient. The current CPU sends bus accesses with instruction-relative cycle offsets; the upcoming system bus will use those timestamps to advance TIA and RIOT peripherals. After the hardware runtime is verified, stable 6507 basic blocks can be translated to native code with a safe fallback for unresolved or dynamic paths. Stella is a behavioral reference and differential-testing oracle, not the planned application runtime.

References: [Stella](https://stella-emu.github.io/) · [Stella documentation](https://stella-emu.github.io/docs/) · [Atari 2600 programming guide](https://www.atariage.com/2600/programming/2600_101/docs/stella.html).

## ROM handling

Use only ROM images you are legally entitled to use. The current loader supports exactly 2,048-byte and 4,096-byte raw images; it does not yet implement bank switching. Generated native code and extracted assets may themselves be copyrighted, so users must have distribution rights before publishing an exported project.

## License

A project license and third-party dependency notices will be finalized before the first public binary release.
