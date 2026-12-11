#include "atari2600/recompiler.hpp"
#include "atari2600/machine.hpp"
#include "native_generated_fixture.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

int main() {
  instantiate_native_opcode_templates();

  std::vector<std::uint8_t> rom(4096,0xea);
  // F000: LDA #$4E; STA COLUBK
  // F004: STA COLUBK; JMP $F004
  const std::uint8_t program[] = {
      0xa9,0x4e,0x85,0x09,0x85,0x09,0x4c,0x04,0xf0
  };
  std::copy(std::begin(program),std::end(program),rom.begin());
  rom[4092]=0x00;
  rom[4093]=0xf0;
  const auto cartridge=atari2600::parse_cartridge(std::move(rom),"native-frame.a26");
  assert(cartridge);

  const auto analysis=atari2600::RomAnalyzer::analyze(cartridge.cartridge);
  const auto native=atari2600::NativeRecompiler::generate_cpp(cartridge.cartridge,analysis);
  assert(native.success);
  assert(native.native_block_count>=2);
  assert(native.native_instruction_count==analysis.instruction_count);
  assert(native.source.find("atari2600::native::execute<0xA9>")!=std::string::npos);
  assert(native.source.find("switch (cpu.pc)")!=std::string::npos);
  assert(native.source.find("#include \"atari2600/machine.hpp\"\n")!=std::string::npos);
  assert(native.source.find("\\n") == std::string::npos);
  assert(native.header_source.find("execute_native_block")!=std::string::npos);
  assert(native.game_data_header_source.find("kCartridgeSha256")!=std::string::npos);
  assert(native.game_data_header_source.find("kCartridgeBytes")==std::string::npos);
  assert(native.game_data_source.find("0x4E")==std::string::npos);
  assert(native.game_data_source.find("no cartridge bytes")!=std::string::npos);
  assert(native.game_entry_source.find("run_native_frame_with_fallback")!=std::string::npos);
  assert(native.game_entry_source.find("error_.clear();")!=std::string::npos);
  assert(native.game_entry_source.find("run_frame(const recomp::InputState&")!=std::string::npos);
  assert(native.game_entry_source.find("load_game_file")!=std::string::npos);
  assert(native.game_entry_source.find("is_loaded() const noexcept")!=std::string::npos);
  assert(native.game_entry_source.find("last_error() const override")!=std::string::npos);
  assert(native.game_entry_source.find("input_diagnostics() const override")!=std::string::npos);
  assert(native.game_entry_source.find("std::string_view last_error() const override")!=std::string::npos);
  assert(native.game_data_source.find("#include \"native_game_data.hpp\"\n")!=std::string::npos);
  assert(native.header_source.find("namespace atari2600_generated")!=std::string::npos);
  assert(!atari2600::NativeRecompiler::generate_cpp(cartridge.cartridge,analysis,"invalid namespace").success);

  atari2600::AtariMachine machine;
  assert(machine.load(cartridge.cartridge));
  const auto result=machine.run_native_frame(&execute_native_test_fixture);
  assert(result.ok && result.frame_advanced);
  assert(result.instructions>=4);
  assert(machine.frame_count()==1);
  assert(machine.cpu_cycles()>19000);
  const auto pixels=machine.framebuffer();
  const auto colored=std::count_if(pixels.begin(),pixels.end(),
      [](std::uint32_t pixel) { return pixel!=0xff000000U; });
  assert(colored>1000);

  // A dynamic destination can execute through the reference CPU, then
  // hand control back to the generated native dispatcher at a known block.
  atari2600::AtariMachine hybrid;
  assert(hybrid.load(cartridge.cartridge));
  auto& hybrid_bus=hybrid.native_cpu_bus();
  auto hybrid_cycle=hybrid.cpu_cycles();
  const std::uint8_t ram_routine[]={
      0xa9,0x00,0x85,0x02, // LDA #$00; STA WSYNC
      0xa9,0x0e,0x85,0x09, // LDA #$0E; STA COLUBK
      0x4c,0x04,0xf0        // JMP $F004 into a generated native block.
  };
  for(std::size_t i=0;i<std::size(ram_routine);++i) {
    hybrid_bus.begin_instruction(hybrid_cycle);
    hybrid_bus.write(static_cast<std::uint16_t>(0x0083U+i),ram_routine[i],0);
    hybrid_bus.end_instruction(1);
    ++hybrid_cycle;
  }
  hybrid.native_cpu_state().cycles=hybrid_cycle;
  hybrid.native_cpu_state().pc=0x0083;
  const auto hybrid_result=hybrid.run_native_frame_with_fallback(
      &execute_native_test_fixture);
  assert(hybrid_result.ok&&hybrid_result.frame_advanced);
  assert(hybrid_result.instructions>=3);
  assert(hybrid.frame_count()==1);
  // Interpreter-fallback instructions must apply the same WSYNC stall as
  // native instructions so the generated frame retains scanline alignment.
  const auto hybrid_pixels=hybrid.framebuffer();
  assert(hybrid_pixels[20U]==0xff000000U);
  assert(hybrid_pixels[165U]==0xffecececU);

  // Native dispatch must fail closed if an indirect/dynamic destination has
  // not yet been compiled into a native block.
  atari2600::AtariMachine missing;
  assert(missing.load(cartridge.cartridge));
  missing.native_cpu_state().pc=0xf100;
  const auto fail=missing.run_native_frame(&execute_native_test_fixture);
  assert(!fail.ok);
  assert(fail.error.find("No generated native block")!=std::string::npos);
  return 0;
}
