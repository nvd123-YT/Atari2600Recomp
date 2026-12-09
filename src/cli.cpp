#include "atari2600/cartridge.hpp"
#include "atari2600/machine.hpp"

#include <charconv>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void print_help() {
  std::cout
      << "Atari 2600 Recomp CLI\n"
      << "Usage:\n"
      << "  atari2600-cli help\n"
      << "  atari2600-cli info <rom>\n"
      << "  atari2600-cli validate <rom>\n"
      << "  atari2600-cli hash <rom>\n"
      << "  atari2600-cli run <rom> [--frames N] [--screenshot image.ppm] [--max-cycles N]\n\n"
      << "Supported cartridges: raw 2 KiB and 4 KiB linear images (.a26, .bin, .rom).\n"
      << "The initial run command uses the software 6507/TIA/RIOT test runtime.\n";
}

bool parse_u64(std::string_view text, std::uint64_t& value) {
  const auto result = std::from_chars(text.data(),text.data()+text.size(),value);
  return result.ec == std::errc{} && result.ptr == text.data()+text.size();
}

int run_game(int argc, char** argv) {
  if (argc < 3) {
    print_help();
    return 2;
  }
  std::uint64_t frames = 1;
  std::uint64_t max_cycles = 40000;
  std::string screenshot;
  for (int i = 3; i < argc; ++i) {
    const std::string_view argument(argv[i]);
    if ((argument == "--frames" || argument == "--max-cycles" || argument == "--screenshot") && i + 1 >= argc) {
      std::cerr << "Missing value for " << argument << ".\n";
      return 2;
    }
    if (argument == "--frames") {
      if (!parse_u64(argv[++i],frames) || frames == 0 || frames > 100000) {
        std::cerr << "Invalid frame count. Choose 1..100000.\n";
        return 2;
      }
    } else if (argument == "--max-cycles") {
      if (!parse_u64(argv[++i],max_cycles) || max_cycles < 20000) {
        std::cerr << "Invalid cycle limit. It must be at least 20000.\n";
        return 2;
      }
    } else if (argument == "--screenshot") {
      screenshot = argv[++i];
    } else {
      std::cerr << "Unknown run option: " << argument << '\n';
      return 2;
    }
  }

  const auto loaded = atari2600::load_cartridge(argv[2]);
  if (!loaded) {
    std::cerr << "Invalid cartridge: " << loaded.error << '\n';
    return 1;
  }

  atari2600::AtariMachine machine;
  if (!machine.load(loaded.cartridge)) {
    std::cerr << "Could not initialize the Atari machine.\n";
    return 1;
  }

  std::cout << "Loaded " << loaded.cartridge.source.filename().string()
            << " (" << loaded.cartridge.size() << " bytes)\n"
            << "SHA-256: " << loaded.cartridge.sha256 << '\n'
            << "Running " << frames << " frame(s)...\n";

  const auto result = machine.run_frames(static_cast<std::uint32_t>(frames),max_cycles);
  std::cout << "Frames:       " << machine.frame_count() << '\n'
            << "CPU cycles:   " << machine.cpu_cycles() << '\n'
            << "Instructions: " << result.instructions << '\n'
            << "CPU PC:       $" << std::uppercase << std::hex
            << std::setw(4) << std::setfill('0') << machine.cpu_state().pc << std::dec << '\n';

  if (!result.ok) {
    std::cerr << "Execution stopped: " << result.error << '\n';
    return 3;
  }

  if (!screenshot.empty()) {
    std::string error;
    if (!machine.save_frame_ppm(screenshot,error)) {
      std::cerr << error << '\n';
      return 4;
    }
    std::cout << "Screenshot:   " << screenshot << " (PPM, 160x262)\n";
  }
  return 0;
}
}

int main(int argc, char** argv) {
  if (argc < 2 || std::string_view(argv[1]) == "help" ||
      std::string_view(argv[1]) == "--help" || std::string_view(argv[1]) == "-h") {
    print_help();
    return argc < 2 ? 2 : 0;
  }

  const std::string_view command(argv[1]);
  if (command == "run") return run_game(argc,argv);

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

  std::cout << "Cartridge:  " << cart.source.filename().string() << '\n'
            << "ROM size:   " << cart.size() << " bytes ("
            << (cart.size() / 1024) << " KiB)\n"
            << "Mapper:     2K/4K linear (no bank switching)\n"
            << "Reset:      $" << std::uppercase << std::hex
            << std::setw(4) << std::setfill('0') << cart.reset_vector
            << std::dec << '\n'
            << "SHA-256:    " << cart.sha256 << '\n'
            << "Validation: OK\n";

  if (command == "info") {
    std::cout << "\nExecution: use 'run <rom>' to start the initial interpreter-based test runtime.\n";
  }
  return 0;
}
