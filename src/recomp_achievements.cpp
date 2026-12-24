#include "recomp_achievements.h"
#include "recomp_achievements_core.h"

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/achievement_manager.h>
#include <rex/ui/overlay/achievement_toast.h>

#include <atomic>
#include <string>
#include <vector>

#ifndef OUTRUN_VERSION_TEXT
#define OUTRUN_VERSION_TEXT "0.0.0"
#endif

REXCVAR_DEFINE_STRING(achievement_popup, "outside_launcher", "OutRun",
                      "ReXGlue's achievement popup: outside_launcher (hidden while RecompLauncher "
                      "is connected, which shows its own) or never. Unlocks are saved either way");

namespace outrun::recomp_achievements {
namespace {

std::atomic<bool> g_started{false};
std::atomic<bool> g_save_sent{false};
rex::system::AchievementListenerHandle g_unlock_listener = 0;
rex::system::AchievementManager* g_manager = nullptr;

bool LauncherConnected() {
#if OUTRUN_HAS_RL_ACHIEVEMENTS
  return rl_ach_connected() != 0;
#else
  return false;
#endif
}

bool LauncherQuiet() {
#if OUTRUN_HAS_RL_ACHIEVEMENTS
  return rl_ach_quiet_toasts() != 0;
#else
  return false;
#endif
}

class Toast final : public rex::ui::AchievementToastDialog {
 public:
  using AchievementToastDialog::AchievementToastDialog;
  void Push(const rex::system::AchievementEvent& event) override {
    const std::string setting = REXCVAR_GET(achievement_popup);  // (a copy: the cvar may change)
    const bool connected = LauncherConnected();
    if (!ShowPopup(setting.c_str(), connected, LauncherQuiet())) {
      REXLOG_INFO("Achievement {:08X}: ReXGlue popup hidden (achievement_popup = {}{})", event.achievement.id,
                  setting, connected ? ", RecompLauncher connected" : "");
      return;
    }
    AchievementToastDialog::Push(event);
  }

 protected:
  // Drawn with the overlay every presented frame, so the launcher's messages
  // ("quiet" and so on) are read here.
  void OnDraw(ImGuiIO& io) override {
#if OUTRUN_HAS_RL_ACHIEVEMENTS
    if (g_started.load(std::memory_order_acquire)) rl_ach_frame();
#endif
    AchievementToastDialog::OnDraw(io);
  }
};

}  // namespace

bool ShowPopup(const char* setting, bool launcher_connected, bool launcher_quiet) {
  return PopupAllowed(setting, launcher_connected, launcher_quiet);
}

void Start(rex::system::AchievementManager& achievements) {
#if OUTRUN_HAS_RL_ACHIEVEMENTS
  if (g_started.exchange(true)) return;
  g_manager = &achievements;
  std::vector<ListEntry> list;
  for (const auto& a : achievements.ListAchievements())
    list.push_back({a.id, a.label, a.description, a.gamerscore, achievements.IsUnlocked(a.id)});
  const StartResult r = StartChannel(list, OUTRUN_VERSION_TEXT);
  g_unlock_listener = achievements.RegisterUnlockCallback(
      [](const rex::system::AchievementEvent& e) { rl_ach_native(e.achievement.id); });
  REXLOG_INFO("RecompLauncher achievements: {} ({} achievements, {} already unlocked, popup {})",
              r.connected ? "connected" : "not connected", list.size(), r.earlier,
              REXCVAR_GET(achievement_popup));
#else
  (void)achievements;
  REXLOG_INFO("RecompLauncher achievements: not in this build (popup {})", REXCVAR_GET(achievement_popup));
#endif
}

void OnSaveLoaded() {
#if OUTRUN_HAS_RL_ACHIEVEMENTS
  if (!g_started.load() || g_save_sent.exchange(true)) return;
  rl_ach_save_loaded();
#endif
}

void Stop() {
#if OUTRUN_HAS_RL_ACHIEVEMENTS
  if (!g_started.exchange(false)) return;
  if (g_manager && g_unlock_listener) g_manager->UnregisterCallback(g_unlock_listener);
  g_unlock_listener = 0;
  g_manager = nullptr;
  rl_ach_shutdown();
#endif
}

std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateNotificationDialog(
    rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer, rex::Runtime* runtime) {
  if (!drawer || !immediate_drawer || !runtime) return nullptr;
  return std::make_unique<Toast>(drawer, immediate_drawer, runtime);
}

}  // namespace outrun::recomp_achievements
