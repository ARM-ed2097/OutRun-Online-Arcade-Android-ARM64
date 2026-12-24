#pragma once
#include <cstdint>
#include <vector>

// outrun patch (j, 2026-12-17): the AI texture upscaler behind Help & Options > Textures > Upscale the game's
// textures. PBRify SPAN 4x (third_party/pbrify, CC0) run by ncnn on the GPU through Vulkan, or on the CPU where
// Vulkan is missing. Each player's own textures are upscaled on their own PC (texture_packs.cpp keeps the results in
// textures\ai\), so no upscaled art is ever shipped. Brought over from the Breakdown port (sdk/runtime/gpu/ai_upscale).
namespace outrun::ai_upscale {

// RGBA8 rows of w x h, tightly packed, in and out. out is 4x each way: colour from the model, alpha smoothly
// stretched. One upscale at a time (texture_packs' AI thread); false when the upscaler could not start or run.
bool Upscale4x(const uint8_t* rgba, uint32_t w, uint32_t h, std::vector<uint8_t>& out);

// what the upscaler runs on once it has started ("GPU name (Vulkan)", "CPU"), empty before
const char* Device();

// tests: 1 never uses Vulkan (the CPU), before the first upscale
void ForceCpu(bool cpu);

}  // namespace outrun::ai_upscale
