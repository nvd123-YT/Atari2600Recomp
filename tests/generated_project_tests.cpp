#include "launcher/game_api.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
bool write_fixture_rom(const std::filesystem::path& path) {
  std::vector<std::uint8_t> rom(4096,0xea);
  constexpr std::array<std::uint8_t,9> program{
    0xa9,0x4e,0x85,0x09,0x85,0x09,0x4c,0x04,0xf0
  };
  std::copy(program.begin(),program.end(),rom.begin());
  rom[4092]=0x00;
  rom[4093]=0xf0;
  std::ofstream output(path,std::ios::binary|std::ios::trunc);
  if(!output) return false;
  output.write(reinterpret_cast<const char*>(rom.data()),
               static_cast<std::streamsize>(rom.size()));
  return static_cast<bool>(output);
}
}

int main() {
  auto game=recomp::create_game();
  assert(game);
  assert(!game->is_loaded());
  assert(game->last_error().empty());

  const auto wrong_path=std::filesystem::temp_directory_path()/
      "atari2600-generated-project-wrong-rom.bin";
  {
    std::ofstream output(wrong_path,std::ios::binary|std::ios::trunc);
    assert(output);
    const std::array<std::uint8_t,4096> wrong_rom{};
    output.write(reinterpret_cast<const char*>(wrong_rom.data()),
                 static_cast<std::streamsize>(wrong_rom.size()));
    assert(output);
  }
  assert(!game->load_game_file(wrong_path));
  assert(!game->is_loaded());
  assert(game->last_error().find("does not match")!=std::string_view::npos);
  std::error_code ignored;
  std::filesystem::remove(wrong_path,ignored);

  // This test executable is generated from the matching synthetic ROM fixture.
  const auto valid_path=std::filesystem::temp_directory_path()/
      "atari2600-generated-project-valid-rom.a26";
  assert(write_fixture_rom(valid_path));
  assert(game->load_game_file(valid_path));
  assert(game->is_loaded());
  assert(game->last_error().empty());
  std::filesystem::remove(valid_path,ignored);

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

  std::vector<std::uint8_t> saved_state;
  std::string state_error;
  assert(game->save_state(saved_state,state_error));
  assert(state_error.empty()&&!saved_state.empty());
  const std::vector<std::uint32_t> saved_pixels(frame.argb_pixels.begin(),frame.argb_pixels.end());

  input.joysticks[0].left=true;
  input.joysticks[0].fire=true;
  input.paddles={0,64,128,255};
  input.paddle_fire[0]=true;
  input.difficulty_b={true,false};
  input.color_pressed=true;
  game->run_frame(input);
  assert(game->last_error().empty());
  assert(game->load_state(saved_state,state_error));
  assert(state_error.empty());
  const auto restored=game->video_frame();
  assert(std::equal(saved_pixels.begin(),saved_pixels.end(),restored.argb_pixels.begin()));
  auto corrupted=saved_state;
  corrupted.back()^=0x01U;
  assert(!game->load_state(corrupted,state_error));
  assert(!state_error.empty());
  return 0;
}
