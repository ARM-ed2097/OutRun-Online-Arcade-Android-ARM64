// Graphics API rule (src/graphics_api.h): auto stays the plugin's rule on
// Windows and is Vulkan under Wine/Proton or on a Steam Deck; a pick always wins.
#include "graphics_api.h"
#include <cstdlib>
#include <iostream>
using namespace outrun::graphics_api;
int main() {
  // Windows, first install / never picked: the plugin's own auto, as in 0.9.0.
  if (Resolve("auto", true, false, false).resolved != "auto") return 1;
  if (Resolve("", true, false, false).resolved != "auto") return 2;
  // Wine/Proton (SteamOS, Linux) and Steam Deck: Vulkan.
  if (Resolve("auto", true, true, false).resolved != "vulkan") return 3;
  if (Resolve("auto", true, false, true).resolved != "vulkan") return 4;
  if (Resolve("auto", true, true, true).resolved != "vulkan") return 5;
  // The player's pick wins everywhere.
  if (Resolve("d3d12", true, true, true).resolved != "d3d12" || !Resolve("d3d12", true, true, true).chosen) return 6;
  if (Resolve("vulkan", true, false, false).resolved != "vulkan") return 7;
  if (Resolve("auto", true, true, false).chosen) return 8;
  // Classic Xenos renderer: the SDK's own choice, unchanged.
  if (Resolve("auto", false, true, true).resolved != "auto") return 9;
  if (Describe(Resolve("auto", true, true, true)) != "Vulkan (auto: Wine/Proton, Steam Deck)") return 10;
  if (Describe(Resolve("auto", true, false, false)) != "auto (NVIDIA Direct3D 12, otherwise Vulkan)") return 11;
  if (Describe(Resolve("d3d12", true, true, false)) != "Direct3D 12 (chosen)") return 12;
  // Windows before build 19041 (no ID3D12Device8, Plume's Direct3D 12): auto is Vulkan when a Plume
  // Vulkan device could be made, else the plugin's rule; a pick still wins; new builds unchanged.
  if (!NeedsVulkanCheck("auto", true, false, false, 17763) || NeedsVulkanCheck("auto", true, false, false, 19041)) return 16;
  if (NeedsVulkanCheck("d3d12", true, false, false, 17763) || NeedsVulkanCheck("auto", false, false, false, 17763)) return 17;
  if (NeedsVulkanCheck("auto", true, true, false, 17763) || NeedsVulkanCheck("auto", true, false, true, 17763)) return 18;
  if (NeedsVulkanCheck("auto", true, false, false, 0)) return 19;
  if (Resolve("auto", true, false, false, 17763, true).resolved != "vulkan") return 20;
  if (Resolve("auto", true, false, false, 17763, false).resolved != "auto") return 21;
  if (Resolve("auto", true, false, false, 19041, false).resolved != "auto") return 22;
  if (Resolve("auto", true, false, false, 26100, true).resolved != "auto") return 23;  // (no check made there)
  if (Resolve("d3d12", true, false, false, 17763, true).resolved != "d3d12") return 24;
  if (Resolve("auto", true, true, false, 17763, false).resolved != "vulkan") return 25;
  if (Describe(Resolve("auto", true, false, false, 17763, true)) != "Vulkan (auto: Windows build 17763, Plume Direct3D 12 needs 19041)") return 26;
  if (Describe(Resolve("auto", true, false, false, 26100, true)) != "auto (NVIDIA Direct3D 12, otherwise Vulkan)") return 27;
  if (WindowsBuild() < 10240) return 28;  // (this test runs on Windows 10 or 11)
  // Environment: this Windows test machine is not Wine; SteamDeck must be exactly "1".
  if (RunningUnderWine()) std::cout << "note: running under Wine\n";
  _putenv_s("SteamDeck", "1");
  if (!SteamDeckEnvironment()) return 13;
  _putenv_s("SteamDeck", "0");
  if (SteamDeckEnvironment()) return 14;
  _putenv_s("SteamDeck", "");
  if (SteamDeckEnvironment()) return 15;
  std::cout << "PASS: auto = plugin rule on Windows, Vulkan under Wine/Proton or Steam Deck; picks win; classic unchanged; old Windows auto = Vulkan if usable\n";
  return 0;
}
