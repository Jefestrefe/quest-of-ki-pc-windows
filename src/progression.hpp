#pragma once
#include "maps.h"
#include <cstdint>
#include <vector>

namespace ki {

// Semantic domain types, not CPU registers or an interpreter.
enum class Treasure : std::uint8_t {
    Empty=0, Wing, Barrier, Life, LuckyFlag, Gift, Timer, TimeStop,
    Poison, Cross, Orb, Candle, Ring, Silence, Sleep, Warp
};
enum class ProgressStage { AwaitFloor, Playing, Dead, GameOver, WarpPresentation,
                          CampaignInterlude, BonusEnding, Complete };
enum class HazardClass { Ordinary, Projectile, Wisp, Ogre, Vampire, Spike, OtherUnblockable };
enum class HitResult { Ignored, Protected, Killed };
enum class ProgressEventType {
    FloorRequested, FloorStarted, TreasureOpened, TreasureGone, KeyTaken, DoorOpened,
    RegularClear, WarpStarted, WarpSkipped, TimeChanged, ScoreChanged, LifeChanged,
    BarrierUsed, RemoveEnemy, PlayerDied, GameOver, CampaignCleared, BonusCleared,
    ContinueStarted, FreezeEnded, BarrierGranted
};
struct ProgressEvent {
    ProgressEventType type;
    int value=0;    // floor, slot, amount, or other domain value; see docs
    int detail=0;   // treasure code, cause, or destination; see docs
};
struct FloorEffects {
    bool wing=false, barrier=false, poison=false, cross=false, orb=false,
         candle=false, ring=false, silence=false, sleep=false;
    int freezeTicks=0; // active simulation ticks remaining
};
struct TreasureState {
    int slot=0;
    Treasure reward=Treasure::Empty;
    bool opened=false;
    bool gone=false;
    int animationAge=0;
    int elevation() const noexcept; // artwork offset above original object position
};
struct ProgressState {
    ProgressStage stage=ProgressStage::AwaitFloor;
    int floor=1, requestedFloor=1, lives=3;
    std::uint64_t score=0;
    int remainingTime=0, clockPhase=60;
    bool keyTaken=false, doorOpen=false, extraLifeAwarded=false;
    FloorEffects effects;
    std::vector<TreasureState> treasures;
    std::vector<int> enemiesOmittedOnRetry;
    int warpTicks=0;
};
class Progression {
public:
    const ProgressState& state() const noexcept { return state_; }
    // start resets the session. loadFloor accepts only the requested floor.
    void start(const FloorMap& first);
    void loadFloor(const FloorMap& map);
    // Semantic checkpoint boundary. No current-room effects, pickups or timers.
    void restoreBoundary(ProgressStage stage,int floor,int requested,int lives,
                         std::uint64_t score,bool extraLife,
                         const std::vector<int>& omissions,bool retry);
    bool pendingRetry() const noexcept {return state_.stage==ProgressStage::AwaitFloor&&keepOmissions_;}
    // One active simulation update. Do not call while application is paused.
    void tick(bool skipPresentation=false);
    bool touchChest(int slot);
    bool grantBarrier(); // special lion interaction, no stacking
    bool touchKey();
    bool touchDoor();
    bool crossDoor(bool grounded, bool exitTile);
    // Persistently removed enemy is an explicit caller decision for verified death-marking routes.
    HitResult hit(HazardClass hazard, int enemySlot=-1, bool omitOnRetry=false);
    bool retry();
    bool continueGame();
    // Actor 33 on floor 60, not a normal key/door. End presentation is external.
    bool completeSpecialFloor();
    bool finishPresentation();
    bool enemyOmitted(int slot) const noexcept;
    std::vector<ProgressEvent> drainEvents();
    static int warpDestination(int floor) noexcept;
private:
    ProgressState state_;
    std::vector<ProgressEvent> events_;
    bool hasKey_=false, hasDoor_=false;
    int warpTarget_=0;
    bool keepOmissions_=false;
    void emit(ProgressEventType type, int value=0, int detail=0);
    void addScore(int points);
    void addLife();
    void resetFloor(int time);
    void requestFloor(int floor, bool retainOmissions=false);
    void die(HazardClass cause, int enemySlot=-1, bool omitOnRetry=false);
    bool active() const noexcept { return state_.stage==ProgressStage::Playing; }
};

} // namespace ki

