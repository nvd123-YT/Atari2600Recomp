#include "atari2600/recompiler.hpp"

#include <algorithm>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <string_view>

namespace atari2600 {
namespace {

[[nodiscard]] bool is_cartridge_address(std::uint16_t address) noexcept {
  return (address & 0x1000U) != 0;
}

[[nodiscard]] std::uint8_t read_byte(const Cartridge& cartridge,
                                     std::uint16_t address) noexcept {
  return static_cast<std::uint8_t>(cartridge.read(address));
}

[[nodiscard]] std::string hex4(std::uint16_t value) {
  std::ostringstream output;
  output << std::uppercase << std::hex << std::setfill('0') << std::setw(4) << value;
  return output.str();
}

[[nodiscard]] std::string hex2(std::uint8_t value) {
  std::ostringstream output;
  output << std::uppercase << std::hex << std::setfill('0') << std::setw(2)
         << static_cast<unsigned>(value);
  return output.str();
}

[[nodiscard]] std::string json_escape(std::string_view value) {
  std::string result;
  for (const auto ch : value) {
    switch (ch) {
      case '"': result += "\\\""; break;
      case '\\': result += "\\\\"; break;
      case '\n': result += "\\n"; break;
      case '\r': result += "\\r"; break;
      case '\t': result += "\\t"; break;
      default: result += ch; break;
    }
  }
  return result;
}

[[nodiscard]] std::string format_operand(const DecodedInstruction& instruction) {
  const auto mode = instruction.info.addressing_mode;
  const auto low = instruction.operand_low;
  const auto high = instruction.operand_high;
  const auto absolute = static_cast<std::uint16_t>(
      low | (static_cast<std::uint16_t>(high) << 8U));
  if (mode=="implied") return {};
  if (mode=="accumulator") return "A";
  if (mode=="immediate") return "#$" + hex2(low);
  if (mode=="zero-page") return "$" + hex2(low);
  if (mode=="zero-page-x") return "$" + hex2(low) + ",X";
  if (mode=="zero-page-y") return "$" + hex2(low) + ",Y";
  if (mode=="absolute") return "$" + hex4(absolute);
  if (mode=="absolute-x") return "$" + hex4(absolute) + ",X";
  if (mode=="absolute-y") return "$" + hex4(absolute) + ",Y";
  if (mode=="indirect") return "($" + hex4(absolute) + ")";
  if (mode=="indexed-indirect") return "($" + hex2(low) + ",X)";
  if (mode=="indirect-indexed") return "($" + hex2(low) + "),Y";
  if (mode=="relative") return "$" + hex4(instruction.branch_target);
  return {};
}

} // namespace

RomAnalysis RomAnalyzer::analyze(const Cartridge& cartridge,
                                 std::size_t instruction_limit) {
  RomAnalysis analysis;
  analysis.entry_point = cartridge.reset_vector;

  if (cartridge.size() != 2048 && cartridge.size() != 4096) {
    analysis.diagnostics.push_back({0,true,"Only raw 2 KiB and 4 KiB linear cartridges can currently be analyzed."});
    return analysis;
  }
  if (!is_cartridge_address(analysis.entry_point)) {
    analysis.diagnostics.push_back({analysis.entry_point,true,
        "Reset vector does not point into the cartridge address window."});
    return analysis;
  }

  std::map<std::uint16_t,DecodedInstruction> decoded;
  std::map<std::uint16_t,std::uint16_t> occupied_bytes;
  std::set<std::uint16_t> queued;
  std::set<std::uint8_t> distinct_opcodes;
  std::vector<std::uint16_t> worklist;
  const auto enqueue = [&](std::uint16_t address) {
    if (is_cartridge_address(address) && !queued.contains(address) &&
        !decoded.contains(address)) {
      queued.insert(address);
      worklist.push_back(address);
    }
  };
  enqueue(analysis.entry_point);

  while (!worklist.empty() && decoded.size() < instruction_limit) {
    auto pc = worklist.back();
    worklist.pop_back();

    while (is_cartridge_address(pc) && decoded.size() < instruction_limit) {
      if (decoded.contains(pc)) break;
      if (const auto occupied = occupied_bytes.find(pc);
          occupied != occupied_bytes.end() && occupied->second != pc) {
        analysis.diagnostics.push_back({pc,false,
            "Control flow enters operand bytes of an instruction at $" +
            hex4(occupied->second) + "; overlapping code requires dynamic handling."});
        break;
      }

      const auto opcode = read_byte(cartridge,pc);
      const auto info = Cpu6507::describe_opcode(opcode);
      if (!info.supported) {
        ++analysis.unsupported_opcode_count;
        analysis.diagnostics.push_back({pc,true,
            "Unsupported/undocumented opcode $" + hex2(opcode) +
            " reached from static control flow."});
        break;
      }

      DecodedInstruction instruction;
      instruction.address = pc;
      instruction.opcode = opcode;
      instruction.info = info;
      instruction.operand_low = info.length > 1
          ? read_byte(cartridge,static_cast<std::uint16_t>(pc+1U)) : 0;
      instruction.operand_high = info.length > 2
          ? read_byte(cartridge,static_cast<std::uint16_t>(pc+2U)) : 0;
      instruction.next_address = static_cast<std::uint16_t>(pc+info.length);

      if (info.conditional_branch) {
        const auto displacement = static_cast<std::int8_t>(instruction.operand_low);
        instruction.branch_target = static_cast<std::uint16_t>(
            instruction.next_address + displacement);
        instruction.has_branch_target = true;
      }

      for (std::uint8_t byte_index=1; byte_index<info.length; ++byte_index) {
        const auto byte_address = static_cast<std::uint16_t>(pc+byte_index);
        const auto [it,inserted] = occupied_bytes.emplace(byte_address,pc);
        if (!inserted && it->second != pc) {
          analysis.diagnostics.push_back({pc,false,
              "Instruction bytes overlap a previously discovered instruction at $" +
              hex4(it->second) + "."});
        }
      }

      decoded.emplace(pc,instruction);
      distinct_opcodes.insert(opcode);
      analysis.mnemonic_counts[std::string(info.mnemonic)]++;

      if (info.conditional_branch) {
        enqueue(instruction.branch_target);
        enqueue(instruction.next_address);
        break;
      }
      if (info.direct_jump) {
        const auto target = static_cast<std::uint16_t>(
            instruction.operand_low |
            (static_cast<std::uint16_t>(instruction.operand_high) << 8U));
        enqueue(target);
        break;
      }
      if (info.subroutine_call) {
        const auto target = static_cast<std::uint16_t>(
            instruction.operand_low |
            (static_cast<std::uint16_t>(instruction.operand_high) << 8U));
        enqueue(target);
        enqueue(instruction.next_address);
        break;
      }
      if (info.indirect_exit) {
        ++analysis.dynamic_exit_count;
        analysis.diagnostics.push_back({pc,false,
            "Dynamic control-flow exit (" + std::string(info.mnemonic) +
            "); the native dispatcher must resolve or fall back at runtime."});
        break;
      }
      pc = instruction.next_address;
    }
  }

  if (decoded.size() >= instruction_limit && !worklist.empty()) {
    analysis.reached_instruction_limit = true;
    analysis.diagnostics.push_back({0,true,
        "Static analysis reached the instruction limit; results may be incomplete."});
  }

  std::set<std::uint16_t> leaders{analysis.entry_point};
  for (const auto& [address,instruction] : decoded) {
    (void)address;
    if (instruction.info.conditional_branch) {
      leaders.insert(instruction.branch_target);
      leaders.insert(instruction.next_address);
    } else if (instruction.info.direct_jump) {
      leaders.insert(static_cast<std::uint16_t>(
          instruction.operand_low |
          (static_cast<std::uint16_t>(instruction.operand_high) << 8U)));
    } else if (instruction.info.subroutine_call) {
      leaders.insert(static_cast<std::uint16_t>(
          instruction.operand_low |
          (static_cast<std::uint16_t>(instruction.operand_high) << 8U)));
      leaders.insert(instruction.next_address);
    }
  }

  std::set<std::uint16_t> claimed;
  for (const auto leader : leaders) {
    if (!decoded.contains(leader) || claimed.contains(leader)) continue;
    StaticCodeBlock block;
    block.address = leader;
    auto pc = leader;
    while (decoded.contains(pc) && !claimed.contains(pc)) {
      const auto& instruction = decoded.at(pc);
      block.instructions.push_back(pc);
      claimed.insert(pc);
      if (instruction.info.conditional_branch || instruction.info.direct_jump ||
          instruction.info.subroutine_call || instruction.info.indirect_exit) {
        block.ends_in_control_flow = true;
        block.has_dynamic_exit = instruction.info.indirect_exit;
        break;
      }
      pc = instruction.next_address;
      if (leaders.contains(pc)) break;
    }
    if (!block.instructions.empty()) analysis.blocks.push_back(std::move(block));
  }

  for (const auto& [address,instruction] : decoded) {
    (void)instruction;
    if (claimed.contains(address)) continue;
    StaticCodeBlock block;
    block.address = address;
    block.instructions.push_back(address);
    claimed.insert(address);
    analysis.blocks.push_back(std::move(block));
  }

  analysis.instruction_count = decoded.size();
  analysis.basic_block_count = analysis.blocks.size();
  analysis.distinct_opcodes = distinct_opcodes.size();
  analysis.instructions.reserve(decoded.size());
  for (const auto& [address,instruction] : decoded) {
    (void)address;
    analysis.instructions.push_back(instruction);
  }
  std::sort(analysis.blocks.begin(),analysis.blocks.end(),
      [](const auto& left,const auto& right) { return left.address < right.address; });
  return analysis;
}

std::string RomAnalysis::to_json(const Cartridge& cartridge) const {
  std::ostringstream out;
  out << "{\n"
      << "  \"schema_version\": 1,\n"
      << "  \"rom_filename\": \"" << json_escape(cartridge.source.filename().string()) << "\",\n"
      << "  \"rom_size_bytes\": " << cartridge.size() << ",\n"
      << "  \"sha256\": \"" << cartridge.sha256 << "\",\n"
      << "  \"reset_vector\": \"$" << hex4(entry_point) << "\",\n"
      << "  \"instruction_count\": " << instruction_count << ",\n"
      << "  \"basic_block_count\": " << basic_block_count << ",\n"
      << "  \"distinct_opcodes\": " << distinct_opcodes << ",\n"
      << "  \"dynamic_exit_count\": " << dynamic_exit_count << ",\n"
      << "  \"unsupported_opcode_count\": " << unsupported_opcode_count << ",\n"
      << "  \"reached_instruction_limit\": " << (reached_instruction_limit ? "true" : "false") << ",\n"
      << "  \"mnemonics\": {";
  bool first=true;
  for (const auto& [mnemonic,count] : mnemonic_counts) {
    out << (first ? "\n" : ",\n") << "    \"" << json_escape(mnemonic)
        << "\": " << count;
    first=false;
  }
  if (!first) out << '\n';
  out << "  },\n  \"diagnostics\": [";
  for (std::size_t i=0;i<diagnostics.size();++i) {
    const auto& diagnostic=diagnostics[i];
    out << (i==0 ? "\n" : ",\n")
        << "    { \"address\": \"$" << hex4(diagnostic.address)
        << "\", \"severity\": \"" << (diagnostic.error ? "error" : "warning")
        << "\", \"message\": \"" << json_escape(diagnostic.message) << "\" }";
  }
  if (!diagnostics.empty()) out << '\n';
  out << "  ]\n}\n";
  return out.str();
}

std::string RomAnalyzer::disassemble(const Cartridge& cartridge,
                                     const RomAnalysis& analysis) {
  std::ostringstream out;
  out << "Static 6507 disassembly (reachable code only)\n"
      << "ROM SHA-256: " << cartridge.sha256 << "\n"
      << "Entry point: $" << hex4(analysis.entry_point) << "\n\n";
  for (const auto& instruction : analysis.instructions) {
    out << '$' << hex4(instruction.address) << "  "
        << hex2(instruction.opcode) << " ";
    if (instruction.info.length > 1) out << hex2(instruction.operand_low) << ' ';
    else out << "      ";
    if (instruction.info.length > 2) out << hex2(instruction.operand_high);
    else out << "  ";
    out << "  " << instruction.info.mnemonic;
    const auto operand=format_operand(instruction);
    if (!operand.empty()) out << ' ' << operand;
    out << '\n';
  }
  return out.str();
}

} // namespace atari2600
