// gpu_preference.h: the most powerful graphics card on multi-GPU PCs.
#include "gpu_preference.h"

#if defined(_WIN32)
#include <rex/cvar.h>
#include <windows.h>
#include <dxgi1_6.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

// The drivers read these from the program's own .exe (NVIDIA Optimus, AMD
// PowerXpress): ask for the discrete GPU. (The SDK has them in rexgpu-xenos.dll,
// where they have no effect.)
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace outrun::gpu_preference {
namespace {

std::string Narrow(const wchar_t* w) {
  const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
  std::string s(n > 0 ? size_t(n - 1) : 0, '\0');
  if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
  return s;
}

// The Vulkan device index (as vkEnumeratePhysicalDevices lists them, the order the
// SDK's provider sees) whose LUID is `luid`; -1 if none or no Vulkan. Only the few
// loader entry points needed, loaded by name (no link to vulkan-1.lib).
int VulkanIndexForLuid(const LUID& luid) {
  using PFN_GetProc = void*(__stdcall*)(void*, const char*);
  HMODULE vk = LoadLibraryW(L"vulkan-1.dll");
  if (!vk) return -1;
  int index = -1;
  auto getProc = reinterpret_cast<PFN_GetProc>(GetProcAddress(vk, "vkGetInstanceProcAddr"));
  // Vulkan structures and calls, written out to keep the Vulkan headers out of this file.
  struct AppInfo { uint32_t sType; const void* next; const char* name; uint32_t version; const char* engine;
                   uint32_t engineVersion; uint32_t apiVersion; };
  struct InstanceInfo { uint32_t sType; const void* next; uint32_t flags; const AppInfo* app; uint32_t layers;
                        const char* const* layerNames; uint32_t extensions; const char* const* extensionNames; };
  struct IdProps { uint32_t sType; void* next; uint8_t deviceUUID[16]; uint8_t driverUUID[16]; uint8_t deviceLUID[8];
                   uint32_t deviceNodeMask; uint32_t deviceLUIDValid; };
  struct Props2 { uint32_t sType; void* next; uint8_t properties[1024]; };  // VkPhysicalDeviceProperties (824 bytes) and room
  using PFN_Create = int32_t(__stdcall*)(const InstanceInfo*, const void*, void**);
  using PFN_Destroy = void(__stdcall*)(void*, const void*);
  using PFN_Enum = int32_t(__stdcall*)(void*, uint32_t*, void**);
  using PFN_Props2 = void(__stdcall*)(void*, Props2*);
  auto create = getProc ? reinterpret_cast<PFN_Create>(getProc(nullptr, "vkCreateInstance")) : nullptr;
  if (create) {
    AppInfo app{0 /*VK_STRUCTURE_TYPE_APPLICATION_INFO*/, nullptr, "OutRun GPU check", 1, nullptr, 0,
                (1u << 22) | (1u << 12) /*1.1*/};
    InstanceInfo info{1 /*VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO*/, nullptr, 0, &app, 0, nullptr, 0, nullptr};
    void* instance = nullptr;
    if (create(&info, nullptr, &instance) == 0 && instance) {
      auto destroy = reinterpret_cast<PFN_Destroy>(getProc(instance, "vkDestroyInstance"));
      auto enumerate = reinterpret_cast<PFN_Enum>(getProc(instance, "vkEnumeratePhysicalDevices"));
      auto props2 = reinterpret_cast<PFN_Props2>(getProc(instance, "vkGetPhysicalDeviceProperties2"));
      uint32_t count = 0;
      if (enumerate && props2 && enumerate(instance, &count, nullptr) == 0 && count) {
        std::vector<void*> devices(count);
        if (enumerate(instance, &count, devices.data()) >= 0) {
          for (uint32_t i = 0; i < count && index < 0; ++i) {
            IdProps id{};
            id.sType = 1000071004;  // VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES
            Props2 p{};
            p.sType = 1000059001;   // VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2
            p.next = &id;
            props2(devices[i], &p);
            if (id.deviceLUIDValid && std::memcmp(id.deviceLUID, &luid, sizeof(luid)) == 0) index = int(i);
          }
        }
      }
      if (destroy) destroy(instance, nullptr);
    }
  }
  FreeLibrary(vk);
  return index;
}

}  // namespace

std::string PickMostPowerful() {
  const std::string d3d12Set = rex::cvar::GetFlagByName("d3d12_adapter"), vulkanSet = rex::cvar::GetFlagByName("vulkan_device");
  if (d3d12Set.empty() && vulkanSet.empty()) return "d3d12_adapter / vulkan_device not registered: left to the drivers";
  if ((!d3d12Set.empty() && d3d12Set != "-1") || (!vulkanSet.empty() && vulkanSet != "-1"))
    return "d3d12_adapter / vulkan_device set in outrun.toml: kept";
  IDXGIFactory6* factory = nullptr;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return "no DXGI 1.6: left to the drivers";
  // The hardware adapters, in the order the Direct3D 12 provider walks them.
  std::vector<LUID> hardware;
  std::vector<UINT> indices;
  IDXGIAdapter1* adapter = nullptr;
  for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
    DXGI_ADAPTER_DESC1 d{};
    if (SUCCEEDED(adapter->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
      hardware.push_back(d.AdapterLuid);
      indices.push_back(i);
    }
    adapter->Release();
  }
  std::string result;
  if (hardware.size() < 2) {
    result = "one graphics card";
  } else if (SUCCEEDED(factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&adapter)))) {
    DXGI_ADAPTER_DESC1 best{};
    adapter->GetDesc1(&best);
    adapter->Release();
    int d3d12 = -1;
    for (size_t i = 0; i < hardware.size(); ++i)
      if (hardware[i].LowPart == best.AdapterLuid.LowPart && hardware[i].HighPart == best.AdapterLuid.HighPart)
        d3d12 = int(indices[i]);
    const int vulkan = VulkanIndexForLuid(best.AdapterLuid);
    result = Narrow(best.Description) + ":";
    if (d3d12 >= 0 && rex::cvar::SetFlagByName("d3d12_adapter", std::to_string(d3d12)))
      result += " d3d12_adapter = " + std::to_string(d3d12);
    else
      result += " Direct3D 12 adapter not set";
    if (vulkan >= 0 && rex::cvar::SetFlagByName("vulkan_device", std::to_string(vulkan)))
      result += ", vulkan_device = " + std::to_string(vulkan);
    else
      result += ", Vulkan device not found";
  } else {
    result = "no high-performance adapter reported";
  }
  factory->Release();
  return result;
}

uint32_t GameAdapterVendor(std::string* name) {
  IDXGIFactory6* factory = nullptr;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return 0;
  DXGI_ADAPTER_DESC1 d{};
  bool found = false;
  IDXGIAdapter1* adapter = nullptr;
  // The player's (or PickMostPowerful's) d3d12_adapter: the index the Direct3D 12 provider opens.
  const std::string set = rex::cvar::GetFlagByName("d3d12_adapter");
  if (!set.empty() && set != "-1") {
    const UINT index = UINT(std::strtoul(set.c_str(), nullptr, 10));
    if (SUCCEEDED(factory->EnumAdapters1(index, &adapter))) {
      found = SUCCEEDED(adapter->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
      adapter->Release();
    }
  }
  if (!found && SUCCEEDED(factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                              IID_PPV_ARGS(&adapter)))) {
    found = SUCCEEDED(adapter->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
    adapter->Release();
  }
  for (UINT i = 0; !found && factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
    found = SUCCEEDED(adapter->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
    adapter->Release();
  }
  factory->Release();
  if (!found) return 0;
  if (name) *name = Narrow(d.Description);
  return d.VendorId;
}

}  // namespace outrun::gpu_preference
#endif
