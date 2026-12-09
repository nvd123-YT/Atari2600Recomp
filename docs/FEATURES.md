# Product features and roadmap

Atari 2600 Recomp is intended to be a useful **recompilation and game-development workbench**, not a GUI wrapper around an emulator. The GUI, CLI, generated projects, and test tools must all use the same versioned core.

## Product principles

- **A real native recompilation:** the main output is readable, buildable host source code and a standalone game project. An emulator-only launch is not the end goal.
- **Own your output:** export to a normal folder or ZIP, inspect every file, create a GitHub repository, and push it yourself. No account connection, cloud build service, or telemetry is required.
- **Portable results:** exported projects build without the desktop app or CLI installed.
- **Honest compatibility:** each title has a tested status, test ROM hash, hardware requirements, and known limitations. File-size recognition is never enough to call a game playable.
- **Accuracy before speed:** cycle-sensitive TIA effects must work before aggressive optimization is enabled by default.
- **ROM ownership stays with the user:** no commercial ROMs are bundled in the app, examples, CI, or releases.

## GUI and CLI

The desktop GUI includes cartridge selection, playback/frame stepping, CPU status, and controls remapping. The remapping panel supports keyboard keys, gamepad buttons and per-paddle gamepad axis assignment; bindings are saved in the user's preferences directory.

The headless CLI exposes cartridge inspection, static reachable-code analysis and disassembly. The interpreter-driven `run` command is explicitly a development-only reference harness, not the final play mode. Native C++ block generation, host compilation and standalone project export remain in progress.

## Controller hardware paths

- **Joystick games:** two digital joystick ports with up/down/left/right on RIOT SWCHA and fire on TIA INPT4/INPT5. Keyboard and gamepad D-pad/face-button mappings are configurable.
- **Paddle games:** four separate analog resistance values feed TIA INPT0-INPT3 through a capacitor-charge timing model. Gamepad left/right stick axes default to the four paddles; users can select other axes. Keyboard paddle decrease/increase bindings are available for every paddle. Fire buttons are separate per port.
- The first paddle timing implementation is approximate and requires comparison with real paddle game behavior. A future physical paddle interface is separate from keyboard/gamepad emulation.

## Native code generation and export

- **Implemented front end:** static reachable-code disassembly, direct branch/call discovery, basic-block grouping, dynamic-exit diagnostics and JSON analysis reports.
- **Implemented first pass:** C++ generation for statically discovered blocks, a PC-based native block dispatcher, and compile-time-specialized native instruction functions.
- **Still required:** a stable cycle-aware intermediate representation, on-demand native compilation for unresolved dynamic paths, source maps, full game launcher export and native-vs-reference differential tests.
- Standalone native game projects with runtime sources, reports, tests, source maps and user-owned GitHub Actions.
- A copied lightweight launcher source tree under `templates/launcher/`, with an SDL3 window, native game adapter API, keyboard and gamepad joystick/paddle input, reset/fullscreen shortcuts, and audio output.
- The first native block source generator emits five source/header files, including an embedded cartridge-data array and a game-entry adapter that uses only native block dispatch. CI now compiles the actual generated files from an original synthetic cartridge and executes the generated game adapter. The folder exporter is implemented and is available in the GUI and CLI. It copies generated sources, the standalone launcher and the runtime/build/report files into a user-owned folder. ZIP packaging remains in progress. The exported launcher has an Options window for display scaling/filtering/scanlines/fullscreen, audio mute/volume, keyboard and controller remapping, four paddle axes, reset/pause/step. Save states and rewind are honestly marked unavailable.

## Validation and testing

- Cartridge/SHA-256 regression tests, selected 6507 CPU tests, a synthetic full-frame test, joystick input tests, and analog paddle charge-time tests.
- External CPU functional tests and Stella differential traces still required.
- Four target games are Oink!, Barnstorming, Pitfall!, and Yars' Revenge. None is marked playable until real ROM testing confirms stable gameplay and correct input/audio/video behavior.
