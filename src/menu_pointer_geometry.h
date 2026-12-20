#pragma once
#include <algorithm>
#include <optional>
namespace outrun::pointer {
struct Point {float x,y;};
// Window pixels per 1280x720 menu canvas unit, as the menus are drawn. The game frame (frameWidth x 720;
// 0 = the game's own 1280x720 or 1024x768) is fitted into the window, and with another frame the native
// renderer puts the menus in the frame's largest centred 16:9 area (ultrawide.cpp, native_gpu.cpp
// ultrawide_menu). Equal to min(width/1280, height/720) whenever the window has the frame's shape; it
// differs when it does not (21:9 picked on a 16:9 screen, a resized window).
inline float CanvasScale(float width,float height,bool fourByThree=false,unsigned frameWidth=0) {
  if(fourByThree || !frameWidth)return std::min(width/(fourByThree?960.f:1280.f),height/720.f);
  const float aspect=float(frameWidth)/720.f;
  return aspect>=16.f/9.f ? std::min(height,width/aspect)/720.f : std::min(width,height*aspect)/1280.f;
}
// Top of the first 48-line row of the shared native Options popup (the row editor), in canvas lines,
// for the number of rows it shows. The game places the popup itself and its origin does not follow
// one rule of the row count: measured from guest shots of every pane that uses it (19-20 Dec 2026:
// row bar centres, minus half a row). 2 = Audio, 6 = Graphics, 7 = main Settings, 8 = pause
// Settings, 9 = Display. The old 264 - 16 x rows fitted 2 and 9 but was 17-23 lines low for 6 and 7,
// so the top third of a row hovered the row above (play test, 20 Dec). Other counts: that rule.
inline int OptionsPopupFirstTop(int shown) {
  switch(shown) {
    case 2: return 225;
    case 6: return 145;
    case 7: return 135;
    case 8: return 131;
    case 9: return 111;
    default: return 264-16*shown;
  }
}
inline std::optional<Point> ToCanvas(float x,float y,float width,float height,bool fourByThree=false,unsigned frameWidth=0) {
  if(width<=0 || height<=0)return {};
  const auto scale=CanvasScale(width,height,fourByThree,frameWidth);
  Point point{(x-(width-1280.f*scale)/2)/scale,(y-(height-720.f*scale)/2)/scale};
  if(point.x<(fourByThree?160:0) || point.y<0 || point.x>=(fourByThree?1120:1280) || point.y>=720)return {};
  return point;
}
}
