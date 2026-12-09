#include "atari2600/native6507.hpp"
#include "atari2600/machine.hpp"

#include <cstddef>

std::size_t execute_native_test_fixture(atari2600::AtariMachine& machine) {
  auto& cpu=machine.native_cpu_state();
  auto& bus=machine.native_cpu_bus();
  switch (cpu.pc) {
    case 0xf000:
      atari2600::native::execute<0xa9>(cpu,bus,0xf000,0x4e,0x00);
      atari2600::native::execute<0x85>(cpu,bus,0xf002,0x09,0x00);
      return 2;
    case 0xf004:
      atari2600::native::execute<0x85>(cpu,bus,0xf004,0x09,0x00);
      atari2600::native::execute<0x4c>(cpu,bus,0xf006,0x04,0xf0);
      return 2;
    default:
      return 0;
  }
}
