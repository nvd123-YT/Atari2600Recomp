#pragma once

#include "atari2600/cartridge.hpp"
#include "atari2600/cpu6507.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace atari2600 {

struct DecodedInstruction {
  std::uint8_t bank{};
  std::uint16_t address{};
  std::uint8_t opcode{};
  std::uint8_t operand_low{};
  std::uint8_t operand_high{};
  CpuOpcodeInfo info;
  std::uint16_t next_address{};
  std::uint16_t branch_target{};
  bool has_branch_target{false};
  bool has_bank_switch{false};
  bool dynamic_bank_switch{false};
  std::uint8_t bank_switch_to{};
};

struct StaticCodeBlock {
  std::uint8_t bank{};
  std::uint16_t address{};
  std::vector<std::uint16_t> instructions;
  bool ends_in_control_flow{false};
  bool has_dynamic_exit{false};
};

struct AnalysisDiagnostic {
  std::uint16_t address{};
  bool error{false};
  std::string message;
};

struct RomAnalysis;

struct NativeCompileResult {
  bool success{false};
  std::string source;
  std::string header_source;
  std::string game_data_source;
  std::string game_data_header_source;
  std::string game_entry_source;
  std::string error;
  std::size_t native_block_count{};
  std::size_t native_instruction_count{};
  std::size_t dynamic_exit_count{};
};

// Emits host C++ functions for every reachable, statically decoded block.
// Runtime PCs without a generated block return to the shared native-frame
// runner, which executes one instruction with the bundled reference CPU before
// retrying native dispatch. The interpreter still reports truly unsupported
// CPU opcodes; the analyzer therefore prunes only branches proven impossible.
class NativeRecompiler {
public:
  [[nodiscard]] static NativeCompileResult generate_cpp(
      const Cartridge& cartridge,const RomAnalysis& analysis,
      std::string_view name_space = "atari2600_generated");
};

struct RomAnalysis {
  std::uint8_t entry_bank{};
  std::uint16_t entry_point{};
  std::size_t instruction_count{};
  std::size_t basic_block_count{};
  std::size_t distinct_opcodes{};
  std::size_t dynamic_exit_count{};
  std::size_t unsupported_opcode_count{};
  bool reached_instruction_limit{false};
  std::map<std::string,std::size_t> mnemonic_counts;
  std::vector<DecodedInstruction> instructions;
  std::vector<StaticCodeBlock> blocks;
  std::vector<AnalysisDiagnostic> diagnostics;

  [[nodiscard]] std::string to_json(const Cartridge& cartridge) const;
};

// Static ROM analysis is the front end of native recompilation. It discovers
// reachable 6507 instructions and basic blocks without executing the game.
// It carries conservative N/Z flag facts through the control-flow graph and
// follows a conditional edge alone only when every incoming path proves it.
// Indirect jumps, returns and dynamic exits are reported for runtime fallback.
class RomAnalyzer {
public:
  [[nodiscard]] static RomAnalysis analyze(
      const Cartridge& cartridge,
      std::size_t instruction_limit = 65536);
  [[nodiscard]] static std::string disassemble(
      const Cartridge& cartridge, const RomAnalysis& analysis);
};

} // namespace atari2600
