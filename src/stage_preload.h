#pragma once
// Next-stage preload (checkpoint stutter, issue #5): reads the next stages' files ahead (stage_preload.cpp).
#include <string>
namespace outrun::stage_preload {
// Each file the game opens (player_log.cpp, NtCreateFile), with its guest path ("game:\COMMON\...").
void OnFile(const std::string& guest_path);
}  // namespace outrun::stage_preload
