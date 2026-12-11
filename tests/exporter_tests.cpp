#include "atari2600/exporter.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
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
  assert(std::filesystem::is_regular_file(result.project_directory/"src/generated/game_entry.cpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"src/runtime/machine.cpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"include/atari2600/cpu_state.hpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"include/atari2600/cpu6507.hpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"src/runtime/cpu6507.cpp"));
  assert(std::filesystem::is_regular_file(result.project_directory/"src/runtime/machine_reference.cpp"));
  {
    std::ifstream game_entry(result.project_directory/"src/generated/game_entry.cpp",std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(game_entry)),
                                std::istreambuf_iterator<char>());
    assert(contents.find("run_native_frame_with_fallback")!=std::string::npos);
    assert(contents.find("error_.clear();")!=std::string::npos);
  }
  assert(std::filesystem::is_regular_file(result.project_directory/"recomp-manifest.json"));
  assert(std::filesystem::is_regular_file(result.project_directory/"recomplauncher.json"));
  assert(std::filesystem::is_regular_file(result.project_directory/".github/workflows/build.yml"));
  {
    std::ifstream launcher_config(result.project_directory/"recomplauncher.json",std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(launcher_config)),
                                std::istreambuf_iterator<char>());
    assert(contents.find("https://recomplauncher.com/schema/recomplauncher.json")!=std::string::npos);
    assert(contents.find("\"id\": \"game\"")!=std::string::npos);
    assert(contents.find("--rom={input:game}")!=std::string::npos);
    assert(contents.find("--user-dir={data}/user")!=std::string::npos);
    assert(contents.find("autosave_interval")!=std::string::npos);
    assert(contents.find("scanline_strength")!=std::string::npos);
    assert(contents.find("deadzone")!=std::string::npos);
    assert(contents.find("auto-resume.a26state")!=std::string::npos);
    assert(contents.find("--resolution=320x240")!=std::string::npos);
    assert(contents.find("--resolution=3840x2160")!=std::string::npos);
    assert(contents.find("--resolution=7680x4320")!=std::string::npos);
    assert(contents.find("--upscale=auto")!=std::string::npos);
    assert(contents.find("--upscale=20")!=std::string::npos);
  }
  {
    std::ifstream workflow(result.project_directory/".github/workflows/build.yml",std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(workflow)),
                                std::istreambuf_iterator<char>());
    assert(contents.find("Synthetic-Game-Recomp Build and Release")!=std::string::npos);
    assert(contents.find("vMAJOR.MINOR format")!=std::string::npos);
    assert(contents.find("linuxdeploy")!=std::string::npos);
    assert(contents.find("macos-15")!=std::string::npos);
    assert(contents.find("windows-2025")!=std::string::npos);
    assert(contents.find("SHA256SUMS.txt")!=std::string::npos);
    assert(contents.find("gh release create")!=std::string::npos);
    assert(contents.find("cp recomplauncher.json \"$STAGE/recomplauncher.json\"")!=std::string::npos);
    assert(contents.find("cp recomplauncher.json \"$APPDIR/recomplauncher.json\"")!=std::string::npos);
    assert(contents.find("-srcfolder \"$STAGE\"")!=std::string::npos);
    assert(contents.find("Copy-Item \"recomplauncher.json\" (Join-Path $stage \"recomplauncher.json\")")!=std::string::npos);
    assert(contents.find("cp recomplauncher.json release-assets/recomplauncher.json")!=std::string::npos);
    assert(contents.find("jq empty recomplauncher.json")!=std::string::npos);
    assert(contents.find("${{ github.ref }}")!=std::string::npos);
    assert(contents.find("${{ steps.version.outputs.version }}")!=std::string::npos);
    assert(contents.find("${{ github.token }}")!=std::string::npos);
    assert(contents.find("${{ needs.version.outputs.version }}")!=std::string::npos);
    assert(contents.find("__REF__")==std::string::npos);
    assert(contents.find("__VERSION_ENV__")==std::string::npos);
  }
  {
    std::ifstream launcher(result.project_directory/"launcher/launcher_main.cpp",std::ios::binary);
    std::string contents((std::istreambuf_iterator<char>(launcher)),
                      std::istreambuf_iterator<char>());
    // Git's Windows checkout may convert template files to CRLF. Normalize
    // generated text before checking multi-line source fragments.
    contents.erase(std::remove(contents.begin(),contents.end(),'\r'),contents.end());
    assert(contents.find("--user-dir")!=std::string::npos);
    assert(contents.find("--autosave-interval=")!=std::string::npos);
    assert(contents.find("--resolution=")!=std::string::npos);
    assert(contents.find("--upscale=")!=std::string::npos);
    assert(contents.find("kResolutionPresets")!=std::string::npos);
    assert(contents.find("kUpscaleFactors")!=std::string::npos);
    assert(contents.find("SDL_SetWindowSize")!=std::string::npos);
    assert(contents.find("SDL_GetFullscreenDisplayModes")!=std::string::npos);
    assert(contents.find("SDL_SetWindowFullscreenMode")!=std::string::npos);
    assert(contents.find("pixel_density")!=std::string::npos);
    assert(contents.find("This display does not offer")!=std::string::npos);
    assert(contents.find("save_auto_state")!=std::string::npos);
    assert(contents.find("append_session_log")!=std::string::npos);
    assert(contents.find("draw_input_overlay")!=std::string::npos);
    assert(contents.find(
        "state.options_open=false;\n  state.paused=false;\n  state.game_started=true;\n"
        "  state.last_playtime_tick_ns=SDL_GetTicksNS();")!=std::string::npos);
    assert(contents.find(
        "state.options_open=true;\n  state.paused=true;\n  state.game_started=true;")==std::string::npos);
  }
  assert(std::filesystem::is_regular_file(result.project_directory/"tests/native_startup.cpp"));
  assert(std::filesystem::is_regular_file(
      result.project_directory/"include/launcher/session_tools.hpp"));
  assert(std::filesystem::is_regular_file(
      result.project_directory/"tests/session_tools_tests.cpp"));
  {
    std::ifstream cmake(result.project_directory/"CMakeLists.txt",std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(cmake)),
                                std::istreambuf_iterator<char>());
    assert(contents.find("project(Synthetic-Game-Recomp VERSION")!=std::string::npos);
    assert(contents.find("add_test(NAME session-tools COMMAND session-tools-test)")!=std::string::npos);
  }
  {
    std::ifstream readme(result.project_directory/"README.md",std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(readme)),
                                std::istreambuf_iterator<char>());
    assert(contents.find("F5 starts/stops input recording")!=std::string::npos);
    assert(contents.find("F12 captures a BMP screenshot")!=std::string::npos);
    assert(contents.find("F10 toggles the live joystick/paddle input monitor")!=std::string::npos);
    assert(contents.find("Auto-save/resume periodically writes a separate checksummed state")!=std::string::npos);
    assert(contents.find("recomplauncher.json requests the matching user-owned ROM")!=std::string::npos);
    assert(contents.find("## RecompLauncher and automatic releases")!=std::string::npos);
    assert(contents.find("v1.0 initially")!=std::string::npos);
    assert(contents.find("recomplauncher.json is attached as a standalone release asset")!=std::string::npos);
    assert(contents.find("ROM file is required at first launch")!=std::string::npos);
  }
  assert(std::filesystem::is_regular_file(result.project_directory/"reports/source-map.json"));
  assert(std::filesystem::is_regular_file(result.project_directory/"reports/symbols.csv"));
  assert(!std::filesystem::exists(result.project_directory/"game.a26"));
  {
    std::ifstream data(result.project_directory/"src/generated/native_game_data.cpp",std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(data)),
                                std::istreambuf_iterator<char>());
    assert(contents.find("0x4E")==std::string::npos);
    assert(contents.find("no cartridge bytes")!=std::string::npos);
  }
  {
    std::ifstream manifest(result.project_directory/"recomp-manifest.json",std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(manifest)),
                                std::istreambuf_iterator<char>());
    assert(contents.find("\"cartridge_data_embedded_as_cpp\": false")!=std::string::npos);
  }

  const auto second=atari2600::ProjectExporter::export_project(
      cartridge.cartridge,analysis,parent,"Synthetic-Game-Recomp");
  assert(!second.success);
  assert(second.error.find("already exists")!=std::string::npos);
  std::filesystem::remove_all(parent,ec);
  return 0;
}
