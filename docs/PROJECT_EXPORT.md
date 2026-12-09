# Generated game project export

## Purpose

The export feature creates a normal, user-owned source repository for one recompiled game. It is not a ROM-copy button, a report-only ZIP, or a project that needs Atari 2600 Recomp installed to run.

The expected workflow is:

1. Import a ROM the user is legally entitled to use.
2. Analyze and recompile it successfully.
3. Review compatibility warnings, translated blocks, and unresolved paths.
4. Choose project name, output folder/ZIP, target platforms, optimization profile, debug information, and whether optional external assets should be copied.
5. Generate the project locally and inspect its file list.
6. Create an empty GitHub repository and push the exported folder using the displayed commands. The app does not need GitHub credentials or permission to create/push repositories.

The export action remains unavailable until actual native code generation and the standalone runtime are implemented. A placeholder project must never be presented as a successful recompilation. The standalone launcher is for the **native generated game**, not for launching the original ROM in an interpreter.

## Required export contents

Every exported project must be self-contained and include a lightweight game launcher:

```text
<game>-recomp/
  README.md
  LICENSE.template
  THIRD_PARTY_NOTICES.md
  recomp-manifest.json
  CMakeLists.txt
  CMakePresets.json
  .gitignore
  launcher/
    launcher_main.cpp
    CMakeLists.txt
  include/
    launcher/
      game_api.hpp
    generated/
    runtime/
  src/
    generated/
      game_entry.cpp
      game_data.cpp
      native_blocks.cpp
      block_*.cpp
    runtime/
      cpu/
      tia/
      riot/
      cartridge/
      audio/
      input/
    platform/
  tests/
    native_startup.cpp
    generated_smoke_tests.cpp
    runtime_regressions/
  reports/
    compatibility.md
    analysis.json
    symbols.csv
    source-map.json
  .github/
    workflows/
      build.yml
```

### Exported launcher

The launcher is a small native desktop entry point inspired by the convenience of a recompilation launcher, but intentionally much smaller in scope:

- A standalone executable named `game-launcher` opens the generated game without the original Atari2600Recomp GUI/CLI.
- A simple SDL3 window presents the game framebuffer with aspect-preserving scaling.
- It provides reset, fullscreen, keyboard input, SDL gamepad input, four analog paddle channels, and audio playback where those capabilities are present in the generated runtime.
- The generated runtime implements the small adapter in `include/launcher/game_api.hpp`; the factory is emitted in `src/generated/game_entry.cpp`.
- CMake builds the launcher together with the generated game and required runtime sources. It fetches a pinned SDL3 version if no suitable package is installed.
- The launcher source is copied into the exported project. It must not link back to the original tool's install directory or require the original application at runtime. The current CI test compiles generated native game files against the adapter/runtime; the directory/ZIP generator still needs to assemble the complete dependency closure into the final project.

This is a game launcher, not a second full development environment. Advanced recompilation, debugging, code analysis, and export authoring remain in the main application.

The project must include all generated game-specific native code, every runtime source file and header it needs, required generated tables/assets, build scripts, attribution/license notices, and automated tests. It must not link to source files inside the user's Atari2600Recomp installation or assume the original app is present.

## Manifest

`recomp-manifest.json` records at least:

- Manifest schema version and exporter version.
- Game title and user-editable metadata.
- Original input filename, byte count, and SHA-256.
- Cartridge mapper, region/timing profile, and controller profile (joystick, paddle, keypad, or combinations).
- Recompiler options, target architectures, and optimization level.
- Native code-generation status and fallback-path count.
- Runtime version, launcher API version, source-map format version, and test report summary.
- Whether the export includes external artwork, documentation, or the original ROM file.

The manifest is informational and must not contain authentication tokens, personal account information, or machine-specific absolute paths.

## Build targets and independence

- Generate CMake-based builds for Windows x64, macOS arm64/x64, and Linux x64 when selected.
- Include a GitHub Actions workflow that builds and tests the exported project on each selected OS.
- Include local build instructions and a simple one-command build path.
- Build artifacts must run without the original GUI/CLI and without a separately installed Atari emulator.
- Dependencies must either be included with the generated project or fetched at pinned versions with license notices.
- The export must record exact tool/runtime versions so the same source can be rebuilt later.
- The generated launcher, generated game, and runtime must be built as one standalone application target.

## ROM and copyright handling

Commercial ROMs are not included in the tool's downloads or this repository. By default, project export must not copy the original cartridge file or optional box art/manuals.

Important: leaving the raw ROM file out does not automatically make generated native code or extracted game assets free to redistribute. A generated project can still contain copyrighted game code or data. Before publishing a repository publicly, the user must have the rights needed to distribute the generated material. The UI should show this warning at export time and let the user review the included files before writing the archive.

## Export verification and acceptance criteria

A completed export feature must pass all of these checks:

1. Generate a project from a known-good, test-licensed or original test ROM.
2. Confirm all required files are present and no source path points back to the tool installation.
3. Build the generated project on a clean Windows, macOS, and Linux runner for each selected target.
4. Run its generated smoke test and a deterministic startup test.
5. Launch the exported game using only the generated launcher and verify keyboard, gamepad, paddle and audio pathways that the title supports.
6. Confirm the output works with the source GUI and CLI removed from the machine.
7. Confirm the manifest and source map match the actual compiler output.
8. Confirm a second export with identical inputs/options is reproducible apart from documented timestamps or build metadata.
9. Confirm the default export excludes the original ROM and user data.
10. Confirm the generated project can be initialized as a Git repository and pushed using ordinary Git commands.

## Planned CLI counterpart

The CLI and GUI must share the same exporter:

```sh
atari2600-cli recompile game.a26 --name "My Game"
atari2600-cli export-project build/My-Game --format directory
atari2600-cli export-project build/My-Game --format zip --output My-Game-Recomp.zip
atari2600-cli report build/My-Game --format json
```

The `export-project` command and GUI Export Native Project action create the native project folder today. ZIP output remains a later addition.
