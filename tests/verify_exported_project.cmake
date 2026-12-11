# Runs the complete exported-project pipeline from a synthetic test cartridge.
foreach(required CLI FIXTURE_ROM EXPORT_PARENT CTEST_COMMAND)
  if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
    message(FATAL_ERROR "Missing required -D${required}=... argument")
  endif()
endforeach()

if(NOT EXISTS "${CLI}")
  message(FATAL_ERROR "CLI executable does not exist: ${CLI}")
endif()
if(NOT EXISTS "${FIXTURE_ROM}")
  message(FATAL_ERROR "Synthetic test cartridge does not exist: ${FIXTURE_ROM}")
endif()

file(REMOVE_RECURSE "${EXPORT_PARENT}")
execute_process(
  COMMAND "${CLI}" export-project "${FIXTURE_ROM}" --output-dir "${EXPORT_PARENT}"
  RESULT_VARIABLE export_result
  OUTPUT_VARIABLE export_stdout
  ERROR_VARIABLE export_stderr
)
if(NOT export_result EQUAL 0)
  message(FATAL_ERROR
    "Synthetic project export failed (exit ${export_result}).\n"
    "stdout:\n${export_stdout}\nstderr:\n${export_stderr}")
endif()

set(project_dir "${EXPORT_PARENT}/synthetic-Recomp")
if(NOT EXISTS "${project_dir}/CMakeLists.txt")
  message(FATAL_ERROR "Exporter did not produce the standalone CMake project.")
endif()
if(NOT EXISTS "${project_dir}/launcher/launcher_main.cpp")
  message(FATAL_ERROR "Exporter did not include the standalone launcher.")
endif()
if(NOT EXISTS "${project_dir}/src/generated/game_entry.cpp")
  message(FATAL_ERROR "Exporter did not include the generated game adapter.")
endif()
if(NOT EXISTS "${project_dir}/recomplauncher.json")
  message(FATAL_ERROR "Exporter did not include recomplauncher.json.")
endif()
if(NOT EXISTS "${project_dir}/.github/workflows/build.yml")
  message(FATAL_ERROR "Exporter did not include the per-game build/release workflow.")
endif()

file(READ "${project_dir}/recomplauncher.json" launcher_config)
string(JSON config_format ERROR_VARIABLE config_json_error GET "${launcher_config}" format)
if(NOT config_json_error STREQUAL "NOTFOUND" OR NOT config_format EQUAL 1)
  message(FATAL_ERROR "recomplauncher.json is not valid format-1 JSON: ${config_json_error}")
endif()
string(JSON launcher_name GET "${launcher_config}" name)
if(NOT launcher_name STREQUAL "synthetic-Recomp")
  message(FATAL_ERROR "RecompLauncher profile has the wrong game name: ${launcher_name}")
endif()
string(JSON game_input_arg GET "${launcher_config}" start args 0)
if(NOT game_input_arg STREQUAL "--rom={input:game}")
  message(FATAL_ERROR "RecompLauncher does not pass its selected ROM into the launcher.")
endif()
string(JSON game_data_arg GET "${launcher_config}" start args 1)
if(NOT game_data_arg STREQUAL "--user-dir={data}/user")
  message(FATAL_ERROR "RecompLauncher user-data directory is not isolated per game.")
endif()
string(JSON resolution_setting GET "${launcher_config}" settings 28 id)
if(NOT resolution_setting STREQUAL "output_resolution")
  message(FATAL_ERROR "RecompLauncher profile is missing output-resolution choices.")
endif()
string(JSON upscale_setting GET "${launcher_config}" settings 29 id)
if(NOT upscale_setting STREQUAL "upscale_factor")
  message(FATAL_ERROR "RecompLauncher profile is missing the integer upscaler setting.")
endif()
string(JSON highest_resolution GET "${launcher_config}" settings 28 choices 11 args 0)
if(NOT highest_resolution STREQUAL "--resolution=7680x4320")
  message(FATAL_ERROR "RecompLauncher profile does not include 8K output.")
endif()
string(JSON launcher_settings_count LENGTH "${launcher_config}" settings)
if(launcher_settings_count LESS 17)
  message(FATAL_ERROR "RecompLauncher profile is missing the expanded per-game settings.")
endif()

file(READ "${project_dir}/.github/workflows/build.yml" game_workflow)
foreach(required_text
    "synthetic-Recomp Build and Release"
    "linuxdeploy"
    "macos-15"
    "windows-2025"
    "gh release create"
    "SHA256SUMS.txt"
    "cp recomplauncher.json release-assets/recomplauncher.json"
    "-srcfolder \"$STAGE\""
    "Copy-Item \"recomplauncher.json\"")
  string(FIND "${game_workflow}" "${required_text}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "Per-game workflow is missing required content: ${required_text}")
  endif()
endforeach()

file(READ "${project_dir}/launcher/launcher_main.cpp" exported_launcher)
foreach(required_text
    "--rom="
    "--user-dir"
    "--autosave-interval="
    "--resolution="
    "--upscale="
    "kResolutionPresets"
    "kUpscaleFactors"
    "SDL_GetFullscreenDisplayModes"
    "SDL_SetWindowFullscreenMode"
    "save_auto_state"
    "append_session_log"
    "draw_input_overlay")
  string(FIND "${exported_launcher}" "${required_text}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "Exported launcher is missing the feature: ${required_text}")
  endif()
endforeach()

set(build_dir "${project_dir}/build-ci")
set(configure_args
  -S "${project_dir}"
  -B "${build_dir}"
  -DCMAKE_BUILD_TYPE=Release
  -DBUILD_TESTING=ON
)
if(DEFINED SDL3_SOURCE_DIR AND EXISTS "${SDL3_SOURCE_DIR}/CMakeLists.txt")
  list(APPEND configure_args "-DFETCHCONTENT_SOURCE_DIR_SDL3=${SDL3_SOURCE_DIR}")
endif()
if(DEFINED IMGUI_SOURCE_DIR AND EXISTS "${IMGUI_SOURCE_DIR}/imgui.cpp")
  list(APPEND configure_args "-DFETCHCONTENT_SOURCE_DIR_IMGUI=${IMGUI_SOURCE_DIR}")
endif()

execute_process(
  COMMAND "${CMAKE_COMMAND}" ${configure_args}
  RESULT_VARIABLE configure_result
  OUTPUT_VARIABLE configure_stdout
  ERROR_VARIABLE configure_stderr
)
if(NOT configure_result EQUAL 0)
  message(FATAL_ERROR
    "Exported project CMake configure failed (exit ${configure_result}).\n"
    "stdout:\n${configure_stdout}\nstderr:\n${configure_stderr}")
endif()

execute_process(
  COMMAND "${CMAKE_COMMAND}" --build "${build_dir}" --config Release --parallel 2
  RESULT_VARIABLE build_result
  OUTPUT_VARIABLE build_stdout
  ERROR_VARIABLE build_stderr
)
if(NOT build_result EQUAL 0)
  message(FATAL_ERROR
    "Exported standalone launcher build failed (exit ${build_result}).\n"
    "stdout:\n${build_stdout}\nstderr:\n${build_stderr}")
endif()

execute_process(
  COMMAND "${CTEST_COMMAND}" --test-dir "${build_dir}" -C Release --output-on-failure
  RESULT_VARIABLE test_result
  OUTPUT_VARIABLE test_stdout
  ERROR_VARIABLE test_stderr
)
if(NOT test_result EQUAL 0)
  message(FATAL_ERROR
    "Exported standalone startup test failed (exit ${test_result}).\n"
    "stdout:\n${test_stdout}\nstderr:\n${test_stderr}")
endif()

message(STATUS "Synthetic cartridge exported, standalone launcher built, and startup test passed.")
