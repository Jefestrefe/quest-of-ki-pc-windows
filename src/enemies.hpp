#pragma once
#include "core.hpp"
#include "maps.h"
#include "projectile_rules.hpp"
#include <cstdint>
#include <vector>
#include <functional>
namespace ki {
// All world positions and velocities use core FP (256 subpixels per NES pixel).
enum class EnemyEventKind { Hit, BarrierConsumed, BarrierGranted, SpawnProjectile, UnsupportedBehavior };
struct EnemyEvent { EnemyEventKind kind; int slot; int type; int attack=-1; };
struct EnemyEffects { bool timeStop=false,silence=false,sleep=false,candle=false,ring=false,cross=false,orb=false,barrier=false; };
struct Enemy {
 int type=0,slot=0,x=0,y=0,originX=0,originY=0,direction=1;
 int state=0,timer=0,phase=0,animation=0; bool active=true,visible=true,supported=false;
};
struct Projectile {
 int attack=0,ownerSlot=0,x=0,y=0,vx=0,vy=0,animation=0;
 bool active=true;
 int slot=-1,companionSlot=-1; // EB71 entity/sprite pair
};
struct EnemyInput {
 int cameraX=0,cameraY=0; // integer pixels, top-left viewport
 int viewportWidth=256,viewportHeight=240;
 bool useCulling=true;
 int previousPlayerX=0,previousPlayerY=0;
 bool hasPreviousPlayerAnchor=false;
 bool exitLatched=false; // B5D0 Rock Man checks $54 before contact
 bool suppressMapProbe=false; // experimental $0174 nonzero, E366/E337
 // Optional tables read from the user's own ROM by the caller. Address values
 // here are original CPU data table labels, not instructions or assets.
 std::function<int(int)> signedTableByte;
};
class EnemySystem {
public:
 using OriginalRandomTable=std::function<int(std::uint8_t)>;
 void reset(const std::vector<EntitySpawn>& initial, std::uint32_t seed=1, OriginalRandomTable table={}, bool preserveOriginalIndex=false);
 std::uint8_t originalRandomIndex() const noexcept { return originalIndex_; }
 // Restoring a checkpoint is only meaningful for an already bound ROM table.
 bool restoreOriginalRandomIndex(std::uint8_t index) noexcept {
   if(!originalRandomTable_)return false;
   originalIndex_=index;return true;
 }
 void step(Player& player,const Controls& controls,const Collision& map,EnemyEffects& effects,const EnemyInput& input={});
 const std::vector<Enemy>& entities() const { return enemies_; }
 const std::vector<Projectile>& projectiles() const { return shots_; }
 const std::vector<EnemyEvent>& events() const { return events_; }
 static bool supportedType(int type);
 std::uint64_t fingerprint() const noexcept;
 static bool collision(int index,int dx,int dy,int playerState);
 void addProjectile(int attack,int xFP,int yFP,int ownerSlot=-1); // fixture/public attack hook
private:
 std::vector<Enemy> enemies_;
 std::vector<Projectile> shots_;
 projectile_rules::SlotPool projectilePool_;
 std::uint64_t initialOccupiedSlots_=0;
 std::vector<EnemyEvent> events_;
 std::uint64_t ticks_=0;
 std::uint32_t rng_=1;
 OriginalRandomTable originalRandomTable_;
 std::uint8_t originalIndex_=0;
 bool near(const Enemy& e,const EnemyInput& in) const;
 int choose(int maxExclusive);
 void contact(Player& player,EnemyEffects& effects,Enemy& e,int index,bool barrierAllowed=true);
};
}

