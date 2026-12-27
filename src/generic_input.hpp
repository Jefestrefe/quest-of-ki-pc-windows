#pragma once
#include "input.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <istream>
#include <ostream>
#include <map>
#include <optional>
#include <limits>
#include <string>
#include <utility>
namespace ki {
struct RawPad {
 bool connected=false;
 unsigned slot=4;
 std::uint32_t product=0; // VID low 16, PID high 16 (DirectInput product GUID)
 std::array<int,8> axes{}; // normalized from physical property ranges
 std::array<bool,8> axisPresent{};
 std::array<unsigned,4> hats{0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu};
 std::array<bool,128> buttons{};
};
enum class BindingKind { None,Auto,Button,AxisPositive,AxisNegative,HatUp,HatDown,HatLeft,HatRight };
struct Binding {
 BindingKind kind=BindingKind::None;int index=0;
 bool operator==(const Binding& b) const{return kind==b.kind&&index==b.index;}
};
enum Action { Jump,Run,RunAlt,Start,Select,Left,Right,Up,Down,ActionCount };
struct GenericProfile {
 std::array<Binding,ActionCount> bindings{};
 std::array<int,8> centers{};
 int deadzone=pad::Deadzone;
};
inline GenericProfile defaultProfile(std::uint32_t product) {
 GenericProfile p;
 auto button=[&](Action a,int index){p.bindings[a]={BindingKind::Button,index};};
 unsigned vid=product&0xffff,pid=product>>16;
 // Ordinary HID/DirectInput layouts; actual driver and transport can differ.
 // F4 lets the player override without a driver or third-party mapping layer.
 if(vid==0x054c&&(pid==0x05c4||pid==0x09cc||pid==0x0ba0||pid==0x0ce6||pid==0x0df2)){
  button(Jump,1);button(Run,0);button(RunAlt,2);button(Start,9);button(Select,8);
 }else if(vid==0x057e&&pid==0x2009){
  button(Jump,1);button(Run,0);button(RunAlt,2);button(Start,9);button(Select,8);
 }else{
  button(Jump,0);button(Run,1);button(RunAlt,2);button(Start,7);button(Select,6);
 }
 for(Action a:{Left,Right,Up,Down})p.bindings[a]={BindingKind::Auto,0};
 return p;
}
inline int normalizedAxis(int value,int center){
 int delta=std::clamp(value,-32768,32767)-std::clamp(center,-32768,32767);
 const int span=delta>=0?32767-center:center+32768;
 return std::clamp(int(static_cast<long long>(delta)*32767/std::max(1,span)),-32768,32767);
}
inline unsigned povBits(unsigned v){
 if((v&0xffffu)==0xffffu||v>=36000u)return 0;
 switch(((v+2250u)/4500u)%8u){
 case 0:return pad::Up;case 1:return pad::Up|pad::Right;case 2:return pad::Right;
 case 3:return pad::Down|pad::Right;case 4:return pad::Down;case 5:return pad::Down|pad::Left;
 case 6:return pad::Left;case 7:return pad::Up|pad::Left;default:return 0;
 }
}
inline bool bindingValid(const Binding& b){
 switch(b.kind){
 case BindingKind::None:case BindingKind::Auto:return b.index==0;
 case BindingKind::Button:return b.index>=0&&b.index<128;
 case BindingKind::AxisPositive:case BindingKind::AxisNegative:return b.index>=0&&b.index<8;
 case BindingKind::HatUp:case BindingKind::HatDown:case BindingKind::HatLeft:case BindingKind::HatRight:return b.index>=0&&b.index<4;
 default:return false;
 }
}
inline unsigned bindingPov(BindingKind k){
 switch(k){case BindingKind::HatUp:return pad::Up;case BindingKind::HatDown:return pad::Down;
 case BindingKind::HatLeft:return pad::Left;case BindingKind::HatRight:return pad::Right;default:return 0;}
}
inline bool bound(const RawPad& r,const GenericProfile& p,const Binding& b){
 if(!bindingValid(b))return false;
 if(b.kind==BindingKind::Button)return r.buttons[b.index];
 if(b.kind==BindingKind::AxisPositive||b.kind==BindingKind::AxisNegative){
  if(!r.axisPresent[b.index])return false;
  int v=normalizedAxis(r.axes[b.index],p.centers[b.index]),dz=std::clamp(p.deadzone,1000,30000);
  return b.kind==BindingKind::AxisPositive?v>dz:v < -dz;
 }
 if(auto flag=bindingPov(b.kind))return (povBits(r.hats[b.index])&flag)!=0;
 return false;
}
inline PadSample mapGeneric(const RawPad& r,const GenericProfile& p){
 if(!r.connected)return {};
 int x=r.axisPresent[0]?normalizedAxis(r.axes[0],p.centers[0]):0;
 int y=r.axisPresent[1]?normalizedAxis(r.axes[1],p.centers[1]):0;
 unsigned hat=povBits(r.hats[0]);
 // Hat has priority on each axis; typical DirectInput Y increases downward.
 int dz=std::clamp(p.deadzone,1000,30000);
 auto autoDir=[&](Action a){
  if(a==Left||a==Right){if(hat&(pad::Left|pad::Right))return (hat&(a==Left?pad::Left:pad::Right))!=0;return a==Left?x < -dz:x>dz;}
  if(hat&(pad::Up|pad::Down))return (hat&(a==Up?pad::Up:pad::Down))!=0;
  return a==Up?y < -dz:y>dz;
 };
 auto on=[&](Action a){auto b=p.bindings[a];return b.kind==BindingKind::Auto?autoDir(a):bound(r,p,b);};
 std::uint16_t b=0;
 if(on(Jump))b|=pad::A;
 if(on(Run)||on(RunAlt))b|=pad::X;
 if(on(Start))b|=pad::Start;
 if(on(Select))b|=pad::Back;
 if(on(Left))b|=pad::Left;
 if(on(Right))b|=pad::Right;
 if(on(Up))b|=pad::Up;
 if(on(Down))b|=pad::Down;
 // Directions are already digital with calibrated deadzone. PadMapper cancels opposite bits.
 return {true,r.slot,b,0,0};
}
inline std::optional<Binding> captureBinding(const RawPad& r,const GenericProfile& p){
 if(!r.connected)return std::nullopt;
 for(int i=0;i<128;++i)if(r.buttons[i])return Binding{BindingKind::Button,i};
 for(int i=0;i<4;++i){
  unsigned h=povBits(r.hats[i]);
  if(h==pad::Up)return Binding{BindingKind::HatUp,i};
  if(h==pad::Down)return Binding{BindingKind::HatDown,i};
  if(h==pad::Left)return Binding{BindingKind::HatLeft,i};
  if(h==pad::Right)return Binding{BindingKind::HatRight,i};
  if(h)return Binding{BindingKind::None,0}; // diagonal is ambiguous, not neutral
 }
 int best=0,idx=-1;
 for(int i=0;i<8;++i)if(r.axisPresent[i]){
  int v=normalizedAxis(r.axes[i],p.centers[i]);if(std::abs(v)>std::abs(best)){best=v;idx=i;}
 }
 if(idx>=0&&std::abs(best)>=16000)return Binding{best>0?BindingKind::AxisPositive:BindingKind::AxisNegative,idx};
 return std::nullopt;
}
struct RemapSession {
 GenericProfile profile{};
 int step=-1; // -1 neutral calibration; 0..8 action capture; 9 complete
 bool armed=false,duplicate=false;
 std::array<bool,ActionCount> changed{};
 void begin(GenericProfile p){profile=p;step=-1;armed=duplicate=false;changed.fill(false);}
 void skip(const RawPad& r){
  if(!r.connected||step>=ActionCount)return;
  if(step<0){for(int i=0;i<8;++i)if(r.axisPresent[i])profile.centers[i]=std::clamp(r.axes[i],-32768,32767);}
  // Keep the default binding, including Auto for directions.
  ++step;armed=duplicate=false;
 }
 bool update(const RawPad& r){
  if(!r.connected||step<0||step>=ActionCount)return false;
  auto b=captureBinding(r,profile);
  if(!b){armed=true;duplicate=false;return false;}
  if(!armed||b->kind==BindingKind::None)return false;
  for(int i=0;i<step;++i)if(changed[i]&&profile.bindings[i]==*b){duplicate=true;armed=false;return false;}
  profile.bindings[step]=*b;changed[step]=true;++step;armed=duplicate=false;return true;
 }
 bool complete()const{return step>=ActionCount;}
};
inline bool validProfile(const GenericProfile& p){
 if(p.deadzone<1000||p.deadzone>30000)return false;
 for(int i=0;i<ActionCount;++i){
  if(!bindingValid(p.bindings[i]))return false;
  if(i<Left&&p.bindings[i].kind==BindingKind::Auto)return false;
 }
 for(int v:p.centers)if(v < -32768||v>32767)return false;
 return true;
}
using Profiles=std::map<std::uint32_t,GenericProfile>;
inline bool loadProfiles(std::istream& in,Profiles& out){
 std::string magic;unsigned count=0;if(!(in>>magic>>count)||magic!="KI_PAD_V1"||count>128)return false;
 Profiles p;
 for(unsigned i=0;i<count;++i){
  std::uint64_t id=0;GenericProfile f;
  if(!(in>>id>>f.deadzone)||id>std::numeric_limits<std::uint32_t>::max())return false;
  for(auto& v:f.centers)if(!(in>>v))return false;
  for(auto& b:f.bindings){int k;if(!(in>>k>>b.index)||k<0||k>8)return false;b.kind=static_cast<BindingKind>(k);}
  if(!validProfile(f)||p.count(static_cast<std::uint32_t>(id)))return false;
  p[static_cast<std::uint32_t>(id)]=f;
 }
 out=std::move(p);return true;
}
inline void writeProfiles(std::ostream& out,const Profiles& p){
 out<<"KI_PAD_V1 "<<p.size()<<"\n";
 for(const auto& e:p){out<<e.first<<' '<<e.second.deadzone;for(int c:e.second.centers)out<<' '<<c;
  for(auto b:e.second.bindings){out<<' '<<int(b.kind)<<' '<<b.index;}
  out<<'\n';}
}
}

