#include "atari2600/native6507.hpp"
#include "atari2600/machine.hpp"

#include <cstddef>
#include <array>
#include <utility>

std::size_t execute_native_test_fixture(atari2600::AtariMachine& machine) {
  auto& cpu=machine.native_cpu_state();
  auto& bus=machine.native_cpu_bus();
  switch (cpu.pc) {
    case 0xf000:
      atari2600::native::execute<0xa9>(cpu,bus,0xf000,0x4e,0x00);
      atari2600::native::execute<0x85>(cpu,bus,0xf002,0x09,0x00);
      return 2;
    case 0xf004:
      atari2600::native::execute<0x85>(cpu,bus,0xf004,0x09,0x00);
      atari2600::native::execute<0x4c>(cpu,bus,0xf006,0x04,0xf0);
      return 2;
    default:
      return 0;
  }
}

namespace {
class TemplateCompileBus final : public atari2600::CpuBus {
public:
  std::array<std::uint8_t,8192> memory{};
  void begin_instruction(std::uint64_t) override {}
  void end_instruction(std::uint8_t) override {}
  void after_instruction() override {}
  std::uint8_t read(std::uint16_t address,std::uint8_t) override {
    return memory[address&0x1fffU];
  }
  void write(std::uint16_t address,std::uint8_t value,std::uint8_t) override {
    memory[address&0x1fffU]=value;
  }
};

template<std::size_t Opcode>
void instantiate_one(atari2600::CpuState& state,atari2600::CpuBus& bus) {
  if constexpr (atari2600::native::kInstructionTable[Opcode].operation!=
                 atari2600::native::Operation::Invalid) {
    atari2600::native::execute<static_cast<std::uint8_t>(Opcode)>(
        state,bus,0xf000,0x00,0x00);
  }
}

template<std::size_t... Opcodes>
void instantiate_all(atari2600::CpuState& state,atari2600::CpuBus& bus,
                     std::index_sequence<Opcodes...>) {
  (instantiate_one<Opcodes>(state,bus),...);
}
} // namespace

void instantiate_native_opcode_templates() {
  TemplateCompileBus bus;
  atari2600::CpuState state{};
  state.sp=0xfd;
  state.status=atari2600::CpuFlags::Unused;
  instantiate_all(state,bus,std::make_index_sequence<256>{});
}
