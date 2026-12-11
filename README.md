# Atari 2600 Recomp

A cross-platform Atari 2600 recompilation and development suite with separate GUI and headless CLI frontends sharing one C++ core. It analyzes user-supplied 6507 cartridge code, generates native C++ for statically discovered blocks, and exports a standalone game source project with its own lightweight launcher.

> **Current status:** the project has a working GUI/CLI workflow, a reference interpreter for bring-up, a first static native-code generator, and a folder exporter that assembles the generated game, runtime, feature-rich launcher, RecompLauncher profile, build/release workflow, tests, and reports. The exported project can be built into a host-native executable with CMake. This is still experimental: generated native blocks are the fast path, while unresolved dynamic targets (including routines executed from RIOT RAM) use a reference-CPU instruction fallback. A successful build or synthetic CI test does not certify a commercial game as playable. TIA, RIOT, audio, input timing, mapper support, and title-specific compatibility continue to need validation.

## What the tool does

- Load raw 2 KiB and 4 KiB linear images plus 8 KiB F8 (2-bank) and 16 KiB F6 (4-bank) Atari 2600 ROMs (.a26, .bin, or .rom).
- Inspect metadata, identify the image with SHA-256, analyze reachable code, disassemble instructions, and produce JSON analysis.
- Generate a native C++ block dispatcher and game adapter with cartridge size, reset-vector, and SHA-256 metadata; raw cartridge bytes are not embedded.
- Export a complete standalone game source folder from either the GUI or CLI.
- Build the exported project into a native executable for the operating system on which it is compiled.

The cartridge loader and machine support the common F8 and F6 bank-switching formats. Other mapper families (including 3F, E0, and FA) are not inferred from file size and remain unsupported. The native generator rejects statically reachable unsupported opcodes or incomplete analysis. At runtime, dynamically reached addresses without generated blocks are handled by the reference CPU one instruction at a time until native dispatch can resume.

## Try the CLI

After building the tool from source, use:

~~~sh
atari2600-cli help
atari2600-cli info "game.a26"
atari2600-cli validate "game.a26"
atari2600-cli hash "game.a26"
atari2600-cli analyze "game.a26" --json analysis.json
atari2600-cli disassemble "game.a26"
atari2600-cli recompile "game.a26" --output-dir generated-src
atari2600-cli export-project "game.a26" --output-dir ./exports
atari2600-cli run "game.a26" --frames 600 --screenshot frame.ppm
~~~

The run command is an interpreter-based reference/bring-up harness for inspecting CPU and peripheral behavior. It is not the native exported game. The recompile command writes the five native source/header outputs only. The export-project command creates the complete standalone project folder, including the launcher and CMake build system.

The GUI also provides a cartridge preview, remappable controls, and an **Export Native Project** action. The preview is a development reference runtime; the exported game executes generated native C++.

## Build an exported game into a native executable

Export creates a source project; it does not immediately compile a platform-specific executable. Open a terminal in the generated game folder and build it with CMake:

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

The result is a native executable for the current host:

- **Linux:** run **./build/game-launcher**.
- **macOS:** open **build/game-launcher.app**.
- **Windows:** run **build/Release/game-launcher.exe** (for the standard Visual Studio generator).

The exported CMake project uses C++20 and fetches pinned SDL3 and Dear ImGui dependencies when suitable installed packages are not available. The first configure therefore needs Git and internet access unless those dependencies are already installed. More detailed platform instructions, optional installation commands, and troubleshooting are in [Building exported games](docs/BUILDING_EXPORTED_GAMES.md).

Every exported game also gets a feature-rich launcher: remappable keyboard/gamepad/raw-joystick controls, a live controller tester and in-game joystick/paddle monitor, adjustable analog deadzone and paddle inversion, per-game settings and playtime, slow motion/fast-forward, an FPS/input diagnostics overlay, BMP screenshots, input recording/replay, brightness/contrast/saturation, palette presets, scanline and phosphor effects, turbo fire, always-visible P1/P2 difficulty switches, COLOR/B&W switch, ten manual save slots, periodic automatic resume saves, session logs, and frame rewind, ten manual save slots with BMP previews, and periodic auto-resume. The video tab provides 320 x 240 through 4K/8K windowed resolution presets and nearest-neighbour integer upscaling from 1x through 20x or automatic maximum-fit; a widescreen 16:9 dashboard preserves the game's 4:3 picture. Each export also includes a RecompLauncher profile that requests the matching user-owned ROM and exposes per-game configuration, plus a GitHub Actions workflow that builds/tests all platforms and automatically publishes versioned Linux, macOS, and Windows downloads. See [Building exported games](docs/BUILDING_EXPORTED_GAMES.md) for the controls and storage details.

A successful compile proves that the generated source and launcher build; it does not by itself prove that the selected ROM completes real gameplay. Test the generated game with its intended controller, graphics, sound, reset behavior, and sustained play. Dynamic returns and RAM-resident routines can use the reference CPU fallback; execution returns to compiled native blocks when it reaches a known block. The fallback is slower than generated code, so real-game performance and correctness still require validation.

## Main GUI and CLI build

Requirements: CMake 3.24+, a C++20 compiler, Git, and internet access for the first GUI configure if SDL3 or other pinned dependencies are not installed.

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
cmake --install build --prefix dist
~~~

Build only the headless CLI without SDL3 or Dear ImGui:

~~~sh
cmake -S . -B build-cli -DATARI2600_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-cli --config Release --parallel
~~~

## Controls in the reference GUI

The default keyboard mappings are arrow keys plus Space for joystick 1, and WASD plus F for joystick 2. Paddle keyboard controls use J/L, I/K, and the numeric keypad. The connected gamepad maps its D-pad and face buttons to joystick controls; analog stick axes can be assigned to the four paddle channels. Keyboard bindings, gamepad buttons, and paddle axes are remappable and saved locally.

The machine models joystick directions through RIOT SWCHA and fire through TIA INPT4/INPT5. Paddle values are exposed through TIA INPT0-INPT3 as charge-time inputs after VBLANK discharge control. The current paddle model is approximate and must be tested with real paddle games.

## Automatic GUI and CLI releases

The GitHub Actions release workflow builds separate GUI and CLI downloads for Linux x86_64, Apple Silicon macOS, and Windows x64. Each game project generated by the exporter also has its own release workflow, independent of the workbench release. Every push to main triggers version calculation and platform packaging; the GitHub Release is published only after the Linux, macOS, and Windows jobs succeed. Manual runs on main can select a patch, minor, or major bump, or provide an exact unused MAJOR.MINOR.PATCH version. See [Release and versioning workflow](docs/RELEASING.md).

## Game compatibility and ROM rights

Oink!, Barnstorming, Pitfall!, and Yars' Revenge are initial test targets, not certified compatible titles. A ROM being recognized, analyzed, compiled, or launched is not proof of stable gameplay. See [game compatibility status](docs/GAME_COMPATIBILITY.md).

No commercial ROM images or raw cartridge bytes are distributed by this repository, its releases, or newly exported projects. A generated launcher requires the user to select a legally obtained ROM matching the exported build's exact SHA-256 before gameplay is enabled. Generated native game code may still be copyrighted; users must have the required rights before sharing or publishing an exported project.

## Further documentation

- [Features and roadmap](docs/FEATURES.md)
- [Development status](docs/DEVELOPMENT_STATUS.md)
- [Native compilation architecture](docs/COMPILATION_ARCHITECTURE.md)
- [Native generated-project pipeline](docs/NATIVE_PROJECT_PIPELINE.md)
- [Exporting a game project](docs/PROJECT_EXPORT.md)
- [Building exported games](docs/BUILDING_EXPORTED_GAMES.md)
- [Release and versioning workflow](docs/RELEASING.md)
- [6507 CPU reference](docs/CPU6507.md)
- [Game compatibility targets](docs/GAME_COMPATIBILITY.md)

References: [Stella](https://stella-emu.github.io/) · [Stella documentation](https://stella-emu.github.io/docs/).