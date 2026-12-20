#pragma once
namespace rex::ui { class ImGuiDrawer; class Window; }
// Help & Options > Button Mapping: the box where the player picks each driving
// action's keys and controller inputs (bindings_prompt.cpp; docs/CONTROLS.md).
namespace outrun::bindings_prompt {
void Initialize(rex::ui::ImGuiDrawer* drawer, rex::ui::Window* window);
// Opens the box (any thread); the menus get no input until it is closed.
void Show();
void Shutdown();
}
