#include "launcher/game_api.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#ifndef GAME_LAUNCHER_PROJECT_NAME
#define GAME_LAUNCHER_PROJECT_NAME "AtariGame"
#endif

namespace {

constexpr std::size_t kActionCount=18;
constexpr std::size_t kGamepadActionCount=10;
constexpr std::uint32_t kStartupResetDelayFrames=60;
constexpr std::uint32_t kConsoleSwitchPulseMaxFrames=180;
constexpr std::uint32_t kConsoleSwitchPulseFramesAfterRead=8;
constexpr const char* kActionNames[kActionCount]={
  "Joystick 1 Up","Joystick 1 Down","Joystick 1 Left","Joystick 1 Right","Joystick 1 Fire",
  "Joystick 2 Up","Joystick 2 Down","Joystick 2 Left","Joystick 2 Right","Joystick 2 Fire",
  "Paddle 1 Decrease","Paddle 1 Increase","Paddle 2 Decrease","Paddle 2 Increase",
  "Paddle 3 Decrease","Paddle 3 Increase","Paddle 4 Decrease","Paddle 4 Increase"
};

constexpr SDL_Scancode kDefaultKeys[kActionCount]={
  SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,SDL_SCANCODE_LEFT,SDL_SCANCODE_RIGHT,SDL_SCANCODE_SPACE,
  SDL_SCANCODE_W,SDL_SCANCODE_S,SDL_SCANCODE_A,SDL_SCANCODE_D,SDL_SCANCODE_F,
  SDL_SCANCODE_J,SDL_SCANCODE_L,SDL_SCANCODE_I,SDL_SCANCODE_K,
  SDL_SCANCODE_KP_4,SDL_SCANCODE_KP_6,SDL_SCANCODE_KP_8,SDL_SCANCODE_KP_2
};

constexpr SDL_GamepadButton kDefaultButtons[kGamepadActionCount]={
  SDL_GAMEPAD_BUTTON_DPAD_UP,SDL_GAMEPAD_BUTTON_DPAD_DOWN,
  SDL_GAMEPAD_BUTTON_DPAD_LEFT,SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
  SDL_GAMEPAD_BUTTON_SOUTH,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
  SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,SDL_GAMEPAD_BUTTON_BACK,
  SDL_GAMEPAD_BUTTON_START,SDL_GAMEPAD_BUTTON_EAST
};

constexpr SDL_GamepadAxis kDefaultPaddleAxes[4]={
  SDL_GAMEPAD_AXIS_LEFTX,SDL_GAMEPAD_AXIS_LEFTY,
  SDL_GAMEPAD_AXIS_RIGHTX,SDL_GAMEPAD_AXIS_RIGHTY
};

struct Settings {
  bool integer_scale{true};
  bool linear_filter{false};
  bool scanlines{false};
  bool fullscreen{false};
  bool muted{false};
  float volume{0.8F};
  std::array<SDL_Scancode,kActionCount> keys{};
  std::array<SDL_GamepadButton,kGamepadActionCount> buttons{};
  std::array<int,kGamepadActionCount> joystick_buttons{};
  std::array<SDL_GamepadAxis,4> paddle_axes{};
};

struct AppState {
  std::unique_ptr<recomp::Game> game;
  SDL_Window* window{};
  SDL_Gamepad* gamepad{};
  SDL_Joystick* joystick{};
  SDL_Texture* texture{};
  std::uint32_t texture_width{};
  std::uint32_t texture_height{};
  Settings settings;
  std::array<bool,kActionCount> key_down{};
  std::array<bool,kActionCount> action_pressed_latch{};
  std::array<bool,kGamepadActionCount> button_down{};
  std::array<std::uint8_t,4> paddle_values{128,128,128,128};
  int capture_key{-1};
  int capture_button{-1};
  int capture_joystick_button{-1};
  bool pending_select_pulse{false};
  bool running{true};
  bool options_open{true};
  bool paused{true};
  bool game_started{false};
  bool step_requested{false};
  std::uint32_t startup_reset_delay_frames{};
  std::uint32_t reset_frames_remaining{};
  std::uint64_t reset_asserted_reads_before{};
  bool reset_seen_by_game{false};
  bool reset_timed_out{false};
  recomp::InputDiagnostics input_trace{};
  std::string runtime_error;
  std::filesystem::path preferences_file;
};

std::filesystem::path preferences_path() {
  char* base=SDL_GetPrefPath("GeneratedAtariGame",GAME_LAUNCHER_PROJECT_NAME);
  if (!base) return {};
  const auto result=std::filesystem::path(base)/"settings.ini";
  SDL_free(base);
  return result;
}

void set_default_controls(Settings& settings) {
  std::copy(std::begin(kDefaultKeys),std::end(kDefaultKeys),settings.keys.begin());
  std::copy(std::begin(kDefaultButtons),std::end(kDefaultButtons),settings.buttons.begin());
  settings.joystick_buttons.fill(-1);
  settings.joystick_buttons[4]=0;
  std::copy(std::begin(kDefaultPaddleAxes),std::end(kDefaultPaddleAxes),settings.paddle_axes.begin());
}

void save_settings(const AppState& state) {
  if (state.preferences_file.empty()) return;
  std::error_code ec;
  std::filesystem::create_directories(state.preferences_file.parent_path(),ec);
  std::ofstream out(state.preferences_file,std::ios::trunc);
  if (!out) return;
  out << "integer_scale=" << state.settings.integer_scale << '\n'
      << "linear_filter=" << state.settings.linear_filter << '\n'
      << "scanlines=" << state.settings.scanlines << '\n'
      << "fullscreen=" << state.settings.fullscreen << '\n'
      << "muted=" << state.settings.muted << '\n'
      << "volume=" << state.settings.volume << '\n';
  for (std::size_t i=0;i<state.settings.keys.size();++i)
    out << "key_" << i << '=' << static_cast<int>(state.settings.keys[i]) << '\n';
  for (std::size_t i=0;i<state.settings.buttons.size();++i)
    out << "button_" << i << '=' << static_cast<int>(state.settings.buttons[i]) << '\n';
  for (std::size_t i=0;i<state.settings.joystick_buttons.size();++i)
    out << "joystick_button_" << i << '=' << state.settings.joystick_buttons[i] << '\n';
  for (std::size_t i=0;i<state.settings.paddle_axes.size();++i)
    out << "paddle_axis_" << i << '=' << static_cast<int>(state.settings.paddle_axes[i]) << '\n';
}

void load_settings(AppState& state) {
  set_default_controls(state.settings);
  state.preferences_file=preferences_path();
  std::ifstream in(state.preferences_file);
  std::string line;
  while (std::getline(in,line)) {
    const auto sep=line.find('=');
    if (sep==std::string::npos) continue;
    const auto key=line.substr(0,sep);
    const auto value=line.substr(sep+1);
    try {
      if (key=="integer_scale") state.settings.integer_scale=std::stoi(value)!=0;
      else if (key=="linear_filter") state.settings.linear_filter=std::stoi(value)!=0;
      else if (key=="scanlines") state.settings.scanlines=std::stoi(value)!=0;
      else if (key=="fullscreen") state.settings.fullscreen=std::stoi(value)!=0;
      else if (key=="muted") state.settings.muted=std::stoi(value)!=0;
      else if (key=="volume") state.settings.volume=std::clamp(std::stof(value),0.0F,2.0F);
      else if (key.rfind("key_",0)==0) {
        const auto i=static_cast<std::size_t>(std::stoul(key.substr(4)));
        const auto v=std::stoi(value);
        if (i<state.settings.keys.size() && v>=0 && v<SDL_SCANCODE_COUNT)
          state.settings.keys[i]=static_cast<SDL_Scancode>(v);
      } else if (key.rfind("button_",0)==0) {
        const auto i=static_cast<std::size_t>(std::stoul(key.substr(7)));
        const auto v=std::stoi(value);
        if (i<state.settings.buttons.size() && v>=0 && v<SDL_GAMEPAD_BUTTON_COUNT)
          state.settings.buttons[i]=static_cast<SDL_GamepadButton>(v);
      } else if (key.rfind("joystick_button_",0)==0) {
        const auto i=static_cast<std::size_t>(std::stoul(key.substr(16)));
        const auto v=std::stoi(value);
        if (i<state.settings.joystick_buttons.size() && v>=-1 && v<256)
          state.settings.joystick_buttons[i]=v;
      } else if (key.rfind("paddle_axis_",0)==0) {
        const auto i=static_cast<std::size_t>(std::stoul(key.substr(12)));
        const auto v=std::stoi(value);
        if (i<state.settings.paddle_axes.size() && v>=0 && v<SDL_GAMEPAD_AXIS_COUNT)
          state.settings.paddle_axes[i]=static_cast<SDL_GamepadAxis>(v);
      }
    } catch (...) {
      // Invalid preference values leave the default in place.
    }
  }
}

void request_console_reset(AppState& state) {
  state.reset_asserted_reads_before=state.game->input_diagnostics().reset_asserted_reads;
  state.reset_seen_by_game=false;
  state.reset_timed_out=false;
  state.reset_frames_remaining=kConsoleSwitchPulseMaxFrames;
}

void restart_game(AppState& state) {
  if (!state.game) return;
  state.game->reset();
  state.game_started=true;
  state.options_open=false;
  state.paused=false;
  state.startup_reset_delay_frames=kStartupResetDelayFrames;
  state.reset_frames_remaining=0;
  state.reset_seen_by_game=false;
  state.reset_timed_out=false;
  state.pending_select_pulse=false;
  state.key_down.fill(false);
  state.button_down.fill(false);
  state.action_pressed_latch.fill(false);
  state.input_trace=state.game->input_diagnostics();
  state.runtime_error.clear();
}

void advance_reset_sequence(AppState& state) {
  state.input_trace=state.game->input_diagnostics();
  if (state.reset_frames_remaining>0) {
    if (state.input_trace.reset_asserted_reads>state.reset_asserted_reads_before) {
      state.reset_seen_by_game=true;
      if (state.reset_frames_remaining>kConsoleSwitchPulseFramesAfterRead)
        state.reset_frames_remaining=kConsoleSwitchPulseFramesAfterRead;
    }
    --state.reset_frames_remaining;
    if (state.reset_frames_remaining==0&&!state.reset_seen_by_game)
      state.reset_timed_out=true;
  } else if (state.startup_reset_delay_frames>0) {
    --state.startup_reset_delay_frames;
    if (state.startup_reset_delay_frames==0) request_console_reset(state);
  }
}

const char* button_name(SDL_GamepadButton button) {
  switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH:return "South";
    case SDL_GAMEPAD_BUTTON_EAST:return "East";
    case SDL_GAMEPAD_BUTTON_WEST:return "West";
    case SDL_GAMEPAD_BUTTON_NORTH:return "North";
    case SDL_GAMEPAD_BUTTON_BACK:return "Back";
    case SDL_GAMEPAD_BUTTON_START:return "Start";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK:return "L3";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:return "R3";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:return "L1";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:return "R1";
    case SDL_GAMEPAD_BUTTON_DPAD_UP:return "D-pad Up";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:return "D-pad Down";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:return "D-pad Left";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:return "D-pad Right";
    default:return "Unmapped";
  }
}

const char* axis_name(SDL_GamepadAxis axis) {
  switch (axis) {
    case SDL_GAMEPAD_AXIS_LEFTX:return "Left Stick X";
    case SDL_GAMEPAD_AXIS_LEFTY:return "Left Stick Y";
    case SDL_GAMEPAD_AXIS_RIGHTX:return "Right Stick X";
    case SDL_GAMEPAD_AXIS_RIGHTY:return "Right Stick Y";
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:return "Left Trigger";
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:return "Right Trigger";
    default:return "Unknown";
  }
}

bool axis_negative(Sint16 value) { return value < -12000; }
bool axis_positive(Sint16 value) { return value > 12000; }

std::uint8_t axis_to_paddle(Sint16 value,SDL_GamepadAxis axis) {
  if (axis==SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis==SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
    return static_cast<std::uint8_t>(
        (static_cast<std::uint32_t>(std::max<Sint16>(0,value))*255U)/32767U);
  }
  return static_cast<std::uint8_t>(
      (static_cast<std::uint32_t>(static_cast<int>(value)+32768)*255U)/65535U);
}

bool action_down(const AppState& state,std::size_t i,const bool* keyboard_state) {
  const auto scancode=state.settings.keys[i];
  const bool polled_key=keyboard_state && scancode>SDL_SCANCODE_UNKNOWN &&
      scancode<SDL_SCANCODE_COUNT && keyboard_state[scancode];
  const bool keyboard=state.key_down[i]||polled_key||state.action_pressed_latch[i];
  const bool gamepad=i<state.settings.buttons.size() && state.gamepad &&
      state.settings.buttons[i]>=0 && state.settings.buttons[i]<SDL_GAMEPAD_BUTTON_COUNT &&
      (state.button_down[i]||SDL_GetGamepadButton(state.gamepad,state.settings.buttons[i]));
  const int raw_button=i<state.settings.joystick_buttons.size()?state.settings.joystick_buttons[i]:-1;
  const bool joystick=state.joystick && raw_button>=0 &&
      raw_button<SDL_GetNumJoystickButtons(state.joystick) &&
      SDL_GetJoystickButton(state.joystick,raw_button);
  return keyboard||gamepad||joystick;
}

recomp::InputState make_input(AppState& state) {
  recomp::InputState input;
  const auto* keys=SDL_GetKeyboardState(nullptr);
  const auto axis=[&state](SDL_GamepadAxis selected)->Sint16 {
    return state.gamepad?SDL_GetGamepadAxis(state.gamepad,selected):0;
  };
  const auto raw_axis=[&state](int index)->Sint16 {
    return state.joystick&&index<SDL_GetNumJoystickAxes(state.joystick)
        ?SDL_GetJoystickAxis(state.joystick,index):0;
  };
  Uint8 raw_hat=0;
  if(state.joystick&&SDL_GetNumJoystickHats(state.joystick)>0)
    raw_hat=SDL_GetJoystickHat(state.joystick,0);
  const bool raw_up=(raw_hat&SDL_HAT_UP)!=0||axis_negative(raw_axis(1));
  const bool raw_down=(raw_hat&SDL_HAT_DOWN)!=0||axis_positive(raw_axis(1));
  const bool raw_left=(raw_hat&SDL_HAT_LEFT)!=0||axis_negative(raw_axis(0));
  const bool raw_right=(raw_hat&SDL_HAT_RIGHT)!=0||axis_positive(raw_axis(0));
  auto& p0=input.joysticks[0];
  auto& p1=input.joysticks[1];
  p0={action_down(state,0,keys)||axis_negative(axis(SDL_GAMEPAD_AXIS_LEFTY))||raw_up,
      action_down(state,1,keys)||axis_positive(axis(SDL_GAMEPAD_AXIS_LEFTY))||raw_down,
      action_down(state,2,keys)||axis_negative(axis(SDL_GAMEPAD_AXIS_LEFTX))||raw_left,
      action_down(state,3,keys)||axis_positive(axis(SDL_GAMEPAD_AXIS_LEFTX))||raw_right,
      action_down(state,4,keys)};
  p1={action_down(state,5,keys)||axis_negative(axis(SDL_GAMEPAD_AXIS_RIGHTY)),
      action_down(state,6,keys)||axis_positive(axis(SDL_GAMEPAD_AXIS_RIGHTY)),
      action_down(state,7,keys)||axis_negative(axis(SDL_GAMEPAD_AXIS_RIGHTX)),
      action_down(state,8,keys)||axis_positive(axis(SDL_GAMEPAD_AXIS_RIGHTX)),
      action_down(state,9,keys)};
  if(state.gamepad) {
    for(std::size_t i=0;i<state.settings.paddle_axes.size();++i) {
      const auto selected=state.settings.paddle_axes[i];
      state.paddle_values[i]=axis_to_paddle(axis(selected),selected);
    }
  } else if(state.joystick) {
    for(int i=0;i<SDL_GetNumJoystickAxes(state.joystick)&&i<4;++i) {
      const auto value=SDL_GetJoystickAxis(state.joystick,i);
      state.paddle_values[static_cast<std::size_t>(i)]=static_cast<std::uint8_t>(
        (static_cast<std::uint32_t>(static_cast<int>(value)+32768)*255U)/65535U);
    }
  }
  for(std::size_t i=0;i<4;++i) {
    const auto decrease=10U+i*2U,increase=decrease+1U;
    if(action_down(state,decrease,keys)&&!action_down(state,increase,keys)&&state.paddle_values[i]>0)
      --state.paddle_values[i];
    if(action_down(state,increase,keys)&&!action_down(state,decrease,keys)&&state.paddle_values[i]<255)
      ++state.paddle_values[i];
  }
  input.paddles=state.paddle_values;
  input.paddle_fire={p0.fire,p1.fire};
  input.reset_pressed=state.reset_frames_remaining>0;
  input.select_pressed=state.pending_select_pulse;
  input.color_pressed=keys&&keys[SDL_SCANCODE_F1]!=0;
  return input;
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
    SDL_Log("Could not apply renderer pixel-density scale %.3f x %.3f: %s",
      density_x,density_y,SDL_GetError());
  float display_scale=SDL_GetWindowDisplayScale(window);
  if(!std::isfinite(display_scale)||display_scale<=0.0F) display_scale=pixel_density;
  const float content_scale=display_scale/pixel_density;
  ImGui::GetStyle()=base_style;
  ImGui::GetStyle().ScaleAllSizes(content_scale);
  ImGui::GetIO().FontGlobalScale=base_font_scale*content_scale;
  SDL_Log("Display scaling: window=%dx%d pixels=%dx%d render-scale=%.3f x %.3f display-scale=%.3f ui-scale=%.3f",
    window_width,window_height,pixel_width,pixel_height,density_x,density_y,display_scale,content_scale);
}

void draw_options(AppState& state) {
  if(!state.options_open) return;
  const ImVec2 display_size=ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos(ImVec2(0.0F,0.0F),ImGuiCond_Always);
  ImGui::SetNextWindowSize(display_size,ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0F);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(24,18));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(12,10));
  const auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
    ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus|
    ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoNavInputs|ImGuiWindowFlags_NoNavFocus;
  ImGui::Begin("##generated_game_launcher",nullptr,flags);
  ImGui::TextColored(ImVec4(0.98F,0.76F,0.32F,1.0F),"%s",GAME_LAUNCHER_PROJECT_NAME);
  ImGui::SameLine();
  ImGui::TextDisabled("NATIVE GAME LAUNCHER");
  ImGui::SameLine();
  const float right=ImGui::GetWindowWidth()-ImGui::GetStyle().WindowPadding.x-270.0F;
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),right));
  const char* start_label=state.game_started?"RESUME GAME":"START GAME";
  if(ImGui::Button(start_label,ImVec2(180,44))) {
    if(!state.game_started) {
      state.game_started=true;
      state.startup_reset_delay_frames=kStartupResetDelayFrames;
      state.reset_frames_remaining=0;
      state.reset_seen_by_game=false;
      state.reset_timed_out=false;
      state.input_trace=state.game->input_diagnostics();
    }
    state.options_open=false;
    state.paused=false;
    state.pending_select_pulse=false;
    state.action_pressed_latch.fill(false);
  }
  ImGui::SameLine();
  if(ImGui::Button("QUIT",ImVec2(100,44))) state.running=false;
  ImGui::TextDisabled("Configure controls, display and audio. Press Escape during play to return here.");
  ImGui::Separator();

  if(ImGui::BeginTabBar("generated_launcher_tabs",ImGuiTabBarFlags_FittingPolicyScroll)) {
    if(ImGui::BeginTabItem("Controls")) {
      ImGui::Spacing();
      ImGui::TextWrapped("Keyboard input works independently of controllers. Select a binding, then press the key or button to assign it.");
      if(state.gamepad) ImGui::Text("SDL gamepad detected: %s",SDL_GetGamepadName(state.gamepad));
      else if(state.joystick) ImGui::Text("Raw controller detected: %s",SDL_GetJoystickName(state.joystick));
      else ImGui::TextDisabled("No controller detected. Connect a USB/Bluetooth controller to use it.");
      const ImVec2 available=ImGui::GetContentRegionAvail();
      ImGui::BeginChild("##launcher_controls_scroll",ImVec2(0,available.y-56.0F),ImGuiChildFlags_Borders);
      if(ImGui::BeginTable("generated_bindings",4,
          ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Action",ImGuiTableColumnFlags_WidthStretch,1.15F);
        ImGui::TableSetupColumn("Keyboard",ImGuiTableColumnFlags_WidthStretch,0.9F);
        ImGui::TableSetupColumn("SDL Gamepad",ImGuiTableColumnFlags_WidthStretch,0.9F);
        ImGui::TableSetupColumn("Raw joystick",ImGuiTableColumnFlags_WidthStretch,0.9F);
        ImGui::TableHeadersRow();
        for(std::size_t i=0;i<kActionCount;++i) {
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          ImGui::TextUnformatted(kActionNames[i]);
          ImGui::TableSetColumnIndex(1);
          ImGui::PushID(static_cast<int>(i));
          const auto* key_name=SDL_GetScancodeName(state.settings.keys[i]);
          const std::string key_label=state.capture_key==static_cast<int>(i)
            ?"Press a key...":(key_name[0]?key_name:"Unmapped");
          if(ImGui::Button(key_label.c_str(),ImVec2(-1,32))) {
            state.capture_key=static_cast<int>(i);
            state.capture_button=-1;
            state.capture_joystick_button=-1;
          }
          ImGui::PopID();
          ImGui::TableSetColumnIndex(2);
          if(i<kGamepadActionCount) {
            ImGui::PushID(static_cast<int>(100+i));
            const std::string button_label=state.capture_button==static_cast<int>(i)
              ?"Press a button...":button_name(state.settings.buttons[i]);
            if(ImGui::Button(button_label.c_str(),ImVec2(-1,32))) {
              state.capture_button=static_cast<int>(i);
              state.capture_key=-1;
              state.capture_joystick_button=-1;
            }
            ImGui::PopID();
          } else ImGui::TextDisabled("Keyboard / analog");
          ImGui::TableSetColumnIndex(3);
          if(i<kGamepadActionCount) {
            ImGui::PushID(static_cast<int>(200+i));
            const int mapped=state.settings.joystick_buttons[i];
            const std::string raw_label=state.capture_joystick_button==static_cast<int>(i)
              ?"Press a button...":(mapped<0?"Unmapped":"Button "+std::to_string(mapped+1));
            if(ImGui::Button(raw_label.c_str(),ImVec2(-1,32))) {
              state.capture_joystick_button=static_cast<int>(i);
              state.capture_key=-1;
              state.capture_button=-1;
            }
            ImGui::PopID();
          } else ImGui::TextDisabled("Keyboard / analog");
        }
        ImGui::EndTable();
      }
      ImGui::Spacing();
      ImGui::TextUnformatted("ANALOG PADDLE AXES");
      const char* axes[]={"Left Stick X","Left Stick Y","Right Stick X","Right Stick Y",
                          "Left Trigger","Right Trigger"};
      for(std::size_t i=0;i<state.settings.paddle_axes.size();++i) {
        ImGui::PushID(static_cast<int>(300+i));
        ImGui::Text("Paddle %zu",i+1);
        ImGui::SameLine(150);
        int selected=static_cast<int>(state.settings.paddle_axes[i]);
        if(ImGui::Combo("##paddle_axis",&selected,axes,SDL_GAMEPAD_AXIS_COUNT)) {
          state.settings.paddle_axes[i]=static_cast<SDL_GamepadAxis>(selected);
          save_settings(state);
        }
        ImGui::PopID();
      }
      ImGui::EndChild();
      if(ImGui::Button("Restore default controls",ImVec2(240,40))) {
        set_default_controls(state.settings);
        state.key_down.fill(false);
        state.button_down.fill(false);
        state.action_pressed_latch.fill(false);
        state.capture_key=-1;
        state.capture_button=-1;
        state.capture_joystick_button=-1;
        state.paddle_values.fill(128);
        save_settings(state);
      }
      ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Video")) {
      ImGui::Spacing();
      ImGui::TextWrapped("The Atari picture is presented in its corrected 4:3 view. Nearest-neighbour scaling keeps original pixels crisp.");
      if(ImGui::Checkbox("Integer scaling",&state.settings.integer_scale)) save_settings(state);
      if(ImGui::Checkbox("Smooth pixel filtering",&state.settings.linear_filter)) {
        if(state.texture) SDL_SetTextureScaleMode(state.texture,
          state.settings.linear_filter?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST);
        save_settings(state);
      }
      if(ImGui::Checkbox("Scanline overlay",&state.settings.scanlines)) save_settings(state);
      if(ImGui::Checkbox("Fullscreen",&state.settings.fullscreen)) {
        SDL_SetWindowFullscreen(state.window,state.settings.fullscreen);
        save_settings(state);
      }
      ImGui::TextDisabled("Scanlines are off by default. They can be enabled here as an optional visual effect.");
      ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Audio")) {
      ImGui::Spacing();
      if(ImGui::Checkbox("Mute game audio",&state.settings.muted)) save_settings(state);
      if(ImGui::SliderFloat("Volume",&state.settings.volume,0.0F,2.0F,"%.0f%%")) save_settings(state);
      ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Game")) {
      ImGui::Spacing();
      if(ImGui::Button("Reset game",ImVec2(180,42))) restart_game(state);
      if(state.reset_frames_remaining>0) {
        ImGui::TextDisabled("Atari RESET switch pulse: waiting for the game to read SWCHB.");
      } else if(state.startup_reset_delay_frames>0) {
        ImGui::TextDisabled("Game startup: the Atari RESET switch will be pressed after initialization.");
      } else if(state.reset_timed_out) {
        ImGui::TextColored(ImVec4(1.0F,0.55F,0.28F,1.0F),
          "The game did not read the Atari RESET switch during the pulse.");
      }
      ImGui::SameLine();
      if(ImGui::Button("Step one frame",ImVec2(180,42))) state.step_requested=true;
      ImGui::TextDisabled("RESET and MODE remain visible during gameplay. F2 resets; Tab selects the next game mode.");
      ImGui::TextDisabled("Save states and rewind are not available in this generated runtime yet.");
      if(!state.runtime_error.empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0F,0.35F,0.25F,1.0F),"%s",state.runtime_error.c_str());
      }
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  ImGui::End();
  ImGui::PopStyleVar(3);
}

void draw_game_hud(AppState& state) {
  // Keep RESET and MODE available during play; the full launcher opens with Escape.
  ImGui::SetNextWindowPos(ImVec2(18,18),ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.84F);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,8.0F);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10,8));
  ImGui::Begin("##generated_game_controls",nullptr,
    ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoDecoration|
    ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoNavInputs|
    ImGuiWindowFlags_NoNavFocus|ImGuiWindowFlags_NoMove);
  if(ImGui::Button("RESET",ImVec2(92,38))) restart_game(state);
  ImGui::SameLine();
  if(ImGui::Button("MODE",ImVec2(92,38))) {
    state.pending_select_pulse=true;
    state.paused=false;
    state.game_started=true;
  }
  ImGui::End();
  ImGui::PopStyleVar(2);
}

} // namespace

int main() {
  if (!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMEPAD|SDL_INIT_JOYSTICK)) return 1;
  auto game=recomp::create_game();
  if (!game) {
    SDL_Log("Generated game factory returned no game instance.");
    SDL_Quit();
    return 1;
  }

  SDL_Window* window=SDL_CreateWindow(
      GAME_LAUNCHER_PROJECT_NAME,960,680,
      SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window) { SDL_Quit(); return 1; }
  SDL_SetWindowMinimumSize(window,820,560);
  SDL_Renderer* renderer=SDL_CreateRenderer(window,nullptr);
  if (!renderer) {
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  const SDL_AudioSpec audio_spec{SDL_AUDIO_F32,1,48000};
  SDL_AudioStream* audio=SDL_OpenAudioDeviceStream(
      SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&audio_spec,nullptr,nullptr);
  if (audio) SDL_ResumeAudioStreamDevice(audio);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  auto& io=ImGui::GetIO();
  io.FontGlobalScale=1.3F;
  auto& style=ImGui::GetStyle();
  style.ScaleAllSizes(1.25F);
  style.WindowRounding=10.0F;
  style.FrameRounding=6.0F;
  style.GrabRounding=6.0F;
  style.WindowBorderSize=0.0F;
  style.FramePadding=ImVec2(12,9);
  style.ItemSpacing=ImVec2(12,10);
  const ImGuiStyle base_style=style;
  constexpr float base_font_scale=1.3F;
  if (!ImGui_ImplSDL3_InitForSDLRenderer(window,renderer) ||
      !ImGui_ImplSDLRenderer3_Init(renderer)) {
    ImGui::DestroyContext();
    if (audio) SDL_DestroyAudioStream(audio);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  apply_display_scaling(window,renderer,base_style,base_font_scale);

  AppState state;
  state.game=std::move(game);
  state.window=window;
  load_settings(state);
  if (state.settings.fullscreen) SDL_SetWindowFullscreen(window,true);
  const auto open_controller=[&state]() {
    if(state.gamepad||state.joystick) return;
    int count=0;
    SDL_JoystickID* ids=SDL_GetGamepads(&count);
    if(ids&&count>0) state.gamepad=SDL_OpenGamepad(ids[0]);
    SDL_free(ids);
    if(state.gamepad) return;
    ids=SDL_GetJoysticks(&count);
    if(ids&&count>0) state.joystick=SDL_OpenJoystick(ids[0]);
    SDL_free(ids);
  };
  open_controller();

  Uint64 next_frame=SDL_GetTicksNS();
  constexpr Uint64 frame_period=1000000000ULL/60ULL;
  while (state.running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      ImGui_ImplSDL3_ProcessEvent(&event);
      if(event.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED||
         event.type==SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
        apply_display_scaling(window,renderer,base_style,base_font_scale);
      if (event.type==SDL_EVENT_QUIT) state.running=false;
      if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        if (state.capture_key>=0) {
          state.settings.keys[static_cast<std::size_t>(state.capture_key)]=event.key.scancode;
          state.capture_key=-1;
          state.key_down.fill(false);
          state.action_pressed_latch.fill(false);
          save_settings(state);
        } else {
          if(event.key.key==SDLK_ESCAPE) {
            state.options_open=!state.options_open;
            state.paused=state.options_open;
            if(!state.options_open) state.game_started=true;
            state.action_pressed_latch.fill(false);
            if(state.options_open) state.pending_select_pulse=false;
          }
          if(event.key.key==SDLK_TAB&&!state.options_open) {
            state.pending_select_pulse=true;
          }
          if (event.key.key==SDLK_F2) restart_game(state);
          if (event.key.key==SDLK_F11) {
            state.settings.fullscreen=!state.settings.fullscreen;
            SDL_SetWindowFullscreen(window,state.settings.fullscreen);
            save_settings(state);
          }
        }
      }
      if (event.type==SDL_EVENT_KEY_UP || event.type==SDL_EVENT_KEY_DOWN) {
        if (state.capture_key<0) {
          const bool pressed=event.type==SDL_EVENT_KEY_DOWN;
          for (std::size_t i=0;i<kActionCount;++i) {
            if (state.settings.keys[i]!=event.key.scancode) continue;
            state.key_down[i]=pressed;
            if (pressed&&!state.paused&&!state.options_open)
              state.action_pressed_latch[i]=true;
          }
        }
      }
      if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
        state.key_down.fill(false);
        state.button_down.fill(false);
        state.action_pressed_latch.fill(false);
      }
      if(event.type==SDL_EVENT_GAMEPAD_ADDED) {
        if(!state.gamepad) {
          SDL_Gamepad* opened=SDL_OpenGamepad(event.gdevice.which);
          if(opened) {
            if(state.joystick) { SDL_CloseJoystick(state.joystick); state.joystick=nullptr; }
            state.gamepad=opened;
          }
        }
      } else if(event.type==SDL_EVENT_GAMEPAD_REMOVED&&state.gamepad&&
                SDL_GetGamepadID(state.gamepad)==event.gdevice.which) {
        SDL_CloseGamepad(state.gamepad);
        state.gamepad=nullptr;
        state.button_down.fill(false);
        state.action_pressed_latch.fill(false);
        open_controller();
      } else if(event.type==SDL_EVENT_JOYSTICK_ADDED) {
        open_controller();
      } else if(event.type==SDL_EVENT_JOYSTICK_REMOVED&&state.joystick&&
                SDL_GetJoystickID(state.joystick)==event.jdevice.which) {
        SDL_CloseJoystick(state.joystick);
        state.joystick=nullptr;
        open_controller();
      } else if(event.type==SDL_EVENT_JOYSTICK_BUTTON_DOWN&&state.joystick&&
                event.jbutton.which==SDL_GetJoystickID(state.joystick)) {
        if(state.capture_joystick_button>=0) {
          state.settings.joystick_buttons[static_cast<std::size_t>(state.capture_joystick_button)]=
            static_cast<int>(event.jbutton.button);
          state.capture_joystick_button=-1;
          save_settings(state);
        } else if(!state.paused&&!state.options_open) {
          for(std::size_t i=0;i<state.settings.joystick_buttons.size();++i)
            if(state.settings.joystick_buttons[i]==static_cast<int>(event.jbutton.button))
              state.action_pressed_latch[i]=true;
        }
      } else if ((event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                  event.type==SDL_EVENT_GAMEPAD_BUTTON_UP) && state.gamepad &&
                 event.gbutton.which==SDL_GetGamepadID(state.gamepad)) {
        const bool pressed=event.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        const auto button=static_cast<SDL_GamepadButton>(event.gbutton.button);
        if (pressed && state.capture_button>=0) {
          state.settings.buttons[static_cast<std::size_t>(state.capture_button)]=button;
          state.capture_button=-1;
          state.button_down.fill(false);
          save_settings(state);
        } else {
          for (std::size_t i=0;i<state.settings.buttons.size();++i) {
            if(state.settings.buttons[i]!=button) continue;
            state.button_down[i]=pressed;
            if(pressed&&!state.paused&&!state.options_open)
              state.action_pressed_latch[i]=true;
          }
        }
      }
    }

    const Uint64 now=SDL_GetTicksNS();
    if (!state.paused && now>=next_frame) {
      auto input=make_input(state);
      state.game->run_frame(input);
      advance_reset_sequence(state);
      state.action_pressed_latch.fill(false);
      state.pending_select_pulse=false;
      if (audio) {
        auto samples=state.game->take_audio_samples();
        if (state.settings.muted) std::fill(samples.begin(),samples.end(),0.0F);
        else for (auto& sample:samples) sample=std::clamp(sample*state.settings.volume,-1.0F,1.0F);
        if (!samples.empty()) SDL_PutAudioStreamData(
            audio,samples.data(),static_cast<int>(samples.size()*sizeof(float)));
      }
      if (!state.game->last_error().empty()) {
        state.runtime_error=std::string(state.game->last_error());
        state.paused=true;
      }
      next_frame=now+frame_period;
    } else if (state.step_requested) {
      const auto input=make_input(state);
      state.game->run_frame(input);
      advance_reset_sequence(state);
      state.action_pressed_latch.fill(false);
      state.pending_select_pulse=false;
      state.step_requested=false;
      if (!state.game->last_error().empty()) {
        state.runtime_error=std::string(state.game->last_error());
        state.paused=true;
      }
    }

    const auto frame=state.game->video_frame();
    if (frame.width>0 && frame.height>0 && frame.argb_pixels.size()>=
        static_cast<std::size_t>(frame.width)*frame.height) {
      if (!state.texture || state.texture_width!=frame.width || state.texture_height!=frame.height) {
        if (state.texture) SDL_DestroyTexture(state.texture);
        state.texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING,static_cast<int>(frame.width),
            static_cast<int>(frame.height));
        state.texture_width=frame.width;
        state.texture_height=frame.height;
        if (state.texture) SDL_SetTextureScaleMode(
            state.texture,state.settings.linear_filter?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST);
      }
      if (state.texture) {
        SDL_UpdateTexture(state.texture,nullptr,frame.argb_pixels.data(),
            frame.pitch_bytes?static_cast<int>(frame.pitch_bytes):
              static_cast<int>(frame.width*sizeof(std::uint32_t)));
        SDL_SetRenderDrawColor(renderer,0,0,0,255);
        SDL_RenderClear(renderer);
        // SDL_RenderTexture coordinates are window coordinates. On HiDPI
        // displays SDL_GetRenderOutputSize returns physical pixels, which can
        // extend the destination beyond the client area and crop the bottom.
        int output_width=0,output_height=0;
        if (!SDL_GetWindowSize(window,&output_width,&output_height)) {
          SDL_Log("Could not query the launcher window size: %s",SDL_GetError());
          output_width=960;
          output_height=720;
        }
        constexpr float aspect=4.0F/3.0F;
        float width=static_cast<float>(output_width);
        float height=width/aspect;
        if (height>static_cast<float>(output_height)) {
          height=static_cast<float>(output_height);
          width=height*aspect;
        }
        if (state.settings.integer_scale) {
          // Atari pixels are 1.6:1; the visible 160x192 raster is 4:3.
          const int picture_width=(static_cast<int>(frame.width)*8)/5;
          const int scale=std::min(output_width/picture_width,
                                   output_height/static_cast<int>(frame.height));
          if (scale>=1) {
            width=static_cast<float>(picture_width*scale);
            height=static_cast<float>(static_cast<int>(frame.height)*scale);
          }
        }
        const SDL_FRect destination{
          (static_cast<float>(output_width)-width)*0.5F,
          (static_cast<float>(output_height)-height)*0.5F,width,height};
        SDL_RenderTexture(renderer,state.texture,nullptr,&destination);
        if (state.settings.scanlines) {
          SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
          SDL_SetRenderDrawColor(renderer,0,0,0,72);
          for (float y=destination.y;y<destination.y+destination.h;y+=2.0F) {
            const SDL_FRect line{destination.x,y,destination.w,1.0F};
            SDL_RenderFillRect(renderer,&line);
          }
          SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_NONE);
        }
      }
    } else {
      SDL_SetRenderDrawColor(renderer,0,0,0,255);
      SDL_RenderClear(renderer);
    }

    ImGui_ImplSDL3_NewFrame();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui::NewFrame();
    if(state.options_open) draw_options(state);
    else draw_game_hud(state);
    ImGui::Render();
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),renderer);
    SDL_RenderPresent(renderer);
    SDL_Delay(1);
  }

  save_settings(state);
  if (state.gamepad) SDL_CloseGamepad(state.gamepad);
  if (state.joystick) SDL_CloseJoystick(state.joystick);
  if (state.texture) SDL_DestroyTexture(state.texture);
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  if (audio) SDL_DestroyAudioStream(audio);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
