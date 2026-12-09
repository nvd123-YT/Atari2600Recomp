#include "atari2600/cartridge.hpp"
#include <cassert>
#include <cstdint>
#include <vector>
int main() {
  std::vector<std::uint8_t> rom(4096, 0xea);
  rom[4092] = 0x00; rom[4093] = 0xf0;
  const auto loaded = atari2600::parse_cartridge(rom);
  assert(loaded && loaded.cartridge.size() == 4096);
  assert(loaded.cartridge.reset_vector == 0xf000);
  assert(loaded.cartridge.read(0x1000) == 0xea);
  const auto bad = atari2600::parse_cartridge(std::vector<std::uint8_t>(1024));
  assert(!bad);
  return 0;
}
