#include "atari2600/machine.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <utility>


namespace {
atari2600::AtariMachine make_test_machine() {
  atari2600::AtariMachine machine;
  std::vector<std::uint8_t> bytes(4096,0xea);
  bytes[4092]=0x00;
  bytes[4093]=0xf0;
  auto cartridge=atari2600::parse_cartridge(std::move(bytes),"tia-video-test");
  assert(cartridge);
  assert(machine.load(std::move(cartridge.cartridge)));
  return machine;
}

void advance_bus(atari2600::CpuBus& bus,std::uint64_t& cycle,unsigned count) {
  for(unsigned i=0;i<count;++i) {
    bus.begin_instruction(cycle);
    bus.end_instruction(1);
    ++cycle;
  }
}
void write_bus(atari2600::CpuBus& bus,std::uint64_t& cycle,
               std::uint16_t address,std::uint8_t value) {
  bus.begin_instruction(cycle);
  bus.write(address,value,0);
  bus.end_instruction(1);
  ++cycle;
}
void test_interpreter_honors_wsync() {
  std::vector<std::uint8_t> rom(4096,0xea);
  // F000: LDA #$00; STA WSYNC; LDA #$0E; STA COLUBK; JMP $F008.
  const std::uint8_t program[] = {
      0xa9,0x00,0x85,0x02,0xa9,0x0e,0x85,0x09,0x4c,0x08,0xf0
  };
  std::copy(std::begin(program),std::end(program),rom.begin());
  rom[4092]=0x00;
  rom[4093]=0xf0;
  const auto parsed=atari2600::parse_cartridge(std::move(rom),"reference-wsync-timing");
  assert(parsed);
  atari2600::AtariMachine machine;
  assert(machine.load(parsed.cartridge));

  const auto load_a=machine.step_instruction();
  assert(load_a.supported);
  const auto wait_for_scanline=machine.step_instruction();
  assert(wait_for_scanline.supported);
  // Reset consumes seven cycles; LDA consumes two; STA WSYNC completes at
  // cycle 12, then waits 64 cycles until the next 76-cycle scanline.
  assert(machine.cpu_cycles()==76U);

  const auto frame=machine.run_frame();
  assert(frame.ok&&frame.frame_advanced);
  const auto pixels=machine.framebuffer();
  // The color write after WSYNC belongs to line 1, never the tail of line 0.
  assert(pixels[20U]==0xff000000U);
  assert(pixels[165U]==0xffecececU);
}

void test_console_switch_read_diagnostics() {
  std::vector<std::uint8_t> rom(4096,0xea);
  const std::uint8_t program[] = {
      0xad,0x82,0x02,       // LDA SWCHB (active-low console switches)
      0x4c,0x00,0xf0        // JMP $F000
  };
  std::copy(std::begin(program),std::end(program),rom.begin());
  rom[4092]=0x00;
  rom[4093]=0xf0;
  const auto parsed=atari2600::parse_cartridge(std::move(rom),"console-switch-diagnostics");
  assert(parsed);
  atari2600::AtariMachine machine;
  assert(machine.load(parsed.cartridge));

  machine.set_console_switches(0xfe); // Assert Atari RESET (SWCHB bit 0).
  const auto reset_frame=machine.run_frame();
  assert(reset_frame.ok&&reset_frame.frame_advanced);
  const auto reset=machine.input_diagnostics();
  assert(reset.swchb_reads>0);
  assert(reset.reset_asserted_reads>0);
  assert((reset.last_swchb&0x01U)==0U);

  machine.set_console_switches(0xff);
  const auto released_frame=machine.run_frame();
  assert(released_frame.ok&&released_frame.frame_advanced);
  const auto released=machine.input_diagnostics();
  assert(released.swchb_reads>reset.swchb_reads);
  assert(released.reset_asserted_reads==reset.reset_asserted_reads);
  assert((released.last_swchb&0x01U)!=0U);
}

void test_f8_f6_bank_switch_hotspots() {
  std::vector<std::uint8_t> f8(8192,0);
  std::fill(f8.begin(),f8.begin()+4096,0x30);
  std::fill(f8.begin()+4096,f8.end(),0x31);
  f8[4096+0xff8]=0xa1;
  f8[0xff8]=0xa0;
  f8[4096+0xff9]=0xb1;
  f8[0xff9]=0xb0;
  f8[8192-4]=0x00;
  f8[8192-3]=0xf0;
  const auto parsed_f8=atari2600::parse_cartridge(std::move(f8),"f8-hotspots");
  assert(parsed_f8);
  atari2600::AtariMachine f8_machine;
  assert(f8_machine.load(parsed_f8.cartridge));
  assert(f8_machine.cartridge_bank()==1);
  auto& f8_bus=f8_machine.native_cpu_bus();
  std::uint64_t cycle=f8_machine.cpu_cycles();
  f8_bus.begin_instruction(cycle);
  assert(f8_bus.read(0x1ff8,0)==0xa0);
  f8_bus.end_instruction(1);
  ++cycle;
  assert(f8_machine.cartridge_bank()==0);
  f8_bus.begin_instruction(cycle);
  assert(f8_bus.read(0x1ff9,0)==0xb1);
  f8_bus.end_instruction(1);
  ++cycle;
  assert(f8_machine.cartridge_bank()==1);
  f8_bus.begin_instruction(cycle);
  f8_bus.write(0x1ff8,0,0);
  f8_bus.end_instruction(1);
  ++cycle;
  assert(f8_machine.cartridge_bank()==0);
  f8_machine.reset();
  assert(f8_machine.cartridge_bank()==1);

  std::vector<std::uint8_t> f6(16384,0);
  for(std::size_t bank=0;bank<4;++bank)
    std::fill(f6.begin()+static_cast<std::ptrdiff_t>(bank*4096U),
              f6.begin()+static_cast<std::ptrdiff_t>((bank+1U)*4096U),
              static_cast<std::uint8_t>(0x40U+bank));
  const auto parsed_f6=atari2600::parse_cartridge(std::move(f6),"f6-hotspots");
  assert(parsed_f6);
  atari2600::AtariMachine f6_machine;
  assert(f6_machine.load(parsed_f6.cartridge));
  assert(f6_machine.cartridge_bank()==3);
  auto& f6_bus=f6_machine.native_cpu_bus();
  cycle=f6_machine.cpu_cycles();
  for(std::uint8_t bank=0;bank<4;++bank) {
    const auto hotspot=static_cast<std::uint16_t>(0x1ff6U+bank);
    f6_bus.begin_instruction(cycle);
    f6_bus.write(hotspot,0,0);
    f6_bus.end_instruction(1);
    ++cycle;
    assert(f6_machine.cartridge_bank()==bank);
  }

  // Save states restore the mapper's active bank, not just CPU/RAM/TIA state.
  f6_bus.begin_instruction(cycle);
  f6_bus.write(0x1ff6,0,0);
  f6_bus.end_instruction(1);
  ++cycle;
  assert(f6_machine.cartridge_bank()==0);
  std::vector<std::uint8_t> state;
  std::string error;
  assert(f6_machine.save_state(state,error));
  f6_bus.begin_instruction(cycle);
  f6_bus.write(0x1ff9,0,0);
  f6_bus.end_instruction(1);
  assert(f6_machine.cartridge_bank()==3);
  assert(f6_machine.load_state(state,error));
  assert(f6_machine.cartridge_bank()==0);
}

void test_ntsc_palette_lookup() {
  auto machine=make_test_machine();
  auto& bus=machine.native_cpu_bus();
  auto cycle=machine.cpu_cycles();
  // TIA color $1E is bright yellow in the standard NTSC palette.
  write_bus(bus,cycle,0x0009,0x1e);
  advance_bus(bus,cycle,40);
  assert(machine.framebuffer()[60]==0xfffcfc54U);
}
void test_vertical_delay_latch() {
  auto machine=make_test_machine();
  auto& bus=machine.native_cpu_bus();
  auto cycle=machine.cpu_cycles();
  write_bus(bus,cycle,0x0009,0x00); // Black background.
  write_bus(bus,cycle,0x0006,0x0e); // Bright neutral player 0.
  write_bus(bus,cycle,0x0025,0x01); // VDELP0 selects the delayed latch.
  write_bus(bus,cycle,0x001b,0x80); // GRP0: leftmost bit on.
  write_bus(bus,cycle,0x001c,0x00); // GRP1 strobe transfers GRP0 to delayed P0.
  write_bus(bus,cycle,0x001b,0x00); // New GRP0 changes; delayed P0 remains 0x80.
  advance_bus(bus,cycle,24);
  assert(machine.framebuffer()[40]==0xffecececU);
}
void test_hmove_blanks_only_eight_pixels() {
  auto machine=make_test_machine();
  auto& bus=machine.native_cpu_bus();
  auto cycle=machine.cpu_cycles();
  write_bus(bus,cycle,0x0009,0x0e); // Bright neutral NTSC background.
  write_bus(bus,cycle,0x002a,0x00); // HMOVE.
  advance_bus(bus,cycle,68);
  const auto pixels=machine.framebuffer();
  assert(pixels[0]==0xff000000U);
  assert(pixels[7]==0xff000000U);
  assert(pixels[8]==0xffecececU);
  assert(pixels[159]==0xffecececU);
}
void test_vsync_frame_sync_and_visible_picture() {
  auto machine=make_test_machine();
  auto& bus=machine.native_cpu_bus();
  auto cycle=machine.cpu_cycles();
  const auto align_to_scanline=[&]() {
    const auto remainder=static_cast<unsigned>(cycle%76U);
    if(remainder!=0U) advance_bus(bus,cycle,76U-remainder);
  };
  write_bus(bus,cycle,0x0009,0x0e); // Bright neutral background.
  write_bus(bus,cycle,0x0001,0x00); // Enable picture output.
  align_to_scanline();
  write_bus(bus,cycle,0x0000,0x02); // Assert VSYNC at line boundary.
  align_to_scanline();
  advance_bus(bus,cycle,2U*76U); // Two further full VSYNC scanlines.
  write_bus(bus,cycle,0x0000,0x00); // Falling edge starts raster line zero.
  assert(machine.frame_count()==1U);
  advance_bus(bus,cycle,229U*76U);
  const auto pixels=machine.framebuffer();
  assert(pixels[37U*160U]==0xffecececU);
  assert(pixels[38U*160U]==0xffecececU);
  assert(pixels[227U*160U]==0xffecececU);
  assert(atari2600::AtariMachine::NtscFirstVisibleLine==37);
  assert(atari2600::AtariMachine::NtscVisibleHeight==192);
  // Once software VSYNC is active, a fixed-height fallback must not drift
  // the frame counter independently of the cartridge's own frame pulse.
  advance_bus(bus,cycle,262U*76U);
  assert(machine.frame_count()==1U);
  write_bus(bus,cycle,0x0000,0x02);
  advance_bus(bus,cycle,3U*76U);
  assert(machine.frame_count()==1U);
  write_bus(bus,cycle,0x0000,0x00);
  assert(machine.frame_count()==2U);
}
} // namespace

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
  test_interpreter_honors_wsync();
  test_console_switch_read_diagnostics();
  test_f8_f6_bank_switch_hotspots();
  test_ntsc_palette_lookup();
  test_vertical_delay_latch();
  test_hmove_blanks_only_eight_pixels();
  test_vsync_frame_sync_and_visible_picture();
  return 0;
}
