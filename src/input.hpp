#pragma once
#include "core.hpp"
#include <cstdint>
namespace ki {
// XInput bit layout, kept in platform-independent mapping for deterministic tests.
namespace pad {
constexpr std::uint16_t Up=0x0001,Down=0x0002,Left=0x0004,Right=0x0008;
constexpr std::uint16_t Start=0x0010,Back=0x0020,A=0x1000,B=0x2000,X=0x4000;
constexpr int Deadzone=7849; // XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE
}
struct PadSample {
 bool connected=false;
 unsigned slot=0;
 std::uint16_t buttons=0;
 int lx=0,ly=0;
};
struct PadInput {
 Controls motion{};
 bool startHeld=false,backHeld=false;
 bool startPressed=false,backPressed=false,aPressed=false,upPressed=false,downPressed=false,anyPressed=false;
};
// D-pad wins over analog on each axis, simultaneous opposing directions cancel.
// New connection or changed controller slot establishes baseline without artificial UI edges.
class PadMapper {
 bool had_=false;
 unsigned slot_=0;
 std::uint16_t last_=0;
 int lastX_=0,lastY_=0;
 static int axis(bool neg,bool pos,int analog){
  if(neg||pos)return int(pos)-int(neg);
  return analog>pad::Deadzone?1:analog < -pad::Deadzone?-1:0;
 }
 public:
 void reset(){had_=false;last_=0;lastX_=lastY_=0;}
 PadInput update(const PadSample& p){
  PadInput out{};
  if(!p.connected){reset();return out;}
  const auto b=p.buttons;
  const int x=axis(b&pad::Left,b&pad::Right,p.lx);
  const int y=axis(b&pad::Down,b&pad::Up,p.ly);
  out.motion={x<0,x>0,(b&pad::A)!=0,(b&(pad::B|pad::X))!=0};
  out.startHeld=(b&pad::Start)!=0;out.backHeld=(b&pad::Back)!=0;
  if(had_&&slot_==p.slot){
   const auto rising=static_cast<std::uint16_t>(b&~last_);
   out.startPressed=(rising&pad::Start)!=0;out.backPressed=(rising&pad::Back)!=0;out.aPressed=(rising&pad::A)!=0;
   out.upPressed=y>0&&lastY_<=0;out.downPressed=y<0&&lastY_>=0;
   out.anyPressed=rising!=0||(x!=0&&x!=lastX_)||out.upPressed||out.downPressed;
  }
  had_=true;slot_=p.slot;last_=b;lastX_=x;lastY_=y;
  return out;
 }
};
inline Controls mergeControls(const Controls& keyboard,const Controls& controller){
 const bool left=keyboard.left||controller.left,right=keyboard.right||controller.right;
 return {left&&!right,right&&!left,keyboard.jump||controller.jump,keyboard.run||controller.run};
}
} // namespace ki

