#pragma once
#include "atari2600/cartridge.hpp"
#include "atari2600/recompiler.hpp"
#include <filesystem>
#include <string>
#include <vector>
namespace atari2600 {
struct ProjectExportResult {
  bool success{false};
  std::filesystem::path project_directory;
  std::string error;
  std::vector<std::string> generated_files;
};
class ProjectExporter {
public:
  [[nodiscard]] static ProjectExportResult export_project(
      const Cartridge& cartridge, const RomAnalysis& analysis,
      const std::filesystem::path& parent_directory,
      std::string project_name = {});
};
} // namespace atari2600
