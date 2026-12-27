#include "progression.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace ki {
namespace {
constexpr int normalClockPhase=60;
constexpr int poisonClockPhase=6;
constexpr int freezeDuration=384;
constexpr int chestDuration=192;
constexpr int warpPresentationDuration=120;
constexpr std::uint64_t extraLifeThreshold=20000;
}
int TreasureState::elevation() const noexcept {
    return opened ? 4 + std::min(animationAge,96)/2 : 0;
}
void Progression::emit(ProgressEventType type,int value,int detail) {
    events_.push_back({type,value,detail});
}
std::vector<ProgressEvent> Progression::drainEvents() {
    std::vector<ProgressEvent> result;
    result.swap(events_);
    return result;
}
int Progression::warpDestination(int floor) noexcept {
    // Confirmed destinations, numbered for players (not zero-based data indices).
    switch(floor) {
        case 1:return 6; case 6:return 11; case 11:return 19; case 19:return 28;
        case 28:return 37; case 37:return 44; case 44:return 51; case 51:return 58;
        case 61:return 61; case 68:return 51; case 76:return 44; case 85:return 37;
        case 92:return 28; case 100:return 19; default:return 0;
    }
}
void Progression::start(const FloorMap& first) {
    if(first.floorNumber<1 || first.floorNumber>100) throw std::invalid_argument("floor out of range");
    state_=ProgressState{};
    events_.clear();
    state_.requestedFloor=first.floorNumber;
    keepOmissions_=false;
    loadFloor(first);
}
void Progression::restoreBoundary(ProgressStage stage,int floor,int requested,int lives,
                                  std::uint64_t score,bool extraLife,
                                  const std::vector<int>& omissions,bool retry){
    // Only Game's validated checkpoint path calls this; do not emit events.
    state_=ProgressState{};events_.clear();hasKey_=hasDoor_=false;warpTarget_=0;
    state_.stage=stage;state_.floor=floor;state_.requestedFloor=requested;
    state_.lives=lives;state_.score=score;state_.extraLifeAwarded=extraLife;
    state_.enemiesOmittedOnRetry=omissions;keepOmissions_=retry;
}
void Progression::resetFloor(int time) {
    state_.remainingTime=time;
    state_.clockPhase=normalClockPhase;
    state_.effects=FloorEffects{};
    state_.keyTaken=state_.doorOpen=false;
    state_.warpTicks=0;
    state_.treasures.clear();
    warpTarget_=0;
    hasDoor_=hasKey_=false;
}
void Progression::loadFloor(const FloorMap& map) {
    if(state_.stage!=ProgressStage::AwaitFloor || map.floorNumber!=state_.requestedFloor ||
       map.floorNumber<1 || map.floorNumber>100 || map.timeLimit<0 || map.timeLimit>255)
        throw std::invalid_argument("floor does not match pending request");
    std::vector<TreasureState> chests;
    bool key=false,door=false;
    for(const auto& entity:map.entities) {
        if(entity.type==0x0C) key=true;
        if(entity.type==0x0A) door=true;
        if(entity.type!=0x0D) continue;
        if(entity.coffer<0 || entity.coffer>15)
            throw std::invalid_argument("unknown treasure code");
        if(std::any_of(chests.begin(),chests.end(),[&](const auto& c){return c.slot==entity.slot;}))
            throw std::invalid_argument("duplicate treasure slot");
        chests.push_back({entity.slot,static_cast<Treasure>(entity.coffer),false,false,0});
    }
    if(!keepOmissions_ || map.floorNumber!=state_.floor) state_.enemiesOmittedOnRetry.clear();
    resetFloor(map.timeLimit);
    state_.floor=map.floorNumber;
    state_.requestedFloor=0;
    state_.treasures=std::move(chests);
    hasKey_=key;
    hasDoor_=door;
    state_.stage=ProgressStage::Playing;
    keepOmissions_=false;
    emit(ProgressEventType::FloorStarted,state_.floor);
}
void Progression::requestFloor(int floor,bool retainOmissions) {
    if(floor<1 || floor>100) throw std::logic_error("invalid floor transition");
    state_.requestedFloor=floor;
    state_.stage=ProgressStage::AwaitFloor;
    keepOmissions_=retainOmissions;
    if(!retainOmissions) state_.enemiesOmittedOnRetry.clear();
    emit(ProgressEventType::FloorRequested,floor);
}
void Progression::addLife() {
    ++state_.lives;
    emit(ProgressEventType::LifeChanged,state_.lives);
}
void Progression::addScore(int points) {
    if(points<0) throw std::logic_error("negative points");
    state_.score+=static_cast<std::uint64_t>(points);
    emit(ProgressEventType::ScoreChanged,points);
    if(!state_.extraLifeAwarded && state_.score>=extraLifeThreshold) {
        state_.extraLifeAwarded=true;
        addLife();
    }
}
bool Progression::touchChest(int slot) {
    if(!active()) return false;
    auto it=std::find_if(state_.treasures.begin(),state_.treasures.end(),
                         [&](const auto& c){return c.slot==slot;});
    if(it==state_.treasures.end() || it->opened) return false;
    it->opened=true;
    emit(ProgressEventType::TreasureOpened,slot,static_cast<int>(it->reward));
    auto& e=state_.effects;
    switch(it->reward) {
        case Treasure::Empty:break;
        case Treasure::Wing:e.wing=true;break;
        case Treasure::Barrier:e.barrier=true;break;
        case Treasure::Life:addLife();break;
        case Treasure::LuckyFlag:addScore(state_.remainingTime*100);break;
        case Treasure::Gift:addScore(10000);break;
        case Treasure::Timer:
            state_.remainingTime=(state_.remainingTime+60)%256;
            emit(ProgressEventType::TimeChanged,state_.remainingTime);break;
        case Treasure::TimeStop:e.freezeTicks=freezeDuration;break;
        case Treasure::Poison:e.poison=true;state_.clockPhase=poisonClockPhase;break;
        case Treasure::Cross:e.cross=true;break;
        case Treasure::Orb:e.orb=true;break;
        case Treasure::Candle:e.candle=true;break;
        case Treasure::Ring:e.ring=true;break;
        case Treasure::Silence:e.silence=true;break;
        case Treasure::Sleep:e.sleep=true;break;
        case Treasure::Warp:break; // deferred until icon finishes
    }
    return true;
}
bool Progression::grantBarrier() {
    if(!active() || state_.effects.barrier) return false;
    state_.effects.barrier=true;
    emit(ProgressEventType::BarrierGranted);
    return true;
}
bool Progression::touchKey() {
    if(!active() || !hasKey_ || state_.keyTaken) return false;
    state_.keyTaken=true;
    emit(ProgressEventType::KeyTaken);
    return true;
}
bool Progression::touchDoor() {
    if(!active() || !hasDoor_ || !state_.keyTaken || state_.doorOpen) return false;
    state_.doorOpen=true;
    emit(ProgressEventType::DoorOpened);
    return true;
}
bool Progression::crossDoor(bool grounded,bool exitTile) {
    if(!active() || !grounded || !exitTile || !state_.doorOpen) return false;
    emit(ProgressEventType::RegularClear,state_.floor,state_.remainingTime);
    addScore(state_.remainingTime*100);
    if(state_.floor==100) {
        state_.stage=ProgressStage::BonusEnding;
        emit(ProgressEventType::BonusCleared,100);
    } else {
        requestFloor(state_.floor+1);
    }
    return true;
}
bool Progression::completeSpecialFloor() {
    if(!active() || state_.floor!=60) return false;
    state_.stage=ProgressStage::CampaignInterlude;
    emit(ProgressEventType::CampaignCleared,60);
    return true;
}
bool Progression::finishPresentation() {
    switch(state_.stage) {
        case ProgressStage::CampaignInterlude:requestFloor(61);return true;
        case ProgressStage::BonusEnding:state_.stage=ProgressStage::Complete;return true;
        default:return false;
    }
}
bool Progression::enemyOmitted(int slot) const noexcept {
    const auto& ids=state_.enemiesOmittedOnRetry;
    return std::find(ids.begin(),ids.end(),slot)!=ids.end();
}
void Progression::die(HazardClass cause,int enemySlot,bool omitOnRetry) {
    if(!active()) return;
    if(omitOnRetry && enemySlot>=0 && !enemyOmitted(enemySlot)) {
        state_.enemiesOmittedOnRetry.push_back(enemySlot);
        emit(ProgressEventType::RemoveEnemy,enemySlot);
    }
    state_.stage=ProgressStage::Dead;
    warpTarget_=0;
    state_.warpTicks=0;
    --state_.lives;
    emit(ProgressEventType::PlayerDied,static_cast<int>(cause),enemySlot);
    emit(ProgressEventType::LifeChanged,state_.lives);
    if(state_.lives==0) {
        state_.stage=ProgressStage::GameOver;
        emit(ProgressEventType::GameOver,state_.floor);
    }
}
HitResult Progression::hit(HazardClass hazard,int enemySlot,bool omitOnRetry) {
    if(!active()) return HitResult::Ignored;
    const auto& e=state_.effects;
    if((hazard==HazardClass::Wisp && e.ring) ||
       (hazard==HazardClass::Vampire && e.cross) ||
       (hazard==HazardClass::Ogre && e.orb)) return HitResult::Ignored;
    if(e.barrier && (hazard==HazardClass::Ordinary || hazard==HazardClass::Projectile)) {
        state_.effects.barrier=false;
        emit(ProgressEventType::BarrierUsed,enemySlot);
        if(enemySlot>=0) emit(ProgressEventType::RemoveEnemy,enemySlot);
        return HitResult::Protected;
    }
    die(hazard,enemySlot,omitOnRetry);
    return HitResult::Killed;
}
bool Progression::retry() {
    if(state_.stage!=ProgressStage::Dead || state_.lives<=0) return false;
    requestFloor(state_.floor,true);
    return true;
}
bool Progression::continueGame() {
    if(state_.stage!=ProgressStage::GameOver) return false;
    state_.lives=3;
    state_.score=0;
    state_.extraLifeAwarded=false;
    state_.enemiesOmittedOnRetry.clear();
    emit(ProgressEventType::ContinueStarted,state_.floor);
    emit(ProgressEventType::LifeChanged,state_.lives);
    requestFloor(state_.floor);
    return true;
}
void Progression::tick(bool skipPresentation) {
    if(state_.stage==ProgressStage::WarpPresentation) {
        if(skipPresentation) {
            emit(ProgressEventType::WarpSkipped,warpTarget_);
            state_.warpTicks=0;
        } else if(state_.warpTicks>0) --state_.warpTicks;
        if(state_.warpTicks==0) requestFloor(warpTarget_);
        return;
    }
    if(!active()) return;
    // Time Stop preserves clock phase. Freeze duration is verified at 384 updates;
    // exact global even/odd alignment of ROM decrements remains to compare.
    if(state_.effects.freezeTicks>0) {
        if(--state_.effects.freezeTicks==0) emit(ProgressEventType::FreezeEnded);
    } else if(state_.clockPhase==0) {
        state_.clockPhase=state_.effects.poison?poisonClockPhase:normalClockPhase;
        if(state_.remainingTime==0) {
            die(HazardClass::OtherUnblockable);
            return;
        }
        --state_.remainingTime;
        emit(ProgressEventType::TimeChanged,state_.remainingTime);
    } else --state_.clockPhase;
    for(auto& c:state_.treasures) {
        if(!c.opened || c.gone) continue;
        ++c.animationAge;
        if(c.animationAge<chestDuration) continue;
        c.gone=true;
        emit(ProgressEventType::TreasureGone,c.slot,static_cast<int>(c.reward));
        if(c.reward==Treasure::Warp) {
            const int destination=warpDestination(state_.floor);
            if(destination==0) throw std::logic_error("warp on floor not in verified route");
            warpTarget_=destination;
            state_.warpTicks=warpPresentationDuration;
            state_.stage=ProgressStage::WarpPresentation;
            emit(ProgressEventType::WarpStarted,state_.floor,destination);
            return;
        }
    }
}
} // namespace ki

