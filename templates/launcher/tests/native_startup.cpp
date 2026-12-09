#include "launcher/game_api.hpp"

#include <cassert>
#include <cstdint>

int main() {
  auto game=recomp::create_game();
  assert(game);
  assert(game->last_error().empty());
  recomp::InputState input;
  for (int i=0;i<2;++i) {
    game->run_frame(input);
    assert(game->last_error().empty());
  }
  const auto frame=game->video_frame();
  assert(frame.width==160);
  assert(frame.height==262);
  assert(frame.argb_pixels.size()==160U*262U);
  return 0;
}
