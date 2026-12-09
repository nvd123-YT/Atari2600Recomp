#pragma once

#include <cstdint>
#include <string_view>

namespace atari2600 {

// The bus receives CPU-cycle offsets within the current instruction. A TIA/RIOT
// implementation can use these timestamps to apply register side effects at
// the correct point in the scanline.
class CpuBus {
public:
  virtual ~CpuBus() = default;
  virtual void begin_instruction(std::uint64_t) {}
  virtual void end_instruction(std::uint8_t) {}
  virtual void after_instruction() {}
  [[nodiscard]] virtual std::uint8_t read(std::uint16_t address,
                                          std::uint8_t cycle_offset) = 0;
  virtual void write(std::uint16_t address, std::uint8_t value,
                     std::uint8_t cycle_offset) = 0;
};

struct CpuState {
  std::uint8_t a{};
  std::uint8_t x{};
  std::uint8_t y{};
  std::uint8_t sp{0xfd};
  std::uint8_t status{0x24};
  std::uint16_t pc{};
  std::uint64_t cycles{};
};

struct CpuStepResult {
  std::uint8_t opcode{};
  std::uint8_t cycles{};
  bool supported{true};
  std::uint16_t instruction_address{};
};

struct CpuOpcodeInfo {
  std::string_view mnemonic;
  std::string_view addressing_mode;
  std::uint8_t length{1};
  std::uint8_t cycles{};
  bool page_cross_penalty{false};
  bool supported{false};
  bool conditional_branch{false};
  bool direct_jump{false};
  bool indirect_exit{false};
  bool subroutine_call{false};
  bool subroutine_return{false};
};

// MOS 6507 execution core. The 6507 exposes a 13-bit address bus; addresses
// passed to CpuBus are therefore masked to $0000-$1FFF. This core implements
// all documented NMOS 6502 instructions, including decimal arithmetic.
class Cpu6507 {
public:
  static constexpr std::uint8_t Carry = 0x01;
  static constexpr std::uint8_t Zero = 0x02;
  static constexpr std::uint8_t InterruptDisable = 0x04;
  static constexpr std::uint8_t Decimal = 0x08;
  static constexpr std::uint8_t Break = 0x10;
  static constexpr std::uint8_t Unused = 0x20;
  static constexpr std::uint8_t Overflow = 0x40;
  static constexpr std::uint8_t Negative = 0x80;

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
