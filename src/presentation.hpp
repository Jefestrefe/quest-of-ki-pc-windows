#pragma once
#include "progression.hpp"
namespace ki {
// Presentation controls the native window only. Game::step is still the sole
// gameplay simulation; solver/replay bypass this controller entirely.
enum class ScreenPhase { Title, TitleMenu, StageCard, Intro, Active, Death, GameOver, Clear, Campaign, Bonus, BootLogo, Opening, AttractNotice, AttractStory };
enum class PresentationCommand { None, StepGame, NewGame, ContinueGame, ContinueBonus, RetryGame, ReturnTitle };
class Presentation {
public:
 ScreenPhase phase=ScreenPhase::Title;
 int age=0;
 int soundEndAge=-1;
 bool continueSelected=false;
 bool resumeAvailable=false;
 bool resumeBonus=false;
 bool retryCard=false, retryPending=false;
 // NES C37D waits 0x40, BC2D death wait 0x78 after BDF6 0x70,
 // BD08 retry card 0x80. Other presentation durations need visual/audio oracle.
 static constexpr int NewCardFrames=64, RetryCardFrames=128, DeathFrames=232;
 void enter(ScreenPhase p){phase=p;age=0;soundEndAge=-1;}
 void startMenu(){enter(ScreenPhase::TitleMenu);}
 void stageCard(bool retry){retryCard=retry;enter(ScreenPhase::StageCard);}
 void select(){if(phase==ScreenPhase::TitleMenu)continueSelected=!continueSelected;}
 void showTitle(bool canResume,bool bonus=false){
  resumeAvailable=canResume; resumeBonus=bonus; continueSelected=canResume; enter(ScreenPhase::Title);
 }
 PresentationCommand startPressed(){
  switch(phase){
   case ScreenPhase::Title:case ScreenPhase::AttractNotice:case ScreenPhase::AttractStory:startMenu();return PresentationCommand::None;
   case ScreenPhase::TitleMenu:
    if(continueSelected&&resumeAvailable)return resumeBonus?PresentationCommand::ContinueBonus:PresentationCommand::ContinueGame;
    return PresentationCommand::NewGame;
   case ScreenPhase::Intro:enter(ScreenPhase::Active);return PresentationCommand::None;
   case ScreenPhase::GameOver:showTitle(true);return PresentationCommand::ReturnTitle;
   case ScreenPhase::Campaign:showTitle(true,true);return PresentationCommand::ReturnTitle;
   case ScreenPhase::Bonus:showTitle(false);return PresentationCommand::ReturnTitle;
   default:return PresentationCommand::None;
  }
 }
 void observe(const ProgressState& s,const std::vector<ProgressEvent>& events){
  for(const auto& e:events){
   if(e.type==ProgressEventType::PlayerDied){enter(ScreenPhase::Death);return;}
   if(e.type==ProgressEventType::CampaignCleared){enter(ScreenPhase::Campaign);return;}
   if(e.type==ProgressEventType::BonusCleared){enter(ScreenPhase::Bonus);return;}
   if(e.type==ProgressEventType::RegularClear){enter(ScreenPhase::Clear);return;}
   if(e.type==ProgressEventType::FloorStarted){stageCard(retryPending);retryPending=false;return;}
  }
  (void)s;
 }
 PresentationCommand advance(const ProgressState& s,bool audioEnabled=false,bool group0Active=false){
  ++age;
  switch(phase){
   case ScreenPhase::BootLogo: if(age>=384)enter(ScreenPhase::Title);return PresentationCommand::None;
   case ScreenPhase::Opening:case ScreenPhase::AttractNotice:case ScreenPhase::AttractStory:return PresentationCommand::None;
   case ScreenPhase::Title: return PresentationCommand::None;
   case ScreenPhase::TitleMenu: if(age>=1024)enter(ScreenPhase::Title);return PresentationCommand::None; // C2C8 counter every four frames
   case ScreenPhase::StageCard: if(age>=(retryCard?RetryCardFrames:NewCardFrames))enter(ScreenPhase::Active);return PresentationCommand::None;
   case ScreenPhase::Intro:return PresentationCommand::None;
   case ScreenPhase::Active:return PresentationCommand::StepGame;
   case ScreenPhase::Death:
    if(age>=DeathFrames){if(s.stage==ProgressStage::GameOver)enter(ScreenPhase::GameOver);
      else{enter(ScreenPhase::Active);retryPending=true;return PresentationCommand::RetryGame;}}
    return PresentationCommand::None;
   // Durations outside verified counters are provisional, not parity assertions.
   case ScreenPhase::GameOver:
    if(audioEnabled&&!group0Active&&soundEndAge<0)soundEndAge=age;
    if((audioEnabled&&soundEndAge>=0&&age-soundEndAge>=48)||(!audioEnabled&&age>=301)){showTitle(true);return PresentationCommand::ReturnTitle;}
    return PresentationCommand::None;
   case ScreenPhase::Clear:{
    int t=s.remainingTime;int groups=(t>=100?1:0)+((t/10)%10?1:0)+(t%10?1:0);
    if(age>=174+12*groups&&(!audioEnabled||!group0Active)){enter(s.stage==ProgressStage::BonusEnding?ScreenPhase::Bonus:ScreenPhase::Active);}
    return PresentationCommand::None;
   }
   case ScreenPhase::Campaign:case ScreenPhase::Bonus:return PresentationCommand::None;
  }
  return PresentationCommand::None;
 }
};
}

