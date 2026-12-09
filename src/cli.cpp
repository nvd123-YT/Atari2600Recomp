#include "atari2600/cartridge.hpp"

#include <iomanip>
#include <iostream>
#include <string_view>

namespace {
void print_help() {
  std::cout
      << "Atari 2600 Recomp CLI\n"
      << "Usage:\n"
      << "  atari2600-cli help\n"
      << "  atari2600-cli info <rom>\n"
      << "  atari2600-cli validate <rom>\n"
      << "  atari2600-cli hash <rom>\n\n"
      << "Supported cartridge images: raw 2 KiB and 4 KiB (.a26, .bin, .rom).\n"
      << "The CPU/TIA execution and native recompilation commands are not available yet.\n";
}
} // namespace

int main(int argc, char** argv) {
  if (argc < 2 || std::string_view(argv[1]) == "help" ||
      std::string_view(argv[1]) == "--help" || std::string_view(argv[1]) == "-h") {
    print_help();
    return argc < 2 ? 2 : 0;
  }

  const std::string_view command(argv[1]);
  if ((command != "info" && command != "validate" && command != "hash") || argc != 3) {
    print_help();
    return 2;
  }

  const auto result = atari2600::load_cartridge(argv[2]);
  if (!result) {
    std::cerr << "Invalid cartridge: " << result.error << '\n';
    return 1;
  }

  const auto& cart = result.cartridge;
  if (command == "hash") {
    std::cout << cart.sha256 << '\n';
    return 0;
  }

  std::cout << "Cartridge: " << cart.source.filename().string() << '\n'
            << "ROM size:  " << cart.size() << " bytes ("
            << (cart.size() / 1024) << " KiB)\n"
            << "Mapper:    2K/4K linear (no bank switching)\n"
            << "Reset:     $" << std::uppercase << std::hex
            << std::setw(4) << std::setfill('0') << cart.reset_vector
            << std::dec << '\n'
            << "SHA-256:   " << cart.sha256 << '\n'
            << "Validation: OK\n";

  if (command == "info") {
    std::cout << "\nExecution status: not implemented yet. This command only validates "
                 "and identifies the cartridge.\n";
  }
  return 0;
}
