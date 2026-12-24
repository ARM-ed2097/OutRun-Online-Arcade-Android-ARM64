// Steering wheel support (wheel_input.h, docs/WHEEL.md). The DirectInput side is a port of
// igorgump's outrun-t598-wheel add-on (t598.c, The Unlicense): the same device match,
// steering curve, pedals, buttons, lever pulses and stacked spring effects. Changes here:
// it is part of the game (no XInput proxy DLL), it starts only when the option is on,
// forces play only during races and fade in, and the centering follows the car's speed.
#include "wheel_input.h"
#include "wheel_core.h"
#include "input_bindings.h"
#include <rex/cvar.h>
#include <rex/logging.h>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <string>
#include <mutex>
#include <sstream>
#include <thread>

REXCVAR_DEFINE_BOOL(outrun_wheel, false, "OutRun",
                    "Steering wheel (Thrustmaster T598 + TH8A): Setup's tick box, saved in pc-settings.toml. "
                    "Off by default; tuning in resources/wheel.toml")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(outrun_test_wheel_focus, false, "OutRun/Diagnostics",
                    "Test: treat the game as in front for the wheel (background test runs)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(outrun_test_wheel_fake, 0, "OutRun/Diagnostics",
                     "Test: with outrun_wheel on, a pretend wheel is player 1 (no device needed); from this many "
                     "seconds after start it holds the gas pedal, and the forces it would play are logged every 2 s")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>

namespace outrun::wheel {
namespace {
constexpr DWORD kT598 = 0xB696044Fu, kTH8A = 0xB660044Fu;  // guidProduct.Data1: PID << 16 | VID

std::atomic<bool> g_enabled{false}, g_present{false}, g_stop{false};
std::thread g_worker;
std::mutex g_lock;
Pad g_pad;
std::atomic<uint32_t> g_rumble{0};
std::atomic<float> g_speed{-1};
std::atomic<int64_t> g_speedAt{0};
std::filesystem::path g_file;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
const char* Name(DWORD id) { return id == kT598 ? "T598" : "TH8A"; }

struct Find { IDirectInput8W* di; DWORD want; IDirectInputDevice8W* dev; };
BOOL CALLBACK OnDevice(const DIDEVICEINSTANCEW* i, void* ctx) {
  auto* f = static_cast<Find*>(ctx);
  if (i->guidProduct.Data1 != f->want) return DIENUM_CONTINUE;
  f->di->CreateDevice(i->guidInstance, &f->dev, nullptr);
  return f->dev ? DIENUM_STOP : DIENUM_CONTINUE;
}
IDirectInputDevice8W* Open(IDirectInput8W* di, HWND w, DWORD id, bool ffb) {
  Find f{di, id, nullptr};
  di->EnumDevices(DI8DEVCLASS_GAMECTRL, OnDevice, &f, DIEDFL_ATTACHEDONLY);
  if (!f.dev) return nullptr;
  f.dev->SetDataFormat(&c_dfDIJoystick2);
  HRESULT hr = f.dev->SetCooperativeLevel(w, DISCL_BACKGROUND | (ffb ? DISCL_EXCLUSIVE : DISCL_NONEXCLUSIVE));
  if (FAILED(hr)) REXLOG_WARN("Wheel: {} cooperative level failed ({:08X})", Name(id), uint32_t(hr));
  DIPROPRANGE r{};
  r.diph.dwSize = sizeof r; r.diph.dwHeaderSize = sizeof r.diph; r.diph.dwHow = DIPH_DEVICE;
  r.lMin = 0; r.lMax = 65535;
  f.dev->SetProperty(DIPROP_RANGE, &r.diph);
  if (ffb) {
    DIPROPDWORD p{};
    p.diph.dwSize = sizeof p; p.diph.dwHeaderSize = sizeof p.diph; p.diph.dwHow = DIPH_DEVICE;
    p.dwData = DIPROPAUTOCENTER_OFF;
    f.dev->SetProperty(DIPROP_AUTOCENTER, &p.diph);
  }
  hr = f.dev->Acquire();
  REXLOG_INFO("Wheel: {} found{}", id == kT598 ? "T598 wheel" : "TH8A shifter",
              SUCCEEDED(hr) ? "" : (" (acquire " + std::to_string(uint32_t(hr)) + ")").c_str());
  return f.dev;
}
HRESULT Poll(IDirectInputDevice8W* d, DIJOYSTATE2* s) {
  HRESULT hr = d->Poll();
  if (hr == DIERR_INPUTLOST || hr == DIERR_NOTACQUIRED) {
    hr = d->Acquire();
    if (FAILED(hr)) return hr;
    d->Poll();
  }
  return d->GetDeviceState(sizeof *s, s);
}

// Force feedback: spring (stacked: one effect's slope is limited), damper, sine (rumble).
constexpr int kSprings = 4, kEffects = 3 + kSprings - 1;
struct Forces {
  IDirectInputEffect* fx[kEffects] = {};
  int sent[4] = {-1, -1, -1, -1};
  void Drop() {
    for (auto*& e : fx) if (e) { e->Stop(); e->Release(); e = nullptr; }
    for (int& s : sent) s = -1;
  }
  HRESULT Play(IDirectInputDevice8W* d, int i, const GUID& g, void* data, DWORD size) {
    DWORD axis = DIJOFS_X; LONG dir = 0;
    DIEFFECT e{};
    e.dwSize = sizeof e; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
    e.dwDuration = INFINITE; e.dwGain = DI_FFNOMINALMAX; e.dwTriggerButton = DIEB_NOTRIGGER;
    e.cAxes = 1; e.rgdwAxes = &axis; e.rglDirection = &dir;
    e.cbTypeSpecificParams = size; e.lpvTypeSpecificParams = data;
    if (!fx[i]) {
      HRESULT hr = d->CreateEffect(g, &e, &fx[i], nullptr);
      if (SUCCEEDED(hr)) hr = fx[i]->Start(1, 0);
      if (FAILED(hr)) REXLOG_WARN("Wheel: force {} could not start ({:08X})", i, uint32_t(hr));
      return hr;
    }
    return fx[i]->SetParameters(&e, DIEP_TYPESPECIFICPARAMS);
  }
  // spring, damper 0-100; rumble motors as the game set them (0 when forces are off).
  bool Apply(IDirectInputDevice8W* d, const Config& c, double springPct, double damperPct, uint32_t rumble) {
    const int spring = int(std::lround(springPct)) * 100, damper = int(std::lround(damperPct)) * 100;
    const int low = rumble & 0xFFFF, high = rumble >> 16;
    const int mag = int(double(std::max(low, high)) / 65535 * c.rumble * 100), period = low >= high ? 60000 : 25000;
    HRESULT hr = S_OK;
    if (spring != sent[0]) {
      const int total = Clamp(int(double(spring) * c.rotation / c.steering), 0, 10000 * kSprings);
      const int n = total <= 10000 ? 1 : (total + 9999) / 10000;
      for (int i = 0; i < kSprings && SUCCEEDED(hr); i++) {
        const int k = i < n ? total / n : 0, slot = i ? 2 + i : 0;
        const DWORD sat = i < n ? DWORD(spring / n) : 0;
        DICONDITION s{0, k, k, sat, sat, 0};
        if (i < n || fx[slot]) hr = Play(d, slot, GUID_Spring, &s, sizeof s);
      }
      sent[0] = spring;
    }
    if (SUCCEEDED(hr) && damper != sent[1]) {
      DICONDITION s{0, damper, damper, DWORD(damper), DWORD(damper), 0};
      hr = Play(d, 1, GUID_Damper, &s, sizeof s);
      sent[1] = damper;
    }
    if (SUCCEEDED(hr) && (mag != sent[2] || (mag && period != sent[3]))) {
      DIPERIODIC s{DWORD(mag), 0, 0, DWORD(period)};
      hr = Play(d, 2, GUID_Sine, &s, sizeof s);
      sent[2] = mag; sent[3] = period;
    }
    return SUCCEEDED(hr);
  }
};

Config LoadConfig(std::filesystem::file_time_type* stamp) {
  std::error_code ec;
  *stamp = std::filesystem::last_write_time(g_file, ec);
  std::ifstream in(g_file, std::ios::binary);
  if (!in) {
    REXLOG_WARN("Wheel: no wheel.toml, default settings");
    return {};
  }
  std::stringstream text;
  text << in.rdbuf();
  std::string problems;
  const Config c = ParseConfig(text.str(), &problems);
  if (!problems.empty()) REXLOG_WARN("Wheel: wheel.toml: {} (defaults kept for those)", problems);
  REXLOG_INFO("Wheel: settings rotation {} steering {} centre {} spring {} (min {}, full at {} km/h, speed centering {}) "
              "damper {} rumble {} ramp {} ms, lever up {} down {}, buttons up {:04X} down {:04X}{}",
              c.rotation, c.steering, c.center, c.spring, c.springMin, c.speedFullKmh, c.speedCentering ? "on" : "off",
              c.damper, c.rumble, c.rampMs, c.shiftUp, c.shiftDown, c.upButton, c.downButton, c.invert ? ", inverted" : "");
  return c;
}

void Worker() {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  HWND w = CreateWindowExW(0, L"STATIC", L"OutRun wheel", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  IDirectInput8W* di = nullptr;
  HRESULT hr = DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W,
                                  reinterpret_cast<void**>(&di), nullptr);
  if (FAILED(hr)) {
    REXLOG_ERROR("Wheel: DirectInput could not start ({:08X}); the wheel is not read", uint32_t(hr));
    if (w) DestroyWindow(w);
    CoUninitialize();
    return;
  }
  const bool testFocus = REXCVAR_GET(outrun_test_wheel_focus);
  const int fakeGas = REXCVAR_GET(outrun_test_wheel_fake);  // test: a pretend wheel, gas from this second
  const int64_t started = NowMs();
  int64_t fakeLog = 0;
  if (fakeGas > 0) {
    REXLOG_INFO("Wheel: test wheel (outrun_test_wheel_fake = {}): player 1, gas pedal from {} s", fakeGas, fakeGas);
    g_present = true;
  }
  IDirectInputDevice8W *wheel = nullptr, *shifter = nullptr;
  Forces forces;
  std::filesystem::file_time_type stamp{};
  Config c = LoadConfig(&stamp);
  int64_t scan = 0, cfgTick = 0, retry = 0, upUntil = 0, downUntil = 0, forceStart = 0;
  int held = -1;
  bool reportedNone = false, forcing = false;
  while (!g_stop.load()) {
    const int64_t now = NowMs();
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    if (now - cfgTick > 1000) {  // wheel.toml is re-read about a second after it is saved
      cfgTick = now;
      std::error_code ec;
      const auto t = std::filesystem::last_write_time(g_file, ec);
      if (!ec && t != stamp) { c = LoadConfig(&stamp); for (int& s : forces.sent) s = -1; }
    }
    if ((!wheel || !shifter) && (!scan || now - scan > 3000)) {  // plugged in later: found within 3 s
      scan = now;
      if (!wheel) {
        wheel = Open(di, w, kT598, true);
        g_present = wheel != nullptr || fakeGas > 0;
        if (wheel) forceStart = 0;
      }
      if (!shifter) { shifter = Open(di, w, kTH8A, false); held = -1; }
      if (!wheel && !reportedNone) {
        REXLOG_INFO("Wheel: on; no T598 connected yet (looked for USB 044F:B696, checking every 3 s; controllers keep their slots)");
        reportedNone = true;
      }
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    const bool focus = testFocus || pid == GetCurrentProcessId();
    Pad pad;
    DIJOYSTATE2 s;
    if (wheel) {
      hr = Poll(wheel, &s);
      if (FAILED(hr)) {
        if (hr != DIERR_OTHERAPPHASPRIO) {
          REXLOG_INFO("Wheel: T598 wheel disconnected ({:08X}); controllers move back to their own slots", uint32_t(hr));
          forces.Drop();
          wheel->Release();
          wheel = nullptr;
          g_present = false;
          forcing = false;
        }
      } else {
        // Buttons 1-8: left paddle, right paddle, then the face buttons; the D-pad (POV) as the pad's.
        const uint16_t map[8] = {c.downButton, c.upButton, kPadY, kPadX, kPadB, kPadA, kPadBack, kPadStart};
        static const uint16_t hat[8] = {1, 1 | 8, 8, 2 | 8, 2, 2 | 4, 4, 1 | 4};
        pad.lx = Steer(s.lX, c);
        pad.rt = Pedal(s.lRz);
        pad.lt = Pedal(s.lY);
        for (int i = 0; i < 8; i++) if (s.rgbButtons[i] & 0x80) pad.buttons |= map[i];
        if (LOWORD(s.rgdwPOV[0]) != 0xFFFF) pad.buttons |= hat[(s.rgdwPOV[0] / 4500) & 7];
      }
    }
    if (shifter) {
      hr = Poll(shifter, &s);
      if (FAILED(hr)) {
        REXLOG_INFO("Wheel: TH8A shifter disconnected ({:08X})", uint32_t(hr));
        shifter->Release();
        shifter = nullptr;
      } else {  // a short press per shift: the lever may stay in gear
        const int up = (s.rgbButtons[c.shiftUp - 1] & 0x80) != 0, down = (s.rgbButtons[c.shiftDown - 1] & 0x80) != 0;
        if (held >= 0) {
          if (up && !(held & 1)) upUntil = now + c.shiftMs;
          if (down && !(held & 2)) downUntil = now + c.shiftMs;
        }
        held = up | down << 1;
      }
    }
    if (upUntil > now) pad.buttons |= c.upButton; else upUntil = 0;
    if (downUntil > now) pad.buttons |= c.downButton; else downUntil = 0;
    if (fakeGas > 0 && !wheel && now - started > fakeGas * 1000ll) pad.rt = 255;
    if (!focus) pad = Pad{};
    {
      std::lock_guard lock(g_lock);
      if (pad.buttons != g_pad.buttons || pad.lt != g_pad.lt || pad.rt != g_pad.rt || pad.lx != g_pad.lx) {
        pad.packet = g_pad.packet + 1;
        g_pad = pad;
      }
    }
    // Forces: only in a race with the game in front, fading in over force_ramp_ms each time.
    if (wheel || fakeGas > 0) {
      const bool race = focus && outrun::bindings::RaceNow();
      if (race && !forcing) forceStart = now;
      forcing = race;
      if (!wheel) {  // the test wheel: what would be played
        const double ramp = c.rampMs ? double(now - forceStart) / c.rampMs : 1.0;
        const double kmh = now - g_speedAt.load() < 500 ? g_speed.load() : -1.0;
        if (now - fakeLog >= 2000 || (race && now - forceStart < 1200 && now - fakeLog >= 250)) {
          fakeLog = now;
          REXLOG_INFO("Wheel test: race {} speed {:.0f} km/h spring {:.1f} damper {:.1f} rumble {:08X}", race ? "yes" : "no",
                      kmh, race ? SpringNow(c, kmh, ramp) : 0.0, race ? c.damper * std::clamp(ramp, 0.0, 1.0) : 0.0,
                      race ? g_rumble.load() : 0u);
        }
      } else if (!retry || now - retry > 1000) {
        double spring = 0, damper = 0;
        uint32_t rumble = 0;
        if (race) {
          const double ramp = c.rampMs ? double(now - forceStart) / c.rampMs : 1.0;
          const double kmh = now - g_speedAt.load() < 500 ? g_speed.load() : -1.0;
          spring = SpringNow(c, kmh, ramp);
          damper = c.damper * std::clamp(ramp, 0.0, 1.0);
          rumble = g_rumble.load();
        }
        if (forces.Apply(wheel, c, spring, damper, rumble)) retry = 0;
        else { forces.Drop(); retry = now ? now : 1; }
      }
    }
    Sleep(4);
  }
  forces.Drop();
  if (wheel) { wheel->Unacquire(); wheel->Release(); }
  if (shifter) { shifter->Unacquire(); shifter->Release(); }
  g_present = false;
  di->Release();
  if (w) DestroyWindow(w);
  CoUninitialize();
}
}  // namespace

// igorgump's XInput proxy in outrun.exe's folder (wheel_core.h InExeFolder): loaded there already, or there on disk
// (the game and SDL load XInput from that folder first). Returns the file found, or empty.
std::wstring ProxyBesideExe() {
  wchar_t exe[MAX_PATH * 2] = {};
  const DWORD n = GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe)));
  if (!n || n >= std::size(exe)) return {};
  const std::wstring dir = std::filesystem::path(exe).parent_path().wstring();
  for (const wchar_t* name : {L"XInput1_4.dll", L"XINPUT9_1_0.dll"}) {
    if (HMODULE m = GetModuleHandleW(name)) {
      wchar_t path[MAX_PATH * 2] = {};
      const DWORD k = GetModuleFileNameW(m, path, DWORD(std::size(path)));
      if (k && k < std::size(path) && InExeFolder(path, dir)) return path;
    }
    std::error_code ec;
    const auto file = std::filesystem::path(dir) / name;
    if (std::filesystem::is_regular_file(file, ec) && IsProxyName(file.filename().wstring())) return file.wstring();
  }
  return {};
}

void Start(const std::filesystem::path& resources) {
  if (!REXCVAR_GET(outrun_wheel)) return;
  if (const std::wstring proxy = ProxyBesideExe(); !proxy.empty()) {
    REXLOG_WARN("Wheel: igorgump's XInput proxy is in resources ({}); built-in wheel not started. Remove "
                "XInput1_4.dll, XINPUT9_1_0.dll and t598.ini from resources to use the built-in wheel",
                std::filesystem::path(proxy).filename().string());
    return;
  }
  if (g_enabled.exchange(true)) return;
  g_file = resources / "wheel.toml";
  std::error_code ec;
  if (!std::filesystem::exists(g_file, ec)) {
    std::ofstream out(g_file, std::ios::binary);
    out << kDefaultFile;
    REXLOG_INFO("Wheel: wrote default settings to wheel.toml");
  }
  // The game's SDL controller reader must not also see the wheel or shifter as a pad.
  if (!GetEnvironmentVariableW(L"SDL_GAMECONTROLLER_IGNORE_DEVICES", nullptr, 0))
    SetEnvironmentVariableW(L"SDL_GAMECONTROLLER_IGNORE_DEVICES", L"0x044F/0xB696,0x044F/0xB660");
  REXLOG_INFO("Wheel: on (Setup > Steering wheel); T598 + TH8A support");
  g_stop = false;
  g_worker = std::thread(Worker);
}
void Stop() {
  if (!g_worker.joinable()) return;
  g_stop = true;
  g_worker.join();
}
bool Enabled() { return g_enabled.load(); }
bool Present() { return g_present.load(); }
bool Read(Pad* pad) {
  if (!g_present.load()) return false;
  std::lock_guard lock(g_lock);
  *pad = g_pad;
  return true;
}
void Rumble(uint16_t left, uint16_t right) { g_rumble = uint32_t(left) | uint32_t(right) << 16; }
void NoteSpeed(float kmh) {
  if (!g_enabled.load(std::memory_order_relaxed)) return;
  g_speed.store(kmh, std::memory_order_relaxed);
  g_speedAt.store(NowMs(), std::memory_order_relaxed);
}
}  // namespace outrun::wheel

#else  // Linux, macOS: no wheel support yet

namespace outrun::wheel {
void Start(const std::filesystem::path&) {
  if (REXCVAR_GET(outrun_wheel)) REXLOG_INFO("Wheel: the steering wheel option is Windows only; ignored");
}
void Stop() {}
bool Enabled() { return false; }
bool Present() { return false; }
bool Read(Pad*) { return false; }
void Rumble(uint16_t, uint16_t) {}
void NoteSpeed(float) {}
}  // namespace outrun::wheel
#endif
