// OutRun - touch controls for Android: the screen as a gamepad.
//
// The app draws the controls over the picture (android/java/outrun/recomp/TouchControls.java) and says here what the
// fingers hold. SDL gets a virtual gamepad out of it, so the game, its menus and Button Mapping see an ordinary pad.
// It exists only while no real gamepad is connected: the game's first player is whoever came first.
#if defined(__ANDROID__)

#include <jni.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>

#include <SDL3/SDL.h>

#include <rex/cvar.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/presenter.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>

#include "android_touch.h"
#include "input_bindings.h"
#include "menu_pointer.h"
#include "ultrawide.h"

namespace {

std::atomic<uint32_t> g_buttons{0};  // bit n: SDL_GamepadButton n
std::atomic<int> g_steer{0};         // -1 left, 0, 1 right
std::atomic<bool> g_gas{false}, g_brake{false};
std::atomic<SDL_JoystickID> g_pad{0};
// A touch shorter than the game's own look at the pad still counts: each button stays down this long at least.
constexpr int64_t kTapMs = 60;
std::atomic<int64_t> g_pressed_at[SDL_GAMEPAD_BUTTON_COUNT]{};
int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::atomic<int> g_lead{0};  // the place of the pad that plays

// The place SDL gave the pad that plays: the touch controls when they are shown, else the first real one.
int Lead() {
  if (const SDL_JoystickID touch = g_pad.load()) return std::clamp(SDL_GetJoystickPlayerIndexForID(touch), 0, 3);
  int count = 0, first = 4;
  SDL_JoystickID* pads = SDL_GetGamepads(&count);
  for (int i = 0; pads && i < count; ++i)
    if (const int place = SDL_GetJoystickPlayerIndexForID(pads[i]); place >= 0) first = std::min(first, place);
  SDL_free(pads);
  return first < 4 ? first : 0;
}

// Pictures are as small as the Render Scale while driving; the boxes drawn over them have small lettering, so the
// window gets full-size pictures while one is open (REX_ANDROID_PICTURE_HEIGHT, read by surface_android.h).
std::mutex g_window_mutex;
rex::ui::Window* g_window = nullptr;
bool g_sharp = false;

void Sharpen(bool sharp) {
  std::lock_guard<std::mutex> lock(g_window_mutex);
  if (!g_window || sharp == g_sharp) return;
  g_sharp = sharp;
  g_window->app_context().CallInUIThreadDeferred([sharp] {
    std::lock_guard<std::mutex> lock(g_window_mutex);
    if (!g_window) return;
    static const std::string usual = [] {
      const char* text = std::getenv("REX_ANDROID_PICTURE_HEIGHT");
      return std::string(text ? text : "000");
    }();
    // (three digits each: the value is replaced in place, so another thread's getenv stays safe)
    setenv("REX_ANDROID_PICTURE_HEIGHT", sharp ? "000" : usual.c_str(), 1);
    auto* kernel = rex::system::kernel_state();
    auto* graphics = kernel && kernel->emulator() ? kernel->emulator()->graphics_system() : nullptr;
    if (auto* presenter = graphics ? graphics->presenter() : nullptr) presenter->OnSurfaceResizeFromUIThread();
  });
}

// Two buttons steer like a stick pushed over in a moment, not like a switch: small corrections stay small.
constexpr float kPushSeconds = 0.14f, kReleaseSeconds = 0.07f;

// Called by SDL, with its joysticks locked, each time it reads the gamepads (every 4 ms in this SDK).
void SDLCALL Update(void*) {
  SDL_Joystick* pad = SDL_GetJoystickFromID(g_pad.load());
  if (!pad) return;
  static float wheel = 0;
  static auto last = std::chrono::steady_clock::now();
  const auto now = std::chrono::steady_clock::now();
  const float passed = std::min(std::chrono::duration<float>(now - last).count(), 0.05f);
  last = now;
  const float target = float(g_steer.load());
  const bool pushing = target != 0 && wheel * target >= 0;
  const float step = passed / (pushing ? kPushSeconds : kReleaseSeconds);
  wheel += std::clamp(target - wheel, -step, step);
  SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, Sint16(wheel * 32767.0f));
  // (a trigger at rest is the axis's lowest value)
  SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, g_gas.load() ? 32767 : -32768);
  SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, g_brake.load() ? 32767 : -32768);
  const uint32_t buttons = g_buttons.load();
  const int64_t ms = NowMs();
  for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) SDL_SetJoystickVirtualButton(pad, b, ((buttons >> b) & 1) || ms - g_pressed_at[b].load() < kTapMs);
}

}  // namespace

namespace outrun::touch {
bool Active() { return g_pad.load() != 0; }
uint32_t Route(uint32_t user) {
  const uint32_t lead = uint32_t(g_lead.load());
  return user == 0 ? lead : user == lead ? 0 : user;
}
void Initialize(rex::ui::Window* window) {
  std::lock_guard<std::mutex> lock(g_window_mutex);
  g_window = window;
}
void Shutdown() { Initialize(nullptr); }
}  // namespace outrun::touch

// What the fingers hold.
extern "C" JNIEXPORT void JNICALL Java_outrun_recomp_TouchPad_hold(JNIEnv*, jclass, jint buttons, jint steer,
                                                                   jboolean gas, jboolean brake) {
  const uint32_t fresh = uint32_t(buttons) & ~g_buttons.exchange(uint32_t(buttons));
  for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
    if ((fresh >> b) & 1) g_pressed_at[b] = NowMs();
  g_steer = std::clamp(int(steer), -1, 1);
  g_gas = gas;
  g_brake = brake;
}

// The game picture's shape, for the app to place it on a phone held upright.
extern "C" JNIEXPORT jfloat JNICALL Java_outrun_recomp_TouchPad_shape(JNIEnv*, jclass) {
  if (!SDL_WasInit(SDL_INIT_GAMEPAD)) return 0;
  if (outrun::pointer::fourByThree) return 4.0f / 3.0f;
  const uint32_t width = outrun::pointer::frameWidth;  // of 720 lines
  return width ? float(width) / 720.0f : 16.0f / 9.0f;
}

// Aspect Ratio as chosen in the game's menus (outrun_aspect).
extern "C" JNIEXPORT jint JNICALL Java_outrun_recomp_TouchPad_chosen(JNIEnv*, jclass) {
  return std::atoi(rex::cvar::GetFlagByName("outrun_aspect").c_str());
}

// Shows 4:3 out of the 16:9 picture (the app hides the sides).
extern "C" JNIEXPORT void JNICALL Java_outrun_recomp_TouchPad_crop(JNIEnv*, jclass, jboolean on) {
  outrun::ultrawide::Crop(on);
}

// Called about ten times a second with whether the controls are wanted (no real gamepad): connects or removes the
// virtual gamepad. Returns whether a race is being driven, for the controls to show.
extern "C" JNIEXPORT jboolean JNICALL Java_outrun_recomp_TouchPad_tick(JNIEnv*, jclass, jboolean wanted) {
  if (!wanted && g_pad) {
    SDL_DetachVirtualJoystick(g_pad.exchange(0));
  } else if (wanted && !g_pad && SDL_WasInit(SDL_INIT_GAMEPAD)) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "Touch controls";
    desc.Update = Update;
    g_pad = SDL_AttachVirtualJoystick(&desc);
    if (!g_pad) SDL_Log("Touch controls: no virtual gamepad: %s", SDL_GetError());
  }
  if (SDL_WasInit(SDL_INIT_GAMEPAD)) {
    const int lead = Lead();
    if (g_lead.exchange(lead) != lead) SDL_Log("Controllers: place %d plays", lead + 1);
  }
  Sharpen(outrun::pointer::inputHeld);
  return outrun::bindings::RaceActive();
}

#endif
