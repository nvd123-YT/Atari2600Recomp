# Native recompilation architecture

## This project is a recompiler

The intended game deliverable is native host code generated from the cartridge program, built into an independent game project, and started through that project's own launcher.

The reference interpreter is used for bring-up and differential tests, and as a safety net in exported games. Generated native blocks remain the normal fast path; when a computed return, indirect target, or RAM-resident routine reaches an address without a generated block, the runtime executes one reference instruction and then tries native dispatch again.

## Compilation and export pipeline

1. **Identify the cartridge.** Hash the exact user-supplied image, identify its size, reset vector, mapper candidate, region hints, and expected controller requirements.
2. **Decode reachable code.** Disassemble the reset entry and reachable control flow, identify instruction boundaries, branches, calls, returns, indirect jumps, and possible overlapping/data regions.
3. **Build the control-flow graph.** Discover basic blocks and known edges. Mark uncertain exits explicitly; do not assume indirect jumps, computed returns, or self-modifying code are statically resolved.
4. **Lift and specialize instructions.** Preserve register/flag semantics, memory accesses, timing, TIA/RIOT side effects, and original ROM addresses as source locations. The first backend emits compile-time-specialized C++ instruction calls for recovered blocks.
5. **Translate blocks to native host source.** Generate a C++ PC dispatcher and a native case for each statically discovered basic block. Static branch/call targets become native dispatch edges. The generated runtime uses the reference interpreter only when the PC has no native block, then returns to native execution when possible.
6. **Build the exported game.** The exporter assembles generated code/data, the required standalone runtime, the launcher, CMake build files, tests, and reports into a self-contained source folder. The user compiles that folder into a native host executable with CMake.
7. **Handle unknown paths safely.** When execution reaches an unknown PC, the runtime executes one instruction through the reference CPU and retries native dispatch. On-demand compilation of new blocks is not implemented; unsupported instructions still report an explicit error.
8. **Test and distribute the project.** Synthetic build/startup tests exercise the generated project. Real-game compatibility still requires per-ROM gameplay validation. Users can push the exported source folder to their own repository and use its included CI workflow.

## Role of the reference harness

The interpreter/test harness has a narrow purpose:
- Exercise 6507 instruction semantics and timestamped bus behavior.
- Run synthetic tests for RAM, RIOT, TIA registers, controller inputs, raster, and audio.
- Provide reference state and traces for differential tests against generated native blocks.
- Help diagnose translation and hardware-model bugs.

It is not the primary play mode for exported games. Exported games use native blocks first and the reference stepper only for dynamic paths. Both paths must be tested against deterministic traces and real gameplay before a title can be called recompiled and playable.

## Native block/runtime boundary

The generated native runtime uses a CPU state and bus interface containing:
- CPU register and status state.
- Memory/IO reads and writes with instruction-relative timing.
- Current scanline/color-clock and peripheral deadlines.
- Branch/return/indirect-exit outcomes.
- Source-map identity (ROM address and generated function).
- Optional debug counters and trace hooks.

Runtime helpers may implement hardware operations, flag arithmetic, memory mapping, and peripheral behavior. They must not fetch and decode the next ROM opcode on every execution of a statically translated block.

## Correctness gates

A translated block is accepted only when:
- Its register/flag result matches the reference harness for the same input state.
- Its bus read/write sequence and cycle offsets match.
- Branch targets and page-cross timing match.
- TIA/RIOT/audio effects match the reference trace within documented tolerances.
- Translated source maps point to original ROM instruction addresses.

A game is not considered ready simply because static analysis succeeds, a project exports, or a generated executable launches. It must complete repeatable gameplay tests with the expected controller type, video, audio, reset behavior, and sustained operation.