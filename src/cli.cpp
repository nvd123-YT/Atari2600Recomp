#include "atari2600/cartridge.hpp"
#include "atari2600/machine.hpp"
#include "atari2600/recompiler.hpp"
#include "atari2600/exporter.hpp"

#include <charconv>
#include <cstdint>
#include <iomanip>
#include <fstream>
#include <filesystem>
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
      << "  atari2600-cli analyze <rom> [--json report.json]\n"
      << "  atari2600-cli disassemble <rom>\n"
      << "  atari2600-cli recompile <rom> --output-dir <generated-src>\n"
      << "  atari2600-cli export-project <rom> --output-dir <parent-folder>\n"
      << "  atari2600-cli run <rom> [--frames N] [--screenshot image.ppm] [--max-cycles N]\n\n"
      << "Supported cartridges: 2 KiB/4 KiB linear, 8 KiB F8, and 16 KiB F6 images (.a26, .bin, .rom).\n"
      << "analyze/disassemble statically inspect reachable 6507 code; run is a bring-up harness.\n";
}

bool parse_u64(std::string_view text, std::uint64_t& value) {
  const auto result = std::from_chars(text.data(),text.data()+text.size(),value);
  return result.ec == std::errc{} && result.ptr == text.data()+text.size();
}


int analyze_rom(int argc,char** argv,bool disassemble) {
  if (argc<3) { print_help(); return 2; }
  std::string json_path;
  if (argc>3) {
    if (!disassemble && argc==5 && std::string_view(argv[3])=="--json") {
      json_path=argv[4];
    } else {
      std::cerr << "Invalid analysis options.\n";
      return 2;
    }
  }

  const auto loaded=atari2600::load_cartridge(argv[2]);
  if (!loaded) {
    std::cerr << "Invalid cartridge: " << loaded.error << '\n';
    return 1;
  }
  const auto analysis=atari2600::RomAnalyzer::analyze(loaded.cartridge);
  if (disassemble) {
    std::cout << atari2600::RomAnalyzer::disassemble(loaded.cartridge,analysis);
  } else {
    std::cout << "Static ROM analysis\n"
              << "ROM:             " << loaded.cartridge.source.filename().string() << '\n'
              << "SHA-256:         " << loaded.cartridge.sha256 << '\n'
              << "Entry point:     $" << std::uppercase << std::hex
              << std::setw(4) << analysis.entry_point << std::dec << '\n'
              << "Instructions:    " << analysis.instruction_count << '\n'
              << "Basic blocks:    " << analysis.basic_block_count << '\n'
              << "Distinct ops:    " << analysis.distinct_opcodes << '\n'
              << "Dynamic exits:   " << analysis.dynamic_exit_count << '\n'
              << "Unsupported ops: " << analysis.unsupported_opcode_count << '\n';
    for (const auto& diagnostic : analysis.diagnostics) {
      std::cout << (diagnostic.error ? "ERROR" : "NOTE") << " $" << std::uppercase
                << std::hex << std::setw(4) << diagnostic.address << std::dec
                << ": " << diagnostic.message << '\n';
    }
  }
  if (!json_path.empty()) {
    std::ofstream output(json_path,std::ios::binary);
    if (!output) {
      std::cerr << "Could not write analysis report: " << json_path << '\n';
      return 4;
    }
    output << analysis.to_json(loaded.cartridge);
    if (!output) {
      std::cerr << "Failed while writing analysis report: " << json_path << '\n';
      return 4;
    }
  }
  return analysis.unsupported_opcode_count!=0 || analysis.reached_instruction_limit ? 3 : 0;
}


int recompile_rom(int argc,char** argv) {
  if (argc!=5 || std::string_view(argv[3])!="--output-dir") {
    std::cerr << "Usage: atari2600-cli recompile <rom> --output-dir <generated-src>\n";
    return 2;
  }
  const auto loaded=atari2600::load_cartridge(argv[2]);
  if (!loaded) {
    std::cerr << "Invalid cartridge: " << loaded.error << '\n';
    return 1;
  }
  const auto analysis=atari2600::RomAnalyzer::analyze(loaded.cartridge);
  const auto compiled=atari2600::NativeRecompiler::generate_cpp(loaded.cartridge,analysis);
  if (!compiled.success) {
    std::cerr << "Native recompilation refused: " << compiled.error << '\n';
    return 3;
  }
  const std::filesystem::path output_directory(argv[4]);
  std::error_code directory_error;
  std::filesystem::create_directories(output_directory,directory_error);
  if (directory_error) {
    std::cerr << "Could not create native source directory: "
              << directory_error.message() << '\n';
    return 4;
  }
  const auto write_file=[&](const char* filename,const std::string& content) {
    const auto path=output_directory/filename;
    std::ofstream output(path,std::ios::binary);
    if (!output) {
      std::cerr << "Could not open output file: " << path.string() << '\n';
      return false;
    }
    output << content;
    if (!output) {
      std::cerr << "Failed writing output file: " << path.string() << '\n';
      return false;
    }
    std::cout << "Generated: " << path.string() << '\n';
    return true;
  };
  if (!write_file("native_blocks.cpp",compiled.source) ||
      !write_file("native_blocks.hpp",compiled.header_source) ||
      !write_file("native_game_data.cpp",compiled.game_data_source) ||
      !write_file("native_game_data.hpp",compiled.game_data_header_source) ||
      !write_file("native_game_entry.cpp",compiled.game_entry_source)) {
    return 4;
  }
  std::cout << "ROM SHA-256: " << loaded.cartridge.sha256 << '\n'
            << "Native blocks: " << compiled.native_block_count << '\n'
            << "Native instructions: " << compiled.native_instruction_count << '\n'
            << "Dynamic exits requiring native dispatch: " << compiled.dynamic_exit_count << '\n'
            << "ROM bytes analysed (not embedded): " << loaded.cartridge.size() << '\n';
  return 0;
}


int export_project(int argc,char** argv) {
  if (argc!=5 || std::string_view(argv[3])!="--output-dir") {
    std::cerr << "Usage: atari2600-cli export-project <rom> --output-dir <parent-folder>\n";
    return 2;
  }
  const auto loaded=atari2600::load_cartridge(argv[2]);
  if (!loaded) {
    std::cerr << "Invalid cartridge: " << loaded.error << '\n';
    return 1;
  }
  const auto analysis=atari2600::RomAnalyzer::analyze(loaded.cartridge);
  const auto result=atari2600::ProjectExporter::export_project(
      loaded.cartridge,analysis,std::filesystem::path(argv[4]));
  if (!result.success) {
    std::cerr << "Native project export failed: " << result.error << '\n';
    return 3;
  }
  std::cout << "Native game project generated: " << result.project_directory.string() << '\n'
            << "Files written: " << result.generated_files.size() << '\n'
            << "ROM SHA-256: " << loaded.cartridge.sha256 << '\n'
            << "The original ROM file and its bytes are not included. The generated launcher asks the user to select a matching dump.\n"
            << "Create an empty GitHub repository and push this folder yourself.\n";
  return 0;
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
  if (command == "analyze") return analyze_rom(argc,argv,false);
  if (command == "disassemble") return analyze_rom(argc,argv,true);
  if (command == "recompile") return recompile_rom(argc,argv);
  if (command == "export-project") return export_project(argc,argv);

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
            << "Mapper:     " << cart.mapper_name() << '\n'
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
