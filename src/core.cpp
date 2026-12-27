#include "core.hpp"
#include <algorithm>
#include <cstdlib>
namespace ki {
int pixel(int fp) noexcept { return fp>=0 ? fp/FP : -((-fp+FP-1)/FP); }
static int approach(int x,int t,int a) {
 return x<t?std::min(t,x+a):x>t?std::max(t,x-a):x;
}
void reset(Player& p,int x,int y,int wind) {
 p=Player{}; p.x=x*FP; p.y=y*FP; p.wind=std::clamp(wind,-1,1);
}
static bool support(const Collision& m,int x,int y) {
 return m.at(x+4,y+24)||m.at(x+12,y+24);
}
static void land(Player& p) {
 p.grounded=true; p.vy=0;
 if(p.state&0x70) { p.state|=0x80; p.recover=48; }
 else p.state=0;
}
static bool ceiling(const Collision& m,int x,int y) {
 return m.at(x+4,y-8)||m.at(x+12,y-8);
}
static bool wall(const Collision& m,int x,int y,int dir) {
 // D336/D415 use X+15 or X-1 and Y-2, then 3 more vertically
 // adjacent tile probes. Sampling every +8 selects those tiles.
 const int px=dir>0?x+15:x-1;
 for(int i=0;i<4;++i)if(m.at(px,y-2+8*i))return true;
 return false;
}
static void moveX(Player& p,const Collision& m,int dx,const Controls& c) {
 // CE95 checks wall using pre-integration position, not a swept collider.
 const int dir=dx<0?-1:1;
 if(wall(m,pixel(p.x),pixel(p.y),dir)) {
  const bool hard=dir>0?dx>=384:dx< -384;
  if(hard){
   p.state=dir>0?0x20:0x40;
   p.x-=pixel(dx)*FP; // D3A4/D487 subtract signed integer byte, keep fraction
   p.vx=p.vy=0;dx=0;
  }else if(dir>0){
   p.x-=pixel(dx)*FP;
   if(p.wind==1&&c.left)p.vx=-128;
   else p.vx=dx=0;
  }else {
   if(p.wind==-1&&c.right)p.vx=128;
   else {p.vx=-1;dx=0;} // FFFF sentinel: CEFC skips integration.
  }
 }
 // CEFC/CF00: signed high FF and velocity low FF is the stop sentinel.
 if(dx<0&&pixel(dx)==-1&&(p.vx&255)==255)dx=0;
 p.x+=dx;
 if(p.x<0){p.x=0;p.vx=0;}
 if(p.x>=m.width*FP){p.x=(m.width-1)*FP;p.vx=0;}
}
static void moveY(Player& p,const Collision& m) {
 // CF31 tests ceiling at current coordinates, only while ascending.
 // D1DF then tests floor at post-integration coordinates. Original keeps
 // subpixel Y at contact; no snap-to-grid, see D254-D282.
 const int x=pixel(p.x),y=pixel(p.y);
 if(p.vy<0){
  if(m.ceilingHazard(x+4,y-8)||m.ceilingHazard(x+12,y-8)){p.dead=true;return;}
  if(ceiling(m,x,y)){
   int old=p.vx;p.state=old>FP?0x20:old< -FP?0x40:0x10;
   p.vy=0;p.vx=old<0?-1:0;
  }else{
   p.y+=p.vy;
   if(p.y<0){p.y=0;p.vy=0;}
  }
 }else if(p.vy>0){
  p.y+=p.vy;
  const int maxY=m.maxY>=0?m.maxY:m.height-8;
  if(p.y>=maxY*FP){p.y=maxY*FP;p.vy=0;}
 }
 const int yy=pixel(p.y);
 if(m.floorHazard(x+4,yy+24)||m.floorHazard(x+12,yy+24)){p.dead=true;return;}
 if(support(m,x,yy))land(p);
 else p.grounded=false;
}
void step(Player& p,const Controls& c,const Collision& m) {
 if(p.dead)return;
 ++p.ticks;
 std::uint8_t bits=(c.jump?0x80:0)|(c.run?0x40:0)|(c.left?2:0)|(c.right?1:0);
 std::uint8_t edges=bits & ~(p.last|p.history2|p.history3);
 p.history3=p.history2;p.history2=p.last;p.last=bits;
 if(p.state&0x80) {
  --p.recover;
  if(p.recover>0 && (edges&0x80))p.recover=std::max(0,p.recover-3);
  if(p.recover>0 && (edges&0x40))p.recover=(p.recover+3)&255;
  if(p.recover<=0){p.state=0;p.recover=0;}
  return;
 }
 if(!(p.state&0x70)) {
  int cap=c.run?768:256, accel=c.run?16:8;
  if(c.right)p.vx=approach(p.vx,cap,accel);
  else if(c.left)p.vx=approach(p.vx,-cap,accel);
  else p.vx=approach(p.vx,0,4);
  if(p.vx>0)p.facing=1;else if(p.vx<0)p.facing=-1;
  if(c.jump && (p.state==0||p.wing)) {
   if(p.state==0 && p.vy==0)p.vy=-128;
   else p.vy=std::max(-384,p.vy-8);
  } else if(p.state==0) p.state=1;
  else p.vy=std::min(256,p.vy+8);
 } else {
  // CC0B-CC37 in wind gives effective horizontal drift of half a pixel;
  // ordinary impact ignores horizontal controls until landing.
  // CC0B-CC37 clears both VX bytes when wind is nonzero, before CE95.
  // Without wind, retain the original FFFF ceiling-impact stop sentinel.
  if(p.wind!=0)p.vx=0;
  p.vy=std::min(256,p.vy+8);
 }
 int dx=p.vx + (p.grounded?0:p.wind*128);
 moveX(p,m,dx,c);
 if(!p.dead)moveY(p,m);
}
} // namespace ki

