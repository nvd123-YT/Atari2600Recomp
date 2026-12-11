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
      << "    \"program\": [\"bin/game-launcher.exe\", \"game-launcher.app\", \"game-launcher.AppImage\", \"bin/game-launcher\"],\n"
      << "    \"args\": [\"--rom={input:game}\", \"--user-dir={data}/user\"]\n"
      << "  },\n"
      << "  \"settings\": [\n"
      << "    { \"id\": \"display_mode\", \"label\": \"Display mode\", \"help\": \"Choose windowed or fullscreen startup. This can also be changed in the game launcher.\", \"in\": \"args\", \"choices\": [{ \"label\": \"Windowed\", \"args\": [\"--windowed\"] }, { \"label\": \"Fullscreen\", \"args\": [\"--fullscreen\"] }] },\n"
      << "    { \"id\": \"speed\", \"label\": \"Emulation speed\", \"help\": \"Slow motion and fast-forward. Audio is automatically muted away from 1x.\", \"in\": \"args\", \"choices\": [{ \"label\": \"0.5x\", \"args\": [\"--speed=0.5\"] }, { \"label\": \"1x\", \"args\": [\"--speed=1\"] }, { \"label\": \"2x\", \"args\": [\"--speed=2\"] }, { \"label\": \"4x\", \"args\": [\"--speed=4\"] }] },\n"
      << "    { \"id\": \"palette\", \"label\": \"Color palette\", \"in\": \"args\", \"choices\": [{ \"label\": \"Original\", \"args\": [\"--palette=original\"] }, { \"label\": \"Grayscale\", \"args\": [\"--palette=grayscale\"] }, { \"label\": \"Amber\", \"args\": [\"--palette=amber\"] }, { \"label\": \"Green\", \"args\": [\"--palette=green\"] }, { \"label\": \"Cool\", \"args\": [\"--palette=cool\"] }] },\n"
      << "    { \"id\": \"audio\", \"label\": \"Game audio\", \"in\": \"args\", \"choices\": [{ \"label\": \"On\", \"args\": [\"--audio\"] }, { \"label\": \"Muted\", \"args\": [\"--mute-audio\"] }] },\n"
      << "    { \"id\": \"scanlines\", \"label\": \"CRT scanlines\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--no-scanlines\"] }, { \"label\": \"On\", \"args\": [\"--scanlines\"] }] },\n"
      << "    { \"id\": \"scale\", \"label\": \"Image scaling\", \"in\": \"args\", \"choices\": [{ \"label\": \"Integer pixel scaling\", \"args\": [\"--integer-scale\"] }, { \"label\": \"Fill available area\", \"args\": [\"--smooth-scale\"] }] },\n"
      << "    { \"id\": \"filter\", \"label\": \"Pixel filter\", \"in\": \"args\", \"choices\": [{ \"label\": \"Sharp / nearest neighbour\", \"args\": [\"--nearest-filter\"] }, { \"label\": \"Smooth / linear\", \"args\": [\"--linear-filter\"] }] },\n"
      << "    { \"id\": \"auto_resume\", \"label\": \"Automatic save and resume\", \"help\": \"Periodically saves the running game and resumes it on the next launch. Manual slots remain separate.\", \"in\": \"args\", \"choices\": [{ \"label\": \"Enabled\", \"args\": [\"--auto-resume\"] }, { \"label\": \"Disabled\", \"args\": [\"--no-auto-resume\"] }] },\n"
      << "    { \"id\": \"autosave_interval\", \"label\": \"Auto-save interval\", \"help\": \"How often a background resume snapshot is written while playing.\", \"in\": \"args\", \"slider\": { \"min\": 10, \"max\": 300, \"step\": 10, \"format\": \"%d\", \"args\": [\"--autosave-interval={value}\"] } },\n"
      << "    { \"id\": \"input_overlay\", \"label\": \"Live input overlay\", \"help\": \"Displays both joystick states and all four paddle positions in-game.\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--hide-input-overlay\"] }, { \"label\": \"On\", \"args\": [\"--show-input-overlay\"] }] },\n"
      << "    { \"id\": \"rewind\", \"label\": \"Rewind buffer\", \"help\": \"More history uses more memory (up to the launcher's 64 MiB cap).\", \"in\": \"args\", \"choices\": [{ \"label\": \"1 second\", \"args\": [\"--rewind-seconds=1\"] }, { \"label\": \"2 seconds\", \"args\": [\"--rewind-seconds=2\"] }, { \"label\": \"4 seconds\", \"args\": [\"--rewind-seconds=4\"] }, { \"label\": \"8 seconds\", \"args\": [\"--rewind-seconds=8\"] }] },\n"
      << "    { \"id\": \"volume\", \"label\": \"Master volume\", \"in\": \"args\", \"slider\": { \"min\": 0, \"max\": 2, \"step\": 0.05, \"format\": \"%.2f\", \"args\": [\"--volume={value}\"] } },\n"
      << "    { \"id\": \"scanline_strength\", \"label\": \"Scanline strength\", \"in\": \"args\", \"slider\": { \"min\": 0, \"max\": 1, \"step\": 0.05, \"format\": \"%.2f\", \"args\": [\"--scanline-strength={value}\"] } },\n"
      << "    { \"id\": \"brightness\", \"label\": \"Brightness\", \"in\": \"args\", \"slider\": { \"min\": 0.25, \"max\": 2, \"step\": 0.05, \"format\": \"%.2f\", \"args\": [\"--brightness={value}\"] } },\n"
      << "    { \"id\": \"contrast\", \"label\": \"Contrast\", \"in\": \"args\", \"slider\": { \"min\": 0.25, \"max\": 2, \"step\": 0.05, \"format\": \"%.2f\", \"args\": [\"--contrast={value}\"] } },\n"
      << "    { \"id\": \"saturation\", \"label\": \"Saturation\", \"in\": \"args\", \"slider\": { \"min\": 0, \"max\": 2, \"step\": 0.05, \"format\": \"%.2f\", \"args\": [\"--saturation={value}\"] } },\n"
      << "    { \"id\": \"deadzone\", \"label\": \"Controller analog deadzone\", \"in\": \"args\", \"slider\": { \"min\": 0.05, \"max\": 0.75, \"step\": 0.05, \"format\": \"%.2f\", \"args\": [\"--deadzone={value}\"] } },\n"
      << "    { \"id\": \"turbo_fire\", \"label\": \"Turbo fire\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--no-turbo-fire\"] }, { \"label\": \"On\", \"args\": [\"--turbo-fire\"] }] },\n"
      << "    { \"id\": \"phosphor\", \"label\": \"Phosphor persistence\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--no-phosphor\"] }, { \"label\": \"On\", \"args\": [\"--phosphor\"] }] },\n"
      << "    { \"id\": \"performance\", \"label\": \"Performance overlay\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--hide-performance\"] }, { \"label\": \"On\", \"args\": [\"--show-performance\"] }] },\n"
      << "    { \"id\": \"layout\", \"label\": \"Game layout\", \"help\": \"The widescreen layout keeps the game picture at 4:3 and uses the side area for live information.\", \"in\": \"args\", \"choices\": [{ \"label\": \"Classic 4:3\", \"args\": [\"--classic-layout\"] }, { \"label\": \"Widescreen dashboard\", \"args\": [\"--widescreen\"] }] },\n"
      << "    { \"id\": \"game_hud\", \"label\": \"Gameplay HUD\", \"in\": \"args\", \"choices\": [{ \"label\": \"Visible\", \"args\": [\"--show-hud\"] }, { \"label\": \"Hidden\", \"args\": [\"--hide-hud\"] }] },\n"
      << "    { \"id\": \"mouse_paddle\", \"label\": \"Mouse paddle control\", \"help\": \"Maps mouse position to paddle 1, useful for paddle games.\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--no-mouse-paddle\"] }, { \"label\": \"On\", \"args\": [\"--mouse-paddle\"] }] },\n"
      << "    { \"id\": \"onscreen_controls\", \"label\": \"On-screen virtual controls\", \"help\": \"Display holdable virtual joystick and fire buttons.\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--no-on-screen-controls\"] }, { \"label\": \"On\", \"args\": [\"--on-screen-controls\"] }] },\n"
      << "    { \"id\": \"rumble\", \"label\": \"Controller vibration\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--no-rumble\"] }, { \"label\": \"On\", \"args\": [\"--rumble\"] }] },\n"
      << "    { \"id\": \"replay_loop\", \"label\": \"Loop input playback\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--no-loop-replay\"] }, { \"label\": \"On\", \"args\": [\"--loop-replay\"] }] },\n"
      << "    { \"id\": \"turbo_period\", \"label\": \"Turbo fire cadence\", \"in\": \"args\", \"slider\": { \"min\": 2, \"max\": 30, \"step\": 1, \"format\": \"%d\", \"args\": [\"--turbo-period={value}\"] } },\n"
      << "    { \"id\": \"always_on_top\", \"label\": \"Keep game window on top\", \"in\": \"args\", \"choices\": [{ \"label\": \"Off\", \"args\": [\"--normal-window\"] }, { \"label\": \"On\", \"args\": [\"--always-on-top\"] }] },\n"
      << "    { \"id\": \"output_resolution\", \"label\": \"Window resolution\", \"help\": \"Windowed output sizes from 320 x 240 up to 8K UHD. Fullscreen uses the active monitor mode. Large modes require a suitably capable display and GPU.\", \"in\": \"args\", \"choices\": [{ \"label\": \"320 x 240 (native low)\", \"args\": [\"--resolution=320x240\"] }, { \"label\": \"640 x 480\", \"args\": [\"--resolution=640x480\"] }, { \"label\": \"800 x 600\", \"args\": [\"--resolution=800x600\"] }, { \"label\": \"1024 x 768\", \"args\": [\"--resolution=1024x768\"] }, { \"label\": \"1280 x 720 HD\", \"args\": [\"--resolution=1280x720\"] }, { \"label\": \"1280 x 960\", \"args\": [\"--resolution=1280x960\"] }, { \"label\": \"1600 x 900\", \"args\": [\"--resolution=1600x900\"] }, { \"label\": \"1920 x 1080 Full HD\", \"args\": [\"--resolution=1920x1080\"] }, { \"label\": \"1920 x 1440\", \"args\": [\"--resolution=1920x1440\"] }, { \"label\": \"2560 x 1440 QHD\", \"args\": [\"--resolution=2560x1440\"] }, { \"label\": \"3840 x 2160 4K UHD\", \"args\": [\"--resolution=3840x2160\"] }, { \"label\": \"7680 x 4320 8K UHD\", \"args\": [\"--resolution=7680x4320\"] }] },\n"
      << "    { \"id\": \"upscale_factor\", \"label\": \"Integer pixel upscaling\", \"help\": \"Auto chooses the largest integer multiplier that fits. Fixed multipliers keep Atari pixels sharp; the game picture is never stretched.\", \"in\": \"args\", \"choices\": [{ \"label\": \"Auto fit\", \"args\": [\"--upscale=auto\"] }, { \"label\": \"Native 1x\", \"args\": [\"--upscale=1\"] }, { \"label\": \"2x\", \"args\": [\"--upscale=2\"] }, { \"label\": \"3x\", \"args\": [\"--upscale=3\"] }, { \"label\": \"4x\", \"args\": [\"--upscale=4\"] }, { \"label\": \"6x\", \"args\": [\"--upscale=6\"] }, { \"label\": \"8x\", \"args\": [\"--upscale=8\"] }, { \"label\": \"10x\", \"args\": [\"--upscale=10\"] }, { \"label\": \"12x\", \"args\": [\"--upscale=12\"] }, { \"label\": \"16x\", \"args\": [\"--upscale=16\"] }, { \"label\": \"20x\", \"args\": [\"--upscale=20\"] }] }\n"
      << "  ],\n"
      << "  \"saves\": [\"{data}/user/save-slot-*.a26state\", \"{data}/user/auto-resume.a26state\", \"{data}/user/save-previews\"],\n"
      << "  \"folders\": {\n"
      << "    \"saves\": [{ \"path\": \"{data}/user\" }],\n"
      << "    \"previews\": [{ \"path\": \"{data}/user/save-previews\" }],\n"
      << "    \"logs\": [{ \"path\": \"{data}/user/logs\" }],\n"
      << "    \"screenshots\": [{ \"path\": \"{data}/user/screenshots\" }],\n"
      << "    \"replays\": [{ \"path\": \"{data}/user/replays\" }]\n"
      << "  },\n"
      << "  \"actions\": [\n"
      << "    { \"id\": \"saves\", \"label\": \"Open Save Data\", \"help\": \"Ten manual save slots and the automatic resume state.\", \"open\": \"saves\" },\n"
      << "    { \"id\": \"previews\", \"label\": \"Open Save Previews\", \"help\": \"BMP thumbnails generated automatically whenever a manual save is written.\", \"open\": \"previews\" },\n"
      << "    { \"id\": \"logs\", \"label\": \"Open Logs\", \"help\": \"Session log for troubleshooting.\", \"open\": \"logs\" },\n"
      << "    { \"id\": \"screenshots\", \"label\": \"Open Screenshots\", \"help\": \"Screenshots captured from the game.\", \"open\": \"screenshots\" },\n"
      << "    { \"id\": \"replays\", \"label\": \"Open Input Replays\", \"help\": \"The last saved input recording can be copied or backed up from here.\", \"open\": \"replays\" }\n"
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
- F2 resets; F3 toggles performance diagnostics; F5 starts/stops input recording; F6 replays the last saved input session; F7 quick-saves; F8 loads the selected save slot; hold F9 to rewind; F10 toggles the live joystick/paddle input monitor; F11 toggles fullscreen; F12 captures a BMP screenshot.
- Escape opens Options after a verified ROM is loaded. Configure game speed (0.25x–4x), joystick analog deadzone, paddle-axis inversion, pause-on-focus-loss, auto-save/resume, live input overlay, and performance diagnostics.
- The Controls tab has a live joystick/paddle tester. Session recordings and screenshots are stored in this game's local application-data folder.
- Fast-forward and slow motion automatically mute audio to prevent an audio queue from falling behind game speed.
- The HUD keeps RESET, MODE, both player difficulty switches, COLOR/B&W, save/load, PAUSE/RESUME, and SHOT controls available while playing. Graphics controls include brightness, contrast, saturation, palette presets, scanline strength, and phosphor persistence.
- Auto-save/resume periodically writes a separate checksummed state while playing (60 seconds by default), saves again on exit, and restores it next launch without touching the ten manual save slots. Session events are written to logs/game.log.
- Screenshots are stored in the game's application-data screenshots folder; the last recorded input session is saved as last-session.rpl. Each exported title has its own settings, screenshots, replay, save slots, rewind buffer, logs, and playtime. Save states are checksummed and tied to the exported game's ROM identity.

## RecompLauncher and automatic releases

The included recomplauncher.json requests the matching user-owned ROM and passes it directly to the launcher. RecompLauncher stores this game's settings, manual and automatic saves, screenshots, and logs in its dedicated data folder. Its game page exposes display mode, output resolutions from 320 x 240 through 3840 x 2160 4K and 7680 x 4320 8K, nearest-neighbour integer upscaling from 1x to 20x or automatic maximum-fit, scaling/filter, speed, palette, audio, volume, CRT effects, brightness/contrast/saturation, controller deadzone, rewind length, turbo fire, phosphor persistence, performance/input overlays, and auto-resume settings. The game image keeps its correct 4:3 geometry; the optional 16:9 dashboard uses the unused side area instead of stretching the pixels. Fullscreen follows the monitor's active display mode.

The included .github/workflows/build.yml is configured for this project name and repository. Pushing this project to its own main branch builds and tests Linux x86_64, Apple Silicon macOS, and Windows x64, then publishes versioned releases: v1.0 initially, followed by automatic minor increments. The release contains a Linux AppImage and tarball, macOS DMG and ZIP, Windows EXE and ZIP, and SHA-256 checksums. The generated recomplauncher.json is attached as a standalone release asset and included in the platform archives. Pull requests build/test all platforms without publishing a release.

## Compatibility note

A successful build confirms that the generated source and launcher compile; it does not certify full gameplay compatibility. Generated native blocks are used whenever available; unresolved dynamic targets, including routines executed from RIOT RAM, use the bundled reference CPU one instruction at a time before native dispatch is retried. Fallback paths are slower and still require real-game validation. Test the actual game, expected controller, graphics, sound, reset behavior, and sustained play.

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

std::string make_workflow(const std::string& project_name) {
  std::string workflow=R"YAML(name: __GAME__ Build and Release
on:
  push:
    branches: [main]
  pull_request:
    branches: [main]
  workflow_dispatch:

permissions:
  contents: write

concurrency:
  group: __GAME__-2600-__REF__
  cancel-in-progress: false

jobs:
  version:
    name: Calculate next release version
    runs-on: ubuntu-24.04
    outputs:
      version: __VERSION_OUT__
      tag: __TAG_OUT__
    steps:
      - name: Increment the minor release number
        id: version
        env:
          GH_TOKEN: __TOKEN__
        shell: bash
        run: |
          set -euo pipefail
          latest_tag="$(gh release list --repo "$GITHUB_REPOSITORY" --limit 1 --exclude-drafts --exclude-pre-releases --json tagName --jq '.[0].tagName // ""')"
          if [[ -z "$latest_tag" ]]; then
            version="1.0"
          elif [[ "$latest_tag" =~ ^v?[0-9]+\.[0-9]+$ ]]; then
            major="$(printf '%s' "$latest_tag" | cut -d. -f1 | sed 's/^v//')"
            minor="$(printf '%s' "$latest_tag" | cut -d. -f2)"
            version="$major.$((10#$minor + 1))"
          else
            echo "::error::Latest release tag '$latest_tag' is not in the expected vMAJOR.MINOR format."
            exit 1
          fi
          tag="v$version"
          echo "version=$version" >> "$GITHUB_OUTPUT"
          echo "tag=$tag" >> "$GITHUB_OUTPUT"
          echo "Next __GAME__ release: $tag" >> "$GITHUB_STEP_SUMMARY"

  linux:
    name: Linux x86_64 build and AppImage
    needs: version
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v4
      - name: Install SDL3 desktop build dependencies
        run: |
          sudo apt-get update
          sudo apt-get install -y \
            libasound2-dev libdbus-1-dev libdecor-0-dev libdrm-dev \
            libegl1-mesa-dev libgbm-dev libgl1-mesa-dev libgles2-mesa-dev \
            libibus-1.0-dev libpulse-dev libudev-dev libwayland-dev \
            libx11-dev libxcursor-dev libxext-dev libxfixes-dev \
            libxi-dev libxinerama-dev libxkbcommon-dev libxrandr-dev \
            libxss-dev libxtst-dev
      - name: Configure
        run: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGAME_LAUNCHER_STATIC_SDL=ON
      - name: Build
        run: cmake --build build --config Release --parallel 2
      - name: Test native startup and session tools
        run: ctest --test-dir build -C Release --output-on-failure
      - name: Install and package Linux build
        env:
          VERSION: __VERSION_ENV__
        shell: bash
        run: |
          set -euo pipefail
          STAGE="$RUNNER_TEMP/game-stage"
          APPDIR="$RUNNER_TEMP/Game.AppDir"
          mkdir -p "$STAGE" "$APPDIR/usr/bin" "$APPDIR/usr/share/applications" \
            "$APPDIR/usr/share/icons/hicolor/scalable/apps" dist
          cmake --install build --prefix "$STAGE"
          test -s recomplauncher.json
          cp recomplauncher.json "$STAGE/recomplauncher.json"
          cp recomplauncher.json "$APPDIR/recomplauncher.json"
          cp "$STAGE/bin/game-launcher" "$APPDIR/usr/bin/game-launcher"
          chmod +x "$APPDIR/usr/bin/game-launcher"
          cat > "$APPDIR/usr/share/applications/game.desktop" <<'EOF'
          [Desktop Entry]
          Type=Application
          Name=__GAME__ Atari 2600 Recomp
          Comment=Native Atari 2600 game recompilation
          Exec=game-launcher
          Icon=game
          Categories=Game;ArcadeGame;
          Terminal=false
          EOF
          cat > "$APPDIR/usr/share/icons/hicolor/scalable/apps/game.svg" <<'EOF'
          <svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 256 256">
            <rect width="256" height="256" rx="42" fill="#252b46"/>
            <rect x="30" y="30" width="196" height="196" rx="24" fill="#e76f32"/>
            <path d="M56 74h144v108H56z" fill="#171b2d" stroke="#fff" stroke-width="9"/>
            <path d="M91 112h74M91 145h74" stroke="#fff" stroke-width="11" stroke-linecap="round"/>
            <circle cx="78" cy="204" r="9" fill="#fff"/><circle cx="178" cy="204" r="9" fill="#fff"/>
          </svg>
          EOF
          curl -fsSL --retry 3 \
            https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage \
            -o "$RUNNER_TEMP/linuxdeploy.AppImage"
          chmod +x "$RUNNER_TEMP/linuxdeploy.AppImage"
          (
            cd dist
            APPIMAGE_EXTRACT_AND_RUN=1 "$RUNNER_TEMP/linuxdeploy.AppImage" \
              --appdir "$APPDIR" \
              --executable "$APPDIR/usr/bin/game-launcher" \
              --desktop-file "$APPDIR/usr/share/applications/game.desktop" \
              --icon-file "$APPDIR/usr/share/icons/hicolor/scalable/apps/game.svg" \
              --output appimage
          )
          APPIMAGE_PATH="$(find dist -maxdepth 1 -type f -name '*.AppImage' -print -quit)"
          if [[ -z "$APPIMAGE_PATH" ]]; then
            echo "::error::linuxdeploy did not produce an AppImage."
            exit 1
          fi
          mv "$APPIMAGE_PATH" "dist/__GAME__-v$VERSION-linux-x86_64.AppImage"
          tar -C "$STAGE" -czf "dist/__GAME__-v$VERSION-linux-x86_64.tar.gz" .
      - uses: actions/upload-artifact@v4
        with:
          name: __GAME__-linux
          path: dist/*
          if-no-files-found: error
          retention-days: 7

  macos:
    name: macOS arm64 build and DMG
    needs: version
    runs-on: macos-15
    steps:
      - uses: actions/checkout@v4
      - name: Verify Apple Silicon runner
        run: |
          test "$(uname -m)" = "arm64"
          echo "Building native Apple Silicon arm64 binary."
      - name: Configure
        run: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 -DGAME_LAUNCHER_STATIC_SDL=ON
      - name: Build
        run: cmake --build build --config Release --parallel 2
      - name: Test native startup and session tools
        run: ctest --test-dir build -C Release --output-on-failure
      - name: Install and package macOS app
        env:
          VERSION: __VERSION_ENV__
        shell: bash
        run: |
          set -euo pipefail
          STAGE="$RUNNER_TEMP/game-stage"
          mkdir -p "$STAGE" dist
          cmake --install build --prefix "$STAGE"
          test -s recomplauncher.json
          cp recomplauncher.json "$STAGE/recomplauncher.json"
          APP_PATH="$(find "$STAGE" -maxdepth 2 -type d -name '*.app' -print -quit)"
          if [[ -z "$APP_PATH" ]]; then
            echo "::error::CMake install did not produce a macOS .app bundle."
            find "$STAGE" -maxdepth 3 -print
            exit 1
          fi
          ditto -c -k --sequesterRsrc --keepParent "$STAGE" \
            "dist/__GAME__-v$VERSION-macos-arm64.zip"
          hdiutil create -volname "__GAME__ Atari 2600 Recomp" \
            -srcfolder "$STAGE" -ov -format UDZO \
            "dist/__GAME__-v$VERSION-macos-arm64.dmg"
      - uses: actions/upload-artifact@v4
        with:
          name: __GAME__-macos-arm64
          path: dist/*
          if-no-files-found: error
          retention-days: 7

  windows:
    name: Windows x64 build and EXE
    needs: version
    runs-on: windows-2025
    steps:
      - uses: actions/checkout@v4
      - name: Configure
        run: cmake -S . -B build -A x64 -DGAME_LAUNCHER_STATIC_SDL=ON
      - name: Build
        run: cmake --build build --config Release --parallel 2
      - name: Test native startup and session tools
        run: ctest --test-dir build -C Release --output-on-failure
      - name: Install and package Windows build
        env:
          VERSION: __VERSION_ENV__
        shell: pwsh
        run: |
          $stage = Join-Path $env:RUNNER_TEMP "game-stage"
          New-Item -ItemType Directory -Force -Path $stage, "dist" | Out-Null
          cmake --install build --config Release --prefix $stage
          if (-not (Test-Path "recomplauncher.json")) { throw "recomplauncher.json is missing from the source checkout." }
          Copy-Item "recomplauncher.json" (Join-Path $stage "recomplauncher.json")
          $exe = Join-Path $stage "bin/game-launcher.exe"
          if (-not (Test-Path $exe)) {
            Get-ChildItem -Recurse $stage
            throw "CMake install did not produce bin/game-launcher.exe."
          }
          $version = $env:VERSION
          Copy-Item $exe "dist/__GAME__-v$version-windows-x64.exe"
          Compress-Archive -Path (Join-Path $stage "*") -DestinationPath "dist/__GAME__-v$version-windows-x64.zip" -Force
      - uses: actions/upload-artifact@v4
        with:
          name: __GAME__-windows-x64
          path: dist/*
          if-no-files-found: error
          retention-days: 7

  publish:
    name: Publish versioned GitHub Release
    if: github.event_name != 'pull_request' && github.ref == 'refs/heads/main'
    needs: [version, linux, macos, windows]
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v4
      - name: Download all platform packages
        uses: actions/download-artifact@v4
        with:
          pattern: __GAME__-*
          path: release-assets
          merge-multiple: true
      - name: Generate checksums and publish release
        env:
          GH_TOKEN: __TOKEN__
          VERSION: __VERSION_ENV__
          TAG: __TAG_ENV__
        shell: bash
        run: |
          set -euo pipefail
          test -s recomplauncher.json
          jq empty recomplauncher.json
          cp recomplauncher.json release-assets/recomplauncher.json
          test -n "$(find release-assets -maxdepth 1 -type f -print -quit)"
          (
            cd release-assets
            sha256sum * > SHA256SUMS.txt
          )
          notes="Experimental native recompilation build. The release includes Linux x86_64 AppImage/tarball, Apple Silicon macOS DMG/ZIP, and Windows x64 EXE/ZIP. No ROM is included. CI verifies compilation and a synthetic native-startup fixture; it does not certify full gameplay compatibility."
          gh release create "$TAG" release-assets/* \
            --repo "$GITHUB_REPOSITORY" \
            --title "__GAME__ Atari 2600 Recomp v$VERSION" \
            --notes "$notes" \
            --target "$GITHUB_SHA" \
            --latest
          echo "Published $TAG" >> "$GITHUB_STEP_SUMMARY"
)YAML";
  const auto expression = [](const std::string& value) {
    return std::string("$") + "{{ " + value + " }}";
  };
  const auto replace_all = [](std::string& text,const std::string& marker,
                              const std::string& replacement) {
    std::size_t position=0;
    while ((position=text.find(marker,position))!=std::string::npos) {
      text.replace(position,marker.size(),replacement);
      position+=replacement.size();
    }
  };
  replace_all(workflow,"__GAME__",project_name);
  replace_all(workflow,"__REF__",expression("github.ref"));
  replace_all(workflow,"__VERSION_OUT__",expression("steps.version.outputs.version"));
  replace_all(workflow,"__TAG_OUT__",expression("steps.version.outputs.tag"));
  replace_all(workflow,"__TOKEN__",expression("github.token"));
  replace_all(workflow,"__VERSION_ENV__",expression("needs.version.outputs.version"));
  replace_all(workflow,"__TAG_ENV__",expression("needs.version.outputs.tag"));
  return workflow;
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
    {"include/atari2600/cpu6507.hpp","include/atari2600/cpu6507.hpp"},
    {"include/atari2600/machine.hpp","include/atari2600/machine.hpp"},
    {"include/atari2600/native6507.hpp","include/atari2600/native6507.hpp"},
    {"src/cartridge.cpp","src/runtime/cartridge.cpp"},
    {"src/hash.cpp","src/runtime/hash.cpp"},
    {"src/cpu6507.cpp","src/runtime/cpu6507.cpp"},
    {"src/machine.cpp","src/runtime/machine.cpp"},
    {"src/machine_reference.cpp","src/runtime/machine_reference.cpp"},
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
      !write("recomplauncher.json",make_recomplauncher_json(project_name)) ||
      !write("README.md",make_readme(project_name,cartridge)) ||
      !write("LICENSE.template",
          "Choose a license only if you have rights to redistribute all generated code/data.\n") ||
      !write("THIRD_PARTY_NOTICES.md",
          "SDL3 is used by the standalone launcher under its zlib license: https://github.com/libsdl-org/SDL.\n"
          "Dear ImGui is used for the launcher options interface under the MIT license: https://github.com/ocornut/imgui.\n") ||
      !write(".gitignore","build/\n.DS_Store\n*.user\n") ||
      !write(".github/workflows/build.yml",make_workflow(project_name)) ||
      !write("reports/analysis.json",analysis.to_json(cartridge)) ||
      !write("reports/source-map.json",make_source_map(analysis)) ||
      !write("reports/symbols.csv",make_symbols_csv(analysis)) ||
      !write("reports/compatibility.md",
          "Status: native code generated; real gameplay is not yet certified.\n"
          "Static analysis only covers reachable, statically resolved code paths.\n"
          "Static analysis misses dynamic targets; generated games use the reference CPU for unresolved program counters.\n")) {
    std::filesystem::remove_all(project,ec);
    result.project_directory.clear();
    return result;
  }
  result.success=true;
  return result;
}
} // namespace atari2600
