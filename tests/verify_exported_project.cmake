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
