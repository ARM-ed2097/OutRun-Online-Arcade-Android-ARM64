#pragma once
// Steering wheel support (Thrustmaster T598 + TH8A, docs/WHEEL.md): the parts with
// no Windows calls, so tests can check them. Ported from igorgump's outrun-t598-wheel
// add-on (t598.c, The Unlicense), with speed-based centering and a force ramp added.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cwctype>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

namespace outrun::wheel {

// The game buttons a gear change (paddles, TH8A lever) can press.
inline constexpr uint16_t kPadA = 0x1000, kPadB = 0x2000, kPadX = 0x4000, kPadY = 0x8000;
inline constexpr uint16_t kPadLB = 0x0100, kPadRB = 0x0200, kPadBack = 0x0020, kPadStart = 0x0010;

struct Config {
  int rotation = 900;          // degrees set on the wheel itself
  int steering = 270;          // degrees, lock to lock, for full steering in the game
  int center = 24;             // % of the stick the game ignores around the centre
  int spring = 45;             // centering force 0-100 (at full speed with speed_centering)
  int springMin = 15;          // centering force when standing still (speed_centering)
  int damper = 15;             // 0-100
  int rumble = 35;             // 0-100, the game's rumble played on the wheel
  int shiftUp = 4, shiftDown = 3;  // TH8A lever positions (1-8)
  int shiftMs = 120;           // length of the button press a lever shift makes
  uint16_t upButton = kPadA, downButton = kPadB;
  bool invert = false;
  bool speedCentering = true;  // centering force follows the car's speed
  int speedFullKmh = 200;      // speed where the force reaches `spring`
  int rampMs = 1000;           // forces fade in over this long (wheel found, race start)
};

inline int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// "A", "b", "LB"... -> game button; 0 if unknown.
inline uint16_t ParseButton(std::string v) {
  for (auto& c : v) c = char(std::toupper(static_cast<unsigned char>(c)));
  if (v == "A") return kPadA;
  if (v == "B") return kPadB;
  if (v == "X") return kPadX;
  if (v == "Y") return kPadY;
  if (v == "LB") return kPadLB;
  if (v == "RB") return kPadRB;
  return 0;
}

// wheel.toml: a [wheel] section of key = value lines (# comments). Unknown keys and bad
// values are named in `problems` and keep their defaults; numbers are clamped to range.
inline Config ParseConfig(const std::string& text, std::string* problems = nullptr) {
  Config c;
  std::istringstream in(text);
  std::string line;
  auto note = [&](const std::string& what) { if (problems) *problems += (problems->empty() ? "" : "; ") + what; };
  auto trim = [](std::string s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
  };
  while (std::getline(in, line)) {
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
      if (line[i] == '"') quoted = !quoted;
      else if (line[i] == '#' && !quoted) { line.resize(i); break; }
    }
    line = trim(line);
    if (line.empty() || line.front() == '[') continue;
    const auto eq = line.find('=');
    if (eq == std::string::npos) { note("line without '=': " + line); continue; }
    const std::string key = trim(line.substr(0, eq));
    std::string value = trim(line.substr(eq + 1));
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
    char* end = nullptr;
    const long n = std::strtol(value.c_str(), &end, 10);
    const bool number = !value.empty() && end && *end == 0;
    auto num = [&](int& field, int lo, int hi) {
      if (value == "true") field = 1;
      else if (value == "false") field = 0;
      else if (!number) { note(key + " is not a number"); return; }
      else field = Clamp(int(std::clamp<long>(n, -100000, 100000)), lo, hi);
    };
    auto flag = [&](bool& field) { int v = field; num(v, 0, 1); field = v != 0; };
    auto button = [&](uint16_t& field) {
      const uint16_t b = ParseButton(value);
      if (b) field = b; else note(key + " must be A, B, X, Y, LB or RB");
    };
    if (key == "wheel_rotation") num(c.rotation, 90, 2160);
    else if (key == "steering_degrees") num(c.steering, 40, 2160);
    else if (key == "center_compensation") num(c.center, 0, 60);
    else if (key == "spring") num(c.spring, 0, 100);
    else if (key == "spring_min") num(c.springMin, 0, 100);
    else if (key == "damper") num(c.damper, 0, 100);
    else if (key == "rumble") num(c.rumble, 0, 100);
    else if (key == "shift_up_gear") num(c.shiftUp, 1, 8);
    else if (key == "shift_down_gear") num(c.shiftDown, 1, 8);
    else if (key == "shift_ms") num(c.shiftMs, 30, 1000);
    else if (key == "gear_up_button") button(c.upButton);
    else if (key == "gear_down_button") button(c.downButton);
    else if (key == "invert_steering") flag(c.invert);
    else if (key == "speed_centering") flag(c.speedCentering);
    else if (key == "speed_full_kmh") num(c.speedFullKmh, 20, 400);
    else if (key == "force_ramp_ms") num(c.rampMs, 0, 5000);
    else note("unknown setting " + key);
  }
  if (c.steering > c.rotation) c.steering = c.rotation;
  if (c.springMin > c.spring) c.springMin = c.spring;
  return c;
}

// Wheel position 0..65535 -> stick, skipping the part of the stick the game ignores.
inline int16_t Steer(long x, const Config& c) {
  double v = (x - 32767.5) / 32767.5 * c.rotation / c.steering;
  if (c.invert) v = -v;
  double a = v < 0 ? -v : v;
  const double d = c.center / 100.0;
  if (a < 0.004) return 0;
  if (a > 1) a = 1;
  a = (d + (1 - d) * a) * 32767;
  return int16_t(v < 0 ? -a : a);
}

// Pedals rest at 65535; a small dead band at both ends.
inline uint8_t Pedal(long v) {
  double p = (65535 - v) / 65535.0;
  p = (p - 0.02) / 0.96;
  return uint8_t(p <= 0 ? 0 : p >= 1 ? 255 : p * 255 + 0.5);
}

// Centering force 0-100 now: from spring_min at standstill up to spring at speed_full_kmh
// (speed_centering; speed < 0 = unknown: the full force), times the fade-in (0-1).
inline double SpringNow(const Config& c, double kmh, double ramp) {
  double s = c.spring;
  if (c.speedCentering && kmh >= 0) {
    const double t = std::clamp(kmh / std::max(1, c.speedFullKmh), 0.0, 1.0);
    s = c.springMin + (c.spring - c.springMin) * t;
  }
  return s * std::clamp(ramp, 0.0, 1.0);
}

// The settings file written when the option is first turned on.
inline const char* kDefaultFile =
    "# Steering wheel settings (Thrustmaster T598 + TH8A), see docs\\WHEEL.md.\n"
    "# Turn the wheel on in Setup (Steering wheel). Save this file while the game runs: changes apply within a second.\n"
    "[wheel]\n"
    "# The rotation set on the wheel itself, in degrees\n"
    "wheel_rotation = 900\n"
    "# Degrees, lock to lock, for full steering in the game. Lower = quicker steering\n"
    "steering_degrees = 270\n"
    "# Part of the stick the game ignores around the centre, in %. Wheel jumps near the centre: lower it. Dead spot: raise it\n"
    "center_compensation = 24\n"
    "# Force feedback, 0 to 100. Forces play only in races, and fade in over force_ramp_ms\n"
    "spring = 45\n"
    "damper = 15\n"
    "rumble = 35\n"
    "force_ramp_ms = 1000\n"
    "# Centering that follows the car's speed: spring_min standing still, spring from speed_full_kmh up (0 = always spring)\n"
    "speed_centering = 1\n"
    "spring_min = 15\n"
    "speed_full_kmh = 200\n"
    "# TH8A lever positions for gear up and down, and how long a shift presses the button\n"
    "shift_up_gear = 4\n"
    "shift_down_gear = 3\n"
    "shift_ms = 120\n"
    "# Game buttons for gear up and down (paddles and TH8A): A, B, X, Y, LB or RB. Gears reversed? Swap these two\n"
    "gear_up_button = \"A\"\n"
    "gear_down_button = \"B\"\n"
    "invert_steering = 0\n";

// igorgump's original add-on is an XInput proxy: XInput1_4.dll and XINPUT9_1_0.dll beside outrun.exe. With it
// there the game would read the wheel twice (his virtual pad and the built-in wheel) and both would fight over the
// forces, so the built-in wheel stays off. True when `module` (a DLL's full path) is directly in `exeDir` (outrun.exe's
// folder); case and slash direction are ignored, a trailing slash on exeDir too. System32's copies never match.
inline bool InExeFolder(std::wstring module, std::wstring exeDir) {
  auto norm = [](std::wstring& s) {
    for (auto& c : s) c = c == L'/' ? L'\\' : wchar_t(std::towlower(c));
    while (!s.empty() && s.back() == L'\\') s.pop_back();
  };
  norm(module);
  norm(exeDir);
  if (exeDir.empty()) return false;
  const auto slash = module.rfind(L'\\');
  return slash != std::wstring::npos && module.compare(0, slash, exeDir) == 0 && slash == exeDir.size() &&
         slash + 1 < module.size();
}
// The proxy's two names (XInput1_4.dll, XINPUT9_1_0.dll), lower case.
inline bool IsProxyName(std::wstring name) {
  for (auto& c : name) c = wchar_t(std::towlower(c));
  return name == L"xinput1_4.dll" || name == L"xinput9_1_0.dll";
}

}  // namespace outrun::wheel
