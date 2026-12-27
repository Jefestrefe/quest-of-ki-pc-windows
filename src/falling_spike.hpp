#pragma once
#include <cstdint>
namespace ki::falling_spike {
constexpr int FP=256;
inline bool below(int enemyX,int enemyY,int previousPlayerX,int previousPlayerY){
 const int dx=enemyX-previousPlayerX,dy=enemyY-previousPlayerY;
 return dx>=-39&&dx<=34&&dy>=-80&&dy<0;
}
// B928: both arithmetic writes address the LOW Y byte. The second ADC
// adds only carry from low+4, not to the high byte. Preserve fractional byte.
inline int fallingY(int yFP){
 const auto y=static_cast<std::uint16_t>(yFP/FP);
 const unsigned low=y&255u;
 const unsigned sum=low+4u;
 const auto next=static_cast<std::uint16_t>((y&0xff00u)|((sum+(sum>255u))&255u));
 return static_cast<int>(next)*FP+(yFP&255);
}
template<class SolidProbe> inline void fall(int xFP,int& yFP,int& timer,int& state,bool /*scrollOverride*/,SolidProbe solid){
 if(state!=1)return;
 timer=(timer+1)&255;
 yFP=fallingY(yFP);
 // E1B7 jumps directly to E227, bypassing E220 scroll override.
 // B947 lands on solid x+8,y+12 regardless of $0174.
 if((timer&7)==0&&solid(xFP/FP+8,yFP/FP+12)){
   state=2;yFP=(yFP+FP)&0xffffff;
 }
}
}
