#pragma once
// Original HUD design, separate from all game assets. C++17.
// Pixel format and glyph rasterization deliberately supplied by caller.
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <array>

namespace ki_hud {
constexpr int Width=480, Height=270, GameWidth=256, GameHeight=240;
constexpr int GameX=112, GameY=15;
enum class Align { Left, Center, Right };
struct Labels {
    std::wstring_view floor=L"PISO", lives=L"VIDAS", deaths=L"MUERTES",
        time=L"TIEMPO", score=L"PUNTOS", key=L"LLAVE", tower=L"TORRE",
        yes=L"SI", no=L"NO", race=L"CARRERA";
};
struct Racer {
    std::wstring_view name{};
    int floor=0;            // zero or outside visible range renders no marker
    uint8_t r=124,g=184,b=248;
    bool local=false, active=true;
    int rank=0;
};
struct HudView {
    int floor=1, visibleFloors=60, lives=3;
    uint64_t deaths=0, time=0, score=0;
    bool hasKey=false, raceMode=false, unlocked=false;
    std::array<uint8_t,101> floorStatus{}; // 0 future, 1 visited, 2 cleared, 3 skipped by warp
    int doors=0;
    int transition=0,secondaryFloor=0; // 1 clear, 2 next/retry
    std::wstring_view transitionTitle{},transitionText{},secondaryLabel{};            // available for the caller; not shown in approved layout A
    Labels labels{};
    std::array<Racer,4> racers{};
    size_t racerCount=0;
};
inline std::wstring digits(uint64_t v, size_t minWidth=0) {
    std::wstring s=std::to_wstring(v);
    if(s.size()<minWidth) s.insert(0,minWidth-s.size(),L'0');
    return s;
}
// Render callback contract: drawText(dest, std::wstring_view, x, y, color, scale, align).
// x denotes requested alignment point, y top edge. Callback should clip at canvas boundary.
// 'original' is unmodified 256x240 framebuffer, destination separate 480x270 surface.
template<class Pixel,class MakeColor,class DrawText>
void render(Pixel* dest,const Pixel* original,MakeColor color,DrawText drawText,const HudView& h) {
    if(!dest || !original) return;
    const auto black=color(0,0,0), white=color(255,255,255), gray=color(168,168,168),
      stone=color(104,104,104), shadow=color(63,63,63), gold=color(248,184,0),
      goldDark=color(140,76,0), pink=color(248,160,200), red=color(168,32,18),
      quiet=color(160,160,160);
    auto rect=[&](int x,int y,int w,int ht,Pixel c) {
        if(w<=0||ht<=0) return;
        int x0=std::max(x,0), y0=std::max(y,0), x1=std::min(x+w,Width), y1=std::min(y+ht,Height);
        if(x0>=x1||y0>=y1)return;
        for(int yy=y0;yy<y1;yy++)std::fill(dest+yy*Width+x0,dest+yy*Width+x1,c);
    };
    auto border=[&](int x,int y,int w,int ht,Pixel c) {
        rect(x,y,w,1,c);rect(x,y+ht-1,w,1,c);rect(x,y,1,ht,c);rect(x+w-1,y,1,ht,c);
    };
    auto txt=[&](std::wstring_view value,int x,int y,Pixel c,int scale=1,Align a=Align::Center) {
        drawText(dest,value,x,y,c,scale,a);
    };
    auto centeredNum=[&](uint64_t n,int x,int y,Pixel c,int scale,size_t minWidth) {
        auto value=digits(n,minWidth);
        // Guard against arbitrarily long counters. Preserve digits by choosing scale 1.
        if(value.size()>6)scale=1;
        txt(value,x,y,c,scale);
    };
    std::fill(dest,dest+Width*Height,black);
    for(int y=0;y<GameHeight;y++)
        std::copy_n(original+y*GameWidth,GameWidth,dest+(GameY+y)*Width+GameX);
    border(7,10,96,250,gray);
    border(378,10,94,250,gray);
    for(int y=14;y<258;y+=8){rect(9,y,4,6,stone);rect(97,y,4,6,stone);}
    const int count=h.unlocked?std::clamp(h.visibleFloors,60,100):60;
    const int current=std::clamp(h.floor,1,count);
    txt(h.transition&&!h.transitionTitle.empty()?h.transitionTitle:h.labels.floor,55,20,white);
    centeredNum(current,55,32,gold,3,2);
        if(h.transition){
        // Approved pixel-art stone doorway; context replaces repeat counters,
        // original NES card remains unmodified in the centre.
        rect(17,58,75,1,stone);
        rect(44,100,24,27,shadow);rect(46,96,20,5,gray);rect(43,100,4,27,gray);rect(65,100,4,27,stone);
        rect(47,101,18,26,goldDark);rect(49,104,14,23,h.transition==1?black:gold);
        rect(48,103,2,24,gold);rect(63,103,2,24,goldDark);
        if(h.transition==1){rect(51,107,3,18,gold);rect(58,112,5,1,gold);rect(60,110,1,5,gold);}
        else{for(int j=51;j<63;j+=4)rect(j,105,1,21,goldDark);rect(58,115,2,2,white);}
        txt(h.transitionText,55,139,gold);
        rect(17,174,75,1,stone);
        if(h.secondaryFloor>=1&&h.secondaryFloor<=count&&!h.secondaryLabel.empty()){
            txt(h.secondaryLabel,55,194,white);centeredNum(h.secondaryFloor,55,207,white,2,2);
            if(h.transition==1){rect(53,227,5,1,gold);rect(55,225,1,5,gold);}
        }
    } else if(!h.raceMode) {
        for(int y: {58,103,145,190,224})rect(17,y,75,1,stone);
        txt(h.labels.lives,55,67,white);centeredNum(std::max(h.lives,0),55,78,pink,2,2);
        txt(h.labels.deaths,55,112,white);centeredNum(h.deaths,55,123,white,2,2);
        txt(h.labels.time,55,153,white);centeredNum(h.time,55,165,gold,2,2);
        txt(h.labels.score,55,197,white);centeredNum(h.score,55,209,gold,1,1);
        txt(h.labels.key,55,232,white);
        rect(35,244,5,5,goldDark);rect(36,245,3,3,gold);rect(37,246,1,1,black);
        rect(40,246,7,2,gold);rect(43,248,2,2,gold);rect(46,247,1,3,gold);
        txt(h.hasKey?h.labels.yes:h.labels.no,73,244,h.hasKey?gold:quiet);
    } else {
        // Optional compact race view, all counters kept, roster below.
        rect(17,58,75,1,stone);
        auto compact=[&](std::wstring_view label,uint64_t n,int y,Pixel c) {
            txt(label,19,y,white,1,Align::Left);txt(digits(n),92,y,c,1,Align::Right);
        };
        compact(h.labels.lives,std::max(h.lives,0),67,pink);
        compact(h.labels.deaths,h.deaths,82,white);
        compact(h.labels.time,h.time,97,gold);
        compact(h.labels.score,h.score,112,gold);
        txt(h.labels.key,19,127,white,1,Align::Left);
        txt(h.hasKey?h.labels.yes:h.labels.no,92,127,h.hasKey?gold:quiet,1,Align::Right);
        rect(17,142,75,1,stone);txt(h.labels.race,55,150,white);
        const auto racers=std::min(h.racerCount,h.racers.size());
        for(size_t i=0;i<racers;i++){
            const auto& r=h.racers[i];
            int yy=168+int(i)*21;
            auto c=color(r.r,r.g,r.b);
            rect(17,yy+1,4,5,c);
            auto title=r.rank>0?digits(r.rank)+L". "+std::wstring(r.name.substr(0,7)):std::wstring(r.name.substr(0,9));
            txt(title,24,yy,r.active?white:quiet,1,Align::Left);
            // Never reveal floors beyond the current visible section.
            txt((r.floor>=1&&r.floor<=count)?digits(r.floor):L"-",92,yy+10,c,1,Align::Right);
        }
    }
    txt(h.labels.tower,425,20,white);
    constexpr int base=248,x=407,w=36;
    const int ht=195+(count-60)/4, top=base-ht;
    // Integer positive round-to-nearest; no division drift/gaps between floors.
    auto y=[&](int k){return base-(k*ht+count/2)/count;};
    rect(x-4,top-3,w+8,base-top+6,black);
    for(int k=1;k<=count;k++){
        int yy=y(k), ph=y(k-1)-yy;
        Pixel core=k>60?red:stone, edge=k>60?goldDark:shadow;
        rect(x,yy,w,ph,core);
        rect(x+1,yy,2,ph,k<=60?gray:gold);
        rect(x+w-3,yy,2,ph,edge);
        if(ph>=2)rect(x+3,yy+ph-1,w-6,1,black);
        for(int j=4;j<w-4;j+=9){
            int xx=j+(k%2?4:0);
            if(xx<w-3)rect(x+xx,yy,1,ph,black);
        }
        if(k%10==0){
            rect(x-2,yy,w+4,1,gray);
            txt(digits(k),x-4,yy-3,white,1,Align::Right);
        }
                // One discrete window per floor, based only on local progression.
        // Unvisited future dark, visited blue, completed warm gold, warp skip dim cross.
        const auto state=h.floorStatus[k];
        const Pixel light=state==2?gold:state==1?color(124,184,248):state==3?goldDark:black;
        const int wx=x+15, wy=yy, wh=std::max(1,ph-1);
        rect(wx-1,wy,7,wh,shadow);rect(wx,wy,5,wh,light);
        if(state==3){rect(wx,wy,1,wh,gray);rect(wx+4,wy,1,wh,gray);rect(wx+2,wy,1,wh,black);}
    }
    if(count>60)rect(x-3,y(60),w+6,1,gold);
    rect(x-3,top-4,w+6,4,stone);
    for(int j=-3;j<w+3;j+=9)rect(x+j,top-8,6,4,gray);
    rect(x-5,base,w+10,4,stone);rect(x-7,base+4,w+14,2,gray);
    rect(x+13,base-5,10,5,black);rect(x+15,base-7,6,2,black);rect(x+16,base-6,4,6,goldDark);
    if(h.raceMode) {
        const auto racers=std::min(h.racerCount,h.racers.size());
        for(size_t i=0;i<racers;i++){
            const auto& r=h.racers[i];
            if(r.local||!r.active||r.floor<1||r.floor>count)continue;
            // Adjacent lanes make coincident players distinguishable without revealing hidden floors.
            rect(x+4+int(i)*5,y(r.floor),3,2,color(r.r,r.g,r.b));
        }
    }
    // Current player on top of architecture and rivals, never obscured by separator.
    int yy=y(current),ph=y(current-1)-yy;
    rect(x-2,yy,w+4,ph,gold);rect(x+w+2,yy,5,ph,gold);
    txt(digits(current),468,yy-3,gold,1,Align::Right);
}
} // namespace ki_hud

