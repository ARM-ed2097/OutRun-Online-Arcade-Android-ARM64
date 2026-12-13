// The most powerful graphics card on PCs with more than one (a laptop's
// integrated + discrete GPU, or a desktop with both in use).
//
// The SDK's Graphics API rule ("auto": NVIDIA Direct3D 12, otherwise Vulkan)
// looks at Windows' high-performance adapter, but its Direct3D 12 provider then
// took the first hardware adapter and its Vulkan provider the first device the
// loader lists, which on many laptops is the integrated GPU. And the
// Optimus/PowerXpress exports that ask the drivers for the discrete GPU sat in
// rexgpu-xenos.dll, where the drivers don't look (they read the .exe's exports).
//
// Before the graphics start, when d3d12_adapter and vulkan_device are both
// left at -1 (automatic): the high-performance adapter (IDXGIFactory6, which
// also follows Windows' per-app Graphics settings) becomes d3d12_adapter by
// its index, and the Vulkan device with the same LUID becomes vulkan_device.
// A player's own d3d12_adapter / vulkan_device in outrun.toml wins. Windows
// only, and not under Wine/Proton (one GPU on a Steam Deck; Wine's DXGI and
// Vulkan lists need not agree).
#pragma once
#include <string>

namespace outrun::gpu_preference {

#if defined(_WIN32)
// "d3d12_adapter = N, vulkan_device = M (name)" or why nothing was changed.
std::string PickMostPowerful();
#endif

}  // namespace outrun::gpu_preference
