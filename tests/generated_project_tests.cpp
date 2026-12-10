#include "launcher/game_api.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>

int main() {
  auto game=recomp::create_game();
  assert(game);
  assert(game->last_error().empty());

  recomp::InputState input;
  for (int frame_index=0;frame_index<2;++frame_index) {
    game->run_frame(input);
    assert(game->last_error().empty());
  }

  const auto frame=game->video_frame();
  assert(frame.width==160);
  assert(frame.height==192);
  assert(frame.pitch_bytes==160U*sizeof(std::uint32_t));
  assert(frame.argb_pixels.size()==160U*192U);
  const auto visible=std::count_if(frame.argb_pixels.begin(),frame.argb_pixels.end(),
      [](std::uint32_t pixel) { return pixel!=0xff000000U; });
  assert(visible>1000);

  // The generated adapter forwards joystick and four independent paddle
  // values to the native machine. The game-loop path remains native-only.
  input.joysticks[0].left=true;
  input.joysticks[0].fire=true;
  input.paddles={0,64,128,255};
  input.paddle_fire[0]=true;
  game->run_frame(input);
  assert(game->last_error().empty());
  return 0;
}
