// OutRun - frames wider (or narrower) than 16:9 (ultrawide.cpp).
#pragma once
#include <cstdint>

namespace rex::ui { class Window; }

namespace outrun::ultrawide {
// Picks the game frame from outrun_aspect and the display the window is on. Call once the window
// exists, before the game starts (and before pc_menu sizes the window).
void Initialize(rex::ui::Window* window);
// The game frame's width (720 lines high) when it is not the game's own 1280x720 or 1024x768; else 0.
uint32_t FrameWidth();
// 4:3 at once, without a restart: the app shows only the middle 960 columns of the game's frame (16:9 or wider,
// 720 lines), which are the 4:3 picture (the same vertical field of view), and the race HUD moves in to its 4:3 places.
// False when the frame is already 4:3.
bool Crop(bool on);
bool Cropped();
// Whether the native renderer puts the menus' 2D back in a centred 16:9 area (any frame of ours).
bool CentreMenus();
// A window of `height` lines with the game frame's aspect (16:9 when the frame is the game's own).
uint32_t WindowWidth(uint32_t height);
}  // namespace outrun::ultrawide
