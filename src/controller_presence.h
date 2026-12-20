#pragma once
#include <rex/input/sdl/sdl_input_driver.h>
#include <rex/logging.h>
#include "menu_pointer.h"
#include "audio_diagnostics.h"
#include "steam_key_guard.h"
#include "keyboard_prompt.h"
#include "input_bindings.h"
#include <atomic>
#include <chrono>
namespace rex::input {
class OutrunControllerInput:public InputDriver {
 public:
  OutrunControllerInput():InputDriver(nullptr,0),pad_(nullptr,0){pad_.set_is_active_callback([this]{return overlayRead_||is_active();});}
  ~OutrunControllerInput()override{OutrunControllerInput* self=this;if(instance_.compare_exchange_strong(self,nullptr)){outrun::keyboard_prompt::SetPadSource(nullptr);outrun::bindings::SetPadReader(nullptr);}}
  X_STATUS Setup() override{const X_STATUS status=pad_.Setup();if(status==0){instance_=this;outrun::keyboard_prompt::SetPadSource(&Read);outrun::bindings::SetPadReader(&ReadFull);}return status;}
  X_RESULT GetState(uint32_t user,X_INPUT_STATE* state)override{auto result=pad_.GetState(user,state);if(user<4){const auto bit=1u<<user;if(result==X_ERROR_SUCCESS){if(!(connected_.fetch_or(bit)&bit))REXLOG_INFO("Controller {} connected",user+1);if(state)outrun::steam_keys::padPresses.Polled(user,uint16_t(state->gamepad.buttons),state->gamepad.left_trigger,state->gamepad.right_trigger,std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());if(state)outrun::bindings::ApplyController(state);/* Button Mapping, races only */if(state && outrun::pointer::inputHeld)state->gamepad={};if(state)outrun::diagnostics::Input("controller",user,*state);}else if(connected_.fetch_and(~bit)&bit)REXLOG_INFO("Controller {} disconnected",user+1);outrun::pointer::controllerConnected=connected_.load()!=0;}return result;}
  X_RESULT GetCapabilities(uint32_t u,uint32_t f,X_INPUT_CAPABILITIES* c)override{return pad_.GetCapabilities(u,f,c);}
  X_RESULT SetState(uint32_t u,X_INPUT_VIBRATION* v)override{return pad_.SetState(u,v);}
  X_RESULT GetKeystroke(uint32_t u,uint32_t f,X_INPUT_KEYSTROKE* k)override{return pad_.GetKeystroke(u,f,k);}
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
  static X_RESULT OverlayState(unsigned user,X_INPUT_STATE* state){auto* self=instance_.load();if(!self)return X_ERROR_DEVICE_NOT_CONNECTED;overlayRead_=true;const X_RESULT result=self->pad_.GetState(user,state);overlayRead_=false;return result;}
  inline static thread_local bool overlayRead_=false;
  inline static std::atomic<OutrunControllerInput*> instance_{nullptr};sdl::SDLInputDriver pad_;std::atomic<uint32_t> connected_{0};
};
}
