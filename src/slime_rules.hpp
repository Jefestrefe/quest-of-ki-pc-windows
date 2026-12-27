#pragma once
#include <cstdint>
namespace ki::slime_rules {
constexpr int FP=256;
constexpr int cooldown(int subtype){return subtype==0?64:subtype==3?16:32;}
inline int subtype(int originalType){return originalType==6?0:originalType-0x1a;}
// A2D7 uses timer low nibble for Y and offset table for X.
inline void jump(int state,int timer,int& xFP,int& yFP){
 constexpr int dy[16]={0,-2,-2,-2,-2,-1,-1,0,0,1,1,2,2,2,2,0};
 constexpr int dx[16]={0,0,1,1,1,2,2,2,2,2,2,1,1,1,0,0};
 const int offset=state==2?0:state==3?32:state==4?16:48;
 xFP+=(((timer+offset)&32)?-1:1)*dx[(timer+offset)&15]*FP;
 yFP+=dy[timer&15]*FP;
}
// Call only after E5A9 gate and previous-pose E3F5 contact.
// No RNG advance while sleeping, frozen or in an inactive gate.
// State and timer are ORIGINAL semantics (state0 cooldown counts DOWN,
// state1 prep counts DOWN, state2..5 jump counts UP).
template<class RandomByte,class Launch> inline void step(int subtype,int& state,int& timer,int& xFP,int& yFP,bool sleep,bool freeze,int playerX,RandomByte&& randomByte,Launch&& launch){
 if(freeze)return;
 auto reset=[&](){state=0;timer=cooldown(subtype);};
 if(state==0){if(timer){--timer;return;}state=1;timer=32;}
 if(state==1){
  timer=(timer-1)&255;
  if(timer)return;
  if(sleep){reset();return;}
  int r=randomByte()&255;
  if(r&128){state=subtype==0?2+(r&3):4+(r&1);timer=0;}
  else{
   if(subtype==1)launch(playerX<xFP/FP?1:0,0,0);
   else if(subtype==2)launch(2,8,0);
   reset();return;
  }
 }
 if(state>=2&&state<=5){
  timer=(timer+1)&255;
  if(timer==64){reset();return;}
  jump(state,timer,xFP,yFP);
 }
}
}
