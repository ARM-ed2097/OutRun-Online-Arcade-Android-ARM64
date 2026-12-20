#pragma once
namespace rex::ui { class ImGuiDrawer; class Window; }
// The Ranking screen's high-score initials entry (keyboard_prompt.cpp).
namespace outrun::keyboard_prompt {
void Initialize(rex::ui::ImGuiDrawer* drawer, rex::ui::Window* window);
void Shutdown();
// Pad buttons (XINPUT_GAMEPAD_*, the left stick as the D-pad): the background
// tests' scripted pad when one is set, else every connected controller (only
// while the window has focus).
unsigned short PadButtons(bool focused);
// The game's own controller reader (controller_presence.h, SDL: PlayStation,
// Switch and other pads as well as Xbox ones). Fills pad `user`'s buttons
// (XINPUT_GAMEPAD_*) and left stick; false when no pad is in that place.
// Unset before the game's input starts; XInput alone is read then.
using PadSource = bool (*)(unsigned user, unsigned short* buttons, short* lx, short* ly);
void SetPadSource(PadSource source);
}
