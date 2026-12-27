#pragma once
#include "core.hpp"
#include "maps.h"
#include "progression.hpp"
#include "enemies.hpp"
#include "scroll_probe.hpp"
#include <memory>
#include <vector>
namespace ki {
// Canonical floor-entry checkpoint; mid-floor live state is never serialized.
// Explicit modes are part of the V9 profile schema.
enum class GameCheckpointMode : std::uint8_t { Fresh=0, Floor=1, Retry=2, GameOver=3, CampaignInterlude=4, BonusEnding=5, Complete=6 };
struct GameCheckpoint {
 GameCheckpointMode mode=GameCheckpointMode::Fresh;
 int floor=1,targetFloor=1,lives=3;
 std::uint64_t score=0,ticks=0;
 bool extraLifeAwarded=false;
 std::vector<int> enemiesOmittedOnRetry;
 std::uint8_t randomIndex=0;
 int regularClears=0,warpsStarted=0;
};
// Platform-independent deterministic authoritative session. GUI, replay and solver
// call this exact class. No audio/render/input platform functions in this module.
class Game {
public:
 explicit Game(const RomData& rom,int floor=1);
 explicit Game(const FloorMap& fixture);
 Game(const Game&)=default;
 Game& operator=(const Game&)=default;
 void reset(int floor=1);
 void step(const Controls&);
 bool retry();
 bool continueGame();
 bool finishPresentation();
 bool skipWarpPresentation(); // original B550/B604 Start/Select
 void setDebugWing(bool enabled) noexcept { debugWing_=enabled; }
 const Player& player() const noexcept {return player_;}
 const ProgressState& state() const noexcept {return progress_.state();}
 const FloorMap& map() const noexcept {return *map_;}
 const EnemySystem& enemies() const noexcept {return enemies_;}
 int cameraX() const noexcept {return cameraX_;}
 int cameraY() const noexcept {return cameraY_;}
 const ScrollProbe& scrollProbe() const noexcept {return scrollProbe_;}
 unsigned graphicsTicks() const noexcept {return graphicsTicks_;}
 std::uint64_t tick() const noexcept {return ticks_;}
 int regularClears() const noexcept {return regularClears_;}
 int warpsStarted() const noexcept {return warpsStarted_;}
 const std::vector<ProgressEvent>& events() const noexcept {return events_;}
 // State hash used for exact replay checkpoints, not cryptographic verification.
 std::uint64_t fingerprint() const noexcept;
 bool pendingFloor() const noexcept;
 GameCheckpoint checkpoint() const;
 static bool validCheckpoint(const GameCheckpoint&) noexcept;
 bool restoreCheckpoint(const GameCheckpoint&);
private:
 const RomData* rom_=nullptr;
 std::shared_ptr<const FloorMap> map_;
 Player player_{};
 Progression progress_;
 EnemySystem enemies_;
 std::vector<ProgressEvent> events_;
 std::uint64_t ticks_=0;
 unsigned graphicsTicks_=0;
 int cameraX_=0,cameraY_=0,regularClears_=0,warpsStarted_=0;
 bool debugWing_=false,exitPending_=false;
 ScrollProbe scrollProbe_{};
 GameCheckpoint entryCheckpoint_{};
 GameCheckpoint boundaryCheckpoint(GameCheckpointMode mode,int target) const;
 void install(std::shared_ptr<const FloorMap> next,bool fresh);
 void camera();
 Collision collision() const;
 void finishTick();
 void actorPass(const Controls&,const Collision&,int previousX,int previousY);
 void playerPass(const Controls&,const Collision&);
};
} // namespace ki

