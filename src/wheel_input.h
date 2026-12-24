#pragma once
// Steering wheel support: a Thrustmaster T598 (PC mode, USB 044F:B696) and a TH8A
// shifter (044F:B660), read through DirectInput, with force feedback (docs/WHEEL.md).
// Off unless Setup's "Steering wheel" box is ticked (pc-settings.toml outrun_wheel =
// true; first installs: off, as the Xbox 360 original). While off nothing starts: no
// thread, no DirectInput. While on, a connected wheel is player 1 (controller_presence.h)
// and real controllers move up one slot. Windows only; elsewhere these do nothing.
// Ported from igorgump's outrun-t598-wheel add-on (The Unlicense).
#include <cstdint>
#include <filesystem>

namespace outrun::wheel {

struct Pad {
  uint16_t buttons = 0;
  uint8_t lt = 0, rt = 0;
  int16_t lx = 0;
  uint32_t packet = 0;  // counts changes, as XInput's packet number
};

// From OnPreSetup, after pc-settings.toml has loaded: starts the worker when the option
// is on (wheel.toml in `resources` holds the tuning; written with defaults if missing).
void Start(const std::filesystem::path& resources);
void Stop();
// The option is on (Start ran with it on).
bool Enabled();
// A wheel is connected and read: it is player 1.
bool Present();
// The wheel as a controller (zeroed while the game is not in front). False: no wheel.
bool Read(Pad* pad);
// The game's rumble for player 1, played on the wheel during races.
void Rumble(uint16_t left, uint16_t right);
// The player car's speed in km/h (player car drawer, vehicle_detail.cpp), every drawn frame.
void NoteSpeed(float kmh);

}  // namespace outrun::wheel
