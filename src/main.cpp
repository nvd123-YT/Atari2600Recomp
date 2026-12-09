#include "atari2600/cartridge.hpp"
#include "atari2600/machine.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>

namespace {
struct AppState {
  atari2600::AtariMachine machine;
  SDL_Gamepad* gamepad{};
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

void set_gamepad_button(AppState& state, SDL_GamepadButton button, bool pressed) {
  switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: state.joystick.up = pressed; break;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: state.joystick.down = pressed; break;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: state.joystick.left = pressed; break;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: state.joystick.right = pressed; break;
    case SDL_GAMEPAD_BUTTON_SOUTH: state.joystick.fire = pressed; break;
    default: return;
  }
  update_joystick(state);
}

void queue_audio(SDL_AudioStream* stream, atari2600::AtariMachine& machine) {
  auto samples = machine.take_audio_samples();
  if (stream == nullptr || samples.empty()) return;
  const auto bytes = static_cast<int>(samples.size() * sizeof(float));
  if (!SDL_PutAudioStreamData(stream,samples.data(),bytes)) {
    SDL_Log("Could not queue TIA audio: %s",SDL_GetError());
  }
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
      "Atari 2600 Recomp",1280,820,
      SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (window == nullptr) {
    SDL_Quit();
    return 1;
  }

  SDL_Renderer* renderer = SDL_CreateRenderer(window,nullptr);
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

  const SDL_AudioSpec audio_spec{SDL_AUDIO_F32,1,48000};
  SDL_AudioStream* audio_stream = SDL_OpenAudioDeviceStream(
      SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&audio_spec,nullptr,nullptr);
  if (audio_stream != nullptr) {
    SDL_ResumeAudioStreamDevice(audio_stream);
  } else {
    SDL_Log("TIA audio output unavailable: %s",SDL_GetError());
  }

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  if (!ImGui_ImplSDL3_InitForSDLRenderer(window,renderer) ||
      !ImGui_ImplSDLRenderer3_Init(renderer)) {
    ImGui::DestroyContext();
    if (audio_stream != nullptr) SDL_DestroyAudioStream(audio_stream);
    SDL_DestroyTexture(game_texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  AppState state;
  int gamepad_count = 0;
  SDL_JoystickID* gamepad_ids = SDL_GetGamepads(&gamepad_count);
  if (gamepad_ids != nullptr && gamepad_count > 0) {
    state.gamepad = SDL_OpenGamepad(gamepad_ids[0]);
  }
  SDL_free(gamepad_ids);

  bool running = true;
  bool request_frame_step = false;
  Uint64 next_frame_deadline = SDL_GetTicksNS();
  constexpr Uint64 frame_period_ns = 1000000000ULL / 60ULL;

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

      if (event.type == SDL_EVENT_GAMEPAD_ADDED && state.gamepad == nullptr) {
        state.gamepad = SDL_OpenGamepad(event.gdevice.which);
      } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED && state.gamepad != nullptr &&
                 SDL_GetGamepadID(state.gamepad) == event.gdevice.which) {
        SDL_CloseGamepad(state.gamepad);
        state.gamepad = nullptr;
        state.joystick = {};
        update_joystick(state);
      } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                 event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        set_gamepad_button(state,static_cast<SDL_GamepadButton>(event.gbutton.button),
                           event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
      }
    }

    const Uint64 now = SDL_GetTicksNS();
    if (state.loaded && state.playing && now >= next_frame_deadline) {
      const auto run = state.machine.run_frame();
      queue_audio(audio_stream,state.machine);
      if (!run.ok) {
        state.runtime_error = run.error;
        state.playing = false;
      }
      next_frame_deadline = now + frame_period_ns;
    } else if (state.loaded && request_frame_step) {
      const auto run = state.machine.run_frame();
      queue_audio(audio_stream,state.machine);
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
      next_frame_deadline = SDL_GetTicksNS();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset",ImVec2(90,32))) {
      state.machine.reset();
      state.runtime_error.clear();
      next_frame_deadline = SDL_GetTicksNS();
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
      ImGui::TextDisabled("Keyboard: arrows + Space/Z. Gamepad: D-pad + South button.");
    } else {
      ImGui::TextWrapped("Open a legally obtained 2 KiB or 4 KiB linear cartridge. "
                         "The shared CPU/system bus/TIA runtime executes frame-by-frame. "
                         "This is an early test runtime: audio is approximate, some TIA edge "
                         "cases and undocumented opcodes are incomplete, and bank switching "
                         "is not supported.");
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
    SDL_Delay(1);
  }

  if (state.gamepad != nullptr) SDL_CloseGamepad(state.gamepad);
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  if (audio_stream != nullptr) SDL_DestroyAudioStream(audio_stream);
  SDL_DestroyTexture(game_texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
