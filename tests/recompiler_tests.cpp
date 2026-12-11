#include "atari2600/recompiler.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

int main() {
  std::vector<std::uint8_t> rom(4096,0xea);
  const std::uint8_t program[] = {
      0xa9,0x42,0x85,0x80,0xd0,0x02,0xa9,0x00,0xea,0x4c,0x00,0xf0
  };
  std::copy(std::begin(program),std::end(program),rom.begin());
  rom[4092]=0x00;
  rom[4093]=0xf0;
  const auto loaded=atari2600::parse_cartridge(std::move(rom),"synthetic-analysis.a26");
  assert(loaded);

  const auto analysis=atari2600::RomAnalyzer::analyze(loaded.cartridge);
  assert(analysis.entry_point==0xf000);
  // LDA #$42 proves Z=0, STA preserves it, and BNE skips the fallthrough LDA.
  // Only five instructions across two basic blocks are reachable.
  assert(analysis.instruction_count==5);
  assert(analysis.basic_block_count==2);
  assert(analysis.unsupported_opcode_count==0);
  assert(analysis.mnemonic_counts.at("LDA")==1);
  assert(analysis.mnemonic_counts.at("STA")==1);
  assert(analysis.mnemonic_counts.at("BNE")==1);
  assert(analysis.mnemonic_counts.at("JMP")==1);

  const auto disassembly=atari2600::RomAnalyzer::disassemble(loaded.cartridge,analysis);
  assert(disassembly.find("$F000")!=std::string::npos);
  assert(disassembly.find("LDA #$42")!=std::string::npos);

  const auto json=analysis.to_json(loaded.cartridge);
  assert(json.find("\"schema_version\": 1")!=std::string::npos);
  assert(json.find(loaded.cartridge.sha256)!=std::string::npos);

  std::vector<std::uint8_t> indirect_rom(4096,0xea);
  const std::uint8_t indirect[]={0x6c,0x00,0x00};
  std::copy(std::begin(indirect),std::end(indirect),indirect_rom.begin());
  indirect_rom[4092]=0x00;
  indirect_rom[4093]=0xf0;
  const auto indirect_cart=atari2600::parse_cartridge(std::move(indirect_rom));
  const auto indirect_analysis=atari2600::RomAnalyzer::analyze(indirect_cart.cartridge);
  assert(indirect_analysis.dynamic_exit_count==1);
  assert(!indirect_analysis.diagnostics.empty());

  std::vector<std::uint8_t> illegal_rom(4096,0xea);
  illegal_rom[0]=0x02;
  illegal_rom[4092]=0x00;
  illegal_rom[4093]=0xf0;
  const auto illegal_cart=atari2600::parse_cartridge(std::move(illegal_rom));
  const auto illegal_analysis=atari2600::RomAnalyzer::analyze(illegal_cart.cartridge);
  assert(illegal_analysis.unsupported_opcode_count==1);

  // Centipede has inline table bytes on a statically impossible branch edge.
  // LDA #$00 sets Z, STA preserves it, and BEQ must skip the $0B byte at F006.
  // The analyzer must not report that table byte as a reachable illegal opcode.
  std::vector<std::uint8_t> guarded_rom(4096,0xea);
  const std::uint8_t guarded_program[]={
      0xa9,0x00,       // F000: LDA #$00
      0x85,0xf9,       // F002: STA $F9 (preserves Z)
      0xf0,0x04,       // F004: BEQ $F00A (guaranteed taken)
      0x0b,0x8c,0x0d,0x8e, // F006: inline data; begins with an undocumented opcode
      0x4c,0x0a,0xf0   // F00A: JMP $F00A
  };
  std::copy(std::begin(guarded_program),std::end(guarded_program),guarded_rom.begin());
  guarded_rom[4092]=0x00;
  guarded_rom[4093]=0xf0;
  const auto guarded_cart=atari2600::parse_cartridge(
      std::move(guarded_rom),"known-branch-data.a26");
  assert(guarded_cart);
  const auto guarded_analysis=atari2600::RomAnalyzer::analyze(guarded_cart.cartridge);
  assert(guarded_analysis.unsupported_opcode_count==0);
  assert(std::none_of(guarded_analysis.instructions.begin(),guarded_analysis.instructions.end(),
      [](const auto& instruction) { return instruction.address==0xf006; }));
  const auto guarded_native=atari2600::NativeRecompiler::generate_cpp(
      guarded_cart.cartridge,guarded_analysis);
  assert(guarded_native.success);

  // Two paths reach the same branch with different Z values. The abstract
  // state must merge to unknown and restore both edges; it may not retain the
  // first path's proof and incorrectly discard a genuinely reachable opcode.
  std::vector<std::uint8_t> merged_flags_rom(4096,0xea);
  merged_flags_rom[0x000]=0x70; merged_flags_rom[0x001]=0x08; // BVS F00A
  merged_flags_rom[0x002]=0xa9; merged_flags_rom[0x003]=0x00; // LDA #$00
  merged_flags_rom[0x004]=0x4c; merged_flags_rom[0x005]=0x10;
  merged_flags_rom[0x006]=0xf0;                              // JMP F010
  merged_flags_rom[0x00a]=0xa9; merged_flags_rom[0x00b]=0x01; // LDA #$01
  merged_flags_rom[0x00c]=0x4c; merged_flags_rom[0x00d]=0x10;
  merged_flags_rom[0x00e]=0xf0;                              // JMP F010
  merged_flags_rom[0x010]=0xf0; merged_flags_rom[0x011]=0x02; // BEQ F014
  merged_flags_rom[0x012]=0x0b;                              // reachable on one path
  merged_flags_rom[0x014]=0x4c; merged_flags_rom[0x015]=0x14;
  merged_flags_rom[0x016]=0xf0;                              // JMP F014
  merged_flags_rom[4092]=0x00;
  merged_flags_rom[4093]=0xf0;
  const auto merged_flags_cart=atari2600::parse_cartridge(
      std::move(merged_flags_rom),"merged-branch-flags.a26");
  assert(merged_flags_cart);
  const auto merged_flags_analysis=atari2600::RomAnalyzer::analyze(
      merged_flags_cart.cartridge);
  assert(merged_flags_analysis.unsupported_opcode_count==1);

  // F8 analysis follows the $1FF8 hotspot and discovers native code in bank 0.
  std::vector<std::uint8_t> f8(8192,0xea);
  const std::uint8_t bank_one_program[]={
      0xa9,0x00,             // F000: LDA #$00
      0x8d,0xf8,0x1f,        // F002: STA $1FF8 (switch to bank 0)
      0x4c,0x10,0xf0         // F005: JMP $F010
  };
  const std::uint8_t bank_zero_program[]={
      0x4c,0x10,0xf0         // F005 in bank 0: JMP $F010
  };
  std::copy(std::begin(bank_one_program),std::end(bank_one_program),f8.begin()+4096);
  std::copy(std::begin(bank_zero_program),std::end(bank_zero_program),f8.begin()+5);
  f8[0x10]=0x4c;
  f8[0x11]=0x10;
  f8[0x12]=0xf0;
  f8[8192-4]=0x00;
  f8[8192-3]=0xf0;
  const auto f8_cart=atari2600::parse_cartridge(std::move(f8),"f8-analysis.a26");
  assert(f8_cart);
  const auto f8_analysis=atari2600::RomAnalyzer::analyze(f8_cart.cartridge);
  assert(f8_analysis.entry_bank==1);
  const auto has_instruction=[&](std::uint8_t bank,std::uint16_t address) {
    return std::any_of(f8_analysis.instructions.begin(),f8_analysis.instructions.end(),
        [&](const auto& instruction) {
          return instruction.bank==bank&&instruction.address==address;
        });
  };
  assert(has_instruction(1,0xf000));
  assert(has_instruction(1,0xf002));
  assert(has_instruction(0,0xf005));
  assert(has_instruction(0,0xf010));
  const auto f8_native=atari2600::NativeRecompiler::generate_cpp(
      f8_cart.cartridge,f8_analysis);
  assert(f8_native.success);
  assert(f8_native.source.find("switch (machine.cartridge_bank())")!=std::string::npos);
  assert(f8_native.source.find("machine.activate_cartridge_hotspot")!=std::string::npos);
  assert(f8_native.source.find("case 0:")!=std::string::npos);
  assert(f8_native.source.find("case 1:")!=std::string::npos);

  std::vector<std::uint8_t> f6_rom(16384,0xea);
  f6_rom[16384-4]=0x00;
  f6_rom[16384-3]=0xf0;
  const auto f6_cart=atari2600::parse_cartridge(std::move(f6_rom),"f6-analysis.a26");
  assert(f6_cart);
  const auto f6_analysis=atari2600::RomAnalyzer::analyze(f6_cart.cartridge);
  assert(f6_analysis.entry_bank==3);
  return 0;
}
