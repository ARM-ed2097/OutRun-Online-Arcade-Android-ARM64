#pragma once
#include <rex/input/sdl/sdl_input_driver.h>
#include <rex/logging.h>
#include "menu_pointer.h"
#include "audio_diagnostics.h"
#include "steam_key_guard.h"
#include "keyboard_prompt.h"
#include "input_bindings.h"
#include "wheel_input.h"
#if defined(__ANDROID__)
#include "android_touch.h"
#endif
#include <atomic>
#include <chrono>
namespace rex::input {
class OutrunControllerInput:public InputDriver {
 public:
  OutrunControllerInput():InputDriver(nullptr,0),pad_(nullptr,0){pad_.set_is_active_callback([this]{return overlayRead_||is_active();});}
  ~OutrunControllerInput()override{OutrunControllerInput* self=this;if(instance_.compare_exchange_strong(self,nullptr)){outrun::keyboard_prompt::SetPadSource(nullptr);outrun::bindings::SetPadReader(nullptr);}}
  X_STATUS Setup() override{const X_STATUS status=pad_.Setup();if(status==0){instance_=this;outrun::keyboard_prompt::SetPadSource(&Read);outrun::bindings::SetPadReader(&ReadFull);}return status;}
  // A connected steering wheel (wheel_input.h, Setup option) is player 1: the controllers move up one slot.
  X_RESULT GetState(uint32_t user,X_INPUT_STATE* state)override{const bool wheel=outrun::wheel::Present();auto result=wheel&&user==0?WheelState(state):pad_.GetState(Slot(wheel,user),state);if(user<4){const auto bit=1u<<user;if(result==X_ERROR_SUCCESS){if(!(connected_.fetch_or(bit)&bit))REXLOG_INFO("Controller {} connected",user+1);if(state)outrun::steam_keys::padPresses.Polled(user,uint16_t(state->gamepad.buttons),state->gamepad.left_trigger,state->gamepad.right_trigger,std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());if(state)Map(user,state);/* Button Mapping, races only */if(state && outrun::pointer::inputHeld)state->gamepad={};if(state)outrun::diagnostics::Input("controller",user,*state);}else if(connected_.fetch_and(~bit)&bit)REXLOG_INFO("Controller {} disconnected",user+1);outrun::pointer::controllerConnected=connected_.load()!=0;}return result;}
  X_RESULT GetCapabilities(uint32_t u,uint32_t f,X_INPUT_CAPABILITIES* c)override{const bool wheel=outrun::wheel::Present();if(wheel&&u==0){if(!c)return X_ERROR_BAD_ARGUMENTS;*c={};c->type=XINPUT_DEVTYPE_GAMEPAD;c->sub_type=1;c->gamepad.buttons=0xF3FF;c->gamepad.left_trigger=c->gamepad.right_trigger=255;c->gamepad.thumb_lx=c->gamepad.thumb_ly=c->gamepad.thumb_rx=c->gamepad.thumb_ry=int16_t(0xFFC0);c->vibration.left_motor_speed=c->vibration.right_motor_speed=255;return X_ERROR_SUCCESS;}return pad_.GetCapabilities(Slot(wheel,u),f,c);}
  // Player 1's rumble plays on the wheel (during races, wheel_input.cpp).
  X_RESULT SetState(uint32_t u,X_INPUT_VIBRATION* v)override{const bool wheel=outrun::wheel::Present();if(wheel&&u==0){if(!v)return X_ERROR_BAD_ARGUMENTS;outrun::wheel::Rumble(uint16_t(v->left_motor_speed),uint16_t(v->right_motor_speed));return X_ERROR_SUCCESS;}return pad_.SetState(Slot(wheel,u),v);}
  // (The game itself never asks for keystrokes; the controllers keep their player numbers. The wheel gives none.)
  X_RESULT GetKeystroke(uint32_t u,uint32_t f,X_INPUT_KEYSTROKE* k)override{if(!outrun::wheel::Present()){const X_RESULT r=pad_.GetKeystroke(Slot(false,u),f,k);if(k&&r==X_ERROR_SUCCESS)k->user_index=uint8_t(Slot(false,k->user_index));return r;}if(u==0)return X_ERROR_EMPTY;if(u!=0xFF&&u>=4)return X_ERROR_BAD_ARGUMENTS;const auto r=pad_.GetKeystroke(u==0xFF?0xFF:u-1,f,k);if(r!=X_ERROR_SUCCESS||!k)return r;if(k->user_index>=3)return X_ERROR_EMPTY;k->user_index=uint8_t(k->user_index+1);return r;}
  void OnWindowAvailable(ui::Window* w)override{pad_.OnWindowAvailable(w);}
  // The overlays' pad (keyboard_prompt::PadButtons): the SDL state as the game
  // sees it, without this driver's logging, held-input blanking or Steam key
  // tracking, so a press there is not also counted as one for the game.
  static bool Read(unsigned user,unsigned short* buttons,short* lx,short* ly){X_INPUT_STATE state{};if(OverlayState(user,&state)!=X_ERROR_SUCCESS)return false;*buttons=uint16_t(state.gamepad.buttons);*lx=int16_t(state.gamepad.thumb_lx);*ly=int16_t(state.gamepad.thumb_ly);return true;}
 // Button Mapping's capture: every input, as read (no bindings, no blanking).
  static bool ReadFull(unsigned user,X_INPUT_STATE* state){return state&&OverlayState(user,state)==X_ERROR_SUCCESS;}
 private:
  // While any ImGui popup is open the SDK holds the game's input: the SDL
  // driver reports every pad as untouched (and stops pumping its events).
  // Multiplayer Options is such a popup and reads its own pad presses, so the
  // overlays' reads (UI thread) are let through; the game's reads, on its own
  // threads, still see the pads untouched.
  static X_RESULT OverlayState(unsigned user,X_INPUT_STATE* state){auto* self=instance_.load();if(!self)return X_ERROR_DEVICE_NOT_CONNECTED;overlayRead_=true;const bool wheel=outrun::wheel::Present();const X_RESULT result=wheel&&user==0?self->WheelState(state):self->pad_.GetState(Slot(wheel,user),state);overlayRead_=false;return result;}
  // The SDL slot of game player `user` (one lower while a wheel is player 1).
  // Android has no wheel: the pad that plays is the first player's, and the touch controls have no Button Mapping
  // (android_touch.h).
#if defined(__ANDROID__)
  static uint32_t Slot(bool,uint32_t user){return user<4?outrun::touch::Route(user):user;}
  static void Map(uint32_t user,X_INPUT_STATE* state){if(user==0 && outrun::touch::Active())outrun::bindings::ApplyTouch(state);else outrun::bindings::ApplyController(state);}
#else
  static uint32_t Slot(bool wheel,uint32_t user){return wheel&&user>0&&user<4?user-1:user;}
  static void Map(uint32_t,X_INPUT_STATE* state){outrun::bindings::ApplyController(state);}
#endif
  // The wheel as player 1's pad; untouched while the game's input is held, as the SDL driver does.
  X_RESULT WheelState(X_INPUT_STATE* state){outrun::wheel::Pad p;if(!outrun::wheel::Read(&p))return X_ERROR_DEVICE_NOT_CONNECTED;if(!state)return X_ERROR_SUCCESS;*state={};state->packet_number=p.packet;if(overlayRead_||is_active()){state->gamepad.buttons=p.buttons;state->gamepad.left_trigger=p.lt;state->gamepad.right_trigger=p.rt;state->gamepad.thumb_lx=p.lx;}return X_ERROR_SUCCESS;}
  inline static thread_local bool overlayRead_=false;
  inline static std::atomic<OutrunControllerInput*> instance_{nullptr};sdl::SDLInputDriver pad_;std::atomic<uint32_t> connected_{0};
};
}
