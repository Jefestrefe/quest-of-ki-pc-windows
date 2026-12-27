#pragma once
#include <algorithm>
namespace ki {
// DDD1–DE77 nametable update arbitration, independent of graphics backend.
// This tracks only the collision-probe suppression byte $0174; no PPU emulation.
struct ScrollProbe {
 int x=0,y=0,pending=0,overrideByte=0;
 void update(int newX,int newY,bool left,bool up) noexcept {
  overrideByte=0;
  if((y^newY)&8){pending|=up?8:4;overrideByte=pending;}
  if((x^newX)&8){pending|=left?2:1;overrideByte=pending;}
  x=newX;y=newY;
  if(pending){
    pending=(pending&12)?(pending&3):(pending&12);
    ++overrideByte;
  }
 }
 bool suppressed() const noexcept {return overrideByte!=0;}
};
} // namespace ki
