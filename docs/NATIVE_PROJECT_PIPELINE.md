# Native generated-project pipeline status

## Implemented compiler outputs

For supported raw 2 KiB/4 KiB linear, 8 KiB F8, and 16 KiB F6 cartridges whose static analysis covers the reachable documented instructions and statically discovered bank transitions, the native generator emits:

- native_blocks.cpp: a bank-and-PC-addressed dispatcher containing a case for each statically recovered basic block. F8/F6 hotspot instructions end their block so execution resumes in the newly selected bank. Each instruction calls a compile-time-specialized native C++ implementation.
- native_blocks.hpp: the dispatcher declaration.
- native_game_data.cpp and native_game_data.hpp: size, reset-vector, and SHA-256 identity metadata only. The raw ROM is loaded from a user-selected file at launch and validated before the machine is made runnable.
- native_game_entry.cpp: the generated standalone-game adapter. It forwards joystick, paddle, console switches, native frame execution, video, audio, and errors.

Generate only the native code/data files with:

~~~sh
atari2600-cli analyze game.a26 --json analysis.json
atari2600-cli recompile game.a26 --output-dir generated-src
~~~

For the complete standalone source project, including its launcher and build system, use:

~~~sh
atari2600-cli export-project game.a26 --output-dir ./exports
~~~

The GUI provides the same export through **Export Native Project**. See [Project export](PROJECT_EXPORT.md) and [Building exported games](BUILDING_EXPORTED_GAMES.md).

## Native runtime semantics

Generated blocks execute native-specialized instruction functions from the generated runtime. The game-entry adapter calls a hybrid frame runner: it uses the compiled dispatcher whenever the PC matches a generated block, and steps one reference-CPU instruction when control flow reaches an unresolved target. This supports dynamic RTS/indirect returns and code executed from RIOT RAM; once execution returns to a known block, native dispatch resumes.

The runtime does not JIT-compile new native blocks. Instead, it interprets only unresolved instructions and rechecks the native dispatcher after each one. Unsupported opcodes and frame execution limits still produce explicit errors. Direct branches, known calls, and statically discovered basic blocks remain native.

## Exported project contents

The GUI and CLI exporter assemble a standalone source folder containing:

- Generated native game blocks, ROM identity metadata, and a game-entry adapter that loads the matching user-supplied cartridge.
- The runtime source/header closure required by the generated game.
- A small SDL3 desktop launcher and game adapter API.
- Root CMake build files and pinned SDL3/ImGui dependency declarations.
- A native startup test.
- A manifest, analysis report, compatibility report, source map, symbols CSV, and third-party notices.
- A per-game README with build and launch instructions.
- A GitHub Actions workflow for building/testing the exported project on Linux, macOS, and Windows.

The export is a source folder, not a prebuilt executable or ZIP archive. Build it from the exported folder using CMake 3.24+, a C++20 toolchain, Git, and internet access for first-time dependency fetching when needed:

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

Run the result with **./build/game-launcher** on Linux, open **build/game-launcher.app** on macOS, or run **build/Release/game-launcher.exe** on Windows with the standard Visual Studio generator.

## Shared launcher capabilities

The exported launcher also provides input-session recording/replay, BMP screenshots, slow motion and fast-forward, a performance/RIOT-input overlay, a live controller tester, deadzone and paddle-direction calibration, focus-loss pause, and per-game preferences/playtime. These are included in each generated project alongside the core reset, mode, pause, frame-step, display, audio, and remapping controls.

## Automated acceptance tests

CI creates an original synthetic cartridge, invokes the real CLI generator/exporter, compiles the generated native game and standalone launcher, instantiates the generated game adapter, and runs the startup test. The test checks that native frames execute, video pixels are returned, and joystick/paddle input APIs can be called.

This exercises the actual emitted project rather than a hand-written copy of the dispatcher. It verifies the build/startup path, not the compatibility of a commercial ROM.

## Still required before real game certification

- Improve static discovery and validate dynamic, computed, overlapping, and data-dependent control-flow paths. The reference fallback handles unresolved targets, but those paths are slower and still need real-game testing.
- Validate CPU flags, bus timing, and TIA/RIOT/audio side effects against trusted reference tests and traces.
- Add other cartridge mapper families only with verified hotspots, RAM/EEPROM behavior, and native-analysis transitions; file size alone does not identify every Atari cartridge board. Add undocumented instructions as demanded by target ROMs.
- Validate NTSC/PAL timing, graphics, audio, and exact joystick/paddle behavior for real games.
- Run repeatable real gameplay tests for each user-supplied ROM, including its expected controller, reset behavior, sustained sessions, video, and audio.

A green synthetic native-project CI test proves the compiler/adapter/export build path, not commercial-game compatibility.