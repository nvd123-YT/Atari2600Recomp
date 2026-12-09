#include "launcher/game_api.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>

namespace {

std::uint8_t axis_to_paddle(Sint16 value) {
  return static_cast<std::uint8_t>(
      (static_cast<std::uint32_t>(static_cast<int>(value)+32768)*255U)/65535U);
}

bool axis_negative(Sint16 value) { return value < -12000; }
bool axis_positive(Sint16 value) { return value > 12000; }

void update_input(recomp::InputState& input, SDL_Gamepad* gamepad) {
  const bool up=(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_UP]!=0);
  const bool down=(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_DOWN]!=0);
  const bool left=(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_LEFT]!=0);
  const bool right=(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_RIGHT]!=0);
  const bool fire=(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE]!=0) ||
                  (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_Z]!=0);

  input.joysticks[0].up=up;
  input.joysticks[0].down=down;
  input.joysticks[0].left=left;
  input.joysticks[0].right=right;
  input.joysticks[0].fire=fire;

  const bool w=SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_W]!=0;
  const bool s=SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_S]!=0;
  const bool a=SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_A]!=0;
  const bool d=SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_D]!=0;
  input.joysticks[1]={w,s,a,d,
      SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_F]!=0};

  if (gamepad!=nullptr) {
    const Sint16 lx=SDL_GetGamepadAxis(gamepad,SDL_GAMEPAD_AXIS_LEFTX);
    const Sint16 ly=SDL_GetGamepadAxis(gamepad,SDL_GAMEPAD_AXIS_LEFTY);
    const Sint16 rx=SDL_GetGamepadAxis(gamepad,SDL_GAMEPAD_AXIS_RIGHTX);
    const Sint16 ry=SDL_GetGamepadAxis(gamepad,SDL_GAMEPAD_AXIS_RIGHTY);
    input.joysticks[0].up=input.joysticks[0].up ||
        SDL_GetGamepadButton(gamepad,SDL_GAMEPAD_BUTTON_DPAD_UP) || axis_negative(ly);
    input.joysticks[0].down=input.joysticks[0].down ||
        SDL_GetGamepadButton(gamepad,SDL_GAMEPAD_BUTTON_DPAD_DOWN) || axis_positive(ly);
    input.joysticks[0].left=input.joysticks[0].left ||
        SDL_GetGamepadButton(gamepad,SDL_GAMEPAD_BUTTON_DPAD_LEFT) || axis_negative(lx);
    input.joysticks[0].right=input.joysticks[0].right ||
        SDL_GetGamepadButton(gamepad,SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || axis_positive(lx);
    input.joysticks[0].fire=input.joysticks[0].fire ||
        SDL_GetGamepadButton(gamepad,SDL_GAMEPAD_BUTTON_SOUTH);

    input.joysticks[1].up=input.joysticks[1].up || axis_negative(ry);
    input.joysticks[1].down=input.joysticks[1].down || axis_positive(ry);
    input.joysticks[1].left=input.joysticks[1].left || axis_negative(rx);
    input.joysticks[1].right=input.joysticks[1].right || axis_positive(rx);
    input.joysticks[1].fire=input.joysticks[1].fire ||
        SDL_GetGamepadButton(gamepad,SDL_GAMEPAD_BUTTON_EAST);

    input.paddles[0]=axis_to_paddle(lx);
    input.paddles[1]=axis_to_paddle(ly);
    input.paddles[2]=axis_to_paddle(rx);
    input.paddles[3]=axis_to_paddle(ry);
    input.paddle_fire[0]=input.joysticks[0].fire;
    input.paddle_fire[1]=input.joysticks[1].fire;
  } else {
    const auto* keys=SDL_GetKeyboardState(nullptr);
    input.paddle_fire[0]=input.joysticks[0].fire;
    input.paddle_fire[1]=input.joysticks[1].fire;
    if (keys[SDL_SCANCODE_J] && input.paddles[0]>0) --input.paddles[0];
    if (keys[SDL_SCANCODE_L] && input.paddles[0]<255) ++input.paddles[0];
    if (keys[SDL_SCANCODE_I] && input.paddles[1]>0) --input.paddles[1];
    if (keys[SDL_SCANCODE_K] && input.paddles[1]<255) ++input.paddles[1];
    if (keys[SDL_SCANCODE_KP_4] && input.paddles[2]>0) --input.paddles[2];
    if (keys[SDL_SCANCODE_KP_6] && input.paddles[2]<255) ++input.paddles[2];
    if (keys[SDL_SCANCODE_KP_8] && input.paddles[3]>0) --input.paddles[3];
    if (keys[SDL_SCANCODE_KP_2] && input.paddles[3]<255) ++input.paddles[3];
  }

  const auto* keys=SDL_GetKeyboardState(nullptr);
  input.reset_pressed=keys[SDL_SCANCODE_F2]!=0;
  input.select_pressed=keys[SDL_SCANCODE_TAB]!=0;
  input.color_pressed=keys[SDL_SCANCODE_F1]!=0;
}

} // namespace

int main() {
  if (!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMEPAD)) return 1;

  auto game=recomp::create_game();
  if (!game) {
    SDL_Log("Generated game factory returned no game instance.");
    SDL_Quit();
    return 1;
  }

  SDL_Window* window=SDL_CreateWindow(
      "Generated Atari 2600 Game",960,720,
      SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window) { SDL_Quit(); return 1; }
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

  SDL_Gamepad* gamepad=nullptr;
  int count=0;
  SDL_JoystickID* ids=SDL_GetGamepads(&count);
  if (ids && count>0) gamepad=SDL_OpenGamepad(ids[0]);
  SDL_free(ids);

  SDL_Texture* texture=nullptr;
  std::uint32_t texture_width=0,texture_height=0;
  bool running=true;
  bool fullscreen=false;
  Uint64 next_frame=SDL_GetTicksNS();
  constexpr Uint64 frame_period=1000000000ULL/60ULL;

  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type==SDL_EVENT_QUIT) running=false;
      if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        if (event.key.key==SDLK_F2) game->reset();
        if (event.key.key==SDLK_F11) {
          fullscreen=!fullscreen;
          SDL_SetWindowFullscreen(window,fullscreen);
        }
      }
      if (event.type==SDL_EVENT_GAMEPAD_ADDED && gamepad==nullptr)
        gamepad=SDL_OpenGamepad(event.gdevice.which);
      if (event.type==SDL_EVENT_GAMEPAD_REMOVED && gamepad &&
          SDL_GetGamepadID(gamepad)==event.gdevice.which) {
        SDL_CloseGamepad(gamepad);
        gamepad=nullptr;
      }
    }

    const Uint64 now=SDL_GetTicksNS();
    if (now>=next_frame) {
      recomp::InputState input;
      update_input(input,gamepad);
      game->run_frame(input);
      if (audio) {
        auto samples=game->take_audio_samples();
        if (!samples.empty()) SDL_PutAudioStreamData(
            audio,samples.data(),static_cast<int>(samples.size()*sizeof(float)));
      }
      next_frame=now+frame_period;
    }

    const auto frame=game->video_frame();
    if (frame.width>0 && frame.height>0 && frame.argb_pixels.size()>=
        static_cast<std::size_t>(frame.width)*frame.height) {
      if (!texture || texture_width!=frame.width || texture_height!=frame.height) {
        if (texture) SDL_DestroyTexture(texture);
        texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,
            SDL_TEXTUREACCESS_STREAMING,static_cast<int>(frame.width),
            static_cast<int>(frame.height));
        texture_width=frame.width;
        texture_height=frame.height;
      }
      if (texture) {
        SDL_UpdateTexture(texture,nullptr,frame.argb_pixels.data(),
            frame.pitch_bytes ? static_cast<int>(frame.pitch_bytes) :
                static_cast<int>(frame.width*sizeof(std::uint32_t)));
        SDL_SetRenderDrawColor(renderer,0,0,0,255);
        SDL_RenderClear(renderer);
        int output_width=0,output_height=0;
        SDL_GetRenderOutputSize(renderer,&output_width,&output_height);
        const float aspect=static_cast<float>(frame.width)/static_cast<float>(frame.height);
        float width=static_cast<float>(output_width);
        float height=width/aspect;
        if (height>static_cast<float>(output_height)) {
          height=static_cast<float>(output_height);
          width=height*aspect;
        }
        const SDL_FRect destination{
          (static_cast<float>(output_width)-width)*0.5F,
          (static_cast<float>(output_height)-height)*0.5F,width,height};
        SDL_RenderTexture(renderer,texture,nullptr,&destination);
      }
    } else {
      SDL_SetRenderDrawColor(renderer,0,0,0,255);
      SDL_RenderClear(renderer);
    }
    SDL_RenderPresent(renderer);
    SDL_Delay(1);
  }

  if (gamepad) SDL_CloseGamepad(gamepad);
  if (audio) SDL_DestroyAudioStream(audio);
  if (texture) SDL_DestroyTexture(texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
