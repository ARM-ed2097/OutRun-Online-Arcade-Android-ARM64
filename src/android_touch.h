#pragma once
// The touch controls' side for the rest of the game (android_touch.cpp).
#include <cstdint>
namespace rex::ui { class Window; }
namespace outrun::touch {
// The controls are on the screen, and drive the first player.
bool Active();
// Whose pad a player reads: whoever plays is the first player, whatever place SDL gave the pad. (SDL notices up to
// three seconds late that a gamepad left: the next one gets the second place, and the menus only hear the first.)
uint32_t Route(uint32_t user);
// The window whose pictures get sharper while a box of ours is open (the restart question, Button Mapping).
void Initialize(rex::ui::Window* window);
void Shutdown();
}  // namespace outrun::touch
