#include "atari2600/cartridge.hpp"
#include <fstream>
#include <iterator>
#include <utility>
namespace atari2600 {
std::uint16_t Cartridge::read(std::uint16_t address) const noexcept {
  if (rom.empty()) return 0xffff;
  const auto offset = static_cast<std::size_t>(address & 0x0fffU) % rom.size();
  return rom[offset];
}
CartridgeResult parse_cartridge(std::vector<std::uint8_t> bytes, std::filesystem::path source) {
  if (bytes.size() != 2048 && bytes.size() != 4096)
    return {{}, "Unsupported cartridge size: expected exactly 2048 or 4096 bytes; got " + std::to_string(bytes.size()) + "."};
  Cartridge cart;
  cart.rom = std::move(bytes);
  cart.source = std::move(source);
  const auto offset = cart.rom.size() - 4;
  cart.reset_vector = static_cast<std::uint16_t>(cart.rom[offset] | (static_cast<std::uint16_t>(cart.rom[offset + 1]) << 8));
  return {std::move(cart), {}};
}
CartridgeResult load_cartridge(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) return {{}, "Could not open ROM: " + path.string()};
  std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  if (input.bad()) return {{}, "Failed while reading ROM: " + path.string()};
  return parse_cartridge(std::move(bytes), path);
}
} // namespace atari2600
