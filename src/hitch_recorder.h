#pragma once
// Hitch recorder (test builds, issue #5): where the game's main thread spends a long frame (hitch_recorder.cpp).
namespace outrun::hitch_recorder {
// At every guest Swap, on the thread that calls it (player_log::OnSwap).
void OnSwap();
}  // namespace outrun::hitch_recorder
