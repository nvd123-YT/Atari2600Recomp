if(NOT DEFINED INSTALL_PREFIX OR NOT DEFINED WORK_DIR OR
   NOT DEFINED BUILD_DIR OR NOT DEFINED BIN_DIR)
  message(FATAL_ERROR "INSTALL_PREFIX, WORK_DIR, BIN_DIR and BUILD_DIR are required")
endif()

get_filename_component(_repo_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
get_filename_component(_install_prefix "${INSTALL_PREFIX}" ABSOLUTE BASE_DIR "${_repo_root}")
get_filename_component(_work_dir "${WORK_DIR}" ABSOLUTE BASE_DIR "${_repo_root}")
get_filename_component(_build_dir "${BUILD_DIR}" ABSOLUTE BASE_DIR "${_repo_root}")

if(WIN32)
  set(_exe_suffix ".exe")
else()
  set(_exe_suffix "")
endif()

set(_cli "${_install_prefix}/${BIN_DIR}/atari2600-cli${_exe_suffix}")
if(NOT EXISTS "${_cli}")
  message(FATAL_ERROR "Installed CLI was not found at ${_cli}")
endif()
# Single-configuration generators put the executable at the build root;
# Visual Studio puts it under Release/. Search both without assuming a path
# file generated during CMake configure.
file(GLOB_RECURSE _rom_generators LIST_DIRECTORIES FALSE
  "${_build_dir}/atari2600-native-fixture-rom"
  "${_build_dir}/atari2600-native-fixture-rom.exe")
if(NOT _rom_generators)
  message(FATAL_ERROR "Native test ROM generator was not built under ${_build_dir}")
endif()
list(GET _rom_generators 0 _rom_generator)

file(REMOVE_RECURSE "${_work_dir}")
file(MAKE_DIRECTORY "${_work_dir}/exports")
set(_rom "${_work_dir}/synthetic.a26")
set(ENV{ATARI2600_REQUIRE_RELOCATABLE_RESOURCES} "1")
execute_process(
  COMMAND "${_rom_generator}" "${_rom}"
  RESULT_VARIABLE _rom_result
  OUTPUT_VARIABLE _rom_stdout
  ERROR_VARIABLE _rom_stderr
)
if(NOT _rom_result EQUAL 0 OR NOT EXISTS "${_rom}")
  message(FATAL_ERROR "Could not create the synthetic ROM.\n${_rom_stdout}\n${_rom_stderr}")
endif()

execute_process(
  COMMAND "${_cli}" export-project "${_rom}" --output-dir "${_work_dir}/exports"
  RESULT_VARIABLE _export_result
  OUTPUT_VARIABLE _export_stdout
  ERROR_VARIABLE _export_stderr
)
if(NOT _export_result EQUAL 0)
  message(FATAL_ERROR
    "Installed CLI could not export using its adjacent packaged resources.\n"
    "stdout: ${_export_stdout}\n"
    "stderr: ${_export_stderr}")
endif()

file(GLOB _projects LIST_DIRECTORIES TRUE "${_work_dir}/exports/*")
list(LENGTH _projects _project_count)
if(NOT _project_count EQUAL 1)
  message(FATAL_ERROR "Expected exactly one exported project, found ${_project_count}")
endif()
list(GET _projects 0 _project)
foreach(_required IN ITEMS
    "CMakeLists.txt"
    "launcher/launcher_main.cpp"
    "include/atari2600/machine.hpp"
    "src/runtime/machine.cpp"
    "src/generated/native_blocks.cpp"
    "recomp-manifest.json")
  if(NOT EXISTS "${_project}/${_required}")
    message(FATAL_ERROR "Installed export is missing required payload file: ${_required}")
  endif()
endforeach()

message(STATUS "Installed package exported a complete project successfully from ${_cli}")
