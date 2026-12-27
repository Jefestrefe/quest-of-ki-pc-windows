#pragma once
#include <cstdint>
#include <functional>
namespace ki {
constexpr int FP=256;
constexpr double TickHz=60.0988;
struct Controls { bool left=false,right=false,jump=false,run=false; };
struct Collision {
 int width=1024,height=240;
 std::function<bool(int,int)> solid, lethalFloor, lethalCeiling;
 int maxY=-1; // original vertical camera bound, when supplied
 bool at(int x,int y) const { return x<0||x>=width||y<0||y>=height || (solid&&solid(x,y)); }
 bool floorHazard(int x,int y) const { return lethalFloor&&lethalFloor(x,y); }
 bool ceilingHazard(int x,int y) const { return lethalCeiling&&lethalCeiling(x,y); }
};
struct Player {
 int x=0,y=0; // world anchor, signed 1/256-pixel fixed point
 int vx=0,vy=0; // signed 8.8 fixed point per simulation tick
 int state=0; // 0 = held/normal, 1 = released, 0x10/20/40 impact, high bit ground recovery
 int recover=0, wind=0; // wind direction -1/0/+1
 bool grounded=false,wing=false,dead=false;
 int facing=1;
 std::uint8_t last=0,history2=0,history3=0;
 std::uint64_t ticks=0;
};
int pixel(int fp) noexcept;
void reset(Player& p,int worldX,int worldY,int wind=0);
void step(Player& p,const Controls& c,const Collision& map);
} // namespace ki

