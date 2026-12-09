#include "atari2600/cartridge.hpp"
#include "atari2600/machine.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <filesystem>
#include <string>

namespace {
struct AppState {
  atari2600::AtariMachine machine;
  std::string error;
  std::string runtime_error;
  bool loaded{false};
  bool playing{false};
  atari2600::JoystickState joystick;
};

const SDL_DialogFileFilter kRomFilters[] = {
    {"Atari 2600 ROMs", "a26;bin;rom;2k;4k"},
    {"All files", "*"}
};

void update_joystick(AppState& state) {
  state.machine.set_joystick(0,state.joystick);
}

void SDLCALL on_file_selected(void* userdata, const char* const* files, int) {
  auto& state = *static_cast<AppState*>(userdata);
  if (files == nullptr) {
    state.error = SDL_GetError();
    return;
  }
  if (files[0] == nullptr) return;

  const auto result = atari2600::load_cartridge(std::filesystem::path(files[0]));
  if (!result) {
    state.error = result.error;
    state.loaded = false;
    state.playing = false;
    return;
  }
  if (!state.machine.load(result.cartridge)) {
    state.error = std::string(state.machine.last_error());
    state.loaded = false;
    state.playing = false;
    return;
  }
  state.error.clear();
  state.runtime_error.clear();
  state.loaded = true;
  state.playing = false;
}
}

int main() {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) return 1;

  SDL_Window* window = SDL_CreateWindow(
      "Atari 2600 Recomp", 1280, 820,
      SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (window == nullptr) {
    SDL_Quit();
    return 1;
  }

  SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
  if (renderer == nullptr) {
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  SDL_Texture* game_texture = SDL_CreateTexture(
      renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,
      atari2600::AtariMachine::ScreenWidth,atari2600::AtariMachine::NtscHeight);
  if (game_texture == nullptr) {
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  if (!ImGui_ImplSDL3_InitForSDLRenderer(window, renderer) ||
      !ImGui_ImplSDLRenderer3_Init(renderer)) {
    ImGui::DestroyContext();
    SDL_DestroyTexture(game_texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  AppState state;
  bool running = true;
  bool request_frame_step = false;

  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL3_ProcessEvent(&event);
      if (event.type == SDL_EVENT_QUIT) running = false;
      if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
        const bool pressed = event.type == SDL_EVENT_KEY_DOWN;
        switch (event.key.key) {
          case SDLK_UP: state.joystick.up = pressed; update_joystick(state); break;
          case SDLK_DOWN: state.joystick.down = pressed; update_joystick(state); break;
          case SDLK_LEFT: state.joystick.left = pressed; update_joystick(state); break;
          case SDLK_RIGHT: state.joystick.right = pressed; update_joystick(state); break;
          case SDLK_SPACE: case SDLK_Z: state.joystick.fire = pressed; update_joystick(state); break;
          default: break;
        }
      }
    }

    if (state.loaded && (state.playing || request_frame_step)) {
      const auto run = state.machine.run_frame();
      if (!run.ok) {
        state.runtime_error = run.error;
        state.playing = false;
      }
      request_frame_step = false;
    }

    if (state.loaded) {
      const auto pixels = state.machine.framebuffer();
      SDL_UpdateTexture(game_texture,nullptr,pixels.data(),
                        atari2600::AtariMachine::ScreenWidth *
                        static_cast<int>(sizeof(std::uint32_t)));
    }

    ImGui_ImplSDL3_NewFrame();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(0,0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("Atari 2600 Recomp",nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);

    ImGui::TextUnformatted("ATARI 2600 RECOMP");
    ImGui::SameLine();
    ImGui::TextDisabled("Interpreter-based hardware test runtime");
    ImGui::Separator();

    if (ImGui::Button("Open ROM...",ImVec2(130,32))) {
      SDL_ShowOpenFileDialog(on_file_selected,&state,window,kRomFilters,2,nullptr,false);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!state.loaded);
    if (ImGui::Button(state.playing ? "Pause" : "Play",ImVec2(90,32))) {
      state.playing = !state.playing;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset",ImVec2(90,32))) {
      state.machine.reset();
      state.runtime_error.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button("Step Frame",ImVec2(110,32))) {
      request_frame_step = true;
      state.playing = false;
    }
    ImGui::EndDisabled();

    if (!state.error.empty()) {
      ImGui::TextColored(ImVec4(1.0F,0.35F,0.30F,1.0F),"%s",state.error.c_str());
    }
    if (!state.runtime_error.empty()) {
      ImGui::TextColored(ImVec4(1.0F,0.55F,0.25F,1.0F),"%s",state.runtime_error.c_str());
    }

    ImGui::Separator();
    ImGui::BeginChild("RuntimeLayout",ImVec2(0,0),false);
    ImGui::BeginChild("GameViewport",ImVec2(0,0),true);
    if (state.loaded) {
      const auto available = ImGui::GetContentRegionAvail();
      const float aspect = static_cast<float>(atari2600::AtariMachine::ScreenWidth) /
                           static_cast<float>(atari2600::AtariMachine::NtscHeight);
      const float height = std::max(1.0F,std::min(available.y,available.x / aspect));
      const float width = height * aspect;
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0F,(available.x-width)*0.5F));
      ImGui::Image((ImTextureID)(intptr_t)game_texture,ImVec2(width,height));

      ImGui::Separator();
      const auto& cart = state.machine.cartridge();
      const auto& cpu = state.machine.cpu_state();
      ImGui::Text("ROM: %s | %zu bytes | frame %llu",
                  cart.source.filename().string().c_str(),cart.size(),
                  static_cast<unsigned long long>(state.machine.frame_count()));
      ImGui::Text("CPU  PC=$%04X  A=$%02X  X=$%02X  Y=$%02X  SP=$%02X  P=$%02X  cycles=%llu",
                  cpu.pc,cpu.a,cpu.x,cpu.y,cpu.sp,cpu.status,
                  static_cast<unsigned long long>(cpu.cycles));
      ImGui::TextDisabled("Keyboard: arrow keys move, Space/Z fire. Gamepad mapping is not wired yet.");
    } else {
      ImGui::TextWrapped("Open a legally obtained 2 KiB or 4 KiB linear cartridge. "
                         "The shared CPU/system bus/TIA runtime will execute one frame at a time. "
                         "This is an early test runtime: audio, several TIA edge cases, undocumented "
                         "opcodes, and bank switching are not complete.");
      ImGui::Spacing();
      ImGui::TextUnformatted("Initial compatibility targets");
      ImGui::BulletText("Oink!");
      ImGui::BulletText("Barnstorming");
      ImGui::BulletText("Pitfall!");
      ImGui::BulletText("Yars' Revenge");
    }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::End();

    ImGui::Render();
    SDL_SetRenderDrawColor(renderer,18,21,28,255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),renderer);
    SDL_RenderPresent(renderer);

    if (state.playing) SDL_Delay(1);
  }

  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_DestroyTexture(game_texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
