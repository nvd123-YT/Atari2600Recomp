#include "atari2600/exporter.hpp"
#include <cctype>
#include <cstdlib>
#include <fstream>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(__linux__)
#include <unistd.h>
#endif
#include <map>
#include <sstream>
#include <system_error>
#include <string_view>
#include <utility>
#include <vector>

#ifndef ATARI2600_SOURCE_DIR
#define ATARI2600_SOURCE_DIR "."
#endif
#ifndef ATARI2600_DATA_DIR
#define ATARI2600_DATA_DIR "."
#endif

namespace atari2600 {
namespace {
std::string safe_name(std::string value) {
  std::string result;
  bool separator=false;
  for (const unsigned char ch : value) {
    if (std::isalnum(ch) || ch=='_' || ch=='-') {
      result.push_back(static_cast<char>(ch));
      separator=false;
    } else if (!separator && !result.empty()) {
      result.push_back('-');
      separator=true;
    }
  }
  while (!result.empty() && result.back()=='-') result.pop_back();
  return result.empty() ? "Atari-Game" : result;
}

std::string json_escape(const std::string& value) {
  std::string result;
  for (const char ch : value) {
    if (ch=='"' || ch=='\\') result.push_back('\\');
    if (ch=='\n') result+="\\n";
    else if (ch=='\r') result+="\\r";
    else result.push_back(ch);
  }
  return result;
}

bool write_text(const std::filesystem::path& path,const std::string& content,
                std::string& error) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(),ec);
  if (ec) {
    error="Could not create "+path.parent_path().string()+": "+ec.message();
    return false;
  }
  std::ofstream output(path,std::ios::binary);
  if (!output) {
    error="Could not open "+path.string()+" for writing.";
    return false;
  }
  output.write(content.data(),static_cast<std::streamsize>(content.size()));
  if (!output) {
    error="Failed while writing "+path.string()+".";
    return false;
  }
  return true;
}

bool copy_required_file(const std::filesystem::path& root,
                        const std::filesystem::path& relative_source,
                        const std::filesystem::path& destination,
                        const std::filesystem::path& project,
                        std::string& error,
                        std::vector<std::string>& generated) {
  const auto source=root/relative_source;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(source,ec) || ec) {
    error="Required project template/runtime file is missing: "+source.string();
    return false;
  }
  const auto target=project/destination;
  std::filesystem::create_directories(target.parent_path(),ec);
  if (ec) {
    error="Could not create "+target.parent_path().string()+": "+ec.message();
    return false;
  }
  std::filesystem::copy_file(source,target,std::filesystem::copy_options::overwrite_existing,ec);
  if (ec) {
    error="Could not copy "+source.string()+" to "+target.string()+": "+ec.message();
    return false;
  }
  generated.push_back(std::filesystem::relative(target,project).generic_string());
  return true;
}

std::filesystem::path executable_path() {
#if defined(_WIN32)
  std::wstring buffer(32768,L'\0');
  const DWORD length=GetModuleFileNameW(nullptr,buffer.data(),
                                        static_cast<DWORD>(buffer.size()));
  if (length==0 || length>=buffer.size()) return {};
  buffer.resize(length);
  return std::filesystem::path(buffer);
#elif defined(__APPLE__)
  uint32_t size=0;
  (void)_NSGetExecutablePath(nullptr,&size);
  if (size==0) return {};
  std::vector<char> buffer(static_cast<std::size_t>(size)+1,'\0');
  if (_NSGetExecutablePath(buffer.data(),&size)!=0) return {};
  std::error_code ec;
  const auto resolved=std::filesystem::weakly_canonical(buffer.data(),ec);
  return ec ? std::filesystem::path(buffer.data()) : resolved;
#elif defined(__linux__)
  std::vector<char> buffer(4096,'\0');
  const auto length=::readlink("/proc/self/exe",buffer.data(),buffer.size()-1);
  if (length<=0) return {};
  buffer[static_cast<std::size_t>(length)]='\0';
  return std::filesystem::path(buffer.data());
#else
  return {};
#endif
}

std::filesystem::path find_resource_root() {
  std::vector<std::filesystem::path> candidates;
  const auto executable=executable_path();
  if (!executable.empty()) {
    const auto directory=executable.parent_path();
    // macOS application bundle: Contents/MacOS/../Resources/atari2600recomp
    candidates.push_back(directory/"../Resources/atari2600recomp");
    // Relocatable install tree: <prefix>/bin/../share/atari2600recomp
    candidates.push_back(directory/"../share/atari2600recomp");
    candidates.push_back(directory/"share/atari2600recomp");
  }
  // Build-tree fallbacks are useful for developers, but the install smoke test
  // can disable them to prove that a relocated package carries its own resources.
  const char* require_relocatable=std::getenv("ATARI2600_REQUIRE_RELOCATABLE_RESOURCES");
  if (require_relocatable==nullptr || std::string_view(require_relocatable)!="1") {
    candidates.emplace_back(ATARI2600_DATA_DIR);
    candidates.emplace_back(ATARI2600_SOURCE_DIR);
  }

  for (const auto& candidate : candidates) {
    std::error_code ec;
    if (std::filesystem::is_regular_file(
            candidate/"templates/launcher/CMakeLists.txt",ec) && !ec) {
      return candidate;
    }
  }
  return {};
}

std::string make_manifest(const Cartridge& cartridge,const RomAnalysis& analysis,
                          const std::string& project_name) {
  std::ostringstream out;
  out << "{\n"
      << "  \"schema_version\": 1,\n"
      << "  \"project_name\": \"" << json_escape(project_name) << "\",\n"
      << "  \"tool\": \"Atari 2600 Recomp\",\n"
      << "  \"exporter_version\": \"0.2.0\",\n"
      << "  \"game\": {\n"
      << "    \"input_filename\": \"" << json_escape(cartridge.source.filename().string()) << "\",\n"
      << "    \"rom_size_bytes\": " << cartridge.size() << ",\n"
      << "    \"sha256\": \"" << cartridge.sha256 << "\",\n"
      << "    \"reset_vector\": \"" << std::hex << std::uppercase
      << cartridge.reset_vector << std::dec << "\",\n"
      << "    \"mapper\": \"" << cartridge.mapper_name() << "\",\n"
      << "    \"region\": \"NTSC initial profile\",\n"
      << "    \"controllers\": [\"joystick\", \"paddle\"]\n"
      << "  },\n"
      << "  \"native_recompilation\": {\n"
      << "    \"status\": \"static-block-code-generated\",\n"
      << "    \"native_instruction_count\": " << analysis.instruction_count << ",\n"
      << "    \"native_basic_block_count\": " << analysis.basic_block_count << ",\n"
      << "    \"dynamic_exit_count\": " << analysis.dynamic_exit_count << ",\n"
      << "    \"unsupported_opcode_count\": " << analysis.unsupported_opcode_count << "\n"
      << "  },\n"
      << "  \"assets\": {\"raw_rom_included\": false, \"cartridge_data_embedded_as_cpp\": false, \"matching_rom_required\": true}\n"
      << "}\n";
  return out.str();
}

std::string make_recomplauncher_json(const std::string& project_name) {
  std::ostringstream out;
  out << "{\n"
      << "  \"$schema\": \"https://recomplauncher.com/schema/recomplauncher.json\",\n"
      << "  \"format\": 1,\n"
      << "  \"name\": \"" << json_escape(project_name) << "\",\n"
      << "  \"repo\": \"nvd123-YT/" << json_escape(project_name) << "\",\n"
      << "  \"inputs\": [\n"
      << "    {\n"
      << "      \"id\": \"game\",\n"
      << "      \"label\": \"Your matching Atari 2600 ROM dump (.a26, .bin, or .rom), the exact revision required by this build\",\n"
      << "      \"role\": \"game\",\n"
      << "      \"formats\": [{ \"type\": \"file\", \"extensions\": [\"a26\", \"bin\", \"rom\"] }]\n"
      << "    }\n"
      << "  ],\n"
      << "  \"start\": {\n"
      << "    \"program\": [\"game-launcher.exe\", \"game-launcher.app\", \"game-launcher.AppImage\", \"bin/game-launcher\"],\n"
      << "    \"args\": [\"--rom={input:game}\", \"--user-dir={data}/user\"]\n"
      << "  },\n"
      << "  \"settings\": [\n"
      << "    { \"id\": \"display_mode\", \"label\": \"Display mode\", \"help\": \"Choose windowed or fullscreen startup. This can also be changed in the game launcher.\", \"in\": \"args\", \"choices\": [{ \"label\": \"Windowed\", \"args\": [\"--windowed\"] }, { \"label\": \"Fullscreen\", \"args\": [\"--fullscreen\"] }] },\n"
      << "    { \"id\": \"speed\", \"label\": \"Emulation speed\", \"help\": \"Slow motion and fast-forward. Audio is automatically muted away from 1x.\", \"in\": \"args\", \"choices\": [{ \"label\": \"0.5x\", \"args\": [\"--speed=0.5\"] }, { \"label\": \"1x\", \"args\": [\"--speed=1\"] }, { \"label\": \"2x\", \"args\": [\"--speed=2\"] }, { \"label\": \"4x\", \"args\": [\"--speed=4\"] }] },\n"
      << "    { \"id\": \"palette\", \"label\": \"Color palette\", \"in\": \"args\", \"choices\": [{ \"label\": \"Original\", \"args\": [\"--palette=original\"] }, { \"label\": \"Grayscale\", \"args\": [\"--palette=grayscale\"] }, { \"label\": \"Amber\", \"args\": [\"--palette=amber\"] }, { \"label\": \"Green\", \"args\": [\"--palette=green\"] }, { \"label\": \"Cool\", \"args\": [\"--palette=cool\"] }] },\n"
      << "    { \"id\": \"audio\", \"label\": \"Game audio\", \"in\": \"args\", \"choices\": [{ \"label\": \"On\", \"args\": [\"--audio\"] }, { \"label\": \"Muted\", \"args\": [\"--mute-audio\"] }] },\n"
      << "    { \"id\": \"scanlines\", \"label\": \"CRT scanlines\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--no-scanlines\"] }, { \"label\": \"On\", \"args\": [\"--scanlines\"] }] }\n"
      << "  ],\n"
      << "  \"saves\": [\"{data}/user/save-slot-*.a26state\", \"{data}/user/auto-resume.a26state\"],\n"
      << "  \"folders\": {\n"
      << "    \"saves\": [{ \"path\": \"{data}/user\" }],\n"
      << "    \"logs\": [{ \"path\": \"{data}/user/logs\" }],\n"
      << "    \"screenshots\": [{ \"path\": \"{data}/user/screenshots\" }]\n"
      << "  },\n"
      << "  \"actions\": [\n"
      << "    { \"id\": \"saves\", \"label\": \"Open Save Data\", \"help\": \"Three manual save slots and the automatic resume state.\", \"open\": \"saves\" },\n"
      << "    { \"id\": \"logs\", \"label\": \"Open Logs\", \"help\": \"Session log for troubleshooting.\", \"open\": \"logs\" },\n"
      << "    { \"id\": \"screenshots\", \"label\": \"Open Screenshots\", \"help\": \"Screenshots captured from the game.\", \"open\": \"screenshots\" }\n"
      << "  ]\n"
      << "}\n";
  return out.str();
}

std::string make_readme(const std::string& title,const Cartridge& cartridge) {
  std::ostringstream out;
  out << "# " << title << " (Native Recompilation)\n\n";
  out << R"README(
This repository contains generated native C++ blocks and a standalone SDL3 game launcher. It does not require Atari 2600 Recomp to be installed at runtime.

## ROM file is required at first launch

The original ROM file and its raw bytes are not included or embedded. Before starting gameplay, choose your own legally obtained raw .a26, .bin, or .rom dump in the launcher's Game ROM tab. The launcher verifies the exact cartridge size, reset vector, and SHA-256 for this native build. Only the matching ROM revision can run. The selected path is saved in local preferences; the ROM itself is never copied into the project.

Expected ROM SHA-256: )README" << cartridge.sha256 << R"README(

## Build a native executable

Requirements: CMake 3.24+, a C++20 compiler/toolchain, Git, and internet access for the first configure when pinned dependencies are not already installed. The project fetches pinned SDL3 and Dear ImGui versions when suitable installed packages are not available.

Open a terminal in this exported project folder and run:

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

The build compiles the generated game, runtime, and launcher into a native executable for the current host. Start it with:

- Linux: ./build/game-launcher
- macOS: open build/game-launcher.app
- Windows with the standard Visual Studio generator: build/Release/game-launcher.exe

To stage an installable application separately, run:

~~~sh
cmake --install build --config Release --prefix dist
~~~

The installed launcher is dist/bin/game-launcher on Linux, dist/bin/game-launcher.exe on Windows, and dist/game-launcher.app on macOS.

## Controls

- Joystick 1: arrow keys + Space; joystick 2: WASD + F.
- Keyboard keys and gamepad buttons are remappable in Options (Escape).
- Paddles: default keyboard J/L, I/K, keypad 4/6 and 8/2; four gamepad axes are independently mappable.
- F2 resets; F3 toggles the performance overlay; F5 starts/stops input recording; F6 replays the last saved input session; F7 quick-saves; F8 loads the selected save slot; hold F9 to rewind; F11 toggles fullscreen; F12 captures a BMP screenshot.
- Escape opens Options after a verified ROM is loaded. Configure game speed (0.25x–4x), joystick analog deadzone, paddle-axis inversion, pause-on-focus-loss, and performance diagnostics.
- The Controls tab has a live joystick/paddle tester. Session recordings and screenshots are stored in this game's local application-data folder.
- Fast-forward and slow motion automatically mute audio to prevent an audio queue from falling behind game speed.
- The HUD keeps RESET, MODE, both player difficulty switches, COLOR/B&W, save/load, PAUSE/RESUME, and SHOT controls available while playing. Graphics controls include brightness, contrast, saturation, palette presets, scanline strength, and phosphor persistence.
- Screenshots are stored in the game's application-data screenshots folder; the last recorded input session is saved as last-session.rpl. Each exported title has its own settings, screenshots, replay, save slots, rewind buffer, and playtime. Save states are checksummed and tied to the exported game's ROM identity.

## Compatibility note

A successful build confirms that the generated source and launcher compile; it does not certify full gameplay compatibility. The native runtime stops with an error if execution reaches a program counter that has no generated block. Test the actual game, expected controller, graphics, sound, reset behavior, and sustained play.

## Distribution notice

Generated native game code can still be derived from copyrighted games. Only publish this repository when you hold the necessary distribution rights.
)README";
  return out.str();
}

std::string make_source_map(const RomAnalysis& analysis) {
  std::map<std::uint16_t,std::uint16_t> block_for_instruction;
  for (const auto& block : analysis.blocks)
    for (const auto address : block.instructions)
      block_for_instruction[address]=block.address;
  std::ostringstream out;
  out << "{\n  \"schema_version\": 1,\n  \"instructions\": [";
  for (std::size_t i=0;i<analysis.instructions.size();++i) {
    const auto& instruction=analysis.instructions[i];
    const auto found=block_for_instruction.find(instruction.address);
    if (i!=0) out << ',';
    out << "\n    {\"rom_address\":\"$" << std::hex << std::uppercase
        << instruction.address << "\",\"native_block\":\"$"
        << (found==block_for_instruction.end()?instruction.address:found->second)
        << "\",\"source\":\"src/generated/native_blocks.cpp\"}";
  }
  if (!analysis.instructions.empty()) out << '\n';
  out << "  ]\n}\n";
  return out.str();
}

std::string make_symbols_csv(const RomAnalysis& analysis) {
  std::ostringstream out;
  out << "address,opcode,mnemonic,addressing_mode,length,base_cycles\n";
  for (const auto& instruction : analysis.instructions) {
    out << "$" << std::hex << std::uppercase << instruction.address
        << ",$" << static_cast<unsigned>(instruction.opcode)
        << "," << instruction.info.mnemonic
        << "," << instruction.info.addressing_mode
        << "," << std::dec << static_cast<unsigned>(instruction.info.length)
        << "," << static_cast<unsigned>(instruction.info.cycles) << '\n';
  }
  return out.str();
}

std::string make_workflow() {
  return R"YAML(name: Build generated native game
on:
  push:
  pull_request:
  workflow_dispatch:
jobs:
  linux:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v4
      - run: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
      - run: cmake --build build --config Release --parallel
      - run: ctest --test-dir build -C Release --output-on-failure
  macos:
    runs-on: macos-14
    steps:
      - uses: actions/checkout@v4
      - run: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
      - run: cmake --build build --config Release --parallel
      - run: ctest --test-dir build -C Release --output-on-failure
  windows:
    runs-on: windows-2022
    steps:
      - uses: actions/checkout@v4
      - run: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
      - run: cmake --build build --config Release --parallel
      - run: ctest --test-dir build -C Release --output-on-failure
)YAML";
}
} // namespace

ProjectExportResult ProjectExporter::export_project(
    const Cartridge& cartridge,const RomAnalysis& analysis,
    const std::filesystem::path& parent_directory,std::string project_name) {
  ProjectExportResult result;
  if (parent_directory.empty()) {
    result.error="Choose a parent folder for the generated project.";
    return result;
  }
  if (project_name.empty()) {
    project_name=cartridge.source.stem().string();
    if (project_name.empty()) project_name="Atari-Game";
    project_name+="-Recomp";
  }
  project_name=safe_name(std::move(project_name));

  const auto compiled=NativeRecompiler::generate_cpp(cartridge,analysis);
  if (!compiled.success) {
    result.error="Native recompilation refused: "+compiled.error;
    return result;
  }
  const auto root=find_resource_root();
  if (root.empty()) {
    result.error="Launcher/runtime templates are unavailable. Reinstall the full Atari 2600 Recomp package.";
    return result;
  }

  std::error_code ec;
  std::filesystem::create_directories(parent_directory,ec);
  if (ec) {
    result.error="Could not create parent folder: "+ec.message();
    return result;
  }
  const auto project=parent_directory/project_name;
  if (std::filesystem::exists(project,ec)) {
    result.error="The destination already exists and will not be overwritten: "+project.string();
    return result;
  }
  std::filesystem::create_directories(project,ec);
  if (ec) {
    result.error="Could not create project folder: "+ec.message();
    return result;
  }
  result.project_directory=project;

  const auto write=[&](const char* relative,const std::string& content) {
    const auto target=project/relative;
    if (!write_text(target,content,result.error)) return false;
    result.generated_files.push_back(relative);
    return true;
  };

  const std::vector<std::pair<std::filesystem::path,std::filesystem::path>> runtime_files{
    {"include/atari2600/cartridge.hpp","include/atari2600/cartridge.hpp"},
    {"include/atari2600/hash.hpp","include/atari2600/hash.hpp"},
    {"include/atari2600/cpu_state.hpp","include/atari2600/cpu_state.hpp"},
    {"include/atari2600/machine.hpp","include/atari2600/machine.hpp"},
    {"include/atari2600/native6507.hpp","include/atari2600/native6507.hpp"},
    {"src/cartridge.cpp","src/runtime/cartridge.cpp"},
    {"src/hash.cpp","src/runtime/hash.cpp"},
    {"src/machine.cpp","src/runtime/machine.cpp"},
    {"templates/launcher/launcher_main.cpp","launcher/launcher_main.cpp"},
    {"templates/launcher/include/launcher/game_api.hpp","include/launcher/game_api.hpp"},
    {"templates/launcher/tests/native_startup.cpp","tests/native_startup.cpp"},
    {"templates/launcher/include/launcher/session_tools.hpp","include/launcher/session_tools.hpp"},
    {"templates/launcher/tests/session_tools_tests.cpp","tests/session_tools_tests.cpp"}
  };
  for (const auto& [source,destination] : runtime_files) {
    if (!copy_required_file(root,source,destination,project,result.error,result.generated_files)) {
      std::filesystem::remove_all(project,ec);
      result.project_directory.clear();
      return result;
    }
  }

  std::ifstream cmake_template(root/"templates/launcher/CMakeLists.txt",std::ios::binary);
  if (!cmake_template) {
    result.error="Could not open the standalone launcher CMake template.";
    std::filesystem::remove_all(project,ec);
    result.project_directory.clear();
    return result;
  }
  std::string cmake_content((std::istreambuf_iterator<char>(cmake_template)),
                            std::istreambuf_iterator<char>());
  const std::string generic_project="project(GeneratedAtariGame VERSION 1.0.0 LANGUAGES CXX)";
  const std::string per_game_project="project("+project_name+" VERSION 1.0.0 LANGUAGES CXX)";
  const auto project_declaration=cmake_content.find(generic_project);
  if (project_declaration==std::string::npos) {
    result.error="The standalone launcher CMake template has an unexpected project declaration.";
    std::filesystem::remove_all(project,ec);
    result.project_directory.clear();
    return result;
  }
  cmake_content.replace(project_declaration,generic_project.size(),per_game_project);
  if (!write("CMakeLists.txt",cmake_content)) {
    std::filesystem::remove_all(project,ec);
    result.project_directory.clear();
    return result;
  }

  if (!write("src/generated/native_blocks.cpp",compiled.source) ||
      !write("include/generated/native_blocks.hpp",compiled.header_source) ||
      !write("src/generated/native_game_data.cpp",compiled.game_data_source) ||
      !write("include/generated/native_game_data.hpp",compiled.game_data_header_source) ||
      !write("src/generated/game_entry.cpp",compiled.game_entry_source) ||
      !write("recomp-manifest.json",make_manifest(cartridge,analysis,project_name)) ||
      !write("README.md",make_readme(project_name,cartridge)) ||
      !write("LICENSE.template",
          "Choose a license only if you have rights to redistribute all generated code/data.\n") ||
      !write("THIRD_PARTY_NOTICES.md",
          "SDL3 is used by the standalone launcher under its zlib license: https://github.com/libsdl-org/SDL.\n"
          "Dear ImGui is used for the launcher options interface under the MIT license: https://github.com/ocornut/imgui.\n") ||
      !write(".gitignore","build/\n.DS_Store\n*.user\n") ||
      !write(".github/workflows/build.yml",make_workflow()) ||
      !write("reports/analysis.json",analysis.to_json(cartridge)) ||
      !write("reports/source-map.json",make_source_map(analysis)) ||
      !write("reports/symbols.csv",make_symbols_csv(analysis)) ||
      !write("reports/compatibility.md",
          "Status: native code generated; real gameplay is not yet certified.\n"
          "Static analysis only covers reachable, statically resolved code paths.\n"
          "Unknown native program counters fail closed; no interpreter fallback is included.\n")) {
    std::filesystem::remove_all(project,ec);
    result.project_directory.clear();
    return result;
  }
  result.success=true;
  return result;
}
} // namespace atari2600
