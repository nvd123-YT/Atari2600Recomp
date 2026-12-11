#include "atari2600/recompiler.hpp"

#include <algorithm>
#include <iomanip>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>

namespace atari2600 {
namespace {

[[nodiscard]] bool is_cartridge_address(std::uint16_t address) noexcept {
  return (address & 0x1000U) != 0;
}

[[nodiscard]] std::uint8_t read_byte(const Cartridge& cartridge,
                                     std::uint8_t bank,
                                     std::uint16_t address) noexcept {
  return cartridge.read_bank(bank,address);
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
  analysis.entry_point=cartridge.reset_vector;
  analysis.entry_bank=cartridge.initial_bank();

  if(cartridge.size()!=2048&&cartridge.size()!=4096&&
     cartridge.size()!=8192&&cartridge.size()!=16384) {
    analysis.diagnostics.push_back({0,true,
        "Only raw 2 KiB/4 KiB linear, 8 KiB F8, and 16 KiB F6 cartridges can currently be analyzed."});
    return analysis;
  }
  if(!is_cartridge_address(analysis.entry_point)) {
    analysis.diagnostics.push_back({analysis.entry_point,true,
        "Reset vector does not point into the cartridge address window."});
    return analysis;
  }

  using Location=std::pair<std::uint8_t,std::uint16_t>;
  struct FlagKnowledge {
    std::optional<bool> zero;
    std::optional<bool> negative;
  };
  const auto same_flags=[](const FlagKnowledge& left,const FlagKnowledge& right) {
    return left.zero==right.zero&&left.negative==right.negative;
  };
  const auto merge_flag=[](std::optional<bool>& current,
                           const std::optional<bool>& incoming) {
    if(!current.has_value()) return false;
    if(!incoming.has_value()||*current!=*incoming) {
      current.reset();
      return true;
    }
    return false;
  };

  std::map<Location,DecodedInstruction> decoded;
  std::map<Location,std::uint16_t> occupied_bytes;
  std::map<Location,FlagKnowledge> incoming_flags;
  std::map<Location,FlagKnowledge> processed_flags;
  std::set<Location> queued;
  std::set<Location> unsupported_locations;
  std::set<Location> stopped_locations;
  std::set<Location> dynamic_exit_locations;
  std::set<std::uint8_t> distinct_opcodes;
  std::vector<Location> worklist;
  const auto enqueue=[&](std::uint8_t bank,std::uint16_t address,
                         const FlagKnowledge& flags) {
    if(!is_cartridge_address(address)) return;
    if(const int hotspot_bank=cartridge.bank_for_hotspot(address);hotspot_bank>=0)
      bank=static_cast<std::uint8_t>(hotspot_bank);
    if(bank>=cartridge.bank_count()) return;
    const Location location{bank,address};
    auto [state,inserted]=incoming_flags.emplace(location,flags);
    bool changed=inserted;
    if(!inserted) {
      changed=merge_flag(state->second.zero,flags.zero)||changed;
      changed=merge_flag(state->second.negative,flags.negative)||changed;
    }
    if(changed&&!queued.contains(location)) {
      queued.insert(location);
      worklist.push_back(location);
    }
  };
  enqueue(analysis.entry_bank,analysis.entry_point,{});

  const auto preserves_nz=[](std::uint8_t opcode) {
    return opcode==0x81U||opcode==0x85U||opcode==0x8dU||
        opcode==0x91U||opcode==0x95U||opcode==0x99U||opcode==0x9dU||
        opcode==0x84U||opcode==0x8cU||opcode==0x94U||
        opcode==0x86U||opcode==0x8eU||opcode==0x96U||
        opcode==0x08U||opcode==0x48U||opcode==0x18U||opcode==0x38U||
        opcode==0x58U||opcode==0x78U||opcode==0xb8U||opcode==0xd8U||
        opcode==0xf8U||opcode==0x9aU||opcode==0xeaU||
        opcode==0x10U||opcode==0x30U||opcode==0x50U||opcode==0x70U||
        opcode==0x90U||opcode==0xb0U||opcode==0xd0U||opcode==0xf0U||
        opcode==0x20U||opcode==0x4cU||opcode==0x6cU;
  };

  const auto banked=cartridge.mapper==CartridgeMapper::F8||
                    cartridge.mapper==CartridgeMapper::F6;
  while(!worklist.empty()&&decoded.size()<instruction_limit) {
    const auto location=worklist.back();
    worklist.pop_back();
    queued.erase(location);
    const auto [bank,pc]=location;
    const auto flags=incoming_flags.at(location);
    if(const auto processed=processed_flags.find(location);
       processed!=processed_flags.end()&&same_flags(processed->second,flags))
      continue;
    processed_flags[location]=flags;
    if(unsupported_locations.contains(location)||stopped_locations.contains(location))
      continue;

    if(const auto existing=decoded.find(location);existing==decoded.end()) {
      if(const auto occupied=occupied_bytes.find(location);
         occupied!=occupied_bytes.end()&&occupied->second!=pc) {
        stopped_locations.insert(location);
        analysis.diagnostics.push_back({pc,false,
            "Control flow enters operand bytes of an instruction at $"+
            hex4(occupied->second)+" in bank "+std::to_string(bank)+"."});
        continue;
      }

      const auto opcode=read_byte(cartridge,bank,pc);
      const auto info=Cpu6507::describe_opcode(opcode);
      if(!info.supported) {
        unsupported_locations.insert(location);
        ++analysis.unsupported_opcode_count;
        analysis.diagnostics.push_back({pc,true,
            "Unsupported/undocumented opcode $"+hex2(opcode)+
            " reached from static control flow in bank "+std::to_string(bank)+"."});
        continue;
      }

      DecodedInstruction instruction;
      instruction.bank=bank;
      instruction.address=pc;
      instruction.opcode=opcode;
      instruction.info=info;
      instruction.operand_low=info.length>1
          ?read_byte(cartridge,bank,static_cast<std::uint16_t>(pc+1U)):0;
      instruction.operand_high=info.length>2
          ?read_byte(cartridge,bank,static_cast<std::uint16_t>(pc+2U)):0;
      instruction.next_address=static_cast<std::uint16_t>(pc+info.length);
      if(info.conditional_branch) {
        const auto displacement=static_cast<std::int8_t>(instruction.operand_low);
        instruction.branch_target=static_cast<std::uint16_t>(
            instruction.next_address+displacement);
        instruction.has_branch_target=true;
      }

      if(banked) {
        const auto mode=info.addressing_mode;
        if(mode=="absolute") {
          const auto effective=static_cast<std::uint16_t>(
              instruction.operand_low|
              (static_cast<std::uint16_t>(instruction.operand_high)<<8U));
          const int target_bank=cartridge.bank_for_hotspot(effective);
          if(target_bank>=0) {
            instruction.has_bank_switch=true;
            instruction.bank_switch_to=static_cast<std::uint8_t>(target_bank);
          }
        } else if(mode=="absolute-x"||mode=="absolute-y") {
          const auto base=static_cast<std::uint16_t>(
              instruction.operand_low|
              (static_cast<std::uint16_t>(instruction.operand_high)<<8U));
          if(base>=0x1f00U&&base<=0x1fffU) {
            instruction.has_bank_switch=true;
            instruction.dynamic_bank_switch=true;
          }
        }
      }

      for(std::uint8_t byte_index=1;byte_index<info.length;++byte_index) {
        const auto byte_address=static_cast<std::uint16_t>(pc+byte_index);
        const Location byte_location{bank,byte_address};
        const auto [it,inserted]=occupied_bytes.emplace(byte_location,pc);
        if(!inserted&&it->second!=pc) {
          analysis.diagnostics.push_back({pc,false,
              "Instruction bytes overlap a previously discovered instruction at $"+
              hex4(it->second)+" in bank "+std::to_string(bank)+"."});
        }
      }

      decoded.emplace(location,instruction);
      distinct_opcodes.insert(opcode);
      analysis.mnemonic_counts[std::string(info.mnemonic)]++;
    }

    const auto& instruction=decoded.at(location);
    const auto& info=instruction.info;
    FlagKnowledge next_flags=flags;

    // Loads of immediate constants prove N/Z. Stores, pushes, TXS, NOP and
    // instructions that only modify C/V/I/D preserve those two flags.
    // All other instructions are conservatively considered to obscure them.
    if((instruction.opcode==0xa9U||instruction.opcode==0xa2U||
        instruction.opcode==0xa0U)&&info.addressing_mode=="immediate") {
      next_flags.zero=instruction.operand_low==0;
      next_flags.negative=(instruction.operand_low&0x80U)!=0;
    } else if(!preserves_nz(instruction.opcode)) {
      next_flags.zero.reset();
      next_flags.negative.reset();
    }

    if(info.conditional_branch) {
      std::optional<bool> branch_taken;
      if(info.mnemonic=="BEQ"&&flags.zero.has_value())
        branch_taken=*flags.zero;
      else if(info.mnemonic=="BNE"&&flags.zero.has_value())
        branch_taken=!*flags.zero;
      else if(info.mnemonic=="BMI"&&flags.negative.has_value())
        branch_taken=*flags.negative;
      else if(info.mnemonic=="BPL"&&flags.negative.has_value())
        branch_taken=!*flags.negative;

      if(branch_taken.has_value()) {
        enqueue(bank,*branch_taken?instruction.branch_target:
                                      instruction.next_address,next_flags);
      } else {
        enqueue(bank,instruction.branch_target,next_flags);
        enqueue(bank,instruction.next_address,next_flags);
      }
      continue;
    }
    if(info.direct_jump) {
      const auto target=static_cast<std::uint16_t>(
          instruction.operand_low|
          (static_cast<std::uint16_t>(instruction.operand_high)<<8U));
      enqueue(bank,target,next_flags);
      continue;
    }
    if(info.subroutine_call) {
      const auto target=static_cast<std::uint16_t>(
          instruction.operand_low|
          (static_cast<std::uint16_t>(instruction.operand_high)<<8U));
      enqueue(bank,target,next_flags);
      // The callee may change N/Z before returning to the call continuation.
      enqueue(bank,instruction.next_address,{});
      continue;
    }
    if(info.indirect_exit) {
      if(dynamic_exit_locations.insert(location).second) {
        ++analysis.dynamic_exit_count;
        analysis.diagnostics.push_back({pc,false,
            "Dynamic control-flow exit ("+std::string(info.mnemonic)+
            "); the native dispatcher must resolve or fall back at runtime."});
      }
      continue;
    }
    if(instruction.has_bank_switch) {
      if(instruction.dynamic_bank_switch) {
        for(std::uint8_t target_bank=0;target_bank<cartridge.bank_count();++target_bank)
          enqueue(target_bank,instruction.next_address,next_flags);
      } else {
        enqueue(instruction.bank_switch_to,instruction.next_address,next_flags);
      }
      continue;
    }
    enqueue(bank,instruction.next_address,next_flags);
  }

  if(decoded.size()>=instruction_limit&&!worklist.empty()) {
    analysis.reached_instruction_limit=true;
    analysis.diagnostics.push_back({0,true,
        "Static analysis reached the instruction limit; results may be incomplete."});
  }

  std::set<Location> leaders{{analysis.entry_bank,analysis.entry_point}};
  for(const auto& [location,instruction]:decoded) {
    const auto [bank,address]=location;
    (void)address;
    if(instruction.info.conditional_branch) {
      auto branch_bank=bank;
      if(const int hotspot=cartridge.bank_for_hotspot(instruction.branch_target);hotspot>=0)
        branch_bank=static_cast<std::uint8_t>(hotspot);
      leaders.insert({branch_bank,instruction.branch_target});
      auto next_bank=bank;
      if(const int hotspot=cartridge.bank_for_hotspot(instruction.next_address);hotspot>=0)
        next_bank=static_cast<std::uint8_t>(hotspot);
      leaders.insert({next_bank,instruction.next_address});
    } else if(instruction.info.direct_jump||instruction.info.subroutine_call) {
      const auto target=static_cast<std::uint16_t>(
          instruction.operand_low|
          (static_cast<std::uint16_t>(instruction.operand_high)<<8U));
      auto target_bank=bank;
      if(const int hotspot=cartridge.bank_for_hotspot(target);hotspot>=0)
        target_bank=static_cast<std::uint8_t>(hotspot);
      leaders.insert({target_bank,target});
      if(instruction.info.subroutine_call) {
        auto next_bank=bank;
        if(const int hotspot=cartridge.bank_for_hotspot(instruction.next_address);hotspot>=0)
          next_bank=static_cast<std::uint8_t>(hotspot);
        leaders.insert({next_bank,instruction.next_address});
      }
    }
    if(instruction.has_bank_switch) {
      if(instruction.dynamic_bank_switch) {
        for(std::uint8_t target_bank=0;target_bank<cartridge.bank_count();++target_bank)
          leaders.insert({target_bank,instruction.next_address});
      } else {
        leaders.insert({instruction.bank_switch_to,instruction.next_address});
      }
    }
  }

  std::set<Location> claimed;
  for(const auto& leader:leaders) {
    if(!decoded.contains(leader)||claimed.contains(leader)) continue;
    StaticCodeBlock block;
    block.bank=leader.first;
    block.address=leader.second;
    auto pc=leader.second;
    while(decoded.contains({block.bank,pc})&&!claimed.contains({block.bank,pc})) {
      const auto& instruction=decoded.at({block.bank,pc});
      block.instructions.push_back(pc);
      claimed.insert({block.bank,pc});
      if(instruction.info.conditional_branch||instruction.info.direct_jump||
         instruction.info.subroutine_call||instruction.info.indirect_exit||
         instruction.has_bank_switch) {
        block.ends_in_control_flow=true;
        block.has_dynamic_exit=instruction.info.indirect_exit||
                               instruction.dynamic_bank_switch;
        break;
      }
      pc=instruction.next_address;
      if(leaders.contains({block.bank,pc})) break;
    }
    if(!block.instructions.empty()) analysis.blocks.push_back(std::move(block));
  }

  for(const auto& [location,instruction]:decoded) {
    (void)instruction;
    if(claimed.contains(location)) continue;
    StaticCodeBlock block;
    block.bank=location.first;
    block.address=location.second;
    block.instructions.push_back(location.second);
    claimed.insert(location);
    analysis.blocks.push_back(std::move(block));
  }

  analysis.instruction_count=decoded.size();
  analysis.basic_block_count=analysis.blocks.size();
  analysis.distinct_opcodes=distinct_opcodes.size();
  analysis.instructions.reserve(decoded.size());
  for(const auto& [location,instruction]:decoded) {
    (void)location;
    analysis.instructions.push_back(instruction);
  }
  std::sort(analysis.blocks.begin(),analysis.blocks.end(),
      [](const auto& left,const auto& right) {
        return left.bank==right.bank?left.address<right.address:left.bank<right.bank;
      });
  std::sort(analysis.instructions.begin(),analysis.instructions.end(),
      [](const auto& left,const auto& right) {
        return left.bank==right.bank?left.address<right.address:left.bank<right.bank;
      });
  return analysis;
}

NativeCompileResult NativeRecompiler::generate_cpp(
    const Cartridge& cartridge,const RomAnalysis& analysis,std::string_view name_space) {
  NativeCompileResult result;
  const auto valid_identifier=[](std::string_view value) {
    if (value.empty()) return false;
    const auto is_start=[](char ch) {
      return (ch>='a' && ch<='z') || (ch>='A' && ch<='Z') || ch=='_';
    };
    const auto is_continue=[&](char ch) {
      return is_start(ch) || (ch>='0' && ch<='9');
    };
    if (!is_start(value.front())) return false;
    return std::all_of(value.begin()+1,value.end(),is_continue);
  };
  if (!valid_identifier(name_space)) {
    result.error="The generated C++ namespace must be a valid identifier.";
    return result;
  }
  if (cartridge.size()!=2048 && cartridge.size()!=4096 &&
      cartridge.size()!=8192 && cartridge.size()!=16384) {
    result.error="Native recompilation supports 2 KiB/4 KiB linear, 8 KiB F8, and 16 KiB F6 cartridges.";
    return result;
  }
  if(analysis.entry_bank!=cartridge.initial_bank()) {
    result.error="Analysis initial bank does not match the cartridge reset bank.";
    return result;
  }
  if (analysis.entry_point!=cartridge.reset_vector) {
    result.error="Analysis entry point does not match this cartridge reset vector.";
    return result;
  }
  if (analysis.reached_instruction_limit) {
    result.error="Static analysis reached its instruction limit; refusing incomplete native output.";
    return result;
  }
  if (analysis.unsupported_opcode_count!=0) {
    result.error="Static analysis found reachable unsupported/undocumented opcodes.";
    return result;
  }
  if (analysis.blocks.empty() || analysis.instructions.empty()) {
    result.error="No reachable native code blocks were discovered.";
    return result;
  }

  using Location=std::pair<std::uint8_t,std::uint16_t>;
  std::map<Location,const DecodedInstruction*> instruction_by_address;
  for(const auto& instruction:analysis.instructions) {
    if(!instruction.info.supported) {
      result.error="The analysis contains an unsupported instruction at $"+
          hex4(instruction.address)+" in bank "+std::to_string(instruction.bank)+".";
      return result;
    }
    instruction_by_address.emplace(Location{instruction.bank,instruction.address},&instruction);
  }

  std::ostringstream output;
  output << "// Generated by Atari 2600 Recomp. This file contains native C++ blocks.\n"
         << "// Cartridge bank selection is handled by the machine bus and hotspot map.\n"
         << "#include <cstddef>\n"
         << "#include \"atari2600/machine.hpp\"\n"
         << "#include \"atari2600/native6507.hpp\"\n\n"
         << "namespace " << name_space << " {\n"
         << "std::size_t execute_native_block(atari2600::AtariMachine& machine) {\n"
         << "  machine.activate_cartridge_hotspot(machine.native_cpu_state().pc);\n"
         << "  auto& cpu=machine.native_cpu_state();\n"
         << "  auto& bus=machine.native_cpu_bus();\n"
         << "  switch (machine.cartridge_bank()) {\n";

  std::size_t block_count=0;
  std::size_t instruction_count=0;
  std::set<std::uint8_t> banks;
  for(const auto& block:analysis.blocks) banks.insert(block.bank);
  for(const auto bank:banks) {
    output << "    case " << static_cast<unsigned>(bank) << ": {\n"
           << "      switch (cpu.pc) {\n";
    for(const auto& block:analysis.blocks) {
      if(block.bank!=bank||block.instructions.empty()) continue;
      output << "        case 0x" << hex4(block.address) << ": {\n";
      std::size_t emitted=0;
      for(const auto address:block.instructions) {
        const auto found=instruction_by_address.find(Location{block.bank,address});
        if(found==instruction_by_address.end()) {
          result.error="Basic block references an instruction missing from the decoded bank/address map.";
          return result;
        }
        const auto& instruction=*found->second;
        output << "          atari2600::native::execute<0x" << hex2(instruction.opcode)
               << ">(cpu,bus,0x" << hex4(instruction.address)
               << ",0x" << hex2(instruction.operand_low)
               << ",0x" << hex2(instruction.operand_high) << ");\n";
        ++emitted;
      }
      output << "          return " << emitted << ";\n"
             << "        }\n";
      ++block_count;
      instruction_count+=emitted;
    }
    output << "        default: return 0;\n"
           << "      }\n"
           << "    }\n";
  }
  output << "    default: return 0;\n"
         << "  }\n"
         << "}\n"
         << "} // namespace " << name_space << "\n";

  result.source=output.str();
  std::ostringstream header;
  header << "#pragma once\n"
         << "#include <cstddef>\n"
         << "namespace atari2600 { class AtariMachine; }\n"
         << "namespace " << name_space << " {\n"
         << "std::size_t execute_native_block(atari2600::AtariMachine& machine);\n"
         << "} // namespace " << name_space << "\n";
  result.header_source=header.str();

  std::ostringstream data_header;
  data_header << "#pragma once\n"
              << "#include <cstddef>\n"
              << "#include <cstdint>\n"
              << "namespace " << name_space << " {\n"
              << "inline constexpr std::size_t kCartridgeSize=" << cartridge.size() << ";\n"
              << "inline constexpr std::uint16_t kResetVector=0x" << hex4(cartridge.reset_vector) << ";\n"
              << "inline constexpr char kCartridgeSha256[]=\"" << cartridge.sha256 << "\";\n"
              << "} // namespace " << name_space << "\n";
  result.game_data_header_source=data_header.str();

  result.game_data_source=
      "// Intentionally contains no cartridge bytes.\n"
      "// The launcher requests the user's own dump and verifies its SHA-256.\n"
      "#include \"native_game_data.hpp\"\n";

  std::ostringstream game_entry;
  game_entry << "#include \"launcher/game_api.hpp\"\n"
             << "#include \"atari2600/cartridge.hpp\"\n"
             << "#include \"atari2600/machine.hpp\"\n"
             << "#include \"native_blocks.hpp\"\n"
             << "#include \"native_game_data.hpp\"\n"
             << "#include <filesystem>\n"
             << "#include <memory>\n"
             << "#include <string>\n"
             << "#include <utility>\n"
             << "#include <vector>\n\n"
             << "namespace {\n"
             << "class GeneratedNativeGame final : public recomp::Game {\n"
             << "  atari2600::AtariMachine machine_;\n"
             << "  std::string error_;\n"
             << "  bool loaded_{false};\n"
             << "public:\n"
             << "  bool load_game_file(const std::filesystem::path& path) override {\n"
             << "    loaded_=false; error_.clear();\n"
             << "    auto result=atari2600::load_cartridge(path);\n"
             << "    if (!result) { error_=result.error; return false; }\n"
             << "    if (result.cartridge.size()!=" << name_space << "::kCartridgeSize) {\n"
             << "      error_=\"This build requires the exact original cartridge size.\"; return false;\n"
             << "    }\n"
             << "    if (result.cartridge.sha256!=" << name_space << "::kCartridgeSha256) {\n"
             << "      error_=\"This ROM does not match this native game build. Select the exact original ROM revision.\"; return false;\n"
             << "    }\n"
             << "    if (result.cartridge.reset_vector!=" << name_space << "::kResetVector) {\n"
             << "      error_=\"The selected ROM has an unexpected reset vector.\"; return false;\n"
             << "    }\n"
             << "    if (!machine_.load(std::move(result.cartridge))) { error_=std::string(machine_.last_error()); return false; }\n"
             << "    loaded_=true; error_.clear(); return true;\n"
             << "  }\n"
             << "  bool is_loaded() const noexcept override { return loaded_ && machine_.loaded(); }\n"
             << "  void reset() override { if (is_loaded()) machine_.reset(); error_.clear(); }\n"
             << "  void run_frame(const recomp::InputState& input) override {\n"
             << "    if (!is_loaded()) return;\n"
             << "    error_.clear();\n"
             << "    for (unsigned player=0;player<2;++player) {\n"
             << "      const auto& joy=input.joysticks[player];\n"
             << "      machine_.set_joystick(player,{joy.up,joy.down,joy.left,joy.right,joy.fire});\n"
             << "      machine_.set_paddle_fire(player,input.paddle_fire[player]);\n"
             << "    }\n"
             << "    for (unsigned paddle=0;paddle<4;++paddle) machine_.set_paddle(paddle,input.paddles[paddle]);\n"
             << "    std::uint8_t switches=0xff;\n"
             << "    if (input.reset_pressed) switches=static_cast<std::uint8_t>(switches&~0x01U);\n"
             << "    if (input.select_pressed) switches=static_cast<std::uint8_t>(switches&~0x02U);\n"
             << "    if (input.difficulty_b[0]) switches=static_cast<std::uint8_t>(switches&~0x40U);\n"
             << "    if (input.difficulty_b[1]) switches=static_cast<std::uint8_t>(switches&~0x08U);\n"
             << "    if (input.color_pressed) switches=static_cast<std::uint8_t>(switches&~0x80U);\n"
             << "    machine_.set_console_switches(switches);\n"
             << "    const auto result=machine_.run_native_frame_with_fallback(&" << name_space << "::execute_native_block);\n"
             << "    if (!result.ok) error_=result.error;\n"
             << "  }\n"
             << "  recomp::VideoFrame video_frame() const override {\n"
             << "    constexpr auto width=static_cast<std::uint32_t>(atari2600::AtariMachine::ScreenWidth);\n"
             << "    constexpr auto height=static_cast<std::uint32_t>(atari2600::AtariMachine::NtscVisibleHeight);\n"
             << "    constexpr std::size_t first_line=static_cast<std::size_t>(atari2600::AtariMachine::NtscFirstVisibleLine);\n"
             << "    const auto pixels=machine_.framebuffer();\n"
             << "    const auto first_pixel=first_line*width;\n"
             << "    return {width,height,width*static_cast<std::uint32_t>(sizeof(std::uint32_t)),pixels.subspan(first_pixel,static_cast<std::size_t>(width)*height)};\n"
             << "  }\n"
             << "  std::vector<float> take_audio_samples() override { return machine_.take_audio_samples(); }\n"
             << "  std::string_view last_error() const override { return error_; }\n"
             << "  bool save_state(std::vector<std::uint8_t>& bytes,std::string& error) const override { if(!is_loaded()){error=\"Load the matching ROM before saving.\";return false;} return machine_.save_state(bytes,error); }\n"
             << "  bool load_state(std::span<const std::uint8_t> bytes,std::string& error) override { if(!is_loaded()){error=\"Load the matching ROM before restoring a save.\";return false;} const bool ok=machine_.load_state(bytes,error); if(ok) error_.clear(); return ok; }\n"
             << "  recomp::InputDiagnostics input_diagnostics() const override {\n"
             << "    const auto d=machine_.input_diagnostics();\n"
             << "    return {d.swcha_reads,d.swchb_reads,d.reset_asserted_reads,d.select_asserted_reads,d.last_swcha,d.last_swchb};\n"
             << "  }\n"
             << "};\n"
             << "} // namespace\n\n"
             << "std::unique_ptr<recomp::Game> recomp::create_game() {\n"
             << "  return std::make_unique<GeneratedNativeGame>();\n"
             << "}\n";
  result.game_entry_source=game_entry.str();

  result.native_block_count=block_count;
  result.native_instruction_count=instruction_count;
  result.dynamic_exit_count=analysis.dynamic_exit_count;
  result.success=block_count!=0 && instruction_count==analysis.instruction_count;
  if (!result.success) {
    result.error="Not all statically decoded instructions were assigned to native blocks.";
    result.source.clear();
  }
  return result;
}

std::string RomAnalysis::to_json(const Cartridge& cartridge) const {
  std::ostringstream out;
  out << "{\n"
      << "  \"schema_version\": 1,\n"
      << "  \"rom_filename\": \"" << json_escape(cartridge.source.filename().string()) << "\",\n"
      << "  \"rom_size_bytes\": " << cartridge.size() << ",\n"
      << "  \"sha256\": \"" << cartridge.sha256 << "\",\n"
      << "  \"reset_vector\": \"$" << hex4(entry_point) << "\",\n"
      << "  \"entry_bank\": " << static_cast<unsigned>(entry_bank) << ",\n"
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
      << "Entry point: $" << hex4(analysis.entry_point) << "\n";
  if(cartridge.bank_count()>1)
    out << "Entry bank: " << static_cast<unsigned>(analysis.entry_bank) << "\n";
  out << "\n";
  for(const auto& instruction:analysis.instructions) {
    if(cartridge.bank_count()>1)
      out << "[B" << static_cast<unsigned>(instruction.bank) << "] ";
    out << '$' << hex4(instruction.address) << "  "
        << hex2(instruction.opcode) << " ";
    if(instruction.info.length>1) out << hex2(instruction.operand_low) << ' ';
    else out << "      ";
    if(instruction.info.length>2) out << hex2(instruction.operand_high);
    else out << "  ";
    out << "  " << instruction.info.mnemonic;
    const auto operand=format_operand(instruction);
    if(!operand.empty()) out << ' ' << operand;
    out << '\n';
  }
  return out.str();
}

} // namespace atari2600
