#include "atari2600/cartridge.hpp"
#include "atari2600/hash.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <vector>

int main() {
  const std::vector<std::uint8_t> empty;
  assert(atari2600::sha256_hex(empty) ==
         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

  constexpr std::array<std::uint8_t, 3> abc{'a', 'b', 'c'};
  assert(atari2600::sha256_hex(abc) ==
         "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  std::vector<std::uint8_t> rom(4096, 0xea);
  rom[4092] = 0x00;
  rom[4093] = 0xf0;
  const auto loaded = atari2600::parse_cartridge(rom);
  assert(loaded && loaded.cartridge.size() == 4096);
  assert(loaded.cartridge.reset_vector == 0xf000);
  assert(loaded.cartridge.read(0x1000) == 0xea);
  assert(loaded.cartridge.sha256 == atari2600::sha256_hex(rom));

  const auto bad = atari2600::parse_cartridge(std::vector<std::uint8_t>(1024));
  assert(!bad);
  return 0;
}
