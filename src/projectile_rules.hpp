#pragma once
// Narrow E9BF/EB51/EB71 projectile rules, independently testable.
// Input positions are 8.8 fixed point; probe and collision callbacks use pixels.
// No CPU emulation. The caller supplies actual scroll mode and occupied slots.
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

namespace ki::projectile_rules {
constexpr int FP=256;
enum class ScrollMode { Left, Middle, Right };
enum class Outcome { Kept, Hit, BarrierConsumed, Removed };
struct Actor { int x=0,y=0,state=0; };
struct Shot { int attack=0,x=0,y=0,vx=0,vy=0; };
constexpr int pixel(int v) noexcept { return v>=0?v/FP:-((-v+FP-1)/FP); }
constexpr std::pair<int,int> probeOffset(int attack) noexcept {
 return attack==2?std::pair<int,int>{0,-8}:attack==3?std::pair<int,int>{0,8}:
        (attack&1)?std::pair<int,int>{-1,0}:std::pair<int,int>{15,0};
}
constexpr int hitbox(int attack) noexcept {
 constexpr int rect[8]={4,6,8,10,12,12,12,12};
 return attack>=0&&attack<8?rect[attack]:-1;
}
constexpr bool gateX(int x,int playerTile,ScrollMode mode) noexcept {
 if(mode==ScrollMode::Left)return x>=0&&x<320;
 if(mode==ScrollMode::Right)return x>=704&&x<1024;
 const int delta=x>=0?x/8-playerTile:-1-playerTile;
 return x>=0&&x<1024&&delta>=-22&&delta<22;
}
constexpr bool shouldCull(int attack,int shotX,int playerX,ScrollMode mode) noexcept {
 if(attack<0||attack>7)return true;
 if(attack==2||attack==3)return false; // EA12 FF: vertical shot skips E5AF.
 if(gateX(shotX,playerX/8,mode))return false;
 // E69D returns 1 when player is to left of projectile, 0 otherwise.
 const int playerOnLeft=playerX<shotX?1:0;
 const int expected=(attack&1)?0:1;
 return playerOnLeft==expected;
}
// E9BF order: hitbox, rendering (caller), EB51 directional probe,
// Time Stop, EA57 fixed point move, E5AF/E69D conditional horizontal erase.
// The callback is the original-relative collision predicate; no invented rect.
template<class Solid,class Collision>
Outcome update(Shot& s,const Actor& p,bool freeze,bool barrier,
               bool useCulling,ScrollMode mode,Solid&& solid,
               Collision&& collision,bool bypassProbe=false) {
 if(s.attack<0||s.attack>7)return Outcome::Removed;
 const int x=pixel(s.x),y=pixel(s.y);
 if(collision(hitbox(s.attack),x-p.x,y-p.y,p.state))
  return barrier?Outcome::BarrierConsumed:Outcome::Hit;
 const auto [dx,dy]=probeOffset(s.attack);
 if(!bypassProbe&&solid(x+dx,y+dy))return Outcome::Removed;
 if(freeze)return Outcome::Kept;
 s.x+=s.vx;s.y+=s.vy;
 if(useCulling&&shouldCull(s.attack,pixel(s.x),p.x,mode))return Outcome::Removed;
 return Outcome::Kept;
}
// EB71/EB9F: choose two free entity slots descending from 63, stopping
// before owner (not necessarily contiguous). Main gets type4, upper companion
// type1. The caller must supply actual occupied slots, including temporarily
// unavailable type2 entries and static objects. This helper cannot infer
// their lifetimes. Retained subpixels belong to the main slot, not emitter.
struct SlotPair { int main=-1,companion=-1; };
class SlotPool {
 std::array<std::uint8_t,64> fx_{},fy_{};
 std::uint64_t active_=0;
 static constexpr std::uint64_t bit(int slot){return std::uint64_t(1)<<slot;}
public:
 void reset(){fx_.fill(0);fy_.fill(0);active_=0;}
 std::optional<SlotPair> allocate(int owner,std::uint64_t occupied) {
  const auto mask=active_|occupied;
  int high=-1,low=-1;
  for(int i=63;i>owner&&i>=0;--i)if(!(mask&bit(i))){
   if(high<0)high=i;else {low=i;break;}
  }
  if(low<0)return std::nullopt;
  active_|=bit(low)|bit(high);
  return SlotPair{low,high};
 }
 std::pair<int,int> initialPosition(SlotPair s,int integerX,int integerY)const {
  return {integerX*FP+fx_[s.main],integerY*FP+fy_[s.main]};
 }
 void retain(SlotPair s,int xFP,int yFP) {
  fx_[s.main]=static_cast<std::uint8_t>(xFP);
  fy_[s.main]=static_cast<std::uint8_t>(yFP);
 }
 void retire(SlotPair s,int xFP,int yFP) {
  retain(s,xFP,yFP);active_&=~(bit(s.main)|bit(s.companion));
 }
 std::uint64_t active()const{return active_;}
 const auto& xFractions()const{return fx_;}
 const auto& yFractions()const{return fy_;}
};
}
