#pragma once
#include <algorithm>
namespace ki::projectile_oam {
struct Point { int x=0,y=239; };
constexpr int signedDelta(int a,int b) noexcept {return ((a-b+128)&255)-128;}
// C81B/C829/C83F/C858 + C87E/C8BE/C8CF. Original map width=1024.
// Height is decoded room height (original maxY + 8).
inline Point project(int x,int y,int px,int py,int width,int height) {
 const int maxX=std::max(0,width-249),maxY=std::max(0,height-233);
 const int sx=std::clamp(px-120,0,maxX),sy=std::clamp(py-120,0,maxY);
 int ox,oy;
 if(sx==0){if(x<0||x>=248)return {};ox=x+8;}
 else if(sx==maxX){if(x<width-256||x>=width)return {};ox=(x-(width-256)+1)&255;}
 else {int dx=x-px;if(dx<-127||dx>128)return {};ox=(dx+128)&255;}
 if(sy==0){if(y<0||y>=256)return {};oy=(y-1)&255;}
 else if(sy==maxY){if(y<sy||y>height-8)return {};oy=(y-sy-1)&255;}
 else {int dy=y-py;if(dy<-119||dy>119)return {};oy=dy+119;}
 return {ox,oy};
}
template<class Rect> inline bool contact(int index,int qx,int qy,int prevX,int prevY,int currentX,int currentY,int width,int height,int playerState,bool born,Rect&& rect) {
 // Allocated slots have hidden OAM until the first C81B render.
 if(born)return false;
 const auto q=project(qx,qy,prevX,prevY,width,height);
 const auto p=project(currentX,currentY,currentX,currentY,width,height);
 if(q.y==239)return false;
 return rect(index,signedDelta(q.x,p.x),signedDelta(q.y,p.y),playerState);
}
}
