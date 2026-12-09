#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <vector>

int main(int argc,char** argv) {
  if (argc!=2) return 2;
  std::vector<std::uint8_t> rom(4096,0xea);
  // F000: LDA #$4E ; STA COLUBK
  // F004: STA COLUBK ; JMP $F004
  constexpr std::array<std::uint8_t,9> program{
      0xa9,0x4e,0x85,0x09,0x85,0x09,0x4c,0x04,0xf0
  };
  std::copy(program.begin(),program.end(),rom.begin());
  rom[4092]=0x00;
  rom[4093]=0xf0;
  std::ofstream output(argv[1],std::ios::binary);
  if (!output) return 3;
  output.write(reinterpret_cast<const char*>(rom.data()),
               static_cast<std::streamsize>(rom.size()));
  return output ? 0 : 4;
}
