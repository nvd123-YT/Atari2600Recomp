#include "atari2600/cartridge.hpp"
#include "atari2600/hash.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

int main() {
  const std::vector<std::uint8_t> empty;
  assert(atari2600::sha256_hex(empty) ==
         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

  constexpr std::array<std::uint8_t, 3> abc{'a', 'b', 'c'};
  assert(atari2600::sha256_hex(abc) ==
         "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  const std::vector<std::uint8_t> million_a(1'000'000, static_cast<std::uint8_t>('a'));
  assert(atari2600::sha256_hex(million_a) ==
         "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

  std::vector<std::uint8_t> rom(4096, 0xea);
  rom[4092] = 0x00;
  rom[4093] = 0xf0;
  const auto loaded = atari2600::parse_cartridge(rom);
  assert(loaded && loaded.cartridge.size() == 4096);
  assert(loaded.cartridge.reset_vector == 0xf000);
  assert(loaded.cartridge.read(0x1000) == 0xea);
  assert(loaded.cartridge.sha256 == atari2600::sha256_hex(rom));

  const auto test_path = std::filesystem::temp_directory_path() /
                         "atari2600recomp-cartridge-test.a26";
  {
    std::ofstream output(test_path, std::ios::binary);
    assert(output.good());
    output.write(reinterpret_cast<const char*>(rom.data()),
                 static_cast<std::streamsize>(rom.size()));
    assert(output.good());
  }
  const auto from_file = atari2600::load_cartridge(test_path);
  assert(from_file);
  assert(from_file.cartridge.size() == rom.size());
  assert(from_file.cartridge.sha256 == atari2600::sha256_hex(rom));
  std::filesystem::remove(test_path);

  const auto bad = atari2600::parse_cartridge(std::vector<std::uint8_t>(1024));
  assert(!bad);
  return 0;
}
