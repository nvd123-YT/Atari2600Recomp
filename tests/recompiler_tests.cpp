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
  assert(analysis.instruction_count>=6);
  assert(analysis.basic_block_count>=3);
  assert(analysis.unsupported_opcode_count==0);
  assert(analysis.mnemonic_counts.at("LDA")==2);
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
  return 0;
}
