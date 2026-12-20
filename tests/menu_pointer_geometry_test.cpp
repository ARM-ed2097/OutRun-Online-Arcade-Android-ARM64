#include "menu_pointer_geometry.h"
#include <cmath>
#include <iostream>
#include <utility>
int main(){
 using outrun::pointer::ToCanvas;
 for(const auto scale:{1.f,1.5f,2.f,3.f}) {
  auto p=ToCanvas(550*scale,535*scale,1280*scale,720*scale);
  if(!p || std::abs(p->x-550)>0.01 || std::abs(p->y-535)>0.01)return 1;
 }
 auto wide=ToCanvas(1540,1070,3440,1440);
 if(!wide || std::abs(wide->x-550)>0.01 || std::abs(wide->y-535)>0.01)return 2;
 if(ToCanvas(100,700,3440,1440) || ToCanvas(200,80,1280,1000) || ToCanvas(0,0,0,720))return 3;
 for(const auto scale:{1.f,1.5f,2.f,3.f}) {
   auto p=ToCanvas(416*scale,(535*768.f/720)*scale,1024*scale,768*scale,true);
   if(!p || std::abs(p->x-550)>.01 || std::abs(p->y-535)>.01)return 4;
 }
 auto p=ToCanvas(825,802.5f,1920,1080,true);
 if(!p || std::abs(p->x-550)>.01 || std::abs(p->y-535)>.01)return 5;
 if(ToCanvas(100,500,1920,1080,true) || ToCanvas(1800,500,1920,1080,true))return 6;
 // Frames of another shape (ultrawide.cpp): the menus sit in the frame's centred 16:9 area.
 auto near=[](std::optional<outrun::pointer::Point> q,float x,float y){return q && std::abs(q->x-x)<.01 && std::abs(q->y-y)<.01;};
 if(!near(ToCanvas(770,535,1720,720,false,1720),550,535))return 7;  // 21:9 window, 21:9 frame: as before
 {
  const float s=1280.f/1720.f;  // 21:9 frame letterboxed in a 16:9 window
  if(!near(ToCanvas(640+(550-640)*s,360+(535-360)*s,1280,720,false,1720),550,535))return 8;
  if(ToCanvas(640,360+(700-360)*1.f,1280,720,false,1720))return 9;  // in the bar under the picture
 }
 {
  const float s=1152.f/1280.f;  // 16:10 frame pillarboxed in a 16:9 window
  if(!near(ToCanvas(640+(550-640)*s,360+(535-360)*s,1280,720,false,1152),550,535))return 10;
 }
 for(const auto [w,h]:{std::pair{1280.f,720.f},std::pair{3440.f,1440.f},std::pair{1280.f,1000.f}})
  if(outrun::pointer::CanvasScale(w,h)!=std::min(w/1280.f,h/720.f))return 11;
 {
  // Options popup rows (measured bar centres: Graphics 169, main Settings 159, Display 135, Audio 249,
  // pause Settings 155): each row centre must hit its own row.
  using outrun::pointer::OptionsPopupFirstTop;
  for(const auto [shown,centre]:{std::pair{6,169},std::pair{7,159},std::pair{9,135},std::pair{2,249},std::pair{8,155}})
   for(int row=0;row<shown;++row)
    for(const int dy:{-18,0,18}) {
     const int y=centre+48*row+dy;
     if((y-OptionsPopupFirstTop(shown))/48!=row)return 12;
    }
 }
 std::cout<<"PASS: 720p/1080p/1440p/4K coordinates, letterbox rejection, other frame shapes, popup rows\n";
}
