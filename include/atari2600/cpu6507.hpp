#pragma once

#include "atari2600/cpu_state.hpp"

#include <cstdint>

namespace atari2600 {

// Development-only 6507 interpreter. It is used by the workbench for
// bring-up/differential testing and is deliberately not linked into exports.
class Cpu6507 {
public:
  static constexpr std::uint8_t Carry = CpuFlags::Carry;
  static constexpr std::uint8_t Zero = CpuFlags::Zero;
  static constexpr std::uint8_t InterruptDisable = CpuFlags::InterruptDisable;
  static constexpr std::uint8_t Decimal = CpuFlags::Decimal;
  static constexpr std::uint8_t Break = CpuFlags::Break;
  static constexpr std::uint8_t Unused = CpuFlags::Unused;
  static constexpr std::uint8_t Overflow = CpuFlags::Overflow;
  static constexpr std::uint8_t Negative = CpuFlags::Negative;

  Cpu6507() = default;

  void reset(CpuBus& bus);
  [[nodiscard]] CpuStepResult step(CpuBus& bus);
  void add_stall_cycles(std::uint64_t cycles) noexcept { state_.cycles += cycles; }
  [[nodiscard]] static CpuOpcodeInfo describe_opcode(std::uint8_t opcode) noexcept;

  [[nodiscard]] const CpuState& state() const noexcept { return state_; }
  [[nodiscard]] CpuState& mutable_state_for_native() noexcept { return state_; }
  void set_state(CpuState state) noexcept;

private:
  CpuState state_{};

  [[nodiscard]] std::uint8_t read(CpuBus& bus, std::uint16_t address,
                                  std::uint8_t offset);
  void write(CpuBus& bus, std::uint16_t address, std::uint8_t value,
             std::uint8_t offset);
  [[nodiscard]] std::uint8_t fetch(CpuBus& bus, std::uint8_t offset);
  void push(CpuBus& bus, std::uint8_t value, std::uint8_t offset);
  [[nodiscard]] std::uint8_t pull(CpuBus& bus, std::uint8_t offset);
  void set_flag(std::uint8_t flag, bool value) noexcept;
  void set_nz(std::uint8_t value) noexcept;
  void adc(std::uint8_t value) noexcept;
  void sbc(std::uint8_t value) noexcept;
};

} // namespace atari2600
