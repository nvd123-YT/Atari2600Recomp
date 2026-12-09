#include "atari2600/cpu6507.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace {
class TestBus final : public atari2600::CpuBus {
public:
  struct AccessEvent {
    std::uint16_t address;
    std::uint8_t cycle;
    bool write;
  };

  std::array<std::uint8_t, 8192> memory{};
  std::vector<AccessEvent> events;
  std::uint64_t instruction_start{};
  std::uint64_t completed_cycles{};

  void begin_instruction(std::uint64_t total_cycles) override {
    instruction_start = total_cycles;
    events.clear();
  }

  void end_instruction(std::uint8_t cycles) override {
    completed_cycles = instruction_start + cycles;
  }

  [[nodiscard]] std::uint8_t read(std::uint16_t address,
                                  std::uint8_t cycle) override {
    address &= 0x1fffU;
    events.push_back({address,cycle,false});
    return memory[address];
  }

  void write(std::uint16_t address, std::uint8_t value,
             std::uint8_t cycle) override {
    address &= 0x1fffU;
    events.push_back({address,cycle,true});
    memory[address] = value;
  }
};

void put_program(TestBus& bus, std::uint16_t address,
                 std::initializer_list<std::uint8_t> bytes) {
  for (const auto byte : bytes) {
    bus.memory[address & 0x1fffU] = byte;
    ++address;
  }
}
} // namespace

int main() {
  TestBus bus;
  bus.memory[0x1ffc] = 0x00;
  bus.memory[0x1ffd] = 0xf0;
  put_program(bus,0x1000,{
      0xa9,0x42,       // LDA #$42
      0x85,0x80,       // STA $80
      0xe8,            // INX
      0x69,0x01,       // ADC #$01
      0xc9,0x43,       // CMP #$43
      0xf0,0x02,       // BEQ +2
      0xa9,0x00,       // skipped
      0xea             // NOP
  });

  atari2600::Cpu6507 cpu;
  cpu.reset(bus);
  assert(cpu.state().pc == 0xf000);
  assert(cpu.state().cycles == 7);
  assert(bus.completed_cycles == 7);

  auto result = cpu.step(bus);
  assert(result.supported && result.opcode == 0xa9 && result.cycles == 2);
  assert(cpu.state().a == 0x42 && cpu.state().pc == 0xf002);
  assert(bus.completed_cycles == cpu.state().cycles);

  result = cpu.step(bus);
  assert(result.supported && result.opcode == 0x85 && result.cycles == 3);
  assert(bus.memory[0x0080] == 0x42);
  assert(std::none_of(bus.events.begin(),bus.events.end(),
      [](const TestBus::AccessEvent& e) { return e.address == 0x0080 && !e.write; }));
  assert(std::any_of(bus.events.begin(),bus.events.end(),
      [](const TestBus::AccessEvent& e) { return e.address == 0x0080 && e.write && e.cycle == 2; }));

  result = cpu.step(bus);
  assert(result.supported && result.opcode == 0xe8 && result.cycles == 2);
  assert(cpu.state().x == 1);

  result = cpu.step(bus);
  assert(result.supported && result.opcode == 0x69 && result.cycles == 2);
  assert(cpu.state().a == 0x43);

  result = cpu.step(bus);
  assert(result.supported && result.opcode == 0xc9 && (cpu.state().status & atari2600::Cpu6507::Zero));
  result = cpu.step(bus);
  assert(result.supported && result.opcode == 0xf0 && result.cycles == 3);
  assert(cpu.state().pc == 0xf00d);

  // An indexed read crossing a page consumes one extra cycle and performs
  // the NMOS wrong-page dummy read before the effective-address read.
  cpu.set_state({.a=0,.x=1,.y=0,.sp=0xfd,.status=0x24,.pc=0xf100,.cycles=0});
  bus.memory[0x1100] = 0xbd; // LDA $11FF,X
  bus.memory[0x1101] = 0xff;
  bus.memory[0x1102] = 0x11;
  bus.memory[0x1200] = 0x7a;
  const auto indexed = cpu.step(bus);
  assert(indexed.supported && indexed.cycles == 5);
  assert(cpu.state().a == 0x7a);
  assert(std::any_of(bus.events.begin(),bus.events.end(),
      [](const TestBus::AccessEvent& e) { return e.address == 0x1100 && !e.write && e.cycle == 3; }));

  // Documented compare opcodes are decoded for both index registers.
  cpu.set_state({.a=0,.x=0x10,.y=0x20,.sp=0xfd,.status=0x24,.pc=0xf300,.cycles=0});
  bus.memory[0x1300] = 0xe0; // CPX #$10
  bus.memory[0x1301] = 0x10;
  auto compare = cpu.step(bus);
  assert(compare.supported && compare.cycles == 2);
  assert(cpu.state().status & atari2600::Cpu6507::Zero);
  bus.memory[0x1302] = 0xc0; // CPY #$20
  bus.memory[0x1303] = 0x20;
  compare = cpu.step(bus);
  assert(compare.supported && compare.cycles == 2);
  assert(cpu.state().status & atari2600::Cpu6507::Zero);

  // NMOS decimal mode: 45 + 55 gives BCD 00 with carry.
  cpu.set_state({.a=0x45,.x=0,.y=0,.sp=0xfd,
      .status=static_cast<std::uint8_t>(atari2600::Cpu6507::Decimal | atari2600::Cpu6507::Unused),
      .pc=0xf400,.cycles=0});
  bus.memory[0x1400] = 0x69;
  bus.memory[0x1401] = 0x55;
  const auto decimal_add = cpu.step(bus);
  assert(decimal_add.supported && cpu.state().a == 0x00);
  assert(cpu.state().status & atari2600::Cpu6507::Carry);
  assert((cpu.state().status & atari2600::Cpu6507::Zero) == 0);

  // Unsupported illegal opcodes are reported instead of silently treated
  // as NOPs or allowed to corrupt translated program state.
  cpu.set_state({.pc=0xf200});
  bus.memory[0x1200] = 0x02;
  const auto illegal = cpu.step(bus);
  assert(!illegal.supported && illegal.opcode == 0x02);
  assert(illegal.instruction_address == 0xf200);
  return 0;
}
