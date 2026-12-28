// OutRun - Android start-up: the game's folder, and the bundled Turnip driver.
//
// The phone's own Vulkan driver is too old, and an app cannot install another. The system libvulkan.so
// loads the driver named by ro.hardware.vulkan with android_load_sphal_library(): point that one import
// (its GOT entry, in this process only) at a function that opens the driver shipped in the APK instead.
// Every user of libvulkan.so in the process (the SDK, Plume, SDL) then gets it, with the system's own
// swapchain on top. No root needed. Without a Qualcomm graphics chip, or without that driver in the APK, the
// phone's own driver stays (docs/ANDROID.md).
#if defined(__ANDROID__)

#include <android/log.h>
#include <dirent.h>
#include <dlfcn.h>
#include <elf.h>
#include <jni.h>
#include <link.h>
#include <sched.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

#include <SDL3/SDL.h>

#include "input_bindings.h"
#include "keyboard_context.h"

// The game's folder, inside the app's private files.
#ifndef OUTRUN_ANDROID_FOLDER
#define OUTRUN_ANDROID_FOLDER "game"
#endif

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "OutRun", __VA_ARGS__)

namespace outrun::restart_prompt {
bool AndroidRelaunch();
}

namespace {

void* LoadDriver(const char* name, int flag) {
  if (name && !std::strncmp(name, "vulkan.", 7)) {
    void* driver = dlopen("libvulkan_freedreno.so", RTLD_NOW | RTLD_LOCAL);
    if (driver) {
      LOG("driver: %s replaced by the bundled Turnip", name);
      return driver;
    }
    LOG("driver: bundled Turnip not opened: %s", dlerror());
  }
  return nullptr;  // (libvulkan goes on to its next name, or reports no driver)
}

int PatchImport(dl_phdr_info* info, size_t, void* done) {
  if (!info->dlpi_name || !std::strstr(info->dlpi_name, "/libvulkan.so")) return 0;
  const uintptr_t base = info->dlpi_addr;
  const ElfW(Sym)* symbols = nullptr;
  const char* strings = nullptr;
  const ElfW(Rela)* relocs = nullptr;
  size_t bytes = 0;
  for (int i = 0; i < info->dlpi_phnum; ++i) {
    if (info->dlpi_phdr[i].p_type != PT_DYNAMIC) continue;
    for (auto* d = reinterpret_cast<const ElfW(Dyn)*>(base + info->dlpi_phdr[i].p_vaddr); d->d_tag != DT_NULL; ++d) {
      if (d->d_tag == DT_SYMTAB) symbols = reinterpret_cast<const ElfW(Sym)*>(base + d->d_un.d_ptr);
      if (d->d_tag == DT_STRTAB) strings = reinterpret_cast<const char*>(base + d->d_un.d_ptr);
      if (d->d_tag == DT_JMPREL) relocs = reinterpret_cast<const ElfW(Rela)*>(base + d->d_un.d_ptr);
      if (d->d_tag == DT_PLTRELSZ) bytes = d->d_un.d_val;
    }
  }
  if (!symbols || !strings || !relocs) return 0;
  for (size_t i = 0; i < bytes / sizeof(ElfW(Rela)); ++i) {
    if (std::strcmp(strings + symbols[ELF64_R_SYM(relocs[i].r_info)].st_name, "android_load_sphal_library")) continue;
    auto* slot = reinterpret_cast<void**>(base + relocs[i].r_offset);
    const uintptr_t page = uintptr_t(sysconf(_SC_PAGESIZE));
    void* start = reinterpret_cast<void*>(uintptr_t(slot) & ~(page - 1));
    if (mprotect(start, page, PROT_READ | PROT_WRITE)) return 0;
    *slot = reinterpret_cast<void*>(&LoadDriver);
    mprotect(start, page, PROT_READ);  // (it sits in the RELRO part)
    *static_cast<bool*>(done) = true;
  }
  return 0;
}

// The game's drawing thread is what limits the dense parts of a race: keep the fastest cores for it, and every
// other thread of the app on the others. New threads appear with the title and each race, so look again.
void PlaceThreads() {
  cpu_set_t slow;
  CPU_ZERO(&slow);
  long lowest = 0, highest = 0, mhz[16] = {};
  const long count = std::min<long>(sysconf(_SC_NPROCESSORS_CONF), 16);
  for (long i = 0; i < count; ++i) {
    std::ifstream in("/sys/devices/system/cpu/cpu" + std::to_string(i) + "/cpufreq/cpuinfo_max_freq");
    if (!(in >> mhz[i])) return;
    lowest = i ? std::min(lowest, mhz[i]) : mhz[i];
    highest = std::max(highest, mhz[i]);
  }
  if (lowest == highest) return;
  for (long i = 0; i < count; ++i)
    if (mhz[i] < highest) CPU_SET(i, &slow);
  for (int pass = 0;; ++pass) {
    sleep(pass < 15 ? 2 : 10);
    const char* draw = std::getenv("OUTRUN_DRAW_THREAD");
    if (!draw) continue;
    const int keep = std::atoi(draw);
    if (DIR* dir = opendir("/proc/self/task")) {
      while (dirent* e = readdir(dir)) {
        const int tid = std::atoi(e->d_name);
        if (tid > 0 && tid != keep) sched_setaffinity(tid, sizeof(slow), &slow);
      }
      closedir(dir);
    }
  }
}

std::mutex g_life_mutex;
std::condition_variable g_life_changed;
bool g_background = false;

// Leaving in the middle of a race: Start is pressed for the player, and the game goes on until its pause menu is there.
constexpr int64_t kStartMs = 120, kMenuMs = 700;
std::atomic<int64_t> g_left_race{0};  // when; 0: it was not a race
std::atomic<bool> g_time_lost{false};
int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool Lifecycle(void*, SDL_Event* event) {
  if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND || event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
    std::lock_guard<std::mutex> lock(g_life_mutex);
    const bool leaves = event->type == SDL_EVENT_WILL_ENTER_BACKGROUND;
    if (leaves && !g_background) g_left_race = outrun::bindings::RaceNow() ? NowMs() : 0;
    g_background = leaves;
    g_life_changed.notify_all();
  }
  return true;
}

}  // namespace

void AndroidWaitForeground() {
  std::unique_lock<std::mutex> lock(g_life_mutex);
  if (!g_background) return;
  const int64_t left = g_left_race;
  if (left && NowMs() - left < kMenuMs && !outrun::keyboard::menuActive.load()) return;
  if (left) LOG("left in a race: %s after %d ms", outrun::keyboard::menuActive.load() ? "pause menu" : "no pause menu", int(NowMs() - left));
  g_life_changed.wait(lock, [] { return !g_background; });
  g_time_lost = true;
}

// Start, held for the first player (keyboard_input.h: that slot is read without the focus and whatever pad is connected).
bool AndroidStartHeld() {
  const int64_t left = g_left_race;
  return left && NowMs() - left < kStartMs;
}

// Once after the game stood still. Its main loop makes one step for each 1/60 s since the last look at the clock: without
// this it would drive on, all at once, for as long as the player was away.
bool AndroidTimeLost() { return g_time_lost.exchange(false); }

void AndroidPrepare() {
  SDL_AddEventWatch(Lifecycle, nullptr);
  const char* files = SDL_GetAndroidInternalStoragePath();
  const std::string home = std::string(files ? files : ".") + "/" OUTRUN_ANDROID_FOLDER;
  setenv("OUTRUN_HOME", home.c_str(), 1);
  setenv("HOME", home.c_str(), 1);
  setenv("TMPDIR", home.c_str(), 1);
  setenv("SDL_VIDEO_DRIVER", "android", 1);  // (the SDK asks for x11 otherwise)
  setenv("SDL_ENABLE_SCREEN_KEYBOARD", "0", 1);  // (the SDK listens for text all the time)
  setenv("TU_DEBUG", "sysmem", 0);  // 13 % faster than the driver's own choice on an Adreno 612
  if (chdir(home.c_str())) LOG("no game folder at %s", home.c_str());
  {  // Tests: "NAME=value" lines of env.txt, set before the driver loads (absent for players)
    std::string line;
    for (std::ifstream in("env.txt"); std::getline(in, line);)
      if (const size_t at = line.find('='); at != std::string::npos) {
        setenv(line.substr(0, at).c_str(), line.substr(at + 1).c_str(), 1);
        LOG("test setting: %s", line.c_str());
      }
  }
  if (std::freopen("console.txt", "w", stdout)) setvbuf(stdout, nullptr, _IOLBF, 0);
  if (std::freopen("console.txt", "a", stderr)) setvbuf(stderr, nullptr, _IOLBF, 0);
  // The SDK opens its GPU plugin beside the "executable": link it from the APK's library folder.
  Dl_info self{};
  if (dladdr(reinterpret_cast<void*>(&AndroidPrepare), &self) && self.dli_fname) {
    const std::string folder = std::string(self.dli_fname).substr(0, std::string(self.dli_fname).rfind('/') + 1);
    for (const char* name : {"librexgpu-xenos.so", "libdxcompiler.so"}) {
      unlink((home + "/" + name).c_str());
      if (symlink((folder + name).c_str(), (home + "/" + name).c_str())) LOG("no link to %s", name);
    }
  }
  // Pictures the size of the Render Scale (surface_android.h): 25 and 50 % at 360 lines, 75 % at 540, else 720.
  std::string percent = "100", line;
  for (std::ifstream in("pc-settings.toml"); std::getline(in, line);)
    if (line.rfind("outrun_render_percent", 0) == 0) percent = line.substr(line.find('=') + 1);
  const int scale = std::atoi(percent.c_str());
  setenv("REX_ANDROID_PICTURE_HEIGHT", scale <= 0 ? "720" : scale <= 50 ? "360" : scale <= 75 ? "540" : "720", 0);
  bool done = false;
  const bool turnip = !access("/dev/kgsl-3d0", F_OK) && dlopen("libvulkan_freedreno.so", RTLD_NOW | RTLD_LOCAL);
  if (turnip && dlopen("libvulkan.so", RTLD_NOW | RTLD_GLOBAL)) dl_iterate_phdr(PatchImport, &done);
  if (!std::getenv("OUTRUN_NO_PLACING")) std::thread(PlaceThreads).detach();
  LOG("start: folder %s, driver: %s", home.c_str(), done ? "the bundled Turnip" : "the phone's own");
}

bool outrun::restart_prompt::AndroidRelaunch() {
  auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
  auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  if (!env || !activity) return false;
  jclass type = env->GetObjectClass(activity);
  jmethodID method = env->GetMethodID(type, "restartGame", "()V");
  if (method) env->CallVoidMethod(activity, method);
  const bool ok = method && !env->ExceptionCheck();
  env->ExceptionClear();
  env->DeleteLocalRef(type);
  env->DeleteLocalRef(activity);
  return ok;
}

#endif
