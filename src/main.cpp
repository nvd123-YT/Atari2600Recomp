#include "atari2600/cartridge.hpp"
#include <SDL3/SDL.h>
#include <iostream>
int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: atari2600-recomp <game.rom>\nInitial support: raw 2 KiB and 4 KiB ROMs.\n";
    return 2;
  }
  auto result = atari2600::load_cartridge(argv[1]);
  if (!result) { std::cerr << "ROM error: " << result.error << '\n'; return 1; }
  const auto& cart = result.cartridge;
  std::cout << "Loaded " << cart.source.filename().string() << " (" << cart.size()
            << " bytes)\nReset vector: $" << std::hex << cart.reset_vector << std::dec << '\n';
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
    std::cerr << "SDL initialization failed: " << SDL_GetError() << '\n'; return 1;
  }
  SDL_Window* window = SDL_CreateWindow("Atari 2600 Recomp — runtime under development", 640, 480, SDL_WINDOW_RESIZABLE);
  if (!window) { std::cerr << "Window creation failed: " << SDL_GetError() << '\n'; SDL_Quit(); return 1; }
  std::cout << "Cartridge loaded. CPU/TIA execution is not implemented yet.\n";
  bool running = true;
  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) if (event.type == SDL_EVENT_QUIT) running = false;
    SDL_Delay(16);
  }
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
