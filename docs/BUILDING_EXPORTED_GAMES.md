# Building exported games into native executables

An Atari 2600 Recomp export is a standalone **C++ source project**. Exporting writes the generated game code, the runtime files it needs, a small desktop launcher, a CMake build definition, a startup test, reports, notices, and a GitHub Actions build workflow. You then compile that folder into a native executable for your own operating system.

The original Atari 2600 Recomp GUI or CLI is not needed to build or run the exported project.

## 1. Requirements

- CMake 3.24 or newer.
- A C++20 compiler and its platform build tools.
- Git.
- Internet access for the first configure when pinned SDL3 and Dear ImGui dependencies are not already installed.

Examples of suitable native toolchains include Visual Studio 2022 on Windows, Xcode Command Line Tools on macOS, and GCC or Clang with the usual build tools on Linux. The exported CMake project uses SDL3 and Dear ImGui for its launcher. It fetches pinned versions when it cannot find a suitable installed SDL3 package.

## 2. Export the game

In the desktop application, load the ROM and choose **Export Native Project**. Select a parent folder. The exporter creates a new game-named subfolder inside it. An existing destination is never overwritten.

The equivalent CLI command is:

~~~sh
atari2600-cli export-project "game.a26" --output-dir ./exports
~~~

The command prints the full path of the generated project folder. Open a terminal in that folder before running the build commands below.

The export is a source folder, not a prebuilt executable or ZIP archive. Neither the original ROM file nor its raw bytes are included. On first launch, open the **Game ROM** tab, choose your own legally obtained .a26, .bin, or .rom file, and wait for the exact size, reset-vector, and SHA-256 checks to pass. Start Game stays disabled until the matching ROM is loaded. The selected file path is saved locally.

## 3. Configure, compile, and test

Run these commands from the exported project root:

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

What each command does:

1. CMake configures the project and obtains its pinned launcher dependencies when needed.
2. The build compiles the generated native game sources, runtime, and SDL3 desktop launcher into the game-launcher target. It also builds the startup test.
3. CTest runs the exported project's startup test.

A successful CTest run is a useful build/startup check. It is not a substitute for testing the actual title's complete gameplay.

## 4. Start the native game

After a successful build, the executable or app bundle is in the build directory:

| Host operating system | Run the generated game |
|---|---|
| Linux | **./build/game-launcher** |
| macOS | **open build/game-launcher.app** |
| Windows with the standard Visual Studio generator | **build/Release/game-launcher.exe** |

On Windows PowerShell, run:

~~~powershell
.\build\Release\game-launcher.exe
~~~

The macOS target is an application bundle. Open it with Finder or the open command. Linux and Windows produce a normal executable.

The executable is native to the host OS and architecture used for the build. Build on each target platform, or configure a suitable cross-compilation toolchain, to produce builds for other platforms.

## 5. Optional: install into a separate folder

To stage the built application separately from the build tree:

~~~sh
cmake --install build --config Release --prefix dist
~~~

The installed launcher is placed at:

- Linux: **dist/bin/game-launcher**
- Windows: **dist/bin/game-launcher.exe**
- macOS: **dist/game-launcher.app**

Open the macOS app bundle with the open command; run the Linux or Windows executable from its respective path.

## 6. What is being compiled?

The exported source project includes a PC-addressed native block dispatcher, generated native instruction calls, ROM identity metadata (size, reset vector, and SHA-256), a generated game-entry adapter, the standalone runtime, and a launcher that loads the user's matching ROM file at runtime. It uses generated blocks as the fast path; unresolved dynamic targets and routines executed from RIOT RAM use the bundled reference CPU one instruction at a time, then return to native dispatch when possible.

The launcher provides a native window, game presentation, reset and fullscreen controls, keyboard and SDL gamepad input, four paddle input channels, and audio output where supported by the generated runtime. Use Escape to open Options. The default keyboard controls are arrow keys plus Space for joystick 1 and WASD plus F for joystick 2; paddle keyboard controls are J/L, I/K, and the numeric keypad. The Options screen allows remapping.

## 7. Included player features and shortcuts

The standalone launcher provides these controls and tools:

| Shortcut | Action |
|---|---|
| Escape | Open/close the launcher Options screen |
| F2 | Reset the game |
| F3 | Toggle the performance/input diagnostics overlay |
| F5 | Start input recording, or stop and save the current recording |
| F6 | Replay the last saved input session |
| F7 | Quick-save to the selected slot |
| F8 | Load the selected save slot |
| Hold F9 | Rewind one emulated frame per tick |
| F11 | Toggle fullscreen |
| F12 | Capture a BMP screenshot |
| Tab | Pulse the Atari SELECT/MODE switch |

The in-game HUD keeps RESET, MODE, P1 difficulty A/B, P2 difficulty A/B, COLOR/B&W, SAVE, LOAD, PAUSE/RESUME, and SHOT controls visible during play. Difficulty and COLOR/B&W switches map to Atari SWCHB hardware bits and are provided by the common generated launcher for every exported title. The Options screen includes keyboard/gamepad remapping, a live joystick/paddle tester, analog deadzone, per-paddle inversion, brightness, contrast, saturation, palette presets, scanline strength, phosphor persistence, volume, slow motion/fast-forward, pause-on-focus-loss, turbo fire, playtime, input recording/replay, and screenshot capture.

Screenshots are stored as numbered BMP files in the game's application-data screenshots directory. The last input replay is stored as last-session.rpl. Three save slots are stored as save-slot-1.a26state through save-slot-3.a26state in the same per-game application-data folder. Save files are checksummed and bound to the exact ROM SHA-256; invalid, damaged, or wrong-game snapshots are rejected. A snapshot includes CPU, RAM, TIA/RIOT registers and timing, controller/switch state, and the framebuffer. Rewind stores full pre-frame snapshots in memory, defaults to two seconds, can be configured up to eight seconds, and is capped at 64 MiB. Replays store input per frame rather than video/audio; starting a replay resets the game before reapplying the recorded input sequence.

The performance overlay shows measured game FPS, speed multiplier, total frames, bus-port read counts, RESET/SELECT switch-read counts, and recording/replay state. Fast-forward/slow-motion automatically mutes audio; normal speed uses the configured audio settings. Hold F9 to rewind while playing; F7/F8 and the HUD SAVE/LOAD buttons use the selected slot. F5/F6 record and replay sessions.

## 8. Compatibility limits and troubleshooting

- A successful export means the static native generator accepted the currently analyzed code and created the source project. It does not certify the title.
- Program counters without generated blocks use the bundled reference-CPU instruction fallback. This handles dynamic returns and RIOT-RAM routines, but those paths are slower than native blocks; the runtime does not JIT-compile new blocks.
- Dynamic or overlapping control flow can still expose bugs in the reference stepper or hardware model. Undocumented opcodes and bank-switch mapper families other than F8/F6 (including 3F, E0, and FA) remain unsupported; hardware timing still limits compatibility.
- The raw loader accepts 2 KiB/4 KiB linear, 8 KiB F8, and 16 KiB F6 images. F8 switches banks at $1FF8/$1FF9; F6 switches at $1FF6-$1FF9. Other mapper types are not inferred from ROM size.
- If CMake cannot fetch dependencies, check Git and internet access or install a compatible SDL3 package and configure again.
- If the compiler or CMake is not found, install the platform's C++ build tools and CMake, then reopen the terminal so PATH changes take effect.
- If the game builds but stops at runtime, record the runtime error and test ROM hash. A compiled executable is not the same as a fully verified playable game.

The exported folder includes a GitHub Actions workflow under .github/workflows/build.yml. Push the folder to a repository you own to have that workflow build and test it on Linux, macOS, and Windows.

## ROM and distribution rights

The original ROM file and its raw bytes are not copied into the project or generated executable. The user must provide a matching ROM at launch; its SHA-256 is validated before the native game can run. Generated native game code and any other game-derived material may still be protected by copyright. Only distribute an exported project when you have the rights to share all of its generated content.