#pragma once
#include "game.hpp"
#include <array>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <sstream>
namespace ki {
// Local, opt-in, bounded client-side diagnostic. Never changes game or network.
// Pixels recorded mean at least one opaque source pixel wrote to last composed
// frame, not a promise it remained unobscured after later sprite composition.
class DeathDiagnostic {
public:
 static constexpr unsigned maxRows=128;
 bool enabled()const noexcept{return enabled_;}
 bool pending()const noexcept{return !pending_.empty();}
 unsigned rows()const noexcept{return rows_;}
 void path(std::filesystem::path p){path_=std::move(p);}
 bool toggle() noexcept {
   if(enabled_){enabled_=false;return false;}
   if(path_.empty()||rows_>=maxRows)return false;
   enabled_=true;flushPending();return enabled_;
 }
 void startFrame(const Game& g) noexcept {
   drawFloor_=g.state().floor;drawTick_=g.tick();actorPixels_.fill(0);projectilePixels_.fill(0);
 }
 void noteActor(int slot,bool wrote) noexcept {if(slot>=0&&slot<256&&wrote)actorPixels_[slot]=1;}
 void noteProjectile(int owner,bool wrote) noexcept {if(owner>=0&&owner<256&&wrote)projectilePixels_[owner]=1;}
 void observe(const Game& g) noexcept {
   try {
    for(const auto& e:g.events()){
     if(e.type==ProgressEventType::FloorStarted){
      if(lastFloor_==g.state().floor)++retryCount_;else retryCount_=0;
      lastFloor_=g.state().floor;drawFloor_=-1;
     }
     if(e.type!=ProgressEventType::PlayerDied)continue;
     if(rows_>=maxRows){enabled_=false;pending_.clear();break;}
     int slot=e.detail,owner=-1,attack=-1,type=-1,active=-1,visible=-1,x=-1,y=-1;
     const bool projectile=e.value==int(HazardClass::Projectile);
     if(projectile){
      // Game intentionally omits projectile owner from progress event.
      // Recover it only if the enemy subsystem emitted a unique projectile hit.
      int hits=0;for(const auto& h:g.enemies().events())if(h.kind==EnemyEventKind::Hit&&h.type==4){owner=h.slot;attack=h.attack;++hits;}
      if(hits!=1){owner=-1;attack=-1;}
     }else owner=slot;
     for(const auto& a:g.enemies().entities())if(a.slot==owner){type=a.type;active=a.active;visible=a.visible;x=pixel(a.x);y=pixel(a.y);break;}
     if(type<0&&owner>=0)for(const auto& a:g.map().entities)if(a.slot==owner){type=a.type;break;}
     bool validDraw=drawFloor_==g.state().floor&&drawTick_<=g.tick()&&owner>=0&&owner<256;
     int drawn=validDraw?actorPixels_[owner]:-1,shotDrawn=validDraw&&projectile?projectilePixels_[owner]:-1;
     int omitted=owner>=0?int(std::find(g.state().enemiesOmittedOnRetry.begin(),g.state().enemiesOmittedOnRetry.end(),owner)!=g.state().enemiesOmittedOnRetry.end()):-1;
     std::ostringstream f;
     const char* causes[]={"ordinary","projectile","wisp","ogre","vampire","spike","other_unblockable_or_timeout"};
     const auto& st=g.state();
     f<<st.floor<<','<<g.tick()<<','<<retryCount_<<','<<st.lives<<','<<(e.value>=0&&e.value<7?causes[e.value]:"unknown")<<','<<slot<<','<<owner<<','<<type<<','<<attack<<','<<active<<','<<visible<<','<<st.effects.candle<<','<<omitted<<','<<x<<','<<y<<','<<g.cameraX()<<','<<g.cameraY()<<',';
     if(validDraw)f<<drawTick_;else f<<-1;
     f<<','<<drawn<<','<<shotDrawn<<'\n';
     pending_=f.str();flushPending();
    }
   } catch(...){enabled_=false;} // diagnostics must never interrupt a game
 }
private:
 void flushPending() noexcept {
  if(!enabled_||pending_.empty())return;
  try{
   if(rows_>=maxRows||path_.empty()){enabled_=false;return;}
   const bool first=rows_==0;
   if(first&&std::filesystem::exists(path_)){enabled_=false;return;}
   std::ofstream f(path_,std::ios::app);if(!f){enabled_=false;return;}
   if(first)f<<"floor,tick,reentries_observed,lives,hazard,event_slot,actor_or_projectile_owner,actor_type,attack,active_after,visible_after,candle,omitted_on_retry,actor_x,actor_y,camera_x,camera_y,draw_tick,actor_wrote_pixels,owner_projectile_wrote_pixels\n";
   f<<pending_;f.flush();if(!f){enabled_=false;return;}
   pending_.clear();++rows_;if(rows_>=maxRows)enabled_=false;
  }catch(...){enabled_=false;}
 }
 std::string pending_;
 bool enabled_=false;
 unsigned rows_=0,retryCount_=0;
 int drawFloor_=-1,lastFloor_=-1;
 uint64_t drawTick_=0;
 std::filesystem::path path_;
 std::array<uint8_t,256> actorPixels_{},projectilePixels_{};
};
}
