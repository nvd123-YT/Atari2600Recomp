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

  // Paddle INPT0 uses the analog resistance to control how long the capacitor
  // takes to charge after VBLANK releases the dump circuit.
  const auto make_paddle_rom = [] {
    std::vector<std::uint8_t> bytes(4096,0xea);
    const std::uint8_t code[] = {
        0xa9,0x80,0x85,0x01,      // dump paddle capacitors
        0xa9,0x00,0x85,0x01,      // begin charging
        0xa2,0x20,                // LDX #$20
        0xca,0xd0,0xfd,            // delay: DEX / BNE delay
        0xad,0x08,0x00,           // LDA INPT0
        0x30,0x07,                // BMI charged
        0xa9,0x00,0x85,0x09,      // not charged: black background
        0x4c,0x00,0xf0,           // restart
        0xa9,0x4e,0x85,0x09,      // charged: visible background
        0x4c,0x00,0xf0            // restart
    };
    std::copy(std::begin(code),std::end(code),bytes.begin());
    bytes[4092]=0x00;
    bytes[4093]=0xf0;
    return bytes;
  };

  auto fast_paddle_cart = atari2600::parse_cartridge(make_paddle_rom());
  assert(fast_paddle_cart);
  atari2600::AtariMachine fast_paddle;
  assert(fast_paddle.load(fast_paddle_cart.cartridge));
  fast_paddle.set_paddle(0,0);
  const auto fast_result = fast_paddle.run_frame();
  assert(fast_result.ok && fast_result.frame_advanced);
  const auto fast_pixels = fast_paddle.framebuffer();
  const auto fast_colored = std::count_if(fast_pixels.begin(),fast_pixels.end(),
      [](std::uint32_t pixel) { return pixel != 0xff000000U; });
  assert(fast_colored > 1000);

  auto slow_paddle_cart = atari2600::parse_cartridge(make_paddle_rom());
  assert(slow_paddle_cart);
  atari2600::AtariMachine slow_paddle;
  assert(slow_paddle.load(slow_paddle_cart.cartridge));
  slow_paddle.set_paddle(0,255);
  const auto slow_result = slow_paddle.run_frame();
  assert(slow_result.ok && slow_result.frame_advanced);
  const auto slow_pixels = slow_paddle.framebuffer();
  const auto slow_colored = std::count_if(slow_pixels.begin(),slow_pixels.end(),
      [](std::uint32_t pixel) { return pixel != 0xff000000U; });
  assert(slow_colored < 1000);
  assert(fast_paddle.paddle_position(0)==0);
  assert(slow_paddle.paddle_position(0)==255);
  return 0;
}
