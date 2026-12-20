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
// Whether the native renderer puts the menus' 2D back in a centred 16:9 area (any frame of ours).
bool CentreMenus();
// A window of `height` lines with the game frame's aspect (16:9 when the frame is the game's own).
uint32_t WindowWidth(uint32_t height);
}  // namespace outrun::ultrawide
