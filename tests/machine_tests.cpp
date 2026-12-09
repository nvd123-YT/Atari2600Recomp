#include "atari2600/machine.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

int main() {
  std::vector<std::uint8_t> rom(4096,0xea);
  // LDA #$4E ; STA COLUBK ; JMP $F000
  const std::uint8_t program[] = {0xa9,0x4e,0x85,0x09,0x4c,0x00,0xf0};
  std::copy(std::begin(program),std::end(program),rom.begin());
  rom[4092] = 0x00;
  rom[4093] = 0xf0;

  const auto parsed = atari2600::parse_cartridge(std::move(rom));
  assert(parsed);

  atari2600::AtariMachine machine;
  assert(machine.load(parsed.cartridge));
  assert(machine.cpu_state().pc == 0xf000);
  const auto result = machine.run_frame();
  assert(result.ok);
  assert(result.frame_advanced);
  assert(machine.frame_count() == 1);
  assert(machine.cpu_cycles() > 19000);

  const auto frame = machine.framebuffer();
  assert(frame.size() == static_cast<std::size_t>(
      atari2600::AtariMachine::ScreenWidth * atari2600::AtariMachine::NtscHeight));
  const auto colored = std::count_if(frame.begin(),frame.end(),
      [](std::uint32_t pixel) { return pixel != 0xff000000U; });
  assert(colored > 1000);

  std::string error;
  assert(machine.save_frame_ppm("atari2600-machine-test.ppm",error));
  return 0;
}
