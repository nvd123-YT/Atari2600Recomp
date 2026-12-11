#include "atari2600/cartridge.hpp"
#include "atari2600/machine.hpp"
#include "atari2600/recompiler.hpp"
#include "atari2600/exporter.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <fstream>
#include <mutex>
#include <string>

namespace {
constexpr std::size_t kKeyboardActionCount = 18;
constexpr std::size_t kGamepadActionCount = 10;

enum KeyAction : std::size_t {
  P0Up, P0Down, P0Left, P0Right, P0Fire,
  P1Up, P1Down, P1Left, P1Right, P1Fire,
  Paddle0Down, Paddle0Up, Paddle1Down, Paddle1Up,
  Paddle2Down, Paddle2Up, Paddle3Down, Paddle3Up
};

constexpr const char* kActionNames[kKeyboardActionCount] = {
    "Joystick 1 Up","Joystick 1 Down","Joystick 1 Left","Joystick 1 Right","Joystick 1 Fire",
    "Joystick 2 Up","Joystick 2 Down","Joystick 2 Left","Joystick 2 Right","Joystick 2 Fire",
    "Paddle 1 Decrease","Paddle 1 Increase","Paddle 2 Decrease","Paddle 2 Increase",
    "Paddle 3 Decrease","Paddle 3 Increase","Paddle 4 Decrease","Paddle 4 Increase"
};

constexpr SDL_Keycode kDefaultKeys[kKeyboardActionCount] = {
    SDLK_UP,SDLK_DOWN,SDLK_LEFT,SDLK_RIGHT,SDLK_SPACE,
    SDLK_W,SDLK_S,SDLK_A,SDLK_D,SDLK_F,
    SDLK_J,SDLK_L,SDLK_I,SDLK_K,SDLK_KP_4,SDLK_KP_6,SDLK_KP_8,SDLK_KP_2
};

constexpr SDL_GamepadButton kDefaultButtons[kGamepadActionCount] = {
    SDL_GAMEPAD_BUTTON_DPAD_UP,
    SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT,
    SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_SOUTH,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_EAST
};

constexpr SDL_GamepadAxis kDefaultPaddleAxes[4] = {
    SDL_GAMEPAD_AXIS_LEFTX,SDL_GAMEPAD_AXIS_LEFTY,
    SDL_GAMEPAD_AXIS_RIGHTX,SDL_GAMEPAD_AXIS_RIGHTY
};

struct AppState {
  atari2600::AtariMachine machine;
  SDL_Gamepad* gamepad{};
  std::string error;
  std::string runtime_error;
  std::filesystem::path controls_path;
  std::array<SDL_Keycode,kKeyboardActionCount> keys{};
  std::array<SDL_GamepadButton,kGamepadActionCount> buttons{};
  std::array<SDL_GamepadAxis,4> paddle_axes{};
  std::array<bool,kKeyboardActionCount> key_down{};
  // Preserve taps that begin and end between two emulated 60 Hz frames.
  std::array<bool,kKeyboardActionCount> action_pressed_latch{};
  std::array<bool,kGamepadActionCount> button_down{};
  std::array<Sint16,SDL_GAMEPAD_AXIS_COUNT> axis_values{};
  std::array<std::uint8_t,4> paddle_values{128,128,128,128};
  int capture_key_action{-1};
  int capture_button_action{-1};
  bool loaded{false};
  bool playing{false};
  bool preview_started{false};
  std::uint32_t startup_reset_delay_frames{};
  std::uint32_t reset_frames_remaining{};
  std::uint64_t reset_asserted_reads_before{};
  bool reset_seen_by_game{false};
  bool reset_timed_out{false};
  atari2600::InputDiagnostics input_trace{};
  std::mutex export_mutex;
  bool export_folder_ready{false};
  std::filesystem::path export_parent_folder;
  std::string export_status;
};

const SDL_DialogFileFilter kRomFilters[] = {
    {"Atari 2600 ROMs","a26;bin;rom;2k;4k"},
    {"All files","*"}
};

std::filesystem::path controls_file_path() {
  char* base = SDL_GetPrefPath("nvd123-YT","Atari2600Recomp");
  if (base == nullptr) return {};
  std::filesystem::path path = std::filesystem::path(base) / "controls.ini";
  SDL_free(base);
  return path;
}

void set_defaults(AppState& state) {
  std::copy(std::begin(kDefaultKeys),std::end(kDefaultKeys),state.keys.begin());
  std::copy(std::begin(kDefaultButtons),std::end(kDefaultButtons),state.buttons.begin());
  std::copy(std::begin(kDefaultPaddleAxes),std::end(kDefaultPaddleAxes),state.paddle_axes.begin());
}

void save_controls(const AppState& state) {
  if (state.controls_path.empty()) return;
  std::error_code ec;
  std::filesystem::create_directories(state.controls_path.parent_path(),ec);
  std::ofstream output(state.controls_path,std::ios::trunc);
  if (!output) return;
  output << "# Atari 2600 Recomp controls; editable through the GUI.\n";
  for (std::size_t i=0;i<state.keys.size();++i) {
    output << "key_" << i << "=" << SDL_GetKeyName(state.keys[i]) << "\n";
  }
  for (std::size_t i=0;i<state.buttons.size();++i) {
    output << "button_" << i << "=" << static_cast<int>(state.buttons[i]) << "\n";
  }
  for (std::size_t i=0;i<state.paddle_axes.size();++i) {
    output << "axis_" << i << "=" << static_cast<int>(state.paddle_axes[i]) << "\n";
  }
}

void load_controls(AppState& state) {
  set_defaults(state);
  state.controls_path = controls_file_path();
  if (state.controls_path.empty()) return;
  std::ifstream input(state.controls_path);
  std::string line;
  while (std::getline(input,line)) {
    if (line.empty() || line[0]=='#') continue;
    const auto separator=line.find('=');
    if (separator==std::string::npos) continue;
    const auto key=line.substr(0,separator);
    const auto value=line.substr(separator+1);
    try {
      if (key.rfind("key_",0)==0) {
        const auto index=static_cast<std::size_t>(std::stoul(key.substr(4)));
        if (index<state.keys.size()) {
          const auto parsed=SDL_GetKeyFromName(value.c_str());
          if (parsed!=SDLK_UNKNOWN) state.keys[index]=parsed;
        }
      } else if (key.rfind("button_",0)==0) {
        const auto index=static_cast<std::size_t>(std::stoul(key.substr(7)));
        const auto parsed=std::stoi(value);
        if (index<state.buttons.size() && parsed>=0 && parsed<SDL_GAMEPAD_BUTTON_COUNT) {
          state.buttons[index]=static_cast<SDL_GamepadButton>(parsed);
        }
      } else if (key.rfind("axis_",0)==0) {
        const auto index=static_cast<std::size_t>(std::stoul(key.substr(5)));
        const auto parsed=std::stoi(value);
        if (index<state.paddle_axes.size() && parsed>=0 && parsed<SDL_GAMEPAD_AXIS_COUNT) {
          state.paddle_axes[index]=static_cast<SDL_GamepadAxis>(parsed);
        }
      }
    } catch (...) {
      // Ignore malformed preferences and keep the safe defaults.
    }
  }
}

const char* gamepad_button_name(SDL_GamepadButton button) {
  switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "South";
    case SDL_GAMEPAD_BUTTON_EAST: return "East";
    case SDL_GAMEPAD_BUTTON_WEST: return "West";
    case SDL_GAMEPAD_BUTTON_NORTH: return "North";
    case SDL_GAMEPAD_BUTTON_BACK: return "Back";
    case SDL_GAMEPAD_BUTTON_START: return "Start";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "L1";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "R1";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-pad Up";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-pad Down";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-pad Left";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-pad Right";
    default: return "Unmapped";
  }
}

const char* gamepad_axis_name(SDL_GamepadAxis axis) {
  switch (axis) {
    case SDL_GAMEPAD_AXIS_LEFTX: return "Left Stick X";
    case SDL_GAMEPAD_AXIS_LEFTY: return "Left Stick Y";
    case SDL_GAMEPAD_AXIS_RIGHTX: return "Right Stick X";
    case SDL_GAMEPAD_AXIS_RIGHTY: return "Right Stick Y";
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return "Left Trigger";
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return "Right Trigger";
    default: return "Unknown";
  }
}

bool action_down(const AppState& state,std::size_t action,const bool* physical_keys) {
  const SDL_Scancode scancode=SDL_GetScancodeFromKey(state.keys[action],nullptr);
  const bool polled_key=physical_keys && scancode>SDL_SCANCODE_UNKNOWN &&
      scancode<SDL_SCANCODE_COUNT && physical_keys[scancode];
  const bool keyboard=state.key_down[action] || state.action_pressed_latch[action] || polled_key;
  const bool gamepad=action<state.buttons.size() && state.gamepad &&
      (state.button_down[action] || SDL_GetGamepadButton(state.gamepad,state.buttons[action]));
  return keyboard || gamepad;
}

void refresh_controller_inputs(AppState& state,bool nudge_keyboard_paddles) {
  const bool* physical_keys=SDL_GetKeyboardState(nullptr);
  const auto axis = [&state](SDL_GamepadAxis selected) -> Sint16 {
    if (state.gamepad==nullptr) return 0;
    return SDL_GetGamepadAxis(state.gamepad,selected);
  };
  const auto direction = [](Sint16 value,bool negative) {
    return negative ? value < -12000 : value > 12000;
  };

  atari2600::JoystickState player0{
      action_down(state,P0Up,physical_keys) || direction(axis(SDL_GAMEPAD_AXIS_LEFTY),true),
      action_down(state,P0Down,physical_keys) || direction(axis(SDL_GAMEPAD_AXIS_LEFTY),false),
      action_down(state,P0Left,physical_keys) || direction(axis(SDL_GAMEPAD_AXIS_LEFTX),true),
      action_down(state,P0Right,physical_keys) || direction(axis(SDL_GAMEPAD_AXIS_LEFTX),false),
      action_down(state,P0Fire,physical_keys)};
  atari2600::JoystickState player1{
      action_down(state,P1Up,physical_keys) || direction(axis(SDL_GAMEPAD_AXIS_RIGHTY),true),
      action_down(state,P1Down,physical_keys) || direction(axis(SDL_GAMEPAD_AXIS_RIGHTY),false),
      action_down(state,P1Left,physical_keys) || direction(axis(SDL_GAMEPAD_AXIS_RIGHTX),true),
      action_down(state,P1Right,physical_keys) || direction(axis(SDL_GAMEPAD_AXIS_RIGHTX),false),
      action_down(state,P1Fire,physical_keys)};
  state.machine.set_joystick(0,player0);
  state.machine.set_joystick(1,player1);
  state.machine.set_paddle_fire(0,player0.fire);
  std::uint8_t switches=0xff;
  if(state.reset_frames_remaining>0)
    switches=static_cast<std::uint8_t>(switches&~0x01U);
  state.machine.set_console_switches(switches);
  state.machine.set_paddle_fire(1,player1.fire);

  for (std::size_t i=0;i<state.paddle_values.size();++i) {
    if (state.gamepad!=nullptr) {
      const auto selected_axis=state.paddle_axes[i];
      const Sint16 raw=SDL_GetGamepadAxis(state.gamepad,selected_axis);
      if (selected_axis==SDL_GAMEPAD_AXIS_LEFT_TRIGGER ||
          selected_axis==SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        state.paddle_values[i]=static_cast<std::uint8_t>(
            (static_cast<std::uint32_t>(std::max<Sint16>(0,raw))*255U)/32767U);
      } else {
        state.paddle_values[i]=static_cast<std::uint8_t>(
            (static_cast<std::uint32_t>(static_cast<int>(raw)+32768)*255U)/65535U);
      }
    }
    if (nudge_keyboard_paddles) {
      const auto decrease=10U+i*2U;
      const auto increase=decrease+1U;
      const bool decrease_down=action_down(state,decrease,physical_keys);
      const bool increase_down=action_down(state,increase,physical_keys);
      if (decrease_down != increase_down) {
        const int delta=increase_down ? 4 : -4;
        state.paddle_values[i]=static_cast<std::uint8_t>(
            std::clamp(static_cast<int>(state.paddle_values[i])+delta,0,255));
      }
    }
    state.machine.set_paddle(static_cast<unsigned>(i),state.paddle_values[i]);
  }
}

void request_console_reset(AppState& state) {
  state.reset_asserted_reads_before=state.machine.input_diagnostics().reset_asserted_reads;
  state.reset_seen_by_game=false;
  state.reset_timed_out=false;
  state.reset_frames_remaining=180;
}

void schedule_startup_reset(AppState& state) {
  state.preview_started=true;
  state.startup_reset_delay_frames=60;
  state.reset_frames_remaining=0;
  state.reset_seen_by_game=false;
  state.reset_timed_out=false;
  state.input_trace=state.machine.input_diagnostics();
}

void restart_preview(AppState& state) {
  if(!state.loaded) return;
  state.machine.reset();
  state.playing=true;
  state.runtime_error.clear();
  state.action_pressed_latch.fill(false);
  state.key_down.fill(false);
  state.button_down.fill(false);
  schedule_startup_reset(state);
}

void advance_reset_sequence(AppState& state) {
  state.input_trace=state.machine.input_diagnostics();
  if(state.reset_frames_remaining>0) {
    if(state.input_trace.reset_asserted_reads>state.reset_asserted_reads_before) {
      state.reset_seen_by_game=true;
      if(state.reset_frames_remaining>8U) state.reset_frames_remaining=8U;
    }
    --state.reset_frames_remaining;
    if(state.reset_frames_remaining==0&&!state.reset_seen_by_game)
      state.reset_timed_out=true;
  } else if(state.startup_reset_delay_frames>0) {
    --state.startup_reset_delay_frames;
    if(state.startup_reset_delay_frames==0) request_console_reset(state);
  }
}

void apply_display_scaling(SDL_Window* window,SDL_Renderer* renderer,
                           const ImGuiStyle& base_style,float base_font_scale) {
  int window_width=0,window_height=0,pixel_width=0,pixel_height=0;
  SDL_GetWindowSize(window,&window_width,&window_height);
  SDL_GetWindowSizeInPixels(window,&pixel_width,&pixel_height);
  float density_x=window_width>0?static_cast<float>(pixel_width)/static_cast<float>(window_width):1.0F;
  float density_y=window_height>0?static_cast<float>(pixel_height)/static_cast<float>(window_height):1.0F;
  if(!std::isfinite(density_x)||density_x<=0.0F) density_x=1.0F;
  if(!std::isfinite(density_y)||density_y<=0.0F) density_y=1.0F;
  const float pixel_density=std::sqrt(density_x*density_y);
  if(!SDL_SetRenderScale(renderer,density_x,density_y))
    SDL_Log("Could not apply renderer scale %.3f x %.3f: %s",density_x,density_y,SDL_GetError());
  float display_scale=SDL_GetWindowDisplayScale(window);
  if(!std::isfinite(display_scale)||display_scale<=0.0F) display_scale=pixel_density;
  const float content_scale=display_scale/pixel_density;
  ImGui::GetStyle()=base_style;
  ImGui::GetStyle().ScaleAllSizes(content_scale);
  ImGui::GetIO().FontGlobalScale=base_font_scale*content_scale;
  SDL_Log("Workbench scale: window=%dx%d pixels=%dx%d renderer=%.3f x %.3f UI=%.3f",
    window_width,window_height,pixel_width,pixel_height,density_x,density_y,content_scale);
}

void queue_audio(SDL_AudioStream* stream,atari2600::AtariMachine& machine) {
  auto samples=machine.take_audio_samples();
  if (stream==nullptr || samples.empty()) return;
  const auto bytes=static_cast<int>(samples.size()*sizeof(float));
  if (!SDL_PutAudioStreamData(stream,samples.data(),bytes)) {
    SDL_Log("Could not queue TIA audio: %s",SDL_GetError());
  }
}

void SDLCALL on_file_selected(void* userdata,const char* const* files,int) {
  auto& state=*static_cast<AppState*>(userdata);
  if (files==nullptr) { state.error=SDL_GetError(); return; }
  if (files[0]==nullptr) return;
  const auto result=atari2600::load_cartridge(std::filesystem::path(files[0]));
  if (!result) {
    state.error=result.error;
    state.loaded=false;
    state.playing=false;
    return;
  }
  if (!state.machine.load(result.cartridge)) {
    state.error=std::string(state.machine.last_error());
    state.loaded=false;
    state.playing=false;
    return;
  }
  state.error.clear();
  state.runtime_error.clear();
  state.loaded=true;
  state.playing=false;
  state.preview_started=false;
  state.startup_reset_delay_frames=0;
  state.reset_frames_remaining=0;
  state.reset_seen_by_game=false;
  state.reset_timed_out=false;
  state.input_trace=state.machine.input_diagnostics();
}


void SDLCALL on_export_folder_selected(void* userdata,const char* const* folders,int) {
  auto& state=*static_cast<AppState*>(userdata);
  std::lock_guard lock(state.export_mutex);
  if (folders==nullptr) {
    state.export_status=std::string("Folder selection failed: ")+SDL_GetError();
    return;
  }
  if (folders[0]==nullptr) return;
  state.export_parent_folder=std::filesystem::path(folders[0]);
  state.export_folder_ready=true;
}

void show_export_destination_dialog(AppState& state,SDL_Window* window) {
  const SDL_PropertiesID properties=SDL_CreateProperties();
  if (properties==0) {
    std::lock_guard lock(state.export_mutex);
    state.export_status=std::string("Could not create the export save dialog: ")+SDL_GetError();
    return;
  }

  const std::string default_location=state.machine.cartridge().source.parent_path().string();
  const bool configured=
      SDL_SetPointerProperty(properties,SDL_PROP_FILE_DIALOG_WINDOW_POINTER,window) &&
      SDL_SetStringProperty(properties,SDL_PROP_FILE_DIALOG_TITLE_STRING,
                            "Save Native Game Project") &&
      SDL_SetStringProperty(properties,SDL_PROP_FILE_DIALOG_ACCEPT_STRING,"Save") &&
      (default_location.empty() ||
       SDL_SetStringProperty(properties,SDL_PROP_FILE_DIALOG_LOCATION_STRING,
                             default_location.c_str()));

  if (configured) {
    // Export writes a game-named project folder inside the selected parent.
    // Use SDL's custom dialog properties so native platforms show a Save
    // prompt/title instead of the generic Open Folder wording.
    SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFOLDER,
        on_export_folder_selected,&state,properties);
  } else {
    std::lock_guard lock(state.export_mutex);
    state.export_status=std::string("Could not configure the export save dialog: ")+SDL_GetError();
  }
  SDL_DestroyProperties(properties);
}

void draw_controls(AppState& state) {
  if (!ImGui::CollapsingHeader("Controls & remapping")) return;
  ImGui::TextWrapped("Configure joystick buttons and four independent paddle channels. Changes are saved automatically.");
  if (ImGui::Button("Restore defaults")) {
    set_defaults(state);
    state.key_down.fill(false);
    state.button_down.fill(false);
    state.paddle_values.fill(128);
    save_controls(state);
  }
  if (ImGui::BeginTabBar("InputMappingTabs")) {
    if (ImGui::BeginTabItem("Keyboard")) {
      if (ImGui::BeginTable("KeyboardBindings",2,
          ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_RowBg|
          ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Action",ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Key",ImGuiTableColumnFlags_WidthFixed,132.0F);
        ImGui::TableHeadersRow();
        for (std::size_t i=0;i<state.keys.size();++i) {
          ImGui::PushID(static_cast<int>(i));
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          ImGui::TextUnformatted(kActionNames[i]);
          ImGui::TableSetColumnIndex(1);
          const auto* key_name=SDL_GetKeyName(state.keys[i]);
          const std::string label=state.capture_key_action==static_cast<int>(i)
              ? "Press a key..." : (key_name[0] ? key_name : "Unknown");
          if (ImGui::Button(label.c_str(),ImVec2(-1,0))) {
            state.capture_key_action=static_cast<int>(i);
            state.capture_button_action=-1;
          }
          ImGui::PopID();
        }
        ImGui::EndTable();
      }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Controller")) {
      if (ImGui::BeginTable("GamepadBindings",2,
          ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_RowBg|
          ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Action",ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Button",ImGuiTableColumnFlags_WidthFixed,132.0F);
        ImGui::TableHeadersRow();
        for (std::size_t i=0;i<state.buttons.size();++i) {
          ImGui::PushID(static_cast<int>(100+i));
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          ImGui::TextUnformatted(kActionNames[i]);
          ImGui::TableSetColumnIndex(1);
          const std::string label=state.capture_button_action==static_cast<int>(i)
              ? "Press a button..." : gamepad_button_name(state.buttons[i]);
          if (ImGui::Button(label.c_str(),ImVec2(-1,0))) {
            state.capture_button_action=static_cast<int>(i);
            state.capture_key_action=-1;
          }
          ImGui::PopID();
        }
        ImGui::EndTable();
      }
      ImGui::TextDisabled("Joystick directions may also use the left and right sticks.");
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Paddles")) {
      const char* axes[]={"Left Stick X","Left Stick Y","Right Stick X","Right Stick Y",
                          "Left Trigger","Right Trigger"};
      for (std::size_t i=0;i<state.paddle_axes.size();++i) {
        ImGui::PushID(static_cast<int>(200+i));
        ImGui::Text("Paddle %zu",i+1);
        ImGui::SameLine();
        int selected=static_cast<int>(state.paddle_axes[i]);
        if (ImGui::Combo("##axis",&selected,axes,SDL_GAMEPAD_AXIS_COUNT)) {
          state.paddle_axes[i]=static_cast<SDL_GamepadAxis>(selected);
          save_controls(state);
        }
        ImGui::PopID();
      }
      ImGui::TextDisabled("Keyboard defaults: J/L, I/K, keypad 4/6 and 8/2.");
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
}

} // namespace

int main() {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) return 1;

  SDL_Window* window=SDL_CreateWindow(
      "Atari 2600 Recomp",1440,900,
      SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (window==nullptr) { SDL_Quit(); return 1; }

  SDL_Renderer* renderer=SDL_CreateRenderer(window,nullptr);
  if (renderer==nullptr) {
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  SDL_Texture* game_texture=SDL_CreateTexture(
      renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,
      atari2600::AtariMachine::ScreenWidth,atari2600::AtariMachine::NtscHeight);
  if (game_texture==nullptr) {
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  const SDL_AudioSpec audio_spec{SDL_AUDIO_F32,1,48000};
  SDL_AudioStream* audio_stream=SDL_OpenAudioDeviceStream(
      SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&audio_spec,nullptr,nullptr);
  if (audio_stream!=nullptr) SDL_ResumeAudioStreamDevice(audio_stream);
  else SDL_Log("TIA audio output unavailable: %s",SDL_GetError());

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  ImGuiStyle& style=ImGui::GetStyle();
  style.WindowPadding=ImVec2(18.0F,14.0F);
  style.FramePadding=ImVec2(12.0F,8.0F);
  style.ItemSpacing=ImVec2(10.0F,9.0F);
  style.WindowRounding=10.0F;
  style.ChildRounding=8.0F;
  style.FrameRounding=6.0F;
  style.PopupRounding=6.0F;
  style.ScrollbarRounding=8.0F;
  const ImGuiStyle base_style=style;
  constexpr float base_font_scale=1.0F;
  // Keyboard input belongs to the game and remapping controls, not ImGui navigation.
  if (!ImGui_ImplSDL3_InitForSDLRenderer(window,renderer) ||
      !ImGui_ImplSDLRenderer3_Init(renderer)) {
    ImGui::DestroyContext();
    if (audio_stream!=nullptr) SDL_DestroyAudioStream(audio_stream);
    SDL_DestroyTexture(game_texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  apply_display_scaling(window,renderer,base_style,base_font_scale);

  AppState state;
  load_controls(state);
  int gamepad_count=0;
  SDL_JoystickID* gamepad_ids=SDL_GetGamepads(&gamepad_count);
  if (gamepad_ids!=nullptr && gamepad_count>0) state.gamepad=SDL_OpenGamepad(gamepad_ids[0]);
  SDL_free(gamepad_ids);

  bool running=true;
  bool request_frame_step=false;
  Uint64 next_frame_deadline=SDL_GetTicksNS();
  constexpr Uint64 frame_period_ns=1000000000ULL/60ULL;

  while (running) {
    std::filesystem::path pending_export_parent;
    std::string export_status_to_show;
    {
      std::lock_guard lock(state.export_mutex);
      if (state.export_folder_ready) {
        pending_export_parent=state.export_parent_folder;
        state.export_folder_ready=false;
      }
      export_status_to_show=state.export_status;
    }
    if (!pending_export_parent.empty() && state.loaded) {
      const auto& cartridge=state.machine.cartridge();
      const auto analysis=atari2600::RomAnalyzer::analyze(cartridge);
      const auto result=atari2600::ProjectExporter::export_project(
          cartridge,analysis,pending_export_parent);
      std::lock_guard lock(state.export_mutex);
      state.export_status=result.success
          ? "Native game project exported to: "+result.project_directory.string()
          : "Native project export failed: "+result.error;
      export_status_to_show=state.export_status;
    }

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL3_ProcessEvent(&event);
      if(event.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED||
         event.type==SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
        apply_display_scaling(window,renderer,base_style,base_font_scale);
      if (event.type==SDL_EVENT_QUIT) running=false;

      if (event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_KEY_UP) {
        const bool pressed=event.type==SDL_EVENT_KEY_DOWN;
        if(pressed&&!event.key.repeat&&state.capture_key_action<0&&
           event.key.key==SDLK_F2&&state.loaded) restart_preview(state);
        if (pressed && !event.key.repeat && state.capture_key_action>=0) {
          state.keys[static_cast<std::size_t>(state.capture_key_action)]=event.key.key;
          state.capture_key_action=-1;
          state.key_down.fill(false);
          state.action_pressed_latch.fill(false);
          save_controls(state);
        } else if (!event.key.repeat || !pressed) {
          for (std::size_t i=0;i<state.keys.size();++i) {
            if (state.keys[i]!=event.key.key) continue;
            state.key_down[i]=pressed;
            if (pressed && state.playing) state.action_pressed_latch[i]=true;
          }
        }
      }
      if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
        state.key_down.fill(false);
        state.button_down.fill(false);
        state.action_pressed_latch.fill(false);
        state.axis_values.fill(0);
      }

      if (event.type==SDL_EVENT_GAMEPAD_ADDED && state.gamepad==nullptr) {
        state.gamepad=SDL_OpenGamepad(event.gdevice.which);
      } else if (event.type==SDL_EVENT_GAMEPAD_REMOVED && state.gamepad!=nullptr &&
                 SDL_GetGamepadID(state.gamepad)==event.gdevice.which) {
        SDL_CloseGamepad(state.gamepad);
        state.gamepad=nullptr;
        state.button_down.fill(false);
        state.axis_values.fill(0);
      } else if (event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                 event.type==SDL_EVENT_GAMEPAD_BUTTON_UP) {
        const bool pressed=event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        const auto button=static_cast<SDL_GamepadButton>(event.gbutton.button);
        if (pressed && state.capture_button_action>=0) {
          state.buttons[static_cast<std::size_t>(state.capture_button_action)]=button;
          state.capture_button_action=-1;
          state.button_down.fill(false);
          state.action_pressed_latch.fill(false);
          save_controls(state);
        } else {
          for (std::size_t i=0;i<state.buttons.size();++i) {
            if (state.buttons[i]!=button) continue;
            state.button_down[i]=pressed;
            if (pressed && state.playing) state.action_pressed_latch[i]=true;
          }
        }
      } else if (event.type==SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        const auto axis=static_cast<SDL_GamepadAxis>(event.gaxis.axis);
        if (axis>=0 && axis<SDL_GAMEPAD_AXIS_COUNT) {
          state.axis_values[static_cast<std::size_t>(axis)]=event.gaxis.value;
        }
      }
    }

    const Uint64 now=SDL_GetTicksNS();
    if (state.loaded && state.playing && now>=next_frame_deadline) {
      refresh_controller_inputs(state,true);
      const auto run=state.machine.run_frame();
      advance_reset_sequence(state);
      state.action_pressed_latch.fill(false);
      queue_audio(audio_stream,state.machine);
      if (!run.ok) { state.runtime_error=run.error; state.playing=false; }
      next_frame_deadline=now+frame_period_ns;
    } else if (state.loaded && request_frame_step) {
      refresh_controller_inputs(state,true);
      const auto run=state.machine.run_frame();
      advance_reset_sequence(state);
      state.action_pressed_latch.fill(false);
      queue_audio(audio_stream,state.machine);
      if (!run.ok) { state.runtime_error=run.error; state.playing=false; }
      request_frame_step=false;
    }

    if (state.loaded) {
      const auto pixels=state.machine.framebuffer();
      SDL_UpdateTexture(game_texture,nullptr,pixels.data(),
          atari2600::AtariMachine::ScreenWidth*static_cast<int>(sizeof(std::uint32_t)));
    }

    ImGui_ImplSDL3_NewFrame();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(0,0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("Atari 2600 Recomp",nullptr,
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);

    ImGui::TextUnformatted("ATARI 2600 RECOMP");
    ImGui::SameLine();
    ImGui::TextDisabled("Native recompilation workbench");
    ImGui::Separator();

    if (ImGui::Button("Open ROM...",ImVec2(150,36))) {
      SDL_ShowOpenFileDialog(on_file_selected,&state,window,kRomFilters,2,nullptr,false);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!state.loaded);
    if (ImGui::Button(state.playing ? "Pause Preview" : "Run Preview",ImVec2(150,36))) {
      if(!state.playing&&!state.preview_started) schedule_startup_reset(state);
      state.playing=!state.playing;
      if (state.playing) state.action_pressed_latch.fill(false);
      next_frame_deadline=SDL_GetTicksNS();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset",ImVec2(100,36))) {
      restart_preview(state);
      next_frame_deadline=SDL_GetTicksNS();
    }
    ImGui::SameLine();
    if (ImGui::Button("Step Frame",ImVec2(120,36))) {
      request_frame_step=true;
      state.playing=false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Export Native Project",ImVec2(210,36))) {
      show_export_destination_dialog(state,window);
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Save the project to a parent folder. A game-named folder will be created inside it.");
    }
    ImGui::EndDisabled();

    ImGui::Separator();
    const ImVec2 workspace=ImGui::GetContentRegionAvail();
    const float sidebar_width=std::clamp(workspace.x*0.29F,280.0F,390.0F);
    ImGui::BeginChild("CartridgeSidebar",ImVec2(sidebar_width,0),true);
    ImGui::TextDisabled("CARTRIDGE");
    if (state.loaded) {
      const auto& cart=state.machine.cartridge();
      ImGui::TextWrapped("%s",cart.source.filename().string().c_str());
      ImGui::Text("%zu bytes  ·  NTSC profile",cart.size());
      ImGui::TextDisabled("SHA-256");
      ImGui::PushTextWrapPos(0.0F);
      ImGui::TextUnformatted(cart.sha256.c_str());
      ImGui::PopTextWrapPos();
      ImGui::Separator();
      ImGui::TextDisabled("PREVIEW STATUS");
      ImGui::TextColored(state.playing?ImVec4(0.35F,0.85F,0.55F,1.0F):
                                      ImVec4(0.85F,0.72F,0.35F,1.0F),
                         "%s",state.playing?"Running":"Paused");
      ImGui::Text("Frame  %llu",
          static_cast<unsigned long long>(state.machine.frame_count()));
    } else {
      ImGui::TextWrapped("No cartridge loaded. Open a legally obtained 2 KiB/4 KiB linear, 8 KiB F8, or 16 KiB F6 ROM to inspect it and generate a standalone native project.");
      ImGui::Spacing();
      ImGui::TextDisabled("INITIAL TEST TARGETS");
      ImGui::BulletText("Oink!");
      ImGui::BulletText("Barnstorming");
      ImGui::BulletText("Pitfall!");
      ImGui::BulletText("Yars' Revenge");
    }
    if (!state.error.empty()) {
      ImGui::Separator();
      ImGui::TextColored(ImVec4(1.0F,0.36F,0.32F,1.0F),"Cartridge error");
      ImGui::TextWrapped("%s",state.error.c_str());
    }
    if (!state.runtime_error.empty()) {
      ImGui::Separator();
      ImGui::TextColored(ImVec4(1.0F,0.55F,0.28F,1.0F),"Runtime error");
      ImGui::TextWrapped("%s",state.runtime_error.c_str());
    }
    if(state.reset_frames_remaining>0)
      ImGui::TextDisabled("Atari RESET switch asserted; waiting for a game SWCHB read.");
    else if(state.startup_reset_delay_frames>0)
      ImGui::TextDisabled("Startup reset scheduled after ROM initialization.");
    else if(state.reset_timed_out)
      ImGui::TextColored(ImVec4(1.0F,0.55F,0.28F,1.0F),
        "The cartridge did not read the Atari RESET switch during the pulse.");
    if (!export_status_to_show.empty()) {
      ImGui::Separator();
      ImGui::TextDisabled("EXPORT");
      ImGui::TextWrapped("%s",export_status_to_show.c_str());
    }
    ImGui::Spacing();
    draw_controls(state);
    ImGui::EndChild();

    ImGui::SameLine(0,12.0F);
    ImGui::BeginChild("GameWorkspace",ImVec2(0,0),true);
    ImGui::TextDisabled("GAME VIEW");
    ImGui::SameLine();
    ImGui::TextDisabled(state.loaded
        ? "Reference preview · generated projects run separately"
        : "Waiting for a cartridge");
    ImGui::Separator();
    if (state.loaded) {
      const ImVec2 available=ImGui::GetContentRegionAvail();
      // Reserve room for the live CPU/frame readout below the picture.
      // Present the 160x262 raster in a television-shaped 4:3 viewing area.
      const float aspect=4.0F/3.0F;
      const float image_area_height=std::max(1.0F,available.y-82.0F);
      const float width=std::max(1.0F,std::min(available.x,image_area_height*aspect));
      const float height=width/aspect;
      const float offset_x=std::max(0.0F,(available.x-width)*0.5F);
      const float offset_y=std::max(0.0F,(image_area_height-height)*0.5F);
      ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX()+offset_x,
                                 ImGui::GetCursorPosY()+offset_y));
      const float uv_top=static_cast<float>(atari2600::AtariMachine::NtscFirstVisibleLine)/
          static_cast<float>(atari2600::AtariMachine::NtscHeight);
      const float uv_bottom=static_cast<float>(atari2600::AtariMachine::NtscFirstVisibleLine+
          atari2600::AtariMachine::NtscVisibleHeight)/
          static_cast<float>(atari2600::AtariMachine::NtscHeight);
      ImGui::Image((ImTextureID)(intptr_t)game_texture,ImVec2(width,height),
                   ImVec2(0.0F,uv_top),ImVec2(1.0F,uv_bottom));
      const auto& cpu=state.machine.cpu_state();
      ImGui::Separator();
      ImGui::Text("PC $%04X    A $%02X    X $%02X    Y $%02X    SP $%02X    P $%02X",
          cpu.pc,cpu.a,cpu.x,cpu.y,cpu.sp,cpu.status);
      ImGui::TextDisabled("Cycles %llu  ·  frame %llu  ·  Native export uses generated C++ blocks.",
          static_cast<unsigned long long>(cpu.cycles),
          static_cast<unsigned long long>(state.machine.frame_count()));
    } else {
      ImGui::Spacing();
      ImGui::Spacing();
      ImGui::TextUnformatted("Welcome to Atari 2600 Recomp");
      ImGui::TextWrapped("Load a cartridge to view its metadata, inspect the reference runtime, remap inputs and export a self-contained native game project.");
      ImGui::Spacing();
      if (ImGui::Button("Choose a ROM to get started",ImVec2(260,44))) {
        SDL_ShowOpenFileDialog(on_file_selected,&state,window,kRomFilters,2,nullptr,false);
      }
      ImGui::Spacing();
      ImGui::TextDisabled("The reference preview is a development tool. Exported games execute generated native C++ and include their own small launcher.");
    }
    ImGui::EndChild();
    ImGui::End();

    ImGui::Render();
    SDL_SetRenderDrawColor(renderer,18,21,28,255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),renderer);
    SDL_RenderPresent(renderer);
    SDL_Delay(1);
  }

  save_controls(state);
  if (state.gamepad!=nullptr) SDL_CloseGamepad(state.gamepad);
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  if (audio_stream!=nullptr) SDL_DestroyAudioStream(audio_stream);
  SDL_DestroyTexture(game_texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
