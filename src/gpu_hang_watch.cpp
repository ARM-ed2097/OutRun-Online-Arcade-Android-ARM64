// GPU hang diagnostics for Direct3D 12 (gpu_hang_watch.h, issue #12).
#include "gpu_hang_watch.h"

#include <rex/cvar.h>

REXCVAR_DEFINE_BOOL(gpu_native_dred, true, "GPU",
                    "Direct3D 12 GPU hang diagnostics (issue #12): DRED breadcrumbs and page-fault data, "
                    "a watcher that reports a lost GPU device at once (log + logs\\gpu-hang-*.txt), Plume's op list "
                    "and race GPU time lines");
REXCVAR_DEFINE_BOOL(gpu_native_dred_markers, false, "GPU",
                    "With gpu_native_dred: a marker before each Plume draw, clear, copy, resolve and dispatch (exact "
                    "draw for a GPU hang; costs GPU time: +0.6 ms a frame on an RTX 4070 Ti). Off: the draw is found "
                    "by counting DRED's ops");
REXCVAR_DEFINE_DOUBLE(gpu_native_test_remove_device, 0.0, "GPU",
                      "GPU hang diagnostics test: remove the watched Direct3D 12 devices this many seconds into a "
                      "race (0 = off), as a driver reset would");

#if !defined(_WIN32)
namespace outrun::gpu_hang {
void EnableDred() {}
bool Enabled() { return false; }
bool MarkersWanted() { return false; }
void Watch(ID3D12Device*, const char*) {}
void CheckNow(const char*) {}
void WatchSdkDevice() {}
void SetOpsHook(OpsHook) {}
void ClaimNativeTestRemoval() {}
bool TakeNativeTestRemoval() { return false; }
const char* OpName(int) { return "?"; }
}  // namespace outrun::gpu_hang
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>

#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/d3d12/d3d12_provider.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <thread>

#include "player_log.h"

namespace outrun::gpu_hang {
namespace {

std::atomic<bool> g_enabled{false};
std::atomic<OpsHook> g_hook{nullptr};

struct Watched {
  ID3D12Device* device = nullptr;  // (an extra reference: alive until the process ends)
  std::string label;
  ID3D12Fence* fence = nullptr;
  HANDLE event = nullptr;
  HANDLE wait = nullptr;
  bool reported = false;
};
constexpr int kMaxWatched = 4;
Watched g_watched[kMaxWatched];
int g_watched_n = 0;
std::recursive_timed_mutex g_mutex;  // g_watched, the report and its file
std::wstring g_file;                 // the gpu-hang file once the first report made it
bool g_hooked = false;               // Plume's op list written
std::atomic<bool> g_sdk_watched{false};
std::atomic<bool> g_thread_started{false};
std::atomic<bool> g_native_claim{false}, g_native_due{false};

std::string Narrow(const wchar_t* w) {
  if (!w || !*w) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
  std::string s(n > 0 ? size_t(n - 1) : 0, '\0');
  if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
  return s;
}

const char* ReasonName(HRESULT hr) {
  switch (hr) {
    case DXGI_ERROR_DEVICE_HUNG: return "DEVICE_HUNG (a GPU command took too long; Windows reset the GPU)";
    case DXGI_ERROR_DEVICE_REMOVED: return "DEVICE_REMOVED";
    case DXGI_ERROR_DEVICE_RESET: return "DEVICE_RESET (a bad GPU command)";
    case DXGI_ERROR_DRIVER_INTERNAL_ERROR: return "DRIVER_INTERNAL_ERROR";
    case DXGI_ERROR_INVALID_CALL: return "INVALID_CALL";
    case S_OK: return "not removed";
    default: return "other";
  }
}

std::filesystem::path LogsDir() {
  wchar_t exe[MAX_PATH] = {};
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  return std::filesystem::path(exe).parent_path() / "logs";
}

void Append(const std::string& text) {
  if (g_file.empty()) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t stem[64];
    swprintf_s(stem, L"gpu-hang-%04d%02d%02d-%02d%02d%02d.txt", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
               t.wSecond);
    std::error_code ec;
    std::filesystem::create_directories(LogsDir(), ec);
    g_file = (LogsDir() / stem).wstring();
  }
  FILE* f = nullptr;
  if (_wfopen_s(&f, g_file.c_str(), L"ab") == 0 && f) {
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
  }
}

// DRED's view of a removed device: logged (short) and returned in full for the file.
std::string DredText(ID3D12Device* dev, const std::string& label, std::vector<Node>* nodes_out) {
  std::string file;
  auto line = [&](const std::string& s, bool log) {
    if (log) REXLOG_ERROR("GPU hang: {}", s);
    file += s;
    file += '\n';
  };
  ID3D12DeviceRemovedExtendedData* d0 = nullptr;
  ID3D12DeviceRemovedExtendedData1* d1 = nullptr;
  ID3D12DeviceRemovedExtendedData2* d2 = nullptr;
  dev->QueryInterface(IID_PPV_ARGS(&d0));
  dev->QueryInterface(IID_PPV_ARGS(&d1));
  dev->QueryInterface(IID_PPV_ARGS(&d2));
  if (!d0 && !d1) {
    line(label + ": no DRED data on this device (DRED off, or Windows too old)", true);
    return file;
  }
  if (d2) {
    const D3D12_DRED_DEVICE_STATE st = d2->GetDeviceState();
    const char* n = st == D3D12_DRED_DEVICE_STATE_HUNG        ? "hung"
                    : st == D3D12_DRED_DEVICE_STATE_FAULT     ? "fault"
                    : st == D3D12_DRED_DEVICE_STATE_PAGEFAULT ? "page fault"
                                                              : "unknown";
    line(fmt::format("{}: DRED device state {} ({})", label, n, int(st)), true);
  }
  // Breadcrumbs: one node per command list that was in flight.
  std::vector<Node> nodes;
  HRESULT bhr = E_FAIL;
  if (d1) {
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT1 out{};
    if (SUCCEEDED(bhr = d1->GetAutoBreadcrumbsOutput1(&out)))
      for (const D3D12_AUTO_BREADCRUMB_NODE1* n = out.pHeadAutoBreadcrumbNode; n; n = n->pNext) {
        Node x;
        x.list = n->pCommandListDebugNameW ? n->pCommandListDebugNameW : L"";
        x.queue = n->pCommandQueueDebugNameW ? n->pCommandQueueDebugNameW : L"";
        x.count = n->BreadcrumbCount;
        x.done = n->pLastBreadcrumbValue ? std::min(*n->pLastBreadcrumbValue, n->BreadcrumbCount) : 0;
        if (n->pCommandHistory) x.ops.assign(n->pCommandHistory, n->pCommandHistory + n->BreadcrumbCount);
        for (UINT i = 0; i < n->BreadcrumbContextsCount && n->pBreadcrumbContexts; ++i)
          x.context.emplace_back(n->pBreadcrumbContexts[i].BreadcrumbIndex,
                                 n->pBreadcrumbContexts[i].pContextString ? n->pBreadcrumbContexts[i].pContextString : L"");
        nodes.push_back(std::move(x));
      }
  } else {
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT out{};
    if (SUCCEEDED(bhr = d0->GetAutoBreadcrumbsOutput(&out)))
      for (const D3D12_AUTO_BREADCRUMB_NODE* n = out.pHeadAutoBreadcrumbNode; n; n = n->pNext) {
        Node x;
        x.list = n->pCommandListDebugNameW ? n->pCommandListDebugNameW : L"";
        x.queue = n->pCommandQueueDebugNameW ? n->pCommandQueueDebugNameW : L"";
        x.count = n->BreadcrumbCount;
        x.done = n->pLastBreadcrumbValue ? std::min(*n->pLastBreadcrumbValue, n->BreadcrumbCount) : 0;
        if (n->pCommandHistory) x.ops.assign(n->pCommandHistory, n->pCommandHistory + n->BreadcrumbCount);
        nodes.push_back(std::move(x));
      }
  }
  size_t unfinished = 0;
  for (const Node& x : nodes) unfinished += x.done < x.count;
  line(fmt::format("{}: DRED breadcrumbs (result {:08X}{}): {} command lists in flight, {} not finished", label,
                   uint32_t(bhr), bhr == DXGI_ERROR_UNSUPPORTED ? ": breadcrumbs were off" : "", nodes.size(), unfinished),
       true);
  for (const Node& x : nodes) {
    const bool open = x.done < x.count;
    const std::string head = fmt::format("{} list '{}' on queue '{}': {} of {} ops done{}", label, Narrow(x.list.c_str()),
                                         Narrow(x.queue.c_str()), x.done, x.count,
                                         !open ? "" : x.done == 0 ? " (not started)" : " (STOPPED HERE)");
    // The log: unfinished lists that had started, with the ops around the stop (a full list goes in the file).
    const bool log_detail = open && x.done > 0;
    line(head, open);
    auto ctx_at = [&](uint32_t i) -> std::string {
      for (const auto& [at, s] : x.context)
        if (at == i) return " \"" + Narrow(s.c_str()) + "\"";
      return {};
    };
    if (log_detail) {
      const uint32_t from = x.done > 12 ? x.done - 12 : 0, to = std::min(x.count, x.done + 8);
      for (uint32_t i = from; i < to; ++i)
        REXLOG_ERROR("GPU hang:   [{}] {}{}{}", i, OpName(x.ops[i]), ctx_at(i),
                     i == x.done ? "   <-- first op not done" : "");
    }
    if (open)
      for (uint32_t i = 0; i < x.count; ++i)
        file += fmt::format("    [{}] {}{}{}\n", i, OpName(x.ops[i]), ctx_at(i), i == x.done ? "   <-- first op not done" : "");
  }
  // Page fault: the address and the allocations at it (existing, recently freed).
  auto alloc_list = [&](const D3D12_DRED_ALLOCATION_NODE1* a, const char* what) {
    int n = 0;
    for (; a; a = a->pNext, ++n)
      if (n < 16)
        line(fmt::format("{}: page fault {} allocation '{}' type {}", label, what, Narrow(a->ObjectNameW),
                         int(a->AllocationType)), n < 6);
    if (n >= 16) line(fmt::format("{}: ... {} {} allocations in all", label, n, what), true);
  };
  if (d2) {
    D3D12_DRED_PAGE_FAULT_OUTPUT2 pf{};
    if (SUCCEEDED(d2->GetPageFaultAllocationOutput2(&pf))) {
      line(fmt::format("{}: page fault VA {:016X}{}", label, uint64_t(pf.PageFaultVA),
                       pf.PageFaultVA ? "" : " (none: not a page fault)"), true);
      if (pf.PageFaultVA) {
        alloc_list(pf.pHeadExistingAllocationNode, "existing");
        alloc_list(pf.pHeadRecentFreedAllocationNode, "recently freed");
      }
    }
  } else if (d1) {
    D3D12_DRED_PAGE_FAULT_OUTPUT1 pf{};
    if (SUCCEEDED(d1->GetPageFaultAllocationOutput1(&pf))) {
      line(fmt::format("{}: page fault VA {:016X}{}", label, uint64_t(pf.PageFaultVA),
                       pf.PageFaultVA ? "" : " (none: not a page fault)"), true);
      if (pf.PageFaultVA) {
        alloc_list(pf.pHeadExistingAllocationNode, "existing");
        alloc_list(pf.pHeadRecentFreedAllocationNode, "recently freed");
      }
    }
  }
  if (d0) d0->Release();
  if (d1) d1->Release();
  if (d2) d2->Release();
  if (nodes_out) nodes_out->insert(nodes_out->end(), nodes.begin(), nodes.end());
  return file;
}

// Reports every watched device that is removed and not reported yet. true if any was.
bool ReportRemoved(const char* why) {
  std::unique_lock lock(g_mutex, std::defer_lock);
  if (!lock.try_lock_for(std::chrono::seconds(10))) return false;
  bool any = false;
  for (int i = 0; i < g_watched_n; ++i) {
    Watched& w = g_watched[i];
    if (w.reported || !w.device) continue;
    const HRESULT hr = w.device->GetDeviceRemovedReason();
    if (hr == S_OK) continue;
    w.reported = true;
    any = true;
    const std::string where = outrun::player_log::Where();
    REXLOG_ERROR("GPU hang: {} device removed, reason {:08X} {} (noticed by {}) at {}", w.label, uint32_t(hr),
                 ReasonName(hr), why, where);
    std::string text;
    if (g_file.empty())
      text += fmt::format(
          "OutRun GPU hang report (issue #12 diagnostics, gpu_native_dred)\n"
          "A Direct3D 12 device was removed: Windows reset the GPU or the driver failed. Below: each removed\n"
          "device, DRED's breadcrumbs (every command list in flight, op by op; ops before 'first op not done'\n"
          "finished on the GPU), page-fault data, then Plume's own list of what it recorded.\n\n");
    text += fmt::format("== {} device removed: reason {:08X} {}; noticed by {}; at {}\n", w.label, uint32_t(hr),
                        ReasonName(hr), why, where);
    std::vector<Node> nodes;
    text += DredText(w.device, w.label, &nodes);
    text += '\n';
    Append(text);
    if (!g_hooked) {  // (Plume's lists are on this device: it is shared with the SDK)
      g_hooked = true;
      if (OpsHook hook = g_hook.load()) Append(hook(nodes));
    }
    REXLOG_ERROR("GPU hang: report written to logs\\{}", std::filesystem::path(g_file).filename().string());
  }
  if (any) rex::FlushLogging();
  return any;
}

VOID CALLBACK OnFence(PVOID context, BOOLEAN) {
  ReportRemoved(static_cast<const char*>(context));
}

// std::abort (the SDK's FatalError on a lost device): finish or write the report before the
// process ends. The CRT resets the handler to the default before calling it.
void OnAbort(int) {
  ReportRemoved("the game closing (abort)");
  REXLOG_ERROR("GPU hang watch: the game is closing (abort() called{}) at {}",
               g_file.empty() ? "; no removed device seen" : ", after the GPU device was lost",
               outrun::player_log::Where());
  rex::FlushLogging();
}

// Background: watches the SDK device once it exists; the forced-removal test.
void Thread() {
  SetThreadDescription(GetCurrentThread(), L"GPU hang watch");
  bool test_done = false;
  for (int tick = 0;; ++tick) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (!g_sdk_watched && tick % 5 == 0) WatchSdkDevice();
    const double at = REXCVAR_GET(gpu_native_test_remove_device);
    if (at > 0 && !test_done) {
      const double race = outrun::player_log::RaceSeconds();
      if (race >= at) {
        test_done = true;
        if (g_native_claim) {
          REXLOG_WARN("GPU hang watch test (gpu_native_test_remove_device = {}): Plume removes the device after its "
                      "next frame submission, at {}", at, outrun::player_log::Where());
          g_native_due = true;
          continue;
        }
        std::lock_guard lock(g_mutex);
        REXLOG_WARN("GPU hang watch test (gpu_native_test_remove_device = {}): removing {} device(s) at {}", at,
                    g_watched_n, outrun::player_log::Where());
        rex::FlushLogging();
        for (int i = 0; i < g_watched_n; ++i) {
          ID3D12Device5* d5 = nullptr;
          if (g_watched[i].device && SUCCEEDED(g_watched[i].device->QueryInterface(IID_PPV_ARGS(&d5)))) {
            d5->RemoveDevice();
            d5->Release();
          }
        }
      }
    }
  }
}

void LogAdapter(ID3D12Device* dev, const std::string& label) {
  IDXGIFactory4* factory = nullptr;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return;
  IDXGIAdapter1* adapter = nullptr;
  if (SUCCEEDED(factory->EnumAdapterByLuid(dev->GetAdapterLuid(), IID_PPV_ARGS(&adapter)))) {
    DXGI_ADAPTER_DESC1 d{};
    adapter->GetDesc1(&d);
    LARGE_INTEGER umd{};
    std::string driver = "?";
    if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd)))
      driver = fmt::format("{}.{}.{}.{}", HIWORD(umd.HighPart), LOWORD(umd.HighPart), HIWORD(umd.LowPart),
                           LOWORD(umd.LowPart));
    // DRED's state on this device: before a removal the outputs answer "not currently available" when
    // they are being collected, "unsupported" when they are off.
    std::string dred = "no DRED interface";
    ID3D12DeviceRemovedExtendedData* dd = nullptr;
    if (SUCCEEDED(dev->QueryInterface(IID_PPV_ARGS(&dd))) && dd) {
      D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT b{};
      D3D12_DRED_PAGE_FAULT_OUTPUT pf{};
      const HRESULT hb = dd->GetAutoBreadcrumbsOutput(&b), hp = dd->GetPageFaultAllocationOutput(&pf);
      auto st = [](HRESULT h) {
        return h == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE ? std::string("collecting")
               : h == DXGI_ERROR_UNSUPPORTED           ? std::string("off")
                                                       : fmt::format("{:08X}", uint32_t(h));
      };
      dred = "breadcrumbs " + st(hb) + ", page faults " + st(hp);
      dd->Release();
    }
    D3D12_FEATURE_DATA_D3D12_OPTIONS o{};
    dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &o, sizeof(o));
    D3D12_FEATURE_DATA_ARCHITECTURE1 arch{};
    dev->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE1, &arch, sizeof(arch));
    REXLOG_INFO("GPU hang watch: {} device on '{}' (vendor {:04X} device {:04X}), driver {}, dedicated video memory "
                "{} MB, dedicated system memory {} MB, shared system memory {} MB; resource binding tier {}, "
                "UMA {}; DRED {}",
                label, Narrow(d.Description), d.VendorId, d.DeviceId, driver, d.DedicatedVideoMemory >> 20,
                d.DedicatedSystemMemory >> 20, d.SharedSystemMemory >> 20, int(o.ResourceBindingTier),
                arch.UMA ? "yes" : "no", dred);
    adapter->Release();
  }
  factory->Release();
}

}  // namespace

void EnableDred() {
  if (!REXCVAR_GET(gpu_native_dred)) {
    REXLOG_INFO("GPU hang watch: off (gpu_native_dred = false)");
    return;
  }
  // d3d12.dll by name: the SDK and Plume load the same one, so the settings cover their devices.
  using GetDebugInterface = HRESULT(WINAPI*)(REFIID, void**);
  HMODULE d3d12 = LoadLibraryW(L"d3d12.dll");
  auto get = d3d12 ? reinterpret_cast<GetDebugInterface>(GetProcAddress(d3d12, "D3D12GetDebugInterface")) : nullptr;
  ID3D12DeviceRemovedExtendedDataSettings* s = nullptr;
  if (!get || FAILED(get(IID_PPV_ARGS(&s))) || !s) {
    REXLOG_WARN("GPU hang watch: DRED not available (Windows 10 1903 or later needed); the device watcher stays on");
  } else {
    s->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
    s->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
    bool context = false;
    ID3D12DeviceRemovedExtendedDataSettings1* s1 = nullptr;
    if (SUCCEEDED(s->QueryInterface(IID_PPV_ARGS(&s1))) && s1) {
      s1->SetBreadcrumbContextEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
      context = true;
      s1->Release();
    }
    s->Release();
    REXLOG_INFO("GPU hang watch: DRED enabled (auto-breadcrumbs, page faults{}), Plume markers {}",
                context ? ", breadcrumb context" : "; no breadcrumb context on this Windows",
                REXCVAR_GET(gpu_native_dred_markers) ? "on" : "off");
  }
  g_enabled = true;
  std::signal(SIGABRT, OnAbort);
  if (!g_thread_started.exchange(true)) std::thread(Thread).detach();
}

bool Enabled() { return g_enabled; }
bool MarkersWanted() { return g_enabled && REXCVAR_GET(gpu_native_dred_markers); }

void Watch(ID3D12Device* device, const char* label) {
  if (!g_enabled || !device) return;
  {
    std::lock_guard lock(g_mutex);
    for (int i = 0; i < g_watched_n; ++i)
      if (g_watched[i].device == device) {  // (Direct3D 12 hands out one device per GPU: Plume's is the SDK's)
        if (g_watched[i].label.find(label) == std::string::npos) {
          g_watched[i].label += std::string("+") + label;
          REXLOG_INFO("GPU hang watch: the {} device is the same as the one watched (one Direct3D 12 device per GPU): "
                      "now '{}'", label, g_watched[i].label);
        }
        return;
      }
    if (g_watched_n >= kMaxWatched) return;
    Watched& w = g_watched[g_watched_n];
    w.device = device;
    w.device->AddRef();
    w.label = label;
    // Removal completes every fence of the device with UINT64_MAX: the event fires at once.
    if (SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&w.fence))) &&
        (w.event = CreateEventW(nullptr, FALSE, FALSE, nullptr)) != nullptr &&
        SUCCEEDED(w.fence->SetEventOnCompletion(UINT64_MAX, w.event)) &&
        RegisterWaitForSingleObject(&w.wait, w.event, OnFence, const_cast<char*>("the device watcher"), INFINITE,
                                    WT_EXECUTEONLYONCE)) {
      REXLOG_INFO("GPU hang watch: watching the {} device", label);
    } else {
      REXLOG_WARN("GPU hang watch: no watcher for the {} device (checked each frame instead)", label);
    }
    ++g_watched_n;
  }
  LogAdapter(device, label);
}

void CheckNow(const char* where) {
  if (g_enabled) ReportRemoved(where);
}

void WatchSdkDevice() {
  if (!g_enabled || g_sdk_watched) return;
  auto* ks = rex::system::kernel_state();
  auto* rt = ks ? ks->emulator() : nullptr;
  auto* gs = rt ? rt->graphics_system() : nullptr;
  if (!gs || !gs->provider()) return;
  auto* p = dynamic_cast<rex::ui::d3d12::D3D12Provider*>(gs->provider());
  if (!p) {  // Vulkan: nothing to watch here
    g_sdk_watched = true;
    return;
  }
  if (ID3D12Device* d = p->GetDevice()) {
    g_sdk_watched = true;
    if (ID3D12CommandQueue* q = p->GetDirectQueue()) q->SetName(L"SDK direct queue");
    Watch(d, "SDK");
  }
}

void SetOpsHook(OpsHook hook) { g_hook = hook; }
void ClaimNativeTestRemoval() { g_native_claim = true; }
bool TakeNativeTestRemoval() { return g_native_due.load(std::memory_order_relaxed) && g_native_due.exchange(false); }

const char* OpName(int op) {
  static const char* const kNames[] = {
      "SETMARKER", "BEGINEVENT", "ENDEVENT", "DRAWINSTANCED", "DRAWINDEXEDINSTANCED", "EXECUTEINDIRECT", "DISPATCH",
      "COPYBUFFERREGION", "COPYTEXTUREREGION", "COPYRESOURCE", "COPYTILES", "RESOLVESUBRESOURCE",
      "CLEARRENDERTARGETVIEW", "CLEARUNORDEREDACCESSVIEW", "CLEARDEPTHSTENCILVIEW", "RESOURCEBARRIER", "EXECUTEBUNDLE",
      "PRESENT", "RESOLVEQUERYDATA", "BEGINSUBMISSION", "ENDSUBMISSION", "DECODEFRAME", "PROCESSFRAMES",
      "ATOMICCOPYBUFFERUINT", "ATOMICCOPYBUFFERUINT64", "RESOLVESUBRESOURCEREGION", "WRITEBUFFERIMMEDIATE",
      "DECODEFRAME1", "SETPROTECTEDRESOURCESESSION", "DECODEFRAME2", "PROCESSFRAMES1", "BUILDRAYTRACINGACCELERATIONSTRUCTURE",
      "EMITRAYTRACINGACCELERATIONSTRUCTUREPOSTBUILDINFO", "COPYRAYTRACINGACCELERATIONSTRUCTURE", "DISPATCHRAYS",
      "INITIALIZEMETACOMMAND", "EXECUTEMETACOMMAND", "ESTIMATEMOTION", "RESOLVEMOTIONVECTORHEAP", "SETPIPELINESTATE1",
      "INITIALIZEEXTENSIONCOMMAND", "EXECUTEEXTENSIONCOMMAND", "DISPATCHMESH", "ENCODEFRAME",
      "RESOLVEENCODEROUTPUTMETADATA", "BARRIER", "BEGIN_COMMAND_LIST", "DISPATCHGRAPH", "SETPROGRAM"};
  return op >= 0 && op < int(std::size(kNames)) ? kNames[op] : "?";
}

}  // namespace outrun::gpu_hang
#endif
