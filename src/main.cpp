#include "atari2600/cartridge.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <filesystem>
#include <mutex>
#include <string>

namespace {
struct AppState {
  atari2600::Cartridge cartridge;
  std::string error;
  bool loaded{false};
  std::mutex mutex;
};

const SDL_DialogFileFilter kRomFilters[] = {
    {"Atari 2600 ROMs", "a26;bin;rom;2k;4k"},
    {"All files", "*"}
};

void SDLCALL on_file_selected(void* userdata, const char* const* files, int) {
  auto& state = *static_cast<AppState*>(userdata);
  std::lock_guard lock(state.mutex);
  if (files == nullptr) {
    state.error = SDL_GetError();
    state.loaded = false;
    return;
  }
  if (files[0] == nullptr) return;

  const auto result = atari2600::load_cartridge(std::filesystem::path(files[0]));
  if (!result) {
    state.error = result.error;
    state.loaded = false;
    return;
  }
  state.cartridge = result.cartridge;
  state.error.clear();
  state.loaded = true;
}
} // namespace

int main() {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;

  SDL_Window* window = SDL_CreateWindow(
      "Atari 2600 Recomp", 1000, 680,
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

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  if (!ImGui_ImplSDL3_InitForSDLRenderer(window, renderer) ||
      !ImGui_ImplSDLRenderer3_Init(renderer)) {
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  AppState state;
  bool running = true;
  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL3_ProcessEvent(&event);
      if (event.type == SDL_EVENT_QUIT) running = false;
    }

    ImGui_ImplSDL3_NewFrame();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui::NewFrame();

    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("Atari 2600 Recomp", nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);

    ImGui::TextUnformatted("Atari 2600 game library");
    ImGui::TextDisabled("GUI and CLI share the same cartridge and runtime libraries.");
    ImGui::Separator();

    if (ImGui::Button("Open ROM...", ImVec2(150, 36))) {
      SDL_ShowOpenFileDialog(on_file_selected, &state, window, kRomFilters, 2, nullptr, false);
    }

    std::string error;
    atari2600::Cartridge cartridge;
    bool loaded = false;
    {
      std::lock_guard lock(state.mutex);
      error = state.error;
      cartridge = state.cartridge;
      loaded = state.loaded;
    }

    ImGui::Spacing();
    if (!error.empty()) {
      ImGui::TextColored(ImVec4(1.0F, 0.35F, 0.30F, 1.0F), "%s", error.c_str());
    }

    if (loaded) {
      ImGui::BeginChild("CartridgeDetails", ImVec2(0, 220), true);
      ImGui::Text("Loaded: %s", cartridge.source.filename().string().c_str());
      ImGui::Text("ROM size: %zu bytes (%zu KiB)", cartridge.size(), cartridge.size() / 1024);
      ImGui::Text("Cartridge type: %s", cartridge.size() == 4096 ? "4K linear" : "2K linear");
      ImGui::Text("Reset vector: $%04X", cartridge.reset_vector);
      ImGui::Separator();
      ImGui::TextUnformatted("SHA-256");
      ImGui::InputText("##sha256", const_cast<char*>(cartridge.sha256.c_str()),
                       cartridge.sha256.size() + 1,
                       ImGuiInputTextFlags_ReadOnly);
      ImGui::SameLine();
      if (ImGui::Button("Copy hash")) {
        SDL_SetClipboardText(cartridge.sha256.c_str());
      }
      ImGui::TextColored(ImVec4(0.45F, 0.85F, 0.55F, 1.0F), "Cartridge validation passed.");
      ImGui::EndChild();
    } else {
      ImGui::BeginChild("Welcome", ImVec2(0, 180), true);
      ImGui::TextWrapped("Open a legally obtained .a26, .bin, or .rom image to inspect it. "
                         "The first target is standard 2 KiB and 4 KiB cartridges.");
      ImGui::TextWrapped("The ROM inspector reports a SHA-256 digest so you can identify "
                         "an exact dump and compare it with test records.");
      ImGui::EndChild();
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Initial game compatibility targets");
    ImGui::BulletText("Oink!");
    ImGui::BulletText("Barnstorming");
    ImGui::BulletText("Pitfall!");
    ImGui::BulletText("Yars' Revenge");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextWrapped("Current development stage: cartridge loading, validation, and hashing. "
                       "6507 execution, cycle-accurate TIA video/audio, and native recompilation "
                       "are not implemented yet. A loaded ROM is not playable until those "
                       "components are complete.");

    ImGui::End();
    ImGui::Render();

    SDL_SetRenderDrawColor(renderer, 20, 23, 30, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderPresent(renderer);
  }

  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
