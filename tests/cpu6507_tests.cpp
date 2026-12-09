#include "atari2600/cpu6507.hpp"

#include <array>
#include <cassert>
#include <cstdint>

namespace {
class TestBus final : public atari2600::CpuBus {
public:
  std::array<std::uint8_t, 8192> memory{};
  [[nodiscard]] std::uint8_t read(std::uint16_t address, std::uint8_t) override {
    return memory[address & 0x1fffU];
  }
  void write(std::uint16_t address, std::uint8_t value, std::uint8_t) override {
    memory[address & 0x1fffU] = value;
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

  auto result = cpu.step(bus);
  assert(result.supported && result.opcode == 0xa9 && result.cycles == 2);
  assert(cpu.state().a == 0x42 && cpu.state().pc == 0xf002);

  result = cpu.step(bus);
  assert(result.supported && result.opcode == 0x85 && result.cycles == 3);
  assert(bus.memory[0x0080] == 0x42);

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

  // An indexed read crossing a page consumes one extra cycle.
  cpu.set_state({.a=0,.x=1,.y=0,.sp=0xfd,.status=0x24,.pc=0xf100,.cycles=0});
  bus.memory[0x1100] = 0xbd; // LDA $10FF,X
  bus.memory[0x1101] = 0xff;
  bus.memory[0x1102] = 0x10;
  bus.memory[0x1100] = 0xbd;
  bus.memory[0x1103] = 0x7a;
  const auto indexed = cpu.step(bus);
  assert(indexed.supported && indexed.cycles == 5);
  assert(cpu.state().a == 0x7a);

  // Unsupported illegal opcodes must be reported, never silently executed.
  cpu.set_state({.pc=0xf200});
  bus.memory[0x1200] = 0x02;
  const auto illegal = cpu.step(bus);
  assert(!illegal.supported && illegal.opcode == 0x02);
  return 0;
}
