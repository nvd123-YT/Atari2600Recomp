# Native recompilation architecture

## This project is a recompiler

The product is **not an Atari 2600 emulator**. The intended game deliverable is native host code generated from the cartridge program, built into an independent game project, and started through that project's own launcher.

The current 6507 interpreter and TIA/RIOT test harness are development-only reference tools. The native game runtime uses a separate CPU state/bus interface and does not include or link the interpreter. They let us exercise bus behavior and compare instruction/timing results while the native recompiler is being built. They are not the release path and must not be copied into exported projects as the primary way to execute the game.

## Compilation pipeline

1. **Identify the cartridge.** Hash the exact user-supplied image, identify its size, vectors, mapper candidate, region hints and controller requirements.
2. **Decode reachable code.** Disassemble the reset entry and reachable control flow, identify instruction boundaries, branches, calls, returns, indirect jumps and possible overlapping/data regions.
3. **Build the control-flow graph.** Discover basic blocks and known edges. Mark uncertain exits explicitly; never assume indirect jumps or self-modifying code are statically resolved.
4. **Lift to a stable intermediate representation.** Preserve register/flag semantics, memory accesses, cycle ordering, TIA/RIOT side effects and original ROM addresses as source locations. A first block compiler now emits specialized C++ calls directly from the decoded instruction table; this is an initial backend, not yet the final optimized IR.
5. **Translate blocks to native host source.** The first backend emits a C++ PC dispatcher and one C++ block case per statically discovered basic block. Each instruction calls a compile-time-specialized C++ implementation, not a per-opcode ROM interpreter. Static branch and call targets become native control flow or dispatch edges; the ROM byte stream is not interpreted in the exported game loop.
6. **Compile the generated project.** Use the host compiler to turn generated C++ plus the standalone platform/hardware runtime into a native executable for the selected platform.
7. **Resolve dynamic paths natively.** When runtime control reaches an unresolved target or modified code region, analyze and compile that block on demand into a native code cache. If a path cannot be compiled safely, report it as unsupported rather than silently falling back to a ROM interpreter.
8. **Package a standalone game.** Export generated code, required runtime sources, build scripts, tests, reports and the small game launcher. The output must work without the recompilation workbench or original ROM file.

## Role of the reference harness

The interpreter/test harness has a narrow purpose:
- exercise the 6507 instruction semantics and timestamped bus contract;
- run synthetic tests for RAM, RIOT, TIA registers, controller inputs, raster and audio;
- provide reference state and traces for differential tests against generated native blocks;
- help diagnose translation bugs.

It is not the intended play mode in releases. The native code path must be tested against the same deterministic traces before a game can be called recompiled/playable.

## Native block/runtime boundary

The recompiler and generated runtime need a versioned block ABI containing:
- CPU register and status state;
- memory/IO reads and writes with instruction-relative timing;
- current scanline/color-clock and peripheral deadlines;
- branch/return/indirect-exit outcomes;
- source-map identity (ROM address and generated function);
- optional debug counters and trace hooks.

Runtime helpers may implement common hardware operations, flag arithmetic, memory mapping and peripheral behavior. They must not fetch and decode the next ROM opcode on every execution of a statically translated block.

## Correctness gates

A translated block is accepted only when:
- its register/flag result matches the reference harness for the same input state;
- its bus read/write sequence and cycle offsets match;
- branch targets and page-cross timing match;
- TIA/RIOT/audio effects match the reference trace within documented tolerances;
- translated source maps point to the original ROM instruction addresses.

A game is not considered ready simply because static analysis succeeds or a generated executable launches. It must complete repeatable gameplay tests with the expected controller type, video, audio and save behavior.
