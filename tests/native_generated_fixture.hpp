#pragma once
#include "atari2600/machine.hpp"
#include <cstddef>
std::size_t execute_native_test_fixture(atari2600::AtariMachine& machine);

void instantiate_native_opcode_templates();
