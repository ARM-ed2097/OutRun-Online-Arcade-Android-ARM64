#pragma once
// The parts of recomp_achievements.cpp that need no runtime, for the tests
// (tests/recomp_achievements_test.cpp): the popup rule and the start sequence.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#if OUTRUN_HAS_RL_ACHIEVEMENTS
#include <rl_achievements.h>
#endif

namespace outrun::recomp_achievements {

// OutRun's id in the RecompLauncher catalog (recomplauncher.com/game/<id>).
inline constexpr const char* kCatalogId = "outrun-online-arcade-xbla-pc-recomp";

// outrun.toml achievement_popup: "never" hides ReXGlue's popup always;
// "outside_launcher" (the default, and anything unknown) hides it while
// RecompLauncher is connected or has asked for quiet toasts (it shows its own).
inline bool PopupAllowed(const char* setting, bool launcher_connected, bool launcher_quiet) {
  if (setting && std::strcmp(setting, "never") == 0) return false;
  return !(launcher_connected || launcher_quiet);
}

struct ListEntry {
  uint32_t id = 0;
  std::string title;
  std::string description;
  uint32_t gamerscore = 0;
  bool unlocked = false;
};

struct StartResult {
  bool connected = false;
  int earlier = 0;
};

#if OUTRUN_HAS_RL_ACHIEVEMENTS
// The catalog id and version, the game's list (names, descriptions and gamerscore
// ReXGlue read from the XEX, which the launcher can't decrypt), then the unlocks the
// player already had, sent as earlier ones: before, RecompLauncher only saw unlocks
// that were new in ReXGlue's file. Earlier ones are queued while the launcher isn't
// reachable yet; outside RecompLauncher every call does nothing.
inline StartResult StartChannel(const std::vector<ListEntry>& list, const char* version) {
  StartResult r;
  rl_ach_set_info(kCatalogId, version);
  for (const auto& a : list) rl_ach_native_define(a.id, a.title.c_str(), a.description.c_str(), a.gamerscore);
  r.connected = rl_ach_init("x360", nullptr, nullptr) != 0;
  for (const auto& a : list)
    if (a.unlocked) {
      rl_ach_native_earlier(a.id);
      ++r.earlier;
    }
  return r;
}
#endif

}  // namespace outrun::recomp_achievements
