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
  if (Describe(Resolve("auto", true, false, false)) != "auto (NVIDIA and Intel Direct3D 12, otherwise Vulkan)") return 11;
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
  if (Describe(Resolve("auto", true, false, false, 26100, true)) != "auto (NVIDIA and Intel Direct3D 12, otherwise Vulkan)") return 27;
  // Intel GPU (issue #12): auto is Direct3D 12 on Windows; a pick, Wine/Proton, Steam Deck, classic and
  // old Windows (the Vulkan check) come first; NVIDIA, AMD and unknown stay the plugin's rule.
  const auto intel = Resolve("auto", true, false, false, 26100, false, kVendorIntel);
  if (intel.resolved != "d3d12" || !intel.intel_d3d12 || intel.chosen) return 30;
  if (Describe(intel) != "Direct3D 12 (auto: Intel)") return 31;
  if (Resolve("", true, false, false, 0, false, kVendorIntel).resolved != "d3d12") return 32;
  if (Resolve("vulkan", true, false, false, 26100, false, kVendorIntel).resolved != "vulkan") return 33;
  if (Describe(Resolve("vulkan", true, false, false, 26100, false, kVendorIntel)) != "Vulkan (chosen)") return 34;
  if (Resolve("auto", true, true, false, 26100, false, kVendorIntel).resolved != "vulkan") return 35;
  if (Resolve("auto", true, false, true, 26100, false, kVendorIntel).resolved != "vulkan") return 36;
  // Classic renderer on Intel (issue #12 round 2): Direct3D 12 too; its own pick, Wine/Proton and Deck win.
  if (Resolve("auto", false, false, false, 26100, false, kVendorIntel).resolved != "d3d12") return 37;
  if (!Resolve("auto", false, false, false, 26100, false, kVendorIntel).intel_d3d12) return 71;
  if (Describe(Resolve("auto", false, false, false, 26100, false, kVendorIntel)) != "classic renderer, Direct3D 12 (auto: Intel)") return 72;
  if (Resolve("", false, false, false, 0, false, kVendorIntel).resolved != "d3d12") return 73;
  if (Resolve("vulkan", false, false, false, 26100, false, kVendorIntel).resolved != "vulkan") return 74;
  if (Resolve("auto", false, true, false, 26100, false, kVendorIntel).resolved != "auto") return 49;
  if (Resolve("auto", false, false, true, 26100, false, kVendorIntel).resolved != "auto") return 50;
  if (Resolve("auto", false, false, false, 17763, false, kVendorIntel).resolved != "d3d12") return 47;
  if (Resolve("auto", false, false, false, 26100, false, kVendorNvidia).resolved != "auto") return 48;
  if (Resolve("auto", true, false, false, 17763, true, kVendorIntel).resolved != "vulkan") return 38;
  if (Resolve("auto", true, false, false, 17763, false, kVendorIntel).resolved != "auto") return 39;
  if (Resolve("auto", true, false, false, 17763, true, kVendorIntel).intel_d3d12) return 40;
  if (Resolve("auto", true, false, false, 26100, false, 0x1002).resolved != "auto") return 41;  // AMD
  if (Resolve("auto", true, false, false, 26100, false, kVendorNvidia).resolved != "auto") return 42;
  if (Resolve("auto", true, false, false, 26100, false, 0).resolved != "auto") return 43;
  if (PluginAutoApi(Resolve("auto", true, false, false, 26100, false, kVendorNvidia)) != "Direct3D 12") return 44;
  if (PluginAutoApi(Resolve("auto", true, false, false, 26100, false, 0x1002)) != "Vulkan") return 45;
  if (!PluginAutoApi(Resolve("auto", true, false, false)).empty()) return 46;
  if (WindowsBuild() < 10240) return 28;  // (this test runs on Windows 10 or 11)
  // Environment: this Windows test machine is not Wine; SteamDeck must be exactly "1".
  if (RunningUnderWine()) std::cout << "note: running under Wine\n";
  _putenv_s("SteamDeck", "1");
  if (!SteamDeckEnvironment()) return 13;
  _putenv_s("SteamDeck", "0");
  if (SteamDeckEnvironment()) return 14;
  _putenv_s("SteamDeck", "");
  if (SteamDeckEnvironment()) return 15;
  std::cout << "PASS: auto = plugin rule on Windows, Vulkan under Wine/Proton or Steam Deck; picks win; classic unchanged; old Windows auto = Vulkan if usable; Intel auto = Direct3D 12 (also classic)\n";
  return 0;
}
