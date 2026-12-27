#include "enemies.hpp"
#include "falling_spike.hpp"
#include "projectile_oam.hpp"
#include "slime_rules.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>
namespace ki {
namespace {
int sign(int a) { return (a>0)-(a<0); }

struct HitRect { int x0,x1,y0,y1; };
// Behavioral ranges from E4D1/E53D: indexed by the even collision ID.
// Coordinates are entity logical OAM anchor minus player logical OAM anchor.
// Distinct sprite-linked body rectangles still require caller-specific offsets.
constexpr std::array<HitRect,54> rects={{
{-13,12,-12,29},{-12,11,-28,29},{-15,2,-12,29},{-5,12,-12,29},
{-13,12,-4,29},{-13,12,-12,21},{-13,12,-8,25},{-11,10,-8,25},
{-17,8,-20,29},{-17,16,-44,29},{-11,10,-12,29},{-21,12,-8,25},
{-21,12,-36,29},{-13,10,8,29},{-13,10,4,29},{-13,10,0,29},
{-13,10,-4,29},{-13,10,-8,29},{-13,10,-12,29},{-13,10,-16,29},
{-13,10,-20,29},{-13,10,-24,29},{-13,10,-28,29},{-3,10,2,29},
{-3,10,0,29},{-3,10,-2,29},{-3,10,-4,29},{-4,11,-6,29},
{-4,11,-8,29},{-4,11,-10,29},{-5,12,-12,29},{-5,12,-44,29},
{21,38,-28,13},{-31,-14,-28,13},{0,25,-44,-3},{-26,-1,-44,-3},
{-21,12,-12,29},{-5,12,4,45},{-21,-4,4,45},{-13,4,-12,21},
{-5,12,-4,29},{-5,12,-12,21},{-13,4,-4,29},{-13,12,-28,5},
{-13,12,-28,13},{-13,12,-28,21},{-13,12,-28,29},{-3,12,-28,29},
{-8,7,-28,29},{-14,1,-28,29},{-9,6,-28,29},{-13,12,-28,13},
{-13,12,-12,25},{-20,11,-28,29}
}};
int groundInterval(int t) { switch(t){case 0x24:return 16;case 0x29:return 4;case 0x2a:return 32;case 0x42:return 2;case 0x50:return 4;default:return 1;} }
bool isGroundPatrol(int t){return t==0x24||t==0x29||t==0x2a||t==0x42||t==0x50;}
bool isCannon(int t){return t==0x39||t==0x3a||t==0x45||t==0x46||t==0x4e||t==0x4f;}
bool isBeeGhost(int t){return t==0x27||t==0x28||(t>=0x0e&&t<=0x11);}
bool isWisp(int t){return t==8||t==9||t==0x49;}
bool isBeholder(int t){return t==0x25||t==0x2b||t==0x47||t==0x48||t==0x40||t==0x41||isWisp(t);}

bool isSlime(int t){return t==6||(t>=0x1b&&t<=0x1d);}
bool skipType(int t){return t<=4||t==0xa||t==0xb||t==0xc||t==0xd||t==0x15;}

}
bool EnemySystem::collision(int index,int dx,int dy,int playerState){
 if(index<0||index>0x6a||index%2)return false;
 auto r=rects[static_cast<unsigned>(index/2)];
 // Delta arithmetic of NES byte geometry; caller using world-relative anchors
 // excludes distant/off-screen entities before calling this test.
 if(dx>127||dx<-128||dy>127||dy<-128)return false;
 int shrink=(playerState&0x80)?16:((playerState&0x70)?8:0);
 return dx>=r.x0&&dx<=r.x1&&dy>=r.y0+shrink&&dy<=r.y1;
}
bool EnemySystem::supportedType(int t){
 return isGroundPatrol(t)||t==0x12||t==0x20||isCannon(t)||isBeeGhost(t)||isBeholder(t)||isSlime(t)||
 t==0x33||t==0x26||t==0x2c||t==0x2d||t==0x36||t==0x37||t==0x38||t==0x4c||t==0x4d||t==0x51||
 t==0x05||t==0x3b||t==0x07||t==0x13||t==0x14||t==0x16||
 t==0x17||t==0x18||t==0x19||t==0x1a||t==0x1e||t==0x1f||
 t==0x21||t==0x22||t==0x23||t==0x2e||t==0x2f||t==0x30||
 t==0x31||t==0x32||t==0x34||t==0x35||t==0x3c||t==0x3d||
 t==0x3e||t==0x3f||t==0x43||t==0x44||t==0x4a||t==0x4b||t==0x52;
}
int EnemySystem::choose(int n){
 // CAF6 simply increments the unsigned byte, then indexes the ROM data table.
 if(originalRandomTable_){originalIndex_=static_cast<std::uint8_t>(originalIndex_+1u);return (originalRandomTable_(originalIndex_)&255)%n;}
 rng_=rng_*1664525u+1013904223u;return static_cast<int>((rng_>>16)%static_cast<unsigned>(n));
}
void EnemySystem::reset(const std::vector<EntitySpawn>& initial,std::uint32_t seed,OriginalRandomTable table,bool preserveOriginalIndex){
 if(!preserveOriginalIndex||!originalRandomTable_||!table)originalIndex_=0;
 originalRandomTable_=std::move(table);
 enemies_.clear();shots_.clear();events_.clear();ticks_=0;rng_=seed;
 projectilePool_.reset();initialOccupiedSlots_=0;
 // Conservatively reserve every initially occupied slot, including objects.
 // Exact transient-type2 and dynamic object release timing remains open.
 for(const auto& s:initial)if(s.slot>=0&&s.slot<64)initialOccupiedSlots_|=std::uint64_t(1)<<s.slot;
 for(const auto& s:initial)if(!skipType(s.type)){
  Enemy e;e.type=s.type;e.slot=s.slot;e.x=e.originX=s.x*FP;e.y=e.originY=s.y*FP;
  e.supported=supportedType(e.type);
  if(e.type==0x3a||e.type==0x46||e.type==0x4f)e.direction=-1;
  if(e.type==0x0e||e.type==0x0f)e.visible=false;
  if(e.type==0x0f||e.type==0x11||e.type==0x28)e.state=2;
  if(e.type==0x2c||e.type==0x2d)e.visible=false; // original OAM Y starts EF
  if(e.type==0x33){e.x=e.originX=380*FP;e.y=e.originY=272*FP;e.state=1;}
  enemies_.push_back(e);
 }
}
std::uint64_t EnemySystem::fingerprint() const noexcept {
 std::uint64_t h=14695981039346656037ull;
 auto mix=[&](std::uint64_t v){h^=v;h*=1099511628211ull;};
 mix(ticks_);mix(rng_);mix(static_cast<bool>(originalRandomTable_));mix(originalIndex_);mix(enemies_.size());
 for(const auto& e:enemies_){
  mix(e.type);mix(e.slot);mix(e.x);mix(e.y);mix(e.originX);mix(e.originY);mix(e.direction);
  mix(e.state);mix(e.timer);mix(e.phase);mix(e.animation);mix(e.active);mix(e.visible);mix(e.supported);
 }
 mix(initialOccupiedSlots_);mix(projectilePool_.active());
 for(auto f:projectilePool_.xFractions())mix(f);
 for(auto f:projectilePool_.yFractions())mix(f);
 mix(shots_.size());for(const auto& q:shots_){mix(q.attack);mix(q.ownerSlot);mix(q.x);mix(q.y);mix(q.vx);mix(q.vy);mix(q.animation);mix(q.active);mix(q.slot);mix(q.companionSlot);}
 return h;
}
bool EnemySystem::near(const Enemy& e,const EnemyInput& in)const{
 if(!in.useCulling)return true;
 int x=pixel(e.x),y=pixel(e.y);
 // Provisional activation margin. Exact E5A9/E5F1/E5AF gates differ.
 return x>=in.cameraX-32&&x<in.cameraX+in.viewportWidth+32&&y>=in.cameraY-32&&y<in.cameraY+in.viewportHeight+32;
}
void EnemySystem::addProjectile(int attack,int x,int y,int owner){
 if(attack<0||attack>7)return;
 constexpr int vx[]={6*FP,-6*FP,0,0,448,-448,640,-640};
 constexpr int vy[]={0,0,-6*FP,6*FP,0,0,0,0};
 auto pair=projectilePool_.allocate(owner,initialOccupiedSlots_);
 if(!pair)return;
 const auto spawn=projectilePool_.initialPosition(*pair,pixel(x),pixel(y));
 shots_.push_back({attack,owner,spawn.first,spawn.second,vx[attack],vy[attack],0,true,pair->main,pair->companion});
 events_.push_back({EnemyEventKind::SpawnProjectile,owner,4,attack});
}
void EnemySystem::contact(Player& player,EnemyEffects& fx,Enemy& e,int index,bool barrierAllowed){
 if(player.dead||!e.active)return;
 int dx=pixel(e.x)-pixel(player.x),dy=pixel(e.y)-pixel(player.y);
 if(!collision(index,dx,dy,player.state))return;
 if(e.type==0x3d||e.type==0x3e){
  fx.barrier=true;e.active=false;events_.push_back({EnemyEventKind::BarrierGranted,e.slot,e.type});return;
 }
 if(barrierAllowed&&fx.barrier){fx.barrier=false;e.active=false;events_.push_back({EnemyEventKind::BarrierConsumed,e.slot,e.type});}
 else {player.dead=true;events_.push_back({EnemyEventKind::Hit,e.slot,e.type});}
}
void EnemySystem::step(Player& p,const Controls& controls,const Collision& map,EnemyEffects& fx,const EnemyInput& in){
 events_.clear();++ticks_;
 const auto shotsBefore=shots_.size();
 const int px=pixel(p.x),py=pixel(p.y);
 auto boundary=[&](int x,int y){return map.at(pixel(x),pixel(y));};
 auto emit=[&](Enemy& e,int attack,int offX,int offY){if(!fx.silence)addProjectile(attack,e.x+offX*FP,e.y+offY*FP,e.slot);};
 for(auto& e:enemies_){
  if(!e.active)continue;
  int t=e.type;
  if(!e.supported){if(ticks_==1)events_.push_back({EnemyEventKind::UnsupportedBehavior,e.slot,t});continue;}
  bool follower=t==0x44||t==0x52;
  bool crow=t==0x34||t==0x35;bool bird=t==0x12||t==0x20;bool snail=t==0x2a;bool fixedCannon=isCannon(t);bool salamander=t==0x21;bool demon=t==0x38;bool ghost=isBeeGhost(t);bool jumper=t==0x32||t==0x43;bool magician=t==0x05||t==0x3b; bool groundExact=snail||t==0x24||t==0x29||t==0x42; bool urchin=t>=0x17&&t<=0x1a;bool fallingSpike=t==0x30;bool acid=t==0x16;bool tallRock=t==0x26;bool rust=t==0x2e;bool bat=t==0x07;bool emergence=t==0x3f;
  // AB8F initializes the acid wait state before the horizontal gate.
  if(acid&&e.state==0)e.state=1;
  // EFBC/F002 Basilisk: E5A9 both axes; the PREVIOUS logical OAM Y
  // EF sentinel restarts random wait each active tick until C81B displays it.
  // Camera modes from CCB6, original render range from C81B/C8FA.
  if(t==0x2c||t==0x2d){
   if(in.exitLatched||p.dead){e.active=false;continue;}
   const int ex=pixel(e.x),ey=pixel(e.y),right=std::max(0,map.width-249),bottom=std::max(0,map.height-233);
   const int sx=std::clamp(px-120,0,right),sy=std::clamp(py-120,0,bottom);
   const bool gx=sx==0?ex>=0&&ex<320:sx==right?ex>=std::max(0,map.width-320):(ex/8-px/8>=-22&&ex/8-px/8<22);
   const bool gy=sy==0?ey>=0&&ey<311:sy==bottom?ey>=std::max(0,map.height-320):(ey/8-py/8>=-26&&ey/8-py/8<26);
   const bool ox=sx==0?ex>=0&&ex<248:sx==right?ex>=map.width-256&&ex<map.width:ex-px>=-127&&ex-px<=128;
   const bool oy=sy==0?ey>=0&&ey<256&&ey!=240:sy==bottom?ey>=bottom&&ey<=map.height-8&&ey-bottom!=240:ey-py>=-119&&ey-py<=119;
   bool hidden=!e.visible;
   e.visible=!in.useCulling||(ox&&oy);
   if(in.useCulling&&(!gx||!gy))continue;
   if(hidden){e.state=0;e.timer=64|choose(64);}
   else{
    e.timer=(e.timer-1)&255;
    if(e.timer==0){
     if(e.state==0){e.state=1;e.timer=90;}
     else if(e.state==1){e.state=2;e.timer=180;}
     else {e.state=0;e.timer=64|choose(64);}
    }
   }
   e.animation=e.state;
   // F081: signed velocity toward entity, special case raw $FFFF ignored.
   // Gaze and body contacts bypass barrier; no time-stop check in EFBC.
   if(e.state==2&&((t==0x2c&&p.vx<-1&&px>=ex)||(t==0x2d&&p.vx>0&&px<ex))){
    p.dead=true;e.state=4;events_.push_back({EnemyEventKind::Hit,e.slot,t});continue;
   }
   contact(p,fx,e,0x3e,false);
   if(!p.dead)contact(p,fx,e,t==0x2c?0x40:0x42,false);
   if(!p.dead)contact(p,fx,e,t==0x2c?0x44:0x46,false);
   if(p.dead)e.state=3;
   continue;
  }
  if((crow||bird||groundExact||urchin||isSlime(t)||fixedCannon||salamander||demon||ghost||jumper||magician||fallingSpike||acid||tallRock||rust||bat||emergence||isBeholder(t))&&in.useCulling){
   // E5F1 vertical and E5AF horizontal independent gates. Camera clamp
   // thresholds inferred from original scroll registers; E5F1/E5AF numeric
   // bounds themselves are decoded from ROM.
   const int ey=pixel(e.y),ex=pixel(e.x),bottomScroll=std::max(0,map.height-233);
   const int rightScroll=std::max(0,map.width-249);
   const int sy=std::clamp(py-((bat||isSlime(t))?120:119),0,bottomScroll),sx=std::clamp(px-((acid||bat||isSlime(t))?120:128),0,rightScroll); // scoped exact CCB6 origin for acid E5AF and bat E5A9
   bool gateY=sy==0?ey>=0&&ey<311:sy==bottomScroll?ey>=std::max(0,map.height-320):(ey/8-py/8>=-26&&ey/8-py/8<26);
   bool gateX=sx==0?ex>=0&&ex<320:sx==rightScroll?ex>=std::max(0,map.width-320):(ex/8-px/8>=-22&&ex/8-px/8<22);
   bool vertical=t==9||t==0x41;
   if(acid?!gateX:(crow||bird||fixedCannon||salamander||ghost||magician)?(!gateY):((groundExact||isSlime(t)||demon||jumper||fallingSpike||tallRock||rust||bat||emergence)?(!gateY||!gateX):(urchin?(t>=0x19?!gateX:!gateY):(vertical?(!gateX):(!gateY||(t>=0x47&&!gateX))))))continue;
  }else if(!near(e,in)&&!follower&&t!=0x4c&&t!=0x4d)continue; // B496 does not gate offscreen movement.
  if((t==0x1e&&fx.orb)||(t==0x1f&&fx.cross)){e.active=false;continue;}
  if(t==0x0e||t==0x0f)e.visible=fx.candle;
    // BA37/E675: static emerging actor, both-axis activation; proximity
  // uses signed current anchor delta. BABD contact after phase update.
  if(emergence){
   if(in.exitLatched||p.dead)continue;
   if(!fx.timeStop){
    int dx=pixel(e.x)-px,dy=pixel(e.y)-py;
    bool close=dx>=-40&&dx<=39&&dy>=-2&&dy<=55;
    if(close){if(++e.phase==32)e.phase=16;}
    else if(e.phase>=16)e.phase=15;
    else if(e.phase>0)--e.phase;
   }
   e.timer=e.phase;
   if(e.phase>=4)contact(p,fx,e,0x56+2*std::min(3,(e.phase-4)/4));
   continue;
  }
    // A3F6/A476: bat pre-contact, both gates; 13-state directional cycle.
  if(bat){
   if(in.exitLatched||p.dead)continue;
   contact(p,fx,e,0x0e);
   if(p.dead||!e.active||fx.timeStop)continue;
   constexpr int duration[]={224,16,64,32,128,32,64,64,32,128,32,64,16};
   constexpr int dx[]={2,0,-2,0,2,-2,0,2,0,-2};
   constexpr int dy[]={1,1,0,-1,-1,1,1,0,-1,-1};
   if(e.state==0&&fx.sleep)e.timer=0;
   if(++e.timer==duration[e.state]){
    e.timer=0;
    if(e.state==1)e.state=(choose(256)&128)?7:2;
    else if(e.state==6||e.state==11)e.state=12;
    else if(e.state==12)e.state=0;
    else ++e.state;
   }
   if(e.state>=2&&e.state<=11&&!(e.timer&3)){
    e.x+=dx[e.state-2]*FP;e.y+=dy[e.state-2]*FP;
   }
   e.animation=e.state;
   continue;
  }
  // B496 exits/dead skip Galaga updates, never culls offscreen.
  if(t==0x4c||t==0x4d){
   if(in.exitLatched||p.dead)continue;
   // B4C7/E46B tests prior actor OAM anchor after updating true actor pose.
   // F83: previous actor, current player yields exact visible contact decisions.
   Enemy previous=e;
   if(!fx.timeStop){
    ++e.timer;
    if(in.signedTableByte){
     auto get=[&](int k){return in.signedTableByte(0x9510+k);};
     e.x+=get(e.phase+(t==0x4c?32:0))*FP;e.y+=get(e.phase+16)*FP;
    }
    e.phase=(e.phase+1)&63;e.animation=e.phase;
   }
   contact(p,fx,previous,0x0e,false);
   continue;
  }
  // EBE3 Rust Monster: both-axis gate, pre-contact even in Time Stop.
  // EC6D uses global video counter $10&6; until presentation timeline is
  // synchronized keep existing native cadence, without artificial phase offset.
  if(rust){
   if(in.exitLatched||p.dead)continue;
   contact(p,fx,e,0x48);
   if(e.active&&!p.dead)contact(p,fx,e,e.direction>0?0x4a:0x4c);
   if(!e.active||p.dead||fx.timeStop)continue;
   ++e.timer;
   if((ticks_&6)==0)e.x+=e.direction*FP;
   int x=pixel(e.x),y=pixel(e.y);
   if(!in.suppressMapProbe&&(map.at(x+(e.direction>0?23:-1),y)||!map.at(x+(e.direction>0?24:0),y+8))){
    e.direction=-e.direction;e.state^=1;
   }
   continue;
  }
  // B5C5/B60F tall Rock Man only. Raw state bit0 is direction, remaining
  // bits select patrol, jump, preparation. Original countdown byte starts 0.
  if(tallRock){
   if(fx.timeStop||in.exitLatched||p.dead)continue;
   contact(p,fx,e,0x02);
   if(p.dead||!e.active)continue;
   int mode=e.state&6;
   if(mode==0){
    if((e.timer&7)==7)e.x+=3*e.direction*FP;
    int x=pixel(e.x),y=pixel(e.y);
    if(!in.suppressMapProbe&&(map.at(x+(e.direction>0?15:-1),y+16)||!map.at(x+(e.direction>0?16:0),y+24))){
     e.direction=-e.direction;e.state^=1;
    }
    e.timer=(e.timer-1)&255;
    if(!e.timer){e.timer=32;e.state|=4;}
   }else if(mode==4){
    e.timer=(e.timer-1)&255;
    if(!e.timer)e.state=(e.state&1)|2;
   }else if(mode==2){
    constexpr int arc[]={-4,-3,-3,-2,-2,-2,-1,-1,-1,-1,0,0,0,0,1,1,1,1,2,2,2,3,3,4};
    e.y+=arc[(e.timer&0x3e)>>1]*FP;
    if(++e.timer==48){e.timer=128;e.state&=1;}
   }
   e.animation=e.state;
   continue;
  }
  // B89E/E654: falling spike uses previous player anchor for activation,
  // no Time Stop check, and never falls on the activation tick.
  if(fallingSpike){
   if(e.state==0){
    contact(p,fx,e,0x14);
    if(!p.dead&&e.active&&falling_spike::below(pixel(e.x),pixel(e.y),
       in.hasPreviousPlayerAnchor?in.previousPlayerX:px,in.hasPreviousPlayerAnchor?in.previousPlayerY:py)){
     e.state=1;e.timer=0;
    }
   }else{
    if(e.state==1)falling_spike::fall(e.x,e.y,e.timer,e.state,in.suppressMapProbe,[&](int x,int y){return map.at(x,y);});
    contact(p,fx,e,0x14);
   }
   continue;
  }
    // AB8F/AC0D: acid body tests OLD phase before timer/motion, horizontal gate only.
  if(acid){
   if(in.exitLatched||p.dead)continue;
   contact(p,fx,e,e.state==1?0x2e + ((e.timer>>4)&14):0x3c);
   if(p.dead||!e.active||fx.timeStop)continue;
   e.timer=(e.timer+1)&255;
   if(e.state==1){if(e.timer==208)e.state=2;}
   else {e.y+=4*FP;
    // AC28/E194 is E227 (no $0174 exception), anchor +8 below.
    if(map.at(pixel(e.x),pixel(e.y)+8)){e.y=e.originY;e.state=1;e.timer=0;}
   }
   continue;
  }
  // AF34: Quail/Axe-Beak perform body contact BEFORE moving and
  // skip both during Time Stop. No global scroll probe override yet.
  if(bird){
   if(fx.timeStop)continue;
   if(t==0x12&&in.hasPreviousPlayerAnchor){
    // AF34/AFA5 reads old player OAM anchor; keep current player state for shrink.
    Player previous=p;previous.x=in.previousPlayerX*FP;previous.y=in.previousPlayerY*FP;
    contact(previous,fx,e,0x14);p.dead=previous.dead;
   }else contact(p,fx,e,t==0x12?0x14:0x02);
   if(p.dead||!e.active)continue;
  }
  // A17E/A1CD/A1ED/A28B: slime contact uses the previous pose before motion.
  if(isSlime(t)){
   if(in.exitLatched||p.dead)continue;
   contact(p,fx,e,0x0a);if(p.dead||!e.active)continue;
   slime_rules::step(slime_rules::subtype(t),e.state,e.timer,e.x,e.y,fx.sleep,fx.timeStop,px,
    [&](){return choose(256);},[&](int attack,int ox,int oy){
     if(attack==0||attack==1)e.direction=attack==0?1:-1;
     // EB71 applies +8 to attack0 and -8 to others; callback supplies input offsets.
     emit(e,attack,ox+(attack==0?8:-8),oy);
    });
   e.animation=e.state;continue;
  }
  if(salamander){if(!fx.timeStop)e.direction=px>=pixel(e.x)?1:-1;contact(p,fx,e,0x02);if(p.dead||!e.active)continue;}
  // A000/A093: magician contact before timer, survives Time Stop.
  if(magician&&(t==0x05||e.timer<32)){contact(p,fx,e,0x02);if(p.dead||!e.active)continue;}
  // F555/F580: demon contact precedes updates and remains during freeze.
  if(demon){contact(p,fx,e,0x0e);if(p.dead||!e.active)continue;}
  if(fx.timeStop&&isBeholder(t))++e.timer; // A72A animation despite frozen motion
  if(!fx.timeStop||t==0x2c||t==0x2d||t==0x51){
   if(!ghost)++e.timer;
   if(t==0x22||t==0x23)e.animation=(e.timer/4)%4;
   else if(t==0x13||t==0x14)e.animation=static_cast<int>(ticks_&255);
   else if(t==0x36){
    constexpr int motion[]={0,0,1,0,0,-1,0,0,-1,0,0,1};
    int old=e.state;int duration=old==0?64:old==1?32:48;
    if(e.timer>=duration){e.timer=0;e.state=(old+1)%12;}
    if(old>=2&&(e.timer&1))e.x+=motion[e.state]*FP;
    e.animation=e.state;
   }else if(t==0x37||t==0x38){
    constexpr int lengths[]={64,32,48,32,16,64,16};
    constexpr int arc[]={-4,-3,-3,-2,-2,-2,-1,-1,-1,-1,0,0,0,0,1,1,1,1,2,2,2,3,3,4};
    int old=e.state;
    if(old==0||old==5){
     if(old==5||(e.timer&1)==(demon?0:1)){
      if(demon){
       // F5E9 tests old timer odd; increment above means updated timer even.
       // E302 front/support probe after movement; reversal never rolls back.
       e.x+=e.direction*FP;int x=pixel(e.x),y=pixel(e.y);
       if(map.at(x+(e.direction>0?15:-1),y)||!map.at(x+(e.direction>0?16:0),y+8))e.direction=-e.direction;
      }else {int nx=e.x+e.direction*FP;if(boundary(nx,e.y))e.direction=-e.direction;else e.x=nx;}
     }
    }else if(old==2){
     int k=std::min(23,(e.timer-1)/2);e.y+=arc[k]*FP;
    }
    if(e.timer>=lengths[old]){
     e.timer=0;
     if(old==0)e.state=(t==0x38&&choose(256)<128)?4:1;
     else if(old==3||old==6)e.state=0;else e.state=old+1;
    }
    e.animation=e.state;
   }else if(t==0x51){
    constexpr int lengths[]={48,32,32,32,16};
    if(e.timer>=lengths[e.state]){e.timer=0;e.state=e.state?0:1+choose(4);}
    e.animation=e.state;
   }
   else if(t==0x21||isCannon(t)){
    const int wait=t==0x21?96:((t==0x39||t==0x3a)?128:64);

    int duration=t==0x21?(e.state==0?96:e.state==1?48:32):(e.state==0?wait:8);
    if(e.timer>=duration){e.timer=0;e.state=(e.state+1)%(t==0x21?3:5);
      if((t==0x21&&e.state==2)||(t!=0x21&&e.state==3)){
       int attack=(t==0x4e||t==0x4f?6:4)+(e.direction<0?1:0);
       // BDE1 passes right X+8 / left X+0 to EB71; nonzero attack subtracts8.
       emit(e,attack,salamander?(e.direction>0?0:-16):(fixedCannon?(e.direction>0?0:-8):8*e.direction),(t==0x4e||t==0x4f)?4:0);
      }
    }
    e.animation=e.state;
   }else if(t==5||t==0x3b){
    e.direction=px>=pixel(e.x)?1:-1;
    if(e.timer>=192){e.timer=0;emit(e,e.direction>0?0:1,8*e.direction,8);}
    if(t==0x3b)e.visible=(e.timer<32||e.timer>=160||((e.timer<64||e.timer>=176)&&(ticks_&1)));
   }else if(bird){
    // AFD4 moves two integer pixels first; E366/E337 test the new anchor.
    e.x+=e.direction*2*FP;int x=pixel(e.x),y=pixel(e.y);
    int frontY=t==0x12?0:16,supportY=t==0x12?8:24;
    int frontX=e.direction>0?15:-1,supportX=e.direction>0?16:0;
    if(!in.suppressMapProbe&&(map.at(x+frontX,y+frontY)||!map.at(x+supportX,y+supportY)))e.direction=-e.direction;
    e.animation=(e.animation+1)%4;
   }else if(snail){
    // F8BE/F9A1/FACD: timer6 probe, timer16 move then probe, mod32.
    e.timer&=31;
    if(e.timer==16)e.x+=2*e.direction*FP;
    if(e.timer==6||e.timer==16){
     int x=pixel(e.x),y=pixel(e.y);
     int frontX=e.direction>0?15:-1,supportX=e.direction>0?16:0;
     if(map.at(x+frontX,y+16)||!map.at(x+supportX,y+24))e.direction=-e.direction;
    }
    e.animation=(e.timer&16)?1:0;
   }else if(groundExact){
    // F8BE/E2C6 worm/slugs/Pooka. Advance first; probe without rollback.
    int cycle=t==0x24?16:t==0x29?24:32;
    bool move=t==0x24?e.timer==16:(e.timer%(t==0x29?4:2)==0);
    if(move)e.x+=(t==0x24?2:1)*e.direction*FP;
    if(move||(t==0x24&&e.timer==6)){
      int x=pixel(e.x),y=pixel(e.y);
      // F77: Pooka E2C6 suppresses turn only under scroll override.
      if(!(t==0x42&&in.suppressMapProbe)&&(map.at(x+(e.direction>0?15:-1),y)||!map.at(x+(e.direction>0?16:0),y+8)))e.direction=-e.direction;
    }
    e.timer%=cycle;e.animation=(e.timer/4)%4;
   }else if(isGroundPatrol(t)){
    if(e.timer>=groundInterval(t)){e.timer=0;int speed=(t==0x24||t==0x2a||t==0x12||t==0x20)?2:1;
     int nx=e.x+e.direction*speed*FP;
     // Exact anchor probes differ by family; simple support/forward probes are provisional.
     bool obstruct=boundary(nx+e.direction*8*FP,e.y+8*FP)||!boundary(nx+e.direction*8*FP,e.y+16*FP);
     if(obstruct)e.direction=-e.direction;else e.x=nx;
     e.animation=(e.animation+1)%4;
    }
   }else if(urchin){
    // AC90/AD5C: orientation determines supporting surface, direction reverses within axis.
    int orient=t-0x17;bool vertical=orient>=2;
    e.x+=vertical?0:e.direction*FP;e.y+=vertical?e.direction*FP:0;
    int x=pixel(e.x),y=pixel(e.y),frontX=vertical?0:(e.direction>0?15:-1),frontY=vertical?8*e.direction:0;
    int supportX=vertical?(orient==2?16:-8):(e.direction>0?16:0);
    int supportY=vertical?8*e.direction:(orient==0?8:-8);
     // F81/F84: E2C6 ignores terrain turn while DDD1 scroll override is nonzero.
     if(!(t==0x17&&in.suppressMapProbe)&&(map.at(x+frontX,y+frontY)||!map.at(x+supportX,y+supportY)))e.direction=-e.direction;
    e.animation=(ticks_/4)%4;
   }else if(crow){
    // Retain separate prior crow model unchanged.
    e.x+=e.direction*FP;int probe=e.direction>0?23:-1;if(!(t==0x34&&in.suppressMapProbe)&&map.at(pixel(e.x)+probe,pixel(e.y)))e.direction=-e.direction;
    if(t==0x35&&in.signedTableByte){int k=e.phase&127;int dy=in.signedTableByte(0x9450+(k&63));e.y+=(k<64?dy:-dy)*FP;++e.phase;}
   }else if(ghost){
    // A854/A9E5: horizontally move first, then wave phase increments,
    // then probe E19E/E185 and reverse without rolling back.
    bool wave=t==0x0f||t==0x11||t==0x28;
    e.x+=e.direction*FP;
    if(wave){
     e.phase=(e.phase+1)&255;
     if(in.signedTableByte){int dy=in.signedTableByte(0x9450+(e.phase&63));e.y+=((e.phase&64)?-dy:dy)*FP;}
    }
    if(!(t==0x0e&&in.suppressMapProbe)&&map.at(pixel(e.x)+(e.direction>0?15:-1),pixel(e.y)))e.direction=-e.direction;
    e.state=(wave?2:0)+(e.direction<0?1:0);
    // A974: straight counts 96 odd video ticks; wave launches on byte
    // phase 0x20/0x60 only, so intervals alternate 64 and 192 ticks.
    bool fire=wave?(e.phase==32||e.phase==96):((ticks_&1u)&&++e.timer==96);
    if(fire){
     e.timer=0;bool bee=t==0x27||t==0x28;
     int attack=(bee?4:0)+(e.direction<0?1:0);
     // A9CC EB71: magic right X+16, fire right X, both left X-8.
     emit(e,attack,e.direction>0?(bee?0:16):-8,0);
    }
   }else if(isBeholder(t)){
    // A62F moves before A6EB probe. E220 checks $0174 override, not yet
    // represented by native world; ordinary tile probe uses decoded offsets.
    const bool vertical=t==9||t==0x41;
    const int speed=isWisp(t)?6:1;
    e.x+=(vertical?0:e.direction*speed*FP);e.y+=(vertical?e.direction*speed*FP:0);
    int probeX=pixel(e.x)+(vertical?0:e.direction>0?15:-1);
    int probeY=pixel(e.y)+(vertical?8*e.direction:0);
    if(map.at(probeX,probeY)){if(!((t==0x40||t==0x41)&&in.suppressMapProbe))e.direction=-e.direction;}
    // A6B4 tests actor counter before A72A increments it, only when
    // movement was unobstructed and orange is watching upward flight.
    else if((t==0x2b||t==0x48)&&controls.jump&&p.vy<0&&((e.timer-1)&3)==0)e.direction=-e.direction;
   }else if(t==0x2f){
    bool below=px-pixel(e.x)>=-39&&px-pixel(e.x)<=34&&py>pixel(e.y)&&py-pixel(e.y)<=80;
    e.phase=std::clamp(e.phase+(below?1:-1),0,36);
   }else if(jumper){
    // ED5B/EDEE advances state before movement. Frog raises its anchor
    // 16px on takeoff and lowers on landing; Nyamco does not shift.
    constexpr int jumpDy[]={-4,-3,-3,-2,-2,-2,-1,-1,-1,-1,0,0,0,0,1,1,1,1,2,2,2,3,3,4};
    const bool frog=t==0x32;
    if(e.timer==(e.state==0?(frog?96:16):48)){
     e.timer=0;e.state^=1;if(frog)e.y+=(e.state?-16:16)*FP;
    }
    if(e.state==1)e.y+=jumpDy[e.timer>>1]*FP;
    if(frog)e.direction=px>=pixel(e.x)?1:-1;
   }else if(follower){
    int targetY=p.y+(t==0x44?-16:16)*FP;
    e.x+=sign(p.x-e.x)*std::min(std::abs(p.x-e.x),144);
    e.y+=sign(targetY-e.y)*std::min(std::abs(targetY-e.y),96);
   }else if(t==0x31||t==0x3c||t==0x4a||t==0x4b){
    if(e.timer>=32+e.phase){e.timer=0;e.phase=choose(32);e.animation=1-e.animation;if(t!=0x4a)e.direction=px>=pixel(e.x)?1:-1;}
   }else if(t==0x1e||t==0x1f){e.direction=px>=pixel(e.x)?1:-1;}
  }
  // Family-specific contact rules only where independently identified. For
  // unverified geometry, avoid inventing lethal hitboxes; mark documentation.
  if(bird||salamander||demon||magician||isSlime(t))continue;
  if((isWisp(t)||t==0x40||t==0x41)&&fx.ring)continue;
  if(t==0x22||t==0x23)contact(p,fx,e,0x14);
  else if(t==0x13||t==0x14)contact(p,fx,e,0x10);
  else if(t==0x3d||t==0x3e)contact(p,fx,e,0x02);
  else if(t==0x1e||t==0x1f)contact(p,fx,e,0x12,false);
  else if(t==0x2f)contact(p,fx,e,0x1a+2*(e.phase/4));
  else if(t==0x36)contact(p,fx,e,0x0a);
  else if(t==0x37||t==0x38)contact(p,fx,e,0x0e);
  else if(t==0x51)contact(p,fx,e,0x6a,false);
  else if(urchin){constexpr int indices[]={0x0a,0x08,0x04,0x06};contact(p,fx,e,indices[t-0x17]);}
  else if(jumper){
   // EDC5: body test after movement/render, including Time Stop.
   if(t==0x43)contact(p,fx,e,0x00);
   else if(e.state==0)contact(p,fx,e,0x68);
   else {contact(p,fx,e,e.direction>0?0x4e:0x52);if(!p.dead&&e.active)contact(p,fx,e,e.direction>0?0x50:0x54);}
  }
  else if(t==0x24)contact(p,fx,e,0x0a);
  else if(t==0x29||t==0x50)contact(p,fx,e,0x00);
  else if(t==0x42)contact(p,fx,e,0x68); // F920 -> E465, original Pooka body
  else if(snail){contact(p,fx,e,0x66);if(e.active&&!p.dead)contact(p,fx,e,e.direction>0?((e.timer&16)?0x60:0x5e):((e.timer&16)?0x64:0x62));}
  else if(t==0x34||t==0x35)contact(p,fx,e,0x16);
  else if(isBeeGhost(t))contact(p,fx,e,(t==0x27||t==0x28)?0x0e:0x00);
  else if(isWisp(t)||t==0x40||t==0x41)contact(p,fx,e,0x00,!isWisp(t));
  else if(isBeholder(t))contact(p,fx,e,0x0e);
  else if(follower)contact(p,fx,e,0x02,false);
  
  
  else if(t==0x31)contact(p,fx,e,0x00);
  else if(t==0x3c||t==0x4a||t==0x4b)contact(p,fx,e,0x0e);
 }
 // E9BF/EB51: contact and directional terrain probe precede movement;
 // E5AF/E69D cull only a departing horizontal shot outside its gate.
 // Dispatch active projectile slots ascending (observed original 60 before 62).
 // Preserve previously measured 0x21 spawn defer; full host-frame cadence
 // and transient slot-free timing are still provisional.
 std::vector<std::size_t> activeShots;
 for(std::size_t i=0;i<shots_.size();++i)if(shots_[i].active)activeShots.push_back(i);
 std::sort(activeShots.begin(),activeShots.end(),[&](std::size_t a,std::size_t b){return shots_[a].slot<shots_[b].slot;});
 const int rightScroll=std::max(0,map.width-249);
 const int scroll=std::clamp(px-128,0,rightScroll);
 const auto mode=scroll==0?projectile_rules::ScrollMode::Left:scroll==rightScroll?projectile_rules::ScrollMode::Right:projectile_rules::ScrollMode::Middle;
 for(const auto i:activeShots){
  auto& s=shots_[i];
  if(i>=shotsBefore&&std::any_of(enemies_.begin(),enemies_.end(),[&](const Enemy& e){return e.slot==s.ownerSlot&&e.type==0x21;}))continue;
  ++s.animation;
  const projectile_rules::SlotPair pair{s.slot,s.companionSlot};
  projectile_rules::Shot shot{s.attack,s.x,s.y,s.vx,s.vy};
  auto outcome=p.dead?projectile_rules::Outcome::Removed:
   projectile_rules::update(shot,{px,py,p.state},fx.timeStop,fx.barrier,in.useCulling,mode,
    [&](int x,int y){return map.at(x,y);},
    [&](int index,int dx,int dy,int state){
       if(!in.hasPreviousPlayerAnchor)return collision(index,dx,dy,state);
       return projectile_oam::contact(index,pixel(s.x),pixel(s.y),in.previousPlayerX,in.previousPlayerY,px,py,map.width,map.height,state,s.animation==1,
        [](int i,int x,int y,int st){return collision(i,x,y,st);});
      });
  s.x=shot.x;s.y=shot.y;
  projectilePool_.retain(pair,s.x,s.y);
  if(outcome==projectile_rules::Outcome::Removed||outcome==projectile_rules::Outcome::BarrierConsumed){
   s.active=false;projectilePool_.retire(pair,s.x,s.y);
   if(outcome==projectile_rules::Outcome::BarrierConsumed){fx.barrier=false;events_.push_back({EnemyEventKind::BarrierConsumed,s.ownerSlot,4,s.attack});}
  }else if(outcome==projectile_rules::Outcome::Hit){p.dead=true;events_.push_back({EnemyEventKind::Hit,s.ownerSlot,4,s.attack});}
 }
}
}

