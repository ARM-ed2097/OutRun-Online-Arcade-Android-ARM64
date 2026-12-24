// OutRun - Vehicle Detail: what the renderer needs to know of it (vehicle_detail.cpp).
#pragma once

#include <cstdint>

namespace outrun::vehicle_detail {
// Pixels of the race's shadow map per pixel of the game's 1024x1024 at this Render Scale: the Render Scale itself, or more
// where Vehicle Detail makes the map cover more road. preset -1: the current setting.
uint32_t ShadowMapScale(uint32_t render_scale, int preset = -1);
}  // namespace outrun::vehicle_detail
