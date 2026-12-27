#pragma once
#include "game.hpp"
#include <array>
#include <algorithm>
#include <cstdint>
#include <cmath>

namespace ki {
// A distinct local race presentation/controller. Game remains the sole physics
// authority; neither peers nor ranking can write state to Game.
class RacePlay {
public:
 static constexpr unsigned deathDelay=232, transitionDelay=64;
 void begin(Game& game) {game.reset(1);started_=true;finished_=false;delay_=0;last_=game.state().stage;awaitContinue_=false;continues_=0;}
 bool started()const{return started_;}
 bool finished()const{return finished_;}
 bool waitingContinue()const{return awaitContinue_;}
 unsigned continues()const{return continues_;}
 unsigned delay()const{return delay_;}
 // Return true if a Game operation produced new events; false means don't read
 // cached Game::events from another simulation tick.
 bool step(Game& game,const Controls& controls,bool continuePressed) {
  using S=ProgressStage;
  if(!started_||finished_)return false;
  auto s=game.state().stage;
  if(s!=last_){last_=s;delay_=0;}
  if(s==S::Dead||s==S::GameOver){
   if(delay_<deathDelay){++delay_;return false;}
   if(s==S::Dead)return game.retry();
   awaitContinue_=true;
   if(!continuePressed)return false;
   if(!game.continueGame())return false;
   awaitContinue_=false;++continues_;return true;
  }
  if(s==S::CampaignInterlude){if(++delay_<transitionDelay)return false;return game.finishPresentation();}
  if(s==S::BonusEnding){bool r=game.finishPresentation();finished_=true;return r;}
  if(s==S::Complete){finished_=true;return false;}
  game.step(s==S::Playing?controls:Controls{});
  if(game.state().stage==S::BonusEnding)finished_=true; // crossing actual floor 100 exit is finish
  return true;
 }
private:
 bool started_=false,finished_=false,awaitContinue_=false;
 unsigned delay_=0,continues_=0;
 ProgressStage last_=ProgressStage::AwaitFloor;
};
// Display-only interpolation for remote Ki. Coordinates are integer world pixels
// on receipt; pose uses original 0..21 ROM indices; never feeds simulation.
class GhostTrack {
public:
 bool visible=false;
 int floor=0,pose=0;
 double x=0,y=0;
 void update(bool hasActiveSnapshot,int f,int px,int py,int p){
  if(!hasActiveSnapshot||f<1||f>100||p<0||p>=22){visible=false;return;}
  if(!visible||f!=floor||std::abs(px-x)>96.0||std::abs(py-y)>96.0){
   x=targetX_=fromX_=px;y=targetY_=fromY_=py;step_=4;
  }else if(targetX_!=px||targetY_!=py){
   fromX_=x;fromY_=y;targetX_=px;targetY_=py;step_=0;
  }
  visible=true;floor=f;pose=p;
  if(step_<4){++step_;double t=step_/4.0;x=fromX_+(targetX_-fromX_)*t;y=fromY_+(targetY_-fromY_)*t;}
 }
 bool showsOn(int localFloor,bool localActive)const{return visible&&localActive&&floor==localFloor;}
private:
 int step_=4;
 double targetX_=0,targetY_=0,fromX_=0,fromY_=0;
};
inline uint32_t blendGhost(uint32_t dst,uint32_t src,uint32_t tint){
  uint32_t out=0xff000000u;
  for(unsigned shift:{0u,8u,16u}){
   unsigned d=(dst>>shift)&255,s=(src>>shift)&255,t=(tint>>shift)&255;
   unsigned tinted=(s+t)/2;out|=((d+tinted*3)/4)<<shift;
  }
  return out;
}
}
