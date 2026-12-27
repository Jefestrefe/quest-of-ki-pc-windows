#pragma once
#include "progression.hpp"
namespace ki {
// Presentation-only: no reward is read from unrevealed floor data.
inline const wchar_t* treasureLabel(int code) noexcept {
    constexpr const wchar_t* labels[]={
        L"Cofre vacio",L"Ala",L"Barrera",L"Vida +1",
        L"Bandera de puntos",L"Regalo +10000",L"Reloj +60",L"Tiempo detenido",
        L"Veneno",L"Cruz",L"Orbe",L"Vela",L"Anillo",L"Silencio",L"Sueno",L"Warp pendiente"
    };
    return code>=0&&code<16?labels[code]:nullptr;
}
class RewardNotice {
public:
    static constexpr unsigned duration=192;
    void clear() noexcept{ticks_=0;reward_=-1;}
    // One call per actual gameplay update; no calls for redraw or cached events.
    void advance(const std::vector<ProgressEvent>& events,ProgressStage stage) noexcept {
        if(ticks_)--ticks_;
        for(const auto& e:events) {
            switch(e.type) {
                case ProgressEventType::FloorStarted:
                case ProgressEventType::FloorRequested:
                case ProgressEventType::PlayerDied:
                case ProgressEventType::WarpStarted:
                case ProgressEventType::GameOver:
                case ProgressEventType::ContinueStarted:
                case ProgressEventType::CampaignCleared:
                case ProgressEventType::BonusCleared: clear();break;
                case ProgressEventType::TreasureOpened:
                    if(treasureLabel(e.detail)){reward_=e.detail;ticks_=duration;}break;
                default:break;
            }
        }
        if(stage!=ProgressStage::Playing)clear();
    }
    const wchar_t* text() const noexcept{return ticks_?treasureLabel(reward_):nullptr;}
    int code() const noexcept{return ticks_?reward_:-1;}
    unsigned ticks()const noexcept{return ticks_;}
private:
    unsigned ticks_=0;int reward_=-1;
};
}
