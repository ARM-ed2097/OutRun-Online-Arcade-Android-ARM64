// RecompLauncher achievements (src/recomp_achievements_core.h) against a stand-in
// launcher on a named pipe, as RecompLauncher opens one: the hello names OutRun's
// catalog id and version, the native list carries the titles, an unlock the player
// already had goes as an earlier one, a new unlock and the save load follow, and
// the launcher's "quiet" reaches the popup rule. Windows only (the channel there is
// a named pipe); no game needed.
#include "recomp_achievements_core.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace outrun::recomp_achievements;

static int g_failures = 0;
static void Check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++g_failures;
}

static bool Has(const std::vector<std::string>& lines, const char* a, const char* b = nullptr) {
  for (const auto& l : lines)
    if (l.find(a) != std::string::npos && (!b || l.find(b) != std::string::npos)) return true;
  return false;
}

int main() {
  // The popup rule.
  Check(PopupAllowed("outside_launcher", false, false), "outside_launcher, no launcher: popup shows");
  Check(!PopupAllowed("outside_launcher", true, false), "outside_launcher, launcher connected: hidden");
  Check(!PopupAllowed("outside_launcher", false, true), "outside_launcher, launcher asked for quiet: hidden");
  Check(!PopupAllowed("never", false, false), "never: hidden without a launcher");
  Check(!PopupAllowed("never", true, true), "never: hidden with a launcher");
  Check(PopupAllowed("", false, false) && PopupAllowed(nullptr, false, false), "empty or unknown setting = outside_launcher");

  char name[128];
  std::snprintf(name, sizeof name, "\\\\.\\pipe\\outrun-rl-test-%lu", GetCurrentProcessId());
  HANDLE pipe = CreateNamedPipeA(name, PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1,
                                 65536, 65536, 0, nullptr);
  if (pipe == INVALID_HANDLE_VALUE) {
    std::printf("FAIL could not create the test pipe (%lu)\n", GetLastError());
    return 1;
  }
  std::vector<std::string> lines;
  std::atomic<bool> done{false};
  std::thread launcher([&] {
    if (!ConnectNamedPipe(pipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) return;
    std::string buf;
    char chunk[4096];
    DWORD got = 0;
    bool sent_quiet = false;
    while (ReadFile(pipe, chunk, sizeof chunk, &got, nullptr) && got) {
      buf.append(chunk, got);
      size_t nl;
      while ((nl = buf.find('\n')) != std::string::npos) {
        lines.push_back(buf.substr(0, nl));
        buf.erase(0, nl + 1);
        if (!sent_quiet && lines.back().find("\"hello\"") != std::string::npos) {
          const char quiet[] = "{\"t\":\"quiet\"}\n";
          DWORD wrote = 0;
          WriteFile(pipe, quiet, sizeof quiet - 1, &wrote, nullptr);
          sent_quiet = true;
        }
      }
    }
    done = true;
  });

  _putenv_s("RL_SESSION", name);
  const std::vector<ListEntry> list = {
      {0x00000001u, "Rookie Racer", "Finish a race", 10, true},
      {0x00000002u, "Coast To Coast", "Finish every route", 50, false},
  };
  const StartResult r = StartChannel(list, "0.9.3b");
  Check(r.connected, "connected to the stand-in launcher");
  Check(r.earlier == 1, "one earlier unlock sent");
  rl_ach_native(0x00000002u);
  rl_ach_save_loaded();
  for (int i = 0; i < 200 && !rl_ach_quiet_toasts(); ++i) {
    rl_ach_frame();
    Sleep(5);
  }
  Check(rl_ach_quiet_toasts() != 0, "the launcher's quiet message was read");
  Check(!PopupAllowed("outside_launcher", rl_ach_connected() != 0, rl_ach_quiet_toasts() != 0),
        "outside_launcher with the launcher: ReXGlue popup hidden");
  rl_ach_shutdown();
  for (int i = 0; i < 200 && !done; ++i) Sleep(5);
  DisconnectNamedPipe(pipe);
  CloseHandle(pipe);
  launcher.join();

  for (const auto& l : lines) std::printf("  launcher got: %s\n", l.c_str());
  Check(Has(lines, "\"hello\"", "\"outrun-online-arcade-xbla-pc-recomp\""), "hello names OutRun's catalog id");
  Check(Has(lines, "\"hello\"", "\"0.9.3b\""), "hello names the version");
  Check(Has(lines, "\"native_list\"", "Coast To Coast"), "native list carries the titles");
  Check(Has(lines, "\"native\"", "\"earlier\":true"), "the unlock the player had goes as earlier");
  Check(Has(lines, "\"native\",\"id\":2,"), "the new unlock goes as native");
  Check(Has(lines, "\"save_loaded\""), "save load sent");
  std::printf("%s\n", g_failures ? "FAILED" : "PASSED");
  return g_failures ? 1 : 0;
}
