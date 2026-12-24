// Steering wheel: settings file, steering curve, pedals and speed-based centering (wheel_core.h).
#include "wheel_core.h"
#include <cstdio>
#include <cstdlib>

using namespace outrun::wheel;
static int failures = 0;
static void Check(bool ok, const char* what) {
  if (!ok) { std::printf("FAIL: %s\n", what); ++failures; }
}

int main() {
  // Defaults: igorgump's t598.ini, plus the speed settings.
  const Config d = ParseConfig(kDefaultFile);
  std::string problems;
  ParseConfig(kDefaultFile, &problems);
  Check(problems.empty(), "default file has problems");
  Check(d.rotation == 900 && d.steering == 270 && d.center == 24 && d.spring == 45 && d.damper == 15 && d.rumble == 35,
        "default forces/steering");
  Check(d.shiftUp == 4 && d.shiftDown == 3 && d.shiftMs == 120 && d.upButton == kPadA && d.downButton == kPadB && !d.invert,
        "default shifter");
  Check(d.speedCentering && d.springMin == 15 && d.speedFullKmh == 200 && d.rampMs == 1000, "default speed centering");

  // Values: clamped, buttons by name, unknown keys and bad values reported, defaults kept.
  problems.clear();
  const Config c = ParseConfig(
      "[wheel]\nwheel_rotation = 5000 # too much\nsteering_degrees=180\nspring = 70\nspring_min = 90\n"
      "gear_up_button = \"rb\"\ngear_down_button = Q\ninvert_steering = true\nspeed_centering = 0\nfoo = 1\ndamper = x\n",
      &problems);
  Check(c.rotation == 2160 && c.steering == 180, "clamp rotation");
  Check(c.spring == 70 && c.springMin == 70, "spring_min no higher than spring");
  Check(c.upButton == kPadRB && c.downButton == kPadB, "buttons");
  Check(c.invert && !c.speedCentering, "flags");
  Check(c.damper == 15, "bad value keeps default");
  Check(problems.find("foo") != std::string::npos && problems.find("damper") != std::string::npos &&
            problems.find("gear_down_button") != std::string::npos,
        "problems named");
  Check(ParseConfig("steering_degrees = 1000\nwheel_rotation = 540\n").steering == 540, "steering no more than rotation");

  // Steering: centre is 0, the ends are full lock, the game's deadzone is skipped.
  Check(Steer(32767, d) == 0 && Steer(32768, d) == 0, "centre");
  Check(Steer(0, d) == -32767 && Steer(65535, d) == 32767, "full lock at wheel ends");
  const int16_t justOff = Steer(32767 + 100, d);
  Check(justOff > int16_t(0.24 * 32767) && justOff < int16_t(0.26 * 32767), "centre compensation");
  // 270 of 900 degrees: full stick at 135 degrees from centre = 0.3 of the travel each way.
  Check(Steer(long(32767.5 + 0.3 * 32767.5) + 2, d) == 32767, "full stick at steering_degrees");
  Config inv = d; inv.invert = true;
  Check(Steer(65535, inv) == -32767, "inverted");

  // Pedals: rest (65535) = 0, floored (0) = 255.
  Check(Pedal(65535) == 0 && Pedal(0) == 255 && Pedal(32767) > 120 && Pedal(32767) < 135, "pedals");

  // Centering: spring_min standing still, spring at speed_full_kmh and above, scaled by the fade-in.
  Check(SpringNow(d, 0, 1) == 15 && SpringNow(d, 200, 1) == 45 && SpringNow(d, 300, 1) == 45, "speed centering ends");
  Check(SpringNow(d, 100, 1) == 30, "speed centering midway");
  Check(SpringNow(d, -1, 1) == 45, "unknown speed: full spring");
  Check(SpringNow(d, 200, 0.5) == 22.5 && SpringNow(d, 200, 0) == 0 && SpringNow(d, 200, 7) == 45, "fade-in");
  Config fixed = d; fixed.speedCentering = false;
  Check(SpringNow(fixed, 0, 1) == 45, "constant spring when speed centering is off");

  // igorgump's proxy: only a DLL directly in outrun.exe's folder counts (case and slashes ignored).
  const std::wstring res = L"C:\\Games\\OutRun Online Arcade\\resources";
  Check(InExeFolder(res + L"\\XInput1_4.dll", res), "proxy beside the exe");
  Check(InExeFolder(L"c:/games/outrun online arcade/RESOURCES/xinput9_1_0.DLL", res + L"\\"), "proxy: case, slashes");
  Check(!InExeFolder(L"C:\\Windows\\System32\\XInput1_4.dll", res), "System32 is not the exe folder");
  Check(!InExeFolder(res + L"\\sub\\XInput1_4.dll", res), "a subfolder is not the exe folder");
  Check(!InExeFolder(res + L"2\\XInput1_4.dll", res), "a longer folder name is not the exe folder");
  Check(!InExeFolder(L"XInput1_4.dll", res) && !InExeFolder(res + L"\\XInput1_4.dll", L""), "no folder");
  Check(IsProxyName(L"XInput1_4.dll") && IsProxyName(L"XINPUT9_1_0.DLL") && !IsProxyName(L"xinput1_3.dll"), "proxy names");

  if (failures) return 1;
  std::printf("wheel_core: all checks passed\n");
  return 0;
}
