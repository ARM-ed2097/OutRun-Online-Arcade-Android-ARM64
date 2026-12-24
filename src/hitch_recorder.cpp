// Hitch recorder (checkpoint stutter, GitHub issue #5, December 2026). Off by default; test builds.
//
// The issue #5 reporter (4-core Celeron, Intel UHD) still sees a stutter or two before checkpoints after the
// stage streaming fix, and a slowed run here (4 cores, draws, streaming and textures made 4x as long) shows
// none: whatever takes those ~110 ms on that PC does not scale with CPU speed here. This finds out where the
// time goes on the PC that has it.
//
// With outrun_hitch_record_ms > 0, a watchdog thread looks at the game's main thread (the one that calls
// Swap) every 2 ms. Once a frame has run longer than that many ms, it samples the thread until the frame
// ends. Each sample suspends the thread for a few microseconds (only inside a long frame; nothing is
// allocated, locked or logged while it is suspended) and copies its registers and the top 16 KB of its
// stack. After it resumes, the sample is named: the instruction it was at (outrun.exe as exe+offset, which
// the build's .pdb names, or sub_XXXXXXXX for recompiled game code; Windows and driver DLLs by their nearest
// export) and the first return addresses found on the stack (values just after a call instruction).
// The frame's line gives the most common places and stacks, how much of the frame the main thread ran
// (the rest it waited or was not scheduled), the other threads that ran most meanwhile, the disk reads,
// page faults and free memory. The first line also gives the PC's memory and the install drive.
#include "generated/default/outrun_init.h"
#include "hitch_recorder.h"
#include "player_log.h"
#include <rex/cvar.h>
#include <rex/logging.h>
#include <fmt/format.h>

REXCVAR_DEFINE_DOUBLE(outrun_hitch_record_ms, 0.0, "OutRun/Diagnostics",
                      "Hitch recorder (test): sample where the game's main thread is when a frame runs longer than "
                      "this many ms and log it (0 = off)");

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <winioctl.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace outrun::hitch_recorder {
namespace {
using Clock = std::chrono::steady_clock;
std::atomic<int64_t> g_last_swap_ns{0};
std::atomic<uint64_t> g_last_swap_cycles{0};
std::atomic<uint64_t> g_swaps{0};
std::atomic<bool> g_started{false};
HANDLE g_main = nullptr;
DWORD g_main_id = 0;
ULONG_PTR g_stack_low = 0, g_stack_high = 0;

int64_t NowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count(); }

struct Module {
  uintptr_t base = 0, end = 0;
  std::string name;
  bool exe = false;
  std::vector<std::pair<uint32_t, std::string>> exports;  // (rva, name), sorted; system DLLs only
  bool exports_read = false;
};
std::vector<Module> g_modules;  // by base; refreshed when an address is in none
std::unordered_map<uintptr_t, uint32_t> g_guest_by_host;  // recompiled functions: host entry -> guest address
const RUNTIME_FUNCTION* g_pdata = nullptr;                // outrun.exe's function table (sorted by start)
size_t g_pdata_n = 0;
uintptr_t g_exe_base = 0;

void LoadModules() {
  std::vector<Module> old = std::move(g_modules);
  g_modules.clear();
  HMODULE mods[1024];
  DWORD needed = 0;
  if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) return;
  for (DWORD i = 0; i < std::min<DWORD>(needed / sizeof(HMODULE), 1024); ++i) {
    MODULEINFO mi{};
    char name[MAX_PATH] = {};
    if (!GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof(mi))) continue;
    GetModuleBaseNameA(GetCurrentProcess(), mods[i], name, MAX_PATH);
    Module m;
    m.base = uintptr_t(mi.lpBaseOfDll);
    m.end = m.base + mi.SizeOfImage;
    m.name = name;
    m.exe = m.base == g_exe_base;
    for (Module& o : old)
      if (o.base == m.base && o.name == m.name) {
        m.exports = std::move(o.exports);
        m.exports_read = o.exports_read;
      }
    g_modules.push_back(std::move(m));
  }
  std::sort(g_modules.begin(), g_modules.end(), [](const Module& a, const Module& b) { return a.base < b.base; });
}

Module* FindModule(uintptr_t a) {
  auto it = std::upper_bound(g_modules.begin(), g_modules.end(), a,
                             [](uintptr_t v, const Module& m) { return v < m.base; });
  if (it == g_modules.begin()) return nullptr;
  --it;
  return a < it->end ? &*it : nullptr;
}

// Executable section of a loaded module (a candidate return address must point into code).
bool InCode(const Module& m, uintptr_t a) {
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m.base);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(m.base + dos->e_lfanew);
  const auto* sec = IMAGE_FIRST_SECTION(nt);
  const uintptr_t rva = a - m.base;
  for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i)
    if ((sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) && rva >= sec[i].VirtualAddress &&
        rva < sec[i].VirtualAddress + std::max(sec[i].Misc.VirtualSize, sec[i].SizeOfRawData))
      return true;
  return false;
}

void ReadExports(Module& m) {
  m.exports_read = true;
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m.base);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(m.base + dos->e_lfanew);
  const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
  if (!dir.VirtualAddress || !dir.Size) return;
  const auto* ed = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(m.base + dir.VirtualAddress);
  const auto* names = reinterpret_cast<const DWORD*>(m.base + ed->AddressOfNames);
  const auto* ordinals = reinterpret_cast<const WORD*>(m.base + ed->AddressOfNameOrdinals);
  const auto* functions = reinterpret_cast<const DWORD*>(m.base + ed->AddressOfFunctions);
  for (DWORD i = 0; i < ed->NumberOfNames; ++i) {
    const DWORD rva = functions[ordinals[i]];
    if (rva >= dir.VirtualAddress && rva < dir.VirtualAddress + dir.Size) continue;  // (forwarders)
    m.exports.emplace_back(rva, reinterpret_cast<const char*>(m.base + names[i]));
  }
  std::sort(m.exports.begin(), m.exports.end());
}

// The recompiled game function holding an outrun.exe address, from the exe's function table.
uint32_t GuestFunction(uintptr_t a) {
  if (!g_pdata) return 0;
  const DWORD rva = DWORD(a - g_exe_base);
  auto it = std::upper_bound(g_pdata, g_pdata + g_pdata_n, rva,
                             [](DWORD v, const RUNTIME_FUNCTION& f) { return v < f.BeginAddress; });
  if (it == g_pdata) return 0;
  --it;
  if (rva >= it->EndAddress) return 0;
  const auto g = g_guest_by_host.find(g_exe_base + it->BeginAddress);
  return g == g_guest_by_host.end() ? 0 : g->second;
}

// "sub_8210A330", "exe+1A2B3C", "ntdll!NtWaitForSingleObject+14", "igd12umd64.dll+12F00" or a bare address.
std::string Place(uintptr_t a) {
  Module* m = FindModule(a);
  if (!m) {
    LoadModules();
    m = FindModule(a);
  }
  char buf[200];
  if (!m) {
    std::snprintf(buf, sizeof(buf), "%llX", static_cast<unsigned long long>(a));
    return buf;
  }
  const unsigned long long off = a - m->base;
  if (m->exe) {
    if (const uint32_t f = GuestFunction(a))
      std::snprintf(buf, sizeof(buf), "sub_%08X", f);
    else
      std::snprintf(buf, sizeof(buf), "exe+%llX", off);
    return buf;
  }
  if (!m->exports_read) ReadExports(*m);
  auto it = std::upper_bound(m->exports.begin(), m->exports.end(), uint32_t(off),
                             [](uint32_t v, const std::pair<uint32_t, std::string>& e) { return v < e.first; });
  // A driver's few exports are far from most of its code: past 64 KB, the module and offset say more.
  if (it != m->exports.begin() && off - std::prev(it)->first < 0x10000) {
    std::string mod = m->name;
    if (const size_t dot = mod.rfind('.'); dot != std::string::npos) mod.resize(dot);
    std::snprintf(buf, sizeof(buf), "%s!%s+%llX", mod.c_str(), std::prev(it)->second.c_str(),
                  off - std::prev(it)->first);
  } else {
    std::snprintf(buf, sizeof(buf), "%s+%llX", m->name.c_str(), off);
  }
  return buf;
}

// A value on the stack that is a return address: in a module's code, just after a call instruction.
bool LooksLikeReturn(uintptr_t v) {
  Module* m = FindModule(v);
  if (!m || v - m->base < 16 || !InCode(*m, v)) return false;
  const auto* b = reinterpret_cast<const uint8_t*>(v);
  if (b[-5] == 0xE8) return true;                                       // call rel32
  if (b[-2] == 0xFF && (b[-1] & 0x38) == 0x10 && (b[-1] & 0xC0) == 0xC0) return true;  // call reg
  if (b[-3] == 0xFF && (b[-2] & 0x38) == 0x10) return true;             // call [reg+disp8] / [sib]
  if (b[-6] == 0xFF && (b[-5] & 0x38) == 0x10) return true;             // call [rip+disp32] / [reg+disp32]
  if (b[-7] == 0xFF && (b[-6] & 0x38) == 0x10) return true;             // call [sib+disp32]
  if (b[-4] == 0xFF && (b[-3] & 0x38) == 0x10) return true;             // call [sib+disp8]
  return false;
}

std::string DriveInfo() {
  wchar_t exe[MAX_PATH] = {};
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  wchar_t root[4] = {exe[0], L':', L'\\', 0};
  const UINT type = GetDriveTypeW(root);
  std::string out = type == DRIVE_REMOVABLE ? "removable" : type == DRIVE_FIXED ? "fixed" : type == DRIVE_REMOTE ? "network" : "other";
  wchar_t vol[8] = {L'\\', L'\\', L'.', L'\\', exe[0], L':', 0};
  HANDLE h = CreateFileW(vol, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h != INVALID_HANDLE_VALUE) {
    DWORD got = 0;
    STORAGE_PROPERTY_QUERY q{};
    q.PropertyId = StorageDeviceSeekPenaltyProperty;
    q.QueryType = PropertyStandardQuery;
    DEVICE_SEEK_PENALTY_DESCRIPTOR seek{};
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), &seek, sizeof(seek), &got, nullptr) && got >= sizeof(seek))
      out += seek.IncursSeekPenalty ? ", hard disk (seek penalty)" : ", no seek penalty (SSD/flash)";
    q.PropertyId = StorageDeviceProperty;
    alignas(8) char desc[1024] = {};
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), desc, sizeof(desc), &got, nullptr) &&
        got >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
      const auto* d = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(desc);
      static const char* kBus[] = {"unknown", "SCSI", "ATAPI", "ATA", "1394", "SSA", "Fibre", "USB", "RAID", "iSCSI",
                                   "SAS", "SATA", "SD", "MMC", "virtual", "file-backed", "Spaces", "NVMe", "SCM", "UFS"};
      out += std::string(", bus ") + (d->BusType < sizeof(kBus) / sizeof(kBus[0]) ? kBus[d->BusType] : "?");
      if (d->ProductIdOffset && d->ProductIdOffset < got) {
        std::string product(desc + d->ProductIdOffset);
        while (!product.empty() && product.back() == ' ') product.pop_back();
        out += " (" + product + ")";
      }
    }
    CloseHandle(h);
  }
  return out;
}

// The process's threads' cycle counts (all but the main thread and this one), for the busiest during a hitch.
using GetThreadDescriptionFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
GetThreadDescriptionFn g_get_description = nullptr;
std::map<DWORD, std::pair<uint64_t, std::string>> ThreadCycles() {
  std::map<DWORD, std::pair<uint64_t, std::string>> out;
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
  if (snap == INVALID_HANDLE_VALUE) return out;
  THREADENTRY32 te{};
  te.dwSize = sizeof(te);
  const DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
  for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
    if (te.th32OwnerProcessID != pid || te.th32ThreadID == self || te.th32ThreadID == g_main_id) continue;
    HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
    if (!h) continue;
    ULONG64 cycles = 0;
    QueryThreadCycleTime(h, &cycles);
    std::string name;
    PWSTR desc = nullptr;
    if (g_get_description && SUCCEEDED(g_get_description(h, &desc)) && desc) {
      for (const wchar_t* c = desc; *c && name.size() < 40; ++c) name += *c < 128 ? char(*c) : '?';
      LocalFree(desc);
    }
    CloseHandle(h);
    out[te.th32ThreadID] = {cycles, name};
  }
  CloseHandle(snap);
  return out;
}

struct Sample {
  uintptr_t rip = 0;
  uintptr_t callers[6] = {};
};

void Watch() {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
  g_get_description = reinterpret_cast<GetThreadDescriptionFn>(
      GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription"));
  g_exe_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
  for (const PPCFuncMapping* m = PPCFuncMappings; m->host; ++m)
    g_guest_by_host.emplace(reinterpret_cast<uintptr_t>(m->host), uint32_t(m->guest));
  {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_exe_base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_exe_base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    g_pdata = reinterpret_cast<const RUNTIME_FUNCTION*>(g_exe_base + dir.VirtualAddress);
    g_pdata_n = dir.Size / sizeof(RUNTIME_FUNCTION);
  }
  LoadModules();
  // Thread cycles per millisecond (the TSC rate), from this thread spinning for 20 ms.
  double cycles_per_ms = 0;
  {
    ULONG64 c0 = 0, c1 = 0;
    QueryThreadCycleTime(GetCurrentThread(), &c0);
    const int64_t t0 = NowNs();
    while (NowNs() - t0 < 20'000'000) {
    }
    QueryThreadCycleTime(GetCurrentThread(), &c1);
    cycles_per_ms = double(c1 - c0) / (double(NowNs() - t0) / 1e6);
  }
  std::vector<uint8_t> stack_copy(16384);
  std::vector<Sample> samples;
  samples.reserve(2048);
  int lines = 0;
  bool described = false;
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    const double limit = REXCVAR_GET(outrun_hitch_record_ms);
    if (limit <= 0) continue;
    const int64_t last = g_last_swap_ns.load(std::memory_order_acquire);
    if (!last || double(NowNs() - last) / 1e6 < limit) continue;
    // A long frame: sample until the next Swap.
    const uint64_t swaps = g_swaps.load(std::memory_order_acquire);
    const uint64_t main_cycles0 = g_last_swap_cycles.load(std::memory_order_acquire);
    PROCESS_MEMORY_COUNTERS pmc0{};
    GetProcessMemoryInfo(GetCurrentProcess(), &pmc0, sizeof(pmc0));
    IO_COUNTERS io0{};
    GetProcessIoCounters(GetCurrentProcess(), &io0);
    const auto threads0 = ThreadCycles();
    samples.clear();
    while (g_swaps.load(std::memory_order_acquire) == swaps && samples.size() < 2000) {
      CONTEXT c{};
      c.ContextFlags = CONTEXT_CONTROL;
      size_t copied = 0;
      Sample s;
      if (SuspendThread(g_main) != DWORD(-1)) {
        if (GetThreadContext(g_main, &c) && c.Rsp >= g_stack_low && c.Rsp < g_stack_high) {
          s.rip = c.Rip;
          copied = std::min<size_t>(stack_copy.size(), g_stack_high - c.Rsp);
          std::memcpy(stack_copy.data(), reinterpret_cast<void*>(c.Rsp), copied);
        }
        ResumeThread(g_main);
      }
      if (s.rip) {
        int found = 0;
        for (size_t o = 0; o + 8 <= copied && found < 6; o += 8) {
          uintptr_t v;
          std::memcpy(&v, stack_copy.data() + o, 8);
          if (LooksLikeReturn(v)) s.callers[found++] = v;
        }
        samples.push_back(s);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const int64_t end = g_last_swap_ns.load(std::memory_order_acquire);
    const uint64_t main_cycles1 = g_last_swap_cycles.load(std::memory_order_acquire);
    const double frame_ms = double(end - last) / 1e6;
    if (frame_ms < limit || samples.empty() || lines >= 100) continue;
    ++lines;
    PROCESS_MEMORY_COUNTERS pmc1{};
    GetProcessMemoryInfo(GetCurrentProcess(), &pmc1, sizeof(pmc1));
    IO_COUNTERS io1{};
    GetProcessIoCounters(GetCurrentProcess(), &io1);
    const auto threads1 = ThreadCycles();
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);
    if (!described) {
      described = true;
      SYSTEM_INFO si{};
      GetSystemInfo(&si);
      REXLOG_INFO("Hitch recorder: frames over {:.0f} ms on the main thread are sampled every 2 ms; {} logical "
                  "CPUs, memory {:.1f} GB ({:.1f} GB free), install drive {}", limit, si.dwNumberOfProcessors,
                  double(ms.ullTotalPhys) / 1073741824.0, double(ms.ullAvailPhys) / 1073741824.0, DriveInfo());
    }
    std::map<std::string, int> at, inside;
    for (const Sample& s : samples) {
      ++at[Place(s.rip)];
      std::string chain;
      for (uintptr_t r : s.callers)
        if (r) chain += (chain.empty() ? "" : " < ") + Place(r);
      ++inside[chain.empty() ? std::string("(no caller found)") : chain];
    }
    auto top = [&](const std::map<std::string, int>& m, size_t n) {
      std::vector<std::pair<int, std::string>> v;
      for (const auto& [k, c] : m) v.emplace_back(c, k);
      std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
      std::string out;
      for (size_t i = 0; i < v.size() && i < n; ++i)
        out += (i ? " | " : "") + std::to_string(v[i].first) + "x " + v[i].second;
      return out;
    };
    // Main thread: the share of the frame it ran (cycles from Swap to Swap).
    const double main_ms = cycles_per_ms > 0 && main_cycles1 > main_cycles0 ? double(main_cycles1 - main_cycles0) / cycles_per_ms : 0;
    // Other threads that ran most from the hitch's detection to its end.
    std::vector<std::pair<double, std::string>> busy;
    for (const auto& [id, v] : threads1) {
      const auto o = threads0.find(id);
      if (o == threads0.end() || v.first <= o->second.first) continue;
      busy.emplace_back(double(v.first - o->second.first) / cycles_per_ms,
                        v.second.empty() ? "thread " + std::to_string(id) : v.second);
    }
    std::sort(busy.begin(), busy.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::string others;
    for (size_t i = 0; i < busy.size() && i < 4; ++i)
      if (busy[i].first >= 1.0) others += fmt::format("{}{} {:.0f} ms", others.empty() ? "" : ", ", busy[i].second, busy[i].first);
    REXLOG_INFO("Hitch {:.0f} ms at {}: main thread ran {:.0f} ms of it; {} samples. At: {}. Called from: {}. "
                "Other threads (last {:.0f} ms): {}. Disk reads {} ({:.1f} MB), page faults +{}, free memory {} MB",
                frame_ms, player_log::Where(), main_ms, samples.size(), top(at, 5), top(inside, 3),
                double(end - last) / 1e6 - limit, others.empty() ? "none busy" : others,
                io1.ReadOperationCount - io0.ReadOperationCount,
                double(io1.ReadTransferCount - io0.ReadTransferCount) / 1048576.0,
                pmc1.PageFaultCount - pmc0.PageFaultCount, ms.ullAvailPhys >> 20);
  }
}
}  // namespace

void OnSwap() {
  if (REXCVAR_GET(outrun_hitch_record_ms) <= 0) return;
  if (!g_started.exchange(true)) {
    g_main_id = GetCurrentThreadId();
    GetCurrentThreadStackLimits(&g_stack_low, &g_stack_high);
    g_main = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, g_main_id);
    if (g_main) std::thread(Watch).detach();
  }
  ULONG64 cycles = 0;
  QueryThreadCycleTime(GetCurrentThread(), &cycles);
  g_last_swap_cycles.store(cycles, std::memory_order_release);
  g_last_swap_ns.store(NowNs(), std::memory_order_release);
  g_swaps.fetch_add(1, std::memory_order_acq_rel);
}
}  // namespace outrun::hitch_recorder

#else
namespace outrun::hitch_recorder {
void OnSwap() {}
}  // namespace outrun::hitch_recorder
#endif
