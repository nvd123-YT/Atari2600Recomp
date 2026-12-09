#include "atari2600/machine.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <utility>

int main() {
  std::vector<std::uint8_t> rom(4096,0xea);
  // Configure a tone on TIA channel 0, then set the playfield background.
  // The loop is long-lived and should keep producing CPU/TIA clocks.
  const std::uint8_t program[] = {
      0xa9,0x0f,0x85,0x19,  // LDA #$0F ; STA AUDV0
      0xa9,0x04,0x85,0x15,  // LDA #$04 ; STA AUDC0 (tone)
      0xa9,0x00,0x85,0x17,  // LDA #$00 ; STA AUDF0
      0xa9,0x4e,0x85,0x09,  // LDA #$4E ; STA COLUBK
      0x4c,0x00,0xf0         // JMP $F000
  };
  std::copy(std::begin(program),std::end(program),rom.begin());
  rom[4092] = 0x00;
  rom[4093] = 0xf0;

  const auto parsed = atari2600::parse_cartridge(std::move(rom));
  assert(parsed);

  atari2600::AtariMachine machine;
  assert(machine.load(parsed.cartridge));
  assert(machine.cpu_state().pc == 0xf000);
  const auto result = machine.run_frame();
  assert(result.ok);
  assert(result.frame_advanced);
  assert(machine.frame_count() == 1);
  assert(machine.cpu_cycles() > 19000);

  const auto frame = machine.framebuffer();
  assert(frame.size() == static_cast<std::size_t>(
      atari2600::AtariMachine::ScreenWidth * atari2600::AtariMachine::NtscHeight));
  const auto colored = std::count_if(frame.begin(),frame.end(),
      [](std::uint32_t pixel) { return pixel != 0xff000000U; });
  assert(colored > 1000);

  const auto audio = machine.take_audio_samples();
  assert(audio.size() >= 780 && audio.size() <= 820);
  const auto audible = std::count_if(audio.begin(),audio.end(),
      [](float sample) { return std::fabs(sample) > 0.01F; });
  assert(audible > 100);

  std::string error;
  assert(machine.save_frame_ppm("atari2600-machine-test.ppm",error));

  // A second ROM reads joystick-left from RIOT SWCHA and selects a visible
  // background color only while the active-low joystick direction is pressed.
  std::vector<std::uint8_t> input_rom(4096,0xea);
  const std::uint8_t input_program[] = {
      0xad,0x80,0x02,       // LDA SWCHA
      0x29,0x40,            // AND #$40 (player 0 left)
      0xd0,0x07,            // BNE no-left
      0xa9,0x4e,0x85,0x09,  // pressed: bright background
      0x4c,0x00,0xf0,       // JMP loop
      0xa9,0x00,0x85,0x09,  // no-left: black background
      0x4c,0x00,0xf0
  };
  std::copy(std::begin(input_program),std::end(input_program),input_rom.begin());
  input_rom[4092] = 0x00;
  input_rom[4093] = 0xf0;
  const auto input_cart = atari2600::parse_cartridge(std::move(input_rom));
  assert(input_cart);

  atari2600::AtariMachine input_machine;
  assert(input_machine.load(input_cart.cartridge));
  input_machine.set_joystick(0,{.left=true});
  const auto input_frame = input_machine.run_frame();
  assert(input_frame.ok && input_frame.frame_advanced);
  const auto input_pixels = input_machine.framebuffer();
  const auto input_colored = std::count_if(input_pixels.begin(),input_pixels.end(),
      [](std::uint32_t pixel) { return pixel != 0xff000000U; });
  assert(input_colored > 1000);
  return 0;
}
