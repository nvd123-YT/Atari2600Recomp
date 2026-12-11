# Product features and roadmap

Atari 2600 Recomp is a recompilation and game-development workbench with a GUI, a headless CLI, a shared C++ core, generated native game projects, and automated tests. Exported games use generated native blocks as their fast path and the reference CPU for unresolved dynamic execution paths.

## Product principles

- **Native output:** generate readable host C++ and a standalone game project rather than shipping an emulator-only wrapper.
- **User-owned projects:** export to a normal folder, inspect the files, and create/push a GitHub repository yourself. No GitHub sign-in or cloud export service is required.
- **Independent builds:** exported projects include their launcher, runtime sources, CMake build definition, startup test, reports, and build workflow. They can be compiled without the main GUI or CLI installed.
- **Honest compatibility:** static code generation, a successful build, or one rendered frame is not enough to call a game playable.
- **ROM ownership stays with the user:** commercial ROM files are not bundled with the tool or its releases. Generated cartridge data may still be copyrighted.

## GUI and CLI

The desktop GUI supports cartridge selection, reference preview, Play/Pause, Reset, Step Frame, CPU status, and remappable keyboard/gamepad controls. Control settings are saved locally.

The headless CLI supports help, info, validate, hash, analyze with optional JSON output, disassemble, recompile, export-project, and the interpreter-based run reference harness. The run command is for development/bring-up and is not the native exported game.

## Cartridge and input support

- Raw 2 KiB and 4 KiB linear cartridges, plus 8 KiB F8 and 16 KiB F6 bank-switched cartridges (.a26, .bin, .rom).
- Two digital joystick ports using RIOT SWCHA and TIA INPT4/INPT5 fire inputs.
- Four paddle channels using TIA INPT0-INPT3 charge-time inputs.
- Keyboard and gamepad joystick controls, remappable keyboard keys and gamepad buttons, configurable gamepad paddle axes, and keyboard-adjustable paddle positions.

F8 uses hotspots $1FF8/$1FF9; F6 uses $1FF6-$1FF9. The reset bank is the last 4 KiB bank. Other bank-switching schemes (including 3F, E0, FA, and larger cartridges) are not inferred from file size and remain unsupported. The paddle timing model and hardware behavior remain approximate.

## Native code generation and export

- Static reachable-code analysis, disassembly, branch/call discovery, basic-block grouping, dynamic-exit diagnostics, and JSON analysis reports.
- Native C++ generation for statically discovered blocks, a bank-and-PC-aware native dispatcher, compile-time-specialized instruction calls, cartridge identity metadata, and a generated game-entry adapter. F8/F6 hotspot instructions terminate their blocks so execution can resume in the selected bank. Raw ROM bytes are not emitted.
- An exported-project generator shared by GUI and CLI. It writes a standalone source folder containing generated game code, required runtime sources/headers, SDL3 launcher, CMake build files, startup test, compatibility/analysis reports, source map, symbols CSV, notices, manifest, and GitHub Actions build workflow.
- The export can be built into a native host executable with CMake. The per-game README contains build and launch commands; the repository also maintains a [complete exported-game build guide](BUILDING_EXPORTED_GAMES.md).
- The standalone launcher has display scaling/filtering, scanlines, fullscreen, audio mute/volume, keyboard/controller remapping, four paddle-axis mappings, reset, pause, and frame-step controls.

## Exported-game player features

Every newly exported game starts in a ROM setup screen. Users select their own .a26, .bin, or .rom file; exact size, reset vector, and SHA-256 are checked before Start Game is enabled. The raw ROM is not included in the generated project or binary.

Every newly exported game includes the standalone launcher features below:

- **Control tools:** keyboard/gamepad remapping, raw joystick support, live two-player joystick/paddle monitor, adjustable analog deadzone, and independent paddle-axis inversion.
- **Session tools:** pause/resume, single-frame stepping, automatic pause when the game window loses focus, persistent per-game configuration, and cumulative playtime.
- **Speed and diagnostics:** adjustable 0.25x–4x slow motion/fast-forward, an FPS/frame-count overlay, and live RIOT SWCHA/SWCHB plus RESET/SELECT read counters. Audio is muted away from normal speed to avoid delayed playback.
- **Capture and replay:** BMP screenshots and input recording/replay. Recordings preserve joystick, paddle, fire, RESET, SELECT, COLOR, and both difficulty switches per frame. RecompLauncher can open the dedicated screenshot, save, and log folders.
- **Graphics:** live brightness, contrast, saturation, original/grayscale/amber/green/cool palettes, adjustable scanline strength, integer scaling, filtering, and optional phosphor persistence. These effects are launcher-side and do not alter emulated hardware or the original framebuffer.
- **Save states and rewind:** ten persistent per-game manual save slots with ROM-identity and integrity checks; hold F9 to rewind one emulated frame at a time. The in-memory rewind buffer is configurable from 1–8 seconds and bounded to 64 MiB. Optional automatic resume snapshots are refreshed every 10–300 seconds (60 seconds by default), restored at next launch, and saved again on exit without consuming a manual slot.
- **Gameplay helpers:** always-visible P1/P2 difficulty A/B switches and COLOR/B&W switch, optional turbo fire, quick save/load, frame stepping, F10 live joystick/paddle input overlay, and the existing pause/reset/mode controls.
- **Session logs:** per-game `logs/game.log` records launcher startup/shutdown, ROM validation, resets, saves, screenshots, and auto-resume activity for troubleshooting.
- **RecompLauncher integration:** every new export includes a `recomplauncher.json` profile with exact-ROM setup, data-folder isolation, save/log/screenshot actions, and configurable startup options for scaling, filtering, speed, palette, volume, CRT effects, deadzone, rewind, turbo, phosphor, diagnostics, and auto-resume.
- **Per-game releases:** each export contains its own GitHub Actions release workflow, with automatic v1.0 then minor version increments, Linux AppImage/tarball, Apple Silicon macOS DMG/ZIP, Windows x64 EXE/ZIP, tests, and SHA-256 checksums.
- **Output resolution and upscaling:** windowed presets start at 320 x 240 and reach 4K UHD (3840 x 2160) and 8K UHD (7680 x 4320). Automatic fit chooses the largest integer multiplier that fits; fixed nearest-neighbour modes range from 1x to 20x. Smooth filtering remains optional. Large windows require an appropriately capable display/GPU.
- **Widescreen dashboard:** on 16:9 displays, reserve the right-hand quarter for a live controller/session dashboard while keeping the game image at its corrected 4:3 aspect ratio; no horizontal stretching.

All of these are launcher/runtime capabilities shared by newly exported projects. Save states restore the machine snapshot (CPU, RIOT/TIA state, RAM, timing, controller/switch state, and framebuffer); they do not depend on replaying a recorded input file.

The exporter currently produces a folder, not a ZIP or a prebuilt executable. Dynamic program counters without generated blocks use the bundled reference CPU one instruction at a time; on-demand native compilation is not implemented.

## Validation and testing

The test suite includes cartridge/SHA-256 checks, CPU instruction tests, machine/TIA/RIOT tests, joystick and paddle tests, native generator tests, generated adapter tests, and exported-project build/startup verification using an original synthetic cartridge.

CI builds and tests the workbench on Linux, macOS, and Windows. Synthetic native-project tests verify that no ROM is assumed at startup, mismatched files are rejected, a matching synthetic test ROM can be loaded, and then frame execution, video output, and input APIs work. They do not certify compatibility with commercial games.

## Current limitations and roadmap

- Static analysis cannot guarantee that every computed or overlapping control-flow path is discovered.
- Undocumented NMOS opcodes and bank-switch mapper families other than F8/F6 (including 3F, E0, and FA) are unsupported.
- NTSC is the current timing profile; PAL auto-detection and PAL timing are not implemented.
- TIA colors, object priority/copies, HMOVE, blanking, collision timing, audio modes, and RIOT details need further reference validation.
- Paddle charge timing is approximate and has not been validated against all real paddle titles.
- Real-game sustained play tests are required for every compatibility claim.
- Advanced debugger/profiler tools, automatic dynamic block compilation, and ZIP export remain future work.