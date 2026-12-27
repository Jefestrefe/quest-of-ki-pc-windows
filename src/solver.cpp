#include "solver.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>
#include <memory>
#include <queue>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace ki {
InputMask encode(const Controls& c) noexcept {
 return static_cast<InputMask>((c.left?1:0)|(c.right?2:0)|(c.jump?4:0)|(c.run?8:0));
}
Controls decode(InputMask m) {
 if(m>15 || (m&3)==3) throw std::invalid_argument("illegal controller mask");
 return {(m&1)!=0,(m&2)!=0,(m&4)!=0,(m&8)!=0};
}
std::vector<InputRun> compressInputs(const std::vector<InputMask>& input) {
 std::vector<InputRun> runs;
 for(auto m:input) {
  decode(m);
  if(!runs.empty()&&runs.back().mask==m) ++runs.back().frames;
  else runs.push_back({m,1});
 }
 return runs;
}
int replayLength(const std::vector<InputRun>& input) {
 int n=0;
 for(auto r:input) {
  decode(r.mask);
  if(r.frames<1 || r.frames>200000 || n>200000-r.frames) throw std::invalid_argument("replay too long");
  n+=r.frames;
 }
 return n;
}
void writeReplay(const std::filesystem::path& path,int floor,const std::vector<InputRun>& input) {
 if(floor<1||floor>100||replayLength(input)<1) throw std::invalid_argument("invalid replay");
 if(std::filesystem::exists(path)) throw std::runtime_error("replay already exists");
 std::ofstream f(path);
 if(!f) throw std::runtime_error("cannot write replay");
 f<<"KI_REPLAY_V1 "<<floor<<"\n";
 for(auto r:input) f<<r.frames<<" "<<static_cast<int>(r.mask)<<"\n";
 if(!f) throw std::runtime_error("cannot finish replay");
}
std::vector<InputRun> readReplay(const std::filesystem::path& path,int& floor) {
 std::ifstream f(path); std::string magic;
 if(!(f>>magic>>floor)||magic!="KI_REPLAY_V1"||floor<1||floor>100) throw std::invalid_argument("invalid replay header");
 std::vector<InputRun> result;
 int len,mask;
 while(f>>len) {
  if(!(f>>mask)||mask<0||mask>15) throw std::invalid_argument("invalid replay row");
  result.push_back({static_cast<InputMask>(mask),len});
 }
 if(!f.eof()||replayLength(result)==0) throw std::invalid_argument("empty or malformed replay");
 return result;
}
const char* solveStatusName(SolveStatus s) noexcept {
 switch(s) {
  case SolveStatus::Completed:return "completed_in_native_model";
  case SolveStatus::CompletedSpecial:return "completed_special_model";
  case SolveStatus::Unsupported:return "unsupported";
  case SolveStatus::ReplayMismatch:return "replay_mismatch";
  default:return "failed_budget";
 }
}
namespace {
using Stage=ProgressStage;
bool clearEvent(const Game& g,int floor) {
 for(const auto& e:g.events())
  if(e.value==floor && ((floor==60 && e.type==ProgressEventType::CampaignCleared &&
      g.state().stage==Stage::CampaignInterlude) ||
     (floor!=60 && e.type==ProgressEventType::RegularClear))) return true;
 return false;
}
bool wrongTransition(const Game& g) {
 const auto s=g.state().stage;
 return s!=Stage::Playing;
}
int effectMask(const FloorEffects& e) {
 return (e.wing?1:0)|(e.barrier?2:0)|(e.poison?4:0)|(e.cross?8:0)|(e.orb?16:0)|
        (e.candle?32:0)|(e.ring?64:0)|(e.silence?128:0)|(e.sleep?256:0)|(e.freezeTicks>0?512:0);
}
struct Target { int x=0,y=0; };
// Relaxed 2D navigability: only a heuristic, never accepts/rejects a real step.
// On the alternate search use tighter anchor clearance and the real contact
// rectangle, and seed exits using grounded exit-tile probes. The route can still
// be approximate: no collision or objective is granted by a distance grid.
class DistanceGrid {
 int cols_=0,rows_=0,cell_=8,offset_=2;
 bool precise_=false,special_=false;
 std::vector<int> dist_;
 Target target_;
public:
 DistanceGrid()=default;
 DistanceGrid(const FloorMap& map, Target target,int hitIndex=0,bool precise=false,bool exit=false,bool special=false,bool weighted=false,bool preferGround=false):
   cell_(precise?4:8),offset_(precise?0:2),precise_(precise),special_(special),target_(target) {
  cols_=std::max(1,map.widthPx/cell_);
  rows_=std::max(1,map.heightPx/cell_);
  dist_.assign(static_cast<std::size_t>(cols_*rows_),-1);
  auto ok=[&](int c,int r){
   int x=c*cell_+offset_,y=r*cell_+offset_;
   if(!precise_)return !map.solidAt(x+4,y+8)&&!map.solidAt(x+12,y+8);
   // Plenty of clearance for the simulator's lateral probes. Do not demand
   // ceiling or floor clearance: touching support is intentional.
   for(int yy:{0,8,16})if(map.solidAt(x+4,y+yy)||map.solidAt(x+12,y+yy))return false;
   return true;
  };
  std::queue<int> q;
  auto seed=[&](bool exactExit){
   for(int r=0;r<rows_;++r)for(int c=0;c<cols_;++c) {
    if(!ok(c,r))continue;
    int x=c*cell_+offset_,y=r*cell_+offset_;
    bool contact=hitIndex<0?(std::abs(x-target.x)<=24&&std::abs(y-target.y)<=10):precise_?EnemySystem::collision(hitIndex,target.x-x,target.y-y,0):
       (std::abs(x-target.x)<=12&&std::abs(y-target.y)<=16);
    if(special_){
     // C484: grounded, normal state, low byte of world Y=0x10.
     // Only seed places where the physical floor could provide support.
     contact=((y&255)==0x10) &&
       (map.solidAt(x+4,y+24)||map.solidAt(x+12,y+24)) &&
       !map.lethalFloorAt(x+4,y+24)&&!map.lethalFloorAt(x+12,y+24);
    }
    if(!contact)continue;
    if(exactExit){
     bool support=map.solidAt(x+4,y+24)||map.solidAt(x+12,y+24);
     auto l=map.tileAt(x-1,y+22), rr=map.tileAt(x+15,y+22);
     if(!support||!(l==0x2c||l==0x2d||rr==0x2c||rr==0x2d)) continue;
    }
    int i=r*cols_+c;dist_[i]=0;q.push(i);
   }
  };
  seed(precise_&&exit);
  if(q.empty()&&precise_&&exit)seed(false);
  if(q.empty()){
   int c=std::clamp(target.x/cell_,0,cols_-1);
   int r=std::clamp(target.y/cell_,0,rows_-1);
   dist_[r*cols_+c]=0;q.push(r*cols_+c);
  }
  constexpr int dx[]={-1,1,0,0},dy[]={0,0,-1,1};
  if(weighted){
   // Terrain-aware distances are only a heuristic. Favor legal anchor space
   // near landing surfaces; penalize narrow spikes without excluding them.
   using Entry=std::pair<int,int>;
   std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> pq;
   while(!q.empty()){pq.push({0,q.front()});q.pop();}
   auto weight=[&](int c,int r){
    int x=c*cell_+offset_,y=r*cell_+offset_,v=1;
    if(map.lethalFloorAt(x+4,y+24)||map.lethalFloorAt(x+12,y+24))v+=5;
    if(map.lethalCeilingAt(x+4,y-8)||map.lethalCeilingAt(x+12,y-8))v+=4;
    if(preferGround){
     bool reachableSupport=false;
     for(int dy=24;dy<=64;dy+=8)if(map.solidAt(x+4,y+dy)||map.solidAt(x+12,y+dy)){reachableSupport=true;break;}
     if(!reachableSupport)v+=1;
    }
    return v;
   };
   while(!pq.empty()){
    auto [d,i]=pq.top();pq.pop();if(dist_[i]!=d)continue;
    int c=i%cols_,r=i/cols_;
    for(int k=0;k<4;++k){
     int nc=c+dx[k],nr=r+dy[k];
     if(nc<0||nr<0||nc>=cols_||nr>=rows_||!ok(nc,nr))continue;
     int ni=nr*cols_+nc,nd=d+weight(nc,nr);
     if(dist_[ni]<0||nd<dist_[ni]){dist_[ni]=nd;pq.push({nd,ni});}
    }
   }
   return;
  }
  while(!q.empty()) {
   int i=q.front();q.pop();int c=i%cols_,r=i/cols_;
   for(int k=0;k<4;++k) {
    int nc=c+dx[k],nr=r+dy[k];
    if(nc<0||nr<0||nc>=cols_||nr>=rows_||!ok(nc,nr)) continue;
    int ni=nr*cols_+nc;
    if(dist_[ni]<0){dist_[ni]=dist_[i]+1;q.push(ni);}
   }
  }
 }
 int distance(int x,int y)const{
  int md=special_?std::min(std::abs(y-16),std::min(std::abs(y-272),std::abs(y-528))):std::abs(x-target_.x)+std::abs(y-target_.y);
  if(cols_==0||rows_==0)return md;
  int c=std::clamp((x-offset_)/cell_,0,cols_-1),r=std::clamp((y-offset_)/cell_,0,rows_-1);
  int d=dist_[r*cols_+c];
  if(d>=0)return d*cell_+md/16;
  if(precise_){
   // A quantized anchor can lie just outside a free cell during a sweep.
   // Interpolate only from local reachable cells. A distant Manhattan fallback
   // must not look cheaper than a legal route around an intervening wall.
   int local=std::numeric_limits<int>::max();
   for(int dr=-2;dr<=2;++dr)for(int dc=-2;dc<=2;++dc){
    int nc=c+dc,nr=r+dr;
    if(nc<0||nr<0||nc>=cols_||nr>=rows_)continue;
    int nd=dist_[nr*cols_+nc];
    if(nd>=0)local=std::min(local,(nd+std::abs(dc)+std::abs(dr))*cell_+24);
   }
   if(local!=std::numeric_limits<int>::max())return local+md/16;
   return md+cols_*cell_*2+rows_*cell_;
  }
  return md+48;
 }
 Target checkpoint(int x,int y)const{
  if(cols_==0||rows_==0)return target_;
  int c=std::clamp((x-offset_)/cell_,0,cols_-1),r=std::clamp((y-offset_)/cell_,0,rows_-1);
  int d=dist_[r*cols_+c];
  if(d<0)return {x,y};
  int axis=-1;
  constexpr int dx[]={-1,1,0,0},dy[]={0,0,-1,1};
  // Follow a downhill grid gradient until the next corner or short checkpoint.
  // This is purely guidance; actions still execute Game::step.
  for(int n=0;n<12&&d>0;++n){
   int selected=-1;
   if(axis>=0){
    int nc=c+dx[axis],nr=r+dy[axis];
    if(nc>=0&&nr>=0&&nc<cols_&&nr<rows_&&dist_[nr*cols_+nc]==d-1)selected=axis;
   }
   if(selected<0){
    if(n>0)break;
    for(int i=0;i<4;++i){
     int nc=c+dx[i],nr=r+dy[i];
     if(nc>=0&&nr>=0&&nc<cols_&&nr<rows_&&dist_[nr*cols_+nc]==d-1){selected=i;break;}
    }
   }
   if(selected<0)break;
   axis=selected;c+=dx[axis];r+=dy[axis];--d;
  }
  return {c*cell_+offset_,r*cell_+offset_};
 }
};
struct Guidance {
 Target key{},door{},utility{};
 DistanceGrid kdist,ddist,udist;
 bool special=false,hasKey=false,hasDoor=false,hasUtility=false,precise=false,diverse=false;
 int utilitySlot=-1;
 Guidance(const Game& game,bool seek,bool preciseMode,bool diversify):precise(preciseMode),diverse(diversify) {
  const auto& map=game.map();
  special=map.floorNumber==60;
  if(special)precise=true;
  bool wisp=false,ogre=false,vamp=false;
  for(auto e:map.entities) {
   if(e.type==0x0C){key={e.x,e.y};hasKey=true;}
   if(e.type==0x0A || (special&&e.type==0x33)){door={e.x,e.y};hasDoor=true;}
   wisp|=e.type==8||e.type==9||e.type==0x49;
   ogre|=e.type==0x1E;
   vamp|=e.type==0x1F;
  }
  if(hasKey)kdist=DistanceGrid(map,key,0x06,precise);
  if(hasDoor)ddist=DistanceGrid(map,door,0x18,precise,!special,special);
  int best=1000000;
  // Only use actual decoded treasure types, not arbitrary state mutations.
  // A guard-unlocking tool is useful; optional mobility/barrier accepted on second pass.
  for(auto e:map.entities)if(e.type==0x0D) {
   bool direct=(e.coffer==12&&wisp)||(e.coffer==10&&ogre)||(e.coffer==9&&vamp);
   bool optional=seek&&(e.coffer==1||e.coffer==2||e.coffer==6||e.coffer==7||e.coffer==13||e.coffer==14);
   if(!direct&&!optional)continue;
   int d=std::abs(map.spawnX-e.x)+std::abs(map.spawnY-e.y)+(direct?0:500);
   if(d<best){best=d;hasUtility=true;utilitySlot=e.slot;utility={e.x,e.y};}
  }
  if(hasUtility)udist=DistanceGrid(map,utility,0x00,precise);
 }
 bool needsUtility(const ProgressState& s)const{
  if(!hasUtility)return false;
  for(const auto& c:s.treasures)if(c.slot==utilitySlot)return !c.opened;
  return false;
 }
 int distance(const Game& g)const{
  auto& s=g.state();auto& p=g.player();int x=pixel(p.x),y=pixel(p.y);
  if(s.keyTaken||special) return ddist.distance(x,y);
  if(needsUtility(s))return udist.distance(x,y)+160;
  return kdist.distance(x,y);
 }
 double score(const Game& g,int frames)const{
  auto& s=g.state();auto& p=g.player();
  int d=distance(g);
  // A collected key must outrank a nearby but not yet collected key, even
  // if the return trip is longer than an arbitrary 900px threshold.
  double penalty=(s.keyTaken||special)?0.0:(precise?10000.0:900.0);
  if(needsUtility(s)&&!s.keyTaken)penalty+=precise?4000.0:400.0;
  if(p.state&0x70)penalty+=45.0;
  if(p.state&0x80)penalty+=p.recover*0.5;
  if(s.effects.poison)penalty+=150.0;
  // Grounded door contact is essential, so prefer landing once near the exit.
  if((s.keyTaken||special)&&d<35&&!p.grounded)penalty+=12.0;
  if(diverse){
   const auto& grid=(s.keyTaken||special)?ddist:(needsUtility(s)?udist:kdist);
   auto cp=grid.checkpoint(pixel(p.x),pixel(p.y));
   int dx=cp.x-pixel(p.x),dy=cp.y-pixel(p.y);
   if(std::abs(dx)>8&&p.vx*dx<0)penalty+=12.0;
   if(std::abs(dy)>8&&p.vy*dy<0)penalty+=8.0;
   // Recovery constrains control; allow neutral waits without dominating a
   // route that needs intentional recovery/shelter.
   if(p.recover>0)penalty-=std::min(20,p.recover/2);
  }
  return penalty + d*1.45 + frames*0.16;
 }
};
struct Chain {std::shared_ptr<const Chain> prev;InputMask mask;int frames;};
struct Node {
 Game g;
 std::shared_ptr<const Chain> chain;
 int frames;double priority;std::uint64_t serial;
};
struct Compare {
 bool operator()(const std::shared_ptr<Node>& a,const std::shared_ptr<Node>& b)const{
  return a->priority==b->priority?a->serial<b->serial:a->priority<b->priority;
 }
};
std::vector<InputRun> reconstruct(std::shared_ptr<const Chain> c) {
 std::vector<InputRun> r;
 for(;c;c=c->prev)r.push_back({c->mask,c->frames});
 std::reverse(r.begin(),r.end());
 std::vector<InputRun> combined;
 for(auto x:r){if(!combined.empty()&&combined.back().mask==x.mask)combined.back().frames+=x.frames;else combined.push_back(x);}
 return combined;
}
void mix(std::uint64_t& h,int v) noexcept {
 h^=static_cast<std::uint32_t>(v);h*=1099511628211ULL;
}
std::uint64_t coarseState(const Game& g,int frames,bool fine=false){
 const auto& p=g.player();const auto& s=g.state();std::uint64_t h=1469598103934665603ULL;
 // Motion/history and collected objects remain part of the search key.
 // Coarse pruning sacrifices completeness for bounded CPU; time phase allows
 // waiting for guards. Exact replay verification uses Game, not this hash.
 mix(h,pixel(p.x)/(fine?2:4));mix(h,pixel(p.y)/(fine?2:4));mix(h,p.vx/(fine?32:48));mix(h,p.vy/(fine?16:32));
 mix(h,p.state);mix(h,p.recover/8);mix(h,p.grounded);mix(h,p.last);mix(h,p.history2);mix(h,p.history3);
 mix(h,s.keyTaken);mix(h,s.doorOpen);mix(h,effectMask(s.effects));mix(h,s.effects.freezeTicks/24);
 mix(h,(frames/24)%32);mix(h,s.remainingTime/5);
 for(auto& c:s.treasures) if(c.opened)mix(h,c.slot+256);
 // Small sample of nearby enemy positions phases; helps distinguish waits.
 for(const auto& e:g.enemies().entities()) if(e.active &&
     std::abs(pixel(e.x)-pixel(p.x))<100&&std::abs(pixel(e.y)-pixel(p.y))<100){
  mix(h,e.slot);mix(h,pixel(e.x)/8);mix(h,pixel(e.y)/8);mix(h,e.state);
 }
 return h;
}
}
bool verifyReplay(const Game& initial,const std::vector<InputRun>& replay,int& timeAtClear,std::string& reason) {
 timeAtClear=-1;
 try {
  int total=replayLength(replay),count=0;
  if(total==0){reason="empty replay";return false;}
  Game g=initial;
  if(g.state().stage!=Stage::Playing){reason="initial game not playing";return false;}
  int floor=g.state().floor;

  for(const auto& e:g.enemies().entities())if(e.active&&!e.supported){reason="unsupported active enemy";return false;}
  for(auto run:replay) for(int i=0;i<run.frames;++i) {
   g.step(decode(run.mask));++count;
   if(clearEvent(g,floor)) {
    if(count!=total){reason="clear before replay end";return false;}
    if(g.warpsStarted()!=initial.warpsStarted()){reason="warp in replay";return false;}
    if(floor==60 && g.regularClears()!=initial.regularClears()){reason="unexpected regular clear on special floor";return false;}
    if(floor!=60 && g.regularClears()!=initial.regularClears()+1){reason="unexpected regular clear counter";return false;}
    timeAtClear=g.state().remainingTime;
    reason=floor==60?"real Game::step emitted CampaignCleared into CampaignInterlude (not regular clear or warp)":"real Game::step emitted RegularClear";
    return true;
   }
   if(wrongTransition(g)||g.player().dead){reason="death, warp or different transition";return false;}
  }
  reason="replay ended without a clear event";return false;
 }catch(const std::exception& e){reason=e.what();return false;}
}

namespace {
enum class PhaseKind { Chest, Key, Exit, Region };
struct Phase {
 PhaseKind kind=PhaseKind::Key;
 int slot=-1,code=-1;
 Target target{};
 int halfX=24,halfY=10;bool grounded=true;
};
std::vector<Phase> buildPlan(const Game& game,bool alternate,bool focused,bool continuation,bool waypoints){
 const auto& m=game.map();
 std::vector<Phase> phases;
 auto key=[&](){
  for(const auto& e:m.entities)if(e.type==0x0c){phases.push_back({PhaseKind::Key,e.slot,-1,{e.x,e.y}});return;}
 };
 auto chest=[&](int code){
  const EntitySpawn* choice=nullptr;
  for(const auto& e:m.entities)if(e.type==0x0d&&e.coffer==code){
   if(!choice)choice=&e;
   if(code==1&&m.floorNumber==76){
    // This room has many Wing chests suspended above spikes. Prefer the safe
    // ledge (selected from decoded floor geometry, not a position edit).
    bool support=false;
    for(int a:{4,8,12})if(m.solidAt(e.x,e.y+a)&&!m.lethalFloorAt(e.x,e.y+a))support=true;
    if(support){choice=&e;break;}
   } else break;
  }
  if(choice)phases.push_back({PhaseKind::Chest,choice->slot,code,{choice->x,choice->y}});
 };
 auto region=[&](int x,int y,int hx,int hy,bool ground){
  phases.push_back({PhaseKind::Region,-1,-1,{x,y},hx,hy,ground});
 };
 // Sequence derives from actual chest outcomes and known route dependencies:
 // optional treasure is not required unless this search uses it as a checkpoint.
 switch(m.floorNumber){
  case 38: if(!alternate){chest(1);chest(10);}key();break;
  case 39: if(!focused||alternate)chest(12);if(!focused&&!alternate)chest(5);key();break;
  case 50: chest(10);chest(9);key();
   if(continuation&&m.widthPx>700){
    region(552,144,8,3,true);
    region(552,64,16,16,false);
   }else if(focused&&!alternate)phases.push_back({PhaseKind::Region,-1,-1,{m.spawnX,m.spawnY}});
   break;
  case 58: if(alternate){chest(1);chest(12);}else{chest(12);if(!focused)chest(1);}key();break;
  case 64: chest(13);chest(6);if(!alternate)chest(11);chest(10);chest(9);key();break;
  case 69: key();if(!alternate)chest(5);break;
  case 74: chest(1);key();break;
  case 76: chest(1);chest(10);key();break;
  case 78:
   if(waypoints&&m.widthPx>=480){
    region(320,440,12,10,false);
    region(320,400,12,4,true);
    chest(1);
   }
   key();break;
  case 82: chest(6);chest(1);key();break;
  case 88: if(focused&&alternate){key();chest(1);}else{chest(1);key();}break;
  case 89:
   // Static clearance route around type09 in the upper corridor. Geometry
   // provides milestones only; no collision/enemy edits or assumed clear.
   if(waypoints&&m.widthPx>=960){
    region(320,152,12,8,false);
    region(392,144,12,8,false);
    region(392,184,12,12,false);
    region(608,184,12,12,false);
    region(616,96,12,12,false);
    region(936,88,12,12,false);
    region(936,48,12,12,false);
   }
   chest(12);key();break;
  case 90: chest(12);key();break;
  case 95:
   if(waypoints&&m.widthPx>=880){
    region(224,144,8,4,true);
    region(232,48,12,12,false);
    region(296,48,12,12,false);
    region(312,112,8,12,false);
    region(312,184,8,12,false);
    // Optional Timer diversion before long lower hall: reserve remaining time.
    if(!alternate)chest(6);
    region(760,184,16,12,false);
    region(864,152,8,12,false);
    region(872,48,12,12,false);
    region(696,48,12,12,false);
    region(696,120,12,12,false);
    region(632,120,12,12,false);
    region(632,48,12,12,false);
    chest(12);key();
   }else{key();chest(6);chest(12);}
   break;
  case 97: key();chest(1);break;
  case 100: chest(12);
   if(continuation&&m.widthPx>700&&m.heightPx>550){
    region(688,210,16,10,false);
    region(688,330,16,14,false);
    region(592,330,16,14,false);
    region(592,528,16,10,false);
   }
   chest(9);chest(10);key();break;
  default:key();break;
 }
 for(const auto& e:m.entities)if(e.type==0x0a){phases.push_back({PhaseKind::Exit,e.slot,-1,{e.x,e.y}});break;}
 return phases;
}
bool phaseReached(const Game& g,const Phase& phase){
 if(phase.kind==PhaseKind::Key)return g.state().keyTaken;
 if(phase.kind==PhaseKind::Region){
  const auto&p=g.player();return (!phase.grounded||p.grounded)&&!(p.state&0x70)&&!(p.state&0x80)&&
    std::abs(pixel(p.x)-phase.target.x)<=phase.halfX&&std::abs(pixel(p.y)-phase.target.y)<=phase.halfY;
 }
 if(phase.kind==PhaseKind::Exit)return clearEvent(g,g.state().floor);
 // Chest state is only set by legitimate Game::step contact.
 for(const auto& x:g.state().treasures)if(x.slot==phase.slot)return x.opened;
 return false;
}
std::string phaseLabel(const Phase& p){
 if(p.kind==PhaseKind::Key)return "key";
 if(p.kind==PhaseKind::Region)return "region_"+std::to_string(p.target.x)+"_"+std::to_string(p.target.y);
 if(p.kind==PhaseKind::Exit)return "exit";
 return "chest_"+std::to_string(p.code)+"_slot_"+std::to_string(p.slot);
}
std::uint64_t segmentSector(const Game& g) {
 const auto&p=g.player();const auto&s=g.state();std::uint64_t h=1469598103934665603ULL;
 mix(h,pixel(p.x)/24);mix(h,pixel(p.y)/24);mix(h,p.grounded);mix(h,(p.vx>0)-(p.vx<0));
 mix(h,s.keyTaken);mix(h,s.doorOpen);mix(h,effectMask(s.effects));
 return h;
}
bool openedWarp(const Game& g){
 for(const auto& t:g.state().treasures)if(t.opened&&t.reward==Treasure::Warp)return true;
 return false;
}
SolveResult solveSegmented(const Game& initial,const SolverOptions& o) {
 SolveResult out;out.floor=initial.state().floor;
 auto phases=buildPlan(initial,o.seekUtilityChests,o.focused,o.continuation,o.waypoints);
 if(phases.empty()||phases.back().kind!=PhaseKind::Exit||
    std::none_of(phases.begin(),phases.end(),[](const Phase& p){return p.kind==PhaseKind::Key;})){
  out.status=SolveStatus::Unsupported;out.reason="targeted plan requires regular key and exit";return out;
 }
 using Clock=std::chrono::steady_clock;
 const auto globalEnd=Clock::now()+std::chrono::milliseconds(std::clamp(o.maxMilliseconds,1,120000));
 int maxBranches=std::clamp(o.maxBranches,1,1000000);
 int maxFrame=std::clamp(o.maxFrames,1,20000);
 int maxOpen=std::clamp(o.maxFrontier,1,4096);
 std::uint64_t serial=0;
 std::vector<std::shared_ptr<Node>> roots{std::make_shared<Node>(Node{initial,nullptr,0,0,serial++})};
 std::size_t startPhase=0;
 if(o.focused&&!o.resumePrefixes.empty()&&(o.continuation||(o.resumePhase>=0&&o.resumePhase<static_cast<int>(phases.size())))){
  std::vector<std::shared_ptr<Node>> resumed;
  // Prefixes contain buttons only; reconstruct every state from the fresh Game.
  for(const auto& seq:o.resumePrefixes){
   Game copy=initial;int count=0;bool valid=true;std::shared_ptr<const Chain> chain;std::size_t observed=0;
   try {replayLength(seq);}catch(...){continue;}
   for(auto run:seq){
    int used=0;
    for(int i=0;i<run.frames;++i){
     copy.step(decode(run.mask));++used;++count;++out.simulatedFrames;
     if(copy.player().dead||wrongTransition(copy)||openedWarp(copy)||count>=maxFrame){valid=false;break;}
     while(o.continuation&&observed<phases.size()&&phaseReached(copy,phases[observed]))++observed;
    }
    if(!valid)break;
    chain=std::make_shared<Chain>(Chain{chain,run.mask,used});
   }
   // Every earlier true item/key phase must be achieved; a region is only a
   // geometric waypoint, so its old position need not persist.
   for(int i=0;!o.continuation&&valid&&i<o.resumePhase;++i)
    if(phases[i].kind!=PhaseKind::Region&&!phaseReached(copy,phases[i]))valid=false;
   if(valid){
    if(o.continuation){
     if(observed<startPhase)continue;
     if(observed>startPhase){resumed.clear();startPhase=observed;}
    }
    resumed.push_back(std::make_shared<Node>(Node{std::move(copy),std::move(chain),count,0,serial++}));
   }
  }
  if(!resumed.empty()){roots=std::move(resumed);if(!o.continuation)startPhase=static_cast<std::size_t>(o.resumePhase);}
  else if(o.continuation){out.reason="continuation rejected: prefix dead, warped, malformed, or out of frame budget";return out;}
 }
 auto remember=[&](const std::shared_ptr<Node>& n,int dist){
  const auto&p=n->g.player();const auto&s=n->g.state();
  out.bestDistance=dist;out.bestX=pixel(p.x);out.bestY=pixel(p.y);out.bestVX=p.vx;out.bestVY=p.vy;
  out.bestState=p.state;out.bestRecover=p.recover;out.bestTime=s.remainingTime;
  out.bestEffects=effectMask(s.effects);out.bestGrounded=p.grounded;out.keyReached|=s.keyTaken;
  if(n->chain)out.partialReplay=reconstruct(n->chain);
 };
 auto saveCheckpoints=[&](const std::vector<std::shared_ptr<Node>>& nodes,std::size_t phase){
  if(!o.focused)return;
  out.phaseIndex=static_cast<int>(phase);out.phaseCount=static_cast<int>(phases.size());out.checkpointReplays.clear();
  for(const auto& n:nodes)if(n->chain)out.checkpointReplays.push_back(reconstruct(n->chain));
 };
 auto complete=[&](const std::shared_ptr<const Chain>& path,bool key){
  out.keyReached=key;out.replay=reconstruct(path);out.replayFrames=replayLength(out.replay);
  out.replayVerified=verifyReplay(initial,out.replay,out.timeAtClear,out.reason);
  out.status=out.replayVerified?SolveStatus::Completed:SolveStatus::ReplayMismatch;
 };
 for(std::size_t pi=startPhase;pi<phases.size();++pi){
  const auto& phase=phases[pi];
  saveCheckpoints(roots,pi);
  std::vector<std::shared_ptr<Node>> arrivals;
  for(auto& r:roots)if(phaseReached(r->g,phase))arrivals.push_back(r);
  if(!o.safeArrival&&!arrivals.empty()&&phase.kind!=PhaseKind::Exit){roots=std::move(arrivals);continue;}
  if(o.safeArrival)arrivals.clear();
  auto remaining=static_cast<int>(phases.size()-pi);
  if(Clock::now()>=globalEnd||out.branches>=maxBranches){out.reason="targeted total budget before "+phaseLabel(phase);return out;}
  // Reserve time for later phases rather than spending all search on a near key.
  auto now=Clock::now();
  auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(globalEnd-now).count();
  auto segmentEnd=now+std::chrono::milliseconds(std::max<long long>(1,remaining==1?ms:std::max<long long>(ms/remaining,ms/(o.focused?3:5))));
  int branchEnd=out.branches+(remaining==1?maxBranches-out.branches:
      std::max((maxBranches-out.branches)/remaining,(maxBranches-out.branches)/(o.focused?3:5)));
  bool wing=std::any_of(roots.begin(),roots.end(),[](const auto& n){return n->g.state().effects.wing;});
  int hitIndex=phase.kind==PhaseKind::Region?-1:phase.kind==PhaseKind::Chest?0:phase.kind==PhaseKind::Key?6:0x18;
  DistanceGrid grid(initial.map(),phase.target,hitIndex,true,phase.kind==PhaseKind::Exit,false,!o.focused||o.resumePrefixes.empty(),!wing);
  auto distance=[&](const Game& g){return grid.distance(pixel(g.player().x),pixel(g.player().y));};
  std::unordered_map<std::uint64_t,int> visited, visits, openCount;
  std::multiset<std::shared_ptr<Node>,Compare> open;
  auto rank=[&](const Game& g,int frames){
   const auto&p=g.player();const auto&s=g.state();int d=distance(g);
   double cost=d*1.25+frames*.06+std::min(80,visits[segmentSector(g)]*2);
   if(s.effects.poison)cost+=250;
   if(o.safeArrival&&phase.kind==PhaseKind::Chest&&initial.state().floor==100&&phase.code==12){
    int x=pixel(p.x), y=pixel(p.y);
    if(y<110&&p.vy<0&&x>=632&&x<=743)cost+=std::min(180,(-p.vy)/2);
   }
   if(p.recover>0)cost+=15+p.recover*.2;
   if(phase.kind==PhaseKind::Exit&&d<40&&!p.grounded)cost+=12;
   // Small caution around active hazards; actual death remains Game's decision.
   for(const auto& e:g.enemies().entities())if(e.active){
    if((s.effects.ring&&(e.type==8||e.type==9||e.type==0x49))||
       (s.effects.orb&&e.type==0x1e)||(s.effects.cross&&e.type==0x1f))continue;
    int dx=std::abs(pixel(e.x)-pixel(p.x)),dy=std::abs(pixel(e.y)-pixel(p.y));
    if(dx<28&&dy<34)cost+=8;
   }
   return cost;
  };
  auto add=[&](std::shared_ptr<Node> n){
   auto bucket=segmentSector(n->g);int d=distance(n->g);
   if(openCount[bucket]>=(d<48?36:14))return;
   if(static_cast<int>(open.size())>=maxOpen&&n->priority>=(*open.rbegin())->priority)return;
   open.insert(n);++openCount[bucket];
   if(static_cast<int>(open.size())>maxOpen){auto it=std::prev(open.end());--openCount[segmentSector((*it)->g)];open.erase(it);}
  };
  for(auto& r:roots){r->priority=rank(r->g,r->frames);add(r);}
  int best=std::numeric_limits<int>::max();int expanded=0;
  for(auto& root:roots)if(distance(root->g)<best){best=distance(root->g);if(o.focused)remember(root,best);}
  int milestoneThreshold=o.focused&&best>180?best-100:-1;
  std::vector<std::shared_ptr<Node>> milestones;
  std::set<std::uint64_t> milestoneKeys,arrivalKeys;
  // V4 preserves multiple actual arrival states instead of searching with one
  // unlucky angle or enemy phase. Entire input chains remain reproducible.
  constexpr InputMask actions[]={0,1,2,4,5,6,8,9,10,12,13,14};
  constexpr int durations[]={1,3,8,20,45,70};
  while(!open.empty()&&Clock::now()<segmentEnd&&out.branches<branchEnd&&out.branches<maxBranches){
   auto chosen=open.begin();
   if(++expanded%5==0){
    auto top=*chosen;int least=visits[segmentSector(top->g)],count=0;
    for(auto it=open.begin();it!=open.end()&&count<40;++it,++count){
     if((*it)->priority>top->priority+180)break;
     int num=visits[segmentSector((*it)->g)];
     if(num<least){least=num;chosen=it;}
    }
   }
   auto node=*chosen;open.erase(chosen);auto bucket=segmentSector(node->g);--openCount[bucket];++visits[bucket];
   int d0=distance(node->g);if(d0<best){best=d0;if(o.focused)remember(node,best);}
   if(node->frames>=maxFrame)continue;
   for(auto mask:actions)for(int duration:durations){
    if(Clock::now()>=segmentEnd||out.branches>=branchEnd||out.branches>=maxBranches)break;
    if(duration==1&&d0>30)continue;
    if(duration==3&&d0>65&&!(node->g.player().state&0x70))continue;
    if(duration==70&&(d0<160||((mask&3)==0&&mask!=0)))continue;
    ++out.branches;
    Game next=node->g;int used=0;bool valid=true,reached=false,cleared=false;
    int count=std::min(duration,maxFrame-node->frames);
    for(int i=0;i<count;++i){
     next.step(decode(mask));++used;++out.simulatedFrames;
     if(clearEvent(next,out.floor)){cleared=true;break;}
     if(wrongTransition(next)||next.player().dead||openedWarp(next)){valid=false;break;}
     if(phaseReached(next,phase)){reached=true;break;}
    }
    if(!used||!valid)continue;
    auto path=std::make_shared<Chain>(Chain{node->chain,mask,used});
    out.keyReached|=next.state().keyTaken;
    if(cleared){complete(path,next.state().keyTaken);return out;}
    int frames=node->frames+used,d=distance(next);
    if(d<best){best=d;if(o.focused)remember(std::make_shared<Node>(Node{next,path,frames,0,serial++}),best);}
    auto signature=coarseState(next,frames,d<50);
    if(reached){
     // Separate motion/time phase arrivals. V5 also captures a short tail
     // continued only through the same legitimate buttons; this helps
     // checkpoint arrivals that otherwise have a poor immediate velocity.
     auto capture=[&](const Game& g,std::shared_ptr<const Chain> c,int f){
      std::uint64_t akey=segmentSector(g);
      mix(akey,g.player().vx/(o.focused?128:96));mix(akey,g.player().vy/64);mix(akey,f/(o.focused?30:12)%16);
      if(arrivalKeys.insert(akey).second)
       arrivals.push_back(std::make_shared<Node>(Node{g,std::move(c),f,0,serial++}));
     };
     if(o.safeArrival&&phase.kind!=PhaseKind::Exit){
      // Never credit a pickup that necessarily dies immediately afterward.
      // Lookahead is a real appended input tail, not a guessed predictor.
      // Trial only three-axis controls and neutral, no modified engine states.
      constexpr InputMask escapeMasks[]={0,1,2,4,5,6,8,9,10,12,13,14};
      const int horizon=24;
      for(auto escape:escapeMasks){
       if(Clock::now()>=segmentEnd||out.branches>=branchEnd||out.branches>=maxBranches||frames+horizon>maxFrame)break;
       ++out.branches;Game tail=next;int usedTail=0;bool ok=true;
       for(int j=0;j<horizon;++j){
        tail.step(decode(escape));++usedTail;++out.simulatedFrames;
        if(clearEvent(tail,out.floor)){complete(std::make_shared<Chain>(Chain{path,escape,usedTail}),tail.state().keyTaken);return out;}
        if(wrongTransition(tail)||tail.player().dead||openedWarp(tail)){ok=false;break;}
       }
       if(!ok)continue;
       // For region phases avoid overshooting the next junction; the phase
       // was observed in next, and the tail is safe actual gameplay.
       if(o.waypoints&&phase.kind==PhaseKind::Region){
        // At a narrow junction retain the exact reached state rather than
        // overshooting it by 24 frames; a legal survival tail exists.
        capture(next,path,frames);
       }else capture(tail,std::make_shared<Chain>(Chain{path,escape,usedTail}),frames+usedTail);
       if(arrivals.size()>=5)break;
      }
      continue;
     }
     capture(next,path,frames);
     if(o.focused&&phase.kind!=PhaseKind::Exit&&!(o.continuation&&phase.kind==PhaseKind::Region)&&frames+12<maxFrame){
      Game tail=next;int tailFrames=0;bool ok=true;
      for(int j=0;j<12;++j){
       tail.step(decode(mask));++tailFrames;++out.simulatedFrames;
       if(clearEvent(tail,out.floor)){auto tailPath=std::make_shared<Chain>(Chain{path,mask,tailFrames});complete(tailPath,tail.state().keyTaken);return out;}
       if(wrongTransition(tail)||tail.player().dead||openedWarp(tail)){ok=false;break;}
      }
      if(ok)capture(tail,std::make_shared<Chain>(Chain{path,mask,tailFrames}),frames+tailFrames);
     }
     continue;
    }
    if(o.focused&&milestoneThreshold>=0&&d<=milestoneThreshold&&!(next.player().state&0x70)){
     auto mk=segmentSector(next);mix(mk,next.player().vx/96);mix(mk,next.player().vy/64);mix(mk,frames/24%16);
     if(milestoneKeys.insert(mk).second){
      milestones.push_back(std::make_shared<Node>(Node{next,path,frames,rank(next,frames),serial++}));
     }
    }
    auto it=visited.find(signature);if(it!=visited.end()&&it->second<=frames)continue;
    visited[signature]=frames;
    auto priority=rank(next,frames);
    add(std::make_shared<Node>(Node{std::move(next),std::move(path),frames,priority,serial++}));
   }
   if(arrivals.size()>=5)break;
   if(o.focused&&arrivals.empty()&&milestones.size()>=4){
    std::sort(milestones.begin(),milestones.end(),[&](const auto&a,const auto&b){return distance(a->g)<distance(b->g);});
    if(milestones.size()>5)milestones.resize(5);
    saveCheckpoints(milestones,pi);
    open.clear();visited.clear();visits.clear();openCount.clear();
    const int md=distance(milestones.front()->g);
    milestoneThreshold=md>180?md-100:-1;
    for(auto& m:milestones){m->priority=rank(m->g,m->frames);add(m);}
    milestones.clear();milestoneKeys.clear();
   }
  }
  out.bestDistance=best==std::numeric_limits<int>::max()?-1:best;
  if(arrivals.empty()){out.reason="targeted bounded phase "+std::to_string(pi+1)+"/"+std::to_string(phases.size())+" "+phaseLabel(phase);return out;}
  std::sort(arrivals.begin(),arrivals.end(),[](const auto&a,const auto&b){
   const auto& x=a->g.state();const auto& y=b->g.state();
   if(x.remainingTime!=y.remainingTime)return x.remainingTime>y.remainingTime;
   return a->frames<b->frames;
  });
  if(arrivals.size()>5)arrivals.resize(5);
  roots=std::move(arrivals);
 }
 out.reason="targeted phases ended without regular clear";return out;
}
}
SolveResult solveFloor(const Game& initial,const SolverOptions& o) {
 SolveResult r;r.floor=initial.state().floor;
 if(initial.state().stage!=Stage::Playing){r.status=SolveStatus::Unsupported;r.reason="initial stage not Playing";return r;}
 for(auto& e:initial.enemies().entities())if(!e.supported&&e.active)r.unsupportedTypes.push_back(e.type);
 std::sort(r.unsupportedTypes.begin(),r.unsupportedTypes.end());
 r.unsupportedTypes.erase(std::unique(r.unsupportedTypes.begin(),r.unsupportedTypes.end()),r.unsupportedTypes.end());
 // Never exploit an unimplemented/inert hazard to award a level completion.
 if(!r.unsupportedTypes.empty()){r.status=SolveStatus::Unsupported;r.reason="level contains unsupported enemy types";return r;}
 if(o.segmented&&r.floor!=60)return solveSegmented(initial,o);
 Guidance guide(initial,o.seekUtilityChests,o.preciseGuidance,o.diversify);
 if((!guide.hasKey&&!guide.special)||!guide.hasDoor){r.status=SolveStatus::Unsupported;r.reason="no standard key and door targets";return r;}
 using Clock=std::chrono::steady_clock;
 const auto deadline=Clock::now()+std::chrono::milliseconds(std::clamp(o.maxMilliseconds,1,120000));
 const int maxBranches=std::clamp(o.maxBranches,1,1000000);
 const int maxFrontier=std::clamp(o.maxFrontier,1,4096);
 const int maxFrames=std::clamp(o.maxFrames,1,20000);
 std::multiset<std::shared_ptr<Node>,Compare> open;
 std::unordered_map<std::uint64_t,int> visited;
 std::unordered_map<std::uint64_t,int> sectorVisits,sectorOpen;
 auto sector=[&](const Game& g){
   const auto&p=g.player();const auto&s=g.state();std::uint64_t h=1469598103934665603ULL;
   mix(h,pixel(p.x)/32);mix(h,pixel(p.y)/32);mix(h,s.keyTaken);mix(h,s.doorOpen);
   mix(h,p.grounded);mix(h,effectMask(s.effects));mix(h,guide.needsUtility(s));
   return h;
 };
 std::uint64_t serial=0;
 open.insert(std::make_shared<Node>(Node{initial,nullptr,0,guide.score(initial,0),serial++}));
 if(o.diversify)++sectorOpen[sector(initial)];
 r.bestDistance=guide.distance(initial);
 bool bestKey=initial.state().keyTaken;
 // Buttons only. No direct position, effects, clock, enemy or state changes.
 constexpr InputMask actions[]={0,1,2,4,5,6,8,9,10,12,13,14};
 constexpr int lengths[]={1,3,6,12,30,60};
 while(!open.empty()&&r.branches<maxBranches&&Clock::now()<deadline) {
  auto chosen=open.begin();
  // Periodically inspect a bounded subset of promising frontier states and
  // select the least explored sector within the same objective phase.
  if(o.diversify && serial%7==0){
   const auto top=*chosen;
   int least=sectorVisits[sector(top->g)], examined=0;
   for(auto it=open.begin();it!=open.end()&&examined<48;++it,++examined){
    if((*it)->g.state().keyTaken!=top->g.state().keyTaken)continue;
    if((*it)->priority>top->priority+220.0)break;
    int seen=sectorVisits[sector((*it)->g)];
    if(seen<least){least=seen;chosen=it;}
   }
  }
  auto node=*chosen;open.erase(chosen);
  if(o.diversify){auto bucket=sector(node->g);--sectorOpen[bucket];++sectorVisits[bucket];}
  if(node->frames>=maxFrames)continue;
  const int currentDistance=guide.distance(node->g);
  for(auto mask:actions)for(int duration:lengths) {
   if(duration==1&&(!o.diversify||currentDistance>32)&&!guide.special)continue;
   if((duration==3||duration==60)&&!guide.precise)continue;
   if(duration==3 && currentDistance>32 && !(node->g.player().state&0x70))continue;
   if(duration==6 && currentDistance>48 && !(node->g.player().state&0x70))continue;
   if(duration==60 && (currentDistance<140 || (mask&3)==0))continue;
   if(r.branches>=maxBranches||Clock::now()>=deadline)break;
   ++r.branches;Game next=node->g;int used=0;bool valid=true,clear=false;
   auto controls=decode(mask);
   int count=std::min(duration,maxFrames-node->frames);
   for(int i=0;i<count;++i) {
    next.step(controls);++used;++r.simulatedFrames;
    if(clearEvent(next,r.floor)){clear=true;break;}
    if(wrongTransition(next)||next.player().dead){valid=false;break;}
   }
   if(!used)continue;
   auto path=std::make_shared<Chain>(Chain{node->chain,mask,used});
   if(clear) {
    r.keyReached=next.state().keyTaken;r.replay=reconstruct(path);r.replayFrames=replayLength(r.replay);
    r.replayVerified=verifyReplay(initial,r.replay,r.timeAtClear,r.reason);
    r.status=r.replayVerified?(guide.special?SolveStatus::CompletedSpecial:SolveStatus::Completed):SolveStatus::ReplayMismatch;
    return r;
   }
   if(!valid)continue;
   int frames=node->frames+used,d=guide.distance(next);bool key=next.state().keyTaken;
   if((key&&!bestKey)||(key==bestKey&&d<r.bestDistance)){r.bestDistance=d;bestKey=key;}
   r.keyReached|=key;
   auto sig=coarseState(next,frames,o.diversify&&d<40);
   auto v=visited.find(sig);
   if(v!=visited.end()&&v->second<=frames)continue;
   visited[sig]=frames;
   const auto bucket=o.diversify?sector(next):0;
   // Bound concentration in one 32px sector instead of merely increasing the
   // number of branches. Permit denser precision states near the target.
   if(o.diversify && sectorOpen[bucket]>=(d<40?32:14))continue;
   const double rank=guide.score(next,frames)+(o.diversify?std::min(90,sectorVisits[bucket]*3):0);
   if(static_cast<int>(open.size())>=maxFrontier&&rank>=(*open.rbegin())->priority)continue;
   open.insert(std::make_shared<Node>(Node{std::move(next),std::move(path),frames,rank,serial++}));
   if(o.diversify)++sectorOpen[bucket];
   if(static_cast<int>(open.size())>maxFrontier){
    auto last=std::prev(open.end());if(o.diversify)--sectorOpen[sector((*last)->g)];
    open.erase(last);
   }
  }
 }
 r.status=SolveStatus::FailedBudget;
 r.reason=open.empty()?"bounded frontier exhausted":"bounded branch/time budget exhausted";
 return r;
}
} // namespace ki


