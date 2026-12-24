#pragma once
// RecompLauncher achievements (Recomp Achievements, rl-achievements 1.2.0).
//
// ReXGlue's AchievementManager catches the game's unlocks and saves them to
// <user data>\achievements\58410968.toml. This passes the list and each new unlock
// to RecompLauncher over its channel, and decides whether ReXGlue's own popup shows
// (outrun.toml achievement_popup). Started outside RecompLauncher, the library's
// calls do nothing; the unlock file is written either way.
#include <memory>
#include <rex/ui/overlay/achievement_notification.h>  // (complete: returned in a unique_ptr)

namespace rex {
class Runtime;
namespace ui { class ImmediateDrawer; }
}  // namespace rex

namespace outrun::recomp_achievements {

// OnPreLaunchModule: the catalog id and version, the game's list, the unlocks it
// already had (as earlier ones) and the unlock callback.
void Start(rex::system::AchievementManager& achievements);

// The game read its save (savedrive:) for the first time this session.
void OnSaveLoaded();

// OnShutdown: lets queued messages go out and closes the channel.
void Stop();

// ReXGlue's toast, wrapped: drops the popup when achievement_popup says so and
// reads the launcher's messages once per drawn frame.
std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateNotificationDialog(
    rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer, rex::Runtime* runtime);

// For the tests: whether a popup shows for the given setting and launcher state.
bool ShowPopup(const char* setting, bool launcher_connected, bool launcher_quiet);

}  // namespace outrun::recomp_achievements
