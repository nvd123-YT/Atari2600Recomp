#include "atari2600/exporter.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <utility>
#include <vector>

int main() {
  std::vector<std::uint8_t> rom(4096,0xea);
  const std::uint8_t code[]={
      0xa9,0x4e,0x85,0x09,0x85,0x09,0x4c,0x04,0xf0
  };
  std::copy(std::begin(code),std::end(code),rom.begin());
  rom[4092]=0x00;
  rom[4093]=0xf0;
  const auto cartridge=atari2600::parse_cartridge(std::move(rom),"export-fixture.a26");
  assert(cartridge);
  const auto analysis=atari2600::RomAnalyzer::analyze(cartridge.cartridge);

  const auto parent=std::filesystem::temp_directory_path()/"atari2600-exporter-test";
  std::error_code ec;
  std::filesystem::remove_all(parent,ec);
  const auto result=atari2600::ProjectExporter::export_project(
      cartridge.cartridge,analysis,parent,"Synthetic-Game-Recomp");
  assert(result.success);
  assert(std::filesystem::is_regular_file(result.project_directory/"CMakeLists.txt"));
  assert(std::filesystem::is_regular_file(result.project_directory/"launcher/launcher_main.cpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"include/generated/native_blocks.hpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"src/generated/native_game_entry.cpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"src/runtime/machine.cpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"include/atari2600/cpu_state.hpp"));
  assert(!std::filesystem::exists(result.project_directory/"include/atari2600/cpu6507.hpp"));
  assert(!std::filesystem::exists(result.project_directory/"src/runtime/cpu6507.cpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"recomp-manifest.json"));
  assert(std::filesystem::is_regular_file(result.project_directory/"tests/native_startup.cpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"reports/source-map.json"));
  assert(std::filesystem::is_regular_file(result.project_directory/"reports/symbols.csv"));
  assert(!std::filesystem::exists(result.project_directory/"game.a26"));

  const auto second=atari2600::ProjectExporter::export_project(
      cartridge.cartridge,analysis,parent,"Synthetic-Game-Recomp");
  assert(!second.success);
  assert(second.error.find("already exists")!=std::string::npos);
  std::filesystem::remove_all(parent,ec);
  return 0;
}
