cmake_minimum_required(VERSION 3.24)
project(Atari2600Recomp VERSION 0.2.0 LANGUAGES CXX)

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(ATARI2600_BUILD_GUI "Build the SDL3 + Dear ImGui desktop application" ON)
option(ATARI2600_BUILD_TESTS "Build unit tests" ON)
option(ATARI2600_FETCH_DEPS "Fetch pinned SDL3 and Dear ImGui sources when needed" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

include(FetchContent)

if(ATARI2600_BUILD_GUI)
  find_package(SDL3 CONFIG QUIET)
  if(NOT SDL3_FOUND)
    if(NOT ATARI2600_FETCH_DEPS)
      message(FATAL_ERROR "SDL3 was not found. Install SDL3 or enable ATARI2600_FETCH_DEPS.")
    endif()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
      GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
      GIT_TAG release-3.2.16
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(SDL3)
  endif()

  FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.8.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(imgui)

  add_library(atari2600_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
  )
  target_include_directories(atari2600_imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
  )
  target_link_libraries(atari2600_imgui PUBLIC SDL3::SDL3)
endif()

add_library(atari2600_core
  src/cartridge.cpp
  src/hash.cpp
  src/cpu6507.cpp
  src/machine.cpp
  src/machine_reference.cpp
  src/recompiler.cpp
  src/exporter.cpp
)
target_include_directories(atari2600_core PUBLIC include)
target_compile_features(atari2600_core PUBLIC cxx_std_20)

target_compile_definitions(atari2600_core PRIVATE
  ATARI2600_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
  ATARI2600_DATA_DIR="${CMAKE_INSTALL_FULL_DATADIR}/atari2600recomp"
)

if(MSVC)
  target_compile_options(atari2600_core PRIVATE /W4 /permissive-)
else()
  target_compile_options(atari2600_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(atari2600-cli src/cli.cpp)
target_link_libraries(atari2600-cli PRIVATE atari2600_core)

if(ATARI2600_BUILD_GUI)
  add_executable(atari2600-gui src/main.cpp)
  target_link_libraries(atari2600-gui PRIVATE atari2600_core atari2600_imgui SDL3::SDL3)
  set_target_properties(atari2600-gui PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.nvd123yt.atari2600recomp"
    MACOSX_BUNDLE_BUNDLE_NAME "Atari 2600 Recomp"
  )
  if(APPLE)
    # Keep the exporter payload inside the .app so the installed GUI is portable.
    add_custom_command(TARGET atari2600-gui POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp"
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/templates"
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp/templates"
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/include/atari2600"
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp/include/atari2600"
      COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp/src"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cartridge.cpp"
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp/src/cartridge.cpp"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/src/hash.cpp"
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp/src/hash.cpp"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/src/machine.cpp"
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp/src/machine.cpp"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cpu6507.cpp"
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp/src/cpu6507.cpp"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/src/machine_reference.cpp"
        "$<TARGET_BUNDLE_DIR:atari2600-gui>/Contents/Resources/atari2600recomp/src/machine_reference.cpp"
      VERBATIM
    )
  endif()
endif()

install(TARGETS atari2600-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# The GUI .app has its own adjacent resource tree; these install rules also
# provide the same payload beside the CLI for portable staged installations.
install(DIRECTORY templates/launcher
  DESTINATION ${CMAKE_INSTALL_DATADIR}/atari2600recomp/templates
)
install(DIRECTORY include/atari2600
  DESTINATION ${CMAKE_INSTALL_DATADIR}/atari2600recomp/include
)
install(FILES
  src/cartridge.cpp
  src/hash.cpp
  src/cpu6507.cpp
  src/machine.cpp
  src/machine_reference.cpp
  DESTINATION ${CMAKE_INSTALL_DATADIR}/atari2600recomp/src
)



if(ATARI2600_BUILD_GUI)
  install(TARGETS atari2600-gui
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  )
endif()

if(ATARI2600_BUILD_TESTS)
  enable_testing()

  # Release builds define NDEBUG; tests must retain their assertions.
  function(atari2600_enable_test_assertions target)
    if(MSVC)
      target_compile_options(${target} PRIVATE /UNDEBUG)
    else()
      target_compile_options(${target} PRIVATE -UNDEBUG)
    endif()
  endfunction()
  add_executable(atari2600-tests tests/cartridge_tests.cpp)
  target_link_libraries(atari2600-tests PRIVATE atari2600_core)
  add_test(NAME cartridge-tests COMMAND atari2600-tests)
  atari2600_enable_test_assertions(atari2600-tests)

  add_executable(atari2600-cpu-tests tests/cpu6507_tests.cpp)
  target_link_libraries(atari2600-cpu-tests PRIVATE atari2600_core)
  add_test(NAME cpu6507-tests COMMAND atari2600-cpu-tests)
  atari2600_enable_test_assertions(atari2600-cpu-tests)

  add_executable(atari2600-machine-tests tests/machine_tests.cpp)
  target_link_libraries(atari2600-machine-tests PRIVATE atari2600_core)
  add_test(NAME machine-tests COMMAND atari2600-machine-tests)
  atari2600_enable_test_assertions(atari2600-machine-tests)

  add_executable(atari2600-recompiler-tests tests/recompiler_tests.cpp)
  target_link_libraries(atari2600-recompiler-tests PRIVATE atari2600_core)
  add_test(NAME recompiler-tests COMMAND atari2600-recompiler-tests)
  atari2600_enable_test_assertions(atari2600-recompiler-tests)

  add_executable(atari2600-native-tests
    tests/native_recompiler_tests.cpp
    tests/native_generated_fixture.cpp
  )
  target_link_libraries(atari2600-native-tests PRIVATE atari2600_core)
  add_test(NAME native-recompiler-tests COMMAND atari2600-native-tests)
  atari2600_enable_test_assertions(atari2600-native-tests)

  # Build a known original test cartridge, run the real CLI recompiler, then
  # compile and execute every file emitted for a standalone generated game.
  add_executable(atari2600-native-fixture-rom tests/native_fixture_rom.cpp)
  set(NATIVE_PROJECT_TEST_DIR "${CMAKE_CURRENT_BINARY_DIR}/native-project-test")
  set(NATIVE_PROJECT_GENERATED_DIR "${NATIVE_PROJECT_TEST_DIR}/src/generated")
  set(NATIVE_PROJECT_SOURCE_FILES
    "${NATIVE_PROJECT_GENERATED_DIR}/native_blocks.cpp"
    "${NATIVE_PROJECT_GENERATED_DIR}/native_blocks.hpp"
    "${NATIVE_PROJECT_GENERATED_DIR}/native_game_data.cpp"
    "${NATIVE_PROJECT_GENERATED_DIR}/native_game_data.hpp"
    "${NATIVE_PROJECT_GENERATED_DIR}/native_game_entry.cpp"
  )
  add_custom_command(
    OUTPUT ${NATIVE_PROJECT_SOURCE_FILES}
    COMMAND ${CMAKE_COMMAND} -E make_directory "${NATIVE_PROJECT_GENERATED_DIR}"
    COMMAND $<TARGET_FILE:atari2600-native-fixture-rom>
            "${NATIVE_PROJECT_TEST_DIR}/synthetic.a26"
    COMMAND $<TARGET_FILE:atari2600-cli> recompile
            "${NATIVE_PROJECT_TEST_DIR}/synthetic.a26"
            --output-dir "${NATIVE_PROJECT_GENERATED_DIR}"
    DEPENDS atari2600-cli atari2600-native-fixture-rom
            tests/native_fixture_rom.cpp
    VERBATIM
    COMMENT "Generating a standalone native game from an original test cartridge"
  )
  add_custom_target(atari2600-generate-native-project
    DEPENDS ${NATIVE_PROJECT_SOURCE_FILES}
  )
  add_executable(atari2600-generated-project-tests
    tests/generated_project_tests.cpp
    "${NATIVE_PROJECT_GENERATED_DIR}/native_blocks.cpp"
    "${NATIVE_PROJECT_GENERATED_DIR}/native_game_data.cpp"
    "${NATIVE_PROJECT_GENERATED_DIR}/native_game_entry.cpp"
  )
  add_dependencies(atari2600-generated-project-tests atari2600-generate-native-project)
  target_include_directories(atari2600-generated-project-tests PRIVATE
    include
    templates/launcher/include
    "${NATIVE_PROJECT_GENERATED_DIR}"
  )
  target_link_libraries(atari2600-generated-project-tests PRIVATE atari2600_core)
  add_test(NAME generated-native-project-tests COMMAND atari2600-generated-project-tests)
  atari2600_enable_test_assertions(atari2600-generated-project-tests)

  add_executable(atari2600-exporter-tests tests/exporter_tests.cpp)
  target_link_libraries(atari2600-exporter-tests PRIVATE atari2600_core)
  add_test(NAME project-exporter-tests COMMAND atari2600-exporter-tests)
  atari2600_enable_test_assertions(atari2600-exporter-tests)

  # Export an original synthetic cartridge as a standalone source project,
  # compile its launcher from the exported folder, and run its startup test.
  add_test(NAME exported-project-build-and-startup
    COMMAND ${CMAKE_COMMAND}
      "-DCLI=$<TARGET_FILE:atari2600-cli>"
      "-DFIXTURE_ROM=${NATIVE_PROJECT_TEST_DIR}/synthetic.a26"
      "-DEXPORT_PARENT=${CMAKE_CURRENT_BINARY_DIR}/native-exported-project-test"
      "-DCTEST_COMMAND=${CMAKE_CTEST_COMMAND}"
      "-DSDL3_SOURCE_DIR=${sdl3_SOURCE_DIR}"
      "-DIMGUI_SOURCE_DIR=${imgui_SOURCE_DIR}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_exported_project.cmake")
  set_tests_properties(exported-project-build-and-startup
    PROPERTIES DEPENDS generated-native-project-tests)
endif()
