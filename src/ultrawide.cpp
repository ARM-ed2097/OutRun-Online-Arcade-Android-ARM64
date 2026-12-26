// OutRun - frames wider (or narrower) than 16:9, with the picture widened rather than stretched.
//
// The game draws one frame (Plume renders it whole): 1280x720, or 1024x768 for 4:3 (pc_menu.cpp).
// For any other aspect the game is given a frame of the same 720 lines and the display's width
// (3440x1440 -> 1720x720, 32:9 -> 2560x720; Render Scale multiplies both), and:
//  - the camera keeps the game's vertical field of view and widens the horizontal one (Hor+), as
//    the game itself already does from 4:3 to 16:9. Its frustum, and so its culling, follows;
//  - the HUD sits at the screen edges, as far in from them as at 16:9, or in a centred 16:9 area
//    (HUD Position; the same either way at 16:9);
//  - the menus' 2D goes back to its 16:9 shape in the largest centred 16:9 area, with backgrounds
//    filling the frame (native_gpu.cpp, ultrawide_menu).
// 16:9 (and 4:3) run exactly as before: nothing here touches the game unless the frame differs.
// Game physics, timing and the 60 Hz simulation are not involved.
#include "ultrawide.h"
#include "menu_pointer.h"

#include "generated/default/outrun_init.h"
#include "win32_compat.h"
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ui/window.h>
#if !defined(_WIN32)
#include <SDL3/SDL.h>
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

REXCVAR_DEFINE_INT32(outrun_aspect, 0, "OutRun/Graphics",
                     "Aspect ratio at the next launch: 0 Auto (the display's when wider than 16:9, else 16:9), "
                     "1 4:3, 2 16:9, 3 16:10, 4 21:9, 5 32:9")
    .range(0, 5);
REXCVAR_DEFINE_INT32(outrun_hud_position, 0, "OutRun/Graphics",
                     "HUD in frames wider than 16:9: 0 at the screen edges, 1 in a centred 16:9 area")
    .range(0, 1);
REXCVAR_DEFINE_DOUBLE(outrun_test_display_aspect, 0.0, "OutRun/Diagnostics",
                      "Background tests: take the display as this wide (width / height, e.g. 2.370 for 2560x1080) "
                      "instead of the one the window is on (0 = the real one); never set in a release")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace outrun::ultrawide {
namespace {
// Guest addresses (the game's display setup, sub_820EC590, and its screen globals).
constexpr uint32_t kModeTable = 0x82596CA0;  // 19 entries of 264 bytes: w, h, kind, ..., tiles (+20), rects (+24)
constexpr uint32_t kModeEntry = 264;
constexpr uint32_t kScreenW = 0x82596C8C, kScreenH = 0x82596C90;  // floats
constexpr uint32_t kScaleX = 0x82596C94;                           // float: width / 640
constexpr uint32_t kCentredLeft = 0x828BDB1C;                      // float: (width - 640 * height / 480) / 2
constexpr uint32_t kWidescreen = 0x828BDB20;                       // byte

std::atomic<bool> g_cropped{false};  // only the middle 4:3 of the frame is shown (Crop)
std::atomic<uint32_t> g_hud_layouts{0};  // HUD layout calls since the last Crop (logged once)
uint32_t g_width = 0;          // the game frame's width when it is not 1280x720 / 1024x768, else 0
float g_display_aspect = 0.0f;  // the display's, as found at start (0: unknown)

void Store32(uint8_t* base, uint32_t a, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(base + a, &v, 4);
}
float LoadF(uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, base + a, 4);
  v = __builtin_bswap32(v);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void StoreF(uint8_t* base, uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  Store32(base, a, v);
}

// The display the game window is on: width / height (0 if unknown).
float DisplayAspect(rex::ui::Window* window) {
  const HWND handle = OutrunWindowHandle(window);
#if defined(_WIN32)
  const HMONITOR monitor = handle ? MonitorFromWindow(handle, MONITOR_DEFAULTTOPRIMARY)
                                  : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFO info{};
  info.cbSize = sizeof(info);
  if (!monitor || !GetMonitorInfoW(monitor, &info)) return 0.0f;
  const float w = float(info.rcMonitor.right - info.rcMonitor.left), h = float(info.rcMonitor.bottom - info.rcMonitor.top);
#else
  const SDL_DisplayID display = handle ? SDL_GetDisplayForWindow(handle) : SDL_GetPrimaryDisplay();
  const SDL_DisplayMode* mode = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
  if (!mode) return 0.0f;
  const float w = float(mode->w), h = float(mode->h);
#endif
  return w > 0.0f && h > 0.0f ? w / h : 0.0f;
}

// The frame aspect a setting asks for on this display (0: the game's own 16:9 or 4:3).
float WantedAspect(int setting, float display) {
  auto fit = [&](float lo, float hi, float fallback) { return display >= lo && display <= hi ? display : fallback; };
  switch (setting) {
    case 0: return display > 16.0f / 9.0f * 1.02f ? display : 0.0f;  // Auto: only wider than 16:9
    case 3: return 1.6f;                                            // 16:10
    case 4: return fit(2.2f, 2.6f, 64.0f / 27.0f);                  // 21:9: 2560x1080, 3440x1440, 3840x1600...
    case 5: return fit(3.2f, 3.9f, 32.0f / 9.0f);                   // 32:9: 3840x1080, 5120x1440, 7680x2160
    default: return 0.0f;                                           // 4:3, 16:9
  }
}

// The HUD's left and right elements are pushed out by m = kCentredLeft / kScaleX (virtual 640
// units) in the HUD layout functions below, and drawn at sy * (x -/+ m) + kCentredLeft. While one
// of them runs, kScaleX is set so that m puts the HUD at the screen edges (520 lines' worth of
// 720 from the centre, as at 16:9) or in the centred 16:9 area; it is restored afterwards.
int g_hud_depth = 0;
float g_hud_saved = 0.0f;
float HudScale(uint8_t* base) {
  if (g_cropped.load(std::memory_order_relaxed)) return 1.0e6f;  // m = 0, as in the game's own 4:3
  const float w = LoadF(base, kScreenW), h = LoadF(base, kScreenH);
  const float k = h / 720.0f, sy = h / 480.0f;
  const bool edges = REXCVAR_GET(outrun_hud_position) == 0 || w < 1280.0f * k;
  const float m = edges ? (w * 0.5f - 520.0f * k) / sy : 80.0f;
  return m > 0.0f ? LoadF(base, kCentredLeft) / m : LoadF(base, kScaleX);
}
struct HudScope {
  uint8_t* base;
  bool on;
  explicit HudScope(uint8_t* b) : base(b), on(g_width != 0 || g_cropped.load(std::memory_order_relaxed)) {
    if (on) g_hud_layouts.fetch_add(1, std::memory_order_relaxed);
    if (on && g_hud_depth++ == 0) {
      g_hud_saved = LoadF(base, kScaleX);
      StoreF(base, kScaleX, HudScale(base));
    }
  }
  ~HudScope() {
    if (on && --g_hud_depth == 0) StoreF(base, kScaleX, g_hud_saved);
  }
};
// 3D -> 2D (sub_821229A8) and the sun's glare need the real scale, also inside a HUD function.
struct RealScaleScope {
  uint8_t* base;
  bool on;
  float hud = 0.0f;
  explicit RealScaleScope(uint8_t* b) : base(b), on(g_hud_depth > 0) {
    if (on) {
      hud = LoadF(base, kScaleX);
      StoreF(base, kScaleX, g_hud_saved);
    }
  }
  ~RealScaleScope() {
    if (on) StoreF(base, kScaleX, hud);
  }
};
}  // namespace

void Initialize(rex::ui::Window* window) {
  const double test_aspect = REXCVAR_GET(outrun_test_display_aspect);
  g_display_aspect = test_aspect > 0.0 ? float(test_aspect) : DisplayAspect(window);
  const int setting = REXCVAR_GET(outrun_aspect);
  const float wanted = WantedAspect(setting, g_display_aspect);
  const bool native = rex::cvar::GetFlagByName("gpu_native") == "true";
  const bool mode720 = rex::cvar::GetFlagByName("video_mode_width") == "1280" &&
                       rex::cvar::GetFlagByName("video_mode_height") == "720";
  uint32_t width = 0;
  if (wanted > 0.0f && mode720) {
    // 720 lines high and an even width at least the aspect's (3440x1440 -> 1720, 2560x1080 -> 1708,
    // 3840x1600 -> 1728, 32:9 -> 2560): the picture then fills such a display to the pixel (a frame a
    // little narrower than the display would get thin bars at its sides).
    width = uint32_t(std::clamp(2.0 * std::ceil(360.0 * wanted - 0.01), 960.0, 3840.0));
    if (width == 1280) width = 0;  // 16:9 after all
  }
  if (width && !native) {
    REXLOG_WARN("Aspect ratio: frames other than 16:9 and 4:3 need the native renderer (gpu_native); using 16:9");
    width = 0;
  }
  g_width = width;
  outrun::pointer::frameWidth = width;  // the mouse and the overlays (menu_pointer_geometry.h)
  REXLOG_INFO("Aspect ratio: setting {}, display {:.3f}: game frame {}x{}", setting, g_display_aspect,
              width ? width : (mode720 ? 1280 : 1024), width || mode720 ? 720 : 768);
}

uint32_t FrameWidth() { return g_width; }
bool Crop(bool on) {
  on = on && !outrun::pointer::fourByThree && (g_width == 0 || g_width > 960);
  if (g_cropped.exchange(on) != on) {
    REXLOG_INFO("Aspect ratio: {} (no restart; {} HUD layouts before)", on ? "4:3, the middle of the wide picture" : "whole picture",
                g_hud_layouts.exchange(0));
  }
  return on;
}
bool Cropped() { return g_cropped.load(std::memory_order_relaxed); }
bool CentreMenus() { return g_width != 0; }
uint32_t WindowWidth(uint32_t height) {
  return g_width ? uint32_t(std::lround(double(height) * g_width / 720.0 / 2.0) * 2) : height * 16 / 9;
}
}  // namespace outrun::ultrawide

using outrun::ultrawide::g_width;

// Display setup: the game picks its frame from the mode table. Entry 18 (1280x720, 4x MSAA, four
// vertical tiles of 320x720) is used when no later entry matches the video mode; it gets the new
// width, and entry 17 (1280x720, three tiles) another, so that it no longer matches. Four tiles
// stay: sub_8211FA78 resolves each tile's depth with a flag from a four-entry array (a fifth tile
// read past it and cleared the scene). Wider tiles only move the guest's EDRAM bases; Plume
// draws the frame whole.
REX_HOOK_RAW(sub_820EC590) {
  using namespace outrun::ultrawide;
  if (const uint32_t w = g_width) {
    const uint32_t e = kModeTable + 18 * kModeEntry;
    Store32(base, e, w);
    const uint32_t tile = ((w + 3) / 4 + 31) / 32 * 32;
    Store32(base, e + 20, 4);
    for (uint32_t t = 0; t < 4; ++t) {
      const uint32_t r = e + 24 + t * 16;
      Store32(base, r, std::min(t * tile, w));
      Store32(base, r + 4, 0);
      Store32(base, r + 8, std::min((t + 1) * tile, w));
      Store32(base, r + 12, 720);
    }
    Store32(base, kModeTable + 17 * kModeEntry, w);
  }
  __imp__sub_820EC590(ctx, base);
}

// CreateSurface (width, height, format, multisample, params). With no params the guest gives
// out EDRAM tiles in order and refuses anything past 2048 (the console's 10 MB); a wider frame's
// full-size surfaces leave no room for the 640x360 bloom chain. What does not fit is placed past
// 2048 (Plume keeps no EDRAM: it only tells surfaces apart by their base).
namespace {
uint32_t g_edram_next = 2048;
}
REX_HOOK_RAW(sub_822887A8) {
  using namespace outrun::ultrawide;
  const uint32_t w = ctx.r3.u32, h = ctx.r4.u32, fmt = ctx.r5.u32, ms = ctx.r6.u32, params = ctx.r7.u32;
  const uint32_t sp = ctx.r1.u32;
  __imp__sub_822887A8(ctx, base);
  if (ctx.r3.u32 != 0 || params != 0 || !g_width) return;
  // Params on a frame of our own below the caller's: base tile, then zeros.
  const uint32_t frame = sp - 128, p = frame + 96;
  Store32(base, p, g_edram_next);
  Store32(base, p + 4, 0);
  Store32(base, p + 8, 0);
  Store32(base, p + 12, 0);
  ctx.r1.u32 = frame;
  ctx.r3.u64 = w;
  ctx.r4.u64 = h;
  ctx.r5.u64 = fmt;
  ctx.r6.u64 = ms;
  ctx.r7.u64 = p;
  __imp__sub_822887A8(ctx, base);
  ctx.r1.u32 = sp;
  if (const uint32_t surface = ctx.r3.u32) {
    uint32_t size;
    std::memcpy(&size, base + surface + 44, 4);
    const uint32_t tiles = (__builtin_bswap32(size) + 5119) / 5120;
    REXLOG_INFO("Aspect ratio: {}x{} surface placed at EDRAM tile {} ({} tiles)", w, h, g_edram_next, tiles);
    g_edram_next += tiles;
  }
}

// Camera: sub_8214EB40 turns the camera's 4:3 horizontal field of view (+164, radians) into its
// horizontal (+156) and vertical (+152) field of view and aspect (+176); with the widescreen flag
// it widens 4:3 to 16:9 at the same vertical field of view. The same rule, to the frame's aspect.
// (sub_820E0F78 then builds the projection and the frustum planes from +152 and +176.) The camera
// setup (sub_8214C0E8) writes the aspect on its own path too.
namespace {
bool WidenCamera(uint8_t* base) { return g_width != 0 && base[outrun::ultrawide::kWidescreen] != 0; }
float FrameAspect(uint8_t* base) {
  using namespace outrun::ultrawide;
  const float w = LoadF(base, kScreenW), h = LoadF(base, kScreenH);
  return h > 0.0f ? w / h : 16.0f / 9.0f;
}
}  // namespace
REX_HOOK_RAW(sub_8214EB40) {
  using namespace outrun::ultrawide;
  const uint32_t cam = ctx.r3.u32;
  __imp__sub_8214EB40(ctx, base);
  if (!WidenCamera(base)) return;
  const float a = FrameAspect(base);
  StoreF(base, cam + 156, 2.0f * std::atan(std::tan(LoadF(base, cam + 164) * 0.5f) * a * 0.75f));
  StoreF(base, cam + 176, a);
}
REX_HOOK_RAW(sub_8214C0E8) {
  using namespace outrun::ultrawide;
  const uint32_t cam = ctx.r3.u32;
  __imp__sub_8214C0E8(ctx, base);
  if (WidenCamera(base)) StoreF(base, cam + 176, FrameAspect(base));
}

// The HUD layout functions (each computes the push m from kCentredLeft and kScaleX).
#define OUTRUN_HUD_LAYOUT(fn)                       \
  REX_HOOK_RAW(fn) {                                \
    outrun::ultrawide::HudScope scope(base);        \
    __imp__##fn(ctx, base);                         \
  }
OUTRUN_HUD_LAYOUT(sub_82104698)
OUTRUN_HUD_LAYOUT(sub_82108048)
OUTRUN_HUD_LAYOUT(sub_8213D7B8)
OUTRUN_HUD_LAYOUT(sub_8213D968)
OUTRUN_HUD_LAYOUT(sub_8217AA60)
OUTRUN_HUD_LAYOUT(sub_8217B228)
OUTRUN_HUD_LAYOUT(sub_8217E5F0)
OUTRUN_HUD_LAYOUT(sub_8217EE68)
#undef OUTRUN_HUD_LAYOUT
REX_HOOK_RAW(sub_821229A8) {
  outrun::ultrawide::RealScaleScope scope(base);
  __imp__sub_821229A8(ctx, base);
}
// The sun's glare (sub_820E9E30): its strength is the sun's visible pixels (an occlusion query)
// over width x height. The sun covers the same pixels at any width (the vertical field of view is
// kept), so it is measured against a 16:9 frame of the same height, as the game sees it at 16:9;
// over the real width the glare faded in wider frames (by a quarter at 21:9, half at 32:9).
// sub_820E9E30 reads the width only there.
REX_HOOK_RAW(sub_820E9E30) {
  using namespace outrun::ultrawide;
  RealScaleScope scope(base);
  const float width = LoadF(base, kScreenW);
  if (g_width) StoreF(base, kScreenW, LoadF(base, kScreenH) * 16.0f / 9.0f);
  __imp__sub_820E9E30(ctx, base);
  if (g_width) StoreF(base, kScreenW, width);
}
