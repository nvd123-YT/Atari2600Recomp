# Generated game project export

## Current behavior

The exporter creates a standalone **source folder** for one user-supplied game. It does not create a prebuilt executable, a ZIP archive, or a project that requires Atari 2600 Recomp to run. After export, the user builds the game into a native executable with the CMake project included in that folder.

The exporter is available from both the GUI and CLI:

~~~sh
atari2600-cli export-project "game.a26" --output-dir ./exports
~~~

The CLI and GUI use the same exporter. The command accepts a raw 2 KiB or 4 KiB linear cartridge, an 8 KiB F8 cartridge, or a 16 KiB F6 cartridge and a parent output folder. It creates a game-named child folder, reports its location, and refuses to overwrite an existing destination. The original ROM file is not copied or embedded. The manifest and generated metadata record its size, reset vector, and SHA-256. The standalone launcher requires the user to select a matching ROM file before gameplay can start.

## GUI workflow

1. Open a legally obtained supported ROM image.
2. Choose **Export Native Project**.
3. In the **Save Native Game Project** destination dialog, choose the parent folder and confirm with **Save**. The exporter creates a game-named project folder inside that location.
4. Open the newly created game folder and follow its README to compile the native executable.

The destination is a folder chooser rather than a file picker because an export consists of many source files and subfolders. On macOS and SDL backends that support custom dialog prompts, the chooser is titled **Save Native Game Project** and its confirmation button says **Save**.

The export is enabled only when native code generation succeeds. Static analysis or export success does not mean a title is gameplay-certified.

## CLI workflow

~~~sh
atari2600-cli info "game.a26"
atari2600-cli analyze "game.a26" --json analysis.json
atari2600-cli recompile "game.a26" --output-dir generated-src
atari2600-cli export-project "game.a26" --output-dir ./exports
~~~

The recompile command is a lower-level command that writes the five native code/data and game-entry source/header files. The export-project command performs generation and assembles the complete standalone project folder, so users normally choose export-project when they want to build and run the generated game.

## Exported project structure

The exact number of generated native blocks depends on the ROM. A typical export contains:

~~~text
<game>-Recomp/
  README.md
  CMakeLists.txt
  recomp-manifest.json
  recomplauncher.json
  LICENSE.template
  THIRD_PARTY_NOTICES.md
  .gitignore
  launcher/
    launcher_main.cpp
  include/
    atari2600/
      cartridge.hpp
      cpu_state.hpp
      cpu6507.hpp
      hash.hpp
      machine.hpp
      native6507.hpp
    generated/
      native_blocks.hpp
      native_game_data.hpp
    launcher/
      game_api.hpp
  src/
    generated/
      native_blocks.cpp
      native_game_data.cpp
      game_entry.cpp
    runtime/
      cartridge.cpp
      cpu6507.cpp
      hash.cpp
      machine.cpp
      machine_reference.cpp
  tests/
    native_startup.cpp
  reports/
    analysis.json
    compatibility.md
    source-map.json
    symbols.csv
  .github/
    workflows/
      build.yml
~~~

The project includes generated native blocks and ROM identity metadata (not ROM bytes), the required runtime source/header files (including the reference CPU used for dynamic fallback), an SDL3 launcher with a ROM picker and SHA-256 validation, a game adapter, build definition, startup test, Atari recomp manifest, **RecompLauncher profile**, analysis and compatibility reports, source map, symbols CSV, third-party notices, and a per-game GitHub Actions build/release workflow.

## Build the exported game into a native executable

Exporting produces source code; it does not build the executable on the user's behalf. Requirements are CMake 3.24+, a C++20 compiler/toolchain, Git, and internet access for the first configure when pinned SDL3 and Dear ImGui dependencies are not already installed.

From a terminal opened in the exported project root, run:

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

Then start the host-native output:

- Linux: **./build/game-launcher**
- macOS: **open build/game-launcher.app**
- Windows: **build/Release/game-launcher.exe** with the standard Visual Studio generator.

To install/stage the result separately, run:

~~~sh
cmake --install build --config Release --prefix dist
~~~

This places the Linux executable at dist/bin/game-launcher, the Windows executable at dist/bin/game-launcher.exe, and the macOS application bundle at dist/game-launcher.app. See [Building exported games](BUILDING_EXPORTED_GAMES.md) for all platform steps and troubleshooting.

The generated launcher is built together with the generated game and runtime. It provides a native window, reset/fullscreen, keyboard/gamepad controls, four paddle input channels, and audio where supported. Escape opens Options; keyboard and controller settings can be remapped. The executable does not require the original workbench to be installed.

## Automated build workflow

Each exported project includes `.github/workflows/build.yml`. Push the generated folder to a game repository on `main` and it builds/tests Linux x86_64, Apple Silicon macOS, and Windows x64, then publishes a versioned GitHub Release after every platform passes. The first release is `v1.0`; later releases increment the minor number (`v1.1`, `v1.2`, and so on). Downloads include a Linux AppImage and tarball, macOS DMG and ZIP, and Windows EXE and ZIP, plus SHA-256 checksums. Pull requests run the platform builds/tests without publishing a release.

The top-level `recomplauncher.json` registers the game with RecompLauncher. It asks for the exact user-owned ROM, passes the selected file to the launcher, and redirects settings/saves/logs/screenshots into that game's RecompLauncher data folder. Its per-game settings expose output resolutions from 320 x 240 through 4K UHD (3840 x 2160) and 8K UHD (7680 x 4320), fixed integer upscaling from 1x to 20x or automatic maximum-fit, scaling/filtering, speed, color palette, audio, CRT effects, controller deadzone, rewind length, turbo fire, phosphor, diagnostics, auto-resume, and live input monitoring. The 16:9 dashboard preserves the game's correct 4:3 picture and puts live controls/status in the side area rather than stretching pixels. Windowed output uses the selected preset; fullscreen uses the monitor's active display mode. Each game export receives its own profile and project-specific release workflow.

## Player features included in every export

The generated launcher includes remappable keyboard, SDL gamepad, and raw joystick inputs; a live input tester; configurable analog deadzone; independent paddle-axis inversion; pause/resume; frame stepping; automatic pause on focus loss; fullscreen, windowed resolution presets (320 x 240 through 8K UHD), integer pixel upscaling, and display filters; volume control; and persistent per-game preferences.

Additional session features are available in Options and through shortcuts: F3 toggles diagnostics, F5/F6 record and replay inputs, F7/F8 save/load, hold F9 rewinds, F10 toggles a live joystick/paddle monitor, and F12 saves a BMP screenshot. Auto-resume writes a separate checksummed state periodically (default 60 seconds, configurable from 10 to 300 seconds) and again on exit; it restores on the next launch without overwriting the ten manual save slots. A per-game session log is written to `logs/game.log`. F2 resets, F11 toggles fullscreen, Tab pulses SELECT/MODE, and Escape opens Options. The HUD provides RESET, MODE, P1/P2 difficulty A/B switches, SAVE/LOAD, PAUSE/RESUME, and SHOT. Video effects include brightness, contrast, saturation, palette selection, scanline strength, phosphor persistence, selectable 320p-through-8K output resolution, nearest-neighbour 1x-to-20x scaling, and a widescreen 4:3-plus-dashboard layout.

Each exported game stores its own settings, playtime, screenshots, last-session.rpl, three save-state slots, and rewind buffer in its application-data location. Save states restore CPU, RAM, TIA/RIOT state, timing, input switches, and framebuffer, and are tied to the game ROM hash with an integrity checksum. Rewind uses full snapshots, defaults to two seconds, supports up to eight seconds, and is capped at 64 MiB. Replays record inputs rather than video/audio. Slow motion and fast-forward are adjustable from 0.25x to 4x; audio is muted when the speed differs from 1x.

The performance overlay reports measured game FPS, total frames, speed, SWCHA/SWCHB read counts, RESET/SELECT read counts, and current recording/replay state.

## Native-code and compatibility limits

The generator emits a PC-addressed dispatcher for statically recovered basic blocks, generated native instruction calls, cartridge identity metadata, and a game-entry adapter that loads the user's matching ROM file. The exported game uses generated native blocks as its fast path; a bundled reference-CPU stepper handles unresolved dynamic addresses one instruction at a time.

The generator does not JIT-compile unknown blocks on demand. If runtime execution reaches a program counter without a generated native block, the reference CPU executes one instruction and native dispatch is retried. This supports dynamic returns and code executed from RIOT RAM, though fallback paths are slower and still require real-game validation. Dynamic or overlapping control flow, undocumented instructions, mapper support, timing fidelity, and per-game hardware behavior remain compatibility limits.

Automated synthetic project tests verify that generated files compile, the adapter can be instantiated, frames can execute, video is returned, and supported input APIs can be called. Those tests prove the build/adapter path, not that every commercial title is playable. Real-game validation must cover boot, sustained gameplay, controller behavior, video, audio, and resets.

## Publishing and ROM rights

The exported project is a normal source folder. Users can initialize it as a Git repository and push it to a repository they own; the exporter does not sign into GitHub or create repositories.

No original ROM file or raw cartridge bytes are copied into the project. The launcher prompts for the matching user-supplied dump and checks its SHA-256 before gameplay. Generated native game code may still be copyrighted. Users must have distribution rights before publishing the project publicly.