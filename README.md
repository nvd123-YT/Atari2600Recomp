# Atari 2600 Recomp

A cross-platform Atari 2600 **recompilation and development suite** with separate GUI and CLI frontends sharing one core. The longer-term goal is to turn user-supplied 6507 cartridge code into native host source and a standalone game project with its own lightweight launcher that users can download, inspect, build, and publish in their own GitHub repositories.

> **Current status:** the first integrated interpreter-based test runtime includes documented 6507 instructions, a 13-bit Atari bus, RIOT RAM/timer/ports, a color-clock TIA raster, approximate two-channel TIA audio, joystick input, and four analog paddle charge inputs. The GUI has Play/Pause, Reset, Step Frame, remappable keyboard/gamepad buttons, analog stick-to-paddle mapping and locally saved control settings. The CLI runs frames headlessly and saves PPM screenshots. This remains an early testing emulator, not yet a validated or highly compatible Atari 2600 implementation. TIA fidelity, audio, paddle timing, RIOT behavior and game-specific compatibility still require reference validation. Native code generation and actual project export are not implemented.

## Start testing a ROM

Build the application as described below, then run:

    atari2600-cli info "Oink! (USA).a26"
    atari2600-cli run "Oink! (USA).a26" --frames 120 --screenshot oink.ppm

The temporary `run` command is a development-only reference harness for checking CPU/peripheral behavior; it is not a native recompiled game. The static `analyze` and `disassemble` commands are the first native-recompiler front-end tools. The GUI's reference preview is likewise for bring-up and differential testing only.

The main GUI defaults are arrow keys + Space for joystick 1 and WASD + F for joystick 2. Paddle keyboard defaults are J/L, I/K and the numeric keypad. The connected gamepad maps its D-pad and face buttons to joystick controls; its left/right analog sticks map to the four paddle channels. You can remap keyboard bindings, gamepad buttons and paddle axes. Settings are stored locally in the application's preferences directory.

The machine supports separate Atari joystick and paddle input paths. Joystick directions are read through RIOT SWCHA and fire through TIA INPT4/INPT5. Paddle values are exposed through TIA INPT0-INPT3 as charge-time inputs after the VBLANK discharge control. This first paddle model is an approximation and must be tested with real paddle games.

Use legally obtained ROM images. The initial loader accepts raw 2 KiB and 4 KiB linear cartridges only. The four initial compatibility targets are Oink!, Barnstorming, Pitfall!, and Yars' Revenge. A ROM being recognized or reaching a frame is not a compatibility certification; each title must be tested for boot stability, input, graphics, audio and sustained gameplay.

## GUI and CLI

The GUI and CLI share a single C++ core. The GUI uses SDL3 and Dear ImGui. The CLI is headless and does not require SDL3:

    atari2600-cli help
    atari2600-cli validate game.a26
    atari2600-cli hash game.a26
    atari2600-cli analyze game.a26 --json analysis.json
    atari2600-cli disassemble game.a26
    atari2600-cli recompile game.a26 --output-dir generated-src
atari2600-cli export-project game.a26 --output-dir ./exports
    atari2600-cli run game.a26 --frames 600 --screenshot frame.ppm

The initial `recompile` command generates a native C++ block dispatcher, a matching header, a C++ data array for cartridge reads, and a game-entry adapter that runs only native blocks. This is a compiler front-end milestone; it does not yet create the full standalone runtime/launcher project or guarantee that dynamic control-flow targets can all be resolved. The generated data array is derived from the supplied cartridge, so distribution rights still apply.

## Exported native game projects

The intended exporter creates a self-contained folder or ZIP with generated C++ game code, the runtime sources it requires, CMake build files, tests, reports, notices, GitHub Actions and a small standalone **game launcher**. The launcher will provide a native window, game presentation, reset/fullscreen, keyboard/gamepad input, paddle support and audio without requiring the main recompilation application. You will create and push the GitHub repository yourself; no GitHub sign-in is needed.

The reusable launcher source and its game-runtime adapter API are in `templates/launcher/`. The actual recompiler/export command remains disabled until it can produce real native code and a verified standalone runtime; the template is not itself proof of a completed export workflow.

## Build from source

Requirements: CMake 3.24+, a C++20 compiler, Git, and internet access for the first GUI configure. CMake fetches pinned SDL3 and Dear ImGui sources for the GUI build.

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release --parallel
    ctest --test-dir build -C Release --output-on-failure
    cmake --install build --prefix dist

Build only the CLI without SDL3/ImGui:

    cmake -S . -B build-cli -DATARI2600_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
    cmake --build build-cli --config Release --parallel

## Development roadmap

The next gates are exact per-game testing, cycle and TIA validation against Stella, bank-switching mapper support as required, NTSC/PAL support, save states/debugging, native basic-block generation and the standalone project exporter.

References: [Stella](https://stella-emu.github.io/) · [Stella documentation](https://stella-emu.github.io/docs/).

## ROM handling

No commercial ROM files are distributed by this repository or its releases. Generated native code and extracted game assets may themselves be copyrighted; users need distribution rights before publishing exported projects.
