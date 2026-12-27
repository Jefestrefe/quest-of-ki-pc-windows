#include "game.hpp"
#include "retry_rules.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>
namespace ki {
namespace {
HazardClass hazard(int type){
 if(type==4)return HazardClass::Projectile;
 if(type==8||type==9||type==0x49)return HazardClass::Wisp;
 if(type==0x1E)return HazardClass::Ogre;
 if(type==0x1F)return HazardClass::Vampire;
 if(type==0x2C||type==0x2D||type==0x44||type==0x52||type==0x4C||type==0x4D)return HazardClass::OtherUnblockable;
 return HazardClass::Ordinary;
}
}
Game::Game(const RomData& rom,int floor):rom_(&rom){reset(floor);}
Game::Game(const FloorMap& fixture){install(std::make_shared<FloorMap>(fixture),true);finishTick();}
void Game::reset(int floor){
 ticks_=0;regularClears_=warpsStarted_=0;entryCheckpoint_=GameCheckpoint{};entryCheckpoint_.floor=entryCheckpoint_.targetFloor=floor;
 if(rom_)install(std::make_shared<FloorMap>(rom_->floor(floor)),true);
 else if(map_&&map_->floorNumber==floor)install(map_,true);
 else throw std::invalid_argument("fixture without selected floor");
 finishTick();
}
bool Game::pendingFloor()const noexcept{return state().stage==ProgressStage::AwaitFloor;}
void Game::install(std::shared_ptr<const FloorMap> next,bool fresh){
 map_=std::move(next);
 if(fresh)progress_.start(*map_);else progress_.loadFloor(*map_);
 ki::reset(player_,map_->spawnX,map_->spawnY,map_->wind);
 player_.grounded=map_->solidAt(map_->spawnX+4,map_->spawnY+24)||map_->solidAt(map_->spawnX+12,map_->spawnY+24);
 std::vector<EntitySpawn> spawns;
 for(const auto&e:map_->entities)if(!progress_.enemyOmitted(e.slot))spawns.push_back(e);
 // CAF6 increments a single shared index and reads bank14 CB02+index.
 // Keep the callback bound to stable ROM data so Game copies remain valid.
 // Fresh sessions (including standalone floor fixtures) start at index0;
 // normal in-session floor transitions and retries preserve the index.
 const RomData* r=rom_;
 EnemySystem::OriginalRandomTable randomTable;
 if(r)randomTable=[r](std::uint8_t i){return r->prgByte(14,(0xCB02u+i)&0x1FFFu);};
 enemies_.reset(spawns,static_cast<uint32_t>(map_->floorNumber),randomTable,!fresh);
 debugWing_=false;exitPending_=false;graphicsTicks_=0;camera();
 // Experimental host boundary: C7A5, NMI, one neutral CC02, C7A5.
 // Only actual ROM sessions use this phase; synthetic fixtures have no loader.
 if(rom_){
   const Controls neutral{};
   // DB34 floor loader starts from the left/right nametable side selected by spawn high byte bit1.
   // The last DDD1 update is retained through the first C7A5 pass.
   scrollProbe_={std::clamp(pixel(player_.x)-120,0,std::max(0,map_->widthPx-249)),
                 std::clamp(pixel(player_.y)-120,0,std::max(0,map_->heightPx-233)),
                 0,(map_->spawnX&512)?2:3};
   auto col=collision();
   const int prevX=pixel(player_.x),prevY=pixel(player_.y);
   actorPass(neutral,col,prevX,prevY);
   if(state().stage==ProgressStage::Playing&&!player_.dead)playerPass(neutral,col);
   if(state().stage==ProgressStage::Playing&&!player_.dead)actorPass(neutral,col,prevX,prevY);
 }
}
void Game::camera(){
 cameraX_=std::clamp(pixel(player_.x)-120,0,std::max(0,map_->widthPx-256));
 cameraY_=std::clamp(pixel(player_.y)-120,0,std::max(0,map_->heightPx-240));
}
Collision Game::collision() const{
 auto m=map_.get();
 return {m->widthPx,m->heightPx,[m](int x,int y){return m->solidAt(x,y);},
 [m](int x,int y){return m->lethalFloorAt(x,y);},[m](int x,int y){return m->lethalCeilingAt(x,y);},m->worldYMax};
}
void Game::finishTick(){
 events_=progress_.drainEvents();
 for(const auto&e:events_) {
  if(e.type==ProgressEventType::RegularClear)++regularClears_;
  if(e.type==ProgressEventType::WarpStarted)++warpsStarted_;
 }
}
bool Game::retry(){bool r=progress_.retry();finishTick();return r;}
bool Game::continueGame(){bool r=progress_.continueGame();finishTick();return r;}
bool Game::finishPresentation(){bool r=progress_.finishPresentation();finishTick();return r;}
bool Game::skipWarpPresentation(){
 if(state().stage!=ProgressStage::WarpPresentation)return false;
 progress_.tick(true);finishTick();return true;
}
void Game::step(const Controls& c) {
 using S=ProgressStage;
 ++ticks_;
 if(pendingFloor()){
  // observable on the frame after a success; the following update loads the map.
  if(rom_){entryCheckpoint_=boundaryCheckpoint(progress_.pendingRetry()?GameCheckpointMode::Retry:GameCheckpointMode::Floor,state().requestedFloor);--entryCheckpoint_.ticks;install(std::make_shared<FloorMap>(rom_->floor(state().requestedFloor)),false);}
  finishTick();return;
 }
 if(state().stage!=S::Playing){
  if(state().stage==S::WarpPresentation)progress_.tick();
  finishTick();return;
 }
 auto col=collision();
 if(player_.dead){finishTick();return;}
 // C47D reads $54 latched by D385/D464 during the prior motion update.
 if(exitPending_){
  exitPending_=false;
  progress_.crossDoor(true,true);finishTick();return;
 }
 // C484 floor60 completion also precedes CC02.
 if(state().floor==60&&player_.grounded&&player_.state==0&&(pixel(player_.y)&255)==0x10){
  progress_.completeSpecialFloor();finishTick();return;
 }
 const int prevX=pixel(player_.x),prevY=pixel(player_.y);
 playerPass(c,col);
 if(state().stage==S::Playing&&!player_.dead)actorPass(c,col,prevX,prevY);
 finishTick();
}
void Game::actorPass(const Controls& c,const Collision& col,int previousX,int previousY){
 // Process map slots at current host anchor.
 const int oldX=pixel(player_.x),oldY=pixel(player_.y);
 for(const auto&e:map_->entities){
  int dx=e.x-oldX,dy=e.y-oldY;
  if(e.type==0x0C&&EnemySystem::collision(0x06,dx,dy,player_.state))progress_.touchKey();
  else if(e.type==0x0D&&EnemySystem::collision(0x00,dx,dy,player_.state))progress_.touchChest(e.slot);
  else if(e.type==0x0A&&EnemySystem::collision(0x18,dx,dy,player_.state))progress_.touchDoor();
 }
 if(state().stage!=ProgressStage::Playing)return;
 auto fx=state().effects;
 EnemyEffects ef{fx.freezeTicks>0,fx.silence,fx.sleep,fx.candle,fx.ring,fx.cross,fx.orb,fx.barrier};
 EnemyInput in{};in.cameraX=cameraX_;in.cameraY=cameraY_;
 in.suppressMapProbe=rom_&&scrollProbe_.suppressed();in.exitLatched=exitPending_;
 in.hasPreviousPlayerAnchor=true;in.previousPlayerX=previousX;in.previousPlayerY=previousY;
 if(rom_)in.signedTableByte=[this](int addr){int b=rom_->prgByte(0,addr&0x1FFF);return b>=128?b-256:b;};
 enemies_.step(player_,c,col,ef,in);
 for(const auto&e:enemies_.events()){
  if(e.kind==EnemyEventKind::BarrierGranted)progress_.grantBarrier();
  else if(e.kind==EnemyEventKind::BarrierConsumed||e.kind==EnemyEventKind::Hit){
    const auto r=progress_.hit(hazard(e.type),e.type==4?-1:e.slot,e.kind==EnemyEventKind::Hit&&omitOnLethalContact(e.type));
    if(e.kind==EnemyEventKind::Hit&&r!=HitResult::Killed)player_.dead=false;
  }
 }
 }
void Game::playerPass(const Controls& c,const Collision& col){
 auto fx=state().effects;
 player_.wing=fx.wing||debugWing_;
 // Original D336/D415 only run in CC02 motion path; CC7B recovery bypasses them.
 const bool exitMotionEligible=player_.grounded&&(player_.state&0x80)==0;
 const bool recovering=(player_.state&0x80)!=0;
 ki::step(player_,c,col);
 if(player_.dead){progress_.hit(HazardClass::Spike);return;}
 camera();
 if(rom_){
  if(recovering)scrollProbe_.overrideByte=0;
  else {
    int nx=std::clamp(pixel(player_.x)-120,0,std::max(0,map_->widthPx-249));
    int ny=std::clamp(pixel(player_.y)-120,0,std::max(0,map_->heightPx-233));
    scrollProbe_.update(nx,ny,nx<scrollProbe_.x,ny<scrollProbe_.y);
  }
 }
 const int x=pixel(player_.x),y=pixel(player_.y);
 if(state().doorOpen&&exitMotionEligible&&player_.grounded){
  // Approximate D336/D415 exit tile probe; latch instead of immediately clearing.
  const int sx=player_.vx<0?x-1:x+15;
  const auto t=map_->tileAt(sx,y+22);
  exitPending_=(t==0x2C||t==0x2D);
 }
 if(!fx.freezeTicks)++graphicsTicks_;
 progress_.tick();
 if(state().stage==ProgressStage::Dead||state().stage==ProgressStage::GameOver)player_.dead=true;
}
GameCheckpoint Game::boundaryCheckpoint(GameCheckpointMode mode,int target) const{
 GameCheckpoint cp;
 cp.mode=mode;cp.floor=state().floor;cp.targetFloor=target;
 cp.lives=state().lives;cp.score=state().score;cp.extraLifeAwarded=state().extraLifeAwarded;
 cp.randomIndex=enemies_.originalRandomIndex();cp.ticks=ticks_;
 cp.regularClears=regularClears_;cp.warpsStarted=warpsStarted_;
 if(mode==GameCheckpointMode::Retry)cp.enemiesOmittedOnRetry=state().enemiesOmittedOnRetry;
 return cp;
}
GameCheckpoint Game::checkpoint() const{
 using S=ProgressStage;using M=GameCheckpointMode;
 switch(state().stage){
  case S::AwaitFloor:return boundaryCheckpoint(progress_.pendingRetry()?M::Retry:M::Floor,state().requestedFloor);
  case S::Dead:return boundaryCheckpoint(M::Retry,state().floor);
  case S::GameOver:return boundaryCheckpoint(M::GameOver,state().floor);
  case S::CampaignInterlude:return boundaryCheckpoint(M::CampaignInterlude,61);
  case S::BonusEnding:return boundaryCheckpoint(M::BonusEnding,100);
  case S::Complete:return boundaryCheckpoint(M::Complete,100);
  // Quit/reload during a room (including an unfinished warp) rolls back to
  // entry. Never persist partial score/life rewards or current item flags.
  case S::Playing:case S::WarpPresentation:return entryCheckpoint_;
 }
 return entryCheckpoint_;
}
bool Game::validCheckpoint(const GameCheckpoint& c) noexcept {
 using M=GameCheckpointMode;
 if(c.floor<1||c.floor>100||c.targetFloor<1||c.targetFloor>100||
    c.lives<0||c.lives>10000||c.score>1000000000000ULL||c.ticks>1000000000000ULL||
    c.regularClears<0||c.warpsStarted<0||std::uint64_t(c.regularClears)>c.ticks||
    std::uint64_t(c.warpsStarted)>c.ticks||c.enemiesOmittedOnRetry.size()>54||
    c.extraLifeAwarded!=(c.score>=20000))return false;
 bool seen[64]{};
 for(int slot:c.enemiesOmittedOnRetry){if(slot<10||slot>=64||seen[slot])return false;seen[slot]=true;}
 if(c.mode!=M::Retry&&!c.enemiesOmittedOnRetry.empty())return false;
 switch(c.mode){
 case M::Fresh:return c.floor==c.targetFloor&&(c.floor==1||c.floor==61)&&c.lives==3&&c.score==0&&
                      c.ticks==0&&c.randomIndex==0&&c.regularClears==0&&c.warpsStarted==0&&!c.extraLifeAwarded;
 case M::Floor:return c.lives>0&&(c.targetFloor==c.floor||c.targetFloor==c.floor+1||c.targetFloor==Progression::warpDestination(c.floor));
 case M::Retry:return c.lives>0&&c.targetFloor==c.floor;
 case M::GameOver:return c.lives==0&&c.targetFloor==c.floor;
 case M::CampaignInterlude:return c.lives>0&&c.floor==60&&c.targetFloor==61;
 case M::BonusEnding:case M::Complete:return c.lives>0&&c.floor==100&&c.targetFloor==100;
 }
 return false;
}
bool Game::restoreCheckpoint(const GameCheckpoint& cp){
 using M=GameCheckpointMode;using S=ProgressStage;
 if(!rom_||!validCheckpoint(cp))return false;
 try{
  if(cp.mode==M::Retry){
   const auto m=rom_->floor(cp.targetFloor);
   for(int slot:cp.enemiesOmittedOnRetry)
    if(std::none_of(m.entities.begin(),m.entities.end(),[&](const EntitySpawn& e){return e.slot==slot&&omitOnLethalContact(e.type);}))return false;
  }
  // Reconstruct in an isolated value; invalid/corrupt restore cannot mutate this.
  // Constructing a fresh ROM session binds the shared original random table.
  Game g(*rom_,cp.floor);
  if(cp.mode==M::Fresh){*this=std::move(g);return true;}
  g.ticks_=cp.ticks;g.regularClears_=cp.regularClears;g.warpsStarted_=cp.warpsStarted;
  if(!g.enemies_.restoreOriginalRandomIndex(cp.randomIndex))return false;
  if(cp.mode==M::Floor||cp.mode==M::Retry){
   g.progress_.restoreBoundary(S::AwaitFloor,cp.floor,cp.targetFloor,cp.lives,cp.score,
      cp.extraLifeAwarded,cp.enemiesOmittedOnRetry,cp.mode==M::Retry);
   g.events_.clear();
   // Same pending-floor branch as uninterrupted play: tick + neutral loader.
   g.step(Controls{});
  }else{
   S stage=S::GameOver;
   if(cp.mode==M::CampaignInterlude)stage=S::CampaignInterlude;
   else if(cp.mode==M::BonusEnding)stage=S::BonusEnding;
   else if(cp.mode==M::Complete)stage=S::Complete;
   g.progress_.restoreBoundary(stage,cp.floor,0,cp.lives,cp.score,cp.extraLifeAwarded,{},false);
   g.events_.clear();g.entryCheckpoint_=cp;g.player_.dead=stage==S::GameOver;
  }
  *this=std::move(g);return true;
 }catch(const std::exception&){return false;}
}
std::uint64_t Game::fingerprint()const noexcept {
 std::uint64_t h=14695981039346656037ull;
 auto mix=[&](std::uint64_t v){for(int i=0;i<8;++i){h^=(v>>(8*i))&255u;h*=1099511628211ull;}};
 const auto&p=player_;
 for(int v:{p.x,p.y,p.vx,p.vy,p.state,p.recover,p.wind,p.facing,p.grounded?1:0,p.wing?1:0,p.dead?1:0,
     int(p.last),int(p.history2),int(p.history3),debugWing_?1:0,exitPending_?1:0,cameraX_,cameraY_,regularClears_,warpsStarted_})mix(static_cast<std::uint64_t>(v));
 mix(p.ticks);mix(ticks_);mix(graphicsTicks_);
 for(int v:{scrollProbe_.x,scrollProbe_.y,scrollProbe_.pending,scrollProbe_.overrideByte})mix(v);
 const auto&s=state();
 for(int v:{int(s.stage),s.floor,s.requestedFloor,s.lives,s.remainingTime,s.clockPhase,s.keyTaken?1:0,s.doorOpen?1:0,
     s.extraLifeAwarded?1:0,s.warpTicks,s.effects.freezeTicks})mix(static_cast<std::uint64_t>(v));
 mix(s.score);
 for(bool b:{s.effects.wing,s.effects.barrier,s.effects.poison,s.effects.cross,s.effects.orb,s.effects.candle,s.effects.ring,s.effects.silence,s.effects.sleep})mix(b);
 mix(s.treasures.size());for(const auto&c:s.treasures){mix(c.slot);mix(static_cast<int>(c.reward));mix(c.opened);mix(c.gone);mix(c.animationAge);}
 mix(s.enemiesOmittedOnRetry.size());for(int slot:s.enemiesOmittedOnRetry)mix(slot);
 mix(enemies_.fingerprint());
 return h;
}
} // namespace ki

