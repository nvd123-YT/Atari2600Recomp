# Native generated-project pipeline status

## Implemented compiler outputs

For an analyzed raw 2 KiB or 4 KiB linear cartridge with no statically reachable unsupported opcode, the current native generator emits:

- \`native_blocks.cpp\`: a PC-addressed dispatcher containing one case for each statically recovered basic block. Each instruction calls a compile-time-specialized C++ implementation.
- \`native_blocks.hpp\`: the dispatcher declaration.
- \`native_game_data.cpp\` and \`native_game_data.hpp\`: a C++ byte array of the cartridge image plus size, reset-vector and SHA-256 constants. The generated executable needs those bytes for ROM-addressed data reads, but does not interpret opcodes through an emulator loop.
- \`native_game_entry.cpp\`: an implementation of the standalone launcher \`recomp::Game\` adapter. It forwards joystick, paddle, console switches, native frame execution, video, audio and errors.

Run it using:

\`\`\`sh
atari2600-cli analyze game.a26 --json analysis.json
atari2600-cli recompile game.a26 --output-dir generated-src
\`\`\`

The command writes these files to the directory supplied by the user. It refuses to generate output when static analysis is incomplete, finds a reachable unsupported opcode, or does not cover all recovered instruction addresses.

## Native runtime semantics

Generated blocks execute the native-specialized instruction functions in \`include/atari2600/native6507.hpp\`. Each helper performs timestamped reads/writes through the runtime bus and updates CPU registers/flags. The game-entry adapter calls \`AtariMachine::run_native_frame\`, which invokes the compiled dispatcher directly. The reference \`Cpu6507::step\` interpreter is not used in the generated game loop.

An unknown program counter causes an explicit error. The current build does **not** yet dynamically compile a newly discovered path on demand. Direct calls, branch destinations and statically known basic-block boundaries are emitted; return paths work only when their resulting PC maps to a generated block.

## Current automated acceptance test

CI creates an original synthetic 4 KiB test cartridge, invokes the real CLI \`recompile\` command, builds all five generated files against the launcher API and shared runtime, instantiates \`recomp::create_game()\`, and runs multiple native frames. It checks that video pixels are produced, that the generated game reports no missing native blocks, and that the generated adapter accepts joystick and paddle input.

This test exercises the actual emitted source rather than a hand-written copy of the dispatcher.

## Still required before real game certification

- Run the generated code for the supplied Oink ROM and resolve any program counters that are not in the statically recovered block set.
- Add native on-demand block compilation or a statically complete analysis strategy for dynamic/overlapping control flow; do not fall back to interpreter execution.
- Validate CPU flags, bus timing and hardware side effects against trusted reference tests/traces.
- Add tested 2 KiB/4 KiB data reads, code-in-RAM detection and any mapper required by the four specific games.
- Run actual gameplay tests for each user-supplied ROM, including its correct joystick or paddle inputs, video, audio and extended sessions.
- Copy the complete runtime source/header dependency closure, this launcher and its configuration system into user-owned exported projects.
- Verify the resulting standalone launcher/package without the main workbench installed.

A green synthetic native-project CI test proves the compiler/adapter build path, not commercial-game compatibility.
